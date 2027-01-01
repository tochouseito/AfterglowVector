#pragma once

#include <algorithm>
#include <cmath>

#include "Flight.h"
#include "FlightEffects.h"

namespace av
{
/// @brief 海上の基本操縦。自動実演も手動操作も同じ軸入力から機体と視点を更新する
struct FlightLesson
{
    static constexpr float k_end = 10.5f;
    static constexpr float k_travelTime = .5f;
    float x{}, y{}, pan{}, tilt{}, panRate{}, tiltRate{}, lean{}, leanRate{};
    float horizon{}, horizonRate{};
    float arc{}, arcRate{};
    float rebound{}, reboundRate{};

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

    /// @brief 照準を更新し、旋回の弧に対する上下方向のずれを画面比率で返す
    float update_aim(Game &a_game, float a_dt)
    {
        // 中央からは素早く動き、横端では従来の可動域に収める。戻す間は先行を弱める
        const float margin = 1.f - x * x;
        const float braking = std::clamp(4.f * pan * (pan - x), 0.f, 1.f);
        const float lead = x * (1.f + .76f * margin * margin * (1.f - .75f * braking));
        // 入力位置は動かさず、切り返した勢いだけを遅れて減衰させる
        Flight::spring(rebound, reboundRate, (x - pan) * braking, 4.5f, a_dt);
        const float lateral = std::clamp(lead + .235f * rebound, -1.f, 1.f);

        // 旋回の入りは照準を上げ、水平線の傾きが残る間は下へ振り戻す。縦操作は独立させる
        const float lift = std::max(pan * pan, lead * pan);
        const float dip = std::clamp(horizon * (horizon - x) * margin, 0.f, .36f);
        a_game.aimX = .5f + .134f * lateral;
        const float turnAim = .18f * dip - .105f * lift;
        a_game.aimY = .445f + turnAim - .25f * (y - tilt);
        return turnAim + .09f * pan * pan;
    }

    /// @brief 照準を先行させ、水平線、機体の順に追い付かせる。中立時は移動先を維持する
    void move(Game &g, Flight &a_flight, const Input &a_input, float a_dt)
    {
        const float norm = std::max(1.f, std::hypot(a_input.x, a_input.y));
        const float step = a_dt / (k_travelTime * norm);
        x = std::clamp(x + step * a_input.x, -1.f, 1.f);
        y = std::clamp(y + step * a_input.y, -1.f, 1.f);
        const float turnRate = std::abs(x) < std::abs(pan) ? 6.5f : 12.f;
        Flight::spring(pan, panRate, x, turnRate, a_dt);
        // 照準と視線の追従を変えず、切り返しでは水平線だけ遅れて水平に戻す
        const bool isLeveling = std::abs(x) < std::abs(horizon);
        Flight::spring(horizon, horizonRate, x, isLeveling ? 5.1f : 12.f, a_dt);
        Flight::spring(tilt, tiltRate, y, 10.f, a_dt);
        Flight::spring(a_flight.cx, a_flight.cxRate, x, 7.f, a_dt);
        // 昇降を止めてからも機体はしばらく画面の上下に残り、視線が先に水平へ戻る
        const bool isReturning = std::abs(y) < std::abs(a_flight.cy);
        // 中央付近の微調整には長い減衰を残さない
        const float distance = std::min(1.f, 4.f * std::abs(a_flight.cy));
        const float returnRate = std::lerp(3.6f, a_flight.cy < 0.f ? 1.65f : 2.2f, distance);
        Flight::spring(a_flight.cy, a_flight.cyRate, y, isReturning ? returnRate : 6.f, a_dt);
        const float horizontal = a_flight.cx, vertical = a_flight.cy;
        const V limits = Course::flight_limits(g.stage);
        g.x = limits.x * horizontal;
        g.y = limits.y * vertical;
        g.s += g.speed * a_dt;
        g.world += a_dt;

        // 旋回を始めた翼を水平線が後から追い、戻すときは翼から先に水平へ戻る
        const float roll = g.settings.bank ? -55.f * horizon : 0.f;
        const float bankInput = std::tanh(4.f * (x - pan));
        const float counterBank = std::clamp(-pan * bankInput * 4.f, 0.f, 1.f);
        Flight::spring(lean, leanRate, bankInput * (1.f - .34f * counterBank), 19.f, a_dt);
        g.bank = roll - 24.f * lean;
        a_flight.cameraBank = roll;
        auto &view = a_flight.view;
        view.orient(-.28f * pan, (.32f - .035f * tilt) * tilt, roll * k_rad, g.fov);

        const float aimShift = update_aim(g, a_dt);
        const float arm = Flight::k_cruiseArm + .7f * (std::abs(x - horizontal) + std::abs(y - vertical));
        const float span = 2.f * arm * view.tangent;
        const float centerX = .5f + .10f * horizontal + .055f * x;
        // 斜め移動では傾いた翼と尾部の余白を確保し、上下端への変位と旋回時の変位を重ねない
        const float side = std::min(1.f, horizontal * horizontal + lean * lean);
        const float rise = (vertical > 0 ? .175f : .15f) * vertical * (1.f - .48f * side);
        // 横移動が止まる直前まで上昇を続け、切り返してもすぐには弧を解かない
        Flight::spring(arc, arcRate, horizontal * horizontal, 14.f, a_dt);
        // 横端で入力を保持しても上部の操作案内に翼端が掛からないよう上昇を緩める
        const float edge = std::max(0.f, (arc - .65f) / .35f);
        const float turnRise = (.18f * arc - .03f * edge * edge) * (1.f - std::abs(vertical));
        // 機首が照準を追うと尾部は逆向きに振れる。尾部までの距離に応じて旋回の弧を保つ
        const float tailLength = -JetMounts::for_craft(g.craft).nozzle.s;
        const float centerY = .53f - rise - turnRise + aimShift * (tailLength / arm);
        const V player = absolute(g.stage, {g.x, g.y, g.s});
        const V behind = offset(player, view.forward, -arm);
        view.eye = offset(offset(behind, view.right, (.5f - centerX) * span * k_aspect),
                          view.up, (centerY - .5f) * span);
        a_flight.distance = arm;
        g.sight = a_flight.project_sight(g, Flight::k_sightRange, g.aimX, g.aimY);
    }
};
} // namespace av
