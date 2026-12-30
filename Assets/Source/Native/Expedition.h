#pragma once

#include <algorithm>
#include <cmath>

#include "GameTypes.h"

namespace av
{
// 地形の中心の左右・上下オフセットと進行距離。Tools/Expedition.py と共用し、機体の座標には加算しない
inline constexpr V k_relief8[] = {{0, 0, 0},      {0, 0, 120},   {29, 0, 1080},   {-22, 3, 1940}, {14, -4, 2940},
                                  {-14, 2, 3710}, {34, 1, 4620}, {-24, -3, 5800}, {0, 0, 6380},   {0, 0, 6500}};
inline constexpr V k_relief9[] = {{0, 0, 0},       {0, 0, 120},   {-25, 3, 790}, {20, -1, 1700},
                                  {-16, -2, 2460}, {31, 4, 3410}, {0, 0, 4380},  {0, 0, 4500}};
inline constexpr V k_relief10[] = {{0, 0, 0},     {0, 0, 120},    {14, 4, 760}, {-29, -4, 1700},
                                   {21, 1, 2670}, {-30, 2, 3880}, {0, 0, 4880}, {0, 0, 5000}};
inline constexpr V k_relief11[] = {{0, 0, 0},     {0, 0, 120},    {9, 0, 970},  {-6, -2, 1870}, {-1, 2, 2320},
                                   {7, -1, 2920}, {-8, -1, 3820}, {0, 0, 4880}, {0, 0, 5000}};
inline constexpr V k_relief12[] = {{0, 0, 0},      {0, 0, 120},   {-7, -2, 1010}, {0, 0, 1750},  {0, 1, 2200},
                                   {8, -2, 2800},  {-6, 1, 3500}, {0, 0, 4120},   {0, -2, 4600}, {8, 2, 5430},
                                   {-6, -1, 6200}, {0, 0, 6880},  {0, 0, 7000}};
inline constexpr V k_relief13[] = {{0, 0, 0},      {0, 0, 120},   {-11, -4, 1080}, {5, 3, 2020},
                                   {0, -1, 2630},  {0, -2, 2880}, {0, 4, 3500},    {8, -3, 4200},
                                   {-10, 0, 5020}, {11, 3, 6040}, {0, 0, 6880},    {0, 0, 7000}};
inline constexpr V k_relief14[] = {{0, 0, 0},    {0, 0, 120},   {-22, -1, 970},  {24, 4, 1900}, {-29, -4, 2650},
                                   {5, 1, 3460}, {25, 2, 4300}, {-25, -4, 5090}, {0, 0, 5880},  {0, 0, 6000}};
inline constexpr V k_relief15[] = {{0, 0, 0},    {0, 0, 120},    {6, 3, 860},  {-6, 0, 1630}, {1, -3, 2300},
                                   {8, 4, 3160}, {-6, -2, 3880}, {0, 0, 4380}, {0, 0, 4500}};
inline constexpr V k_relief16[] = {{0, 0, 0},     {0, 0, 120},    {-6, 2, 660},  {13, -2, 1420}, {-8, 0, 2280},
                                   {11, 1, 3050}, {-2, -2, 3780}, {-9, 1, 4330}, {0, 0, 4880},   {0, 0, 5000}};
inline constexpr V k_relief17[] = {{0, 0, 0},     {0, 0, 120},   {7, 1, 790},   {-6, -2, 1580}, {5, 2, 2240},
                                   {-6, 0, 2920}, {4, -1, 3560}, {-5, 2, 4280}, {0, 0, 4880},   {0, 0, 5000}};
inline constexpr V k_relief18[] = {{0, 0, 0},     {0, 0, 120},    {-6, -1, 920}, {7, 0, 1620}, {-5, 2, 2330},
                                   {5, -2, 2970}, {-11, 1, 3630}, {9, 1, 4470},  {0, 0, 5380}, {0, 0, 5500}};
inline constexpr V k_relief19[] = {{0, 0, 0},     {0, 0, 120},   {0, -2, 660},  {5, 1, 1320},
                                   {-6, 0, 2070}, {4, -2, 2780}, {-6, 2, 3440}, {6, -1, 4180},
                                   {0, -1, 4830}, {0, 0, 5380},  {0, 0, 5500}};
inline constexpr V k_relief20[] = {{0, 0, 0},     {0, 0, 120},    {26, -2, 1030}, {-22, 4, 2130}, {6, -3, 2870},
                                   {22, 0, 3700}, {-20, 3, 4680}, {0, 0, 5880},   {0, 0, 6000}};
inline constexpr V k_relief21[] = {{0, 0, 0},    {0, 0, 120},   {-8, 1, 790},  {6, 1, 1430}, {-8, -2, 2140},
                                   {8, 2, 2890}, {-8, 0, 3620}, {7, -1, 4340}, {0, 0, 5380}, {0, 0, 5500}};

/// @brief 後半の航路・光源・危険箇所。距離はステージ先頭から測り、位置は経路断面の中心を基準にする
struct Expedition
{
    // 進路に張り出す設備の通過位置。回避方向は実際の操縦と独立し、描画と接触時の復帰に使う
    inline static constexpr V k_passages[][2] = {{},
                                                 {{11, 0, 2464}, {-11, 0, 7744}},
                                                 {},
                                                 {},
                                                 {{0, -7, 2330}, {0, 7, 7430}},
                                                 {{-11, 0, 2112}, {11, 0, 9504}},
                                                 {},
                                                 {{11, 0, 2112}, {-11, 0, 7744}},
                                                 {{-11, 0, 1300}, {11, 0, 4600}},
                                                 {{11, 0, 1000}, {-11, 0, 2800}},
                                                 {{0, -7, 1300}, {0, 7, 3100}},
                                                 {{0, 7, 1000}, {-11, 0, 3100}},
                                                 {{11, 0, 2200}, {-11, 0, 4300}},
                                                 {{-11, 0, 1600}, {11, 0, 2800}},
                                                 {{11, 0, 1000}, {-11, 0, 1600}},
                                                 {{-11, 0, 1000}, {11, 0, 2800}},
                                                 {{11, 0, 1300}, {-11, 0, 3100}},
                                                 {{0, 7, 1300}, {0, 7, 3100}},
                                                 {{-11, 0, 1300}, {11, 0, 3700}},
                                                 {{0, -7, 1300}, {0, -7, 3700}},
                                                 {{11, 0, 1600}, {-11, 0, 4000}},
                                                 {{-11, 0, 1000}, {11, 0, 1900}}};
    static_assert(sizeof(k_passages) / sizeof(k_passages[0]) == k_stageCount + 1);

    /// @brief 進行距離が一致する設備だけを手動回避の位置に寄せる
    static V passage(int a_stage, float a_s)
    {
        for (const V gap : k_passages[a_stage])
            if (gap.s != 0 && gap.s == a_s)
                return gap;
        return {};
    }

    /// @brief 地形の断面が閉じている範囲を示す
    static bool interior(int a_stage, float a_s)
    {
        return (a_stage == 12 && a_s >= 1750 && a_s <= 4600) || (a_stage == 19 && a_s >= 660 && a_s <= 4830);
    }

    /// @brief 砲塔や放電など接触する箇所を列挙。発生地点は予告中も固定し、指定位置だけは中央にも張り出す
    template <class F> static void hazards(int a_stage, float a_from, float a_to, F a_take)
    {
        const int first = std::max(0, static_cast<int>(std::ceil((a_from - 400) / 300)));
        const float end = std::min(a_to, k_length[a_stage] - 310);
        for (int i = first; i * 300 + 400 <= end; ++i)
        {
            const float s = i * 300.f + 400;
            const float side = (i + i / 3) % 2 ? -1.f : 1.f;
            const float x = side * (13.f + (i * 7 % 9));
            const V gap = passage(a_stage, s);
            const auto emit = [&](V p, V size)
            {
                if (gap.x)
                    p.x = std::copysign(size.x * .5f - 1, -gap.x);
                if (gap.y)
                {
                    p.x = 0;
                    p.y = std::copysign(size.y * .5f - .5f, -gap.y);
                }
                a_take(p, size);
            };
            switch (a_stage)
            {
            case 8:
            case 9:
                emit(V{x, -11, s}, V{10, 28, 18});
                break;
            case 10:
                emit(V{x, i % 2 ? -6.f : 5.f, s}, V{12, 10, 12});
                break;
            case 11:
                emit(V{x, -12, s}, V{14, 27, 19});
                break;
            case 12:
                if (interior(a_stage, s))
                    emit(V{side * 19, 0, s}, V{23, 46, 12});
                break;
            case 13:
                emit(V{side * 24, -4, s}, V{21, 64, 18});
                break;
            case 14:
                emit(V{x, 0, s}, V{6, 85, 6});
                break;
            case 15:
                emit(V{x, -5, s}, V{6, 56, 6});
                break;
            case 16:
            case 18:
                emit(V{x, -10, s}, V{9, 38, 9});
                break;
            case 17:
                emit(V{side * 23, -6, s}, V{23, 21, 23});
                break;
            case 19:
                if (interior(a_stage, s))
                    emit(V{std::clamp(x, -19.f, 19.f), 14, s}, V{12, 36, 12});
                break;
            case 20:
                emit(V{x, 0, s}, V{10, 46, 14});
                break;
            case 21:
                emit(V{side * 22, 0, s}, V{26, 65, 14});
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
