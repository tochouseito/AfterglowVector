#pragma once

#include "TitleSequence.h"

#include <array>

namespace av
{
/// @brief 960×540 上での発光板。波面は奥側、反射光はロゴの手前に描く
struct TitleLight
{
    float x, y, w, h, angle, alpha;
    V color;
    bool wave{};
};

/// @brief タイトルのすべての光を同じ時刻から決定し、スキップや定点撮影でも残像を持ち越さない
struct TitleLighting
{
    float sweep{-1}, trail{-1}, pulse{}, flash{};

    /// @brief 波面と屈折に同じ減速曲線を使う
    static float diameter(float u, float radius)
    {
        return 80 + 2 * radius * u * (2 - u);
    }

    /// @brief 原画上の矢印の軸をたどる。シェーダー側の橙色マスクと同じ横 UV を使用する
    static float arrow_height(float u)
    {
        constexpr std::array<float, 21> k_y{645, 588, 555, 536, 534, 534, 530, 528, 525, 521, 515,
                                            506, 493, 476, 453, 421, 376, 312, 224, 142, 66};
        const float sample = std::clamp(u, 0.f, 1.f) * 20;
        const int i = std::min(19, static_cast<int>(sample));
        return (k_y[i] + (sample - i) * (k_y[i + 1] - k_y[i])) / 724;
    }

    /// @brief 起動演出、待機、開始入力に応じて光芒と波面を配置し、ロゴ表面のパラメーターを返す
    template <class Draw> static TitleLighting sample(const Game &g, const TitleSequence &seq, Draw draw)
    {
        TitleLighting fx;
        if (seq.time < 2.86f)
            return fx;
        const bool title = g.page == Page::Title;
        const bool intro = seq.time < k_introDuration;
        const float t = seq.idle;
        const auto ease = TitleSequence::ease;
        const auto light = [&](float x, float y, float w, float h, float angle, float alpha, V color)
        {
            if (alpha > .003f)
                draw(TitleLight{x, y, w, h, angle, alpha, color});
        };
        const auto wave = [&](float age, float duration, float radius, float strength)
        {
            if (age < 0 || age >= duration)
                return;
            const float u = age / duration;
            const float d = diameter(u, radius);
            const float alpha = strength * ease(u, 0, .09f) * (1 - ease(u, .25f, 1));
            if (alpha > .003f)
                draw(TitleLight{480, 212, d, d, 0, alpha, {}, true});
        };

        // 開始時は二重の波面をその場に残し、前面の白い光だけを急速に減衰させる
        if (!title && g.menuTime < k_menuDuration)
        {
            const float age = g.menuTime;
            fx.flash = (1 - ease(age, .028f, .17f)) * 1.45f;
            light(480, 212, 1260, 505, 0, .48f * (1 - ease(age, 0, .22f)), {1.45f, 1.8f, 2});
            light(480, 212, 1620, 23, 0, .92f * (1 - ease(age, .015f, .23f)), {2, 2, 2});
            wave(age, .52f, 610, 1);
            wave(age - .065f, .51f, 492, .62f);
            return fx;
        }

        const float cycle = std::fmod(t, 7.2f);
        if (title)
        {
            if (intro)
                wave(seq.time - 2.86f, 1, 414, .38f);
            else
                wave(cycle - 1.03f, 1.28f, 454, .32f);
        }
        if (!seq.imageLogo)
            return fx;

        // 反射は矢印の発光と時間をずらし、メニューでは周期を長くする
        const float pass = intro ? seq.time - 3.15f : (title ? cycle - 3.52f : std::fmod(t, 9.f) - 5.25f);
        fx.sweep = -.16f + 1.45f * std::clamp(pass / 1.03f, 0.f, 1.f);
        const float breath = .5f + .5f * std::sin((seq.time + t) * 2.55f);
        fx.pulse = title ? .04f + .32f * breath : .055f * breath;

        const float w = title ? 708.48f : 432.f;
        const float h = w / 3;
        const float left = title ? 480 - w / 2 : 240 - w / 2;
        const float top = (title ? .392f : .202f) * 540 - h / 2;
        if (title && !intro)
        {
            // 点火口から左下へ細い噴流を伸ばす。粒子は放出ごとに速度と角度を変える
            const float jet = ease(cycle, 0, .16f) * (1 - ease(cycle, .46f, .81f));
            const float x = left + .012f * w, y = top + .88f * h;
            light(x - 28, y + 15, 164, 25, 28, .78f * jet, {1.9f, .48f, .035f});
            light(x - 17, y + 9, 113, 8, 28, jet, {2, 1.65f, .74f});
            for (int i = 0; i < 6; ++i)
            {
                const float p = std::fmod(cycle * (1.85f + i * .19f) + i * .381f, 1.f);
                const float d = 10 + 120 * p;
                const float slope = .32f + .076f * i;
                light(x - d, y + d * slope, 18 + i * 4.f, 3.6f, std::atan(slope) / k_rad, jet * (1 - p),
                      {2, 1.03f, .22f});
            }

            // 光点と橙色部分のハイライトが同時に矢印の先端へ到達する
            fx.trail = (cycle - .18f) / .88f;
            if (fx.trail >= 0 && fx.trail <= .985f)
            {
                const float u = fx.trail;
                const float hotX = left + w * u, hotY = top + h * arrow_height(u);
                const float angle = std::atan((arrow_height(u - .02f) - arrow_height(u + .02f)) / .12f) / k_rad;
                light(hotX, hotY, 112, 66, angle, .53f, {2, .84f, .08f});
                light(hotX, hotY, 78, 12, angle, .98f, {2, 1.9f, 1.28f});
            }
        }
        const float delta = intro ? seq.time - 3.15f : (title ? cycle - 1.045f : std::fmod(t, 9.f) - 6.14f);
        const float sparkle = 1 - ease(std::abs(delta), .012f, .28f);
        const float tipX = left + .979f * w, tipY = top + .12f * h;
        const float size = (title ? 1.f : .65f) * (.45f + .55f * sparkle);
        light(tipX, tipY, 135 * size, 105 * size, 0, .67f * sparkle, {1, .85f, .33f});
        light(tipX, tipY, 205 * size, 7 * size, 5, sparkle, {2, 2, 2});
        light(tipX, tipY, 7 * size, 94 * size, 5, sparkle, {2, 2, 2});
        return fx;
    }
};
} // namespace av
