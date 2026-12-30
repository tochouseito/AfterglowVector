#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <span>

#include "../Assets/Source/Native/Records.h"

/// @brief 2世代の選択・破損時の復旧・同点と経路の扱いを実ファイルを使わず検証する
int main()
{
    av::Game game;
    av::Records records;
    records.load(game, {}, {});
    assert(game.records.empty() && game.best == 0 && game.notice.empty());
    game.route = 1;
    game.points = 5000;
    game.rank = 1;
    game.totalGrade = 80;
    game.practice = true;
    records.insert(game);
    game.practice = false;
    game.debugPlay = true;
    records.insert(game);
    game.debugPlay = false;
    game.lost = true;
    records.insert(game);
    game.lost = false;
    game.page = av::Page::Failed;
    records.insert(game);
    assert(game.records.empty());

    // 同点・同評価は先着順。後着でも評価点が高ければ上位になる
    game.page = av::Page::Result;
    records.insert(game);
    game.craft = 1;
    records.insert(game);
    game.totalGrade = 82;
    game.craft = 2;
    records.insert(game);
    assert(game.records.size() == 3);
    assert(game.records[0].craft == 2 && game.records[1].craft == 0 && game.records[2].craft == 1);
    const auto first = records.encode(game);
    assert(records.slot() == 0);

    for (int i = 1; i <= 25; ++i)
    {
        game.points = 4000 + i;
        game.route = 1;
        records.insert(game);
        game.points = 6000 + i;
        game.route = 2;
        records.insert(game);
    }
    assert(game.records.size() == 20 && game.records.front().points == 6025 && game.records.back().points == 4019);
    assert(game.best == 6025);
    game.route = 0;
    assert(records.best(game) == 6025);
    game.route = 1;
    assert(records.best(game) == 5000);

    // 書き込みに失敗しても正常だったスロットを上書きしない
    game.settings = {2, 0, 2, false, true, false, false};
    const auto second = records.encode(game);
    assert(records.slot() == 1);
    records.failed();
    records.failed();
    assert(records.slot() == 0);
    const auto retry = records.encode(game);
    assert(retry == second && records.slot() == 1);
    av::Game loaded;
    records.load(loaded, first, second);
    assert(records.slot() == 1 && loaded.records.size() == 20 && loaded.best == 6025 && loaded.notice.empty());
    const auto &settings = loaded.settings;
    assert(settings.resolution == 2 && settings.quality == 0 && settings.shake == 2);
    assert(!settings.vsync && settings.invert && !settings.bank && !settings.rumble);
    assert(settings.frame_limit(false) == 120 && settings.frame_limit(true) == 60);
    assert(loaded.records[10].date.size() == 16 && loaded.records[10].grade == 82);
    assert(loaded.records[10].craft == 2 && loaded.records[11].craft == 0);
    const auto third = records.encode(loaded);
    records.load(loaded, third, second);
    assert(records.slot() == 0 && loaded.records.size() == 20);

    for (std::size_t i = 0; i < second.size(); ++i)
    {
        auto bad = second;
        bad[i] ^= std::byte{0x80};
        records.load(loaded, first, bad);
        assert(records.slot() == 0 && loaded.records.size() == 3 && loaded.best == 5000 && loaded.noticeTime > 0);
        records.load(loaded, first, std::span(second).first(i));
        assert(records.slot() == 0 && loaded.records.size() == 3 && loaded.best == 5000);
        records.load(loaded, bad, bad);
        assert(loaded.records.empty() && loaded.best == 0 && settings.resolution == 0 && settings.vsync);
    }

    // 検査値が正しくても設定や順位表の範囲が不正なら前回分を使う
    game.settings.shake = 10;
    records.load(loaded, first, records.encode(game));
    assert(loaded.records.size() == 3);
    game.settings.shake = 1;
    game.records[2].route = 3;
    records.load(loaded, first, records.encode(game));
    assert(loaded.records.size() == 3);
    std::printf("Records: two generations, top 10 per route, %zu recovery checks passed\n", second.size() * 3);
    return 0;
}
