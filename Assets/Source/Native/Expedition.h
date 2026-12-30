#pragma once

#include <algorithm>
#include <cmath>

#include "GameTypes.h"

namespace av
{
// Tools/Expedition.py も同じ節点を読む。区間を接続できるよう両端の120 mを水平に保つ。
inline constexpr V k_leg8[] = {{0, 38, 0},      {0, 38, 120},    {110, 22, 1080}, {-86, 26, 1940}, {55, 21, 2940},
                               {-52, 58, 3710}, {132, 23, 4620}, {-94, 21, 5800}, {0, 38, 6380},   {0, 38, 6500}};
inline constexpr V k_leg9[] = {{0, 38, 0},      {0, 38, 120},    {-110, 23, 790}, {88, 24, 1700},
                               {-70, 49, 2460}, {135, 23, 3410}, {0, 38, 4380},   {0, 38, 4500}};
inline constexpr V k_leg10[] = {{0, 38, 0},      {0, 38, 120},      {60, 121, 760}, {-120, 387, 1700},
                                {86, 445, 2670}, {-124, 378, 3880}, {0, 410, 4880}, {0, 410, 5000}};
inline constexpr V k_leg11[] = {{0, 38, 0},      {0, 38, 120},     {154, 54, 970}, {-92, 26, 1870}, {-18, 49, 2320},
                                {112, 24, 2920}, {-127, 40, 3820}, {0, 38, 4880},  {0, 38, 5000}};
inline constexpr V k_leg12[] = {{0, 410, 0},     {0, 410, 120},    {-85, 485, 1010}, {0, 434, 1750}, {0, 434, 2200},
                                {95, 422, 2800}, {-80, 391, 3500}, {0, 420, 4120},   {0, 420, 4600}, {104, 220, 5430},
                                {-72, 54, 6200}, {0, 38, 6880},    {0, 38, 7000}};
inline constexpr V k_leg13[] = {{0, 38, 0},       {0, 38, 120},    {-138, 109, 1080}, {65, 288, 2020},
                                {0, 292, 2630},   {0, 292, 2880},  {0, 42, 3500},     {104, 28, 4200},
                                {-127, 94, 5020}, {132, 27, 6040}, {0, 38, 6880},     {0, 38, 7000}};
inline constexpr V k_leg14[] = {{0, 38, 0},        {0, 38, 120},    {-90, 252, 970},  {100, 275, 1900},
                                {-121, 134, 2650}, {20, 342, 3460}, {103, 168, 4300}, {-103, 193, 5090},
                                {0, 38, 5880},     {0, 38, 6000}};
inline constexpr V k_leg15[] = {{0, 38, 0},      {0, 38, 120},    {86, 105, 860}, {-89, 47, 1630}, {15, 27, 2300},
                                {119, 92, 3160}, {-84, 34, 3880}, {0, 38, 4380},  {0, 38, 4500}};
inline constexpr V k_leg16[] = {{0, 38, 0},       {0, 38, 120},     {-62, 24, 660},  {142, 178, 1420}, {-86, 74, 2280},
                                {124, 216, 3050}, {-20, 117, 3780}, {-96, 22, 4330}, {0, 38, 4880},    {0, 38, 5000}};
inline constexpr V k_leg17[] = {{0, 38, 0},        {0, 38, 120},    {140, 133, 790}, {-109, 275, 1580}, {98, 151, 2240},
                                {-122, 295, 2920}, {77, 172, 3560}, {-97, 53, 4280}, {0, 38, 4880},     {0, 38, 5000}};
inline constexpr V k_leg18[] = {{0, 38, 0},     {0, 38, 120},     {-70, 76, 920},  {80, 38, 1620}, {-60, 34, 2330},
                                {55, 72, 2970}, {-122, 29, 3630}, {100, 33, 4470}, {0, 38, 5380},  {0, 38, 5500}};
inline constexpr V k_leg19[] = {{0, 38, 0},        {0, 38, 120},     {0, 28, 660},       {100, -136, 1320},
                                {-112, -85, 2070}, {84, -176, 2780}, {-120, -165, 3440}, {110, -65, 4180},
                                {0, 30, 4830},     {0, 38, 5380},    {0, 38, 5500}};
inline constexpr V k_leg20[] = {{0, 38, 0},      {0, 38, 120},     {145, 44, 1030}, {-120, 121, 2130}, {36, 47, 2870},
                                {123, 39, 3700}, {-110, 93, 4680}, {0, 38, 5880},   {0, 38, 6000}};
inline constexpr V k_leg21[] = {{0, 38, 0},        {0, 38, 120},     {-138, 105, 790},  {105, 174, 1430},
                                {-154, 267, 2140}, {144, 330, 2890}, {-148, 235, 3620}, {134, 142, 4340},
                                {0, 38, 5380},     {0, 38, 5500}};

/// @brief 後半の航路・光源・危険箇所。距離はステージ先頭から測り、位置は経路断面の中心を基準にする
struct Expedition
{
    /// @brief 高低差のある閉鎖空間で壁の向こうを照準できないようにする
    static bool interior(int a_stage, float a_s)
    {
        return (a_stage == 12 && a_s >= 1750 && a_s <= 4600) || (a_stage == 19 && a_s >= 660 && a_s <= 4830);
    }

    /// @brief 砲塔や放電など接触する箇所を列挙。発生地点は予告中も固定し、中心に退避幅を確保する
    template <class F> static void hazards(int a_stage, float a_from, float a_to, F a_take)
    {
        const int first = std::max(0, static_cast<int>(std::ceil((a_from - 400) / 300)));
        const float end = std::min(a_to, k_length[a_stage] - 310);
        for (int i = first; i * 300 + 400 <= end; ++i)
        {
            const float s = i * 300.f + 400;
            const float side = (i + i / 3) % 2 ? -1.f : 1.f;
            const float x = side * (13.f + (i * 7 % 9));
            switch (a_stage)
            {
            case 8:
            case 9:
                a_take(V{x, -11, s}, V{10, 28, 18});
                break;
            case 10:
                a_take(V{x, i % 2 ? -6.f : 5.f, s}, V{12, 10, 12});
                break;
            case 11:
                a_take(V{x, -12, s}, V{14, 27, 19});
                break;
            case 12:
                if (interior(a_stage, s))
                    a_take(V{side * 23, 0, s}, V{29, 46, 12});
                break;
            case 13:
                a_take(V{side * 24, -4, s}, V{21, 64, 18});
                break;
            case 14:
                a_take(V{x, 0, s}, V{6, 85, 6});
                break;
            case 15:
                a_take(V{x, -5, s}, V{6, 56, 6});
                break;
            case 16:
            case 18:
                a_take(V{x, -10, s}, V{9, 38, 9});
                break;
            case 17:
                a_take(V{side * 23, -6, s}, V{23, 21, 23});
                break;
            case 19:
                if (interior(a_stage, s))
                    a_take(V{x, 14, s}, V{12, 36, 12});
                break;
            case 20:
                a_take(V{x, 0, s}, V{10, 46, 14});
                break;
            case 21:
                a_take(V{side * 22, 0, s}, V{26, 65, 14});
                break;
            }
        }
    }

    /// @brief 遠景をステージ端で退避し、降水粒子の流れを実際の機速に合わせる
    template <class Draw> static void atmosphere(const Game &a_g, Draw &a_draw)
    {
        const int stage = a_g.stage;
        const float s = a_g.s, t = a_g.world;
        const float start = stage == 12 ? 500.f : s;
        const float end = stage == 10 ? 500.f : k_length[stage] - s;
        const float blend = std::clamp(std::min(start, end) / 500, 0.f, 1.f);
        const float retreat = 3100 * (1 - blend) * (1 - blend);
        if (stage == 8 || stage == 9 || stage == 10 || stage == 12 || stage == 14 || stage == 15)
        {
            const Tint sky = stage == 8 ? Tint::Glass : stage == 9 || stage == 14 ? Tint::Steel : Tint::Dark;
            a_draw(Shape::Box, sky, {0, retreat, s + 940}, {4800, 3000, 4}, {});
            if (stage == 8)
            {
                a_draw(Shape::Box, Tint::Orange, {0, retreat + 37, s + 930}, {4500, 230, 1}, {});
                a_draw(Shape::Ball, Tint::Gold, {-217, retreat + 120, s + 790}, {124, 124, 124}, {});
            }
            else if (stage == 10 || stage == 12)
            {
                for (int i = -5; i <= 5; ++i)
                    a_draw(Shape::Box, Tint::Glass, {i * 147.f, retreat - 216.f - 4 * i * i, s + 913}, {153, 230, 6},
                           {0, 0, -3.f * i});
            }
            else if (stage == 15)
            {
                for (int i = 0; i < 12; ++i)
                {
                    const float y = retreat + 210 + 62 * std::sin(t * .4f + i * .64f);
                    a_draw(Shape::Box, i % 2 ? Tint::White : Tint::Cyan, {i * 84.f - 475, y, s + 755},
                           {86, 13 + 7 * std::sin(i + t), 1}, {0, 0, 20 * std::cos(t * .4f + i * .64f)});
                }
            }
        }
        if (stage == 9 || stage == 14 || stage == 17 || stage == 11 || stage == 18)
        {
            const bool sand = stage == 11;
            if (sand && (s < 1700 || s > 3100))
                return;
            for (int i = 0; i < 10; ++i)
            {
                const float sign = i % 2 ? 1.f : -1.f;
                const float drift = std::fmod(127.f * i + t * 6, 39.f);
                const float z = std::fmod(119.f * i + 7200 - s, 162.f);
                if (stage == 9 || stage == 14 || (stage == 17 && i < 8))
                    a_draw(Shape::Ball, Tint::Ice,
                           {sign * (98 + 9 * std::sin(i + t)), (stage == 14 ? 47.f : -12.f) + i, z * 3 + s},
                           {106, stage == 14 ? 60.f : 18.f, 111}, {});
                if (stage != 9)
                {
                    const float y = (stage == 18 ? 1.f : -1.f) * (drift - 19);
                    a_draw(Shape::Box,
                           sand          ? Tint::Gold
                           : stage == 14 ? Tint::Glass
                                         : Tint::White,
                           {a_g.x + sign * (4 + i * 2), y, s + z * .65f}, {.18f, stage == 14 ? 4.f : .36f, .64f},
                           {0, 0, 16});
                }
            }
        }
    }

    /// @brief 衝突判定と同じ断面に装飾と可動部を重ねる
    template <class Draw> static void obstacle(const Game &a_g, V a_p, V a_size, Draw &a_draw)
    {
        const int stage = a_g.stage;
        const float x = a_p.x, y = a_p.y, s = a_p.s;
        const float phase = a_g.world * 4 + s;
        const float face = s - .5f * a_size.s - .2f;
        const auto box = [&](Tint a_color, V a_pos, V a_dim, float a_angle = 0)
        { a_draw(Shape::Box, a_color, a_pos, a_dim, {0, 0, a_angle}); };
        if (stage == 14)
        {
            // 放電路の両端を固定し、中間節点だけを短い周期でずらす
            const float arc = std::sin(std::floor(a_g.world * 12) + s) * 2;
            for (int i = 0; i < 4; ++i)
            {
                const float dir = i % 2 ? 1.f : -1.f;
                box(Tint::White, {x, (i - 1.5f) * 22, s}, {1.6f, 22.8f, 2}, dir * arc * 5.15f);
            }
            box(Tint::Cyan, a_p, {.8f, 85, 3});
            return;
        }
        if (stage == 16 || stage == 18)
        {
            box(Tint::Orange, a_p, a_size);
            box(Tint::Gold, {x, y - 1, face}, {3, 36, .5f});
            for (int i = 0; i < 3; ++i)
            {
                const float t = std::fmod(a_g.world * 1.4f + i / 3.f, 1.f);
                box(Tint::Gold, {x + (i - 1) * 6 * t, 8 + 29 * t - 23 * t * t, s}, {1, 4 - 3 * t, 1}, (1 - i) * 20.f);
            }
            return;
        }
        if (stage == 17)
        {
            a_draw(Shape::Ball, Tint::White, a_p, a_size, {phase * 27, 0, 0});
            a_draw(Shape::Ball, Tint::Ice, {x, y + 2, s + 8}, {18, 18, 20}, {0, 0, phase * 18});
            return;
        }
        const Tint shell = stage == 19 ? Tint::Glass : stage == 11 || stage == 13 ? Tint::Steel : Tint::Dark;
        const Tint trim = stage == 19 || stage == 15 || stage == 9 ? Tint::Cyan : Tint::Orange;
        box(shell, a_p, a_size);
        box(trim, {x, y, face}, {a_size.x * .87f, 1, .6f});
        if (stage == 8 || stage == 9)
        {
            box(Tint::Steel, {x, 0, s}, {11, 4, 19});
            box(trim, {x, 0, face - .5f}, {9, 1, .5f});
            box(Tint::Dark, {x, -22, s}, {12, 10, 63});
            if (stage == 9)
                box(Tint::White, {x + 16 * std::sin(phase * .2f), 29, s}, {.6f, 64, 1}, -33 * std::sin(phase * .2f));
        }
        else if (stage == 10)
        {
            box(Tint::Glass, {x, y, face}, {10, 8, .5f}, phase * 10);
            a_draw(Shape::Ball, Tint::White, {x, y, face - 1}, {3, 3, 3}, {});
        }
        else if (stage == 19)
        {
            box(Tint::White, {x, y + 1, face}, {1, 32, 1});
            box(Tint::Glass, {x + 2, y + 1, s}, {6, 36, 8}, -11);
        }
        else
        {
            box(trim, {x, y, face}, {1, a_size.y * .87f, .6f});
            if (stage == 21 || stage == 20)
                box(Tint::Red, {x, y, face - 1}, {8, 1, 1}, phase * 27);
        }
    }
};
} // namespace av
