/*
Copyright 2022 Lee Taek Hee (Tech University of Korea)

This program is free software: you can redistribute it and/or modify
it under the terms of the What The Hell License. Do it plz.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY.
*/
#include "stdafx.h"
#include "Renderer.h"
#include "Tutorial.h"
#include "LevelOne.h"
#define GLFW_INCLUDE_NONE
#include "Dependencies/glfw-src/include/GLFW/glfw3.h"
#include <windows.h>

#include <iostream>
#include <chrono>
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <cmath>
#include "Profiler.h"

namespace
{
    GLFWwindow* window = nullptr;
    Renderer* renderer = nullptr;
    Scene* game = nullptr;
    std::chrono::steady_clock::time_point lastTick;

    Profiler::Clock::time_point nextTick;
    const auto framePeriod =
        std::chrono::duration_cast<Profiler::Clock::duration>(std::chrono::duration<double>(1.0 / 60.0));

    void Close()
    {
        // Free GL objects while GLFW still has a current context.
        delete game;
        game = nullptr;
        delete renderer;
        renderer = nullptr;
    }

    void Render()
    {
        if (game)
        {
            renderer->BeginGpuProfile();
            {
                ProfileScope scope(ProfileMetric::DrawCpuMs);
                game->Draw();
            }
            renderer->EndGpuProfile();
            {
                ProfileScope scope(ProfileMetric::SwapMs);
                glfwSwapBuffers(window);
            }
            Profiler::Get().SetViewport(renderer->Width(), renderer->Height());
            Profiler::Get().FinishFrame(renderer->GetFrameDrawCalls());
        }
    }

    void Pointer(GLFWwindow* handle, double x, double y, bool attack)
    {
        int w, h, fw, fh;
        glfwGetWindowSize(handle, &w, &h);
        glfwGetFramebufferSize(handle, &fw, &fh);
        if (game && w > 0 && h > 0)
            game->Mouse(int(x * fw / w), int(y * fh / h), attack);
    }

    void Keyboard(GLFWwindow*, int key, int, int action, int)
    {
        if (!game || action == GLFW_REPEAT)
            return;
        if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z)
            key = 'a' + key - GLFW_KEY_A;
        else if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER)
            key = 13;
        else if (key == GLFW_KEY_ESCAPE)
            key = 27;
        else if (key < 32 || key > 126)
            return;
        game->Key(static_cast<unsigned char>(key), action == GLFW_PRESS);
    }

    void Tick()
    {
        if (!game)
            return;

        auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - lastTick).count();
        lastTick = now;

        // Limit debugger/resume jumps; the simulation uses seconds, not frame counts.
        Profiler::Get().Record(
            ProfileMetric::TimerLateMs,
            std::max(0.0, std::chrono::duration<double, std::milli>(now - nextTick).count()));
        Profiler::Get().Record(ProfileMetric::ClampedMs, std::max(0.f, dt - .05f) * 1000);
        {
            ProfileScope scope(ProfileMetric::UpdateMs);
            game->Update(std::min(dt, .05f));
        }

        nextTick += framePeriod;
        const auto scheduledAt = Profiler::Clock::now();
        // Rebase an overrun rather than waiting a whole extra period or running catch-up updates.
        if (nextTick <= scheduledAt)
            nextTick = scheduledAt;
    }
}

int main(int argc, char** argv)
{
    auto mode = Tutorial::Mode::VillageTest;
    bool hunting = false;

    for (int i = 1; i < argc; ++i)
    {
        const std::string argument(argv[i]);
        if (argument == "--tutorial")
        {
            mode = Tutorial::Mode::Tutorial;
            hunting = false;
        }
        else if (argument == "--village")
        {
            mode = Tutorial::Mode::VillageTest;
            hunting = false;
        }
        else if (argument == "--story")
        {
            mode = Tutorial::Mode::Story;
            hunting = false;
        }
        else if (argument == "--hunting")
            hunting = true;
    }

    const bool villageMode = !hunting && mode == Tutorial::Mode::VillageTest;
    const bool storyMode = !hunting && mode == Tutorial::Mode::Story;
    if (!glfwInit())
        return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_COMPAT_PROFILE);
    window = glfwCreateWindow(1280,
                              800,
                              hunting       ? "산그늘 · 제1지역 안개 사냥터"
                              : villageMode ? "산그늘 · 솔내골 월드 테스트"
                              : storyMode   ? "산그늘 · 솔내골"
                                            : "산그늘 · 솔내골 튜토리얼",
                              nullptr,
                              nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSetWindowSizeLimits(window, 960, 640, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glewExperimental = GL_TRUE;
    GLenum result = glewInit();

    if (result != GLEW_OK || !GLEW_VERSION_3_3)
    {
        MessageBoxW(
            NULL, L"OpenGL 3.3 호환 그래픽 환경이 필요합니다.", L"산그늘 - 초기화 오류", MB_ICONERROR);
        return 1;
    }

    int fw, fh;
    glfwGetFramebufferSize(window, &fw, &fh);
    renderer = new Renderer(fw, fh);

    if (!renderer->IsInitialized())
    {
        MessageBoxW(NULL, L"렌더러를 초기화하지 못했습니다.", L"산그늘 - 초기화 오류", MB_ICONERROR);
        Close();
        return 1;
    }

    wchar_t localData[32768] = {};
    const DWORD pathLength = GetEnvironmentVariableW(L"LOCALAPPDATA", localData, 32768);
    if (pathLength > 0 && pathLength < 32768)
    {
        std::wstring directory = std::wstring(localData) + L"\\SimpleGame";
        CreateDirectoryW(directory.c_str(), nullptr);
        directory += L"\\Profiling";
        CreateDirectoryW(directory.c_str(), nullptr);
        directory += L"\\";
        const auto stamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                               std::chrono::system_clock::now().time_since_epoch())
                               .count();
        const std::string session = std::to_string(stamp) + "-" + std::to_string(GetCurrentProcessId());
        Profiler::Get().StartSession(
            session, directory, reinterpret_cast<const char*>(glGetString(GL_RENDERER)));
    }

    if (hunting)
        game = new LevelOne(*renderer);
    else
        game = new Tutorial(*renderer, mode);
    glfwSetKeyCallback(window, Keyboard);
    glfwSetFramebufferSizeCallback(window,
                                   [](GLFWwindow*, int w, int h)
                                   {
                                       if (w > 0 && h > 0)
                                           renderer->Resize(w, h);
                                   });
    glfwSetCursorPosCallback(window,
                             [](GLFWwindow* win, double x, double y)
                             {
                                 Pointer(win, x, y, false);
                             });
    glfwSetMouseButtonCallback(window,
                               [](GLFWwindow* win, int button, int action, int)
                               {
                                   double x, y;
                                   glfwGetCursorPos(win, &x, &y);
                                   Pointer(
                                       win, x, y, button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS);
                               });
    glfwSetCursorEnterCallback(window,
                               [](GLFWwindow*, int entered)
                               {
                                   if (!entered)
                                       game->ClearInput();
                               });
    glfwSetWindowFocusCallback(window,
                               [](GLFWwindow*, int focused)
                               {
                                   if (!focused)
                                       game->ClearInput();
                               });
    lastTick = std::chrono::steady_clock::now();
    Profiler::Get().SetScene(hunting ? "level_one" : villageMode ? "village_test" : storyMode ? "story" : "tutorial");
    nextTick = lastTick + framePeriod;
    while (!glfwWindowShouldClose(window))
    {
        glfwPollEvents();
        const double wait = std::chrono::duration<double>(nextTick - Profiler::Clock::now()).count();
        if (wait > 0)
        {
            glfwWaitEventsTimeout(wait);
            continue;
        }
        Tick();
        Render();
    }
    Close();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
