#include "stdafx.h"
#include "Scene.h"
#include "Profiler.h"

Scene::~Scene()
{
    ShutdownActors();
}

void Scene::ShutdownActors()
{
    if (shuttingDown)
        return;
    shuttingDown = true;

    for (const auto& actor : actors)
        actor->Destroy();
    CollectDestroyedActors();
    pendingBegin.clear();
}

void Scene::BeginPending()
{
    if (pendingBegin.empty())
        return;
    pendingBegin.clear();
    const auto snapshot = GetActorsInHierarchy();
    for (const auto& actor : snapshot)
    {
        if (actor->begunPlay || actor->IsPendingDestroy())
            continue;
        auto parent = actor->GetParent();
        if (parent && !parent->begunPlay)
        {
            pendingBegin.push_back(actor);
            continue;
        }
        actor->begunPlay = true;
        ++tickRevision;
        actor->BeginPlay();
    }
}

void Scene::TickActors(float dt)
{
    ProfileScope scope(ProfileMetric::TickMs);
    ++tickFrame;
    std::uint64_t bucketRevision = ~std::uint64_t(0);

    for (int group = 0; group < static_cast<int>(ActorTickGroup::Count); ++group)
    {
        BeginPending();
        if (bucketRevision != tickRevision)
        {
            for (auto& bucket : tickBuckets)
                bucket.clear();
            for (const auto& actor : Hierarchy())
            {
                const auto index = size_t(actor->tickGroup);
                if (actor->begunPlay && actor->tickEnabled && index < tickBuckets.size())
                    tickBuckets[index].push_back(actor);
            }
            bucketRevision = tickRevision;
        }

        // Snapshot handles survive spawning/reparenting/destruction during a callback.
        tickSnapshot.assign(tickBuckets[group].begin(), tickBuckets[group].end());
        for (const auto& actor : tickSnapshot)
            if (actor->IsTickEnabled() && actor->lastTickFrame != tickFrame)
            {
                actor->lastTickFrame = tickFrame;
                Profiler::Get().Record(ProfileMetric::ActorsTicked);
                actor->Tick(dt);
            }
    }
    tickSnapshot.clear();
    for (auto& bucket : tickBuckets)
        bucket.clear();
    CollectDestroyedActors();
}

void Scene::CollectDestroyedActors()
{
    if (!destroyRequested)
        return;
    // EndPlay can destroy another subtree. Drain those requests before unlinking.
    bool endedActors;
    do
    {
        endedActors = false;
        const auto snapshot = GetActorsInHierarchy();
        for (auto it = snapshot.rbegin(); it != snapshot.rend(); ++it)
        {
            const auto& actor = *it;
            if (actor->IsPendingDestroy() && actor->begunPlay && !actor->endedPlay)
            {
                actor->endedPlay = true;
                actor->EndPlay();
                endedActors = true;
            }
        }
    } while (endedActors);

    ReleaseDestroyedActors();
    destroyRequested = false;
}

void Scene::ReleaseDestroyedActors()
{
    InvalidateHierarchy();  
    hierarchyCache.clear();
    // Preserve final world coordinates for any external handles that outlive the scene.
    std::vector<std::pair<std::shared_ptr<Actor>, Point>> removed;
    for (const auto& actor : actors)
        if (actor->IsPendingDestroy())
            removed.push_back({actor, actor->GetActorLocation()});

    for (const auto& entry : removed)
    {
        auto& actor = *entry.first;
        actor.parent.reset();
        actor.children.clear();
        actor.relativeLocation = entry.second;
        actor.scene = nullptr;
    }

    actors.erase(std::remove_if(actors.begin(),
                                actors.end(),
                                [](const std::shared_ptr<Actor>& actor)
                                {
                                    return actor->IsPendingDestroy();
                                }),
                 actors.end());
    pendingBegin.erase(std::remove_if(pendingBegin.begin(),
                                      pendingBegin.end(),
                                      [](const std::shared_ptr<Actor>& actor)
                                      {
                                          return actor->IsPendingDestroy();
                                      }),
                       pendingBegin.end());
    for (const auto& actor : actors)
        actor->PruneChildren();
}

std::vector<std::shared_ptr<Actor>> Scene::GetRootActors() const
{
    std::vector<std::shared_ptr<Actor>> roots;
    for (const auto& actor : actors)
        if (!actor->GetParent())
            roots.push_back(actor);
    return roots;
}

void Scene::InvalidateHierarchy()
{
    hierarchyDirty = true;
    ++tickRevision;
}

void Scene::NotifyTransformChanged(const Actor& actor)
{
    if (actor.blocksMovement)
    {
        ++obstacleRevision;
        return;
    }
    // Ordinary moving characters have no blocking descendants: constant-time fast path.
    for (const auto& link : actor.children)
        if (auto child = link.lock())
            NotifyTransformChanged(*child);
}

const std::vector<std::shared_ptr<Actor>>& Scene::Hierarchy() const
{
    if (!hierarchyDirty)
        return hierarchyCache;
    ProfileScope scope(ProfileMetric::HierarchyRebuildMs);
    Profiler::Get().Record(ProfileMetric::HierarchyRebuilds);
    hierarchyCache.clear();
    hierarchyCache.reserve(actors.size());
    hierarchyPending.clear();
    for (auto it = actors.rbegin(); it != actors.rend(); ++it)
        if (!(*it)->GetParent())
            hierarchyPending.push_back(*it);
    while (!hierarchyPending.empty())
    {
        auto actor = hierarchyPending.back();
        hierarchyPending.pop_back();
        hierarchyCache.push_back(actor);
        for (auto it = actor->children.rbegin(); it != actor->children.rend(); ++it)
            if (auto child = it->lock())
                hierarchyPending.push_back(child);
    }
    hierarchyDirty = false;
    return hierarchyCache;
}

std::vector<std::shared_ptr<Actor>> Scene::GetActorsInHierarchy() const
{
    return Hierarchy();
}

void Scene::DrawActors(Renderer& renderer, const std::function<Point(Point)>& project)
{
    {
        ProfileScope scope(ProfileMetric::CullSortMs);
        renderEntries.clear();
        Profiler::Get().Record(ProfileMetric::ActorsTotal, double(actors.size()));
        for (const auto& actor : Hierarchy())
        {
            if (!actor->begunPlay || !actor->IsVisible())
                continue;
            const Point world = actor->GetActorLocation();
            const Point p = project(world);
            const float margin = actor->cullMargin;
            if (actor->alwaysVisible || actor->layer >= ActorLayer::Screen ||
                (p.x > -margin && p.x < renderer.Width() + margin && p.y > -margin &&
                 p.y < renderer.Height() + margin))
                renderEntries.push_back({actor, actor->layer, world.x + world.y});
        }
        // Cache the depth key once rather than walking ancestors in every comparison.
        std::stable_sort(renderEntries.begin(),
                         renderEntries.end(),
                         [](const RenderEntry& a, const RenderEntry& b)
                         {
                             return a.layer != b.layer ? a.layer < b.layer : a.depth < b.depth;
                         });
        Profiler::Get().Record(ProfileMetric::ActorsVisible, double(renderEntries.size()));
    }

    for (const auto& entry : renderEntries)
        if (entry.actor->IsVisible() && entry.layer == ActorLayer::Terrain)
            entry.actor->Draw(renderer);
    for (const auto& entry : renderEntries)
        if (entry.actor->IsVisible())
            entry.actor->DrawGround(renderer);
    for (const auto& entry : renderEntries)
        if (entry.actor->IsVisible() && entry.layer > ActorLayer::Terrain && entry.layer < ActorLayer::Screen)
            entry.actor->Draw(renderer);
    for (const auto& entry : renderEntries)
        if (entry.actor->IsVisible())
            entry.actor->DrawOverlay(renderer);
    for (const auto& entry : renderEntries)
        if (entry.actor->IsVisible() && entry.layer >= ActorLayer::Screen)
            entry.actor->Draw(renderer);
    renderEntries.clear();
}
