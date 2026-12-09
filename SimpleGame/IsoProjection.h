#pragma once
#include "Renderer.h"

namespace IsoProjection
{
    constexpr float TileHalfWidth = 36.f;
    constexpr float TileHalfHeight = 18.f;

    inline Point ProjectGround(Point world)
    {
        return {(world.x - world.y) * TileHalfWidth, (world.x + world.y) * TileHalfHeight};
    }

    inline Point UnprojectGround(Point screen)
    {
        const float x = screen.x / (2 * TileHalfWidth);
        const float y = screen.y / (2 * TileHalfHeight);
        return {x + y, y - x};
    }

    inline Point Project(Point world, Point camera, Point screenAnchor, float height)
    {
        const Point screen = screenAnchor + ProjectGround(world - camera);
        return {screen.x, screen.y - height};
    }

    // Chunk bounds contain tile centers from (x0, y0) through (x1 - 1, y1 - 1).
    inline bool IsChunkVisible(int x0, int y0, int x1, int y1, Point origin, int width, int height,
                               float margin = 0)
    {
        const Point center = origin + ProjectGround({(x0 + x1 - 1) * .5f, (y0 + y1 - 1) * .5f});
        const float span = (x1 - x0 + y1 - y0) * .5f;
        const float radiusX = span * TileHalfWidth;
        const float radiusY = span * TileHalfHeight;
        return center.x + radiusX >= -margin && center.x - radiusX <= width + margin &&
               center.y + radiusY >= -margin && center.y - radiusY <= height + margin;
    }
}
