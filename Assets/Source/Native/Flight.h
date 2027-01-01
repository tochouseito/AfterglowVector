#pragma once
#include "Course.h"

namespace av
{
inline constexpr float k_rad = .01745329252f, k_aspect = 16.f / 9;
inline float approach(float a_now, float a_to, float a_delta)
{
    return a_now + std::clamp(a_to - a_now, -a_delta, a_delta);
}
inline V absolute(int a_stage, V a_p)
{
    V p = Course::center(a_stage, a_p.s);
    return {a_p.x + p.x, a_p.y + p.y, a_p.s};
}
inline V offset(V a_p, V a_d, float a_scale = 1)
{
    return {a_p.x + a_d.x * a_scale, a_p.y + a_d.y * a_scale, a_p.s + a_d.s * a_scale};
}
inline float dot(V a, V b)
{
    return a.x * b.x + a.y * b.y + a.s * b.s;
}

/// @brief +s 前方の座標から、描画と照準が共有する投影を作る
struct View
{
    V eye{}, forward{}, right{}, up{};
    float yaw{}, pitch{}, roll{}, tangent{};
    void orient(float a_yaw, float a_pitch, float a_roll, float a_fov)
    {
        yaw = a_yaw;
        pitch = a_pitch;
        roll = a_roll;
        tangent = std::tan(.5f * k_rad * a_fov);
        float x = std::sin(yaw), z = std::cos(yaw), y = std::sin(pitch), h = std::cos(pitch);
        forward = {x * h, y, z * h};
        V r{z, 0, -x}, u{-x * y, h, -z * y};
        right = offset(offset({}, r, std::cos(roll)), u, std::sin(roll));
        up = offset(offset({}, u, std::cos(roll)), r, -std::sin(roll));
    }
    Screen project(V a_world) const
    {
        const auto d = offset(a_world, eye, -1);
        const float z = dot(d, forward), span = 2 * tangent * std::max(.05f, z);
        return {.5f + dot(d, right) / (span * k_aspect), .5f - dot(d, up) / span, z};
    }
    /// @brief カメラ奥行きが 1 の画面座標への視線を返す
    V ray(float a_x, float a_y) const
    {
        return offset(offset(forward, right, (a_x - .5f) * 2 * tangent * k_aspect), up, (.5f - a_y) * 2 * tangent);
    }
    /// @brief 画面座標を指定したカメラ奥行きの空間位置に変換する
    V point(float a_x, float a_y, float a_z) const
    {
        return offset(eye, ray(a_x, a_y), a_z);
    }
};

struct Flight
{
    static constexpr float k_cruiseArm = 14.2f;
    static constexpr float k_cameraHeight = 2.25f;
    static constexpr V k_cameraOffset{0.f, k_cameraHeight, -k_cruiseArm};
    static constexpr float k_parallelTime = .5f;
    static constexpr float k_sightRange = 600.f;
    static constexpr float k_maxBank = 20.f;
    static constexpr float k_maxClimb = 5.f, k_maxDive = 4.f;
    float spin{}, cool{}, recover{}, motion{}, bankRate{};
    float pitchLead{}, pitchFollow{}, filteredPitch{};
    int direction{};
    View view{};

    /// @brief 固定照準なので、再生時も機体から通過点までの残距離を軸入力に変換する
    static void steer(Input &a_input, const Game &a_game, V a_target, float a_dt)
    {
        const V limits = Course::flight_limits(a_game.stage);
        const float scale = a_dt > 0 ? k_parallelTime / a_dt : 0.f;
        a_input.x = std::clamp((a_target.x - a_game.x) * scale / limits.x, -1.f, 1.f);
        a_input.y = std::clamp((a_target.y - a_game.y) * scale / limits.y, -1.f, 1.f);
        if (a_game.settings.invert)
            a_input.y = -a_input.y;
    }

    /// @brief カメラと照準から独立して機体、翼端、噴射口、ミサイル発射位置を傾ける
    static View aircraft(const Game &a_game)
    {
        View body;
        body.orient(0.f, a_game.pitch * k_rad, a_game.bank * k_rad, a_game.fov);
        return body;
    }

    /// @brief 全空域共通の平行移動。地形に押し戻されたときも補正後の位置から動かす
    static void move_parallel(Game &a_game, float a_x, float a_y, float a_dt, float a_climbScale = 1.f)
    {
        const V limits = Course::flight_limits(a_game.stage);
        const float step = a_dt / (k_parallelTime * std::max(1.f, std::hypot(a_x, a_y)));
        a_game.x = std::clamp(a_game.x + limits.x * step * a_x, -limits.x, limits.x);
        // 撮影時に上限を広げても、1 秒あたりの上昇量は通常の空域に合わせる
        const float ceiling = limits.y * a_climbScale;
        a_game.y = std::clamp(a_game.y + limits.y * step * a_y, -limits.y, ceiling);
        // 積算誤差で最後の 1 フレームだけ微小な上昇が残るのを防ぐ
        if (a_y > 0.f && ceiling - a_game.y < .0001f)
            a_game.y = ceiling;
        a_game.roll = 0.f;
    }

    /// @brief 地形による押し戻しを除き、実際に操縦で移動できた分を各軸の速度比に直す
    static float movement_ratio(float a_request, float a_actual, float a_scale)
    {
        const float travel = std::clamp(a_actual, std::min(0.f, a_request), std::max(0.f, a_request));
        return std::clamp(travel * a_scale, -1.f, 1.f);
    }

    /// @brief バンクは従来の臨界減衰で反転と水平復帰の角速度を連続に保つ
    static void tilt(float &a_angle, float &a_rate, float a_target, float a_dt)
    {
        constexpr float k_response = 24.f;
        const float error = a_angle - a_target;
        const float step = (a_rate + k_response * error) * a_dt;
        const float decay = std::exp(-k_response * a_dt);
        a_angle = a_target + (error + step) * decay;
        a_rate = (a_rate - k_response * step) * decay;
        if (a_target == 0 && std::abs(a_angle) < .01f && std::abs(a_rate) < .2f)
            a_angle = a_rate = 0.f;
    }

    /// @brief 機首は一次遅れを3段重ね、入力が反転しても角度、角速度、角加速度を滑らかにつなぐ
    void update_pitch(float &a_pitch, float a_target, float a_dt)
    {
        constexpr float k_response = 22.5f;
        // 先行角に応じて追従量が変わるため、低い更新頻度でも同じ刻みで減速を評価する
        const int steps = std::max(1, static_cast<int>(std::ceil(a_dt * 120.f)));
        const float t = k_response * a_dt / steps;
        const float decay = std::exp(-t);
        for (int i = 0; i < steps; ++i)
        {
            float target = a_target;
            // 最大角へ傾けるときだけ先行角の後半を緩め、切り返しと水平復帰には遅れを足さない
            if ((a_target - pitchLead) * pitchLead > 0.f)
            {
                const float limit = pitchLead > 0.f ? k_maxClimb : k_maxDive;
                const float x = std::clamp((std::abs(pitchLead) / limit - .4f) / .6f, 0.f, 1.f);
                const float ease = x * x * (3.f - 2.f * x);
                target += (pitchLead - a_target) * (.65f * ease);
            }
            const float lead = pitchLead - target;
            const float follow = pitchFollow - target;
            a_pitch = target + (a_pitch - target + t * (follow + .5f * t * lead)) * decay;
            pitchFollow = target + (follow + t * lead) * decay;
            pitchLead = target + lead * decay;
        }
        if (a_target == 0 && std::max({std::abs(a_pitch), std::abs(pitchFollow), std::abs(pitchLead)}) < .005f)
            a_pitch = pitchFollow = pitchLead = 0.f;
    }

    /// @brief 上昇後半は残りの高さに応じて機首を戻し、上限からの下降は水平姿勢から始める
    float flight_pitch(float a_vertical, float a_height, float a_ceiling, float a_dt)
    {
        if (a_height >= a_ceiling)
        {
            pitchLead = pitchFollow = filteredPitch = 0.f;
            return 0.f;
        }
        // 高度による補正を次フレームのフィルターへ戻すと、更新頻度によって戻り方が変わる
        update_pitch(filteredPitch, (a_vertical > 0 ? k_maxClimb : k_maxDive) * a_vertical, a_dt);
        if (filteredPitch <= 0.f)
            return filteredPitch;
        const float t = std::clamp(2.f * (a_ceiling - a_height) / a_ceiling, 0.f, 1.f);
        return filteredPitch * (t * t * (3.f - 2.f * t));
    }

    /// @brief 移動と地形補正を終えた機体を後方の少し高い位置から追い、照準を進行軸の延長上に置く
    void fixed_camera(Game &a_game)
    {
        view.orient(0.f, 0.f, 0.f, a_game.fov);
        const V player{a_game.x, a_game.y, a_game.s};
        view.eye = offset(absolute(a_game.stage, player), k_cameraOffset);
        const V target = offset(player, view.forward, k_sightRange);
        a_game.sight = {target, view.project(absolute(a_game.stage, target))};
    }

    /// @brief 通路を抜ける瞬間は視点を動かさず、カメラと尾部の間に残った壁を描画範囲から外す
    float near_plane(const Game &a_game, const Course &a_course) const
    {
        constexpr float k_near = .08f;
        if (a_game.page != Page::Fly && a_game.page != Page::Pause)
            return k_near;
        const V player{a_game.x, a_game.y, a_game.s};
        const float clear = a_course.camera_distance(a_game.stage, player, offset(player, k_cameraOffset));
        // 全長12 mの機体の後ろに余白を残す
        return std::clamp(k_cruiseArm - clear, k_near, k_cruiseArm - 6.5f);
    }

    /// @brief 回避の有効時間を従来の回転角で判定し、描画姿勢には反映しない
    float roll_angle() const
    {
        return spin > 0 ? -direction * (.6f - spin) * 600 : 0.f;
    }

    /// @brief 地形との接触による減速と復帰時間を設定する
    void constrain(Game &a_game, Course &a_course, float a_dt, float a_climbScale = 1.f)
    {
        a_course.constrain(a_game, a_dt, a_climbScale);
        if (a_game.terrainHit)
        {
            a_game.speed = 65;
            recover = .4f;
        }
    }

    /// @brief 全モードでゲーム内時間を使い、移動、地形補正、固定追従の順で更新する
    void move(Game &g, const Input &i, Course &a_course, float dt, float a_climbScale = 1.f)
    {
        const float top = k_top[g.craft] - 100, target = 100 + i.throttle * (i.throttle < 0 ? 35 : top);
        float rate =
            i.throttle == 0 ? (g.speed > 100 ? top : 35) / .8f : (i.throttle > 0 ? top / (1 + .3f * g.craft) : 50);
        if (recover > 0)
            rate = std::abs(target - g.speed) / std::max(dt, recover);
        recover = std::max(0.f, recover - dt);
        g.speed = approach(g.speed, target, rate * dt);
        g.s = std::min(g.length, g.s + g.speed * dt);
        const float fov = 58 + (g.speed - 100) * (g.speed < 100 ? 4.f / 35 : 10 / top);
        // 加速時は早めに開き、減速時はゆっくり戻す。接触で速度が急変しても画角を跳ねさせない
        const bool isWidening = fov > g.fov;
        const float lag = std::exp2(-dt / (isWidening ? .075f : .12f));
        g.fov = approach(g.fov, std::lerp(fov, g.fov, lag), dt * (isWidening ? 28.57f : 20.f));
        cool = std::max(0.f, cool - dt);
        if (cool == 0 && i.leftRoll != i.rightRoll)
        {
            direction = i.rightRoll ? 1 : -1;
            spin = .6f;
            cool = 1.4f;
        }
        const float step = std::min(spin, dt);
        spin -= step;
        const float shift = direction * step * 4.f / .6f;
        const float x = g.x, y = g.y;
        move_parallel(g, i.x, g.settings.invert ? -i.y : i.y, dt, a_climbScale);
        g.x += shift;
        const float requestedX = g.x - x, requestedY = g.y - y;
        constrain(g, a_course, dt, a_climbScale);
        // 航跡は姿勢に依存させず、地形で制限された後の実移動量から求める
        const V limits = Course::flight_limits(g.stage);
        const float scale = dt > 0 ? k_parallelTime / dt : 0.f;
        motion = std::hypot((g.x - x) / limits.x, (g.y - y) / limits.y) * scale;
        // 移動端では押し続けていても、止まった軸だけを水平に戻す
        const float lateral = movement_ratio(requestedX, g.x - x, scale / limits.x);
        const float vertical = movement_ratio(requestedY, g.y - y, scale / limits.y);
        tilt(g.bank, bankRate, -k_maxBank * lateral, dt);
        g.pitch = flight_pitch(vertical, g.y, limits.y * a_climbScale, dt);
        fixed_camera(g);
    }
};
} // namespace av
