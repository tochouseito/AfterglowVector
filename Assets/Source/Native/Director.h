#pragma once

#include "Controls.h"
#include "FlightEffects.h"
#include "Interface.h"
#include "PitchReplay.h"
#include "Records.h"
#include "ScreenPreview.h"
#include "Session.h"
#include "StageView.h"
#include <Script/Behaviour.h>
#include <array>
#include <cstdlib>
#include <span>

namespace av
{
/// @brief CueRuntime が生成する FlightDirector と本編との境界
class Director : public cue::Behaviour
{
    Session m_session;
    StageView m_view;
    FlightEffects m_effects;
    Records m_records;
    bool m_started{};
    SceneStream::State m_sceneState{SceneStream::State::Ready};
    bool m_replay{};
    int m_frame{};
    bool m_screenShot{}, m_joinShot{}, m_reticleRun{}, m_limitRun{}, m_cameraRun{};
    bool m_oceanRun{}, m_verticalRun{}, m_ceilingRun{}, m_turnRun{};
    int m_pitchCurve{};
    int m_diveAngle{};
    int m_titleTick{-1};
    bool m_menuShot{};
    bool m_selectionShot{}, m_returnShot{};
    int m_menuCursor{};
    bool m_menuPad{};
    float m_confirmTime{};

    // 実機の定点検証専用。ゲーム内の保存、入力、ランキングを一切変更しない
    bool replay()
    {
        char name[8]{};
        size_t count{};
        if (getenv_s(&count, name, sizeof(name), "AFTERGLOW_REPLAY"))
            return false;
        if (count == 3 && name[0] == 'C' && name[1] >= '1' && name[1] <= '4')
        {
            auto &s = m_session;
            constexpr float starts[] = {5280, 8050, 1180, 2150};
            s.g.practice = name[1] <= '2';
            s.stage(name[1] == '4' ? 3 : 2);
            s.page(Page::Fly);
            s.g.s = starts[name[1] - '1'];
            s.combat.seek(s.g);
            s.flight.fixed_camera(s.g);
            m_joinShot = true;
            return true;
        }
        if (count == 3 && name[0] == 'J' && (name[1] == '4' || name[1] == '6'))
        {
            auto &s = m_session;
            s.g.route = 2;
            s.stage(name[1] - '0');
            s.page(Page::Fly);
            s.g.s = s.g.length - 800;
            s.combat.seek(s.g);
            s.flight.fixed_camera(s.g);
            m_joinShot = true;
            return true;
        }
        if ((count == 4 || count == 5) && name[0] == 'D' && name[1] >= '0' && name[1] <= '9' &&
            name[2] >= '0' && name[2] <= '9')
        {
            const int id = (name[1] - '0') * 10 + (name[2] - '0');
            if (id < 1 || id > k_stageCount || (count == 5 && (name[3] < '0' || name[3] > '2')))
                return false;
            // 実演の専用入口を通さず、ステージ選択の決定操作から戦闘に入る
            m_session.stage_select(id);
            if (count == 5)
                m_session.g.craft = name[3] - '0';
            Input start{};
            start.ok = true;
            m_session.update(start, 1.f / 60);
            return true;
        }
        if (count == 7 && name[0] == 'Z')
        {
            int value = 0;
            for (int n = 1; n <= 5; ++n)
            {
                if (name[n] < '0' || name[n] > '9')
                    return false;
                value = value * 10 + name[n] - '0';
            }
            const int id = value / 1000;
            if (id < 1 || id > k_stageCount)
                return false;
            auto &s = m_session;
            s.stage_select(id);
            s.g.stage = id;
            s.begin();
            s.g.s = s.g.length * (value % 1000) / 1000.f;
            s.g.world = s.g.s / k_cruise;
            s.course.constrain(s.g, 0);
            s.flight.fixed_camera(s.g);
            m_screenShot = true;
            return true;
        }
        if (count == 7 && name[0] == 'B')
        {
            int distance = 0;
            for (int i = 1; i <= 5; ++i)
            {
                if (name[i] < '0' || name[i] > '9')
                    return false;
                distance = 10 * distance + name[i] - '0';
            }
            if (distance > 13500)
                return false;
            auto &s = m_session;
            s.stage_select(6);
            s.g.stage = 6;
            s.begin();
            s.g.s = static_cast<float>(distance);
            s.course.constrain(s.g, 0);
            s.flight.fixed_camera(s.g);
            m_screenShot = true;
            return true;
        }
        if (count == 4 && (name[0] == 'U' || name[0] == 'V') && name[1] >= '0' && name[1] <= '9' && name[2] >= '0' &&
            name[2] <= '9')
        {
            m_screenShot = preview_screen(m_session, (name[1] - '0') * 10 + name[2] - '0', name[0] == 'V');
            return m_screenShot;
        }
        // S と R は格納庫の往路と復路。時刻の後ろの1桁で機体を指定する
        const bool selection = count == 7 && (name[0] == 'S' || name[0] == 'R') && name[5] >= '0' && name[5] <= '2';
        const bool launch = count == 7 && (name[0] == 'L' || name[0] == 'Q') && name[5] >= '0' && name[5] <= '2';
        if (launch || (count == 6 && (name[0] == 'T' || name[0] == 'M')) || selection ||
            (count == 7 && (name[0] == 'M' || name[0] == 'P') && name[5] >= '0' && name[5] < '0' + k_menuCount))
        {
            int tick = 0;
            for (int i = 1; i <= 4; ++i)
            {
                if (name[i] < '0' || name[i] > '9')
                    return false;
                tick = tick * 10 + name[i] - '0';
            }
            if (launch)
            {
                if (tick > 1500)
                    return false;
                auto &g = m_session.g;
                g.practice = name[0] == 'Q';
                g.craft = name[5] - '0';
                g.timer = 4.6f;
                m_session.begin();
                g.timer = tick / 60.f;
                m_screenShot = true;
                return true;
            }
            m_titleTick = tick;
            m_selectionShot = selection;
            m_returnShot = name[0] == 'R';
            m_menuShot = name[0] != 'T';
            m_menuPad = name[0] == 'P';
            m_menuCursor = count == 7 ? name[5] - '0' : 0;
            return true;
        }
        if (count == 4 && name[0] == 'Y' && name[1] >= '0' && name[1] <= '9' && name[2] >= '0' && name[2] <= '9')
        {
            m_diveAngle = (name[1] - '0') * 10 + name[2] - '0';
            if (m_diveAngle != 15 && m_diveAngle != 20 && m_diveAngle != 25)
                return false;
        }
        else if (count == 3 && name[0] == 'Y' && name[1] == 'H')
            m_ceilingRun = true;
        else if (count == 3 && name[0] == 'Y' && name[1] >= '1' && name[1] <= '4')
            m_pitchCurve = name[1] - '0';
        else if (count != 2)
            return false;
        if (name[0] == 'U')
        {
            m_session.start_lesson();
            return true;
        }
        m_reticleRun = name[0] == 'A';
        m_limitRun = name[0] == 'E';
        m_cameraRun = name[0] == 'F';
        m_verticalRun = name[0] == 'Y';
        m_turnRun = name[0] == 'B';
        m_oceanRun = name[0] == 'O' || m_verticalRun || m_turnRun;
        const int stage = m_oceanRun ? 1 : (m_reticleRun || m_limitRun || m_cameraRun ? 2 : name[0] - '0');
        if (stage < 1 || stage > 7)
            return false;
        auto &s = m_session;
        s.g.practice = stage == 2;
        s.stage(stage);
        s.page(Page::Fly);
        const float start[] = {0, 500, 3630, 1800, 5100, 5700, 5100, 9650};
        s.g.s = start[stage];
        if (m_diveAngle)
            s.flight.maxDive = static_cast<float>(m_diveAngle);
        s.combat.seek(s.g);
        s.flight.fixed_camera(s.g);
        return true;
    }

    /// @brief 海上で短い切り返し、端からの反転、斜めの加減速を同じ時刻に再現する
    static Input ocean_input(int a_tick)
    {
        Input demo{};
        if (a_tick >= 60 && a_tick < 168)
            demo.x = a_tick < 87 || a_tick >= 141 ? 1.f : -1.f;
        if (a_tick >= 216 && a_tick < 336)
            demo.x = 1;
        if (a_tick >= 336 && a_tick < 366)
            demo.x = -1;
        if (a_tick >= 432 && a_tick < 528)
        {
            demo.x = a_tick < 456 || a_tick >= 504 ? -.8f : .8f;
            demo.y = -.75f * demo.x;
            demo.throttle = a_tick < 480 ? 1.f : -1.f;
        }
        return demo;
    }

    /// @brief 海上で上下端からの反転、短い操作と停止、斜め入力を60 Hzで再現する
    static Input vertical_input(int a_tick)
    {
        Input demo{};
        if (a_tick >= 60 && a_tick < 246)
            demo.y = a_tick < 120 || a_tick >= 186 ? 1.f : -1.f;
        if (a_tick >= 246 && a_tick < 264)
            demo.y = -1.f;
        if (a_tick >= 312 && a_tick < 324)
            demo.y = .5f;
        if (a_tick >= 360 && a_tick < 372)
            demo.y = -.5f;
        if (a_tick >= 408 && a_tick < 552)
        {
            demo.x = a_tick < 444 || a_tick >= 516 ? .8f : -.8f;
            demo.y = a_tick < 444 || (a_tick >= 480 && a_tick < 516) ? -.6f : .6f;
        }
        return demo;
    }

    void notice(const char *message)
    {
        m_session.g.notice = message;
        m_session.g.noticeTime = 4;
    }
    /// @brief 保存設定の復元、設定の適用と取り消し、撮影時に描画上限を揃える
    void display()
    {
        const auto &s = m_session.g.settings;
        auto current = game_object().display_settings();
        if (!current.has_value())
            return;
        auto d = *current.try_value();
        constexpr unsigned heights[] = {1080, 720, 1440};
        d.height = heights[s.resolution];
        d.width = d.height * 16 / 9;
        d.mode = s.resolution == 0 ? cue::DisplayMode::Borderless : cue::DisplayMode::Windowed;
        d.aspectWidth = 16;
        d.aspectHeight = 9;
        d.isVSyncEnabled = s.vsync;
        d.isTearingAllowed = false;
        d.maxFps = s.frame_limit(m_replay);
        if (d != *current.try_value() && !game_object().set_display_settings(d).has_value())
            notice("表示設定を変更できませんでした");
    }
    void restore()
    {
        bool problem = false;
        auto read = [&](unsigned n)
        {
            auto slot = game_object().load_slot(n);
            if (!slot.has_value())
                problem = true;
            if (slot.has_value() && *slot.try_value())
                return **slot.try_value();
            return std::vector<std::byte>{};
        };
        auto a = read(0), b = read(1);
        m_records.load(m_session.g, a, b);
        if (problem)
            notice("記録を読み込めませんでした");
    }

    /// @brief 雲や地形の上で照準と捕捉マークの色が消えないよう、判定位置を変えず濃紺の縁を足す
    void hud_line(float x, float y, float u, float v, float width, Tint tint, float opacity)
    {
        using Skin = ArcadePalette;
        const auto rgb = tint == Tint::Cyan                           ? Skin::k_cyan
                         : tint == Tint::Gold || tint == Tint::Orange ? Skin::k_amber
                         : tint == Tint::Red                          ? Skin::k_red
                                                                      : Skin::k_white;
        MenuElement e{Skin::k_ink, .92f * opacity};
        e.points[0] = {x * 960, y * 540};
        e.points[1] = {u * 960, v * 540};
        e.count = 2;
        e.thickness = width * 540 + 2;
        draw_ui(e);
        e.rgb = rgb;
        e.alpha = opacity;
        e.thickness -= 2;
        draw_ui(e);
    }

    /// @brief 各画面の装飾と背景を持たない文字を同じ出力解像度で描く
    void draw_ui(const MenuElement &e)
    {
        const cue::UIColor color{((e.rgb >> 16) & 255) / 255.f, ((e.rgb >> 8) & 255) / 255.f, (e.rgb & 255) / 255.f,
                                 e.alpha};
        if (!e.text.empty())
        {
            cue::UIStyle style{};
            style.text = color;
            style.background.a = 0;
            style.padding = 0;
            ui_label({e.points[0].x / 960, e.points[0].y / 540, e.points[1].x / 960, e.points[1].y / 540}, e.text,
                     style);
            return;
        }
        std::array<cue::math::float2, 16> points{};
        for (int i = 0; i < e.count; ++i)
            points[i] = {e.points[i].x / 960, e.points[i].y / 540};
        // 暗転幕は四辺の補間が画面内に入らないよう、描画領域の外側まで広げる
        if (e.rgb == 0 && e.count == 4 && points[0].x == 0 && points[0].y == 0 && points[1].x == 1 &&
            points[1].y == 0 && points[2].x == 1 && points[2].y == 1 && points[3].x == 0 && points[3].y == 1)
            ui_rect({-.01f, -.01f, 1.02f, 1.02f}, color);
        else if (e.count == 2)
            ui_draw_line(points[0], points[1], color, e.thickness);
        else
            ui_polygon(std::span(points).first(e.count), color);
    }

  public:
    void update() override = 0;
    void on_application_focus(bool a_focused) override
    {
        if (!m_replay && !a_focused && m_session.g.page == Page::Fly)
            m_session.page(Page::Pause);
        if (!a_focused)
            m_session.g.resume = 0;
    }

  protected:
    void step()
    {
        if (!m_started)
        {
            m_replay = replay();
            if (!m_replay)
            {
                restore();
                m_session.start_intro();
            }
            display();
            m_started = true;
        }
        auto &s = m_session;
        auto &g = s.g;
        float dt = std::clamp(delta_time_seconds(), 0.f, .1f);
        const bool waiting = m_sceneState != SceneStream::State::Ready;
        if (!waiting)
        {
            if (m_titleTick >= 0)
            {
                const float seconds = m_titleTick / 60.f;
                if (m_selectionShot)
                {
                    s.page(m_returnShot ? Page::MainMenu : Page::Select, m_returnShot ? 0 : m_menuCursor);
                    g.craft = m_menuCursor;
                    g.timer = 3.5f + seconds + (m_returnShot ? k_hangarDuration : 0.f);
                    g.hangarRemaining = std::max(0.f, k_hangarDuration - seconds);
                }
                else if (m_menuShot)
                {
                    // タイトルで1.5秒待ってから開始した場合の構図
                    g.page = Page::MainMenu;
                    g.cursor = m_menuCursor;
                    g.pad = m_menuPad;
                    g.timer = 1.5f + seconds;
                    g.menuTime = std::min(k_menuDuration, seconds);
                }
                else
                {
                    g.intro = std::min(k_introDuration, seconds);
                    g.timer = std::max(0.f, seconds - k_introDuration);
                }
            }
            else if (m_replay && g.lesson != LessonMode::Off)
                s.update({}, 1.f / 60);
            else if (m_pitchCurve)
                advance_pitch_replay(s, m_pitchCurve, m_frame++);
            else if (m_oceanRun)
            {
                // 戦闘や被弾の差を除き、飛行と描画だけを比較する
                constexpr float k_dt = 1.f / 60;
                g.world += k_dt;
                g.timer += k_dt;
                Input demo{};
                if (m_diveAngle)
                    demo = dive_input(m_frame);
                else if (m_turnRun)
                    demo = turn_input(m_frame);
                else if (m_ceilingRun)
                    demo = ceiling_input(m_frame);
                else
                    demo = m_verticalRun ? vertical_input(m_frame) : ocean_input(m_frame);
                ++m_frame;
                s.flight.move(g, demo, s.course, k_dt);
            }
            else if (m_replay && !m_screenShot)
            {
                Input demo{};
                if (g.debugPlay)
                {
                    demo = FlightLesson::demo(g.elapsed, 1.f / 60);
                    demo.gun = m_frame >= 90;
                    demo.missile = m_frame % 24 == 0;
                }
                else if (m_cameraRun)
                {
                    // 中央巡航、右端での加速、減速、反対入力での切り返しを再生する
                    demo.x = m_frame < 60 ? 0.f : m_frame < 300 ? 1.f : -1.f;
                    demo.throttle = m_frame < 60 || m_frame >= 300 ? 0.f : m_frame < 200 ? 1.f : -1.f;
                }
                else if (m_limitRun)
                {
                    // 上昇、上端保持、下降、下端保持、斜め入力を同じ区間で再生する
                    demo.y = m_frame < 150 || m_frame >= 320 ? 1.f : -1.f;
                    demo.x = m_frame >= 320 ? 1.f : 0.f;
                    demo.gun = true;
                }
                else if (m_reticleRun)
                {
                    // 旋回中と照準保持中に発砲し、左端までの機首と弾道を確認する
                    demo.gun = m_frame >= 120 && m_frame < 540;
                    if (m_frame >= 400 && m_frame < 428)
                        demo.x = -1;
                    if (m_frame >= 440 && m_frame < 462)
                        demo.y = 1;
                    if (m_frame >= 120 && m_frame < 140)
                        demo.x = 1;
                    if (m_frame >= 230 && m_frame < 266)
                    {
                        demo.x = -.8f;
                        demo.y = -.6f;
                    }
                }
                else if (m_joinShot)
                {
                    float target = 0;
                    if (g.stage == 6 && g.s >= 5500 && g.s < 7070)
                        target = g.s < 6070 ? -4.f : g.s < 6570 ? 4.f : -4.f;
                    if (g.stage == 6 && g.s > 11950 && g.s < 12740)
                        target = g.s < 12340 ? -4.f : 4.f;
                    const V gap = Course::bypass(g.stage, g.s);
                    if (gap.s)
                        target = gap.x;
                    Flight::steer(demo, g, {target, gap.y, 0}, 1.f / 60);
                    demo.gun = !g.enemies.empty();
                    demo.missile = m_frame % 24 == 0;
                    demo.throttle = g.stage == 6 || (g.stage == 2 && g.s >= 8100 && g.s < 10000) ? 1.f : 0.f;
                    if (g.stage == 2 && g.pursuit == 1)
                        for (const auto &e : g.enemies)
                            if (e.kind == Kind::Ace && !e.shielded)
                            {
                                Flight::steer(demo, g, e.p, 1.f / 60);
                            }
                }
                else
                {
                    demo.gun = m_frame >= 470;
                    demo.missile = m_frame >= 455 && m_frame % 45 == 5;
                    demo.rightRoll = m_frame >= 500 && m_frame % 210 == 157;
                    demo.leftRoll = m_frame >= 500 && m_frame % 210 == 52;
                }
                ++m_frame;
                s.update(demo, 1.f / 60);
            }
            else if (!m_replay)
            {
                auto i = controls(cue::script::require(input()));
                // 製品の解像度確認中は WindowsGame が Enter/Esc を消費する。
                // 確認期限と描画設定の反映を待ち、実効値の一致した場合だけ保存する。
                if (g.confirming && g.settings.resolution != s.original.resolution)
                {
                    i = {};
                    m_confirmTime += dt;
                    if (m_confirmTime >= 16.f)
                    {
                        auto result = game_object().display_settings();
                        constexpr unsigned heights[] = {1080, 720, 1440};
                        i.ok = result.has_value() && result.try_value()->height == heights[g.settings.resolution];
                        i.cancel = !i.ok;
                        g.timer = 0;
                    }
                    else
                    {
                        g.timer = std::min(14.99f, m_confirmTime);
                        dt = 0;
                    }
                }
                else
                    m_confirmTime = 0;
                s.update(i, dt);
            }
            if (s.display)
                display();
            if (!m_replay && s.insert)
                m_records.insert(g);
            if (!m_replay && s.save)
            {
                auto bytes = m_records.encode(g);
                if (!game_object().save_slot(m_records.slot(), bytes).has_value())
                {
                    m_records.failed();
                    notice("記録を保存できませんでした");
                }
            }
            g.best = Records::best(g);
        }
        const bool retry = m_sceneState == SceneStream::State::Failed && controls(cue::script::require(input())).ok;
        m_sceneState = m_view.prepare(game_object(), g, retry);
        if (m_sceneState != SceneStream::State::Ready)
        {
            const bool failed = m_sceneState == SceneStream::State::Failed;
            ui_rect({0, 0, 1, 1}, {.01f, .035f, .08f, 1});
            cue::UIStyle style{};
            style.text = {.5f, .95f, 1, 1};
            ui_label({.3f, .47f, .6f, .08f}, failed ? "読込失敗    Enter / A で再試行" : "LOADING    /    空域を準備中",
                     style);
            return;
        }
        m_view.draw(game_object(), s);
        m_effects.draw(g, s.flight, [&](const MenuElement &element) { draw_ui(element); });
        // 比較撮影では尾部と操作ガイドが重なるため、飛行中の HUD を省く
        if (m_pitchCurve)
        {
            m_view.finish(game_object());
            return;
        }
        Interface{}.draw(
            g,
            [&](float x, float y, float u, float v, float w, Tint color)
            {
                if (g.page == Page::Fly)
                    hud_line(x, y, u, v, w, color, g.hud_opacity());
                else
                    m_view.line(game_object(), x, y, u, v, w, color);
            },
            [&](const MenuElement &element) { draw_ui(element); });
        m_view.finish(game_object());
    }
};
} // namespace av
