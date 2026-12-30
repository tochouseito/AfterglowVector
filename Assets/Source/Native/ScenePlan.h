#pragma once

#include "GameTypes.h"
#include <array>

namespace av
{
/// @brief Main は常駐。各画面の描画先と先に確保する空域を決める
struct ScenePlan
{
    static constexpr int k_main = 0, k_title = 1, k_carrier = 2, k_count = 10;
    static constexpr int area(int a_stage)
    {
        return 2 + a_stage;
    }
    int current{};
    std::array<bool, k_count> wanted{}, required{};

    explicit ScenePlan(const Game &g)
    {
        const bool menu = g.page == Page::MainMenu;
        const bool select = g.page == Page::Select || g.page == Page::Confirm;
        const bool options = (g.page == Page::Settings || g.page == Page::Quit) && g.previous == Page::MainMenu;
        if (g.page == Page::Title || g.page == Page::Credits || (menu && g.menuTime < k_blackStart))
        {
            current = k_title;
            if (g.page != Page::Credits)
                wanted[k_carrier] = true;
        }
        else if (g.page == Page::StageSelect)
        {
            current = k_carrier;
            wanted[area(g.cursor + 1)] = true;
        }
        else if (menu || select || options || g.page == Page::Launch)
        {
            current = k_carrier;
            if (select || g.page == Page::Launch)
                wanted[area(g.practice ? 2 : 1)] = true;
            if (g.page == Page::Launch)
                required[area(g.stage)] = true;
        }
        else if (g.page == Page::Ranking)
        {
            current = k_main;
            if (g.previous == Page::MainMenu)
                wanted[k_carrier] = true;
        }
        else
        {
            current = area(g.stage);
            if (g.stage == 7 && g.clearedStage == 6 && g.s < 400)
                wanted[area(6)] = true;
            if (g.next_flight() && g.s >= g.length - 3600)
                wanted[area(g.next_flight())] = true;
            else if (!g.single_stage() && g.stage < 7 && g.length > 0 && g.s >= g.length - 1500)
            {
                if (g.stage == 2)
                {
                    wanted[area(3)] = wanted[area(4)] = true;
                }
                else
                    wanted[area(g.stage == 1 ? 2 : g.stage <= 4 ? g.stage + 2 : 7)] = true;
            }
            if (g.page == Page::Ending)
                wanted[k_title] = true;
        }
        required[current] = true;
        for (int i = 0; i < k_count; ++i)
            wanted[i] |= required[i];
    }
};
} // namespace av
