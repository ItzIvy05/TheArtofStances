#include "StanceInput.h"

#include "Settings.h"
#include "SettingsUI.h"
#include "StanceManager.h"

#include <SKSEMenuFramework.h>

namespace Stances
{
    namespace
    {
        [[nodiscard]] bool ShouldBlockInput()
        {
            const auto ui = RE::UI::GetSingleton();
            return !ui || ui->GameIsPaused() || ui->IsMenuOpen(RE::Console::MENU_NAME) || SKSEMenuFramework::IsAnyBlockingWindowOpened();
        }

        // modifiers need flick
        [[nodiscard]] bool Matches(const Settings::Hotkey& a_hotkey, std::uint32_t a_key)
        {
            std::scoped_lock lock{ Settings::Mutex() };
            if (a_key == a_hotkey.key.GetValue()) {
                return a_hotkey.mod1.GetValue() == Settings::kNoModifier && a_hotkey.mod2.GetValue() == Settings::kNoModifier;
            }

            return a_key == a_hotkey.padKey.GetValue() && a_hotkey.padMod1.GetValue() == Settings::kNoModifier && a_hotkey.padMod2.GetValue() == Settings::kNoModifier;
        }

        void OnPress(std::uint32_t a_key)
        {
            for (const auto hotkey : Settings::hotkeys) {
                if (Matches(*hotkey, a_key)) {
                    StanceInput::Trigger(*hotkey);
                    return;
                }
            }
        }
    }

    void StanceInput::Trigger(const Settings::Hotkey& a_hotkey)
    {
        if (&a_hotkey == &Settings::cycleHotkey) {
            StanceManager::CycleStancesPlayer();
        } else if (&a_hotkey == &Settings::wolfHotkey) {
            StanceManager::UpdateStancePlayer(Stance::kWolf);
        } else if (&a_hotkey == &Settings::bearHotkey) {
            StanceManager::UpdateStancePlayer(Stance::kBear);
        } else if (&a_hotkey == &Settings::hawkHotkey) {
            StanceManager::UpdateStancePlayer(Stance::kHawk);
        } else if (&a_hotkey == &Settings::neutralHotkey) {
            StanceManager::UpdateStancePlayer(Stance::kNeutral);
        }
    }

    void StanceInput::Register()
    {
        const auto manager = RE::BSInputDeviceManager::GetSingleton();
        if (!manager) {
            logger::error("BSInputDeviceManager unavailable; stance hotkeys disabled.");
            return;
        }

        manager->AddEventSink(GetSingleton());
        logger::info("Stance input sink registered.");
    }

    RE::BSEventNotifyControl StanceInput::ProcessEvent(RE::InputEvent* const* a_event, [[maybe_unused]] RE::BSTEventSource<RE::InputEvent*>* a_source)
    {
        if (!a_event || ShouldBlockInput()) {
            return RE::BSEventNotifyControl::kContinue;
        }

        if (SettingsUI::ProcessHotkeys(a_event)) {
            return RE::BSEventNotifyControl::kContinue;
        }

        for (auto event = *a_event; event; event = event->next) {
            const auto button = event->AsButtonEvent();
            if (!button || !button->HasIDCode() || !button->IsDown()) {
                continue;
            }

            const auto binding = ModConfigUI::ButtonBinding::FromEvent(button->GetDevice(), button->GetIDCode());
            if (binding.IsSet()) {
                OnPress(binding.key);
            }
        }

        return RE::BSEventNotifyControl::kContinue;
    }
}
