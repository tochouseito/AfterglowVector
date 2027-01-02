#pragma once

#include "FlightEffects.h"
#include "Hangar.h"
#include "SceneStream.h"
#include "Session.h"
#include "Sortie.h"
#include "TitleLighting.h"
#include <Script/Behaviour.h>
#include <map>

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
    std::array<std::map<std::pair<Shape, Tint>, Pool>, ScenePlan::k_count> m_pools;
    SceneStream m_stream;
    int m_layer{};
    View m_view;
    float m_fov{};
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
        constexpr const char *names[] = {
            "Box",       "Ball",     "Floor",     "WallA",      "WallB",     "Pillar",  "Overhang",   "Player",
            "Fighter",   "Line",     "PlayerB",   "PlayerC",    "Bomber",    "Boss",    "Heli",       "Drone",
            "Ace",       "Ship",     "Logo",      "TitleLight", "TitleWave", "Hangar",  "FlightDeck", "Lift",
            "LaunchBay", "Gate",     "Tug",       "Rolling",    "Gear",      "Inlet",   "Intake",     "FlightHall",
            "Depot",     "Conduit",  "Airlock",   "Bulkhead",   "Generator", "Reactor", "Assembly",   "Spillway",
            "Outlet",    "RockLeft", "RockRight", "Landscape", "JetLight", "JetHeat"};
        constexpr const char *colors[] = {"Rock", "Sand", "Dark", "Sky",   "Ice",   "White", "Red",   "Orange",
                                          "Cyan", "Gold", "Sea",  "Glass", "Steel", "Green", "Purple"};
        const bool persistent =
            shape == Shape::Line || shape == Shape::Player || shape == Shape::PlayerB || shape == Shape::PlayerC ||
            shape == Shape::JetLight || shape == Shape::JetHeat;
        const int layer = persistent ? ScenePlan::k_main : m_layer;
        auto &pool = m_pools[layer][{shape, tint}];
        if (pool.used == pool.objects.size())
        {
            if (pool.full)
                return;
            std::string name = std::string(names[int(shape)]) + "_" +
                               (a_light ? "" : std::string(colors[int(tint)]) + "_") + std::to_string(pool.used);
            auto object = layer == ScenePlan::k_main ? root.find_by_name(name)
                                                     : root.find_by_name(m_stream.instance(layer), name);
            if (!object.has_value())
            {
                pool.full = true;
                return;
            }
            pool.objects.push_back(object.try_value()->handle());
        }
        auto obj = cue::script::require(root.resolve(pool.objects[pool.used++]));
        // 描画だけを視点基準にし、長い空域でも屈折用の逆 ViewProjection の精度を保つ
        cue::script::require(obj.set_transform(transform(offset(p, m_view.eye, -1), size, angles)));
        if (a_light)
        {
            cue::script::require(obj.set_material_float(0, "Strength", a_light->alpha));
            const auto rgb = a_light->color;
            if (!a_light->wave)
                cue::script::require(obj.set_material_color(0, "LightColor", {rgb.x, rgb.y, rgb.s, 1}));
        }
    }

    /// @brief 白い芯から後方へ半透明の外炎を重ね、排気口の後ろだけ背景を屈折させる
    void draw_exhaust(Object a_root, V a_nozzle, V a_axis, JetFlame a_flame, const Game &a_game)
    {
        const float power = a_flame.boost;
        const float length = a_flame.length;
        const float pulse = std::sin(a_game.world * 29.f + a_nozzle.x);
        const V tip = offset(a_nozzle, a_axis, -.94f * length);
        const float depth = m_view.project(tip).depth;
        if (depth < 2.f)
            return;
        const float reach = std::min(2.15f * power, depth - 2.f);
        const auto light = [&](V pos, float width, float height, float alpha, V color)
        {
            const TitleLight glow{0, 0, 0, 0, 0, alpha, color};
            place(a_root, Shape::JetLight, Tint::White, pos, {width, height, .001f}, angles(), &glow);
        };
        const V warm = a_game.special ? V{.12f, .86f, 1.9f} : V{1.9f, .52f, .085f};
        const V core = offset(tip, m_view.forward, -.06f);
        const float size = a_flame.width * (1.f + .14f * power);
        light(core, 6 * size, 6 * size, .23f + .32f * power, warm);
        light(core, 2.5f * size, 2.5f * size, .84f + .1f * power, {2.f, 1.84f, 1.41f});
        light(core, (4 + 3 * power) * size, .39f * size, .19f + .5f * power, {1.7f, 1.6f, 1.36f});
        if (power < .03f)
            return;
        for (int i = 1; i <= 3; ++i)
        {
            const float t = i / 3.f;
            const V pos = offset(tip, a_axis, -t * reach * (.96f + .04f * pulse));
            const float w = size * (2.75f - t);
            light(pos, w, w, power * (.64f - .43f * t), {.49f, .42f + .32f * (1 - t), 1.95f});
        }
        const V wake = offset(tip, a_axis, -reach * .8f);
        const float radius = .55f + .48f * power + .07f * pulse;
        place(a_root, Shape::JetHeat, Tint::White, wake, {radius, radius, radius});
    }

    /// @brief 空母の照明とモデルを一緒に空域へ配置する
    void draw_hangar(Object root, const Session &s, const Sortie &pose, DeckFrame deck)
    {
        const auto &g = s.g;
        const auto model = [&](Shape shape, Tint tint, V pos, V size, V rot)
        { place(root, shape, tint, deck.point(pos), size, deck.angles(rot)); };
        const auto glow = [&](V pos, V size, V rot, float alpha, V rgb)
        {
            TitleLight light{0, 0, 0, 0, 0, alpha, rgb};
            place(root, Shape::TitleLight, Tint::White, deck.point(pos), size, deck.angles(rot), &light);
        };
        if (g.page == Page::Launch)
            pose.draw(craft(g.craft), model, glow, Flight::aircraft(g));
        else
            Hangar::draw(g.timer, craft(g.craft), model, glow);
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
        const auto &pool = m_pools[ScenePlan::k_title][{Shape::Logo, Tint::White}];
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
            if (g.stage == 8)
            {
                body(Shape::Ship, {68, 25, 116});
                for (float side : {-1.f, 1.f})
                    place(root, Shape::Box, Tint::Gold, offset(p, {side * 25, 7, 0}), {2, 2, 80});
            }
            else if (g.stage == 12)
            {
                body(Shape::Boss, {74, 30, 36});
                for (float side : {-1.f, 1.f})
                {
                    place(root, Shape::Box, Tint::Steel, offset(p, {side * 37, 0, 4}), {42, 7, 22}, {0, side * 15, 0});
                    place(root, Shape::Ball, Tint::Cyan, offset(p, {side * 46, 0, -7}), {9, 6, 8});
                }
            }
            else if (g.stage == 13)
            {
                place(root, Shape::Box, Tint::Dark, p, {68, 46, 28});
                for (int n = -3; n <= 3; ++n)
                    place(root, Shape::Box, Tint::Steel, offset(p, {n * 10.f, 0, -12}), {6, 48, 6});
            }
            else
                body(Shape::Boss, {64, 50, 30});
            place(root, Shape::Ball, e.shielded ? Tint::Cyan : Tint::Orange,
                  offset(p, {0, 0, g.stage == 8 ? -58.f : -17.f}), {15, 15, 8});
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
    SceneStream::State prepare(Object root, Game &g, bool retry)
    {
        const ScenePlan plan(g);
        auto state = m_stream.sync(root, plan, retry, [&](int n) { m_pools[n].clear(); });
        if (state == SceneStream::State::Ready)
        {
            m_layer = plan.current;
            if (m_layer == ScenePlan::k_title)
                g.imageLogo = root.find_by_name(m_stream.instance(m_layer), "Logo_White_0").has_value();
        }
        return state;
    }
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
        const bool title = g.page == Page::Title || g.page == Page::MainMenu || g.page == Page::Credits,
                   select = g.page == Page::Select || g.page == Page::Confirm;
        const bool front = title || select || g.page == Page::Ranking ||
                           ((g.page == Page::Settings || g.page == Page::Quit) && g.previous == Page::MainMenu);
        m_view = s.flight.view;
        m_fov = g.fov;
        const bool hangar =
            select || g.page == Page::StageSelect || (g.page == Page::MainMenu && g.menuTime >= k_blackStart);
        const bool launch = g.page == Page::Launch;
        const Sortie pose(launch ? g.timer : 0);
        const DeckFrame deck{launch ? g.stage : g.practice ? 2 : 1};
        if (hangar)
        {
            m_fov = Hangar::camera(m_view, g.timer, g.selection_progress());
        }
        else if (front)
        {
            m_fov = 50;
            m_view.eye = {0, 0, 0};
            // 設定などの背景にはタイトルと同じ青空を使う
            TitleSequence::from(g).orient(m_view, m_fov);
        }
        else if (launch)
        {
            m_fov = pose.camera(m_view, g.sortieIdle, static_cast<float>(g.settings.shake));
        }
        else if (g.page == Page::Clear || g.page == Page::Grade || g.page == Page::Result)
        {
            const float end = g.page == Page::Clear ? std::min(1.f, g.timer * .5f) : 1.f;
            m_fov += 4 * end;
            m_view.eye = offset(m_view.eye, {0, 7 * end, -8 * end});
            // 最後の旋回姿勢を引き継ぎ、引きのカメラへ移る間に水平線を戻す
            const float level = 1.f - Flight::camera_blend(end);
            m_view.orient(m_view.yaw * level, m_view.pitch - .21f * end, m_view.roll * level, m_fov);
        }
        if (hangar || launch)
            deck.camera(m_view, m_fov, pose, s.flight.view, g.fov);
        auto camera = cue::script::require(root.find_by_name("Camera"));
        cue::script::require(camera.set_transform(transform({}, {1, 1, 1}, angles())));
        cue::script::require(camera.set_camera({m_fov * k_rad, s.flight.near_plane(g, s.course), 3500}));
        cue::script::require(camera.set_main_camera());
        if (hangar || launch)
        {
            draw_hangar(root, s, pose, deck);
            if (hangar)
                return;
            m_layer = ScenePlan::area(g.stage);
        }
        if (front)
        {
            if (title)
                draw_title(root, g);
            return;
        }
        auto draw = [&](Shape type, Tint color, V pos, V size, V rot = V{})
        { place(root, type, color, absolute(g.stage, pos), size, rot); };
        s.course.draw(g, draw);
        if (launch)
            return;

        // 隣接空域は現在の原点から描き、海面だけは両方に重ねない。
        const int next = g.next_flight();
        if (next && g.s >= g.length - (g.branch_index() < 0 ? 2000 : 380) &&
            m_stream.instance(ScenePlan::area(next)).world)
        {
            Game preview;
            preview.stage = next;
            preview.length = k_length[next];
            m_layer = ScenePlan::area(next);
            s.course.draw(preview,
                          [&](Shape type, Tint tint, V pos, V size, V rot = V{})
                          {
                              if (tint != Tint::Sea)
                                  place(root, type, tint, offset(absolute(next, pos), {0, 0, g.length}), size, rot);
                          });
            m_layer = ScenePlan::area(g.stage);
        }
        if (g.stage == 8 && g.clearedStage == 6 && g.s < 400 && m_stream.instance(ScenePlan::area(6)).world)
        {
            m_layer = ScenePlan::area(6);
            place(root, Shape::Outlet, Tint::White, offset(Course::center(6, 12250), {0, 0, -k_length[6]}),
                  {1000, 1000, 1000});
            m_layer = ScenePlan::area(g.stage);
        }
        for (auto &e : g.enemies)
            enemy(root, g, e);
        if (g.page != Page::Respawn && (g.invincible <= .5f || int(12 * g.world) % 3 != 0))
        {
            auto p = absolute(g.stage, {g.x, g.y, g.s});
            const View body = Flight::aircraft(g);
            const V rot{body.pitch / k_rad, -body.yaw / k_rad, body.roll / k_rad};
            place(root, craft(g.craft), Tint::White, p, {7.97f, 2.8f, 12}, rot);
            const auto flame = JetFlame::from(g);
            const auto mounts = JetMounts::for_craft(g.craft);
            for (float side : {-1.f, 1.f})
            {
                const V nozzle = JetMounts::point(p, body, mounts.nozzle, side);
                if (g.page == Page::Fly)
                    draw_exhaust(root, nozzle, body.forward, flame, g);
                flame.draw(nozzle, body.forward, rot, g.special ? Tint::Cyan : Tint::Orange,
                           [&](Shape shape, Tint tint, V pos, V size, V angles)
                           { place(root, shape, tint, pos, size, angles); });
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
    }
    void finish(Object root)
    {
        for (auto &group : m_pools)
            for (auto &[key, p] : group)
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
