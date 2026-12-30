#ifdef NDEBUG
#undef NDEBUG
#endif
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

#include "../Assets/Source/Native/Interface.h"
#include "../Assets/Source/Native/ScreenPreview.h"

namespace
{
/// @brief 描画の提出だけを記録し、エンジンの固定上限と正規化座標を検証する
struct Frame
{
    std::vector<std::string> captions;
    std::array<int, 1 + static_cast<std::size_t>(av::Tint::Purple)> lines{};
    int widgets{}, decorations{}, arrows{};

    /// @brief 画面表示から期待する文言を検索する
    bool contains(std::string_view a_text) const
    {
        return std::any_of(captions.begin(), captions.end(),
                           [&](const auto &a_value) { return a_value.find(a_text) != std::string::npos; });
    }

    /// @brief メニューの全項目や捕捉枠を表示してもバッファ内に収まることを検査する
    explicit Frame(const av::Game &a_game)
    {
        const auto rectangle = [&](float a_x, float a_y, float a_width, float a_height)
        {
            assert(a_x >= 0 && a_y >= 0 && a_width > 0 && a_height > 0);
            assert(a_x + a_width <= 1 && a_y + a_height <= 1);
            ++widgets;
        };
        const auto label = [&](float a_x, float a_y, float a_width, float a_height, std::string_view a_text)
        {
            rectangle(a_x, a_y, a_width, a_height);
            assert(!a_text.empty() && a_text.size() <= 1024);
            // 飛行中の分岐案内は中央の自機を隠さない。
            if (a_game.page == av::Page::Fly && a_game.branchTime > 0)
            {
                if (a_text.starts_with("←   A"))
                    assert(a_x + a_width < .3f);
                if (a_text.starts_with("→   B"))
                    assert(a_x > .7f);
                if (a_text.find("航路分岐") != std::string_view::npos)
                    assert(a_y > .84f);
            }
            captions.emplace_back(a_text);
        };
        const auto line = [&](float a_x, float a_y, float a_endX, float a_endY, float a_width, av::Tint a_tint)
        {
            assert(a_x >= 0 && a_x <= 1 && a_y >= 0 && a_y <= 1 && a_width > 0);
            assert(a_endX >= 0 && a_endX <= 1 && a_endY >= 0 && a_endY <= 1);
            ++lines[static_cast<std::size_t>(a_tint)];
        };
        const auto menu = [&](const av::MenuElement &e)
        {
            assert(e.alpha > 0 && e.alpha <= 1);
            if (!e.text.empty())
            {
                label(e.points[0].x / 960, e.points[0].y / 540, e.points[1].x / 960, e.points[1].y / 540, e.text);
                return;
            }
            assert(e.count >= 2 && e.count <= 16 && (e.count > 2 || e.thickness > 0));
            for (int i = 0; i < e.count; ++i)
            {
                assert(e.points[i].x >= 0 && e.points[i].x <= 960);
                assert(e.points[i].y >= 0 && e.points[i].y <= 540);
            }
            if (a_game.page == av::Page::MainMenu && e.count == 6 && e.rgb == 0xffae15)
            {
                ++arrows;
                assert(std::abs(e.points[2].y - (185.5f + 47 * a_game.cursor)) < .01f);
            }
            ++decorations;
        };
        av::Interface{}.draw(a_game, line, menu);
        // 発艦表示が消えた瞬間は全面の白い板も照準も描かない
        if ((a_game.page == av::Page::Launch && a_game.timer >= av::k_sortieEnd) ||
            (a_game.page == av::Page::Fly && a_game.hud_opacity() == 0))
        {
            assert(decorations == 0 && widgets == 0 && captions.empty());
            assert(std::all_of(lines.begin(), lines.end(), [](int n) { return n == 0; }));
            return;
        }
        assert(decorations > 0 && decorations <= 4096);
        assert(widgets <= 64 && !captions.empty());
        assert(lines[static_cast<int>(av::Tint::Cyan)] <= 50);
        assert(lines[static_cast<int>(av::Tint::White)] <= 20);
        assert(lines[static_cast<int>(av::Tint::Gold)] <= 52);
        assert(lines[static_cast<int>(av::Tint::Red)] <= 20);
        assert(lines[static_cast<int>(av::Tint::Orange)] <= 12);
    }
};

/// @brief 切り替え時だけ表示される確認・再開・捕捉表示も調べる
void transitions()
{
    av::Game game;
    assert(Frame(game).contains("PRESS START BUTTON") && !Frame(game).contains("作戦開始"));
    game.page = av::Page::MainMenu;
    for (int choice = 0; choice < av::k_menuCount; ++choice)
    {
        game.cursor = choice;
        for (bool pad : {false, true})
        {
            game.pad = pad;
            game.timer = pad ? .9f : 0.f;
            const Frame menu(game);
            assert(menu.arrows == 1 && menu.contains("Alt+F4") && !menu.contains("PRESS START BUTTON"));
            assert(menu.contains(pad ? "十字キー" : "Enter") && menu.contains("戻る"));
            assert(!menu.contains(pad ? "Esc" : "十字キー"));
            constexpr const char *tips[]{"救援航空隊", "単独飛行", "画面と操縦", "ハイスコア", "DEBUG", "ウィンドウ"};
            assert(menu.contains(tips[choice]));
            for (auto name : {"作戦開始", "大渓谷練習", "設定", "ランキング", "ステージ選択", "終了"})
                assert(menu.contains(name));
        }
    }
    game.notice = "記録を保存できませんでした";
    game.noticeTime = 2;
    const Frame warning(game);
    assert(warning.contains(game.notice) && !warning.contains("ウィンドウ") && warning.contains("戻る"));
    game = {};
    game.page = av::Page::Settings;
    game.confirming = true;
    game.timer = 3.5f;
    assert(Frame(game).contains("11.5s"));
    game.page = av::Page::Pause;
    game.resume = 0.6f;
    const Frame resume(game);
    assert(resume.contains("0.6s") && resume.captions.size() == 1);
    game.page = av::Page::Fly;
    game.enemies.emplace_back();
    auto &enemy = game.enemies.back();
    enemy.locked = enemy.tracking = true;
    enemy.hp = 100;
    enemy.screen = {0.5f, 0.5f, 300};
    const int gold = static_cast<int>(av::Tint::Gold);
    assert(Frame(game).lines[gold] == 4);
    enemy.screen.x = 1.2f;
    assert(Frame(game).lines[gold] == 2);
    enemy.hp = 0;
    assert(Frame(game).lines[gold] == 0);
    game.practice = true;
    assert(!Frame(game).contains("BEST"));
    game.stage = 6;
    game.s = 5600;
    assert(Frame(game).contains("隔壁"));
    game.s = 6000;
    assert(!Frame(game).contains("隔壁"));
    game.s = 5120;
    assert(Frame(game).contains("導水路"));
    game.s = 8640;
    assert(Frame(game).contains("発電区画"));
    game.s = 11100;
    assert(Frame(game).contains("出口通路"));
    game.s = 9700;
    assert(Frame(game).contains("右へ"));
    game.s = 10000;
    assert(Frame(game).contains("下へ"));
    game.s = 10250;
    assert(Frame(game).contains("左へ"));
    game.s = 10500;
    assert(Frame(game).contains("上へ"));
    game.stage = 2;
    game.speed = 145;
    game.s = 5580;
    game.practice = false;
    assert(!Frame(game).contains("右へ"));
    game.practice = true;
    assert(Frame(game).contains("右へ") && Frame(game).contains("減速推奨"));
    game.s = 6090;
    assert(Frame(game).contains("左へ"));
    game.s = 7310;
    assert(Frame(game).contains("降下"));
    game.s = 8500;
    game.pursuit = 1;
    game.pursuitTime = 12;
    auto &ace = game.enemies.emplace_back();
    ace.kind = av::Kind::Ace;
    ace.p.s = 8900;
    ace.shielded = true;
    assert(Frame(game).contains("400 m") && Frame(game).contains("300 m以内へ"));
    ace.shielded = false;
    ace.p.s = 8760;
    assert(Frame(game).contains("捕捉可能"));
    game.enemies.clear();
    game.pursuit = 0;
    game.s = 4200;
    game.mission = 1;
    game.missionTime = 0.6f;
    assert(Frame(game).contains("前方に三機"));
    game.mission = 2;
    game.radioTime = 3;
    game.radio = "輸送機より先導機へ　光環を３つ通って航路を示せ";
    const Frame radio(game);
    assert(radio.contains("輸送機より先導機へ") && radio.contains("航路を示せ") && !radio.contains("　"));
    game.practice = false;
    game.mission = 2;
    game.branchTime = 4;
    game.spawned = 10;
    game.kills = 5;
    assert(game.automatic() == 1 && Frame(game).contains("A    自動選択予定"));
    game.kills = 4;
    assert(game.automatic() == 2 && Frame(game).contains("B    自動選択予定"));
    game.kills = 10;
    game.mission = 3;
    assert(game.automatic() == 2);
}

/// @brief 飛行中の３分岐、攻撃順、残光誘導、全ページの上下切替を検査する
void campaign()
{
    av::Game game;
    game.page = av::Page::Fly;
    for (int id : {2, 8, 14})
    {
        game.stage = id;
        game.mission = 2;
        game.rings = 2;
        game.branchTime = 2.4f;
        game.guidedCount = 2;
        game.acesCleared = true;
        game.successes = 6;
        game.kills = game.spawned = 10;
        for (int branch = 0; branch < 3; ++branch)
        {
            game.branchChoice = branch;
            const Frame frame(game);
            assert(frame.contains("航路分岐") && frame.contains("2.4s") && frame.contains("残光誘導"));
            assert(frame.contains(branch == 0 ? "自動選択予定" : "手動選択"));
            assert(frame.contains(id == 2 ? "市街救援" : id == 8 ? "高高度侵攻" : "正面突破"));
            assert(frame.contains(id == 2 ? "雲上突破" : id == 8 ? "低空侵攻" : "隠密侵攻"));
            if (id != 2)
                assert(frame.contains(id == 8 ? "幽霊艦隊" : "極光観測基地"));
        }
        game.branchTime = 0;
        assert(!Frame(game).contains("航路分岐"));
    }
    game.enemies.resize(3);
    game.enemies[0].kind = av::Kind::Gun;
    game.enemies[1].kind = av::Kind::Vent;
    game.enemies[2].kind = av::Kind::Core;
    for (int id : {7, 8, 12, 13})
    {
        game.stage = id;
        game.mission = 1;
        for (auto &enemy : game.enemies)
            enemy.hp = enemy.maxHp = 100;
        if (id == 7)
            assert(Frame(game).contains("主砲を破壊"));
        game.enemies[0].hp = 0;
        assert(Frame(game).contains("左右の"));
        game.enemies[1].hp = 0;
        assert(Frame(game).contains("中枢を破壊"));
    }
    av::Session session;
    session.stage_select(1);
    for (int cursor = 0; cursor < av::k_stageCount; ++cursor)
    {
        const int id = av::k_order[cursor];
        const Frame frame(session.g);
        assert(session.g.cursor == cursor && frame.contains(av::k_stage[id]));
        assert(frame.contains(av::k_code[id]) && frame.contains("全21面"));
        av::Input input{};
        input.down = true;
        session.update(input, 1.f / 60);
    }
    assert(session.g.cursor == 0);
}

/// @brief 移動中も照準の中心を保ち、通常と閃航で四隅の幅と線幅を切り替える
void reticle_size()
{
    av::Game game;
    game.page = av::Page::Fly;
    game.sight.screen = {.36f, .64f, 618};
    for (bool special : {false, true})
    {
        game.special = special;
        const float half = special ? 43.2f * std::sqrt(3.f) : 8.f;
        std::array<int, 4> corners{};
        const auto line = [&](float x, float y, float u, float v, float width, av::Tint tint)
        {
            if (tint != av::Tint::Cyan)
                return;
            const float dx = (u - game.sight.screen.x) * 960, dy = (v - game.sight.screen.y) * 540;
            assert(std::abs(std::abs(dx) - half) < .001f && std::abs(std::abs(dy) - half) < .001f);
            assert(std::abs(width * 540 - (special ? 2.3f : 1.2f)) < .001f);
            const float length = std::hypot((u - x) * 960, (v - y) * 540);
            assert(std::abs(length - (special ? half * .33f : 4.f)) < .001f);
            ++corners[(dx > 0 ? 1 : 0) + (dy > 0 ? 2 : 0)];
        };
        av::Interface{}.draw(game, line, [](const av::MenuElement &) {});
        for (int n : corners)
            assert(n == 2);
    }
}

/// @brief 撮影用の全状態でも入力機器の切り替えや順位表が上限を超えないことを確認する
void previews()
{
    std::array<bool, static_cast<int>(av::Page::Failed) + 1> pages{};
    for (bool pad : {false, true})
    {
        for (int i = 0; i <= 61; ++i)
        {
            av::Session session;
            assert(av::preview_screen(session, i, pad));
            auto &game = session.g;
            pages.at(static_cast<int>(game.page)) = true;
            assert(!session.save && !session.insert && !session.display && game.pad == pad);
            const Frame screen(game);
            if (i == 18)
                assert(std::count(screen.captions.begin(), screen.captions.end(), "2026-01-01 12:34") == 10);
            if (i == 23)
                assert(screen.contains("この航路の記録はありません"));
            if (i == 24)
                assert(screen.contains("誘導弾接近") && screen.contains(pad ? "[ Y ]" : "[ Space ]") &&
                       screen.contains("! HP"));
            if (i == 28 || i == 52 || i == 53)
            {
                const int first = i == 28 ? 0 : i == 52 ? 7 : 14;
                for (int n = first; n < first + 7; ++n)
                    assert(screen.contains(av::k_stage[av::k_order[n]]));
                assert(screen.contains(pad ? "十字キー" : "Enter"));
            }
            if (i >= 29 && i <= 35)
                assert(game.stage == i - 28 && game.page == av::Page::Fly && screen.contains("DEBUG") &&
                       !screen.contains("BEST"));
            if (i >= 38 && i <= 51)
                assert(game.stage == i - 30 && game.page == av::Page::Fly && screen.contains("DEBUG") &&
                       screen.contains(av::k_code[game.stage]) && !screen.contains("BEST"));
            if (i == 13 || i == 54 || i == 55)
                assert(game.page == av::Page::Fly && screen.contains("航路分岐"));
            if (i == 15 || i == 56 || i == 57)
                assert(screen.contains(i == 15 ? "全船帰還" : i == 56 ? "航路再開" : "残された航跡"));
            if (i == 60 || i == 61)
            {
                assert(screen.contains("中間リザルト") && screen.contains(i == 60 ? "救援成功" : "未達成"));
                assert(screen.contains(i == 60 ? "+020750" : "+010200"));
                assert(screen.contains(i == 60 ? "37/40" : "10/20"));
                assert(screen.contains(i == 60 ? "地下基地" : "夕暮れの艦隊戦"));
                assert(screen.contains(i == 60 ? "夕暮れの艦隊戦" : "砂漠地帯"));
                assert(!game.maxCombo && !game.kills && !game.guided);
                const float left = game.interim.remaining;
                session.page(av::Page::Pause);
                session.update({}, 1);
                assert(game.interim.remaining == left && !Frame(game).contains("中間リザルト"));
                session.page(av::Page::Fly);
                game.points += 500;
                game.notice = "閃航";
                game.noticeTime = 1;
                session.update({}, .05f);
                const Frame resumed(game);
                assert(resumed.contains("閃航") && resumed.contains(i == 60 ? "+020750" : "+010200"));
                for (int tick = 0; tick < 220; ++tick)
                    session.update({}, 1.f / 60);
                assert(game.interim.remaining == 0 && !Frame(game).contains("中間リザルト"));
            }
            if (i == 59)
            {
                assert(screen.contains("巡洋艦撃沈") && screen.contains("左右の装甲を破壊"));
                assert(!screen.contains("緊急任務"));
                const auto vents =
                    std::erase_if(game.enemies, [](const av::Enemy &e) { return e.kind == av::Kind::Vent; });
                assert(vents == 2 && Frame(game).contains("中枢を破壊"));
            }
            if (i == 17)
                assert(screen.contains("12 / 14") && screen.contains("6 船団") && screen.contains("全船帰還"));
            if (i == 36 || i == 37)
                assert(screen.contains("ステージ選択へ"));
            if (i == 27)
                assert(screen.contains("∞") && screen.contains("輸送機より先導機へ"));
        }
    }
    assert(std::all_of(pages.begin(), pages.end(), [](bool covered) { return covered; }));
    av::Session session;
    assert(!av::preview_screen(session, -1, false) && !av::preview_screen(session, 62, true));
}
} // namespace

/// @brief 全ページに対し複数の入力機器、ステージ、警報、成績、各種設定を組み合わせる
int main()
{
    transitions();
    campaign();
    reticle_size();
    previews();
    av::Game game;
    for (int i = 0; i < 20; ++i)
        game.records.push_back({i, i % 3, 1 + i % 2, i % 5, "2026-01-01 12:34", 80});
    game.enemies.resize(15);
    for (int i = 0; i < 15; ++i)
    {
        auto &enemy = game.enemies[i];
        enemy.hp = 20;
        enemy.locked = i < 12;
        enemy.tracking = i < 6;
        enemy.warning = i >= 12;
        enemy.screen = {0.1f + i * 0.05f, 0.5f, 30};
    }
    game.page = av::Page::Fly;
    game.hudReveal = av::k_hudReveal;
    assert(Frame(game).captions.empty());
    game.hudReveal = 0;
    game.page = av::Page::Launch;
    game.stage = 1;
    for (int n = 0; n <= 1500; ++n)
    {
        game.timer = n / 60.f;
        const Frame frame(game);
        if (n == 660 || n == 780 || n == 900)
        {
            const int first = n == 660 ? 3 : n == 780 ? 10 : 16;
            for (int i = first; i < first + 4; ++i)
                assert(frame.contains(av::k_stage[i]));
        }
        if (n == 900)
        {
            assert(frame.contains("全21面") && frame.contains("３分岐"));
            for (int id : av::k_order)
                assert(std::find(frame.captions.begin(), frame.captions.end(), av::k_code[id]) != frame.captions.end());
        }
    }
    int frames = 0;
    int peak = 0;
    for (int page = 0; page <= static_cast<int>(av::Page::Failed); ++page)
    {
        game.page = static_cast<av::Page>(page);
        for (int i = 0; i < av::k_stageCount * 4; ++i)
        {
            game.stage = av::k_order[i % av::k_stageCount];
            game.branchTime = game.branch_index() >= 0 ? 2.f : 0.f;
            game.goal = game.progress = game.stage == 6 ? 1500 : 100;
            game.enemies[0].kind = game.stage == 7 ? av::Kind::Core : av::Kind::Fighter;
            game.enemies[1].kind = game.stage == 7 && i % 2 == 0 ? av::Kind::Vent : av::Kind::Fighter;
            game.craft = i % 3;
            game.pad = i % 2 != 0;
            game.route = i % 3;
            game.practice = i % 5 == 0;
            game.cursor = i % (game.page == av::Page::MainMenu      ? av::k_menuCount
                               : game.page == av::Page::StageSelect ? av::k_stageCount
                                                                    : 8);
            game.gauge = i % 2 == 0 ? 100.0f : 18.0f;
            game.hp = i % 2 == 0 ? 2 : 100;
            game.invincible = static_cast<float>(i % 3);
            game.combo = i;
            game.mission = (i / 2) % 4;
            game.deadline = 6;
            game.special = i % 3 == 0;
            game.terrainWarning = static_cast<float>(i % 2);
            game.warning = static_cast<float>(i % 4);
            game.timer = i * 0.2f;
            game.settings.resolution = game.settings.quality = game.settings.shake = i % 3;
            game.notice = "任務成功";
            game.radio = "管制";
            game.noticeTime = game.radioTime = i % 2 == 0 ? 0.0f : 1.0f;
            const Frame frame(game);
            peak = std::max(peak, frame.widgets);
            ++frames;
        }
    }
    std::printf("Interface: %d frames passed, peak %d widgets\n", frames, peak);
    return 0;
}
