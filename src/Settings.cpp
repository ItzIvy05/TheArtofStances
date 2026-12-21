#include "Settings.h"

namespace Stances::Settings
{
    namespace
    {
        std::mutex s_mutex;
        std::atomic<std::uint64_t> s_generation{ 1 };
        std::atomic_bool s_autoHideCached{ kDefaultAutoHideWidget };
        std::atomic_bool s_debugLoggingCached{ false };

        void ResetHotkey(Hotkey& a_hotkey, std::uint32_t a_key)
        {
            a_hotkey.key.SetValue(a_key);
            a_hotkey.mod1.SetValue(kNoModifier);
            a_hotkey.mod2.SetValue(kNoModifier);
            a_hotkey.padKey.SetValue(kDefaultStanceKey);
            a_hotkey.padMod1.SetValue(kNoModifier);
            a_hotkey.padMod2.SetValue(kNoModifier);
        }

        // controller buttons used to share the keyboard slot
        void MoveGamepadKey(Hotkey& a_hotkey)
        {
            const auto key = a_hotkey.key.GetValue();
            if (key == ModConfigUI::ButtonBinding::NONE || key < SKSE::InputMap::kMacro_GamepadOffset) {
                return;
            }

            a_hotkey.padKey.SetValue(key);
            a_hotkey.key.SetValue(ModConfigUI::ButtonBinding::NONE);
        }
    }

    std::mutex& Mutex() noexcept
    {
        return s_mutex;
    }

    std::uint64_t Generation() noexcept
    {
        return s_generation.load(std::memory_order_acquire);
    }

    void BumpGeneration() noexcept
    {
        s_generation.fetch_add(1, std::memory_order_release);
    }

    bool AutoHideCached() noexcept
    {
        return s_autoHideCached.load(std::memory_order_relaxed);
    }

    bool DebugLoggingCached() noexcept
    {
        return s_debugLoggingCached.load(std::memory_order_relaxed);
    }

    void SyncAtomicMirrorsLocked() noexcept
    {
        s_autoHideCached.store(autoHideWidget.GetValue(), std::memory_order_relaxed);
        s_debugLoggingCached.store(debugLogging.GetValue(), std::memory_order_relaxed);
        BumpGeneration();
    }

    void Load()
    {
        std::scoped_lock lock{ s_mutex };
        if (!std::filesystem::exists(INI_PATH)) {
            logger::warn("{} not found. Using default Stances settings.", INI_PATH);
        }

        const auto ini = REX::FIniSettingStore::GetSingleton();
        ini->Init(INI_PATH, "");
        ini->Load();

        widgetSeconds.SetValue(std::clamp(widgetSeconds.GetValue(), kMinWidgetSeconds, kMaxWidgetSeconds));

        for (const auto hotkey : hotkeys) {
            MoveGamepadKey(*hotkey);
        }

        SyncAtomicMirrorsLocked();
        spdlog::set_level(debugLogging.GetValue() ? spdlog::level::info : spdlog::level::warn);

        logger::info("Settings loaded. skillUsePerKill={} scaleWithVictimLevel={} victimLevelMult={} debugLogging={}", skillUsePerKill.GetValue(), scaleWithVictimLevel.GetValue(), victimLevelMult.GetValue(), debugLogging.GetValue());
    }

    void SaveLocked()
    {
        SyncAtomicMirrorsLocked();
        REX::FIniSettingStore::GetSingleton()->Save();
    }

    void Save()
    {
        std::scoped_lock lock{ s_mutex };
        SaveLocked();
    }

    void SetDefaultsLocked()
    {
        ResetHotkey(bearHotkey, kDefaultStanceKey);
        ResetHotkey(wolfHotkey, kDefaultStanceKey);
        ResetHotkey(hawkHotkey, kDefaultStanceKey);
        ResetHotkey(neutralHotkey, kDefaultStanceKey);
        ResetHotkey(cycleHotkey, kDefaultCycleKey);
        showWidget.SetValue(kDefaultShowWidget);
        hudX.SetValue(kDefaultHudX);
        hudY.SetValue(kDefaultHudY);
        hudScale.SetValue(kDefaultHudScale);
        autoHideWidget.SetValue(kDefaultAutoHideWidget);
        widgetSeconds.SetValue(kDefaultWidgetSeconds);
        SyncAtomicMirrorsLocked();
    }

    void SetDefaults()
    {
        std::scoped_lock lock{ s_mutex };
        SetDefaultsLocked();
    }

    float CalculateKillXP(const RE::Actor* a_victim)
    {
        std::scoped_lock lock{ s_mutex };
        float result = skillUsePerKill.GetValue();

        if (scaleWithVictimLevel.GetValue() && a_victim) {
            result += static_cast<float>(a_victim->GetLevel()) * victimLevelMult.GetValue();
        }

        return std::max(result, 0.0f);
    }
}
