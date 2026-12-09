#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Dependencies/glew.h"

#include <vector>
#include <string>
#include <map>
#include <cstdint>
#include <array>
#include <functional>

struct Point
{
    float x, y;

    Point(float px = 0, float py = 0) : x(px), y(py)
    {
    }

    Point operator+(Point p) const
    {
        return {x + p.x, y + p.y};
    }

    Point operator-(Point p) const
    {
        return {x - p.x, y - p.y};
    }

    Point operator*(float s) const
    {
        return {x * s, y * s};
    }
};

struct Color
{
    float r, g, b, a;

    Color(float red, float green, float blue, float alpha = 1) : r(red), g(green), b(blue), a(alpha)
    {
    }
};

class Renderer
{
public:
    enum Material
    {
        Grass,
        Dirt,
        Stone,
        Wood,
        Roof,
        Plaster
    };

    Renderer(int width, int height);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    bool IsInitialized() const
    {
        return program && vao && vbo && white && materials && people && scenery;
    }

    void Resize(int width, int height);
    void Begin(Color background, float time = 0);
    void Flush();
    void BeginGpuProfile();
    void EndGpuProfile();

    // Builder emits fixed projected coordinates, independent of camera/viewport.
    void BeginCachedGeometryPass(Point offset);
    void DrawCachedGeometry(const void* map, int x, int y, bool visible, const std::function<void()>& builder);
    bool CanPrepareCachedGeometry() const;
    void EndCachedGeometryPass();
    void InvalidateCachedGeometry(const void* map, int x, int y);
    void ClearCachedGeometry(const void* map);

    std::uint64_t GetFrameDrawCalls() const
    {
        return frameDrawCalls;
    }

    void Triangle(Point a, Point b, Point c, Color color);
    void Quad(Point a, Point b, Point c, Point d, Color color);
    void Rect(float x, float y, float w, float h, Color color);
    void Ellipse(Point p, float rx, float ry, Color color);
    void Line(Point a, Point b, float width, Color color);

    void MaterialQuad(Point a,
                      Point b,
                      Point c,
                      Point d,
                      Material material,
                      float repeatX = 1,
                      float repeatY = 1,
                      Color tint = Color(1, 1, 1));

    enum class Effect
    {
        Fire,
        Water
    };

    void Scenery(Point foot, int kind, float scale = 1, Color tint = Color(1, 1, 1));
    void EffectQuad(Point a,
                    Point b,
                    Point c,
                    Point d,
                    Effect effect,
                    Color tint = Color(1, 1, 1),
                    Point uv0 = Point(0, 0),
                    Point uv1 = Point(1, 1));

    enum class Motion
    {
        Idle,
        Walk,
        Attack,
        Run
    };

    bool AnimatedModel(Point foot,
                       const std::string& id,
                       int direction,
                       Motion motion,
                       float phase,
                       float size,
                       Color tint = Color(1, 1, 1));

    // Returns false when the optional baked Blender asset is unavailable.
    bool ModelSprite(
        Point foot, const std::string& id, int direction, float size, Color tint = Color(1, 1, 1));

    void PersonModel(Point foot, const std::string& id, Motion motion, float phase,
                     int animatedDirection, int fallbackDirection, int style, int frame,
                     Color tint = Color(1, 1, 1));
    void Person(Point foot, int style, int direction, int frame, Color tint = Color(1, 1, 1));
    void Text(
        float x, float y, const std::wstring& text, Color color = Color(.9f, .91f, .85f), bool large = false);
    void DrawSolidRect(float x, float y, float z, float size, float r, float g, float b, float a);

    int Width() const
    {
        return width;
    }

    int Height() const
    {
        return height;
    }

private:
    void DrawBasicPerson(Point foot, int style, int direction, int frame, Color tint);

    struct Vertex
    {
        float x, y, r, g, b, a, u, v, material, textureSlot;
    };

    struct Label
    {
        GLuint texture;
        int width, height;
        std::uint64_t lastUse;
    };

    struct StaticBatch
    {
        GLuint vao = 0, buffer = 0;
        GLsizei count = 0;
        std::array<GLuint, 4> textures{};
        int textureCount = 0;
    };

    std::map<const void*, std::map<std::pair<int, int>, std::vector<StaticBatch>>> geometryCache;
    std::vector<StaticBatch>* recordingGeometry = nullptr;
    std::array<GLuint, 4> cachedPassTextures{};
    bool preparedChunk = false, visibleChunkMiss = false;
    GLsizeiptr streamCapacity = 0, streamOffset = 0;
    bool streamNeedsStorage = true;
    std::array<GLuint, 4> batchTextures{};
    int textureCount = 0, activeSlot = 0;
    std::uint64_t textUseSerial = 0;
    std::array<GLuint, 4> gpuQueries{};
    std::array<bool, 4> gpuPending{};
    int activeQuery = -1;
    GLint offsetUniform = -1;

    void ConfigureVertexArray(GLuint array, GLuint buffer);
    void BindBatchTextures(const std::array<GLuint, 4>& textures, int count);

    std::vector<Vertex> vertices;
    std::map<std::pair<std::wstring, bool>, Label> labels;

    GLuint program = 0, vao = 0, vbo = 0, white = 0, materials = 0, people = 0, scenery = 0,
           activeTexture = 0;
    GLint viewport = -1, timeUniform = -1;
    float elapsedTime = 0;
    std::uint64_t frameDrawCalls = 0;
    int width = 1, height = 1;

    void UseTexture(GLuint texture);
    void ImageQuad(Point a,
                   Point b,
                   Point c,
                   Point d,
                   GLuint texture,
                   Point uv0,
                   Point uv1,
                   Color tint,
                   float material = -1);
    void CreateMaterials();
    void CreatePeople();
    void CreateModels();
    void CreateAnimations();
    std::vector<GLuint> animationTextures;
    std::map<std::string, int> animationSlots;
    std::uint64_t animationTextureBytes = 0;
    GLuint modelTexture = 0;
    std::map<std::string, int> modelSlots;
    void CreateScenery();
};
