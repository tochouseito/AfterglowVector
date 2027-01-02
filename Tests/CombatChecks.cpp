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
        // 姿勢を直接与えるシナリオでも、操縦時間を進めずに構図と照準を更新する
        flight.chase_camera(game, 0.f);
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
        s.flight.direction = 1;
        s.flight.spin = std::max(0.f, .6f - (s.game.world - lastRoll));
        const auto gap = av::Course::bypass(a_stage, s.game.s);
        av::Flight::steer(s.input, s.game, gap, s.frame);
        av::Flight::move_parallel(s.game, s.input.x, s.input.y, s.frame);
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

/// @brief 照準軸と発射直後の弾道を目標面まで延ばし、同じ画素を指すことを検査する
void check_sight(const Scenario &a_run)
{
    const auto &g = a_run.game;
    const auto &camera = a_run.flight.view;
    const auto verify = [&](av::V origin, av::V axis)
    {
        assert(axis.s > 0 && origin.s < g.sight.point.s);
        const auto point = av::offset(origin, axis, (g.sight.point.s - origin.s) / axis.s);
        const auto screen = camera.project(av::absolute(g.stage, point));
        assert(std::hypot(point.x - g.sight.point.x, point.y - g.sight.point.y) < .001f);
        assert(screen.x >= .2999f && screen.x <= .7001f && screen.y >= .2099f && screen.y <= .6701f);
        if (g.yaw == 0 && camera.yaw == 0 && camera.roll == 0 && camera.eye.x == g.x)
            assert(screen.x == .5f && screen.y >= .345f && screen.y <= .602f);
        assert(std::abs(screen.x - g.sight.screen.x) * 1920 < .01f);
        assert(std::abs(screen.y - g.sight.screen.y) * 1080 < .01f);
    };
    verify({g.x, g.y, g.s}, av::Flight::aircraft(g).forward);
    for (const auto &shot : g.shots)
        if (!shot.hostile && shot.age <= a_run.frame)
            verify(shot.prev, shot.velocity);
}

/// @brief 機首方向とレール方向に標的を置き、上下左右どの向きでも照準側だけを捕捉する
void nose_lock()
{
    struct Attitude
    {
        float yaw, pitch;
    };
    constexpr Attitude k_angles[]{{-12.f, 0.f}, {12.f, 0.f}, {0.f, -12.f}, {0.f, 12.f}};
    for (const auto [yaw, pitch] : k_angles)
    {
        Scenario run(4, 0.f);
        run.useTerrain = false;
        auto &g = run.game;
        g.page = av::Page::Fly;
        g.yaw = yaw;
        g.pitch = pitch;
        const av::V aim = av::offset({}, av::Flight::aircraft(g).forward, 600.f);
        for (const av::V point : {aim, av::V{0.f, 0.f, 600.f}})
        {
            av::Enemy target{};
            target.kind = av::Kind::Site;
            target.p = target.formation = point;
            target.id = ++g.spawned;
            target.hp = target.maxHp = 100;
            target.nextAttack = 30.f;
            g.enemies.push_back(target);
        }
        for (int i = 0; i < 20; ++i)
            run.step();
        assert(g.enemies.size() == 2 && g.enemies.front().locked && !g.enemies.back().locked);
        const auto &rail = g.enemies.back();
        assert(rail.visible && rail.screen.x >= 0 && rail.screen.x <= 1 && rail.screen.y >= 0 && rail.screen.y <= 1);
        const auto &target = g.enemies.front();
        assert(target.screen.x == g.sight.screen.x && target.screen.y == g.sight.screen.y);
        if (yaw != 0.f)
        {
            const float separation = (target.screen.x - rail.screen.x) * av::k_aspect;
            assert(separation * yaw > 0 && std::abs(separation) > .08f);
        }
        run.input.missile = run.input.gun = true;
        run.step();
        assert(g.shots.size() == 2 && run.count(true) == 1);
        assert(g.enemies.front().tracking && !g.enemies.back().tracking);
        check_sight(run);
    }
}

/// @brief 上下左右に切り返しても機関砲は機首方向の照準点に向かう
void turn_sight()
{
    Scenario run(4);
    auto &g = run.game;
    g.page = av::Page::Fly;
    run.input.gun = true;
    bool movedLeft = false, movedRight = false;
    for (int tick = 0; tick < 112; ++tick)
    {
        run.input.x = tick < 18 ? -1.f : tick < 48 ? 1.f : 0.f;
        run.input.y = tick >= 48 ? (tick < 90 ? 1.f : -1.f) : 0.f;
        run.flight.move(g, run.input, run.terrain, run.frame);
        run.combat.update(g, run.input, run.frame, run.frame, run.flight, [](av::V, av::V) { return false; });
        check_sight(run);
        movedLeft |= g.x < 0;
        movedRight |= g.x > 0;
        if (tick == 17)
            assert(g.bank > 18.f && g.yaw < 0 && run.flight.view.roll > 0 && g.sight.screen.x < .5f);
        if (tick == 47)
            assert(g.bank < -18.f && g.yaw > 0 && run.flight.view.roll < 0 && g.sight.screen.x > .5f);
        if (tick == 77)
            assert(g.pitch == 25.f && run.flight.view.pitch > 10.f * av::k_rad);
        // 最高角でも照準と弾道は機首に従い、カメラが機首と同じだけ傾く必要はない
        if (tick == 89)
            assert(g.pitch == 25.f && run.flight.view.pitch < g.pitch * av::k_rad && g.sight.screen.y < .4f);
        if (tick == 111)
            assert(g.pitch < -3.f && run.flight.view.pitch < 0);
    }
    assert(movedLeft && movedRight && !g.shots.empty());
}

/// @brief 上下端と四隅で入力を保持しても機首と照準と射線が一致することを確認する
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
                        run.flight.move(g, input, run.terrain, run.frame);
                    };
                    for (int i = 0; i < hz * 3; ++i)
                    {
                        move();
                        check_sight(run);
                    }
                    const auto body = av::Flight::aircraft(g);
                    const float expected = y * 12.f * av::k_rad;
                    assert(body.yaw == g.yaw * av::k_rad && std::abs(body.pitch - expected) < .001f);
                    assert(g.roll == 0);
                    if (x == 0)
                        assert(body.yaw == 0 && g.bank == 0 && run.flight.view.roll == 0);
                    else
                        assert(body.yaw * x > 0 && g.bank * x < 0 && run.flight.view.roll * x < 0);
                    const auto limits = av::Course::flight_limits(g.stage);
                    const float height = y > 0 ? av::Course::k_ceiling : y * limits.y;
                    assert(std::abs(g.x - x * limits.x) < .001f && std::abs(g.y - height) < .001f);
                    if (x == 0 && craft == 1)
                    {
                        const float eye = run.flight.view.eye.y - av::k_railHeight;
                        // 噴射口を基準に寄せた視点が上下端のどちらでも保持される
                        const float expectedEye = y > 0 ? height - 5.303f : height + 6.38f;
                        assert(std::abs(eye - expectedEye) < .02f);
                        if (y > 0)
                            assert(std::abs(run.flight.view.pitch) < 16.f * av::k_rad);
                        else
                        {
                            assert(run.flight.view.pitch < -15.f * av::k_rad);
                            assert(run.flight.view.pitch > -17.f * av::k_rad && g.sight.screen.y < .46f);
                        }
                    }
                    input.gun = true;
                    run.combat.update(g, input, run.frame, run.frame, run.flight, [](av::V, av::V) { return false; });
                    assert(!g.shots.empty());
                    check_sight(run);
                    const float heldX = g.x, heldY = g.y;
                    input = {};
                    for (int i = 0; i < hz / 2; ++i)
                        move();
                    assert(g.x == heldX && g.y == heldY && g.pitch == 0.f);
                    if (x != 0)
                        assert(std::abs(g.yaw * av::k_rad) < std::abs(body.yaw));
                    input.x = -x;
                    input.y = -y;
                    move();
                    const auto reverse = av::Flight::aircraft(g);
                    assert(y == 0 ? reverse.pitch == 0 : reverse.pitch * y < 0);
                    assert((x == 0 || (g.x - heldX) * x < 0) && (y == 0 || (g.y - heldY) * y < 0));
                    for (int i = 1; i < hz / 4; ++i)
                        move();
                    assert(x == 0 ? g.yaw == 0 : g.yaw * x < 0);
                }
}

/// @brief 上下端で機体の投影位置が変化している最中も機首と実際の機関砲の弾道が照準で重なることを確認する
void edge_sight()
{
    for (int hz : {30, 60, 120})
        for (float sign : {-1.f, 1.f})
        {
            Scenario run(4);
            auto &g = run.game;
            g.page = av::Page::Fly;
            run.frame = 1.f / hz;
            run.input.y = sign;
            const float edge = sign > 0.f ? 20.f : -10.f;
            for (int tick = 0; tick < 2 * hz && g.y != edge; ++tick)
                run.flight.move(g, run.input, run.terrain, run.frame);
            assert(g.y == edge && g.pitch == 12.f * sign);
            const float eye = run.flight.view.eye.y;
            for (int tick = 0; tick < hz / 10; ++tick)
                run.flight.move(g, run.input, run.terrain, run.frame);
            assert(g.y == edge && g.pitch == 12.f * sign);
            if (sign > 0.f)
            {
                // 上端では構図が既に安定しているため、入力解除後の水平復帰中に射線を検査する
                assert(std::abs(eye - run.flight.view.eye.y) < .001f);
                run.input.y = 0.f;
                for (int tick = 0; tick < hz / 10; ++tick)
                    run.flight.move(g, run.input, run.terrain, run.frame);
                assert(g.y == edge && g.pitch > 0.f && g.pitch < 12.f && run.flight.view.eye.y > eye + .1f);
            }
            else
                assert(run.flight.view.eye.y > eye + .1f);
            run.input.gun = true;
            run.combat.update(g, run.input, run.frame, run.frame, run.flight, [](av::V, av::V) { return false; });
            assert(g.shots.size() == 1 && !g.shots.front().missile);
            check_sight(run);
        }
}

/// @brief 被弾、回避、画角変化があっても照準と射線を固定する
void shared_sight()
{
    for (float x : {-9.f, 0.f, 9.f})
        for (float y : {-5.f, 0.f, 5.f})
            for (float fov : {54.f, 58.f, 68.f})
                for (float spin : {0.f, .45f, .15f})
                {
                    Scenario run(4);
                    auto &g = run.game;
                    g.page = av::Page::Fly;
                    g.damageTime = .29f;
                    g.fov = fov;
                    g.x = x;
                    g.y = y;
                    run.flight.spin = spin;
                    run.flight.direction = 1;
                    run.input.gun = true;
                    run.step();
                    assert(g.shots.size() == 1 && !g.shots.front().missile);
                    assert(g.sight.point.s == g.s + 600);
                    check_sight(run);
                }

    // 複数の標的が重なる場合は遮蔽やシールドに関係なく同じ射線を保つ
    Scenario run(4, 0);
    auto &g = run.game;
    run.flight.fixed_camera(g);
    for (float range : {300.f, 90.f})
    {
        av::Enemy e{};
        e.id = ++g.spawned;
        e.kind = av::Kind::Site;
        e.hp = e.maxHp = 100;
        e.nextAttack = 30;
        e.p = {g.x, g.y, g.s + range};
        e.p.x += 1.f;
        g.enemies.push_back(e);
    }
    run.input.gun = true;
    run.step();
    assert(g.sight.point.s == 600 && g.shots.size() == 1);
    check_sight(run);
    g.enemies.back().shielded = true;
    run.step();
    assert(g.sight.point.s == 600);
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
    const float initialRoll = run.flight.view.roll;
    g.bank = -av::Flight::k_maxBank;
    g.pitch = av::Flight::k_maxClimb;
    run.input.missile = true;
    run.step();
    run.input.missile = false;
    assert(run.count(true) == 2 && g.ammo == 0);
    assert(g.shots.size() == 2 && g.shots[0].target != g.shots[1].target);
    // 右に傾いた両翼から発射し、発射点の高低差があっても初速は共通の照準へ向ける
    const auto span = av::offset(g.shots[1].prev, g.shots[0].prev, -1);
    assert(span.y < 0 && std::abs(av::dot(span, av::Flight::aircraft(g).right) - 5.4f) < .001f);
    // 姿勢だけを与えた場合は、操縦時間を進めるまでカメラを旋回させない
    assert(run.flight.view.roll == initialRoll);
    check_sight(run);
    g.bank = g.pitch = 0;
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

/// @brief 機関砲の連射、斉射なしでの撃破、横移動による弾回避を検査する
void gun_and_roll()
{
    Scenario s(1);
    s.advance(1000);
    s.input.gun = true;
    while (s.distance < 1200 && !s.game.enemies.empty())
    {
        av::Flight::steer(s.input, s.game, s.game.enemies.front().p, s.frame);
        av::Flight::move_parallel(s.game, s.input.x, s.input.y, s.frame);
        s.step();
    }
    assert(s.game.kills >= 1 && s.game.ammo == 12);
    Scenario roll(2);
    roll.flight.spin = .45f;
    roll.flight.direction = 1;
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
    nose_lock();
    turn_sight();
    limit_sight();
    edge_sight();
    gun_and_roll();
    missed_objectives();
    special_support();
    return 0;
}
