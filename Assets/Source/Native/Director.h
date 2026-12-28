#pragma once

#include "Interface.h"
#include "Records.h"
#include "Session.h"
#include "StageView.h"
#include <Script/Behaviour.h>
#include <cstdlib>

namespace av
{
/// @brief CueRuntime が生成する FlightDirector と本編との境界
class Director : public cue::Behaviour
{
    Session m_session;
    StageView m_view;
    Records m_records;
    bool m_started{};
    bool m_replay{};
    int m_frame{};
    float m_confirmTime{};

    // 実機の定点検証専用。ゲーム内の保存、入力、ランキングを一切変更しない
    bool replay()
    {
        char name[8]{};
        size_t count{};
        if (getenv_s(&count, name, sizeof(name), "AFTERGLOW_REPLAY") || count != 2)
            return false;
        int stage = name[0] - '0';
        if (stage < 1 || stage > 7)
            return false;
        auto &s = m_session;
        s.g.practice = stage == 2;
        s.stage(stage);
        s.page(Page::Fly);
        const float start[] = {0, 500, 1350, 1800, 5100, 5700, 5100, 9650};
        s.g.s = start[stage];
        s.combat.seek(s.g);
        s.flight.camera(s.g, s.course, 0);
        return true;
    }

    static Input controls(const cue::GameInputFrame &f)
    {
        using K = cue::GameKey;
        using B = cue::GamepadControlCode;
        auto key = [&](K k) { return f.was_pressed(k); };
        auto down = [&](K k) { return f.is_down(k); };
        Input i;
        i.x = float(down(K::D)) - down(K::A);
        i.y = float(down(K::W)) - down(K::S);
        i.throttle = float(down(K::LeftShift) || down(K::RightShift)) - (down(K::LeftControl) || down(K::RightControl));
        i.gun = down(K::J);
        i.missile = key(K::K);
        i.special = key(K::Space);
        i.leftRoll = key(K::Q);
        i.rightRoll = key(K::E);
        i.up = key(K::Up) || key(K::W);
        i.down = key(K::Down) || key(K::S);
        i.left = key(K::Left) || key(K::A);
        i.right = key(K::Right) || key(K::D);
        i.pause = i.cancel = key(K::Escape);
        i.ok = key(K::Enter);
        i.skip = down(K::Enter);
        for (auto &pad : f.gamepads)
        {
            if (!pad.isConnected)
                continue;
            i.pad = true;
            auto button = [&](B b, unsigned flag = cue::k_inputPressed)
            { return (pad.buttons[static_cast<unsigned>(b)] & flag) != 0; };
            const auto &a = pad.axes;
            float radius = std::hypot(a[0], a[1]);
            if (radius > .15f)
            {
                float scale = std::min(1.f, (radius - .15f) / .85f) / radius;
                i.x += a[0] * scale;
                i.y += a[1] * scale;
            }
            i.throttle = std::clamp(i.throttle + a[5] - a[4], -1.f, 1.f);
            i.up |= button(B::Up);
            i.down |= button(B::Down);
            i.left |= button(B::Left);
            i.right |= button(B::Right);
            i.ok |= button(B::A);
            i.cancel |= button(B::B);
            i.skip |= button(B::A, cue::k_inputDown);
            i.gun |= button(B::X, cue::k_inputDown);
            i.missile |= button(B::A);
            i.special |= button(B::Y);
            i.leftRoll |= button(B::L1);
            i.rightRoll |= button(B::R1);
            i.pause |= button(B::Start);
            break;
        }
        return i;
    }

    void notice(const char *message)
    {
        m_session.g.notice = message;
        m_session.g.noticeTime = 4;
    }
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
        d.maxFps = 60;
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
        display();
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
                restore();
            m_started = true;
        }
        auto &s = m_session;
        auto &g = s.g;
        float dt = std::clamp(delta_time_seconds(), 0.f, .1f);
        if (m_replay)
        {
            Input demo{};
            demo.gun = m_frame >= 470;
            demo.missile = m_frame >= 455 && m_frame % 45 == 5;
            demo.rightRoll = m_frame >= 500 && m_frame % 210 == 157;
            demo.leftRoll = m_frame >= 500 && m_frame % 210 == 52;
            ++m_frame;
            s.update(demo, 1.f / 60);
        }
        else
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
        m_view.draw(game_object(), s);
        Interface{}.draw(
            g, [&](float x, float y, float w, float h, std::string_view text) { ui_label({x, y, w, h}, text); },
            [&](float x, float y, float w, float h, float value) { ui_bar({x, y, w, h}, value); },
            [&](float x, float y, float u, float v, float w, Tint color)
            { m_view.line(game_object(), x, y, u, v, w, color); });
        m_view.finish(game_object());
    }
};
} // namespace av
