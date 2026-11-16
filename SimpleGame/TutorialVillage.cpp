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
    struct Placement
    {
        const char* id;
        const wchar_t* name;
        Point home;
        int style;
    };

    const Placement placements[] = {{"NPC_ELDER", L"이장 · 만석", {18, 24}, 1},
                                    {"NPC_HERBALIST", L"약초꾼 · 연화", {22, 28}, 2},
                                    {"NPC_FARMER", L"농부 · 돌쇠", {30, 42}, 1},
                                    {"NPC_PEDDLER", L"보부상 · 덕수", {42, 24}, 4},
                                    {"NPC_WOODCUTTER", L"나무꾼 · 길상", {38, 46}, 3},
                                    {"NPC_MONK", L"행각승 · 혜담", {30, 64}, 2},
                                    {"NPC_YUNJAE", L"나무꾼 · 윤재", {40, 60}, 3},
                                    {"NPC_INNKEEPER", L"주모 · 옥분", {14, 38}, 5},
                                    {"NPC_SMITH", L"대장장이 · 덕봉", {46, 40}, 3},
                                    {"NPC_POTTER", L"옹기장이 · 순덕", {16, 52}, 5},
                                    {"NPC_WEAVER", L"베짜는 이 · 막례", {12, 64}, 5},
                                    {"NPC_GRAIN_MERCHANT", L"곡물상 · 창수", {44, 30}, 4},
                                    {"NPC_CLOTH_MERCHANT", L"포목상 · 미연", {36, 26}, 5},
                                    {"NPC_PORTER", L"짐꾼 · 두칠", {52, 36}, 3},
                                    {"NPC_HUNTER", L"사냥꾼 · 무진", {58, 66}, 3},
                                    {"NPC_FISHER", L"냇가 어부 · 복남", {46, 72}, 1},
                                    {"NPC_SCHOLAR", L"훈장 · 문서방", {10, 18}, 6},
                                    {"NPC_GUARD_CAPTAIN", L"순라 책임자 · 강필", {60, 44}, 6},
                                    {"NPC_GUARD", L"순라꾼 · 석구", {56, 48}, 6},
                                    {"NPC_SHAMAN", L"무당 · 월선", {24, 72}, 5},
                                    {"NPC_TEMPLE_MONK", L"승려 · 도윤", {12, 76}, 2},
                                    {"NPC_BANDIT_LEADER", L"산적 두목 · 독수", {104, 56}, 3},
                                    {"NPC_BANDIT_SCOUT", L"산적 망꾼 · 칠복", {112, 62}, 4},
                                    {"NPC_BANDIT_DESERTER", L"산적 출신 · 만돌", {58, 28}, 3},
                                    {"NPC_HOARDER", L"물자 중개인 · 장두", {52, 18}, 4},
                                    {"NPC_GRAVE_ROBBER", L"도굴꾼 · 흑노", {216, 152}, 4}};
    for (size_t i = 0; i < sizeof(placements) / sizeof(placements[0]); ++i)
    {
        const auto& placement = placements[i];
        if (i >= residents.size())
            residents.emplace_back(placement.home, placement.style, placement.name, L"");
        auto& resident = residents[i];
        resident.contentId = placement.id;
        resident.name = placement.name;
        resident.style = placement.style;
        resident.home = resident.safePoint = resident.workPoint = placement.home;
        resident.route = {placement.home};
        villageCenters.push_back(placement.home);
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
    villageReported = resetRequested = false;
    potions = 20;
    // The sandbox deliberately starts with Yunjae rescued; it does not implement main-story saves.
    for (auto& resident : residents)
    {
        resident.SetActorLocation(resident.home);
        resident.health = 100;
        resident.state = ResidentState::Idle;
        resident.timer = resident.idleSeconds;
        resident.thinkTimer = resident.repathTimer = resident.cooldown = resident.windup = 0;
        resident.warning = resident.phase = 0;
        resident.provoked = resident.walking = false;
        resident.routeIndex = resident.pathIndex = 0;
        resident.navigation.clear();
        resident.threat.reset();
        resident.goal = resident.home;
    }
    enemies[0].home = Point(82, 24);
    enemies[0].SetActorLocation(enemies[0].home);
    r.ClearCachedGeometry();
    terrainPathState = -1;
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
    }
    return L"대기";
}

std::wstring Tutorial::ResidentSpeech(const Resident& resident) const
{
    if (resident.contentId == "NPC_ELDER" && villageReported)
        return L"덕분에 봉인이 돌아왔소. 이제 주민들과 외곽을 자유롭게 살펴보시오.";
    if (quest >= 2 && !resident.Hostile())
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
               state == ResidentState::Work ? resident.workLabel : ResidentStateName(state),
               Color(.7f, .85f, .8f));
    }
}
