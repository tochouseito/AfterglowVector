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
/// @brief 飛行レール基準の目標点と、その点を飛行カメラで投影した位置
struct Sight
{
    V point{};
    Screen screen{.5f, .5f, 0};
};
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
    RockRight,
    Landscape,
    JetLight,
    JetHeat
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
        right{}, routeLeft{}, routeRight{}, skip{}, pad{};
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

    /// @brief 撮影だけは従来の描画周期を使い、通常の垂直同期では固定周期の待機を重ねない
    [[nodiscard]] constexpr unsigned frame_limit(bool a_replay) const
    {
        return a_replay ? 60u : vsync ? 0u : 120u;
    }
};
inline constexpr int k_debugMenu = 4, k_menuCount = 6;
inline constexpr float k_introDuration = 4.5f;
inline constexpr float k_blackStart = .5f, k_hangarReveal = .8f, k_hangarVisible = 1.6f;
inline constexpr float k_menuStart = 1.3f, k_menuDuration = 1.8f;
inline constexpr float k_hangarDuration = 1.1f;
inline constexpr float k_sortieEnd = 25, k_shoot = 23, k_transit = 5;
inline constexpr float k_cruise = 100, k_hudReveal = .65f;
inline constexpr int k_stageCount = 21;
// 既存シーンの番号は固定し、画面での順序と識別子を分ける。
inline constexpr int k_order[] = {1, 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 7};
inline constexpr int stage_cursor(int id)
{
    for (int i = 0; i < k_stageCount; ++i)
        if (k_order[i] == id)
            return i;
    return 0;
}
inline constexpr float k_interimDuration = 4.5f;

/// @brief 次の空域の戦闘で上書きされる前に直前の区間成績を保持する
struct InterimResult
{
    int score{}, kills{}, spawned{}, maxCombo{}, rings{};
    bool missionSuccess{}, guided{};
    float remaining{};
};

enum class LessonMode
{
    Off,
    Demo,
    Manual
};

struct Game
{
    LessonMode lesson{LessonMode::Off};
    InterimResult interim{};
    int pursuit{}; // 0 未発令、1 追撃中、2 撃破、3 逃走
    float pursuitTime{};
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
    Sight sight{};
    // 入力で保持する座標と投影結果を分け、再投影の丸め誤差を次フレームへ持ち越さない
    float aimX{0.5f}, aimY{0.5f}, reload{}, comboTime{}, deadline{}, missionTime{}, terrainWarning{}, warning{},
        noticeTime{};
    bool special{}, practice{}, debugPlay{}, hit{}, terrainHit{}, pad{}, bossKilled{}, lost{}, guided{};
    std::array<int, 3> choices{};
    int guidedCount{}, stagesCleared{}, branchChoice{};
    float branchTime{};
    bool visitedS1{}, visitedS2{};
    bool supplyCut{}, radarIntel{}, acesCleared{}, branchStarted{};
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

    bool guidance_stage() const
    {
        return stage != 1 && stage != 7;
    }
    int branch_index() const
    {
        if (single_stage())
            return -1;
        return stage == 2 ? 0 : stage == 8 ? 1 : stage == 14 ? 2 : -1;
    }
    float stage_grade() const
    {
        return 60.f * kills / std::max(1, spawned) + (mission == 2 ? 20 : 0) + (hit ? 0 : 10) + std::min(10, maxCombo);
    }
    int automatic() const
    {
        if (stage == 14)
            return spawned > 0 && kills * 5 >= spawned * 4 ? 1 : 2;
        return mission == 2 && stage_grade() >= (stage == 8 ? 75 : 60) ? 1 : 2;
    }
    int selected_route() const
    {
        return branchChoice ? branchChoice : automatic();
    }
    int ending() const
    {
        if (successes >= 10 && guidedCount >= 6 && rank <= 1)
            return 0;
        return successes >= 7 ? 1 : 2;
    }
    /// @brief 集計前の値から接続先を予測する。特別作戦の出口は突入前の選択を引き継ぐ。
    int next_flight() const
    {
        if (single_stage())
            return 0;
        switch (stage)
        {
        case 1:
            return 2;
        case 2:
            return 2 + selected_route();
        case 3:
        case 4:
            return stage + 2;
        case 5:
        case 6:
            return 8;
        case 8:
            return guidedCount + guided >= 2 && stage_grade() >= 75 ? 9 : 9 + selected_route();
        case 9:
            return 9 + std::max(1, choices[1]);
        case 10:
        case 11:
            return stage + 2;
        case 12:
        case 13:
            return 14;
        case 14:
            return successes + (mission == 2) >= 6 && acesCleared ? 15 : 15 + selected_route();
        case 15:
            return 15 + std::max(1, choices[2]);
        case 16:
        case 17:
            return stage + 2;
        case 18:
        case 19:
            return 20;
        case 20:
            return 21;
        case 21:
            return 7;
        default:
            return 0;
        }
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
// 全空域共通の飛行基準高。発艦後は前進距離だけを進め、上下左右は操縦座標で扱う
inline constexpr float k_railHeight = 19.f;
inline constexpr float k_length[] = {0,    11000, 12000, 12500, 12500, 13500, 13500, 15000, 6500, 4500, 5000,
                                     5000, 7000,  7000,  6000,  4500,  5000,  5000,  5500,  5500, 6000, 5500};
inline constexpr const char *k_stage[] = {
    "",           "海上戦線", "大渓谷",         "都市上空",     "雲海",     "夜間工業地帯",
    "地下基地",   "最終決戦", "夕暮れの艦隊戦", "幽霊艦隊",     "成層圏",   "砂漠地帯",
    "空中要塞",   "巨大ダム", "雷雲戦域",       "極光観測基地", "火山群島", "氷雪山脈",
    "灼熱製鉄所", "氷河洞窟", "最終防衛線",     "環塔外周"};
inline constexpr const char *k_code[] = {"",    "01",  "02",  "03A", "03B", "04A", "04B", "13",  "05",  "S1", "06A",
                                         "06B", "07A", "07B", "08",  "S2",  "09A", "09B", "10A", "10B", "11", "12"};
inline constexpr const char *k_craft[] = {"ツバメ", "ミサゴ", "イヌワシ"};
inline constexpr int k_armor[] = {100, 125, 160};
inline constexpr float k_top[] = {145, 135, 125};
inline constexpr const char *k_rank[] = {"S", "A", "B", "C", "D"};
} // namespace av
