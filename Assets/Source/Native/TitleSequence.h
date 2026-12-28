#pragma once

#include "Flight.h"

namespace av
{
/// @brief 画面上の位置と実際の奥行きを指定して、飛行とタイトルの構図をつなぐ
struct TitleSequence
{
    // 残光の先端が「残」の一画目に届く瞬間から、UI側で筆画を伸ばす
    static constexpr float k_writeStart = 2.19f;
    float time;
    float idle;

    /// @brief 始点と終点で速度をゼロにする
    static float ease(float t, float start, float end)
    {
        float u = std::clamp((t - start) / (end - start), 0.f, 1.f);
        return u * u * (3.f - 2.f * u);
    }

    /// @brief 射影を保ちながら前景、機体、遠景を分離する
    template <class Place> void draw(const View &view, Place &&place) const
    {
        const float t = time;
        const float clock = time + idle;
        const float scale = 2 * view.tangent;
        auto band = [&](Tint tint, float x, float y, float w, float h, float z, float angle = 0.f)
        {
            if (w > .00001f && h > .00001f)
                place(Shape::Box, tint, view.point(x, y, z), {w * k_aspect * z * scale, h * z * scale, .002f},
                      {0, 0, angle});
        };
        auto disc = [&](Tint tint, float x, float y, float r, float z)
        {
            if (r > .00001f)
                place(Shape::Ball, tint, view.point(x, y, z), {r * z * scale, r * z * scale, .002f}, {});
        };
        auto beam = [&](Tint tint, float x, float y, float u, float v, float width, float z)
        {
            const float dx = (u - x) * k_aspect, dy = y - v;
            float length = std::hypot(dx, dy);
            if (length > .00001f && width > .00001f)
                place(Shape::Line, tint, view.point((x + u) / 2, (y + v) / 2, z),
                      {length * z * scale, width * z * scale, .0001f}, {0, 0, std::atan2(dy, dx) / k_rad});
        };
        const bool approach = t < 1.74f;
        const float reveal = ease(t, .03f, .72f);
        const float settle = ease(t, 2.68f, 3.98f);
        const float panel = ease(t, 2.12f, 3.35f);
        const float sunX = .60f + .122f * panel;
        const float sunY = .745f - .32f * reveal + .018f * panel;
        const float sunSize = .365f + .045f * panel;
        band(Tint::Dark, .5f, .5f, 1.4f, 1.4f, 260);
        if (!approach)
        {
            // 斜めの露出境界を一つに揃えて、太陽の背後へスライドさせる
            const float left = 1.22f - .67f * panel;
            band(Tint::Glass, left + .43f, .50f, .782f, 2.f, 222, -27);
            band(Tint::Steel, left - .021f, .50f, .004f, 2.f, 216, -27);
            band(Tint::Cyan, left - .031f, .50f, .0016f, 2.f, 215, -27);
        }
        disc(Tint::Gold, sunX, sunY, sunSize, 190);
        // フラッシュ後は右側の背景が太陽の下に入ってから縞を開く
        for (int j = 0; j < 6; ++j)
        {
            const float start = 2.97f + .045f * j;
            const float open = approach ? 1.f : ease(t, start, start + .25f);
            band(approach ? Tint::Dark : Tint::Glass, sunX, sunY + .036f + .031f * j, .235f,
                 (.005f + .003f * j) * open, 182);
        }
        if (approach)
        {
            // 遠景の水平線、海面の反射と手前へ流れる光
            band(Tint::Dark, .5f, .81f, 1.3f, .5f, 170);
            band(Tint::Orange, .60f, .561f, reveal * .84f, .003f, 166);
            band(Tint::Gold, .60f, .558f, reveal * .36f, .004f, 165);
            for (int j = 0; j < 24; ++j)
            {
                const float a = std::fmod(j * .413f + .42f * t, 1.f);
                const float x = .60f + .11f * std::sin(j * 123.4f) * (.3f + a);
                band(j % 4 == 0 ? Tint::Gold : Tint::Orange, x, .57f + a * a * .46f, (.009f + .07f * (1 - a)) * reveal,
                     .0015f + .003f * a, 162);
            }
            for (int j = 0; j < 26; ++j)
            {
                const float a = (j * 137.5f) * k_rad;
                const float r = .17f + .56f * std::fmod(.713f * j + t * t * t * .21f, 1.f);
                const float length = (.012f + .09f * ease(t, 1.04f, 1.70f)) * r;
                const float x = .60f + r * std::cos(a), y = .47f + r * std::sin(a);
                beam(j % 4 == 0 ? Tint::White : Tint::Cyan, x, y, x + length * std::cos(a), y + length * std::sin(a),
                     reveal * (.001f + .002f * r), 134);
            }
        }
        else
        {
            const float span = .42f * ease(t, 3.35f, 4.1f);
            band(Tint::Cyan, .722f, .766f, span, .003f, 96);
            for (int j = 0; j < 7; ++j)
                band(Tint::White, .521f + j * .067f, .774f, .0012f, (j % 3 == 0 ? .013f : .006f) * settle, 95);
            for (int j = 0; j < 22; ++j)
            {
                const float a = std::fmod(j * .618f + clock * (.046f + .014f * (j % 3)), 1.f);
                const float x = .5f + .48f * std::fmod(j * .381f + clock * .011f, 1.f);
                const float r = (.0025f + .002f * (j % 3)) * std::sin(a * 180 * k_rad) * panel;
                disc(j % 3 == 0 ? Tint::Cyan : Tint::White, x, .845f - .8f * a, r, 88);
            }
        }

        if (approach && t > .3f)
        {
            // 同じ翼幅の機体を奥から飛ばし、直前でカメラ左へ抜く
            float u = std::clamp((t - .3f) / 1.39f, 0.f, 1.f);
            float z = 7.3f + 101.f * (1 - u) * (1 - .56f * u);
            float x = .61f - .39f * std::pow(u, 7.f);
            float y = .54f - .16f * std::sin(u * 2.8f) + .10f * u * u;
            V p = view.point(x, y, z);
            V rot{5 - 9 * u, 175 - 32 * u * u, -9 + 43 * ease(t, .66f, 1.67f)};
            place(Shape::Player, Tint::White, p, {7.97f, 2.8f, 12}, rot);
            for (float side : {-1.f, 1.f})
            {
                const float tailX = x + side * .85f / (z * scale * k_aspect);
                beam(Tint::Cyan, tailX, y, .62f + side * .008f, .51f, .002f + .005f * u, z + 7);
                beam(Tint::White, tailX, y, .62f + side * .008f, .51f, .0015f, z + 6.9f);
            }
        }
        if (t > 2.68f)
        {
            // 旋回の終端で待機時の姿勢に接続する
            float sway = idle * .49f;
            const float z = 18.7f + 29 * (1 - settle);
            const V p = view.point(1.15f - .47f * settle, .475f - .16f * std::sin(settle * 180 * k_rad), z);
            const V rot{-17 * settle, 121 - 69 * settle + 16 * std::sin(sway),
                        -38 + 51 * settle + 8 * std::cos(idle * .5f)};
            place(Shape::Player, Tint::White, p, {7.97f, 2.8f, 12}, rot);
            View craft;
            craft.orient(-rot.y * k_rad, rot.x * k_rad, rot.s * k_rad, 50);
            float spacing = .87f, height = -.47f;
#ifdef AV_LOCAL_AIRCRAFT
            spacing = .51f;
            height = -.76f;
#endif
            for (float side : {-spacing, spacing})
            {
                const float power = .52f + .07f * std::sin(9 * clock) + 1.9f * (1 - settle);
                const V tail = offset(offset(p, craft.right, side), craft.up, height);
                place(Shape::Ball, Tint::Orange, offset(tail, craft.forward, -5.65f - .38f * power),
                      {.36f, .36f, power}, rot);
                place(Shape::Ball, Tint::White, offset(tail, craft.forward, -5.82f - .41f * power),
                      {.21f, .21f, .69f * power}, rot);
            }
        }

        // すれ違いの光を一度だけ走らせ、二本の残光をタイトルの書き出しへ導く
        if (t > 1.62f && t < 1.97f)
        {
            float flare = ease(t, 1.62f, 1.73f) * (1 - ease(t, 1.755f, 1.97f));
            band(Tint::Cyan, .5f, .51f, 1.6f, 1.56f * flare, 1.8f, 10);
            band(Tint::White, .5f, .51f, 1.6f, 1.46f * flare * flare, 1.6f, 10);
        }
        if (t > 1.74f && t < 2.83f)
        {
            float lead = ease(t, 1.74f, k_writeStart), tail = ease(t, 1.94f, 2.83f);
            for (float side : {-1.f, 1.f})
                for (int j = 0; j < 18; ++j)
                {
                    auto trail = [&](float step)
                    {
                        float u = tail + (lead - tail) * step / 18.f;
                        return V{1.13f - 1.062f * u,
                                 .32f - .18f * u + .15f * std::sin(180 * k_rad * u) + side * .046f * (1 - u), 0};
                    };
                    auto a = trail(float(j)), b = trail(float(j + 1));
                    const float w = (.001f + .00045f * j) * (1 - tail);
                    beam(Tint::Cyan, a.x, a.y, b.x, b.y, w, 1.4f);
                    if (j >= 11)
                        beam(Tint::White, a.x, a.y, b.x, b.y, w * .3f, 1.3f);
                }
        }
    }
};
} // namespace av
