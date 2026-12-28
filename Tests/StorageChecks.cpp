#include <Foundation/Windows/UtfConversion.h>
#include <GameRuntime/SaveSlots.h>
#include <Platform/Windows/WindowsFileSystem.h>
#include <string_view>

#include "../Assets/Source/Native/Records.h"

/// @brief 別プロセスで読み直す。製品・エディタの保存領域には触れない
int wmain(int argc, wchar_t **argv)
{
    if (argc != 3)
        return 1;
    auto fs = cue::create_windows_file_system();
    auto utf8 = cue::utf16_to_utf8(argv[1]);
    if (!fs.has_value() || !utf8.has_value())
        return 2;
    auto root = cue::Path::create(*utf8.try_value());
    if (!root.has_value())
        return 3;
    auto area = cue::SaveSlots::create(**fs.try_value(), "e0e9e449-0b9b-4903-ac76-66b677e3b948", *root.try_value(),
                                       65536, cue::SaveDomain::Validation);
    if (!area.has_value())
        return 4;
    auto &disk = *area.try_value();
    av::Game g;
    av::Records records;
    const std::wstring_view mode = argv[2];
    if (mode == L"write")
    {
        auto list = disk.list();
        if (!list.has_value() || !list.try_value()->empty())
            return 5;
        records.load(g, {}, {});
        for (int n : {1, 2})
        {
            g.points = n * 1234;
            g.route = n;
            g.settings.invert = n == 2;
            records.insert(g);
            auto data = records.encode(g);
            if (!disk.save(records.slot(), data).has_value())
                return 6;
        }
        return 0;
    }
    auto a = disk.load(0), b = disk.load(1);
    if (!a.has_value() || !b.has_value())
        return 7;
    records.load(g, *a.try_value(), *b.try_value());
    if (mode == L"verify")
    {
        if (!g.settings.invert || g.best != 2468 || g.records.size() != 2)
            return 8;
        auto truncated = *b.try_value();
        truncated.resize(5);
        return disk.save(1, truncated).has_value() ? 0 : 9;
    }
    if (mode != L"recover" || g.settings.invert || g.records.size() != 1 || g.best != 1234 || g.noticeTime <= 0)
        return 10;
    return 0;
}
