#include "stdafx.h"
#include "Tutorial.h"
#include "Profiler.h"

#include <algorithm>
#include <cmath>
#include <queue>

namespace
{
    float Distance(Point p)
    {
        return std::sqrt(p.x * p.x + p.y * p.y);
    }

    Point Heading(Point p)
    {
        const float distance = Distance(p);
        return distance > .001f ? p * (1.f / distance) : Point(1, 0);
    }

    int Facing(Point p)
    {
        const Point screen(p.x - p.y, (p.x + p.y) * .5f);
        if (std::abs(screen.x) > std::abs(screen.y))
            return screen.x < 0 ? 2 : 3;
        return screen.y < 0 ? 1 : 0;
    }
}

void Tutorial::CreateVillage()
{
    struct Definition
    {
        const char* id;
        const wchar_t* name;
        const wchar_t* personality;
        const wchar_t* speech;
        const wchar_t* work;
        Point home, workPoint, visit;
        int style;
        ResidentProfile profile;
        float idle, duration, speed;
    };

    // Six existing residents retain their dialogue-role indices; twenty distinct additions follow.
    const Definition definitions[] = {{"NPC_ELDER",
                                       L"이장 · 만석",
                                       L"책임감",
                                       L"마을 사람들을 살피고 있소. 숲길의 봉인을 부탁하오.",
                                       L"주민 확인",
                                       {18, 24},
                                       {18, 30},
                                       {24, 24},
                                       1,
                                       ResidentProfile::Civilian,
                                       4,
                                       5,
                                       1.2f},
                                      {"NPC_HERBALIST",
                                       L"약초꾼 · 연화",
                                       L"실용적",
                                       L"산길에 들기 전 약을 챙기세요.",
                                       L"약재 정리",
                                       {22, 28},
                                       {28, 32},
                                       {32, 28},
                                       2,
                                       ResidentProfile::Civilian,
                                       2,
                                       5,
                                       1.5f},
                                      {"NPC_FARMER",
                                       L"농부 · 돌쇠",
                                       L"소박함",
                                       L"물통이 또 비었네요. 산 위 물길이 걱정이에요.",
                                       L"밭 점검",
                                       {30, 42},
                                       {36, 44},
                                       {32, 48},
                                       1,
                                       ResidentProfile::Civilian,
                                       3,
                                       7,
                                       1.3f},
                                      {"NPC_PEDDLER",
                                       L"보부상 · 덕수",
                                       L"신중함",
                                       L"안전한 길이 열리기 전에는 먼 장사를 쉬려 하오.",
                                       L"물품 정리",
                                       {42, 24},
                                       {52, 24},
                                       {46, 32},
                                       4,
                                       ResidentProfile::Trader,
                                       2,
                                       4,
                                       1.7f},
                                      {"NPC_WOODCUTTER",
                                       L"나무꾼 · 길상",
                                       L"과묵함",
                                       L"윤재가 버린 도끼를 봤소. 동료가 무사해야 할 텐데.",
                                       L"장작 정리",
                                       {38, 46},
                                       {42, 52},
                                       {34, 52},
                                       3,
                                       ResidentProfile::Civilian,
                                       3,
                                       6,
                                       1.4f},
                                      {"NPC_MONK",
                                       L"행각승 · 혜담",
                                       L"차분함",
                                       L"장승과 산길의 돌, 폐사당은 하나의 매듭이오.",
                                       L"기도",
                                       {30, 64},
                                       {36, 68},
                                       {24, 64},
                                       2,
                                       ResidentProfile::Civilian,
                                       5,
                                       8,
                                       1.1f},
                                      {"NPC_YUNJAE",
                                       L"나무꾼 · 윤재",
                                       L"반성과 책임",
                                       L"돌을 옮긴 것은 제 잘못입니다. 이제 물길을 돌보겠습니다.",
                                       L"수로 정리",
                                       {40, 60},
                                       {46, 64},
                                       {40, 68},
                                       3,
                                       ResidentProfile::Civilian,
                                       3,
                                       7,
                                       1.2f},
                                      {"NPC_INNKEEPER",
                                       L"주모 · 옥분",
                                       L"다정하고 수다스러움",
                                       L"윤재도 여기서 물길 이야기를 했지요. 사람부터 살고 봐야죠.",
                                       L"주막 청소",
                                       {14, 38},
                                       {18, 40},
                                       {24, 32},
                                       5,
                                       ResidentProfile::Civilian,
                                       2,
                                       4,
                                       1.7f},
                                      {"NPC_SMITH",
                                       L"대장장이 · 덕봉",
                                       L"무뚝뚝하고 성실함",
                                       L"도끼날은 멀쩡해. 싸우다 부러진 물건은 아니야.",
                                       L"망치질",
                                       {46, 40},
                                       {50, 42},
                                       {46, 46},
                                       3,
                                       ResidentProfile::Civilian,
                                       3,
                                       8,
                                       1.2f},
                                      {"NPC_POTTER",
                                       L"옹기장이 · 순덕",
                                       L"꼼꼼함",
                                       L"항아리는 준비됐는데 채울 물이 모자라네요.",
                                       L"옹기 정리",
                                       {16, 52},
                                       {20, 54},
                                       {24, 48},
                                       5,
                                       ResidentProfile::Civilian,
                                       3,
                                       6,
                                       1.3f},
                                      {"NPC_WEAVER",
                                       L"베짜는 이 · 막례",
                                       L"조용하고 관찰력 높음",
                                       L"윤재가 해 뜨기 전에 동쪽으로 가는 걸 봤어요.",
                                       L"베 짜기",
                                       {12, 64},
                                       {16, 66},
                                       {20, 60},
                                       5,
                                       ResidentProfile::Civilian,
                                       4,
                                       9,
                                       1.1f},
                                      {"NPC_GRAIN_MERCHANT",
                                       L"곡물상 · 창수",
                                       L"계산적이지만 정직함",
                                       L"산길이 막히니 곡식 들여오기도 어렵군요.",
                                       L"곡식 점검",
                                       {44, 30},
                                       {54, 32},
                                       {50, 36},
                                       4,
                                       ResidentProfile::Trader,
                                       2,
                                       5,
                                       1.6f},
                                      {"NPC_CLOTH_MERCHANT",
                                       L"포목상 · 미연",
                                       L"친절하고 호기심 많음",
                                       L"그 부적의 천은 오래된 제물용 천 같아요.",
                                       L"천 정리",
                                       {36, 26},
                                       {38, 32},
                                       {44, 30},
                                       5,
                                       ResidentProfile::Trader,
                                       2,
                                       4,
                                       1.5f},
                                      {"NPC_PORTER",
                                       L"짐꾼 · 두칠",
                                       L"낙천적이고 의리 있음",
                                       L"사당까지 짐을 나르던 길인데, 다시 열리면 좋겠소.",
                                       L"짐 나르기",
                                       {52, 36},
                                       {60, 40},
                                       {44, 30},
                                       3,
                                       ResidentProfile::Trader,
                                       1,
                                       3,
                                       2.0f},
                                      {"NPC_HUNTER",
                                       L"사냥꾼 · 무진",
                                       L"신중함",
                                       L"사람의 발자국과 짐승의 발자국은 다르오.",
                                       L"숲 관찰",
                                       {58, 66},
                                       {66, 70},
                                       {58, 74},
                                       3,
                                       ResidentProfile::Hunter,
                                       3,
                                       5,
                                       1.8f},
                                      {"NPC_FISHER",
                                       L"냇가 어부 · 복남",
                                       L"느긋함",
                                       L"물살이 약해진 날부터 산이 조용하지 않았지.",
                                       L"어구 정리",
                                       {46, 72},
                                       {52, 76},
                                       {42, 72},
                                       1,
                                       ResidentProfile::Civilian,
                                       5,
                                       8,
                                       1.2f},
                                      {"NPC_SCHOLAR",
                                       L"훈장 · 문서방",
                                       L"논리적",
                                       L"소문보다 기록을 보아야 하네. 사당의 글을 살펴보게.",
                                       L"기록 열람",
                                       {10, 18},
                                       {14, 16},
                                       {18, 20},
                                       6,
                                       ResidentProfile::Civilian,
                                       5,
                                       9,
                                       1.2f},
                                      {"NPC_GUARD_CAPTAIN",
                                       L"순라 책임자 · 강필",
                                       L"질서와 보호",
                                       L"마을 안은 우리가 지키겠소. 경계 밖에서는 조심하시오.",
                                       L"초소 경계",
                                       {60, 44},
                                       {70, 44},
                                       {62, 54},
                                       6,
                                       ResidentProfile::Guard,
                                       2,
                                       3,
                                       2.2f},
                                      {"NPC_GUARD",
                                       L"순라꾼 · 석구",
                                       L"겁 많지만 책임감 있음",
                                       L"수상한 기척이 있으면 강필 어른께 먼저 알리겠소.",
                                       L"순찰 보고",
                                       {56, 48},
                                       {64, 46},
                                       {60, 44},
                                       6,
                                       ResidentProfile::TimidGuard,
                                       2,
                                       3,
                                       1.8f},
                                      {"NPC_SHAMAN",
                                       L"무당 · 월선",
                                       L"단호함",
                                       L"불안한 마음을 이용하는 자를 조심하세요.",
                                       L"장승 살피기",
                                       {24, 72},
                                       {30, 76},
                                       {30, 64},
                                       5,
                                       ResidentProfile::Civilian,
                                       4,
                                       7,
                                       1.3f},
                                      {"NPC_TEMPLE_MONK",
                                       L"승려 · 도윤",
                                       L"신중하고 온화함",
                                       L"사당지기는 원래 이 산을 지키던 존재였습니다.",
                                       L"등불 점검",
                                       {12, 76},
                                       {18, 76},
                                       {14, 70},
                                       2,
                                       ResidentProfile::Civilian,
                                       4,
                                       8,
                                       1.1f},
                                      {"NPC_BANDIT_LEADER",
                                       L"산적 두목 · 독수",
                                       L"위협과 탐욕",
                                       L"이 앞은 우리 구역이다. 더 다가오면 가만두지 않겠다.",
                                       L"거점 경계",
                                       {104, 56},
                                       {110, 56},
                                       {104, 62},
                                       3,
                                       ResidentProfile::Bandit,
                                       3,
                                       4,
                                       1.8f},
                                      {"NPC_BANDIT_SCOUT",
                                       L"산적 망꾼 · 칠복",
                                       L"의심과 회피",
                                       L"누구냐! 두목이 있는 곳까지 따라오지 마라.",
                                       L"망보기",
                                       {112, 62},
                                       {116, 56},
                                       {104, 56},
                                       4,
                                       ResidentProfile::Scout,
                                       1,
                                       3,
                                       2.3f},
                                      {"NPC_BANDIT_DESERTER",
                                       L"산적 출신 · 만돌",
                                       L"과거를 숨기고 싶음",
                                       L"저 동쪽 캠프는 피하시오. 나는 이제 조용히 살고 싶소.",
                                       L"쉼터 정리",
                                       {58, 28},
                                       {62, 32},
                                       {50, 28},
                                       3,
                                       ResidentProfile::Civilian,
                                       3,
                                       5,
                                       1.6f},
                                      {"NPC_HOARDER",
                                       L"물자 중개인 · 장두",
                                       L"탐욕과 회피",
                                       L"물자가 귀해졌으니 값이 오르는 건 당연하지 않겠소?",
                                       L"창고 잠금 확인",
                                       {52, 18},
                                       {58, 20},
                                       {44, 30},
                                       4,
                                       ResidentProfile::Trader,
                                       2,
                                       5,
                                       1.5f},
                                      {"NPC_GRAVE_ROBBER",
                                       L"도굴꾼 · 흑노",
                                       L"기회주의",
                                       L"이건 버려진 물건이야. 내 뒤를 따라오지 마!",
                                       L"유물 수색",
                                       {216, 152},
                                       {224, 148},
                                       {220, 160},
                                       4,
                                       ResidentProfile::Robber,
                                       2,
                                       5,
                                       2.1f}};
    static_assert(sizeof(definitions) / sizeof(definitions[0]) == 26, "Village needs 26 unique residents");

    for (size_t i = 0; i < 26; ++i)
    {
        const auto& def = definitions[i];
        if (i >= residents.size())
            residents.emplace_back(def.home, def.style, def.name, def.speech);
        auto& resident = residents[i];
        resident.contentId = def.id;
        resident.name = def.name;
        resident.line = def.speech;
        resident.personality = def.personality;
        resident.workLabel = def.work;
        resident.style = def.style;
        resident.profile = def.profile;
        resident.home = def.home;
        resident.workPoint = def.workPoint;
        resident.safePoint = resident.Hostile() ? def.home : Point(24, 32);
        if (resident.profile == ResidentProfile::TimidGuard)
            resident.safePoint = Point(60, 44);
        if (resident.contentId == "NPC_GRAIN_MERCHANT" || resident.contentId == "NPC_TEMPLE_MONK")
            resident.safePoint = def.home;
        resident.route = {def.home, def.workPoint, def.visit};
        resident.idleSeconds = def.idle;
        resident.workSeconds = def.duration;
        resident.speed = def.speed;
        villageCenters.push_back(def.home);
        branches.push_back({def.home, def.workPoint});
        branches.push_back({def.workPoint, def.visit});
        branches.push_back({def.visit, def.home});
    }

    for (Point location : {Point(8, 44),
                           Point(8, 58),
                           Point(8, 72),
                           Point(28, 56),
                           Point(40, 16),
                           Point(50, 52),
                           Point(54, 60),
                           Point(36, 78),
                           Point(98, 58),
                           Point(222, 166)})
        houses.emplace_back(location, "VillageHouse");

    for (const auto& center : villageCenters)
    {
        auto marker = SpawnActor<Actor>(center, "VillageWorkMarker");
        marker->AttachTo(environmentRoot);
        auto* actor = marker.get();
        marker->SetDrawFunction(
            [this, actor](Renderer& renderer)
            {
                const Point p = Project(actor->GetActorLocation());
                renderer.Rect(p.x - 12, p.y - 8, 24, 8, Color(.48f, .32f, .17f));
                renderer.Ellipse(p, 14, 5, Color(.24f, .19f, .12f, .5f));
            });
    }
}

bool Tutorial::VillageSafe(Point p) const
{
    return p.x < 64 && p.y < 80;
}

bool Tutorial::VillageSight(Point a, Point b) const
{
    const int steps = std::max(1, int(Distance(b - a) / .4f) + 1);
    for (int i = 0; i <= steps; ++i)
        if (!GroundPassable(a + (b - a) * (float(i) / steps)))
            return false;
    return true;
}

void Tutorial::ResetVillage()
{
    resetRequested = false;
    potions = 20;
    // The sandbox deliberately starts with Yunjae rescued; it does not implement main-story saves.
    for (auto& resident : residents)
    {
        resident.SetActorLocation(resident.home);
        resident.health = 100;
        resident.state = ResidentState::Idle;
        resident.timer = resident.idleSeconds;
        resident.thinkTimer = resident.repathTimer = resident.cooldown = resident.windup =
            resident.attackRecovery = 0;
        resident.warning = resident.phase = 0;
        resident.provoked = resident.walking = false;
        resident.routeIndex = resident.pathIndex = 0;
        resident.navigation.clear();
        resident.threat.reset();
        resident.interactionPartner.reset();
        resident.interactionLabel.clear();
        resident.interactionTalking = false;
        resident.interactionSeconds = resident.interactionTimeout = 0;
        resident.interactionCooldown = 4 + float(resident.GetActorId() % 3) * 4;
        resident.goal = resident.home;
    }
    enemies[0].home = Point(82, 24);
    enemies[0].SetActorLocation(enemies[0].home);
    SpawnVillageEnemies();
    r.ClearCachedGeometry(this);
    terrainPathState = -1;
}

void Tutorial::SpawnVillageEnemies()
{
    const Point camps[] = {{74, 46},
                           {88, 88},
                           {152, 24},
                           {152, 88},
                           {216, 24},
                           {280, 88},
                           {88, 216},
                           {216, 280},
                           {344, 344},
                           {120, 56},
                           {280, 152},
                           {344, 280}};
    const Point offsets[] = {{-2, -2}, {2, -2}, {-2, 2}, {2, 2}};
    for (int camp = 0; camp < 12; ++camp)
        for (int i = 0; i < 4; ++i)
        {
            const bool human = camp >= 9;
            auto& enemy =
                enemies.emplace_back(camps[camp] + offsets[i], human ? i % 2 : i % 3, human ? 90.f : 100.f);
            enemy.questTarget = false;
            enemy.human = human;
        }
}

void Tutorial::DamageEnemy(Enemy& enemy, float damage, bool playerCredit)
{
    if (enemy.hp <= 0 || enemy.IsPendingDestroy())
        return;
    enemy.hp = std::max(0.f, enemy.hp - damage);
    enemy.flash = .18f;
    if (enemy.hp > 0)
        return;
    enemy.windup = 0;
    enemy.respawn = 22;
    if (playerCredit)
    {
        ++materials;
        if (villageTest && !enemy.questTarget && materials % 3 == 0)
            ++potions;
        Tell(enemy.human ? L"산적을 물리쳤습니다. 추가 적은 봉인 의뢰에 포함되지 않습니다."
             : enemy.questTarget ? L"의뢰 대상 요괴를 물리쳤습니다."
                                 : L"요괴를 물리쳤습니다. 영혼 재료를 획득했습니다.");
    }
}

void Tutorial::DamageResident(Resident& resident, float damage)
{
    if (!resident.Hostile() || resident.health <= 0)
        return;
    resident.health = std::max(0.f, resident.health - damage);
    resident.provoked = true;
    resident.warning = 0;
    resident.state = ResidentState::Combat;
    if (resident.health <= 0)
    {
        resident.windup = 0;
        ++materials;
        Tell(resident.name + L" 패배. 고유 인물은 테스트 초기화 전까지 재등장하지 않습니다.");
    }
}

void Tutorial::BuildResidentPath(Resident& resident, Point target)
{
    ProfileScope scope(ProfileMetric::NpcPathMs);
    Profiler::Get().Record(ProfileMetric::NpcRepaths);
    resident.navigation.clear();
    resident.pathIndex = 0;
    resident.goal = target;
    resident.repathTimer = 2;
    const Point start = resident.GetActorLocation();
    if (VillageSight(start, target))
    {
        resident.navigation.push_back(target);
        return;
    }

    // Search only the local route rectangle; do not allocate a full 400x400 field per NPC.
    const int x0 = std::max(4, int(std::floor(std::min(start.x, target.x))) - 8);
    const int y0 = std::max(6, int(std::floor(std::min(start.y, target.y))) - 8);
    const int x1 = std::min(mapSize - 4, int(std::ceil(std::max(start.x, target.x))) + 8);
    const int y1 = std::min(mapSize - 4, int(std::ceil(std::max(start.y, target.y))) + 8);
    const int width = x1 - x0 + 1, height = y1 - y0 + 1;
    if (width <= 0 || height <= 0 || width * height > 8192)
        return;
    const auto cell = [&](Point p)
    {
        const int x = int(std::round(p.x)) - x0, y = int(std::round(p.y)) - y0;
        return x >= 0 && y >= 0 && x < width && y < height ? y * width + x : -1;
    };
    const auto point = [&](int index)
    {
        return Point(float(x0 + index % width), float(y0 + index / width));
    };
    const int origin = cell(start), finish = cell(target);
    if (origin < 0 || finish < 0 || !VillageSight(start, point(origin)) ||
        !VillageSight(point(finish), target))
        return;
    std::vector<int> previous(size_t(width * height), -1);
    std::queue<int> pending;
    previous[origin] = origin;
    pending.push(origin);
    const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};
    int visited = 0;
    while (!pending.empty() && previous[finish] < 0 && visited < 4096)
    {
        const int current = pending.front();
        pending.pop();
        ++visited;
        for (int d = 0; d < 4; ++d)
        {
            const int x = current % width + dx[d], y = current / width + dy[d];
            if (x < 0 || y < 0 || x >= width || y >= height)
                continue;
            const int next = y * width + x;
            if (previous[next] >= 0 || !VillageSight(point(current), point(next)))
                continue;
            previous[next] = current;
            pending.push(next);
        }
    }
    if (previous[finish] < 0)
        return;
    for (int current = finish; current != origin; current = previous[current])
        resident.navigation.push_back(point(current));
    resident.navigation.push_back(point(origin));
    std::reverse(resident.navigation.begin(), resident.navigation.end());
    resident.navigation.push_back(target);
}

void Tutorial::WalkResident(Resident& resident, Point target, float dt)
{
    if (Distance(resident.goal - target) > 1 || (resident.navigation.empty() && resident.repathTimer <= 0))
        BuildResidentPath(resident, target);
    while (resident.pathIndex < resident.navigation.size() &&
           Distance(resident.navigation[resident.pathIndex] - resident.GetActorLocation()) < .15f)
        ++resident.pathIndex;
    if (resident.pathIndex >= resident.navigation.size())
    {
        resident.navigation.clear();
        return;
    }
    const Point delta = resident.navigation[resident.pathIndex] - resident.GetActorLocation();
    const Point before = resident.GetActorLocation();
    resident.direction = Heading(delta);
    const float speed = resident.speed * (resident.state == ResidentState::Flee ? 1.65f : 1.f);
    Move(resident, resident.direction * std::min(Distance(delta), speed * dt));
    const float travelled = Distance(resident.GetActorLocation() - before);
    resident.walking = travelled > .0001f;
    resident.phase += travelled * 3;
    if (!resident.walking && resident.repathTimer <= 0)
        resident.navigation.clear();
}

void Tutorial::EndResidentInteraction(Resident& resident, bool completed)
{
    const auto partner = resident.interactionPartner.lock();
    const auto peer = dynamic_cast<Resident*>(partner.get());
    const auto clear = [](Resident& actor)
    {
        if (actor.state == ResidentState::Interact)
        {
            actor.state = actor.resumeState;
            actor.timer = actor.resumeTimer;
        }
        actor.interactionPartner.reset();
        actor.interactionLabel.clear();
        actor.interactionTalking = false;
        actor.interactionSeconds = actor.interactionTimeout = 0;
        actor.interactionCooldown = 25;
        actor.navigation.clear();
        actor.repathTimer = 0;
        actor.walking = false;
    };
    if (peer)
    {
        const auto reverse = peer->interactionPartner.lock();
        if (reverse.get() == &resident)
            clear(*peer);
    }
    clear(resident);
    Profiler::Get().Record(completed ? ProfileMetric::NpcInteractionsCompleted
                                     : ProfileMetric::NpcInteractionsCancelled);
}

void Tutorial::UpdateResidentInteractions(float dt)
{
    ProfileScope scope(ProfileMetric::NpcInteractionMs);
    for (auto& resident : residents)
        resident.interactionCooldown = std::max(0.f, resident.interactionCooldown - dt);

    for (auto& resident : residents)
    {
        if (resident.interactionLabel.empty())
            continue;
        const auto partner = resident.interactionPartner.lock();
        auto* peer = dynamic_cast<Resident*>(partner.get());
        if (!peer || resident.IsPendingDestroy() || peer->IsPendingDestroy() || resident.health <= 0 ||
            peer->health <= 0 || !resident.IsTickEnabled() || !peer->IsTickEnabled() ||
            resident.state != ResidentState::Interact || peer->state != ResidentState::Interact)
        {
            EndResidentInteraction(resident, false);
            continue;
        }
        if (resident.GetActorId() > peer->GetActorId())
            continue;
        resident.interactionTimeout -= dt;
        peer->interactionTimeout = resident.interactionTimeout;
        if (resident.interactionTimeout <= 0)
        {
            EndResidentInteraction(resident, false);
            continue;
        }
        const bool arrived = Distance(resident.GetActorLocation() - resident.interactionPoint) < .3f &&
                             Distance(peer->GetActorLocation() - peer->interactionPoint) < .3f;
        if (arrived)
        {
            resident.interactionTalking = peer->interactionTalking = true;
            resident.interactionSeconds -= dt;
            peer->interactionSeconds = resident.interactionSeconds;
            if (resident.interactionSeconds <= 0)
                EndResidentInteraction(resident, true);
        }
    }

    struct Pair
    {
        const char* first;
        const char* second;
        Point meeting;
        const wchar_t* label;
    };

    const Pair pairs[] = {{"NPC_GRAIN_MERCHANT", "NPC_PORTER", {48, 34}, L"물품 확인"},
                          {"NPC_FARMER", "NPC_WOODCUTTER", {34, 44}, L"안부 대화"},
                          {"NPC_GUARD", "NPC_GUARD_CAPTAIN", {60, 46}, L"순찰 보고"}};
    const auto find = [this](const char* id) -> Resident*
    {
        for (auto& resident : residents)
            if (resident.contentId == id)
                return &resident;
        return nullptr;
    };
    const auto available = [this](const Resident* actor)
    {
        return actor && !actor->IsPendingDestroy() && actor->health > 0 && actor->IsTickEnabled() &&
               !actor->Hostile() && actor->interactionLabel.empty() && actor->interactionCooldown <= 0 &&
               VillageSafe(actor->GetActorLocation()) &&
               (actor->state == ResidentState::Idle || actor->state == ResidentState::Work ||
                actor->state == ResidentState::MoveRoute);
    };
    for (const auto& pair : pairs)
    {
        auto* first = find(pair.first);
        auto* second = find(pair.second);
        if (!available(first) || !available(second) ||
            Distance(first->GetActorLocation() - second->GetActorLocation()) > 12)
            continue;
        const auto start = [&pair](Resident& actor, Resident& peer, Point offset)
        {
            actor.resumeState = actor.state;
            actor.resumeTimer = actor.timer;
            actor.state = ResidentState::Interact;
            actor.interactionPartner = peer.shared_from_this();
            actor.interactionLabel = pair.label;
            actor.interactionPoint = pair.meeting + offset;
            actor.interactionSeconds = 3;
            actor.interactionTimeout = 15;
            actor.interactionTalking = false;
            actor.navigation.clear();
            actor.repathTimer = 0;
        };
        start(*first, *second, Point(-.8f, 0));
        start(*second, *first, Point(.8f, 0));
        Profiler::Get().Record(ProfileMetric::NpcInteractionsStarted);
    }
    int participants = 0;
    for (const auto& resident : residents)
        if (resident.state == ResidentState::Interact)
            ++participants;
    Profiler::Get().Record(ProfileMetric::NpcInteractionPairs, participants / 2);
}

void Tutorial::UpdateResident(Resident& resident, float dt)
{
    if (resident.health <= 0 || resident.IsPendingDestroy())
        return;
    ProfileScope scope(ProfileMetric::NpcAiMs);
    Profiler::Get().Record(ProfileMetric::NpcUpdates);
    resident.walking = false;
    resident.cooldown = std::max(0.f, resident.cooldown - dt);
    resident.attackRecovery = std::max(0.f, resident.attackRecovery - dt);
    resident.repathTimer = std::max(0.f, resident.repathTimer - dt);
    resident.thinkTimer -= dt;

    const Point location = resident.GetActorLocation();
    const float playerDistance = Distance(PlayerLocation() - location);
    if (resident.Hostile())
    {
        const bool inside = playerDistance < resident.threatRadius &&
                            Distance(PlayerLocation() - resident.home) < resident.chaseLimit &&
                            !VillageSafe(PlayerLocation()) && VillageSight(location, PlayerLocation());
        if (resident.windup > 0)
        {
            resident.windup -= dt;
            if (resident.windup <= 0)
            {
                if (inside && playerDistance < 2.2f && VillageSight(location, PlayerLocation()))
                    Hurt(resident.profile == ResidentProfile::Bandit ? 20.f : 12.f);
                resident.cooldown = 1.8f;
                resident.attackRecovery = .25f;
            }
            return;
        }
        if (inside)
        {
            if (resident.state != ResidentState::Alert && resident.state != ResidentState::Combat &&
                resident.state != ResidentState::Flee)
            {
                resident.state = ResidentState::Alert;
                resident.warning = 2.5f;
                Tell(resident.name + L": " + resident.line);
            }
            resident.warning = std::max(0.f, resident.warning - dt);
            if (resident.profile == ResidentProfile::Robber && !resident.provoked &&
                Distance(PlayerLocation() - resident.home) > 3)
            {
                resident.state = ResidentState::Flee;
                WalkResident(resident, resident.home, dt);
                return;
            }
            if (resident.warning > 0)
            {
                if (resident.profile == ResidentProfile::Scout)
                    WalkResident(resident, Point(104, 56), dt);
                return;
            }
            resident.state = ResidentState::Combat;
            if (playerDistance > 1.6f)
                WalkResident(resident, PlayerLocation(), dt);
            else if (resident.cooldown <= 0)
            {
                resident.aim = Heading(PlayerLocation() - location);
                resident.windup = .8f;
            }
            return;
        }
        if (resident.state == ResidentState::Alert || resident.state == ResidentState::Combat ||
            resident.state == ResidentState::Flee)
        {
            resident.state = ResidentState::ReturnHome;
            resident.provoked = false;
        }
    }
    else
    {
        if (resident.thinkTimer <= 0)
        {
            resident.thinkTimer = playerDistance > 100 ? 1.f : .3f;
            resident.threat.reset();
            float closest = resident.threatRadius;
            for (auto& enemy : enemies)
            {
                if (enemy.hp <= 0 || enemy.IsPendingDestroy() || enemy.questTarget)
                    continue;
                const float distance = Distance(enemy.GetActorLocation() - location);
                if (distance < closest)
                {
                    closest = distance;
                    resident.threat = enemy.shared_from_this();
                }
            }
            for (auto& other : residents)
            {
                if (!other.Hostile() || other.health <= 0 || other.state != ResidentState::Combat)
                    continue;
                const float distance = Distance(other.GetActorLocation() - location);
                if (distance < closest)
                {
                    closest = distance;
                    resident.threat = other.shared_from_this();
                }
            }
        }
        const auto threat = resident.threat.lock();
        bool danger = threat && !threat->IsPendingDestroy() && threat->IsVisible() &&
                      Distance(threat->GetActorLocation() - location) < resident.threatRadius + 2;
        const bool guard = resident.profile == ResidentProfile::Guard;
        if (danger)
        {
            if (!resident.interactionLabel.empty())
                EndResidentInteraction(resident, false);
            if (guard && Distance(threat->GetActorLocation() - resident.home) < resident.chaseLimit)
            {
                resident.state = ResidentState::Combat;
                const float distance = Distance(threat->GetActorLocation() - location);
                if (distance > 1.8f)
                    WalkResident(resident, threat->GetActorLocation(), dt);
                else if (resident.windup <= 0 && resident.cooldown <= 0)
                {
                    resident.windup = .6f;
                    resident.aim = Heading(threat->GetActorLocation() - location);
                }
                if (resident.windup > 0)
                {
                    resident.windup -= dt;
                    if (resident.windup <= 0)
                    {
                        if (distance < 2.3f && VillageSight(location, threat->GetActorLocation()))
                        {
                            if (auto enemy = dynamic_cast<Enemy*>(threat.get()))
                                DamageEnemy(*enemy, 24, false);
                            if (auto bandit = dynamic_cast<Resident*>(threat.get()))
                            {
                                bandit->health = std::max(0.f, bandit->health - 24);
                                if (bandit->health <= 0)
                                    bandit->windup = 0;
                            }
                        }
                        resident.cooldown = 1.2f;
                        resident.attackRecovery = .25f;
                    }
                }
                return;
            }
            if (resident.state != ResidentState::Alert && resident.state != ResidentState::Flee)
            {
                resident.state = ResidentState::Alert;
                resident.timer = resident.profile == ResidentProfile::Hunter ? 1.5f : .7f;
                if (playerDistance < 12)
                    Tell(resident.name + L": 위험합니다! 안전한 곳으로 물러나세요.");
            }
            if (resident.state == ResidentState::Alert)
            {
                resident.timer -= dt;
                if (resident.timer <= 0)
                    resident.state = ResidentState::Flee;
                return;
            }
            resident.state = ResidentState::Flee;
            WalkResident(resident, resident.safePoint, dt);
            return;
        }
        resident.windup = 0;
        if (resident.state == ResidentState::Flee || resident.state == ResidentState::Alert ||
            resident.state == ResidentState::Combat)
            resident.state = ResidentState::ReturnHome;
    }

    if (resident.state == ResidentState::Interact)
    {
        const auto partner = resident.interactionPartner.lock();
        if (!partner || partner->IsPendingDestroy())
        {
            EndResidentInteraction(resident, false);
            return;
        }
        if (!resident.interactionTalking)
            WalkResident(resident, resident.interactionPoint, dt);
        resident.direction = Heading(partner->GetActorLocation() - resident.GetActorLocation());
        return;
    }

    if (resident.state == ResidentState::ReturnHome)
    {
        WalkResident(resident, resident.home, dt);
        if (Distance(resident.GetActorLocation() - resident.home) < .3f)
        {
            resident.state = ResidentState::Idle;
            resident.timer = resident.idleSeconds;
            resident.routeIndex = 0;
        }
        return;
    }
    if (resident.state == ResidentState::MoveRoute)
    {
        Point target = resident.route[resident.routeIndex];
        // Traders only add the reopened outer route after the tutorial seal is restored.
        if ((resident.contentId == "NPC_PEDDLER" || resident.contentId == "NPC_PORTER") &&
            resident.routeIndex == 1 && IsShortcutOpen())
            target = Point(60, 72);
        WalkResident(resident, target, dt);
        if (Distance(resident.GetActorLocation() - target) < .3f)
        {
            resident.state = ResidentState::Work;
            resident.timer = resident.workSeconds;
        }
        return;
    }
    resident.timer -= dt;
    if (resident.timer > 0)
        return;
    if (resident.state == ResidentState::Idle)
    {
        resident.state = ResidentState::Work;
        resident.timer = resident.workSeconds;
    }
    else
    {
        resident.routeIndex = (resident.routeIndex + 1) % resident.route.size();
        resident.state = ResidentState::MoveRoute;
        resident.navigation.clear();
        resident.repathTimer = 0;
    }
}

const wchar_t* Tutorial::ResidentStateName(ResidentState state) const
{
    switch (state)
    {
    case ResidentState::Idle:
        return L"휴식";
    case ResidentState::MoveRoute:
        return L"이동";
    case ResidentState::Work:
        return L"작업";
    case ResidentState::Talk:
        return L"대화";
    case ResidentState::Alert:
        return L"경계";
    case ResidentState::Flee:
        return L"피신";
    case ResidentState::Combat:
        return L"전투";
    case ResidentState::ReturnHome:
        return L"복귀";
    case ResidentState::Interact:
        return L"교류";
    }
    return L"대기";
}

std::wstring Tutorial::ResidentSpeech(const Resident& resident) const
{
    if (resident.contentId == "NPC_ELDER" && sealQuest == SealQuest::Reported)
        return L"덕분에 봉인이 돌아왔소. 이제 주민들과 외곽을 자유롭게 살펴보시오.";
    if (IsShortcutOpen() && !resident.Hostile())
        return resident.line + L" 봉인이 돌아와 한숨 돌렸습니다.";
    return resident.line;
}

void Tutorial::DrawVillageResident(const Resident& resident)
{
    const Point p = Project(resident.GetActorLocation());
    bool talking = speaker >= 0 && dialog >= 0 && &residents[speaker] == &resident;
    const ResidentState state = talking ? ResidentState::Talk : resident.state;
    Point direction = talking ? Heading(PlayerLocation() - resident.GetActorLocation()) : resident.direction;
    const int frame = resident.windup > 0 ? 7 : resident.walking ? 1 + int(resident.phase) % 6 : 0;
    const Color tint = resident.Hostile() ? Color(.85f, .60f, .55f) : Color(1, 1, 1);
    r.Ellipse(p, 17, 7, Color(.01f, .02f, .025f, .5f));
    const float attackWindup = resident.Hostile() ? .8f : .6f;
    const bool recovering = resident.attackRecovery > 0;
    const bool attacking = resident.windup > 0 || recovering;
    const float phase = resident.windup > 0 ? .43f * (1 - resident.windup / attackWindup)
                        : recovering        ? .43f + .57f * (1 - resident.attackRecovery / .25f)
                                            : resident.phase / 6.f;
    const auto motion = attacking          ? Renderer::Motion::Attack
                        : resident.walking ? Renderer::Motion::Walk
                                           : Renderer::Motion::Idle;
    if (!r.AnimatedModel(
            p, resident.contentId, Facing(attacking ? resident.aim : direction), motion, phase, 128, tint) &&
        !r.ModelSprite(p, resident.contentId, Facing(direction), 96, tint))
        r.Person(p, resident.style, Facing(direction), frame, tint);
    if (state == ResidentState::Work)
    {
        const float motion = std::sin(clock * 5) * 5;
        if (resident.contentId == "NPC_SCHOLAR")
            r.Rect(p.x + 4, p.y - 39, 17, 12, Color(.82f, .77f, .60f));
        else if (resident.contentId == "NPC_MONK" || resident.contentId == "NPC_TEMPLE_MONK" ||
                 resident.contentId == "NPC_SHAMAN")
            r.Ellipse(p + Point(0, -36 + motion * .15f), 5, 4, Color(.78f, .62f, .40f));
        else if (resident.profile == ResidentProfile::Trader || resident.contentId == "NPC_POTTER")
            r.Ellipse(p + Point(15, -16 + motion * .2f), 8, 10, Color(.55f, .38f, .22f));
        else
            r.Line(p + Point(8, -36), p + Point(21, -42 + motion), 3, Color(.65f, .47f, .27f));
    }
    if (resident.windup > 0)
        GroundDiamond(resident.GetActorLocation() + resident.aim, 1.5f, Color(.95f, .3f, .15f, .35f));
    if (resident.Hostile())
    {
        r.Rect(p.x - 18, p.y - 93, 36, 4, Color(.15f, .08f, .08f));
        r.Rect(p.x - 18, p.y - 93, resident.health * .36f, 4, Color(.8f, .27f, .2f));
    }
    if (Distance(PlayerLocation() - resident.GetActorLocation()) < 14)
    {
        r.Text(p.x - 46,
               p.y - 116,
               resident.name,
               resident.Hostile() ? Color(1, .55f, .4f) : Color(1, .85f, .55f));
        r.Text(p.x - 46,
               p.y - 98,
               state == ResidentState::Interact ? resident.interactionLabel
               : state == ResidentState::Work   ? resident.workLabel
                                                : ResidentStateName(state),
               Color(.7f, .85f, .8f));
    }
}
