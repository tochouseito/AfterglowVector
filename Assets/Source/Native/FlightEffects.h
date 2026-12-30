#pragma once

#include "ArcadeMenu.h"
#include "Flight.h"

namespace av
{
/// @brief 機体のローカル座標で指定した右主翼端と右排気口。左側は横軸だけ反転する
struct JetMounts
{
    V tip, nozzle;

    /// @brief モデルの原点から翼端後縁と排気口までの距離を m で返す
    static constexpr JetMounts for_craft(int a_craft)
    {
#ifdef AV_LOCAL_AIRCRAFT
        constexpr JetMounts k_mounts[] = {
            {{3.91f, -.83f, -3.34f}, {.51f, -.76f, -5.54f}},
            {{3.94f, -1.05f, -2.78f}, {.73f, -.38f, -5.54f}},
            {{3.88f, -1.06f, .48f}, {1.16f, -.29f, -5.54f}}};
        return k_mounts[a_craft];
#else
        return {{3.96f, -.41f, -3.1f}, {a_craft == 1 ? .68f : .89f, -.73f, -5.54f}};
#endif
    }

    /// @brief 射線に向いた機体の姿勢に合わせて取付位置をワールド座標へ移す
    static V point(V a_origin, const View &a_body, V a_local, float a_side)
    {
        return offset(offset(offset(a_origin, a_body.right, a_local.x * a_side), a_body.up, a_local.y),
                      a_body.forward, a_local.s);
    }
};

/// @brief 排気の外炎と白い芯は機体と同じ奥行き判定で描画する
struct JetFlame
{
    float length, width, boost;

    /// @brief 機種ごとの最高速度で正規化し、巡航から加速まで噴射長を連続させる
    static JetFlame from(const Game &a_game)
    {
        const float boost = std::clamp((a_game.speed - k_cruise) / (k_top[a_game.craft] - k_cruise), 0.f, 1.f);
        const float brake = std::clamp((k_cruise - a_game.speed) / 35.f, 0.f, 1.f);
        const float pulse = .055f * std::sin(a_game.world * 37.f) + .035f * std::sin(a_game.world * 51.f);
        return {1.34f + 1.65f * boost - .49f * brake + pulse, .5f + .11f * boost - .09f * brake, boost};
    }

    /// @brief 発艦と通常飛行で共通の二重の噴射を描く
    template <class Place>
    void draw(V a_nozzle, V a_forward, V a_angles, Tint a_tint, Place &&a_place) const
    {
        a_place(Shape::Ball, a_tint, offset(a_nozzle, a_forward, -.36f * length), {width, width, length}, a_angles);
        const float core = width * .68f;
        a_place(Shape::Ball, Tint::White, offset(a_nozzle, a_forward, -.55f * length),
                {core, core, length * .77f}, a_angles);
    }
};

/// @brief 実際の翼端の軌跡を投影し、HUD より奥に半透明の凝結雲と排気の光を重ねる
class FlightEffects
{
    struct Sample
    {
        V tips[2];
        float distance, strength;
    };
    std::array<Sample, 16> m_path{};
    int m_count{}, m_stage{};

    /// @brief 過去の翼端を飛行距離で補間し、描画頻度や速度による筋の長さの変化を抑える
    template <class Draw>
    void vapor(const View &a_view, int a_index, Draw &a_draw) const
    {
        constexpr int k_segments = 10;
        constexpr float k_vaporLength = 5.2f;
        Screen prev = a_view.project(m_path[0].tips[a_index]);
        int index = 1;
        for (int i = 1; i <= k_segments; ++i)
        {
            const float fraction = static_cast<float>(i) / k_segments;
            const float s = m_path[0].distance - fraction * k_vaporLength;
            while (index < m_count && m_path[index].distance > s)
                ++index;
            if (index >= m_count)
                break;
            const auto &a = m_path[index - 1], &b = m_path[index];
            const float t = (a.distance - s) / (a.distance - b.distance);
            const V point = offset(a.tips[a_index], offset(b.tips[a_index], a.tips[a_index], -1), t);
            const Screen next = a_view.project(point);
            if (prev.depth < 2 || next.depth < 2)
                break;
            const float alpha = std::lerp(a.strength, b.strength, t) * (1.f - fraction * fraction);
            if (alpha > .01f)
            {
                MenuElement line{0xb9eaff, alpha * .3f};
                line.count = 2;
                line.points[0] = {prev.x * 960, prev.y * 540};
                line.points[1] = {next.x * 960, next.y * 540};
                line.thickness = 4.2f + 3.2f * fraction;
                a_draw(line);
                line.rgb = 0xffffff;
                line.alpha = alpha * .96f;
                line.thickness = 2.25f - fraction * .95f;
                a_draw(line);
            }
            prev = next;
        }
    }

    /// @brief 排気口の奥行きと画角に合わせて発光の半径を変える
    template <class Draw>
    static void glow(const View &a_view, V a_center, const JetFlame &a_flame, bool a_special, Draw &a_draw)
    {
        const Screen p = a_view.project(a_center);
        if (p.depth < 3 || p.x < 0 || p.x > 1 || p.y < 0 || p.y > 1)
            return;
        const float radius = 270 * a_flame.width / (p.depth * a_view.tangent);
        for (int layer = 5; layer > 0; --layer)
        {
            const float r = radius * (.36f * layer + .08f);
            MenuElement disc{a_special ? 0x59edffu : 0xff983au, (.16f + a_flame.boost * .1f) / layer};
            if (layer == 1)
                disc.rgb = a_special ? 0xd5ffffu : 0xffecafu;
            disc.count = 16;
            for (int i = 0; i < disc.count; ++i)
            {
                const float angle = i * 22.5f * k_rad;
                disc.points[i] = {960 * p.x + r * std::cos(angle), 540 * p.y + r * std::sin(angle)};
            }
            a_draw(disc);
        }
    }

  public:
    /// @brief 非飛行時、空域の変更、再出撃や大きな位置飛びで古い軌跡を破棄する
    template <class Draw>
    void draw(const Game &a_game, const Flight &a_flight, Draw &&a_draw)
    {
        if (a_game.page != Page::Fly || a_flight.distance <= 5)
        {
            m_count = 0;
            return;
        }
        const auto mounts = JetMounts::for_craft(a_game.craft);
        const auto body = Flight::aircraft(a_game);
        const auto center = absolute(a_game.stage, {a_game.x, a_game.y, a_game.s});
        const float load = std::max(std::abs(a_game.bank) / Flight::k_maxBank, std::abs(a_flight.vy) / 23.f);
        const float strength = std::clamp((load - .14f) / .7f, 0.f, 1.f);
        if (m_stage != a_game.stage || a_game.s < m_path[0].distance || a_game.s - m_path[0].distance > 8.f)
            m_count = 0;
        m_stage = a_game.stage;
        if (!m_count || a_game.s > m_path[0].distance)
        {
            m_count = std::min(m_count + 1, static_cast<int>(m_path.size()));
            for (int i = m_count - 1; i > 0; --i)
                m_path[i] = m_path[i - 1];
        }
        m_path[0] = {{JetMounts::point(center, body, mounts.tip, -1), JetMounts::point(center, body, mounts.tip, 1)},
                     a_game.s, strength};
        if (a_game.invincible > .5f && int(12 * a_game.world) % 3 == 0)
            return;
        const auto flame = JetFlame::from(a_game);
        for (int i = 0; i < 2; ++i)
        {
            vapor(a_flight.view, i, a_draw);
            const V nozzle = JetMounts::point(center, body, mounts.nozzle, i ? 1.f : -1.f);
            glow(a_flight.view, offset(nozzle, body.forward, -.49f * flame.length), flame, a_game.special, a_draw);
        }
    }
};
} // namespace av
