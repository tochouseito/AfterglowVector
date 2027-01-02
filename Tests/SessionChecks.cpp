#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

#include "../Assets/Source/Native/FlightEffects.h"
#include "../Assets/Source/Native/PitchReplay.h"
#include "../Assets/Source/Native/ScenePlan.h"
#include "../Assets/Source/Native/Session.h"

namespace
{
using av::Input;
using av::Page;

/// @brief 上下左右の追従中も後方距離、視点の可動域、遮蔽対策と照準の投影を全モードで確認する
void check_flight_view(const av::Session &a_session)
{
    const auto &g = a_session.g;
    const auto &flight = a_session.flight;
    const auto &view = flight.view;
    const auto player = av::absolute(g.stage, {g.x, g.y, g.s});
    const auto body = av::Flight::aircraft(g);
    assert(std::abs(g.bank) <= av::Flight::k_maxBank + .001f && g.roll == 0);
    assert(std::abs(view.yaw) <= 1.01f * av::k_rad && std::abs(view.pitch) < 21.f * av::k_rad);
    assert(std::abs(view.roll) <= av::Flight::k_maxRoll * av::k_rad);
    assert(g.pitch >= -av::Flight::k_maxDive - .001f && g.pitch <= av::Flight::k_maxClimb + .001f);
    assert(body.yaw == g.yaw * av::k_rad && body.pitch == g.pitch * av::k_rad && body.roll == g.bank * av::k_rad);
    assert(std::abs(g.yaw) <= 18.001f && std::abs(view.eye.x - player.x) <= 5.1f);
    assert(std::abs(player.s - view.eye.s - av::Flight::k_cruiseArm) < .001f);
    const float height = view.eye.y - player.y;
    assert(height >= -7.f && height <= 8.f);

    const float nearPlane = flight.near_plane(g, a_session.course);
    const av::V eye{view.eye.x, view.eye.y - av::k_railHeight, view.eye.s};
    const float clear = a_session.course.camera_distance(g.stage, {g.x, g.y, g.s}, eye);
    const auto center = view.project(player);
    const float occlusion = center.depth * (1.f - clear / av::Flight::k_cruiseArm);
    assert(nearPlane >= .08f && nearPlane <= center.depth - 6.49f);
    assert(nearPlane >= std::min(occlusion, center.depth - 6.5f) - .001f);
    if (clear >= av::Flight::k_cruiseArm - .01f)
        assert(nearPlane == .08f);
    assert(center.x > .30f && center.x < .70f && center.y > .16f && center.y < .82f);
    const auto expected = av::offset({g.x, g.y, g.s}, body.forward, 600.f);
    assert(g.sight.point.x == expected.x && g.sight.point.y == expected.y && g.sight.point.s == expected.s);
    const auto sight = view.project(av::absolute(g.stage, g.sight.point));
    assert(sight.x >= .30f && sight.x <= .70f && sight.y >= (g.fov > 68.f ? .20f : .21f) && sight.y <= .67f);
    assert(g.sight.screen.x == sight.x && g.sight.screen.y == sight.y);
    // 過去の機首角比較用リプレイは画角 76 度の固定視点を使う
    if (g.fov <= 68.f)
    {
        const float ceiling = av::Course::k_ceiling - 1.5f;
        assert(view.eye.y <= av::k_railHeight + ceiling + .001f);
        if (view.roll == 0.f && view.eye.x == player.x && g.yaw == 0.f)
            assert(sight.x == .5f && sight.y >= .345f && sight.y <= .602f);
    }
    if (view.pitch == 0.f && g.y == 0.f && g.pitch == 0.f && g.bank == 0.f && view.roll == 0.f && g.yaw == 0.f)
    {
        // 巡航時の機首上面と照準枠の間隔を確認する。垂直尾翼は機首よりも後方の左右にある
        assert(center.y > .55f && center.y < .61f && sight.y > .5f && sight.y < .505f);
        const auto top = view.project(av::offset(player, {0.f, .42f, 6.f}));
        assert((top.y - sight.y) * 540.f > 8.f * std::sqrt(3.f) + 1.15f);
    }
}

/// @brief 実際の更新経路を1/60秒刻みで駆動。ゲーム状態への直接代入や保存は行わない
struct Pilot
{
    av::Session session;
    const av::Game &g = session.g;
    static constexpr float k_frame = 1.0f / 60;
    int frames = 0;
    int manual = 0;
    int lastRoll = -300;
    bool registration = false;

    /// @brief 入力を1枚渡し、フレームが進んでも守るべき条件を検査する
    void step(Input a_input = {})
    {
        ++frames;
        session.update(a_input, k_frame);
        if (g.page == Page::Fly || g.page == Page::Pause)
            check_flight_view(session);
        registration |= session.insert;
        assert(g.hp >= 0 && g.hp <= g.armor && g.lives >= 0 && g.lives <= 3);
        assert(g.ammo >= 0 && g.ammo <= 12 && g.gauge >= 0 && g.gauge <= 100);
        assert(g.stage >= 1 && g.stage <= av::k_stageCount && g.kills <= g.spawned);
        assert(std::isfinite(g.x) && std::isfinite(g.y) && std::isfinite(g.s));
    }

    /// @brief 押下イベントの後に解放を1フレーム送る
    void press(bool Input::*a_button)
    {
        Input in{};
        in.*a_button = true;
        step(in);
        step();
        for (int tick = 0; g.page == Page::MainMenu && g.menuTime < av::k_menuDuration && tick < 110; ++tick)
            step();
        assert(g.page != Page::MainMenu || g.menuTime == av::k_menuDuration);
        for (int tick = 0; g.hangarRemaining > 0 && tick < 66; ++tick)
            step();
        assert(g.hangarRemaining == 0);
    }

    /// @brief 画面遷移が止まったときにテストを終了できるよう上限を設ける
    void await_page(Page a_page, int a_frames)
    {
        while (a_frames-- > 0 && g.page != a_page)
            step();
        if (g.page != a_page)
            std::printf("expected page=%d, actual=%d stage=%d s=%.2f lives=%d mission=%d\n", int(a_page), int(g.page),
                        g.stage, g.s, g.lives, g.mission);
        assert(g.page == a_page);
    }

    /// @brief タイトル・機体選択・出撃確認を経て発艦する
    void start(int a_craft, bool a_practice = false)
    {
        assert(g.page == Page::Title);
        press(&Input::ok);
        assert(g.page == Page::MainMenu);
        if (a_practice)
            press(&Input::down);
        press(&Input::ok);
        assert(g.page == Page::Select);
        for (int i = 0; i < a_craft; ++i)
            press(&Input::right);
        press(&Input::ok);
        assert(g.page == Page::Confirm);
        press(&Input::ok);
        assert(g.page == Page::Launch);
        const int begin = frames;
        const int duration = a_practice ? 300 : 1500;
        await_page(Page::Fly, duration + 3);
        assert(frames - begin >= duration - 3);
        fresh(a_craft, a_practice);
    }

    /// @brief 面内の残弾・得点・撃破履歴が初期化されたか確認する
    void fresh(int a_craft, bool a_practice, int a_stage = 1) const
    {
        assert(g.craft == a_craft && g.practice == a_practice);
        assert(g.stage == (a_practice ? 2 : a_stage) && g.route == 0 && g.points == 0);
        assert(g.armor == av::k_armor[a_craft] && g.hp == g.armor && g.lives == 3);
        assert(g.gauge == 0 && g.ammo == 12 && g.speed == 100 && g.mission == 0);
        assert(g.spawned == 0 && g.combo == 0 && g.shots.empty() && g.enemies.empty());
        assert(g.rings == 0 && !g.guided && !g.hit);
    }

    /// @brief ミサイルが近づいたら中央寄りへ回避。味方の光環の間は横位置を調整する
    void fly(bool a_fire = true, bool a_guide = true)
    {
        Input in{};
        in.gun = a_fire && g.s > 0 && g.invincible < 2.99f;
        in.missile = a_fire && (frames % 24 == 0);
        const float remaining = g.length - g.s;
        const bool rings = a_guide && g.mission == 2 && g.guidance_stage() && remaining <= 1500;
        const auto gap = av::Course::bypass(g.stage, g.s);
        const float target = gap.s ? gap.x : rings ? (remaining > 1200 ? -4.f : (remaining > 800 ? 4.f : 0.f)) : 0.f;
        av::Flight::steer(in, g, {target, gap.y, 0}, k_frame);
        if (!rings && !gap.s && frames - lastRoll > 86 && !g.special)
        {
            for (const auto &shot : g.shots)
            {
                if (shot.hostile && shot.missile && shot.p.s > g.s && shot.p.s - g.s <= (g.speed + 220) * 0.29f)
                {
                    in.leftRoll = g.x > 0;
                    in.rightRoll = !in.leftRoll;
                    lastRoll = frames;
                    break;
                }
            }
        }
        if (g.branchTime > 0 && manual)
        {
            in.routeLeft = manual == 1;
            in.routeRight = manual == 2;
            in.ok = true;
        }
        step(in);
        if (gap.s && g.stage < 8)
            assert(!g.terrainHit);
    }

    /// @brief プレイ入力だけで終端に到達し、敵弾や得点の持ち越しを検査する
    void clear(bool a_skipMission, bool a_skipBoss)
    {
        const int stage = g.stage;
        const int points = g.points;
        const int begin = frames;
        const bool guide = !a_skipMission && g.guidance_stage();
        int expected = 0;
        const int startSuccesses = g.successes;
        bool guided = false;
        int mission = 0;
        while (g.stage == stage && (g.page == Page::Fly || g.page == Page::Respawn))
        {
            assert(frames - begin < 60 * 260);
            if (g.page == Page::Respawn)
                step();
            else
            {
                const bool window = stage == 2 ? g.s > 3900 && g.s < 5150 : g.s > 3700 && g.s < 5200;
                const bool skip = (a_skipMission && window) || (a_skipBoss && g.s > 9700);
                guided = g.guided && g.rings == 3;
                mission = g.mission;
                expected = g.next_flight();
                fly(!skip);
            }
        }
        if (g.stage != stage)
        {
            assert(!g.single_stage() && stage != 7);
            assert(g.page == Page::Fly && g.stage == expected && g.s < 3);
            assert(g.clearedStage == stage && g.interim.remaining == av::k_interimDuration &&
                   g.points >= points + 2000);
            assert(g.interim.score == g.points - points && g.interim.guided == guided);
            assert(g.interim.missionSuccess == (mission == 2));
            if (stage < 8)
                assert(guided == guide && mission == (a_skipMission ? 3 : 2));
            else
                assert(!guided || mission == 2);
            assert(g.successes == startSuccesses + (mission == 2));
            assert(g.shots.empty() && g.enemies.empty() && g.grade >= 0 && g.grade <= 100);
            return;
        }
        std::printf("craft=%d stage=%d route=%d mission=%d score=%d hp=%d life=%d ring=%d kills=%d/%d page=%d\n",
                    g.craft, g.stage, g.route, g.mission, g.points, g.hp, g.lives, g.rings, g.kills, g.spawned,
                    int(g.page));
        assert(g.interim.remaining == 0);
        assert(g.stage == stage && g.s >= g.length - .01f);
        assert(g.shots.empty() && g.enemies.empty());
        if (stage < 8)
            assert(g.mission == (a_skipMission ? 3 : 2));
        else
            assert(g.mission == 2 || g.mission == 3);
        if (stage < 8)
            assert(g.guided == guide && (!guide || g.rings == 3));
        else
            assert(!g.guided || (g.rings == 3 && g.mission == 2));
        if (a_skipBoss)
        {
            assert(g.page == Page::Failed && !g.bossKilled && g.lives > 0);
            assert(!registration && g.records.empty());
            return;
        }
        assert(g.page == Page::Clear && g.points >= points + 2000);
        const int done = g.points;
        await_page(g.debugPlay ? Page::Result : Page::Grade, 125);
        assert(g.points == done && g.grade >= 0 && g.grade <= 100);
        if (!g.practice)
            assert(g.successes == startSuccesses + (mission == 2));
    }
};

/// @brief 三機種の両経路を手動と自動の双方で走り、最終兵器の撃ち漏らしも区別する
void campaign(int a_craft, int a_route, bool a_automatic, bool a_skipMission = false, bool a_skipBoss = false)
{
    Pilot p;
    const auto &g = p.g;
    p.start(a_craft);
    p.manual = a_automatic ? 0 : a_route;
    int count = 0;
    for (;;)
    {
        const int stage = g.stage;
        assert(++count <= 15);
        assert(g.page == Page::Fly && g.craft == a_craft);
        assert(g.route == (stage <= 2 ? 0 : a_route));
        assert(g.combo == 0 && g.ammo == 12 && !g.hit);
        const bool missed = a_skipMission && (stage == 2 || (stage == 1 && !a_automatic));
        p.clear(missed, stage == 7 && a_skipBoss);
        if (stage == 7)
            break;
        assert(g.page == Page::Fly && g.stagesCleared == count);
    }
    if (a_skipBoss)
        return;
    assert(g.bossKilled && g.stagesCleared == 13 + g.visitedS1 + g.visitedS2);
    for (int choice : g.choices)
        assert(a_automatic ? choice == 1 || choice == 2 : choice == a_route);
    p.await_page(Page::Ending, 245);
    p.await_page(Page::Credits, 485);
    p.await_page(Page::Result, 365);
    assert(g.previous == Page::Credits);
    p.press(&Input::ok);
    assert(g.page == Page::Ranking && g.route == a_route);
    p.press(&Input::right);
    assert(g.route == 3 - a_route);
    p.press(&Input::ok);
    assert(g.page == Page::Result && g.route == a_route);
    assert(p.registration && !g.lost && g.totalGrade >= 0 && g.totalGrade <= 100);
    assert(g.totalGrade == int(p.session.sum / count));
    p.press(&Input::right);
    p.press(&Input::ok);
    assert(g.page == Page::Title);
}

/// @brief 練習の任務中に中断して時計を確認し、再挑戦と単面結果を最後まで確認する
void practice_retry()
{
    Pilot p;
    const auto &g = p.g;
    p.start(1, true);
    while (g.s < 4230 && p.frames < 5500)
        p.fly();
    assert(g.mission == 1);
    p.press(&Input::pause);
    assert(g.page == Page::Pause);
    const float distance = g.s, deadline = g.deadline, world = g.world;
    for (int i = 0; i < 180; ++i)
        p.step();
    assert(g.s == distance && g.deadline == deadline && g.world == world);
    p.press(&Input::ok);
    for (int i = 0; i < 50; ++i)
        p.step();
    assert(g.s == distance && g.deadline == deadline && g.world == world);
    p.await_page(Page::Fly, 15);
    for (int i = 0; i < 20; ++i)
        p.fly();
    assert(g.s > distance);
    p.press(&Input::pause);
    for (int i = 0; i < 3; ++i)
        p.press(&Input::down);
    p.press(&Input::ok);
    assert(g.page == Page::Retry && g.cursor == 0);
    p.press(&Input::down);
    p.press(&Input::ok);
    assert(g.page == Page::Launch && g.timer >= 23);
    p.await_page(Page::Fly, 123);
    p.fresh(1, true);
    p.clear(false, false);
    p.await_page(Page::Result, 245);
    assert(!p.registration && g.records.empty());
    p.press(&Input::ok);
    assert(g.page == Page::Launch && g.timer >= 23);
    p.await_page(Page::Fly, 123);
    p.fresh(1, true);
}

/// @brief 無操作で被撃墜を繰り返し、再発火せずに残機0で登録を止める
void game_over()
{
    Pilot p;
    const auto &g = p.g;
    p.start(0);
    int respawns = 0;
    while (g.page != Page::Failed && p.frames < 60000)
    {
        if (g.page == Page::Respawn)
        {
            ++respawns;
            const int spawned = g.spawned;
            const float s = g.s, time = g.world, remaining = g.deadline;
            for (int i = 0; i < 80; ++i)
                p.step();
            assert(g.page == Page::Respawn && g.s == s && g.world == time && g.deadline == remaining);
            p.await_page(Page::Fly, 15);
            assert(g.spawned == spawned && g.hp == g.armor && g.ammo == 12 && g.invincible > 2.9f);
            assert(g.combo == 0 && g.gauge == 0 && !g.special && g.lives == 3 - respawns);
        }
        else
            p.step();
    }
    assert(g.page == Page::Failed && g.lives == 0 && respawns == 2);
    assert(!p.registration && g.records.empty());
    p.press(&Input::ok);
    assert(g.page == Page::Select);
    p.press(&Input::ok);
    p.press(&Input::ok);
    assert(g.page == Page::Launch && g.timer >= 23);
    p.await_page(Page::Fly, 123);
}

/// @brief 実演と手動のどちらでも同じ操縦・照準・追従の規則を使う
void check_flight_lesson()
{
    for (int hz : {30, 60, 120})
    {
        av::Session session;
        auto &g = session.g;
        const float dt = 1.f / hz;
        g.settings.shake = 2;
        g.settings.invert = hz == 120;
        g.settings.bank = true;
        session.stage_select(1);
        Input play{};
        play.special = true;
        session.update(play, dt);
        assert(g.lesson == av::LessonMode::Demo && g.page == Page::Fly && g.stage == 1);
        const auto limits = av::Course::flight_limits(g.stage);
        const auto checkPose = [&]()
        {
            check_flight_view(session);
            assert(g.enemies.empty() && g.shots.empty() && !session.insert && !session.save);
        };
        checkPose();
        for (int tick = 1; tick <= 11 * hz; ++tick)
        {
            session.update({}, dt);
            checkPose();
            if (tick == 34 * hz / 10)
                assert(g.y == 20.f && g.pitch == 12.f && g.x == 0);
            if (tick == 38 * hz / 10)
                assert(g.y == 20.f && g.pitch == 0.f && session.flight.view.pitch == 0.f);
            // 中央を通過する前に機首を起こし始めても下入力と移動は途切れない
            if (tick >= 46 * hz / 10 && tick <= 50 * hz / 10)
            {
                const float expected = (4.8f - tick * dt) * limits.y / av::Flight::k_parallelTime;
                assert(std::abs(g.y - expected) < .01f && g.pitch > -17.f && g.pitch < -14.f);
                assert(av::FlightLesson::demo(g.elapsed, dt).y < -.999f);
            }
            if (tick == 55 * hz / 10)
                assert(g.y == -limits.y && g.pitch == -12.f && g.x == 0);
            if (tick == 59 * hz / 10)
                assert(g.y == -limits.y && g.pitch == 0.f && session.flight.view.pitch == 0.f);
            if (tick == 73 * hz / 10)
                assert(std::abs(g.x - limits.x) < .01f && std::abs(g.y) < .01f);
            if (tick == 95 * hz / 10)
                assert(std::abs(g.x + limits.x) < .01f && std::abs(g.y) < .01f);
        }
        assert(g.lesson == av::LessonMode::Manual && std::abs(g.x) < .01f && std::abs(g.y) < .01f);
        Input input{};
        input.x = 1;
        input.y = 1;
        g.settings.invert = true;
        g.settings.bank = false;
        for (int i = 0; i < hz; ++i)
        {
            session.update(input, dt);
            checkPose();
        }
        assert(g.x == limits.x && g.y == -limits.y);
        input.x = -1;
        input.y = 0;
        session.update(input, dt);
        checkPose();
        assert(g.x < limits.x && g.y == -limits.y);
        const float held = g.x;
        const float distance = g.s;
        for (int i = 0; i < hz; ++i)
        {
            session.update({}, dt);
            checkPose();
            assert(g.x == held && g.y == -limits.y);
        }
        assert(g.s > distance);
        session.update(play, dt);
        assert(g.lesson == av::LessonMode::Demo && g.elapsed == 0 && g.x == 0 && g.y == 0);
        checkPose();
        input = {};
        input.ok = true;
        session.update(input, dt);
        assert(g.lesson == av::LessonMode::Manual);
        checkPose();
        input = {};
        input.cancel = input.pause = true;
        session.update(input, dt);
        assert(g.page == Page::StageSelect && g.lesson == av::LessonMode::Off);
        input = {};
        input.ok = true;
        session.update(input, dt);
        assert(g.page == Page::Fly && g.lesson == av::LessonMode::Off && g.s == 0);
    }
}

/// @brief メニューから全空域へ直接入り、結果・中断・失敗から同じ機体で戻れることを確かめる
void debug_stages()
{
    Pilot p;
    const auto &g = p.g;
    p.press(&Input::ok);
    p.press(&Input::up);
    p.press(&Input::up);
    p.press(&Input::ok);
    assert(g.page == Page::StageSelect && g.debugPlay && !g.practice);
    p.press(&Input::up);
    p.press(&Input::left);
    assert(g.cursor == av::k_stageCount - 1 && g.craft == 2);
    p.press(&Input::down);
    p.press(&Input::right);
    for (int stage : av::k_order)
    {
        const int craft = av::stage_cursor(stage) % 3;
        assert(g.cursor == av::stage_cursor(stage) && g.craft == craft);
        const av::ScenePlan selection(g);
        assert(selection.current == av::ScenePlan::k_carrier && selection.wanted[av::ScenePlan::area(stage)]);
        p.press(&Input::ok);
        assert(g.page == Page::Fly && g.s < 2 && g.timer < .02f);
        assert(g.lesson == av::LessonMode::Off && g.debugPlay);
        p.fresh(craft, false, stage);
        assert(av::ScenePlan(g).current == av::ScenePlan::area(stage));
        p.clear(false, false);
        assert(!p.registration && !p.session.save && g.records.empty() && !g.lost);
        const av::ScenePlan result(g);
        assert(std::count(result.wanted.begin(), result.wanted.end(), true) == 1);
        if (stage == 2)
        {
            p.press(&Input::cancel);
            assert(g.page == Page::StageSelect && g.cursor == 1 && g.craft == craft);
        }
        p.press(&Input::ok);
        p.fresh(craft, false, stage);
        // 再出撃時も入力初回から斜めに移動でき、離したフレームで止まる
        Input move{};
        move.x = move.y = move.throttle = 1.f;
        move.gun = true;
        p.step(move);
        assert(g.x > 0 && g.y > 0 && g.speed > av::k_cruise && !g.shots.empty());
        const float x = g.x, y = g.y;
        p.step();
        assert(g.x == x && g.y == y);
        move = {};
        move.x = move.y = -1.f;
        p.step(move);
        assert(std::abs(g.x) < .001f && std::abs(g.y) < .001f);
        if (stage == 7)
        {
            p.clear(false, true);
            p.press(&Input::right);
            p.press(&Input::ok);
        }
        else
        {
            p.press(&Input::pause);
            p.press(&Input::up);
            p.press(&Input::ok);
            assert(g.page == Page::Retry);
            p.press(&Input::right);
            p.press(&Input::ok);
            assert(g.page == Page::Fly && g.s < 2);
            p.fresh(craft, false, stage);
            p.press(&Input::pause);
            p.press(&Input::down);
            p.press(&Input::down);
            p.press(&Input::ok);
            assert(g.page == Page::Quit);
            p.press(&Input::right);
            p.press(&Input::ok);
        }
        assert(g.page == Page::StageSelect && g.cursor == av::stage_cursor(stage) && g.craft == craft &&
               !p.registration);
        p.press(&Input::down);
        p.press(&Input::right);
    }
    p.press(&Input::cancel);
    assert(!g.debugPlay && g.page == Page::MainMenu && g.cursor == av::k_debugMenu);
    p.press(&Input::down);
    p.press(&Input::down);
    p.press(&Input::ok);
    p.press(&Input::ok);
    p.press(&Input::ok);
    assert(g.page == Page::Launch && g.stage == 1 && !g.single_stage());
}

/// @brief 開始待ち、各項目からの復帰、タイトルへの戻りを確かめる
void menu_navigation()
{
    Pilot p;
    const auto &g = p.g;
    p.press(&Input::cancel);
    assert(g.page == Page::Title);
    p.press(&Input::start);
    int cursor = 0;
    for (Page destination : {Page::Select, Page::Select, Page::Settings, Page::Ranking, Page::StageSelect, Page::Quit})
    {
        p.press(&Input::ok);
        assert(g.page == destination);
        p.press(&Input::cancel);
        assert(g.page == Page::MainMenu && g.cursor == cursor && g.menuTime == av::k_menuDuration);
        p.press(&Input::down);
        ++cursor;
    }
    p.press(&Input::cancel);
    assert(g.page == Page::Title && g.intro == av::k_introDuration);
}

/// @brief 垂直同期の切替・取り消し・再適用と撮影用の上限を検査する
void frame_limits()
{
    Pilot p;
    const auto &g = p.g;
    assert(g.settings.vsync && g.settings.frame_limit(false) == 0);
    p.press(&Input::ok);
    p.press(&Input::down);
    p.press(&Input::down);
    Input ok{}, cancel{};
    ok.ok = cancel.cancel = true;
    for (bool revert : {true, false, false})
    {
        const bool previous = g.settings.vsync;
        p.press(&Input::ok);
        assert(g.page == Page::Settings);
        p.press(&Input::down);
        p.press(&Input::down);
        p.press(&Input::right);
        for (int i = 0; i < 3; ++i)
            p.press(&Input::down);
        p.step(ok);
        assert(g.confirming && p.session.display && !p.session.save);
        assert(g.settings.vsync != previous && g.settings.frame_limit(false) == (previous ? 120u : 0u));
        assert(g.settings.frame_limit(true) == 60);
        p.step();
        p.step(revert ? cancel : ok);
        assert(g.page == Page::MainMenu && p.session.display == revert && p.session.save != revert);
        assert(g.settings.vsync == (revert ? previous : !previous));
        assert(g.settings.frame_limit(false) == (g.settings.vsync ? 0u : 120u));
    }
}

/// @brief 画面変更の取り消し、無応答での復元、適用フラグを確認する
void display_options()
{
    Pilot p;
    const auto &g = p.g;
    p.press(&Input::ok);
    p.press(&Input::down);
    p.press(&Input::down);
    p.press(&Input::ok);
    assert(g.page == Page::Settings);
    const int resolution = g.settings.resolution;
    p.press(&Input::right);
    assert(g.settings.resolution != resolution);
    p.press(&Input::cancel);
    assert(g.page == Page::MainMenu && g.settings.resolution == resolution);
    Input ok{};
    ok.ok = true;
    for (bool accept : {false, true})
    {
        p.press(&Input::ok);
        p.press(&Input::right);
        for (int i = 0; i < 5; ++i)
            p.press(&Input::down);
        p.step(ok);
        assert(g.confirming && p.session.display && !p.session.save);
        p.step();
        if (accept)
        {
            p.step(ok);
            assert(p.session.save && g.settings.resolution != resolution);
        }
        else
        {
            const int begin = p.frames;
            p.await_page(Page::MainMenu, 905);
            assert(p.frames - begin >= 898 && p.session.display && !p.session.save);
            assert(g.settings.resolution == resolution);
        }
        assert(g.page == Page::MainMenu && !g.confirming);
    }
}

/// @brief 発艦時の長押しと誤射防止、最高速度、閃航中の中断・復帰を調べる
void special_and_skip()
{
    // 決定からの押しっぱなしではスキップしない
    Pilot held;
    for (int i = 0; i < 3; ++i)
        held.press(&Input::ok);
    Input button{};
    button.ok = button.skip = true;
    held.step(button);
    button.ok = false;
    for (int i = 0; i < 60; ++i)
        held.step(button);
    assert(held.g.page == Page::Launch && held.g.timer < 1.1f && held.g.skipProgress == 0);
    Pilot p;
    const auto &g = p.g;
    p.press(&Input::ok);
    p.press(&Input::ok);
    p.press(&Input::ok);
    p.press(&Input::ok);
    assert(g.page == Page::Launch);
    Input hold{};
    hold.skip = hold.gun = true;
    for (int i = 0; i < 29; ++i)
        p.step(hold);
    assert(g.page == Page::Launch);
    p.step(hold);
    assert(g.page == Page::Launch && g.timer >= 23 && g.timer < 23.1f);
    for (int i = 0; i < 122; ++i)
        p.step(hold);
    assert(g.page == Page::Fly && g.shots.empty());
    p.step();
    hold.skip = false;
    hold.throttle = 1;
    for (int i = 0; i < 70; ++i)
        p.step(hold);
    assert(g.speed == av::k_top[g.craft] && !g.shots.empty());
    for (int i = 0; i < 6000 && g.gauge < 100; ++i)
        p.fly();
    assert(g.gauge == 100);
    const float world = g.world;
    p.press(&Input::special);
    for (int i = 0; i < 58; ++i)
        p.step();
    assert(g.special && std::abs(g.gauge - 80) < .01f && std::abs(g.world - world - .30f) < .001f);
    p.press(&Input::pause);
    const float gauge = g.gauge, distance = g.s;
    for (int i = 0; i < 60; ++i)
        p.step();
    assert(g.special && g.gauge == gauge && g.s == distance);
    p.press(&Input::cancel);
    p.await_page(Page::Fly, 65);
    assert(g.special && g.gauge == gauge);
    for (int i = 0; i < 240; ++i)
        p.step();
    assert(!g.special && g.gauge == 0 && std::abs(g.world - world - 1.5f) < .002f);
}
/// @brief 誘導の有無以外の条件を固定し、二重加算と任務失敗時の誤発火を検出する
void guidance_points()
{
    for (int stage : av::k_order)
    {
        for (bool success : {true, false})
            for (bool steer : {true, false})
            {
                av::Game g{};
                g.stage = stage;
                g.mission = success ? 2 : 3;
                g.length = av::k_length[stage];
                g.points = 100;
                av::Guidance guide;
                for (int i = 0; i < 3; ++i)
                {
                    auto p = av::Guidance::ring(g, i);
                    g.x = steer ? p.x : 0.f;
                    g.s = p.s + 1;
                    guide.update(g, {g.x, 0, p.s - 1}, .02f);
                    guide.update(g, {g.x, 0, p.s - 1}, .02f);
                }
                const bool earned = stage != 1 && stage != 7 && success && steer;
                assert(g.guided == earned && g.points == (earned ? 2100 : 100));
                assert(g.rings == (stage != 1 && stage != 7 && success ? (steer ? 3 : 1) : 0));
            }
    }
}

/// @brief 右岸では無入力で中央を維持し、3機の捕捉時間と練習の全長を測る
void canyon_timing()
{
    Pilot pilot;
    pilot.start(0, true);
    const auto &g = pilot.g;
    // 初動の戦闘後、狭窄部では中央を維持し、開けた盆地に入ってから3機を捕捉する
    while (g.s < 2950 && pilot.frames < 4100)
        pilot.fly();
    assert(g.lives == 3 && g.kills > 0);
    while (g.s < 4200 && pilot.frames < 5500)
    {
        pilot.step();
        assert(!g.terrainHit);
    }
    assert(g.mission == 1);
    int ticks = 0;
    while (ticks < 120 && std::count_if(g.enemies.begin(), g.enemies.end(), [](auto &e) { return e.locked; }) < 3)
    {
        ++ticks;
        pilot.step();
    }
    assert(ticks < 120);
    while (g.page == Page::Fly && pilot.frames < 9560)
        pilot.fly();
    assert(g.page == Page::Clear && std::abs(g.elapsed - 120.f) < .1f);
    std::printf("Canyon lock %d ticks, duration %.3f s\n", ticks, g.elapsed);
}
} // namespace

/// @brief 同一空域・同一入力なら、出撃方法や旧設定によらず同じ位置、視点、回避時間になる
void check_shared_flight()
{
    for (int hz : {30, 60, 120})
        for (int stage = 1; stage <= av::k_stageCount; ++stage)
        {
            av::Session normal, single, extra;
            const float dt = 1.f / hz;
            normal.stage(stage);
            normal.page(Page::Fly);
            single.stage_select(stage);
            Input select{};
            select.ok = true;
            single.update(select, dt);
            single.g.settings.bank = false;
            normal.g.settings.shake = 2;
            if (stage == 1)
            {
                extra.start_lesson();
                extra.g.s = 0;
            }
            if (stage == 2)
            {
                extra.g.practice = true;
                extra.begin();
                extra.page(Page::Fly);
            }
            const auto compare = [&](const av::Session &other)
            {
                const auto &g = normal.g;
                const auto &o = other.g;
                assert(o.page == Page::Fly && o.stage == g.stage);
                assert(o.x == g.x && o.y == g.y && o.s == g.s && o.bank == g.bank && o.pitch == g.pitch);
                assert(o.speed == g.speed && o.fov == g.fov && o.terrainHit == g.terrainHit);
                assert(other.flight.roll_angle() == normal.flight.roll_angle());
                assert(o.yaw == g.yaw && other.flight.view.eye.x == normal.flight.view.eye.x);
                assert(other.flight.view.yaw == normal.flight.view.yaw && other.flight.view.roll == normal.flight.view.roll);
                assert(o.sight.screen.x == g.sight.screen.x);
                assert(other.flight.view.eye.y == normal.flight.view.eye.y);
                assert(other.flight.view.pitch == normal.flight.view.pitch);
                assert(o.sight.screen.y == g.sight.screen.y);
                check_flight_view(other);
            };
            for (int tick = 0; tick < 2 * hz; ++tick)
            {
                Input in{};
                in.ok = tick == 0;
                in.x = tick < hz / 2 ? 1.f : tick < hz ? -.4f : 0.f;
                in.y = tick < hz ? .7f : -1.f;
                in.rightRoll = tick == hz / 2;
                in.throttle = tick < hz ? 1.f : -1.f;
                normal.update(in, dt);
                single.update(in, dt);
                check_flight_view(normal);
                compare(single);
                if (stage <= 2)
                {
                    extra.update(in, dt);
                    compare(extra);
                }
            }
        }
}

/// @brief 両方向の傾き、反転、入力解除と移動端での旋回保持を上下追従と一緒に検査する
void check_aircraft_bank()
{
    for (int hz : {30, 60, 120})
        for (float sign : {-1.f, 1.f})
        {
            av::Session session;
            auto &g = session.g;
            session.stage(1);
            session.page(Page::Fly);
            const float dt = 1.f / hz;
            const auto step = [&](float x, float y, int ticks)
            {
                Input input{};
                input.x = x;
                input.y = y;
                for (int i = 0; i < ticks; ++i)
                {
                    const float previous = g.bank;
                    session.update(input, dt);
                    check_flight_view(session);
                    assert(std::abs(g.bank - previous) < 360.f * dt);
                }
            };
            step(0, 1, hz / 5);
            assert(g.bank == 0);
            step(sign, 0, hz / 3);
            const auto body = av::Flight::aircraft(g);
            assert(sign * body.right.y < 0 && -sign * g.bank > 19.f);
            step(-sign, 0, 1);
            assert(-sign * g.bank > 0);
            step(-sign, 0, hz / 3 - 1);
            assert(sign * g.bank > 5.f && sign * g.yaw < -16.f);
            const float stopped = g.x;
            step(0, 0, hz * 2);
            assert(std::abs(g.bank) < .02f && std::abs(g.yaw) < .001f && g.x == stopped);
            step(sign * .5f, 0, hz / 3);
            assert(-sign * g.bank > 15.f && -sign * g.bank < 30.f && std::abs(g.yaw - sign * 9.f) < .5f);
            step(sign, 0, hz);
            assert(g.x == sign * av::Course::flight_limits(g.stage).x && -sign * g.bank > 48.f);
            assert(-sign * session.flight.view.roll > 45.f * av::k_rad && (g.sight.screen.x - .5f) * sign > .07f);
        }
}

/// @brief 上下の切り返しで視線と高度差が作る間隔、左右反転時の中央通過順を検査する
void check_ocean_turn()
{
    for (int hz : {30, 60, 120})
        for (float sign : {-1.f, 1.f})
        {
            av::Session s;
            s.stage(1);
            s.page(Page::Fly);
            auto &g = s.g;
            auto &flight = s.flight;
            const auto &view = flight.view;
            float sightTime = -1.f, levelTime = -1.f, tailTime = -1.f;
            int descentCrossing = -1;
            for (int tick = 0; tick < 9 * hz; ++tick)
            {
                const int sample = tick * 60 / hz;
                auto input = av::turn_input(sample);
                input.x *= sign;
                const float pitch = view.pitch;
                flight.move(g, input, s.course, 1.f / hz);
                check_flight_view(s);
                assert(!g.terrainHit && g.speed == av::k_cruise);
                assert(std::abs(view.pitch - pitch) * hz < 120.f * av::k_rad);
                const auto player = av::absolute(g.stage, {g.x, g.y, g.s});
                const auto nozzle = av::JetMounts::for_craft(g.craft).nozzle;
                const auto tail = av::JetMounts::point(player, av::Flight::aircraft(g), nozzle, 0.f);
                // 画面高 540 換算で噴射口が照準の下に来たときを正とする
                const float gap = (view.project(tail).y - g.sight.screen.y) * 540.f;
                if (sample == 134)
                    assert(gap < -55.f && view.eye.y < player.y);
                if (sample > 134 && gap >= 0.f && descentCrossing < 0)
                    descentCrossing = sample;
                if (sample == 154)
                {
                    assert(descentCrossing >= 142 && descentCrossing <= 150);
                    assert(view.pitch < -10.f * av::k_rad && view.eye.y > player.y + 1.5f);
                    assert(gap > 35.f && gap < 72.f);
                }
                if (sample == 240 || sample == 442)
                    assert(gap > 130.f && gap < 168.f);
                if (sample == 378 || sample == 474)
                    assert(gap > 12.f && gap < 56.f);
                if (sample == 414 || sample == 494)
                    assert(gap > 96.f && gap < 138.f);
                if (sample < 360 || sample > 435)
                    continue;
                const float time = static_cast<float>(tick) / hz;
                if (sightTime < 0.f && sign * (g.sight.screen.x - .5f) < 0.f)
                {
                    sightTime = time;
                    assert(sign * view.roll < -25.f * av::k_rad && sign * (view.project(tail).x - .5f) > .07f);
                }
                if (levelTime < 0.f && sign * view.roll >= 0.f)
                    levelTime = time;
                if (tailTime < 0.f && sign * (view.project(tail).x - .5f) < 0.f)
                    tailTime = time;
                if (sample == 380)
                {
                    const auto before = view;
                    const auto sight = g.sight.screen;
                    s.stage(2, true);
                    assert(view.roll == before.roll && view.yaw == before.yaw && view.pitch == before.pitch);
                    assert(view.eye.x == before.eye.x && view.eye.y == before.eye.y);
                    assert(std::hypot(sight.x - g.sight.screen.x, sight.y - g.sight.screen.y) < .00001f);
                    s.stage(1, true);
                }
            }
            assert(sightTime > 0.f && levelTime > sightTime && tailTime > levelTime);
            assert(std::abs(levelTime - sightTime - .34f) < .07f);
            assert(std::abs(tailTime - sightTime - .46f) < .07f);
        }
}

/// @brief 下降角ごとに姿勢を検証し、水平線が噴射口より先に折り返すことを確認する
void check_aircraft_pitch()
{
    for (int hz : {30, 60, 120})
        for (float cap : {15.f, 20.f, 25.f})
        {
            av::Session session;
            session.stage(1);
            session.page(Page::Fly);
            auto &g = session.g;
            auto &flight = session.flight;
            const auto &view = flight.view;
            assert(flight.maxDive == 25.f);
            flight.maxDive = cap;
            g.s = 500;
            // 上昇 1.25 秒、上限からの下降 1.625 秒。到達を含むフレームまでを移動区間とする
            const int climbEnd = static_cast<int>(std::ceil(2.25 * hz));
            const int diveStart = 33 * hz / 10;
            const int diveEnd = diveStart + static_cast<int>(std::ceil(1.625 * hz));
            int atPeak = 0, nearMargin = 0;
            int crossing = -1, cross60 = -1, cross75 = -1;
            std::vector<float> angles, heights;
            for (int tick = 0; tick < 10 * hz; ++tick)
            {
                const Input input = av::dive_input(tick * 60 / hz);
                const float previous = g.pitch;
                flight.move(g, input, session.course, 1.f / hz);
                check_flight_view(session);
                assert(std::abs(g.pitch - previous) * hz <= 90.001f && std::abs(flight.pitchRate) <= 90.f);
                assert(g.pitch >= -cap - .001f && !g.terrainHit);
                const auto pos = av::absolute(g.stage, {g.x, g.y, g.s});
                const auto body = av::Flight::aircraft(g);
                const auto nozzle = av::JetMounts::point(pos, body, av::JetMounts::for_craft(g.craft).nozzle, 0.f);
                const float screenY = view.project(nozzle).y;
                const float side = av::dot(av::offset(view.eye, pos, -1.f), body.up);
                angles.push_back(view.pitch);
                heights.push_back(screenY);
                assert(screenY > .1f && screenY < .95f);
                const float command = flight.pitchCommand;
                const int time = (tick + 1) * 10;
                if (time == 12 * hz)
                {
                    assert(side > 0.f && g.pitch > 0.f);
                    // 派手な水平線の移動に照準を引きずらず、上昇の出だしで先に上を向く
                    assert(g.sight.screen.y < .45f && view.pitch > 0 && view.pitch < body.pitch);
                    assert(flight.followPitch < flight.previousPitchTarget);
                }
                if (time == 15 * hz)
                    assert(std::abs(g.y - 10.f) < .001f && g.pitch == 25.f && command == g.pitch);
                if (time == 20 * hz)
                {
                    assert(std::abs(g.y - 18.75f) < .001f && g.pitch > 12.f && g.pitch < 15.f);
                    // 上昇開始から 1 秒で中央を抜け、視線の折り返し後も機体が上がっている
                    assert(screenY < .43f && heights[16 * hz / 10 - 1] - screenY > .14f);
                }
                if (time >= 16 * hz && tick < climbEnd && crossing < 0 && screenY <= g.sight.screen.y)
                {
                    crossing = tick;
                    assert(screenY > .45f && screenY < .49f);
                }
                if (tick + 1 == climbEnd)
                {
                    assert(g.y == 20.f && side < 0.f && g.pitch == 12.f && screenY < .36f && view.eye.y < pos.y);
                    assert(g.sight.screen.y > .5f && g.sight.screen.y > screenY);
                    assert(view.pitch > body.pitch);
                }
                if (tick + 1 >= climbEnd && time <= 33 * hz)
                {
                    // 上昇が止まり、入力を離して機首が水平になった後も下面が見える
                    assert(side < 0.f);
                    const float under = pos.y - view.eye.y;
                    assert(under >= 1.62f && under <= 5.31f);
                    if (time <= 27 * hz)
                        assert(std::abs(under - 5.303f) < .002f && std::abs(view.pitch / av::k_rad - 12.6f) < .01f);
                    if (time >= 31 * hz)
                    {
                        assert(std::abs(under - 1.63f) < .002f && view.pitch == 0.f);
                        assert(screenY > .38f && screenY < .42f && g.sight.screen.y > screenY + .08f);
                    }
                }
                if (time == 27 * hz)
                    assert(g.y == 20.f && std::abs(command - 12.f) < .001f);
                if (time == 31 * hz || time == 59 * hz)
                    assert(g.pitch == 0 && flight.pitchRate == 0);
                if (tick >= diveStart && tick < diveEnd)
                {
                    // 最大角を短く通過し、照準が下端の余白を離れてから噴射口が画面下へ抜ける
                    atPeak += g.pitch == -cap;
                    nearMargin += g.sight.screen.y >= .595f;
                    const float lastY = heights[heights.size() - 2];
                    if (cross60 < 0 && screenY >= .6f)
                    {
                        cross60 = tick;
                        assert(g.sight.screen.y < .54f);
                    }
                    if (cross75 < 0 && screenY >= .75f)
                    {
                        cross75 = tick;
                        assert(g.sight.screen.y < .46f);
                    }
                    if (cross60 >= 0 && cross75 < 0)
                        assert(screenY > lastY && screenY - lastY < .05f);
                    if (cap == 25.f && time == 46 * hz)
                    {
                        assert(screenY - heights[4 * hz - 1] > .14f);
                        assert(screenY - g.sight.screen.y > .3f && view.eye.y - pos.y > 5.9f);
                    }
                }
                if (time == 42 * hz)
                    assert(std::abs(g.y - 2.f) < .001f && command > -15.f && command < -12.f);
                if (time == 48 * hz)
                    assert(std::abs(g.y + 9.375f) < .001f && g.pitch < -12.f);
                if (tick + 1 >= diveEnd && time <= 55 * hz)
                {
                    // 下降角を変えても、下限では機首を止めたまま視点だけを上げる
                    assert(g.y == -10.f && g.pitch == -12.f && flight.pitchRate == 0.f);
                    assert(side > 0.f && screenY > .78f && screenY < .90f);
                    assert(view.eye.y - pos.y > 6.2f && view.eye.y - pos.y < 6.5f);
                    assert(screenY - g.sight.screen.y > .35f);
                }
                if (time == 72 * hz)
                    assert(g.pitch > 0.f && command > 15.f && flight.pitchRate < 0.f);
                if (time == 79 * hz)
                    assert(g.pitch < 0.f && command < -13.5f);
            }
            assert(atPeak > 0 && atPeak < .1f * hz && nearMargin < .36f * hz);
            assert(cross60 >= diveStart && cross75 > cross60);
            if (cap == 25.f)
                assert(cross75 - cross60 > .28f * hz && cross75 - cross60 < .42f * hz);
            const auto a = angles.begin(), h = heights.begin();
            // 移動中の噴射口の移動と、上下端での視線の収束を分ける
            const auto up = std::max_element(a, a + climbEnd);
            const auto down = std::min_element(a + diveStart, a + diveEnd);
            // 最高点の 0.1% 以内に入った最初のフレームで測り、保持中の丸め誤差を除外する
            assert(crossing > 0);
            const float top = *std::min_element(h + crossing, h + diveStart);
            const auto peak = std::find_if(h + crossing, h + climbEnd, [top](float y) { return y <= top + .001f; });
            // 浅い下降では上限からの切り返しにも極値があるため、最大角に達した後の噴射口を追う
            const auto bottom = std::max_element(h + 42 * hz / 10, h + diveEnd);
            const auto riseDelay = (peak - h) - crossing;
            const auto fallDelay = (bottom - h) - (down - a);
            assert(*up > 14.f * av::k_rad && *down < -.7f * cap * av::k_rad);
            assert(peak < h + climbEnd - 1 && riseDelay > .22f * hz && riseDelay < .32f * hz);
            for (int tick = climbEnd - 1; tick < 27 * hz / 10; ++tick)
                assert(heights[tick] <= top + .001f);
            for (int tick = 27 * hz / 10; tick < diveStart; ++tick)
                assert(heights[tick] >= heights[tick - 1] - .001f);
            assert(bottom == h + diveEnd - 1);
            assert(fallDelay > .7f * hz && fallDelay < .82f * hz);
            for (int tick = diveEnd; tick < 55 * hz / 10; ++tick)
                assert(heights[tick] >= heights[tick - 1] - .00001f);
            const float fall = heights[55 * hz / 10 - 1] - *bottom;
            assert(fall > .027f && fall < .032f);
        }
}

/// @brief 飛行範囲が広がる境界を下入力のまま通過しても機首が再度下を向かない
void check_continuous_dive()
{
    av::Session session;
    session.stage(1);
    session.page(Page::Fly);
    auto &g = session.g;
    g.y = av::Course::k_ceiling;
    Input down{};
    down.y = -1.f;
    for (int i = 0; i < 48; ++i)
        session.flight.move(g, down, session.course, 1.f / 60.f);
    assert(std::abs(g.y - 4.f) < .01f && g.pitch > -17.f);
    session.stage(2, true);
    for (int i = 0; i < 15; ++i)
    {
        const float previous = g.pitch;
        session.flight.move(g, down, session.course, 1.f / 60.f);
        assert(g.pitch >= previous - .01f && g.pitch < -12.f);
    }
}

/// @brief 減速中は入力を離せば停止し、反転時はすぐに通常速度で端から離れられることを確認する
void check_vertical_reversal()
{
    for (int hz : {30, 60, 120})
        for (float edge : {20.f, -10.f})
        {
            av::Game g;
            g.stage = 1;
            g.y = edge * .95f;
            const float input = std::copysign(.5f, edge);
            const float step = 20.f * input / hz;
            const float start = g.y;
            av::Flight::move_parallel(g, 0.f, input, 1.f / hz);
            const float stop = g.y;
            assert((stop - start) / step > 0.f && (stop - start) / step < .5f);
            av::Flight::move_parallel(g, 0.f, 0.f, 1.f / hz);
            assert(g.y == stop);
            av::Flight::move_parallel(g, 0.f, -input, 1.f / hz);
            assert(std::abs(g.y - (stop - step)) < .0001f);
        }
}

/// @brief 上下端での減速、機首の保持、停止後の視線の収束を全空域で確認する
void check_vertical_hold(float a_direction)
{
    for (int stage = 1; stage <= av::k_stageCount; ++stage)
        for (int hz : {30, 60, 120})
            for (int craft = 0; craft < 3; ++craft)
                for (float throttle : {-1.f, 0.f, 1.f})
                {
                    av::Session session;
                    session.stage(stage);
                    session.page(Page::Fly);
                    auto &g = session.g;
                    auto &flight = session.flight;
                    g.craft = craft;
                    // 海上戦線の発艦直後は甲板が下方にあるため、下降は空母を抜けた位置から試す
                    if (stage == 1 && a_direction < 0.f)
                        g.s = 500.f;
                    const float edge = a_direction > 0.f ? av::Course::k_ceiling : -av::Course::flight_limits(stage).y;
                    // 上端では視点が機体の下、下端では上に留まる
                    Input input{};
                    input.throttle = throttle;
                    input.y = a_direction;
                    bool reachedPeak = false;
                    const float speed = av::Course::flight_limits(stage).y / av::Flight::k_parallelTime;
                    const float duration = 1.25f * std::abs(edge) / speed;
                    float lastView = 0.f, lastSpeed = speed, arrivalView = 0.f, settledView = 0.f;
                    float arrivalY = 0.f, lastHeight = 0.f;
                    int arrival = -1;
                    for (int tick = 0; tick < 2 * hz; ++tick)
                    {
                        const float old = g.pitch;
                        const float oldY = g.y;
                        flight.move(g, input, session.course, 1.f / hz);
                        const float travelSpeed = (g.y - oldY) * a_direction * hz;
                        assert(travelSpeed >= 0 && travelSpeed <= lastSpeed + .001f);
                        if (std::abs(g.y) < .75f * std::abs(edge))
                            assert(std::abs(travelSpeed - speed) < .001f);
                        lastSpeed = travelSpeed;
                        const float pitch = g.pitch * a_direction;
                        assert(!g.terrainHit && std::abs(g.pitch - old) * hz <= 90.001f);
                        assert(g.pitch == flight.pitchCommand && pitch <= 25.f);
                        if (reachedPeak)
                            assert(pitch <= old * a_direction && pitch >= 12.f);
                        else
                            assert(pitch >= old * a_direction);
                        reachedPeak |= pitch == 25.f;
                        const float view = flight.view.pitch * a_direction;
                        if (std::abs(oldY) > .85f * std::abs(edge))
                            assert(view <= lastView + .00001f);
                        lastView = view;
                        if (g.y == edge)
                        {
                            assert(pitch == 12.f && flight.pitchRate == 0.f);
                            const auto pos = av::absolute(stage, {g.x, g.y, g.s});
                            const float height = flight.view.eye.y - pos.y;
                            if (a_direction > 0.f)
                                assert(std::abs(height + 5.303f) < .002f && height <= lastHeight + .001f);
                            else
                            {
                                assert(height > 5.9f && height < 6.7f);
                                assert(flight.view.project(pos).y - g.sight.screen.y > .16f);
                            }
                            lastHeight = height;
                            if (arrival < 0)
                            {
                                assert(std::abs((tick + 1.f) / hz - duration) < 1.f / hz + .0001f);
                                assert(travelSpeed < .1f * speed);
                                arrival = tick;
                                arrivalView = view;
                                arrivalY = flight.view.project(pos).y;
                            }
                            if (tick == arrival + std::lround(.35f * hz))
                            {
                                settledView = view;
                                // 上端では保持に移行済み。加減速による画角変化の分だけ移動を許す
                                const float shift = (arrivalY - flight.view.project(pos).y) * a_direction;
                                if (a_direction > 0.f)
                                    assert(std::abs(shift) < .008f);
                                else
                                    assert(shift > .015f && shift < .065f);
                                check_flight_view(session);
                            }
                        }
                    }
                    assert(reachedPeak && g.y == edge);
                    assert(-lastHeight * a_direction > 5.2f);
                    const float drift = arrivalView - lastView;
                    if (a_direction > 0.f)
                        assert(std::abs(drift) < .00001f && std::abs(lastView / av::k_rad - 12.6f) < .01f);
                    else
                    {
                        assert(drift > .5f * av::k_rad && drift < 2.f * av::k_rad);
                        const float residual = (settledView - lastView) / drift;
                        assert(residual > .025f && residual < .075f);
                    }
                    input.y = 0.f;
                    for (int tick = 0; tick < hz / 2; ++tick)
                    {
                        const float old = g.pitch;
                        flight.move(g, input, session.course, 1.f / hz);
                        assert((g.pitch - old) * a_direction <= 0.f && g.pitch * a_direction >= 0.f);
                    }
                    assert(g.pitch == 0.f && flight.view.pitch == 0.f);
                    check_flight_view(session);
                    flight.fixed_camera(g);
                    assert(flight.edgeOffset == 0.f && flight.edgeSpeed == 0.f);
                }
}

/// @brief 通常・反転・斜め入力で上下の端の保持角と解除後の水平復帰を確認する
void check_pitch_limits()
{
    for (int hz : {30, 60, 120})
        for (bool invert : {false, true})
            for (float y : {-1.f, -.5f, .5f, 1.f})
            {
                av::Session session;
                session.start_lesson();
                auto &g = session.g;
                g.settings.invert = invert;
                Input input{};
                input.ok = true;
                input.y = invert ? -y : y;
                const float limit = y > 0.f ? 20.f : -10.f;
                const float held = std::copysign(12.f, y);
                const auto advance = [&](int ticks)
                {
                    for (int i = 0; i < ticks; ++i)
                    {
                        const float old = g.pitch;
                        session.update(input, 1.f / hz);
                        check_flight_view(session);
                        assert(!g.terrainHit && g.lesson == av::LessonMode::Manual);
                        if (g.y == av::Course::k_ceiling)
                        {
                            const auto pos = av::absolute(g.stage, {g.x, g.y, g.s});
                            const auto eye = session.flight.view.eye;
                            assert(eye.y <= pos.y - 1.5f);
                            assert(av::dot(av::offset(eye, pos, -1.f), av::Flight::aircraft(g).up) < 0.f);
                        }
                        assert(std::abs(g.pitch - old) * hz <= 90.001f);
                    }
                };
                advance(5 * hz);
                assert(g.y == limit && std::abs(g.pitch - held) < .001f);
                input.y = 0.f;
                advance(hz / 5);
                assert(g.y == limit && g.pitch * held > 0.f && std::abs(g.pitch) < 2.f);
                advance(hz / 5);
                assert(g.pitch == 0 && session.flight.pitchRate == 0 && session.flight.view.pitch == 0.f);
                input.y = invert ? -y : y;
                input.x = 1.f;
                advance(hz / 2);
                assert(g.y == limit && std::abs(g.pitch - held) < .01f && g.bank < -10.f);
                input.y = -input.y;
                input.x = 0.f;
                advance(1);
                assert((limit - g.y) * y > 0 && g.pitch * held > 0 && std::abs(g.pitch) < 12.f);
                advance(hz / 3);
                assert(g.pitch * held < 0);
            }
}

/// @brief 残り 1 m の再入力で最大角へ跳ねず、入力反転時に直前の角速度を保持する
void check_short_pitch()
{
    for (int hz : {30, 60, 120})
        for (float sign : {-1.f, 1.f})
        {
            av::Session session;
            session.start_lesson();
            auto &g = session.g;
            auto &flight = session.flight;
            Input input{};
            input.y = sign;
            const float limit = sign > 0 ? 20.f : -10.f;
            g.y = limit - sign;
            for (int tick = 0; tick < hz / 2; ++tick)
            {
                const float old = g.pitch;
                flight.move(g, input, session.course, 1.f / hz);
                assert(std::abs(g.pitch - old) * hz <= 90.001f && std::abs(g.pitch) < 12.01f);
                if (tick == 0)
                    assert(sign * g.pitch > 0 && sign * g.pitch < 2.f);
            }
            assert(g.y == limit && std::abs(flight.pitchCommand - sign * 12.f) < .01f);
            assert(std::abs(g.pitch - sign * 12.f) < .1f);
            flight = {};
            g.y = g.pitch = 0.f;
            flight.move(g, input, session.course, .1f);
            const float old = g.pitch;
            input.y = -sign;
            flight.move(g, input, session.course, 1.f / 240);
            assert(sign * (g.pitch - old) > 0.f && sign * flight.pitchRate > 0.f);
            input.y = 0.f;
            flight.move(g, input, session.course, .6f);
            assert(g.pitch == 0 && flight.pitchRate == 0);
        }
}

/// @brief 撮影時の機体位置、固定視点と各曲線の代表角を確認する
void check_pitch_replays()
{
    constexpr float k_maxAngle = 25.f;
    constexpr float k_quarter[] = {.5f, .5f, .6875f, .3125f};
    constexpr float k_eighth[] = {.15625f, .103515625f, .26171875f, .05078125f};
    constexpr float k_sixteenth[] = {.04296875f, .0160522461f, .0788574219f, .0070800781f};
    for (int curve = 1; curve <= 4; ++curve)
    {
        av::Session session;
        session.stage(1);
        session.page(Page::Fly);
        auto &g = session.g;
        g.s = 500;
        session.combat.seek(g);
        for (int tick = 0; tick < 600; ++tick)
        {
            const float previous = g.pitch;
            av::advance_pitch_replay(session, curve, tick);
            check_flight_view(session);
            assert(session.flight.view.pitch == 0.f && session.flight.heightLag == 0.f);
            assert(g.fov == 76.f);
            // 撮影中は機体の外接箱が画面からはみ出さないことを全姿勢で確認する
            const auto body = av::Flight::aircraft(g);
            const auto center = av::absolute(g.stage, {g.x, g.y, g.s});
            for (float y : {-1.4f, 1.4f})
                for (float z : {-6.f, 6.f})
                    for (float side : {-1.f, 1.f})
                    {
                        const auto corner = av::JetMounts::point(center, body, {3.985f, y, z}, side);
                        const auto p = session.flight.view.project(corner);
                        assert(p.depth > 0 && p.x > 0 && p.x < 1 && p.y > 0 && p.y < 1);
                    }
            // 中央から 15 m までは 20 m/s、その後は 0.5 秒かけて等減速し 20 m で停止する
            const int step = std::clamp(tick + 1 - 180, 0, 300);
            const float remaining = (300 - step) / 120.f;
            const float height = step <= 180 ? step / 12.f : 20.f - 5.f * remaining * remaining;
            assert(!g.terrainHit && g.bank == 0 && g.x == 0);
            assert(std::abs(g.y - height) < .0001f);
            assert(step <= 120 ? g.pitch >= previous : g.pitch <= previous);
            if (step == 0 || step == 300)
                assert(std::abs(g.pitch) < .0001f);
            if (step == 120)
                assert(std::abs(g.pitch - k_maxAngle) < .0001f);
            if (step == 30)
                assert(std::abs(g.pitch / k_maxAngle - k_eighth[curve - 1]) < .0001f);
            if (step == 240)
                assert(std::abs(g.pitch / k_maxAngle - k_sixteenth[curve - 1]) < .0001f);
            if (step == 60 || step == 180)
                assert(std::abs(g.pitch / k_maxAngle - k_quarter[curve - 1]) < .0001f);
        }
    }
}

/// @brief 加速に伴う噴射と平行移動で生まれる左右の航跡を検査し、空域間に筋が残らないことを確認する
void check_flight_effects()
{
    for (int hz : {30, 60, 120})
        for (int craft = 0; craft < 3; ++craft)
        {
            av::Game g;
            av::Course course;
            av::Flight flight;
            av::FlightEffects effects;
            g.stage = 1;
            g.length = av::k_length[g.stage];
            g.page = Page::Fly;
            g.craft = craft;
            g.speed = 65;
            const auto brake = av::JetFlame::from(g);
            g.speed = av::k_top[craft];
            const auto boost = av::JetFlame::from(g);
            g.speed = av::k_cruise;
            const auto cruise = av::JetFlame::from(g);
            assert(boost.length > cruise.length && cruise.length > brake.length && boost.width > brake.width);
            int lines = 0, lights = 0;
            const auto draw = [&]()
            {
                lines = lights = 0;
                effects.draw(g, flight, [&](const av::MenuElement &element)
                {
                    assert(element.alpha > 0 && element.alpha <= 1);
                    for (int i = 0; i < element.count; ++i)
                        assert(std::isfinite(element.points[i].x + element.points[i].y));
                    if (element.count == 2)
                        ++lines;
                    else
                        ++lights;
                });
            };
            const float dt = 1.f / hz;
            flight.move(g, {}, course, dt);
            draw();
            assert(!lines && lights > 0);
            g.speed = av::k_top[craft];
            draw();
            assert(lines > 0 && lights > 0);
            g.speed = av::k_cruise;
            Input input{};
            input.x = 1;
            for (int tick = 0; tick < hz / 3; ++tick)
            {
                flight.move(g, input, course, dt);
                draw();
            }
            assert(lines >= 20 && lights > 0);
            g.stage = 2;
            draw();
            assert(!lines);
            g.page = Page::Respawn;
            draw();
            assert(!lines && !lights);
        }
}

/// @brief 翼端と尾部が画面に収まることを確認し、翼幅の投影長を基準画面の画素で返す
float projected_span(const av::Game &a_game, const av::View &a_view)
{
    const auto body = av::Flight::aircraft(a_game);
    const auto center = av::absolute(a_game.stage, {a_game.x, a_game.y, a_game.s});
    const auto left = a_view.project(av::offset(center, body.right, -3.985f));
    const auto right = a_view.project(av::offset(center, body.right, 3.985f));
    const auto tail = a_view.project(av::offset(av::offset(center, body.forward, -6), body.up, -1.4f));
    for (auto p : {left, right, tail})
        assert(p.depth > 0 && p.x > 0 && p.x < 1 && p.y > 0 && p.y < 1);
    const auto mounts = av::JetMounts::for_craft(a_game.craft);
    for (float side : {-1.f, 1.f})
        for (auto local : {mounts.tip, mounts.nozzle, av::V{0.f, 1.f, 6.f}})
        {
            const auto p = a_view.project(av::JetMounts::point(center, body, local, side));
            assert(p.depth > 0 && p.x > 0 && p.x < 1 && p.y > .05f && p.y < .95f);
        }
    return std::hypot((left.x - right.x) * 960, (left.y - right.y) * 540);
}

/// @brief 加減速時の画角と反転操作中の画面内の余裕を検査する
void check_camera_framing()
{
    for (int hz : {30, 60, 120})
        for (int craft = 0; craft < 3; ++craft)
            for (const auto axis :
                 {av::V{}, av::V{1, 0, 0}, av::V{0, 1, 0}, av::V{0, -1, 0}, av::V{-1, -1, 0}, av::V{1, 1, 0}})
            {
                av::Game g;
                av::Flight flight;
                av::Course course;
                g.stage = 4;
                g.length = av::k_length[g.stage];
                g.craft = craft;
                const float dt = 1.f / hz;
                flight.fixed_camera(g);
                const float cruise = projected_span(g, flight.view);
                assert(cruise > 286 && cruise < 290);
                Input in{};
                in.x = axis.x;
                in.y = axis.y;
                for (float throttle : {1.f, -1.f, 0.f})
                {
                    in.throttle = throttle;
                    for (int tick = 0; tick < 2 * hz; ++tick)
                    {
                        flight.move(g, in, course, dt);
                        const float span = projected_span(g, flight.view);
                        // 視点の高低差による奥行きの増分を除いて、従来の投影幅も確認する
                        const auto pos = av::absolute(g.stage, {g.x, g.y, g.s});
                        const float adjusted = span * flight.view.project(pos).depth / av::Flight::k_cruiseArm;
                        // 横から見た左右の主翼は奥行きが違うため、投影幅に最大 3% の差を許容する
                        const float factor = axis.x == 0.f ? 1.f : 1.03f;
                        assert(span > 210 && span < 317 * factor && adjusted > 232 / factor && adjusted < 317 * factor);
                        assert(std::abs(flight.view.roll) <= av::Flight::k_maxRoll * av::k_rad);
                        if (axis.x == 0.f)
                            assert(flight.view.roll == 0.f && flight.view.yaw == 0.f);
                        assert(std::abs(flight.view.pitch) < 21.f * av::k_rad);
                    }
                    in.x *= -1;
                    in.y *= -1;
                    const float fov = throttle > 0 ? 68.f : throttle < 0 ? 54.f : 58.f;
                    assert(std::abs(g.fov - fov) < .5f);
                }
            }
}

/// @brief 狭い画角で斜めに切り返し、上昇中の尾部と下降中の照準の両方に余白が残るか検査する
void check_reversal_framing()
{
    for (int stage : {2, 4, 6})
        for (int hz : {30, 60, 120})
            for (int craft = 0; craft < 3; ++craft)
            {
                av::Session s;
                s.stage(stage);
                s.page(Page::Fly);
                s.g.craft = craft;
                Input in{};
                in.throttle = -1.f;
                for (const auto axis : {av::V{0, 1, 0}, av::V{0, -1, 0}, av::V{1, 1, 0}, av::V{0, -.5f, 0},
                                        av::V{0, .5f, 0}, av::V{-1, -1, 0}})
                {
                    in.x = axis.x;
                    in.y = axis.y;
                    for (int tick = 0; tick < hz; ++tick)
                    {
                        const float old = s.flight.view.pitch;
                        s.flight.move(s.g, in, s.course, 1.f / hz);
                        check_flight_view(s);
                        projected_span(s.g, s.flight.view);
                        assert(std::abs(s.flight.view.pitch - old) * hz < 120.f * av::k_rad);
                    }
                }
            }
}

/// @brief 直進中は地形の曲がりだけで機体が傾かないことと、無操作では障害物に当たることを検査
void check_manual_flight()
{
    for (int stage = 1; stage <= av::k_stageCount; ++stage)
    {
        av::Game g;
        g.stage = stage;
        g.length = av::k_length[stage];
        av::Flight flight;
        av::Course course;
        for (int distance = 0; distance <= g.length; distance += 10)
        {
            g.s = static_cast<float>(distance);
            flight.fixed_camera(g);
            const auto pos = av::absolute(stage, {0, 0, g.s});
            assert(pos.x == 0 && pos.y == av::k_railHeight && pos.s == g.s);
            assert(flight.view.yaw == 0 && flight.view.roll == 0 && flight.view.pitch == 0);
        }
        const auto &gaps = av::Expedition::k_passages[stage];
        g.s = stage == 2 ? 1300.f : stage == 3 ? 2210.f : stage == 6 ? 9550.f : gaps[0].s - 330;
        for (int tick = 0; tick < 240; ++tick)
        {
            flight.move(g, {}, course, 1.f / 60);
            if (g.terrainHit)
                break;
            assert(g.x == 0 && g.y == 0 && g.bank == 0 && flight.view.yaw == 0);
        }
        assert(g.terrainHit && g.terrainDamage > 0);

        for (int craft = 0; craft < 3; ++craft)
            for (int hz : {30, 60, 120})
            {
                course.reset();
                flight = {};
                g = {};
                g.stage = stage;
                g.length = av::k_length[stage];
                g.craft = craft;
                g.speed = av::k_top[craft];
                float width = 0, height = 0;
                while (g.s < g.length)
                {
                    const auto gap = av::Course::bypass(stage, g.s);
                    Input input{};
                    input.throttle = 1;
                    av::Flight::steer(input, g, gap, 1.f / hz);
                    flight.move(g, input, course, 1.f / hz);
                    if (g.terrainHit)
                        std::printf("manual hit %d %d %d %.2f %.2f %.2f\n", stage, craft, hz, g.x, g.y, g.s);
                    assert(!g.terrainHit && std::abs(g.bank) <= av::Flight::k_maxBank + .001f && g.roll == 0);
                    assert(std::abs(flight.view.roll) <= av::Flight::k_maxRoll * av::k_rad && std::abs(g.yaw) <= 18.001f);
                    assert(std::abs(flight.view.pitch) < 21.f * av::k_rad);
                    width = std::max(width, std::abs(g.x));
                    height = std::max(height, std::abs(g.y));
                }
                if (gaps[0].y || gaps[1].y)
                    assert(height > 5);
                if (!gaps[0].y || !gaps[1].y)
                    assert(width > 5);
            }
    }
}

/// @brief 全機種で岩柱と岩門を避け、加速してエースを撃破しても残光誘導へ入れることを検査
void check_canyon_flight()
{
    for (int craft = 0; craft < 3; ++craft)
        for (int hz : {30, 60, 120})
        {
            av::Session session;
            auto &g = session.g;
            g.practice = true;
            g.craft = craft;
            session.begin();
            session.page(Page::Fly);
            g.s = 5260;
            session.combat.seek(g);
            int step = 0;
            while (g.page == Page::Fly && g.s < 11400 && ++step < hz * 75)
            {
                const auto gap = av::Course::bypass(g.stage, g.s);
                Input in{};
                in.throttle = 1;
                av::Flight::steer(in, g, gap, 1.f / hz);
                in.gun = step > 1;
                in.missile = step % (hz / 3) == 0;
                session.update(in, 1.f / hz);
                check_flight_view(session);
                assert(!g.terrainHit);
            }
            assert(g.s >= 11400 && g.pursuit == 2 && g.lives == 3);
        }
}

/// @brief 最高速で回避指示に従ったとき、各機体が全開口を通りカメラも追従できることを検査する
void check_base_flight()
{
    for (int craft = 0; craft < 3; ++craft)
    {
        for (int hz : {30, 60, 120})
        {
            av::Game g;
            av::Course course;
            av::Flight flight;
            g.craft = craft;
            g.stage = 6;
            g.s = 3100;
            g.length = av::k_length[6];
            g.speed = av::k_top[craft];
            const float dt = 1.f / hz;
            float left = 0, right = 0, dive = 0, climb = 0;
            while (g.s < 11600)
            {
                const auto gap = av::Course::bypass(6, g.s);
                Input input{};
                input.throttle = 1;
                av::Flight::steer(input, g, gap, 1.f / hz);
                flight.move(g, input, course, dt);
                const auto center = flight.view.project(av::absolute(g.stage, {g.x, g.y, g.s}));
                assert(!g.terrainHit && center.depth > 11.f && center.depth < 18.f && center.y > .2f && center.y < .82f);
                assert(std::abs(g.s - flight.view.eye.s - av::Flight::k_cruiseArm) < .01f);
                left = std::min(left, g.x);
                right = std::max(right, g.x);
                dive = std::min(dive, g.y);
                climb = std::max(climb, g.y);
            }
            assert(left < -5 && right > 5 && dive < -5 && climb > 5);
        }
    }
}

/// @brief 閃航中の回避と視点、境界を越えた距離が次の面に引き継がれる
void check_handoff()
{
    using Plan = av::ScenePlan;
    for (int stage : {4, 6})
    {
        av::Session s;
        auto &g = s.g;
        s.stage(stage);
        s.page(Page::Fly);
        g.s = g.length - 3300;
        const int next = stage == 4 ? 6 : 8;
        assert(Plan(g).wanted[Plan::area(next)] && !Plan(g).required[Plan::area(next)]);
        g.s = g.length - .25f;
        s.combat.seek(g);
        g.speed = 135;
        g.hp = 45;
        g.x = 2;
        g.y = 1;
        g.gauge = 80;
        g.special = true;
        g.world = 20;
        s.flight.fixed_camera(g);
        auto eye = s.flight.view.eye;
        Input in{};
        in.x = .6f;
        in.rightRoll = true;
        in.throttle = 1;
        s.update(in, 1.f / 60);
        assert(g.stage == next && g.page == Page::Fly && g.s > .4f && g.s < .5f);
        assert(g.special && g.gauge < 80 && g.speed > 135 && g.world > 20 && g.hp == 70);
        assert(s.flight.spin > 0 && g.x > 2 && std::abs(g.y - 1) < .001f);
        check_flight_view(s);
        assert(s.flight.view.eye.x > eye.x && s.flight.view.eye.x < g.x && s.flight.view.eye.y == eye.y);
        assert(s.flight.view.roll < 0 && g.yaw > 0);
        assert(std::abs(s.flight.view.eye.s + av::k_length[stage] - eye.s - .68f) < .01f);
        assert(g.stageBaseline == g.points && g.points >= 2000 && g.successes == 0);
        assert(Plan(g).wanted[Plan::area(stage)] == (stage == 6));
        g.s = 405;
        assert(!Plan(g).wanted[Plan::area(stage)]);
    }

    // 上昇途中の連続遷移では追従の速度と角度を保ち、単独開始では両方を初期化する
    av::Session s;
    auto &f = s.flight;
    s.stage(1);
    s.page(Page::Fly);
    Input up{};
    up.y = 1.f;
    for (int i = 0; i < 15; ++i)
        f.move(s.g, up, s.course, 1.f / 60);
    const auto before = f;
    assert(before.heightLag > 0.f && before.followSpeed > 0.f && before.view.pitch > 0.f);
    s.stage(2, true);
    assert(f.heightLag == before.heightLag && f.followSpeed == before.followSpeed);
    assert(f.cameraLag == before.cameraLag);
    assert(f.followPitch == before.followPitch && f.previousPitchTarget == before.previousPitchTarget);
    assert(std::abs(s.g.sight.screen.y - .5f) > .01f);
    assert(f.view.eye.y == before.view.eye.y && f.view.pitch == before.view.pitch);
    check_flight_view(s);
    s.stage(2);
    assert(f.heightLag == 0.f && f.followSpeed == 0.f && f.cameraLag == 0.f && f.view.pitch == 0.f);
    assert(f.followPitch == 0.f && f.previousPitchTarget == 0.f);
}

/// @brief 先読みと必須シーンを区別し、分岐確定まで両方の候補を保持する
void check_streaming()
{
    using Plan = av::ScenePlan;
    av::Game g;
    assert(Plan(g).required[Plan::k_title] && Plan(g).wanted[Plan::k_carrier]);
    g.page = Page::Select;
    assert(Plan(g).wanted[Plan::area(1)] && !Plan(g).required[Plan::area(1)]);
    g.page = Page::Launch;
    g.stage = 1;
    assert(Plan(g).required[Plan::area(1)] && Plan(g).required[Plan::k_carrier]);
    for (int n = 1; n <= av::k_stageCount; ++n)
    {
        g.page = Page::Fly;
        g.stage = n;
        g.length = av::k_length[n];
        g.s = 500;
        Plan active(g);
        assert(active.current == Plan::area(n) && !active.wanted[Plan::k_carrier]);
        assert(std::count(active.wanted.begin(), active.wanted.end(), true) == 1);
        g.s = g.length - 100;
        Plan last(g);
        if (n == 2)
        {
            assert(last.wanted[Plan::area(3)] && last.wanted[Plan::area(4)]);
            g.page = Page::Pause;
            assert(Plan(g).wanted == last.wanted);
        }
        else if (n == 8 || n == 14)
        {
            for (int i = 1; i <= 3; ++i)
                assert(last.wanted[Plan::area(n + i)]);
        }
        else if (n != 7)
            assert(last.wanted[Plan::area(g.next_flight())]);
    }
    g.practice = true;
    g.page = Page::Select;
    assert(Plan(g).wanted[Plan::area(2)]);
}

/// @brief 3回それぞれ独立に進路を入力して本線全8通りを通常プレイと同じ操作で飛ぶ
void mixed_routes()
{
    for (int mask = 0; mask < 8; ++mask)
    {
        Pilot p;
        const auto &g = p.g;
        p.start(mask % 3);
        std::array<int, 3> expected{1 + (mask & 1), 1 + ((mask >> 1) & 1), 1 + ((mask >> 2) & 1)};
        int count = 0;
        while (g.page == Page::Fly)
        {
            assert(++count <= 15);
            const int index = g.branch_index();
            p.manual = index < 0 ? 0 : expected[index];
            const int stage = g.stage;
            if (stage == 3 || stage == 4)
                assert(stage == 2 + expected[0]);
            if (stage == 10 || stage == 11)
                assert(stage == 9 + expected[1]);
            if (stage == 16 || stage == 17)
                assert(stage == 15 + expected[2]);
            p.clear(false, false);
        }
        assert(g.page == Page::Grade && g.bossKilled && g.choices == expected);
        assert(count == 15 && g.visitedS1 && g.visitedS2);
        assert(g.supplyCut && g.radarIntel && g.guidedCount == 13 && g.successes == 15);
        p.await_page(Page::Ending, 245);
        assert(g.ending() == 0);
        std::printf("route %d%d%d cleared=%d successes=%d guided=%d rank=%d ending=%d\n", g.choices[0], g.choices[1],
                    g.choices[2], count, g.successes, g.guidedCount, g.rank, g.ending());
    }
}

/// @brief 作戦、分岐、敗北、練習を画面操作から検証する
int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    for (int craft = 0; craft < 3; ++craft)
    {
        campaign(craft, 1, craft == 0, craft == 2);
        campaign(craft, 2, craft == 0, craft == 0);
    }
    campaign(2, 1, false, false, true);
    mixed_routes();
    check_shared_flight();
    check_aircraft_bank();
    check_ocean_turn();
    check_aircraft_pitch();
    check_continuous_dive();
    check_vertical_reversal();
    check_vertical_hold(1.f);
    check_vertical_hold(-1.f);
    check_pitch_limits();
    check_short_pitch();
    check_pitch_replays();
    check_flight_effects();
    check_camera_framing();
    check_reversal_framing();
    check_manual_flight();
    check_canyon_flight();
    check_base_flight();
    check_handoff();
    check_streaming();
    guidance_points();
    canyon_timing();
    practice_retry();
    game_over();
    menu_navigation();
    check_flight_lesson();
    debug_stages();
    frame_limits();
    display_options();
    special_and_skip();
    return 0;
}
