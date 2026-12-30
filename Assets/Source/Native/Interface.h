#pragma once

#include "ArcadeMenu.h"
#include "Course.h"
#include "GameTypes.h"
#include "TitleSequence.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

namespace av
{
/// @brief 入力や進行状態を変更せず、現在のゲーム画面を CueEngine の UI と線分へ投影する
class Interface final
{
    /// @brief UI の固定キャンバスに合わせた座標系で描き、提出時に正規化する
    template <class Line, class Menu> struct Canvas final
    {
        const Game &game;
        Line &line;
        using Skin = ArcadeMenu<Menu>;
        Skin ui;
        static constexpr auto k_ink = Skin::k_ink, k_cyan = Skin::k_cyan, k_amber = Skin::k_amber,
                              k_white = Skin::k_white, k_pale = Skin::k_pale, k_red = Skin::k_red;

        /// @brief 連番や得点をゼロ埋め表示する
        static std::string digits(int a_value, int a_width = 0)
        {
            auto value = std::to_string(std::max(0, a_value));
            if (static_cast<int>(value.size()) < a_width)
                value.insert(0, static_cast<std::size_t>(a_width) - value.size(), '0');
            return value;
        }

        /// @brief 残り秒数や割合を小数1桁で示す
        static std::string tenth(float a_value)
        {
            const auto tenths = static_cast<int>(std::round(std::max(a_value, 0.0f) * 10.0f));
            return digits(tenths / 10) + "." + digits(tenths % 10);
        }

        /// @brief ステージ番号と日本語名を併記する
        std::string stage() const
        {
            return digits(game.stage, 2) + "   " + k_stage[game.stage];
        }

        /// @brief 背景が動く画面では短い案内も濃紺の帯に載せる
        void text(float x, float y, float w, std::string_view value, float h = 30.f, unsigned color = k_white,
                  bool bold = false) const
        {
            ui.plate(x, y, w, h);
            ui.band(x + 5, y + h * .2f, 2, h * .6f, color == k_white ? k_cyan : color);
            ui.caption(x + 18, y, w - 22, value, color, bold, h);
        }

        /// @brief 時間経過や航路の進行度を示す
        void strip(float x, float y, float w, float h, float value = 1.f) const
        {
            ui.meter(x, y, w, h, value);
        }

        /// @brief 線幅だけは画面高に対する割合にそろえる
        void stroke(float a_x0, float a_y0, float a_x1, float a_y1, float a_width, Tint a_tint) const
        {
            line(a_x0 / 960.0f, a_y0 / 540.0f, a_x1 / 960.0f, a_y1 / 540.0f, a_width / 540.0f, a_tint);
        }

        /// @brief 発光するタブと右側の説明欄を同じ斜線でつなぐ
        void header(std::string_view title, std::string_view subtitle) const
        {
            ui.band(34, 28, 874, 48, k_ink, .96f);
            ui.band(34, 28, 308, 48, k_cyan);
            ui.band(43, 28, 308, 24, k_white, .28f);
            for (int i = 0; i < 3; ++i)
                ui.band(311 + i * 13.f, 28, 8, 48, i == 2 ? k_amber : k_ink);
            ui.caption(62, 34, 246, title, k_ink, true);
            ui.caption(378, 34, 524, subtitle, k_white);
            ui.band(34, 75, 874, 2, k_cyan);
        }

        /// @brief 画面下の操作案内は入力機器と一緒に切り替える
        void hint(std::string_view keys, std::string_view pad) const
        {
            ui.footer();
            ui.caption(48, 493, 870, game.pad ? pad : keys, k_white);
            for (int i = 0; i < 3; ++i)
                ui.band(905 + i * 11.f, 499, 6, 24, i == 2 ? k_amber : k_cyan, .9f - i * .2f);
        }

        /// @brief 斜めの右端と発光するカーソルを全選択肢で共有する
        void option(int index, float x, float y, float w, std::string_view caption) const
        {
            const bool on = game.cursor == index;
            ui.button(x, y, w - 15, on);
            ui.caption(x + 26, y + 2, w - 74, caption, on ? k_ink : k_white, true);
        }

        /// @brief 字形を16マス内の直線で組み、プレイ時と同じシアンの翼端を持つロゴにする
        void insignia(float progress = 1, float sweep = -1, float large = 0) const
        {
            struct Stroke
            {
                int x, y, endX, endY;
            };
            constexpr Stroke k_logo[] = {// 残
                                         {0, 2, 6, 2},
                                         {3, 2, 0, 9},
                                         {2, 6, 6, 6},
                                         {6, 6, 4, 12},
                                         {4, 12, 0, 16},
                                         {1, 8, 4, 10},
                                         {7, 5, 16, 3},
                                         {7, 8, 16, 6},
                                         {6, 11, 16, 9},
                                         {9, 0, 12, 13},
                                         {12, 13, 15, 16},
                                         {15, 16, 16, 13},
                                         {12, 0, 14, 2},
                                         {15, 10, 10, 14},
                                         {10, 14, 6, 16},
                                         // 光
                                         {22, 2, 25, 6},
                                         {29, 0, 29, 8},
                                         {35, 2, 32, 6},
                                         {21, 8, 37, 8},
                                         {26, 8, 25, 13},
                                         {25, 13, 21, 16},
                                         {31, 8, 31, 16},
                                         {31, 16, 37, 16},
                                         {37, 16, 37, 13},
                                         // 航
                                         {46, 0, 45, 3},
                                         {43, 3, 48, 3},
                                         {43, 3, 43, 12},
                                         {43, 12, 42, 16},
                                         {48, 3, 48, 16},
                                         {48, 16, 46, 16},
                                         {45, 5, 46, 7},
                                         {42, 9, 49, 8},
                                         {45, 10, 46, 13},
                                         {53, 0, 54, 3},
                                         {49, 4, 58, 4},
                                         {49, 16, 51, 12},
                                         {51, 12, 51, 7},
                                         {51, 7, 55, 7},
                                         {55, 7, 55, 16},
                                         {55, 16, 58, 16},
                                         {58, 16, 58, 13},
                                         // 路
                                         {63, 1, 69, 1},
                                         {69, 1, 69, 6},
                                         {69, 6, 63, 6},
                                         {63, 6, 63, 1},
                                         {66, 6, 66, 15},
                                         {66, 10, 69, 10},
                                         {63, 9, 63, 16},
                                         {63, 16, 69, 14},
                                         {73, 0, 70, 5},
                                         {72, 2, 78, 2},
                                         {78, 2, 75, 7},
                                         {75, 7, 69, 10},
                                         {72, 4, 79, 10},
                                         {71, 10, 78, 10},
                                         {78, 10, 78, 16},
                                         {78, 16, 71, 16},
                                         {71, 16, 71, 10}};
            const float count = static_cast<float>(sizeof(k_logo) / sizeof(Stroke));
            const float unit = 3.85f * (1 + large);
            const float ox = 65 + 111 * large, oy = 68 + 80 * large;
            float written = progress * count;
            for (const auto &segment : k_logo)
            {
                if (written <= 0)
                    break;
                const float u = std::min(1.f, written);
                float x = segment.x + (segment.endX - segment.x) * u;
                float y = segment.y + (segment.endY - segment.y) * u;
                const bool shine = sweep >= 0 && std::abs(segment.x - sweep) < 1.4f;
                const auto color = segment.x < 20 || u < 1.f || shine ? Tint::White : Tint::Cyan;
                stroke(ox + segment.x * unit, oy + segment.y * unit, ox + x * unit, oy + y * unit,
                       (shine ? 4.25f : 3.5f) * (1 + large), color);
                if (u < 1.f)
                    stroke(ox - 2 + x * unit, oy + y * unit, ox + 2 + x * unit, oy + y * unit, 6, Tint::Gold);
                written -= 1;
            }
        }

        /// @brief 公開版でも立体ロゴと同じ軌道で線画を移動する
        void fallback_logo() const
        {
            if (game.imageLogo)
                return;
            const float large = 1 - TitleSequence::from(game).menu;
            const float shine = std::fmod(game.timer + 4.8f, 6.f);
            const float sweep = shine < 1.f ? shine * 88 : -1.f;
            insignia(TitleSequence::ease(game.intro, TitleSequence::k_writeStart, 3.20f), sweep, large);
            const float underline = TitleSequence::ease(game.intro, 2.24f, 3.33f);
            if (underline > .01f)
                strip(64 + 110 * large, 148 + 137 * large, 306 * (1 + large) * underline, 3);
            if (game.page == Page::Credits && game.menuTime >= k_menuDuration)
                text(64, 154, 306, "A F T E R G L O W    V E C T O R", 34);
        }

        /// @brief 開始できる時だけ案内を出し、左右の矢印をゆっくり寄せる
        void title() const
        {
            fallback_logo();
            if (game.intro < k_introDuration)
            {
                if (game.intro < 1.62f || game.intro > 1.97f)
                    text(722, 478, 190, game.pad ? "A    スキップ" : "Enter   スキップ", 32);
                return;
            }

            ui.button(337, 380, 272, true);
            ui.caption(362, 382, 216, "PRESS START BUTTON", k_ink, true);
        }

        inline static constexpr const char *k_types[] = {"高速型", "標準型", "重装甲型"};
        /// @brief 空域と機体を同じ画面で選び、出撃前に単独プレイの条件を示す
        void stage_select() const
        {
            header("ステージ選択   /   DEBUG", "単独プレイ    ・    ランキング登録なし");
            for (int i = 0; i < 7; ++i)
            {
                const bool on = game.cursor == i;
                const float x = on ? 60.f : 48.f, y = 103 + 51.f * i;
                const auto color = on ? k_ink : k_white;
                ui.button(x, y, on ? 327.f : 310.f, on);
                ui.caption(x + 23, y + 2, 34, digits(i + 1, 2), on ? k_ink : k_cyan, on);
                ui.band(x + 61, y + 8, 2, 23, on ? k_ink : k_cyan);
                ui.caption(x + 79, y + 2, 151, k_stage[i + 1], color, true);
                ui.caption(x + 212, y + 2, 80, tenth(k_length[i + 1] / 1000) + " km", on ? k_ink : k_pale);
            }
            constexpr const char *k_objectives[] = {"爆撃機を10秒以内に迎撃",     "敵編隊３機を６秒以内に撃墜",
                                                    "エース機を12秒以内に撃墜",   "輸送機を10秒間護衛",
                                                    "施設２か所を12秒以内に破壊", "1,500 m を無接触で突破",
                                                    "爆撃機を迎撃し、環塔を破壊"};
            ui.plate(448, 354, 464, 96, k_ink, .94f);
            ui.band(448, 354, 103, 44, k_cyan);
            ui.caption(471, 359, 74, "機体", k_ink, true);
            ui.caption(582, 359, 310,
                       std::string("◀    ") + k_craft[game.craft] + "    /    " + k_types[game.craft] + "    ▶",
                       k_white, true);
            ui.band(448, 398, 464, 2, k_cyan);
            ui.caption(471, 406, 97, "目標", k_amber, true);
            ui.caption(573, 406, 332, k_objectives[game.cursor], k_white);
            hint("↑ ↓   ステージ      ← →   機体      Enter   出撃      Esc   戻る",
                 "十字キー上下   ステージ      左右   機体      A   出撃      B   戻る");
        }

        /// @brief 機体選択と発艦前の最終確認は同じ能力表を共有する
        void select_craft() const
        {
            const bool confirm = game.page == Page::Confirm;
            header(game.practice ? "大渓谷練習   /   機体選択" : "作戦開始   /   機体選択",
                   confirm ? "この機体で出撃しますか？" : "飛行中の機体変更はできません");
            for (int i = 0; i < 3; ++i)
            {
                const float x = 65 + i * 290.0f;
                const int lateral = 24 - 3 * i;
                const bool on = i == game.craft;
                const float top = 310 + 12 * (1 - ui.opacity);
                ui.plate(x, top + 15, 250, 145, on ? 0x103263 : k_ink, .98f);
                ui.button(x, top, 235, on);
                ui.caption(x + 21, top + 2, 186, std::string(k_craft[i]) + "  /  " + k_types[i], on ? k_ink : k_white,
                           true);
                const auto stat = [&](float y, std::string_view name, std::string_view value, float ratio)
                {
                    ui.caption(x + 14, y, 110, name, k_pale, false, 30);
                    ui.caption(x + 134, y, 106, value, k_white, false, 30);
                    ui.meter(x + 13, y + 29, 222, 6, ratio, on ? k_amber : k_cyan, true);
                };
                stat(top + 40, "最高速", digits(static_cast<int>(k_top[i])) + " m/s", k_top[i] / 145);
                stat(top + 79, "横移動", digits(lateral) + " m/s", lateral / 24.f);
                stat(top + 118, "耐久値", digits(k_armor[i]), k_armor[i] / 160.f);
            }
            if (confirm)
                hint("Enter   出撃     /     Esc   機体を選び直す", "A   出撃     /     B   機体を選び直す");
            else
                hint("← →   機体変更     /     Enter   決定     /     Esc   戻る",
                     "十字キー左右   機体変更     /     A   決定     /     B   戻る");
        }

        /// @brief 設定は未適用値がわかるよう、選択行と値を一体に強調する
        void settings() const
        {
            if (game.confirming)
            {
                if (game.changingSize)
                {
                    text(170, 202, 620, "画面上部の確認で Enter を押すと解像度を保存します", 46);
                    text(170, 250, 620, "Esc で取消   /   反映の確認まで最大16秒お待ちください", 40);
                    return;
                }
                text(210, 184, 540, "この画面設定を保存しますか？", 49, k_cyan, true);
                const auto left = 15.0f - game.timer;
                strip(210, 233, 540, 5, left / 15.0f);
                text(210, 242, 540, "自動で元の設定に戻るまで    " + tenth(left) + "s", 45);
                hint("Enter   保存     /     Esc   元に戻す", "A   保存     /     B   元に戻す");
                return;
            }
            const bool notice = game.noticeTime > 0 && !game.notice.empty() && game.previous == Page::MainMenu;
            header("設定   /   OPTIONS", notice ? game.notice : "左右で変更し、「適用」で保存");
            constexpr const char *k_names[] = {"解像度", "描画品質", "垂直同期", "上下反転", "画面の揺れ", "画面回転"};
            constexpr const char *k_resolution[] = {"1920 x 1080", "1280 x 720", "2560 x 1440"};
            constexpr const char *k_quality[] = {"低", "標準", "高"};
            constexpr const char *k_shake[] = {"0%", "50%", "100%"};
            const auto &s = game.settings;
            const char *values[] = {k_resolution[s.resolution], k_quality[s.quality], s.vsync ? "ON" : "OFF",
                                    s.invert ? "ON" : "OFF",    k_shake[s.shake],     s.bank ? "ON" : "OFF"};
            for (int i = 0; i < 6; ++i)
            {
                const float y = 94 + i * 46.f;
                const bool on = game.cursor == i;
                ui.button(195, y, 555, on);
                ui.caption(225, y + 2, 215, k_names[i], on ? k_ink : k_white, true);
                ui.plate(468, y + 3, 225, 33, 0x0b2049);
                ui.caption(485, y + 2, 24, "<", on ? k_amber : k_pale);
                ui.caption(523, y + 2, 135, values[i], on ? k_white : k_pale);
                ui.caption(663, y + 2, 26, ">", on ? k_amber : k_pale);
            }
            option(6, 195, 378, 570, "適用");
            option(7, 195, 424, 570, "取り消す");
            hint("↑ ↓   選択     /     ← →   変更     /     Enter   決定     /     Esc   取消",
                 "十字キー上下   選択     /     左右   変更     /     A   決定     /     B   取消");
        }

        /// @brief 中断中の選択と再開時の操作早見表
        void pause() const
        {
            if (game.resume > 0)
            {
                text(382, 209, 196, "再開まで    " + tenth(game.resume) + "s", 38);
                strip(382, 247, 196, 4, game.resume);
                return;
            }
            header("中断中   /   PAUSE", stage());
            option(0, 88, 154, 264, "再開");
            option(1, 88, 200, 264, "設定");
            option(2, 88, 246, 264, game.debugPlay ? "ステージ選択へ" : "タイトルへ戻る");
            if (game.single_stage())
                option(3, 88, 292, 264, game.debugPlay ? "この面をやり直す" : "大渓谷をやり直す");
            ui.plate(467, 108, 410, 275);
            ui.band(467, 108, 395, 39, k_cyan);
            ui.caption(492, 110, 300, "操縦ガイド", k_ink, true);
            constexpr const char *k_actions[] = {"移動・照準", "機関砲", "ミサイル", "加速・減速", "ロール", "閃航"};
            constexpr const char *k_keys[] = {"W A S D", "J", "K", "Shift   /   Ctrl", "Q   /   E", "Space"};
            constexpr const char *k_pad[] = {"左スティック", "X", "A", "RT   /   LT", "LB   /   RB", "Y"};
            for (int i = 0; i < 6; ++i)
            {
                const float y = 154 + i * 36.f;
                if (i % 2 == 0)
                    ui.plate(474, y, 398, 34, 0x163875, .67f);
                ui.caption(491, y, 176, k_actions[i], k_white);
                ui.caption(669, y, 195, game.pad ? k_pad[i] : k_keys[i], k_cyan);
            }
            hint("↑ ↓   選択     /     Enter   決定     /     Esc   再開",
                 "十字キー上下   選択     /     A   決定     /     B   再開");
        }

        /// @brief ゲーム終了・撤退・再挑戦の誤操作を防ぐ確認
        void confirm_action() const
        {
            if (game.page == Page::Quit && game.previous == Page::MainMenu)
            {
                strip(210, 184, 540, 4);
                text(210, 188, 540, "Alt+F4 またはウィンドウ右上の × で終了します。", 53);
                hint("Esc   メニューへ戻る", "B   メニューへ戻る");
                return;
            }
            const auto question = game.debugPlay ? (game.page == Page::Retry ? "このステージをやり直しますか？"
                                                                             : "ステージ選択に戻りますか？")
                                  : game.page == Page::Retry ? "練習を最初からやり直しますか？"
                                                             : "作戦を中断してタイトルへ戻りますか？";
            strip(208, 162, 544, 4);
            text(208, 166, 544, question, 55, k_cyan, true);
            option(0, 273, 255, 414, "いいえ");
            option(1, 273, 302, 414, "はい");
            hint("Enter   決定     /     Esc   戻る", "A   決定     /     B   戻る");
        }

        /// @brief 画面外の対象について最も近い縁に進行方向を示す
        void edge(float a_x, float a_y, Tint a_color) const
        {
            const float x = std::clamp(a_x, 61.0f, 899.0f);
            const float y = std::clamp(a_y, 78.0f, 394.0f);
            const float dx = a_x - x, dy = a_y - y;
            const float length = std::sqrt(dx * dx + dy * dy);
            if (!(length > 0.1f))
                return;
            const float ux = dx / length, uy = dy / length;
            for (float side : {-7.0f, 7.0f})
                stroke(x, y, x - 11 * ux - side * uy, y - 11 * uy + side * ux, 2.5f, a_color);
        }

        /// @brief 捕捉順にかかわらず、前景で重なる場合だけ小さな追従枠にする
        int targets() const
        {
            int locks = 0;
            int threats = 0;
            for (const auto &enemy : game.enemies)
            {
                if (enemy.hp <= 0 || enemy.escaped || enemy.kind == Kind::Ally)
                    continue;
                const auto p = enemy.screen;
                if (!std::isfinite(p.x) || !std::isfinite(p.y))
                    continue;
                const float x = p.x * 960, y = p.y * 540;
                const bool inside = p.depth > 0 && x >= 16 && x <= 944 && y >= 16 && y <= 524;
                if (enemy.warning && threats < 3)
                {
                    if (inside && enemy.visible)
                    {
                        stroke(x - 7, y - 16, x, y - 10, 2.5f, Tint::Red);
                        stroke(x + 7, y - 16, x, y - 10, 2.5f, Tint::Red);
                    }
                    else if (!inside)
                        edge(x, y, Tint::Red);
                    ++threats;
                }
                if ((!enemy.locked && !enemy.tracking) || locks >= 12)
                    continue;
                ++locks;
                if (!inside)
                {
                    edge(x, y, Tint::Gold);
                    continue;
                }
                if (!enemy.visible)
                    continue;
                const auto crowded = std::any_of(game.enemies.begin(), game.enemies.end(),
                                                 [&](const Enemy &a_other)
                                                 {
                                                     return (&enemy != &a_other) &&
                                                            (a_other.locked || a_other.tracking) &&
                                                            std::abs(a_other.screen.x - p.x) < 0.025f &&
                                                            std::abs(a_other.screen.y - p.y) < 0.045f;
                                                 });
                const float radius = crowded ? 8.0f : 12.0f;
                const float gap = enemy.tracking ? radius * 0.22f : 0.0f;
                for (const float dx : {-1.0f, 1.0f})
                    for (const float dy : {-1.0f, 1.0f})
                        stroke(x + dx * (radius - gap), y + dy * gap, x + dx * gap, y + dy * (radius - gap), 2,
                               Tint::Gold);
            }
            return locks;
        }

        /// @brief 照準は判定と同じ一辺を持つ四隅だけを表示し、中心を遮らない
        void sight() const
        {
            const float x = game.aimX * 960, y = game.aimY * 540;
            const float half = 540 * 0.08f * (game.special ? std::sqrt(3.0f) : 1.0f);
            const float inner = half * 0.67f;
            for (const float dx : {-1.0f, 1.0f})
                for (const float dy : {-1.0f, 1.0f})
                {
                    stroke(x + dx * inner, y + dy * half, x + dx * half, y + dy * half, 2.3f, Tint::Cyan);
                    stroke(x + dx * half, y + dy * inner, x + dx * half, y + dy * half, 2.3f, Tint::Cyan);
                }
        }

        /// @brief 指令と警報を競合させず、残数と猶予を一行にする
        void mission(bool a_warning) const
        {
            constexpr const char *k_missions[] = {"",           "爆撃機迎撃", "編隊殲滅",   "追撃",
                                                  "輸送機護衛", "施設破壊",   "無接触突破", "爆撃機迎撃"};
            if (game.mission == 1)
            {
                const auto progress = game.goal > 0 ? "   " + digits(game.progress) + "/" + digits(game.goal) : "";
                const auto time = game.deadline > 0 ? "   " + tenth(game.deadline) + "s" : "";
                if (game.missionTime < 1.5f && !a_warning)
                    text(326, 76, 308, std::string("緊急任務   /   ") + k_missions[game.stage], 30, k_amber, true);
                text(29, 76, 292, std::string(k_missions[game.stage]) + progress + time);
            }
            if (game.noticeTime > 0 && !game.notice.empty())
                text(29, 110, 333, game.notice);
            const int gate = Course::gate_ahead(game.stage, game.s);
            if (gate != 0)
                text(706, 76, 206, gate < 0 ? "隔壁   /   ← 左へ" : "隔壁   /   右へ →");
            const V gap = Course::bypass(game.stage, game.s);
            if (gap.s)
            {
                const char *hint = gap.x > 0   ? "支柱   /   右へ →"
                                   : gap.x < 0 ? "支柱   /   ← 左へ"
                                   : gap.y > 0 ? "配管   /   ↑ 上へ"
                                               : "配管   /   ↓ 下へ";
                text(684, 76, 240, hint, 32, k_amber, true);
            }
            if (!a_warning && game.radioTime > 0 && !game.radio.empty())
            {
                // 長い無線は全角空白で話者と本文に分離し、固定幅のラベル内で末尾が切れるのを防ぐ
                constexpr std::string_view k_separator = "　";
                const std::string_view message = game.radio;
                const auto pos = message.find(k_separator);
                if (pos != std::string_view::npos && pos > 0 && pos + k_separator.size() < message.size())
                {
                    text(248, 467, 444, message.substr(0, pos), 30, k_cyan);
                    text(248, 499, 444, message.substr(pos + k_separator.size()));
                }
                else
                    text(248, 481, 444, message);
            }
            else if (!a_warning && game.stage == 2 && game.mission == 1 && game.missionTime >= 0.5f &&
                     game.missionTime < 3.5f)
                text(248, 481, 444, "管制   /   前方に三機、船団を守れ");
            else if (!a_warning && game.mission == 2 && game.stage >= 2 && game.stage <= 6 &&
                     game.length - game.s <= 1500.0f)
                text(258, 481, 420,
                     game.guided ? "残光誘導    /    航路を確保    +2,000"
                                 : "残光誘導    /    光環を通過    " + digits(game.rings) + "/3");
            else if (!a_warning && game.s < 800 && (game.practice || game.stage == 1))
                text(248, 481, 444,
                     game.pad ? "左スティック  移動    X  機関砲    A  誘導弾"
                              : "WASD  移動    J  機関砲    K  誘導弾");
        }

        /// @brief 最終兵器は残っている放熱器と中枢を別々の攻撃目標として示す
        void tower() const
        {
            const Enemy *core = nullptr;
            int vents = 0;
            for (const auto &enemy : game.enemies)
            {
                if (enemy.hp <= 0 || enemy.escaped)
                    continue;
                if (enemy.kind == Kind::Vent)
                    vents += enemy.hp;
                if (enemy.kind == Kind::Core)
                    core = &enemy;
            }
            if (!core)
                return;
            if (vents > 0)
            {
                text(326, 76, 308, "環塔   /   左右の放熱器を破壊");
                ui.meter(326, 106, 308, 6, vents / 400.f, k_amber, true);
            }
            else
            {
                text(326, 76, 308, "環塔   /   中枢を破壊せよ");
                ui.meter(326, 106, 308, 6, static_cast<float>(core->hp) / std::max(1, core->maxHp), k_red, true);
            }
        }

        /// @brief 警告を画面上端に優先し、進路と照準の周辺を空ける
        void flight() const
        {
            const int locks = targets();
            sight();
            const bool warning = game.terrainWarning > 0 || game.warning > 0;
            const auto score = [&](float x, std::string_view name, int points, unsigned accent)
            {
                ui.plate(x, 19, 239, 37);
                ui.band(x, 19, 86, 37, accent);
                ui.caption(x + 14, 20, 78, name, k_ink, true);
                ui.caption(x + 115, 20, 121, digits(points, 8), k_white, true);
            };
            score(30, "SCORE", game.points, k_cyan);
            if (game.debugPlay)
                text(691, 20, 236, "DEBUG    /    記録なし", 36, k_amber, true);
            else if (!game.practice)
                score(691, "BEST", game.best, k_amber);
            if (warning)
            {
                ui.band(320, 19, 305, 37, 0x930d30);
                ui.caption(348, 20, 280,
                           game.terrainWarning > 0 ? "WARNING   /   地形接近" : "WARNING   /   誘導弾接近", k_white,
                           true);
                for (int i = 0; i < 4; ++i)
                {
                    stroke(301 - i * 7.0f, 54, 311 - i * 7.0f, 32, 3, Tint::Red);
                    stroke(649 + i * 7.0f, 54, 659 + i * 7.0f, 32, 3, Tint::Red);
                }
                if (game.warning > 0)
                {
                    stroke(465, 443, 480, 430, 3, Tint::Red);
                    stroke(495, 443, 480, 430, 3, Tint::Red);
                }
            }
            else
                text(344, 20, 272, (game.practice ? "練習   /   " : "STAGE   ") + stage(), 36, k_pale, true);
            strip(30, 61, 900, 4, game.s / std::max(1.0f, game.length));
            mission(warning);
            if (game.stage == 7 && game.mission != 1)
                tower();

            text(21, 209, 135, digits(static_cast<int>(std::round(game.speed * 3.6f))) + " km/h", 31, k_white, true);
            ui.meter(21, 240, 135, 5, game.speed / k_top[game.craft], k_cyan, true);
            if (game.stage == 6 && game.s >= 4575 && game.s < 11500)
            {
                const int height = static_cast<int>(std::round(Course::center(6, game.s).y + game.y));
                const bool dive = game.s < 5575;
                const bool climb = game.s >= 10750;
                const auto color = dive ? k_amber : k_cyan;
                text(21, 255, 154, std::string(height > 0 ? "海抜  " : "深度  ") + digits(std::abs(height), 3) + " m",
                     30, k_white, true);
                ui.meter(21, 285, 154, 4, std::clamp(-height / 420.f, 0.f, 1.f), color, true);
                if (dive || climb)
                    text(21, 294, 154, dive ? "↓  急降下" : "↑  急上昇", 29, color, true);
            }
            if (game.combo >= 2)
            {
                text(778, 209, 161, "COMBO   " + digits(game.combo, 2), 31, k_amber, true);
                ui.meter(778, 240, 161, 5, game.comboTime / 2.5f, k_amber);
            }

            std::string gauge = "閃航    " + digits(static_cast<int>(game.gauge)) + "%";
            if (game.special)
                gauge = "閃航    " + tenth(game.gauge / 20.0f) + "s";
            else if (game.gauge >= 100.0f)
                gauge = game.pad ? "閃航   [ Y ]" : "閃航   [ Space ]";
            const auto power = game.special || game.gauge >= 100 ? k_amber : k_cyan;
            text(30, 467, 206, gauge, 34, power, true);
            ui.meter(30, 501, 206, 10, game.gauge * .01f, power, true);
            if (game.gauge >= 100.0f || (game.special && game.gauge <= 20.0f))
                stroke(30, 464, 236, 464, 2, game.special ? Tint::Orange : Tint::White);
            if (game.invincible > 0)
            {
                text(75, 432, 161, "無敵    " + tenth(game.invincible) + "s");
                stroke(49, 438, 67, 438, 2, Tint::White);
                stroke(49, 438, 49, 450, 2, Tint::White);
                stroke(67, 438, 67, 450, 2, Tint::White);
                stroke(49, 450, 58, 457, 2, Tint::White);
                stroke(67, 450, 58, 457, 2, Tint::White);
            }
            ui.plate(705, 394, 225, 68);
            ui.caption(723, 393, 105, "LOCK", k_pale);
            ui.caption(826, 393, 102, digits(locks, 2) + (game.special ? " / 12" : " / 06"), locks ? k_amber : k_white,
                       true);
            ui.caption(723, 424, 105, "MISSILE", k_pale);
            ui.caption(826, 424, 96, game.special ? "∞" : digits(game.ammo, 2),
                       game.ammo || game.special ? k_white : k_red, true);
            ui.meter(705, 457, 225, 5, game.ammo == 12 || game.special ? 1.f : game.reload / .75f, k_amber);
            const bool low = game.hp * 10 <= game.armor * 3;
            text(705, 467, 225,
                 std::string(low ? "! " : "") + "HP " + digits(game.hp, 3) + "    LIFE " + digits(game.lives), 34,
                 low ? k_red : k_white, true);
            ui.meter(705, 501, 225, 10, static_cast<float>(game.hp) / std::max(1, game.armor), low ? k_red : k_cyan,
                     true);
            if (low)
                stroke(700, 469, 700, 511, 3, Tint::Red);
        }

        /// @brief 指定時間で進む場面の残時間とスキップ操作
        void advance(float a_seconds, bool a_canSkip) const
        {
            strip(48, 470, 864, 4, game.timer / a_seconds);
            if (a_canSkip)
                hint("Enter   長押しでスキップ", "A   長押しでスキップ");
        }

        /// @brief 出撃前には両経路を走査し、分岐後は決定した列だけに色を残す
        void route_map() const
        {
            const bool preview = game.page == Page::Launch, branching = game.page == Page::Branch;
            const int route = branching ? game.cursor + 1 : game.stage <= 2 ? 0 : game.route;
            const float scan = preview ? TitleSequence::ease(game.timer, 10.2f, 13.6f) : 1.f;
            const float y = preview ? 397.f : 410.f;
            auto map = ui;
            if (preview)
                map.opacity = TitleSequence::ease(game.timer, 10, 10.4f) - TitleSequence::ease(game.timer, 15.5f, 16);
            if (map.opacity <= 0)
                return;
            map.plate(31, y - 54, 898, 108, k_ink, .93f);
            map.band(33, y - 55, 893, 2, k_cyan);
            constexpr float x[] = {0, 52, 207, 372, 372, 538, 538, 757};
            const auto width = [](int n) { return n == 5 || n == 6 ? 168.f : 125.f; };
            const auto lane = [](int n) { return n == 3 || n == 5 ? 1 : n == 4 || n == 6 ? 2 : 0; };
            const auto row = [&](int n) { return y + (lane(n) == 1 ? -23.f : lane(n) == 2 ? 23.f : 0); };
            const auto active = [&](int n) { return !route || !lane(n) || route == lane(n); };
            const auto link = [&](int a, int b)
            {
                const float x0 = x[a] + width(a) + 6, x1 = x[b] + 6;
                float y0 = row(a), y1 = row(b);
                map.path(k_pale, .32f, {{x0, y0}, {x1, y1}}, 2);
                const float t = std::clamp((52 + 705 * scan - x0) / (x1 - x0), 0.f, 1.f);
                if (t > 0 && active(a) && active(b))
                    map.path(k_cyan, 1, {{x0, y0}, {x0 + (x1 - x0) * t, y0 + (y1 - y0) * t}}, 3);
                if (game.page == Page::Transit && b == game.stage && active(a))
                {
                    const float u = TitleSequence::ease(game.timer, .1f, 2.3f);
                    const float px = x0 + (x1 - x0) * u, py = y0 + (y1 - y0) * u;
                    map.path(k_amber, 1, {{px - 7, py - 7}, {px + 9, py}, {px - 7, py + 7}, {px - 3, py}});
                }
            };
            link(1, 2);
            for (int i : {3, 4})
            {
                link(2, i);
                link(i, i + 2);
                link(i + 2, 7);
            }
            for (int n = 1; n <= 7; ++n)
            {
                const bool here = n == game.stage;
                const bool on = active(n) && 52 + 705 * scan >= x[n];
                const float top = row(n) - 17;
                const unsigned c = here ? k_amber : on ? k_cyan : k_pale;
                map.band(x[n], top, width(n), 34, c, here ? 1 : on ? .88f : .21f);
                if (!here)
                    map.band(x[n] + 2, top + 2, width(n) - 4, 30, 0x092140, .97f);
                map.caption(x[n] + 11, top, width(n) - 8, digits(n, 2) + " " + k_stage[n], here ? k_ink : c, here);
            }
            if (preview)
            {
                map.band(40, y - 93, 434, 35, k_cyan);
                map.caption(60, y - 93, 408, "FLIGHT PLAN    /    全５区間    64 km", k_ink, true);
                map.band(504, y - 93, 408, 35, k_ink, .96f);
                map.caption(533, y - 93, 376, "大渓谷の先で２つの航路に分岐", k_white);
            }
        }

        /// @brief 左側に機体情報を重ね、上昇に合わせて確認済みの項目を点灯する
        void aircraft_check() const
        {
            const int i = game.craft;
            constexpr const char *tips[] = {"高速で編隊の側面へ回り込め", "旋回と加速を使い分けろ",
                                            "装甲を生かし正面から突破せよ"};
            auto panel = ui;
            panel.opacity = TitleSequence::ease(game.timer, 3, 3.5f) - TitleSequence::ease(game.timer, 9.5f, 10);
            if (panel.opacity <= 0)
                return;
            const float x = 36 + 18 * (1 - panel.opacity);
            panel.plate(x, 120, 310, 280, k_ink, .94f);
            panel.band(x, 90, 292, 44, k_cyan);
            panel.caption(x + 18, 95, 260, std::string(k_craft[i]) + "   /   " + k_types[i], k_ink, true);
            panel.caption(x + 14, 140, 290, tips[i], k_pale);
            const auto stat = [&](int n, std::string_view label, int value, int max)
            {
                const float y = 181 + n * 44.f;
                panel.caption(x + 14, y, 160, label, k_white);
                panel.caption(x + 192, y, 108, digits(value) + (n == 2 ? "" : " m/s"), k_cyan, true);
                panel.meter(x + 14, y + 32, 278, 6,
                            TitleSequence::ease(game.timer, 3.45f + .25f * n, 4.45f + .25f * n) * value / max, k_cyan,
                            true);
            };
            stat(0, "最高速", int(k_top[i]), 145);
            stat(1, "横移動", 24 - 3 * i, 24);
            stat(2, "耐久値", k_armor[i], 160);
            panel.caption(x + 14, 315, 284, "SYSTEM CHECK", k_amber, true);
            constexpr const char *check[] = {"推力", "照準", "兵装"};
            for (int j = 0; j < 3; ++j)
            {
                const bool ok = game.timer >= 5 + 1.1f * j;
                panel.band(x + 14 + 95 * j, 355, 78, 30, ok ? k_cyan : 0x334661);
                panel.caption(x + 24 + 95 * j, 355, 77, check[j], ok ? k_ink : k_pale, false, 30);
            }
        }

        /// @brief エレベーター、甲板移動、射出の各区間で読む内容を切り替える
        void launch() const
        {
            const float t = game.timer;
            if (t < 3)
                text(42, 41, 360, "SORTIE   /   出撃命令", 42, k_amber, true);
            else if (t < 10)
                aircraft_check();
            else if (t < 16)
                route_map();
            else if (t < 21 && !game.practice)
            {
                text(42, 49, 410, "MISSION   /   避難航路を確保せよ", 43, k_amber, true);
                text(42, 97, 430, "船団に先行し、誘導リングを通過せよ", 37);
                text(42, 137, 453, "第一目標    敵爆撃機を出現から10秒以内に撃墜", 37, k_cyan);
            }
            else if (t < 23)
            {
                text(42, 43, 382, (game.practice ? "PRACTICE    /    " : "STAGE    ") + stage(), 44, k_amber, true);
                text(42, 90, 498,
                     game.practice ? "右岸を抜け、６秒以内に敵３機を撃墜せよ"
                                   : "照準を敵に重ねて捕捉し、誘導弾を一斉発射",
                     36);
                text(42, 130, 498,
                     game.pad ? "左スティック  移動     X  機関砲     A  誘導弾"
                              : "WASD  移動     J  機関砲     K  誘導弾",
                     34, k_cyan);
            }
            else
            {
                text(353, 63, 254, "LAUNCH    /    発艦", 40, k_amber, true);
            }
            if (t < 23)
            {
                text(596, 475, 318, game.pad ? "A   長押しで発艦へ" : "Enter   長押しで発艦へ", 35);
                ui.meter(596, 509, 318, 4, game.skipProgress, k_amber);
            }
        }

        /// @brief 推奨ルートを初期カーソルで示し、左右どちらにも手動で切り替えられる
        void branch() const
        {
            header("航路分岐   /   ROUTE", "進路を選べ。自動決定まで   " + tenth(4.0f - game.timer) + "s");
            const int automatic = game.rank <= 2 && game.mission == 2 ? 0 : 1;
            for (int i = 0; i < 2; ++i)
            {
                const float x = 74 + i * 432.0f;
                const bool on = game.cursor == i;
                ui.plate(x, 172, 380, 179, on ? 0x103263 : k_ink, .96f);
                ui.button(x, 155, 365, on);
                const std::string name = i == 0 ? "A    市街救援" : "B    雲上突破";
                ui.caption(x + 20, 157, 316, i == automatic ? name + "    /    自動選択予定" : name,
                           on ? k_ink : k_white, true);
                for (int step = 0; step < 3; ++step)
                {
                    const float y = 207 + step * 45.f;
                    if (step < 2)
                        ui.path(k_pale, .6f, {{x + 37, y + 17}, {x + 37, y + 62}}, 2);
                    const float u = x + 37;
                    ui.path(on ? k_amber : k_cyan, 1, {{u - 6, y + 17}, {u, y + 11}, {u + 6, y + 17}, {u, y + 23}});
                    const char *label = step == 0 ? (i == 0 ? "03    都市上空   /   追撃" : "04    雲海   /   護衛")
                                                  : (step == 1 ? (i == 0 ? "05    夜間工業地帯   /   施設破壊"
                                                                         : "06    地下基地   /   隔壁突破")
                                                               : "07    最終決戦");
                    ui.caption(x + 61, y, 314, label, step == 2 ? k_pale : k_white);
                }
            }
            route_map();
            advance(4, false);
            hint("← →   進路変更     /     Enter   決定", "十字キー左右   進路変更     /     A   決定");
        }

        /// @brief 面の戦績と作戦全体の結果を共通の帳票で示す
        void result() const
        {
            const bool failed = game.page == Page::Failed;
            const bool grade = game.page == Page::Grade;
            const bool single = game.single_stage() || grade || failed;
            const auto route = game.route == 1 ? "市街救援" : (game.route == 2 ? "雲上突破" : "共通航路");
            const auto failure = game.lives == 0 ? "ゲームオーバー" : "作戦失敗";
            const auto heading = failed           ? failure
                                 : game.debugPlay ? "単独結果   /   DEBUG"
                                                  : (game.practice ? "演習結果" : (grade ? "区間成績" : "総合成績"));
            header(heading, single ? stage() : std::string("航路    /    ") + route);
            const auto stat = [&](int a_row, std::string_view a_label, std::string_view a_value)
            {
                const float y = 99 + a_row * 37.f + (a_row == 6 ? 8 : 0);
                const bool accent = a_row == 1 || a_row == 6;
                ui.plate(183, y, 594, accent ? 37.f : 35.f, accent ? 0x163769 : k_ink, .97f);
                ui.band(183, y, 206, 35, accent ? (failed && a_row == 6 ? k_red : k_cyan) : 0x183565);
                ui.caption(207, y, 186, a_label, accent ? k_ink : k_pale, accent);
                ui.caption(420, y, 351, a_value, accent ? k_amber : k_white, accent);
            };
            stat(0, "使用機体", k_craft[game.craft]);
            stat(1, grade || game.debugPlay ? "区間スコア" : "累計スコア",
                 digits(game.points - (grade ? game.stageBaseline : 0), 8));
            if (single)
            {
                const float ratio = 100.0f * game.kills / std::max(1, game.spawned);
                stat(2, "撃墜率", tenth(ratio) + "%      " + digits(game.kills) + " / " + digits(game.spawned));
                stat(3, "最大コンボ", digits(game.maxCombo));
                stat(4, "緊急任務", game.mission == 2 ? "達成    +5,000" : "未達成");
                stat(5, "無傷ボーナス", game.hit || failed ? "なし" : "+3,000");
            }
            else
            {
                stat(2, "航路", route);
                stat(3, "達成した緊急任務", digits(game.successes) + " / 5");
                stat(4, "残機", digits(game.lives));
                stat(5, "結末", game.successes >= 4 && game.rank <= 1 ? "全船帰還" : "航路再開");
            }
            strip(183, 322, 594, 3);
            if (failed)
                stat(6, "敗因", game.lives == 0 ? "残機消失" : "最終兵器が航路を突破");
            else
                stat(6, single ? "ステージ評価" : "総合評価",
                     std::string(k_rank[std::clamp(game.rank, 0, 4)]) + "     /     " +
                         digits(single ? game.grade : game.totalGrade) + " pt");
            if (grade)
            {
                advance(4, false);
                hint("Enter   次へ", "A   次へ");
            }
            else
            {
                if (!single && game.previous == Page::Credits)
                {
                    hint("Enter   航路別ランキングへ", "A   航路別ランキングへ");
                    return;
                }
                option(0, 183, 398, 277,
                       game.debugPlay  ? "同じ面を再挑戦"
                       : game.practice ? "大渓谷を再挑戦"
                                       : "再出撃");
                option(1, 500, 398, 277, game.debugPlay ? "ステージ選択へ" : "タイトルへ");
                if (!single && game.noticeTime > 0 && !game.notice.empty())
                    hint(game.notice, game.notice);
                else
                    hint("方向キー   選択     /     Enter   決定", "十字キー   選択     /     A   決定");
            }
        }

        /// @brief 各航路の上位10件を表示する
        void ranking() const
        {
            header("作戦記録   /   TOP 10", game.route == 2 ? "<    B    雲上突破    >" : "<    A    市街救援    >");
            const auto row = [&](float a_y, std::string_view a_no, std::string_view a_score, std::string_view a_craft,
                                 std::string_view a_rank, std::string_view a_date)
            {
                const bool top = a_y == 90;
                const bool winner = a_y == 128;
                ui.plate(91, a_y, 778, 31, top ? k_cyan : (winner ? 0x16447c : k_ink), .96f);
                if (!top)
                    ui.band(91, a_y, 68, 31, winner ? k_amber : 0x193970);
                ui.caption(110, a_y, 65, a_no, top || winner ? k_ink : k_white, false, 31);
                ui.caption(187, a_y, 154, a_score, top ? k_ink : (winner ? k_amber : k_cyan), winner, 31);
                ui.caption(354, a_y, 150, a_craft, top ? k_ink : k_white, false, 31);
                ui.caption(511, a_y, 106, a_rank, top ? k_ink : k_amber, false, 31);
                ui.caption(625, a_y, 240, a_date, top ? k_ink : k_pale, false, 31);
            };
            row(90, "順位", "スコア", "機体", "評価", "達成日");
            strip(91, 120, 778, 3);
            int i = 0;
            for (const auto &record : game.records)
            {
                if (record.route != game.route)
                    continue;
                ++i;
                row(95 + i * 33.0f, digits(i, 2), digits(record.points, 8), k_craft[std::clamp(record.craft, 0, 2)],
                    k_rank[std::clamp(record.rank, 0, 4)], record.date);
                if (i >= 10)
                    break;
            }
            if (i == 0)
                text(91, 137, 778, "この航路の記録はありません。作戦を完遂すると登録されます。", 44);
            if (game.previous == Page::Result)
                hint("← →   航路切替     /     Enter   総合成績へ", "十字キー左右   航路切替     /     A   総合成績へ");
            else
                hint("← →   航路切替     /     Enter   メニューへ", "十字キー左右   航路切替     /     A   メニューへ");
        }

        /// @brief 現在の画面だけを提出し、画面遷移を起こす操作は呼出元に任せる
        void paint()
        {
            if (game.hangarRemaining > 0)
            {
                // カメラが移動する中盤は格納庫と機体だけを見せる
                const float t = game.selection_progress();
                if (t < .23f)
                {
                    ui.opacity = 1 - TitleSequence::ease(t, 0, .23f);
                    ui.draw();
                }
                else if (t > .68f)
                {
                    ui.opacity = TitleSequence::ease(t, .68f, 1);
                    select_craft();
                }
                return;
            }
            // ステージや青空を残し、選択中の文字との明暗差を確保する
            const auto shade = [&](float alpha) { ui.path(k_ink, alpha, {{0, 0}, {960, 0}, {960, 540}, {0, 540}}); };
            switch (game.page)
            {
            case Page::Title:
            case Page::MainMenu:
            case Page::StageSelect:
            case Page::Select:
            case Page::Confirm:
            case Page::Fly:
            case Page::Launch:
            case Page::Clear:
            case Page::Transit:
            case Page::Credits:
                break;
            case Page::Settings:
            case Page::Ranking:
            case Page::Quit:
                shade(game.previous == Page::MainMenu || game.page == Page::Ranking ? .32f : .65f);
                break;
            case Page::Ending:
            case Page::Respawn:
                shade(.32f);
                break;
            default:
                shade(.64f);
                break;
            }
            switch (game.page)
            {
            case Page::Title:
                title();
                break;
            case Page::MainMenu:
                if (game.menuTime < k_blackStart)
                    fallback_logo();
                if (game.menuTime < k_hangarVisible)
                    ui.path(0, TitleSequence::blackout(game.menuTime), {{0, 0}, {960, 0}, {960, 540}, {0, 540}});
                ui.draw();
                break;
            case Page::StageSelect:
                stage_select();
                break;
            case Page::Select:
            case Page::Confirm:
                select_craft();
                break;
            case Page::Launch:
                ui.opacity = 1 - TitleSequence::ease(game.timer, 24.6f, k_sortieEnd);
                if (ui.opacity > 0)
                    launch();
                break;
            case Page::Fly:
                ui.opacity = game.hud_opacity();
                if (ui.opacity > 0)
                    flight();
                break;
            case Page::Pause:
                pause();
                break;
            case Page::Settings:
                settings();
                break;
            case Page::Retry:
            case Page::Quit:
                confirm_action();
                break;
            case Page::Respawn:
                text(333, 212, 294, "再出撃まで   " + tenth(1.5f - game.timer) + "s", 42, k_cyan, true);
                text(333, 256, 294, "残機    " + digits(game.lives) + "    /    復帰後３秒無敵", 40);
                break;
            case Page::Clear:
                header("STAGE CLEAR", stage());
                text(48, 290, 327, "SCORE    " + digits(game.points, 8), 42, k_amber, true);
                if (!game.single_stage())
                    route_map();
                advance(2, true);
                break;
            case Page::Grade:
            case Page::Result:
            case Page::Failed:
                result();
                break;
            case Page::Branch:
                branch();
                break;
            case Page::Transit:
                header("次の空域へ", stage());
                route_map();
                advance(k_transit, false);
                break;
            case Page::Ending:
            {
                const bool full = game.successes >= 4 && game.rank <= 1;
                header("MISSION COMPLETE", full ? "全船帰還" : "航路再開");
                if (game.noticeTime > 0 && !game.notice.empty())
                    text(48, 86, 650, game.notice);
                text(48, 124, 650,
                     full ? "管制   /   船団、通過を確認。全船が無事に帰還した。"
                          : "管制   /   防衛網の停止を確認。航路は再び開かれた。",
                     40);
                advance(8, true);
                break;
            }
            case Page::Credits:
                fallback_logo();
                text(64, 307, 423, "ENGINE      /     CueEngine");
                text(64, 342, 423, "TYPE         /     FLIGHT SHOOTER");
                text(64, 377, 423, "PLAY         /     Thank you for flying.");
                advance(6, true);
                break;
            case Page::Ranking:
                ranking();
                break;
            }
        }
    };

  public:
    /// @brief 線分は正規化座標、UI は仮想画面座標で提出する。引数はこの呼出中だけ借用する
    template <class Line, class Menu> void draw(const Game &a_game, Line &&a_line, Menu &&a_menu) const
    {
        Canvas<Line, Menu>{a_game, a_line, {{}, a_game, a_menu}}.paint();
    }
};
} // namespace av
