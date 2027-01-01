#pragma once

#include <algorithm>

#include "Flight.h"

namespace av
{
/// @brief 海上の基本操縦。自動実演も手動操作も同じ軸入力から機体と視点を更新する
struct FlightLesson
{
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
        input.y = stroke(2.30f, k_climbTime) - stroke(3.46f, k_climbTime) - stroke(4.92f) + stroke(5.65f);
        input.x = stroke(6.76f) - stroke(7.44f) - stroke(8.92f) + stroke(9.58f);
        return input;
    }
};
} // namespace av
