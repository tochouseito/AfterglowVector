#pragma once

#include "TitleSequence.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <string_view>

namespace av
{
struct MenuPoint
{
    float x, y;
};

/// @brief 全画面共通の描画指示。座標は 960×540 基準で色は sRGB
struct MenuElement
{
    unsigned rgb;
    float alpha;
    std::array<MenuPoint, 16> points{};
    int count{};
    float thickness{};
    std::string_view text{};
};

struct ArcadePalette
{
    static constexpr unsigned k_ink = 0x071335;
    static constexpr unsigned k_cyan = 0x2bfaff;
    static constexpr unsigned k_amber = 0xffae15;
    static constexpr unsigned k_white = 0xffffff;
    static constexpr unsigned k_red = 0xff505c;
    static constexpr unsigned k_pale = 0x99eaff;
};

/// @brief ロゴの傾きに合わせたパネルと航法記号を、背景の機体を避けて左側に配置する
template <class Submit> struct ArcadeMenu : ArcadePalette
{
    const Game &game;
    Submit &submit;
    float opacity{1};

    /// @brief 2点なら線分、それ以外は閉じたパスとして提出する
    void path(unsigned color, float alpha, std::initializer_list<MenuPoint> points, float width = 0) const
    {
        if (alpha <= 0)
            return;
        MenuElement e{color, alpha * opacity};
        for (const auto p : points)
            e.points.at(e.count++) = p;
        e.thickness = width;
        submit(e);
    }

    /// @brief 右上がりの端を持つ帯を共通の傾きで重ねる
    void band(float x, float y, float w, float h, unsigned color, float alpha = 1) const
    {
        const float dx = h * .38f;
        path(color, alpha, {{x + dx, y}, {x + w + dx, y}, {x + w, y + h}, {x, y + h}});
    }

    /// @brief 強調する文字にだけ横と縦の細い重ね描きを足す。説明文は通常のウェイトを保つ
    void caption(float x, float y, float w, std::string_view text, unsigned color, bool bold = false,
                 float height = 34) const
    {
        MenuElement e{color, opacity};
        e.text = text;
        e.points[1] = {w, height};
        e.points[0] = {x, y};
        submit(e);
        if (bold)
        {
            e.points[0] = {x + 1, y};
            submit(e);
            e.points[0] = {x + .5f, y + .85f};
            submit(e);
        }
    }

    /// @brief 機体、山稜、スライダー、表彰台、電源を同じ大きさで描く
    void icon(int index, float x, float y, unsigned color) const
    {
        const auto line = [&](float a, float b, float c, float d, float width = 2.f)
        { path(color, 1, {{x + a, y + b}, {x + c, y + d}}, width); };
        switch (index)
        {
        case 0:
            path(color, 1,
                 {{x, y - 13},
                  {x + 3, y - 3},
                  {x + 12, y + 4},
                  {x + 12, y + 6},
                  {x + 3, y + 3},
                  {x + 2, y + 7},
                  {x + 5, y + 10},
                  {x + 5, y + 12},
                  {x, y + 10},
                  {x - 5, y + 12},
                  {x - 5, y + 10},
                  {x - 2, y + 7},
                  {x - 3, y + 3},
                  {x - 12, y + 6},
                  {x - 12, y + 4},
                  {x - 3, y - 3}});
            break;
        case 1:
            line(-12, 8, -2, -9, 2.8f);
            line(-2, -9, 8, 8, 2.8f);
            line(2, -2, 6, -6);
            line(6, -6, 13, 8);
            line(-12, 8, 13, 8);
            line(-6, -1, 2, -1);
            break;
        case 2:
            for (int i = 0; i < 3; ++i)
            {
                const float v = (i - 1) * 8.f, u = i == 1 ? 5.f : -4.f;
                line(-11, v, 11, v);
                line(u, v - 3, u, v + 3, 4);
            }
            break;
        case 3:
            line(-8, 8, -8, -2, 6);
            line(0, 8, 0, -10, 6);
            line(8, 8, 8, 1, 6);
            break;
        case k_debugMenu:
            for (float d : {-1.f, 1.f})
            {
                line(5 * d, -10, 11 * d, -10);
                line(11 * d, -10, 11 * d, -4);
                line(5 * d, 10, 11 * d, 10);
                line(11 * d, 10, 11 * d, 4);
            }
            line(-5, 0, 5, 0);
            line(0, -5, 0, 5);
            break;
        default:
            for (int i = 0; i < 14; ++i)
            {
                const float a = (i * 21 - 57) * k_rad, b = a + 21 * k_rad;
                line(10 * std::cos(a), 10 * std::sin(a), 10 * std::cos(b), 10 * std::sin(b), 2.6f);
            }
            line(0, -12, 0, 1, 3);
        }
    }

    /// @brief 高さに依存せず角を切り、上端と下端を揃えて数値を配置できる台紙を描く
    void plate(float x, float y, float w, float h, unsigned color = k_ink, float alpha = .92f) const
    {
        const float cut = std::min(11.f, h * .38f);
        path(color, alpha,
             {{x + cut, y}, {x + w, y}, {x + w, y + h - cut}, {x + w - cut, y + h}, {x, y + h}, {x, y + cut}});
    }

    /// @brief 計器の空き領域を残し、値がゼロのときは塗りを提出しない
    void meter(float x, float y, float w, float h, float fraction, unsigned color = k_cyan, bool ticks = false) const
    {
        const float len = w - h * .38f;
        band(x, y, len, h, 0x243f68);
        const float filled = std::clamp(fraction, 0.f, 1.f) * len;
        if (filled > 0)
        {
            band(x, y, filled, h, color);
            band(x + h * .19f, y, filled, h * .5f, k_white, .3f);
        }
        if (ticks)
            for (int i = 1; i < 10; ++i)
                band(x + len * i * .1f, y, 1.5f, h, k_ink, .88f);
    }

    /// @brief 選択行は色に加え、前に出るシルエットと矢印で区別する
    void button(float x, float y, float w, bool on, int symbol = -1) const
    {
        const float beat = .5f + .5f * std::sin(game.timer * 4.1f);
        if (on)
        {
            // 半透明の輪郭を外へ広げ、雲の上では濃紺の外枠を残す
            for (int i = 10; i >= 1; --i)
            {
                const float d = i + 2.f;
                band(x - d * 1.38f, y - d, w + 2 * d, 39 + 2 * d, k_cyan, (.16f + .12f * beat) * (11 - i) / 10);
            }
        }
        band(x - 1, y + 3, w + 2, 40, k_ink, .52f);
        band(x - 2.76f, y - 2, w + 4, 43, on ? k_ink : 0x2e62a0, on ? 1.f : .8f);
        band(x, y, w, 39, on ? k_cyan : 0x081942, on ? 1.f : .91f);
        band(x + 7.6f, y, w, 19, 0xc9ffff, on ? .33f : .045f);
        band(x + .76f, y + 37, w, 2, on ? 0x028fef : 0x1775ae);
        if (symbol >= 0)
        {
            band(x, y, 49, 39, on ? k_ink : 0x10295a);
            band(x + 48, y, 2, 39, on ? k_white : 0x4ddffe, on ? .95f : .6f);
            icon(symbol, x + 31, y + 19, on ? k_amber : 0x75eaff);
        }
        if (on)
        {
            const float a = x - 21 + beat * 4, b = y + 19.5f;
            for (int i = 0; i < 2; ++i)
            {
                const float d = i ? 0.f : 3.f;
                path(i ? k_amber : k_ink, 1,
                     {{a - d, b - 12 - d},
                      {a + 9, b - 12 - d},
                      {a + 23 + d, b},
                      {a + 9, b + 12 + d},
                      {a - d, b + 12 + d},
                      {a + 12 - d, b}});
            }
            for (int i = 0; i < 3; ++i)
                band(x + w - 38 + i * 13, y, 8, 39, i == 2 ? k_amber : k_ink, i == 0 ? .48f : 1.f);
            const float travel = std::fmod(game.timer * .55f, 1.f);
            // 白い光の芯と両端の細い光芒が上辺を一度ずつ走る
            const float lead = x + 32 + travel * (w - 45);
            const float shine = std::sin(travel * 180 * k_rad);
            path(k_white, 1, {{x + 15, y}, {x + w + 14, y}}, 1.5f);
            for (int i = 0; i < 5; ++i)
            {
                const float r = 32.f - 5 * i;
                path(k_cyan, .19f * shine, {{lead - r, y}, {lead + r, y}}, 13.f - 2 * i);
            }
            path(k_white, shine, {{lead - 44, y}, {lead, y - 2.4f}, {lead + 44, y}, {lead, y + 2.4f}});
            path(k_white, shine, {{lead - 1.8f, y}, {lead + 3, y - 10}, {lead + 1.8f, y}, {lead - 3, y + 10}});
        }
        else
        {
            band(x + w - 14, y, 4, 39, 0x3285b1, .68f);
            band(x + w - 6, y, 6, 39, 0x69e5ff, .82f);
        }
    }

    /// @brief 文字と選択パネルはほかのページでも同じ陰影と発光を使う
    void row(int index, float x, float y, bool on) const
    {
        constexpr const char *k_names[]{"作戦開始", "大渓谷練習", "設定", "ランキング", "ステージ選択", "終了"};
        button(x, y, on ? 293.f : 265.f, on, index);
        caption(x + 70, y + 2, 150, k_names[index], on ? k_ink : k_white, true);
        if (index == k_menuCount - 1)
            caption(x + 162, y + 2, 78, "Alt+F4", on ? k_ink : 0xaad5f3);
    }

    /// @brief 操作案内の位置を全画面で揃える
    void footer() const
    {
        path(k_ink, .94f, {{0, 482}, {960, 482}, {960, 540}, {0, 540}});
        band(19, 499, 5, 24, k_amber);
        band(28, 499, 3, 24, k_cyan);
        path(k_cyan, .95f, {{0, 482}, {960, 482}}, 2);
    }

    /// @brief 底辺に説明と操作ガイドを集約し、タイトルからの移動が終わるまで待つ
    void draw() const
    {
        const int cursor = game.page == Page::Select ? int(game.practice) : game.cursor;
        for (int i = 0; i < k_menuCount; ++i)
        {
            const float start = k_menuStart + i * .05f;
            if (game.menuTime < start)
                return;
            const float slide = 26 * (1 - TitleSequence::ease(game.menuTime, start, start + .24f));
            row(i, 40.f + (cursor == i ? 12 : 0) - slide, 166 + i * 47.f, cursor == i);
        }
        if (game.menuTime < k_menuDuration)
            return;

        constexpr const char *k_tips[]{"救援航空隊を先導し、５つの戦場を飛び抜けろ。",
                                       "大渓谷を単独飛行。練習のスコアは記録されません。",
                                       "画面と操縦の設定を変更します。",
                                       "航路ごとのハイスコアを確認します。",
                                       "DEBUG    /    全７ステージから選んで単独出撃。",
                                       "Alt+F4 またはウィンドウの × で終了します。"};
        footer();
        const bool notice = game.noticeTime > 0 && !game.notice.empty();
        caption(48, 493, 536, notice ? game.notice : k_tips[std::clamp(cursor, 0, k_menuCount - 1)], k_white);
        path(0x103677, 1, {{613, 482}, {960, 482}, {960, 540}, {591, 540}});
        band(591, 482, 3, 58, k_cyan);
        path(k_cyan, .95f, {{0, 482}, {960, 482}}, 2);
        caption(game.pad ? 614.f : 641.f, 493, 86, game.pad ? "十字キー" : "↑ ↓", k_cyan);
        caption(699, 493, 50, "選択", k_white);
        caption(game.pad ? 786.f : 755.f, 493, 60, game.pad ? "A" : "Enter", k_amber);
        caption(812, 493, 49, "決定", k_white);
        caption(game.pad ? 881.f : 863.f, 493, 39, game.pad ? "B" : "Esc", k_amber);
        caption(905, 493, 50, "戻る", k_white);
    }
};
} // namespace av
