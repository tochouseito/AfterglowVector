#pragma once

#include <algorithm>

#include "Flight.h"

namespace av
{
/// @brief 海上の基本操縦。自動実演も手動操作も同じ軸入力から機体と視点を更新する
struct FlightLesson
{
    static constexpr float k_diveStart = 4.f;
    static constexpr float k_end = 10.5f;

    /// @brief 画面座標を記録せず、往路と復路の入力時間をフレーム境界で分割する
    static Input demo(float a_time, float a_dt)
    {
        Input input{};
        if (a_dt <= 0)
            return input;
        const auto stroke = [&](float start, float duration = Flight::k_parallelTime)
        {
            const float first = std::max(a_time, start);
            const float last = std::min(a_time + a_dt, start + duration);
            return std::max(0.f, last - first) / a_dt;
        };
        constexpr float k_climbTime = Flight::k_parallelTime * Course::k_ceiling / Course::flight_limits(1).y;
        // 端へ向かう往路だけ減速距離を加え、到達後も視線が落ち着くまで入力を保つ
        constexpr float k_hold = .35f;
        constexpr float k_outward = 1.f + Flight::k_brakeFraction;
        // 上限から下限までは一続きの入力とし、中央で機首が水平に戻り始めるのを防ぐ
        constexpr float k_diveTime = k_climbTime + Flight::k_parallelTime * k_outward + k_hold;
        input.y = stroke(2.30f, k_climbTime * k_outward + k_hold) - stroke(k_diveStart, k_diveTime) + stroke(6.19f);
        input.x = stroke(6.76f) - stroke(7.44f) - stroke(8.92f) + stroke(9.58f);
        return input;
    }
};
} // namespace av
