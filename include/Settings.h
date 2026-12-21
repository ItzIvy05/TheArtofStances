#pragma once

#include <mutex>

namespace Stances::Settings
{
    inline constexpr const char* INI_PATH = "Data/SKSE/Plugins/Stances.ini";

    inline constexpr std::uint32_t kDefaultStanceKey = ModConfigUI::ButtonBinding::NONE;
    inline constexpr std::uint32_t kDefaultCycleKey = RE::BSKeyboardDevice::Key::kC;
    inline constexpr bool kDefaultShowWidget = true;
    inline constexpr int kDefaultHudX = 1237;
    inline constexpr int kDefaultHudY = 661;
    inline constexpr int kDefaultHudScale = 25;
    inline constexpr bool kDefaultAutoHideWidget = false;
    inline constexpr int kMinWidgetSeconds = 3;
    inline constexpr int kMaxWidgetSeconds = 15;
    inline constexpr int kDefaultWidgetSeconds = 10;
    inline constexpr std::int32_t kNoModifier = -1;


    inline REX::INI::F32<> skillUsePerKill{ "XP", "fSkillUsePerKill", 8.0f };
    inline REX::INI::Bool<> scaleWithVictimLevel{ "XP", "bScaleWithVictimLevel", true };
    inline REX::INI::F32<> victimLevelMult{ "XP", "fVictimLevelMult", 0.35f };
    inline REX::INI::U32<> bearKey{ "Keybinds", "iBearStanceKey", kDefaultStanceKey };
    inline REX::INI::I32<> bearMod1{ "Keybinds", "iBearStanceMod1", kNoModifier };
    inline REX::INI::I32<> bearMod2{ "Keybinds", "iBearStanceMod2", kNoModifier };
    inline REX::INI::U32<> bearPadKey{ "Keybinds", "iBearStancePadKey", kDefaultStanceKey };
    inline REX::INI::I32<> bearPadMod1{ "Keybinds", "iBearStancePadMod1", kNoModifier };
    inline REX::INI::I32<> bearPadMod2{ "Keybinds", "iBearStancePadMod2", kNoModifier };
    inline REX::INI::U32<> wolfKey{ "Keybinds", "iWolfStanceKey", kDefaultStanceKey };
    inline REX::INI::I32<> wolfMod1{ "Keybinds", "iWolfStanceMod1", kNoModifier };
    inline REX::INI::I32<> wolfMod2{ "Keybinds", "iWolfStanceMod2", kNoModifier };
    inline REX::INI::U32<> wolfPadKey{ "Keybinds", "iWolfStancePadKey", kDefaultStanceKey };
    inline REX::INI::I32<> wolfPadMod1{ "Keybinds", "iWolfStancePadMod1", kNoModifier };
    inline REX::INI::I32<> wolfPadMod2{ "Keybinds", "iWolfStancePadMod2", kNoModifier };
    inline REX::INI::U32<> hawkKey{ "Keybinds", "iHawkStanceKey", kDefaultStanceKey };
    inline REX::INI::I32<> hawkMod1{ "Keybinds", "iHawkStanceMod1", kNoModifier };
    inline REX::INI::I32<> hawkMod2{ "Keybinds", "iHawkStanceMod2", kNoModifier };
    inline REX::INI::U32<> hawkPadKey{ "Keybinds", "iHawkStancePadKey", kDefaultStanceKey };
    inline REX::INI::I32<> hawkPadMod1{ "Keybinds", "iHawkStancePadMod1", kNoModifier };
    inline REX::INI::I32<> hawkPadMod2{ "Keybinds", "iHawkStancePadMod2", kNoModifier };
    inline REX::INI::U32<> neutralKey{ "Keybinds", "iNeutralStanceKey", kDefaultStanceKey };
    inline REX::INI::I32<> neutralMod1{ "Keybinds", "iNeutralStanceMod1", kNoModifier };
    inline REX::INI::I32<> neutralMod2{ "Keybinds", "iNeutralStanceMod2", kNoModifier };
    inline REX::INI::U32<> neutralPadKey{ "Keybinds", "iNeutralStancePadKey", kDefaultStanceKey };
    inline REX::INI::I32<> neutralPadMod1{ "Keybinds", "iNeutralStancePadMod1", kNoModifier };
    inline REX::INI::I32<> neutralPadMod2{ "Keybinds", "iNeutralStancePadMod2", kNoModifier };
    inline REX::INI::U32<> cycleKey{ "Keybinds", "iCycleStanceKey", kDefaultCycleKey };
    inline REX::INI::I32<> cycleMod1{ "Keybinds", "iCycleStanceMod1", kNoModifier };
    inline REX::INI::I32<> cycleMod2{ "Keybinds", "iCycleStanceMod2", kNoModifier };
    inline REX::INI::U32<> cyclePadKey{ "Keybinds", "iCycleStancePadKey", kDefaultStanceKey };
    inline REX::INI::I32<> cyclePadMod1{ "Keybinds", "iCycleStancePadMod1", kNoModifier };
    inline REX::INI::I32<> cyclePadMod2{ "Keybinds", "iCycleStancePadMod2", kNoModifier };
    inline REX::INI::Bool<> showWidget{ "HUD", "bShowWidget", kDefaultShowWidget };
    inline REX::INI::I32<> hudX{ "HUD", "iHudX", kDefaultHudX };
    inline REX::INI::I32<> hudY{ "HUD", "iHudY", kDefaultHudY };
    inline REX::INI::I32<> hudScale{ "HUD", "iHudScale", kDefaultHudScale };
    inline REX::INI::Bool<> autoHideWidget{ "HUD", "bAutoHideWidget", kDefaultAutoHideWidget };
    inline REX::INI::I32<> widgetSeconds{ "HUD", "iWidgetSeconds", kDefaultWidgetSeconds };
    inline REX::INI::Bool<> debugLogging{ "Debug", "bEnableLogging", false };

    struct Hotkey
    {
        REX::INI::U32<>& key;
        REX::INI::I32<>& mod1;
        REX::INI::I32<>& mod2;
        REX::INI::U32<>& padKey;
        REX::INI::I32<>& padMod1;
        REX::INI::I32<>& padMod2;
    };

    inline Hotkey bearHotkey{ bearKey, bearMod1, bearMod2, bearPadKey, bearPadMod1, bearPadMod2 };
    inline Hotkey wolfHotkey{ wolfKey, wolfMod1, wolfMod2, wolfPadKey, wolfPadMod1, wolfPadMod2 };
    inline Hotkey hawkHotkey{ hawkKey, hawkMod1, hawkMod2, hawkPadKey, hawkPadMod1, hawkPadMod2 };
    inline Hotkey neutralHotkey{ neutralKey, neutralMod1, neutralMod2, neutralPadKey, neutralPadMod1, neutralPadMod2 };
    inline Hotkey cycleHotkey{ cycleKey, cycleMod1, cycleMod2, cyclePadKey, cyclePadMod1, cyclePadMod2 };
    inline constexpr std::array hotkeys{ &bearHotkey, &wolfHotkey, &hawkHotkey, &neutralHotkey, &cycleHotkey };

    [[nodiscard]] std::mutex& Mutex() noexcept;
    [[nodiscard]] std::uint64_t Generation() noexcept;
    void BumpGeneration() noexcept;
    [[nodiscard]] bool AutoHideCached() noexcept;
    [[nodiscard]] bool DebugLoggingCached() noexcept;
    void SyncAtomicMirrorsLocked() noexcept;
    void Load();
    void Save();
    void SaveLocked();
    void SetDefaults();
    void SetDefaultsLocked();
    [[nodiscard]] float CalculateKillXP(const RE::Actor* a_victim);
}
