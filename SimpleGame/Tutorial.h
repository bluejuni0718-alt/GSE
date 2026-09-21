#pragma once
#include "Renderer.h"
#include "Scene.h"

#include <vector>
#include <string>

class Tutorial : public Scene
{
public:
    explicit Tutorial(Renderer& renderer);

    void Update(float dt) override;
    void Draw() override;

    void Key(unsigned char key, bool down) override;
    void Mouse(int x, int y, bool attack = false) override;
    void ClearInput() override;

private:
    struct Enemy
    {
        Point p, home, aim;
        int kind;
        float hp, maxHp, cooldown = 1, windup = 0, flash = 0;

        Enemy(Point pos, int type, float health) : p(pos), home(pos), kind(type), hp(health), maxHp(health)
        {
        }
    };

    struct Shot
    {
        Point p, velocity;
        float life;
        bool hostile;
    };

    struct Prop
    {
        Point p;
        int kind;
        float size;
    };

    struct Resident
    {
        Point p;
        int style;
        std::wstring name, line;
    };

    struct Animal
    {
        Point p, home, direction;
        int kind;
        float phase = 0, fear = 0, hp = 60;
    };

    Renderer& r;
    Point player, camera, facing = Point(1, 0), dashDirection, mouse;
    const Point npc = Point(18, 24), shrine = Point(176, 176);

    std::vector<Point> road;
    std::vector<std::pair<Point, Point>> branches;
    std::vector<Point> houses;
    std::vector<Resident> residents;
    std::vector<Animal> animals;
    std::vector<Enemy> enemies;
    std::vector<Shot> shots;
    std::vector<Prop> props;

    bool keys[256] = {};
    bool paused = false, dead = false, complete = false, moving = false, herbalGift = false;
    int quest = 0, dialog = -1, speaker = -1, potions = 0, materials = 0;

    float hp = 100, elapsed = 0, clock = 0, hitTimer = 0, attackCD = 0, spellCD = 0, dashCD = 0, dashTime = 0;
    float slash = 0, noticeTime = 0, walkPhase = 0;

    Point slashDirection;
    std::wstring notice;

    void Reset();
    void Interact();
    int NearbyResident() const;

    void Attack();
    void Spell();
    void Hurt(float damage);
    void Tell(const std::wstring& text);

    void Move(Point& p, Point delta);
    bool Walkable(Point p) const;
    bool GroundPassable(Point p) const;
    bool Path(Point p, bool shortcut) const;
    int Kills() const;

    Point Project(Point p, float height = 0) const;
    Point Aim() const;

    void GroundDiamond(Point p, float radius, Color color);
    void Actor(Point p, int kind, float flash = 0);
    void Wildlife(const Animal& animal);
    void Tree(const Prop& prop);
    void House(Point p);
    void Hud();
};
