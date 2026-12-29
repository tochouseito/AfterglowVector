#pragma once

#include "Hangar.h"

namespace av
{
/// @brief 空母上の位置は隔壁に沿った座標で計算する。船首は負の縦方向
struct Sortie
{
    static constexpr float k_heading = 126.8699f;
    static constexpr float k_floor = Hangar::k_position.y + Hangar::k_floor;
    static constexpr float k_launch = k_shoot;
    static constexpr float k_end = k_sortieEnd;
    static constexpr float k_run = .5f * k_cruise * (k_end - k_launch);
    static constexpr float k_climb = 2;
    float time{}, tow{}, lift{}, taxi{}, along{}, across{}, yaw{}, run{}, air{}, blend{};

    static V bay(float x, float z, float h)
    {
        return {.8f * x - .6f * z, k_floor + h, 20 + .6f * x + .8f * z};
    }

    explicit Sortie(float a_time) : time(a_time)
    {
        tow = TitleSequence::ease(time, .6f, 3.5f);
        lift = 8 * TitleSequence::ease(time, 3.6f, 10);
        taxi = TitleSequence::ease(time, 11.5f, 21);
        along = std::lerp(-1.514f, 14.7f, tow) - 36.7f * taxi;
        const float elapsed = std::max(0.f, time - k_launch);
        run = .5f * k_cruise * elapsed * elapsed / (k_end - k_launch);
        blend = TitleSequence::ease(time, 24.1f, k_end);
        along -= run;
        air = TitleSequence::ease(time, 24.46f, k_end);
        across = std::lerp(-7.302f, -9.f, tow);
        yaw = std::lerp(Hangar::k_yaw, k_heading, tow);
    }

    V position() const
    {
        return bay(along, across, lift - Hangar::k_floor + air * k_climb);
    }

    V attitude(const View &flight) const
    {
        const float t = TitleSequence::ease(time, 24.68f, k_end);
        return {std::lerp(7.f * air, flight.pitch / k_rad, t), yaw - t * flight.yaw / k_rad, t * flight.roll / k_rad};
    }

    /// @brief 昇降中はレンズも開口内に収め、甲板を越えてから機尾へ回り込む
    float camera(View &view, float a_idle, float a_shake) const
    {
        const float f0 = Hangar::camera(view, a_idle + time, 1);
        const float enter = TitleSequence::ease(time, 0, 1.65f);
        const float emerge = TitleSequence::ease(time, 7.8f, 11.2f);
        const float profile = TitleSequence::ease(time, 1.8f, 3.4f) - TitleSequence::ease(time, 8.5f, 10.5f);
        const float wide = TitleSequence::ease(time, 9, 12) - TitleSequence::ease(time, 15.5f, 17);
        const float tail = TitleSequence::ease(time, 15.5f, 21.8f);
        const float turn = -1.02f + .95f * TitleSequence::ease(time, 5.2f, 12.3f) + 1.6407963f * tail;
        const float radius = 10.3f - 1.15f * TitleSequence::ease(time, 1.6f, 3.6f) + 7.05f * emerge + 1.8f * tail;
        const V p = position();
        const float dx = radius * std::sin(turn), dz = -radius * std::cos(turn);
        const V eye = offset(p, {.8f * dx - .6f * dz, 1.18f + 3.6f * emerge - .78f * tail, .6f * dx + .8f * dz});
        view.eye = offset(view.eye, offset(eye, view.eye, -1), enter);
        const float impulse = TitleSequence::ease(time, 22.4f, 23.2f) * (1 - air);
        view.eye = offset(view.eye, {std::sin(113 * time), std::cos(82 * time), 0}, .036f * a_shake * impulse);
        const V d = offset(p, view.eye, -1);
        const float pitch = std::atan2(d.y, std::hypot(d.x, d.s)) - .13f * wide;
        const float fov = std::lerp(f0, 58.f + 21.f * profile - 14.f * wide, enter) + 11 * impulse;
        view.orient(std::lerp(view.yaw,
                              std::atan2(d.x, d.s) - (.44f - .14f * TitleSequence::ease(time, 5, 9)) * profile, enter),
                    std::lerp(view.pitch, pitch, enter) + .135f * tail + .105f * air, 0, fov);
        return fov;
    }
    template <class Place, class Light>
    void draw(Shape a_craft, Place &&place, Light &&light, const View &flight = {}) const
    {
        place(Shape::FlightDeck, Tint::White, {0, k_floor, 0}, {128, 128, 128}, {});
        place(Shape::Lift, Tint::White, {0, k_floor + lift, 0}, {128, 128, 128}, {});
        if (time < 10)
        {
            place(Shape::LaunchBay, Tint::White, {0, k_floor, 8}, {64, 64, 64}, {});
            const float gate = TitleSequence::ease(time, 0, .6f);
            if (gate < 1)
                place(Shape::Gate, Tint::White, {0, k_floor - gate, 8}, {64, 64, 64}, {});
        }
        if (time < 4)
        {
            const float flash = .25f + .72f * std::pow(.5f + .5f * std::sin(12 * time), 3.f);
            for (float x : {-3.f, -1.f, 1.f})
                light(bay(x, -1.52f, .15f), {1.4f, 1.2f, .001f}, {}, flash, {1.5f, .29f, .018f});
            light(bay(-3.52f, -2.22f, 3.88f), {2.4f, 2.8f, .001f}, {}, flash, {1.5f, .29f, .018f});
            for (float x : {-6.f, -3.f, 0.f, 3.f})
                light(bay(x, -5.96f, 5.6f), {4.f, 3.f, .001f}, {}, .23f, {.62f, .78f, 1});
        }

        // 車体原点は格納庫と共通。前脚へ寄せてから一緒に後退し、上甲板で退避する
        const float join = TitleSequence::ease(time, 0, .95f);
        const float exit = TitleSequence::ease(time, 10, 12.3f);
        const float heading = (yaw - k_heading) * k_rad;
        const float x = std::lerp(-3.612f, along + run + 36.7f * taxi - 5.58f * std::cos(heading), join);
        const float z = std::lerp(-3.066f, across - 5.58f * std::sin(heading), join) + 9.8f * exit;
        const float turn = (yaw - 53.13f) * join - 90 * TitleSequence::ease(time, 10, 10.85f);
        View pivot;
        pivot.orient(-turn * k_rad, 0, 0, 58);
        const V base = bay(x, z, lift);
        const V tractor = offset(offset(base, pivot.right, 1.05f), pivot.forward, -7.38f);
        place(Shape::Tug, Tint::White, tractor, {64, 64, 64}, {0, turn, 0});
        if (time >= 4)
            light(bay(x, z, lift + .045f), {3, 5, .002f}, {-90, turn + 53.13f, 0}, .94f, {.002f, .005f, .014f});
        if (time >= .95f && time < 10)
            place(Shape::Box, Tint::Gold,
                  bay(along - 3.91f * std::cos(heading), across - 3.91f * std::sin(heading), lift + .31f),
                  {.11f, .11f, 1.45f}, {0, yaw, 0});
        for (int i = 0; i < 4; ++i)
        {
            const float row = -23.f - i * 10.f;
            place(Shape::Fighter, Tint::White, bay(row, 9, 9.24f), {7, 2.56f, 10}, {0, 42, 0});
            if (time >= 4)
                light(bay(row, 9, 8.06f), {9, 15, .002f}, {-90, 42, 0}, .8f, {.01f, .02f, .04f});
        }

        const auto p = position();
        // 折り畳み板は手前のヒンジを固定して排気を上へ逃がす
        const float deflect = TitleSequence::ease(time, 20.93f, 22.25f) - TitleSequence::ease(time, 23.2f, 24);
        if (deflect > 0)
        {
            const float tilt = 57 * deflect;
            for (int i = -2; i <= 2; ++i)
            {
                const V plate =
                    bay(-15.f + 1.55f * std::cos(tilt * k_rad), -9 + 2.f * i, 8.14f + 1.55f * std::sin(tilt * k_rad));
                place(Shape::Box, Tint::Steel, plate, {1.94f, .19f, 3.1f}, {-tilt, yaw, 0});
                place(Shape::Box, Tint::Gold,
                      offset(plate,
                             {.8f * std::cos(tilt * k_rad), std::sin(tilt * k_rad), .6f * std::cos(tilt * k_rad)},
                             1.5f),
                      {1.94f, .23f, .13f}, {-tilt, yaw, 0});
            }
        }
        const V angle = attitude(flight);
        place(a_craft, Tint::White, p, {7.97f, 2.8f, 12}, angle);
        if (air < .94f)
            place(time < .45f ? Shape::Gear : Shape::Rolling, Tint::White, p, {8, 6 * (1 - air), 12}, angle);
        const float power = TitleSequence::ease(time, 21.6f, 23.1f);
        if (power > 0)
        {
            View body;
            body.orient(-angle.y * k_rad, angle.x * k_rad, angle.s * k_rad, 58);
            float spacing = .87f, height = -.47f;
#ifdef AV_LOCAL_AIRCRAFT
            spacing = a_craft == Shape::Player ? .51f : a_craft == Shape::PlayerB ? .73f : 1.16f;
            height = a_craft == Shape::Player ? -.76f : a_craft == Shape::PlayerB ? -.38f : -.29f;
#endif
            for (float side : {-spacing, spacing})
            {
                const V nozzle = offset(offset(offset(p, body.forward, -5.54f), body.right, side), body.up, height);
                const float length = std::lerp((3.6f + .25f * std::sin(62 * time)) * power, 1.15f, blend);
                const float width = std::lerp(.49f, .44f, blend);
                place(Shape::Ball, Tint::Orange, offset(nozzle, body.forward, -std::lerp(.4f, .35f, blend) * length),
                      {width, width, length}, angle);
                if (blend >= 1)
                    continue;
                const float core = .33f * (1 - blend);
                place(Shape::Ball, Tint::White, offset(nozzle, body.forward, -.43f * length), {core, core, length},
                      angle);
                light(offset(nozzle, body.forward, -length), {3.1f, 3.1f, .001f}, angle, .91f * power * (1 - blend),
                      {1.55f, .35f, .04f});
            }
        }
        if (run > 76)
            return;
        View local;
        local.orient(-yaw * k_rad, 0, 0, 50);
        const auto shade = [&](float side, float nose, float w, float h)
        {
            V point = offset(offset(p, local.right, side), local.forward, nose);
            point.y = k_floor + lift + .052f;
            light(point, {w, h, .002f}, {-90, yaw, 0}, .95f, {.002f, .005f, .014f});
        };
        shade(-.55f, 0, 11, 23);
        shade(0, 3.24f, 2.6f, 3.6f);
        for (float side : {-.86f, .86f})
            shade(side, -1.42f, 2.7f, 3.8f);
    }
};

/// @brief カタパルトの終点を空域の始点に重ね、格納庫から飛行まで同じワールド座標を使う
struct DeckFrame
{
    int stage;
    V point(V local) const
    {
        const V end = Sortie::bay(-22 - Sortie::k_run, -9, 8 - Hangar::k_floor + Sortie::k_climb);
        const V d = offset(local, end, -1);
        return offset(Course::center(stage, 0), {-.6f * d.x + .8f * d.s, d.y, -.8f * d.x - .6f * d.s});
    }
    static V angles(V local)
    {
        return {local.x, local.y - Sortie::k_heading, local.s};
    }
    void camera(View &view, float &fov, const Sortie &pose, const View &flight, float targetFov) const
    {
        // 機体を基準にした相対位置で補間し、射出速度をカメラにも引き継ぐ
        const V eye = point(view.eye);
        const V target = offset(flight.eye, offset(point(pose.position()), Course::center(stage, 0), -1));
        const float t = pose.blend;
        view.eye = offset(eye, offset(target, eye, -1), t);
        fov = std::lerp(fov, targetFov, t);
        view.orient(std::lerp(view.yaw + Sortie::k_heading * k_rad, flight.yaw, t),
                    std::lerp(view.pitch, flight.pitch, t), std::lerp(view.roll, flight.roll, t), fov);
    }
};
} // namespace av
