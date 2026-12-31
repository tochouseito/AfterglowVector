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
        combat.update(game, input, dt, frame, flight, [this](av::V from, av::V to)
                      { return wall || (useTerrain && terrain.blocked(game.stage, from, to)); });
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
    bool weapons = false, vents = false, core = false, escape = false;
    float destruction = 0;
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
        {
            const auto gap = av::Course::bypass(a_stage, s.game.s);
            s.game.x = av::approach(s.game.x, gap.x, 18 * s.frame);
            s.game.y = av::approach(s.game.y, gap.y, 14 * s.frame);
        }
        if (a_stage == 2 && s.game.s >= 3900 && s.game.s < 5400)
        {
            // 開けた直線の3機だけは中央照準のまま殲滅できることを確認する
            s.game.aimX = s.game.aimY = 0.5f;
        }
        else if (a_stage >= 8 || a_stage == 2)
        {
            // 障害物を避けながら、通常入力の可動範囲内で未捕捉の敵から照準を合わせる
            const av::Enemy *target = nullptr;
            for (const auto &e : s.game.enemies)
            {
                if (e.kind == av::Kind::Ally || e.shielded || !e.visible || e.p.s < s.game.s + 30)
                    continue;
                if (!target || (target->locked && !e.locked) || (target->locked == e.locked && target->p.s > e.p.s))
                    target = &e;
            }
            const float x = target ? std::clamp(target->screen.x, .32f, .68f) : .5f;
            const auto bounds = av::Flight::k_vertical;
            const float y = target ? std::clamp(target->screen.y, bounds.min, bounds.max) : .5f;
            s.game.aimX = av::approach(s.game.aimX, av::Flight::control_axis(x, av::Flight::k_rangeX), s.frame);
            const float range = av::Flight::vertical_range(.5f - y);
            s.game.aimY = av::approach(s.game.aimY, av::Flight::control_axis(y, range), s.frame);
        }
        s.input.missile = (++frameCount % 24) == 0;
        s.step();
        if ((a_stage == 8 || a_stage == 14) && s.game.s >= s.game.length - 1500)
            assert(s.game.mission == 2);
        if (a_stage == 7 && s.game.s >= 10000 && s.game.s < s.game.length)
        {
            for (const auto &e : s.game.enemies)
            {
                if (e.kind == av::Kind::Gun)
                    weapons = true;
                if (e.kind == av::Kind::Vent)
                {
                    if (e.shielded)
                        assert(!e.locked && e.hp == 200 && !vents);
                    else
                    {
                        assert(weapons && !core);
                        vents = true;
                    }
                }
                if (e.kind == av::Kind::Core)
                {
                    if (e.shielded)
                        assert(!e.locked && e.hp == 800 && !core);
                    else
                    {
                        assert(vents);
                        core = true;
                    }
                }
            }
            if (s.game.bossKilled)
            {
                assert(core);
                if (destruction == 0)
                    destruction = s.game.world;
                if (s.game.world > destruction + 2 && !s.game.flashes.empty())
                    escape = true;
            }
        }
    }
    const auto &g = s.game;
    std::printf("stage=%d speed=%.0f mission=%d kills=%d/%d points=%d hp=%d boss=%d\n", a_stage, a_speed, g.mission,
                g.kills, g.spawned, g.points, g.hp, g.bossKilled);
    assert(g.enemies.empty() && g.shots.empty());
    assert(g.mission == 2 && g.points >= 5000);
    assert(g.hp > 0);
    assert(g.kills <= g.spawned && g.kills * 10 >= g.spawned * 8);
    assert(g.bossKilled == (a_stage == 7 || a_stage == 8 || a_stage == 12 || a_stage == 13));
    assert(g.supplyCut == (a_stage == 9));
    assert(g.acesCleared == (a_stage == 14));
    assert(g.radarIntel == (a_stage == 15));
    if (a_stage == 7)
        assert(weapons && vents && core && escape);
}

/// @brief 無攻撃で飛行すると全新規任務が失敗し、進入条件と支援効果は得られない
void missed_objectives()
{
    for (int stage = 8; stage < static_cast<int>(std::size(av::k_length)); ++stage)
    {
        Scenario s(stage, 145);
        s.advance(s.game.length);
        const auto &g = s.game;
        assert(g.mission == 3 && !g.bossKilled && g.kills == 0 && g.points == 0);
        assert(!g.supplyCut && !g.radarIntel && !g.acesCleared);
    }
}

/// @brief 同じ飛行位置で補給遮断による発射数の差と、通信傍受による予告時刻の差を確認する
void special_support()
{
    Scenario standard(10), cut(10);
    cut.game.supplyCut = true;
    standard.advance(450);
    cut.advance(450);
    const auto missiles = [](const Scenario &s)
    {
        return std::count_if(s.game.shots.begin(), s.game.shots.end(),
                             [](const av::Shot &shot) { return shot.hostile && shot.missile; });
    };
    assert(missiles(standard) == 2 && missiles(cut) == 1);
    Scenario tower(7), intel(7);
    intel.game.radarIntel = true;
    for (auto *s : {&tower, &intel})
    {
        s->game.s = 10000;
        s->distance = s->game.s;
        s->combat.seek(s->game);
        s->advance(10050);
    }
    assert(tower.game.warning == 0 && intel.game.warning > 0);
    tower.advance(10100);
    assert(tower.game.warning > 0);
}

/// @brief 機首軸と発射直後の弾道を目標面まで延ばし、同じ画素を指すことを検査する
void check_sight(const Scenario &a_run)
{
    const auto &g = a_run.game;
    const auto &camera = a_run.flight.view;
    const auto body = av::Flight::aircraft(g);
    const auto verify = [&](av::V origin, av::V axis)
    {
        assert(axis.s > 0 && origin.s < g.sight.point.s);
        const auto point = av::offset(origin, axis, (g.sight.point.s - origin.s) / axis.s);
        const auto screen = camera.project(av::absolute(g.stage, point));
        assert(std::hypot(point.x - g.sight.point.x, point.y - g.sight.point.y) < .001f);
        const float x = av::Flight::screen_axis(g.aimX, av::Flight::k_rangeX);
        const float y = av::Flight::screen_axis(g.aimY, av::Flight::vertical_range(.5f - g.aimY));
        assert(std::abs(screen.x - x) * 1920 < .01f && std::abs(screen.y - y) * 1080 < .01f);
        assert(std::abs(screen.x - g.sight.screen.x) * 1920 < .01f);
        assert(std::abs(screen.y - g.sight.screen.y) * 1080 < .01f);
    };
    verify({g.x, g.y, g.s}, body.forward);
    for (const auto &shot : g.shots)
        if (!shot.hostile && shot.age <= a_run.frame)
            verify(shot.prev, shot.velocity);
}

/// @brief 機体と視点の傾きが異なる切り返し中も、機首と発射直後の弾を照準に合わせる
void turn_sight()
{
    Scenario run(4);
    auto &g = run.game;
    g.page = av::Page::Fly;
    g.settings.bank = true;
    run.input.gun = true;
    bool hasOppositeBank = false;
    for (int tick = 0; tick < 90; ++tick)
    {
        run.input.x = tick < 18 ? -1.f : tick < 48 ? 1.f : 0.f;
        run.flight.move(g, run.input, run.terrain, run.frame, run.frame);
        run.combat.update(g, run.input, run.frame, run.frame, run.flight, [](av::V, av::V) { return false; });
        check_sight(run);
        hasOppositeBank |= g.bank < 0 && run.flight.view.roll > 0;
    }
    assert(hasOppositeBank && !g.shots.empty());
}

/// @brief 上下左右と四隅で押し続けても機首と射線は進行方向に揃い、バンクだけが残ることを検査する
void limit_sight()
{
    for (int hz : {30, 60, 120})
        for (int craft = 0; craft < 3; ++craft)
            for (float x : {-1.f, 0.f, 1.f})
                for (float y : {-1.f, 0.f, 1.f})
                {
                    if (x == 0 && y == 0)
                        continue;
                    Scenario run(4);
                    auto &g = run.game;
                    g.page = av::Page::Fly;
                    g.craft = craft;
                    run.frame = 1.f / hz;
                    auto &input = run.input;
                    input.x = x;
                    input.y = y;
                    input.throttle = static_cast<float>(craft - 1);
                    const auto move = [&]()
                    {
                        run.flight.move(g, input, run.terrain, run.frame, run.frame);
                    };
                    for (int i = 0; i < hz * 3; ++i)
                        move();
                    const auto body = av::Flight::aircraft(g);
                    assert(std::abs(body.yaw) < .001f && std::abs(body.pitch) < .001f);
                    if (x == 0)
                        assert(std::abs(g.bank) < .01f);
                    else if (g.settings.bank)
                    {
                        const float expected = y == 0 ? 24.f : 24.f / std::sqrt(2.f);
                        assert(std::abs(-run.flight.cameraBank * x - expected) < .1f);
                        const float relative = (run.flight.cameraBank - g.bank) * x;
                        assert(relative > 4.f && relative < 8.f);
                    }
                    else
                        assert(-g.bank * x >= 10 && -g.bank * x <= 18);
                    const float aimY = y > 0 ? .16f : (y < 0 ? .72f : .5f);
                    assert(g.aimX == .5f + x * av::Flight::k_rangeX && g.aimY == aimY);
                    const auto limits = av::Course::flight_limits(g.stage);
                    assert(std::abs(g.x - x * limits.x) < .001f && std::abs(g.y - y * limits.y) < .001f);
                    if (x == 0 && craft == 1)
                        assert(std::abs(run.flight.view.pitch) < (y > 0 ? 16.f : 11.f) * av::k_rad);
                    input.gun = true;
                    run.combat.update(g, input, run.frame, run.frame, run.flight, [](av::V, av::V) { return false; });
                    assert(!g.shots.empty());
                    check_sight(run);
                    const auto near = run.flight.sight_at(g, 45);
                    assert(std::abs(near.screen.x - g.sight.screen.x) < .00001f);
                    assert(std::abs(near.screen.y - g.sight.screen.y) < .00001f);
                    const float heldX = g.aimX, heldY = g.aimY;
                    input = {};
                    for (int i = 0; i < hz / 2; ++i)
                        move();
                    assert(g.aimX == heldX && g.aimY == heldY);
                    input.x = -x;
                    input.y = -y;
                    move();
                    const auto reverse = av::Flight::aircraft(g);
                    assert((x == 0 || reverse.yaw * x < 0) && (y == 0 || reverse.pitch * y < 0));
                }
}

/// @brief 画面端、被弾時、バンクとロールの組み合わせでも照準を保持する
void shared_sight()
{
    for (float x : {.32f, .5f, .68f})
        for (float y : {.16f, .28f, .5f, .72f})
            for (float fov : {54.f, 58.f, 68.f})
                for (float bank : {-48.f, 0.f, 48.f})
                    for (float roll : {0.f, 135.f, 270.f})
                    {
                        Scenario run(4);
                        auto &g = run.game;
                        g.page = av::Page::Fly;
                        g.damageTime = .29f;
                        g.aimX = x;
                        g.aimY = y;
                        g.fov = fov;
                        g.x = 9;
                        g.y = -5;
                        g.bank = bank;
                        g.roll = roll;
                        run.input.gun = true;
                        run.step();
                        assert(g.shots.size() == 1 && !g.shots.front().missile);
                        assert(g.sight.point.s == g.s + 600);
                        check_sight(run);
                    }

    // 複数の標的が重なる場合は画面座標を変えずに奥行きだけを切り替える
    Scenario run(4, 0);
    auto &g = run.game;
    g.aimX = .58f;
    g.aimY = .45f;
    run.flight.camera(g, run.terrain, 0);
    for (float range : {300.f, 90.f})
    {
        av::Enemy e{};
        e.id = ++g.spawned;
        e.kind = av::Kind::Site;
        e.hp = e.maxHp = 100;
        e.nextAttack = 30;
        e.p = run.flight.sight_at(g, range).point;
        e.p.x += 1.f;
        g.enemies.push_back(e);
    }
    run.input.gun = true;
    run.step();
    assert(g.sight.point.s == 90 && g.shots.size() == 1);
    check_sight(run);
    g.enemies.back().shielded = true;
    run.step();
    assert(g.sight.point.s == 300);
    run.wall = true;
    run.step();
    assert(g.sight.point.s == 600);
}

/// @brief 開けた直線での残弾不足、枠の保持、回復、報酬の重複防止を確認する
void canyon_volley(float a_speed)
{
    Scenario run(2, a_speed);
    auto &g = run.game;
    run.distance = g.s = 3900;
    run.combat.seek(g);
    run.advance(4195);
    assert(g.mission == 0 && g.enemies.empty());
    const int before = g.points;
    run.advance(4200);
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
    assert(g.shots.size() == 2 && g.shots[0].target != g.shots[1].target);
    check_sight(run);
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

/// @brief 編隊の交戦時刻と締切ちょうどの撃墜、締切直後の通常撃破を区別する
void canyon_time_limit(bool a_late)
{
    Scenario run(2);
    run.frame = .01f;
    run.distance = run.game.s = 3900;
    run.combat.seek(run.game);
    run.advance(4319.5f);
    auto &g = run.game;
    assert(g.enemies.size() == 3);
    assert(g.enemies[0].warning && g.shots.empty());
    assert(g.enemies[0].p.x == 0 && g.enemies[1].p.x == -12 && g.enemies[2].p.x == 12);
    assert(g.enemies[0].p.y == 0 && g.enemies[0].visible);
    run.advance(4399.5f);
    assert(g.shots.size() == 1 && g.shots.front().hostile);
    run.advance(4798.5f);
    assert(g.mission == 1 && std::abs(g.deadline - .01f) < .0001f);
    for (auto &enemy : g.enemies)
    {
        // 1/100秒の相対変位を9mぴったりにし、5km先でも浮動小数点の丸めで締切を越えさせない
        enemy.hp = 10;
        av::Shot gun{};
        gun.p = enemy.p;
        gun.p.s -= a_late ? 16.f : 13.f;
        gun.velocity.s = 980;
        g.shots.push_back(gun);
    }
    if (a_late)
        run.frame = .02f;
    run.step();
    assert(g.mission == (a_late ? 3 : 2));
    assert(g.points == (a_late ? 330 : 5330));
}

/// @brief 全機種で加速して防御を解除し、撃破・逃走後も任務の結果と得点を保持する
void canyon_pursuit(float a_top)
{
    Scenario run(2);
    auto &g = run.game;
    run.distance = g.s = 8370;
    run.combat.seek(g);
    g.mission = 2;
    g.progress = g.goal = 3;
    run.advance(8400);
    assert(g.pursuit == 1 && g.pursuitTime > 12.7f && g.enemies.size() == 1);
    assert(g.enemies.front().kind == av::Kind::Ace && g.enemies.front().shielded);
    run.input.gun = true;
    run.advance(8475);
    assert(run.count() == 0 && g.ammo == 12 && g.kills == 0);
    bool exposed = false;
    int frameCount = 0;
    while (g.s < 10200 && g.pursuit == 1)
    {
        // 1秒で最高速に達する通常の加速を再現
        g.speed = av::approach(g.speed, a_top, (a_top - 100) * run.frame);
        run.input.missile = (++frameCount % 24) == 0;
        run.step();
        if (!g.enemies.empty() && !g.enemies.front().shielded)
            exposed = true;
    }
    if (a_top > 100)
    {
        assert(exposed && g.pursuit == 2 && g.kills == 1 && g.points == 3250);
    }
    else
    {
        assert(!exposed && g.pursuit == 3 && g.kills == 0 && g.points == 0);
    }
    const int score = g.points;
    run.advance(10300);
    assert(g.points == score && g.enemies.empty() && g.pursuitTime == 0);
    assert(g.mission == 2 && g.progress == 3 && g.goal == 3);
    run.combat.reset(g);
    assert(g.pursuit == 0 && g.pursuitTime == 0);
    run.combat.seek(g);
    run.step();
    assert(g.pursuit == 0 && g.enemies.empty());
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
    lost.advance(4900);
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
        s.game.aimX = av::Flight::control_axis(aim.x, av::Flight::k_rangeX);
        s.game.aimY = av::Flight::control_axis(aim.y, av::Flight::vertical_range(.5f - aim.y));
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
        for (int stage = 1; stage < static_cast<int>(std::size(av::k_length)); ++stage)
            stage_checks(stage, speed);
        canyon_volley(speed);
    }
    for (const float speed : av::k_top)
        canyon_pursuit(speed);
    canyon_pursuit(100);
    canyon_time_limit(false);
    canyon_time_limit(true);
    lock_budget(false);
    lock_budget(true);
    visibility_and_clocks();
    damage_and_failure();
    shared_sight();
    turn_sight();
    limit_sight();
    gun_and_roll();
    missed_objectives();
    special_support();
    return 0;
}
