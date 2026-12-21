#pragma once

#include "RE/A/ActorKill.h"

namespace Stances
{
    void InstallKillAttributionHooks();
    void ResetKillAttribution() noexcept;

    class HitAttributionSink final : public REX::Singleton<HitAttributionSink>, public RE::BSTEventSink<RE::TESHitEvent>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* a_event, RE::BSTEventSource<RE::TESHitEvent>* a_source) override;
    };

    class KillXPEventSink final : public REX::Singleton<KillXPEventSink>, public RE::BSTEventSink<RE::ActorKill::Event>
    {
    public:
        RE::BSEventNotifyControl ProcessEvent(const RE::ActorKill::Event* a_event, RE::BSTEventSource<RE::ActorKill::Event>* a_source) override;
    };
}
