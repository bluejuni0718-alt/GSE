#pragma once
#include "Renderer.h"
#include "Scene.h"

#include <vector>
#include <chrono>
#include <future>
#include <string>

class Tutorial : public Scene
{
public:
    enum class Mode
    {
        Tutorial,
        VillageTest,
        Story
    };

    explicit Tutorial(Renderer& renderer, Mode mode = Mode::Tutorial);

    ~Tutorial() override
    {
        FinishMonitorSnapshot(true);
        ShutdownActors();
        r.ClearCachedGeometry(this);
    }

    void Update(float dt) override;
    void Draw() override;

    void Key(unsigned char key, bool down) override;
    void Mouse(int x, int y, bool attack = false) override;
    void ClearInput() override;

private:
    enum class ResidentProfile
    {
        Civilian,
        Trader,
        Guard,
        TimidGuard,
        Hunter,
        Bandit,
        Scout,
        Robber
    };
    enum class ResidentState
    {
        Idle,
        MoveRoute,
        Work,
        Talk,
        Alert,
        Flee,
        Combat,
        ReturnHome,
        Interact
    };

    struct Enemy : Actor
    {
        bool questTarget = true, human = false;
        float respawn = 0;
        float walkPhase = 0;
        bool walking = false;
        Point direction{0, 1};
        Point home, aim;
        int kind;
        float hp, maxHp, cooldown = 1, windup = 0, flash = 0, attackRecovery = 0;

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

        bool IsVisible() const override
        {
            return Actor::IsVisible() && health > 0;
        }

        int style;
        std::wstring name, line, personality, workLabel;
        std::string contentId;
        ResidentProfile profile = ResidentProfile::Civilian;
        ResidentState state = ResidentState::Idle;
        Point home, safePoint, workPoint, direction = Point(1, 0), goal, aim;
        std::vector<Point> route, navigation;
        size_t routeIndex = 0, pathIndex = 0;
        std::weak_ptr<Actor> threat;
        std::weak_ptr<Actor> interactionPartner;
        std::wstring interactionLabel;
        Point interactionPoint;
        ResidentState resumeState = ResidentState::Idle;
        float resumeTimer = 0, interactionSeconds = 0, interactionTimeout = 0, interactionCooldown = 0;
        bool interactionTalking = false;
        float health = 100, idleSeconds = 2, workSeconds = 4, speed = 1.6f;
        float timer = 0, thinkTimer = 0, repathTimer = 0, cooldown = 0, windup = 0, phase = 0;
        float attackRecovery = 0;
        float warning = 0, threatRadius = 9, chaseLimit = 14;
        bool walking = false, provoked = false;

        bool Hostile() const
        {
            return profile == ResidentProfile::Bandit || profile == ResidentProfile::Scout ||
                   profile == ResidentProfile::Robber;
        }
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
        bool walking = false;
    };

    const Mode mode;
    bool villageTest = false;
    enum class HerbQuest
    {
        Intro,
        Offered,
        Searching,
        ReadyToReport,
        Complete
    };

    static constexpr int HerbOfferDialog = 3;
    static constexpr int HerbReportDialog = 4;
    HerbQuest herbQuest = HerbQuest::Intro;
    const Point herbBundleLocation{37, 25};
    static constexpr float HerbPickupRange = 2.f;
    static constexpr float ForestEntranceX = 38.f;
    const Point forestTrailMarker{54, 25};
    const Point patrolEquipmentLocation{76, 38};

    enum class PatrolQuest
    {
        NotStarted,
        InspectTracks,
        SearchEquipment,
        ReadyToReport,
        Reported
    };

    static constexpr int PatrolReportDialog = 5;
    PatrolQuest patrolQuest = PatrolQuest::NotStarted;
    enum class InteractionKind
    {
        None,
        Talk,
        PickHerbs,
        InspectTracks,
        InspectEquipment,
        InspectStoryAltar,
        Shrine
    };


    struct Interaction
    {
        InteractionKind kind = InteractionKind::None;
        int resident = -1;
    };

    Interaction ResolveInteraction() const;
    int FindResident(const char* contentId) const;

    const Point shrineEntrance{176, 152};
    enum class ShrineQuest
    {
        NotStarted,
        InspectAltar,
        FollowStoneTrail
    };

    ShrineQuest shrineQuest = ShrineQuest::NotStarted;
    const Point stoneTrailLocation{176, 183};

    bool IsShrineRoadOpen() const
    {
        return mode == Mode::Story && patrolQuest == PatrolQuest::Reported;
    }

    bool IsInsideShrineApproach(Point location) const
    {
        return location.x >= shrineEntrance.x - 12 && location.y > shrineEntrance.y;
    }

    bool IsForestRoadOpen() const
    {
        return mode == Mode::Story && herbQuest == HerbQuest::Complete;
    }

    bool CombatAvailable() const;
    int mapSize = 200;
    enum class SealQuest
    {
        AwaitingRequest,
        Hunting,
        ReadyToReport,
        Reported
    };

    SealQuest sealQuest = SealQuest::AwaitingRequest;
    bool IsShortcutOpen() const
    {
        return sealQuest == SealQuest::ReadyToReport || sealQuest == SealQuest::Reported;
    }

    bool IsTutorialComplete() const
    {
        return mode == Mode::Tutorial && sealQuest == SealQuest::Reported;
    }

    bool resetRequested = false;
    std::vector<Point> villageCenters;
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
    bool paused = false, dead = false, moving = false, herbalGift = false;
    int dialog = -1, speaker = -1, potions = 0, materials = 0;

    float hp = 100, elapsed = 0, clock = 0, hitTimer = 0, attackCD = 0, spellCD = 0, dashCD = 0, dashTime = 0;
    float slash = 0, noticeTime = 0, walkPhase = 0;
    bool meleePending = false;

    Point slashDirection;
    std::wstring notice;

    void CreateVillage();
    struct MonitorSnapshot;
    struct MonitorResult
    {
        double workerMs = 0;
        size_t bytes = 0;
        bool written = false;
    };

    static MonitorResult WriteMonitorSnapshot(MonitorSnapshot snapshot);
    void FinishMonitorSnapshot(bool wait);
    void PublishMonitorSnapshot();
    std::future<MonitorResult> monitorTask;
    std::chrono::steady_clock::time_point monitorPublishedAt{};
    unsigned long long monitorSequence = 0;
    void ResetVillage();
    void SpawnVillageEnemies();
    void UpdateResident(Resident& resident, float dt);
    void UpdateResidentInteractions(float dt);
    void EndResidentInteraction(Resident& resident, bool completed);
    void DrawVillageResident(const Resident& resident);
    const wchar_t* ResidentStateName(ResidentState state) const;
    std::wstring ResidentSpeech(const Resident& resident) const;
    void WalkResident(Resident& resident, Point target, float dt);
    void BuildResidentPath(Resident& resident, Point target);
    bool VillageSafe(Point p) const;
    bool VillageSight(Point a, Point b) const;
    void DamageEnemy(Enemy& enemy, float damage, bool playerCredit = true);
    void DamageResident(Resident& resident, float damage);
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
    bool MeleePathClear(Point start, Point target) const;
    void ResolveMeleeHit();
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
