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

namespace
{
    Renderer* renderer = nullptr;
    Scene* game = nullptr;
    std::chrono::steady_clock::time_point lastTick;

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
            game->Draw();
            glutSwapBuffers();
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
        game->Update(std::min(dt, .05f));
        glutPostRedisplay();
        glutTimerFunc(16, Tick, 0);
    }
}

int main(int argc, char** argv)
{
    bool tutorialMode = false;

    for (int i = 1; i < argc; ++i)
        if (std::string(argv[i]) == "--tutorial")
            tutorialMode = true;

    glutInit(&argc, argv);
    glutInitContextVersion(3, 3);

    // Preserve the existing context profile; the Korean UI uses font textures.
    glutInitContextProfile(GLUT_COMPATIBILITY_PROFILE);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGBA);
    glutInitWindowSize(1280, 800);
    glutCreateWindow("Sangeuneul");
    SetWindowTextW(GetActiveWindow(),
                   tutorialMode ? L"산그늘 · 솔내골 튜토리얼" : L"산그늘 · 제1지역 안개 사냥터");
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

    if (tutorialMode)
        game = new Tutorial(*renderer);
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
    glutTimerFunc(16, Tick, 0);
    glutMainLoop();
    return 0;
}
