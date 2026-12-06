#include "stdafx.h"
#include "Scene.h"
#include "Profiler.h"

#include <cmath>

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
        RemoveSpatialActor(entry.first.get());
        renderDirty.erase(entry.first.get());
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

void Scene::MarkRenderDirty(const Actor& actor)
{
    renderDirty.insert(&actor);
}

void Scene::NotifyTransformChanged(const Actor& actor)
{
    MarkRenderDirty(actor);
    if (actor.blocksMovement)
        ++obstacleRevision;

    // A blocking parent must still invalidate every child's cached world position.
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
        actor->renderOrder = hierarchyCache.size();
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

Scene::RenderCell Scene::CellFor(Point world)
{
    constexpr float cellSize = 16.f;
    return {int(std::floor(world.x / cellSize)), int(std::floor(world.y / cellSize))};
}

void Scene::RemoveSpatialActor(const Actor* actor)
{
    const auto found = spatialEntries.find(actor);
    if (found == spatialEntries.end())
        return;
    const auto& entry = found->second;
    if (entry.unbounded)
        unboundedActors.erase(actor);
    else
    {
        const auto cell = renderCells.find(entry.cell);
        if (cell != renderCells.end())
        {
            cell->second.erase(actor);
            if (cell->second.empty())
                renderCells.erase(cell);
        }
        const auto margin = renderMargins.find(entry.margin);
        if (margin != renderMargins.end())
            renderMargins.erase(margin);
    }
    spatialEntries.erase(found);
}

void Scene::SynchronizeRenderIndex()
{
    if (renderDirty.empty())
        return;
    ProfileScope scope(ProfileMetric::SpatialSyncMs);
    Profiler::Get().Record(ProfileMetric::SpatialUpdates, double(renderDirty.size()));
    for (const auto* actor : renderDirty)
    {
        if (actor->IsPendingDestroy())
        {
            RemoveSpatialActor(actor);
            continue;
        }
        const Point world = actor->GetActorLocation();
        const auto cell = CellFor(world);
        const bool unbounded = actor->alwaysVisible || actor->layer >= ActorLayer::Screen;
        const auto previous = spatialEntries.find(actor);
        if (previous != spatialEntries.end() && previous->second.cell == cell &&
            previous->second.unbounded == unbounded && previous->second.margin == actor->cullMargin)
        {
            previous->second.world = world;
            continue;
        }
        RemoveSpatialActor(actor);
        spatialEntries.emplace(actor, SpatialEntry{world, cell, actor->cullMargin, unbounded});
        if (unbounded)
            unboundedActors.insert(actor);
        else
        {
            renderCells[cell].insert(actor);
            renderMargins.insert(actor->cullMargin);
        }
    }
    renderDirty.clear();
}

void Scene::CollectRenderEntries(int width,
                                 int height,
                                 const std::function<Point(Point)>& project,
                                 const std::function<Point(Point)>& unproject)
{
    ProfileScope scope(ProfileMetric::CullSortMs);
    // Rebuild ordering only after hierarchy changes; otherwise this is constant time.
    Hierarchy();
    SynchronizeRenderIndex();
    renderEntries.clear();
    Profiler::Get().Record(ProfileMetric::ActorsTotal, double(actors.size()));
    size_t candidates = 0, cells = 0;
    const auto consider = [&](const Actor* actor)
    {
        ++candidates;
        if (!actor->begunPlay || !actor->IsVisible())
            return;
        const auto& entry = spatialEntries.at(actor);
        const Point p = project(entry.world);
        const Point min = p + actor->renderMinOffset;
        const Point max = p + actor->renderMaxOffset;
        if (entry.unbounded || (max.x > 0 && min.x < width && max.y > 0 && min.y < height))
        {
            const Point depthAnchor = entry.world + actor->renderDepthOffset;
            renderEntries.push_back({const_cast<Actor*>(actor)->shared_from_this(),
                                     actor->layer,
                                     depthAnchor.x + depthAnchor.y,
                                     actor->renderOrder});
        }
    };
    for (const auto* actor : unboundedActors)
        consider(actor);

    if (!renderCells.empty())
    {
        // Expanding in screen pixels preserves per-actor cull margins at any viewport size.
        const float margin = renderMargins.empty() ? 0.f : *renderMargins.rbegin();
        const Point corners[] = {unproject({-margin, -margin}),
                                 unproject({width + margin, -margin}),
                                 unproject({-margin, height + margin}),
                                 unproject({width + margin, height + margin})};
        Point low = corners[0], high = corners[0];
        for (Point corner : corners)
        {
            low.x = std::min(low.x, corner.x);
            low.y = std::min(low.y, corner.y);
            high.x = std::max(high.x, corner.x);
            high.y = std::max(high.y, corner.y);
        }
        // Include one guard cell for inverse-projection rounding at the screen boundary.
        auto first = CellFor(low), last = CellFor(high);
        --first.first;
        --first.second;
        ++last.first;
        ++last.second;
        for (int x = first.first; x <= last.first; ++x)
        {
            auto cell = renderCells.lower_bound({x, first.second});
            while (cell != renderCells.end() && cell->first.first == x && cell->first.second <= last.second)
            {
                ++cells;
                for (const auto* actor : cell->second)
                    consider(actor);
                ++cell;
            }
        }
    }
    // Cell iteration order is unspecified. Explicit hierarchy ties match the old stable sort.
    std::sort(renderEntries.begin(),
              renderEntries.end(),
              [](const RenderEntry& a, const RenderEntry& b)
              {
                  if (a.layer != b.layer)
                      return a.layer < b.layer;
                  if (a.depth != b.depth)
                      return a.depth < b.depth;
                  return a.order < b.order;
              });
    Profiler::Get().Record(ProfileMetric::RenderCandidates, double(candidates));
    Profiler::Get().Record(ProfileMetric::SpatialCells, double(cells));
    Profiler::Get().Record(ProfileMetric::ActorsVisible, double(renderEntries.size()));
}

void Scene::DrawActors(Renderer& renderer,
                       const std::function<Point(Point)>& project,
                       const std::function<Point(Point)>& unproject)
{
    CollectRenderEntries(renderer.Width(), renderer.Height(), project, unproject);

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
