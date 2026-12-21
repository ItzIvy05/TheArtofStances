#include "SettingsUI.h"

#include "Settings.h"
#include "StanceInput.h"
#include "StanceManager.h"
#include "Widget.h"

#include <FUCK_API.h>
#include <IconsFontAwesome6.h>

#include <Windows.h>
#include <shellapi.h>

namespace Stances::SettingsUI
{
    namespace
    {
        constexpr auto kGroup = "The Art of Stances";

        struct Bind
        {
            const char* label;
            Settings::Hotkey* hotkey;
            std::uint32_t fallback;
            Stance stance;
            const char* help;
        };

        constexpr std::array kBinds{
            Bind{ "Bear Stance", &Settings::bearHotkey, Settings::kDefaultStanceKey, Stance::kBear, "Switches to Bear stance." },
            Bind{ "Wolf Stance", &Settings::wolfHotkey, Settings::kDefaultStanceKey, Stance::kWolf, "Switches to Wolf stance." },
            Bind{ "Hawk Stance", &Settings::hawkHotkey, Settings::kDefaultStanceKey, Stance::kHawk, "Switches to Hawk stance." },
            Bind{ "Neutral Stance", &Settings::neutralHotkey, Settings::kDefaultStanceKey, Stance::kNeutral, "Drops your current stance." },
            Bind{ "Cycle Stances", &Settings::cycleHotkey, Settings::kDefaultCycleKey, Stance::kNeutral, "Cycles Bear, Wolf, Hawk and Neutral, skipping stances you have not unlocked." }
        };

        std::atomic<const Bind*> s_binding{ nullptr };

        std::array<FUCK::ManagedHotkey, kBinds.size()> s_hotkeys{};
        std::uint64_t s_syncedGeneration{ 0 };

        struct Slot
        {
            REX::INI::U32<>& key;
            REX::INI::I32<>& mod1;
            REX::INI::I32<>& mod2;
        };

        [[nodiscard]] Slot KeyboardSlot(Settings::Hotkey& a_hotkey)
        {
            return { a_hotkey.key, a_hotkey.mod1, a_hotkey.mod2 };
        }

        [[nodiscard]] Slot PadSlot(Settings::Hotkey& a_hotkey)
        {
            return { a_hotkey.padKey, a_hotkey.padMod1, a_hotkey.padMod2 };
        }

        [[nodiscard]] Slot SlotFor(Settings::Hotkey& a_hotkey, std::uint32_t a_key)
        {
            return a_key >= SKSE::InputMap::kMacro_GamepadOffset ? PadSlot(a_hotkey) : KeyboardSlot(a_hotkey);
        }

        [[nodiscard]] Slot ActiveSlot(Settings::Hotkey& a_hotkey)
        {
            return FUCK::GetInputDevice() == FUCK::InputDevice::kGamepad ? PadSlot(a_hotkey) : KeyboardSlot(a_hotkey);
        }

        void SetSlot(const Slot& a_slot, std::uint32_t a_key, std::int32_t a_mod1, std::int32_t a_mod2)
        {
            a_slot.key.SetValue(a_key);
            a_slot.mod1.SetValue(a_mod1);
            a_slot.mod2.SetValue(a_mod2);
        }

        void ClearSlot(const Slot& a_slot)
        {
            SetSlot(a_slot, ModConfigUI::ButtonBinding::NONE, Settings::kNoModifier, Settings::kNoModifier);
        }

        [[nodiscard]] std::string VersionText()
        {
            const auto version = SKSE::GetPluginVersion();
            return std::format("{}.{}.{}", version.major(), version.minor(), version.patch());
        }

        void RestoreDefaults()
        {
            {
                std::scoped_lock lock{ Settings::Mutex() };
                Settings::SetDefaultsLocked();
                Settings::SaveLocked();
            }
            Widget::RequestPop();
        }

        // flick sizes these off their text, so they're measured as they're drawn
        float s_clearWidth = 0.0f;
        float s_helpWidth = 0.0f;

        [[nodiscard]] float Spacing()
        {
            return FUCK::GetStyleVarVec(ImGuiStyleVar_ItemSpacing).x;
        }

        // room between the (?) and the window edge, scaled like flick's own padding
        [[nodiscard]] float EdgePadding()
        {
            return FUCK::UIScale(8.0f);
        }

        // narrows the next widget so the (?) fits inside the window, returns where the (?) starts
        [[nodiscard]] float ReserveRow()
        {
            const float rowEnd = FUCK::GetCursorPos().x + FUCK::GetContentRegionAvail().x;
            FUCK::SetNextItemWidth(-(EdgePadding() + s_helpWidth + Spacing()));
            return rowEnd - EdgePadding() - s_helpWidth;
        }

        void Help(float a_x, const char* a_text)
        {
            FUCK::SameLine();
            FUCK::SetCursorPosX(a_x);
            FUCK::HelpMarker(a_text);
            s_helpWidth = FUCK::GetItemRectSize().x;
        }

        bool Section(const char* a_label)
        {
            return FUCK::CollapsingHeader(a_label, ImGuiTreeNodeFlags_DefaultOpen);
        }

        void Field(const char* a_label, const char* a_value)
        {
            FUCK::LeftLabel(a_label);
            FUCK::TextDisabled("%s", a_value);
        }

        // flick numbers controller buttons 266 higher than skse
        [[nodiscard]] std::uint32_t ToFlickKey(std::uint32_t a_key)
        {
            return a_key >= SKSE::InputMap::kMacro_GamepadOffset ? a_key + SKSE::InputMap::kMacro_GamepadOffset : a_key;
        }

        [[nodiscard]] std::uint32_t FromFlickKey(std::uint32_t a_key)
        {
            return a_key >= SKSE::InputMap::kMaxMacros ? a_key - SKSE::InputMap::kMacro_GamepadOffset : a_key;
        }

        [[nodiscard]] std::int32_t ToFlickMod(std::int32_t a_mod)
        {
            return a_mod == Settings::kNoModifier ? a_mod : static_cast<std::int32_t>(ToFlickKey(static_cast<std::uint32_t>(a_mod)));
        }

        [[nodiscard]] std::int32_t FromFlickMod(std::int32_t a_mod)
        {
            return a_mod < 0 ? Settings::kNoModifier : static_cast<std::int32_t>(FromFlickKey(static_cast<std::uint32_t>(a_mod)));
        }

        // managed hotkeys use 0 for unbound
        [[nodiscard]] std::uint32_t ToManagedKey(std::uint32_t a_key)
        {
            return a_key == ModConfigUI::ButtonBinding::NONE ? 0 : ToFlickKey(a_key);
        }

        FUCK::ManagedHotkey& Sync(FUCK::ManagedHotkey& a_state, const Settings::Hotkey& a_hotkey)
        {
            a_state.kKey = ToManagedKey(a_hotkey.key.GetValue());
            a_state.kMod1 = ToFlickMod(a_hotkey.mod1.GetValue());
            a_state.kMod2 = ToFlickMod(a_hotkey.mod2.GetValue());
            a_state.gKey = ToManagedKey(a_hotkey.padKey.GetValue());
            a_state.gMod1 = ToFlickMod(a_hotkey.padMod1.GetValue());
            a_state.gMod2 = ToFlickMod(a_hotkey.padMod2.GetValue());
            return a_state;
        }

        void CancelBinding()
        {
            if (s_binding.exchange(nullptr)) {
                FUCK::AbortBinding();
            }
        }

        void DrawBind(const Bind& a_bind)
        {
            const bool binding = s_binding.load() == &a_bind;
            const auto label = binding ? std::string{ "Press any key..." } : std::format("{}{}", a_bind.label, StanceManager::IsStanceUnlockedCached(a_bind.stance) ? "" : "  (Locked)");
            const auto slot = ActiveSlot(*a_bind.hotkey);
            std::uint32_t rawKey = ModConfigUI::ButtonBinding::NONE;
            std::int32_t rawMod1 = Settings::kNoModifier;
            std::int32_t rawMod2 = Settings::kNoModifier;
            {
                std::scoped_lock lock{ Settings::Mutex() };
                rawKey = slot.key.GetValue();
                rawMod1 = slot.mod1.GetValue();
                rawMod2 = slot.mod2.GetValue();
            }
            const ModConfigUI::ButtonBinding key{ rawKey };

            FUCK::PushID(a_bind.label);
            const float rowStart = FUCK::GetCursorPos().x;
            const float help = ReserveRow();
            // a bound key's hotkey draws its own label, so the blank one only finds flick's widget column
            FUCK::LeftLabel(key.IsSet() ? " " : label.c_str());

            // same column centre flick gives the checkboxes
            const float center = (FUCK::GetCursorPos().x + help - Spacing()) * 0.5f;
            // flick buttons pad their text 8px a side
            const float notBoundWidth = FUCK::CalcTextSize("Not Bound").x + FUCK::UIScale(16.0f);

            bool clicked = false;
            if (key.IsSet()) {
                FUCK::SetCursorPosX(rowStart);
                clicked = FUCK::Hotkey(std::format("{}###bind", label).c_str(), ToFlickKey(key.key), ToFlickMod(rawMod1), ToFlickMod(rawMod2), true, true, binding);
            } else {
                FUCK::SetCursorPosX(center - notBoundWidth * 0.5f);
                clicked = FUCK::Button("Not Bound");
            }

            if (clicked && !binding) {
                CancelBinding();
                s_binding = &a_bind;
                FUCK::StartBinding(key.IsSet() ? ToFlickKey(key.key) : 0, ToFlickMod(rawMod1), ToFlickMod(rawMod2));
            } else if (clicked) {
                CancelBinding();
            }

            // eraser centred in the gap between the key column and the (?)
            FUCK::SameLine();
            FUCK::SetCursorPosX((center + notBoundWidth * 0.5f + help - s_clearWidth) * 0.5f);
            if (FUCK::Button(ICON_FA_ERASER)) {
                CancelBinding();
                std::scoped_lock lock{ Settings::Mutex() };
                ClearSlot(slot);
                Settings::SaveLocked();
            }
            s_clearWidth = FUCK::GetItemRectSize().x;
            FUCK::SetTooltip("Clears this hotkey.");
            Help(help, a_bind.help);
            FUCK::PopID();
        }

        void Toggle(const char* a_label, REX::INI::Bool<>& a_setting, const char* a_help)
        {
            const float help = ReserveRow();
            bool value = false;
            {
                std::scoped_lock lock{ Settings::Mutex() };
                value = a_setting.GetValue();
            }
            if (FUCK::Checkbox(a_label, &value)) {
                {
                    std::scoped_lock lock{ Settings::Mutex() };
                    a_setting.SetValue(value);
                    Settings::SaveLocked();
                }
                Widget::RequestPop();
            }
            Help(help, a_help);
        }

        void Slider(const char* a_label, REX::INI::I32<>& a_setting, int a_min, int a_max, const char* a_help)
        {
            const float help = ReserveRow();
            int value = 0;
            {
                std::scoped_lock lock{ Settings::Mutex() };
                value = a_setting.GetValue();
            }
            if (FUCK::SliderInt(a_label, &value, a_min, a_max)) {
                {
                    std::scoped_lock lock{ Settings::Mutex() };
                    a_setting.SetValue(value);
                }
                Widget::RequestPop();
            }
            if (FUCK::IsItemDeactivatedAfterEdit()) {
                Settings::Save();
            }
            Help(help, a_help);
        }

        class InfoPage final : public FUCK::ITool, public REX::Singleton<InfoPage>
        {
        public:
            const char* Name() const override
            {
                return "Mod Info";
            }

            const char* Group() const override
            {
                return kGroup;
            }

            void Draw() override
            {
                static const auto log = SKSE::log::log_directory().value_or(std::filesystem::path{}) / std::format("{}.log", SKSE::GetPluginName());
                FUCK::SeparatorText("Mod Info");
                Field("Name", kGroup);
                Field("Version", VersionText().c_str());
                Field("Author", SKSE::GetPluginAuthor().data());

                FUCK::SeparatorText("Resources");
                if (FUCK::Button("View Log File")) {
                    ShellExecuteW(nullptr, L"open", log.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                }
                FUCK::SetTooltip(log.string().c_str());
            }
        };

        class SettingsPage final : public FUCK::ITool, public REX::Singleton<SettingsPage>
        {
        public:
            const char* Name() const override
            {
                return "Settings";
            }

            const char* Group() const override
            {
                return kGroup;
            }

            void Draw() override
            {
                FUCK::Header(ICON_FA_GEAR "  Settings");

                if (Section(ICON_FA_KEYBOARD "  Hotkeys")) {
                    FUCK::Indent();
                    for (const auto& bind : kBinds) {
                        DrawBind(bind);
                    }
                    FUCK::Unindent();
                }

                if (Section(ICON_FA_DISPLAY "  HUD Widget")) {
                    FUCK::Indent();
                    Toggle("Show Stance Widget", Settings::showWidget, "Shows the stance icon on the HUD.");
                    Slider("Widget X", Settings::hudX, 0, 1280, "Moves the stance icon left and right.");
                    Slider("Widget Y", Settings::hudY, 0, 720, "Moves the stance icon up and down.");
                    Slider("Widget Scale %", Settings::hudScale, 25, 300, "Changes the size of the stance icon.");
                    Toggle("Auto-Hide Widget", Settings::autoHideWidget, "Shows the stance icon only for a few seconds after a stance change.");
                    bool autoHide = false;
                    {
                        std::scoped_lock lock{ Settings::Mutex() };
                        autoHide = Settings::autoHideWidget.GetValue();
                    }
                    if (autoHide) {
                        Slider("Widget Popup Seconds", Settings::widgetSeconds, Settings::kMinWidgetSeconds, Settings::kMaxWidgetSeconds, "How long the stance icon stays on screen after a stance change.");
                    }
                    FUCK::Unindent();
                }

                if (FUCK::Button(ICON_FA_ROTATE_LEFT "  Reset")) {
                    CancelBinding();
                    RestoreDefaults();
                }
                FUCK::SetTooltip("Restores the default hotkeys and HUD widget settings.");
            }

            void OnClose() override
            {
                CancelBinding();
            }

            bool OnAsyncInput(const void* a_events) override
            {
                const auto bind = s_binding.load();
                if (!bind) {
                    return false;
                }

                std::uint32_t key = 0;
                std::int32_t mod1 = -1;
                std::int32_t mod2 = -1;
                const auto result = FUCK::UpdateBinding(a_events, &key, &mod1, &mod2);
                if (result == FUCK::BindResult::kBound) {
                    const auto bound = FromFlickKey(key);
                    std::scoped_lock lock{ Settings::Mutex() };
                    SetSlot(SlotFor(*bind->hotkey, bound), bound, FromFlickMod(mod1), FromFlickMod(mod2));
                    Settings::SaveLocked();
                }

                if (result != FUCK::BindResult::kNone) {
                    s_binding = nullptr;
                }

                return true;
            }
        };

        // smf can't bind modifiers
        void FallbackBindRow(ModConfigUI::Renderer& a_renderer, const Bind& a_bind, const Slot& a_slot, const char* a_label, std::uint32_t a_default, ModConfigUI::BindFilter a_filter)
        {
            std::uint32_t rawKey = ModConfigUI::ButtonBinding::NONE;
            {
                std::scoped_lock lock{ Settings::Mutex() };
                rawKey = a_slot.key.GetValue();
            }
            ModConfigUI::ButtonBinding binding{ rawKey };
            if (a_renderer.BindButton(a_label, &binding, ModConfigUI::ButtonBinding{ a_default }, a_bind.help, a_filter)) {
                std::scoped_lock lock{ Settings::Mutex() };
                SetSlot(a_slot, binding.key, Settings::kNoModifier, Settings::kNoModifier);
                Settings::SaveLocked();
            }

            a_renderer.SameLine();
            if (a_renderer.Button(std::format("Clear##{}", a_label).c_str())) {
                std::scoped_lock lock{ Settings::Mutex() };
                ClearSlot(a_slot);
                Settings::SaveLocked();
            }
            a_renderer.ItemTooltip("Clears this hotkey.");

            if (!StanceManager::IsStanceUnlockedCached(a_bind.stance)) {
                a_renderer.SameLine();
                a_renderer.TextDisabled("(Locked)");
            }
        }

        void FallbackToggle(ModConfigUI::Renderer& a_renderer, const char* a_label, REX::INI::Bool<>& a_setting, bool a_default, const char* a_help)
        {
            bool value = false;
            {
                std::scoped_lock lock{ Settings::Mutex() };
                value = a_setting.GetValue();
            }
            if (a_renderer.Checkbox(a_label, &value, a_default, a_help)) {
                {
                    std::scoped_lock lock{ Settings::Mutex() };
                    a_setting.SetValue(value);
                    Settings::SaveLocked();
                }
                Widget::RequestPop();
            }
        }

        void FallbackSlider(ModConfigUI::Renderer& a_renderer, const char* a_label, REX::INI::I32<>& a_setting, std::int32_t a_min, std::int32_t a_max, std::int32_t a_default, const char* a_help)
        {
            std::int32_t previous = 0;
            {
                std::scoped_lock lock{ Settings::Mutex() };
                previous = a_setting.GetValue();
            }
            std::int32_t value = previous;
            const bool released = a_renderer.SliderInt(a_label, &value, a_min, a_max, "%d", a_default, a_help);
            if (value != previous) {
                {
                    std::scoped_lock lock{ Settings::Mutex() };
                    a_setting.SetValue(value);
                }
                Widget::RequestPop();
            }

            if (released) {
                Settings::Save();
            }
        }

        void DrawFallbackPage(ModConfigUI::Renderer& a_renderer)
        {
            a_renderer.SeparatorText("Hotkeys");
            for (const auto& bind : kBinds) {
                FallbackBindRow(a_renderer, bind, KeyboardSlot(*bind.hotkey), bind.label, bind.fallback, ModConfigUI::BindFilter::kKeyboard | ModConfigUI::BindFilter::kMouse);
                FallbackBindRow(a_renderer, bind, PadSlot(*bind.hotkey), std::format("{} (Controller)", bind.label).c_str(), Settings::kDefaultStanceKey, ModConfigUI::BindFilter::kGamepad);
            }

            a_renderer.SeparatorText("HUD Widget");
            FallbackToggle(a_renderer, "Show Stance Widget", Settings::showWidget, Settings::kDefaultShowWidget, "Shows the stance icon on the HUD.");
            FallbackSlider(a_renderer, "Widget X", Settings::hudX, 0, 1280, Settings::kDefaultHudX, "Moves the stance icon left and right.");
            FallbackSlider(a_renderer, "Widget Y", Settings::hudY, 0, 720, Settings::kDefaultHudY, "Moves the stance icon up and down.");
            FallbackSlider(a_renderer, "Widget Scale %", Settings::hudScale, 25, 300, Settings::kDefaultHudScale, "Changes the size of the stance icon.");
            FallbackToggle(a_renderer, "Auto-Hide Widget", Settings::autoHideWidget, Settings::kDefaultAutoHideWidget, "Shows the stance icon only for a few seconds after a stance change.");
            bool autoHide = false;
            {
                std::scoped_lock lock{ Settings::Mutex() };
                autoHide = Settings::autoHideWidget.GetValue();
            }
            if (autoHide) {
                FallbackSlider(a_renderer, "Widget Popup Seconds", Settings::widgetSeconds, Settings::kMinWidgetSeconds, Settings::kMaxWidgetSeconds, Settings::kDefaultWidgetSeconds, "How long the stance icon stays on screen after a stance change.");
            }
        }
    }

    void Register()
    {
        if (FUCK::Connect(SKSE::GetPluginName().data())) {
            FUCK::RegisterTool(InfoPage::GetSingleton());
            FUCK::RegisterTool(SettingsPage::GetSingleton());
            logger::info("Registered FLICK menu.");
            return;
        }

        static const std::string version = VersionText();
        static const ModConfigUI::ModInfo modInfo{ SKSE::GetPluginName().data(), kGroup, version.c_str(), SKSE::GetPluginAuthor().data(), nullptr, nullptr, nullptr };
        static constexpr ModConfigUI::Page pages[] = { { "Settings", DrawFallbackPage } };
        ModConfigUI::Install(modInfo, pages, RestoreDefaults);
    }

    bool ProcessHotkeys(RE::InputEvent* const* a_event)
    {
        if (!FUCK::GetInterface()) {
            return false;
        }

        const auto gen = Settings::Generation();
        if (gen != s_syncedGeneration) {
            std::scoped_lock lock{ Settings::Mutex() };
            for (std::size_t i = 0; i < kBinds.size(); ++i) {
                Sync(s_hotkeys[i], *kBinds[i].hotkey);
            }
            s_syncedGeneration = Settings::Generation();
        }
        for (std::size_t i = 0; i < kBinds.size(); ++i) {
            if (FUCK::ProcessManagedHotkey(a_event, s_hotkeys[i])) {
                StanceInput::Trigger(*kBinds[i].hotkey);
            }
        }

        return true;
    }
}
