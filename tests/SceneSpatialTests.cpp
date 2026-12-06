#include "../SimpleGame/Scene.h"

#include <iostream>
#include <random>

struct SceneSpatialTestAccess
{
    static std::vector<std::uint64_t> Select(Scene& scene,
                                             int width,
                                             int height,
                                             const std::function<Point(Point)>& project,
                                             const std::function<Point(Point)>& unproject)
    {
        scene.CollectRenderEntries(width, height, project, unproject);
        std::vector<std::uint64_t> result;
        for (const auto& entry : scene.renderEntries)
            result.push_back(entry.actor->GetActorId());
        scene.renderEntries.clear();
        return result;
    }

    static bool Empty(const Scene& scene)
    {
        return scene.spatialEntries.empty() && scene.renderCells.empty() && scene.renderMargins.empty() &&
               scene.unboundedActors.empty() && scene.renderDirty.empty();
    }
};

class TestScene : public Scene
{
public:
    using Scene::BeginActors;
    using Scene::CollectDestroyedActors;
    using Scene::ShutdownActors;

    void Update(float) override
    {
    }

    void Draw() override
    {
    }

    void Key(unsigned char, bool) override
    {
    }

    void Mouse(int, int, bool) override
    {
    }

    void ClearInput() override
    {
    }
};

void Require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

// Independent reference: original full hierarchy scan and stable depth sort.
void Check(TestScene& scene, Point camera = {}, int width = 1280, int height = 800, bool sparse = false)
{
    size_t projections = 0;
    const auto project = [&](Point world)
    {
        ++projections;
        const Point delta = world - camera;
        return Point(width * .5f + (delta.x - delta.y) * 36, height * .55f + (delta.x + delta.y) * 18);
    };
    const auto unproject = [&](Point screen)
    {
        const Point delta = screen - Point(width * .5f, height * .55f);
        return camera + Point(delta.x / 72 + delta.y / 36, delta.y / 36 - delta.x / 72);
    };
    const auto actual = SceneSpatialTestAccess::Select(scene, width, height, project, unproject);
    const size_t indexedProjections = projections;
    std::vector<std::shared_ptr<Actor>> visible;
    const auto all = scene.GetActorsInHierarchy();
    for (const auto& actor : all)
    {
        if (!actor->IsVisible())
            continue;
        const Point screen = project(actor->GetActorLocation());
        const float margin = actor->GetCullMargin();
        if (actor->IsAlwaysVisible() || actor->GetRenderLayer() >= ActorLayer::Screen ||
            (screen.x > -margin && screen.x < width + margin && screen.y > -margin &&
             screen.y < height + margin))
            visible.push_back(actor);
    }
    std::stable_sort(visible.begin(),
                     visible.end(),
                     [](const std::shared_ptr<Actor>& a, const std::shared_ptr<Actor>& b)
                     {
                         if (a->GetRenderLayer() != b->GetRenderLayer())
                             return a->GetRenderLayer() < b->GetRenderLayer();
                         const Point pa = a->GetActorLocation(), pb = b->GetActorLocation();
                         return pa.x + pa.y < pb.x + pb.y;
                     });
    std::vector<std::uint64_t> expected;
    for (const auto& actor : visible)
        expected.push_back(actor->GetActorId());
    Require(actual == expected, "Spatial selection/order differs from full scan");
    if (sparse)
        Require(indexedProjections < all.size() / 10, "Far actors still projected");
}

int main()
{
    try
    {
        TestScene scene;
        std::mt19937 random(217);
        std::uniform_real_distribution<float> position(-80, 80);
        for (int i = 0; i < 300; ++i)
        {
            auto actor = scene.SpawnActor<Actor>(Point(position(random), position(random)));
            actor->SetCullMargin(float(i % 4) * 160);
        }
        auto parent = scene.SpawnActor<Actor>(Point(0, 0));
        auto child = scene.SpawnActor<Actor>(Point(1, -1));
        auto grandchild = scene.SpawnActor<Actor>(Point(2, -2));
        child->AttachTo(parent);
        grandchild->AttachTo(child);
        parent->SetBlocksMovement(true);
        auto fixed = scene.SpawnActor<Actor>(Point(1000, 1000));
        fixed->SetAlwaysVisible(true);
        auto hud = scene.SpawnActor<Actor>(Point(-1000, -1000));
        hud->SetRenderLayer(ActorLayer::Hud);
        scene.BeginActors();
        Check(scene);
        Check(scene, {40, -20}, 960, 640);
        Check(scene, {-60, 55}, 1920, 1080);
        parent->SetActorLocation({500, 500});
        Check(scene);
        parent->SetRelativeLocation({.1f, .1f});
        child->SetRelativeLocation({.2f, .2f});
        Check(scene);
        parent->SetActorHidden(true);
        Check(scene);
        parent->SetActorHidden(false);
        parent->SetActorActive(false);
        Check(scene);
        parent->SetActorActive(true);
        child->DetachFromParent(AttachmentRule::KeepRelative);
        child->AttachTo(fixed, AttachmentRule::KeepRelative);
        Check(scene);
        child->AttachTo(parent, AttachmentRule::KeepWorld);
        child->SetActorLocation({0, 0});
        grandchild->SetActorLocation({0, 0});
        Check(scene);
        fixed->SetAlwaysVisible(false);
        hud->SetRenderLayer(ActorLayer::World);
        Check(scene);
        fixed->SetCullMargin(100000);
        Check(scene);
        fixed->SetCullMargin(0);
        hud->SetRenderLayer(ActorLayer::Screen);
        Check(scene);
        for (int i = 0; i < 80; ++i)
        {
            child->SetActorLocation({position(random), position(random)});
            Check(scene, {position(random), position(random)}, i % 2 ? 1280 : 1920, i % 2 ? 800 : 1080);
        }
        parent->Destroy();
        Check(scene);
        scene.CollectDestroyedActors();
        Check(scene);
        auto spawned = scene.SpawnActor<Actor>(Point(0, 0));
        scene.BeginActors();
        Check(scene);
        spawned->Destroy();
        scene.CollectDestroyedActors();
        Check(scene);
        scene.ShutdownActors();
        Require(SceneSpatialTestAccess::Empty(scene), "Stale index after shutdown");

        TestScene bounds;
        auto tree = bounds.SpawnActor<Actor>(Point(15, 100));
        auto player = bounds.SpawnActor<Actor>(Point(15, 12));
        tree->SetCullMargin(0);
        player->SetCullMargin(0);
        bounds.BeginActors();
        const auto identity = [](Point p) { return p; };
        const auto visible = [&] { return SceneSpatialTestAccess::Select(bounds, 32, 32, identity, identity); };
        const std::vector<std::uint64_t> playerOnly{player->GetActorId()};
        Require(visible() == playerOnly, "Offscreen tree selected");

        // The canopy overlaps the screen even though the trunk is several cells away.
        tree->SetRenderBounds({-4, -90}, {4, 5});
        Require(visible() == std::vector<std::uint64_t>{player->GetActorId(), tree->GetActorId()},
                "Visible canopy dropped from the spatial index");
        tree->SetRenderDepthOffset({0, -90});
        Require(visible() == std::vector<std::uint64_t>{tree->GetActorId(), player->GetActorId()},
                "Depth anchor did not change drawing order");
        tree->SetRenderBounds({-4, -5}, {4, 90});
        Require(visible() == playerOnly, "Bounds with the same margin kept stale visibility");
        bounds.ShutdownActors();

        TestScene sparse;
        sparse.SpawnActor<Actor>(Point(0, 0));
        for (int i = 0; i < 2500; ++i)
            sparse.SpawnActor<Actor>(Point(100 + i % 50 * 4.f, 100 + i / 50 * 4.f));
        sparse.BeginActors();
        Check(sparse, {}, 1280, 800, true);
        Check(sparse, {}, 1280, 800, true);
        sparse.ShutdownActors();
        Require(SceneSpatialTestAccess::Empty(sparse), "Stale sparse index after shutdown");
        std::cout << "PASS: visibility/order parity, hierarchy lifecycle, settings, camera/resize, sparse "
                     "candidates\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
