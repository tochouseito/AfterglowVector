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
    static constexpr float k_parallelTime = .5f;
    static constexpr float k_cruiseY = .56f;
    static constexpr float k_cameraRoll = 45.f;
    static constexpr float k_lowerScale = .94f, k_sideScale = .984f;
    float thrust{}, thrustRate{}, heave{}, heaveRate{};
    float vx{}, vy{}, cx{}, cy{}, distance{k_cruiseArm}, spin{}, cool{}, recover{};
    float cameraBank{}, lookAhead{};
    float turnMomentum{}, turnRate{};
    float bankRate{}, cameraBankRate{}, leadRate{}, cxRate{}, cyRate{}, frameRateX{}, frameRateY{};
    float frameX{}, frameY{};
    float orbitX{}, orbitRateX{}, orbitY{}, orbitRateY{};
    float edgeOrbit{}, edgeOrbitRate{};
    float sway{}, swayRate{}, travel{}, travelRate{}, pullback{}, pullbackRate{};
    int direction{};
    View view{};

    struct ReticleBounds
    {
        float min, max;
    };

    /// @brief 入力中の速度と、離した後に減速できる時間を軸ごとに保持する
    struct ReticleAxis
    {
        static constexpr float k_brakeTime = .10f;
        float speed{}, remaining{}, duration{};

        /// @brief 停止距離に対する残りの割合。後半にも移動を残し、停止時は速度と加速度をゼロにする
        static float distance_left(float a_timeLeft)
        {
            const float t = 1.f - a_timeLeft;
            return a_timeLeft * a_timeLeft * a_timeLeft * (1.f + 3.f * t * t);
        }

        /// @brief 入力中は即応し、離した後だけ残距離の差分で進める
        float advance(float a_position, float a_speed, ReticleBounds a_bounds, float a_real)
        {
            if (a_real <= 0)
                return a_position;
            if (a_speed != 0)
            {
                // 短いタップで大きく滑らないよう、同方向に押した時間だけ余韻を与える
                const bool isHeld = speed * a_speed > 0 && remaining == duration;
                duration = std::min(k_brakeTime, (isHeld ? duration : 0.f) + a_real);
                remaining = duration;
                speed = a_speed;
                a_position += speed * a_real;
            }
            else if (remaining > 0)
            {
                const float before = distance_left(remaining / duration);
                remaining = std::max(0.f, remaining - a_real);
                a_position += speed * duration / 3.f * (before - distance_left(remaining / duration));
                if (remaining == 0)
                    *this = {};
            }
            if (a_position <= a_bounds.min || a_position >= a_bounds.max)
            {
                *this = {};
                return std::clamp(a_position, a_bounds.min, a_bounds.max);
            }
            return a_position;
        }
    };
    ReticleAxis aimHorizontal{}, aimVertical{};

    static constexpr float k_rangeX = .18f;
    static constexpr ReticleBounds k_horizontal{.5f - k_rangeX, .5f + k_rangeX};
    static constexpr ReticleBounds k_vertical{.16f, .72f};
    static constexpr float k_sightRange = 600.f;
    static constexpr float k_rateX = k_rangeX / .50f, k_rateY = .23f / .30f;
    static constexpr float k_edgeCurve = 2.5f;

    /// @brief 上下の可動幅が異なるため、機体の高度と照準の変換には同じ側の幅を使う
    static constexpr float vertical_range(float a_height)
    {
        return a_height > 0 ? .5f - k_vertical.min : k_vertical.max - .5f;
    }

    static constexpr float reticle_y(float a_fraction)
    {
        return .5f - a_fraction * vertical_range(a_fraction);
    }

    /// @brief 移動域の内側半分は等倍、外側は勾配を連続させて視点の回転を抑える
    static float screen_axis(float a_position, float a_range)
    {
        const float delta = a_position - .5f;
        const float outer = std::abs(delta) / a_range - .5f;
        if (outer <= 0)
            return a_position;
        return .5f + std::copysign(a_range * (.5f + outer / (1.f + k_edgeCurve * outer)), delta);
    }

    /// @brief 画面上の標的を操縦座標へ逆変換し、範囲外なら端を狙う
    static float control_axis(float a_screen, float a_range)
    {
        const float delta = a_screen - .5f;
        const float outer = std::abs(delta) / a_range - .5f;
        if (outer <= 0)
            return a_screen;
        if (outer >= .5f / (1.f + .5f * k_edgeCurve))
            return .5f + std::copysign(a_range, delta);
        return .5f + std::copysign(a_range * (.5f + outer / (1.f - k_edgeCurve * outer)), delta);
    }

    /// @brief リプレイで指定した操縦座標へ移動する入力を作る
    static void drive_to(Input &a_input, const Game &a_game, float a_x, float a_y, float a_real)
    {
        if (a_real <= 0)
        {
            a_input.x = a_input.y = 0;
            return;
        }
        a_input.x = std::clamp((a_x - a_game.aimX) / (k_rateX * a_real), -1.f, 1.f);
        a_input.y = std::clamp((a_game.aimY - a_y) / (k_rateY * a_real), -1.f, 1.f);
        if (a_game.settings.invert)
            a_input.y = -a_input.y;
    }

    /// @brief 画面上の敵を狙うときだけ外周の補正を逆変換する
    static void aim_at(Input &a_input, const Game &a_game, float a_x, float a_y, float a_real)
    {
        drive_to(a_input, a_game, control_axis(a_x, k_rangeX), control_axis(a_y, vertical_range(.5f - a_y)), a_real);
    }

    /// @brief 通過点をリプレイ用の照準入力へ変換する
    static void steer(Input &a_input, const Game &a_game, V a_target, float a_real)
    {
        const V limits = Course::flight_limits(a_game.stage);
        if (a_game.debugPlay)
        {
            // 固定照準では画面中央からの差ではなく、通過点までの残距離で入力を決める
            const float scale = a_real > 0 ? k_parallelTime / a_real : 0.f;
            a_input.x = std::clamp((a_target.x - a_game.x) * scale / limits.x, -1.f, 1.f);
            a_input.y = std::clamp((a_target.y - a_game.y) * scale / limits.y, -1.f, 1.f);
            if (a_game.settings.invert)
                a_input.y = -a_input.y;
            return;
        }
        drive_to(a_input, a_game, .5f + k_rangeX * a_target.x / limits.x, reticle_y(a_target.y / limits.y), a_real);
    }

    /// @brief 画面上の指定位置を通る視線と進行距離の平面の交点を求める
    Sight project_sight(const Game &a_game, float a_ahead, float a_x, float a_y) const
    {
        // 端では視線と飛行軸が異なるため、経路距離の平面まで視線を延ばす
        const float s = a_game.s + a_ahead;
        const V ray = view.ray(a_x, a_y);
        const V world = offset(view.eye, ray, (s - view.eye.s) / ray.s);
        const V center = Course::center(a_game.stage, s);
        return {{world.x - center.x, world.y - center.y, s}, view.project(world)};
    }

    /// @brief 通常操縦の照準を外周で緩めてから投影する
    Sight sight_at(const Game &a_game, float a_ahead) const
    {
        return project_sight(a_game, a_ahead, screen_axis(a_game.aimX, k_rangeX),
                             screen_axis(a_game.aimY, vertical_range(.5f - a_game.aimY)));
    }

    /// @brief 照準点を向く機首軸の周りでバンクとロールを適用する
    static View aircraft(const Game &a_game)
    {
        const V delta = offset(a_game.sight.point, {a_game.x, a_game.y, a_game.s}, -1);
        View body;
        // 微振動は機首軸回りの表示姿勢だけに足し、操作、照準と当たり判定を維持する
        const float tremor = a_game.page == Page::Fly && !a_game.debugPlay
                                 ? .5f * a_game.settings.shake * (.28f * std::sin(3.7f * a_game.world) +
                                                                  .13f * std::sin(6.1f * a_game.world))
                                 : 0.f;
        body.orient(std::atan2(delta.x, delta.s), std::atan2(delta.y, std::hypot(delta.x, delta.s)),
                    (a_game.bank + a_game.roll + tremor) * k_rad, a_game.fov);
        return body;
    }

    /// @brief 移動域の外周でのみ直進姿勢に移る。上下左右の補正は独立させる
    static float limit_weight(float a_fraction)
    {
        const float t = std::clamp((std::abs(a_fraction) - .72f) / .28f, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    /// @brief 操縦に合わせて視線を回し、端に追いついた軸では機体の正面を照準に揃える
    void orient_camera(float a_arm, float a_lateral, float a_height, float a_fov)
    {
        if (frameX == 0 && frameY == 0)
            return;

        // 生入力を使うと逆操作まで打ち消すため、追従済みの機体位置から基準の視線を求める
        const V ray = view.ray(screen_axis(.5f + frameX * k_rangeX, k_rangeX),
                               screen_axis(reticle_y(frameY), vertical_range(frameY)));
        const V player = offset(offset({0, 0, a_arm}, view.right, a_lateral), view.up, -a_height);
        // カメラ座標で機体から視線への垂線を求め、前方 600 m の照準点までの単位方向を復元する
        const float length2 = dot(ray, ray);
        const V normal = offset(player, ray, -dot(player, ray) / length2);
        const float weight = std::max(std::abs(frameX), std::abs(frameY));
        const V side = offset({}, normal, -weight / k_sightRange);
        const V axis = offset(side, ray, std::sqrt((1.f - dot(side, side)) / length2));
        view.orient(-std::asin(axis.x), -std::atan2(axis.y, axis.s), view.roll, a_fov);
    }

    /// @brief 臨界減衰の解析解で、反転しても位置と速度を引き継いで視点を追従させる
    static void spring(float &a_value, float &a_rate, float a_target, float a_omega, float a_dt)
    {
        const float error = a_value - a_target;
        const float step = (a_rate + a_omega * error) * a_dt;
        const float decay = std::exp(-a_omega * a_dt);
        a_value = a_target + (error + step) * decay;
        a_rate = (a_rate - a_omega * step) * decay;
    }

    /// @brief 速度と加速度を制限した減衰ばねを短い時間幅で積分し、移動後の位置または角度を返す
    static float track(float a_value, float &a_rate, float a_target, float a_omega, float a_maxRate,
                       float a_maxAccel, float a_dt, float a_damping = 1.f)
    {
        const int steps = std::max(1, static_cast<int>(std::ceil(a_dt * 240.f)));
        const float dt = a_dt / steps;
        for (int i = 0; i < steps; ++i)
        {
            const float error = a_target - a_value;
            const float accel = a_omega * (a_omega * error - 2.f * a_damping * a_rate);
            const float next = std::clamp(a_rate + std::clamp(accel, -a_maxAccel, a_maxAccel) * dt,
                                          -a_maxRate, a_maxRate);
            a_value += .5f * (a_rate + next) * dt;
            a_rate = next;
        }
        return a_value;
    }

    /// @brief 入力と実速度で視線を先行させ、端では逆操作を妨げないよう実位置へ収束させる
    static float pan_target(float a_position, float a_motion)
    {
        const float center = 1.f - a_position * a_position;
        return a_position + center * (.11f * a_motion - .35f * a_position);
    }

    /// @brief 視点の傾きと横移動に共通の旋回の強さを返す
    float turn_activity(float a_horizontal) const
    {
        return std::min(1.f, std::abs(vx) / 10.f + std::abs(a_horizontal));
    }

    /// @brief 視線の向きと機体を回り込む位置を別の時定数で追従させる
    void follow_player(const Game &a_game, float a_dt, float a_horizontal, float a_vertical)
    {
        const V limits = Course::flight_limits(a_game.stage);
        const float x = a_game.x / limits.x, y = a_game.y / limits.y;
        spring(cx, cxRate, x, 21.f, a_dt);
        spring(cy, cyRate, y, 10.f, a_dt);
        // 上昇開始時は機体が先に動き、水平に戻ると遅れて視点が追いつく
        spring(heave, heaveRate, std::clamp(vy / 21.f, -1.f, 1.f), 11.f, a_dt);
        const float speed = a_game.speed - k_cruise;
        const float scale = speed > 0 ? k_top[a_game.craft] - k_cruise : 35.f;
        spring(thrust, thrustRate, std::clamp(speed / scale, -1.f, 1.f), 9.f, a_dt);
        const float turn = .4f * a_horizontal + .6f * vx / 31.f;
        const float climb = .4f * a_vertical + .6f * vy / 21.f;
        frameX = track(frameX, frameRateX, pan_target(x, turn), 16.f, 1.3f, 19.f, a_dt);
        frameY = track(frameY, frameRateY, pan_target(y, climb), 15.f, 2.f, 28.f, a_dt);
        // 切り返し直後は視線が先に変わり、視点の位置には直前の勢いが残る
        spring(orbitX, orbitRateX, vx / 31.f, 6.5f, a_dt);
        // 端へ押す間は機体を斜め後方から捉え、解放や切り返しでも位置と速度を引き継ぐ
        const float pressure = a_horizontal * x > 0 ? a_horizontal * limit_weight(x) : 0.f;
        spring(edgeOrbit, edgeOrbitRate, pressure, 12.f, a_dt);
        // 照準の動きを遅れて追い、切り返しで自機が照準の先まで滑るのを抑える
        const float aim = screen_axis(a_game.aimX, k_rangeX) - .5f;
        const float activity = turn_activity(a_horizontal);
        spring(travel, travelRate, activity, 14.f, a_dt);
        // 短い入力の初動を保ち、照準が先行した切り返しだけ追い付くまでの時間を延ばす
        const float gap = std::clamp((std::abs(aim - sway) - .05f) / .06f, 0.f, 1.f);
        const float follow = std::lerp(5.4f, 3.95f, gap);
        spring(sway, swayRate, aim, std::lerp(15.f, follow, activity), a_dt);
        // 操縦の強さは実速度で測り、端で押し続けても距離を戻す
        const float lateral = vx / 31.f, vertical = vy / 21.f;
        const float motion = std::min(1.f, std::hypot(lateral, vertical));
        // 切り返しの余白は残しつつ、通常の旋回で機体が縮みすぎないようにする
        const float reverse = std::clamp(-orbitX * lateral - heave * vertical, 0.f, 1.f);
        const float target = 2.2f * motion * motion + .7f * reverse;
        spring(pullback, pullbackRate, target, 10.f, a_dt);
    }

    /// @brief 壁による短縮前の目標奥行き。横端では浅くなった視線角に合わせて翼幅を保つ
    float camera_arm() const
    {
        const float edge = std::clamp((std::abs(cx) - .4f) / .6f, 0.f, 1.f);
        const float lower = std::clamp(-cy, 0.f, 1.f);
        const float weight = 1.f - (1.f - edge * edge) * (1.f - lower * lower);
        // 下隅では横端の倍率より、計器と翼端の余白を優先する
        const float scale = std::lerp(k_lowerScale, k_sideScale, edge * edge * (1.f - lower * lower));
        const float edgeArm = k_cruiseArm * std::tan(29.f * k_rad) / (scale * view.tangent);
        return std::lerp(k_cruiseArm - .86f * thrust, edgeArm, weight) + pullback;
    }

    /// @brief 機体のバンクとは別に、飛行域の横位置と横速度から水平線の傾きを追う
    void follow_roll(const Game &a_game, float a_horizontal, float a_dt)
    {
        if (!a_game.settings.bank)
        {
            cameraBank = cameraBankRate = 0.f;
            return;
        }

        const float x = a_game.x / Course::flight_limits(a_game.stage).x;
        const float speed = std::clamp(vx / 31.f, -1.f, 1.f);
        // 切り返しでも機体が外側にいる間は、直前の旋回方向を残す
        const float turn = std::clamp(1.9f * x + .14f * speed, -1.f, 1.f);
        // 旋回中に照準を小さく動かす間も水平線の傾きを残し、静止後の昇降からは旋回を始めない
        const float active = std::clamp((std::abs(cameraBank) - 2.f) / 10.f, 0.f, 1.f);
        const float correction = active * std::min(.78f, std::hypot(vx, vy) * .68f);
        const float motion = std::max(correction, turn_activity(a_horizontal));
        // 移動限界で止まったときは外向きに押している分だけを残す
        const float pressure = x * a_horizontal > 0 ? a_horizontal : 0.f;
        float target = std::lerp(-k_cameraRoll * turn * motion, -24.f * pressure, limit_weight(x));
        // 端から中央へ戻るときに、弱まった傾きが元の方向へ再び強まるのを防ぐ
        if (turn * speed < 0)
            target = std::clamp(target, -std::abs(cameraBank), std::abs(cameraBank));
        const float response = std::lerp(17.f, 8.f, motion);
        spring(cameraBank, cameraBankRate, target, response, a_dt);
    }

    /// @brief 基本操縦と単独出撃の平行移動。地形に押し戻されたときも補正後の位置から動かす
    static void move_parallel(Game &a_game, float a_x, float a_y, float a_dt)
    {
        const V limits = Course::flight_limits(a_game.stage);
        const float step = a_dt / (k_parallelTime * std::max(1.f, std::hypot(a_x, a_y)));
        a_game.x = std::clamp(a_game.x + limits.x * step * a_x, -limits.x, limits.x);
        a_game.y = std::clamp(a_game.y + limits.y * step * a_y, -limits.y, limits.y);
        a_game.bank = a_game.roll = 0.f;
    }

    /// @brief 移動と地形補正を終えた機体の真後ろに追従し、照準を進行軸の延長上に置く
    void fixed_camera(Game &a_game)
    {
        cameraBank = 0.f;
        view.orient(0.f, 0.f, 0.f, a_game.fov);
        distance = k_cruiseArm;
        const V player{a_game.x, a_game.y, a_game.s};
        view.eye = offset(absolute(a_game.stage, player), view.forward, -distance);
        const V target = offset(player, view.forward, k_sightRange);
        a_game.sight = {target, view.project(absolute(a_game.stage, target))};
        a_game.aimX = a_game.sight.screen.x;
        a_game.aimY = a_game.sight.screen.y;
    }

    /// @brief 通路を抜ける瞬間は視点を動かさず、カメラと尾部の間に残った壁を描画範囲から外す
    float near_plane(const Game &a_game, const Course &a_course) const
    {
        constexpr float k_near = .08f;
        if (!a_game.debugPlay || (a_game.page != Page::Fly && a_game.page != Page::Pause))
            return k_near;
        const V player{a_game.x, a_game.y, a_game.s};
        const float clear = a_course.camera_distance(a_game.stage, player, offset(player, view.forward, -distance));
        // 全長12 mの機体の後ろに余白を残す
        return std::clamp(distance - clear, k_near, k_cruiseArm - 6.5f);
    }

    /// @brief 機体の移動を画面に残しつつ、壁に遮られる手前までカメラを引く
    void camera(Game &g, const Course &a_course, float a_dt, float a_horizontal = 0, float a_vertical = 0)
    {
        if (g.debugPlay)
        {
            fixed_camera(g);
            return;
        }
        // 操縦による旋回だけを視点で追う。機体の揺り戻しや回避ロールは水平線に伝えない
        const float bank = g.bank / k_maxBank;
        follow_roll(g, a_horizontal, a_dt);
        view.orient(0, 0, cameraBank * k_rad, g.fov);
        follow_player(g, a_dt, a_horizontal, a_vertical);

        // 構図の基準を巡航時の距離に置き、引いた距離に比例して位置を固定しない
        const float arm = camera_arm();
        const float span = 2 * (arm - pullback) * view.tangent;
        // 端での回り込みは視点の平行移動で作り、機首を進行方向へ向けたままにする
        const V limits = Course::flight_limits(g.stage);
        const float y = std::lerp(cy, g.y / limits.y, .5f);
        // 視点が近づいた分、停止後まで残る回り込みの横ずれを抑える
        const float position = screen_axis(.5f + cx * k_rangeX, k_rangeX) - .5f;
        // 微調整中に水平線だけが傾いても、機体を照準の外側へ押し出さない
        const float turn = g.settings.bank ? -cameraBank / k_cameraRoll * travel * (2.f - travel) : orbitX;
        const float lateral = std::lerp(position, sway, .70f) - .056f * edgeOrbit +
                              (1.2f * lookAhead + .035f * turn) * (1.f - cx * cx);
        // 巡航時は排気口を画面の下 1/3 付近に置き、下降時にも尾翼と噴射の余白を残す
        const float vertical = y * (y < 0 ? .11f : .135f);
        const float edgeY = frameY > 0 ? .42f : .64f;
        // 水平旋回では機体を画面下側に残し、翼端と計器の余白は別に確保する
        const float tilt = cameraBank / k_cameraRoll;
        const float lift = .012f * tilt * tilt + .024f * bank * bank;
        const float rise = vertical + .018f * heave;
        // 斜め下降の終端でも左右の計器より上に翼を収める
        const float sideWeight = std::clamp((std::abs(lateral) / k_rangeX - .27f) * 2.f, 0.f, 1.f);
        // 上下の切り返しで機体が中央を横切る前から下降速度に合わせて余白を取る
        const float downWeight = std::clamp((-y + .3f * std::max(0.f, -heave)) * 1.6f, 0.f, 1.f);
        // 端で視点が正面を向いた後は余白を戻し、照準より下に尾部を残す
        // 切り返しの瞬間に横速度がゼロを通っても、傾いた翼のための余白は維持する
        const float motion = std::min(1.f, 4.f * cxRate * cxRate + 16.f * tilt * tilt);
        const float drift = motion * (2 - motion) * (1.f - limit_weight(frameX));
        const float clearance = .032f + .095f * drift + .04f * std::abs(heave) + .006f * std::max(0.f, thrust);
        const float margin = clearance * sideWeight * sideWeight * (3 - 2 * sideWeight) * downWeight;
        // 下降時は視点を機体の下へ、上昇時は背面側へ回す。端では直進時の構図へ戻す
        // 斜め下降で上側の翼が切れないよう、画面に対する機体の傾きに応じて回り込みを弱める
        const float bankDelta = std::clamp((g.bank - cameraBank) / k_maxBank, -1.f, 1.f);
        const float room = 1.f - std::max(.56f * tilt * tilt, .76f * bankDelta * bankDelta);
        // 昇降速度が乗った後は機体自身の移動で構図が変わるため、追加の変位を抑える
        const float orbit = orbitY * (1.f - .32f * heave * heave) * room;
        const float center = std::lerp(k_cruiseY - rise + orbit, edgeY, limit_weight(frameY));
        // 機体が先行する分は実距離で残し、下降中は腹側への回り込みを優先する
        const float bob = heave * (heave > 0 ? 1.25f : .65f - 1.15f * heave * heave) * (1.f - y * y);
        const float offsetX = span * k_aspect * lateral;
        const float baseHeight = span * (center - lift - margin - .5f) - bob;
        // 右下へ傾く翼端が弾数欄に近づくときだけ補う。下降時に確保した余白は重ねない
        const float right = std::clamp(.5f + 6.f * offsetX / (span * k_aspect), 0.f, 1.f);
        const float wing = std::clamp((cameraBank - g.bank) / 32.f, 0.f, 1.f);
        // 視点ロールを切ると翼だけが傾き、水平線を傾ける場合より翼端が下がる
        const float padding = g.settings.bank ? .039f * wing * (2.f - wing) : .1f * wing;
        const float available = std::max(0.f, baseHeight / span + (g.settings.bank ? .02f : .11f));
        const float weight = right * right * (3.f - 2.f * right);
        const float wingMargin = std::min(padding + .035f * downWeight * wing, available);
        const float height = baseHeight - span * wingMargin * weight;
        // 大きな逆バンクでは機体を持ち上げすぎず、横にも翼端の余白を取る
        const float overlap = g.settings.bank ? std::max(0.f, (wing - .25f) / .75f) : 0.f;
        const float shift = .026f * overlap * overlap * (3.f - 2.f * overlap);
        const float side = offsetX - shift * weight * span * k_aspect;
        orient_camera(arm, side, height, g.fov);
        // 操縦による移動を含めた視点までの経路に沿って壁を検査する
        const V player{g.x, g.y, g.s};
        const V behind = offset(offset(offset({}, view.forward, -arm), view.right, -side), view.up, height);
        const float d = a_course.camera_distance(g.stage, player, offset(player, behind));
        distance = std::clamp(d, .5f, distance + 60 * a_dt);
        view.eye = offset(absolute(g.stage, player), behind, distance / -behind.s);
        // 被弾演出も照準と描画の両方に同じ変換を使う
        if (g.page == Page::Fly && g.damageTime > .18f)
        {
            const float shake = .04f * g.settings.shake;
            view.eye = offset(view.eye, {std::sin(g.world * 154) * shake, std::cos(g.world * 120) * shake, 0});
        }
        g.sight = sight_at(g, k_sightRange);
    }

    static constexpr float k_maxBank = 48.f;

    /// @brief 最大傾斜に近づくほど勾配を緩め、旋回に入るときの小さな傾きを残す
    static float turn_curve(float a_turn)
    {
        return a_turn * (1.45f - .45f * a_turn * a_turn);
    }

    /// @brief 単独出撃では機体を回さずに回避判定の時間だけを通常作戦と共有する
    float roll_angle() const
    {
        return spin > 0 ? -direction * (.6f - spin) * 600 : 0.f;
    }

    /// @brief 操縦方式にかかわらず接触後の位置を確定してからカメラを更新する
    void constrain(Game &a_game, Course &a_course, float a_dt)
    {
        a_course.constrain(a_game, a_dt);
        if (a_game.terrainHit)
        {
            a_game.speed = 65;
            recover = .4f;
        }
    }

    /// @brief 入力は実時間で照準に積算し、機体はゲーム内時間で目標へ追従する
    void move(Game &g, const Input &i, Course &a_course, float dt, float a_real)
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
        if (g.debugPlay)
        {
            move_parallel(g, i.x, g.settings.invert ? -i.y : i.y, dt);
            g.x += shift;
            constrain(g, a_course, dt);
            fixed_camera(g);
            return;
        }
        g.roll = roll_angle();
        const float mag = std::max(1.f, std::hypot(i.x, i.y));
        const float x = i.x / mag, y = i.y / mag * (g.settings.invert ? -1 : 1);
        g.aimX = aimHorizontal.advance(g.aimX, x * k_rateX, k_horizontal, a_real);
        const float previousY = g.aimY;
        g.aimY = aimVertical.advance(g.aimY, -y * k_rateY, k_vertical, a_real);
        // 短い昇降にも反応し、照準が端に止まった後は押し続けても視点を戻す
        const float pitch = a_real > 0 ? (previousY - g.aimY) / (k_rateY * a_real) : 0.f;
        const float orbit = (pitch < 0 ? .225f : .055f) * std::tanh(4.f * pitch);
        spring(orbitY, orbitRateY, orbit, 11.f, dt);
        const V limits = Course::flight_limits(g.stage);
        const float targetX = (g.aimX - .5f) * limits.x / k_rangeX;
        const float height = .5f - g.aimY;
        const float targetY = height * limits.y / vertical_range(height);
        const float sx = 31.f - g.craft * 3, sy = 21.f - g.craft * 2;
        // ロールによる横ずれは回転中だけ保ち、終了後は保持した照準へ戻す
        const float rollOffset = step > 0 ? direction * (.6f - spin - step) * 4 / .6f : 0;
        // 逆入力時は横滑りを徐々に止め、微調整と回避ロールには通常の加速度を使う
        const float reverse = std::clamp(-x * vx / sx, 0.f, 1.f);
        const float accel = step > 0 ? 420.f : 420.f / (1.f + 2.1f * reverse);
        const float nextX = track(g.x, vx, targetX + rollOffset, 22.f, sx, accel, dt) + shift;
        const float nextY = track(g.y, vy, targetY, 22.f, sy, 300.f, dt);
        // スティックを戻しても横移動中は傾きを残す。翼端判定にも同じ姿勢を使う
        // 端では速度がゼロでも外向きの操縦を残し、逆入力では直前の旋回の勢いから反転する
        const float edge = x * g.x > 0 ? limit_weight(g.x / limits.x) : 0.f;
        const float effort = std::lerp(vx / sx, x, .18f + (g.settings.bank ? .32f : .045f) * edge);
        const float response = std::lerp(24.f, 12.f, std::min(1.f, std::abs(x) + std::abs(vx) / 8.f));
        spring(turnMomentum, turnRate, effort, response, dt);
        // 視点の追従中も翼が立ちすぎないよう、視点との差を滑らかに抑える
        const float command = -k_maxBank * turn_curve(turnMomentum);
        const float leadBank = .105f * cameraBankRate;
        const float reference = cameraBank + leadBank;
        // 旋回速度が上がるほど翼を深く傾け、同方向に回る視点に機体の傾きが埋もれないようにする
        const float speed = std::min(1.f, std::abs(turnMomentum) + std::abs(cameraBankRate) / 160.f);
        const float lean = std::lerp(14.f, 20.f, speed);
        const float relative = command - leadBank - edge * cameraBank;
        const float targetBank = g.settings.bank
                                     ? std::clamp(reference + lean * std::tanh(relative / 23.f), -k_maxBank, k_maxBank)
                                     : command;
        // 中立への復帰だけを弱い減衰にし、反転入力の応答と最大傾斜を維持する
        const float damping = std::abs(targetBank) < 2.f ? .62f : 1.f;
        g.bank = track(g.bank, bankRate, targetBank, 18.f, 300.f, 3800.f, dt, damping);
        if (std::abs(targetBank) < .001f && std::abs(g.bank) < .005f && std::abs(bankRate) < .05f)
            g.bank = bankRate = 0;
        g.x = nextX;
        g.y = nextY;
        constrain(g, a_course, dt);
        if (g.x != nextX)
            vx = 0;
        if (g.y != nextY)
            vy = 0;
        // 照準が反転しても、横滑りとバンクが残る間は先読み方向を維持する
        const float lead = .028f * (.65f * vx / sx - .35f * g.bank / k_maxBank);
        spring(lookAhead, leadRate, lead, 9.f, dt);
        camera(g, a_course, dt, x, y);
    }
};
} // namespace av
