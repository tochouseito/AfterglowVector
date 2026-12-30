#pragma once
#include "GameTypes.h"
#include <Foundation/GameInput.h>

namespace av
{
/// @brief CueEngine の入力スナップショットを操縦・メニュー操作へ変換する
inline Input controls(const cue::GameInputFrame &f)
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
    i.routeLeft = key(K::Left);
    i.routeRight = key(K::Right);
    i.left = i.routeLeft || key(K::A);
    i.right = i.routeRight || key(K::D);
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
        // WindowsGameInput がスティックの遊びを除いているので二重に補正しない
        i.x += a[0];
        i.y += a[1];
        i.throttle = std::clamp(i.throttle + a[5] - a[4], -1.f, 1.f);
        i.up |= button(B::Up);
        i.down |= button(B::Down);
        i.routeLeft |= button(B::Left);
        i.routeRight |= button(B::Right);
        i.left |= i.routeLeft;
        i.right |= i.routeRight;
        i.ok |= button(B::A);
        i.cancel |= button(B::B);
        i.skip |= button(B::A, cue::k_inputDown);
        i.gun |= button(B::X, cue::k_inputDown);
        i.missile |= button(B::A);
        i.special |= button(B::Y);
        i.leftRoll |= button(B::L1);
        i.rightRoll |= button(B::R1);
        i.start = button(B::Start);
        i.pause |= i.start;
        break;
    }
    return i;
}

} // namespace av
