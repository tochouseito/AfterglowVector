#ifdef NDEBUG
#undef NDEBUG
#endif
#include <array>
#include <cassert>
#include <cstdio>

#include "../Assets/Source/Native/ScenePlan.h"
#include "../Assets/Source/Native/Session.h"

namespace
{
using namespace av;

/// @brief 敵編成に依存しない評価の境界と、先読みした全候補の寿命を検証する
void boundaries()
{
    Game g;
    g.page = Page::Fly;
    g.stage = 2;
    g.mission = 2;
    g.spawned = 60;
    g.kills = 30;
    assert(g.automatic() == 1);
    --g.kills;
    assert(g.automatic() == 2);
    g.stage = 8;
    g.guidedCount = 1;
    g.kills = 45;
    assert(g.automatic() == 1 && g.next_flight() == 10);
    g.guided = true;
    assert(g.next_flight() == 9);
    --g.kills;
    assert(g.automatic() == 2 && g.next_flight() == 11);
    g.stage = 14;
    g.successes = 5;
    g.kills = 48;
    assert(g.automatic() == 1 && g.next_flight() == 16);
    g.acesCleared = true;
    assert(g.next_flight() == 15);
    --g.successes;
    --g.kills;
    assert(g.automatic() == 2 && g.next_flight() == 17);
    g.guidedCount = 6;
    g.successes = 10;
    g.rank = 1;
    assert(g.ending() == 0);
    g.rank = 2;
    assert(g.ending() == 1);
    g.rank = 1;
    --g.guidedCount;
    assert(g.ending() == 1);
    g.successes = 7;
    assert(g.ending() == 1);
    --g.successes;
    assert(g.ending() == 2);
    for (int stage : k_order)
    {
        assert(k_order[stage_cursor(stage)] == stage);
        g.stage = stage;
        g.length = k_length[stage];
        g.s = g.length - 1;
        g.debugPlay = true;
        assert(!g.next_flight() && g.branch_index() < 0);
        ScenePlan solo(g);
        assert(std::count(solo.wanted.begin(), solo.wanted.end(), true) == 1);
        g.debugPlay = false;
    }
}

/// @brief 全組み合わせで独立した期待経路を組み立て、実際に各区間の完了処理を経由する
void path(int a_mask, int a_secret)
{
    Session s;
    s.begin();
    s.page(Page::Fly);
    auto &g = s.g;
    const int b1 = a_mask & 1, b2 = (a_mask >> 1) & 1, b3 = (a_mask >> 2) & 1;
    const int expected[] = {
        1,       2,       3 + b1, 5 + b1, 8, (a_secret & 1) ? 9 : 0, 10 + b2, 12 + b2, 14, (a_secret & 2) ? 15 : 0,
        16 + b3, 18 + b3, 20,     21,     7};
    int count = 0;
    for (int id : expected)
    {
        if (!id)
            continue;
        assert(g.page == Page::Fly && g.stage == id);
        g.s = g.length - 1;
        g.spawned = g.kills = 30;
        g.maxCombo = 10;
        g.mission = (id == 14 && !(a_secret & 2)) ? 3 : 2;
        g.acesCleared = id == 14 && g.mission == 2;
        g.guided = g.guidance_stage() && (id > 8 || (a_secret & 1)) && g.mission == 2;
        g.bossKilled = id == 7;
        int branch = g.branch_index();
        if (branch >= 0)
            g.branchChoice = 1 + ((a_mask >> branch) & 1);
        const ScenePlan plan(g);
        s.finish(.25f);
        ++count;
        assert(g.stagesCleared == count);
        assert(plan.wanted[ScenePlan::area(g.stage)]);
        if (id != 7)
            assert(g.clearedStage == id && g.s == .25f);
    }
    assert(g.visitedS1 == bool(a_secret & 1) && g.visitedS2 == bool(a_secret & 2));
    assert(g.page == Page::Clear && g.route == 1 + b1);
    s.update({}, 2.1f);
    Input confirm{};
    confirm.ok = true;
    s.update(confirm, .016f);
    assert(s.insert && g.page == Page::Ending && g.totalGrade == int(s.sum / count));
    s.begin();
    assert(!g.visitedS1 && !g.visitedS2 && !g.stagesCleared && !g.guidedCount && !g.successes);
    for (int choice : g.choices)
        assert(choice == 0);
}

void window()
{
    Session s;
    s.stage(2);
    s.page(Page::Fly);
    auto &g = s.g;
    g.s = g.length - 615;
    s.combat.seek(g);
    Input steer{};
    steer.x = .65f;
    s.update(steer, .016f);
    assert(g.branchTime > 3.9f && !g.branchChoice);
    Input select{};
    select.routeLeft = true;
    s.update(select, .016f);
    assert(g.branchChoice == 1);
    s.page(Page::Pause);
    const float time = g.branchTime;
    s.update({}, .5f);
    assert(g.branchTime == time);
    s.page(Page::Fly);
    for (int i = 0; i < 248; ++i)
        s.update({}, 1.f / 60);
    assert(g.stage == 2 && !g.branchTime && g.selected_route() == 1);
    select.routeLeft = false;
    select.routeRight = true;
    s.update(select, .016f);
    assert(g.selected_route() == 1);
}
} // namespace

int main()
{
    boundaries();
    window();
    for (int route = 0; route < 8; ++route)
        for (int secret = 0; secret < 4; ++secret)
            path(route, secret);
    std::puts("8 routes x 4 optional-stage combinations passed");
}
