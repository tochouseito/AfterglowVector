#pragma once

#include "Session.h"
#include "TitleLighting.h"
#include <Script/Behaviour.h>

namespace av
{
/// @brief 永続化するのはハンドルだけ。Scene の描画プールをフレーム単位で再利用する
class StageView
{
    struct Pool
    {
        std::vector<CueScriptEntity> objects;
        std::size_t used{}, visible{};
        bool full{};
    };
    Pool m_pools[static_cast<size_t>(Shape::TitleWave) + 1][static_cast<size_t>(Tint::Purple) + 1];
    View m_view;
    float m_fov{};
    bool m_refracting{};
    using Object = cue::GameObject;

    static cue::math::floatTransform transform(V p, V size, V angles)
    {
        float x = angles.x * k_rad * .5f, y = angles.y * k_rad * .5f, z = angles.s * k_rad * .5f;
        float cx = std::cos(x), cy = std::cos(y), cz = std::cos(z), sx = std::sin(x), sy = std::sin(y),
              sz = std::sin(z);
        return {{p.x, p.y, -p.s},
                {cy * sx * cz + sy * cx * sz, sy * cx * cz - cy * sx * sz, cy * cx * sz - sy * sx * cz,
                 cy * cx * cz + sy * sx * sz},
                {size.x, size.y, size.s}};
    }
    void place(Object root, Shape shape, Tint tint, V p, V size, V angles = {}, const TitleLight *a_light = nullptr)
    {
        constexpr const char *names[] = {"Box",    "Ball",    "Floor", "WallA",   "WallB",   "Pillar",     "Overhang",
                                         "Player", "Fighter", "Line",  "PlayerB", "PlayerC", "Bomber",     "Boss",
                                         "Heli",   "Drone",   "Ace",   "Ship",    "Logo",    "TitleLight", "TitleWave"};
        constexpr const char *colors[] = {"Rock", "Sand", "Dark", "Sky",   "Ice",   "White", "Red",   "Orange",
                                          "Cyan", "Gold", "Sea",  "Glass", "Steel", "Green", "Purple"};
        auto &pool = m_pools[int(shape)][int(tint)];
        if (pool.used == pool.objects.size())
        {
            if (pool.full)
                return;
            std::string name = std::string(names[int(shape)]) + "_" +
                               (a_light ? "" : std::string(colors[int(tint)]) + "_") + std::to_string(pool.used);
            auto object = root.find_by_name(name);
            if (!object.has_value())
            {
                pool.full = true;
                return;
            }
            pool.objects.push_back(object.try_value()->handle());
        }
        auto obj = cue::script::require(root.resolve(pool.objects[pool.used++]));
        cue::script::require(obj.set_transform(transform(p, size, angles)));
        if (a_light)
        {
            cue::script::require(obj.set_material_float(0, "Strength", a_light->alpha));
            const auto rgb = a_light->color;
            if (!a_light->wave)
                cue::script::require(obj.set_material_color(0, "LightColor", {rgb.x, rgb.y, rgb.s, 1}));
        }
    }

    /// @brief START の外周波に背景の屈折を合わせる。メニューを即決した場合も必ず停止する
    void refraction(Object root, const Game &g)
    {
        const bool active = g.page == Page::MainMenu && g.menuTime < .52f;
        if (!active && !m_refracting)
            return;
        auto obj = cue::script::require(root.find_by_name("TitleRefraction"));
        if (!active)
        {
            cue::script::require(obj.stop_effect());
            m_refracting = false;
            return;
        }
        if (!m_refracting)
        {
            cue::script::require(obj.play_effect());
            cue::script::require(obj.set_effect_speed(0));
            m_refracting = true;
        }
        // Sprite の屈折量は中心から半径の約45%で最大になる
        constexpr float z = 1.42f;
        const float span = TitleLighting::diameter(g.menuTime / .52f, 610) * 2 * z * m_view.tangent / 540;
        cue::script::require(obj.set_transform(transform(m_view.point(.5f, 212.f / 540, z), {span, span, span}, {})));
        cue::script::require(obj.seek_effect(g.menuTime));
    }

    /// @brief カメラに正対する光と波面を投影し、表面の発光だけを個別に制御する
    void draw_title(Object root, const Game &g)
    {
        const auto seq = TitleSequence::from(g);
        seq.draw(m_view, [&](Shape type, Tint tint, V position, V size, V rotation)
                 { place(root, type, tint, position, size, rotation); });
        const auto fx = TitleLighting::sample(g, seq,
                                              [&](const TitleLight &light)
                                              {
                                                  const float z = light.wave ? 1.32f : 1.04f;
                                                  const float scale = 2 * z * m_view.tangent / 540;
                                                  auto rotation = angles();
                                                  rotation.s += light.angle;
                                                  place(root, light.wave ? Shape::TitleWave : Shape::TitleLight,
                                                        Tint::White, m_view.point(light.x / 960, light.y / 540, z),
                                                        {light.w * scale, light.h * scale, .0001f}, rotation, &light);
                                              });
        // ロゴのない公開版と飛来中は材質に触れない
        const auto &pool = m_pools[int(Shape::Logo)][int(Tint::White)];
        if (!pool.used)
            return;
        auto logo = cue::script::require(root.resolve(pool.objects.front()));
        cue::script::require(logo.set_material_float(0, "SweepPosition", fx.sweep));
        cue::script::require(logo.set_material_float(0, "TrailProgress", fx.trail));
        cue::script::require(logo.set_material_float(0, "Flash", fx.flash));
        cue::script::require(logo.set_material_color(0, "Pulse", {fx.pulse, fx.pulse * .6f, fx.pulse, 1}));
    }
    V angles() const
    {
        return {m_view.pitch / k_rad, -m_view.yaw / k_rad, m_view.roll / k_rad};
    }

    void pane(Object root, float x, float y, float w, float h, Tint color, float depth = 2)
    {
        float scale = 2 * depth * m_view.tangent;
        place(root, Shape::Box, color, m_view.point(x, y, depth), {w * k_aspect * scale, h * scale, .002f}, angles());
    }
    static Shape craft(int index)
    {
        return index == 0 ? Shape::Player : index == 1 ? Shape::PlayerB : Shape::PlayerC;
    }
    void enemy(Object root, const Game &g, const Enemy &e)
    {
        auto p = absolute(g.stage, e.p);
        auto body = [&](Shape shape, V size, float bank = 0)
        { place(root, shape, Tint::White, p, size, {0, 0, bank}); };
        switch (e.kind)
        {
        case Kind::Ally:
            body(Shape::Fighter, {19, 5, 20});
            break;
        case Kind::Ace:
            body(Shape::Ace, {11, 3, 12}, 22 * std::sin(e.age * 3));
            break;
        case Kind::Bomber:
            body(Shape::Bomber, {30, 6, 20});
            break;
        case Kind::Drone:
            body(Shape::Drone, {7, 2, 6}, 12 * std::cos(e.age * 4));
            break;
        case Kind::Heli:
            body(Shape::Heli, {14, 6, 16});
            break;
        case Kind::Ship:
            body(Shape::Ship, {24, 13, 65});
            break;
        case Kind::Gun:
        case Kind::Site:
            place(root, Shape::Box, Tint::Steel, p, {10, 12, 10});
            place(root, Shape::Ball, Tint::Orange, offset(p, {0, 5, 0}), {8, 6, 8});
            break;
        case Kind::Vent:
            place(root, Shape::Ball, Tint::Orange, offset(p, {0, 0, -8}), {11, 12, 10});
            break;
        case Kind::Core:
            body(Shape::Boss, {64, 50, 30});
            place(root, Shape::Ball, e.shielded ? Tint::Cyan : Tint::Orange, offset(p, {0, 0, -14}), {15, 15, 8});
            break;
        default:
            body(Shape::Fighter, {8.71f, 2.8f, 10}, 12 * std::sin(e.age * 1.6f + e.id));
            break;
        }
    }
    void rescue(Object root, const Session &s)
    {
        auto &g = s.g;
        if (!Guidance::available(g))
            return;
        for (int n = 0; n < 3; ++n)
        {
            auto p = Guidance::ring(g, n);
            if (p.s < g.s || p.s > g.s + 750)
                continue;
            p = absolute(g.stage, p);
            for (int j = 0; j < 20; ++j)
            {
                float a = j * 18 * k_rad;
                place(root, Shape::Line, Tint::Cyan, offset(p, {3 * std::cos(a), 3 * std::sin(a), 0}), {.98f, .2f, .2f},
                      {0, 0, 90 + 18.f * j});
            }
        }
        auto &path = s.guidance.trail;
        if (s.guidance.light > 0 || g.guided)
        {
            for (size_t j = 0; j < std::min<size_t>(path.size(), 15); ++j)
            {
                auto p = path[path.size() - 1 - j];
                place(root, Shape::Ball, Tint::White, absolute(g.stage, p), {.22f, .22f, 4});
            }
        }
        if (g.guided && path.size() > 4)
        {
            auto p = path[path.size() - 4];
            p.y += 2;
            place(root, Shape::Fighter, Tint::White, absolute(g.stage, p), {3, .85f, 4});
        }
    }

  public:
    void line(Object root, float x, float y, float u, float v, float width, Tint color)
    {
        const float dx = (u - x) * k_aspect, dy = y - v, length = std::hypot(dx, dy), scale = 2 * m_view.tangent;
        if (length < .00001f)
            return;
        auto rotation = angles();
        rotation.s += std::atan2(dy, dx) / k_rad;
        place(root, Shape::Line, color, m_view.point((x + u) / 2, (y + v) / 2, 1),
              {length * scale, width * scale, .001f}, rotation);
    }
    void draw(Object root, const Session &s)
    {
        auto &g = s.g;
        const bool title = g.page == Page::Title || g.page == Page::MainMenu,
                   select = g.page == Page::Select || g.page == Page::Confirm;
        const bool front = title || select || g.page == Page::Ranking ||
                           ((g.page == Page::Settings || g.page == Page::Quit) && g.previous == Page::MainMenu);
        m_view = s.flight.view;
        m_fov = g.fov;
        if (front)
        {
            m_fov = 50;
            m_view.eye = {0, 0, 0};
            if (title)
                TitleSequence::from(g).orient(m_view, m_fov);
            else
                m_view.orient(0, 0, 0, m_fov);
        }
        else if (g.page == Page::Launch || g.page == Page::Clear || g.page == Page::Transit)
        {
            float t = g.page == Page::Launch ? std::clamp((4 - g.timer) * 2, 0.f, 1.f) : 0;
            float end = g.page == Page::Clear ? std::min(1.f, g.timer * .5f) : 0;
            m_fov += 4 * end - 8 * t;
            m_view.eye = offset(m_view.eye, {9 * t, 4 * t + 7 * end, -4 * t - 8 * end});
            m_view.orient(m_view.yaw - .38f * t, m_view.pitch - .18f * t - .21f * end, 0, m_fov);
        }
        if (g.page == Page::Fly && g.damageTime > .18f)
        {
            float shake = .04f * g.settings.shake;
            m_view.eye = offset(m_view.eye, {std::sin(g.world * 154) * shake, std::cos(g.world * 120) * shake, 0});
        }
        auto camera = cue::script::require(root.find_by_name("Camera"));
        cue::script::require(camera.set_transform(transform(m_view.eye, {1, 1, 1}, angles())));
        cue::script::require(camera.set_camera({m_fov * k_rad, .08f, 3500}));
        cue::script::require(camera.set_main_camera());
        refraction(root, g);
        if (front)
        {
            if (title)
            {
                draw_title(root, g);
                return;
            }
            pane(root, .5f, .5f, 1.2f, 1.2f, Tint::Dark, 120);
            if (select)
            {
                float t = g.timer;
                place(root, craft(g.craft), Tint::White, m_view.point(.5f, .317f, 29.f), {7.97f, 2.8f, 12},
                      {-17.f, 52 + std::sin(t * .49f) * 16, 13 + std::cos(t * .5f) * 8});
            }
            return;
        }
        auto draw = [&](Shape type, Tint color, V pos, V size, V rot = V{})
        { place(root, type, color, absolute(g.stage, pos), size, rot); };
        s.course.draw(g, draw);
        for (auto &e : g.enemies)
            enemy(root, g, e);
        if (g.page != Page::Respawn && (g.invincible <= .5f || int(12 * g.world) % 3 != 0))
        {
            auto p = absolute(g.stage, {g.x, g.y, g.s});
            V rot{s.flight.view.pitch / k_rad + s.flight.vy * .4f, -s.flight.view.yaw / k_rad - s.flight.vx * .24f,
                  g.bank + g.roll};
            if (s.flight.distance > 5)
                place(root, craft(g.craft), Tint::White, p, {7.97f, 2.8f, 12}, rot);
            float length = g.speed > 110 ? 3.3f : 1.15f;
            View body;
            body.orient(-rot.y * k_rad, rot.x * k_rad, rot.s * k_rad, 58);
            float spacing = .87f, height = -.47f;
#ifdef AV_LOCAL_AIRCRAFT
            if (g.craft == 0)
            {
                spacing = .51f;
                height = -.76f;
            }
            if (g.craft == 1)
            {
                spacing = .73f;
                height = -.38f;
            }
            if (g.craft == 2)
            {
                spacing = 1.16f;
                height = -.29f;
            }
#endif
            for (float side : {-spacing, spacing})
            {
                V tail =
                    offset(offset(offset(p, body.forward, -5.54f - length * .35f), body.right, side), body.up, height);
                place(root, Shape::Ball, g.special ? Tint::Cyan : Tint::Orange, tail, {.44f, .44f, length}, rot);
            }
        }
        for (auto &b : g.shots)
        {
            auto p = absolute(g.stage, b.p), q = absolute(g.stage, b.prev);
            V d = offset(p, q, -1);
            float span = std::hypot(d.x, d.s);
            float w = b.missile ? .53f : b.hostile ? .7f : .23f;
            place(root, Shape::Line,
                  b.hostile   ? Tint::Orange
                  : b.missile ? Tint::Cyan
                              : Tint::White,
                  p, {w, w, b.missile ? 11.f : 4.f}, {std::atan2(d.y, span) / k_rad, -std::atan2(d.x, d.s) / k_rad, 0});
        }
        for (auto &f : g.flashes)
        {
            float scale = (f.kill ? 9.f : 3.f) * std::max(.16f, 1 - f.age * 2);
            draw(Shape::Ball, Tint::White, f.p, {scale, scale, scale});
            int sparks = 3 + g.settings.quality * 2;
            for (int j = 0; j < sparks; ++j)
            {
                float a = j * 360.f / sparks;
                draw(Shape::Line, Tint::Orange,
                     offset(f.p, {std::cos(a * k_rad), std::sin(a * k_rad), 0}, scale + 18 * f.age),
                     {scale, .49f, .49f}, {0, 0, a});
            }
        }
        rescue(root, s);
        if (g.page != Page::Fly && g.page != Page::Clear && g.page != Page::Launch && g.page != Page::Transit)
            pane(root, .5f, .5f, .97f, .97f, Tint::Dark);
    }
    void finish(Object root)
    {
        for (auto &group : m_pools)
            for (auto &p : group)
            {
                for (size_t i = p.used; i < p.visible; ++i)
                {
                    auto obj = cue::script::require(root.resolve(p.objects[i]));
                    cue::script::require(obj.set_transform(transform({0, 0, -4000}, {1, 1, 1}, {})));
                }
                p.visible = p.used;
                p.used = 0;
            }
    }
};
} // namespace av
