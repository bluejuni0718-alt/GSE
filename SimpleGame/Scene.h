#pragma once
#include "Actor.h"

#include <algorithm>
#include <memory>
#include <type_traits>
#include <vector>
#include <stdexcept>
#include <array>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

class Scene
{
public:
    Scene() = default;
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;
    virtual ~Scene();

    virtual void Update(float dt) = 0;
    virtual void Draw() = 0;
    virtual void Key(unsigned char key, bool down) = 0;
    virtual void Mouse(int x, int y, bool attack = false) = 0;
    virtual void ClearInput() = 0;

    template <class T = Actor, class... Args> std::shared_ptr<T> SpawnActor(Args&&... args)
    {
        static_assert(std::is_base_of<Actor, T>::value, "SpawnActor requires an Actor subclass");
        if (shuttingDown)
            return {};
        auto actor = std::make_shared<T>(std::forward<Args>(args)...);
        actor->id = nextId++;
        actor->scene = this;
        actors.push_back(actor);
        pendingBegin.push_back(actor);
        hierarchyDirty = true;
        ++tickRevision;
        NotifyTransformChanged(*actor);
        return actor;
    }

    std::vector<std::shared_ptr<Actor>> GetActors() const
    {
        return actors;
    }

    std::uint64_t GetObstacleRevision() const
    {
        return obstacleRevision;
    }

    std::vector<std::shared_ptr<Actor>> GetRootActors() const;
    std::vector<std::shared_ptr<Actor>> GetActorsInHierarchy() const;

protected:
    void TickActors(float dt);

    void BeginActors()
    {
        BeginPending();
    }

    // project/unproject must be inverse affine transforms on the world ground plane.
    void DrawActors(Renderer& renderer,
                    const std::function<Point(Point)>& project,
                    const std::function<Point(Point)>& unproject);
    void CollectDestroyedActors();
    void ShutdownActors();

private:
    friend class Actor;
    friend struct SceneSpatialTestAccess;
    void InvalidateHierarchy();
    void NotifyTransformChanged(const Actor& actor);
    void MarkRenderDirty(const Actor& actor);
    void RemoveSpatialActor(const Actor* actor);
    void SynchronizeRenderIndex();
    void CollectRenderEntries(int width,
                              int height,
                              const std::function<Point(Point)>& project,
                              const std::function<Point(Point)>& unproject);
    const std::vector<std::shared_ptr<Actor>>& Hierarchy() const;
    mutable bool hierarchyDirty = true;
    mutable std::vector<std::shared_ptr<Actor>> hierarchyCache;
    mutable std::vector<std::shared_ptr<Actor>> hierarchyPending;
    std::array<std::vector<std::shared_ptr<Actor>>, size_t(ActorTickGroup::Count)> tickBuckets;
    std::vector<std::shared_ptr<Actor>> tickSnapshot;
    std::uint64_t obstacleRevision = 1, tickRevision = 0;
    bool destroyRequested = false;

    struct RenderEntry
    {
        std::shared_ptr<Actor> actor;
        ActorLayer layer;
        float depth;
        size_t order;
    };

    using RenderCell = std::pair<int, int>;

    struct SpatialEntry
    {
        Point world;
        RenderCell cell;
        float margin;
        bool unbounded;
    };

    static RenderCell CellFor(Point world);
    std::map<RenderCell, std::unordered_set<const Actor*>> renderCells;
    std::unordered_map<const Actor*, SpatialEntry> spatialEntries;
    std::unordered_set<const Actor*> renderDirty, unboundedActors;
    std::multiset<float> renderMargins;
    std::vector<RenderEntry> renderEntries;

    std::vector<std::shared_ptr<Actor>> actors;
    std::vector<std::shared_ptr<Actor>> pendingBegin;
    std::uint64_t nextId = 1, tickFrame = 0;
    bool shuttingDown = false;
    void BeginPending();
    void ReleaseDestroyedActors();
};

// Typed references into the scene's actors. Objects stay at stable addresses even
// when the scene or this list grows. Destroy() stops dispatch immediately;
// RemoveDestroyed() releases the list's remaining ownership after a tick.
template <class T> class ActorList
{
public:
    explicit ActorList(Scene& owner) : scene(owner)
    {
    }

    ActorList(const ActorList&) = delete;
    ActorList& operator=(const ActorList&) = delete;

    template <class... Args> T& emplace_back(Args&&... args)
    {
        auto actor = scene.SpawnActor<T>(std::forward<Args>(args)...);
        if (!actor)
            throw std::logic_error("Cannot spawn an actor after scene shutdown");
        entries.push_back(actor);
        if (initialize)
            initialize(*actor);
        return *actor;
    }

    void SetInitializer(std::function<void(T&)> function)
    {
        initialize = std::move(function);
    }

    size_t size() const
    {
        return entries.size();
    }

    T& operator[](size_t index)
    {
        return *entries[index];
    }

    const T& operator[](size_t index) const
    {
        return *entries[index];
    }

    void clear()
    {
        for (auto& actor : entries)
            actor->Destroy();
        entries.clear();
    }

    void RemoveDestroyed()
    {
        entries.erase(std::remove_if(entries.begin(),
                                     entries.end(),
                                     [](const std::shared_ptr<T>& actor)
                                     {
                                         return actor->IsPendingDestroy();
                                     }),
                      entries.end());
    }

    template <class BaseIterator, class Value> class Iterator
    {
    public:
        explicit Iterator(BaseIterator value) : current(value)
        {
        }

        Value& operator*() const
        {
            return **current;
        }

        Iterator& operator++()
        {
            ++current;
            return *this;
        }

        bool operator!=(const Iterator& other) const
        {
            return current != other.current;
        }

    private:
        BaseIterator current;
    };

    auto begin()
    {
        return Iterator<typename std::vector<std::shared_ptr<T>>::iterator, T>(entries.begin());
    }

    auto end()
    {
        return Iterator<typename std::vector<std::shared_ptr<T>>::iterator, T>(entries.end());
    }

    auto begin() const
    {
        return Iterator<typename std::vector<std::shared_ptr<T>>::const_iterator, const T>(entries.begin());
    }

    auto end() const
    {
        return Iterator<typename std::vector<std::shared_ptr<T>>::const_iterator, const T>(entries.end());
    }

private:
    Scene& scene;
    std::vector<std::shared_ptr<T>> entries;
    std::function<void(T&)> initialize;
};
