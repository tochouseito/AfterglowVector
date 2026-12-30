#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cmath>
#include <cstdio>

#include "../Assets/Source/Native/Combat.h"
#include "../Assets/Source/Native/Course.h"
#include "../Assets/Source/Native/Flight.h"

namespace
{
struct Scenario
{
    av::Combat combat;
    av::Course terrain;
    av::Flight flight;
    av::Game game;
    av::Input input;
    bool wall = false;
    bool useTerrain = true;
    float frame = 1.0f / 60.0f;
    double distance{};

    /// @brief 固定入力で経路を再生する
    explicit Scenario(int a_stage, float a_speed = 100.0f)
    {
        game.stage = a_stage;
        game.length = av::k_length[a_stage];
        game.speed = a_speed;
        combat.reset(game);
    }

    /// @brief 飛行カメラの投影と経路の遮蔽を使い、一定速度での捕捉をテストする
    void step()
    {
        const float dt = frame * (game.special ? 0.3f : 1.0f);
        distance += static_cast<double>(dt) * game.speed;
        game.s = static_cast<float>(distance);
        game.invincible = std::max(0.0f, game.invincible - dt);
        game.world += dt;
        game.elapsed += frame;
        if (useTerrain)
            terrain.constrain(game, dt);
        flight.camera(game, terrain, dt);
        combat.update(
            game, input, dt, frame, [this](av::V p) { return flight.view.project(av::absolute(game.stage, p)); },
            [this](av::V from, av::V to) { return wall || (useTerrain && terrain.blocked(game.stage, from, to)); });
        assert(game.enemies.size() <= 24 && game.shots.size() <= 96 && game.flashes.size() <= 16);
        assert(game.ammo >= 0 && game.ammo <= 12);
        assert(game.kills <= game.spawned);
    }

    /// @brief 指定距離に達するまで進める
    void advance(float a_distance)
    {
        while (distance < a_distance)
            step();
    }

    /// @brief ロック表示の数を数える
    int count(bool a_tracking = false) const
    {
        int n = 0;
        for (const auto &enemy : game.enemies)
        {
            if (a_tracking ? enemy.tracking : enemy.locked)
                ++n;
        }
        return n;
    }
};

/// @brief 全面の任務成否と終点の掃除、最終兵器の部位撃破を確認する
void stage_checks(int a_stage, float a_speed)
{
    Scenario s(a_stage, a_speed);
    s.input.gun = true;
    int ventKills = 0;
    float lastRoll = -100.0f;
    int frameCount = 0;
    while (s.distance < s.game.length)
    {
        // 追尾弾が到達する0.3秒前から回避する。飛行入力自体は親モジュールで検査
        if (s.game.world - lastRoll > 1.40f)
        {
            for (const auto &shot : s.game.shots)
            {
                if (shot.hostile && shot.missile && shot.p.s > s.game.s &&
                    shot.p.s - s.game.s < (s.game.speed + 220) * 0.3f)
                {
                    lastRoll = s.game.world;
                    break;
                }
            }
        }
        s.game.roll = s.game.world - lastRoll < 0.60f ? (s.game.world - lastRoll) * 600.0f : 0.0f;
        if (a_stage == 6)
        {
            const auto gap = av::Course::bypass(a_stage, s.game.s);
            s.game.x = av::approach(s.game.x, gap.x, 18 * s.frame);
            s.game.y = av::approach(s.game.y, gap.y, 14 * s.frame);
        }
        s.input.missile = (++frameCount % 24) == 0;
        s.step();
        if (a_stage == 7 && s.game.s > 10000 && s.game.s < 15000)
        {
            int vents = 0;
            for (auto &e : s.game.enemies)
            {
                if (e.kind == av::Kind::Vent)
                    ++vents;
            }
            if (vents > 0)
            {
                const auto core = std::find_if(s.game.enemies.begin(), s.game.enemies.end(),
                                               [](auto &e) { return e.kind == av::Kind::Core; });
                assert(core != s.game.enemies.end() && core->hp == 800 && !core->locked);
            }
            if (vents == 0)
                ++ventKills;
        }
    }
    const auto &g = s.game;
    std::printf("stage=%d speed=%.0f mission=%d kills=%d/%d points=%d hp=%d boss=%d\n", a_stage, a_speed, g.mission,
                g.kills, g.spawned, g.points, g.hp, g.bossKilled);
    assert(g.enemies.empty() && g.shots.empty());
    assert(g.mission == 2 && g.points >= 5000);
    assert(g.hp > 0);
    assert(g.kills <= g.spawned && g.kills * 10 >= g.spawned * 8);
    if (a_stage == 7)
    {
        assert(g.bossKilled && ventKills);
    }
}

/// @brief 右岸の発生位置を変えずに残弾不足、枠の保持、回復、報酬の重複防止を確認する
void canyon_volley(float a_speed)
{
    Scenario run(2, a_speed);
    auto &g = run.game;
    run.input.missile = true;
    run.advance(1520);
    run.input.missile = false;
    assert(g.mission == 0 && g.enemies.empty());
    const int before = g.points;
    run.advance(1920);
    assert(g.enemies.size() == 3 && g.mission == 1);
    assert(g.deadline >= 5.98f);
    for (int i = 0; i < 25; ++i)
        run.step();
    assert(run.count() == 3 && run.count(true) == 0);
    g.ammo = 2;
    run.input.missile = true;
    run.step();
    run.input.missile = false;
    assert(run.count(true) == 2 && g.ammo == 0);
    for (int i = 0; i < 48; ++i)
        run.step();
    assert(g.ammo == 1 && run.count() == 1 && run.count(true) == 0 && g.progress == 2);
    run.input.missile = true;
    for (int i = 0; i < 50; ++i)
        run.step();
    assert(g.mission == 2 && g.progress == 3 && g.points == before + 5330);
    run.combat.respawn(g);
    assert(g.ammo == 12 && g.combo == 0);
    run.step();
    assert(g.points == before + 5330 && g.enemies.empty());
}

/// @brief 右岸の交戦時刻と締切ちょうどの撃墜、締切直後の通常撃破を区別する
void canyon_time_limit(bool a_late)
{
    Scenario run(2);
    run.frame = .01f;
    run.advance(2039.5f);
    auto &g = run.game;
    assert(g.enemies.size() == 3);
    assert(g.enemies[0].warning && g.shots.empty());
    assert(g.enemies[0].p.x == 0 && g.enemies[1].p.x == -12 && g.enemies[2].p.x == 12);
    assert(av::Course::center(2, g.enemies[0].p.s).y + g.enemies[0].p.y == 15);
    run.advance(2119.5f);
    assert(g.shots.size() == 1 && g.shots.front().hostile);
    run.advance(2518.5f);
    assert(g.mission == 1 && std::abs(g.deadline - .01f) < .0001f);
    for (auto &enemy : g.enemies)
    {
        // 1/100秒で敵は0.8 m、自弾は10 m進み、4 mの当たり半径で接触する
        enemy.hp = 10;
        av::Shot gun{};
        gun.p = enemy.p;
        gun.p.s -= a_late ? 16.f : 13.2f;
        gun.velocity.s = 1000;
        g.shots.push_back(gun);
    }
    if (a_late)
        run.frame = .02f;
    run.step();
    assert(g.mission == (a_late ? 3 : 2));
    assert(g.points == (a_late ? 330 : 5330));
}

/// @brief 閃航の12枠を全て使って解除し、未発射分だけを取り消す
void lock_budget(bool a_launch)
{
    Scenario run(1);
    auto &g = run.game;
    g.special = true;
    for (int i = 1; i <= 13; ++i)
    {
        av::Enemy e{};
        e.id = i;
        e.hp = e.maxHp = 100;
        e.p = e.formation = {float(i), 0, 320};
        e.nextAttack = 2;
        g.enemies.push_back(e);
    }
    for (int i = 0; i < 9; ++i)
        run.step();
    assert(run.count() == 12 && !g.enemies.back().locked);
    run.input.missile = a_launch;
    run.step();
    g.special = false;
    run.input.missile = false;
    run.step();
    assert(run.count() == (a_launch ? 12 : 6));
    assert(run.count(true) == (a_launch ? 12 : 0));
    assert(g.ammo == 12);
    for (const auto &e : g.enemies)
        assert(e.locked == (e.id <= (a_launch ? 12 : 6)));
}

/// @brief 高速時にも遮蔽と閃航が異なる時計で進行し、失中で枠が消える
void visibility_and_clocks()
{
    Scenario s(1);
    s.wall = true;
    s.advance(1050);
    assert(s.count() == 0);
    s.wall = false;
    s.game.special = true;
    s.game.ammo = 2;
    s.game.reload = 0.25f;
    const float world = s.game.world;
    for (int i = 0; i < 9; ++i)
        s.step();
    assert(s.count() == 3 && s.game.world - world < 0.05f);
    s.input.missile = true;
    s.step();
    assert(s.count(true) == 3 && s.game.ammo == 2 && s.game.reload == 0.25f);
    s.wall = true;
    s.step();
    assert(s.count() == 0 && s.game.shots.empty());
    s.wall = false;
    s.game.special = false;
    s.input.missile = false;
    for (int i = 0; i < 31; ++i)
        s.step();
    assert(s.game.ammo == 3 && s.count() == 3);
}

/// @brief 地形・敵弾の同フレーム被弾は一度だけ計上し、無敵でも接触任務は失敗する
void damage_and_failure()
{
    Scenario s(6);
    s.useTerrain = false;
    auto &g = s.game;
    g.hp = 100;
    for (int i = 0; i < 2; ++i)
    {
        av::Shot shot{};
        shot.hostile = true;
        shot.missile = i == 1;
        shot.p.s = 3;
        shot.velocity.s = -180;
        g.shots.push_back(shot);
    }
    g.terrainDamage = 40;
    s.step();
    assert(g.hp == 60 && g.hit);
    s.step();
    assert(g.hp == 60);
    g.terrainDamage = 0;
    g.invincible = 200;
    s.advance(5650);
    g.terrainHit = true;
    s.step();
    assert(g.mission == 3);
    s.advance(7300);
    assert(g.mission == 3);

    Scenario lost(2);
    lost.advance(2600);
    assert(lost.game.mission == 3 && lost.game.points == 0);

    Scenario escort(4);
    escort.advance(7100);
    assert(escort.game.mission == 3);
}

/// @brief 機関砲の連射、斉射なしでの撃破、ロールの弾回避を検査する
void gun_and_roll()
{
    Scenario s(1);
    s.advance(1000);
    s.input.gun = true;
    while (s.distance < 1200 && !s.game.enemies.empty())
    {
        const auto aim = s.game.enemies.front().screen;
        s.game.aimX = aim.x;
        s.game.aimY = aim.y;
        s.step();
    }
    assert(s.game.kills >= 1 && s.game.ammo == 12);
    Scenario roll(2);
    roll.game.roll = 90;
    av::Shot missile{};
    missile.hostile = missile.missile = true;
    missile.p.s = 5;
    missile.velocity.s = -220;
    roll.game.shots.push_back(missile);
    roll.step();
    assert(roll.game.hp == 100);
}
} // namespace

/// @brief CueEngineに依存しない戦闘ロジックの決定的なテスト
int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    for (float speed : {65.0f, 100.0f, 145.0f})
    {
        for (int stage = 1; stage <= 7; ++stage)
            stage_checks(stage, speed);
        canyon_volley(speed);
    }
    canyon_time_limit(false);
    canyon_time_limit(true);
    lock_budget(false);
    lock_budget(true);
    visibility_and_clocks();
    damage_and_failure();
    gun_and_roll();
    return 0;
}
