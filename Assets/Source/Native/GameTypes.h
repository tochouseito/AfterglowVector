#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace av
{
// 距離・横・高さは m、上方向は正。描画時に経路の中心線を加える
struct V
{
    float x{}, y{}, s{};
};
struct Screen
{
    float x{}, y{}, depth{};
}; // 0..1、左上原点
enum class Kind
{
    Fighter,
    Ace,
    Bomber,
    Drone,
    Heli,
    Gun,
    Site,
    Ship,
    Core,
    Vent,
    Ally
};
enum class Shape
{
    Box,
    Ball,
    Floor,
    WallA,
    WallB,
    Pillar,
    Overhang,
    Player,
    Fighter,
    Line,
    PlayerB,
    PlayerC,
    Bomber,
    Boss,
    Heli,
    Drone,
    Ace,
    Ship,
    Logo,
    TitleLight,
    TitleWave,
    Hangar,
    FlightDeck,
    Lift,
    LaunchBay,
    Gate,
    Tug,
    Rolling,
    Gear,
    Inlet,
    Intake,
    FlightHall,
    Depot,
    Conduit,
    Airlock,
    Bulkhead,
    Generator,
    Reactor,
    Assembly,
    Spillway,
    Outlet,
    RockLeft,
    RockRight
};
enum class Tint
{
    Rock,
    Sand,
    Dark,
    Sky,
    Ice,
    White,
    Red,
    Orange,
    Cyan,
    Gold,
    Sea,
    Glass,
    Steel,
    Green,
    Purple
};
enum class Page
{
    Title,
    MainMenu,
    StageSelect,
    Select,
    Confirm,
    Launch,
    Fly,
    Pause,
    Settings,
    Retry,
    Quit,
    Respawn,
    Clear,
    Grade,
    Branch,
    Transit,
    Ending,
    Credits,
    Result,
    Ranking,
    Failed
};
struct Input
{
    float x{}, y{}, throttle{};
    bool gun{}, missile{}, special{}, leftRoll{}, rightRoll{}, pause{}, start{}, ok{}, cancel{}, up{}, down{}, left{},
        right{}, skip{}, pad{};
};
struct Enemy
{
    int id{};
    Kind kind{};
    V p{};
    int hp{}, maxHp{};
    float age{};
    bool locked{}, tracking{}, warning{}, target{}, visible{true};
    Screen screen{};
    V previous{}, formation{};
    float nextAttack{}, acquired{}, hidden{}, cooldown{}, firstLock{-1.0f};
    int burst{}, order{};
    bool escaped{}, shielded{};
};
struct Shot
{
    V p{}, prev{};
    bool hostile{}, missile{};
    int target{};
    float age{};
    V velocity{};
    bool diverted{};
};
struct Flash
{
    V p{};
    float age{};
    bool kill{};
};
struct Score
{
    int points{}, craft{}, route{}, rank{};
    std::string date{};
    int grade{};
};
struct Settings
{
    int resolution{}, quality{1}, shake{1};
    bool vsync{true}, invert{}, bank{true}, rumble{true};
};
inline constexpr int k_debugMenu = 4, k_menuCount = 6;
inline constexpr float k_introDuration = 4.5f;
inline constexpr float k_blackStart = .5f, k_hangarReveal = .8f, k_hangarVisible = 1.6f;
inline constexpr float k_menuStart = 1.3f, k_menuDuration = 1.8f;
inline constexpr float k_hangarDuration = 1.1f;
inline constexpr float k_sortieEnd = 25, k_shoot = 23, k_transit = 5;
inline constexpr float k_cruise = 100, k_hudReveal = .65f;
struct Game
{
    // 通常のタイトル復帰時は完了状態。起動時にだけ Director が開始する
    float intro = k_introDuration;
    float menuTime = k_menuDuration;
    float hangarRemaining{};
    bool imageLogo{};
    Page page{Page::Title}, previous{Page::Title};
    int cursor{}, craft{}, stage{2}, clearedStage{}, route{}, lives{3}, hp{100}, armor{100}, ammo{12}, points{},
        stageBaseline{}, best{};
    int combo{}, maxCombo{}, kills{}, spawned{}, mission{}, progress{}, goal{}, successes{}, rings{}, rank{}, grade{},
        totalGrade{};
    // mission は 0 未発令、1 進行中、2 成功、3 失敗。rank は S=0..D=4
    float s{}, length{12000}, speed{k_cruise}, x{}, y{}, roll{}, bank{}, fov{58}, gauge{}, invincible{}, damageTime{},
        world{}, elapsed{}, timer{};
    float aimX{0.5f}, aimY{0.5f}, reload{}, comboTime{}, deadline{}, missionTime{}, terrainWarning{}, warning{},
        noticeTime{};
    bool special{}, practice{}, debugPlay{}, hit{}, terrainHit{}, pad{}, bossKilled{}, lost{}, guided{};
    bool confirming{}, changingSize{};
    float resume{}, sortieIdle{}, skipProgress{}, hudReveal{};
    int terrainDamage{};
    std::string notice{}, radio{};
    float radioTime{};
    Settings settings{};
    std::vector<Score> records{};
    std::vector<Enemy> enemies{};
    std::vector<Shot> shots{};
    std::vector<Flash> flashes{};

    /// @brief 単独プレイは作戦進行と記録登録から除外する
    bool single_stage() const
    {
        return practice || debugPlay;
    }

    /// @brief 操縦を継続する接続だけを返す。単独出撃では必ずリザルトへ進む
    int next_flight() const
    {
        if (single_stage())
            return 0;
        return stage == 4 ? 6 : stage == 6 ? 7 : 0;
    }

    float hud_opacity() const
    {
        const float t = std::clamp(1 - hudReveal / k_hudReveal, 0.f, 1.f);
        return t * t * (3 - 2 * t);
    }

    /// @brief 格納庫での往復を共通の軌道に載せる。メニューで0、機体選択と確認で1
    float selection_progress() const
    {
        const float remaining = hangarRemaining / k_hangarDuration;
        return page == Page::Select || page == Page::Confirm ? 1 - remaining : remaining;
    }
};
inline constexpr float k_length[] = {0, 11000, 12000, 12500, 12500, 13500, 13500, 15000};
inline constexpr const char *k_stage[] = {"",     "海上戦線",     "大渓谷",   "都市上空",
                                          "雲海", "夜間工業地帯", "地下基地", "最終決戦"};
inline constexpr const char *k_craft[] = {"ツバメ", "ミサゴ", "イヌワシ"};
inline constexpr int k_armor[] = {100, 125, 160};
inline constexpr float k_top[] = {145, 135, 125};
inline constexpr const char *k_rank[] = {"S", "A", "B", "C", "D"};
} // namespace av
