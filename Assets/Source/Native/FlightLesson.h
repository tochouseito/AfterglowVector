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
        const auto stroke = [&](float start)
        {
            const float first = std::max(a_time, start);
            const float last = std::min(a_time + a_dt, start + Flight::k_parallelTime);
            return std::max(0.f, last - first) / a_dt;
        };
        input.y = stroke(2.30f) - stroke(2.96f) - stroke(3.92f) + stroke(4.65f);
        input.x = stroke(5.76f) - stroke(6.44f) - stroke(7.92f) + stroke(8.58f);
        return input;
    }

    /// @brief 入力分だけ平行移動し、同じ更新内でカメラを自機と同じ高さの真後ろに置く
    static void move(Game &a_game, Flight &a_flight, const Input &a_input, float a_dt)
    {
        Flight::move_parallel(a_game, a_input.x, a_input.y, a_dt);
        a_game.s += a_game.speed * a_dt;
        a_game.world += a_dt;
        a_flight.fixed_camera(a_game);
    }
};
} // namespace av
