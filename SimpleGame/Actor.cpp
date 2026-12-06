#include "stdafx.h"
#include "Actor.h"
#include "Scene.h"

#include <algorithm>
#include <cmath>

Point Actor::GetActorLocation() const
{
    Point result = relativeLocation;
    for (auto ancestor = parent.lock(); ancestor; ancestor = ancestor->parent.lock())
        result = result + ancestor->relativeLocation;
    return result;
}

void Actor::SetActorLocation(Point location)
{
    auto owner = parent.lock();
    SetRelativeLocation(owner ? location - owner->GetActorLocation() : location);
}

void Actor::SetRelativeLocation(Point location)
{
    if (relativeLocation.x == location.x && relativeLocation.y == location.y)
        return;
    relativeLocation = location;
    if (scene)
        scene->NotifyTransformChanged(*this);
}

void Actor::SetRenderLayer(ActorLayer value)
{
    if (layer == value)
        return;
    layer = value;
    if (scene)
        scene->MarkRenderDirty(*this);
}

void Actor::SetCullMargin(float pixels)
{
    if (!std::isfinite(pixels))
        return;
    pixels = std::max(0.f, pixels);
    SetRenderBounds({-pixels, -pixels}, {pixels, pixels});
}

void Actor::SetRenderBounds(Point minOffset, Point maxOffset)
{
    if (!std::isfinite(minOffset.x) || !std::isfinite(minOffset.y) ||
        !std::isfinite(maxOffset.x) || !std::isfinite(maxOffset.y) ||
        minOffset.x > maxOffset.x || minOffset.y > maxOffset.y)
        return;

    renderMinOffset = minOffset;
    renderMaxOffset = maxOffset;
    const float margin = std::max({std::abs(minOffset.x), std::abs(minOffset.y),
                                   std::abs(maxOffset.x), std::abs(maxOffset.y)});
    if (cullMargin != margin)
    {
        cullMargin = margin;
        if (scene)
            scene->MarkRenderDirty(*this);
    }
}

void Actor::SetRenderDepthOffset(Point offset)
{
    if (std::isfinite(offset.x) && std::isfinite(offset.y))
        renderDepthOffset = offset;
}

void Actor::SetAlwaysVisible(bool enabled)
{
    if (alwaysVisible == enabled)
        return;
    alwaysVisible = enabled;
    if (scene)
        scene->MarkRenderDirty(*this);
}

void Actor::SetBlocksMovement(bool enabled)
{
    if (blocksMovement == enabled)
        return;
    blocksMovement = enabled;
    if (scene)
        ++scene->obstacleRevision;
}

void Actor::SetActorTickEnabled(bool enabled)
{
    if (tickEnabled == enabled)
        return;
    tickEnabled = enabled;
    if (scene)
        ++scene->tickRevision;
}

void Actor::SetTickGroup(ActorTickGroup group)
{
    if (tickGroup == group)
        return;
    tickGroup = group;
    if (scene)
        ++scene->tickRevision;
}

std::vector<std::shared_ptr<Actor>> Actor::GetChildren() const
{
    std::vector<std::shared_ptr<Actor>> result;
    for (const auto& link : children)
        if (auto child = link.lock())
            if (child->parent.lock().get() == this)
                result.push_back(child);
    return result;
}

void Actor::PruneChildren()
{
    children.erase(std::remove_if(children.begin(),
                                  children.end(),
                                  [this](const std::weak_ptr<Actor>& link)
                                  {
                                      auto child = link.lock();
                                      return !child || child->parent.lock().get() != this;
                                  }),
                   children.end());
}

bool Actor::AttachTo(const std::shared_ptr<Actor>& newParent, AttachmentRule rule)
{
    if (!scene || pendingDestroy)
        return false;
    if (newParent && (newParent.get() == this || newParent->scene != scene || newParent->pendingDestroy))
        return false;

    // A node cannot be attached beneath itself or one of its descendants.
    for (auto ancestor = newParent; ancestor; ancestor = ancestor->parent.lock())
        if (ancestor.get() == this)
            return false;

    auto previous = parent.lock();
    if (previous == newParent)
        return true;

    Point worldLocation = GetActorLocation();
    if (newParent)
        newParent->children.push_back(shared_from_this());
    parent = newParent;
    scene->InvalidateHierarchy();
    scene->NotifyTransformChanged(*this);
    if (previous)
        previous->PruneChildren();

    if (rule == AttachmentRule::KeepWorld)
        SetActorLocation(worldLocation);
    return true;
}

bool Actor::DetachFromParent(AttachmentRule rule)
{
    return AttachTo({}, rule);
}

bool Actor::IsActiveInHierarchy() const
{
    if (!active || pendingDestroy)
        return false;
    for (auto ancestor = parent.lock(); ancestor; ancestor = ancestor->parent.lock())
        if (!ancestor->active || ancestor->pendingDestroy)
            return false;
    return true;
}

bool Actor::IsVisible() const
{
    if (!visible || !IsActiveInHierarchy())
        return false;
    auto owner = parent.lock();
    return !owner || owner->IsVisible();
}

void Actor::Destroy()
{
    if (pendingDestroy)
        return;
    pendingDestroy = true;
    if (scene)
    {
        scene->destroyRequested = true;
        scene->NotifyTransformChanged(*this);
    }
    auto pending = GetChildren();
    while (!pending.empty())
    {
        auto actor = pending.back();
        pending.pop_back();
        if (actor->pendingDestroy)
            continue;
        actor->pendingDestroy = true;
        auto descendants = actor->GetChildren();
        pending.insert(pending.end(), descendants.begin(), descendants.end());
    }
}
