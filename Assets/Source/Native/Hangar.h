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
    static constexpr float k_depth = 55.f;

    /// @brief 遠景は固定し、手前の駐機位置に対してカメラを左右にドリーさせる
    static void camera(View &view, float time)
    {
        view.eye = {.23f * std::sin(time * .32f), .024f * std::sin(time * .21f), .14f * std::sin(time * .23f)};
        view.orient(0, 0, 0, k_fov);
    }

    /// @brief 元の画像の端が見えない余白を設け、灯火を画像の位置に固定する
    template <class Place, class Light> static void draw(float time, bool background, Place &&place, Light &&light)
    {
        const float h = 2 * k_depth * std::tan(k_fov * k_rad * .5f) * 1.025f;
        const float w = h * k_aspect;
        if (background)
        {
            place(Shape::Hangar, Tint::White, {0, 0, k_depth}, {w, h, .01f}, {});
            const float pulse = .15f + .82f * std::pow(.5f + .5f * std::sin(time * 3.8f), 3.f);
            light({-.083f * w, .222f * h, k_depth - .06f}, {3.8f, 4.4f, .001f}, {}, pulse, {1.5f, .29f, .018f});
        }
        else
        {
            // 制作素材がない環境でも床、天井、舷側開口部と誘導線で駐機を表現する
            place(Shape::Box, Tint::Steel, {0, k_position.y + k_floor - .12f, 24}, {64, .2f, 58}, {});
            place(Shape::Box, Tint::Dark, {-10, 5, 29}, {37, 18, .2f}, {});
            place(Shape::Box, Tint::Dark, {0, 6, 22}, {60, .4f, 55}, {});
            for (int i = 0; i < 8; ++i)
            {
                const float z = 6 + 3.f * i;
                place(Shape::Box, Tint::Steel, {0, 5.6f, z}, {43, .65f, .36f}, {});
                place(Shape::Box, Tint::White, {0, 5.24f, z}, {11, .09f, .48f}, {});
                place(Shape::Box, Tint::Steel, {-14 + i * 3.f, 1.65f, 28}, {.5f, 8, .6f}, {});
                place(Shape::Box, Tint::Orange, {-14 + i * 3.f, 2.8f, 27.6f}, {.2f, .56f, .22f}, {});
            }
            for (float x : {-2.f, 6.f})
                place(Shape::Box, Tint::Gold, {x, k_position.y + k_floor - .01f, 17}, {.12f, .018f, 26}, {0, 21, 0});
        }
        const V angle{0, k_yaw, 0};
        place(Shape::Player, Tint::White, k_position, {7.97f, 2.8f, 12}, angle);
        place(Shape::Gear, Tint::White, k_position, {8, 6, 12}, angle);

        // 床面に接する車輪の影と機体の下の広い影を同じ姿勢で配置する
        View local;
        local.orient(-k_yaw * k_rad, 0, 0, 50);
        const auto shade = [&](float x, float z, float width, float length, float alpha)
        {
            V p = offset(offset(k_position, local.right, x), local.forward, -z);
            p.y += k_floor;
            light(p, {width, length, .002f}, {-90, k_yaw, 0}, alpha, {.002f, .005f, .014f});
        };
        shade(-.55f, 0, 11, 23, .91f);
        shade(0, -3.24f, 2.6f, 3.6f, .98f);
        for (float side : {-.86f, .86f})
            shade(side, 1.42f, 2.7f, 3.8f, .98f);
    }
};
} // namespace av
