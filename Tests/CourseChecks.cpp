#ifdef NDEBUG
#undef NDEBUG
#endif

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>

#include "../Assets/Source/Native/Course.h"

namespace
{
using av::Course;
using av::Game;
using av::Shape;
using av::Tint;
using av::V;

constexpr std::size_t k_shapes = static_cast<std::size_t>(Shape::Landscape) + 1;
constexpr std::size_t k_tints = static_cast<std::size_t>(Tint::Purple) + 1;
using Pool = std::array<std::array<int, k_tints>, k_shapes>;

/// @brief 戦闘描画の予約分を除く地形用プール上限
constexpr Pool course_limits()
{
    Pool limits{};
    auto reserve = [&](Shape a_shape, Tint a_tint, int a_count)
    { limits[static_cast<std::size_t>(a_shape)][static_cast<std::size_t>(a_tint)] = a_count; };
    reserve(Shape::Fighter, Tint::White, 12);
    reserve(Shape::Landscape, Tint::White, 1);
    for (int n = static_cast<int>(Shape::Inlet); n <= static_cast<int>(Shape::RockRight); ++n)
        reserve(static_cast<Shape>(n), Tint::White, 1);
    reserve(Shape::Floor, Tint::Sand, 10);
    reserve(Shape::WallA, Tint::Sand, 10);
    reserve(Shape::WallB, Tint::Sand, 10);
    reserve(Shape::Pillar, Tint::Sand, 12);
    reserve(Shape::Overhang, Tint::Sand, 6);
    reserve(Shape::Box, Tint::Steel, 24);
    reserve(Shape::Box, Tint::Dark, 24);
    reserve(Shape::Box, Tint::Glass, 14);
    reserve(Shape::Box, Tint::Sea, 3);
    reserve(Shape::Box, Tint::White, 12);
    reserve(Shape::Box, Tint::Cyan, 12);
    reserve(Shape::Box, Tint::Gold, 12);
    reserve(Shape::Box, Tint::Orange, 8);
    reserve(Shape::Box, Tint::Red, 6);
    reserve(Shape::Ball, Tint::Ice, 12);
    reserve(Shape::Ball, Tint::White, 12);
    reserve(Shape::Ball, Tint::Steel, 4);
    reserve(Shape::Ball, Tint::Gold, 1);
    reserve(Shape::Ball, Tint::Cyan, 2);
    return limits;
}

/// @brief 描画時の不正な寸法、プール上限超過、空の二重描画を検出
int check_draw(const Course &a_course, const Game &a_game)
{
    constexpr Pool limits = course_limits();
    Pool used{};
    int total = 0;
    bool covered = false;
    a_course.draw(a_game,
                  [&](Shape a_shape, Tint a_tint, V a_p, V a_size, V a_rotation)
                  {
                      ++total;
                      if (a_shape == Shape::Box && a_size.x > 5000 && a_size.y > 3000 && a_p.s > a_game.s + 900)
                          covered = true;
                      assert(std::isfinite(a_p.x + a_p.y + a_p.s + a_size.x + a_size.y + a_size.s + a_rotation.x +
                                           a_rotation.y + a_rotation.s));
                      assert(a_size.x > 0 && a_size.y > 0 && a_size.s > 0);
                      const auto i = static_cast<std::size_t>(a_shape);
                      const auto j = static_cast<std::size_t>(a_tint);
                      if (a_shape == Shape::RockLeft || a_shape == Shape::RockRight)
                      {
                          const float shift = a_shape == Shape::RockLeft ? -a_p.x : a_p.x;
                          assert(a_game.stage == 6 && a_p.s == 1730 && shift >= 0 && shift <= 43);
                          if (a_game.s <= 1190)
                              assert(shift == 0);
                          if (a_game.s >= 1450)
                              assert(shift == 43);
                      }
                      ++used[i][j];
                      assert(used[i][j] <= limits[i][j]);
                      if (a_shape == Shape::Ball && a_game.stage != 5)
                      {
                          assert((a_game.stage == 8 || a_tint != Tint::Gold) && a_size.x < 1000);
                      }
                  });
    assert(covered == (a_game.stage == 5));
    assert(used[static_cast<int>(Shape::Landscape)][static_cast<int>(Tint::White)] ==
           (a_game.stage == 2 || a_game.stage >= 8 ? 1 : 0));
    if (a_game.stage == 6)
    {
        const auto visible = [&](Shape part)
        { return used[static_cast<int>(part)][static_cast<int>(Tint::White)] != 0; };
        assert(visible(Shape::RockLeft) == (a_game.s <= 1790));
        assert(visible(Shape::RockRight) == (a_game.s <= 1790));
        if (a_game.s < 1750)
            assert(visible(Shape::Inlet) && !visible(Shape::Outlet));
        else if (a_game.s >= 11750)
            assert(visible(Shape::Outlet) && !visible(Shape::Inlet));
        else
            assert(visible(static_cast<Shape>(static_cast<int>(Shape::Intake) + int((a_game.s - 1750) / 1000))));
    }
    if (a_game.stage == 5)
        assert(used[static_cast<std::size_t>(Shape::Ball)][static_cast<std::size_t>(Tint::Cyan)] >= 1);
    assert(total > 0 && total <= 200);
    return total;
}

/// @brief 速度別に全行程を飛び、中心線と通常カメラの空きを検査
void check_flight(int a_stage)
{
    constexpr float dt = 1.f / 60;
    int maxDraw = 0;
    Course course;
    for (float speed : {65.f, 100.f, 145.f})
    {
        course.reset();
        Game game;
        game.stage = a_stage;
        game.length = av::k_length[a_stage];
        game.speed = speed;
        for (game.s = 0; game.s < game.length; game.s += speed * dt)
        {
            game.world = game.s / speed;
            const V center = course.center(a_stage, game.s);
            assert(std::isfinite(center.x + center.y + center.s));
            const V gap = Course::bypass(a_stage, game.s);
            game.x = gap.x;
            game.y = gap.y;
            course.constrain(game, dt);
            if (game.terrainHit)
                std::fprintf(stderr, "stage %d speed %.2f hit (%.2f, %.2f, %.2f)\n", a_stage, speed, gap.x, gap.y,
                             game.s);
            assert(!game.terrainHit);
            const V player{game.x, game.y, game.s};
            assert(course.camera_distance(a_stage, player, {game.x, game.y + 4, game.s - 18}) >= 17.99f);
            maxDraw = std::max(maxDraw, check_draw(course, game));
        }
    }
    std::printf("stage %d: peak %d draws\n", a_stage, maxDraw);
}

/// @brief シーン接続時の位置の一致と、後半全ステージの障害物の警告・被弾・退避を検査
void check_expedition()
{
    constexpr int links[][2] = {{1, 2}, {2, 3}, {2, 4}, {3, 5}, {4, 6}, {5, 8}, {6, 8}, {10, 12}, {21, 7}};
    for (auto &link : links)
    {
        const auto end = Course::center(link[0], av::k_length[link[0]]);
        const auto start = Course::center(link[1], 0);
        assert(end.x == start.x && end.y == start.y);
    }
    for (int stage = 8; stage <= av::k_stageCount; ++stage)
    {
        const float length = av::k_length[stage];
        for (float s : {0.f, 120.f, length - 120, length})
        {
            const V pos = Course::center(stage, s);
            assert(pos.x == 0 && pos.y == av::k_railHeight && pos.s == s);
        }
        int count = 0;
        av::Expedition::hazards(stage, 0, length,
                                [&](V a_pos, V a_size)
                                {
                                    Course course;
                                    Game g;
                                    g.stage = stage;
                                    g.length = length;
                                    g.x = a_pos.x;
                                    g.y = std::clamp(a_pos.y, -10.f, 10.f);
                                    g.s = a_pos.s - 80;
                                    course.constrain(g, .016f);
                                    if (!g.terrainWarning || g.terrainHit)
                                        std::fprintf(stderr, "approach %d %.1f %.1f %.1f hit=%d\n", stage, a_pos.x,
                                                     a_pos.y, a_pos.s, g.terrainHit);
                                    assert(g.terrainWarning > 0 && !g.terrainHit);
                                    assert(course.blocked(stage, {g.x, g.y, g.s}, {g.x, g.y, a_pos.s + a_size.s}));
                                    g.s = a_pos.s;
                                    course.constrain(g, .016f);
                                    assert(g.terrainHit && g.terrainDamage == 40);
                                    course.constrain(g, .016f);
                                    assert(!g.terrainHit && !g.terrainDamage);
                                    ++count;
                                });
        assert(count >= 9);
    }
}

/// @brief 盆地手前384 mを各速で3回通過し、実際の編隊位置まで出現後2秒間遮蔽がないことを確認
void check_exit()
{
    Course course;
    for (float speed : {65.f, 100.f, 145.f})
    {
        for (int hz : {30, 60, 120})
        {
            course.reset();
            Game game;
            game.stage = 2;
            game.speed = speed;
            const float dt = 1.f / hz;
            const int approach = static_cast<int>(std::ceil(384 / (speed * dt)));
            for (int tick = -approach; tick <= 2 * hz; ++tick)
            {
                game.s = 4200 + speed * tick * dt;
                course.constrain(game, dt);
                const V player{0, 0, game.s};
                assert(!game.terrainHit && course.camera_distance(2, player, {0, 4, game.s - 18}) >= 17.99f);
                if (tick >= 0)
                {
                    for (float x : {-12.f, 0.f, 12.f})
                    {
                        const V target{x, 0, game.s + (x == 0 ? 320 : 304)};
                        assert(!course.blocked(2, player, target));
                        assert(!course.blocked(2, {0, 4, game.s - 18}, target));
                    }
                }
            }
        }
    }
}

/// @brief 崖や建物が操縦の原点を横切っても、敵編隊が地形の内側を飛べることを確認する
void check_formation()
{
    Course course;
    const auto verify = [&](int stage, float start, float end)
    {
        for (float s = start; s <= end; s += 5)
            for (float x : {-12.f, 0.f, 12.f})
            {
                const V p = Course::formation(stage, {x, 0, s});
                assert(!course.blocked(stage, p, p));
            }
    };
    for (int stage = 1; stage <= av::k_stageCount; ++stage)
        for (V gap : av::Expedition::k_passages[stage])
            if (gap.s)
            {
                assert(gap.s + 48 < av::k_length[stage] - 1500);
                assert(course.blocked(stage, {0, 0, gap.s}, {0, 0, gap.s}));
                assert(!course.blocked(stage, gap, gap));
                verify(stage, gap.s - 20, gap.s + 20);
            }
    verify(2, 1200, 3000);
    verify(2, 5400, 7000);
    verify(3, 2450, 2670);
    verify(3, 7730, 7950);
    verify(6, 3400, 4800);
    for (const V gap : av::k_canyonBends)
    {
        assert(course.blocked(2, {0, 0, gap.s}, {0, 0, gap.s}));
        assert(!course.blocked(2, gap, gap));
        assert(Course::center(2, gap.s).x == 0);
    }
    assert(Course::formation_x(2, {12, 0, 4504}) == 12);
}

/// @brief 両岸の翼端余裕2.47 m、接触中のダメージ間隔、カメラの押し戻しを検査
void check_canyon()
{
    Course canyon;
    for (float side : {-1.f, 1.f})
    {
        Game plane;
        plane.stage = 2;
        plane.s = av::k_canyonArches[0];
        plane.x = side * 22;
        plane.y = 10;
        canyon.reset();
        canyon.constrain(plane, .016f);
        assert(plane.terrainHit && std::abs(plane.x) < 17 && plane.y < 0);
        canyon.constrain(plane, .016f);
        assert(!plane.terrainHit);
    }
    assert(canyon.blocked(2, {0, 0, 1200}, {0, 0, 1900}));
    assert(!canyon.blocked(2, {0, 0, 4200}, {12, 0, 4504}));
    for (const auto gap : av::k_canyonBypass)
    {
        Game plane;
        plane.stage = 2;
        plane.s = gap.s - 75;
        canyon.reset();
        canyon.constrain(plane, 1.f / 60);
        assert(plane.terrainWarning > 0 && !plane.terrainHit);
        plane.s = gap.s;
        canyon.constrain(plane, 1.f / 60);
        assert(plane.terrainHit && plane.terrainDamage == 40);
        assert(plane.x * gap.x + plane.y * gap.y > 0);
        assert(!canyon.blocked(2, {gap.x, gap.y, gap.s - 24}, {gap.x, gap.y, gap.s + 24}));
    }
    for (float side : {-1.f, 1.f})
    {
        Course course;
        Game game;
        game.stage = 2;
        game.s = side < 0 ? 3072.f : 3336.f;
        game.x = side * 2.46f;
        course.constrain(game, .016f);
        assert(!game.terrainHit);
        game.x = side * 2.48f;
        course.constrain(game, .016f);
        assert(game.terrainDamage == 40 && game.terrainHit);
        game.x = side * 3;
        course.constrain(game, .016f);
        assert(game.terrainDamage == 0 && game.terrainHit);
        game.x = side * 3;
        course.constrain(game, 1);
        assert(game.terrainDamage == 40 && game.terrainHit);
        assert(course.camera_distance(2, {0, 0, game.s + 8}, {side * 14, 1, game.s - 10}) < 18);
    }
}

/// @brief 隔壁の予告開始、左右の順序、開口時刻と通過後の閉鎖を検査
void check_gates()
{
    Course course;
    Game game;
    game.stage = 6;
    assert(Course::gate_ahead(6, 5599) == 0);
    assert(Course::gate_ahead(6, 5600) == -1);
    assert(Course::gate_ahead(6, 6100) == 1);
    assert(Course::gate_ahead(6, 6600) == -1);
    auto blocked = [&](float a_x) { return course.blocked(6, {a_x, 0, 5990}, {a_x, 0, 6010}); };
    game.s = 5700;
    assert(blocked(-4));
    course.constrain(game, .5f);
    assert(!blocked(-4) && blocked(7));
    game.s = 5750;
    course.constrain(game, .5f);
    assert(!blocked(7) && blocked(9));
    game.s = 6000;
    game.x = 16;
    course.constrain(game, .016f);
    assert(game.terrainDamage == 40 && game.terrainHit);
    game.s = 6050;
    course.constrain(game, .1f);
    assert(!blocked(7));
    game.s = 6051;
    course.constrain(game, 1);
    assert(blocked(-4));
}

/// @brief 中央での接触、退避後の安全性と遮蔽を検査する
void check_service()
{
    Course course;
    for (V gap : av::k_baseBypass)
    {
        course.reset();
        Game g;
        g.stage = 6;
        g.s = gap.s - 100;
        course.constrain(g, .016f);
        assert(g.terrainWarning > 0 && !g.terrainHit);
        assert(course.blocked(6, {0, 0, g.s}, {0, 0, gap.s + 30}));
        assert(!course.blocked(6, {gap.x, gap.y, g.s}, {gap.x, gap.y, gap.s + 30}));
        g.s = gap.s;
        course.constrain(g, .016f);
        assert(g.terrainDamage == 40 && g.terrainHit && g.x * gap.x + g.y * gap.y > 0);
        course.constrain(g, .016f);
        assert(!g.terrainHit && !g.terrainDamage);
    }
    assert(!course.blocked(6, {0, 0, 3300}, {0, 0, 4080}));
    assert(course.blocked(6, {20, 0, 3300}, {20, 0, 4080}));
    // 導水路では水平な視線だけが通り、天井側は低くなった通路に遮られる
    assert(!course.blocked(6, {0, 0, 4600}, {0, 0, 5200}));
    assert(course.blocked(6, {0, 13, 4600}, {0, 13, 5200}));
    assert(!course.blocked(6, {0, 0, 10750}, {0, 0, 11450}));
    assert(course.blocked(6, {0, -13, 10750}, {0, -13, 11450}));
    assert(!course.blocked(6, {0, 0, 7900}, {0, 0, 9600}));
}

/// @brief 傾きと速度を変えながら進み、接触後の位置と警告時間を検査
void check_recovery(int a_stage)
{
    Course course;
    Game game;
    game.stage = a_stage;
    game.length = av::k_length[a_stage];
    for (int i = 0; i < 4000; ++i)
    {
        game.speed = 98 + 28 * std::sin(i * .05f);
        game.x = 26 * std::sin(i * .02f);
        game.y = 22 * std::sin(i * .051f);
        game.roll = 340 * std::sin(i * .02f);
        course.constrain(game, .033f);
        const V pos{game.x, game.y, game.s};
        assert(!course.blocked(a_stage, pos, pos));
        assert(std::abs(game.x) <= (a_stage == 2 ? 32 : a_stage == 3 ? 28 : a_stage == 6 ? 25 : 22));
        assert(game.y >= -(a_stage == 2 ? 14 : a_stage == 3 ? 13 : 10) && game.y <= 20.f);
        assert(game.terrainWarning >= 0 && game.terrainWarning <= 1.2f);
        game.s += game.speed * .033f;
    }
}
} // namespace

int main()
{
    for (int stage = 1; stage <= av::k_stageCount; ++stage)
    {
        check_flight(stage);
        check_recovery(stage);
    }
    check_exit();
    check_expedition();
    check_formation();
    check_canyon();
    check_gates();
    check_service();
    for (float entry : {3000.f, 8000.f})
    {
        assert(Course::visibility(4, entry - 1) == 850);
        assert(Course::visibility(4, entry) == 180);
        assert(Course::visibility(4, entry + 399) == 180);
        assert(Course::visibility(4, entry + 400) == 850);
    }
    std::puts("Course checks passed");
}
