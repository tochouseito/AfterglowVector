#pragma once

#include "TitleLighting.h"

namespace av
{
/// @brief 格納庫のカメラと駐機モデルを同じ座標系に置く。飛行シミュレーションの姿勢は変更しない
struct Hangar
{
    static constexpr V k_position{3.17f, .64f, 13.25f};
    static constexpr float k_yaw = 141.5f;
    static constexpr float k_floor = -2.46f;
    static constexpr float k_fov = 34.f;

    /// @brief 機首付近から側面へ回り込み、下の性能表に脚が重ならないように視線を下げる
    static float camera(View &a_view, float a_time, float a_progress = 0)
    {
        const float t = TitleSequence::ease(a_progress, 0, 1);
        const V start{.86f * std::sin(a_time * .32f), .024f * std::sin(a_time * .21f), .14f * std::sin(a_time * .23f)};
        const V end{10.8f + .46f * std::sin(a_time * .32f), 1.7f, 0};
        a_view.eye = offset(start, offset(end, start, -1), t);
        a_view.eye.s -= 4.f * t * (1 - t);
        const float x = t * k_position.x - a_view.eye.x;
        const float depth = 10.5f + t * (k_position.s - 10.5f - a_view.eye.s);
        const float fov = k_fov + 10.f * t;
        a_view.orient(std::atan2(x, depth), -.237f * t, 0, fov);
        return fov;
    }

    /// @brief 甲板を脚の接地点に合わせ、警告灯と天井灯の周囲に光を重ねる
    template <class Place, class Light> static void draw(float time, Shape a_craft, Place &&place, Light &&light)
    {
        constexpr float deck = k_position.y + k_floor;
        place(Shape::Hangar, Tint::White, {0, deck, 8}, {64, 64, 64}, {});
        // CarrierBay.py の隔壁に沿う局所座標からカメラと共通の座標へ変換
        const auto bay = [](float x, float y, float h) -> V
        { return {.8f * x - .6f * y, deck + h, 20 + .6f * x + .8f * y}; };
        const float pulse = .15f + .82f * std::pow(.5f + .5f * std::sin(time * 3.8f), 3.f);
        light(bay(-3.52f, -2.22f, 3.88f), {2.4f, 2.8f, .001f}, {}, pulse, {1.5f, .29f, .018f});
        for (float x : {-6.f, -3.f, 0.f, 3.f})
            light(bay(x, -5.96f, 5.6f), {4.f, 3.f, .001f}, {}, .23f, {.62f, .78f, 1});
        for (float x : {-3.f, -1.f, 1.f})
            light(bay(x, -1.52f, .15f), {1.4f, 1.2f, .001f}, {}, .66f, {1.5f, .29f, .018f});
        const V angle{0, k_yaw, 0};
        place(a_craft, Tint::White, k_position, {7.97f, 2.8f, 12}, angle);
        place(Shape::Gear, Tint::White, k_position, {8, 6, 12}, angle);

        // 床面に接する車輪の影と機体の下の広い影を同じ姿勢で配置する
        View local;
        local.orient(-k_yaw * k_rad, 0, 0, 50);
        const auto shade = [&](float x, float z, float width, float length, float alpha)
        {
            V p = offset(offset(k_position, local.right, x), local.forward, -z);
            p.y += k_floor + .018f;
            light(p, {width, length, .002f}, {-90, k_yaw, 0}, alpha, {.002f, .005f, .014f});
        };
        shade(-.55f, 0, 11, 23, .91f);
        shade(0, -3.24f, 2.6f, 3.6f, .98f);
        for (float side : {-.86f, .86f})
            shade(side, 1.42f, 2.7f, 3.8f, .98f);
    }
};
} // namespace av
