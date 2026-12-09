#pragma once
#include "Renderer.h"

#include <functional>
#include <string>
#include <utility>
#include <cstdint>
#include <memory>
#include <vector>

enum class ActorLayer
{
    Terrain,
    World,
    Effects,
    Screen,
    Hud
};

enum class ActorTickGroup
{
    Player,
    Wildlife,
    Enemy,
    Projectile,
    Item,
    Count
};

class Scene;

enum class AttachmentRule
{
    KeepWorld,
    KeepRelative
};

// A placed object has one stable identity and one authoritative scene position.
// Composite geometry (a tree's trunk/leaves, for example) belongs to its actor.
class Actor : public std::enable_shared_from_this<Actor>
{
public:
    explicit Actor(Point location = {}, std::string actorName = "Actor")
        : name(std::move(actorName)), relativeLocation(location)
    {
    }

    virtual ~Actor() = default;
    Actor(const Actor&) = delete;
    Actor& operator=(const Actor&) = delete;

    ActorLayer GetRenderLayer() const
    {
        return layer;
    }

    float GetCullMargin() const
    {
        return cullMargin;
    }

    bool IsAlwaysVisible() const
    {
        return alwaysVisible;
    }

    void SetRenderLayer(ActorLayer value);
    void SetCullMargin(float pixels);
    // Pixel offsets from the projected actor location to the corners of its drawing.
    void SetRenderBounds(Point minOffset, Point maxOffset);
    // World offset from the actor location to the point used for depth sorting.
    void SetRenderDepthOffset(Point offset);
    void SetAlwaysVisible(bool enabled);

    ActorTickGroup GetTickGroup() const
    {
        return tickGroup;
    }

    void SetTickGroup(ActorTickGroup group);

    bool BlocksMovement() const
    {
        return blocksMovement;
    }

    void SetBlocksMovement(bool enabled);

    Point GetActorLocation() const;
    void SetActorLocation(Point location);

    Point GetRelativeLocation() const
    {
        return relativeLocation;
    }

    void SetRelativeLocation(Point location);

    std::shared_ptr<Actor> GetParent() const
    {
        return parent.lock();
    }

    std::vector<std::shared_ptr<Actor>> GetChildren() const;
    bool AttachTo(const std::shared_ptr<Actor>& newParent, AttachmentRule rule = AttachmentRule::KeepWorld);
    bool DetachFromParent(AttachmentRule rule = AttachmentRule::KeepWorld);

    void SetActorActive(bool enabled)
    {
        active = enabled;
    }

    bool IsActiveInHierarchy() const;

    const std::string& GetName() const
    {
        return name;
    }

    std::uint64_t GetActorId() const
    {
        return id;
    }

    Scene* GetScene() const
    {
        return scene;
    }

    void SetActorHidden(bool hidden)
    {
        visible = !hidden;
    }

    void SetActorTickEnabled(bool enabled);

    bool IsTickEnabled() const
    {
        return tickEnabled && IsActiveInHierarchy();
    }

    bool IsPendingDestroy() const
    {
        return pendingDestroy;
    }

    void Destroy();

    virtual void BeginPlay()
    {
    }

    virtual void EndPlay()
    {
    }

    virtual bool IsVisible() const;

    virtual void Tick(float dt)
    {
        if (IsTickEnabled() && tickFunction)
            tickFunction(dt);
    }

    virtual void Draw(Renderer& renderer) const
    {
        if (IsVisible() && drawFunction)
            drawFunction(renderer);
    }

    virtual void DrawGround(Renderer& renderer) const
    {
        if (IsVisible() && groundFunction)
            groundFunction(renderer);
    }

    virtual void DrawOverlay(Renderer& renderer) const
    {
        if (IsVisible() && overlayFunction)
            overlayFunction(renderer);
    }

    // Existing level rules can be bound here; specialized actors may override the virtual hooks.
    void SetTickFunction(std::function<void(float)> function)
    {
        tickFunction = std::move(function);
        SetActorTickEnabled(true);
    }

    void SetDrawFunction(std::function<void(Renderer&)> function)
    {
        drawFunction = std::move(function);
    }

    void SetGroundFunction(std::function<void(Renderer&)> function)
    {
        groundFunction = std::move(function);
    }

    void SetOverlayFunction(std::function<void(Renderer&)> function)
    {
        overlayFunction = std::move(function);
    }

private:
    friend class Scene;
    ActorLayer layer = ActorLayer::World;
    float cullMargin = 240;
    Point renderMinOffset{-240, -240};
    Point renderMaxOffset{240, 240};
    Point renderDepthOffset;
    bool alwaysVisible = false;
    size_t renderOrder = 0;
    std::string name;
    Scene* scene = nullptr;
    Point relativeLocation;
    bool blocksMovement = false;
    ActorTickGroup tickGroup = ActorTickGroup::Enemy;
    std::weak_ptr<Actor> parent;
    std::vector<std::weak_ptr<Actor>> children;
    bool active = true;
    void PruneChildren();
    std::uint64_t id = 0, lastTickFrame = 0;
    bool visible = true, tickEnabled = false, pendingDestroy = false, begunPlay = false, endedPlay = false;
    std::function<void(float)> tickFunction;
    std::function<void(Renderer&)> drawFunction, groundFunction, overlayFunction;
};
