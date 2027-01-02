#pragma once

#include <algorithm>

#include "Flight.h"

namespace av
{
/// @brief 海上の基本操縦。自動実演も手動操作も同じ軸入力から機体と視点を更新する
struct FlightLesson
{
    // 海上で両端まで動かし、入力を離して水平を見せてから次の操作を始める
    static constexpr float k_climbStart = 2.1f, k_climbEnd = 3.4f;
    static constexpr float k_diveStart = 3.8f, k_diveEnd = 5.5f;
    static constexpr float k_returnStart = 6.19f;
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
            // 累積時刻の丸めで解除後に微小な軸入力が 1 フレームだけ残るのを防ぐ
            const float fraction = std::clamp((last - first) / a_dt, 0.f, 1.f);
            return fraction < .01f ? 0.f : fraction > .99f ? 1.f : fraction;
        };
        // 上限から下限までは一続きの入力とし、中央で機首が水平に戻り始めるのを防ぐ
        input.y = stroke(k_climbStart, k_climbEnd - k_climbStart) - stroke(k_diveStart, k_diveEnd - k_diveStart) +
                  stroke(k_returnStart);
        input.x = stroke(6.76f) - stroke(7.44f) - stroke(8.92f) + stroke(9.58f);
        return input;
    }
};
} // namespace av
