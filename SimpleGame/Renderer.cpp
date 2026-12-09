#include "stdafx.h"
#include "Renderer.h"
#include "AssetCache.h"
#include "Profiler.h"
#include <windows.h>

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
    // Override just the Blender-generated cells after loading or generating the base atlas.
    void ApplyWorldProps(std::vector<unsigned char>& atlas)
    {
        constexpr int cell = 224;
        constexpr int pitch = cell * 7 * 4;
        wchar_t executable[32768] = {};
        const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
        if (!length || length >= 32768)
            return;
        std::wstring folder(executable, length);
        folder.resize(folder.find_last_of(L"/\\") + 1);
        const wchar_t* names[] = {L"Pine_A.rgba", L"Rock_1.rgba"};
        std::vector<unsigned char> pixels(cell * cell * 4);
        for (int slot = 0; slot < 2; ++slot)
        {
            const std::wstring file = folder + L"Assets/Scenery/" + names[slot];
            std::ifstream input(file.c_str(), std::ios::binary);
            if (!input.read(reinterpret_cast<char*>(pixels.data()), pixels.size()) ||
                input.peek() != std::char_traits<char>::eof())
                continue;
            for (int row = 0; row < cell; ++row)
                std::memcpy(atlas.data() + row * pitch + slot * cell * 4,
                            pixels.data() + row * cell * 4, cell * 4);
        }
    }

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
    timeUniform = glGetUniformLocation(program, "u_Time");
    glUseProgram(program);
    const GLint textureUnits[] = {0, 1, 2, 3};
    glUniform1iv(glGetUniformLocation(program, "u_Textures[0]"), 4, textureUnits);
    offsetUniform = glGetUniformLocation(program, "u_Offset");
    glUseProgram(0);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    ConfigureVertexArray(vao, vbo);
    glGenQueries(GLsizei(gpuQueries.size()), gpuQueries.data());
    vertices.reserve(100000);
    unsigned char pixel[] = {255, 255, 255, 255};
    white = Texture(1, 1, pixel);
    CreateMaterials();
    CreatePeople();
    CreateScenery();
    CreateModels();
    CreateAnimations();
    activeTexture = white;
}

Renderer::~Renderer()
{
    while (!geometryCache.empty())
        ClearCachedGeometry(geometryCache.begin()->first);
    for (GLuint texture : animationTextures)
        glDeleteTextures(1, &texture);
    glDeleteQueries(GLsizei(gpuQueries.size()), gpuQueries.data());
    for (auto& entry : labels)
        glDeleteTextures(1, &entry.second.texture);

    for (GLuint t : {white, materials, people, scenery, modelTexture})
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

void Renderer::Begin(Color c, float time)
{
    Profiler::Get().Record(ProfileMetric::AnimationTextureBytes, double(animationTextureBytes));
    frameDrawCalls = 0;
    preparedChunk = visibleChunkMiss = false;
    streamOffset = 0;
    streamNeedsStorage = true;
    textureCount = 0;
    vertices.clear();
    elapsedTime = time;
    activeTexture = white;
    glClearColor(c.r, c.g, c.b, c.a);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Renderer::ConfigureVertexArray(GLuint array, GLuint buffer)
{
    glBindVertexArray(array);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    const int sizes[] = {2, 4, 2, 1, 1};
    const size_t offsets[] = {offsetof(Vertex, x),
                              offsetof(Vertex, r),
                              offsetof(Vertex, u),
                              offsetof(Vertex, material),
                              offsetof(Vertex, textureSlot)};
    for (int i = 0; i < 5; ++i)
    {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(
            i, sizes[i], GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsets[i]));
    }
    glBindVertexArray(0);
}

void Renderer::BindBatchTextures(const std::array<GLuint, 4>& textures, int count)
{
    for (int i = 0; i < count; ++i)
    {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, textures[i]);
    }
    glActiveTexture(GL_TEXTURE0);
}

void Renderer::Flush()
{
    if (vertices.empty())
        return;

    const auto bytes = vertices.size() * sizeof(Vertex);
    Profiler::Get().Record(ProfileMetric::UploadBytes, double(bytes));
    if (recordingGeometry)
    {
        StaticBatch batch;
        batch.count = static_cast<GLsizei>(vertices.size());
        batch.textures = batchTextures;
        batch.textureCount = textureCount;
        glGenVertexArrays(1, &batch.vao);
        glGenBuffers(1, &batch.buffer);
        ConfigureVertexArray(batch.vao, batch.buffer);
        glBindBuffer(GL_ARRAY_BUFFER, batch.buffer);
        glBufferData(GL_ARRAY_BUFFER, bytes, vertices.data(), GL_STATIC_DRAW);
        recordingGeometry->push_back(batch);
    }
    else
    {
        glUseProgram(program);
        glUniform2f(viewport, float(width), float(height));
        glUniform2f(offsetUniform, 0, 0);
        glUniform1f(timeUniform, elapsedTime);
        BindBatchTextures(batchTextures, textureCount);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, vbo);
        const auto uploadSize = static_cast<GLsizeiptr>(bytes);
        if (streamNeedsStorage || uploadSize > streamCapacity - streamOffset)
        {
            if (uploadSize > streamCapacity - streamOffset)
                streamCapacity = std::max(streamOffset + uploadSize, std::max<GLsizeiptr>(64 * 1024, streamCapacity * 2));

            // Orphan on the first flush of a frame or when wrapping, so queued draws retain their data.
            glBufferData(GL_ARRAY_BUFFER, streamCapacity, nullptr, GL_STREAM_DRAW);
            Profiler::Get().Record(ProfileMetric::StreamStorageResets);
            streamNeedsStorage = false;
            streamOffset = 0;
        }
        glBufferSubData(GL_ARRAY_BUFFER, streamOffset, uploadSize, vertices.data());
        glDrawArrays(GL_TRIANGLES, static_cast<GLint>(streamOffset / sizeof(Vertex)),
                     static_cast<GLsizei>(vertices.size()));
        streamOffset += uploadSize;
        ++frameDrawCalls;
        Profiler::Get().Record(ProfileMetric::Vertices, double(vertices.size()));
        glBindVertexArray(0);
        glUseProgram(0);
    }
    vertices.clear();
    textureCount = 0;
}

void Renderer::UseTexture(GLuint texture)
{
    if (activeTexture != texture)
        Profiler::Get().Record(ProfileMetric::TextureSwitches);
    activeTexture = texture;
    for (int i = 0; i < textureCount; ++i)
        if (batchTextures[i] == texture)
        {
            activeSlot = i;
            return;
        }
    if (textureCount == int(batchTextures.size()))
        Flush();
    activeSlot = textureCount;
    batchTextures[textureCount++] = texture;
}

void Renderer::BeginCachedGeometryPass(Point offset)
{
    Flush();
    cachedPassTextures.fill(0);
    glUseProgram(program);
    glUniform2f(viewport, float(width), float(height));
    glUniform2f(offsetUniform, offset.x, offset.y);
    glUniform1f(timeUniform, elapsedTime);
}

bool Renderer::CanPrepareCachedGeometry() const
{
    return !preparedChunk && !visibleChunkMiss;
}

void Renderer::DrawCachedGeometry(const void* map, int x, int y, bool visible,
                                  const std::function<void()>& builder)
{
    auto& chunks = geometryCache[map];
    const auto key = std::make_pair(x, y);
    auto found = chunks.find(key);
    if (!visible && (found != chunks.end() || !CanPrepareCachedGeometry()))
        return;

    if (found == chunks.end())
    {
        ProfileScope scope(visible ? ProfileMetric::TerrainBuildMs : ProfileMetric::TerrainPrewarmMs);
        if (visible)
        {
            visibleChunkMiss = true;
            Profiler::Get().Record(ProfileMetric::TerrainMisses);
        }
        else
        {
            preparedChunk = true;
            Profiler::Get().Record(ProfileMetric::TerrainPrewarmed);
        }
        found = chunks.emplace(key, std::vector<StaticBatch>{}).first;
        recordingGeometry = &found->second;
        builder();
        Flush();
        recordingGeometry = nullptr;
    }
    else
        Profiler::Get().Record(ProfileMetric::TerrainHits);

    if (!visible)
        return;

    Profiler::Get().Record(ProfileMetric::TerrainChunks);
    for (const auto& batch : found->second)
    {
        for (int slot = 0; slot < batch.textureCount; ++slot)
        {
            if (cachedPassTextures[slot] == batch.textures[slot])
                continue;

            glActiveTexture(GL_TEXTURE0 + slot);
            glBindTexture(GL_TEXTURE_2D, batch.textures[slot]);
            cachedPassTextures[slot] = batch.textures[slot];
            Profiler::Get().Record(ProfileMetric::TerrainTextureBinds);
        }
        glBindVertexArray(batch.vao);
        glDrawArrays(GL_TRIANGLES, 0, batch.count);
        ++frameDrawCalls;
        Profiler::Get().Record(ProfileMetric::Vertices, batch.count);
    }
}

void Renderer::EndCachedGeometryPass()
{
    glActiveTexture(GL_TEXTURE0);
    glUniform2f(offsetUniform, 0, 0);
    glBindVertexArray(0);
    glUseProgram(0);
}

void Renderer::InvalidateCachedGeometry(const void* map, int x, int y)
{
    auto owner = geometryCache.find(map);
    if (owner == geometryCache.end())
        return;

    auto& chunks = owner->second;
    auto found = chunks.find({x, y});
    if (found == chunks.end())
        return;
    for (const auto& batch : found->second)
    {
        glDeleteBuffers(1, &batch.buffer);
        glDeleteVertexArrays(1, &batch.vao);
    }
    chunks.erase(found);
}

void Renderer::ClearCachedGeometry(const void* map)
{
    auto owner = geometryCache.find(map);
    if (owner == geometryCache.end())
        return;

    while (!owner->second.empty())
    {
        const auto key = owner->second.begin()->first;
        InvalidateCachedGeometry(map, key.first, key.second);
    }
    geometryCache.erase(owner);
}

void Renderer::BeginGpuProfile()
{
    for (size_t i = 0; i < gpuQueries.size(); ++i)
    {
        if (!gpuPending[i])
            continue;
        GLint ready = GL_FALSE;
        glGetQueryObjectiv(gpuQueries[i], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready)
            continue;
        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(gpuQueries[i], GL_QUERY_RESULT, &nanoseconds);
        Profiler::Get().Record(ProfileMetric::GpuMs, double(nanoseconds) / 1000000.0);
        gpuPending[i] = false;
    }
    for (size_t i = 0; i < gpuQueries.size(); ++i)
        if (!gpuPending[i])
        {
            activeQuery = int(i);
            glBeginQuery(GL_TIME_ELAPSED, gpuQueries[i]);
            return;
        }
    Profiler::Get().Record(ProfileMetric::GpuQuerySkipped);
}

void Renderer::EndGpuProfile()
{
    if (activeQuery < 0)
        return;
    glEndQuery(GL_TIME_ELAPSED);
    gpuPending[activeQuery] = true;
    activeQuery = -1;
}

void Renderer::Triangle(Point a, Point b, Point c, Color color)
{
    UseTexture(white);

    for (Point p : {a, b, c})
        vertices.push_back({p.x, p.y, color.r, color.g, color.b, color.a, 0, 0, -1, float(activeSlot)});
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
        vertices.push_back(
            {p.x, p.y, tint.r, tint.g, tint.b, tint.a, uv.x, uv.y, material, float(activeSlot)});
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

void Renderer::CreateModels()
{
    wchar_t executable[32768] = {};
    const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (!length || length >= 32768)
        return;

    std::wstring folder(executable, length);
    folder.resize(folder.find_last_of(L"/\\") + 1);
    folder += L"Assets/Models/";
    std::ifstream manifest((folder + L"models.txt").c_str());
    std::map<std::string, int> slots;
    std::string id;
    while (std::getline(manifest, id))
    {
        if (!id.empty() && id.back() == '\r')
            id.pop_back();
        if (id.empty() || slots.size() >= 32 || slots.count(id))
            return;
        const int index = static_cast<int>(slots.size());
        slots.emplace(id, index);
    }
    if (slots.empty())
        return;

    std::vector<unsigned char> pixels(224 * 4 * 224 * 32 * 4);
    std::ifstream input((folder + L"models.rgba").c_str(), std::ios::binary);
    if (!input.read(reinterpret_cast<char*>(pixels.data()), pixels.size()) ||
        input.peek() != std::char_traits<char>::eof())
        return;

    modelTexture = Texture(224 * 4, 224 * 32, pixels.data());
    if (modelTexture)
        modelSlots = std::move(slots);
}

void Renderer::CreateAnimations()
{
    wchar_t executable[32768] = {};
    const DWORD length = GetModuleFileNameW(nullptr, executable, 32768);
    if (!length || length >= 32768)
        return;

    std::wstring folder(executable, length);
    folder.resize(folder.find_last_of(L"/\\") + 1);
    folder += L"Assets/Animations/";
    std::ifstream manifest((folder + L"animations.txt").c_str());
    int version = 0, count = 0;
    if (!(manifest >> version >> count) || version != 2 || count <= 0 || count > 64)
        return;

    std::map<std::string, int> slots;
    for (int i = 0; i < count; ++i)
    {
        std::string id;
        if (!(manifest >> id) || !slots.emplace(id, i).second)
            return;
    }
    std::vector<GLuint> textures;
    std::uint64_t bytes = 0;
    for (int page = 0; page < (count + 7) / 8; ++page)
    {
        const int height = 96 * 4 * std::min(8, count - page * 8);
        std::vector<unsigned char> pixels(3072 * height * 4);
        std::ifstream input((folder + L"page" + std::to_wstring(page) + L".rgba").c_str(), std::ios::binary);
        if (!input.read(reinterpret_cast<char*>(pixels.data()), pixels.size()) ||
            input.peek() != std::char_traits<char>::eof())
        {
            for (GLuint texture : textures)
                glDeleteTextures(1, &texture);
            return;
        }
        const GLuint texture = Texture(3072, height, pixels.data());
        GLint uploadedWidth = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &uploadedWidth);
        if (!texture || uploadedWidth != 3072)
        {
            if (texture)
                glDeleteTextures(1, &texture);
            for (GLuint previous : textures)
                glDeleteTextures(1, &previous);
            return;
        }
        textures.push_back(texture);
        bytes += pixels.size();
    }
    animationTextures = std::move(textures);
    animationSlots = std::move(slots);
    animationTextureBytes = bytes;
}

bool Renderer::AnimatedModel(
    Point foot, const std::string& id, int direction, Motion motion, float phase, float size, Color tint)
{
    const auto found = animationSlots.find(id);
    if (found == animationSlots.end())
    {
        Profiler::Get().Record(ProfileMetric::AnimationFallbacks);
        return false;
    }

    const int slot = found->second;
    const int page = slot / 8;
    const int rows = 4 * std::min(8, static_cast<int>(animationSlots.size()) - page * 8);
    direction = std::max(0, std::min(3, direction));
    const int row = (slot % 8) * 4 + direction;
    const int count = motion == Motion::Walk ? 12 : motion == Motion::Idle ? 1 : 8;
    const int start = motion == Motion::Walk     ? 1
                      : motion == Motion::Attack ? 13
                      : motion == Motion::Run    ? 21
                                                 : 0;
    phase = motion == Motion::Attack ? std::max(0.f, std::min(1.f, phase)) : phase - std::floor(phase);
    const int frame = start + std::min(count - 1, static_cast<int>(phase * count));
    ImageQuad(foot + Point(-.5f, -.9f) * size,
              foot + Point(.5f, -.9f) * size,
              foot + Point(.5f, .1f) * size,
              foot + Point(-.5f, .1f) * size,
              animationTextures[page],
              {frame / 32.f, float(row) / rows},
              {(frame + 1) / 32.f, float(row + 1) / rows},
              tint);
    Profiler::Get().Record(ProfileMetric::AnimationSprites);
    return true;
}

bool Renderer::ModelSprite(Point foot, const std::string& id, int direction, float size, Color tint)
{
    const auto found = modelSlots.find(id);
    if (!modelTexture || found == modelSlots.end())
        return false;

    direction = std::max(0, std::min(3, direction));
    const float row = static_cast<float>(found->second);
    ImageQuad(foot + Point(-.5f, -.9f) * size,
              foot + Point(.5f, -.9f) * size,
              foot + Point(.5f, .1f) * size,
              foot + Point(-.5f, .1f) * size,
              modelTexture,
              {direction / 4.f, row / 32.f},
              {(direction + 1) / 4.f, (row + 1) / 32.f},
              tint);
    return true;
}

void Renderer::PersonModel(Point foot, const std::string& id, Motion motion, float phase,
                           int animatedDirection, int fallbackDirection, int style, int frame, Color tint)
{
    if (!id.empty() &&
        (AnimatedModel(foot, id, animatedDirection, motion, phase, 128, tint) ||
         ModelSprite(foot, id, fallbackDirection, 96, tint)))
        return;

    DrawBasicPerson(foot, style, fallbackDirection, frame, tint);
}

void Renderer::Person(Point p, int style, int direction, int frame, Color tint)
{
    const char* modelIds[] = {
        "PLAYER", "NPC_ELDER", "NPC_HERBALIST", "NPC_BANDIT_LEADER", "NPC_BANDIT_SCOUT"};
    if (style >= 0 && style < 5)
    {
        const Motion motion = frame == 0 ? Motion::Idle : frame == 7 ? Motion::Attack : Motion::Walk;
        PersonModel(p, modelIds[style], motion, frame == 7 ? .5f : (frame - 1) / 6.f,
                    direction, direction, style, frame, tint);
        return;
    }
    DrawBasicPerson(p, style, direction, frame, tint);
}

void Renderer::DrawBasicPerson(Point p, int style, int direction, int frame, Color tint)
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
        ProfileScope scope(ProfileMetric::TextRasterMs);
        Profiler::Get().Record(ProfileMetric::TextMisses);
        Flush();

        // Bound the cache: counters/time strings must not accumulate textures forever.

        if (labels.size() >= 256)
        {
            auto victim = std::min_element(labels.begin(),
                                           labels.end(),
                                           [](const auto& a, const auto& b)
                                           {
                                               return a.second.lastUse < b.second.lastUse;
                                           });
            glDeleteTextures(1, &victim->second.texture);
            labels.erase(victim);
            Profiler::Get().Record(ProfileMetric::TextEvictions);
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
        Label label = {Texture(canvas.width, canvas.height, pixels.data()), canvas.width, canvas.height, 0};
        found = labels.emplace(key, label).first;
    }

    else
        Profiler::Get().Record(ProfileMetric::TextHits);

    found->second.lastUse = ++textUseSerial;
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
    std::vector<unsigned char> cached;

    if (AssetCache::Load(L"materials-v1.rgba", n * 6, n, cached))
    {
        materials = Texture(n * 6, n, cached.data());
        return;
    }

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

    AssetCache::Save(L"materials-v1.rgba", n * 6, n, pixels);
    materials = Texture(n * 6, n, pixels.data());
}

void Renderer::CreatePeople()
{
    std::vector<unsigned char> cached;

    if (AssetCache::Load(L"people-v1.rgba", 64 * 8, 96 * 4 * 7, cached))
    {
        people = Texture(64 * 8, 96 * 4 * 7, cached.data(), false);
        return;
    }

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
    AssetCache::Save(L"people-v1.rgba", sheet.width, sheet.height, rgba);
    people = Texture(sheet.width, sheet.height, rgba.data(), false);
}

void Renderer::Scenery(Point foot, int kind, float scale, Color tint)
{
    if (kind == 2 && ModelSprite(foot, "Example_House", 0, 224 * scale, tint))
        return;

    kind = std::max(0, std::min(6, kind));
    ImageQuad(foot + Point(-112, -202) * scale,
              foot + Point(112, -202) * scale,
              foot + Point(112, 22) * scale,
              foot + Point(-112, 22) * scale,
              scenery,
              {kind / 7.f, 0},
              {(kind + 1) / 7.f, 1},
              tint);
}

void Renderer::EffectQuad(Point a, Point b, Point c, Point d, Effect effect, Color tint, Point uv0, Point uv1)
{
    ImageQuad(a, b, c, d, white, uv0, uv1, tint, effect == Effect::Fire ? -2.f : -3.f);
}

void Renderer::CreateScenery()
{
    std::vector<unsigned char> cached;

    if (AssetCache::Load(L"scenery-v2.rgba", 224 * 7, 224, cached))
    {
        ApplyWorldProps(cached);
        scenery = Texture(224 * 7, 224, cached.data());
        return;
    }

    Canvas sheet(224 * 7, 224);

    if (!sheet.bits)
        return;

    // Pine: layered ellipses/triangles and a wood trunk, baked once into the atlas.
    sheet.Rect(105, 100, 14, 102, RGB(88, 66, 41));
    sheet.Rect(108, 108, 3, 88, RGB(126, 91, 50));

    for (int i = 0; i < 4; ++i)
    {
        int y = 163 - i * 30, wide = 70 - i * 12;
        sheet.Poly({{112 - wide, y}, {112, y - 77}, {112 + wide, y}},
                   RGB(31 + i * 3, 67 + i * 4, 48 + i * 3));
        sheet.Oval(112 - wide, y - 17, wide * 2, 30, RGB(35 + i * 3, 77 + i * 4, 52 + i * 3));
    }

    // Boulder.
    int x = 224;
    sheet.Poly({{x + 65, 196}, {x + 70, 158}, {x + 104, 141}, {x + 146, 155}, {x + 162, 196}},
               RGB(90, 100, 94));
    sheet.Poly({{x + 70, 158}, {x + 104, 141}, {x + 130, 165}, {x + 108, 180}}, RGB(130, 142, 130));
    sheet.Poly({{x + 108, 180}, {x + 130, 165}, {x + 146, 155}, {x + 162, 196}}, RGB(63, 77, 75));

    // Joseon-style shelter: tiled roof, plaster, exposed timber and paper window grid.
    x = 448;
    sheet.Poly({{x + 35, 149}, {x + 111, 183}, {x + 111, 106}, {x + 35, 72}}, RGB(188, 167, 124));
    sheet.Poly({{x + 111, 183}, {x + 186, 149}, {x + 186, 72}, {x + 111, 106}}, RGB(128, 126, 105));

    for (int i = 0; i < 4; ++i)
        sheet.Rect(x + 40 + i * 22, 105 + i * 10, 4, 42, RGB(78, 56, 34));

    sheet.Poly({{x + 125, 153}, {x + 171, 132}, {x + 171, 96}, {x + 125, 117}}, RGB(220, 174, 88));

    for (int i = 0; i < 5; ++i)
        sheet.Rect(x + 127 + i * 9, 119 - i * 4, 2, 28, RGB(70, 57, 36));

    sheet.Poly({{x + 9, 81}, {x + 103, 29}, {x + 213, 78}, {x + 112, 133}}, RGB(45, 63, 71));

    for (int i = 0; i < 12; ++i)
    {
        int px = x + 15 + i * 8, py = 78 + i * 4;
        sheet.Poly({{px, py}, {px + 88, py - 45}, {px + 93, py - 42}, {px + 5, py + 3}}, RGB(71, 90, 94));
    }

    sheet.Poly({{x + 44, 156}, {x + 112, 187}, {x + 183, 154}, {x + 183, 166}, {x + 112, 199}, {x + 44, 168}},
               RGB(100, 111, 99));

    // Stone lantern pedestal; its fire is drawn by the fragment shader.
    x = 672;
    sheet.Rect(x + 99, 145, 26, 56, RGB(96, 103, 88));
    sheet.Rect(x + 87, 196, 50, 9, RGB(113, 122, 104));
    sheet.Rect(x + 90, 117, 43, 30, RGB(119, 127, 109));
    sheet.Rect(x + 99, 122, 25, 20, RGB(23, 34, 30));
    sheet.Poly({{x + 79, 119}, {x + 111, 96}, {x + 145, 119}}, RGB(75, 91, 87));

    // Loot models are cached too; only transient glows are drawn as live effects.
    x = 896;
    sheet.Oval(x + 99, 181, 26, 22, RGB(206, 156, 44));
    sheet.Oval(x + 102, 183, 20, 16, RGB(248, 206, 85));
    sheet.Rect(x + 109, 187, 6, 6, RGB(58, 68, 50));

    x = 1120;
    sheet.Rect(x + 105, 175, 14, 9, RGB(138, 106, 54));
    sheet.Oval(x + 101, 180, 22, 25, RGB(171, 64, 45));
    sheet.Rect(x + 107, 185, 11, 12, RGB(224, 195, 132));

    x = 1344;
    sheet.Rect(x + 111, 182, 3, 23, RGB(80, 121, 60));
    sheet.Oval(x + 95, 181, 17, 10, RGB(81, 151, 68));
    sheet.Oval(x + 113, 189, 18, 9, RGB(109, 174, 79));
    sheet.Oval(x + 104, 175, 12, 16, RGB(91, 167, 73));

    auto pixels = sheet.Pixels();
    AssetCache::Save(L"scenery-v2.rgba", sheet.width, sheet.height, pixels);
    ApplyWorldProps(pixels);
    scenery = Texture(sheet.width, sheet.height, pixels.data());
}
