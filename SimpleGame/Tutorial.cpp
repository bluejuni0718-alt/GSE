#include "stdafx.h"
#include "Tutorial.h"
#include "IsoProjection.h"
#include "Profiler.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cctype>
#include <cwchar>

namespace
{
    constexpr char ElderId[] = "NPC_ELDER";
    constexpr char HerbalistId[] = "NPC_HERBALIST";
    constexpr float HouseCollisionRadius = 2.3f;

    float Length(Point p)
    {
        return std::sqrt(p.x * p.x + p.y * p.y);
    }

    Point Unit(Point p)
    {
        float n = Length(p);
        return n > .0001f ? p * (1 / n) : Point(1, 0);
    }

    float Dot(Point a, Point b)
    {
        return a.x * b.x + a.y * b.y;
    }

    const Point ShortcutStart(16, 24);
    constexpr float ShortcutRadius = 3.8f;

    float SegmentDistance(Point p, Point a, Point b)
    {
        Point d = b - a;
        const float lengthSquared = Dot(d, d);
        if (lengthSquared == 0)
            return Length(p - a);

        float t = Dot(p - a, d) / lengthSquared;
        t = std::max(0.f, std::min(1.f, t));
        return Length(p - (a + d * t));
    }
}

Tutorial::Tutorial(Renderer& renderer, Mode mode)
    : mode(mode), villageTest(mode == Mode::VillageTest), mapSize(villageTest ? 400 : 200), r(renderer),
      playerActor(SpawnActor<Actor>(Point(10, 24), "Player")),
      shrineActor(SpawnActor<Actor>(Point(176, 176), "Shrine"))
{
    ConfigureActors();
    // The village sandbox doubles both axes of the existing 200x200 tutorial.
    road = {{10, 24}, {76, 24}, {76, 120}, {176, 120}, {176, 176}};
    branches = {
        {{76, 24}, {140, 24}}, {{140, 24}, {176, 52}}, {{76, 120}, {30, 145}}, {{30, 145}, {60, 180}}};
    if (mode == Mode::Story)
    {
        const Point bend(54, 38);
        branches.emplace_back(forestTrailMarker, bend);
        branches.emplace_back(bend, patrolEquipmentLocation);
    }

    for (Point location : {Point(6, 28),
                           Point(20, 14),
                           Point(26, 36),
                           Point(34, 20),
                           Point(125, 18),
                           Point(139, 28),
                           Point(68, 76)})
        houses.emplace_back(location, "House");
    residents.emplace_back(npc, 1, L"이장 · 만석", L"장승의 봉인이 훼손된 뒤로 숲에서 요괴가 내려오고 있소.")
        .contentId = ElderId;
    auto& herbalist = residents.emplace_back(
        Point(22, 28), 2, L"약초꾼 · 연화", L"산길에 들기 전 약을 챙기세요. 회복약 두 개를 드릴게요.");
    herbalist.contentId = HerbalistId;
    if (mode == Mode::Story)
    {
        herbalist.home = herbalist.GetActorLocation();
        herbalist.route = {{22, 24}, {45, 24}, {22, 24}, herbalist.home};
        herbalist.SetTickGroup(ActorTickGroup::Wildlife);
        auto* walker = &herbalist;
        herbalist.SetTickFunction(
            [this, walker](float dt)
            {
                if (!IsShrineRoadOpen())
                    return;

                const Point target = walker->route[walker->routeIndex];
                const Point delta = target - walker->GetActorLocation();
                const float distance = Length(delta);
                if (distance < .1f)
                {
                    walker->routeIndex = (walker->routeIndex + 1) % walker->route.size();
                    return;
                }

                const Point previous = walker->GetActorLocation();
                walker->direction = Unit(delta);
                Move(*walker, walker->direction * std::min(distance, walker->speed * dt));
                const float traveled = Length(walker->GetActorLocation() - previous);
                walker->walking = traveled > .0001f;
                walker->phase += traveled * 3;
            });
    }
    residents.emplace_back(
        Point(26, 42), 1, L"농부 · 돌쇠", L"노루와 산토끼는 먼저 덤비지 않아요. 놀라지 않게 지나가세요.")
        .contentId = "NPC_FARMER";
    residents.emplace_back(
        Point(130, 24), 4, L"보부상 · 덕수", L"동쪽 샛길에도 마을이 있소. 푸른 불을 따라가지는 마시오.")
        .contentId = "NPC_PEDDLER";
    residents.emplace_back(
        Point(76, 80), 3, L"나무꾼 · 길상", L"숲의 허깨비는 붉은 기운이 모인 뒤 공격하오. 옆으로 피하시오.")
        .contentId = "NPC_WOODCUTTER";
    residents.emplace_back(Point(165, 120),
                           2,
                           L"행각승 · 혜담",
                           L"요괴 넷을 물리치고 장승에 부적을 붙이시오. 산길이 다시 열릴 것이오.")
        .contentId = "NPC_MONK";
    if (villageTest)
        CreateVillage();
    unsigned seed = 1729;

    for (int i = 0; i < (villageTest ? 10800 : 5400); ++i)
    {
        seed = 1664525u * seed + 1013904223u;
        float x = 4 + (seed % unsigned((mapSize - 10) * 100)) / 100.f;
        seed = 1664525u * seed + 1013904223u;
        float y = 4 + (seed % unsigned((mapSize - 10) * 100)) / 100.f;
        Point p(x, y);
        bool nearHouse = false;

        for (const auto& house : houses)
            if (!house.IsPendingDestroy() && Length(p - house.GetActorLocation()) < 4)
                nearHouse = true;

        if (!Path(p, true) && !nearHouse)
            props.emplace_back(p, i % 5 == 0 ? 1 : 0, .85f + (i % 7) * .09f);
    }

    CreateRouteActors();
    Reset();
    BeginActors();
}

void Tutorial::Reset()
{
    playerActor->SetActorLocation({10, 24});
    camera = PlayerLocation();
    facing = {1, 0};
    mouse = {r.Width() * .5f, r.Height() * .55f - 18};
    hp = 100;
    potions = 0;
    materials = 0;
    sealQuest = SealQuest::AwaitingRequest;
    herbQuest = HerbQuest::Intro;
    patrolQuest = PatrolQuest::NotStarted;
    shrineQuest = ShrineQuest::NotStarted;
    const int herbalistIndex = mode == Mode::Story ? FindResident(HerbalistId) : -1;
    if (herbalistIndex >= 0)
    {
        auto& herbalist = residents[herbalistIndex];
        herbalist.SetActorLocation(herbalist.home);
        herbalist.direction = Point(1, 0);
        herbalist.routeIndex = 0;
        herbalist.walking = false;
        herbalist.phase = 0;
    }
    noticeTime = 0;
    dialog = -1;
    paused = dead = moving = herbalGift = false;
    elapsed = 0;
    clock = 0;
    walkPhase = 0;
    meleePending = false;
    speaker = -1;
    hitTimer = attackCD = spellCD = dashCD = dashTime = slash = 0;
    shots.clear();
    enemies.clear();
    if (mode != Mode::Story)
    {
        enemies.emplace_back(Point(54, 24), 0, 100.f);
        enemies.emplace_back(Point(76, 96), 0, 140.f);
        enemies.emplace_back(Point(80, 102), 1, 100.f);
        enemies.emplace_back(Point(176, 170), 2, 250.f);
    }
    animals.clear();
    const Point habitats[] = {
        {30, 28}, {36, 24}, {59, 27}, {72, 65}, {92, 119}, {128, 26}, {174, 140}, {32, 146}, {58, 176}};
    for (int i = 0; i < 9; ++i)
        animals.emplace_back(habitats[i], habitats[i], Point(1, 0), i % 3);
    if (villageTest)
        ResetVillage();
    ClearInput();
    Tell(L"등불이 켜진 마을에서 이장 만석을 찾아 대화하세요. [E]");
}

void Tutorial::ClearInput()
{
    for (bool& key : keys)
        key = false;
}

void Tutorial::Tell(const std::wstring& text)
{
    notice = text;
    noticeTime = 6;
}

int Tutorial::Kills() const
{
    int n = 0;

    for (const auto& e : enemies)
        if (e.questTarget && e.hp <= 0)
            ++n;
    return n;
}

bool Tutorial::Path(Point p, bool shortcut) const
{
    if (villageTest)
    {
        for (const auto& center : villageCenters)
            if (Length(p - center) < 8)
                return true;
        // Connected grid roads across the expanded world, independent of the tutorial gate.
        const float x = std::fmod(std::abs(p.x - 24), 64.f);
        const float y = std::fmod(std::abs(p.y - 24), 64.f);
        if (std::min(x, 64 - x) < 3 || std::min(y, 64 - y) < 3)
            return true;
    }
    for (size_t i = 1; i < road.size(); ++i)
        if (SegmentDistance(p, road[i - 1], road[i]) < 5.2f)
            return true;

    for (const auto& path : branches)
        if (SegmentDistance(p, path.first, path.second) < 4.5f)
            return true;

    if (Length(p - npc) < 12 || Length(p - Point(26, 36)) < 11 || Length(p - ShrineLocation()) < 9.4f ||
        Length(p - Point(76, 100)) < 10)
        return true;

    if (Length(p - Point(130, 24)) < 10 || Length(p - Point(30, 145)) < 9)
        return true;

    if (shortcut && SegmentDistance(p, ShortcutStart, ShrineLocation()) < ShortcutRadius)
        return true;

    return false;
}

bool Tutorial::GroundPassable(Point p) const
{
    if (p.x < 4 || p.y < 6 || p.x > mapSize - 4 || p.y > mapSize - 4)
        return false;

    for (const auto& house : houses)
        if (house.BlocksMovement() && !house.IsPendingDestroy() &&
            Length(p - house.GetActorLocation()) < HouseCollisionRadius)
            return false;

    return true;
}

bool Tutorial::Walkable(Point p) const
{
    if (!GroundPassable(p))
        return false;

    if (villageTest)
        return true;

    const bool forestRoadClosed = mode == Mode::Story ? !IsForestRoadOpen()
                                                      : sealQuest == SealQuest::AwaitingRequest;
    if (forestRoadClosed && p.x > ForestEntranceX)
        return false;

    if (mode == Mode::Story && !IsShrineRoadOpen() && IsInsideShrineApproach(p))
        return false;

    return Path(p, IsShortcutOpen());
}

void Tutorial::Move(Point& p, Point delta)
{
    // Small steps prevent dashes and projectiles from skipping narrow barriers.
    int steps = std::max(1, static_cast<int>(Length(delta) / .12f) + 1);
    delta = delta * (1.f / steps);

    for (int i = 0; i < steps; ++i)
    {
        Point next = p + Point(delta.x, 0);

        if (Walkable(next))
            p = next;
        next = p + Point(0, delta.y);

        if (Walkable(next))
            p = next;
    }
}

Point Tutorial::Project(Point p, float z) const
{
    return IsoProjection::Project(p, camera, {r.Width() * .5f, r.Height() * .55f}, z);
}

Point Tutorial::Aim() const
{
    Point d = mouse - Project(PlayerLocation(), 18);

    if (Length(d) < 4)
        return facing;

    return Unit(IsoProjection::UnprojectGround(d));
}

void Tutorial::Mouse(int x, int y, bool attack)
{
    mouse = {float(x), float(y)};

    if (attack)
        Attack();
}

void Tutorial::Key(unsigned char raw, bool down)
{
    unsigned char key = static_cast<unsigned char>(std::tolower(raw));

    if (!down)
    {
        keys[key] = false;
        return;
    }

    if (keys[key])
        return;

    keys[key] = true;

    if (key == 27)
    {
        if (resetRequested)
        {
            resetRequested = false;
            ClearInput();
            return;
        }
        if (dialog >= 0)
        {
            dialog = -1;
        }
        else if (!dead && !IsTutorialComplete())
            paused = !paused;
        ClearInput();
        return;
    }

    if (villageTest && key == 'n' && !dead && dialog < 0)
    {
        resetRequested = !resetRequested;
        ClearInput();
        return;
    }
    if (villageTest && resetRequested)
    {
        if (key == 13)
            Reset();
        return;
    }

    if (key == 13 && (dead || IsTutorialComplete()))
    {
        if (IsTutorialComplete())
            Reset();
        else
        {
            playerActor->SetActorLocation({20, 24});
            camera = PlayerLocation();
            hp = 100;
            potions = 3;
            dead = false;
            shots.clear();
            dashTime = slash = attackCD = spellCD = dashCD = 0;
            meleePending = false;
            hitTimer = 2;

            for (auto& e : enemies)
                if (!e.IsPendingDestroy() && e.hp > 0)
                {
                    e.SetActorLocation(e.home);
                    e.hp = e.maxHp;
                    e.windup = 0;
                    e.cooldown = 1;
                }

            ClearInput();
            Tell(L"마을에서 회복했습니다. 완료한 퀘스트 진행은 유지됩니다.");
        }

        return;
    }

    if (paused || dead || IsTutorialComplete() || resetRequested)
        return;

    if (key == 'e')
    {
        Interact();
        return;
    }

    if (dialog >= 0)
        return;

    if (key == 'q')
        Spell();

    if (key == 'r' && potions > 0 && hp < 100)
    {
        --potions;
        hp = std::min(100.f, hp + 55);
        Tell(L"회복약을 사용했습니다. 체력 55 회복.");
    }

    if (key == ' ' && dashCD <= 0)
    {
        Point screen(float(keys['d']) - float(keys['a']), float(keys['s']) - float(keys['w']));
        dashDirection =
            Length(screen) > .1f ? Unit(Point(screen.x + 2 * screen.y, 2 * screen.y - screen.x)) : facing;
        dashTime = .2f;
        dashCD = 1.6f;
    }
}

int Tutorial::NearbyResident() const
{
    int result = -1;
    float distance = 3;

    for (size_t i = 0; i < residents.size(); ++i)
    {
        if (residents[i].IsPendingDestroy() || residents[i].health <= 0 ||
            residents[i].state == ResidentState::Combat)
            continue;
        float d = Length(PlayerLocation() - residents[i].GetActorLocation());

        if (d < distance)
        {
            distance = d;
            result = int(i);
        }
    }

    return result;
}

int Tutorial::FindResident(const char* contentId) const
{
    for (size_t i = 0; i < residents.size(); ++i)
        if (!residents[i].IsPendingDestroy() && residents[i].contentId == contentId)
            return int(i);
    return -1;
}

Tutorial::Interaction Tutorial::ResolveInteraction() const
{
    if (dialog >= 0 || paused || dead || resetRequested || IsTutorialComplete())
        return {};

    const int nearby = NearbyResident();
    if (nearby >= 0)
        return {InteractionKind::Talk, nearby};

    const Point player = PlayerLocation();
    if (herbQuest == HerbQuest::Searching && Length(player - herbBundleLocation) < HerbPickupRange)
        return {InteractionKind::PickHerbs};
    if (patrolQuest == PatrolQuest::InspectTracks && Length(player - forestTrailMarker) < 2.f)
        return {InteractionKind::InspectTracks};
    if (patrolQuest == PatrolQuest::SearchEquipment && Length(player - patrolEquipmentLocation) < 2.f)
        return {InteractionKind::InspectEquipment};
    if (!shrineActor->IsPendingDestroy() && Length(player - ShrineLocation()) < 3.5f)
    {
        if (mode == Mode::Story && shrineQuest == ShrineQuest::InspectAltar)
            return {InteractionKind::InspectStoryAltar};
        if (mode != Mode::Story && sealQuest != SealQuest::AwaitingRequest)
            return {InteractionKind::Shrine};
    }
    return {};
}

void Tutorial::Interact()
{
    if (speaker >= 0 && residents[speaker].IsPendingDestroy())
    {
        dialog = speaker = -1;
        return;
    }
    if (dialog >= 10)
    {
        if (speaker >= 0 && residents[speaker].contentId == HerbalistId && !herbalGift)
        {
            potions += 2;
            hp = 100;
            herbalGift = true;
            Tell(L"연화에게 회복약 두 개를 받았습니다. 체력도 회복되었습니다.");
        }

        dialog = -1;
        speaker = -1;
        return;
    }

    if (dialog >= 0)
    {
        if (dialog == HerbOfferDialog)
        {
            herbQuest = HerbQuest::Searching;
            enemies.emplace_back(Point(33, 24), 0, 50.f).questTarget = false;
            dialog = speaker = -1;
            Tell(L"의뢰 수락: 숲 입구의 약초 꾸러미를 찾아오세요.");
        }
        else if (dialog == HerbReportDialog && herbQuest == HerbQuest::ReadyToReport)
        {
            herbQuest = HerbQuest::Complete;
            ++potions;
            dialog = speaker = -1;
            Tell(L"회복약 한 개를 받았습니다. 동쪽 큰길의 숲 입구가 열렸습니다.");
        }
        else if (dialog == PatrolReportDialog && patrolQuest == PatrolQuest::ReadyToReport)
        {
            patrolQuest = PatrolQuest::Reported;
            dialog = speaker = -1;
            ClearInput();
            Tell(L"제단 길이 열렸습니다. 연화는 다시 숲길로 약초를 캐러 갑니다.");
        }
        else if (dialog == 0)
            dialog = 1;
        else if (dialog == 1)
        {
            sealQuest = SealQuest::Hunting;
            potions += 3;
            dialog = -1;
            Tell(L"의뢰 수락: 요괴 네 마리를 물리치고 장승의 봉인을 복구하세요.");
        }
        else if (dialog == 2 && sealQuest == SealQuest::ReadyToReport)
        {
            dialog = speaker = -1;
            sealQuest = SealQuest::Reported;
            materials += 5;
            ClearInput();
        }

        return;
    }

    const Interaction interaction = ResolveInteraction();
    speaker = interaction.resident;

    if (villageTest && speaker >= 0 && !residents[speaker].interactionLabel.empty())
        EndResidentInteraction(residents[speaker], false);

    if (speaker >= 0)
    {
        if (residents[speaker].contentId == ElderId)
        {
            if (villageTest && sealQuest == SealQuest::Reported)
            {
                dialog = 10;
                ClearInput();
                return;
            }
            if (mode == Mode::Story)
            {
                if (herbQuest == HerbQuest::Intro)
                    herbQuest = HerbQuest::Offered;

                if (herbQuest == HerbQuest::Offered)
                    dialog = HerbOfferDialog;
                else if (herbQuest == HerbQuest::ReadyToReport)
                    dialog = HerbReportDialog;
                else if (herbQuest == HerbQuest::Searching)
                    Tell(L"숲 입구 큰길 오른쪽에서 약초 꾸러미를 찾아보시오.");
                else if (patrolQuest == PatrolQuest::NotStarted)
                    Tell(L"순찰대가 동쪽 숲길로 갔소. 열린 입구를 지나 흔적을 살펴보시오.");
                else if (patrolQuest == PatrolQuest::InspectTracks)
                    Tell(L"순찰대가 지나간 흔적은 숲길을 따라가면 보일 것이오.");
                else if (patrolQuest == PatrolQuest::SearchEquipment)
                    Tell(L"발자국이 향한 고갯길에서 순찰 장비를 찾아보시오.");
                else if (patrolQuest == PatrolQuest::ReadyToReport)
                    dialog = PatrolReportDialog;
                else
                    Tell(L"고갯길을 넘어 열린 입구를 지나면 오래된 제단이 보일 거요.");

                ClearInput();
                return;
            }

            dialog = IsShortcutOpen() ? 2 : 0;

            if (sealQuest == SealQuest::Hunting)
            {
                dialog = -1;
                Tell(L"숲길의 요괴 네 마리를 물리친 뒤 장승을 조사하세요.");
            }
        }
        else
            dialog = 10;
        ClearInput();
    }
    else if (interaction.kind == InteractionKind::PickHerbs)
    {
        herbQuest = HerbQuest::ReadyToReport;
        Tell(L"약초 꾸러미를 찾았습니다. 이장 만석에게 돌아가세요.");
    }
    else if (interaction.kind == InteractionKind::InspectTracks)
    {
        patrolQuest = PatrolQuest::SearchEquipment;
        enemies.emplace_back(Point(65, 24), 0, 75.f).questTarget = false;
        enemies.emplace_back(Point(75, 24), 0, 75.f).questTarget = false;
        Tell(L"고갯길로 간 발자국이다. 요괴가 있는 큰길이나 옆 샛길로 갈 수 있다.");
    }
    else if (interaction.kind == InteractionKind::InspectEquipment)
    {
        patrolQuest = PatrolQuest::ReadyToReport;
        Tell(L"장비에 오래된 제단을 가리키는 표식이 있습니다. 만석에게 보고하세요.");
    }
    else if (interaction.kind == InteractionKind::InspectStoryAltar)
    {
        shrineQuest = ShrineQuest::FollowStoneTrail;
        Tell(L"제단 뒤에서 안개에 묻힌 돌길이 드러났습니다. 폐허로 이어지는 흔적입니다.");
    }
    else if (interaction.kind == InteractionKind::Shrine)
    {
        if (sealQuest == SealQuest::Hunting && Kills() == 4)
        {
            sealQuest = SealQuest::ReadyToReport;
            shots.clear();
            hp = 100;
            Tell(L"봉인이 복구되었습니다! 열린 지름길로 이장에게 돌아가세요.");
        }
        else if (sealQuest == SealQuest::Hunting)
            Tell(L"봉인을 복구하려면 요괴 네 마리를 모두 물리쳐야 합니다.");
        else if (IsShortcutOpen())
            Tell(L"장승에 온기가 돌아왔습니다. 이장에게 돌아가세요.");
    }
}

bool Tutorial::CombatAvailable() const
{
    return villageTest || sealQuest != SealQuest::AwaitingRequest ||
           (mode == Mode::Story && herbQuest != HerbQuest::Intro && herbQuest != HerbQuest::Offered);
}

void Tutorial::Attack()
{
    if (paused || dead || IsTutorialComplete() || resetRequested || dialog >= 0 || attackCD > 0 ||
        !CombatAvailable())
        return;

    facing = Aim();
    slashDirection = facing;
    attackCD = .48f;
    meleePending = true;
}

bool Tutorial::MeleePathClear(Point start, Point target) const
{
    if (!GroundPassable(start) || !GroundPassable(target))
        return false;

    // Match movement collision and test the whole segment, including building edges.
    for (const auto& house : houses)
        if (house.BlocksMovement() && !house.IsPendingDestroy() &&
            SegmentDistance(house.GetActorLocation(), start, target) < HouseCollisionRadius)
            return false;

    return true;
}

void Tutorial::ResolveMeleeHit()
{
    slash = .2f;
    const Point origin = PlayerLocation();

    for (auto& e : enemies)
        if (!e.IsPendingDestroy() && e.hp > 0 && Length(e.GetActorLocation() - origin) < 2.1f &&
            Dot(Unit(e.GetActorLocation() - origin), slashDirection) > .05f &&
            MeleePathClear(origin, e.GetActorLocation()))
        {
            DamageEnemy(e, 25);
        }

    if (villageTest)
        for (auto& resident : residents)
            if (!resident.IsPendingDestroy() && resident.Hostile() && resident.health > 0 &&
                Length(resident.GetActorLocation() - origin) < 2.1f &&
                Dot(Unit(resident.GetActorLocation() - origin), slashDirection) > .05f &&
                MeleePathClear(origin, resident.GetActorLocation()))
                DamageResident(resident, 25);

    for (auto& animal : animals)
        if (!animal.IsPendingDestroy() && animal.hp > 0 &&
            Length(animal.GetActorLocation() - origin) < 2.1f &&
            Dot(Unit(animal.GetActorLocation() - origin), slashDirection) > .05f &&
            MeleePathClear(origin, animal.GetActorLocation()))
        {
            animal.hp = std::max(0.f, animal.hp - 25);
            animal.fear = 5;
            Tell(L"야생동물은 공격받으면 도망갑니다. 요괴 처치 수에는 포함되지 않습니다.");
        }
}

void Tutorial::Spell()
{
    if (spellCD > 0 || !CombatAvailable())
        return;

    facing = Aim();
    shots.emplace_back(PlayerLocation() + facing * .45f, facing * 9, 1.8f, false);
    spellCD = 3;
}

void Tutorial::Hurt(float amount)
{
    if (hitTimer > 0 || dashTime > 0 || dead)
        return;

    hp = std::max(0.f, hp - amount);
    hitTimer = .85f;

    if (hp == 0)
    {
        dead = true;
        meleePending = false;
        ClearInput();
    }
}

void Tutorial::Update(float dt)
{
    if (speaker >= 0 && residents[speaker].IsPendingDestroy())
        dialog = speaker = -1;
    if (paused || dead || IsTutorialComplete() || resetRequested || dialog >= 0)
        return;

    elapsed += dt;
    clock += dt;
    noticeTime = std::max(0.f, noticeTime - dt);
    TickActors(dt);
    if (villageTest)
        UpdateResidentInteractions(dt);
    shots.RemoveDestroyed();
    enemies.RemoveDestroyed();
    animals.RemoveDestroyed();
    // Dialogue roles use stable resident indices; retain their inactive handles.
    props.RemoveDestroyed();
    houses.RemoveDestroyed();
}

void Tutorial::UpdatePlayer(float dt)
{
    if (paused || dead || IsTutorialComplete() || dialog >= 0)
        return;

    auto decay = [dt](float& value)
    {
        value = std::max(0.f, value - dt);
    };
    decay(hitTimer);
    decay(attackCD);
    decay(spellCD);
    decay(dashCD);
    decay(slash);
    if (meleePending && attackCD <= .264f)
    {
        meleePending = false;
        ResolveMeleeHit();
    }
    Point previous = PlayerLocation();
    Point input(float(keys['d']) - float(keys['a']), float(keys['s']) - float(keys['w']));

    if (dashTime > 0)
    {
        Move(*playerActor, dashDirection * (11 * dt));
        decay(dashTime);
    }
    else if (Length(input) > .1f)
    {
        facing = Unit(Point(input.x + 2 * input.y, 2 * input.y - input.x));
        Move(*playerActor, facing * (3.8f * dt));
    }

    const Point current = PlayerLocation();
    if (IsForestRoadOpen() && patrolQuest == PatrolQuest::NotStarted &&
        previous.x <= ForestEntranceX && current.x > ForestEntranceX)
    {
        patrolQuest = PatrolQuest::InspectTracks;
        Tell(L"제2장 · 숲길의 흔적");
    }

    if (IsShrineRoadOpen() && shrineQuest == ShrineQuest::NotStarted &&
        !IsInsideShrineApproach(previous) && IsInsideShrineApproach(current))
    {
        shrineQuest = ShrineQuest::InspectAltar;
        Tell(L"제3장 · 잠든 제단");
    }

    float traveled = Length(current - previous);
    moving = traveled > .0001f;
    walkPhase += traveled * 3;
    camera = camera + (current - camera) * (1 - std::exp(-9 * dt));
}

void Tutorial::UpdateAnimal(Animal& animal, float dt)
{
    animal.walking = false;
    auto decay = [dt](float& value)
    {
        value = std::max(0.f, value - dt);
    };

    size_t i = animal.wanderIndex;

    if (animal.hp <= 0)
        return;
    decay(animal.fear);
    Point direction;

    if (animal.fear > 0 || Length(PlayerLocation() - animal.GetActorLocation()) < 2.5f)
        direction = Unit(animal.GetActorLocation() - PlayerLocation());
    else if (Length(animal.GetActorLocation() - animal.home) > 4)
        direction = Unit(animal.home - animal.GetActorLocation());
    else
        direction = Unit(Point(std::sin(clock * .32f + i * 2.1f), std::cos(clock * .25f + i * 1.7f)));
    bool walking = animal.fear > 0 || Length(PlayerLocation() - animal.GetActorLocation()) < 2.5f ||
                   std::sin(clock * .8f + i) > -.25f;

    if (walking)
    {
        float speed = (animal.fear > 0 ? 4.8f : 1.f) * (animal.kind == 1 ? 1.2f : 1.f);
        Point next = animal.GetActorLocation() + direction * (speed * dt);

        if (GroundPassable(next) && Path(next, true))
        {
            animal.SetActorLocation(next);
            animal.direction = direction;
            animal.phase += speed * dt * 5;
            animal.walking = true;
        }
    }
}

void Tutorial::UpdateEnemy(Enemy& e, float dt)
{
    e.walking = false;
    e.attackRecovery = std::max(0.f, e.attackRecovery - dt);
    const Point previous = e.GetActorLocation();
    const auto trackMovement = [&]()
    {
        const Point delta = e.GetActorLocation() - previous;
        const float distance = Length(delta);
        e.walking = distance > .0001f;
        if (e.walking)
        {
            e.direction = Unit(delta);
            e.walkPhase += distance * .5f;
        }
    };
    if (!CombatAvailable())
        return;

    auto decay = [dt](float& value)
    {
        value = std::max(0.f, value - dt);
    };

    if (e.hp <= 0)
    {
        if (villageTest && !e.questTarget)
        {
            decay(e.respawn);
            if (e.respawn <= 0 && Length(PlayerLocation() - e.home) > 15)
            {
                e.SetActorLocation(e.home);
                e.hp = e.maxHp;
                e.windup = e.flash = e.attackRecovery = 0;
                e.cooldown = 2;
            }
        }
        return;
    }
    if (villageTest && (VillageSafe(PlayerLocation()) || Length(PlayerLocation() - e.home) > 14))
    {
        e.windup = 0;
        if (Length(e.GetActorLocation() - e.home) > .3f)
            Move(e, Unit(e.home - e.GetActorLocation()) * dt * 2);
        trackMovement();
        return;
    }
    decay(e.flash);
    decay(e.cooldown);
    float distance = Length(PlayerLocation() - e.GetActorLocation());

    if (e.windup > 0)
    {
        e.windup -= dt;

        if (e.windup <= 0)
        {
            if (e.kind == 1 && (!villageTest || VillageSight(e.GetActorLocation(), PlayerLocation())))
                shots.emplace_back(e.GetActorLocation(), e.aim * 4.2f, 3.2f, true);
            else if (distance < 2.3f &&
                     (!villageTest || VillageSight(e.GetActorLocation(), PlayerLocation())) &&
                     Dot(Unit(PlayerLocation() - e.GetActorLocation()), e.aim) > -.15f)
                Hurt(e.kind == 2 ? 24.f : 16.f);
            e.cooldown = e.kind == 2 ? 1.6f : 2.1f;
            e.attackRecovery = .25f;
        }
    }
    else if (distance < 8 && Length(PlayerLocation() - e.home) < 11)
    {
        float range = e.kind == 1 ? 5.5f : 1.6f;

        if (distance > range)
            Move(e, Unit(PlayerLocation() - e.GetActorLocation()) * (e.kind == 2 ? 1.3f : 1.55f) * dt);
        else if (e.cooldown <= 0)
        {
            e.windup = e.kind == 1 ? 1.f : .8f;
            e.aim = Unit(PlayerLocation() - e.GetActorLocation());
        }
    }
    else if (Length(e.GetActorLocation() - e.home) > .2f)
        Move(e, Unit(e.home - e.GetActorLocation()) * dt);
    trackMovement();
}

void Tutorial::UpdateShot(Shot& shot, float dt)
{
    if (!CombatAvailable())
        return;

    shot.life -= dt;
    int steps = std::max(1, static_cast<int>(Length(shot.velocity) * dt / .15f) + 1);

    for (int i = 0; i < steps && shot.life > 0; ++i)
    {
        shot.SetActorLocation(shot.GetActorLocation() + shot.velocity * (dt / steps));

        if (!Walkable(shot.GetActorLocation()) ||
            (villageTest && shot.hostile && VillageSafe(shot.GetActorLocation())))
        {
            shot.life = 0;
            break;
        }

        if (shot.hostile)
        {
            if (Length(shot.GetActorLocation() - PlayerLocation()) < .55f)
            {
                Hurt(14);
                shot.life = 0;
            }
        }
        else
            for (auto& e : enemies)
                if (!e.IsPendingDestroy() && e.hp > 0 &&
                    Length(shot.GetActorLocation() - e.GetActorLocation()) < .75f)
                {
                    DamageEnemy(e, 40);
                    shot.life = 0;

                    break;
                }

        if (villageTest && !shot.hostile && shot.life > 0)
            for (auto& resident : residents)
                if (resident.Hostile() && resident.health > 0 &&
                    Length(shot.GetActorLocation() - resident.GetActorLocation()) < .75f)
                {
                    DamageResident(resident, 40);
                    shot.life = 0;
                    break;
                }

        if (!shot.hostile && shot.life > 0)
            for (auto& animal : animals)
                if (!animal.IsPendingDestroy() && animal.hp > 0 &&
                    Length(shot.GetActorLocation() - animal.GetActorLocation()) < .7f)
                {
                    animal.hp = std::max(0.f, animal.hp - 40);
                    animal.fear = 5;
                    shot.life = 0;
                    Tell(L"야생동물은 요괴가 아닙니다. 먼저 공격하지 않으니 지나가세요.");
                    break;
                }
    }

    if (shot.life <= 0)
        shot.Destroy();
}

void Tutorial::GroundDiamond(Point p, float radius, Color c)
{
    r.Quad(Project(p + Point(-radius, -radius)),
           Project(p + Point(radius, -radius)),
           Project(p + Point(radius, radius)),
           Project(p + Point(-radius, radius)),
           c);
}

void Tutorial::Tree(const Prop& prop)
{
    if (villageTest)
    {
        r.Scenery(Project(prop.GetActorLocation()), prop.kind, prop.size);
        return;
    }
    Point p = Project(prop.GetActorLocation());
    float s = prop.size;

    if (prop.kind == 1)
    {
        r.Ellipse(p, 25 * s, 12 * s, Color(.025f, .04f, .045f, .4f));
        r.Quad(p + Point(-20, -3) * s,
               p + Point(-12, -24) * s,
               p + Point(12, -28) * s,
               p + Point(24, -6) * s,
               Color(.24f, .29f, .28f));
        r.Triangle(
            p + Point(-12, -24) * s, p + Point(0, -9) * s, p + Point(12, -28) * s, Color(.33f, .38f, .35f));
        return;
    }

    // Fade foreground foliage near the hero, keeping the feet-based painter order.
    Point hero = Project(PlayerLocation());
    float alpha = (std::abs(hero.x - p.x) < 65 && hero.y < p.y && hero.y > p.y - 160 * s) ? .3f : 1.f;
    r.Ellipse(p, 25 * s, 12 * s, Color(.02f, .035f, .04f, .3f));
    r.Rect(p.x - 5 * s, p.y - 85 * s, 10 * s, 85 * s, Color(.19f, .17f, .14f, alpha));

    for (int layer = 0; layer < 3; ++layer)
    {
        float y = p.y - (48 + layer * 29) * s, wide = (45 - layer * 8) * s;
        r.Triangle({p.x - wide, y},
                   {p.x + wide, y},
                   {p.x - 7 * s, y - 68 * s},
                   Color(.08f + layer * .018f, .19f + layer * .012f, .17f + layer * .013f, alpha));
        r.Triangle(
            {p.x, y - 58 * s}, {p.x + wide, y}, {p.x + 7 * s, y}, Color(.13f, .25f, .21f, alpha * .7f));
    }
}

void Tutorial::House(Point world)
{
    Point p = Project(world);
    if (r.ModelSprite(p, "Example_House", 0, 224))
        return;

    r.Ellipse(p + Point(6, 8), 115, 38, Color(.015f, .025f, .028f, .5f));

    // Stone plinth, plaster walls, exposed beams and patterned paper windows.
    r.MaterialQuad(
        p + Point(-85, -14), p + Point(0, 25), p + Point(85, -14), p + Point(0, -54), Renderer::Stone, 3, 2);
    r.MaterialQuad(p + Point(-78, -24),
                   p + Point(0, 12),
                   p + Point(0, -66),
                   p + Point(-78, -102),
                   Renderer::Plaster,
                   2,
                   2,
                   Color(1, .96f, .88f));
    r.MaterialQuad(p + Point(0, 12),
                   p + Point(78, -24),
                   p + Point(78, -102),
                   p + Point(0, -66),
                   Renderer::Plaster,
                   2,
                   2,
                   Color(.69f, .74f, .73f));

    for (int i = 0; i <= 3; ++i)
    {
        float x = -78 + i * 26.f;
        r.MaterialQuad(p + Point(x, -24 + (x + 78) * .46f),
                       p + Point(x + 5, -22 + (x + 78) * .46f),
                       p + Point(x + 5, -100 + (x + 78) * .46f),
                       p + Point(x, -102 + (x + 78) * .46f),
                       Renderer::Wood,
                       1,
                       3);
    }

    r.MaterialQuad(
        p + Point(0, 12), p + Point(5, 10), p + Point(5, -68), p + Point(0, -66), Renderer::Wood, 1, 3);
    r.MaterialQuad(p + Point(73, -22),
                   p + Point(78, -24),
                   p + Point(78, -102),
                   p + Point(73, -100),
                   Renderer::Wood,
                   1,
                   3);
    r.Quad(p + Point(18, -13),
           p + Point(56, -31),
           p + Point(56, -72),
           p + Point(18, -54),
           Color(.75f, .52f, .27f));

    for (int x = 18; x <= 56; x += 8)
        r.Line(p + Point(float(x), -13 - (x - 18) * .47f),
               p + Point(float(x), -54 - (x - 18) * .47f),
               2,
               Color(.25f, .19f, .13f));

    for (int y = 0; y < 4; ++y)
        r.Line(p + Point(18.f, -17.f - y * 10), p + Point(56.f, -35.f - y * 10), 2, Color(.25f, .19f, .13f));
    r.MaterialQuad(p + Point(-68, -37),
                   p + Point(-35, -22),
                   p + Point(-35, -69),
                   p + Point(-68, -84),
                   Renderer::Wood,
                   2,
                   2,
                   Color(.7f, .75f, .7f));
    r.Ellipse(p + Point(-41, -45), 2, 3, Color(.82f, .62f, .27f));

    // Opposing roof slopes have independent texture coordinates and lighting.
    r.MaterialQuad(p + Point(-106, -94),
                   p + Point(-13, -147),
                   p + Point(99, -98),
                   p + Point(0, -45),
                   Renderer::Roof,
                   5,
                   3,
                   Color(.88f, .97f, 1));
    r.MaterialQuad(p + Point(-13, -147),
                   p + Point(8, -158),
                   p + Point(117, -108),
                   p + Point(99, -98),
                   Renderer::Roof,
                   5,
                   1,
                   Color(.58f, .67f, .7f));
    r.Line(p + Point(-109, -98), p + Point(0, -45), 5, Color(.37f, .43f, .43f));
    r.Line(p + Point(0, -45), p + Point(112, -102), 5, Color(.27f, .34f, .36f));

    for (int i = 0; i < 12; ++i)
    {
        float t = i / 11.f;
        r.Ellipse(p + Point(-106 + 106 * t, -95 + 50 * t), 4, 2, Color(.4f, .46f, .45f));
    }

    r.Line(p + Point(-13, -150), p + Point(104, -101), 6, Color(.32f, .39f, .4f));
    r.MaterialQuad(
        p + Point(-16, 15), p + Point(9, 27), p + Point(40, 12), p + Point(15, 0), Renderer::Stone, 2, 1);
}

namespace
{
    int SpriteDirection(Point direction)
    {
        Point screen(direction.x - direction.y, (direction.x + direction.y) * .5f);

        if (std::abs(screen.x) > std::abs(screen.y))
            return screen.x < 0 ? 2 : 3;

        return screen.y < 0 ? 1 : 0;
    }
}

void Tutorial::DrawCharacter(Point world, int kind, float flash)
{
    Point p = Project(world);
    float bob = std::sin(clock * 3 + world.x) * 2;
    r.Ellipse(p, 18, 8, Color(.01f, .02f, .025f, .5f));

    if (kind == 3)
    {
        for (int i = 4; i > 0; --i)
            r.Ellipse(p + Point(0, -27 + bob), i * 12.f, i * 10.f, Color(.15f, .8f, .72f, .035f));

        for (int i = 0; i < 3; ++i)
            r.Triangle(p + Point(-13 + i * 6.f, -20 + bob),
                       p + Point(12, -22 + bob),
                       p + Point(-8 + i * 10.f, -58 + bob - std::sin(clock * 6 + i) * 8),
                       Color(.1f, .68f, .65f, .65f));
        r.Ellipse(p + Point(0, -27 + bob), 10, 15, flash > 0 ? Color(1, 1, 1) : Color(.54f, .95f, .79f));
        r.Rect(p.x - 5, p.y - 30 + bob, 3, 4, Color(.03f, .12f, .13f));
        r.Rect(p.x + 3, p.y - 30 + bob, 3, 4, Color(.03f, .12f, .13f));
        return;
    }

    int frame = 0, style = 0;
    Point direction = facing;

    if (kind == 0)
    {
        frame = slash > 0 ? 7 : moving ? 1 + int(walkPhase) % 6 : 0;
        direction = slash > 0 ? slashDirection : facing;
    }
    else if (kind == 1)
    {
        style = 1;
        direction = {0, 1};
    }
    else
    {
        style = kind == 4 ? 6 : 5;
        direction = Unit(PlayerLocation() - world);

        for (const auto& e : enemies)
            if (Length(e.GetActorLocation() - world) < .01f)
            {
                frame = e.windup > 0
                            ? 7
                            : (Length(PlayerLocation() - world) < 8 && Length(PlayerLocation() - world) > 1.6f
                                   ? 1 + int(clock * 8) % 6
                                   : 0);
                break;
            }
    }

    if (kind == 0)
    {
        const bool attacking = attackCD > 0;
        const auto motion = attacking ? Renderer::Motion::Attack
                            : moving  ? Renderer::Motion::Walk
                                      : Renderer::Motion::Idle;
        const float phase = attacking ? 1 - attackCD / .48f : walkPhase / 6.f;
        if (r.AnimatedModel(p,
                            "PLAYER",
                            SpriteDirection(attacking ? slashDirection : facing),
                            motion,
                            phase,
                            128,
                            flash > 0 ? Color(1, .65f, .55f) : Color(1, 1, 1)))
            return;
    }

    r.Person(p, style, SpriteDirection(direction), frame, flash > 0 ? Color(1, .65f, .55f) : Color(1, 1, 1));
}

void Tutorial::Wildlife(const Animal& animal)
{
    Point p = Project(animal.GetActorLocation());
    float face = (animal.direction.x - animal.direction.y) < 0 ? -1.f : 1.f;

    if (animal.hp <= 0)
    {
        r.Ellipse(p, 17, 7, Color(.24f, .2f, .16f, .7f));
        return;
    }

    float gait = std::sin(animal.phase) * 4;
    r.Ellipse(p, animal.kind == 1 ? 12.f : 23.f, 8, Color(.015f, .025f, .02f, .38f));

    const char* animalModels[] = {"Stag", "Hare", "WildBoar", "Tiger", "Wolf", "VillageDog", "Doe"};
    const float animalSizes[] = {128, 72, 112, 128, 112, 96, 120};
    if (animal.kind >= 0 && animal.kind < 7)
    {
        const auto motion = !animal.walking   ? Renderer::Motion::Idle
                            : animal.fear > 0 ? Renderer::Motion::Run
                                              : Renderer::Motion::Walk;
        if (r.AnimatedModel(p,
                            animalModels[animal.kind],
                            SpriteDirection(animal.direction),
                            motion,
                            animal.phase / 6.2831853f,
                            animalSizes[animal.kind]))
            return;
    }
    if (animal.kind == 0 && r.ModelSprite(p, "Stag", SpriteDirection(animal.direction), 100))
        return;

    if (animal.kind == 1)
    { // Mountain hare: long ears, hindquarters, white tail.
        r.Ellipse(p + Point(-face * 4, -13 - std::abs(gait)), 14, 11, Color(.54f, .48f, .36f));
        r.Ellipse(p + Point(face * 10, -21 - std::abs(gait)), 8, 8, Color(.63f, .57f, .45f));

        for (int i = 0; i < 2; ++i)
        {
            r.Ellipse(p + Point(face * (9 + i * 6), -35 - std::abs(gait)), 3, 12, Color(.52f, .46f, .35f));
            r.Ellipse(p + Point(face * (9 + i * 6), -35 - std::abs(gait)), 1, 8, Color(.74f, .61f, .52f));
        }

        r.Ellipse(p + Point(-face * 17, -12), 5, 5, Color(.8f, .78f, .66f));
        r.Ellipse(p + Point(face * 14, -24 - std::abs(gait)), 2, 2, Color(.025f, .03f, .025f));
        r.Line(p + Point(-face * 5, -5), p + Point(face * (6 + gait), 0), 4, Color(.43f, .38f, .28f));
    }
    else
    {
        bool deer = animal.kind == 0;
        Color fur = deer ? Color(.54f, .34f, .19f) : Color(.29f, .25f, .2f);

        for (int i = 0; i < 4; ++i)
        {
            float x = -14 + i * 9.f;
            float step = (i % 2 ? gait : -gait);
            r.Line(p + Point(x, -18), p + Point(x + step, -2), deer ? 3.f : 5.f, Color(.22f, .18f, .13f));
        }

        r.Ellipse(p + Point(0, deer ? -26.f : -19.f), deer ? 22.f : 25.f, deer ? 12.f : 15.f, fur);
        r.Ellipse(p + Point(face * 20, deer ? -35.f : -24.f), deer ? 7.f : 12.f, deer ? 17.f : 10.f, fur);
        r.Ellipse(p + Point(face * 26, deer ? -44.f : -24.f),
                  9,
                  6,
                  deer ? Color(.66f, .44f, .25f) : Color(.37f, .31f, .26f));
        r.Ellipse(p + Point(face * 30, deer ? -46.f : -27.f), 2, 2, Color(.025f, .03f, .025f));
        r.Triangle(p + Point(face * 14, -42), p + Point(face * 17, -53), p + Point(face * 24, -44), fur);

        if (deer)
        {
            r.Line(p + Point(face * 20, -47), p + Point(face * 18, -63), 2, Color(.6f, .51f, .36f));
            r.Line(p + Point(face * 18, -57), p + Point(face * 11, -61), 2, Color(.6f, .51f, .36f));
            r.Ellipse(p + Point(-face * 18, -27), 5, 7, Color(.79f, .7f, .52f));
        }
        else
        {
            for (int i = 0; i < 7; ++i)
                r.Line(
                    p + Point(-17 + i * 5.f, -29), p + Point(-18 + i * 5.f, -36), 2, Color(.14f, .13f, .11f));
            r.Line(p + Point(face * 29, -20), p + Point(face * 32, -27), 2, Color(.85f, .81f, .64f));
        }
    }
}

void Tutorial::Draw()
{
    PublishMonitorSnapshot();
    if (villageTest)
    {
        int livingResidents = 0, livingEnemies = 0;
        for (const auto& resident : residents)
            if (!resident.IsPendingDestroy() && resident.health > 0)
                ++livingResidents;
        for (const auto& enemy : enemies)
            if (!enemy.IsPendingDestroy() && enemy.hp > 0)
                ++livingEnemies;
        Profiler::Get().Record(ProfileMetric::VillageResidents, livingResidents);
        Profiler::Get().Record(ProfileMetric::VillageEnemies, livingEnemies);
    }
    r.Begin(Color(.055f, .085f, .10f));
    DrawActors(r,
               [this](Point location)
               {
                   return Project(location);
               },
               [this](Point screen)
               {
                   return IsoProjection::UnprojectGround(screen - Project(Point()));
               });
    r.Flush();
}

void Tutorial::DrawTerrain()
{
    const int pathState = IsShortcutOpen() ? 1 : 0;
    const bool shortcutChanged = terrainPathState >= 0 && terrainPathState != pathState;
    terrainPathState = pathState;

    const auto materialAt = [&](Point tile, bool shortcut)
    {
        if (Length(tile - npc) < 10 || Length(tile - Point(130, 24)) < 9)
            return Renderer::Stone;
        return Path(tile, shortcut) ? Renderer::Dirt : Renderer::Grass;
    };

    const Point offset = Project(Point());
    const int chunks = (mapSize + 31) / 32;
    r.BeginCachedGeometryPass(offset);
    for (bool visiblePass : {true, false})
    {
        if (!visiblePass && !r.CanPrepareCachedGeometry())
            break;

        for (int cy = 0; cy < chunks; ++cy)
            for (int cx = 0; cx < chunks; ++cx)
            {
                const int x0 = cx * 32, y0 = cy * 32;
                const int x1 = std::min(mapSize, x0 + 32), y1 = std::min(mapSize, y0 + 32);
                if (shortcutChanged && visiblePass)
                {
                    bool changed = false;
                    for (int y = y0; y < y1 && !changed; ++y)
                        for (int x = x0; x < x1; ++x)
                        {
                            const Point tile{float(x), float(y)};
                            if (SegmentDistance(tile, ShortcutStart, ShrineLocation()) < ShortcutRadius &&
                                materialAt(tile, false) != materialAt(tile, true))
                            {
                                changed = true;
                                break;
                            }
                        }
                    if (changed)
                        r.InvalidateCachedGeometry(this, cx, cy);
                }

                const bool visible = IsoProjection::IsChunkVisible(x0, y0, x1, y1, offset, r.Width(), r.Height());
                if (visible != visiblePass)
                    continue;

                if (!visible && (!r.CanPrepareCachedGeometry() ||
                    !IsoProjection::IsChunkVisible(x0, y0, x1, y1, offset, r.Width(), r.Height(), 192.f)))
                    continue;

                r.DrawCachedGeometry(this, cx, cy,
                                     visible,
                                     [&]()
                                     {
                                         for (int x = x0; x < x1; ++x)
                                             for (int y = y0; y < y1; ++y)
                                             {
                                                 const Point world{float(x), float(y)};
                                                 const auto material = materialAt(world, pathState != 0);
                                                 const float shade = .84f + ((x * 17 + y * 31) % 13) * .009f;
                                                 r.MaterialQuad(IsoProjection::ProjectGround(world + Point(-.5f, -.5f)),
                                                                IsoProjection::ProjectGround(world + Point(.5f, -.5f)),
                                                                IsoProjection::ProjectGround(world + Point(.5f, .5f)),
                                                                IsoProjection::ProjectGround(world + Point(-.5f, .5f)),
                                                                material,
                                                                1,
                                                                1,
                                                                Color(shade, shade, shade));
                                             }
                                     });
            }
    }
    r.EndCachedGeometryPass();
}

void Tutorial::DrawResident(const Resident& resident)
{
    if (villageTest)
    {
        DrawVillageResident(resident);
        return;
    }
    Point p = Project(resident.GetActorLocation());
    r.Ellipse(p, 17, 7, Color(.01f, .02f, .025f, .5f));
    const int frame = resident.walking ? 1 + int(resident.phase) % 6 : 0;
    const int direction = resident.walking ? SpriteDirection(resident.direction) : 0;
    const auto motion = resident.walking ? Renderer::Motion::Walk : Renderer::Motion::Idle;
    r.PersonModel(p, resident.contentId, motion, resident.phase / 6.f,
                  direction, direction, resident.style, frame);
}

void Tutorial::DrawEnemy(const Enemy& e)
{
    if (e.human)
    {
        const float windup = e.kind == 1 ? 1.f : .8f;
        const bool recovering = e.attackRecovery > 0;
        const bool attacking = e.windup > 0 || recovering;
        const float phase = e.windup > 0 ? .43f * (1 - e.windup / windup)
                            : recovering ? .43f + .57f * (1 - e.attackRecovery / .25f)
                                         : e.walkPhase;
        const auto motion = attacking   ? Renderer::Motion::Attack
                            : e.walking ? Renderer::Motion::Walk
                                        : Renderer::Motion::Idle;
        const char* model = e.kind == 1 ? "NPC_BANDIT_SCOUT" : "NPC_BANDIT_LEADER";
        if (!r.AnimatedModel(Project(e.GetActorLocation()),
                             model,
                             SpriteDirection(attacking ? e.aim : e.direction),
                             motion,
                             phase,
                             128,
                             Color(.75f, .55f, .5f)))
            r.Person(Project(e.GetActorLocation()),
                     e.kind == 1 ? 4 : 3,
                     0,
                     e.walking ? int(clock * 5) % 6 + 1 : 0,
                     Color(.75f, .55f, .5f));
    }
    else
        DrawCharacter(e.GetActorLocation(), e.kind == 1 ? 3 : e.kind == 2 ? 4 : 2, e.flash);
    Point p = Project(e.GetActorLocation(), 85);
    r.Rect(p.x - 19, p.y, 38, 4, Color(.08f, .08f, .09f));
    r.Rect(p.x - 19, p.y, 38 * e.hp / e.maxHp, 4, Color(.72f, .36f, .31f));
}

void Tutorial::DrawEnemyGround(const Enemy& e)
{
    if (e.hp <= 0 || e.windup <= 0)
        return;

    if (e.kind == 1)
        r.Line(Project(e.GetActorLocation()),
               Project(e.GetActorLocation() + e.aim * 6),
               5,
               Color(.9f, .37f, .24f, .45f));
    else
        GroundDiamond(e.GetActorLocation() + e.aim * .7f, 1.5f, Color(.85f, .28f, .18f, .33f));
}

void Tutorial::DrawShrine()
{
    Point p = Project(ShrineLocation());

    for (int k = 5; k > 0; --k)
        r.Ellipse(p + Point(0, -40),
                  k * 15.f,
                  k * 18.f,
                  IsShortcutOpen() ? Color(.95f, .64f, .24f, .035f) : Color(.15f, .7f, .66f, .025f));
    r.MaterialQuad(p + Point(-14, -103),
                   p + Point(14, -103),
                   p + Point(14, 0),
                   p + Point(-14, 0),
                   Renderer::Wood,
                   1,
                   3,
                   Color(.9f, .85f, .7f));
    r.Rect(p.x - 10, p.y - 97, 20, 31, Color(.58f, .42f, .24f));
    r.Rect(p.x - 7, p.y - 90, 5, 5, Color(.1f, .12f, .1f));
    r.Rect(p.x + 3, p.y - 90, 5, 5, Color(.1f, .12f, .1f));
    r.Line(p + Point(-8, -75), p + Point(9, -78), 3, Color(.1f, .12f, .1f));
    r.Rect(p.x - 6, p.y - 54, 12, 26, IsShortcutOpen() ? Color(.97f, .8f, .39f) : Color(.46f, .52f, .43f));
    r.Line(p + Point(-3, -49), p + Point(3, -34), 2, Color(.7f, .2f, .16f));
}

void Tutorial::DrawShot(const Shot& shot)
{
    Point p = Project(shot.GetActorLocation(), 22);
    r.Ellipse(p, 15, 10, shot.hostile ? Color(.2f, .95f, .78f, .2f) : Color(1, .7f, .3f, .2f));
    r.Rect(p.x - 4, p.y - 7, 8, 14, shot.hostile ? Color(.4f, 1, .8f) : Color(1, .86f, .5f));

    if (!shot.hostile)
        r.Line(p + Point(-2, -4), p + Point(2, 4), 2, Color(.75f, .2f, .12f));
}

void Tutorial::DrawSlash()
{
    if (slash > 0)
    {
        Point center = Project(PlayerLocation(), 22);
        float angle = std::atan2(slashDirection.y, slashDirection.x);

        for (int i = 0; i < 12; ++i)
        {
            float a = angle - 1.25f + i * .21f, b = a + .21f;
            Point v(std::cos(a), std::sin(a)), w(std::cos(b), std::sin(b));
            r.Triangle(center,
                       Project(PlayerLocation() + v * 1.9f, 22),
                       Project(PlayerLocation() + w * 1.9f, 22),
                       Color(.85f, .92f, .72f, slash * 2));
        }
    }
}

void Tutorial::DrawMist()
{
    if (!IsShortcutOpen())
        for (int i = 0; i < 9; ++i)
        {
            float x = std::fmod(i * 193.f + clock * 9, r.Width() + 300.f) - 150;
            float y = 120.f + std::fmod(i * 137.f, r.Height() * .7f);
            r.Ellipse({x, y}, 180, 26, Color(.55f, .68f, .68f, .035f));
        }
}

void Tutorial::Hud()
{
    float w = float(r.Width()), h = float(r.Height());
    r.Rect(0, 0, w, 96, Color(.025f, .045f, .055f, .96f));
    r.Rect(0, 94, w, 2, Color(.61f, .48f, .26f, .7f));
    r.Text(22,
           9,
           villageTest ? L"산그늘 · 솔내골 월드 테스트 (400×400)"
           : mode == Mode::Story ? L"산그늘 · 솔내골"
                                 : L"산그늘  ·  꺼진 장승의 봉인",
           Color(.93f, .8f, .52f),
           true);
    r.Rect(22, 44, 220, 12, Color(.19f, .15f, .15f));
    r.Rect(22, 44, 220 * hp / 100, 12, Color(.7f, .31f, .25f));
    wchar_t buffer[180];
    swprintf_s(buffer, 180, L"체력 %d / 100   회복약 %d   영혼 %d", int(hp), potions, materials);
    r.Text(22, 64, buffer);
    swprintf_s(buffer,
               180,
               L"[Q] 부적 %ls    [공백] 회피 %ls",
               spellCD > 0 ? L"준비 중" : L"사용 가능",
               dashCD > 0 ? L"준비 중" : L"사용 가능");
    r.Text(330, 48, buffer, Color(.78f, .85f, .78f));
    if (mode != Mode::Story)
    {
        swprintf_s(buffer, 180, L"요괴 %d / 4  ·  %02d:%02d", Kills(), int(elapsed) / 60, int(elapsed) % 60);
        r.Text(w - 205, 12, buffer);
    }
    const bool storyIntro = mode == Mode::Story && herbQuest == HerbQuest::Intro;
    const wchar_t* objective = storyIntro ? L"[WASD] 이동 · 이장 만석에게 다가가 [E]로 대화"
                               : villageTest && sealQuest == SealQuest::Reported
                                   ? L"의뢰 완료 · 주민들의 일과와 외곽을 자유롭게 탐험하세요"
                               : sealQuest == SealQuest::AwaitingRequest ? L"01  이장 만석에게 말을 걸어 의뢰 받기 [E]"
                               : sealQuest == SealQuest::Hunting ? (Kills() < 4 ? L"02  숲길을 따라 요괴 네 마리 물리치기"
                                                           : L"03  장승 가까이에서 봉인 복구하기 [E]")
                                            : L"04  열린 지름길로 돌아가 이장에게 보고하기";
    if (mode == Mode::Story && !storyIntro)
    {
        if (herbQuest == HerbQuest::Offered)
            objective = L"이장 만석에게 약초 꾸러미 의뢰 받기 [E]";
        else if (herbQuest == HerbQuest::Searching)
            objective = L"숲 입구에서 약초 꾸러미 찾기 [E]";
        else if (herbQuest == HerbQuest::ReadyToReport)
            objective = L"마을로 돌아가 이장 만석에게 꾸러미 전하기 [E]";
        else if (patrolQuest == PatrolQuest::NotStarted)
            objective = L"동쪽 큰길을 따라 열린 숲 입구 지나기";
        else if (patrolQuest == PatrolQuest::InspectTracks)
            objective = L"숲길에서 순찰대의 발자국 조사하기 [E]";
        else if (patrolQuest == PatrolQuest::SearchEquipment)
            objective = L"고갯길에서 버려진 순찰 장비 조사하기 [E]";
        else if (patrolQuest == PatrolQuest::ReadyToReport)
            objective = L"마을의 이장 만석에게 제단 단서 보고하기 [E]";
        else if (shrineQuest == ShrineQuest::NotStarted)
            objective = L"고갯길 너머 열린 제단 입구 지나기";
        else if (shrineQuest == ShrineQuest::InspectAltar)
            objective = L"안개가 드리운 오래된 제단 조사하기 [E]";
        else
            objective = L"제단 뒤편에서 폐허로 이어지는 돌길 찾기";
    }

    r.Rect(18, 110, std::min(w - 230, 570.f), 60, Color(.025f, .045f, .05f, .9f));
    const wchar_t* heading = mode == Mode::Story
                                 ? (storyIntro ? L"솔내골 도입부"
                                    : shrineQuest != ShrineQuest::NotStarted ? L"제3장 · 잠든 제단"
                                    : patrolQuest != PatrolQuest::NotStarted ? L"제2장 · 숲길의 흔적"
                                                                             : L"제1장 · 낯선 마을")
                                 : L"주요 의뢰  ·  솔내골의 꺼진 장승";
    r.Text(30, 116, heading, Color(.89f, .72f, .43f));
    r.Text(30, 143, objective);
    float mx = w - 184, my = 118;
    r.Rect(mx - 12, my - 12, 180, 190, Color(.025f, .045f, .05f, .93f));
    auto mini = [this, mx, my](Point p)
    {
        return Point(mx + p.x * (148.f / mapSize), my + p.y * (148.f / mapSize));
    };

    if (villageTest)
        for (int axis = 24; axis < mapSize - 4; axis += 64)
        {
            r.Line(mini(Point(float(axis), 6)),
                   mini(Point(float(axis), float(mapSize - 4))),
                   1,
                   Color(.57f, .61f, .49f));
            r.Line(mini(Point(4, float(axis))),
                   mini(Point(float(mapSize - 4), float(axis))),
                   1,
                   Color(.57f, .61f, .49f));
        }

    for (size_t i = 1; i < road.size(); ++i)
        r.Line(mini(road[i - 1]), mini(road[i]), 3, Color(.84f, .78f, .59f));

    // Only actual road branches; appended NPC work routes are not minimap roads.
    const size_t roadBranches = villageTest ? std::min(size_t(4), branches.size()) : branches.size();
    for (size_t i = 0; i < roadBranches; ++i)
        r.Line(mini(branches[i].first), mini(branches[i].second), 2, Color(.65f, .70f, .55f));

    if (IsShortcutOpen())
        r.Line(mini({16, 24}), mini(ShrineLocation()), 2, Color(.9f, .75f, .39f));

    for (const auto& resident : residents)
        if (!resident.IsPendingDestroy() && resident.health > 0)
        {
            const Point p = mini(resident.GetActorLocation());
            if (resident.Hostile())
            {
                r.Quad(p + Point(0, -4),
                       p + Point(4, 0),
                       p + Point(0, 4),
                       p + Point(-4, 0),
                       Color(.02f, .03f, .03f));
                r.Quad(p + Point(0, -3),
                       p + Point(3, 0),
                       p + Point(0, 3),
                       p + Point(-3, 0),
                       Color(1, .57f, .16f));
            }
            else
            {
                r.Ellipse(p, 3.3f, 3.3f, Color(.02f, .03f, .03f));
                r.Ellipse(p, 2.3f, 2.3f, Color(1, .88f, .28f));
            }
        }
    if (herbQuest == HerbQuest::Searching)
    {
        const Point p = mini(herbBundleLocation);
        r.Rect(p.x - 2, p.y - 5, 4, 10, Color(.54f, 1, .52f));
        r.Rect(p.x - 5, p.y - 2, 10, 4, Color(.54f, 1, .52f));
    }
    if (IsForestRoadOpen() && shrineQuest == ShrineQuest::NotStarted)
    {
        const int elder = patrolQuest == PatrolQuest::ReadyToReport ? FindResident(ElderId) : -1;
        const Point elderLocation = elder >= 0 ? residents[elder].GetActorLocation() : npc;
        const Point destination = patrolQuest == PatrolQuest::NotStarted ? Point(ForestEntranceX, 24)
                                  : patrolQuest == PatrolQuest::InspectTracks ? forestTrailMarker
                                  : patrolQuest == PatrolQuest::SearchEquipment ? patrolEquipmentLocation
                                  : patrolQuest == PatrolQuest::ReadyToReport ? elderLocation
                                                                              : shrineEntrance;
        const Point p = mini(destination);
        r.Rect(p.x - 1.5f, p.y - 4, 3, 8, Color(1, .82f, .36f));
        r.Rect(p.x - 4, p.y - 1.5f, 8, 3, Color(1, .82f, .36f));
    }
    if ((mode != Mode::Story || shrineQuest != ShrineQuest::NotStarted) && !shrineActor->IsPendingDestroy())
    {
        const Point destination = shrineQuest == ShrineQuest::FollowStoneTrail ? stoneTrailLocation
                                                                                : ShrineLocation();
        const Point p = mini(destination);
        r.Ellipse(p, 5, 5, Color(.02f, .03f, .03f));
        r.Rect(p.x - 1.5f, p.y - 4, 3, 8, Color(.3f, 1, .87f));
        r.Rect(p.x - 4, p.y - 1.5f, 8, 3, Color(.3f, 1, .87f));
    }

    for (const auto& e : enemies)
        if (!e.IsPendingDestroy() && e.hp > 0)
        {
            const Point p = mini(e.GetActorLocation());
            r.Triangle(p + Point(0, -4), p + Point(4, 3), p + Point(-4, 3), Color(.02f, .03f, .03f));
            r.Triangle(p + Point(0, -3), p + Point(3, 2), p + Point(-3, 2), Color(1, .3f, .32f));
        }
    const Point playerMark = mini(PlayerLocation());
    const Point arrow = Unit(facing);
    const Point side(-arrow.y, arrow.x);
    r.Triangle(playerMark + arrow * 6,
               playerMark - arrow * 4 + side * 4,
               playerMark - arrow * 4 - side * 4,
               Color(.02f, .03f, .03f));
    r.Triangle(playerMark + arrow * 5,
               playerMark - arrow * 3 + side * 3,
               playerMark - arrow * 3 - side * 3,
               Color(1, 1, 1));
    r.Text(mx, my + 149, L"● 주민  ◆ 적대", Color(1, .82f, .36f));
    r.Text(mx, my + 167, L"▲ 몹    + 의뢰", Color(.88f, .91f, .87f));
    const Interaction interaction = ResolveInteraction();
    const int nearby = interaction.resident;
    std::wstring prompt;

    if (nearby >= 0 && residents[nearby].contentId == ElderId && patrolQuest == PatrolQuest::ReadyToReport)
        prompt = L"[E] 이장 만석에게 제단 단서 보고";
    else if (nearby >= 0)
        prompt = L"[E] " + residents[nearby].name + L" · 대화";
    else if (interaction.kind == InteractionKind::PickHerbs)
        prompt = L"[E] 약초 꾸러미 줍기";
    else if (interaction.kind == InteractionKind::InspectTracks)
        prompt = L"[E] 순찰대의 발자국 조사";
    else if (interaction.kind == InteractionKind::InspectEquipment)
        prompt = L"[E] 버려진 순찰 장비 조사";
    else if (interaction.kind == InteractionKind::InspectStoryAltar)
        prompt = L"[E] 오래된 제단 조사";
    else if (interaction.kind == InteractionKind::Shrine)
        prompt = IsShortcutOpen() ? L"장승에 온기가 돌아왔습니다" : L"[E] 장승의 봉인 복구";
    else
        for (const auto& animal : animals)
            if (!animal.IsPendingDestroy() && animal.hp > 0 &&
                Length(PlayerLocation() - animal.GetActorLocation()) < 3)
            {
                prompt = (animal.kind == 0   ? L"노루"
                          : animal.kind == 1 ? L"산토끼"
                                             : L"멧돼지") +
                         std::wstring(L" · 비선공 야생동물");
                break;
            }

    if (!prompt.empty() && dialog < 0)
    {
        r.Rect(w * .5f - 220, h - 159, 440, 37, Color(.04f, .07f, .075f, .94f));
        r.Text(w * .5f - 204, h - 151, prompt, Color(1, .86f, .5f));
    }

    if (nearby >= 0 && dialog < 0 && !villageTest)
    {
        Point p = Project(residents[nearby].GetActorLocation(), 116);
        r.Text(p.x - 45, p.y, residents[nearby].name, Color(1, .83f, .45f));
    }

    r.Rect(0, h - 106, w, 106, Color(.025f, .045f, .055f, .96f));
    r.Text(22, h - 98, L"WASD 이동   |   마우스 조준 · 왼쪽 클릭 공격   |   Q 부적   |   공백 회피");
    r.Text(22,
           h - 72,
           villageTest ? L"E 대화·조사 | R 회복약 | N → Enter 테스트 초기화 | Esc 취소·일시정지"
                       : L"E 대화·조사   |   R 회복약   |   Esc 일시정지");

    if (noticeTime > 0)
        r.Text(22, h - 39, notice, Color(.96f, .79f, .5f));
    else
        r.Text(22,
               h - 39,
               L"붉은 공격 예고를 보고 회피한 뒤 반격하세요. 샛길의 주민과 야생동물도 만나 보세요.",
               Color(.71f, .8f, .75f));

    if (dialog >= 0)
    {
        r.Rect(w * .5f - 380, h * .5f - 108, 760, 216, Color(.025f, .045f, .05f, .99f));
        r.Rect(w * .5f - 380, h * .5f - 108, 5, 216, Color(.86f, .66f, .3f));
        r.Text(w * .5f - 350,
               h * .5f - 88,
               speaker >= 0 ? residents[speaker].name : L"이장 · 만석",
               Color(.95f, .79f, .48f),
               true);

        if (dialog >= 10)
        {
            const bool talkingToHerbalist = residents[speaker].contentId == HerbalistId;
            r.Text(w * .5f - 350,
                   h * .5f - 42,
                   talkingToHerbalist && herbalGift
                       ? L"약은 잘 챙기셨나요? 다치면 회복약 [R]을 사용하세요."
                       : (villageTest ? ResidentSpeech(residents[speaker]) : residents[speaker].line));
            r.Text(w * .5f - 350,
                   h * .5f - 10,
                   talkingToHerbalist && !herbalGift ? L"대화를 마치면 회복약 두 개를 받고 체력을 회복합니다."
                   : villageTest ? residents[speaker].personality + L" · " + residents[speaker].workLabel
                                 : L"마을 사람들의 이야기를 들으며 숲길을 탐험해 보세요.",
                   Color(.75f, .82f, .74f));
        }
        else if (dialog == HerbOfferDialog)
        {
            r.Text(w * .5f - 350, h * .5f - 42, L"숲 입구에 약초 꾸러미를 두고 왔소.");
            r.Text(w * .5f - 350, h * .5f - 10, L"큰길을 따라가서 찾아다 주시오. 요괴가 보이면 조심하고.");
        }
        else if (dialog == HerbReportDialog)
        {
            r.Text(w * .5f - 350, h * .5f - 42, L"그래, 이 꾸러미요. 덕분에 오늘 약을 지을 수 있겠소.");
            r.Text(w * .5f - 350, h * .5f - 10, L"회복약을 받으시오. 순찰대는 동쪽 숲길로 갔소. 입구를 열어 두겠소.");
        }
        else if (dialog == PatrolReportDialog)
        {
            r.Text(w * .5f - 350, h * .5f - 42, L"순찰대 장비에 오래된 제단을 가리키는 표식이 남아 있었다고?");
            r.Text(w * .5f - 350, h * .5f - 10, L"제단 길을 열겠소. 연화에게도 숲길을 다시 써도 된다고 전하겠소.");
        }
        else if (dialog == 0)
        {
            r.Text(w * .5f - 350, h * .5f - 42, L"산길 장승의 부적이 뜯긴 뒤로 요괴가 내려오고 있소.");
            r.Text(w * .5f - 350, h * .5f - 10, L"이 부적을 가져가 장승의 봉인을 다시 붙여 주시오.");
        }
        else if (dialog == 1)
        {
            r.Text(w * .5f - 350, h * .5f - 42, L"요괴 네 마리를 물리치고 장승 앞에서 [E]를 누르시오.");
            r.Text(w * .5f - 350,
                   h * .5f - 10,
                   L"회복약 세 개를 드리겠소. [Q]로 부적을 던지고 [R]로 회복하시오.");
        }
        else
        {
            r.Text(w * .5f - 350, h * .5f - 42, L"장승에 온기가 돌아왔구려. 덕분에 마을 길이 안전해졌소.");
            r.Text(
                w * .5f - 350, h * .5f - 10, L"하지만 누군가 일부러 봉인을 뜯었소. 이야기는 이제 시작이오.");
        }

        r.Text(w * .5f - 350,
               h * .5f + 60,
               dialog == HerbOfferDialog  ? L"[E] 의뢰 받기    [Esc] 닫기"
               : dialog == HerbReportDialog ? L"[E] 꾸러미 전하기    [Esc] 닫기"
               : dialog == PatrolReportDialog ? L"[E] 보고 마치기    [Esc] 닫기"
               : dialog == 2                ? L"[E] 의뢰 완료 · 영혼 재료 5개 획득"
               : dialog >= 10 ? L"[E] 대화 마치기    [Esc] 닫기"
                              : L"[E] 계속    [Esc] 닫기",
               Color(.96f, .79f, .5f));
    }

    if (paused || dead || IsTutorialComplete() || resetRequested)
    {
        r.Rect(0, 0, w, h, Color(.015f, .025f, .035f, .8f));
        r.Rect(w * .5f - 310, h * .5f - 90, 620, 180, Color(.045f, .07f, .075f, .99f));
        r.Text(w * .5f - 275,
               h * .5f - 64,
               resetRequested ? L"마을 테스트를 초기화할까요?"
               : IsTutorialComplete() ? L"봉인이 복구되었습니다"
               : dead         ? L"숲에서 쓰러졌습니다"
                              : L"잠시 쉬어 갑니다",
               Color(.96f, .78f, .45f),
               true);
        r.Text(w * .5f - 275,
               h * .5f - 17,
               resetRequested ? L"NPC·적·의뢰·소지품을 처음 상태로 되돌립니다."
               : IsTutorialComplete() ? L"의뢰 완료. 솔내골로 향하는 길이 다시 안전해졌습니다."
               : dead ? L"마을에서 회복합니다. 완료한 의뢰 진행과 처치는 유지됩니다."
                      : L"일시정지 중에는 적과 야생동물도 움직이지 않습니다.");
        r.Text(w * .5f - 275,
               h * .5f + 33,
               resetRequested ? L"[Enter] 초기화  [Esc] 취소"
               : IsTutorialComplete() ? L"[Enter] 처음부터 다시 시작"
               : dead         ? L"[Enter] 마을에서 다시 시작"
                              : L"[Esc] 계속하기",
               Color(.87f, .94f, .85f));
    }
}

void Tutorial::ConfigureActors()
{
    environmentRoot = SpawnActor<Actor>(Point(), "Environment");
    characterRoot = SpawnActor<Actor>(Point(), "Characters");
    effectRoot = SpawnActor<Actor>(Point(), "Effects");
    interfaceRoot = SpawnActor<Actor>(Point(), "Interface");
    playerActor->AttachTo(characterRoot);
    shrineActor->AttachTo(environmentRoot);

    playerActor->SetTickGroup(ActorTickGroup::Player);
    playerActor->SetTickFunction(
        [this](float dt)
        {
            UpdatePlayer(dt);
        });
    playerActor->SetDrawFunction(
        [this](Renderer&)
        {
            DrawCharacter(PlayerLocation(), 0, hitTimer > 0 ? (.5f + .5f * std::sin(clock * 30)) : 0);
        });
    playerActor->SetOverlayFunction(
        [this](Renderer&)
        {
            DrawSlash();
        });
    shrineActor->SetDrawFunction(
        [this](Renderer&)
        {
            DrawShrine();
        });

    houses.SetInitializer(
        [this](Actor& house)
        {
            auto* actor = &house;
            // Include both the model sprite and the fallback shadow and steps.
            actor->SetRenderBounds({-112, -202}, {121, 46});
            actor->SetRenderDepthOffset({.5f, .5f});
            actor->AttachTo(environmentRoot);
            actor->SetBlocksMovement(true);
            actor->SetDrawFunction(
                [this, actor](Renderer&)
                {
                    House(actor->GetActorLocation());
                });
        });
    residents.SetInitializer(
        [this](Resident& resident)
        {
            auto* actor = &resident;
            actor->AttachTo(characterRoot);
            if (villageTest)
            {
                actor->SetTickGroup(ActorTickGroup::Wildlife);
                actor->SetTickFunction(
                    [this, actor](float dt)
                    {
                        UpdateResident(*actor, dt);
                    });
            }
            actor->SetDrawFunction(
                [this, actor](Renderer&)
                {
                    DrawResident(*actor);
                });
        });
    props.SetInitializer(
        [this](Prop& prop)
        {
            auto* actor = &prop;
            if (villageTest)
                actor->SetRenderBounds(Point(-112, -202) * prop.size, Point(112, 23) * prop.size);
            else if (prop.kind == 1)
                actor->SetRenderBounds(Point(-25, -28) * prop.size, Point(25, 12) * prop.size);
            else
                actor->SetRenderBounds(Point(-45, -174) * prop.size, Point(45, 12) * prop.size);

            actor->AttachTo(environmentRoot);
            actor->SetDrawFunction(
                [this, actor](Renderer&)
                {
                    Tree(*actor);
                });
        });
    animals.SetInitializer(
        [this](Animal& animal)
        {
            auto* actor = &animal;
            actor->AttachTo(characterRoot);
            actor->wanderIndex = animals.size() - 1;
            actor->SetTickGroup(ActorTickGroup::Wildlife);
            actor->SetTickFunction(
                [this, actor](float dt)
                {
                    UpdateAnimal(*actor, dt);
                });
            actor->SetDrawFunction(
                [this, actor](Renderer&)
                {
                    Wildlife(*actor);
                });
        });
    enemies.SetInitializer(
        [this](Enemy& enemy)
        {
            auto* actor = &enemy;
            actor->AttachTo(characterRoot);
            actor->SetTickGroup(ActorTickGroup::Enemy);
            actor->SetTickFunction(
                [this, actor](float dt)
                {
                    UpdateEnemy(*actor, dt);
                });
            actor->SetDrawFunction(
                [this, actor](Renderer&)
                {
                    DrawEnemy(*actor);
                });
            actor->SetGroundFunction(
                [this, actor](Renderer&)
                {
                    DrawEnemyGround(*actor);
                });
        });
    shots.SetInitializer(
        [this](Shot& shot)
        {
            auto* actor = &shot;
            actor->AttachTo(effectRoot);
            actor->SetTickGroup(ActorTickGroup::Projectile);
            actor->SetRenderLayer(ActorLayer::Effects);
            actor->SetTickFunction(
                [this, actor](float dt)
                {
                    UpdateShot(*actor, dt);
                });
            actor->SetDrawFunction(
                [this, actor](Renderer&)
                {
                    DrawShot(*actor);
                });
        });

    auto terrain = SpawnActor<Actor>(Point(100, 100), "Terrain");
    terrain->SetRenderLayer(ActorLayer::Terrain);
    terrain->SetAlwaysVisible(true);
    terrain->SetDrawFunction(
        [this](Renderer&)
        {
            DrawTerrain();
        });

    auto mist = SpawnActor<Actor>(Point(), "Mist");
    mist->AttachTo(interfaceRoot);
    mist->SetRenderLayer(ActorLayer::Screen);
    mist->SetDrawFunction(
        [this](Renderer&)
        {
            DrawMist();
        });

    auto hud = SpawnActor<Actor>(Point(), "TutorialHud");
    hud->AttachTo(interfaceRoot);
    hud->SetRenderLayer(ActorLayer::Hud);
    hud->SetDrawFunction(
        [this](Renderer&)
        {
            Hud();
        });
}

void Tutorial::CreateRouteActors()
{
    if (mode == Mode::Story)
    {
        auto bundle = SpawnActor<Actor>(herbBundleLocation, "HerbBundle");
        bundle->AttachTo(environmentRoot);
        auto* actor = bundle.get();
        bundle->SetDrawFunction(
            [this, actor](Renderer&)
            {
                if (herbQuest != HerbQuest::Searching)
                    return;

                const Point p = Project(actor->GetActorLocation());
                r.Ellipse(p, 15, 7, Color(.04f, .05f, .03f, .6f));
                r.Ellipse(p + Point(0, -9), 12, 9, Color(.39f, .24f, .12f));
                r.Line(p + Point(-5, -13), p + Point(4, -25), 3, Color(.54f, .83f, .31f));
                r.Line(p + Point(1, -12), p + Point(-4, -23), 3, Color(.39f, .71f, .27f));
                r.Rect(p.x - 8, p.y - 13, 16, 3, Color(.92f, .74f, .35f));
            });
    }

    for (size_t i = 1; i < road.size(); ++i)
    {
        Point delta = road[i] - road[i - 1];
        int count = int(Length(delta) / 5);
        for (int j = 0; j <= count; ++j)
        {
            Point location = road[i - 1] + delta * (float(j) / std::max(1, count)) + Point(0, 2.1f);
            auto lantern = SpawnActor<Actor>(location, "Lantern");
            lantern->AttachTo(environmentRoot);
            auto* actor = lantern.get();
            lantern->SetGroundFunction(
                [this, actor](Renderer&)
                {
                    Point p = Project(actor->GetActorLocation());
                    for (int k = 4; k > 0; --k)
                        r.Ellipse(p, k * 14.f, k * 7.f, Color(.91f, .57f, .2f, .018f));
                });
            lantern->SetDrawFunction(
                [this, actor](Renderer&)
                {
                    Point p = Project(actor->GetActorLocation());
                    r.Rect(p.x - 2, p.y - 15, 4, 15, Color(.2f, .18f, .13f));
                    r.Rect(p.x - 4, p.y - 20, 8, 7, Color(.92f, .67f, .31f));
                });
        }
    }

    if (mode == Mode::Story)
    {
        auto entrance = SpawnActor<Actor>(Point(ForestEntranceX, 24), "ForestEntrance");
        entrance->AttachTo(environmentRoot);
        auto* entranceActor = entrance.get();
        entrance->SetDrawFunction(
            [this, entranceActor](Renderer&)
            {
                const Point center = entranceActor->GetActorLocation();
                const Point nearPost = Project(center + Point(0, -5.2f));
                const Point farPost = Project(center + Point(0, 5.2f));
                const Color wood(.48f, .3f, .22f);
                r.Line(nearPost, nearPost + Point(0, -46), 8, wood);
                r.Line(farPost, farPost + Point(0, -46), 8, wood);
                if (!IsForestRoadOpen())
                {
                    r.Line(nearPost + Point(0, -18), farPost + Point(0, -18), 6, wood);
                    r.Line(nearPost + Point(0, -35), farPost + Point(0, -35), 6, wood);
                }
            });

        auto shrineGate = SpawnActor<Actor>(shrineEntrance, "ShrineEntrance");
        shrineGate->AttachTo(environmentRoot);
        auto* shrineGateActor = shrineGate.get();
        shrineGate->SetDrawFunction(
            [this, shrineGateActor](Renderer&)
            {
                const Point center = shrineGateActor->GetActorLocation();
                const Point left = Project(center + Point(-5.2f, 0));
                const Point right = Project(center + Point(5.2f, 0));
                const Color wood(.42f, .29f, .22f);
                r.Line(left, left + Point(0, -55), 10, wood);
                r.Line(right, right + Point(0, -55), 10, wood);
                r.Line(left + Point(0, -51), right + Point(0, -51), 7, wood);
                if (!IsShrineRoadOpen())
                {
                    r.Line(left + Point(0, -15), right + Point(0, -15), 6, wood);
                    r.Line(left + Point(0, -33), right + Point(0, -33), 6, wood);
                }
            });

        auto trail = SpawnActor<Actor>(stoneTrailLocation, "ShrineStoneTrail");
        trail->AttachTo(environmentRoot);
        auto* trailActor = trail.get();
        trail->SetGroundFunction(
            [this, trailActor](Renderer&)
            {
                if (shrineQuest != ShrineQuest::FollowStoneTrail)
                    return;

                const Point location = trailActor->GetActorLocation();
                for (int i = 0; i < 4; ++i)
                    GroundDiamond(location + Point(0, i - 2.f), .42f, Color(.52f, .57f, .53f));
            });

        auto marker = SpawnActor<Actor>(forestTrailMarker, "PatrolTracks");
        marker->AttachTo(environmentRoot);
        auto* markerActor = marker.get();
        marker->SetGroundFunction(
            [this, markerActor](Renderer&)
            {
                if (patrolQuest == PatrolQuest::NotStarted)
                    return;

                const Point p = Project(markerActor->GetActorLocation());
                const Color tracks(.78f, .61f, .35f);
                r.Ellipse(p + Point(-18, -6), 5, 3, tracks);
                r.Ellipse(p + Point(-5, 4), 5, 3, tracks);
                r.Ellipse(p + Point(8, 6), 5, 3, tracks);
                r.Ellipse(p + Point(21, 16), 5, 3, tracks);
            });

        auto equipment = SpawnActor<Actor>(patrolEquipmentLocation, "PatrolEquipment");
        equipment->AttachTo(environmentRoot);
        auto* equipmentActor = equipment.get();
        equipment->SetDrawFunction(
            [this, equipmentActor](Renderer&)
            {
                if (patrolQuest == PatrolQuest::NotStarted || patrolQuest == PatrolQuest::InspectTracks)
                    return;

                const Point p = Project(equipmentActor->GetActorLocation());
                r.Ellipse(p, 24, 9, Color(.04f, .05f, .04f, .6f));
                r.Line(p + Point(-19, 3), p + Point(20, -17), 4, Color(.46f, .3f, .18f));
                r.Triangle(p + Point(17, -18), p + Point(25, -19), p + Point(21, -13), Color(.69f, .73f, .69f));
                r.Ellipse(p + Point(-5, -5), 12, 8, Color(.63f, .42f, .24f));
                r.Line(p + Point(-11, -7), p + Point(1, -3), 3, Color(.91f, .74f, .42f));
            });
        return;
    }

    auto gate = SpawnActor<Actor>(Point(23, 31), "Gate");
    gate->AttachTo(environmentRoot);
    auto* actor = gate.get();
    gate->SetDrawFunction(
        [this, actor](Renderer&)
        {
            if (IsShortcutOpen() || villageTest)
                return;
            Point p = Project(actor->GetActorLocation());
            r.Line(p + Point(-60, -26), p + Point(60, 26), 6, Color(.48f, .3f, .22f));
            r.Line(p + Point(-60, -8), p + Point(60, 44), 5, Color(.36f, .24f, .18f));
        });
}

void Tutorial::Move(Actor& actor, Point delta)
{
    Point location = actor.GetActorLocation();
    Move(location, delta);
    actor.SetActorLocation(location);
}
