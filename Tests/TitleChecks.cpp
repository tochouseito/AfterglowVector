#ifdef NDEBUG
#undef NDEBUG
#endif

#include "../Assets/Source/Native/Interface.h"
#include "../Assets/Source/Native/Session.h"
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
    TitleSequence{g.intro, g.timer, g.imageLogo}.orient(view, 50);
    assert(view.forward.y > 0);
    TitleSequence{g.intro, g.timer, g.imageLogo}.draw(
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
                assert(upper.x > 0 && upper.y > 0 && lower.x < (tint == Tint::White ? .52f : .54f));
                assert(lower.y < 219.f / 540);
            }
            count(shape, tint);
        });
    if (!logo.empty())
    {
        assert(logo.size() == 3);
        const auto face = logo.at(Tint::White), edge = logo.at(Tint::Steel), shadow = logo.at(Tint::Dark);
        assert(face.depth < edge.depth && edge.depth < shadow.depth);
        assert(face.x < edge.x && edge.x < shadow.x && face.y < edge.y && edge.y < shadow.y);
        const float dx = 960 * (shadow.x - face.x), dy = 540 * (shadow.y - face.y);
        if (g.intro >= 2.54f && g.intro <= 2.60f)
        {
            assert(dx > 15 && dy > 26 && widths.at(Tint::White) > 475 && widths.at(Tint::Dark) < 452);
        }
        if (g.intro >= 3.1f)
        {
            assert(std::abs(dx - 5) < .01f && std::abs(dy - 8) < .01f);
            assert(std::abs(widths.at(Tint::White) - 432) < .01f && std::abs(widths.at(Tint::Dark) - 480) < .01f);
            assert(std::abs(960 * (edge.x - face.x) - 2) < .01f && std::abs(540 * (edge.y - face.y) - 2.5f) < .01f);
        }
    }
    int widgets = 0;
    bool start = false, skip = false;
    auto rectangle = [&](float x, float y, float w, float h)
    {
        assert(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= 1 && y + h <= 1);
        ++widgets;
    };
    Interface{}.draw(
        g,
        [&](float x, float y, float w, float h, std::string_view text)
        {
            rectangle(x, y, w, h);
            if (g.imageLogo)
                assert(text.find("A F T E R") == std::string_view::npos);
            start |= text == "作戦開始";
            skip |= text.find("スキップ") != std::string_view::npos;
        },
        [&](float x, float y, float w, float h, float) { rectangle(x, y, w, h); },
        [&](float, float, float, float, float, Tint tint) { count(Shape::Line, tint); });
    assert(widgets <= 64);
    if (g.intro >= 2.3f)
        assert(logo.size() == (g.imageLogo ? 3u : 0u));
    if (g.intro < 1.5f)
        assert(skip && !start);
    if (g.intro == k_introDuration)
    {
        assert(!skip && start);
        assert((counts[{Shape::Player, Tint::White}] == 1));
    }
}
} // namespace

/// @brief 更新頻度、決定とキャンセル、演出中の入力遮断、復帰時の再生抑止を確認する
int main()
{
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
            assert(s.g.page == Page::Select);
            input = {};
            input.cancel = true;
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
