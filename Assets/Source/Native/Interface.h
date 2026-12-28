#pragma once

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
    template <class Label, class Bar, class Line> struct Canvas final
    {
        const Game &game;
        Label &label;
        Bar &bar;
        Line &line;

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

        /// @brief 文字列はコールバックの中で所有側にコピーされる
        void text(float a_x, float a_y, float a_w, std::string_view a_value, float a_h = 30.0f) const
        {
            label(a_x / 960.0f, a_y / 540.0f, a_w / 960.0f, a_h / 540.0f, a_value);
        }

        /// @brief 進捗と装飾の水平・垂直線に同じバー部品を使う
        void strip(float a_x, float a_y, float a_w, float a_h, float a_value = 1.0f) const
        {
            bar(a_x / 960.0f, a_y / 540.0f, a_w / 960.0f, a_h / 540.0f, std::clamp(a_value, 0.0f, 1.0f));
        }

        /// @brief 線幅だけは画面高に対する割合にそろえる
        void stroke(float a_x0, float a_y0, float a_x1, float a_y1, float a_width, Tint a_tint) const
        {
            line(a_x0 / 960.0f, a_y0 / 540.0f, a_x1 / 960.0f, a_y1 / 540.0f, a_width / 540.0f, a_tint);
        }

        /// @brief カーソルは色に依存しない三角形と縁取りを重ねる
        void focus(float a_x, float a_y, float a_w, float a_h) const
        {
            strip(a_x - 2, a_y - 2, a_w + 4, 2);
            strip(a_x - 2, a_y + a_h, a_w + 4, 2);
            strip(a_x - 2, a_y, 4, a_h);
            strip(a_x + a_w, a_y, 2, a_h);
            const float center = a_y + a_h * 0.5f;
            stroke(a_x - 18, center - 7, a_x - 10, center, 3, Tint::Cyan);
            stroke(a_x - 18, center + 7, a_x - 10, center, 3, Tint::Cyan);
        }

        /// @brief ページの種別と名称を左上にまとめる
        void header(std::string_view a_title, std::string_view a_subtitle) const
        {
            strip(48, 35, 5, 37);
            text(55, 35, 313, a_title, 37);
            text(372, 35, 540, a_subtitle, 37);
        }

        /// @brief 共通の操作ヒントを画面下に表示する
        void hint(std::string_view a_keys, std::string_view a_pad) const
        {
            strip(48, 479, 5, 30);
            text(54, 479, 858, game.pad ? a_pad : a_keys);
        }

        /// @brief 縦並びの選択項目
        void option(int a_index, float a_x, float a_y, float a_w, std::string_view a_caption) const
        {
            if (game.cursor == a_index)
                focus(a_x, a_y, a_w, 34);
            text(a_x, a_y, a_w, a_caption, 34);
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
            if (game.page == Page::MainMenu && game.menuTime >= k_menuDuration)
                text(64, 154, 306, "A F T E R G L O W    V E C T O R", 34);
        }

        /// @brief 開始できる時だけ案内を出し、左右の矢印をゆっくり寄せる
        void title() const
        {
            fallback_logo();
            if (game.intro < k_introDuration)
            {
                if (game.intro < 1.62f || game.intro > 1.97f)
                    text(750, 478, 162, game.pad ? "A    スキップ" : "Enter   スキップ", 32);
                return;
            }

            text(368, 380, 224, "PRESS START BUTTON", 40);
            for (float side : {-1.f, 1.f})
            {
                const float x = 480 + side * (128 + 5 * std::sin(3.6f * game.timer));
                stroke(x, 400, x + side * 9, 391, 3, Tint::Gold);
                stroke(x, 400, x + side * 9, 409, 3, Tint::Gold);
                stroke(x + side * 16, 400, x + side * 71, 400, 2, Tint::White);
            }
        }

        /// @brief 画面右半分を機体の展示に空ける
        void main_menu() const
        {
            fallback_logo();
            constexpr const char *k_menu[] = {"作戦開始", "大渓谷練習", "設定", "ランキング", "終了    Alt+F4"};
            constexpr const char *k_tip[] = {"救援航空隊の先導機となり、５つの戦場を飛び抜けろ。",
                                             "大渓谷を単独飛行。練習のスコアは記録されません。",
                                             "画面と操縦の設定を変更します。",
                                             "市街救援と雲上突破、それぞれの最高記録を表示します。",
                                             "Alt+F4 またはウィンドウ右上の × で終了します。"};
            for (int i = 0; i < 5; ++i)
            {
                const float t = game.menuTime;
                const float start = .39f + i * .025f;
                if (t < start)
                    break;
                float offset = 38 * (1 - TitleSequence::ease(t, start, start + .11f));
                option(i, 64 - offset, 219 + i * 45.0f, 256, k_menu[i]);
            }
            if (game.menuTime < k_menuDuration)
                return;

            // 既存の選択枠の外側に光の両端を伸縮させる
            float y = 219 + game.cursor * 45.f;
            float spread = 16 + 10 * std::sin(3.2f * game.timer);
            stroke(62, y - 4, 62 + spread, y - 4, 1.8f, Tint::Cyan);
            stroke(322 - spread, y + 38, 322, y + 38, 1.8f, Tint::Cyan);
            const bool notice = game.noticeTime > 0 && !game.notice.empty();
            text(48, 478, 601, notice ? game.notice : k_tip[std::clamp(game.cursor, 0, 4)], 32);
            text(664, 478, 248, game.pad ? "十字キー 選択   A 決定" : "↑ ↓  選択   Enter  決定", 32);
        }

        /// @brief 機体選択と発艦前の最終確認は同じ能力表を共有する
        void select_craft() const
        {
            const bool confirm = game.page == Page::Confirm;
            header(game.practice ? "大渓谷練習   /   機体選択" : "作戦開始   /   機体選択",
                   confirm ? "この機体で出撃しますか？" : "飛行中の機体変更はできません");
            constexpr const char *k_types[] = {"高速型", "標準型", "重装甲型"};
            for (int i = 0; i < 3; ++i)
            {
                const float x = 65 + i * 290.0f;
                const int lateral = 24 - 3 * i;
                if (i == (confirm ? game.craft : game.cursor))
                    focus(x, 277, 250, 173);
                text(x, 277, 250, std::string(k_craft[i]) + "    /    " + k_types[i], 35);
                text(x, 314, 250, "最高速     " + digits(static_cast<int>(k_top[i])) + " m/s");
                strip(x, 344, 250, 7, k_top[i] / 145);
                text(x, 361, 250, "横移動     " + digits(lateral) + " m/s");
                strip(x, 391, 250, 7, lateral / 24.0f);
                text(x, 408, 250, "耐久値     " + digits(k_armor[i]));
                strip(x, 438, 250, 7, k_armor[i] / 160.0f);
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
                text(210, 184, 540, "この画面設定を保存しますか？", 49);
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
                const float y = 104 + i * 43.0f;
                if (game.cursor == i)
                    focus(196, y, 568, 34);
                text(196, y, 280, k_names[i], 34);
                text(478, y, 286, std::string("<    ") + values[i] + "    >", 34);
            }
            option(6, 196, 383, 568, "適用");
            option(7, 196, 426, 568, "取り消す");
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
            option(2, 88, 246, 264, "タイトルへ戻る");
            if (game.practice)
                option(3, 88, 292, 264, "大渓谷をやり直す");
            text(491, 111, 373, "操縦ガイド");
            strip(491, 141, 373, 3);
            constexpr const char *k_actions[] = {"移動・照準", "機関砲", "ミサイル", "加速・減速", "ロール", "閃航"};
            constexpr const char *k_keys[] = {"W A S D", "J", "K", "Shift   /   Ctrl", "Q   /   E", "Space"};
            constexpr const char *k_pad[] = {"左スティック", "X", "A", "RT   /   LT", "LB   /   RB", "Y"};
            for (int i = 0; i < 6; ++i)
            {
                text(491, 154 + i * 36.0f, 176, k_actions[i]);
                text(669, 154 + i * 36.0f, 195, game.pad ? k_pad[i] : k_keys[i]);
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
            const auto question =
                game.page == Page::Retry ? "練習を最初からやり直しますか？" : "作戦を中断してタイトルへ戻りますか？";
            strip(208, 162, 544, 4);
            text(208, 166, 544, question, 55);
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
                    text(326, 82, 308, std::string("緊急任務   /   ") + k_missions[game.stage]);
                text(48, 76, 276, std::string(k_missions[game.stage]) + progress + time);
            }
            if (game.noticeTime > 0 && !game.notice.empty())
                text(48, 110, 333, game.notice);
            const int gate = Course::gate_ahead(game.stage, game.s);
            if (gate != 0)
                text(706, 76, 206, gate < 0 ? "隔壁   /   ← 左へ" : "隔壁   /   右へ →");
            if (!a_warning && game.radioTime > 0 && !game.radio.empty())
            {
                // 長い無線は全角空白で話者と本文に分離し、固定幅のラベル内で末尾が切れるのを防ぐ
                constexpr std::string_view k_separator = "　";
                const std::string_view message = game.radio;
                const auto pos = message.find(k_separator);
                if (pos != std::string_view::npos && pos > 0 && pos + k_separator.size() < message.size())
                {
                    text(248, 449, 444, message.substr(0, pos));
                    text(248, 481, 444, message.substr(pos + k_separator.size()));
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
                strip(326, 106, 308, 6, vents / 400.0f);
            }
            else
            {
                text(326, 76, 308, "環塔   /   中枢を破壊せよ");
                strip(326, 106, 308, 6, static_cast<float>(core->hp) / std::max(1, core->maxHp));
            }
        }

        /// @brief 警告を画面上端に優先し、進路と照準の周辺を空ける
        void flight() const
        {
            const int locks = targets();
            sight();
            const bool warning = game.terrainWarning > 0 || game.warning > 0;
            text(48, 28, 228, "SCORE    " + digits(game.points, 8));
            if (!game.practice)
                text(684, 28, 228, "BEST    " + digits(game.best, 8));
            if (warning)
            {
                text(321, 28, 318, game.terrainWarning > 0 ? "WARNING   /   地形接近" : "WARNING   /   誘導弾接近");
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
                text(353, 28, 254, (game.practice ? "練習   /   " : "STAGE   ") + stage());
            strip(48, 63, 864, 4, game.s / std::max(1.0f, game.length));
            mission(warning);
            if (game.stage == 7 && game.mission != 1)
                tower();

            text(48, 209, 126, digits(static_cast<int>(std::round(game.speed * 3.6f))) + " km/h");
            strip(48, 239, 126, 5, game.speed / k_top[game.craft]);
            if (game.combo >= 2)
            {
                text(761, 209, 151, "COMBO   " + digits(game.combo, 2));
                strip(761, 239, 151, 5, game.comboTime / 2.5f);
            }

            std::string gauge = "閃航    " + digits(static_cast<int>(game.gauge)) + "%";
            if (game.special)
                gauge = "閃航    " + tenth(game.gauge / 20.0f) + "s";
            else if (game.gauge >= 100.0f)
                gauge = game.pad ? "閃航   [ Y ]" : "閃航   [ Space ]";
            text(48, 469, 188, gauge);
            strip(48, 499, 188, 9, game.gauge / 100.0f);
            if (game.gauge >= 100.0f || (game.special && game.gauge <= 20.0f))
                stroke(48, 464, 236, 464, 2, game.special ? Tint::Orange : Tint::White);
            if (game.invincible > 0)
            {
                text(75, 432, 161, "無敵    " + tenth(game.invincible) + "s");
                stroke(49, 438, 67, 438, 2, Tint::White);
                stroke(49, 438, 49, 450, 2, Tint::White);
                stroke(67, 438, 67, 450, 2, Tint::White);
                stroke(49, 450, 58, 457, 2, Tint::White);
                stroke(67, 450, 58, 457, 2, Tint::White);
            }
            text(706, 394, 206, "LOCK     " + digits(locks, 2) + (game.special ? "  /  12" : "  /  06"));
            text(706, 427, 206, game.special ? "MISSILE     ∞" : "MISSILE     " + digits(game.ammo, 2));
            strip(706, 457, 206, 5, game.ammo == 12 || game.special ? 1.0f : game.reload / 0.75f);
            const bool low = game.hp * 10 <= game.armor * 3;
            text(706, 469, 206,
                 std::string(low ? "! " : "") + "HP " + digits(game.hp, 3) + "    LIFE " + digits(game.lives));
            strip(706, 499, 206, 9, static_cast<float>(game.hp) / std::max(1, game.armor));
            if (low)
                stroke(700, 469, 700, 508, 3, Tint::Red);
        }

        /// @brief 指定時間で進む場面の残時間とスキップ操作
        void advance(float a_seconds, bool a_canSkip) const
        {
            strip(48, 456, 864, 4, game.timer / a_seconds);
            if (a_canSkip)
                hint("Enter   長押しでスキップ", "A   長押しでスキップ");
        }

        /// @brief 右岸に入る前に操作の要点を予告する
        void launch() const
        {
            header(game.practice ? "PRACTICE   /   練習" : "SORTIE   /   発艦", stage());
            text(48, 343, 345, std::string("先導機   /   ") + k_craft[game.craft]);
            text(48, 377, 564,
                 game.practice ? "右岸を抜けたら、６秒以内に敵３機を撃墜せよ。"
                               : "先導機、航路を開け。機体を動かし敵を照準に捉えろ。");
            text(48, 411, 564,
                 game.pad ? "左スティック  移動     X  機関砲     A  誘導弾"
                          : "WASD  移動     J  機関砲     K  誘導弾");
            advance(4, true);
        }

        /// @brief 推奨ルートを初期カーソルで示し、左右どちらにも手動で切り替えられる
        void branch() const
        {
            header("航路分岐   /   ROUTE", "進路を選べ。自動決定まで   " + tenth(4.0f - game.timer) + "s");
            const int automatic = game.rank <= 2 && game.mission == 2 ? 0 : 1;
            for (int i = 0; i < 2; ++i)
            {
                const float x = 74 + i * 432.0f;
                if (game.cursor == i)
                    focus(x, 162, 380, 179);
                const std::string name = i == 0 ? "A     市街救援" : "B     雲上突破";
                text(x, 162, 380, i == automatic ? name + "      /      自動選択予定" : name, 45);
                strip(x, 207, 380, 4, automatic == i ? 1.0f : 0.0f);
                text(x, 211, 380, i == 0 ? "03    都市上空   /   追撃" : "04    雲海   /   護衛", 42);
                text(x, 253, 380, i == 0 ? "05    夜間工業地帯   /   施設破壊" : "06    地下トンネル   /   隔壁突破",
                     42);
                text(x, 295, 380, "07    最終決戦", 46);
            }
            advance(4, false);
            hint("← →   進路変更     /     Enter   決定", "十字キー左右   進路変更     /     A   決定");
        }

        /// @brief 面の戦績と作戦全体の結果を共通の帳票で示す
        void result() const
        {
            const bool failed = game.page == Page::Failed;
            const bool grade = game.page == Page::Grade;
            const bool single = game.practice || grade || failed;
            const auto route = game.route == 1 ? "市街救援" : (game.route == 2 ? "雲上突破" : "共通航路");
            const auto failure = game.lives == 0 ? "ゲームオーバー" : "作戦失敗";
            const auto heading = failed ? failure : (game.practice ? "演習結果" : (grade ? "区間成績" : "総合成績"));
            header(heading, single ? stage() : std::string("航路    /    ") + route);
            const auto stat = [&](int a_row, std::string_view a_label, std::string_view a_value)
            {
                const float y = 102 + a_row * 36.0f;
                text(183, y, 224, a_label, 34);
                text(410, y, 367, a_value, 34);
            };
            stat(0, "使用機体", k_craft[game.craft]);
            stat(1, grade ? "区間スコア" : "累計スコア", digits(game.points - (grade ? game.stageBaseline : 0), 8));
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
            strip(183, 318, 594, 3);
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
                option(0, 183, 398, 277, game.practice ? "大渓谷を再挑戦" : "再出撃");
                option(1, 500, 398, 277, "タイトルへ");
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
                text(91, a_y, 85, a_no);
                text(178, a_y, 174, a_score);
                text(354, a_y, 155, a_craft);
                text(511, a_y, 112, a_rank);
                text(625, a_y, 244, a_date);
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
        void paint() const
        {
            switch (game.page)
            {
            case Page::Title:
                title();
                break;
            case Page::MainMenu:
                main_menu();
                break;
            case Page::Select:
            case Page::Confirm:
                select_craft();
                break;
            case Page::Launch:
                launch();
                break;
            case Page::Fly:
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
                text(333, 212, 294, "再出撃まで   " + tenth(1.5f - game.timer) + "s", 42);
                text(333, 256, 294, "残機    " + digits(game.lives) + "    /    復帰後３秒無敵", 40);
                break;
            case Page::Clear:
                header("STAGE CLEAR", stage());
                text(48, 384, 327, "SCORE    " + digits(game.points, 8), 42);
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
                advance(2, false);
                break;
            case Page::Ending:
            {
                const bool full = game.successes >= 4 && game.rank <= 1;
                header("MISSION COMPLETE", full ? "全船帰還" : "航路再開");
                if (game.noticeTime > 0 && !game.notice.empty())
                    text(48, 86, 650, game.notice);
                text(48, 364, 650,
                     full ? "管制   /   船団、通過を確認。全船が無事に帰還した。"
                          : "管制   /   防衛網の停止を確認。航路は再び開かれた。",
                     40);
                advance(8, true);
                break;
            }
            case Page::Credits:
                insignia();
                text(64, 157, 306, "A F T E R G L O W    V E C T O R");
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
    /// @brief Update 中に左上原点の正規化座標で文字・バー・線を描く。引数はこの呼出中だけ借用する
    template <class Label, class Bar, class Line>
    void draw(const Game &a_game, Label &&a_label, Bar &&a_bar, Line &&a_line) const
    {
        Canvas<Label, Bar, Line>{a_game, a_label, a_bar, a_line}.paint();
    }
};
} // namespace av
