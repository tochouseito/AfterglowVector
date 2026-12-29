#pragma once

#include "Hangar.h"

namespace av
{
/// @brief 空母上の位置は隔壁に沿った座標で計算する。船首は負の縦方向
struct Sortie
{
    static constexpr float k_heading = 126.8699f;
    static constexpr float k_floor = Hangar::k_position.y + Hangar::k_floor;
    static constexpr float k_launch = 23.f;
    static constexpr float k_end = 25.f;
    float time{}, tow{}, lift{}, taxi{}, along{}, across{}, yaw{};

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
        across = std::lerp(-7.302f, -9.f, tow);
        yaw = std::lerp(Hangar::k_yaw, k_heading, tow);
    }

    V position() const
    {
        return bay(along, across, lift - Hangar::k_floor);
    }

    /// @brief 昇降中はレンズも開口内に収め、甲板を越えてから機尾へ回り込む
    float camera(View &view, float a_idle) const
    {
        const float f0 = Hangar::camera(view, a_idle + time, 1);
        const float enter = TitleSequence::ease(time, 0, 1.65f);
        const float emerge = TitleSequence::ease(time, 7.9f, 11.8f);
        const float profile = TitleSequence::ease(time, 2, 4) - TitleSequence::ease(time, 8.5f, 10.5f);
        const float wide = TitleSequence::ease(time, 9, 12) - TitleSequence::ease(time, 15.5f, 17);
        const float tail = TitleSequence::ease(time, 15.5f, 21.8f);
        const float turn = -1.02f + .95f * TitleSequence::ease(time, 3.2f, 10) + 1.6407963f * tail;
        const float radius = 10.3f - 2.5f * TitleSequence::ease(time, 1.6f, 3.6f) + 8.4f * emerge + 1.8f * tail;
        const V p = position();
        const float dx = radius * std::sin(turn), dz = -radius * std::cos(turn);
        const V eye = offset(p, {.8f * dx - .6f * dz, 1.18f + 3.6f * emerge - .78f * tail, .6f * dx + .8f * dz});
        view.eye = offset(view.eye, offset(eye, view.eye, -1), enter);
        const V d = offset(p, view.eye, -1);
        const float pitch = std::atan2(d.y, std::hypot(d.x, d.s)) - .13f * wide;
        const float fov = std::lerp(f0, 58.f + 7.f * profile - 14.f * wide, enter);
        view.orient(std::lerp(view.yaw, std::atan2(d.x, d.s) - .24f * profile, enter),
                    std::lerp(view.pitch, pitch, enter) + .24f * tail, 0, fov);
        return fov;
    }
    template <class Place, class Light> void draw(Shape a_craft, Place &&place, Light &&light) const
    {
        place(Shape::FlightDeck, Tint::White, {0, k_floor, 0}, {128, 128, 128}, {});
        place(Shape::Lift, Tint::White, {0, k_floor + lift, 0}, {128, 128, 128}, {});
        if (time < 10)
        {
            place(Shape::LaunchBay, Tint::White, {0, k_floor, 8}, {64, 64, 64}, {});
            const float gate = TitleSequence::ease(time, 0, .6f);
            if (gate < 1)
                place(Shape::Gate, Tint::White, {0, k_floor - gate, 8}, {64, 64, 64}, {});
            const float flash = .25f + .72f * std::pow(.5f + .5f * std::sin(12 * time), 3.f);
            for (float x : {-3.f, -1.f, 1.f})
                light(bay(x, -1.52f, .15f), {1.4f, 1.2f, .001f}, {}, flash, {1.5f, .29f, .018f});
            light(bay(-3.52f, -2.22f, 3.88f), {2.4f, 2.8f, .001f}, {}, flash, {1.5f, .29f, .018f});
            for (float x : {-6.f, -3.f, 0.f, 3.f})
                light(bay(x, -5.96f, 5.6f), {4.f, 3.f, .001f}, {}, .23f, {.62f, .78f, 1});
        }

        // 車体原点は格納庫と共通。前脚へ寄せてから一緒に後退し、上甲板で退避する
        const float join = TitleSequence::ease(time, 0, 1.35f);
        const float exit = TitleSequence::ease(time, 10, 12.3f);
        const float x = std::lerp(-3.612f, along + 36.7f * taxi - 5.3f, join);
        const float z = std::lerp(-3.066f, across, join) + 9.8f * exit;
        const V delta = offset(bay(x, z, lift), bay(-3.612f, -3.066f, 0), -1);
        place(Shape::Tug, Tint::White, offset({0, k_floor, 8}, delta), {64, 64, 64}, {});
        for (int i = 0; i < 4; ++i)
        {
            const float row = -23.f - i * 10.f;
            place(Shape::Fighter, Tint::White, bay(row, 9, 9.24f), {7, 2.56f, 10}, {0, 42, 0});
            light(bay(row, 9, 8.06f), {9, 15, .002f}, {-90, 42, 0}, .8f, {.01f, .02f, .04f});
        }

        const auto p = position();
        const V angle{0, yaw, 0};
        place(a_craft, Tint::White, p, {7.97f, 2.8f, 12}, angle);
        place(time < .45f ? Shape::Gear : Shape::Rolling, Tint::White, p, {8, 6, 12}, angle);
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
} // namespace av
