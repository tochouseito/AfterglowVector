#pragma once

#include <algorithm>

#include "Session.h"

namespace av
{
/// @brief 同じ位置と速度で、水平からの下降と上昇からの切り返しを 60 Hz で比較する
inline Input dive_input(int a_tick)
{
    Input input{};
    if ((a_tick >= 60 && a_tick < 162) || (a_tick >= 366 && a_tick < 426))
        input.y = 1.f;
    else if ((a_tick >= 198 && a_tick < 330) || (a_tick >= 426 && a_tick < 534))
        input.y = -1.f;
    return input;
}

/// @brief 上限での保持、解除、再入力、下降への切り返しを 60 Hz で再現する
inline Input ceiling_input(int a_tick)
{
    Input input{};
    if ((a_tick >= 60 && a_tick < 168) || (a_tick >= 216 && a_tick < 270))
        input.y = 1.f;
    else if (a_tick >= 270 && a_tick < 306)
        input.y = -1.f;
    return input;
}

/// @brief 海上の比較撮影専用。等速と 1/4 倍速を同じフレーム列から切り出す
inline void advance_pitch_replay(Session &a_session, int a_curve, int a_tick)
{
    constexpr float k_dt = 1.f / 240;
    auto &g = a_session.g;
    g.world += k_dt;
    g.timer += k_dt;
    Input input{};
    if (a_tick >= 180)
        input.y = 1.f;
    a_session.flight.move(g, input, a_session.course, k_dt);

    // 中央から上限までの移動量を中点で折り返し、機体の表示角だけを差し替える
    const float height = std::clamp(g.y / Course::k_ceiling, 0.f, 1.f);
    const float t = 2.f * std::min(height, 1.f - height);
    float pitch{};
    switch (a_curve)
    {
    case 1: // Smoothstep
        pitch = t * t * (3.f - 2.f * t);
        break;
    case 2: // Smootherstep
        pitch = t * t * t * (10.f + t * (6.f * t - 15.f));
        break;
    case 3: // 最大角の付近を長くする
        pitch = t * t * (6.f + t * (3.f * t - 8.f));
        break;
    case 4: // 水平の付近を長くする
        pitch = t * t * t * (4.f - 3.f * t);
        break;
    default:
        return;
    }
    g.pitch = Flight::k_maxClimb * std::clamp(pitch, 0.f, 1.f);

    // 最大角で尾部が下がるため、撮影中だけ画角を広げて固定する
    g.fov = 76.f;
    a_session.flight.fixed_camera(g);
}
} // namespace av
