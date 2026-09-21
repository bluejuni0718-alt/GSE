#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Dependencies/glew.h"

#include <vector>
#include <string>
#include <map>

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
    struct Vertex
    {
        float x, y, r, g, b, a, u, v, material;
    };

    struct Label
    {
        GLuint texture;
        int width, height;
    };

    std::vector<Vertex> vertices;
    std::map<std::pair<std::wstring, bool>, Label> labels;

    GLuint program = 0, vao = 0, vbo = 0, white = 0, materials = 0, people = 0, scenery = 0,
           activeTexture = 0;
    GLint viewport = -1, timeUniform = -1;
    float elapsedTime = 0;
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
    void CreateScenery();
};
