#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "BaseRoute.h"
#include "CanyonRoute.h"
#include "Expedition.h"
#include "GameTypes.h"

namespace av
{
/// @brief 経路距離と通路断面の共有定義。隔壁・接触履歴は飛行ごとに reset する
class Course
{
    struct Block
    {
        V pos;
        V size;
    };

    static constexpr std::array<float, 3> k_gates{6000, 6500, 7000};
    static constexpr float k_wall = 6.455f;
    std::array<float, 3> m_open{};
    float m_cooldown{};
    V m_last{};
    bool m_hasLast{};

    /// @brief 区間の両端で微分がゼロになる補間
    static float ease(float a_t)
    {
        const float t = std::clamp(a_t, 0.f, 1.f);
        return t * t * (3.f - 2.f * t);
    }

    /// @brief 距離の小さい順に並べた節点を接続する
    template <std::size_t N> static V route(const V (&a_knots)[N], float a_s)
    {
        for (std::size_t i = 1; i < N; ++i)
        {
            const V a = a_knots[i - 1], b = a_knots[i];
            if (a_s <= b.s)
            {
                const float t = ease((a_s - a.s) / (b.s - a.s));
                return {a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), a_s};
            }
        }
        return {a_knots[N - 1].x, a_knots[N - 1].y, a_s};
    }

    /// @brief フレームや描画順に依存せず配置番号から形状を再現する
    static float variation(int a_index)
    {
        auto value = static_cast<std::uint32_t>(a_index) * 1664525u + 1013904223u;
        value ^= value >> 16;
        value *= 2246822519u;
        return static_cast<float>((value >> 12) & 1023u) / 1023.f;
    }

    // 同じ方向に続く高層ビルで通路を左右に寄せ、間に開けた射撃区間を置く
    inline static constexpr V k_cityGaps[] = {{-12, 0, 2560}, {12, 0, 7840}};

    /// @brief 基地の壁面と張り出した補強材までの距離を、固定飛行軸から測る
    static bool base_wall(V a_pos, V a_half)
    {
        if (a_pos.s < 1750 || a_pos.s > 11750 || (a_pos.s > 7750 && a_pos.s < 9750))
            return false;
        const bool dock = a_pos.s > 2750 && a_pos.s < 3750;
        const bool lock = a_pos.s >= 5750 && a_pos.s <= 7750;
        const float width = dock ? 76.f : lock ? 30.f : 36.f;
        return std::abs(a_pos.x - route(k_baseTunnel, a_pos.s).x) + a_half.x >= width ||
               std::abs(a_pos.y) + a_half.y >= 16;
    }

    /// @brief 隔壁の中心の横位置
    static float gate_x(std::size_t a_id)
    {
        return a_id == 1 ? 4.f : -4.f;
    }

    /// @brief 触れられる地形の形と描画元を統一。単位は経路座標上の m
    enum class Feature
    {
        Beacon,
        Pillar,
        Ledge,
        Tower,
        Stack,
        Gate,
        Service,
        Pylon,
        Hazard
    };

    /// @brief 調べる軌道と重なる区間だけを展開し、判定または描画に渡す
    template <class F> void each_block(int a_stage, float a_from, float a_to, F a_take) const
    {
        if (a_stage >= 8)
        {
            Expedition::hazards(a_stage, a_from, a_to,
                                [&](V a_pos, V a_size) { a_take(Feature::Hazard, Block{a_pos, a_size}); });
            return;
        }
        if (a_stage == 6)
        {
            for (const V gap : k_baseBypass)
            {
                if (gap.s < a_from || gap.s > a_to)
                    continue;
                if (gap.x != 0)
                    a_take(Feature::Service, Block{{gap.x > 0 ? -18.5f : 18.5f, 3, gap.s}, {41, 42, 12}});
                else
                    a_take(Feature::Service, Block{{0, gap.y > 0 ? -9.f : 9.f, gap.s}, {78, 18, 10}});
            }
            for (std::size_t i = 0; i < k_gates.size(); ++i)
            {
                const float z = k_gates[i];
                if (z < a_from || z > a_to)
                {
                    continue;
                }
                // 引き戸を左右へ12 m移動。横24 m、高さ16 mの開口
                const float x = gate_x(i);
                for (float side : {-1.f, 1.f})
                {
                    a_take(Feature::Gate, Block{{x + side * (18.f + 12.f * m_open[i]), 0, z}, {36, 16, 4}});
                    a_take(Feature::Gate, Block{{0, side * 13.f, z}, {60, 10, 4}});
                }
            }
            return;
        }
        if (a_stage == 4)
        {
            return;
        }
        if (a_stage == 2)
        {
            // 狭窄部は旧コースの最小幅12.91 mを維持し、出口では編隊を見る空間を開ける
            for (int i = 0; i < 6; ++i)
            {
                const float z = 3072.f + 88.f * i;
                if (z < a_from || z > a_to)
                    continue;
                if (i < 3)
                    a_take(Feature::Pillar, Block{{-k_wall - 5.9f, .3f, z}, {11.8f, 20.8f, 10}});
                else
                    a_take(Feature::Ledge, Block{{k_wall + 7, 1, z}, {14, 6.1f, 10}});
            }
            for (const V gap : k_canyonBypass)
            {
                if (!gap.x || gap.s < a_from || gap.s > a_to)
                    continue;
                const float side = gap.x > 0 ? -1.f : 1.f;
                a_take(Feature::Pillar, Block{{side * 10, 1, gap.s}, {24, 44, 15}});
            }
            // 岩門の実体は固定地形。入口から出口までの開口を翼とカメラの両方に適用する
            for (const float z : k_canyonArches)
            {
                if (z < a_from - 18 || z > a_to + 18)
                    continue;
                for (float side : {-1.f, 1.f})
                    a_take(Feature::Service, Block{{side * 32, 4, z}, {30, 58, 36}});
                a_take(Feature::Service, Block{{0, z == k_canyonArches[0] ? 30.f : 40.f, z}, {36, 60, 36}});
            }
            return;
        }

        const float stride = a_stage == 3 ? 160.f : 352.f;
        const int first = static_cast<int>(std::ceil(a_from / stride));
        const int last = static_cast<int>(std::floor(a_to / stride));
        for (int i = std::max(1, first); i <= last; ++i)
        {
            const float z = stride * i;
            const float side = i % 2 == 0 ? 1.f : -1.f;
            if (z > k_length[a_stage] - 1600)
            {
                continue;
            }
            switch (a_stage)
            {
            case 1:
                if (z > 800)
                {
                    a_take(Feature::Beacon, Block{{side * 21, -8, z}, {3, 22, 3}});
                }
                break;
            case 3:
            {
                float x = side * (24 + 5 * variation(i));
                for (const V gap : k_cityGaps)
                    if (gap.s == z)
                        x = gap.x > 0 ? -8.f : 8.f;
                a_take(Feature::Tower, Block{{x, -5, z}, {20, 80, 22}});
            }
            break;
            case 5:
                if (z < 6600 || z > 8100)
                {
                    a_take(Feature::Stack, Block{{side * 23, -1, z}, {7, 41, 7}});
                }
                break;
            case 7:
                if (z < 9600)
                {
                    a_take(Feature::Pylon, Block{{side * 24, -4, z}, {10, 64, 10}});
                }
                break;
            }
        }
    }

    /// @brief 線分と箱の共通区間の有無。頂点順と軸平行方向に依存しない
    static bool intersects(V a_start, V a_end, Block a_block, V a_margin)
    {
        float enter = 0, leave = 1;
        auto axis = [&](float a_min, float a_max, float a_center, float a_radius)
        {
            const float delta = a_max - a_min;
            const float distance = a_center - a_min;
            if (std::abs(delta) < 1e-6f)
            {
                return std::abs(distance) <= a_radius;
            }
            const float t = distance / delta, span = a_radius / std::abs(delta);
            enter = std::max(enter, t - span);
            leave = std::min(leave, t + span);
            return enter <= leave;
        };
        return axis(a_start.s, a_end.s, a_block.pos.s, a_block.size.s * .5f + a_margin.s) &&
               axis(a_start.x, a_end.x, a_block.pos.x, a_block.size.x * .5f + a_margin.x) &&
               axis(a_start.y, a_end.y, a_block.pos.y, a_block.size.y * .5f + a_margin.y);
    }

    /// @brief 胴体・翼・カメラの掃引と光線で同じ障害物を調べる
    bool swept(int a_stage, V a_from, V a_to, V a_half) const
    {
        if (a_stage < 1 || a_stage > k_stageCount)
        {
            return false;
        }
        bool touched = false;
        const float width = 12 + a_half.s;
        each_block(a_stage, std::min(a_from.s, a_to.s) - width, std::max(a_from.s, a_to.s) + width,
                   [&](Feature, Block a_b) { touched = touched || intersects(a_from, a_to, a_b, a_half); });
        if (a_stage == 6)
        {
            const int divisions = std::max(1, static_cast<int>(std::ceil(std::abs(a_to.s - a_from.s) / 16)));
            for (int i = 0; i <= divisions; ++i)
            {
                const float t = static_cast<float>(i) / divisions;
                if (base_wall({std::lerp(a_from.x, a_to.x, t), std::lerp(a_from.y, a_to.y, t),
                               std::lerp(a_from.s, a_to.s, t)},
                              a_half))
                    return true;
            }
            return touched;
        }
        if (a_stage == 1 && std::min(a_from.s, a_to.s) < 194)
        {
            return touched || intersects(a_from, a_to, {{0, -7.4f, 45}, {45, 2, 280}}, a_half) ||
                   intersects(a_from, a_to, {{-18, -3, 108}, {6, 10, 13}}, a_half) ||
                   intersects(a_from, a_to, {{-18, 2, 108}, {9, 3, 14}}, a_half);
        }
        if (a_stage == 2)
        {
            // 生成メッシュと同じ断面を参照する
            const int divisions = std::clamp(static_cast<int>(std::abs(a_to.s - a_from.s) / 32.f), 1, 40);
            for (int i = 0; i <= divisions; ++i)
            {
                const float t = static_cast<float>(i) / divisions;
                const V profile = route(k_canyonProfile, std::lerp(a_from.s, a_to.s, t));
                const float height = a_from.y + t * (a_to.y - a_from.y);
                const float side = std::lerp(a_from.x, a_to.x, t) - route(k_canyonTerrain, profile.s).x;
                if (height - a_half.y <= -profile.y || std::abs(side) + a_half.x >= profile.x)
                {
                    return true;
                }
            }
        }
        return touched;
    }

    /// @brief 前後に長い胴と回転する翼を個別に判定する
    bool plane_hit(int a_stage, V a_from, V a_to, V a_wings) const
    {
        return swept(a_stage, a_from, a_to, {1.1f, 1.1f, 6.f}) || swept(a_stage, a_from, a_to, a_wings);
    }

  public:
    /// @brief 地形の横位置を自機・カメラの進行方向に合成しない空域
    static constexpr bool straight(int a_stage)
    {
        return a_stage == 2 || a_stage == 3 || a_stage == 6;
    }

    /// @brief 敵編隊は自機の軸から独立させ、狭い区間だけ通路に合わせて横間隔を詰める
    static float formation_x(int a_stage, V a_pos)
    {
        const auto avoid = [&](V a_gap, float a_x)
        {
            const float t = ease((135.f - std::abs(a_pos.s - a_gap.s)) / 105.f);
            return std::lerp(a_x, a_gap.x + std::clamp(a_pos.x * .32f, -4.f, 4.f), t);
        };
        if (a_stage == 2)
        {
            const float width = route(k_canyonProfile, a_pos.s).x;
            const float offset = route(k_canyonTerrain, a_pos.s).x;
            const float factor = ease((48.f - width) / 26.f);
            const float spread = std::clamp((width - 8.f) / 24.f, .25f, 1.f);
            float x = offset * factor + std::clamp(a_pos.x, -24.f, 24.f) * spread;
            for (const V gap : k_canyonBypass)
                if (gap.x)
                    x = avoid(gap, x);
            return x;
        }
        if (a_stage == 3)
        {
            float x = a_pos.x;
            for (const V gap : k_cityGaps)
                x = avoid(gap, x);
            return x;
        }
        if (a_stage == 6 && a_pos.s >= 3400 && a_pos.s <= 4800)
            return route(k_baseTunnel, a_pos.s).x + std::clamp(a_pos.x, -24.f, 24.f);
        return a_pos.x;
    }

    /// @brief 新規飛行に前ステージの接触・扉の状態を残さない
    void reset()
    {
        *this = Course{};
    }

    /// @brief 経路断面の原点。s は面ごとの絶対距離で、編隊戦では射線を確保する
    static V center(int a_stage, float a_s)
    {
        switch (a_stage)
        {
        case 1:
            return route({{0, 19, 0},
                          {0, 27, 800},
                          {-70, 34, 3900},
                          {76, 21, 7900},
                          {0, 53, 10400},
                          {0, 18, 10880},
                          {0, 18, 11000}},
                         a_s);
        case 2:
            return {0, route(k_canyonTerrain, a_s).y, a_s};
        case 3:
            return route({{0, 50, 0}, {0, 50, 120}, {0, 31, 600}, {0, 31, 11600}, {0, 24, 12380}, {0, 24, 12500}}, a_s);
        case 4:
            return route(
                {{0, 50, 0}, {-180, 5, 3200}, {180, 114, 5600}, {30, 0, 8200}, {0, 155, 12380}, {0, 155, 12500}}, a_s);
        case 5:
            return route({{0, 24, 0},
                          {105, 43, 3300},
                          {-38, 24, 6400},
                          {-38, 24, 8150},
                          {140, 36, 10800},
                          {0, 74, 12900},
                          {0, 38, 13380},
                          {0, 38, 13500}},
                         a_s);
        case 6:
            return {0, route(k_baseTunnel, a_s).y, a_s};
        case 7:
            return route({{0, 38, 0}, {0, 38, 150}, {110, 70, 3700}, {-20, 30, 6200}, {90, 45, 9700}, {90, 45, 15000}},
                         a_s);
        case 8:
            return route(k_leg8, a_s);
        case 9:
            return route(k_leg9, a_s);
        case 10:
            return route(k_leg10, a_s);
        case 11:
            return route(k_leg11, a_s);
        case 12:
            return route(k_leg12, a_s);
        case 13:
            return route(k_leg13, a_s);
        case 14:
            return route(k_leg14, a_s);
        case 15:
            return route(k_leg15, a_s);
        case 16:
            return route(k_leg16, a_s);
        case 17:
            return route(k_leg17, a_s);
        case 18:
            return route(k_leg18, a_s);
        case 19:
            return route(k_leg19, a_s);
        case 20:
            return route(k_leg20, a_s);
        case 21:
            return route(k_leg21, a_s);
        default:
            return {0, 0, a_s};
        }
    }

    /// @brief 雲海内部で前方の視認可能距離を制限する
    static float visibility(int a_stage, float a_s)
    {
        return a_stage == 4 && ((a_s >= 3000 && a_s < 3400) || (a_s >= 8000 && a_s < 8400)) ? 180.f : 850.f;
    }

    /// @brief 接近中の隔壁開口方向。左は-1、右は1、隔壁なしは0
    static int gate_ahead(int a_stage, float a_s)
    {
        if (a_stage == 6)
        {
            for (std::size_t i = 0; i < k_gates.size(); ++i)
            {
                if (a_s < k_gates[i] && k_gates[i] - a_s <= 400)
                {
                    return gate_x(i) < 0 ? -1 : 1;
                }
            }
        }
        return 0;
    }

    /// @brief 支柱を抜けて尾翼が離れるまで同じ誘導を保つ
    static V bypass(int a_stage, float a_s)
    {
        if (a_stage == 3)
            for (const V gap : k_cityGaps)
                if (a_s >= gap.s - 265 && a_s <= gap.s + 55)
                    return gap;
        if (a_stage == 2)
        {
            for (const V gap : k_canyonBends)
                if (a_s >= gap.s - 300 && a_s <= gap.s + 180)
                    return gap;
            for (const V gap : k_canyonBypass)
                if (a_s >= gap.s - 265 && a_s <= gap.s + 55)
                    return gap;
        }
        if (a_stage == 6)
            for (const V gap : k_baseBypass)
                if (a_s >= gap.s - 230 && a_s <= gap.s + 28)
                    return gap;
        return {};
    }

    /// @brief 経路座標での弾・照準の遮蔽判定
    bool blocked(int a_stage, V a_from, V a_to) const
    {
        // 渓谷と基地では照準と標的を結ぶ直線を経路座標に戻し、曲がり角を透視させない
        if ((a_stage == 2 || a_stage == 6) && std::abs(a_to.s - a_from.s) > 16)
        {
            const V start = center(a_stage, a_from.s), end = center(a_stage, a_to.s);
            const int n = static_cast<int>(std::ceil(std::abs(a_to.s - a_from.s) / 16));
            V previous = a_from;
            for (int i = 1; i <= n; ++i)
            {
                const float t = static_cast<float>(i) / n;
                const V axis = center(a_stage, std::lerp(a_from.s, a_to.s, t));
                const V current{std::lerp(start.x + a_from.x, end.x + a_to.x, t) - axis.x,
                                std::lerp(start.y + a_from.y, end.y + a_to.y, t) - axis.y, axis.s};
                if (swept(a_stage, previous, current, {}))
                    return true;
                previous = current;
            }
            return false;
        }
        if (swept(a_stage, a_from, a_to, {}))
            return true;
        // 急カーブをまたぐ照準は、実際の直線が壁の外に抜けないかも確かめる
        const float span = a_to.s - a_from.s;
        if ((a_stage == 12 || a_stage == 19) && std::abs(span) > 36)
        {
            const V start = center(a_stage, a_from.s), end = center(a_stage, a_to.s);
            const int steps = static_cast<int>(std::ceil(std::abs(span) / 32));
            for (int i = 1; i < steps; ++i)
            {
                const float t = float(i) / steps;
                const float s = a_from.s + span * t;
                if (!Expedition::interior(a_stage, s))
                    continue;
                const V axis = center(a_stage, s);
                const float x = std::lerp(start.x + a_from.x, end.x + a_to.x, t) - axis.x;
                const float y = std::lerp(start.y + a_from.y, end.y + a_to.y, t) - axis.y;
                if (std::abs(x) > 39 || y < -18 || y > 24)
                    return true;
            }
        }
        return false;
    }

    /// @brief 背後へ引ける安全距離を s 軸上の正値で返す
    float camera_distance(int a_stage, V a_player, V a_camera) const
    {
        const V radius{.35f, .35f, .35f};
        const float length = std::abs(a_player.s - a_camera.s);
        if (!swept(a_stage, a_player, a_camera, radius))
        {
            return length;
        }
        float lo = 0, hi = 1;
        for (int i = 0; i < 9; ++i)
        {
            const float t = .5f * (lo + hi);
            const V p{a_player.x + (a_camera.x - a_player.x) * t, a_player.y + (a_camera.y - a_player.y) * t,
                      a_player.s + (a_camera.s - a_player.s) * t};
            if (swept(a_stage, a_player, p, radius))
            {
                hi = t;
            }
            else
            {
                lo = t;
            }
        }
        return lo * length;
    }

    /// @brief 移動後に1回呼び、進行を止めずに安全な断面内へ復帰させる
    void constrain(Game &a_g, float a_dt)
    {
        a_g.terrainDamage = 0;
        a_g.terrainWarning = 0;
        a_g.terrainHit = false;
        m_cooldown = std::max(0.f, m_cooldown - a_dt);
        for (std::size_t i = 0; i < k_gates.size(); ++i)
        {
            const float lead = k_gates[i] - a_g.s;
            if (lead <= 300 && lead >= -50)
            {
                m_open[i] = std::min(1.f, m_open[i] + a_dt);
                if (lead <= 150)
                {
                    m_open[i] = 1;
                }
            }
            else
            {
                m_open[i] = std::max(0.f, m_open[i] - a_dt);
            }
        }

        const float xLimit = a_g.stage == 2 ? 32.f : a_g.stage == 3 ? 28.f : a_g.stage == 6 ? 25.f : 22.f;
        const float yLimit = a_g.stage == 2 ? 14.f : a_g.stage == 3 ? 13.f : 10.f;
        a_g.x = std::clamp(a_g.x, -xLimit, xLimit);
        a_g.y = std::clamp(a_g.y, -yLimit, yLimit);
        const float radians = (a_g.roll + a_g.bank) * .01745329252f;
        const V wings{3.985f * std::abs(std::cos(radians)) + .13f * std::abs(std::sin(radians)),
                      3.985f * std::abs(std::sin(radians)) + .13f * std::abs(std::cos(radians)), 1.4f};
        const V pos{a_g.x, a_g.y, a_g.s};
        const V prev = m_hasLast && a_g.s >= m_last.s && a_g.s - m_last.s < 32.f ? m_last : pos;
        if (plane_hit(a_g.stage, prev, pos, wings))
        {
            a_g.terrainHit = true;
            if (m_cooldown <= 0)
            {
                a_g.terrainDamage = 40;
                m_cooldown = 1;
            }
            // 岩門の角は横と高さの両軸を開口内に戻す。基地の隔壁では指定軸だけを補正する
            const V gap = bypass(a_g.stage, a_g.s);
            const float safeX = a_g.stage == 6 && gap.s && !gap.x ? pos.x : gap.x;
            const float safeY = a_g.stage == 6 && gap.s && !gap.y ? pos.y : gap.y;
            const float length = std::max(std::abs(pos.x - safeX), std::abs(pos.y - safeY));
            for (float back = .5f; back < length + .6f; back += .5f)
            {
                const float scale = length > .001f ? std::max(0.f, 1.f - back / length) : 0;
                const V escape{std::lerp(safeX, pos.x, scale), std::lerp(safeY, pos.y, scale), pos.s};
                a_g.x = escape.x;
                a_g.y = escape.y;
                if (!plane_hit(a_g.stage, escape, escape, wings))
                {
                    break;
                }
            }
        }
        m_last = {a_g.x, a_g.y, a_g.s};
        m_hasLast = true;
        const V future{a_g.x, a_g.y, a_g.s + a_g.speed * 1.2f};
        if (plane_hit(a_g.stage, m_last, future, wings))
        {
            float lo = 0, hi = 1.2f;
            for (int i = 0; i < 7; ++i)
            {
                const float t = .5f * (lo + hi);
                if (plane_hit(a_g.stage, m_last, {a_g.x, a_g.y, a_g.s + a_g.speed * t}, wings))
                {
                    hi = t;
                }
                else
                {
                    lo = t;
                }
            }
            a_g.terrainWarning = hi;
        }
    }

  private:
    /// @brief 夜間の月と星、雲海で速度差を伝える手前の雲列
    template <class Draw> static void draw_sky(const Game &a_g, Draw &a_draw)
    {
        // 昼の雲と太陽は共通の Skybox を使い、工業地帯だけ夜空で覆う
        if (a_g.stage == 5)
        {
            const float retreat = 3100 * ease(1 - std::min(a_g.s, k_length[5] - a_g.s) / 500);
            a_draw(Shape::Ball, Tint::Cyan, {-315, retreat + 190, a_g.s + 710}, {77, 77, 77}, {});
            a_draw(Shape::Box, Tint::Dark, {0, retreat, a_g.s + 950}, {6200, 3600, 8}, {});
            for (int i = 0; i < 12; ++i)
            {
                const float x = (variation(i + 31) - .5f) * 1450;
                const float y = retreat + 90 + 340 * variation(i + 71);
                const float size = 2 + 2 * variation(i);
                a_draw(Shape::Ball, Tint::White, {x, y, a_g.s + 830}, {size, size, size}, {});
            }
            return;
        }

        if (a_g.stage != 4)
            return;
        const int first = static_cast<int>(a_g.s / 96);
        for (int j = 0; j < 7; ++j)
        {
            const int i = first + j;
            const float s = 96.f * i;
            if (s > k_length[4] - 350)
                break;
            const float side = i % 2 ? -1.f : 1.f;
            const float x = side * (120 + 94 * variation(i));
            constexpr float y = -53.f;
            a_draw(Shape::Ball, Tint::White, {x, y, s}, {200, 32, 91}, {});
            a_draw(Shape::Ball, Tint::Ice, {x + side * 35, y - 13, s + 28}, {290, 42, 100}, {});
        }
    }

    /// @brief 海面と反射の筋。空母は発艦演出で船尾側へ抜ける
    template <class Draw> static void draw_sea(const Game &a_g, Draw &a_draw)
    {
        const int stage = a_g.stage;
        // 峡谷の谷底が海面より低くなるため、先読み中の谷には水面を延長しない
        const float sea = stage == 1 && !a_g.single_stage() ? std::min(a_g.s, k_length[1] - 2700) : a_g.s;
        a_draw(Shape::Box, Tint::Sea, {0, -center(stage, sea).y - 2, sea}, {5400, 4, 5400}, {});
        for (int i = static_cast<int>(a_g.s / 48); i < static_cast<int>(a_g.s / 48) + 10; ++i)
        {
            const float z = 48.f * i;
            if (stage == 1 && z >= k_length[1])
                break;
            const float x = (stage == 1 ? -1.f : 1.f) * (32 + variation(i) * 84);
            const float y = -center(stage, z).y;
            a_draw(Shape::Box, Tint::Glass, {x, y + .24f, z}, {33 + variation(i + 7) * 66, .35f, 2}, {});
            a_draw(Shape::Box, Tint::White, {-x, y + .3f, z + 15}, {7 + variation(i + 12) * 12, .15f, 1}, {});
        }
        for (int i = 0; i < 7; ++i)
        {
            const int index = static_cast<int>(a_g.s / 128) + i;
            const float z = 128.f * index;
            if (stage == 1 && z >= k_length[1])
                break;
            const float x = (index % 2 ? -1.f : 1.f) * (170 + 160 * variation(index));
            const float y = -center(stage, z).y;
            a_draw(Shape::Box, Tint::Dark, {x, y, z}, {94, 14, 45}, {0, 27, 0});
            a_draw(Shape::Box, Tint::Steel, {x - 9, y + 13, z}, {28, 16, 16}, {0, 27, 0});
            a_draw(Shape::Box, Tint::Cyan, {x - 9, y + 22, z}, {21, 2, 12}, {0, 27, 0});
        }
    }

    /// @brief 連続した地形に誘導灯と滝の飛沫を重ねる。照明は岩の手前に置く
    template <class Draw> static void draw_canyon(const Game &a_g, Draw &a_draw)
    {
        if (a_g.practice && a_g.s < 64)
            a_draw(Shape::Box, Tint::Sea, {0, -center(a_g.stage, -550).y - 2, -550}, {1600, 4, 1100}, {});
        a_draw(Shape::Landscape, Tint::White, {0, -k_canyonTerrain[0].y, 0}, {1000, 1000, 1000}, {});
        for (float z : {7460.f, 8060.f})
        {
            if (z < a_g.s - 40 || z > a_g.s + 630)
                continue;
            for (float side : {-1.f, 1.f})
            {
                constexpr float x = 15.5f;
                const float y = z == 7460 ? -6.f : -1.f;
                for (float arm : {-1.f, 1.f})
                    a_draw(Shape::Box, Tint::Gold, {side * x, y + arm * 1.65f, z}, {.48f, 4, .5f},
                           {0, 0, -side * arm * 30});
            }
        }
        if (a_g.practice)
            for (const V gap : k_canyonBypass)
            {
                if (gap.s < a_g.s - 15 || gap.s > a_g.s + 440)
                    continue;
                const float z = gap.s - (gap.x ? 14 : 24);
                const float side = gap.x > 0 ? 1.f : -1.f;
                for (float arm : {-1.f, 1.f})
                {
                    if (gap.x)
                        a_draw(Shape::Box, Tint::Gold, {gap.x, arm * 1.45f, z}, {.6f, 3.8f, .5f},
                               {0, 0, side * arm * 34});
                    else
                        a_draw(Shape::Box, Tint::Gold, {arm * 1.5f, -5, z}, {.6f, 3.8f, .5f}, {0, 0, -arm * 55});
                }
            }
        if (a_g.s >= 5640 && a_g.s <= 6260)
        {
            for (int i = 0; i < 10; ++i)
            {
                const float phase = std::fmod(a_g.world * .88f + i * .37f, 1.f);
                const float z = 6186 + 3.f * i;
                const V profile = route(k_canyonProfile, z);
                const float r = 1.7f + phase * 3.f;
                a_draw(Shape::Ball, Tint::Ice,
                       {route(k_canyonTerrain, z).x + profile.x - 1 - phase * 7,
                        -profile.y + std::sin(phase * 3.14159f) * 4, z},
                       {r, r * .73f, r}, {});
            }
        }
    }

    template <class Draw> static void draw_city(const Game &a_g, Draw &a_draw)
    {
        const bool plant = a_g.stage == 5;
        const int first = static_cast<int>(a_g.s / 60) - 1;
        for (int i = first; i < first + 10; ++i)
        {
            const float s = i * 60.f;
            if (s >= k_length[a_g.stage])
                break;
            const float h = plant ? 18.f : 50.f;
            a_draw(Shape::Box, Tint::Dark, {0, -h, s}, {280, 6, 68}, {});
            for (float sign : {-1.f, 1.f})
            {
                const float street = plant ? 0.f : 10.f * std::sin(s / 361.f);
                const float x = street + sign * ((plant ? 56.f : 66.f) + 16 * variation(i + 53));
                const float size = plant ? 14.f : 93.f;
                const float roof = variation(i + (sign < 0 ? 7 : 37)) * size;
                const bool front = sign == (i % 2 ? 1.f : -1.f);
                const Tint tint = front ? Tint::Glass : Tint::Steel;
                a_draw(Shape::Box, tint, {x, .5f * (roof - h), s}, {44, roof + h, 47}, {});
                if (front)
                {
                    a_draw(Shape::Box, plant ? Tint::White : Tint::Cyan, {x - 22 * sign, roof - 4, s}, {1.2f, 1.3f, 45},
                           {});
                    a_draw(Shape::Box, Tint::Dark, {x + sign * 44, .25f * roof, s + 18}, {36, roof + 102, 39}, {});
                }
                else
                {
                    a_draw(Shape::Box, Tint::Gold, {x - 22 * sign, 0, s - 18}, {1, .80f * (roof + h), 1}, {});
                    a_draw(Shape::Box, Tint::Steel, {x + 5 * sign, roof + 3, s}, {12, 6, 20}, {});
                }
            }

            if (plant)
            {
                a_draw(Shape::Box, Tint::Cyan, {i % 2 ? -26.f : 26.f, -13, s}, {.7f, .7f, 64}, {});
                a_draw(Shape::Ball, Tint::Ice, {i % 2 ? 39.f : -39.f, 9, s}, {22, 21, 22}, {});
                const float rise = std::fmod(a_g.world * 5.f + 7 * i + 100, 44.f);
                if (i % 3 == 0)
                {
                    a_draw(Shape::Ball, Tint::Steel, {i % 2 ? 48.f : -48.f, 25 + rise, s}, {16 + rise, 19, 17}, {});
                }
            }
            else
            {
                a_draw(Shape::Box, Tint::White, {0, -46.75f, s}, {1, .15f, 35}, {});
            }
        }
    }

    /// @brief 2か所の雲中通過。手前の雲は上下に分けて操縦視界を残す
    template <class Draw> static void draw_clouds(const Game &a_g, Draw &a_draw)
    {
        const int first = static_cast<int>(a_g.s / 128);
        for (int i = first; i < first + 4; ++i)
        {
            const float z = 128.f * i + 30;
            if (z > k_length[4] - 350)
                break;
            const bool cloud = visibility(4, z) < 200;
            const float x = i % 2 ? -1.f : 1.f;
            a_draw(Shape::Ball, Tint::White, {x * (cloud ? 82 : 130), cloud ? 15.f : -40.f, z}, {100, 94, 125}, {});
            a_draw(Shape::Ball, Tint::Ice, {-x * (cloud ? 82 : 102), cloud ? 5.f : -50.f, z}, {100, 80, 146}, {});
        }
        for (int i = first; i < first + 6; ++i)
        {
            const float z = 128.f * i;
            if (z > k_length[4] - 350)
                break;
            for (float side : {-1.f, 1.f})
            {
                a_draw(Shape::Box, Tint::Gold, {side * 34, -10, z}, {.7f, 5, .7f}, {0, 0, side * 20});
                a_draw(Shape::Box, Tint::White, {side * 34, -14, z}, {.18f, 6, .18f}, {});
                a_draw(Shape::Box, Tint::Cyan, {side * 34, -7, z}, {3, .5f, 3}, {});
            }
        }
    }

    /// @brief 可動隔壁と同じ経路の周囲に、出入口と 1 km ごとの基地設備を配置する
    template <class Draw> void draw_base(const Game &a_g, Draw &a_draw) const
    {
        const float distance = a_g.s;
        if (distance < 2500 || distance > 11350)
        {
            // 艦隊戦の固定海面と同一平面で重なるのを避ける
            const float sea = a_g.single_stage() ? distance : std::min(distance, k_length[6] - 2700);
            a_draw(Shape::Box, Tint::Sea, {0, -center(6, sea).y - 2, sea}, {5400, 4, 5400}, {});
        }
        for (int i = 0; i < 12; ++i)
        {
            const float origin = 1250 + 1000.f * i;
            if (origin + (i == 11 ? 2600 : 560) < distance || origin - 2800 > distance)
                continue;
            const auto shape = static_cast<Shape>(static_cast<int>(Shape::Inlet) + i);
            a_draw(shape, Tint::White, {0, 0, origin}, {1000, 1000, 1000}, {});
        }
        // 岩肌の割れ目が左右に開く。機速や描画頻度によらず洞内の編隊に届く前に退避する
        if (distance <= 1790)
        {
            const float shift = 43 * ease((distance - 1190) / 260);
            a_draw(Shape::RockLeft, Tint::White, {-shift, 0, 1730}, {1000, 1000, 1000}, {});
            a_draw(Shape::RockRight, Tint::White, {shift, 0, 1730}, {1000, 1000, 1000}, {});
        }
        // 駐機列は敵編隊の照準・判定に含めない
        for (int i = 0; i < 6; ++i)
        {
            const float z = 93 + 100.f * (std::floor(distance / 100) + i);
            if (z > 2750 && z < 3750)
                for (float side : {-1.f, 1.f})
                    a_draw(Shape::Fighter, Tint::White, {side * 35, -15.6f, z}, {12, 4, 17}, {0, side * 62, 0});
        }
        for (std::size_t i = 0; i < k_gates.size(); ++i)
        {
            const float s = k_gates[i];
            if (s >= a_g.s && s <= a_g.s + 400)
            {
                for (float side : {-1.f, 1.f})
                {
                    const float limit = gate_x(i) + side * 12 * m_open[i];
                    a_draw(Shape::Box, Tint::Orange, {limit + side * .4f, 0, s - 2.2f}, {.8f, 16, .5f}, {});
                    a_draw(Shape::Box, Tint::Red, {0, side * 8.6f, s - 2.2f}, {60, 1.2f, .5f}, {});
                }
            }
        }
    }

    /// @brief 破損した防衛環の向こうから大型兵器が現れる
    template <class Draw> static void draw_crown(const Game &a_g, Draw &a_draw)
    {
        const int first = static_cast<int>(a_g.s / 400);
        for (int i = first; i < first + 2; ++i)
        {
            const float z = 400.f * i + 40;
            for (int spoke = 0; spoke < 6; ++spoke)
            {
                const float angle = (spoke * 30 + 15) * .01745329252f;
                const float x = std::cos(angle), y = std::sin(angle);
                a_draw(Shape::Box, Tint::Steel, {x * 86, y * 86 - 21, z}, {8, 44, 14}, {0, 0, 30.f * spoke + 15});
                a_draw(Shape::Box, Tint::Gold, {x * 81, y * 81 - 21, z - 7}, {2, 41, 3}, {0, 0, 30.f * spoke + 15});
            }
        }
    }

  public:
    /// @brief 位置は経路中心との相対値、サイズは直径・全長、回転は度。描画予約はこの呼び出し内に完了する
    template <class Draw> void draw(const Game &a_g, Draw &&a_draw) const
    {
        if (a_g.stage < 1 || a_g.stage > k_stageCount)
        {
            return;
        }
        if (a_g.stage != 6)
        {
            draw_sky(a_g, a_draw);
        }
        switch (a_g.stage)
        {
        case 1:
            draw_sea(a_g, a_draw);
            break;
        case 2:
            draw_canyon(a_g, a_draw);
            break;
        case 3:
        case 5:
            draw_city(a_g, a_draw);
            break;
        case 4:
            draw_clouds(a_g, a_draw);
            if (a_g.s > 9600)
                a_draw(Shape::Box, Tint::Sea, {0, -center(4, a_g.s).y - 2, a_g.s}, {5400, 4, 5400}, {});
            break;
        case 6:
            draw_base(a_g, a_draw);
            break;
        case 7:
            draw_sea(a_g, a_draw);
            draw_crown(a_g, a_draw);
            break;
        default:
            a_draw(Shape::Landscape, Tint::White, {0, -center(a_g.stage, 0).y, 0}, {1000, 1000, 1000}, {});
            // 最終決戦側はプレビュー時に海面を描かないため、外周の終点から奥を補う
            if (a_g.stage == 21 && a_g.s > k_length[21] - 3500)
                a_draw(Shape::Box, Tint::Sea, {0, -center(21, k_length[21]).y - 2, k_length[21] + 1350},
                       {5400, 4, 2700}, {});
            if (a_g.s >= 0)
                Expedition::atmosphere(a_g, a_draw);
            break;
        }

        each_block(a_g.stage, a_g.s - 48, a_g.s + 580,
                   [&](Feature a_type, Block a_b)
                   {
                       const V p = a_b.pos;
                       switch (a_type)
                       {
                       case Feature::Hazard:
                           Expedition::obstacle(a_g, p, a_b.size, a_draw);
                           break;
                       case Feature::Pillar:
                           a_draw(Shape::Pillar, Tint::Sand, p, a_b.size, {});
                           break;
                       case Feature::Ledge:
                           a_draw(Shape::Overhang, Tint::Sand, p, a_b.size, {0, 180, 0});
                           break;
                       case Feature::Tower:
                           a_draw(Shape::Box, Tint::Steel, p, a_b.size, {});
                           a_draw(Shape::Box, Tint::Orange, {p.x, 4, p.s - 11}, {19, 1.4f, .5f}, {});
                           a_draw(Shape::Box, Tint::Red, {p.x, 36, p.s}, {1.5f, 2, 1.5f}, {});
                           break;
                       case Feature::Service:
                           // 配管と支柱の実体は Assembly の固定メッシュに含める
                           break;
                       case Feature::Gate:
                           a_draw(Shape::Box, Tint::Steel, p, a_b.size, {});
                           break;
                       case Feature::Beacon:
                           a_draw(Shape::Box, Tint::Dark, p, a_b.size, {});
                           a_draw(Shape::Box, Tint::Orange, {p.x, 3, p.s}, {3.1f, 1, 3.1f}, {});
                           a_draw(Shape::Box, Tint::Cyan, {p.x, 1, p.s}, {3.1f, .5f, 3.1f}, {});
                           break;
                       case Feature::Stack:
                           a_draw(Shape::Box, Tint::Steel, p, a_b.size, {});
                           a_draw(Shape::Box, Tint::Red, {p.x, 19, p.s}, {7.3f, 1, 7.3f}, {});
                           for (int i = -1; i <= 1; ++i)
                           {
                               a_draw(Shape::Box, Tint::Orange, {p.x, 4.f * i, p.s - 3.6f}, {7.4f, 1.4f, .4f},
                                      {0, 0, 22});
                           }
                           break;
                       case Feature::Pylon:
                           a_draw(Shape::Box, Tint::Dark, p, a_b.size, {});
                           a_draw(Shape::Box, Tint::Red, {p.x, -3, p.s - 5}, {2, 45, .4f}, {});
                           break;
                       }
                   });
    }
};
} // namespace av
