#pragma once

#include "Session.h"

#include <array>

namespace av
{
/// @brief 定点撮影用の状態をメモリ内にだけ構成する。実際の記録の読み込みと保存は行わない
inline bool preview_screen(Session &a_session, int a_number, bool a_pad)
{
    // 撮影時も通常の集計を通して直前の区間と現在の空域を分ける
    if (a_number == 60 || a_number == 61)
    {
        auto &g = a_session.g;
        const bool success = a_number == 60;
        a_session.stage(success ? 6 : 8);
        a_session.page(Page::Fly);
        g.pad = a_pad;
        g.points = success ? 15750 : 8200;
        g.kills = success ? 37 : 10;
        g.spawned = success ? 40 : 20;
        g.maxCombo = success ? 16 : 6;
        g.mission = success ? 2 : 3;
        g.hit = !success;
        g.rings = success ? 3 : 0;
        g.guided = success;
        a_session.finish(100);
        g.interim.remaining = k_interimDuration - 1;
        return true;
    }
    // 既存の撮影番号を維持し、新しい14面と選択の２・３ページ目を末尾に追加する
    if (a_number >= 28 && a_number <= 53)
    {
        const int stage = a_number >= 52                     ? k_order[(a_number - 51) * 7]
                          : a_number >= 38                   ? a_number - 30
                          : a_number >= 29 && a_number <= 35 ? a_number - 28
                                                             : 5;
        a_session.stage_select(stage);
        a_session.g.pad = a_pad;
        if (a_number == 28 || a_number >= 52)
            return true;
        Input start{};
        start.ok = true;
        start.pad = a_pad;
        a_session.update(start, 1.f / 60);
        if (a_number == 36)
            a_session.page(Page::Pause, 2);
        if (a_number == 37)
        {
            auto &g = a_session.g;
            g.s = g.length;
            g.grade = 87;
            g.rank = Session::rank(static_cast<float>(g.grade));
            g.points = 19400;
            g.spawned = 24;
            g.kills = 19;
            g.maxCombo = 10;
            g.mission = 2;
            a_session.flight.camera(g, a_session.course, 0);
            a_session.page(Page::Result);
        }
        return true;
    }
    // ボスと左右の部位は本番の任務イベントで生成する
    if (a_number == 59)
    {
        a_session.stage(8);
        a_session.page(Page::Fly);
        auto &g = a_session.g;
        g.s = 2450;
        g.points = 32800;
        Input input{};
        input.pad = a_pad;
        a_session.update(input, 1.f / 60);
        return true;
    }
    constexpr std::array k_pages{
        Page::Title,    Page::MainMenu, Page::Select,  Page::Confirm, Page::Launch,  Page::Fly,    Page::Pause,
        Page::Settings, Page::Retry,    Page::Quit,    Page::Respawn, Page::Clear,   Page::Grade,  Page::Fly,
        Page::Transit,  Page::Ending,   Page::Credits, Page::Result,  Page::Ranking, Page::Failed, Page::Settings,
        Page::Settings, Page::Pause,    Page::Ranking, Page::Fly,     Page::Result,  Page::Quit,   Page::Fly};
    const int screen = a_number == 58                     ? 4
                       : a_number == 56 || a_number == 57 ? 15
                       : a_number == 54 || a_number == 55 ? 13
                                                          : a_number;
    if (screen < 0 || screen >= static_cast<int>(k_pages.size()))
        return false;
    auto &g = a_session.g;
    a_session.stage(a_number == 54 ? 8 : a_number == 55 ? 14 : k_pages[screen] == Page::Launch ? 1 : 2);
    a_session.page(k_pages[screen]);
    g.pad = a_pad;
    g.timer = a_number == 58 ? 14.8f : .8f;
    g.previous = a_number == 26 ? Page::Pause : Page::MainMenu;
    g.practice = a_number == 6 || a_number == 8 || a_number == 25;
    g.resume = a_number == 22 ? .6f : 0.f;
    g.confirming = a_number == 20 || a_number == 21;
    g.changingSize = a_number == 21;
    g.mission = 2;
    g.route = 1;
    g.points = 124600;
    g.stageBaseline = 74500;
    g.rank = 1;
    g.kills = 24;
    g.spawned = 27;
    g.maxCombo = 14;
    g.successes = 4;
    g.grade = 83;
    g.totalGrade = 83;
    if (g.page == Page::Ending || a_number == 17)
    {
        g.timer = 3.f;
        g.choices = {1, 2, 1};
        g.stagesCleared = 14;
        g.successes = a_number == 57 ? 5 : a_number == 56 ? 8 : 12;
        g.guidedCount = g.successes / 2;
    }
    if (g.page == Page::Failed)
        g.lives = 0;
    if (g.page == Page::Confirm)
        g.craft = 2;
    if (g.page == Page::Settings)
        g.cursor = 1;
    if (g.page == Page::Fly)
    {
        g.combo = 12;
        g.comboTime = 1.8f;
        g.gauge = 76;
        g.hp = 72;
        g.mission = 1;
        g.goal = 3;
        g.progress = 1;
        g.deadline = 4.5f;
        g.missionTime = 2;
        if (screen == 13)
        {
            g.mission = 2;
            g.s = g.length - 520;
            g.rings = 2;
            g.branchStarted = true;
            g.branchTime = 3;
            g.branchChoice = a_number == 54 ? 2 : 0;
            g.guidedCount = 2;
            g.successes = 6;
            g.acesCleared = g.stage == 14;
            a_session.flight.camera(g, a_session.course, 0);
        }
        if (a_number == 24)
        {
            g.hp = 15;
            g.warning = 1;
            g.gauge = 100;
        }
        if (a_number == 27)
        {
            g.special = true;
            g.radioTime = 2;
            g.radio = "輸送機より先導機へ　光環を３つ通って航路を示せ";
        }
    }
    if (a_number != 23)
        for (int i = 0; i < 10; ++i)
            g.records.push_back({157000 - i * 8300, i % 3, 1, i / 2, "2026-01-01 12:34", 90 - i * 2});
    return true;
}
} // namespace av
