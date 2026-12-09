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

    ~LevelOne() override
    {
        ShutdownActors();
        renderer.ClearCachedGeometry(this);
    }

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

    struct Monster : Actor
    {
        explicit Monster(Point location) : Actor(location, "Monster"), home(location)
        {
        }

        bool IsVisible() const override
        {
            return Actor::IsVisible() && health > 0;
        }

        Point home, aim;
        int kind = 0;
        float health = 100, maximumHealth = 100;
        float cooldown = 1, windup = 0, flash = 0, respawn = 0;
        bool rewarded = false;
    };

    struct Projectile : Actor
    {
        Projectile(Point location, Point speed, float life, bool enemy)
            : Actor(location, "Projectile"), velocity(speed), remaining(life), hostile(enemy)
        {
        }

        Point velocity;
        float remaining = 0;
        bool hostile = false;
    };

    struct Drop : Actor
    {
        Drop(Point location, int type, int count, float life)
            : Actor(location, "Pickup"), kind(type), amount(count), remaining(life)
        {
        }

        bool IsVisible() const override
        {
            return Actor::IsVisible() && remaining > 0;
        }

        int kind = 0, amount = 1;
        float remaining = 120;
    };

    struct Scenery : Actor
    {
        Scenery(Point location, int type, float size = 1)
            : Actor(location, "Scenery"), kind(type), scale(size)
        {
        }

        int kind;
        float scale;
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
    std::vector<bool> obstacleScratch;
    std::uint64_t observedObstacleRevision = 0;
    int navigationOriginX = -1, navigationOriginY = -1;
    bool navigationDirty = true;
    ActorList<Monster> monsters{*this};
    ActorList<Projectile> projectiles{*this};
    ActorList<Drop> drops{*this};
    ActorList<Scenery> scenery{*this};

    const Point camp = Point(100, 100);
    std::shared_ptr<Actor> playerActor;
    std::shared_ptr<Actor> environmentRoot, campRoot, characterRoot, effectRoot, itemRoot, interfaceRoot;

    Point PlayerLocation() const
    {
        return playerActor->GetActorLocation();
    }

    Point camera, facing = Point(1, 0), mouse, dodgeDirection, slashDirection;
    Stats stats;
    std::array<bool, 256> keys = {};
    std::uint64_t experience = 0;
    int potions = 3, coins = 0, herbs = 0, kills = 0;
    bool paused = false, dead = false, panel = false, moving = false, regeneratePrompt = false;
    float health = 100, clock = 0, walkPhase = 0;
    float attackCooldown = 0, spellCooldown = 0, dodgeCooldown = 0, dodgeTime = 0, invincible = 0;
    float slashTime = 0, noticeTime = 0, pathTimer = 0;
    bool meleePending = false;
    std::wstring notice;

    void ConfigureActors();
    void CreateScenery();
    void SynchronizeObstacles();
    void UpdatePlayer(float dt);
    void UpdateMonster(Monster& monster, float dt);
    void UpdateProjectile(Projectile& projectile, float dt);
    void DrawPlayer();
    void DrawMonster(const Monster& monster);
    void DrawMonsterGround(const Monster& monster);
    void DrawProjectile(const Projectile& projectile);
    void DrawDrop(const Drop& drop);
    void DrawScenery(const Scenery& object);
    void DrawSlash();

    void GenerateMap();
    void SpawnMonsters();
    void BuildNavigation(Point origin);
    bool IsOpen(int x, int y) const;
    bool CanStand(Point position) const;
    bool Visible(Point position, float margin = 180) const;
    void Move(Point& position, Point displacement);
    void Move(Actor& actor, Point displacement);
    Point Project(Point position, float height = 0) const;
    Point Aim() const;
    Point Pursuit(Point position) const;

    void Attack();
    void ResolveMeleeHit();
    void Cast();
    void Interact();
    void DamageMonster(Monster& monster, float damage);
    void DamagePlayer(float damage);
    void GainExperience(unsigned amount);
    Stats CalculateStats() const;
    std::uint64_t Threshold(int level) const;
    void Tell(const std::wstring& message);

    void DrawWorld();
    void DrawHud();
};
