#pragma once

#include <algorithm>
#include <cmath>

#include "Flight.h"

namespace av
{
/// @brief 海上の基本操縦。自動実演も手動操作も同じ軸入力から機体と視点を更新する
struct FlightLesson
{
    static constexpr float k_end = 10.5f;
    static constexpr float k_travelTime = .5f;

    /// @brief 画面座標を記録せず、往路と復路の入力時間をフレーム境界で分割する
    static Input demo(float a_time, float a_dt)
    {
        Input input{};
        if (a_dt <= 0)
            return input;
        const auto stroke = [&](float start)
        {
            const float first = std::max(a_time, start);
            const float last = std::min(a_time + a_dt, start + k_travelTime);
            return std::max(0.f, last - first) / a_dt;
        };
        input.y = stroke(2.30f) - stroke(2.96f) - stroke(3.92f) + stroke(4.65f);
        input.x = stroke(5.76f) - stroke(6.44f) - stroke(7.92f) + stroke(8.58f);
        return input;
    }

    /// @brief 入力分だけ平行移動し、同じ更新内でカメラを自機と同じ高さの真後ろに置く
    static void move(Game &a_game, Flight &a_flight, const Input &a_input, float a_dt)
    {
        const float norm = std::max(1.f, std::hypot(a_input.x, a_input.y));
        const float step = a_dt / (k_travelTime * norm);
        a_flight.cx = std::clamp(a_flight.cx + step * a_input.x, -1.f, 1.f);
        a_flight.cy = std::clamp(a_flight.cy + step * a_input.y, -1.f, 1.f);
        const V limits = Course::flight_limits(a_game.stage);
        a_game.x = limits.x * a_flight.cx;
        a_game.y = limits.y * a_flight.cy;
        a_game.s += a_game.speed * a_dt;
        a_game.world += a_dt;
        a_game.bank = a_game.roll = a_flight.cameraBank = 0.f;

        auto &view = a_flight.view;
        view.orient(0.f, 0.f, 0.f, a_game.fov);
        a_flight.distance = Flight::k_cruiseArm;
        const V player{a_game.x, a_game.y, a_game.s};
        view.eye = offset(absolute(a_game.stage, player), view.forward, -a_flight.distance);

        // 機首は常に進行軸と平行に保ち、照準はその延長上に置く
        const V target = offset(player, view.forward, Flight::k_sightRange);
        a_game.sight = {target, view.project(absolute(a_game.stage, target))};
        a_game.aimX = a_game.sight.screen.x;
        a_game.aimY = a_game.sight.screen.y;
    }
};
} // namespace av
