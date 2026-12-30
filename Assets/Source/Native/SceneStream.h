#pragma once

#include "ScenePlan.h"
#include <Script/Behaviour.h>

namespace av
{
/// @brief 要求は常駐 Director の所有。ロード成功まではインスタンスを外部に渡さない
class SceneStream
{
    struct Slot
    {
        CueScriptSceneRequest ticket{};
        CueScriptSceneInstance scene{};
        bool failed{};
    };
    // Tools/GenerateAssets.py の asset_id("scene/"+name) と対応
    static constexpr const char *k_ids[] = {"",
                                            "fd90e4ef-5c7d-5f0d-b481-a15446b04e25",
                                            "7ea7c779-66fc-57f1-aa33-9051153b7d4b",
                                            "a7881294-247f-53b1-807a-27b52760b346",
                                            "6766b8a4-3899-5295-89cb-d6ffd07b24be",
                                            "d0f50408-dbc7-5b66-b263-681c505cde01",
                                            "f12176d8-50c4-5c6c-acf6-d8c998f309a0",
                                            "657e440c-8212-51ee-b76d-3b29cac1d1ed",
                                            "1976bccc-d67f-5725-8611-1c328d310eb4",
                                            "1164ef6f-e994-5edb-b8f3-4af00fed903f",
                                            "6bbf29df-16de-5131-8a11-72b22df0be07",
                                            "008154a4-2b61-582b-b157-237b3a1721ad",
                                            "f5946591-fd9a-5d47-a47f-9416138a2786",
                                            "71187a94-dc8c-5e9b-8adc-3f5983c9b844",
                                            "a5552482-2c7a-5eba-aee0-28235136099d",
                                            "8963538d-93db-5816-87ef-40cf47b82547",
                                            "76ff8674-6295-500a-bfed-8b66e3cc0c71",
                                            "40b5f318-0526-5eb1-8499-f01d937688e7",
                                            "51c60343-0a1b-5128-aeff-ded7630a0cbf",
                                            "b236b9e7-eae1-51f9-beb3-7e9305996af5",
                                            "2d4e3026-716d-597b-a87f-6e0199783bb5",
                                            "bb7dce6d-5c86-5142-835d-66055933d5fe",
                                            "bd0fa0a0-937f-53e1-9c61-b4e92049fc74",
                                            "24995f8d-3d54-5f08-8f2d-49de3cd68c09"};
    static_assert(sizeof(k_ids) / sizeof(*k_ids) == ScenePlan::k_count);
    std::array<Slot, ScenePlan::k_count> m_slots{};

    static void poll(cue::GameObject root, Slot &slot)
    {
        if (!slot.ticket.value || slot.scene.world || slot.failed)
            return;
        auto state = root.scene_load_status(slot.ticket);
        if (state.has_value())
        {
            if (*state.try_value() == cue::ScriptAssetStatus::Loading)
                return;
            if (*state.try_value() == cue::ScriptAssetStatus::Ready)
            {
                auto loaded = root.loaded_scene(slot.ticket);
                if (loaded.has_value())
                {
                    slot.scene = *loaded.try_value();
                    return;
                }
            }
        }
        slot.failed = true;
    }

  public:
    enum class State
    {
        Loading,
        Ready,
        Failed
    };
    CueScriptSceneInstance instance(int n) const
    {
        return m_slots[n].scene;
    }

    /// @brief 必要なシーンを先に要求し、準備が完了した更新で古い実体を解放する
    template <class Release> State sync(cue::GameObject root, const ScenePlan &plan, bool retry, Release &&release)
    {
        auto state = State::Ready;
        for (int n = 1; n < ScenePlan::k_count; ++n)
        {
            auto &slot = m_slots[n];
            poll(root, slot);
            if (!plan.wanted[n])
                continue;
            if (retry && slot.failed)
                slot = {};
            if (!slot.ticket.value && !slot.failed)
            {
                auto request = root.load_scene(k_ids[n]);
                if (request.has_value())
                    slot.ticket = *request.try_value();
                else
                    slot.failed = true;
            }
            if (plan.required[n] && !slot.scene.world)
            {
                if (slot.failed)
                    state = State::Failed;
                else if (state != State::Failed)
                    state = State::Loading;
            }
        }
        if (state != State::Ready)
            return state;
        for (int n = 1; n < ScenePlan::k_count; ++n)
        {
            if (plan.wanted[n])
                continue;
            auto &slot = m_slots[n];
            if (slot.scene.world)
            {
                if (!root.unload_scene(slot.scene).has_value())
                    continue;
                release(n);
            }
            else if (slot.ticket.value && !slot.failed)
            {
                if (!root.cancel_scene_load(slot.ticket).has_value())
                    continue;
            }
            slot = {};
        }
        return state;
    }
};
} // namespace av
