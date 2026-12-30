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
    float vx{}, vy{}, cx{}, cy{}, distance{18}, spin{}, cool{}, recover{}, routeBank{};
    int direction{};
    View view{};

    void camera(const Game &g, const Course &a_course, float a_dt)
    {
        float lag = std::exp2(-a_dt / .12f);
        const float lateralLag = Course::straight(g.stage) ? 3.5f : 2.f;
        cx = g.x + std::clamp((cx - g.x) * lag, -lateralLag, lateralLag);
        cy = g.y + std::clamp((cy - g.y) * lag, -2.f, 2.f);
        const V player{g.x, g.y, g.s};
        float d = a_course.camera_distance(g.stage, player, {cx, cy + 4, g.s - 18});
        distance = std::clamp(d, .5f, distance + 60 * a_dt);
        V center = Course::center(g.stage, g.s);
        const bool interior = (g.stage == 6 && g.s >= 2750 && g.s < 11650) || Expedition::interior(g.stage, g.s);
        const float entrance = g.stage == 12 ? 1750.f : g.stage == 19 ? 660.f : 2750.f;
        const float exit = g.stage == 12 ? 4600.f : g.stage == 19 ? 4830.f : 11650.f;
        const float blend = std::clamp(std::min(g.s - entrance, exit - g.s) / 200, 0.f, 1.f);
        float lead = g.stage == 2 ? 68.f : interior ? std::lerp(100.f, 54.f, blend) : 100.f;
        while (lead > 20 && a_course.blocked(g.stage, player, {0, 0, g.s + lead}))
            lead -= 10;
        V line = offset(Course::center(g.stage, g.s + lead), center, -1);
        float yaw = std::atan2(line.x, lead), pitch = std::atan2(line.y, lead);
        routeBank = 0;
        if (!Course::straight(g.stage) && (interior || g.stage >= 8))
        {
            const float ahead = Course::center(g.stage, g.s + 95).x - center.x;
            const float behind = center.x - Course::center(g.stage, g.s - 95).x;
            const float strength = g.stage == 21 ? 1.45f : 1.f;
            routeBank = strength * std::clamp((behind - ahead) * .72f, -24.f, 24.f);
            if (g.stage == 14 && g.settings.shake > 0)
                routeBank += std::clamp(std::min(g.s, g.length - g.s) / 500, 0.f, 1.f) *
                             (2 * std::sin(g.world * 13) + 3 * std::sin(g.world * 7));
        }
        const float limit = g.stage == 21 ? 16.f : Course::straight(g.stage) ? 9.f : interior ? 10.f : 8.f;
        const float roll = g.settings.bank ? std::clamp((g.bank + routeBank) * .25f, -limit, limit) : 0;
        view.orient(yaw, pitch + .02f, roll * k_rad, g.fov);
        view.eye = offset(offset(center, {cx, cy + 4 * distance / 18, 0}), view.forward, -distance);
    }

    void move(Game &g, const Input &i, Course &a_course, float dt, float a_real)
    {
        const float mag = std::max(1.f, std::hypot(i.x, i.y));
        const float x = i.x / mag, y = i.y / mag * (g.settings.invert ? -1 : 1);
        const bool manual = Course::straight(g.stage);
        const float sx = (manual ? 31.f : 24.f) - g.craft * 3, sy = (manual ? 21.f : 18.f) - g.craft * 2;
        vx = approach(vx, x * sx, sx * dt / (x == 0 ? .15f : .2f));
        vy = approach(vy, y * sy, sy * dt / (y == 0 ? .15f : .2f));
        g.aimX = approach(g.aimX, .5f + .18f * x, .18f * a_real / (x == 0 ? .18f : .09f));
        g.aimY = approach(g.aimY, .5f - .22f * y, .22f * a_real / (y == 0 ? .18f : .09f));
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
        const float bank = manual ? 48.f : 35.f;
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
        float nextX = g.x + vx * dt + direction * step * 4 / .6f, nextY = g.y + vy * dt;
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
