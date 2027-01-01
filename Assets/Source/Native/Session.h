#pragma once
#include "Combat.h"
#include "FlightLesson.h"
#include "Guidance.h"

namespace av
{
/// @brief メニューと飛行の遷移を管理する。描画・永続化は Director が担当する
struct Session
{
    Game g;
    Course course;
    Combat combat;
    Flight flight;
    Guidance guidance;
    Settings original;
    bool save{}, insert{}, display{}, holdFire{}, skipReady{}, restart{};
    float hold{}, sum{};
    int routeAtFinish{};

    /// @brief 初回起動専用の演出を開始する。セーブデータには含めない
    void start_intro()
    {
        page(Page::Title);
        g.intro = 0;
    }

    void page(Page a_page, int a_cursor = 0)
    {
        g.intro = k_introDuration;
        g.page = a_page;
        g.menuTime = k_menuDuration;
        g.hangarRemaining = 0;
        g.cursor = a_cursor;
        g.timer = hold = g.skipProgress = g.hudReveal = 0;
        if (a_page == Page::MainMenu || a_page == Page::Title)
        {
            restart = false;
            g.debugPlay = false;
            g.lesson = LessonMode::Off;
        }
        if (a_page == Page::Fly)
            holdFire = true;
    }

    /// @brief 駐機中はカメラと灯火の経過時間を維持し、行きと帰りで同じ機体を映す
    void hangar_page(Page a_page)
    {
        const float time = g.timer;
        const bool moves = g.page == Page::MainMenu || a_page == Page::MainMenu;
        const float remaining = moves ? k_hangarDuration - g.hangarRemaining : 0.f;
        page(a_page, a_page == Page::Select ? g.craft : a_page == Page::MainMenu && g.practice ? 1 : 0);
        g.hangarRemaining = remaining;
        g.timer = time;
    }

    /// @brief 再選択時は直前の空域と機体にカーソルを合わせる
    void stage_select(int a_stage)
    {
        g.lesson = LessonMode::Off;
        const float idle = g.page == Page::MainMenu ? g.timer : 0;
        g.debugPlay = true;
        g.practice = false;
        g.previous = Page::MainMenu;
        page(Page::StageSelect, stage_cursor(a_stage));
        g.timer = idle;
    }

    void stage(int a_number, bool a_continuous = false, float a_carry = 0)
    {
        g.clearedStage = a_continuous ? g.stage : 0;
        g.interim = {};
        if (a_continuous)
        {
            g.interim = {g.points - g.stageBaseline, g.kills, g.spawned, g.maxCombo, g.rings, g.mission == 2, g.guided,
                         k_interimDuration};
        }
        g.stage = a_number;
        g.visitedS1 |= a_number == 9;
        g.visitedS2 |= a_number == 15;
        g.branchChoice = 0;
        g.branchTime = 0;
        g.branchStarted = false;
        g.stageBaseline = g.points;
        g.length = k_length[a_number];
        g.s = a_carry;
        g.hp = std::min(g.armor, g.hp + (g.armor + 3) / 4);
        g.ammo = 12;
        if (!a_continuous)
        {
            g.x = g.y = g.roll = g.bank = g.world = 0;
            g.invincible = g.damageTime = 0;
            g.speed = k_cruise;
            g.fov = 58;
            g.aimX = g.aimY = .5f;
            flight = {};
        }
        g.hit = g.guided = g.terrainHit = false;
        g.rings = g.terrainDamage = 0;
        g.terrainWarning = g.radioTime = g.noticeTime = 0;
        guidance = {};
        course.reset();
        combat.reset(g);
        flight.camera(g, course, 0);
        if (a_continuous)
            return;
        page(g.debugPlay ? Page::Fly : (a_number == 1 || g.practice ? Page::Launch : Page::Transit));
    }
    void begin(bool a_retry = false)
    {
        g.sortieIdle = g.timer;
        g.points = g.successes = g.totalGrade = g.route = 0;
        g.lives = 3;
        g.choices = {};
        g.guidedCount = g.stagesCleared = 0;
        g.visitedS1 = g.visitedS2 = false;
        g.supplyCut = g.radarIntel = g.acesCleared = false;
        g.gauge = g.elapsed = sum = 0;
        g.armor = g.hp = k_armor[g.craft];
        g.special = g.lost = false;
        stage(g.debugPlay ? g.stage : g.practice ? 2 : 1);
        if (!g.debugPlay)
            g.timer = a_retry || restart ? k_shoot : g.practice ? k_sortieEnd - 5 : 0;
        restart = skipReady = false;
    }
    static int rank(float v)
    {
        return v >= 90 ? 0 : v >= 75 ? 1 : v >= 60 ? 2 : v >= 40 ? 3 : 4;
    }
    void finish(float a_carry)
    {
        const int next = g.next_flight();
        if (!next || g.lives == 0)
            g.special = false;
        if (g.mission != 2)
            g.mission = 3;
        g.enemies.clear();
        g.shots.clear();
        g.flashes.clear();
        if (g.lives == 0 || (g.stage == 7 && !g.bossKilled))
        {
            g.lost = true;
            page(Page::Failed);
            return;
        }
        if (const int branch = g.branch_index(); branch >= 0)
        {
            g.choices[branch] = g.selected_route();
            if (branch == 0)
                g.route = g.choices[0];
        }
        ++g.stagesCleared;
        g.guidedCount += g.guided;
        g.successes += g.mission == 2;
        g.points += g.hit ? 2000 : 5000;
        const float grade = g.stage_grade();
        g.grade = static_cast<int>(grade);
        g.rank = rank(grade);
        sum += grade;
        if (next)
            stage(next, true, a_carry);
        else
            page(Page::Clear);
    }
    /// @brief 戦闘と記録を止めた海上で、選択中の機体を使って実演を始める
    void start_lesson()
    {
        g.debugPlay = true;
        g.practice = false;
        g.stage = 1;
        begin();
        g.s = 500.f;
        g.lesson = LessonMode::Demo;
        FlightLesson::move(g, flight, {}, 0);
    }

    /// @brief 実演が終わったら同じ視点のまま操作を渡す。手動でも記録や戦闘は進めない
    void lesson_step(Input i, float dt)
    {
        if (i.cancel)
        {
            stage_select(1);
            return;
        }
        if (i.special)
        {
            start_lesson();
            return;
        }
        if (i.ok || g.elapsed >= FlightLesson::k_end)
            g.lesson = LessonMode::Manual;
        if (g.lesson == LessonMode::Demo)
            i = FlightLesson::demo(g.elapsed, dt);
        else if (g.settings.invert)
            i.y = -i.y;
        FlightLesson::move(g, flight, i, dt);
        g.elapsed += dt;
        if (g.s >= g.length)
            stage_select(1);
    }

    void fly(Input i, float real)
    {
        if (i.pause)
        {
            page(Page::Pause);
            return;
        }
        g.interim.remaining = std::max(0.f, g.interim.remaining - real);
        if (!g.branchStarted && g.branch_index() >= 0 && g.length - g.s <= 620)
        {
            g.branchStarted = true;
            g.branchTime = 4;
        }
        if (g.branchTime > 0)
        {
            if (i.routeLeft != i.routeRight)
                g.branchChoice = i.routeLeft ? 1 : 2;
            g.branchTime = std::max(0.f, g.branchTime - real);
            if (i.ok && g.branchChoice)
            {
                g.branchTime = 0;
                i.missile = false;
            }
        }
        if (holdFire && !i.gun)
            holdFire = false;
        if (holdFire)
            i.gun = false;
        if (i.special && (g.special || g.gauge >= 100))
        {
            g.special = !g.special;
            if (g.special)
            {
                g.notice = "閃航";
                g.noticeTime = .4f;
            }
        }
        float dt = real * (g.special ? .3f : 1.f);
        g.invincible = std::max(0.f, g.invincible - dt);
        g.damageTime = std::max(0.f, g.damageTime - dt);
        g.radioTime = std::max(0.f, g.radioTime - real);
        g.world += dt;
        g.elapsed += real;
        V before{g.x, g.y, g.s};
        flight.move(g, i, course, dt, real);
        combat.update(g, i, dt, real, flight, [&](V from, V to) { return course.blocked(g.stage, from, to); });
        guidance.update(g, before, dt);
        if (g.special)
        {
            g.gauge = std::max(0.f, g.gauge - 20 * real);
            if (g.gauge < .001f)
            {
                g.special = false;
                g.gauge = 0;
            }
        }
        else if (g.speed >= 120)
            g.gauge = std::min(100.f, g.gauge + 2 * dt);
        if (g.hp <= 0)
        {
            --g.lives;
            g.gauge = 0;
            g.special = false;
            g.hit = true;
            if (g.lives > 0 && g.s < g.length)
            {
                page(Page::Respawn);
                return;
            }
        }
        if (g.lives <= 0 || g.s >= g.length)
            finish(std::max(0.f, before.s + g.speed * dt - g.length));
    }
    void settings(Input i, int horizontal, int vertical)
    {
        if (g.confirming)
        {
            if (i.cancel || g.timer >= 15)
            {
                g.settings = original;
                display = true;
            }
            else if (i.ok)
                save = true;
            else
                return;
            g.confirming = false;
            page(g.previous, g.previous == Page::MainMenu ? 2 : 1);
            return;
        }
        g.cursor = (8 + g.cursor + vertical) % 8;
        if (i.cancel || (g.cursor == 7 && i.ok))
        {
            g.settings = original;
            page(g.previous, g.previous == Page::MainMenu ? 2 : 1);
            return;
        }
        if (g.cursor == 6 && i.ok)
        {
            if (g.settings.resolution != original.resolution || g.settings.vsync != original.vsync)
            {
                g.timer = 0;
                g.changingSize = g.settings.resolution != original.resolution;
                g.confirming = display = true;
            }
            else
            {
                save = true;
                page(g.previous, g.previous == Page::MainMenu ? 2 : 1);
            }
            return;
        }
        if (horizontal == 0)
            return;
        auto &s = g.settings;
        auto cycle = [&](int &v) { v = (v + horizontal + 3) % 3; };
        switch (g.cursor)
        {
        case 0:
            cycle(s.resolution);
            break;
        case 1:
            cycle(s.quality);
            break;
        case 2:
            s.vsync = !s.vsync;
            break;
        case 3:
            s.invert = !s.invert;
            break;
        case 4:
            cycle(s.shake);
            break;
        case 5:
            s.bank = !s.bank;
            break;
        }
    }
    void update(Input i, float dt)
    {
        save = insert = display = false;
        g.pad = i.pad;
        if (g.page == Page::Title && g.intro < k_introDuration)
        {
            // スキップしたフレームの決定操作をメニューに渡さない
            g.intro = (i.ok || i.start) ? k_introDuration : std::min(k_introDuration, g.intro + dt);
            if (k_introDuration - g.intro < .0001f)
                g.intro = k_introDuration;
            return;
        }
        g.timer += dt;
        if (g.page != Page::Pause)
            g.noticeTime = std::max(0.f, g.noticeTime - dt);
        hold = i.skip ? hold + dt : 0;
        if (g.hangarRemaining > 0)
        {
            // 入場中のキャンセルだけは現在位置から引き返す。決定連打で確認や発艦へ進ませない
            if (g.page == Page::Select && i.cancel)
                hangar_page(Page::MainMenu);
            else
            {
                g.hangarRemaining -= dt;
                if (g.hangarRemaining < .0001f)
                    g.hangarRemaining = 0;
            }
            return;
        }
        const int h = int(i.right) - int(i.left), v = int(i.down) - int(i.up);
        auto select = [&](int n, int d) { g.cursor = (g.cursor + n + d) % n; };
        switch (g.page)
        {
        case Page::Title:
            if (i.ok || i.start)
            {
                // 暗転中も空と光点の時刻を維持する
                const float idle = g.timer;
                page(Page::MainMenu);
                g.timer = idle;
                g.craft = 0;
                g.menuTime = 0;
            }
            break;
        case Page::MainMenu:
            if (g.menuTime < k_menuDuration)
            {
                // 暗転中の連打で出撃や終了が確定しないよう、表示後の新しい入力だけを受け付ける
                g.menuTime = std::min(k_menuDuration, g.menuTime + dt);
                if (k_menuDuration - g.menuTime < .0001f)
                    g.menuTime = k_menuDuration;
                break;
            }
            select(k_menuCount, v);
            g.previous = Page::MainMenu;
            if (i.cancel)
                page(Page::Title);
            else if (i.ok)
            {
                if (g.cursor < 2)
                {
                    g.practice = g.cursor == 1;
                    hangar_page(Page::Select);
                }
                else if (g.cursor == 2)
                {
                    original = g.settings;
                    page(Page::Settings);
                }
                else if (g.cursor == 3)
                {
                    g.route = 1;
                    page(Page::Ranking);
                }
                else if (g.cursor == k_debugMenu)
                    stage_select(1);
                else
                    page(Page::Quit);
            }
            break;
        case Page::StageSelect:
            select(k_stageCount, v);
            g.craft = (g.craft + 3 + h) % 3;
            if (i.cancel)
            {
                const float idle = g.timer;
                page(Page::MainMenu, k_debugMenu);
                g.timer = idle;
            }
            else if (i.special && k_order[g.cursor] == 1)
                start_lesson();
            else if (i.ok)
            {
                g.stage = k_order[g.cursor];
                begin();
            }
            break;
        case Page::Select:
            select(3, h);
            g.craft = g.cursor;
            if (i.cancel)
                hangar_page(Page::MainMenu);
            else if (i.ok)
                hangar_page(Page::Confirm);
            break;
        case Page::Confirm:
            if (i.cancel)
                hangar_page(Page::Select);
            else if (i.ok)
                begin();
            break;
        case Page::Launch:
            // 機体決定時の押しっぱなしをスキップとして数えない
            if (!i.skip)
                skipReady = true;
            if (!skipReady)
                hold = 0;
            g.skipProgress = std::clamp(hold * 2, 0.f, 1.f);
            if (hold >= .5f && g.timer < k_shoot)
                g.timer = k_shoot;
            if (g.timer >= k_sortieEnd - .0003f)
            {
                page(Page::Fly);
                g.hudReveal = k_hudReveal;
            }
            break;
        case Page::Transit:
            if (g.timer >= k_transit - .0001f)
                page(Page::Fly);
            break;
        case Page::Fly:
            g.hudReveal = std::max(0.f, g.hudReveal - dt);
            if (g.lesson != LessonMode::Off && (!i.pause || i.cancel))
                lesson_step(i, dt);
            else
                fly(i, dt);
            break;
        case Page::Pause:
            if (g.resume > 0)
            {
                g.resume = std::max(0.f, g.resume - dt);
                if (g.resume == 0)
                    page(Page::Fly);
                break;
            }
            select(g.single_stage() ? 4 : 3, v);
            g.previous = Page::Pause;
            if (i.cancel || i.pause || (i.ok && g.cursor == 0))
                g.resume = 1;
            else if (i.ok)
            {
                original = g.settings;
                page(g.cursor == 1 ? Page::Settings : g.cursor == 2 ? Page::Quit : Page::Retry);
            }
            break;
        case Page::Settings:
            settings(i, h, v);
            break;
        case Page::Retry:
        case Page::Quit:
            select(2, h ? h : v);
            if (g.previous == Page::MainMenu)
            {
                if (i.ok || i.cancel)
                {
                    page(Page::MainMenu, k_menuCount - 1);
                }
            }
            else if (i.cancel || (i.ok && !g.cursor))
                page(Page::Pause);
            else if (i.ok)
            {
                if (g.page == Page::Retry && g.lesson != LessonMode::Off)
                    start_lesson();
                else if (g.page == Page::Retry)
                    begin(true);
                else if (g.debugPlay)
                    stage_select(g.stage);
                else
                    page(Page::Title);
            }
            break;
        case Page::Respawn:
            if (g.timer >= 1.5f)
            {
                g.x = g.y = g.bank = g.roll = 0;
                g.speed = k_cruise;
                g.fov = 58;
                g.hp = g.armor;
                g.invincible = 3;
                course.reset();
                // 単独出撃では復帰位置が隔壁に重なる場合も、最初の描画前に安全な位置へ戻す
                if (g.debugPlay)
                    course.constrain(g, 0.f);
                flight = {};
                flight.camera(g, course, 0);
                combat.respawn(g);
                page(Page::Fly);
            }
            break;
        case Page::Clear:
            if (g.timer >= 2 || hold >= .5f)
                page(g.debugPlay ? Page::Result : Page::Grade);
            break;
        case Page::Grade:
            if (g.timer >= 4 || i.ok)
            {
                if (g.single_stage())
                    page(Page::Result);
                else
                {
                    const float average = sum / std::max(1, g.stagesCleared);
                    g.totalGrade = int(average);
                    g.rank = rank(average);
                    insert = save = true;
                    page(Page::Ending);
                }
            }
            break;
        case Page::Ending:
            if (g.timer >= 8 || hold >= .5f)
                page(Page::Credits);
            break;
        case Page::Credits:
            if (g.timer >= 6 || hold >= .5f)
            {
                routeAtFinish = g.route;
                g.previous = Page::Credits;
                page(Page::Result);
            }
            break;
        case Page::Ranking:
            if (h)
                g.route = 3 - g.route;
            if (i.cancel || i.ok)
            {
                if (g.previous == Page::Result)
                {
                    g.route = routeAtFinish;
                    g.previous = Page::Ranking;
                    page(Page::Result);
                }
                else
                    page(Page::MainMenu, 3);
            }
            break;
        case Page::Failed:
        case Page::Result:
            if (g.page == Page::Result && !g.single_stage() && g.previous == Page::Credits)
            {
                if (i.ok || i.cancel)
                {
                    g.previous = Page::Result;
                    page(Page::Ranking);
                }
                break;
            }
            select(2, h ? h : v);
            if (i.cancel || (i.ok && g.cursor))
            {
                if (g.debugPlay)
                    stage_select(g.stage);
                else
                    page(Page::Title);
            }
            else if (i.ok)
            {
                if (g.single_stage())
                    begin(true);
                else
                {
                    restart = true;
                    page(Page::Select, g.craft);
                }
            }
            break;
        }
    }
};
} // namespace av
