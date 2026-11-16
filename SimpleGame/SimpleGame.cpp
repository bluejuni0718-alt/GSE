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
#include "Dependencies/freeglut.h"

#include <iostream>
#include <chrono>
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <cmath>
#include "Profiler.h"

namespace
{
    Renderer* renderer = nullptr;
    Scene* game = nullptr;
    std::chrono::steady_clock::time_point lastTick;

    Profiler::Clock::time_point nextTick;
    const auto framePeriod =
        std::chrono::duration_cast<Profiler::Clock::duration>(std::chrono::duration<double>(1.0 / 60.0));

    void Close()
    {
        // Free GL objects while FreeGLUT still has a current context.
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
                glutSwapBuffers();
            }
            Profiler::Get().SetViewport(renderer->Width(), renderer->Height());
            Profiler::Get().FinishFrame(renderer->GetFrameDrawCalls());
        }
    }

    void Resize(int w, int h)
    {
        if (w < 960 || h < 640)
        {
            glutReshapeWindow(std::max(w, 960), std::max(h, 640));
            return;
        }

        if (renderer)
            renderer->Resize(w, h);
    }

    void KeyDown(unsigned char key, int, int)
    {
        if (game)
            game->Key(key, true);
    }

    void KeyUp(unsigned char key, int, int)
    {
        if (game)
            game->Key(key, false);
    }

    void Mouse(int button, int state, int x, int y)
    {
        if (game)
            game->Mouse(x, y, button == GLUT_LEFT_BUTTON && state == GLUT_DOWN);
    }

    void Motion(int x, int y)
    {
        if (game)
            game->Mouse(x, y);
    }

    void Entry(int state)
    {
        if (game && state == GLUT_LEFT)
            game->ClearInput();
    }

    void Tick(int)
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
        glutPostRedisplay();
        nextTick += framePeriod;
        const auto scheduledAt = Profiler::Clock::now();
        // Rebase an overrun rather than waiting a whole extra period or running catch-up updates.
        if (nextTick <= scheduledAt)
            nextTick = scheduledAt;
        const auto waitMs = std::chrono::duration<double, std::milli>(nextTick - scheduledAt).count();
        glutTimerFunc(static_cast<unsigned>(std::max(1.0, std::ceil(waitMs))), Tick, 0);
    }
}

int main(int argc, char** argv)
{
    bool tutorialMode = true;
    bool villageMode = true;

    for (int i = 1; i < argc; ++i)
    {
        const std::string mode(argv[i]);
        if (mode == "--tutorial")
        {
            tutorialMode = true;
            villageMode = false;
        }
        if (mode == "--village")
        {
            tutorialMode = true;
            villageMode = true;
        }
        if (mode == "--hunting")
        {
            tutorialMode = false;
            villageMode = false;
        }
    }

    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);

    // Preserve the existing context profile; the Korean UI uses font textures.
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(1280, 800);
    glutCreateWindow("Sangeuneul");
    SetWindowTextW(GetActiveWindow(),
                   villageMode    ? L"산그늘 · 솔내골 월드 테스트"
                   : tutorialMode ? L"산그늘 · 솔내골 튜토리얼"
                                  : L"산그늘 · 제1지역 안개 사냥터");
    glutSetOption(GLUT_ACTION_ON_WINDOW_CLOSE, GLUT_ACTION_GLUTMAINLOOP_RETURNS);
    glewExperimental = GL_TRUE;
    GLenum result = glewInit();

    if (result != GLEW_OK || !GLEW_VERSION_3_3)
    {
        MessageBoxW(
            NULL, L"OpenGL 3.3 호환 그래픽 환경이 필요합니다.", L"산그늘 - 초기화 오류", MB_ICONERROR);
        return 1;
    }

    renderer = new Renderer(1280, 800);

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

    if (tutorialMode)
        game = new Tutorial(*renderer, villageMode);
    else
        game = new LevelOne(*renderer);
    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(Render);
    glutReshapeFunc(Resize);
    glutKeyboardFunc(KeyDown);
    glutKeyboardUpFunc(KeyUp);
    glutMouseFunc(Mouse);
    glutPassiveMotionFunc(Motion);
    glutMotionFunc(Motion);
    glutEntryFunc(Entry);
    glutCloseFunc(Close);
    lastTick = std::chrono::steady_clock::now();
    Profiler::Get().SetScene(villageMode ? "village_test" : tutorialMode ? "tutorial" : "level_one");
    nextTick = lastTick + framePeriod;
    glutTimerFunc(17, Tick, 0);
    glutMainLoop();
    return 0;
}
