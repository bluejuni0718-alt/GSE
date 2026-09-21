#include "stdafx.h"
#include "LevelOne.h"

#include <algorithm>
#include <cmath>
#include <cwchar>
#include <queue>
#include <chrono>

namespace
{
    float Distance(Point p)
    {
        return std::sqrt(p.x * p.x + p.y * p.y);
    }

    Point Normalize(Point p)
    {
        float length = Distance(p);
        return length > .0001f ? p * (1.f / length) : Point(1, 0);
    }

    float Dot(Point a, Point b)
    {
        return a.x * b.x + a.y * b.y;
    }

    int Direction(Point direction)
    {
        Point screen(direction.x - direction.y, (direction.x + direction.y) * .5f);

        if (std::abs(screen.x) > std::abs(screen.y))
            return screen.x < 0 ? 2 : 3;

        return screen.y < 0 ? 1 : 0;
    }
}

LevelOne::LevelOne(Renderer& target) : renderer(target)
{
    auto seed = static_cast<unsigned>(std::chrono::high_resolution_clock::now().time_since_epoch().count());
    random.seed(seed);
    player = camera = camp;
    mouse = Project(player, 22);
    GenerateMap();
    SpawnMonsters();
    Tell(L"제1지역 · 안개 사냥터. 요괴를 사냥하고 [E]로 전리품을 획득하세요. [C] 능력치");
}

bool LevelOne::IsOpen(int x, int y) const
{
    return x > 0 && y > 0 && x < MapSize - 1 && y < MapSize - 1 && !tiles[y * MapSize + x].blocked;
}

void LevelOne::BuildNavigation(Point origin)
{
    navigation.assign(MapCells, -1);
    int ox = int(std::floor(origin.x + .5f)), oy = int(std::floor(origin.y + .5f));

    if (!IsOpen(ox, oy))
        return;

    std::queue<int> pending;
    navigation[oy * MapSize + ox] = 0;
    pending.push(oy * MapSize + ox);
    const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};

    while (!pending.empty())
    {
        int current = pending.front();
        pending.pop();
        int x = current % MapSize, y = current / MapSize;

        for (int i = 0; i < 4; ++i)
        {
            int nx = x + dx[i], ny = y + dy[i];

            if (!IsOpen(nx, ny) || navigation[ny * MapSize + nx] >= 0)
                continue;

            navigation[ny * MapSize + nx] = navigation[current] + 1;
            pending.push(ny * MapSize + nx);
        }
    }
}

void LevelOne::GenerateMap()
{
    tiles.assign(MapCells, {});
    float riverPhase = float(random() % 1000) / 100.f;

    for (int y = 0; y < MapSize; ++y)
    {
        float river = 55 + std::sin(y * .06f + riverPhase) * 15;

        for (int x = 0; x < MapSize; ++x)
        {
            Tile& tile = tiles[y * MapSize + x];
            bool border = x == 0 || y == 0 || x == MapSize - 1 || y == MapSize - 1;
            tile.blocked = border || random() % 100 < 18;
            tile.prop = random() % 5 == 0 ? 1 : 0;
            tile.material = std::abs(x - river) < 2.5f ? 2 : random() % 5 == 0 ? 1 : 0;

            // A connected road skeleton is retained regardless of random obstacles.
            if (!border && (x % 8 == 0 || y % 8 == 0))
            {
                tile.blocked = false;
                tile.material = 1;
            }

            if (Distance(Point(float(x), float(y)) - camp) < 6)
            {
                tile.blocked = false;
                tile.material = 1;
            }
        }
    }

    BuildNavigation(camp);

    // Every isolated walkable cell is connected to an existing horizontal road.
    // Clearance is a full tile, wider than the player's collision diameter.
    for (int y = 1; y < MapSize - 1; ++y)
    {
        for (int x = 1; x < MapSize - 1; ++x)
        {
            if (!IsOpen(x, y) || navigation[y * MapSize + x] >= 0)
                continue;

            int roadY = std::max(8, (y / 8) * 8);
            int from = std::min(y, roadY), to = std::max(y, roadY);

            for (int row = from; row <= to; ++row)
            {
                tiles[row * MapSize + x].blocked = false;
                tiles[row * MapSize + x].material = 1;
            }
        }
    }

    BuildNavigation(camp);

    // Runtime invariant: never leave a traversable cell outside the camp's component.
    // This fallback also keeps the game usable if future generation rules change.
    bool connected = true;

    for (int y = 1; y < MapSize - 1; ++y)
        for (int x = 1; x < MapSize - 1; ++x)
            if (IsOpen(x, y) && navigation[y * MapSize + x] < 0)
                connected = false;

    if (!connected)
    {
        for (int y = 1; y < MapSize - 1; ++y)
            for (int x = 1; x < MapSize - 1; ++x)
                tiles[y * MapSize + x].blocked = false;

        BuildNavigation(camp);
    }

    pathTimer = 0;
}

void LevelOne::SpawnMonsters()
{
    monsters.clear();
    projectiles.clear();
    drops.clear();
    std::vector<Point> close, far;

    for (int y = 3; y < MapSize - 3; ++y)
    {
        for (int x = 3; x < MapSize - 3; ++x)
        {
            Point p{float(x), float(y)};
            float distance = Distance(p - camp);

            if (!CanStand(p) || navigation[y * MapSize + x] < 0 || distance < 10)
                continue;

            (distance < 32 ? close : far).push_back(p);
        }
    }

    std::shuffle(close.begin(), close.end(), random);
    std::shuffle(far.begin(), far.end(), random);

    auto populate = [&](const std::vector<Point>& candidates, size_t limit)
    {
        size_t count = 0;

        for (Point position : candidates)
        {
            bool crowded = false;

            for (const auto& other : monsters)
                if (Distance(position - other.home) < 5)
                    crowded = true;

            if (crowded)
                continue;

            Monster monster;
            monster.position = monster.home = position;
            monster.kind = int(random() % 3);
            monster.maximumHealth = monster.health = monster.kind == 2   ? 150.f
                                                     : monster.kind == 1 ? 75.f
                                                                         : 95.f;
            monsters.push_back(monster);

            if (++count >= limit)
                break;
        }
    };

    populate(close, 24);
    populate(far, 40);
}

bool LevelOne::CanStand(Point p) const
{
    constexpr float radius = .25f;

    for (float dx : {-radius, radius})
        for (float dy : {-radius, radius})
            if (!IsOpen(int(std::floor(p.x + dx + .5f)), int(std::floor(p.y + dy + .5f))))
                return false;

    return true;
}

void LevelOne::Move(Point& position, Point delta)
{
    int steps = std::max(1, int(Distance(delta) / .1f) + 1);
    delta = delta * (1.f / steps);

    for (int i = 0; i < steps; ++i)
    {
        Point next = position + Point(delta.x, 0);

        if (CanStand(next))
            position = next;

        next = position + Point(0, delta.y);

        if (CanStand(next))
            position = next;
    }
}

Point LevelOne::Project(Point p, float height) const
{
    p = p - camera;
    return {renderer.Width() * .5f + (p.x - p.y) * 36, renderer.Height() * .53f + (p.x + p.y) * 18 - height};
}

bool LevelOne::Visible(Point p, float margin) const
{
    Point screen = Project(p);
    return screen.x > -margin && screen.x < renderer.Width() + margin && screen.y > -margin &&
           screen.y < renderer.Height() + margin;
}

Point LevelOne::Aim() const
{
    Point delta = mouse - Project(player, 22);

    if (Distance(delta) < 4)
        return facing;

    return Normalize({delta.x / 72 + delta.y / 36, delta.y / 36 - delta.x / 72});
}

Point LevelOne::Pursuit(Point p) const
{
    int x = int(std::floor(p.x + .5f)), y = int(std::floor(p.y + .5f));
    int best = navigation[y * MapSize + x];
    Point target = p;
    const int dx[] = {1, -1, 0, 0}, dy[] = {0, 0, 1, -1};

    for (int i = 0; i < 4; ++i)
    {
        int nx = x + dx[i], ny = y + dy[i];

        if (IsOpen(nx, ny) && navigation[ny * MapSize + nx] >= 0 && navigation[ny * MapSize + nx] < best)
        {
            best = navigation[ny * MapSize + nx];
            target = {float(nx), float(ny)};
        }
    }

    return target - p;
}

void LevelOne::Tell(const std::wstring& message)
{
    notice = message;
    noticeTime = 6;
}

std::uint64_t LevelOne::Threshold(int level) const
{
    // Total experience needed to reach the following level: 100, 240, 420, ...
    return std::uint64_t(level) * 100 + std::uint64_t(level) * (level - 1) * 20;
}

LevelOne::Stats LevelOne::CalculateStats() const
{
    Stats result;

    while (result.level < 50 && experience >= Threshold(result.level))
        ++result.level;

    int growth = result.level - 1;
    result.maximumHealth = 100.f + growth * 18;
    result.attack = 20.f + growth * 4;
    result.spell = 34.f + growth * 6;
    result.defense = float(growth * 2);
    return result;
}

void LevelOne::GainExperience(unsigned amount)
{
    experience += amount;
    Stats previous = stats;
    stats = CalculateStats();

    if (stats.level > previous.level)
    {
        health = std::min(stats.maximumHealth, health + stats.maximumHealth - previous.maximumHealth);
        Tell(L"레벨 상승! " + std::to_wstring(stats.level) + L"레벨 · 체력·공격·부적·방어 증가 [C] 확인");
    }
    else
        Tell(L"경험치 +" + std::to_wstring(amount) + L" · 전리품 가까이에서 [E]를 누르세요.");
}

void LevelOne::DamageMonster(Monster& monster, float damage)
{
    if (monster.health <= 0 || monster.rewarded)
        return;

    monster.health = std::max(0.f, monster.health - damage);
    monster.flash = .16f;

    if (monster.health > 0)
        return;

    monster.rewarded = true;
    monster.respawn = 22;
    ++kills;
    GainExperience(monster.kind == 2 ? 60 : monster.kind == 1 ? 45 : 35);

    if (drops.size() >= 128)
        drops.erase(drops.begin());

    drops.push_back({monster.position, int(random() % 3), int(random() % 3) + 1, 120});
}

void LevelOne::DamagePlayer(float damage)
{
    if (dead || invincible > 0 || dodgeTime > 0 || Distance(player - camp) < 5)
        return;

    health = std::max(0.f, health - std::max(1.f, damage - stats.defense));
    invincible = .7f;

    if (health <= 0)
    {
        dead = true;
        ClearInput();
    }
}

void LevelOne::Attack()
{
    if (paused || dead || panel || regeneratePrompt || attackCooldown > 0)
        return;

    facing = slashDirection = Aim();
    slashTime = .2f;
    attackCooldown = .42f;

    for (auto& monster : monsters)
    {
        Point delta = monster.position - player;
        bool clear = true;

        for (int i = 1; i <= 8; ++i)
            if (!CanStand(player + delta * (i / 8.f)))
                clear = false;

        if (Distance(delta) < 2.2f && Dot(Normalize(delta), facing) > .05f && clear)
            DamageMonster(monster, stats.attack);
    }
}

void LevelOne::Cast()
{
    if (spellCooldown > 0)
        return;

    facing = Aim();
    projectiles.push_back({player, facing * 10, 1.5f, false});
    spellCooldown = 2.4f;
}

void LevelOne::Interact()
{
    if (Distance(player - camp) < 4)
    {
        health = stats.maximumHealth;
        potions = std::max(potions, 3);
        Tell(L"야영지에서 체력을 회복하고 회복약을 세 개까지 보충했습니다.");
        return;
    }

    bool collected = false;

    for (auto& drop : drops)
    {
        if (drop.remaining <= 0 || Distance(drop.position - player) > 2)
            continue;

        bool clear = true;
        Point delta = drop.position - player;

        for (int i = 1; i <= 6; ++i)
            if (!CanStand(player + delta * (i / 6.f)))
                clear = false;

        if (!clear)
            continue;

        if (drop.kind == 0)
            coins += drop.amount * 5;
        else if (drop.kind == 1)
            potions += drop.amount;
        else
            herbs += drop.amount;

        drop.remaining = 0;
        collected = true;
    }

    Tell(collected ? L"전리품을 획득했습니다. [I]로 보유 아이템을 확인하세요."
                   : L"주울 전리품이 가까이에 없습니다.");
}

void LevelOne::ClearInput()
{
    keys.fill(false);
}

void LevelOne::Mouse(int x, int y, bool attack)
{
    mouse = {float(x), float(y)};

    if (attack)
        Attack();
}

void LevelOne::Key(unsigned char raw, bool down)
{
    unsigned char key = raw >= 'A' && raw <= 'Z' ? raw - 'A' + 'a' : raw;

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
        if (regeneratePrompt)
            regeneratePrompt = false;
        else if (panel)
            panel = false;
        else if (!dead)
            paused = !paused;

        ClearInput();
        return;
    }

    if (key == 13 && (dead || regeneratePrompt))
    {
        if (regeneratePrompt)
        {
            GenerateMap();
            SpawnMonsters();
            regeneratePrompt = false;
            Tell(L"새 사냥터를 생성했습니다. 경험치·능력치·보유 아이템은 유지됩니다.");
        }
        else
            Tell(L"야영지에서 회복했습니다. 경험치와 아이템은 유지됩니다.");

        player = camera = camp;
        health = stats.maximumHealth;
        potions = std::max(potions, 3);
        dead = false;
        projectiles.clear();
        dodgeTime = 0;
        invincible = 2;
        pathTimer = 0;
        ClearInput();
        return;
    }

    if (paused || dead || regeneratePrompt)
        return;

    if (key == 'c' || key == 'i')
    {
        panel = !panel;
        ClearInput();
        return;
    }

    if (panel)
        return;

    if (key == 'n')
    {
        regeneratePrompt = true;
        ClearInput();
    }
    else if (key == 'e')
        Interact();
    else if (key == 'q')
        Cast();
    else if (key == 'r' && potions > 0 && health < stats.maximumHealth)
    {
        --potions;
        health = std::min(stats.maximumHealth, health + stats.maximumHealth * .45f);
        Tell(L"회복약 사용 · 최대 체력의 45% 회복");
    }
    else if (key == ' ' && dodgeCooldown <= 0)
    {
        Point input(float(keys['d']) - float(keys['a']), float(keys['s']) - float(keys['w']));
        dodgeDirection =
            Distance(input) > .1f ? Normalize({input.x + 2 * input.y, 2 * input.y - input.x}) : facing;
        dodgeTime = .2f;
        dodgeCooldown = 1.5f;
    }
}

void LevelOne::Update(float dt)
{
    if (paused || dead || panel || regeneratePrompt)
        return;

    clock += dt;
    auto decay = [dt](float& value)
    {
        value = std::max(0.f, value - dt);
    };
    decay(attackCooldown);
    decay(spellCooldown);
    decay(dodgeCooldown);
    decay(invincible);
    decay(slashTime);
    decay(noticeTime);
    decay(pathTimer);

    Point previous = player;
    Point input(float(keys['d']) - float(keys['a']), float(keys['s']) - float(keys['w']));

    if (dodgeTime > 0)
    {
        Move(player, dodgeDirection * (11 * dt));
        decay(dodgeTime);
    }
    else if (Distance(input) > .1f)
    {
        facing = Normalize({input.x + 2 * input.y, 2 * input.y - input.x});
        Move(player, facing * (3.8f * dt));
    }

    float traveled = Distance(player - previous);
    moving = traveled > .0001f;
    walkPhase += traveled * 3;
    camera = camera + (player - camera) * (1 - std::exp(-9 * dt));

    if (pathTimer <= 0)
    {
        BuildNavigation(player);
        pathTimer = .3f;
    }

    for (auto& monster : monsters)
    {
        if (monster.health <= 0)
        {
            decay(monster.respawn);

            if (monster.respawn <= 0 && Distance(player - monster.home) > 5)
            {
                monster.position = monster.home;
                monster.health = monster.maximumHealth;
                monster.rewarded = false;
                monster.cooldown = 2;
                monster.windup = monster.flash = 0;
            }

            continue;
        }

        decay(monster.flash);
        decay(monster.cooldown);
        float distance = Distance(player - monster.position);

        if (monster.windup > 0)
        {
            monster.windup -= dt;

            if (monster.windup <= 0)
            {
                if (monster.kind == 1)
                    projectiles.push_back({monster.position, monster.aim * 5.5f, 2.6f, true});
                else if (distance < 2.1f && Dot(Normalize(player - monster.position), monster.aim) > .05f)
                {
                    // The player may have moved behind cover during the windup.
                    bool clear = true;
                    Point delta = player - monster.position;

                    for (int i = 1; i <= 8; ++i)
                        if (!CanStand(monster.position + delta * (i / 8.f)))
                            clear = false;

                    if (clear)
                        DamagePlayer(monster.kind == 2 ? 23.f : 15.f);
                }

                monster.cooldown = monster.kind == 2 ? 1.5f : 1.9f;
            }

            continue;
        }

        if (distance > 11 || Distance(player - camp) < 6)
            continue;

        float range = monster.kind == 1 ? 5.f : 1.5f;
        Point delta = player - monster.position;
        bool clear = true;

        for (int i = 1; i <= 12; ++i)
            if (!CanStand(monster.position + delta * (i / 12.f)))
                clear = false;

        if (distance > range || !clear)
        {
            Point direction = Pursuit(monster.position);

            if (Distance(direction) > .01f)
            {
                float speed = monster.kind == 2 ? 2.f : 2.5f;
                Move(monster.position, Normalize(direction) * std::min(speed * dt, Distance(direction)));
                monster.aim = Normalize(direction);
            }
        }
        else if (monster.cooldown <= 0)
        {
            monster.windup = monster.kind == 2 ? 1.f : .75f;
            monster.aim = Normalize(delta);
        }
    }

    for (auto& projectile : projectiles)
    {
        projectile.remaining -= dt;
        int steps = std::max(1, int(Distance(projectile.velocity) * dt / .1f) + 1);

        for (int step = 0; step < steps && projectile.remaining > 0; ++step)
        {
            projectile.position = projectile.position + projectile.velocity * (dt / steps);

            if (!CanStand(projectile.position))
            {
                projectile.remaining = 0;
                break;
            }

            if (projectile.hostile)
            {
                if (Distance(projectile.position - player) < .5f)
                {
                    DamagePlayer(13);
                    projectile.remaining = 0;
                }
            }
            else
            {
                for (auto& monster : monsters)
                {
                    if (monster.health > 0 && Distance(projectile.position - monster.position) < .65f)
                    {
                        DamageMonster(monster, stats.spell);
                        projectile.remaining = 0;
                        break;
                    }
                }
            }
        }
    }

    projectiles.erase(std::remove_if(projectiles.begin(),
                                     projectiles.end(),
                                     [](const Projectile& p)
                                     {
                                         return p.remaining <= 0;
                                     }),
                      projectiles.end());

    for (auto& drop : drops)
        drop.remaining -= dt;

    drops.erase(std::remove_if(drops.begin(),
                               drops.end(),
                               [](const Drop& d)
                               {
                                   return d.remaining <= 0;
                               }),
                drops.end());
}

void LevelOne::DrawWorld()
{
    float span = renderer.Width() / 72.f + renderer.Height() / 36.f + 7;
    int xmin = std::max(0, int(camera.x - span)), xmax = std::min(MapSize - 1, int(camera.x + span));
    int ymin = std::max(0, int(camera.y - span)), ymax = std::min(MapSize - 1, int(camera.y + span));
    std::vector<Point> water;

    for (int y = ymin; y <= ymax; ++y)
    {
        for (int x = xmin; x <= xmax; ++x)
        {
            Point position{float(x), float(y)};

            if (!Visible(position, 70))
                continue;

            const Tile& tile = tiles[y * MapSize + x];
            auto material = tile.material == 1 ? Renderer::Dirt : Renderer::Grass;

            if (Distance(position - camp) < 5)
                material = Renderer::Stone;

            renderer.MaterialQuad(Project(position + Point(-.5f, -.5f)),
                                  Project(position + Point(.5f, -.5f)),
                                  Project(position + Point(.5f, .5f)),
                                  Project(position + Point(-.5f, .5f)),
                                  material);

            if (tile.material == 2 && !tile.blocked)
                water.push_back(position);
        }
    }

    for (Point position : water)
    {
        renderer.EffectQuad(Project(position + Point(-.5f, -.5f)),
                            Project(position + Point(.5f, -.5f)),
                            Project(position + Point(.5f, .5f)),
                            Project(position + Point(-.5f, .5f)),
                            Renderer::Effect::Water,
                            Color(1, 1, 1),
                            (position + Point(-.5f, -.5f)) * .25f,
                            (position + Point(.5f, .5f)) * .25f);
    }

    for (const auto& monster : monsters)
    {
        if (monster.health <= 0 || monster.windup <= 0 || !Visible(monster.position))
            continue;

        Point center = Project(monster.position);

        if (monster.kind == 1)
            renderer.Line(
                center, Project(monster.position + monster.aim * 6), 5, Color(.95f, .3f, .18f, .5f));
        else
            renderer.Ellipse(center, 66, 33, Color(.86f, .25f, .17f, .32f));
    }

    for (const auto& drop : drops)
    {
        if (!Visible(drop.position))
            continue;

        Point p = Project(drop.position);
        Color color = drop.kind == 0   ? Color(.94f, .73f, .25f)
                      : drop.kind == 1 ? Color(.8f, .29f, .22f)
                                       : Color(.35f, .8f, .48f);
        renderer.Ellipse(p, 12, 6, Color(color.r, color.g, color.b, .28f));
        renderer.Scenery(p, 4 + drop.kind, .65f);
    }
}

void LevelOne::DrawActors()
{
    struct Object
    {
        Point position;
        int type, index;
    };

    std::vector<Object> objects;
    float span = renderer.Width() / 72.f + renderer.Height() / 36.f + 10;
    int xmin = std::max(0, int(camera.x - span)), xmax = std::min(MapSize - 1, int(camera.x + span));
    int ymin = std::max(0, int(camera.y - span)), ymax = std::min(MapSize - 1, int(camera.y + span));

    for (int y = ymin; y <= ymax; ++y)
        for (int x = xmin; x <= xmax; ++x)
            if (tiles[y * MapSize + x].blocked && Visible({float(x), float(y)}))
                objects.push_back({{float(x), float(y)}, 0, tiles[y * MapSize + x].prop});

    for (size_t i = 0; i < monsters.size(); ++i)
        if (monsters[i].health > 0 && Visible(monsters[i].position))
            objects.push_back({monsters[i].position, 1, int(i)});

    objects.push_back({player, 2, 0});

    if (Visible(camp))
    {
        objects.push_back({camp + Point(-3, -3), 3, 2});
        objects.push_back({camp + Point(2, 1), 3, 3});
        objects.push_back({camp + Point(-1, 1), 4, 0});
    }

    std::stable_sort(objects.begin(),
                     objects.end(),
                     [](const Object& a, const Object& b)
                     {
                         return a.position.x + a.position.y < b.position.x + b.position.y;
                     });

    for (const auto& object : objects)
    {
        Point p = Project(object.position);

        if (object.type == 0)
        {
            Point hero = Project(player);
            float alpha = std::abs(hero.x - p.x) < 50 && hero.y < p.y && hero.y > p.y - 140 ? .3f : 1.f;
            renderer.Scenery(p, object.index, .75f, Color(1, 1, 1, alpha));
        }
        else if (object.type == 3)
        {
            renderer.Scenery(p, object.index);

            if (object.index == 3)
                renderer.EffectQuad(p + Point(-24, -132),
                                    p + Point(24, -132),
                                    p + Point(24, -55),
                                    p + Point(-24, -55),
                                    Renderer::Effect::Fire);
        }
        else if (object.type == 4)
            renderer.Person(p, 1, 0, 0);
        else if (object.type == 2)
        {
            renderer.Ellipse(p, 17, 8, Color(.015f, .02f, .02f, .5f));
            int frame = slashTime > 0 ? 7 : moving ? 1 + int(walkPhase) % 6 : 0;
            renderer.Person(p,
                            0,
                            Direction(slashTime > 0 ? slashDirection : facing),
                            frame,
                            invincible > 0 ? Color(1, .7f, .65f) : Color(1, 1, 1));
        }
        else
        {
            const auto& monster = monsters[object.index];
            renderer.Ellipse(p, 16, 7, Color(.015f, .025f, .02f, .45f));

            if (monster.kind == 1)
                renderer.EffectQuad(p + Point(-23, -80),
                                    p + Point(23, -80),
                                    p + Point(23, 0),
                                    p + Point(-23, 0),
                                    Renderer::Effect::Fire,
                                    Color(.32f, 1, .9f));
            else
                renderer.Person(p,
                                monster.kind == 2 ? 6 : 5,
                                Direction(monster.aim),
                                monster.windup > 0                         ? 7
                                : Distance(player - monster.position) < 11 ? 1 + int(clock * 8) % 6
                                                                           : 0,
                                monster.flash > 0 ? Color(1, .65f, .55f) : Color(1, 1, 1));

            renderer.Rect(p.x - 19, p.y - 90, 38, 4, Color(.12f, .09f, .09f));
            renderer.Rect(
                p.x - 19, p.y - 90, 38 * monster.health / monster.maximumHealth, 4, Color(.78f, .33f, .25f));
        }
    }

    for (const auto& projectile : projectiles)
    {
        Point p = Project(projectile.position, 25);
        renderer.Ellipse(
            p, 12, 9, projectile.hostile ? Color(.3f, .9f, .75f, .2f) : Color(.95f, .7f, .3f, .2f));
        renderer.Rect(
            p.x - 4, p.y - 7, 8, 14, projectile.hostile ? Color(.35f, .9f, .75f) : Color(.96f, .81f, .43f));
    }

    if (slashTime > 0)
    {
        float angle = std::atan2(slashDirection.y, slashDirection.x);
        Point center = Project(player, 23);

        for (int i = 0; i < 12; ++i)
        {
            float a = angle - 1.2f + i * .2f, b = a + .2f;
            renderer.Triangle(center,
                              Project(player + Point(std::cos(a), std::sin(a)) * 2.2f, 23),
                              Project(player + Point(std::cos(b), std::sin(b)) * 2.2f, 23),
                              Color(.95f, .9f, .67f, slashTime * 2.8f));
        }
    }
}

void LevelOne::DrawHud()
{
    float w = float(renderer.Width()), h = float(renderer.Height());
    renderer.Rect(0, 0, w, 100, Color(.025f, .045f, .05f, .96f));
    renderer.Text(22, 10, L"제1지역 · 안개 사냥터", Color(.95f, .8f, .48f), true);
    renderer.Rect(22, 43, 235, 12, Color(.19f, .11f, .11f));
    renderer.Rect(22, 43, 235 * health / stats.maximumHealth, 12, Color(.76f, .3f, .22f));
    std::uint64_t floor = stats.level == 1 ? 0 : Threshold(stats.level - 1);
    std::uint64_t ceiling = Threshold(stats.level);
    float progress = stats.level == 50 ? 1.f : float(experience - floor) / float(ceiling - floor);
    renderer.Rect(22, 61, 235, 7, Color(.12f, .18f, .17f));
    renderer.Rect(22, 61, 235 * progress, 7, Color(.43f, .73f, .42f));
    wchar_t text[180];
    swprintf_s(
        text, 180, L"%d레벨  체력 %d/%d  처치 %d", stats.level, int(health), int(stats.maximumHealth), kills);
    renderer.Text(22, 75, text);
    swprintf_s(
        text, 180, L"공격 %d  부적 %d  방어 %d", int(stats.attack), int(stats.spell), int(stats.defense));
    renderer.Text(335, 16, text, Color(.82f, .9f, .8f));
    renderer.Text(335,
                  44,
                  L"회복약 " + std::to_wstring(potions) + L"  엽전 " + std::to_wstring(coins) + L"  약초 " +
                      std::to_wstring(herbs));
    renderer.Text(335,
                  73,
                  L"경험치 " + std::to_wstring(experience) +
                      (stats.level == 50 ? L" / 최고 레벨" : L" / 다음 레벨 " + std::to_wstring(ceiling)));
    renderer.Text(w - 220, 16, L"[C] 능력치  [I] 가방");
    renderer.Text(w - 220, 44, L"[N] 새 사냥터");

    renderer.Rect(w - 183, 116, 167, 180, Color(.025f, .045f, .05f, .9f));
    Point origin(w - 175, 124);
    // Local radar is readable even in a large random field.
    for (int y = -8; y <= 8; ++y)
        for (int x = -8; x <= 8; ++x)
        {
            int tx = int(std::round(player.x)) + x, ty = int(std::round(player.y)) + y;
            renderer.Rect(origin.x + (x + 8) * 8,
                          origin.y + (y + 8) * 8,
                          7,
                          7,
                          IsOpen(tx, ty) ? Color(.29f, .37f, .27f) : Color(.09f, .14f, .13f));
        }

    renderer.Ellipse(origin + Point(67, 67), 4, 4, Color(1, .95f, .77f));

    for (const auto& monster : monsters)
    {
        Point delta = monster.position - player;

        if (monster.health > 0 && std::abs(delta.x) < 8 && std::abs(delta.y) < 8)
            renderer.Ellipse(
                origin + Point(67 + delta.x * 8, 67 + delta.y * 8), 3, 3, Color(.95f, .35f, .25f));
    }

    renderer.Text(origin.x, origin.y + 146, L"주변 지형 · 붉은 점 요괴");
    Point home = camp - player;
    renderer.Text(22,
                  117,
                  Distance(home) < 4
                      ? L"[E] 야영지에서 회복·보급"
                      : L"야영지까지 " + std::to_wstring(int(Distance(home))) + L"걸음 · 중앙으로 귀환");

    if (Distance(home) >= 4)
    {
        for (const auto& drop : drops)
        {
            if (drop.remaining > 0 && Distance(drop.position - player) <= 2)
            {
                const wchar_t* item = drop.kind == 0 ? L"엽전" : drop.kind == 1 ? L"회복약" : L"약초";
                renderer.Text(
                    w * .5f - 80, h - 135, std::wstring(L"[E] ") + item + L" 줍기", Color(1, .86f, .46f));
                break;
            }
        }
    }

    renderer.Rect(0, h - 93, w, 93, Color(.025f, .045f, .05f, .96f));
    renderer.Text(
        22, h - 86, L"WASD 이동  ·  왼쪽 클릭 공격  ·  Q 부적  ·  공백 회피  ·  R 회복약  ·  E 줍기·보급");
    renderer.Text(22, h - 62, L"요괴 처치 → 경험치 → 자동 능력치 상승  |  C·I 능력치·가방  |  Esc 일시정지");
    renderer.Text(22,
                  h - 33,
                  noticeTime > 0 ? notice
                                 : L"이 지역은 자유 사냥터입니다. 쓰러진 요괴는 잠시 후 다시 나타납니다.",
                  Color(.94f, .79f, .49f));

    if (panel)
    {
        renderer.Rect(w * .5f - 310, h * .5f - 190, 620, 380, Color(.035f, .06f, .06f, .99f));
        renderer.Text(w * .5f - 275, h * .5f - 166, L"능력치와 소지품", Color(.94f, .8f, .48f), true);
        renderer.Text(w * .5f - 275,
                      h * .5f - 118,
                      L"현재 레벨 " + std::to_wstring(stats.level) + L" · 누적 경험치 " +
                          std::to_wstring(experience));
        renderer.Text(w * .5f - 275,
                      h * .5f - 84,
                      L"최대 체력 " + std::to_wstring(int(stats.maximumHealth)) + L"  ·  레벨당 +18");
        renderer.Text(w * .5f - 275,
                      h * .5f - 52,
                      L"근접 공격 " + std::to_wstring(int(stats.attack)) + L"  ·  레벨당 +4");
        renderer.Text(w * .5f - 275,
                      h * .5f - 20,
                      L"부적 공격 " + std::to_wstring(int(stats.spell)) + L"  ·  레벨당 +6");
        renderer.Text(w * .5f - 275,
                      h * .5f + 12,
                      L"방어력 " + std::to_wstring(int(stats.defense)) + L"  ·  레벨당 +2");
        renderer.Text(w * .5f - 275,
                      h * .5f + 60,
                      L"회복약 " + std::to_wstring(potions) + L" / 엽전 " + std::to_wstring(coins) +
                          L" / 약초 " + std::to_wstring(herbs));
        renderer.Text(
            w * .5f - 275, h * .5f + 97, L"능력치는 경험치에 따라 자동 적용됩니다. 수동 분배는 없습니다.");
        renderer.Text(w * .5f - 275, h * .5f + 145, L"[C] 또는 [I], [Esc] 닫기");
    }

    if (paused || dead || regeneratePrompt)
    {
        renderer.Rect(0, 0, w, h, Color(.015f, .025f, .03f, .8f));
        renderer.Rect(w * .5f - 340, h * .5f - 100, 680, 200, Color(.035f, .06f, .06f, .99f));
        renderer.Text(w * .5f - 302,
                      h * .5f - 72,
                      dead               ? L"사냥터에서 쓰러졌습니다"
                      : regeneratePrompt ? L"새 사냥터를 생성할까요?"
                                         : L"일시정지",
                      Color(.96f, .79f, .48f),
                      true);
        renderer.Text(w * .5f - 302,
                      h * .5f - 23,
                      regeneratePrompt
                          ? L"경험치와 보유품은 유지되며, 바닥 전리품과 기존 몬스터는 사라집니다."
                          : L"경험치·능력치·보유 아이템은 이번 플레이 동안 유지됩니다.");
        renderer.Text(w * .5f - 302,
                      h * .5f + 34,
                      dead               ? L"[Enter] 야영지에서 회복"
                      : regeneratePrompt ? L"[Enter] 생성  /  [Esc] 취소"
                                         : L"[Esc] 계속하기");
    }
}

void LevelOne::Draw()
{
    renderer.Begin(Color(.07f, .11f, .115f), clock);
    DrawWorld();
    DrawActors();
    DrawHud();
    renderer.Flush();
}
