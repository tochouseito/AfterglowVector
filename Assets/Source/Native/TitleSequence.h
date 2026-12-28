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
    bool imageLogo{};
    float menu{};

    /// @brief 始点と終点で速度をゼロにする
    static float ease(float t, float start, float end)
    {
        float u = std::clamp((t - start) / (end - start), 0.f, 1.f);
        return u * u * (3.f - 2.f * u);
    }

    /// @brief 立体ロゴと線画で同じ移動曲線を使う
    static TitleSequence from(const Game &g)
    {
        const float progress = g.page == Page::MainMenu ? ease(g.menuTime, 0, k_menuDuration) : 0.f;
        return {g.intro, g.timer, g.imageLogo, progress};
    }

    /// @brief 中央にせり出したロゴを着地させ、開始入力で左上に収める
    template <class Place, class Band>
    void draw_logo(const View &a_view, V a_facing, Place &a_place, Band &a_band) const
    {
        const float reveal = ease(time, k_writeStart, 2.54f);
        if (reveal < .003f)
            return;

        // 落下時は等加速度、接地後の跳ね返りは放物線でつなぐ
        const float fall = std::clamp((time - 2.54f) / .32f, 0.f, 1.f);
        const float bounce = std::clamp((time - 2.86f) / .23f, 0.f, 1.f);
        const float lift = (1 - fall * fall) + .16f * 4 * bounce * (1 - bounce);
        const float depth = 1.15f / (1 + .12f * lift);
        const float large = 1 - menu;
        const float size = reveal * (1 + .64f * large);
        const float zoom = size * 1.15f / depth;
        const float x = .068f + (.25f + .25f * large + .014f * lift - .068f) * reveal;
        const float y = .14f + (.202f + .19f * large - .03f * lift - .14f) * reveal;
        // 各層を960×540の基準座標で揃え、カメラ姿勢や奥行きによるずれを防ぐ
        auto layer = [&](Tint tint, float dx, float dy, float w, float h, float z, float thickness)
        {
            const float scale = 2 * a_view.tangent * z / 540.f;
            a_place(Shape::Logo, tint, a_view.point(x + dx / 960.f, y + dy / 540.f, z),
                    {w * scale, h * scale, thickness}, a_facing);
        };
        // 影のマスクは周囲に24pxの余白を持つ。手前に浮くほど影を離し、輪郭を小さくする
        const float shadow = size * (1 - .065f * lift);
        layer(Tint::Dark, (5 + 11 * lift) * size, (8 + 19 * lift) * size, 480 * shadow, 192 * shadow, 1.24f, .0001f);
        layer(Tint::Steel, 2 * zoom, 2.5f * zoom, 436 * zoom, 149 * zoom, depth + .001f, .0006f);
        layer(Tint::White, 0, 0, 432 * zoom, 144 * zoom, depth, .0001f);

        // 着地後は矢印の先端を光らせ、待機中も同じ位置でまたたかせる
        const float phase = time < k_introDuration ? time - 3.16f : std::fmod(idle + 4.2f, 6.f) - .3f;
        const float glint = 1 - ease(std::abs(phase), 0, .22f);
        if (glint > .01f)
        {
            const float tipX = x + .479f * .45f * zoom, tipY = y - .218f * .45f * zoom;
            a_band(Tint::White, tipX, tipY, .045f * glint, .003f, 1.08f);
            a_band(Tint::White, tipX, tipY, .0017f, .055f * glint, 1.08f);
        }
    }

    /// @brief タイトルだけ少し上を向け、機体の通過後もゆっくり空を見渡す
    void orient(View &a_view, float a_fov) const
    {
        const float pitch = 18.f + 4.f * ease(time, 0.f, 1.75f) - 4.f * ease(time, 1.75f, k_introDuration);
        const float yaw = -7.f * (1 - ease(time, 0.f, k_introDuration)) + 4.f * std::sin(idle * .12f);
        a_view.orient(yaw * k_rad, pitch * k_rad, 0, a_fov);
    }

    /// @brief 射影を保ちながら前景、機体、遠景を分離する
    template <class Place> void draw(const View &view, Place &&place) const
    {
        const float t = time;
        const float clock = time + idle;
        const float scale = 2 * view.tangent;
        const V facing{view.pitch / k_rad, -view.yaw / k_rad, 0};
        // 見上げ角を機体にも合成し、元のバンク角と噴射口の位置を画面上で保つ
        auto aircraft = [&](V a_angles)
        {
            View local;
            local.orient(-a_angles.y * k_rad, a_angles.x * k_rad, a_angles.s * k_rad, 50);
            auto world = [&](V v)
            { return offset(offset(offset({}, view.right, v.x), view.up, v.y), view.forward, v.s); };
            const V forward = world(local.forward), right = world(local.right);
            const float yaw = std::atan2(forward.x, forward.s);
            const float pitch = std::atan2(forward.y, std::hypot(forward.x, forward.s));
            View level;
            level.orient(yaw, pitch, 0, 50);
            const float bank = std::atan2(dot(right, level.up), dot(right, level.right));
            return V{pitch / k_rad, -yaw / k_rad, bank / k_rad};
        };
        auto band = [&](Tint tint, float x, float y, float w, float h, float z, float angle = 0.f)
        {
            if (w > .00001f && h > .00001f)
                place(Shape::Box, tint, view.point(x, y, z), {w * k_aspect * z * scale, h * z * scale, .002f},
                      {facing.x, facing.y, angle});
        };
        auto disc = [&](Tint tint, float x, float y, float r, float z)
        {
            if (r > .00001f)
                place(Shape::Ball, tint, view.point(x, y, z), {r * z * scale, r * z * scale, .002f}, facing);
        };
        auto beam = [&](Tint tint, float x, float y, float u, float v, float width, float z)
        {
            const float dx = (u - x) * k_aspect, dy = y - v;
            float length = std::hypot(dx, dy);
            if (length > .00001f && width > .00001f)
                place(Shape::Line, tint, view.point((x + u) / 2, (y + v) / 2, z),
                      {length * z * scale, width * z * scale, .0001f},
                      {facing.x, facing.y, std::atan2(dy, dx) / k_rad});
        };
        const bool approach = t < 1.74f;
        const float reveal = ease(t, .03f, .72f);
        const float settle = menu;
        const float panel = ease(t, 2.12f, 3.35f);
        if (approach)
        {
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
            if (imageLogo)
            {
                draw_logo(view, facing, place, band);
            }
            else
            {
                // 雲の上でもロゴが読めるよう、残光が届く位置にだけ濃紺の帯を入れる
                const float large = 1 - menu;
                const float w = .45f + .31f * large, h = .176f + .155f * large;
                const float y = .186f + .202f * large;
                const float right = (.407f + .473f * large) * ease(t, 1.89f, k_writeStart);
                band(Tint::Dark, right - w / 2, y, w, h, 96);
                band(Tint::Cyan, right - .002f, y, .004f, h, 95);
                band(Tint::Steel, right - w / 2, y - h / 2, w, .003f, 94);
            }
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
            const V rot = aircraft({5 - 9 * u, 175 - 32 * u * u, -9 + 43 * ease(t, .66f, 1.67f)});
            place(Shape::Player, Tint::White, p, {7.97f, 2.8f, 12}, rot);
            for (float side : {-1.f, 1.f})
            {
                const float tailX = x + side * .85f / (z * scale * k_aspect);
                beam(Tint::Cyan, tailX, y, .62f + side * .008f, .51f, .002f + .005f * u, z + 7);
                beam(Tint::White, tailX, y, .62f + side * .008f, .51f, .0015f, z + 6.9f);
            }
        }
        if (settle > 0)
        {
            // 旋回の終端で待機時の姿勢に接続する
            float sway = idle * .49f;
            const float z = 18.7f + 29 * (1 - settle);
            const V p = view.point(1.15f - .47f * settle, .475f - .16f * std::sin(settle * 180 * k_rad), z);
            const V rot = aircraft(
                {-17 * settle, 121 - 69 * settle + 16 * std::sin(sway), -38 + 51 * settle + 8 * std::cos(idle * .5f)});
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
