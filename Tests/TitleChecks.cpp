#ifdef NDEBUG
#undef NDEBUG
#endif

#include "../Assets/Source/Native/Hangar.h"
#include "../Assets/Source/Native/Interface.h"
#include "../Assets/Source/Native/Session.h"
#include "../Assets/Source/Native/Sortie.h"
#include "../Assets/Source/Native/TitleLighting.h"
#include <cassert>
#include <map>

namespace
{
using namespace av;

/// @brief 実際の配置とUIの線分を合算し、GenerateAssets.py の同時表示枠内に収まることを確認する
void draw_title(const Game &g)
{
    using Key = std::pair<Shape, Tint>;
    static const std::map<Key, int> limits{
        {{Shape::Box, Tint::Steel}, 84},  {{Shape::Box, Tint::Orange}, 38},  {{Shape::Box, Tint::Cyan}, 28},
        {{Shape::Box, Tint::Dark}, 60},   {{Shape::Box, Tint::White}, 36},   {{Shape::Box, Tint::Glass}, 14},
        {{Shape::Box, Tint::Gold}, 12},   {{Shape::Ball, Tint::Orange}, 28}, {{Shape::Ball, Tint::Cyan}, 18},
        {{Shape::Ball, Tint::White}, 28}, {{Shape::Ball, Tint::Gold}, 1},    {{Shape::Line, Tint::Cyan}, 96},
        {{Shape::Line, Tint::White}, 48}, {{Shape::Line, Tint::Gold}, 64},   {{Shape::Player, Tint::White}, 1},
        {{Shape::Logo, Tint::White}, 1},  {{Shape::Logo, Tint::Steel}, 1},   {{Shape::Logo, Tint::Dark}, 1}};
    std::map<Key, int> counts;
    auto count = [&](Shape shape, Tint tint)
    {
        // 写真の空に旧タイトルの太陽を重ねない
        assert(shape != Shape::Ball || tint != Tint::Gold);
        Key key{shape, tint};
        assert(++counts[key] <= limits.at(key));
    };
    auto valid = [](V v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.s); };
    std::map<Tint, Screen> logo;
    std::map<Tint, float> widths;
    View view;
    const auto sequence = TitleSequence::from(g);
    const float scale = 1 + .64f * (1 - sequence.menu);
    int lights = 0, waves = 0;
    const auto fx =
        TitleLighting::sample(g, sequence,
                              [&](const TitleLight &light)
                              {
                                  assert(light.w > 0 && light.h > 0 && light.alpha > 0 && light.alpha <= 1);
                                  assert(std::isfinite(light.x + light.y + light.angle) && valid(light.color));
                                  if (light.wave)
                                      ++waves;
                                  else
                                      ++lights;
                              });
    assert(lights <= 12 && waves <= 2);
    if (!g.imageLogo)
        assert(fx.trail == -1 && fx.sweep == -1 && fx.pulse == 0);
    if (g.page == Page::Title)
    {
        assert(fx.flash == 0);
        if (g.intro == k_introDuration && g.imageLogo)
        {
            if (g.timer > .22f && g.timer < .44f)
                assert(lights >= 9 && fx.trail > 0);
            if (g.timer > 1.05f && g.timer < 1.1f)
                assert(lights >= 3 && waves == 1);
            if (g.timer > 3.8f && g.timer < 4.1f)
                assert(fx.sweep > 0 && fx.sweep < 1);
        }
    }
    const bool hangar = g.page == Page::MainMenu && g.menuTime >= k_blackStart;
    if (hangar)
    {
        assert(lights == 0 && waves == 0 && fx.flash == 0);
        Hangar::camera(view, g.timer);
        int planes = 0, gear = 0, bays = 0;
        Hangar::draw(
            g.timer, Shape::Player,
            [&](Shape shape, Tint, V p, V size, V rot)
            {
                assert(valid(p) && valid(size) && valid(rot));
                if (shape == Shape::Player || shape == Shape::Gear)
                {
                    assert(p.x == Hangar::k_position.x && rot.y == Hangar::k_yaw);
                    planes += shape == Shape::Player;
                    gear += shape == Shape::Gear;
                }
                if (shape == Shape::Hangar)
                {
                    assert(size.s == 64 && p.y == Hangar::k_position.y + Hangar::k_floor);
                    ++bays;
                }
            },
            [&](V p, V size, V rot, float alpha, V color)
            {
                assert(valid(p) && valid(size) && valid(rot) && valid(color) && alpha > 0 && alpha <= 1);
                ++lights;
            });
        assert(planes == 1 && gear == 1 && bays == 1 && lights <= 12);
    }
    else
    {
        sequence.orient(view, 50);
        assert(view.forward.y > 0);
        sequence.draw(
            view,
            [&](Shape shape, Tint tint, V p, V size, V rot)
            {
                assert(valid(p) && valid(rot) && valid(size) && size.x > 0 && size.y > 0 && size.s > 0);
                if (shape == Shape::Logo)
                {
                    assert(g.imageLogo && g.intro > TitleSequence::k_writeStart);
                    const float aspect = tint == Tint::White ? 3.f : (tint == Tint::Steel ? 436.f / 149 : 480.f / 192);
                    assert(std::abs(size.x / size.y - aspect) < .001f);
                    logo[tint] = view.project(p);
                    const auto upper = view.project(offset(offset(p, view.right, -size.x / 2), view.up, size.y / 2));
                    const auto lower = view.project(offset(offset(p, view.right, size.x / 2), view.up, -size.y / 2));
                    widths[tint] = (lower.x - upper.x) * 960;
                    assert(upper.x > 0 && upper.y > 0 && lower.x < 1 && lower.y < 1);
                    if (g.page == Page::Title && g.intro == k_introDuration)
                    {
                        // 影マスクの余白は4σ。外側の1σを除き、3σまでが開始案内の上に収まることを調べる
                        const float margin = tint == Tint::Dark ? 6 * scale : 0;
                        assert(lower.y * 540 - margin < 380);
                    }
                    if (sequence.menu == 1)
                        assert(lower.x < .54f && lower.y < 219.f / 540);
                }
                count(shape, tint);
            });
    }
    if (!logo.empty())
    {
        assert(logo.size() == 3);
        const auto face = logo.at(Tint::White), edge = logo.at(Tint::Steel), shadow = logo.at(Tint::Dark);
        assert(face.depth < edge.depth && edge.depth < shadow.depth);
        assert(face.x < edge.x && edge.x < shadow.x && face.y < edge.y && edge.y < shadow.y);
        const float dx = 960 * (shadow.x - face.x), dy = 540 * (shadow.y - face.y);
        if (g.intro >= 2.54f && g.intro <= 2.60f)
        {
            assert(dx > 15 * scale && dy > 26 * scale && widths.at(Tint::White) > 475 * scale &&
                   widths.at(Tint::Dark) < 452 * scale);
        }
        if (g.intro >= 3.1f)
        {
            assert(std::abs(face.x - (.5f - .25f * sequence.menu)) < .0001f);
            assert(std::abs(face.y - (.392f - .19f * sequence.menu)) < .0001f);
            assert(std::abs(dx - 5 * scale) < .01f && std::abs(dy - 8 * scale) < .01f);
            assert(std::abs(widths.at(Tint::White) - 432 * scale) < .01f &&
                   std::abs(widths.at(Tint::Dark) - 480 * scale) < .01f);
            assert(std::abs(960 * (edge.x - face.x) - 2 * scale) < .01f &&
                   std::abs(540 * (edge.y - face.y) - 2.5f * scale) < .01f);
        }
    }
    float black = 0;
    int widgets = 0;
    bool start = false, skip = false, prompt = false;
    auto rectangle = [&](float x, float y, float w, float h)
    {
        assert(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= 1 && y + h <= 1);
        ++widgets;
    };
    Interface{}.draw(
        g, [&](float, float, float, float, float, Tint tint) { count(Shape::Line, tint); },
        [&](const MenuElement &e)
        {
            if (e.rgb == 0 && e.count == 4)
                black = e.alpha;
            if (e.text.empty())
                return;
            rectangle(e.points[0].x / 960, e.points[0].y / 540, e.points[1].x / 960, e.points[1].y / 540);
            if (g.imageLogo)
                assert(e.text.find("A F T E R") == std::string_view::npos);
            if (e.text == "作戦開始")
            {
                assert(g.page == Page::MainMenu && g.menuTime >= k_menuStart);
                start = true;
            }
            prompt |= e.text == "PRESS START BUTTON";
            skip |= e.text.find("スキップ") != std::string_view::npos;
        });
    assert(widgets <= 64);
    if (g.intro >= 2.3f)
        assert(logo.size() == (g.imageLogo && !hangar ? 3u : 0u));
    if (g.intro < 1.5f)
        assert(skip && !start);
    assert(prompt == (g.page == Page::Title && g.intro == k_introDuration));
    if (g.intro == k_introDuration)
    {
        assert(!skip);
        assert((counts[{Shape::Player, Tint::White}] == int(sequence.menu > 0)));
        if (g.page == Page::Title)
            assert(!start);
        if (g.page == Page::MainMenu)
        {
            assert(start == (g.menuTime >= k_menuStart));
            assert(black == TitleSequence::blackout(g.menuTime));
            if (g.menuTime >= k_blackStart && g.menuTime <= k_hangarReveal)
                assert(black == 1);
            if (g.menuTime >= k_hangarVisible)
                assert(black == 0);
        }
    }
}
} // namespace

/// @brief カメラの左右端で機首が選択行の右端、前輪が操作案内の上端を越えないことを確認する
static void hangar_clearance()
{
    av::View craft;
    craft.orient(-av::Hangar::k_yaw * av::k_rad, 0, 0, 50);
    const auto nose = av::offset(av::Hangar::k_position, craft.forward, 6);
    auto wheel = av::offset(av::Hangar::k_position, craft.forward, 3.24f);
    wheel.y += av::Hangar::k_floor;
    float closest = 960, farthest = -960;
    for (int i = 0; i < 600; ++i)
    {
        av::View camera;
        av::Hangar::camera(camera, i * .1f);
        assert(camera.project(nose).x * 960 > 375);
        assert(camera.project(wheel).y * 540 < 475);
        // 支柱 02 の手前側と機首が異なる速度で動くことを確認する
        const float separation = (camera.project(nose).x - camera.project({-2.1f, 2.61f, 16.13f}).x) * 960;
        closest = std::min(closest, separation);
        farthest = std::max(farthest, separation);
        // 機体選択では見出しの下端とカードの発光部分の間に収める
        av::Hangar::camera(camera, i * .1f, 1);
        auto tail = av::offset(av::Hangar::k_position, craft.forward, -6);
        tail.y += 1.4f;
        assert(camera.project(tail).y * 540 > 80);
        assert(camera.project(wheel).y * 540 < 295);
        assert(camera.project(nose).x * 960 > 100 && camera.project(tail).x * 960 < 860);
    }
    assert(farthest - closest > 50);
}

/// @brief 入場・取り消し・再入場のカメラと、機体選択から確認に進んだときの連続性を検査する
static void selection_trip(int a_hz, bool a_practice)
{
    using namespace av;
    const float dt = 1.f / a_hz;
    Session s;
    const auto &g = s.g;
    s.page(Page::MainMenu, int(a_practice));
    s.update({}, 3.5f);
    Input ok{}, cancel{}, right{};
    ok.ok = cancel.cancel = right.right = true;
    const auto camera = [&]()
    {
        View view;
        Hangar::camera(view, g.timer, g.selection_progress());
        return view;
    };
    const auto move = [&](bool a_forward)
    {
        int steps = 0;
        while (g.hangarRemaining > 0)
        {
            const auto before = camera();
            const float progress = g.selection_progress();
            bool hasMenu = false, hasStats = false;
            Interface{}.draw(
                g, [](float, float, float, float, float, Tint) {},
                [&](const MenuElement &e)
                {
                    assert(e.alpha >= 0 && e.alpha <= 1);
                    hasMenu |= e.text == "作戦開始";
                    hasStats |= e.text == "耐久値";
                });
            assert(hasMenu == (progress < .23f) && hasStats == (progress > .68f));
            s.update(ok, dt);
            const auto after = camera();
            assert(g.page == (a_forward ? Page::Select : Page::MainMenu));
            assert(std::abs(after.eye.x - before.eye.x) < 18 * dt);
            assert(std::abs(after.yaw - before.yaw) < 1.5f * dt);
            ++steps;
            assert(steps <= a_hz * 2);
        }
        assert(std::abs(steps * dt - k_hangarDuration) < .001f);
    };
    s.update(ok, 0);
    assert(g.timer == 3.5f && g.selection_progress() == 0 && g.practice == a_practice);
    s.update({}, .45f);
    const auto middle = camera();
    s.update(cancel, 0);
    assert(std::abs(camera().eye.x - middle.eye.x) < .0001f);
    s.update({}, .46f);
    assert(g.page == Page::MainMenu && g.cursor == int(a_practice) && g.hangarRemaining == 0);
    s.update(ok, dt);
    move(true);
    s.update(right, dt);
    s.update(right, dt);
    const float time = g.timer;
    s.update(ok, dt);
    assert(g.page == Page::Confirm && g.timer > time && g.selection_progress() == 1 && g.craft == 2);
    s.update(cancel, dt);
    assert(g.page == Page::Select && g.cursor == 2 && g.selection_progress() == 1);
    s.update(cancel, dt);
    move(false);
    assert(g.cursor == int(a_practice) && g.craft == 2 && g.selection_progress() == 0);
    s.update(ok, dt);
    assert(g.cursor == 2 && g.craft == 2);
}

/// @brief 更新頻度、決定とキャンセル、演出中の入力遮断、復帰時の再生抑止を確認する
/// @brief レンズが上甲板を横切る瞬間に開口内にあることと、機体の接地と射出を確認する
void check_sortie()
{
    using namespace av;
    View initial;
    Hangar::camera(initial, 4.6f, 1);
    for (int i = 0; i <= 1500; ++i)
    {
        const Sortie pose(i / 60.f);
        View view;
        const float fov = pose.camera(view, 4.6f, 0);
        const auto d = offset(view.eye, initial.eye, -1);
        if (i == 0)
        {
            assert(dot(d, d) < .0001f && std::abs(view.yaw - initial.yaw) < .0001f);
            const auto distance = offset(pose.position(), Hangar::k_position, -1);
            assert(dot(distance, distance) < .00001f);
        }
        const auto point = view.project(pose.position());
        assert(fov > 30 && fov < 90 && point.x > .25f && point.x < .85f && point.y > .2f && point.y < .85f);
        const auto local = offset(view.eye, Sortie::bay(0, 0, 0), -1);
        if (local.y > 7.16f && local.y < 8.1f)
        {
            const float x = .8f * local.x + .6f * local.s, z = -.6f * local.x + .8f * local.s;
            assert(x > 6.26f && x < 23.16f && z > -17.46f && z < -.54f);
        }
        if (pose.lift > 0 && pose.lift < 8)
            assert(pose.along > 14.69f && pose.along < 14.71f && pose.across == -9);
        int gears = 0, deck = 0, jet = 0, lights = 0;
        pose.draw(
            Shape::Player,
            [&](Shape type, Tint, V p, V size, V)
            {
                if (type == Shape::Rolling || type == Shape::Gear)
                    ++gears;
                if (type == Shape::FlightDeck)
                    ++deck;
                if (type == Shape::Player)
                    ++jet;
                assert(std::isfinite(p.x + p.y + p.s) && size.x > 0 && size.y > 0 && size.s > 0);
            },
            [&](V, V, V, float, V) { ++lights; });
        assert(lights <= 12);
        assert(jet == 1 && deck == 1 && gears == (pose.air < .94f ? 1 : 0));
    }
}
/// @brief 射出の最後と操作開始時でカメラ、自機、射出速度が一致することを確認する
static void check_handoff(int stage, int hz)
{
    using namespace av;
    Session s;
    s.g.practice = stage == 2;
    s.stage(stage);
    const DeckFrame deck{stage};
    const Sortie pose(k_sortieEnd);
    const auto &flight = s.flight.view;
    View view;
    float fov = pose.camera(view, 0, 1);
    deck.camera(view, fov, pose, flight, s.g.fov);
    const auto closePosition = [](V a, V b)
    {
        const auto d = offset(a, b, -1);
        assert(dot(d, d) < .000001f);
    };
    const auto p = deck.point(pose.position());
    closePosition(p, absolute(stage, {}));
    closePosition(view.eye, flight.eye);
    closePosition(view.forward, flight.forward);
    closePosition(view.up, flight.up);
    closePosition(deck.angles(pose.attitude(flight)), {flight.pitch / k_rad, -flight.yaw / k_rad, 0});
    assert(std::abs(fov - s.g.fov) < .0001f);
    const float dt = 1.f / hz;
    const Sortie before(k_sortieEnd - dt);
    const auto prev = deck.point(before.position());
    assert(std::abs((p.s - prev.s) * hz - s.g.speed) < 1.f);
    float oldFov = before.camera(view, 0, 1);
    deck.camera(view, oldFov, before, flight, s.g.fov);
    assert(std::abs(view.project(prev).y - flight.project(p).y) < .002f);
    s.g.timer = k_sortieEnd - dt;
    s.update({}, dt);
    assert(s.g.page == Page::Fly && s.g.s == 0 && s.g.hud_opacity() == 0);
    for (int i = 0; i < hz; ++i)
    {
        const float opacity = s.g.hud_opacity();
        s.update({}, dt);
        assert(s.g.hud_opacity() >= opacity);
    }
    assert(s.g.hud_opacity() == 1);
}

int main()
{
    for (int stage : {1, 2})
        for (int hz : {30, 60, 120})
            check_handoff(stage, hz);
    check_sortie();
    hangar_clearance();
    for (bool practice : {false, true})
        for (int hz : {30, 60, 120})
            selection_trip(hz, practice);
    for (bool image : {false, true})
        for (int hz : {30, 60, 120})
        {
            Session s;
            s.g.imageLogo = image;
            s.start_intro();
            float dt = 1.f / hz;
            Input input{};
            input.cancel = input.down = true;
            for (int i = 0; i < hz * 9 / 2; ++i)
            {
                assert(s.g.intro < k_introDuration);
                draw_title(s.g);
                s.update(input, dt);
                assert(s.g.page == Page::Title && s.g.cursor == 0 && s.g.timer == 0);
            }
            assert(s.g.intro == k_introDuration);
            for (int i = 0; i < hz * 8; ++i)
            {
                draw_title(s.g);
                s.update({}, dt);
            }
            input = {};
            input.ok = true;
            s.update(input, dt);
            assert(s.g.page == Page::MainMenu && s.g.menuTime == 0);
            for (int i = 0; i <= hz * 2; ++i)
            {
                draw_title(s.g);
                Input repeat{};
                repeat.ok = repeat.down = repeat.cancel = s.g.menuTime < k_menuDuration;
                s.update(repeat, dt);
                assert(s.g.page == Page::MainMenu && s.g.cursor == 0);
            }
            assert(s.g.menuTime == k_menuDuration);
            s.update(input, dt);
            assert(s.g.page == Page::Select);
            input = {};
            input.cancel = true;
            s.update(input, dt);
            assert(s.g.page == Page::MainMenu && s.g.menuTime == k_menuDuration);
            draw_title(s.g);
            s.update(input, dt);
            assert(s.g.page == Page::Title && s.g.intro == k_introDuration);
            s.start_intro();
            s.g.intro = k_introDuration - dt / 2;
            input.ok = true;
            s.update(input, dt);
            assert(s.g.page == Page::Title && s.g.intro == k_introDuration);
            assert(s.g.imageLogo == image);
            draw_title(s.g);
        }
}
