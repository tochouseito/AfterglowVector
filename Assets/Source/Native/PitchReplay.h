#pragma once

#include <algorithm>

#include "Session.h"

namespace av
{
/// @brief 海上の連続旋回、短い修正、上下端での保持と解除を、巡航速度のまま 60 Hz で再生する
inline Input turn_input(int a_tick)
{
    // 手動で推定したスティックの倒し方。実際の飛行処理には時刻や画面上の座標を渡さない
    struct Stroke
    {
        int tick;
        float x, y;
    };
    constexpr Stroke k_strokes[] = {
        {0, 0, 0},       {36, 0, 0},       {51, .28f, .25f}, {76, .26f, .27f}, {97, .53f, .85f},
        {117, .42f, .8f}, {129, .20f, .1f}, {147, -.22f, -.34f}, {170, -.78f, -.39f}, {183, -.76f, -.1f},
        {197, -.38f, .06f}, {211, -.34f, .06f}, {236, -.27f, -.5f}, {245, -.7f, -.2f}, {257, -.45f, 0},
        {274, .32f, .03f}, {295, .45f, .04f}, {322, .51f, 0}, {351, 1, 0}, {356, 1, 0},
        {372, .44f, .03f}, {384, .16f, .08f}, {400, -.38f, .08f}, {422, -.98f, 0}, {428, -.96f, 0},
        {442, -.53f, -.35f}, {455, -.22f, .4f}, {467, -.04f, .42f}, {482, .12f, -.34f}, {504, 0, 0},
        {558, 0, 0}, {561, 0, 1}, {639, 0, 1}, {642, 0, 0}, {672, 0, 0}, {675, 0, -1}, {786, 0, -1},
        {789, 0, 0}, {843, 0, 0}, {847, 1, 0}, {920, 1, 0}, {925, -1, 0}, {1000, -1, 0}, {1005, 0, 0}};
    Input input{};
    Stroke previous = k_strokes[0];
    for (const auto &end : k_strokes)
    {
        if (a_tick < end.tick && a_tick >= previous.tick)
        {
            const float t = static_cast<float>(a_tick - previous.tick) / (end.tick - previous.tick);
            input.x = std::lerp(previous.x, end.x, t);
            input.y = std::lerp(previous.y, end.y, t);
            break;
        }
        previous = end;
    }
    return input;
}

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
