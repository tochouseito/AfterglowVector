#pragma once
#include <algorithm>
#include <cmath>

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
    // 追従計算の基準距離と描画用の後方距離。横移動と高度は別々に追従させる
    static constexpr float k_followArm = 19.5f, k_cruiseArm = 13.5f;
    static constexpr float k_cameraHeight = 2.7f;
    // 上昇中は視点を低く残し、入力解除後は尾翼とステージ名の余白を保つ高さまで戻す
    static constexpr float k_cameraCeiling = Course::k_ceiling * .55f;
    static constexpr float k_neutralCeiling = Course::k_ceiling - 5.f;
    static constexpr float k_climbLag = 12.f, k_diveLag = 7.3f;
    static constexpr float k_climbOffset = 1.25f;
    // 下降中の見下ろし用。機首を起こすにつれて視点も下げ、尾翼の余白を保つ
    static constexpr float k_diveViewHeight = 12.f, k_holdViewHeight = 10.6f;
    static constexpr float k_parallelTime = .5f;
    static constexpr float k_brakeFraction = .25f;
    static constexpr float k_sightRange = 600.f;
    static constexpr float k_maxBank = 58.f, k_maxRoll = 48.f;
    static constexpr float k_maxClimb = 25.f, k_maxDive = 25.f;
    static constexpr float k_holdPitch = 12.f, k_pitchRateLimit = 90.f;
    float spin{}, cool{}, recover{}, motion{};
    float pitchCommand{}, pitchRate{}, maxDive{k_maxDive};
    // 連続下降を開始した高度。中央より下の短い下降では 0 とする
    float diveOrigin{}, diveTravel{};
    float heightLag{}, followSpeed{}, cameraLag{};
    float edgeOffset{}, edgeSpeed{};
    float neutralTime{}, neutralLag{}, levelTime{};
    float followPitch{}, previousPitchTarget{};
    int direction{};
    View view{};

    /// @brief 再生時も機体から通過点までの残距離を軸入力に変換する
    static void steer(Input &a_input, const Game &a_game, V a_target, float a_dt)
    {
        const V limits = Course::flight_limits(a_game.stage);
        const float scale = a_dt > 0 ? k_parallelTime / a_dt : 0.f;
        a_input.x = std::clamp((a_target.x - a_game.x) * scale / limits.x, -1.f, 1.f);
        a_input.y = std::clamp((a_target.y - a_game.y) * scale / limits.y, -1.f, 1.f);
        if (a_game.settings.invert)
            a_input.y = -a_input.y;
    }

    /// @brief 描画、照準、翼端や武装の取付位置で同じ機体姿勢を使う
    static View aircraft(const Game &a_game)
    {
        View body;
        body.orient(a_game.yaw * k_rad, a_game.pitch * k_rad, a_game.bank * k_rad, a_game.fov);
        return body;
    }

    /// @brief 端の手前だけ等減速度で止める。反転時は反対の端までの距離を使い、即座に離れられる
    static float move_vertical(float a_y, float a_travel, float a_limit)
    {
        a_y = std::clamp(a_y, -a_limit, Course::k_ceiling);
        if (a_travel == 0.f)
            return a_y;
        const float edge = a_travel > 0.f ? Course::k_ceiling : -a_limit;
        const float band = std::abs(edge) * k_brakeFraction;
        const float distance = std::abs(edge - a_y);
        const float step = std::abs(a_travel);
        if (distance >= band + step)
            return a_y + a_travel;
        // 等速換算の残り距離から 1 フレーム分を引く。減速区間を通過する時間は等速時の 2 倍
        const float remaining = distance > band ? distance + band : 2.f * std::sqrt(band * distance);
        const float left = std::max(0.f, remaining - step);
        const float gap = left * left / (4.f * band);
        return gap < .00001f ? edge : edge - std::copysign(gap, edge);
    }

    /// @brief 全空域共通の平行移動。地形に押し戻されたときも補正後の位置から動かす
    static void move_parallel(Game &a_game, float a_x, float a_y, float a_dt)
    {
        const V limits = Course::flight_limits(a_game.stage);
        const float step = a_dt / (k_parallelTime * std::max(1.f, std::hypot(a_x, a_y)));
        a_game.x = std::clamp(a_game.x + limits.x * step * a_x, -limits.x, limits.x);
        a_game.y = move_vertical(a_game.y, limits.y * step * a_y, limits.y);
        a_game.roll = 0.f;
    }

    /// @brief 操作量とその変化率を臨界減衰で追う。左右反転時にも速度を引き継ぐ
    struct Response
    {
        float value{}, rate{};

        /// @brief 一定の入力に対する追従量と速度を同時に進める
        void follow(float a_input, float a_frequency, float a_dt)
        {
            const float error = value - a_input;
            const float step = (rate + a_frequency * error) * a_dt;
            const float decay = std::exp(-a_frequency * a_dt);
            value = a_input + (error + step) * decay;
            rate = (rate - a_frequency * step) * decay;
            if (a_input == 0.f && std::abs(value) < .00005f && std::abs(rate) < .001f)
                value = rate = 0.f;
        }
    };
    Response steering{}, turn{}, trail{}, pressure{};
    Response laggedPitch{}, trim{};
    float cameraRoll{};

    /// @brief 機首、水平線、視点の横移動の順で追う。壁や回避で押された距離は舵に含めない
    void update_turn(Game &a_game, float a_input, float a_dt)
    {
        if (a_dt <= 0.f)
            return;
        const int steps = std::max(1, static_cast<int>(std::ceil(a_dt * 240.f)));
        const float dt = a_dt / steps;
        for (int i = 0; i < steps; ++i)
        {
            steering.follow(std::clamp(a_input, -1.f, 1.f), 15.f, dt);
            turn.follow(steering.value, 6.1f, dt);
            trail.follow(turn.value, 10.4f, dt);
            pressure.follow(camera_blend(std::abs(a_input) / .28f), 10.f, dt);
        }
        // 機体は視線よりも先に逆へ傾く。舵を固定すると相対バンクだけが緩む
        const float angle = 57.f * std::abs(turn.value);
        constexpr float k_knee = 42.f;
        constexpr float k_range = k_maxRoll - k_knee;
        const float horizon = std::min(angle, k_knee) + k_range * std::tanh(std::max(0.f, angle - k_knee) / k_range);
        cameraRoll = -std::copysign(horizon, turn.value);
        const float lead = 24.5f * std::tanh(1.4f * (steering.value - turn.value));
        a_game.bank = std::clamp(cameraRoll - 4.f * turn.value - lead, -k_maxBank, k_maxBank);
        a_game.yaw = 18.f * steering.value;
    }

    /// @brief 下限までの等速換算の残り時間に合わせて 25 度から保持角まで緩める
    static float dive_blend(float a_remaining)
    {
        // 両端の 12% で加減速し、中央の等速区間も 90 度/秒を超えないようにする
        constexpr float k_ramp = .12f;
        const float t = std::clamp(a_remaining * 6.f, 0.f, 1.f);
        const float edge = std::min(t, 1.f - t);
        const float area = edge < k_ramp ? edge * edge / (2.f * k_ramp) : edge - .5f * k_ramp;
        const float weight = area / (1.f - k_ramp);
        return t < .5f ? weight : 1.f - weight;
    }

    /// @brief 上下の端に向かって目標角を緩め、残り距離が短い再入力でも最大角を強制しない
    float target_pitch(float a_input, float a_height, float a_limit) const
    {
        if (a_input == 0.f)
            return 0.f;
        // 微小入力で最大角に寄り過ぎないよう移動中は比例させ、端では半分の入力で保持角に達する
        const float strength = std::min(1.f, std::abs(a_input));
        const float hold = k_holdPitch * std::min(2.f * strength, 1.f);
        if (a_input < 0.f)
        {
            const float remaining = (a_height + a_limit) * k_parallelTime / a_limit;
            // 上限からの切り返しでは高度が下がるにつれて俯角を許し、垂直尾翼を画面内に残す
            const float entry = camera_blend((Course::k_ceiling - a_height) / 10.f);
            // 長い下降では最大角を通過した直後から機首を起こす。短い下降は端の減速だけを使う
            // 飛行範囲の異なるステージをまたいでも引き起こしが巻き戻らないよう、距離は m で扱う
            const float travel = diveOrigin - a_height;
            const float recovery = camera_blend(diveOrigin / Course::k_ceiling) *
                                   camera_blend((travel - 10.6f) / 6.8f);
            const float blend = dive_blend(remaining) * (1.f - .8f * recovery);
            return -entry * std::lerp(std::min(hold, maxDive * strength), maxDive * strength, blend);
        }
        const float remaining = (Course::k_ceiling - a_height) * k_parallelTime / a_limit;
        // 下限から引き起こすときは中央までに最大角を許し、尾部を収めるための視点移動を抑える
        // 上限までは全入力で残り 0.28 秒の区間を使い、両端で角速度が 0 になるようにする
        const float climb = std::min(remaining / .28f, 1.f + a_height / a_limit);
        const float t = std::clamp(climb, 0.f, 1.f);
        return std::lerp(hold, k_maxClimb * strength, t * t * (3.f - 2.f * t));
    }

    /// @brief 下降開始時の角加速度と残り角度から、停止できる範囲の角速度を求める
    float dive_rate(float a_error, float a_dt) const
    {
        constexpr float k_accel = k_pitchRateLimit / .04f;
        const float step = k_accel * a_dt;
        const float braking = std::sqrt(2.f * k_accel * std::abs(a_error) + .25f * step * step) - .5f * step;
        const float rate = std::copysign(std::min(braking, k_pitchRateLimit), a_error);
        return approach(pitchRate, rate, step);
    }

    /// @brief 上昇・下降・水平復帰の間で角速度を引き継ぎ、移動端で保持角に収束させる
    void update_pitch(float &a_pitch, float a_input, float a_start, float a_end, float a_limit, float a_dt)
    {
        if (a_dt <= 0.f)
            return;
        diveOrigin = a_input < 0.f ? std::max(diveOrigin, a_start) : 0.f;
        // 浅い上下入力も旋回と同じ構図で追う。深く倒したときは移動端までの上下追従に任せる
        const float vertical = std::abs(a_input);
        const float partial = camera_blend(vertical / .42f) * camera_blend((1.f - vertical) / .58f);
        trim.follow(partial * (a_input > 0.f ? .32f : 1.f), 10.f, a_dt);
        // 上昇では最も縦移動の速い空域でも、上限手前で緩め始める前に最大角に達する
        const float response = a_input > 0.f ? 44.f : 22.f;
        // 大きな角度差では、減衰と釣り合う速度が毎秒 90 度になる範囲にばねの変位を抑える
        const float errorLimit = 2.f * k_pitchRateLimit / response;
        const int steps = std::max(1, static_cast<int>(std::ceil(a_dt * 240.f)));
        const float dt = a_dt / steps;
        const float decay = std::exp(-response * dt);
        for (int i = 0; i < steps; ++i)
        {
            const float height = std::lerp(a_start, a_end, (i + .5f) / steps);
            const float target = target_pitch(a_input, height, a_limit);
            float change{};
            if (a_input < 0.f)
            {
                pitchRate = dive_rate(target - a_pitch, dt);
                change = pitchRate * dt;
            }
            else
            {
                const float error = std::clamp(a_pitch - target, -errorLimit, errorLimit);
                const float step = (pitchRate + response * error) * dt;
                change = (error + step) * decay - error;
                pitchRate = std::clamp((pitchRate - response * step) * decay, -k_pitchRateLimit, k_pitchRateLimit);
            }
            if (a_input * height > 0.f)
            {
                // 端の手前では角度を高度に合わせ、保持中は角速度を残さない
                const float end = std::lerp(a_start, a_end, (i + 1.f) / steps);
                const float sign = std::copysign(1.f, a_input);
                const float cap = target_pitch(sign, end, a_limit);
                if (sign * (a_pitch + change - cap) > 0.f ||
                    (std::abs(a_input) >= 1.f && sign * (a_pitch - cap) >= -.01f))
                {
                    change = cap - a_pitch;
                    const bool atLimit = end == (sign > 0.f ? Course::k_ceiling : -a_limit);
                    pitchRate = atLimit ? 0.f : std::clamp(change / dt, -k_pitchRateLimit, k_pitchRateLimit);
                }
            }
            // 切り返しで残った角速度が機体の可動端を越えないようにする
            const float next = a_pitch + std::clamp(change, -k_pitchRateLimit * dt, k_pitchRateLimit * dt);
            a_pitch = std::clamp(next, -maxDive, k_maxClimb);
            // 視点の高さに使う機首角だけを遅らせる。降下中は機体の上方へ早めに回り込む
            laggedPitch.follow(a_pitch, a_pitch > laggedPitch.value ? 10.f : 16.f, dt);
            if (a_pitch != next)
                pitchRate = 0.f;
        }
        if (a_input == 0.f && std::abs(a_pitch) < .04f && std::abs(pitchRate) < .8f)
            a_pitch = pitchRate = 0.f;
    }

    /// @brief 上下角の差を画面上の距離に換算し、余白を使い切る手前で追従を強める
    static float frame_pitch(float a_pitch, float a_angle, float a_span, float a_start)
    {
        constexpr float k_margin = .05f;
        const float distance = std::tan(a_pitch - a_angle) / a_span;
        if (a_start < 0.f ? distance >= a_start : distance <= a_start)
            return a_pitch;
        const float framed = a_start + k_margin * std::tanh((distance - a_start) / k_margin);
        return a_angle + std::atan(a_span * framed);
    }

    /// @brief 見下ろしたまま上昇に切り返すときは、機首と尾部を同時に見渡せる高さまで視点を下げる
    float frame_aircraft(const View &a_body, V a_player, V a_target, float a_fov, float a_pitch)
    {
        const float span = 2.f * std::tan(.5f * a_fov * k_rad);
        const V tail = offset(offset(a_player, a_body.forward, -6.f), a_body.up, -1.4f);
        // 機首方向を上端から 40%、尾部を 94% に置ける角度から、視点の高さの上限を逆算する
        const float available = std::atan(.10f * span) + std::atan(.44f * span);
        const float maxEye = tail.y - (tail.s - view.eye.s) * std::tan(a_body.pitch - available);
        constexpr float k_blend = 1.5f;
        const float start = maxEye - k_blend;
        if (view.eye.y > start)
            view.eye.y = start + k_blend * std::tanh((view.eye.y - start) / k_blend);

        // 減速中の急降下でも尾部が画面下端に届く前に視線を下げる
        const float tailAngle = std::atan2(tail.y - view.eye.y, tail.s - view.eye.s);
        a_pitch = frame_pitch(a_pitch, tailAngle, span, .41f);
        // 上端から 40～55% は自由に動かし、外側では 35～60% に収まるよう上下角だけを補正する
        const float aim = std::atan2(a_target.y - view.eye.y, a_target.s - view.eye.s);
        // 視点を噴射口に寄せた後の投影ずれに備え、下側に画面高の 0.2% を残す
        return frame_pitch(a_pitch, aim, span, a_pitch < aim ? -.10f : .048f);
    }

    /// @brief 浅い上昇でバンクを戻す間は見上げ、機首が反対を向くと視線を下げて間隔を開く
    float bank_pitch(float a_pitch) const
    {
        const float release = (turn.value - steering.value) * turn.value;
        const float reverse = -trail.value * steering.value;
        const float bank = camera_blend((std::abs(turn.value) - .55f) / .25f);
        const float crossing = 3.5f * bank * camera_blend(release / .1f) - 3.f * camera_blend(reverse / .2f);
        return crossing * camera_blend((a_pitch + laggedPitch.value) / .8f) *
               (1.f - camera_blend(std::abs(a_pitch) / 5.f));
    }

    /// @brief 旋回や浅い上下舵では視線を先に向け、視点の高さを遅れて追従させる
    float frame_turn(const Game &a_game, V a_center, float a_pitch)
    {
        // 切り返しで横入力が一瞬抜けても、機首を追っている視線と視点の高さを保つ
        const float pressureWeight = pressure.value * (2.f - pressure.value);
        const float trimWeight = (1.f - camera_blend(levelTime)) * camera_blend((20.f - std::abs(a_game.pitch)) / 8.f);
        const float weight = std::lerp(pressureWeight, 1.f, trim.value * trimWeight);
        const float altitude = camera_blend((a_game.y - 7.f) / 8.f);
        const float rise = camera_blend((a_game.y - 14.f) / 5.f);
        const float dive = camera_blend(-a_game.pitch / k_holdPitch);
        // 深いバンクで照準が上端へ流れる分だけ視線を戻し、下降に切り返すときは早めに海面を見せる
        const float level = 4.5f * steering.value * steering.value;
        const float down = std::tanh(-laggedPitch.value / 8.f);
        const float descent = camera_blend(-a_game.pitch / 7.f);
        const float bias = 2.f * down * (1.f - altitude) + descent * (5.f * altitude + .5f);
        const float correction = bank_pitch(a_game.pitch);
        const float pitch = a_game.pitch - 3.6f + (5.5f * altitude + level) * (1.f - dive) - bias + correction;
        const float lift = 5.6f * altitude + 1.7f * rise + .55f * camera_blend((a_game.y - 1.f) / 4.f) * (1.f - rise);
        // 高さだけは直前の機首角を残し、照準と噴射口の間隔を切り返しの後から変える
        const float swing = std::lerp(2.9f, 1.75f, camera_blend(-laggedPitch.value / 6.f));
        const float delay = (swing * down * (1.f - altitude) + .65f * descent - .4f * correction) *
                            (1.f - camera_blend((std::abs(laggedPitch.value) - 10.f) / 10.f));
        const float height = k_cameraHeight - .32f * a_game.pitch - lift * (1.f - .92f * dive) + delay;
        const float ceiling = std::min(k_diveViewHeight, k_cameraHeight + k_neutralCeiling - a_game.y);
        view.eye.y = std::lerp(view.eye.y, a_center.y + std::clamp(height, k_cameraHeight - k_climbLag, ceiling),
                               .87f * weight);
        view.eye.x -= 2.12f * steering.value + 2.98f * trail.value;
        return std::lerp(a_pitch, std::clamp(pitch, -19.f, 19.f) * k_rad, .9f * weight);
    }

    /// @brief 反転中に水平線と機首が逆方向を向いても、照準を画面上で固定せず視線で収める
    void orient_camera(const Game &a_game, V a_world, float a_pitch, float a_dt)
    {
        const float yaw = k_rad * turn.value;
        const float roll = cameraRoll * k_rad;
        const float previous = view.pitch;
        view.orient(yaw, a_pitch, roll, a_game.fov);
        const float y = view.project(a_world).y;
        if (y < .26f || y > .62f)
        {
            const float edge = y < .26f ? .26f : .62f;
            const float margin = .04f * std::tanh((y - edge) / .04f);
            a_pitch += std::atan((edge + margin - y) * 2.f * view.tangent / std::cos(roll));
        }
        if (a_dt > 0.f)
            a_pitch = approach(previous, a_pitch, 117.f * k_rad * a_dt);
        if (a_pitch != view.pitch)
            view.orient(yaw, a_pitch, roll, a_game.fov);
    }

    /// @brief 噴射口付近を結ぶ直線に沿って視点を寄せ、操縦による画面上の軌跡を維持する
    void close_view(V a_center, const View &a_body)
    {
        const V exhaust = offset(offset(a_center, a_body.forward, -5.54f), a_body.up, -.74f);
        const V ray = offset(exhaust, view.eye, -1.f);
        view.eye = offset(view.eye, ray, (k_followArm - k_cruiseArm) / ray.s);
        view.eye.s = a_center.s - k_cruiseArm;
        // 通常飛行より広角の比較撮影でも、水平時に照準と機首の間隔を保つ
        view.eye.y += 1.2f * std::max(0.f, view.tangent - std::tan(34.f * k_rad));
        // 尾部が下端へ近づいたときだけ視点を下げ、降下中に余白を残す
        const V tail = offset(offset(a_center, a_body.forward, -6.f), a_body.up, -1.4f);
        const auto screen = view.project(tail);
        if (screen.y > .9f)
        {
            const float gap = screen.y - .9f;
            const float shift = (gap - .04f * std::tanh(gap / .04f)) * screen.depth * 2.f * view.tangent;
            view.eye.y -= shift / std::cos(view.roll);
        }
    }

    /// @brief 機首の先に機関砲と捕捉判定の共通目標を置き、最終的な視点から投影する
    void place_camera(Game &a_game, float a_lag, float a_pitch, bool a_frameSight, float a_dt)
    {
        const V player{a_game.x, a_game.y, a_game.s};
        const V center = absolute(a_game.stage, player);
        view.eye = offset(center, {0.f, k_cameraHeight - a_lag, -k_followArm});
        const View body = aircraft(a_game);
        const V target = offset(player, body.forward, k_sightRange);
        const V world = absolute(a_game.stage, target);
        if (a_frameSight)
        {
            a_pitch = frame_aircraft(body, center, world, a_game.fov, a_pitch);
            a_pitch = frame_turn(a_game, center, a_pitch);
            orient_camera(a_game, world, a_pitch, a_dt);
        }
        else
            view.orient(0.f, a_pitch, 0.f, a_game.fov);
        close_view(center, body);
        a_game.sight = {target, view.project(world)};
    }

    /// @brief 共通の飛行軸を跨ぐときは進行距離だけを更新し、追従や角速度制限を二重に適用しない
    void rebase_camera(Game &a_game)
    {
        view.eye.s = a_game.s - k_cruiseArm;
        a_game.sight.point.s = a_game.s + aircraft(a_game).forward.s * k_sightRange;
        a_game.sight.screen = view.project(absolute(a_game.stage, a_game.sight.point));
    }

    /// @brief 初期配置や姿勢比較専用の撮影を水平な視点から始める
    void fixed_camera(Game &a_game)
    {
        steering = turn = trail = pressure = laggedPitch = trim = {};
        a_game.yaw = cameraRoll = 0.f;
        diveOrigin = diveTravel = 0.f;
        heightLag = followSpeed = cameraLag = followPitch = previousPitchTarget = 0.f;
        edgeOffset = edgeSpeed = 0.f;
        neutralTime = neutralLag = levelTime = 0.f;
        place_camera(a_game, 0.f, 0.f, false, 0.f);
    }

    /// @brief 等速移動する高さへの臨界減衰を積分し、移動を止めた後も滑らかに高度差を解消する
    void follow_height(float a_travel, float a_dt)
    {
        if (a_dt <= 0.f)
            return;
        constexpr float k_response = 3.6f;
        const float speed = a_travel / a_dt;
        const float steady = 2.f * speed / k_response;
        const float error = heightLag - steady;
        const float step = (speed - followSpeed + k_response * error) * a_dt;
        const float decay = std::exp(-k_response * a_dt);
        heightLag = steady + (error + step) * decay;
        followSpeed = speed - (speed - followSpeed - k_response * step) * decay;
    }

    /// @brief 高さとは別の時定数で上下角を追い、フレーム中の目標角の変化を線形として積分する
    void follow_rotation(float a_target, float a_dt, float a_edge)
    {
        if (a_dt <= 0.f)
            return;
        // 端では停止後も約 0.35 秒で残りの角度差の 95% を追従する
        const float step = std::lerp(14.f, 8.6f, a_edge) * a_dt;
        const float weight = -std::expm1(-step);
        const float delta = weight * (previousPitchTarget - followPitch) +
                            (1.f - weight / step) * (a_target - previousPitchTarget);
        // 下降や切り返しで先読みの量が急変しても、追従成分の回転には上限を設ける
        const float limit = 100.f * k_rad * a_dt;
        followPitch += pitchCommand < 0.f || followPitch < 0.f ? std::clamp(delta, -limit, limit) : delta;
        previousPitchTarget = a_target;
    }

    /// @brief 巡航時の視点から下側の移動幅を機体の半分にする
    static constexpr float camera_drop(int a_stage)
    {
        return Course::flight_limits(a_stage).y * .5f;
    }

    /// @brief 巡航時の視点を基準に上下の可動域を機体の約半分にし、端の前後で滑らかに減速する
    static float camera_travel(int a_stage, float a_height)
    {
        const float limit = a_height > 0.f ? k_cameraCeiling : camera_drop(a_stage);
        constexpr float k_blend = 2.f;
        const float distance = std::abs(a_height);
        if (distance <= limit - k_blend)
            return a_height;
        // 境界を挟む 4 m で追従の傾きを 1 から 0 へ下げる
        const float remaining = std::max(0.f, limit + k_blend - distance);
        return std::copysign(limit - remaining * remaining / (4.f * k_blend), a_height);
    }

    /// @brief カメラの追従率を切り替えるとき、両端で変化量をゼロにする
    static float camera_blend(float a_weight)
    {
        const float t = std::clamp(a_weight, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    /// @brief 実高度の最後の 2% で構図を変え始め、到達後も上下の移動感が残るようにする
    float edge_framing(float a_height, float a_extent, float a_dt)
    {
        if (a_dt > 0.f)
        {
            // 下側は尾翼と画面下端の余白を確保し、深い空域でも追従距離の上限を越えないようにする
            const float distance = a_height > 0.f ? 0.f : std::clamp(k_diveLag - .5f * a_extent, 0.f, .75f);
            // 視線の回転とは独立して視点をずらす。停止後に跳ね返らないよう臨界減衰を使う
            constexpr float k_response = 12.f;
            const float t = 1.f - (a_extent - std::abs(a_height)) / (.02f * a_extent);
            const float target = std::copysign(distance * camera_blend(t), a_height);
            const float error = edgeOffset - target;
            const float step = (edgeSpeed + k_response * error) * a_dt;
            const float decay = std::exp(-k_response * a_dt);
            edgeOffset = target + (error + step) * decay;
            edgeSpeed = (edgeSpeed - k_response * step) * decay;
        }
        return edgeOffset * std::clamp(-pitchCommand / k_holdPitch, 0.f, 1.f);
    }

    /// @brief 下降の進み具合に応じて視点を高く残し、機首の延長上にある照準から機体を離す
    void frame_dive(const Game &a_game, float a_depth, float &a_lag, float &a_pitch) const
    {
        if (pitchCommand >= 0.f)
            return;
        // 上限からの切り返しと中央からの下降で同じ高度なら同じ補正量にする
        const float progress = camera_blend(.5f - .5f * a_game.y / a_depth);
        const float pitchWeight = camera_blend(-pitchCommand / k_holdPitch);
        const float weight = progress * pitchWeight;
        const float steepness = std::max(0.f, (-pitchCommand - k_holdPitch) / (k_maxDive - k_holdPitch));
        const float height = std::lerp(k_holdViewHeight, k_diveViewHeight, steepness);
        const float base = k_cameraHeight + camera_drop(a_game.stage);
        // 減速で画角が 58 度から 54 度まで狭まる分は、機体の背後に寄せる
        const float narrow = camera_blend((58.f - a_game.fov) / 4.f);
        // 中央へ降りる間は視点を先に高く残し、下限に近づくと従来の余白へ滑らかに戻す
        const float early = camera_blend(1.f + a_game.y / a_depth) * camera_blend(1.f - a_game.y / Course::k_ceiling);
        const float raise = pitchWeight * (progress * std::max(0.f, height - base - .75f * narrow) + early);
        const float limit = std::max(a_game.y - k_cameraCeiling, k_cameraHeight - k_diveViewHeight);
        a_lag = std::max(a_lag - raise, limit);
        // 深い空域では元の見下ろし角が大きい分だけ追加の回転を減らす
        const float correction = std::atan2(k_diveViewHeight - base, k_followArm) * .4f;
        a_pitch -= weight * correction;
        // 中央を過ぎたら見下ろしの余裕を徐々に絞り、機首が戻る前に視線を起こし始める
        constexpr float k_start = -18.f * k_rad;
        const float span = std::lerp(2.5f, 1.25f, camera_blend(2.f * progress - 1.f)) * k_rad;
        if (a_pitch < k_start)
            a_pitch = k_start + span * std::tanh((a_pitch - k_start) / span);
    }

    /// @brief 上下移動の途中で先読み角を最大にし、端の減速より先に視線を戻し始める
    static float vertical_lead(float a_height, float a_depth, float a_travel, float a_dt)
    {
        if (a_dt <= 0.f || a_travel == 0.f)
            return 0.f;
        // 上限からの下降では中央を通過する前から先読みを始める
        const bool climbing = a_travel > 0.f;
        const float progress = climbing ? a_height / Course::k_ceiling : -a_height / a_depth;
        const float peak = climbing ? .45f : .12f;
        const float entry = camera_blend((progress - peak) / .35f + 1.f);
        const float recovery = camera_blend((progress - peak) / (1.f - k_brakeFraction - peak));
        // 減速中も速度に比例する成分を残し、端に到達した直後の追従を滑らかにする
        const float speed = a_travel * k_parallelTime / (a_depth * a_dt);
        return speed * entry * std::lerp(climbing ? 4.4f : 4.f, climbing ? 1.8f : 2.7f, recovery);
    }

    /// @brief 移動端での入力保持と上下軸を離した状態を区別し、再入力時にも補間量を引き継ぐ
    void update_neutral(float a_input, float a_height, float a_depth, float a_dt)
    {
        if (a_dt <= 0.f)
            return;
        constexpr float k_levelTime = .32f;
        const bool released = a_input == 0.f && std::abs(a_height) > .01f;
        const float rest = 5.f * camera_blend((a_height - 8.f) / 12.f) - 1.5f * camera_blend(-a_height / a_depth);
        if (neutralTime == 0.f)
            neutralLag = rest;
        else if (released)
            neutralLag = approach(neutralLag, rest, 36.f * a_dt);
        levelTime = approach(levelTime, released ? 1.f : 0.f, a_dt / k_levelTime);
        // 上空から下降を再開する場合は高さだけを長めに残し、下を向いた機体が画面上へ戻るのを抑える
        const float resume = a_height > 0.f && a_input < 0.f ? .85f : .28f;
        neutralTime = approach(neutralTime, released ? 1.f : 0.f, a_dt / (released ? k_levelTime : resume));
    }

    /// @brief 移動の終盤と上下軸を離した後の構図を、機体の移動や照準の計算から独立して決める
    void frame_vertical(float a_height, float a_depth, float &a_lag, float &a_pitch) const
    {
        // 機体と照準の交差後に視線を落とし、上限直前には見上げたまま余分な追従を終える
        const float upper = camera_blend((a_height - 18.3f) / 1.5f) * camera_blend(pitchCommand / k_holdPitch);
        a_lag = std::lerp(a_lag, 10.5f, upper);
        a_pitch = std::lerp(a_pitch, 12.6f * k_rad, upper);
        const float lower = camera_blend((-a_height / a_depth - .85f) / .15f) * camera_blend(-pitchCommand / k_holdPitch);
        a_pitch += lower * .8f * k_rad;

        // 水平復帰時は高さも同時に戻し、機首が水平になったときの尾翼と照準の余白を保つ
        const float dive = std::max(0.f, -pitchCommand / k_maxDive);
        const float rest = std::lerp(neutralLag, -k_diveLag, dive * (.15f + .85f * dive));
        const float lift = neutralTime * (1.f - neutralTime) * (1.f - neutralTime);
        const float weight = camera_blend(neutralTime + .4f * lift * upper);
        a_lag = std::max(a_height - k_neutralCeiling, std::lerp(a_lag, rest, weight));
        // 下降の再開時は残った見上げ角だけを高さと同じ時間で抑える
        a_pitch *= 1.f - camera_blend(a_pitch > 0.f ? std::max(levelTime, neutralTime) : levelTime);
    }

    /// @brief 機首方向の照準と機体を収めながら、高低差からカメラの上下角を決める
    void chase_camera(Game &a_game, float a_dt, float a_travel = 0.f)
    {
        // 視点が元々機体より上にある分、下降側は早めに追いつかせて尾部を画面内に残す
        // 減速で画角が狭まるときは、照準と尾部の両方が入るよう下降時の高度差を縮める
        const float framing = std::min(1.f, std::tan(.5f * a_game.fov * k_rad) / std::tan(29.f * k_rad));
        const float limit = heightLag > 0.f ? k_climbLag : k_diveLag * framing;
        const float knee = .65f * limit;
        const float width = limit - knee;
        const float extra = std::max(0.f, std::abs(heightLag) - knee);
        const float distance = std::min(std::abs(heightLag), knee) + width * std::tanh(extra / width);
        const float lag = std::copysign(distance, heightLag);

        // 機体までの仰角変化を一部だけ追い、機体が上下に動く余白を確保する
        // 到達後に視点だけが追いつき、静止した機首が再び上を向いて見えるのを防ぐ
        constexpr float k_ceilingLag = Course::k_ceiling - k_cameraCeiling;
        const float depth = Course::flight_limits(a_game.stage).y;
        const float floorLag = camera_drop(a_game.stage) - depth;
        const float offsetY = std::clamp(a_game.y - camera_travel(a_game.stage, a_game.y - lag), floorLag, k_ceilingLag);
        // 最速の通常上昇（28 m/s）を超える地形補正では、高低差を段階的に戻す
        constexpr float k_recoveryRate = 32.f;
        if (a_dt > 0.f)
            cameraLag = approach(cameraLag, offsetY, k_recoveryRate * a_dt);
        cameraLag = std::max(cameraLag, a_game.y - k_cameraCeiling);
        // 実際の高低差だけを使い、上下端で停止後に視線が折り返さないようにする
        const float lookLag = cameraLag;
        const float elevation =
            std::atan2(lookLag - k_cameraHeight, k_followArm) + std::atan2(k_cameraHeight, k_followArm);
        // 高度差がゼロを通る切り返しでも、上向きと下向きの追従率を連続させる
        const float tracking = std::lerp(.62f, .405f, camera_blend(.5f + lookLag * .25f));
        const float extent = a_game.y > 0.f ? Course::k_ceiling : depth;
        const float remaining = (1.f - std::abs(a_game.y) / extent) / k_brakeFraction;
        const float lead = vertical_lead(a_game.y, depth, a_travel, a_dt);
        float target = elevation * tracking + (pitchCommand * .23f + lead) * k_rad;
        if (diveOrigin > 0.f)
        {
            // 地形に押し戻された距離を除き、各空域の下降速度に合わせて視線を先に下げる
            diveTravel = std::min(1.f, diveTravel - a_travel / depth);
            const float ahead = camera_blend(diveOrigin / Course::k_ceiling) * camera_blend(diveTravel / .94f) *
                                camera_blend(.55f + a_game.y / depth) * camera_blend(-pitchCommand / k_holdPitch);
            target = std::lerp(target, -19.f * k_rad, ahead);
        }
        else
            diveTravel = 0.f;
        follow_rotation(target, a_dt, camera_blend(1.f - remaining));
        // 視点の補正は操縦や次フレームの追従に戻さず、照準と機体を同じ視点から投影する
        const float extraLag = edge_framing(a_game.y - .5f * a_travel, extent, a_dt);
        float viewLag = std::clamp(cameraLag + extraLag, -k_diveLag, k_climbLag);
        float viewPitch = followPitch;
        // 上昇途中からカメラを機体の下に残し、中央で噴射口の動きが止まらないようにする
        const float lift = camera_blend((a_game.y - 6.f) / 10.f) * std::clamp(pitchCommand / k_holdPitch, 0.f, 1.f);
        viewLag = std::min(viewLag + k_climbOffset * lift, k_climbLag);
        frame_dive(a_game, depth, viewLag, viewPitch);
        frame_vertical(a_game.y, depth, viewLag, viewPitch);
        place_camera(a_game, viewLag, viewPitch, true, a_dt);
    }

    /// @brief 通路を抜ける瞬間は視点を動かさず、カメラと尾部の間に残った壁を描画範囲から外す
    float near_plane(const Game &a_game, const Course &a_course) const
    {
        constexpr float k_near = .08f;
        if (a_game.page != Page::Fly && a_game.page != Page::Pause)
            return k_near;
        const V player{a_game.x, a_game.y, a_game.s};
        const V eye = offset(view.eye, Course::center(a_game.stage, 0.f), -1.f);
        const float clear = a_course.camera_distance(a_game.stage, player, eye);
        // 遮蔽判定はレール方向の距離を返すため、傾いた視点の奥行きに換算して尾部の手前で止める
        const float depth = dot(view.forward, offset(player, eye, -1.f));
        return std::clamp(depth * (1.f - clear / k_cruiseArm), k_near, depth - 6.5f);
    }

    /// @brief 回避の有効時間を従来の回転角で判定し、描画姿勢には反映しない
    float roll_angle() const
    {
        return spin > 0 ? -direction * (.6f - spin) * 600 : 0.f;
    }

    /// @brief 地形との接触による減速と復帰時間を設定する
    void constrain(Game &a_game, Course &a_course, float a_dt)
    {
        a_course.constrain(a_game, a_dt);
        if (a_game.terrainHit)
        {
            a_game.speed = 65;
            recover = .4f;
        }
    }

    /// @brief 全モードでゲーム内時間を使い、移動、地形補正、姿勢と視点の追従の順で更新する
    void move(Game &g, const Input &i, Course &a_course, float dt)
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
        const float verticalInput = g.settings.invert ? -i.y : i.y;
        move_parallel(g, i.x, verticalInput, dt);
        g.x += shift;
        const float requestedY = g.y - y;
        constrain(g, a_course, dt);
        // 航跡は姿勢に依存させず、地形で制限された後の実移動量から求める
        const V limits = Course::flight_limits(g.stage);
        const float scale = dt > 0 ? k_parallelTime / dt : 0.f;
        motion = std::hypot((g.x - x) / limits.x, (g.y - y) / limits.y) * scale;
        update_turn(g, i.x, dt);
        update_neutral(verticalInput, g.y, limits.y, dt);
        update_pitch(pitchCommand, verticalInput, y, g.y, limits.y, dt);
        g.pitch = pitchCommand;
        // 地形による押し戻しを操縦による移動として蓄積しない
        const float travel = std::clamp(g.y - y, std::min(0.f, requestedY), std::max(0.f, requestedY));
        follow_height(travel, dt);
        chase_camera(g, dt, travel);
    }
};
} // namespace av
