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
    V point(float a_x, float a_y, float a_z) const
    {
        return offset(offset(offset(eye, forward, a_z), right, (a_x - .5f) * 2 * tangent * a_z * k_aspect), up,
                      (.5f - a_y) * 2 * tangent * a_z);
    }
};

struct Flight
{
    float vx{}, vy{}, cx{}, cy{}, distance{18}, spin{}, cool{}, recover{};
    int direction{};
    View view{};

    /// @brief 入力中の速度と、離した後に減速できる時間を軸ごとに保持する
    struct ReticleAxis
    {
        static constexpr float k_brakeTime = .10f;
        float speed{}, remaining{};

        /// @brief 直接入力を優先し、無入力時だけ速度を二次曲線でゼロまで落とす
        float advance(float a_position, float a_speed, float a_range, float a_real)
        {
            if (a_real <= 0)
                return a_position;
            if (a_speed != 0)
            {
                // 短いタップで大きく滑らないよう、同方向に押した時間だけ余韻を与える
                remaining = std::min(k_brakeTime, (speed * a_speed > 0 ? remaining : 0.f) + a_real);
                speed = a_speed;
                a_position += speed * a_real;
            }
            else if (remaining > 0)
            {
                // v(t) = v0 (1 - t/T)^2 を区間積分し、停止距離を更新頻度に依存させない
                const float step = std::min(remaining, a_real);
                const float t = step / remaining;
                a_position += speed * step * (1 - t + t * t / 3);
                speed *= (1 - t) * (1 - t);
                remaining -= step;
            }
            if (a_position <= .5f - a_range || a_position >= .5f + a_range)
            {
                *this = {};
                return std::clamp(a_position, .5f - a_range, .5f + a_range);
            }
            return a_position;
        }
    };
    ReticleAxis aimHorizontal{}, aimVertical{};

    static constexpr float k_rangeX = .18f, k_rangeY = .22f;
    static constexpr float k_rateX = k_rangeX / .50f, k_rateY = k_rangeY / .375f;

    /// @brief リプレイで指定した画面座標まで照準を動かす入力を作る
    static void aim_at(Input &a_input, const Game &a_game, float a_x, float a_y, float a_real)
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

    /// @brief 通過点をリプレイ用の照準入力へ変換する
    static void steer(Input &a_input, const Game &a_game, V a_target, float a_real)
    {
        const V limits = Course::flight_limits(a_game.stage);
        aim_at(a_input, a_game, .5f + k_rangeX * a_target.x / limits.x, .5f - k_rangeY * a_target.y / limits.y, a_real);
    }

    /// @brief 画面上の入力位置を通る視線と、指定した進行距離にある平面の交点を求める
    Sight sight_at(const Game &a_game, float a_ahead) const
    {
        // 飛行時は yaw と pitch がゼロなのでカメラの奥行きと経路の距離が一致する
        const float s = a_game.s + a_ahead;
        const V world = view.point(a_game.aimX, a_game.aimY, s - view.eye.s);
        const V center = Course::center(a_game.stage, s);
        return {{world.x - center.x, world.y - center.y, s}, view.project(world)};
    }

    /// @brief 照準点を向く機首軸の周りでバンクとロールを適用する
    static View aircraft(const Game &a_game)
    {
        const V delta = offset(a_game.sight.point, {a_game.x, a_game.y, a_game.s}, -1);
        View body;
        body.orient(std::atan2(delta.x, delta.s), std::atan2(delta.y, std::hypot(delta.x, delta.s)),
                    (a_game.bank + a_game.roll) * k_rad, a_game.fov);
        return body;
    }

    /// @brief 機体の移動を画面に残しつつ、壁に遮られる手前までカメラを引く
    void camera(Game &g, const Course &a_course, float a_dt)
    {
        const float roll = g.settings.bank ? std::clamp(g.bank * .25f, -9.f, 9.f) : 0.f;
        view.orient(0, 0, roll * k_rad, g.fov);
        const V limits = Course::flight_limits(g.stage);
        const float lag = std::exp2(-a_dt / .075f);
        cx = std::lerp(g.x / limits.x, cx, lag);
        cy = std::lerp(g.y / limits.y, cy, lag);

        // 下側と左右端では尾部まで収まるように引き、追従後の横位置は照準と合わせる
        const float edge = std::max(0.f, (std::abs(cx) - .4f) / .6f);
        const float arm = 18 + 6 * std::max(edge * edge, -cy);
        const float span = 2 * arm * view.tangent;
        const float lateral = cx * k_rangeX;
        const float vertical = cy * (cy < 0 ? .07f : .11f);
        const V player{g.x, g.y, g.s};
        const V behind = offset(offset({0, 0, -arm}, view.right, -span * k_aspect * lateral), view.up,
                                4 * arm / 18 - span * vertical);
        const float d = a_course.camera_distance(g.stage, player, offset(player, behind));
        distance = std::clamp(d, .5f, distance + 60 * a_dt);
        view.eye = offset(absolute(g.stage, player), behind, distance / arm);
        // 被弾演出も照準と描画の両方に同じ変換を使う
        if (g.page == Page::Fly && g.damageTime > .18f)
        {
            const float shake = .04f * g.settings.shake;
            view.eye = offset(view.eye, {std::sin(g.world * 154) * shake, std::cos(g.world * 120) * shake, 0});
        }
        g.sight = sight_at(g, 600.f);
    }

    /// @brief 入力は実時間で照準に積算し、機体はゲーム内時間で目標へ追従する
    void move(Game &g, const Input &i, Course &a_course, float dt, float a_real)
    {
        const float mag = std::max(1.f, std::hypot(i.x, i.y));
        const float x = i.x / mag, y = i.y / mag * (g.settings.invert ? -1 : 1);
        g.aimX = aimHorizontal.advance(g.aimX, x * k_rateX, k_rangeX, a_real);
        g.aimY = aimVertical.advance(g.aimY, -y * k_rateY, k_rangeY, a_real);
        const V limits = Course::flight_limits(g.stage);
        const float targetX = (g.aimX - .5f) * limits.x / k_rangeX;
        const float targetY = (.5f - g.aimY) * limits.y / k_rangeY;
        const float sx = 31.f - g.craft * 3, sy = 21.f - g.craft * 2;
        const float follow = dt > 0 ? (1 - std::exp2(-dt / .085f)) / dt : 0;
        vy = std::clamp((targetY - g.y) * follow, -sy, sy);
        const float top = k_top[g.craft] - 100, target = 100 + i.throttle * (i.throttle < 0 ? 35 : top);
        float rate =
            i.throttle == 0 ? (g.speed > 100 ? top : 35) / .8f : (i.throttle > 0 ? top / (1 + .3f * g.craft) : 50);
        if (recover > 0)
            rate = std::abs(target - g.speed) / std::max(dt, recover);
        recover = std::max(0.f, recover - dt);
        g.speed = approach(g.speed, target, rate * dt);
        g.s = std::min(g.length, g.s + g.speed * dt);
        float fov = 58 + (g.speed - 100) * (g.speed < 100 ? 4.f / 35 : 10 / top);
        g.fov = approach(g.fov, fov, dt * (fov > g.fov ? 28.57f : 20));
        constexpr float bank = 48.f;
        g.bank = approach(g.bank, -bank * x, bank * dt * (x == 0 ? 4.f : 5.f));
        cool = std::max(0.f, cool - dt);
        if (cool == 0 && i.leftRoll != i.rightRoll)
        {
            direction = i.rightRoll ? 1 : -1;
            spin = .6f;
            cool = 1.4f;
        }
        float step = std::min(spin, dt);
        spin -= step;
        g.roll = spin > 0 ? -direction * (.6f - spin) * 600 : 0;
        // ロールによる横ずれは回転中だけ保ち、終了後は保持した照準へ戻す
        const float shift = direction * step * 4 / .6f;
        const float rollOffset = step > 0 ? direction * (.6f - spin - step) * 4 / .6f : 0;
        vx = std::clamp((targetX + rollOffset - g.x) * follow, -sx, sx);
        const float nextX = g.x + vx * dt + shift, nextY = g.y + vy * dt;
        g.x = nextX;
        g.y = nextY;
        a_course.constrain(g, dt);
        if (g.terrainHit)
        {
            g.speed = 65;
            recover = .4f;
        }
        if (g.x != nextX)
            vx = 0;
        if (g.y != nextY)
            vy = 0;
        camera(g, a_course, dt);
    }
};
} // namespace av
