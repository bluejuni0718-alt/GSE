#include "stdafx.h"
#include "Renderer.h"
#include "Dependencies/freeglut.h"

#include <fstream>
#include <sstream>
#include <iostream>
#include <cmath>
#include <cstddef>
#include <algorithm>
#include <cstring>
#include <initializer_list>

namespace
{
    std::string ReadShader(const wchar_t* name)
    {
        wchar_t exe[32768] = {};
        GetModuleFileNameW(NULL, exe, 32768);
        std::wstring folder(exe);
        folder = folder.substr(0, folder.find_last_of(L"/\\") + 1);
        const std::wstring candidates[] = {folder + L"Shaders/" + name,
                                           std::wstring(L"Shaders/") + name,
                                           std::wstring(L"SimpleGame/Shaders/") + name};

        for (const auto& path : candidates)
        {
            std::ifstream file(path.c_str(), std::ios::binary);

            if (file)
            {
                std::ostringstream s;
                s << file.rdbuf();
                return s.str();
            }
        }

        MessageBoxW(NULL,
                    L"셰이더 파일이 없습니다. 빌드 후 실행 파일 옆 Shaders 폴더를 확인하세요.",
                    L"산그늘 - 초기화 오류",
                    MB_ICONERROR);
        return {};
    }

    GLuint Shader(GLenum type, const std::string& source)
    {
        if (source.empty())
            return 0;

        GLuint shader = glCreateShader(type);

        if (!shader)
            return 0;

        const char* p = source.c_str();
        glShaderSource(shader, 1, &p, NULL);
        glCompileShader(shader);
        GLint ok = 0;
        glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);

        if (!ok)
        {
            char log[2048] = {};
            glGetShaderInfoLog(shader, 2048, NULL, log);
            std::cerr << log << '\n';
            glDeleteShader(shader);
            return 0;
        }

        return shader;
    }

    GLuint Texture(int w, int h, const unsigned char* rgba, bool smooth = true)
    {
        GLuint texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        return texture;
    }

    // GDI is used only to rasterize CPU-side font/sprite atlases. OpenGL draws everything.
    struct Canvas
    {
        HDC dc = nullptr;
        HBITMAP bitmap = nullptr;
        HGDIOBJ old = nullptr;
        unsigned char* bits = nullptr;
        int width, height;

        Canvas(int w, int h) : width(w), height(h)
        {
            dc = CreateCompatibleDC(NULL);

            if (!dc)
                return;

            BITMAPINFO info = {};
            info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth = w;
            info.bmiHeader.biHeight = -h;
            info.bmiHeader.biPlanes = 1;
            info.bmiHeader.biBitCount = 32;
            info.bmiHeader.biCompression = BI_RGB;
            bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), NULL, 0);

            if (bitmap)
            {
                old = SelectObject(dc, bitmap);
                std::memset(bits, 0, size_t(w) * h * 4);
            }
        }

        ~Canvas()
        {
            if (old)
                SelectObject(dc, old);

            if (bitmap)
                DeleteObject(bitmap);

            if (dc)
                DeleteDC(dc);
        }

        void Rect(int x, int y, int w, int h, COLORREF c)
        {
            HBRUSH brush = CreateSolidBrush(c);
            RECT rect = {x, y, x + w, y + h};
            FillRect(dc, &rect, brush);
            DeleteObject(brush);
        }

        void Oval(int x, int y, int w, int h, COLORREF c)
        {
            HBRUSH brush = CreateSolidBrush(c);
            HGDIOBJ b = SelectObject(dc, brush), p = SelectObject(dc, GetStockObject(NULL_PEN));
            ::Ellipse(dc, x, y, x + w, y + h);
            SelectObject(dc, p);
            SelectObject(dc, b);
            DeleteObject(brush);
        }

        void Poly(std::initializer_list<POINT> points, COLORREF c)
        {
            HBRUSH brush = CreateSolidBrush(c);
            HGDIOBJ b = SelectObject(dc, brush), p = SelectObject(dc, GetStockObject(NULL_PEN));
            std::vector<POINT> data(points);
            Polygon(dc, data.data(), int(data.size()));
            SelectObject(dc, p);
            SelectObject(dc, b);
            DeleteObject(brush);
        }

        std::vector<unsigned char> Pixels(bool font = false)
        {
            GdiFlush();
            std::vector<unsigned char> out(size_t(width) * height * 4);

            for (size_t i = 0; i < out.size(); i += 4)
            {
                unsigned char coverage = std::max(bits[i], std::max(bits[i + 1], bits[i + 2]));
                out[i] = font ? 255 : bits[i + 2];
                out[i + 1] = font ? 255 : bits[i + 1];
                out[i + 2] = font ? 255 : bits[i];
                out[i + 3] = font ? coverage : (coverage ? 255 : 0);
            }

            return out;
        }
    };
}

Renderer::Renderer(int w, int h)
{
    Resize(w, h);
    GLuint vs = Shader(GL_VERTEX_SHADER, ReadShader(L"SolidRect.vs")),
           fs = Shader(GL_FRAGMENT_SHADER, ReadShader(L"SolidRect.fs"));

    if (!vs || !fs)
    {
        if (vs)
            glDeleteShader(vs);

        if (fs)
            glDeleteShader(fs);
        return;
    }

    program = glCreateProgram();
    glAttachShader(program, vs);
    glAttachShader(program, fs);
    glLinkProgram(program);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);

    if (!ok)
    {
        char log[2048] = {};
        glGetProgramInfoLog(program, 2048, NULL, log);
        std::cerr << log << '\n';
        glDeleteProgram(program);
        program = 0;
        return;
    }

    viewport = glGetUniformLocation(program, "u_Viewport");
    glUseProgram(program);
    glUniform1i(glGetUniformLocation(program, "u_Texture"), 0);
    glUseProgram(0);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);

    for (int i = 0; i < 4; ++i)
        glEnableVertexAttribArray(i);
    glVertexAttribPointer(
        0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, x)));
    glVertexAttribPointer(
        1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, r)));
    glVertexAttribPointer(
        2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, u)));
    glVertexAttribPointer(
        3, 1, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, material)));
    glBindVertexArray(0);
    vertices.reserve(100000);
    unsigned char pixel[] = {255, 255, 255, 255};
    white = Texture(1, 1, pixel);
    CreateMaterials();
    CreatePeople();
    activeTexture = white;
}

Renderer::~Renderer()
{
    for (auto& entry : labels)
        glDeleteTextures(1, &entry.second.texture);

    for (GLuint t : {white, materials, people})
        if (t)
            glDeleteTextures(1, &t);

    if (vbo)
        glDeleteBuffers(1, &vbo);

    if (vao)
        glDeleteVertexArrays(1, &vao);

    if (program)
        glDeleteProgram(program);
}

void Renderer::Resize(int w, int h)
{
    width = std::max(1, w);
    height = std::max(1, h);
    glViewport(0, 0, width, height);
}

void Renderer::Begin(Color c)
{
    vertices.clear();
    activeTexture = white;
    glClearColor(c.r, c.g, c.b, c.a);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::Flush()
{
    if (vertices.empty())
        return;

    glUseProgram(program);
    glUniform2f(viewport, float(width), float(height));
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, activeTexture);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(vertices.size()));
    vertices.clear();
    glBindVertexArray(0);
    glUseProgram(0);
}

void Renderer::UseTexture(GLuint texture)
{
    if (activeTexture != texture)
    {
        Flush();
        activeTexture = texture;
    }
}

void Renderer::Triangle(Point a, Point b, Point c, Color color)
{
    UseTexture(white);

    for (Point p : {a, b, c})
        vertices.push_back({p.x, p.y, color.r, color.g, color.b, color.a, 0, 0, -1});
}

void Renderer::Quad(Point a, Point b, Point c, Point d, Color color)
{
    Triangle(a, b, c, color);
    Triangle(a, c, d, color);
}

void Renderer::Rect(float x, float y, float w, float h, Color c)
{
    Quad({x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}, c);
}

void Renderer::Ellipse(Point p, float rx, float ry, Color c)
{
    for (int i = 0; i < 24; ++i)
    {
        float a = i * 6.2831853f / 24, b = (i + 1) * 6.2831853f / 24;
        Triangle(p,
                 p + Point(std::cos(a) * rx, std::sin(a) * ry),
                 p + Point(std::cos(b) * rx, std::sin(b) * ry),
                 c);
    }
}

void Renderer::Line(Point a, Point b, float w, Color c)
{
    Point d = b - a;
    float n = std::sqrt(d.x * d.x + d.y * d.y);

    if (n < .001f)
        return;

    Point v(-d.y * w / (2 * n), d.x * w / (2 * n));
    Quad(a + v, b + v, b - v, a - v, c);
}

void Renderer::ImageQuad(
    Point a, Point b, Point c, Point d, GLuint texture, Point uv0, Point uv1, Color tint, float material)
{
    UseTexture(texture);
    auto add = [&](Point p, Point uv)
    {
        vertices.push_back({p.x, p.y, tint.r, tint.g, tint.b, tint.a, uv.x, uv.y, material});
    };
    add(a, uv0);
    add(b, {uv1.x, uv0.y});
    add(c, uv1);
    add(a, uv0);
    add(c, uv1);
    add(d, {uv0.x, uv1.y});
}

void Renderer::MaterialQuad(Point a, Point b, Point c, Point d, Material m, float u, float v, Color tint)
{
    ImageQuad(a, b, c, d, materials, {0, 0}, {u, v}, tint, float(m));
}

void Renderer::Person(Point p, int style, int direction, int frame, Color tint)
{
    style = std::max(0, std::min(6, style));
    direction = std::max(0, std::min(3, direction));
    frame = std::max(0, std::min(7, frame));

    // 64x96 cells, 8 poses, 4 directions, 7 clothing styles. Feet remain anchored.
    float row = float(style * 4 + direction);
    ImageQuad(p + Point(-32, -88),
              p + Point(32, -88),
              p + Point(32, 8),
              p + Point(-32, 8),
              people,
              {frame / 8.f, row / 28.f},
              {(frame + 1) / 8.f, (row + 1) / 28.f},
              tint);
}

void Renderer::Text(float x, float y, const std::wstring& text, Color color, bool large)
{
    if (text.empty())
        return;

    auto key = std::make_pair(text, large);
    auto found = labels.find(key);

    if (found == labels.end())
    {
        Flush();

        // Bound the cache: counters/time strings must not accumulate textures forever.

        if (labels.size() >= 256)
        {
            for (auto& entry : labels)
                glDeleteTextures(1, &entry.second.texture);
            labels.clear();
        }

        HDC measure = CreateCompatibleDC(NULL);

        if (!measure)
            return;

        HFONT font = CreateFontW(large ? -22 : -16,
                                 0,
                                 0,
                                 0,
                                 large ? FW_BOLD : FW_NORMAL,
                                 FALSE,
                                 FALSE,
                                 FALSE,
                                 DEFAULT_CHARSET,
                                 OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS,
                                 ANTIALIASED_QUALITY,
                                 DEFAULT_PITCH,
                                 L"Malgun Gothic");

        if (!font)
        {
            DeleteDC(measure);
            return;
        }

        HGDIOBJ old = SelectObject(measure, font);
        SIZE size = {};
        GetTextExtentPoint32W(measure, text.c_str(), int(text.size()), &size);
        SelectObject(measure, old);
        DeleteDC(measure);
        Canvas canvas(std::max(1, int(size.cx) + 4), std::max(1, int(size.cy) + 4));

        if (!canvas.bits)
        {
            DeleteObject(font);
            return;
        }

        old = SelectObject(canvas.dc, font);
        SetTextColor(canvas.dc, RGB(255, 255, 255));
        SetBkColor(canvas.dc, RGB(0, 0, 0));
        TextOutW(canvas.dc, 2, 1, text.c_str(), int(text.size()));
        SelectObject(canvas.dc, old);
        DeleteObject(font);
        auto pixels = canvas.Pixels(true);
        Label label = {Texture(canvas.width, canvas.height, pixels.data()), canvas.width, canvas.height};
        found = labels.emplace(key, label).first;
    }

    const Label& label = found->second;
    ImageQuad({x, y},
              {x + label.width, y},
              {x + label.width, y + label.height},
              {x, y + label.height},
              label.texture,
              {0, 0},
              {1, 1},
              color);
}

void Renderer::DrawSolidRect(
    float x, float y, float, float s, float red, float green, float blue, float alpha)
{
    Rect(width * .5f + x - s * .5f, height * .5f - y - s * .5f, s, s, Color(red, green, blue, alpha));
}

void Renderer::CreateMaterials()
{
    const int n = 64;
    std::vector<unsigned char> pixels(n * n * 6 * 4);
    unsigned seed = 711;

    for (int m = 0; m < 6; ++m)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
            {
                seed = seed * 1664525u + 1013904223u;
                float noise = float(seed % 1000) / 1000.f - .5f;
                float red = 0, green = 0, blue = 0;

                if (m == Grass)
                {
                    float blade = ((x * 7 + y * 13) % 31 < 2) ? .08f : 0;
                    red = .16f + noise * .06f + blade;
                    green = .25f + noise * .08f + blade;
                    blue = .18f + noise * .05f;
                }

                if (m == Dirt)
                {
                    float gravel = (seed % 67 < 3) ? .12f : 0;
                    red = .39f + noise * .09f + gravel;
                    green = .33f + noise * .08f + gravel;
                    blue = .23f + noise * .07f + gravel;
                }

                if (m == Stone)
                {
                    bool mortar = y % 16 < 2 || (x + ((y / 16) % 2) * 16) % 32 < 2;
                    float b = mortar ? .19f : .39f + noise * .07f;
                    red = b;
                    green = b * 1.04f;
                    blue = b * .96f;
                }

                if (m == Wood)
                {
                    float grain = std::sin(x * .65f + std::sin(y * .16f) * 2) * .04f;
                    float seam = x % 16 == 0 ? -.11f : 0;
                    red = .43f + grain + noise * .035f + seam;
                    green = .27f + grain + seam;
                    blue = .14f + grain * .5f + seam * .5f;
                }

                if (m == Roof)
                {
                    float curve = std::sin((x % 12) / 12.f * 3.14159f) * .13f;
                    float seam = y % 18 < 2 ? -.07f : 0;
                    red = .15f + curve + seam + noise * .02f;
                    green = .20f + curve + seam;
                    blue = .23f + curve + seam;
                }

                if (m == Plaster)
                {
                    float crack = (x * 3 + y * 17) % 127 == 0 ? -.13f : 0;
                    red = .73f + noise * .06f + crack;
                    green = .67f + noise * .05f + crack;
                    blue = .52f + noise * .05f + crack;
                }

                size_t i = (y * n * 6 + m * n + x) * 4;
                pixels[i] = static_cast<unsigned char>(std::max(0.f, std::min(1.f, red)) * 255);
                pixels[i + 1] = static_cast<unsigned char>(std::max(0.f, std::min(1.f, green)) * 255);
                pixels[i + 2] = static_cast<unsigned char>(std::max(0.f, std::min(1.f, blue)) * 255);
                pixels[i + 3] = 255;
            }

    materials = Texture(n * 6, n, pixels.data());
}

void Renderer::CreatePeople()
{
    Canvas sheet(64 * 8, 96 * 4 * 7);

    if (!sheet.bits)
        return;

    const COLORREF robes[] = {RGB(178, 199, 186),
                              RGB(162, 127, 76),
                              RGB(111, 147, 124),
                              RGB(118, 102, 84),
                              RGB(146, 108, 130),
                              RGB(54, 68, 85),
                              RGB(78, 62, 65)};

    for (int style = 0; style < 7; ++style)
        for (int dir = 0; dir < 4; ++dir)
            for (int frame = 0; frame < 8; ++frame)
            {
                int ox = frame * 64, oy = (style * 4 + dir) * 96;
                int step = (frame >= 1 && frame <= 6) ? int(std::sin((frame - 1) * 6.2831853f / 6) * 4) : 0;
                int bounce = std::abs(step) / 3;
                int side = dir == 2 ? -1 : dir == 3 ? 1 : 0;
                auto rect = [&](int x, int y, int w, int h, COLORREF c)
                {
                    sheet.Rect(ox + x, oy + y, w, h, c);
                };
                auto oval = [&](int x, int y, int w, int h, COLORREF c)
                {
                    sheet.Oval(ox + x, oy + y, w, h, c);
                };
                auto poly = [&](std::initializer_list<POINT> pts, COLORREF c)
                {
                    std::vector<POINT> p(pts);

                    for (auto& v : p)
                    {
                        v.x += ox;
                        v.y += oy;
                    }

                    HBRUSH br = CreateSolidBrush(c);
                    auto b = SelectObject(sheet.dc, br);
                    auto pen = SelectObject(sheet.dc, GetStockObject(NULL_PEN));
                    Polygon(sheet.dc, p.data(), int(p.size()));
                    SelectObject(sheet.dc, pen);
                    SelectObject(sheet.dc, b);
                    DeleteObject(br);
                };
                COLORREF ink = RGB(22, 29, 30), cloth = robes[style],
                         skin = style >= 5 ? RGB(101, 124, 124) : RGB(202, 167, 126);
                rect(23, 68 + step, 7, 13, RGB(78, 89, 83));
                rect(34, 68 - step, 7, 13, RGB(94, 103, 93));
                oval(21, 77 + step, 11, 6, ink);
                oval(33, 77 - step, 12, 6, ink);
                poly({{22, 38 - bounce}, {42, 38 - bounce}, {49, 72}, {17, 72}}, ink);
                poly({{23, 39 - bounce}, {40, 39 - bounce}, {45, 69}, {21, 69}}, cloth);
                poly({{25, 40 - bounce}, {31, 43 - bounce}, {27, 67}, {24, 68}}, RGB(204, 205, 174));
                poly({{32, 44 - bounce}, {37, 40 - bounce}, {40, 69}, {32, 68}},
                     style >= 5 ? RGB(59, 75, 84) : RGB(135, 155, 143));
                int arm = frame == 7 ? 10 : step;
                poly({{22, 40 - bounce}, {15, 46 + arm}, {15, 58 + arm}, {22, 56 + arm}, {28, 43 - bounce}},
                     cloth);
                poly({{40, 40 - bounce}, {47, 45 - arm}, {49, 56 - arm}, {42, 59 - arm}, {35, 43 - bounce}},
                     cloth);
                oval(15, 55 + arm, 6, 7, skin);
                oval(43, 55 - arm, 6, 7, skin);
                rect(22, 54 - bounce, 21, 4, RGB(45, 65, 65));
                rect(32, 57 - bounce, 3, 10, RGB(63, 84, 80));
                oval(23 + side * 3, 19 - bounce, 18, 22, ink);
                oval(25 + side * 3, 22 - bounce, 14, 17, skin);

                if (dir != 1)
                {
                    rect(28 + side * 4, 29 - bounce, 2, 2, ink);

                    if (!side)
                        rect(35, 29 - bounce, 2, 2, ink);
                    rect(31 + side * 5, 34 - bounce, 3, 1, RGB(120, 81, 65));
                }
                else
                    oval(24, 20 - bounce, 17, 17, ink);

                if (style == 0)
                { // Gat, coat collar, sword, talisman pouch.
                    rect(35, 59, 6, 8, RGB(185, 146, 71));
                    rect(37, 60, 2, 4, RGB(124, 51, 36));
                    oval(10, 20 - bounce, 44, 7, ink);
                    rect(23, 6 - bounce, 18, 15, ink);
                    rect(25, 7 - bounce, 3, 12, RGB(49, 64, 67));
                    rect(20, 28 - bounce, 1, 14, RGB(55, 65, 63));
                    rect(43, 28 - bounce, 1, 14, RGB(55, 65, 63));

                    if (frame == 7)
                    {
                        poly({{47, 46}, {62, 28}, {62, 35}, {49, 51}}, RGB(216, 226, 220));
                        rect(44, 46, 7, 3, RGB(164, 124, 55));
                    }
                    else
                    {
                        poly({{44, 55}, {47, 32}, {49, 33}, {47, 57}}, RGB(183, 200, 195));
                        rect(43, 52, 7, 3, RGB(157, 119, 56));
                    }
                }
                else if (style == 1 || style == 3)
                {
                    oval(13, 20 - bounce, 39, 6, RGB(153, 122, 65));
                    poly({{13, 22 - bounce}, {32, 7 - bounce}, {52, 22 - bounce}}, RGB(190, 157, 87));

                    for (int j = 0; j < 5; ++j)
                        rect(20 + j * 5, 19 - bounce, 1, 4, RGB(121, 95, 53));
                }
                else if (style == 2)
                {
                    oval(25, 14 - bounce, 15, 10, ink);
                    rect(19, 19 - bounce, 28, 3, RGB(168, 67, 53));
                }
                else if (style == 4)
                {
                    rect(22, 14 - bounce, 21, 10, RGB(84, 70, 69));
                    rect(25, 9 - bounce, 14, 8, RGB(98, 82, 78));
                }
                else
                {
                    rect(27, 29 - bounce, 3, 3, RGB(99, 240, 189));
                    rect(35, 29 - bounce, 3, 3, RGB(99, 240, 189));
                }
            }

    auto rgba = sheet.Pixels();
    people = Texture(sheet.width, sheet.height, rgba.data(), false);
}
