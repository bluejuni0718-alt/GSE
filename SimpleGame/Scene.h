#pragma once

class Scene
{
public:
    virtual ~Scene() = default;

    virtual void Update(float dt) = 0;
    virtual void Draw() = 0;
    virtual void Key(unsigned char key, bool down) = 0;
    virtual void Mouse(int x, int y, bool attack = false) = 0;
    virtual void ClearInput() = 0;
};
