#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>

#include "../Assets/Source/Native/FlightEffects.h"
#include "../Assets/Source/Native/ScenePlan.h"
#include "../Assets/Source/Native/Session.h"

namespace
{
using av::Input;
using av::Page;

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
        if (g.stage >= 8 && !gap.s && !rings)
        {
            const av::Enemy *targetEnemy = nullptr;
            for (const auto &e : g.enemies)
            {
                if (!e.visible || e.shielded || e.kind == av::Kind::Ally || e.p.s <= g.s)
                    continue;
                if (!targetEnemy || (targetEnemy->locked && !e.locked) ||
                    (targetEnemy->locked == e.locked && e.p.s < targetEnemy->p.s))
                    targetEnemy = &e;
            }
            if (targetEnemy)
            {
                av::Flight::aim_at(in, g, targetEnemy->screen.x, targetEnemy->screen.y, k_frame);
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

/// @brief 海上の基本操縦で、照準と機体がすれ違う時刻、左右旋回、手動への移行を検査する
void check_flight_lesson()
{
    for (int hz : {30, 60, 120})
    {
        av::Session session;
        auto &g = session.g;
        const float dt = 1.f / hz;
        session.stage_select(1);
        Input play{};
        play.special = true;
        session.update(play, dt);
        assert(g.lesson == av::LessonMode::Demo && g.page == Page::Fly && g.stage == 1);
        const auto &view = session.flight.view;
        for (int tick = 1; tick <= 11 * hz; ++tick)
        {
            session.update({}, dt);
            const auto center = av::absolute(1, {g.x, g.y, g.s});
            const auto body = av::Flight::aircraft(g);
            const auto tail = view.project(av::offset(center, body.forward, -5.54f));
            const auto aim = view.project(av::offset(center, body.forward, 600.f / body.forward.s));
            assert(std::abs(aim.x - g.sight.screen.x) < .0001f && std::abs(aim.y - g.sight.screen.y) < .0001f);
            assert(g.enemies.empty() && g.shots.empty() && !session.insert && !session.save);
            if (tick == 24 * hz / 10)
                assert(g.sight.screen.y < .43f && tail.y > .55f);
            if (tick == 32 * hz / 10)
                assert(tail.y < .41f && g.sight.screen.y > .49f && view.pitch > .18f);
            if (tick == 5 * hz)
                assert(tail.y > .75f && g.sight.screen.y < .4f && view.pitch < -.16f);
            if (tick == 66 * hz / 10)
                assert(tail.x > .61f && view.roll < -.8f);
            if (tick == 87 * hz / 10)
                assert(tail.x < .39f && view.roll > .8f);

            // 左右の初動で照準が先に出て、切り返した後は中央を少しだけ通り過ぎる
            assert(std::abs(aim.x - .5f) <= .1341f && aim.y > .15f && aim.y < .75f);
            if (tick == 6 * hz)
                assert(aim.x > .59f && aim.x < .61f);
            if (tick == 82 * hz / 10)
                assert(aim.x > .38f && aim.x < .4f);
            if (tick == 72 * hz / 10)
                assert(aim.x > .485f && aim.x < .495f);
            if (tick == 94 * hz / 10)
                assert(aim.x > .505f && aim.x < .515f);
            if (tick == 7 * hz || tick == 91 * hz / 10)
                assert(aim.y > .465f && aim.y < .495f);
            if (tick == 105 * hz / 10)
                assert(std::abs(aim.x - .5f) < .001f && std::abs(aim.y - .445f) < .001f);

            // 照準が中央付近に戻っても、噴射口の中点は上昇・下降した側に残る
            const auto nozzle = av::JetMounts::for_craft(g.craft).nozzle;
            const auto left = view.project(av::JetMounts::point(center, body, nozzle, -1.f));
            const auto right = view.project(av::JetMounts::point(center, body, nozzle, 1.f));
            const float exhaustY = (left.y + right.y) * .5f;
            if (tick == 38 * hz / 10)
                assert(exhaustY < .52f && std::abs(aim.y - .445f) < .03f);
            if (tick == 54 * hz / 10)
                assert(exhaustY > .82f && exhaustY < .91f && std::abs(aim.y - .445f) < .04f);
            if (tick == 67 * hz / 10 || tick == 89 * hz / 10)
                assert(exhaustY > .45f && exhaustY < (tick < 8 * hz ? .59f : .54f));
            if (tick == 7 * hz || tick == 91 * hz / 10)
            {
                // 水平線に旋回が残り、機体はそれより小さな角度で切り返す
                const float direction = tick == 7 * hz ? -1.f : 1.f;
                const float bank = std::atan2(right.y - left.y, (right.x - left.x) * av::k_aspect);
                assert(view.roll * direction > 25.f * av::k_rad && view.roll * direction < 37.f * av::k_rad);
                assert(bank * direction > 11.f * av::k_rad && bank * direction < 19.f * av::k_rad);
            }
        }
        assert(g.lesson == av::LessonMode::Manual && std::abs(g.x) < .05f && std::abs(g.y) < .05f);
        Input input{};
        input.x = 1;
        input.y = 1;
        g.settings.invert = true;
        g.settings.bank = false;
        for (int i = 0; i < hz; ++i)
            session.update(input, dt);
        assert(g.x > 15 && g.y < -6 && view.roll == 0);
        session.update(play, dt);
        assert(g.lesson == av::LessonMode::Demo && g.elapsed == 0 && g.x == 0 && g.y == 0);
        assert(std::abs(g.aimX - .5f) < .0001f && std::abs(g.aimY - .445f) < .0001f);
        input = {};
        input.ok = true;
        session.update(input, dt);
        assert(g.lesson == av::LessonMode::Manual);

        // 手動で途中まで切り返して離す。慣性が消えても移動先を維持する
        input = {};
        input.x = 1.f;
        for (int i = 0; i < 4 * hz / 10; ++i)
            session.update(input, dt);
        input.x = -1.f;
        for (int i = 0; i < 2 * hz / 10; ++i)
            session.update(input, dt);
        for (int i = 0; i < 2 * hz; ++i)
            session.update({}, dt);
        assert(g.aimX > .57f && g.aimX < .59f && g.x > 0 && view.roll == 0);
        const float held = g.aimX;
        for (int i = 0; i < hz; ++i)
            session.update({}, dt);
        assert(std::abs(held - g.aimX) < .0005f);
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
        for (int i = 0; i < 4; ++i)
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
        for (int i = 0; i < 6; ++i)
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

/// @brief タップ、切り返し、可動端での停止と異なる実時間刻みでの停止距離を検査する
void check_reticle_braking()
{
    using Axis = av::Flight::ReticleAxis;
    constexpr float rate = av::Flight::k_rateX;
    constexpr auto range = av::Flight::k_horizontal;
    for (int hz : {30, 60, 120, 144})
    {
        Axis axis;
        const float dt = 1.f / hz;
        float x = .5f;
        for (int i = 0; i < hz / 3; ++i)
            x = axis.advance(x, rate, range, dt);
        const float release = x;
        float delta = rate * dt;
        for (int i = 0; i < hz; ++i)
        {
            const float next = axis.advance(x, 0, range, dt);
            assert(next >= x && next - x <= delta + 1.e-7f);
            if (i == 0)
                assert(next > x && next - x < delta);
            delta = next - x;
            x = next;
        }
        assert(std::abs(x - release - .012f) < 1.e-6f);
        assert(axis.advance(x, 0, range, dt) == x);

        Axis tap;
        const float end = tap.advance(.5f, rate, range, dt);
        const float stop = tap.advance(end, 0, range, .2f);
        assert(std::abs(stop - end - rate * dt / 3) < 1.e-6f);
    }
    // 速度を落とす後半 50 ms にも水平約 2.52 px 分を残す
    Axis coast;
    const float start = coast.advance(.5f, rate, range, .1f);
    const float midway = coast.advance(start, 0, range, .05f);
    assert(std::abs((midway - start) * 960 - 9.f) < .001f);
    const float stop = coast.advance(midway, 0, range, .05f);
    assert(std::abs((stop - midway) * 960 - 2.52f) < .001f);
    // 制動中に同方向へ短く押し直しても前回の長押し時間は使わない
    coast.advance(start, rate, range, .1f);
    coast.advance(start, 0, range, .01f);
    const float tap = coast.advance(start, rate, range, .01f);
    assert(std::abs(coast.advance(tap, 0, range, .1f) - tap - rate * .01f / 3) < 1.e-6f);

    Axis axis;
    float x = axis.advance(.5f, rate, range, .1f);
    x = axis.advance(x, 0, range, .02f);
    assert(axis.advance(x, 0, range, 0) == x);
    const float reversed = axis.advance(x, -rate, range, .01f);
    assert(std::abs(reversed - (x - rate * .01f)) < 1.e-6f);
    x = axis.advance(.64f, rate, range, .1f);
    x = axis.advance(x, 0, range, .08f);
    assert(x == range.max && axis.speed == 0 && axis.remaining == 0);
}

/// @brief 斜め入力を離すと減速して止まり、その位置へ自機が追いつくことを検査する
void check_reticle_flight()
{
    for (int hz : {30, 60, 120})
        for (bool invert : {false, true})
        {
            av::Game g;
            av::Flight flight;
            av::Course course;
            g.stage = 4;
            g.length = av::k_length[4];
            g.settings.invert = invert;
            const float dt = 1.f / hz;
            Input input{};
            input.x = .8f;
            input.y = .6f;
            for (int i = 0; i < hz / 5; ++i)
                flight.move(g, input, course, dt, dt);
            const float sign = invert ? -1.f : 1.f;
            const float rangeY = invert ? .22f : .34f;
            assert(std::abs(g.aimX - .5576f) < .0001f && std::abs(g.aimY - (.5f - sign * .092f)) < .0001f);
            assert(g.x > 0 && g.x < 22 * .32f && g.y * sign > 0 && g.y * sign < 10 * .092f / rangeY);
            const float before = g.x;
            for (int i = 0; i < hz / 10; ++i)
            {
                const float lastX = g.aimX, lastY = g.aimY;
                flight.move(g, {}, course, dt, dt);
                assert(g.aimX > lastX && (lastY - g.aimY) * sign > 0);
            }
            const float x = g.aimX, y = g.aimY;
            const float fraction = .32f * (1 + 1.f / 6);
            assert(std::abs(x - (.5f + .18f * fraction)) < .00001f);
            const float travelY = .092f * (1 + 1.f / 6);
            assert(std::abs(y - (.5f - sign * travelY)) < .00001f);
            const float targetX = 22 * fraction, targetY = 10 * travelY / rangeY;
            for (int i = 0; i < hz * 2; ++i)
            {
                flight.move(g, {}, course, dt, dt);
                assert(g.aimX == x && g.aimY == y);
            }
            assert(g.bank == 0 && g.x > before && std::abs(g.x - targetX) < .001f);
            assert(std::abs(g.y * sign - targetY) < .001f);
            const auto pos = flight.view.project(av::absolute(g.stage, {g.x, g.y, g.s}));
            assert(std::abs(pos.x - x) < .001f && pos.y > y);

            input = {};
            input.rightRoll = true;
            flight.move(g, input, course, dt, dt);
            for (int i = 0; i < 2 * hz; ++i)
                flight.move(g, {}, course, dt, dt);
            assert(g.aimX == x && g.aimY == y && std::abs(g.x - targetX) < .001f && !g.roll);

            // 端で押し続けても入力を溜めず、反対入力の初回から照準を動かす
            input = {};
            input.x = -1;
            for (int i = 0; i < hz * 2; ++i)
                flight.move(g, input, course, dt, dt);
            assert(g.aimX == .5f - av::Flight::k_rangeX && g.aimY == y);
            for (int i = 0; i < hz; ++i)
                flight.move(g, {}, course, dt, dt);
            const auto edge = flight.view.project(av::absolute(g.stage, {g.x, g.y, g.s}));
            assert(std::abs(edge.x - g.sight.screen.x) * 1920 < .1f);
            input.x = 1;
            flight.move(g, input, course, dt, dt);
            assert(g.aimX > .5f - av::Flight::k_rangeX && g.aimY == y);

            // 下端での停止後に視野が狭い減速時でも尾部が画面に残る
            input = {};
            input.y = -sign;
            input.throttle = -1;
            for (int i = 0; i < 3 * hz; ++i)
                flight.move(g, input, course, dt, dt);
            const auto tail = flight.view.project(av::absolute(g.stage, {g.x, g.y - 1.4f, g.s - 6}));
            assert(g.aimY == .72f && g.y < -9.99f);
            assert(tail.y < 1 && tail.y > g.sight.screen.y && tail.x > 0 && tail.x < 1);
        }

    av::Session session;
    session.stage(4);
    session.page(Page::Fly);
    Input input{};
    input.x = 1;
    session.update(input, .016f);
    const float held = session.g.aimX;
    input.pause = true;
    session.update(input, .016f);
    session.update({}, .016f);
    assert(session.g.page == Page::Pause && held > .5f && session.g.aimX == held);
    session.begin(true);
    assert(session.g.aimX == .5f && session.g.aimY == .5f && session.g.x == 0 && session.g.y == 0);
}

/// @brief 上下端の保持と即時反転、最大入力での0.30秒間の移動量を検査する
void check_vertical_reticle()
{
    for (int hz : {30, 60, 120})
        for (bool invert : {false, true})
        {
            av::Game g;
            av::Flight flight;
            av::Course course;
            g.stage = 1;
            g.length = av::k_length[g.stage];
            g.settings.invert = invert;
            const float dt = 1.f / hz;
            const auto drive = [&](float y, int ticks)
            {
                Input input{};
                input.y = invert ? -y : y;
                for (int tick = 0; tick < ticks; ++tick)
                {
                    flight.move(g, input, course, dt, dt);
                    assert(g.aimX == .5f && g.aimY >= .16f && g.aimY <= .72f);
                    const float range = av::Flight::vertical_range(.5f - g.aimY);
                    assert(std::abs(av::Flight::control_axis(g.sight.screen.y, range) - g.aimY) < .00001f);
                }
            };
            drive(1, hz);
            assert(g.aimY == .16f && flight.aimVertical.remaining == 0);
            assert(std::abs(g.sight.screen.y - .25444f) < .0001f);
            drive(-1, hz * 3 / 10);
            assert(std::abs(g.aimY - .39f) < .00001f);
            drive(-1, hz);
            assert(g.aimY == .72f && flight.aimVertical.remaining == 0);
            assert(std::abs(g.sight.screen.y - .65889f) < .0001f);
            drive(1, hz * 3 / 10);
            assert(std::abs(g.aimY - .49f) < .00001f);
            drive(0, hz);
            assert(std::abs(g.aimY - (.49f - av::Flight::k_rateY / 30.f)) < .00001f);
        }
}

/// @brief 短い入力で実際に機体が動き、視点の追従で初動が消えないことを確かめる
void check_short_input()
{
    for (int hz : {30, 60, 120})
        for (float sign : {-1.f, 1.f})
            for (bool vertical : {false, true})
            {
                av::Game g;
                av::Flight flight;
                av::Course course;
                g.stage = 1;
                g.length = av::k_length[g.stage];
                g.s = 500;
                g.settings.bank = true;
                const float dt = 1.f / hz;
                Input input{};
                if (vertical)
                    input.y = sign;
                else
                    input.x = sign;
                for (int tick = 0; tick < hz / 5; ++tick)
                    flight.move(g, input, course, dt, dt);
                const auto origin = av::absolute(g.stage, {g.x, g.y, g.s});
                const auto p = flight.view.project(origin);
                if (vertical)
                {
                    assert(g.y * sign > 2.5f);
                    // 下降では腹側から捉えるため、機体は照準より上に大きく移る
                    assert(av::Flight::k_cruiseY - p.y > (sign > 0 ? .02f : .07f));
                    assert((p.y - g.aimY) * sign > 0);
                    assert((flight.view.eye.y - origin.y) * sign > 1.f);

                    // 解放直後は回り込みが続き、静止後は照準位置を保ったまま収束する
                    const float orbit = flight.orbitY;
                    for (int tick = 0; tick < hz / 10; ++tick)
                        flight.move(g, {}, course, dt, dt);
                    assert((flight.orbitY - orbit) * sign > .005f);
                    const float aim = g.aimY;
                    for (int tick = 0; tick < hz; ++tick)
                        flight.move(g, {}, course, dt, dt);
                    assert(std::abs(flight.orbitY) < .001f && std::abs(flight.orbitRateY) < .001f);
                    assert(std::abs(aim - g.aimY) < .00001f);
                }
                else
                {
                    assert(g.x * sign > 4.4f);
                    assert((p.x - .5f) * sign > .022f && (g.aimX - p.x) * sign > 0);
                    for (int tick = 0; tick < hz; ++tick)
                        flight.move(g, {}, course, dt, dt);
                    const auto settled = flight.view.project(av::absolute(g.stage, {g.x, g.y, g.s}));
                    assert(std::abs(g.aimX - (.5f + sign * .084f)) < .0001f);
                    assert(std::abs(settled.x - g.aimX) < .001f);
                }
            }
}

/// @brief 操縦直後の向き、反転中の慣性、上下からの回り込みを同じ時刻で比較する
void check_camera_orbit()
{
    for (int hz : {30, 60, 120})
    {
        av::Flight flight;
        av::Game g;
        av::Course course;
        g.stage = 1;
        g.s = 500;
        g.length = av::k_length[g.stage];
        const float dt = 1.f / hz;
        const auto drive = [&](float x, float y, int ticks)
        {
            Input input{};
            input.x = x;
            input.y = y;
            for (int tick = 0; tick < ticks; ++tick)
            {
                flight.move(g, input, course, dt, dt);
                const float range = av::Flight::vertical_range(.5f - g.aimY);
                assert(std::abs(av::Flight::control_axis(g.sight.screen.x, av::Flight::k_rangeX) - g.aimX) < .00001f);
                assert(std::abs(av::Flight::control_axis(g.sight.screen.y, range) - g.aimY) < .00001f);
            }
        };
        const auto player = [&]() { return av::absolute(g.stage, {g.x, g.y, g.s}); };
        drive(0, 1, 1);
        assert(flight.view.pitch < 0);
        drive(0, 1, hz / 5 - 1);
        assert(g.y < 4 && flight.view.pitch < -2 * av::k_rad && flight.view.pitch > -4 * av::k_rad);
        drive(0, 1, 4 * hz / 5);
        assert(flight.view.eye.y > player().y + 2);
        drive(0, -1, 3 * hz / 5);
        assert(std::abs(g.aimY - .62f) < .00001f);
        assert(g.sight.screen.y - flight.view.project(player()).y > .11f);
        drive(0, -1, hz / 5);
        assert(flight.view.eye.y < player().y - .3f);

        // ロールを切ったままでも左右に回り込み、反転時は視線と位置が別々に戻る
        g.settings.bank = false;
        drive(1, 0, hz / 5);
        assert(flight.view.yaw < -av::k_rad && flight.view.roll == 0);
        drive(1, 0, hz / 5);
        assert(flight.view.eye.x < player().x);
        drive(-1, 0, 3 * hz / 10);
        assert(flight.vx < 0 && flight.frameRateX < 0 && flight.orbitX > 0);
        assert(flight.view.yaw < 0);
    }
}

/// @brief 旋回と昇降でカメラが引き、停止後は元の奥行きと構図に戻ることを検査する
void check_chase_distance()
{
    for (int hz : {30, 60, 120})
        for (int craft = 0; craft < 3; ++craft)
            for (bool vertical : {false, true})
            {
                av::Game g;
                g.stage = 1;
                g.length = av::k_length[g.stage];
                g.s = 500;
                g.craft = craft;
                g.settings.bank = true;
                av::Flight flight;
                av::Course course;
                const float dt = 1.f / hz;
                const float cruise = av::Flight::k_cruiseArm;
                float lastDepth = cruise, left = .5f, right = .5f, lastY = av::Flight::k_cruiseY;
                const auto drive = [&](float axis, int ticks)
                {
                    Input input{};
                    input.x = vertical ? 0.f : axis;
                    input.y = vertical ? axis : 0.f;
                    for (int tick = 0; tick < ticks; ++tick)
                    {
                        flight.move(g, input, course, dt, dt);
                        const auto p = flight.view.project(av::absolute(g.stage, {g.x, g.y, g.s}));
                        // 切り返しても機体が急に縮まず、水平旋回では画面の下半分に残る
                        assert(p.depth >= cruise - .001f && p.depth < cruise + 2.6f);
                        if (!vertical)
                        {
                            assert(p.y >= .5f && p.y <= av::Flight::k_cruiseY + .001f);
                            assert(std::abs(p.y - lastY) < .5f * dt);
                        }
                        lastY = p.y;
                        assert(std::abs(p.depth - lastDepth) < 16.f * dt);
                        assert(std::abs(g.fov - 58.f) < .001f);
                        left = std::min(left, p.x);
                        right = std::max(right, p.x);
                        lastDepth = p.depth;
                    }
                };
                drive(.1f, hz / 5);
                assert(lastDepth < cruise + .15f);
                drive(1, 2 * hz / 5);
                assert(lastDepth > cruise + 1.2f);
                drive(-1, 4 * hz / 5);
                assert(lastDepth > cruise + 1.2f);
                drive(1, 2 * hz / 5);
                if (!vertical && craft == 0)
                    // 連続反転で機体が照準を追い越して大きく振れず、移動量も残る
                    assert(right - left > .18f && right - left < .23f);
                drive(0, 2 * hz);
                assert(std::abs(lastDepth - cruise) < .01f);
                const auto settled = flight.view.project(av::absolute(g.stage, {g.x, g.y, g.s}));
                assert(std::abs(settled.x - g.aimX) < .001f);
            }
}

/// @brief 切り返し時の照準、尾部、バンク、視点を同じ入力時刻で比較する
void check_turn_response()
{
    for (int hz : {30, 60, 120})
        for (float sign : {-1.f, 1.f})
        {
            av::Flight flight;
            av::Game g;
            av::Course course;
            g.stage = 4;
            g.length = av::k_length[g.stage];
            g.settings.bank = true;
            const float dt = 1.f / hz;
            const auto drive = [&](int ticks, float x)
            {
                Input input{};
                input.x = x;
                for (int i = 0; i < ticks; ++i)
                {
                    flight.move(g, input, course, dt, dt);
                    assert(std::abs(g.bank) <= 48 && std::abs(flight.view.roll) <= 45 * av::k_rad);
                }
            };
            const auto tail = [&]()
            {
                const auto center = av::absolute(g.stage, {g.x, g.y, g.s});
                return flight.view.project(av::offset(center, av::Flight::aircraft(g).forward, -6)).x;
            };
            drive(hz * 3 / 10, -sign);
            // 同じ軌道で機体の姿勢と旋回の履歴だけが違っても、視点ロールは変わらない
            auto opposite = flight;
            auto other = g;
            opposite.turnMomentum = -flight.turnMomentum;
            other.bank = -g.bank;
            opposite.follow_roll(other, sign, dt);
            auto same = flight;
            same.follow_roll(g, sign, dt);
            assert(same.cameraBank == opposite.cameraBank && same.cameraBankRate == opposite.cameraBankRate);
            const float beforeAim = g.aimX, beforeTail = tail();
            drive(hz / 5, sign);
            assert((g.aimX - beforeAim) * sign > .07f && (beforeTail - tail()) * sign > .09f);
            // 照準だけが先に反転し、機体と視点はどちらも直前の旋回を保つ
            assert(g.bank * sign > 30 && flight.cameraBank * sign > 10);
            drive(hz * 3 / 10, sign);
            // 水平線は傾いたまま、機体は画面上で先に逆向きにバンクする
            const float relative = (g.bank - flight.cameraBank) * sign;
            assert(relative < -10 && relative > -22 && flight.cameraBank * sign > 20);
            drive(hz / 5, 0);
            assert(flight.vx * sign > 0 && g.bank * sign < -4);
            assert(flight.cameraBank * sign > 5);
            drive(hz * 2 / 5, 0);
            assert(flight.cameraBank * sign < 0);
            const float held = g.aimX;
            g.settings.bank = false;
            drive(1, 0);
            assert(flight.view.roll == 0 && flight.cameraBankRate == 0);
            g.settings.bank = true;
            drive(hz * 2, 0);
            assert(g.aimX == held && g.bank == 0 && std::abs(flight.view.roll) < .0001f);
            assert(std::abs(tail() - held) < .001f);
        }
}

/// @brief 旋回中の微調整と、静止後に同じ縦入力をしたときの水平線を比較する
void check_turn_correction()
{
    for (int hz : {30, 60, 120})
        for (float sign : {-1.f, 1.f})
        {
            av::Game g;
            av::Flight flight;
            av::Course course;
            g.stage = 1;
            g.s = 500;
            g.length = av::k_length[g.stage];
            g.settings.bank = true;
            const float dt = 1.f / hz;
            const auto drive = [&](float x, float y, int ticks)
            {
                Input input{};
                input.x = sign * x;
                input.y = y;
                for (int tick = 0; tick < ticks; ++tick)
                    flight.move(g, input, course, dt, dt);
            };
            drive(1, 0, hz / 5);
            drive(0, .06f, hz / 2);
            assert(-flight.cameraBank * sign > 24 && -flight.cameraBank * sign < 35);
            assert(std::abs(g.bank - flight.cameraBank) < 7);

            // 強く切り返すと翼が先に傾き、尾部は照準から遅れて追う
            drive(-1, 0, 2 * hz / 5);
            assert((g.bank - flight.cameraBank) * sign > 14);
            const auto center = av::absolute(g.stage, {g.x, g.y, g.s});
            const auto tail = flight.view.project(av::offset(center, av::Flight::aircraft(g).forward, -6));
            const float lag = (tail.x - g.sight.screen.x) * sign;
            assert(lag > .13f && lag < .16f);
            drive(0, 0, 2 * hz);
            drive(0, .06f, hz / 2);
            assert(std::abs(flight.cameraBank) < .01f && std::abs(g.bank) < .01f);
        }
}

/// @brief 操縦を反転しても照準、横移動、バンク、水平線の順に切り替わることを検査する
void check_reversal_order()
{
    for (int hz : {30, 60, 120})
        for (int craft = 0; craft < 3; ++craft)
        {
            av::Game g;
            av::Flight flight;
            av::Course course;
            g.stage = 1;
            g.craft = craft;
            g.s = 500;
            g.length = av::k_length[g.stage];
            g.settings.bank = true;
            const float dt = 1.f / hz;
            Input input{};
            input.x = 1;
            for (int tick = 0; tick < 2 * hz / 5; ++tick)
                flight.move(g, input, course, dt, dt);
            assert(g.bank < -30 && flight.cameraBank < -6);
            input.x = -1;
            int slide = 0, bank = 0, horizon = 0;
            for (int tick = 1; tick <= hz; ++tick)
            {
                const float aim = g.aimX;
                flight.move(g, input, course, dt, dt);
                assert(tick <= 4 * hz / 5 ? g.aimX < aim : g.aimX <= aim);
                assert(std::abs(av::Flight::control_axis(g.sight.screen.x, av::Flight::k_rangeX) - g.aimX) < .00001f);
                // 実際の投影で左右の翼を結ぶ線の傾きと、照準に対する尾部の遅れを調べる
                const auto body = av::Flight::aircraft(g);
                const auto center = av::absolute(g.stage, {g.x, g.y, g.s});
                const auto left = flight.view.project(av::offset(center, body.right, -3.985f));
                const auto right = flight.view.project(av::offset(center, body.right, 3.985f));
                const float angle = std::atan2(right.y - left.y, (right.x - left.x) * av::k_aspect);
                assert(std::abs(angle) < 25 * av::k_rad);
                if (tick == 4 * hz / 5)
                {
                    const auto tail = flight.view.project(av::offset(center, body.forward, -6));
                    assert(tail.x > g.sight.screen.x + .06f);
                }
                if (!slide && flight.vx < 0)
                    slide = tick;
                if (!bank && g.bank > 0)
                    bank = tick;
                if (!horizon && flight.cameraBank > 0)
                    horizon = tick;
            }
            assert(slide * dt >= .13f && slide * dt < .3f);
            assert(bank > slide && bank * dt < .82f);
            assert((horizon - bank) * dt > .10f && horizon * dt > .85f && horizon * dt < 1.f);
        }
}

/// @brief 反転直後の慣性、実速度と先読み、水平線の連続性を大渓谷の固定入力で検査する
void check_turn_inertia()
{
    for (int hz : {30, 60, 120})
    {
        av::Game g;
        av::Flight flight;
        av::Course course;
        g.stage = 2;
        g.s = 3630;
        g.length = av::k_length[g.stage];
        g.settings.bank = true;
        const float dt = 1.f / hz;
        const int reverse = hz * 45 / 100;
        float lastX = 480, lastSpeed = 0, peak = 0;
        for (int tick = 0; tick < 3 * hz; ++tick)
        {
            Input input{};
            input.x = tick < reverse ? 1.f : -1.f;
            const float vx = flight.vx, rate = flight.bankRate, roll = flight.cameraBank;
            flight.move(g, input, course, dt, dt);
            assert(!g.terrainHit && std::abs(flight.vx - vx) <= 421 * dt);
            assert(std::abs(flight.bankRate - rate) <= 3801 * dt && std::abs(flight.bankRate) <= 300);
            const auto center = av::absolute(g.stage, {g.x, g.y, g.s});
            const float x = flight.view.project(center).x * 960;
            const float speed = (x - lastX) / dt;
            if (tick == reverse)
            {
                assert(flight.vx > 0 && flight.lookAhead > 0 && flight.cameraBank < roll);
                assert(std::abs(speed - lastSpeed) < 700 * dt);
            }
            lastX = x;
            lastSpeed = speed;
            peak = std::max(peak, std::abs(flight.cameraBank));
        }
        // 端へ押し続ける間は旋回の傾きを残し、解放したときだけ水平へ戻す
        assert(peak > 40 && peak <= 45 && flight.cameraBank > 23 && flight.cameraBank < 26);
        Input held{};
        held.x = -1;
        for (int tick = 0; tick < hz / 4; ++tick)
            flight.move(g, held, course, dt, dt);
        assert(flight.cameraBank > 23 && flight.cameraBank < 25);
        for (int tick = 0; tick < hz; ++tick)
            flight.move(g, {}, course, dt, dt);
        assert(std::abs(flight.cameraBank) < .03f && std::abs(g.bank) < .03f);
    }
}

/// @brief 横端の保持から解放と逆入力を別々に試し、機首と視点の回り込みを検査する
void check_edge_orbit()
{
    for (int hz : {30, 60, 120})
        for (float sign : {-1.f, 1.f})
            for (bool roll : {false, true})
            {
                av::Game g;
                av::Course course;
                av::Flight flight;
                g.stage = 1;
                g.length = av::k_length[1];
                // 発艦時の空母との接触を避け、左右とも同じ開けた区間から試す
                g.s = 500;
                g.settings.bank = roll;
                const float dt = 1.f / hz;
                const auto drive = [&](float axis, int ticks)
                {
                    Input input{};
                    input.x = axis;
                    for (int i = 0; i < ticks; ++i)
                    {
                        flight.move(g, input, course, dt, dt);
                        assert(!g.terrainHit);
                    }
                };
                drive(sign, 2 * hz);
                const auto center = av::absolute(g.stage, {g.x, g.y, g.s});
                const float aim = g.sight.screen.x;
                assert(std::abs(aim - (.5f + .13f * sign)) < .0001f);
                assert((aim - flight.view.project(center).x) * sign > .05f);
                assert((flight.view.eye.x - center.x) * sign > 1.3f);
                assert(std::abs(flight.view.yaw) < 15 * av::k_rad);
                if (roll)
                {
                    assert(-g.bank * sign >= 28 && -g.bank * sign <= 33);
                    assert(-flight.cameraBank * sign >= 23 && -flight.cameraBank * sign <= 25);
                }
                else
                    assert(flight.view.roll == 0 && -g.bank * sign >= 10 && -g.bank * sign <= 18);

                drive(0, hz);
                assert(std::abs(g.sight.screen.x - aim) < .00001f && std::abs(g.bank) < .01f);
                assert(std::abs(flight.cameraBank) < .01f && std::abs(flight.edgeOrbit) < .001f);
                drive(sign, hz);
                drive(-sign, 1);
                assert((aim - g.sight.screen.x) * sign > 0 && av::Flight::aircraft(g).yaw * sign < 0);
                assert(flight.edgeOrbit * sign > .9f && -g.bank * sign > 10);
                if (roll)
                    assert(-flight.cameraBank * sign > 5);
                drive(-sign, hz / 2);
                assert(g.bank * sign > 0 && (roll ? flight.cameraBank * sign < -10 : flight.cameraBank == 0));
                assert(std::abs(flight.cameraBank) < 19);
                drive(-sign, hz * 3 / 4);
                assert(roll ? flight.cameraBank * sign > 10 : flight.cameraBank == 0);
            }
}

/// @brief 姿勢の揺り戻しは短時間で収まり、微振動を切っても射線が変わらないことを確認する
void check_settling()
{
    for (int hz : {30, 60, 120})
    {
        av::Game g;
        av::Flight flight;
        av::Course course;
        g.stage = 1;
        g.length = av::k_length[1];
        g.page = Page::Fly;
        g.bank = 30.f;
        g.world = .32f;
        float lowest = 0;
        for (int i = 0; i < hz * 2; ++i)
        {
            flight.move(g, {}, course, 1.f / hz, 1.f / hz);
            lowest = std::min(lowest, g.bank);
        }
        assert(lowest < -.3f && lowest > -4.f && g.bank == 0);
        g.settings.shake = 0;
        const auto still = av::Flight::aircraft(g);
        g.settings.shake = 2;
        const auto live = av::Flight::aircraft(g);
        assert(still.roll == 0 && live.roll != 0 && std::abs(live.roll) < .42f * av::k_rad);
        assert(av::dot(live.forward, still.forward) > .99999f);
    }
}

/// @brief 加速に伴う噴射と旋回で生まれる左右の航跡を検査し、空域間に筋が残らないことを確認する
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
            flight.move(g, {}, course, dt, dt);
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
                flight.move(g, input, course, dt, dt);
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
    return std::hypot((left.x - right.x) * 960, (left.y - right.y) * 540);
}

/// @brief 加減速時の構図、移動端での角速度の急変、反転操作中の画面内の余裕を検査する
void check_camera_framing()
{
    for (int hz : {30, 60, 120})
        for (int craft = 0; craft < 3; ++craft)
            for (const auto axis : {av::V{}, av::V{1, 0, 0}, av::V{0, 1, 0}, av::V{-1, -1, 0}, av::V{1, 1, 0}})
            {
                av::Game g;
                av::Flight flight;
                av::Course course;
                g.stage = 4;
                g.length = av::k_length[g.stage];
                g.craft = craft;
                const float dt = 1.f / hz;
                flight.camera(g, course, 1.f);
                const float cruise = projected_span(g, flight.view);
                assert(cruise > 272 && cruise < 275);
                const auto eye = av::offset(flight.view.eye, av::absolute(g.stage, {}), -1);
                assert(eye.y > .9f && eye.y < 1.f && std::abs(eye.s + 14.2f) < .01f);
                Input input{};
                input.x = axis.x;
                input.y = axis.y;
                float previousRate = 0;
                for (int tick = 0; tick < 8 * hz; ++tick)
                {
                    if (tick == 2 * hz)
                        input.throttle = 1;
                    if (tick == 5 * hz)
                        input.throttle = -1;
                    if (tick == 7 * hz)
                    {
                        input.x = -axis.x;
                        input.y = -axis.y;
                    }
                    const auto &view = flight.view;
                    const float yaw = view.yaw, fov = g.fov, vy = flight.vy;
                    flight.move(g, input, course, dt, dt);
                    assert(std::abs(flight.vy - vy) <= 301 * dt);
                    assert(!g.terrainHit && std::abs(g.fov - fov) <= 29 * dt);
                    const float span = projected_span(g, view);
                    if (tick < 2 * hz && axis.x == 1 && axis.y == 0)
                    {
                        const float rate = (view.yaw - yaw) / (dt * av::k_rad);
                        assert(std::abs(rate) < 35 && std::abs(rate - previousRate) < 650 * dt);
                        previousRate = rate;
                    }
                    if (tick < 7 * hz && axis.y == 0)
                    {
                        const auto p = view.project(av::absolute(g.stage, {g.x, g.y, g.s}));
                        if (axis.x == 0)
                            assert(std::abs(p.y - .56f) * 540 < .1f);
                        else
                            assert(p.y >= .47f && p.y <= .561f);
                    }
                    if (tick == 2 * hz - 1 && axis.x == 1 && axis.y == 0)
                    {
                        // 端では視点も回るため、奥行き倍率と横軸上の見かけの翼幅は別々に検査する
                        const float scale = av::Flight::k_cruiseArm / flight.camera_arm();
                        assert(std::abs(scale - av::Flight::k_sideScale) < .001f);
                        assert(span >= cruise * .99f && span <= cruise * 1.02f);
                    }
                    if (tick == 5 * hz - 1)
                    {
                        assert(g.fov > 67.9f && span >= cruise * .85f);
                        if (axis.x == 0 && axis.y == 0)
                            assert(flight.distance > 13.3f && flight.distance < 13.4f);
                    }
                    if (tick == 7 * hz - 1)
                    {
                        assert(g.fov < 54.5f && span >= cruise * .92f);
                        if (axis.x == 0 && axis.y == 0)
                            assert(flight.distance > 15.f && flight.distance < 15.1f);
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
            flight.camera(g, course, 1.f / 60);
            const auto pos = av::absolute(stage, {0, 0, g.s});
            assert(pos.x == 0 && pos.y == av::k_railHeight && pos.s == g.s);
            assert(flight.view.yaw == 0 && flight.view.roll == 0 && flight.view.pitch == 0);
        }
        const auto &gaps = av::Expedition::k_passages[stage];
        g.s = stage == 2 ? 1300.f : stage == 3 ? 2210.f : stage == 6 ? 9550.f : gaps[0].s - 330;
        for (int tick = 0; tick < 240; ++tick)
        {
            flight.move(g, {}, course, 1.f / 60, 1.f / 60);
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
                float bank = 0, height = 0;
                while (g.s < g.length)
                {
                    const auto gap = av::Course::bypass(stage, g.s);
                    Input input{};
                    input.throttle = 1;
                    av::Flight::steer(input, g, gap, 1.f / hz);
                    flight.move(g, input, course, 1.f / hz, 1.f / hz);
                    if (g.terrainHit)
                        std::printf("manual hit %d %d %d %.2f %.2f %.2f\n", stage, craft, hz, g.x, g.y, g.s);
                    assert(!g.terrainHit && flight.distance > 5);
                    assert(std::abs(flight.view.yaw) < 30 * av::k_rad && std::abs(flight.view.pitch) < 30 * av::k_rad);
                    bank = std::max(bank, std::abs(g.bank));
                    height = std::max(height, std::abs(g.y));
                }
                if (gaps[0].y || gaps[1].y)
                    assert(height > 5);
                if (!gaps[0].y || !gaps[1].y)
                    assert(bank > 35);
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
            float bank = 0, pitch = 0, yaw = 0;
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
                bank = std::max(bank, std::abs(session.flight.view.roll));
                pitch = std::max(pitch, std::abs(session.flight.view.pitch));
                yaw = std::max(yaw, std::abs(session.flight.view.yaw));
                assert(!g.terrainHit && session.flight.distance > 5);
            }
            assert(g.s >= 11400 && g.pursuit == 2 && g.lives == 3);
            assert(bank > .12f && pitch > .04f && yaw > .06f);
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
                flight.move(g, input, course, dt, dt);
                // 回り込み中はレール方向の距離とカメラの奥行きが異なる
                const auto center = flight.view.project(av::absolute(g.stage, {g.x, g.y, g.s}));
                assert(!g.terrainHit && std::abs(center.depth - flight.camera_arm()) < .01f);
                left = std::min(left, flight.view.yaw);
                right = std::max(right, flight.view.yaw);
                dive = std::min(dive, flight.view.pitch);
                climb = std::max(climb, flight.view.pitch);
            }
            assert(left < -.10f && right > .10f && dive < -.10f && climb > .10f);
        }
    }
}

/// @brief 閃航中のロールと視点、境界を越えた距離が次の面に引き継がれる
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
        const auto limits = av::Course::flight_limits(stage);
        g.aimX = .5f + av::Flight::k_rangeX * g.x / limits.x;
        g.aimY = av::Flight::reticle_y(g.y / limits.y);
        const float heldY = g.aimY;
        g.gauge = 80;
        g.special = true;
        g.world = 20;
        s.flight.camera(g, s.course, 0);
        auto eye = s.flight.view.eye;
        Input in{};
        in.x = .6f;
        in.rightRoll = true;
        in.throttle = 1;
        s.update(in, 1.f / 60);
        assert(g.stage == next && g.page == Page::Fly && g.s > .4f && g.s < .5f);
        assert(g.special && g.gauge < 80 && g.speed > 135 && g.world > 20 && g.hp == 70);
        assert(g.roll != 0 && g.bank < 0 && g.x > 2 && std::abs(g.y - 1) < .001f && g.aimY == heldY && s.flight.vx > 0);
        assert(std::abs(s.flight.view.eye.x - eye.x) < .1f && std::abs(s.flight.view.eye.y - eye.y) < .1f);
        assert(std::abs(s.flight.view.eye.s + av::k_length[stage] - eye.s - .68f) < .01f);
        assert(g.stageBaseline == g.points && g.points >= 2000 && g.successes == 0);
        assert(Plan(g).wanted[Plan::area(stage)] == (stage == 6));
        g.s = 405;
        assert(!Plan(g).wanted[Plan::area(stage)]);
    }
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
    check_reticle_braking();
    check_reticle_flight();
    check_vertical_reticle();
    check_short_input();
    check_camera_orbit();
    check_chase_distance();
    check_turn_response();
    check_turn_correction();
    check_reversal_order();
    check_turn_inertia();
    check_edge_orbit();
    check_settling();
    check_flight_effects();
    check_camera_framing();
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
