#pragma once
#include "Renderer.h"
#include "Scene.h"

#include <array>
#include <random>
#include <vector>
#include <cstdint>

// A replayable hunting field, independent of the story tutorial.
class LevelOne : public Scene
{
public:
    explicit LevelOne(Renderer& renderer);

    void Update(float dt) override;
    void Draw() override;
    void Key(unsigned char key, bool down) override;
    void Mouse(int x, int y, bool attack = false) override;
    void ClearInput() override;

private:
    static constexpr int MapSize = 200;
    static constexpr int MapCells = MapSize * MapSize;

    struct Tile
    {
        bool blocked = false;
        int material = 0;
        int prop = 0;
    };

    struct Monster
    {
        Point position, home, aim;
        int kind = 0;
        float health = 100, maximumHealth = 100;
        float cooldown = 1, windup = 0, flash = 0, respawn = 0;
        bool rewarded = false;
    };

    struct Projectile
    {
        Point position, velocity;
        float remaining = 0;
        bool hostile = false;
    };

    struct Drop
    {
        Point position;
        int kind = 0, amount = 1;
        float remaining = 120;
    };

    struct Stats
    {
        int level = 1;
        float maximumHealth = 100, attack = 20, spell = 34, defense = 0;
    };

    Renderer& renderer;
    std::mt19937 random;
    std::vector<Tile> tiles;
    std::vector<int> navigation;
    std::vector<Monster> monsters;
    std::vector<Projectile> projectiles;
    std::vector<Drop> drops;

    const Point camp = Point(100, 100);
    Point player, camera, facing = Point(1, 0), mouse, dodgeDirection, slashDirection;
    Stats stats;
    std::array<bool, 256> keys = {};
    std::uint64_t experience = 0;
    int potions = 3, coins = 0, herbs = 0, kills = 0;
    bool paused = false, dead = false, panel = false, moving = false, regeneratePrompt = false;
    float health = 100, clock = 0, walkPhase = 0;
    float attackCooldown = 0, spellCooldown = 0, dodgeCooldown = 0, dodgeTime = 0, invincible = 0;
    float slashTime = 0, noticeTime = 0, pathTimer = 0;
    std::wstring notice;

    void GenerateMap();
    void SpawnMonsters();
    void BuildNavigation(Point origin);
    bool IsOpen(int x, int y) const;
    bool CanStand(Point position) const;
    bool Visible(Point position, float margin = 180) const;
    void Move(Point& position, Point displacement);
    Point Project(Point position, float height = 0) const;
    Point Aim() const;
    Point Pursuit(Point position) const;

    void Attack();
    void Cast();
    void Interact();
    void DamageMonster(Monster& monster, float damage);
    void DamagePlayer(float damage);
    void GainExperience(unsigned amount);
    Stats CalculateStats() const;
    std::uint64_t Threshold(int level) const;
    void Tell(const std::wstring& message);

    void DrawWorld();
    void DrawActors();
    void DrawHud();
};
