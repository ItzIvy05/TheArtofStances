#include "Settings.h"

namespace Stances::Settings
{
    namespace
    {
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

    void Load()
    {
        if (!std::filesystem::exists(INI_PATH)) {
            logger::warn("{} not found. Using default Stances settings.", INI_PATH);
        }

        const auto ini = REX::INI::SettingStore::GetSingleton();
        ini->Init(INI_PATH, "");
        ini->Load();

        widgetSeconds.SetValue(std::clamp(widgetSeconds.GetValue(), kMinWidgetSeconds, kMaxWidgetSeconds));

        for (const auto hotkey : hotkeys) {
            MoveGamepadKey(*hotkey);
        }

        spdlog::set_level(debugLogging.GetValue() ? spdlog::level::info : spdlog::level::warn);

        logger::info("Settings loaded. skillUsePerKill={} scaleWithVictimLevel={} victimLevelMult={} debugLogging={}", skillUsePerKill.GetValue(), scaleWithVictimLevel.GetValue(), victimLevelMult.GetValue(), debugLogging.GetValue());
    }

    void Save()
    {
        REX::INI::SettingStore::GetSingleton()->Save();
    }

    void SetDefaults()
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
    }

    float CalculateKillXP(const RE::Actor* a_victim)
    {
        float result = skillUsePerKill.GetValue();

        if (scaleWithVictimLevel.GetValue() && a_victim) {
            result += static_cast<float>(a_victim->GetLevel()) * victimLevelMult.GetValue();
        }

        return std::max(result, 0.0f);
    }
}
