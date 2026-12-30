#pragma once

#include "Session.h"

#include <array>

namespace av
{
/// @brief 定点撮影用の状態をメモリ内にだけ構成する。実際の記録の読み込みと保存は行わない
inline bool preview_screen(Session &a_session, int a_number, bool a_pad)
{
    // 28 は選択画面、29～35 は実際の出撃入力直後、36・37 は中断と結果
    if (a_number >= 28 && a_number <= 37)
    {
        const int stage = a_number >= 29 && a_number <= 35 ? a_number - 28 : 5;
        a_session.stage_select(stage);
        a_session.g.pad = a_pad;
        if (a_number == 28)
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
    constexpr std::array k_pages{
        Page::Title,    Page::MainMenu, Page::Select,  Page::Confirm, Page::Launch,  Page::Fly,    Page::Pause,
        Page::Settings, Page::Retry,    Page::Quit,    Page::Respawn, Page::Clear,   Page::Grade,  Page::Branch,
        Page::Transit,  Page::Ending,   Page::Credits, Page::Result,  Page::Ranking, Page::Failed, Page::Settings,
        Page::Settings, Page::Pause,    Page::Ranking, Page::Fly,     Page::Result,  Page::Quit,   Page::Fly};
    if (a_number < 0 || a_number >= static_cast<int>(k_pages.size()))
        return false;
    auto &g = a_session.g;
    a_session.stage(k_pages[a_number] == Page::Launch ? 1 : 2);
    a_session.page(k_pages[a_number]);
    g.pad = a_pad;
    g.timer = .8f;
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
    g.totalGrade = 423;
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
