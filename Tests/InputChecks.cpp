#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../Assets/Source/Native/Controls.h"
#include "../Assets/Source/Native/Session.h"
#include <cassert>
#include <cmath>

int main()
{
    using Key = cue::GameKey;
    using B = cue::GamepadControlCode;
    cue::GameInputFrame f{};
    constexpr auto press = cue::k_inputDown | cue::k_inputPressed;
    for (Key k : {Key::W, Key::D, Key::J, Key::K, Key::E, Key::Space, Key::LeftShift})
        f.keys[static_cast<unsigned>(k)] = press;
    auto i = av::controls(f);
    assert(i.gun && i.missile && i.special && i.rightRoll && !i.leftRoll && i.throttle == 1 && i.x == 1 && i.y == 1);
    f.keys[static_cast<unsigned>(Key::K)] = cue::k_inputDown;
    assert(!av::controls(f).missile);
    f = {};
    av::Session s;
    s.start_intro();
    f.keys[static_cast<unsigned>(Key::Enter)] = press;
    s.update(av::controls(f), 1.f / 60);
    f.keys[static_cast<unsigned>(Key::Enter)] = cue::k_inputDown;
    s.update(av::controls(f), 1.f / 60);
    assert(s.g.page == av::Page::Title && s.g.intro == av::k_introDuration && s.g.timer > 0);
    f = {};
    f.keys[static_cast<unsigned>(Key::Escape)] = press;
    s.update(av::controls(f), 1.f / 60);
    assert(s.g.page == av::Page::Title);
    f = {};
    f.keys[static_cast<unsigned>(Key::Enter)] = press;
    s.update(av::controls(f), 1.f / 60);
    f.keys[static_cast<unsigned>(Key::Enter)] = cue::k_inputDown;
    for (int t = 0; t < 115; ++t)
        s.update(av::controls(f), 1.f / 60);
    assert(s.g.page == av::Page::MainMenu && s.g.cursor == 0);
    f = {};
    auto &pad = f.gamepads[1];
    pad.isConnected = true;
    s.start_intro();
    pad.buttons[static_cast<unsigned>(B::A)] = press;
    s.update(av::controls(f), 1.f / 60);
    pad.buttons[static_cast<unsigned>(B::A)] = cue::k_inputDown;
    s.update(av::controls(f), 1.f / 60);
    assert(s.g.page == av::Page::Title && s.g.intro == av::k_introDuration && s.g.timer > 0 && s.g.pad);
    pad.buttons = {};
    auto tap = [&](B b)
    {
        pad.buttons[static_cast<unsigned>(b)] = press;
        s.update(av::controls(f), 1.f / 60);
        pad.buttons = {};
        s.update(av::controls(f), 1.f / 60);
    };
    tap(B::A);
    assert(s.g.page == av::Page::MainMenu);
    for (int tick = 0; tick < 110; ++tick)
        s.update(av::controls(f), 1.f / 60);
    tap(B::B);
    assert(s.g.page == av::Page::Title && s.g.intro == av::k_introDuration);
    s.start_intro();
    tap(B::Start);
    assert(s.g.page == av::Page::Title && s.g.intro == av::k_introDuration);
    tap(B::Start);
    assert(s.g.page == av::Page::MainMenu);
    for (int tick = 0; tick < 110; ++tick)
        s.update(av::controls(f), 1.f / 60);
    tap(B::Up);
    tap(B::Up);
    tap(B::A);
    tap(B::Up);
    tap(B::Left);
    assert(s.g.page == av::Page::StageSelect && s.g.cursor == av::k_stageCount - 1 && s.g.craft == 2);
    tap(B::A);
    assert(s.g.page == av::Page::Fly && s.g.stage == 7 && s.g.craft == 2 && s.g.ammo == 12);
    tap(B::Start);
    tap(B::Down);
    tap(B::Down);
    tap(B::A);
    tap(B::Right);
    tap(B::A);
    assert(s.g.page == av::Page::StageSelect && s.g.cursor == av::k_stageCount - 1 && s.g.craft == 2);
    tap(B::Right);
    tap(B::B);
    assert(s.g.page == av::Page::MainMenu && !s.g.debugPlay);
    tap(B::Down);
    tap(B::Down);
    tap(B::Down);
    tap(B::A);
    tap(B::Right);
    tap(B::A);
    assert(s.g.page == av::Page::Select && s.g.hangarRemaining > 0 && s.g.craft == 0);
    for (int tick = 0; tick < 66; ++tick)
        s.update(av::controls(f), 1.f / 60);
    tap(B::Right);
    tap(B::A);
    tap(B::A);
    assert(s.g.practice && s.g.craft == 1 && s.g.page == av::Page::Launch);
    for (int t = 0; t < 305; ++t)
        s.update(av::controls(f), 1.f / 60);
    assert(s.g.page == av::Page::Fly);
    pad.axes = {.1f, .7f, 0, 0, .25f, .75f};
    auto stick = av::controls(f);
    assert(stick.x == .1f && stick.y == .7f && stick.throttle == .5f);
    tap(B::L1);
    assert(s.g.x < 0 && s.g.y > 0 && s.flight.roll_angle() > 0);
    assert(s.g.roll == 0);
    assert(s.g.pitch > 0 && s.flight.view.pitch > 0);
    assert(s.flight.view.eye.y < s.g.y + av::k_railHeight + av::Flight::k_cameraHeight);
    pad.axes = {};
    tap(B::Start);
    assert(s.g.page == av::Page::Pause);
    tap(B::B);
    for (int t = 0; t < 65; ++t)
        s.update(av::controls(f), 1.f / 60);
    assert(s.g.page == av::Page::Fly);
    // 回避入力と分離して、左右のスティック操作だけで機首と追従視点が動くことを確認する
    for (float sign : {-1.f, 1.f})
    {
        s.start_lesson();
        tap(B::A);
        pad.axes[0] = .75f * sign;
        for (int t = 0; t < 12; ++t)
            s.update(av::controls(f), 1.f / 60);
        const auto &view = s.flight.view;
        assert(s.g.x * sign > 0 && s.g.yaw * sign > 0 && s.g.bank * sign < 0);
        assert((s.g.x - view.eye.x) * sign > 0 && view.roll * sign < 0);
        const float yaw = s.g.yaw, bank = s.g.bank, roll = view.roll;
        pad.axes = {};
        s.update(av::controls(f), 1.f / 60);
        assert(s.g.yaw * sign > 0 && s.g.bank * sign < 0 && view.roll * sign < 0);
        for (int t = 1; t < 60; ++t)
            s.update(av::controls(f), 1.f / 60);
        assert(std::abs(s.g.yaw) < std::abs(yaw) && std::abs(s.g.bank) < std::abs(bank));
        assert(std::abs(view.roll) < std::abs(roll));
    }
    for (B b : {B::X, B::A, B::Y, B::R1})
        pad.buttons[static_cast<unsigned>(b)] = press;
    auto attack = av::controls(f);
    assert(attack.gun && attack.missile && attack.special && attack.rightRoll);
    pad.isConnected = false;
    auto idle = av::controls(f);
    assert(!idle.gun && !idle.ok && !idle.pad && !idle.special);
}
