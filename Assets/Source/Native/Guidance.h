#pragma once
#include "Flight.h"

namespace av
{
/// @brief 各面の最終区間。通過点は軌跡を補間して評価する
struct Guidance
{
    std::vector<V> trail;
    float light{};
    std::array<bool, 3> crossed{};
    static bool available(const Game &g)
    {
        return g.stage >= 2 && g.stage <= 6 && g.mission == 2 && g.s >= g.length - 1500;
    }
    static V ring(const Game &g, int n)
    {
        return {n == 0 ? -4.f : n == 1 ? 4.f : 0.f, 0, g.length - 1200 + 400 * n};
    }
    void update(Game &g, V before, float dt)
    {
        if (!available(g))
            return;
        V p{g.x, g.y, g.s};
        light = std::max(0.f, light - dt);
        if (trail.empty())
        {
            g.radio = "輸送機より先導機へ　光環を３つ通って航路を示せ";
            g.radioTime = 3;
        }
        if (trail.empty() || g.s - trail.back().s >= 3)
            trail.push_back(p);
        for (int n = 0; n < 3; ++n)
        {
            V r = ring(g, n);
            if (crossed[n] || before.s >= r.s || p.s < r.s)
                continue;
            crossed[n] = true;
            V at = offset(before, offset(p, before, -1), (r.s - before.s) / (p.s - before.s));
            if (std::hypot(at.x - r.x, at.y) > 3)
                continue;
            ++g.rings;
            light = 1;
            if (g.rings == 3 && !g.guided)
            {
                g.guided = true;
                g.points += 2000;
                g.radio = "残光誘導成功   +2,000    輸送機、進入開始";
                g.radioTime = 3;
            }
        }
    }
};
} // namespace av
