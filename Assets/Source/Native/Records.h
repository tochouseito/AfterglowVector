#pragma once

#include "GameTypes.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace av
{
/// @brief 2スロットを交互に更新し、設定と経路別上位10件の前回分を残す
class Records final
{
  public:
    /// @brief 最新の正常な世代を取り込む。未保存のスロットには空の範囲を渡す
    void load(Game &a_game, std::span<const std::byte> a_first, std::span<const std::byte> a_second)
    {
        Snapshot first, second;
        const bool validFirst = decode(a_first, first);
        const bool validSecond = decode(a_second, second);
        const auto delta = second.generation - first.generation;
        const bool useSecond = validSecond && (!validFirst || (delta != 0 && delta < 0x80000000u));
        Snapshot empty;
        auto &chosen = useSecond ? second : (validFirst ? first : empty);
        m_generation = chosen.generation;
        m_slot = useSecond || !validFirst ? 1u : 0u;
        m_pending = false;
        a_game.settings = chosen.settings;
        a_game.records = std::move(chosen.records);
        a_game.best = best(a_game);
        if ((!a_first.empty() && !validFirst) || (!a_second.empty() && !validSecond))
        {
            a_game.notice =
                validFirst || validSecond ? "前回の保存データを復元しました" : "保存データを読めず初期値に戻しました";
            a_game.noticeTime = 4.0f;
        }
    }

    /// @brief 得点と評価点がともに等しければ先着順を守り、経路内の11位だけを除く
    void insert(Game &a_game) const
    {
        if (a_game.single_stage() || a_game.page == Page::Failed || a_game.lost || a_game.lives <= 0 ||
            a_game.route < 1 || a_game.route > 2)
            return;
        Score item;
        item.points = a_game.points;
        item.route = a_game.route;
        item.craft = a_game.craft;
        item.rank = a_game.rank;
        item.grade = a_game.totalGrade;
        item.date = timestamp();
        auto &scores = a_game.records;
        const auto position = std::upper_bound(scores.begin(), scores.end(), item, higher);
        scores.insert(position, std::move(item));
        int count = 0;
        for (auto it = scores.begin(); it != scores.end(); ++it)
        {
            if (it->route == a_game.route && ++count > k_perRoute)
            {
                scores.erase(it);
                break;
            }
        }
        a_game.best = best(a_game);
    }

    /// @brief 分岐前は両経路の最高点、決定後はその経路だけを対象にする
    [[nodiscard]] static int best(const Game &a_game)
    {
        for (const auto &s : a_game.records)
            if (a_game.route == 0 || s.route == a_game.route)
                return s.points;
        return 0;
    }

    /// @brief 次の保存先を選び、CPUのパディングや文字列オブジェクトに依存しない形式で返す
    [[nodiscard]] std::vector<std::byte> encode(const Game &a_game)
    {
        std::vector<std::byte> data;
        data.reserve(k_header + k_row * a_game.records.size() + 4);
        const auto byte = [&](int a_value) { data.push_back(static_cast<std::byte>(a_value)); };
        const auto &s = a_game.settings;
        append(data, k_magic);
        byte(k_format);
        byte(k_rules);
        append(data, m_generation + 1);
        byte(s.resolution);
        byte(s.quality);
        byte(s.shake);
        byte((s.vsync ? 1 : 0) | (s.invert ? 2 : 0) | (s.bank ? 4 : 0) | (s.rumble ? 8 : 0));
        byte(static_cast<int>(a_game.records.size()));
        for (const auto &record : a_game.records)
        {
            append(data, static_cast<std::uint32_t>(record.points));
            byte(record.craft);
            byte(record.route);
            byte(record.rank);
            byte(record.grade);
            for (char c : record.date)
                byte(c);
        }
        append(data, checksum(data));
        ++m_generation;
        m_slot ^= 1u;
        m_pending = true;
        return data;
    }

    /// @brief encode 直後に CueEngine へ渡す保存スロット
    [[nodiscard]] unsigned slot() const
    {
        return m_slot;
    }

    /// @brief 保存に失敗した時は、次も同じスロットに書いて正常な世代を保護する
    void failed()
    {
        if (m_pending)
        {
            --m_generation;
            m_slot ^= 1u;
            m_pending = false;
        }
    }

  private:
    struct Snapshot
    {
        Settings settings{};
        std::vector<Score> records{};
        std::uint32_t generation{};
    };

    static constexpr std::uint32_t k_magic = 0x52564741; // AGVR
    static constexpr int k_format = 1;
    static constexpr int k_rules = 2; // 残光誘導を含むスコア仕様
    static constexpr int k_perRoute = 10;
    static constexpr std::size_t k_header = 15;
    static constexpr std::size_t k_row = 24;

    /// @brief ランク記号よりも細かい評価点を同点比較に使う
    static bool higher(const Score &a_left, const Score &a_right)
    {
        if (a_left.points != a_right.points)
            return a_left.points > a_right.points;
        return a_left.grade > a_right.grade;
    }

    /// @brief ローカルの達成日時を分単位の固定長にする
    static std::string timestamp()
    {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
        char stamp[17]{};
#ifdef _WIN32
        const bool converted = localtime_s(&local, &now) == 0;
#else
        const bool converted = localtime_r(&now, &local) != nullptr;
#endif
        if (converted && std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M", &local) == 16)
            return stamp;
        return "0000-00-00 00:00";
    }

    /// @brief 32bit 整数をリトルエンディアンで追加する
    static void append(std::vector<std::byte> &a_bytes, std::uint32_t a_value)
    {
        for (int shift = 0; shift < 32; shift += 8)
            a_bytes.push_back(static_cast<std::byte>(a_value >> shift));
    }

    /// @brief 領域のサイズを検証した後で整数を読む
    static std::uint32_t read(std::span<const std::byte> a_bytes, std::size_t a_offset)
    {
        std::uint32_t value = 0;
        for (int shift = 0; shift < 32; shift += 8)
            value |= std::to_integer<std::uint32_t>(a_bytes[a_offset++]) << shift;
        return value;
    }

    /// @brief 保存中断や偶発的な破損を検出するための FNV-1a
    static std::uint32_t checksum(std::span<const std::byte> a_bytes)
    {
        std::uint32_t value = 2166136261u;
        for (const auto c : a_bytes)
            value = (value ^ std::to_integer<std::uint32_t>(c)) * 16777619u;
        return value;
    }

    /// @brief 形式、仕様版、長さ、検査値、各項目がそろったデータだけを採用する
    static bool decode(std::span<const std::byte> a_bytes, Snapshot &a_out)
    {
        if (a_bytes.size() < k_header + 4 || read(a_bytes, 0) != k_magic)
            return false;
        const auto byte = [&](std::size_t a_offset) { return std::to_integer<int>(a_bytes[a_offset]); };
        const int count = byte(14);
        if (byte(4) != k_format || byte(5) != k_rules || count > 2 * k_perRoute ||
            a_bytes.size() != k_header + k_row * count + 4)
            return false;
        const auto end = a_bytes.size() - 4;
        if (read(a_bytes, end) != checksum(a_bytes.first(end)))
            return false;
        if (byte(10) > 2 || byte(11) > 2 || byte(12) > 2 || byte(13) > 15)
            return false;
        a_out.generation = read(a_bytes, 6);
        auto &s = a_out.settings;
        s.resolution = byte(10);
        s.quality = byte(11);
        s.shake = byte(12);
        const int flags = byte(13);
        s.vsync = (flags & 1) != 0;
        s.invert = (flags & 2) != 0;
        s.bank = (flags & 4) != 0;
        s.rumble = (flags & 8) != 0;
        std::array<int, 3> counts{};
        for (std::size_t pos = k_header; pos < end; pos += k_row)
        {
            Score item;
            const auto points = read(a_bytes, pos);
            item.craft = byte(pos + 4);
            item.route = byte(pos + 5);
            item.rank = byte(pos + 6);
            item.grade = byte(pos + 7);
            if (points > 99999999u || item.craft > 2 || item.route < 1 || item.route > 2 || item.rank > 4 ||
                item.grade > 100 || ++counts[item.route] > k_perRoute)
                return false;
            item.points = static_cast<int>(points);
            constexpr std::string_view k_stamp = "0000-00-00 00:00";
            for (std::size_t j = 0; j < k_stamp.size(); ++j)
            {
                const auto c = static_cast<char>(byte(pos + 8 + j));
                if (k_stamp[j] == '0' ? (c < '0' || c > '9') : c != k_stamp[j])
                    return false;
                item.date += c;
            }
            if (!a_out.records.empty() && higher(item, a_out.records.back()))
                return false;
            a_out.records.push_back(std::move(item));
        }
        return true;
    }

    std::uint32_t m_generation{};
    unsigned m_slot{1};
    bool m_pending{};
};
} // namespace av
