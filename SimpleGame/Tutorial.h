#pragma once
#include "Renderer.h"
#include "Scene.h"

#include <vector>
#include <string>

class Tutorial : public Scene
{
public:
    explicit Tutorial(Renderer& renderer, bool villageTest = false);

    ~Tutorial() override
    {
        ShutdownActors();
    }

    void Update(float dt) override;
    void Draw() override;

    void Key(unsigned char key, bool down) override;
    void Mouse(int x, int y, bool attack = false) override;
    void ClearInput() override;

private:
    struct Enemy : Actor
    {
        Point home, aim;
        int kind;
        float hp, maxHp, cooldown = 1, windup = 0, flash = 0;

        Enemy(Point pos, int type, float health)
            : Actor(pos, "Enemy"), home(pos), kind(type), hp(health), maxHp(health)
        {
        }

        bool IsVisible() const override
        {
            return Actor::IsVisible() && hp > 0;
        }
    };

    struct Shot : Actor
    {
        Shot(Point location, Point speed, float duration, bool enemy)
            : Actor(location, "Projectile"), velocity(speed), life(duration), hostile(enemy)
        {
        }

        Point velocity;
        float life;
        bool hostile;
    };

    struct Prop : Actor
    {
        Prop(Point location, int type, float scale) : Actor(location, "Prop"), kind(type), size(scale)
        {
        }

        int kind;
        float size;
    };

    struct Resident : Actor
    {
        Resident(Point location, int appearance, std::wstring title, std::wstring speech)
            : Actor(location, "Resident"), style(appearance), name(std::move(title)), line(std::move(speech))
        {
        }

        int style;
        std::wstring name, line;
    };

    struct Animal : Actor
    {
        Animal(Point location, Point habitat, Point heading, int type)
            : Actor(location, "Wildlife"), home(habitat), direction(heading), kind(type)
        {
        }

        Point home, direction;
        int kind;
        size_t wanderIndex = 0;
        float phase = 0, fear = 0, hp = 60;
    };

    bool villageTest = false;
    int mapSize = 200;
    int terrainPathState = -1;
    Renderer& r;
    std::shared_ptr<Actor> playerActor;
    std::shared_ptr<Actor> shrineActor;
    std::shared_ptr<Actor> environmentRoot, characterRoot, effectRoot, interfaceRoot;

    Point PlayerLocation() const
    {
        return playerActor->GetActorLocation();
    }

    Point ShrineLocation() const
    {
        return shrineActor->GetActorLocation();
    }

    Point camera, facing = Point(1, 0), dashDirection, mouse;
    const Point npc = Point(18, 24);

    std::vector<Point> road;
    std::vector<std::pair<Point, Point>> branches;
    ActorList<Actor> houses{*this};
    ActorList<Resident> residents{*this};
    ActorList<Animal> animals{*this};
    ActorList<Enemy> enemies{*this};
    ActorList<Shot> shots{*this};
    ActorList<Prop> props{*this};

    bool keys[256] = {};
    bool paused = false, dead = false, complete = false, moving = false, herbalGift = false;
    int quest = 0, dialog = -1, speaker = -1, potions = 0, materials = 0;

    float hp = 100, elapsed = 0, clock = 0, hitTimer = 0, attackCD = 0, spellCD = 0, dashCD = 0, dashTime = 0;
    float slash = 0, noticeTime = 0, walkPhase = 0;

    Point slashDirection;
    std::wstring notice;

    void ConfigureActors();
    void CreateRouteActors();
    void UpdatePlayer(float dt);
    void UpdateAnimal(Animal& animal, float dt);
    void UpdateEnemy(Enemy& enemy, float dt);
    void UpdateShot(Shot& shot, float dt);
    void DrawTerrain();
    void DrawResident(const Resident& resident);
    void DrawEnemy(const Enemy& enemy);
    void DrawEnemyGround(const Enemy& enemy);
    void DrawShot(const Shot& shot);
    void DrawShrine();
    void DrawSlash();
    void DrawMist();

    void Reset();
    void Interact();
    int NearbyResident() const;

    void Attack();
    void Spell();
    void Hurt(float damage);
    void Tell(const std::wstring& text);

    void Move(Point& p, Point delta);
    void Move(Actor& actor, Point delta);
    bool Walkable(Point p) const;
    bool GroundPassable(Point p) const;
    bool Path(Point p, bool shortcut) const;
    int Kills() const;

    Point Project(Point p, float height = 0) const;
    Point Aim() const;

    void GroundDiamond(Point p, float radius, Color color);
    void DrawCharacter(Point p, int kind, float flash = 0);
    void Wildlife(const Animal& animal);
    void Tree(const Prop& prop);
    void House(Point p);
    void Hud();
};
