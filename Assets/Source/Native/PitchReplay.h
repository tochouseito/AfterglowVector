#pragma once

#include <algorithm>

#include "Session.h"

namespace av
{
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
    constexpr float k_climbScale = 2.f;
    a_session.flight.move(g, input, a_session.course, k_dt, k_climbScale);

    // 中央から上限までの移動量を中点で折り返し、機体の表示角だけを差し替える
    const float ceiling = Course::flight_limits(g.stage).y * k_climbScale;
    const float height = std::clamp(g.y / ceiling, 0.f, 1.f);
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
    constexpr float k_previewClimb = 25.f;
    g.pitch = k_previewClimb * std::clamp(pitch, 0.f, 1.f);

    // 最大角で尾部が下がるため、撮影中だけ画角を広げて固定する
    g.fov = 76.f;
    a_session.flight.fixed_camera(g);
}
} // namespace av
