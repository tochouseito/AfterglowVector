#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>

#include "Course.h"
#include "GameTypes.h"

namespace av
{
/// @brief 経路上の一面を進める。再入不可。呼び出し間に Game 内のポインタを保持しない
class Combat
{
  public:
    /// @brief 定点撮影時に限り、開始位置より前の編隊を読み飛ばす
    void seek(const Game &g)
    {
        while (m_next < std::size(k_encounters))
        {
            const auto &e = k_encounters[m_next];
            if (e.stage > g.stage || (e.stage == g.stage && e.distance >= g.s))
                break;
            ++m_next;
        }
    }
    /// @brief 新規進入時のみ実行する。機体・得点・残機とゲージは呼び出し側が引き継ぐ
    void reset(Game &a_game)
    {
        m_next = 0;
        m_order = m_aceId = 0;
        a_game.pursuit = 0;
        a_game.pursuitTime = 0;
        m_random = 12345u + static_cast<unsigned>(a_game.stage);
        m_age = 0.0;
        m_escape = -1;
        m_blast = 0;
        m_gun = m_salvo = m_acquire = 0.0f;
        a_game.combo = a_game.maxCombo = a_game.kills = a_game.spawned = 0;
        a_game.progress = a_game.goal = a_game.mission = 0;
        a_game.warning = a_game.comboTime = a_game.reload = a_game.missionTime = a_game.deadline = 0.0f;
        a_game.bossKilled = false;
        if (a_game.stage == 14)
            a_game.acesCleared = false;
        a_game.shots.clear();
        a_game.shots.reserve(k_maxShots);
        a_game.enemies.clear();
        a_game.enemies.reserve(k_maxEnemies);
        a_game.flashes.clear();
        a_game.flashes.reserve(k_maxFlashes);
    }

    /// @brief 復帰時に進行中の任務や出現履歴を保持し、自弾と至近の敵弾を消す
    void respawn(Game &a_game)
    {
        const auto ship = position(a_game);
        std::erase_if(a_game.shots, [ship](const Shot &s) { return !s.hostile || length2(sub(s.p, ship)) <= 2500.0f; });
        for (auto &enemy : a_game.enemies)
        {
            unlock(enemy);
        }
        a_game.warning = a_game.comboTime = a_game.reload = 0.0f;
        a_game.combo = 0;
        a_game.ammo = 12;
        m_gun = m_salvo = m_acquire = 0.0f;
    }

    /// @brief 飛行中に毎ステップ1回実行。投影と遮蔽の判定を同じ経路座標で受け取る
    template <class Project, class Blocked>
    void update(Game &a_game, const Input &a_input, float a_dt, float a_realDt, Project a_project, Blocked a_blocked)
    {
        auto &g = a_game;
        advance_timers(g, a_dt, a_realDt);
        emit_encounters(g, a_dt);
        advance_enemies(g, a_dt);
        int damage = g.terrainDamage;
        const bool evade = std::abs(g.roll) >= 60.0f && std::abs(g.roll) < 270.0f;
        for (auto &enemy : g.enemies)
        {
            enemy.screen = a_project(enemy.p);
            const V from = position(g);
            enemy.visible = !obstructed(g, enemy.p) && !a_blocked(from, enemy.p);
            if (enemy.kind == Kind::Ally || enemy.escaped)
            {
                continue;
            }
            if (length2(sub(enemy.p, from)) <= 36.0f)
            {
                damage = std::max(damage, 25);
            }
            fire_enemy(g, enemy);
        }

        acquire(g, a_realDt);
        if (a_input.missile && m_salvo <= k_epsilon)
        {
            launch(g);
        }
        if (a_input.gun && m_gun <= k_epsilon)
        {
            fire_gun(g, a_project);
        }

        // 最終時刻の命中を先に処理。敵配列は配置ID順を維持し、同時撃破の加点順を固定する
        move_shots(g, a_dt, evade, damage, a_blocked);
        resolve_hits(g);
        escape_tower(g, a_dt);
        check_mission(g);
        check_pursuit(g);
        std::erase_if(g.enemies, [](const Enemy &e) { return e.escaped || e.hp <= 0; });
        if (g.invincible <= 0.0f && damage > 0)
        {
            g.hp = std::max(0, g.hp - damage);
            g.invincible = 0.50f;
            g.damageTime = 0.30f;
            g.hit = true;
            g.combo = 0;
            g.comboTime = 0.0f;
        }
        if (g.s >= g.length)
        {
            g.shots.clear();
            g.enemies.clear();
        }
    }

  private:
    static constexpr std::size_t k_maxShots = 96;
    static constexpr std::size_t k_maxEnemies = 24;
    static constexpr std::size_t k_maxFlashes = 16;
    static constexpr float k_epsilon = 0.00001f;
    static constexpr float k_pursuitStart = 8400.f, k_pursuitEnd = 10200.f;
    static constexpr float k_aceLead = 520.f, k_aceSpeed = 100.f, k_breakRange = 300.f;
    // 内部ID順の任務制限時間（秒）。地下基地は隔壁の通過距離で判定
    static constexpr float k_limits[] = {0,  10, 6,  12, 10, 12, 0, 10, 16, 12, 8,
                                         10, 20, 18, 12, 10, 12, 7, 9,  8,  10, 12};
    static_assert(std::size(k_limits) == std::size(k_length));
    struct Profile
    {
        int hp;
        int points;
        float interval;
        float radius;
        bool missile;
    };
    // Kind の順。環塔は左右の砲塔・放熱器を経て中枢を攻撃
    inline static constexpr Profile k_profile[] = {
        {100, 100, 3, 4, false},  {100, 250, 4, 4, true},  {300, 500, 5, 9, true}, {50, 50, 4, 3, false},
        {150, 200, 3, 4, false},  {100, 100, 2, 4, false}, {200, 400, 5, 7, true}, {400, 800, 4, 10, true},
        {800, 3000, 3, 11, true}, {200, 0, 0, 5, false},   {100, 0, 0, 6, false}};

    enum class Wave
    {
        Fighters,
        Hunters,
        Bombers,
        Drones,
        Helicopters,
        Turrets,
        Carrier,
        Intercept,
        Escort,
        Mission,
        Tower,
        Pursuit
    };

    struct Encounter
    {
        int stage;
        float distance;
        Wave wave;
    };

    // 距離順を維持し、大渓谷の狭窄部とトンネルの隔壁では回避用に空白区間を置く
    // 艦隊戦の巡洋艦と雷雲のエース隊は、残光誘導の開始前に撃破を狙える配置
    inline static constexpr Encounter k_encounters[] = {
        {1, 1000, Wave::Fighters},     {1, 2100, Wave::Fighters},     {1, 3150, Wave::Fighters},
        {1, 4000, Wave::Mission},      {1, 5500, Wave::Bombers},      {1, 6850, Wave::Fighters},
        {1, 8000, Wave::Carrier},      {1, 8850, Wave::Fighters},     {1, 10000, Wave::Bombers},

        {2, 500, Wave::Fighters},      {2, 1200, Wave::Drones},       {2, 1950, Wave::Fighters},
        {2, 2500, Wave::Helicopters},  {2, 4200, Wave::Mission},      {2, 5150, Wave::Fighters},
        {2, 5900, Wave::Helicopters},  {2, 6600, Wave::Helicopters},  {2, k_pursuitStart, Wave::Pursuit},
        {2, 10600, Wave::Fighters},

        {3, 500, Wave::Fighters},      {3, 1600, Wave::Hunters},      {3, 2600, Wave::Fighters},
        {3, 3400, Wave::Turrets},      {3, 3900, Wave::Fighters},     {3, 5000, Wave::Mission},
        {3, 6800, Wave::Hunters},      {3, 7950, Wave::Fighters},     {3, 8800, Wave::Turrets},
        {3, 9250, Wave::Hunters},      {3, 10500, Wave::Fighters},    {3, 11500, Wave::Fighters},

        {4, 400, Wave::Drones},        {4, 1550, Wave::Fighters},     {4, 2550, Wave::Fighters},
        {4, 3450, Wave::Drones},       {4, 4650, Wave::Drones},       {4, 6000, Wave::Mission},
        {4, 7500, Wave::Fighters},     {4, 8650, Wave::Drones},       {4, 10050, Wave::Fighters},
        {4, 11400, Wave::Drones},

        {5, 400, Wave::Fighters},      {5, 1650, Wave::Helicopters},  {5, 2400, Wave::Turrets},
        {5, 3000, Wave::Fighters},     {5, 4300, Wave::Helicopters},  {5, 5650, Wave::Fighters},
        {5, 7000, Wave::Mission},      {5, 8300, Wave::Fighters},     {5, 9300, Wave::Helicopters},
        {5, 9800, Wave::Turrets},      {5, 10300, Wave::Fighters},    {5, 11500, Wave::Helicopters},
        {5, 12600, Wave::Fighters},

        {6, 300, Wave::Drones},        {6, 1450, Wave::Fighters},     {6, 2200, Wave::Turrets},
        {6, 2650, Wave::Drones},       {6, 3800, Wave::Fighters},     {6, 4600, Wave::Drones},
        {6, 5600, Wave::Mission},      {6, 7200, Wave::Fighters},     {6, 8350, Wave::Drones},
        {6, 8750, Wave::Turrets},      {6, 9200, Wave::Fighters},     {6, 11100, Wave::Drones},
        {6, 12500, Wave::Fighters},

        {7, 250, Wave::Fighters},      {7, 1000, Wave::Drones},       {7, 1750, Wave::Hunters},
        {7, 2500, Wave::Bombers},      {7, 3400, Wave::Fighters},     {7, 4000, Wave::Mission},
        {7, 5100, Wave::Hunters},      {7, 5750, Wave::Drones},       {7, 6600, Wave::Fighters},
        {7, 7400, Wave::Drones},       {7, 8100, Wave::Bombers},      {7, 8950, Wave::Hunters},
        {7, 10000, Wave::Tower},

        {8, 150, Wave::Fighters},      {8, 850, Wave::Carrier},       {8, 1500, Wave::Helicopters},
        {8, 2450, Wave::Mission},      {8, 5100, Wave::Fighters},

        {9, 200, Wave::Drones},        {9, 1050, Wave::Helicopters},  {9, 1800, Wave::Mission},
        {9, 3600, Wave::Hunters},

        {10, 200, Wave::Hunters},      {10, 1050, Wave::Fighters},    {10, 1950, Wave::Mission},
        {10, 3200, Wave::Drones},      {10, 4150, Wave::Hunters},

        {11, 150, Wave::Turrets},      {11, 800, Wave::Helicopters},  {11, 1650, Wave::Mission},
        {11, 2800, Wave::Bombers},     {11, 3700, Wave::Turrets},     {11, 4150, Wave::Fighters},

        {12, 200, Wave::Drones},       {12, 1250, Wave::Fighters},    {12, 2200, Wave::Hunters},
        {12, 3100, Wave::Mission},     {12, 6100, Wave::Drones},

        {13, 150, Wave::Helicopters},  {13, 950, Wave::Turrets},      {13, 1550, Wave::Fighters},
        {13, 2400, Wave::Turrets},     {13, 3350, Wave::Mission},     {13, 6050, Wave::Helicopters},

        {14, 200, Wave::Fighters},     {14, 1100, Wave::Drones},      {14, 2050, Wave::Mission},
        {14, 3950, Wave::Bombers},     {14, 5000, Wave::Fighters},

        {15, 150, Wave::Hunters},      {15, 1100, Wave::Drones},      {15, 2000, Wave::Mission},
        {15, 3250, Wave::Hunters},     {15, 3900, Wave::Helicopters},

        {16, 200, Wave::Fighters},     {16, 1150, Wave::Helicopters}, {16, 2050, Wave::Mission},
        {16, 3900, Wave::Drones},

        {17, 200, Wave::Drones},       {17, 1150, Wave::Hunters},     {17, 2050, Wave::Mission},
        {17, 3250, Wave::Fighters},    {17, 4150, Wave::Bombers},

        {18, 200, Wave::Turrets},      {18, 950, Wave::Helicopters},  {18, 1800, Wave::Fighters},
        {18, 2650, Wave::Mission},     {18, 3850, Wave::Drones},      {18, 4700, Wave::Hunters},

        {19, 200, Wave::Drones},       {19, 1100, Wave::Fighters},    {19, 2050, Wave::Mission},
        {19, 3350, Wave::Helicopters}, {19, 4250, Wave::Drones},

        {20, 200, Wave::Escort},       {20, 1250, Wave::Intercept},   {20, 2350, Wave::Mission},
        {20, 3950, Wave::Escort},      {20, 4900, Wave::Intercept},

        {21, 150, Wave::Hunters},      {21, 1000, Wave::Turrets},     {21, 1700, Wave::Intercept},
        {21, 2700, Wave::Mission},     {21, 4200, Wave::Turrets},     {21, 4650, Wave::Fighters}};

    std::size_t m_next{};
    int m_order{}, m_aceId{};
    unsigned m_random{};
    float m_gun{}, m_salvo{}, m_acquire{};
    double m_age{};
    float m_escape{-1};
    int m_blast{};

    /// @brief 現在の経路上の自機座標を得る
    static V position(const Game &a_game)
    {
        return {a_game.x, a_game.y, a_game.s};
    }

    /// @brief 敵の種別から戦闘性能を得る
    static const Profile &profile(const Enemy &a_enemy)
    {
        return k_profile[static_cast<std::size_t>(a_enemy.kind)];
    }

    /// @brief 距離軸も含む座標差を計算する
    static V sub(V a_a, V a_b)
    {
        return {a_a.x - a_b.x, a_a.y - a_b.y, a_a.s - a_b.s};
    }

    /// @brief 速度または方向に沿って移動する
    static V step(V a_p, V a_direction, float a_distance)
    {
        return {a_p.x + a_direction.x * a_distance, a_p.y + a_direction.y * a_distance,
                a_p.s + a_direction.s * a_distance};
    }

    /// @brief ベクトルの内積を得る
    static float dot(V a_a, V a_b)
    {
        return a_a.x * a_b.x + a_a.y * a_b.y + a_a.s * a_b.s;
    }

    /// @brief 比較用の距離の二乗を得る
    static float length2(V a_v)
    {
        return dot(a_v, a_v);
    }

    /// @brief 方向を指定の速さにそろえる
    static V unit(V a_v, float a_speed = 1.0f)
    {
        const float size = std::sqrt(length2(a_v));
        return size < k_epsilon ? V{0, 0, a_speed} : step({}, a_v, a_speed / size);
    }

    /// @brief 旋回角を超える方向変化を回転平面内に制限する
    static V steer(V a_velocity, V a_target, float a_speed, float a_radians)
    {
        const V forward = unit(a_velocity);
        const V wanted = unit(a_target);
        const float cosine = dot(forward, wanted);
        if (cosine >= std::cos(a_radians))
        {
            return unit(wanted, a_speed);
        }
        V side = step(wanted, forward, -cosine);
        if (length2(side) < 1.0e-10f)
        {
            side = std::abs(forward.y) < 0.9f ? V{forward.s, 0, -forward.x} : V{0, forward.s, -forward.y};
        }
        const V heading = step(unit(forward, std::cos(a_radians)), unit(side), std::sin(a_radians));
        return unit(heading, a_speed);
    }

    /// @brief 相対運動する球と移動線分の最初の交差を0〜1、非交差を2で返す
    static float impact(V a_start, V a_end, float a_radius)
    {
        const V velocity = sub(a_end, a_start);
        const float c = length2(a_start) - a_radius * a_radius;
        if (c <= 0.0f)
        {
            return 0;
        }
        const float a = length2(velocity);
        const float b = dot(a_start, velocity);
        const float d = b * b - a * c;
        if (a <= 0.0f || b >= 0.0f || d < 0.0f)
        {
            return 2.0f;
        }
        const float t = c / (-b + std::sqrt(d));
        return t <= 1.0f ? t : 2.0f;
    }

    /// @brief 消滅した対象を別編隊と取り違えないよう配置IDで追跡する
    static Enemy *find_enemy(Game &a_game, int a_id)
    {
        for (auto &enemy : a_game.enemies)
        {
            if (enemy.id == a_id && enemy.hp > 0 && !enemy.escaped)
            {
                return &enemy;
            }
        }
        return nullptr;
    }

    /// @brief 機体ごとの枠を解放し、再捕捉を開始する
    static void unlock(Enemy &a_enemy)
    {
        a_enemy.locked = a_enemy.tracking = false;
        a_enemy.hidden = a_enemy.acquired = 0;
        a_enemy.order = 0;
    }

    /// @brief 撃破とゲージ消費が別時計でも残弾やコンボの端数を保持する
    void advance_timers(Game &a_game, float a_dt, float a_realDt)
    {
        auto &g = a_game;
        for (auto &effect : g.flashes)
        {
            effect.age += effect.kill ? a_dt : a_realDt;
        }
        std::erase_if(g.flashes, [](const Flash &f) { return f.age >= (f.kill ? 1.5f : 0.16f); });
        g.warning = std::max(0.0f, g.warning - a_dt);
        m_acquire = std::max(0.0f, m_acquire - a_realDt);
        m_gun = m_gun > k_epsilon ? m_gun - a_realDt : 0.0f;
        m_salvo = std::max(0.0f, m_salvo - a_realDt);
        if (!g.special)
        {
            g.comboTime -= a_dt;
            if (g.comboTime < -k_epsilon)
            {
                g.combo = 0;
                g.comboTime = 0;
            }
            if (g.ammo < 12)
            {
                g.reload += a_dt;
                if (g.reload >= 0.75f - k_epsilon)
                {
                    ++g.ammo;
                    g.reload = g.ammo == 12 ? 0.0f : std::max(0.0f, g.reload - 0.75f);
                }
            }
        }
    }

    /// @brief 前回から通過した全配置を一度だけ有効化する。復帰時にカーソルを戻さない
    void emit_encounters(Game &a_game, float a_dt)
    {
        auto &g = a_game;
        if (g.mission == 1)
        {
            m_age += a_dt;
        }
        while (m_next < std::size(k_encounters))
        {
            const auto &event = k_encounters[m_next];
            if (event.stage > g.stage || (event.stage == g.stage && event.distance > g.s))
            {
                break;
            }
            ++m_next;
            if (event.stage != g.stage)
            {
                continue;
            }
            int id = static_cast<int>(m_next) * 10;
            const float age = (g.s - event.distance) / std::max(1.0f, g.speed);
            const auto add = [&](Kind a_kind, float a_x, float a_y, float a_s, bool a_target = false, int a_hp = 0)
            {
                if (g.enemies.size() >= k_maxEnemies)
                {
                    return;
                }
                Enemy e;
                e.id = ++id;
                e.kind = a_kind;
                e.formation = {a_x, a_y, a_s};
                e.p = e.previous = {a_x, a_y, event.distance + a_s};
                e.target = a_target;
                e.age = age - a_dt;
                e.nextAttack = (a_target && g.stage == 4) ? 2.0f : 2.0f + 0.25f * static_cast<float>((e.id % 10) - 1);
                e.shielded = a_kind == Kind::Core;
                e.maxHp = e.hp = a_hp > 0 ? a_hp : profile(e).hp;
                // 補給船団を失った敵は偶数番機の初弾と、全機の再装填を遅らせる
                if (g.supplyCut && profile(e).missile && e.id % 2 == 0)
                    e.nextAttack += profile(e).interval;
                g.enemies.push_back(e);
                if (a_kind != Kind::Vent && a_kind != Kind::Ally)
                {
                    ++g.spawned;
                }
            };
            const auto formation = [&](Kind a_kind, bool a_target = false)
            {
                // 大渓谷の任務編隊は開けた直線で巡航高度に揃える
                const float y = g.stage == 2 && a_target ? 0.0f : 2.0f;
                add(a_kind, 0, y, 320, a_target);
                add(a_kind, -12, y, 304, a_target);
                add(a_kind, 12, y, 304, a_target);
            };
            const auto boss = [&](float a_height, int a_hull, int a_part)
            {
                const bool mission = event.wave == Wave::Mission;
                add(Kind::Core, 0, a_height, 350, mission, a_hull);
                add(Kind::Vent, -22, a_height, 350, mission, a_part);
                add(Kind::Vent, 22, a_height, 350, mission, a_part);
            };
            switch (event.wave)
            {
            case Wave::Fighters:
                formation(Kind::Fighter);
                break;
            case Wave::Hunters:
                add(Kind::Ace, -17, 4, 320);
                add(Kind::Ace, 17, -3, 300);
                break;
            case Wave::Bombers:
                add(Kind::Bomber, 0, 5, 320);
                add(Kind::Fighter, 15, 0, 304);
                add(Kind::Fighter, -15, 0, 304);
                break;
            case Wave::Drones:
                formation(Kind::Drone);
                add(Kind::Drone, 18, -5, 288);
                add(Kind::Drone, -18, -5, 288);
                break;
            case Wave::Helicopters:
                add(Kind::Heli, -14, -3, 320);
                add(Kind::Heli, 12, -2, 295);
                break;
            case Wave::Turrets:
            {
                const float y = g.stage == 6 && event.distance == 8750 ? -10.f : -6.f;
                add(Kind::Gun, -18, y, 440);
                add(Kind::Gun, 18, y, 630);
                break;
            }
            case Wave::Carrier:
                add(Kind::Ship, 0, -6, 620);
                break;
            case Wave::Intercept:
                formation(Kind::Fighter);
                add(Kind::Ace, -20, 7, 370);
                add(Kind::Ace, 20, 7, 370);
                break;
            case Wave::Escort:
                add(Kind::Ally, -23, -5, 150);
                add(Kind::Ally, 23, -5, 150);
                formation(Kind::Fighter);
                add(Kind::Bomber, 0, 10, 390);
                break;
            case Wave::Pursuit:
                // 緊急任務と別に発生させ、逃走しても誘導や次の航路の条件を取り消さない
                if (g.enemies.size() < k_maxEnemies)
                {
                    add(Kind::Ace, 0, 0, k_aceLead, false, 200);
                    m_aceId = id;
                    g.enemies.back().shielded = true;
                    g.pursuit = 1;
                }
                break;
            case Wave::Tower:
                boss(0, 800, 200);
                add(Kind::Gun, -14, 10, 328);
                add(Kind::Gun, 14, 10, 328);
                break;
            case Wave::Mission:
                g.mission = 1;
                g.goal = g.stage == 2 ? 3 : (g.stage == 5 ? 2 : 1);
                g.progress = 0;
                m_age = age;
                switch (g.stage)
                {
                case 1:
                case 7:
                    add(Kind::Bomber, 0, 4, 320, true);
                    break;
                case 2:
                    formation(Kind::Fighter, true);
                    break;
                case 3:
                    add(Kind::Ace, 0, 2, 320, true);
                    break;
                case 4:
                    add(Kind::Ally, 0, 0, 280, true);
                    add(Kind::Drone, 0, 6, 440, true);
                    add(Kind::Drone, -18, 2, 420, true);
                    add(Kind::Drone, 18, 2, 420, true);
                    break;
                case 5:
                    add(Kind::Site, -14, -6, 450, true);
                    add(Kind::Site, 14, -6, 800, true);
                    break;
                case 8:
                    boss(-6, 400, 100);
                    break;
                case 9:
                    g.goal = 2;
                    add(Kind::Ship, -14, -6, 350, true, 200);
                    add(Kind::Ship, 14, -6, 465, true, 200);
                    break;
                case 10:
                    g.goal = 2;
                    add(Kind::Ace, -12, 4, 300, true);
                    add(Kind::Ace, 12, 0, 320, true);
                    break;
                case 11:
                case 15:
                    g.goal = 2;
                    add(Kind::Site, -11, -6, 510, true);
                    add(Kind::Site, 11, -6, 775, true);
                    if (g.stage == 15)
                        add(Kind::Ace, 0, 5, 320);
                    break;
                case 12:
                    boss(6, 600, 200);
                    break;
                case 13:
                    boss(-2, 500, 200);
                    break;
                case 14:
                    g.goal = 3;
                    formation(Kind::Ace, true);
                    break;
                case 16:
                    g.goal = 2;
                    add(Kind::Bomber, -12, 4, 340, true);
                    add(Kind::Bomber, 12, -2, 380, true);
                    break;
                case 17:
                    g.goal = 3;
                    formation(Kind::Fighter, true);
                    break;
                case 18:
                    g.goal = 3;
                    add(Kind::Gun, -12, -5, 390, true);
                    add(Kind::Gun, 12, -5, 580, true);
                    add(Kind::Gun, -10, -5, 765, true);
                    break;
                case 19:
                    g.goal = 5;
                    formation(Kind::Drone, true);
                    add(Kind::Drone, -15, -5, 370, true);
                    add(Kind::Drone, 15, -5, 370, true);
                    break;
                case 20:
                    g.goal = 3;
                    formation(Kind::Ace, true);
                    add(Kind::Fighter, -18, -4, 390);
                    add(Kind::Fighter, 18, -4, 390);
                    break;
                case 21:
                    g.goal = 3;
                    add(Kind::Site, -12, -6, 490, true);
                    add(Kind::Site, 12, -6, 690, true);
                    add(Kind::Site, 0, -6, 830, true);
                    break;
                default:
                    break;
                }
                break;
            }
        }
        if (g.mission == 1)
        {
            g.missionTime = static_cast<float>(m_age);
        }
    }

    /// @brief 経路距離に対する敵位置を更新し、旋回と編隊離脱を行う
    void advance_enemies(Game &a_game, float a_dt)
    {
        auto &g = a_game;
        const bool vents = std::any_of(g.enemies.begin(), g.enemies.end(),
                                       [](const Enemy &e) { return e.kind == Kind::Vent && e.hp > 0; });
        const bool weapons = g.stage == 7 && std::any_of(g.enemies.begin(), g.enemies.end(), [](const Enemy &e)
                                                         { return e.kind == Kind::Gun && e.hp > 0; });
        for (auto &e : g.enemies)
        {
            e.previous = e.p;
            e.age += a_dt;
            if (e.target && g.mission == 1)
                e.age = g.missionTime;
            const float age = e.age;
            if (g.pursuit == 1 && e.id == m_aceId)
            {
                // 自機の巡航速度と同速で退避する。接近に成功した後は減速しても再防御しない
                e.p.s = k_pursuitStart + k_aceLead + k_aceSpeed * age;
                e.p.x = 9 * std::sin(age * 1.5f);
                e.p.y = 4 * std::cos(age * 1.2f);
                if (e.p.s - g.s <= k_breakRange)
                    e.shielded = false;
                g.pursuitTime = std::max(0.f, (k_pursuitEnd - e.p.s) / k_aceSpeed);
                e.escaped = g.pursuitTime <= 0;
                continue;
            }
            if (e.kind == Kind::Core || e.kind == Kind::Vent || (g.stage == 7 && e.kind == Kind::Gun))
            {
                e.p.s = g.s + e.formation.s;
                e.shielded = e.kind == Kind::Core ? (weapons || vents) : (e.kind == Kind::Vent && weapons);
                continue;
            }
            if (e.kind == Kind::Site || e.kind == Kind::Gun || (e.kind == Kind::Ship && !e.target))
            {
                e.escaped = e.p.s < g.s - 100;
                continue;
            }

            if (e.target && g.stage != 2)
            {
                // 任務対象は追い抜けない。護衛中は味方機もゲームの進行距離に追従する
                e.p.s = g.s + e.formation.s;
                if (e.kind == Kind::Ace && g.stage == 3)
                {
                    e.p.x = 16.0f * std::sin(age * 1.6f);
                    e.p.y = 7.0f * std::cos(age * 1.2f);
                }
                else if (e.kind == Kind::Ace)
                {
                    // 僚機と位相をずらして交差。成層圏の偵察機だけは追うほど距離が開く
                    const float phase = age * 1.45f + e.formation.x * 0.18f;
                    e.p.x = e.formation.x + 10 * std::sin(phase);
                    e.p.y = e.formation.y + 6 * std::cos(phase);
                    if (g.stage == 10)
                        e.p.s += 36 * age;
                }
                else if (e.kind == Kind::Drone)
                {
                    e.p.x = e.formation.x + 4 * std::sin(age * 2 + e.formation.x);
                    e.p.y = e.formation.y + 3 * std::cos(age * 2 + e.formation.s);
                }
            }
            else
            {
                if (age <= 4)
                {
                    // 旋回量は編隊の基準位置から測り、フレームごとに累積しない
                    e.p = e.formation;
                    e.p.s = g.s + e.formation.s;
                }
                else
                {
                    const float splitTime = std::min(a_dt, age - 4.0f);
                    e.p.s += (a_dt - splitTime) * g.speed + splitTime * 80.0f;
                    const float spread = std::min(1.0f, (age - 4.0f) * 0.6f);
                    e.p.x = e.formation.x * (1.0f + spread * 0.55f);
                    e.p.y = e.formation.y + spread * (e.formation.x < 0 ? -5.0f : 3.0f);
                    if (age >= 6)
                    {
                        e.p.s += std::min(a_dt, age - 6.0f) * 140.0f;
                        e.p.y += (age - 6.0f) * 36.0f;
                    }
                    e.escaped = age >= 8.0f || e.p.s < g.s - 100;
                }
                if (e.kind == Kind::Ace || e.kind == Kind::Drone)
                {
                    e.p.x += std::sin(age * 2.0f + e.formation.x) * 5.0f;
                    e.p.y += std::cos(age * 1.25f + e.formation.x) * 3.0f;
                }
            }
            if (e.kind == Kind::Ace && e.firstLock >= 0)
            {
                const float phase = age - e.firstLock - 1.0f;
                if (phase >= 0 && phase < 1.0f)
                {
                    const float offset = (e.formation.x > 0 ? -1.0f : 1.0f);
                    e.p.x += offset * 20.0f * std::sin(phase * 3.14159265f);
                }
            }
            if (!e.target && Course::straight(g.stage))
                e.p.x = Course::formation_x(g.stage, e.p);
        }
    }

    /// @brief 雲中で視程外の新しい攻撃・捕捉のみを抑制する
    static bool obstructed(const Game &a_game, V a_target)
    {
        const float s = a_game.s;
        const bool cloud = a_game.stage == 4 && ((s >= 3000 && s < 3400) || (s >= 8000 && s < 8400));
        const bool jamming = a_game.stage == 9 && ((s >= 850 && s < 1100) || (s >= 2560 && s < 2750));
        return (cloud || jamming) && length2(sub(a_target, position(a_game))) > 180.0f * 180.0f;
    }

    /// @brief 発射予告後、現在の自機位置に向けて機種別の攻撃を行う
    static void fire_enemy(Game &a_game, Enemy &a_enemy)
    {
        auto &g = a_game;
        auto &e = a_enemy;
        const auto &type = profile(e);
        e.warning = false;
        const bool tower = g.stage == 7 && (e.kind == Kind::Core || e.kind == Kind::Gun);
        const float warning = (type.missile ? 1.2f : 0.8f) + (tower && g.radarIntel ? 0.8f : 0.f);
        if (type.interval == 0.0f || e.p.s <= g.s || (!e.target && e.age >= 6.0f && !tower) ||
            (e.target && g.stage == 2 && e.age >= 6.0f))
        {
            return;
        }
        if (!e.visible)
        {
            e.burst = 0;
            e.nextAttack = std::max(e.nextAttack, e.age + warning);
            return;
        }
        if (e.age + k_epsilon < e.nextAttack)
        {
            e.warning = (e.nextAttack - e.age) <= warning + k_epsilon;
            if (e.warning && type.missile)
            {
                g.warning = 0.20f;
            }
            return;
        }
        if (g.shots.size() >= k_maxShots)
        {
            return;
        }
        Shot shot;
        shot.hostile = true;
        shot.missile = type.missile;
        shot.prev = shot.p = e.p;
        if (g.stage == 4 && e.target)
        {
            // この3機だけは輸送機を狙い、任務開始から2・5・8秒で各1射する
            auto *ally = find_enemy(g, e.id - e.id % 10 + 1);
            if (!ally)
            {
                return;
            }
            shot.target = ally->id;
            V predicted = ally->p;
            predicted.s += g.speed * ((e.p.s - ally->p.s) / (g.speed + 180.0f));
            shot.velocity = unit(sub(predicted, e.p), 180.0f);
            e.nextAttack += 3.0f;
        }
        else
        {
            shot.velocity = unit(sub(position(g), e.p), type.missile ? 220.0f : 180.0f);
            if (!type.missile && e.burst < 2)
            {
                ++e.burst;
                e.nextAttack += 0.12f;
            }
            else
            {
                e.burst = 0;
                e.nextAttack += type.interval - (type.missile ? 0.0f : 0.24f);
                if (g.supplyCut && type.missile)
                    e.nextAttack += 1.5f;
            }
        }
        g.shots.push_back(shot);
    }

    /// @brief フレーム内で捕捉候補を同時に計測し、画面中心に近い順に確定する
    void acquire(Game &a_game, float a_realDt)
    {
        auto &g = a_game;
        const int limit = g.special ? 12 : 6;
        const float half = 0.08f * (g.special ? 1.7320508f : 1.0f);
        struct Candidate
        {
            Enemy *enemy;
            float distance;
        };
        std::array<Candidate, k_maxEnemies> targets{};
        std::size_t count = 0;
        int locked = 0;
        for (auto &e : g.enemies)
        {
            if (e.escaped || e.shielded || e.kind == Kind::Ally)
            {
                continue;
            }
            e.cooldown = std::max(0.0f, e.cooldown - a_realDt);
            const float range = e.p.s - g.s;
            const auto &p = e.screen;
            const bool inView = e.visible && p.depth > 0 && p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1;
            if (e.locked)
            {
                e.hidden = inView ? 0.0f : e.hidden + a_realDt;
                if (!e.tracking && (e.hidden >= 0.50f - k_epsilon || range < 30 || range > 850))
                {
                    unlock(e);
                }
                else
                {
                    ++locked;
                    continue;
                }
            }
            const float dx = (p.x - g.aimX) * (16.0f / 9.0f);
            const float dy = p.y - g.aimY;
            if (!inView || range < 30 || range > 850 || e.cooldown > k_epsilon || std::abs(dx) > half ||
                std::abs(dy) > half)
            {
                e.acquired = 0;
                continue;
            }
            e.acquired += a_realDt;
            if (e.acquired >= 0.12f - k_epsilon && count < targets.size())
            {
                targets[count++] = {&e, dx * dx + dy * dy};
            }
        }
        while (locked > limit)
        {
            Enemy *last = nullptr;
            for (auto &e : g.enemies)
            {
                if (e.locked && !e.tracking && (!last || e.order > last->order))
                {
                    last = &e;
                }
            }
            if (!last)
                break;
            unlock(*last);
            --locked;
        }
        std::sort(targets.data(), targets.data() + count, [](const Candidate &a, const Candidate &b)
                  { return a.distance == b.distance ? a.enemy->id < b.enemy->id : a.distance < b.distance; });
        for (std::size_t i = 0; i < count && locked < limit && (g.special || m_acquire <= k_epsilon); ++i)
        {
            Enemy &e = *targets[i].enemy;
            e.locked = true;
            e.order = ++m_order;
            if (e.firstLock < 0)
                e.firstLock = e.age;
            ++locked;
            m_acquire = 0.10f;
        }
    }

    /// @brief 捕捉順に斉射し、残弾を超えた対象や遮蔽中の枠は残す
    void launch(Game &a_game)
    {
        auto &g = a_game;
        int n = 0;
        while ((g.special || g.ammo > 0) && g.shots.size() < k_maxShots)
        {
            Enemy *target = nullptr;
            for (auto &e : g.enemies)
            {
                if (e.locked && !e.tracking && e.hidden == 0 && (!target || e.order < target->order))
                {
                    target = &e;
                }
            }
            if (!target)
                break;
            Shot shot;
            shot.missile = true;
            shot.target = target->id;
            shot.p = position(g);
            const float side = (n % 2 == 0) ? -1.0f : 1.0f;
            shot.p.x += side * 2.7f;
            shot.p.y -= 0.5f;
            shot.prev = shot.p;
            const V direction = sub(target->p, shot.p);
            shot.velocity = unit(step(unit(direction), {side, 0.1f, 0}, 0.3f), 600.0f);
            target->tracking = true;
            g.shots.push_back(shot);
            ++n;
            if (!g.special)
                --g.ammo;
        }
        if (n > 0)
        {
            m_salvo = 0.35f;
        }
    }

    /// @brief 一面ごとに同じ拡散パターンを生成し再生結果を比較可能にする
    float scatter()
    {
        m_random = m_random * 1664525u + 1013904223u;
        return static_cast<float>(m_random >> 8) * (1.0f / 16777216.0f);
    }

    /// @brief スクリーン上の照準を、同じ投影を使って弾道上の目標面に戻す
    template <class Project> static V sight_point(const Game &a_game, float a_distance, Project a_project)
    {
        V p{a_game.x, a_game.y, a_game.s + a_distance};
        for (int i = 0; i < 2; ++i)
        {
            const Screen center = a_project(p);
            const Screen right = a_project(step(p, {1, 0, 0}, 1));
            const Screen up = a_project(step(p, {0, 1, 0}, 1));
            const float xx = right.x - center.x, xy = up.x - center.x;
            const float yx = right.y - center.y, yy = up.y - center.y;
            const float determinant = xx * yy - xy * yx;
            if (std::abs(determinant) < 1.0e-9f)
                break;
            const float x = a_game.aimX - center.x, y = a_game.aimY - center.y;
            p.x += (x * yy - y * xy) / determinant;
            p.y += (y * xx - x * yx) / determinant;
        }
        return p;
    }

    /// @brief 機関砲は照準を通る最も近い対象までの距離で視差を補正し、弾自体は誘導しない
    template <class Project> void fire_gun(Game &a_game, Project a_project)
    {
        auto &g = a_game;
        if (g.shots.size() >= k_maxShots)
            return;
        float range = 600.0f;
        for (const auto &e : g.enemies)
        {
            if (e.shielded || e.kind == Kind::Ally || !e.visible || e.p.s <= g.s || e.p.s >= g.s + range)
                continue;
            V point = sight_point(g, e.p.s - g.s, a_project);
            const float radius = profile(e).radius;
            if (length2(sub(point, e.p)) <= radius * radius)
            {
                range = e.p.s - g.s;
            }
        }
        Shot shot;
        shot.prev = shot.p = position(g);
        const float theta = 6.283185307f * scatter();
        const float radius = 0.008726646f * std::sqrt(scatter());
        const auto direction = unit(sub(sight_point(g, range, a_project), shot.p));
        shot.velocity = unit(step(direction, {std::cos(theta), std::sin(theta), 0}, radius), 1000.0f);
        g.shots.push_back(shot);
        m_gun += 1.0f / 15;
    }

    /// @brief 同時に多数命中した場合に古い効果から再利用する
    static void flash(Game &a_game, V a_position, bool a_kill)
    {
        if (a_game.flashes.size() >= k_maxFlashes)
        {
            a_game.flashes.erase(a_game.flashes.begin());
        }
        a_game.flashes.push_back({a_position, 0, a_kill});
    }

    /// @brief 動く機体に対する相対移動で貫通を防ぐ。初弾発生時刻の差は1ステップ未満
    static float collision(const Shot &a_shot, const Enemy &a_enemy)
    {
        return impact(sub(a_shot.prev, a_enemy.previous), sub(a_shot.p, a_enemy.p), profile(a_enemy).radius);
    }

    /// @brief 敵弾の到達と、ロールによる誘導解除を判定する
    static bool enemy_collision(Game &a_game, const Shot &a_shot, bool a_evade, float a_dt, int &a_damage)
    {
        if (a_shot.target > 0)
        {
            auto *ally = find_enemy(a_game, a_shot.target);
            if (!ally)
                return true;
            if (collision(a_shot, *ally) <= 1)
            {
                ally->hp -= 20;
                flash(a_game, ally->p, ally->hp <= 0);
                return true;
            }
            return false;
        }
        const auto to = position(a_game);
        const V from{to.x, to.y, to.s - a_game.speed * a_dt};
        if (impact(sub(a_shot.prev, from), sub(a_shot.p, to), 1.8f) <= 1.0f)
        {
            if (!a_evade)
            {
                a_damage = std::max(a_damage, a_shot.missile ? 35 : 10);
            }
            return true;
        }
        return a_shot.p.s < a_game.s - 100;
    }

    /// @brief 失中した斉射弾は担当枠だけを解放する
    static void release(Enemy &a_enemy)
    {
        unlock(a_enemy);
        a_enemy.cooldown = 0.15f;
    }

    /// @brief 自弾の最初の命中位置までだけ地形を検査する
    template <class Blocked>
    static bool player_collision(Game &a_game, const Shot &a_shot, Enemy *a_target, float a_dt, Blocked a_blocked)
    {
        float t = 2.0f;
        Enemy *hit = nullptr;
        for (auto &e : a_game.enemies)
        {
            if (e.hp <= 0 || e.escaped || e.kind == Kind::Ally || e.shielded || (a_target && a_target != &e))
            {
                continue;
            }
            const float time = collision(a_shot, e);
            if (time < t)
            {
                t = time;
                hit = &e;
            }
        }
        const V end = hit ? step(a_shot.prev, sub(a_shot.p, a_shot.prev), t) : a_shot.p;
        if (a_blocked(a_shot.prev, end))
        {
            if (a_target)
                release(*a_target);
            flash(a_game, end, false);
            return true;
        }
        if (hit)
        {
            if (a_target)
                release(*a_target);
            // 締切をまたぐ更新は実際の交点時刻で判定し、締切の瞬間を含める
            if (hit->target && a_game.mission == 1 && a_game.stage != 4 &&
                a_game.missionTime - a_dt * (1 - t) > k_limits[a_game.stage] + k_epsilon)
            {
                if (a_game.stage != 2)
                    return true;
                // 大渓谷の編隊だけは離脱開始後も通常撃破が可能
                hit->target = false;
            }
            hit->hp -= a_shot.missile ? 100 : 10;
            flash(a_game, end, false);
            return true;
        }
        return false;
    }

    /// @brief 誘導・弾道を更新し、命中済みの弾や消滅した標的への弾を除去する
    template <class Blocked>
    static void move_shots(Game &a_game, float a_dt, bool a_evade, int &a_damage, Blocked a_blocked)
    {
        auto &g = a_game;
        const auto movement = [&](Shot &s)
        {
            Enemy *target = s.target ? find_enemy(g, s.target) : nullptr;
            if (s.target && !target)
                return true;
            const float lifetime = s.hostile ? 5.0f : (s.missile ? 3.0f : 0.6f);
            const float dt = std::min(a_dt, lifetime - s.age);
            if (s.missile)
            {
                if (s.hostile)
                {
                    if (a_evade)
                        s.diverted = true;
                    if (s.age < 2.0f && !s.diverted)
                    {
                        s.velocity = steer(s.velocity, sub(position(g), s.p), 220.0f, 0.78539816f * dt);
                    }
                    g.warning = 0.20f;
                }
                else if (target)
                {
                    s.velocity = steer(s.velocity, sub(target->p, s.p), 600.0f, 3.14159265f * dt);
                }
            }
            s.prev = s.p;
            s.p = step(s.p, s.velocity, dt);
            s.age += dt;
            if (s.hostile)
            {
                if (a_blocked(s.prev, s.p) || enemy_collision(g, s, a_evade, dt, a_damage))
                    return true;
            }
            else if (player_collision(g, s, target, dt, a_blocked))
                return true;
            if (s.age >= lifetime - k_epsilon)
            {
                if (s.missile && !s.hostile && target)
                    release(*target);
                return true;
            }
            return false;
        };
        std::size_t survivors = 0;
        for (auto &shot : g.shots)
        {
            if (!movement(shot))
                g.shots[survivors++] = shot;
        }
        g.shots.resize(survivors);
    }

    /// @brief 敵配置ごとに撃破報酬を一度だけ加算し、放熱器などの部位を除く
    static void resolve_hits(Game &a_game)
    {
        auto &g = a_game;
        bool destroyed = false;
        for (const auto &e : g.enemies)
        {
            if (e.hp > 0 || e.kind == Kind::Ally)
                continue;
            flash(g, e.p, true);
            if (e.kind == Kind::Vent)
                continue;
            if (e.kind == Kind::Core)
            {
                g.bossKilled = true;
                destroyed = true;
            }
            if (e.target && g.mission == 1 && g.stage != 4)
                ++g.progress;
            ++g.kills;
            ++g.combo;
            g.comboTime = 2.5f;
            g.maxCombo = std::max(g.maxCombo, g.combo);
            g.points += profile(e).points * (10 + std::min(20, g.combo - 1)) / 10;
            if (!g.special)
                g.gauge = std::min(100.0f, g.gauge + 8.0f);
        }
        if (destroyed)
        {
            std::erase_if(g.shots, [](const Shot &s) { return s.hostile; });
        }
        std::erase_if(g.shots, [&g](const Shot &s) { return s.target && !find_enemy(g, s.target); });
    }

    /// @brief 環塔崩壊の爆発を中央から左右に広げ、飛行を維持したまま脱出区間へ移る
    void escape_tower(Game &a_game, float a_dt)
    {
        auto &g = a_game;
        if (g.stage != 7 || !g.bossKilled)
            return;
        if (m_escape < 0)
        {
            m_escape = 0;
            g.notice = "中枢破壊　環塔から脱出せよ";
            g.noticeTime = 4;
        }
        m_escape += a_dt;
        while (m_blast < 28 && m_escape >= 0.16f * m_blast)
        {
            const float side = (m_blast % 2 == 0) ? -1.f : 1.f;
            const float radius = std::min(36.f, 4.f + 2.f * m_blast);
            const float ahead = std::max(55.f, 350.f - 16.f * m_blast);
            flash(g, {side * radius, 12.f * std::sin(m_blast * 2.4f), g.s + ahead}, true);
            ++m_blast;
        }
    }

    /// @brief 追撃報酬は通常の撃破点とは別に一度だけ加算する
    void check_pursuit(Game &a_game) const
    {
        auto &g = a_game;
        if (g.pursuit != 1)
            return;
        const auto ace =
            std::find_if(g.enemies.begin(), g.enemies.end(), [this](const Enemy &e) { return e.id == m_aceId; });
        const bool destroyed = ace != g.enemies.end() && ace->hp <= 0;
        if (!destroyed && ace != g.enemies.end() && !ace->escaped)
            return;
        g.pursuit = destroyed ? 2 : 3;
        g.pursuitTime = 0;
        if (destroyed)
            g.points += 3000;
        g.notice = destroyed ? "エース撃破   +3,000" : "エース離脱";
        g.noticeTime = 2;
    }

    /// @brief 任務の成否を確定し、その面で再度報酬を発生させない
    static void conclude(Game &a_game, bool a_success)
    {
        auto &g = a_game;
        g.mission = a_success ? 2 : 3;
        if (g.stage == 9)
            g.supplyCut = a_success;
        if (g.stage == 14)
            g.acesCleared = a_success;
        if (g.stage == 15)
            g.radarIntel = a_success;
        if (a_success)
            g.points += 5000;
        g.notice = a_success ? "任務成功   +5000" : "任務失敗";
        g.noticeTime = 2;
        for (auto &e : g.enemies)
        {
            if (e.target && g.stage != 2)
            {
                e.escaped = true;
            }
        }
    }

    /// @brief 締切時刻と同時の撃破を含め、任務ごとの達成判定を行う
    static void check_mission(Game &a_game)
    {
        auto &g = a_game;
        if (g.mission != 1)
            return;
        g.deadline = std::max(0.0f, k_limits[g.stage] - g.missionTime);
        if (g.stage == 6)
        {
            g.progress = std::clamp(static_cast<int>(g.s - 5600.0f), 0, 1500);
            g.goal = 1500;
            g.deadline = static_cast<float>(g.goal - g.progress) / g.speed;
            if (g.terrainHit || g.s >= 7100.0f)
                conclude(g, !g.terrainHit);
            return;
        }

        if (g.stage == 4)
        {
            g.goal = 100;
            g.progress = 0;
            for (const auto &e : g.enemies)
            {
                if (e.kind == Kind::Ally)
                    g.progress = std::max(0, e.hp);
            }
            if (g.progress == 0 || g.deadline <= k_epsilon)
            {
                conclude(g, g.progress > 0);
            }
            return;
        }

        if (g.progress >= g.goal)
        {
            conclude(g, true);
            return;
        }
        const bool passed = std::any_of(g.enemies.begin(), g.enemies.end(),
                                        [&g](const Enemy &e)
                                        {
                                            const bool fixed = e.kind == Kind::Site || e.kind == Kind::Gun;
                                            return e.target && e.hp > 0 && (e.escaped || (fixed && e.p.s <= g.s));
                                        });
        if (g.deadline <= k_epsilon || g.s >= g.length || passed)
        {
            conclude(g, false);
        }
    }
};
} // namespace av
