#pragma once

namespace Stances
{
    namespace Settings
    {
        struct Hotkey;
    }

    class StanceInput final : public REX::Singleton<StanceInput>, public RE::BSTEventSink<RE::InputEvent*>
    {
    public:
        static void Register();
        static void Trigger(const Settings::Hotkey& a_hotkey);

        RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>* a_source) override;
    };
}
