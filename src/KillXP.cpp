#include "KillXP.h"

#include "CustomSkillsAPI.h"
#include "Settings.h"
#include "StanceManager.h"

#include <mutex>

namespace Stances
{
    namespace
    {
        using CustomSkillsAPI::SKILL_ID;

        constexpr RE::FormID kUnarmedFormID = 0x000001F4;
        constexpr std::uint32_t kHitFreshnessMs = 250;
        constexpr std::size_t kSlotCount = 8;

        enum class HitKind : std::uint8_t
        {
            kMelee,
            kNonMelee,
            kIgnoreRider
        };

        struct HitSlot
        {
            // bit 0 is melee flag, upper bits hold victim FormID
            std::atomic<std::uint64_t> entry{ 0 };
            std::atomic<std::uint32_t> timeMs{ 0 };
        };

        struct PendingKillSlot
        {
            std::atomic<RE::FormID> victimID{ 0 };
            std::atomic<std::uint32_t> timeMs{ 0 };
            std::atomic<float> xp{ 0.0f };
            std::atomic<std::uint16_t> victimLevel{ 0 };
        };

        std::atomic_bool g_warnedInterfaceNotReady{ false };
        std::array<HitSlot, kSlotCount> g_hitSlots{};
        std::atomic<std::size_t> g_hitCursor{ 0 };
        std::array<PendingKillSlot, kSlotCount> g_pendingKills{};
        std::atomic<std::size_t> g_pendingCursor{ 0 };

        struct KillFrame
        {
            RE::Actor* victim;
            RE::Actor* attacker;
            KillFrame* previous;
        };

        thread_local KillFrame* t_killFrameTop = nullptr;

        struct ScopedKillFrame
        {
            KillFrame frame;

            ScopedKillFrame(RE::Actor* a_victim, RE::Actor* a_attacker) noexcept :
                frame{ a_victim, a_attacker, t_killFrameTop }
            {
                t_killFrameTop = &frame;
            }

            ~ScopedKillFrame() noexcept
            {
                t_killFrameTop = frame.previous;
            }

            ScopedKillFrame(const ScopedKillFrame&) = delete;
            ScopedKillFrame& operator=(const ScopedKillFrame&) = delete;
        };

        // Track the raw attacker passed into KillImpl before Skyrim attributes teammate and summon kills to the player.
        // Actor::KillImpl vtable slot 0x10E on SE/AE (CommonLibSSE-NG/include/RE/A/Actor.h:574).
        // Hook Actor and Character vtables separately via templated thunks (NoahBoddie/death-defiance-system/src/Hooks/Hook_KillImpl.h:13-16).
        template <std::size_t Slot>
        struct KillImplHook
        {
            static void thunk(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage, bool a_sendEvent, bool a_ragdollInstant)
            {
                const ScopedKillFrame frame{ a_this, a_attacker };
                func(a_this, a_attacker, a_damage, a_sendEvent, a_ragdollInstant);
            }

            static inline REL::Relocation<decltype(thunk)> func;
        };

        [[nodiscard]] RE::Actor* ResolveTrueKiller(const RE::Actor* a_victim, RE::Actor* a_eventKiller) noexcept
        {
            for (const auto* cursor = t_killFrameTop; cursor; cursor = cursor->previous) {
                if (cursor->victim == a_victim) {
                    return cursor->attacker;
                }
            }

            return a_eventKiller;
        }

        [[nodiscard]] bool IsPlayerKill(RE::Actor* a_killer)
        {
            return a_killer && a_killer->IsPlayerRef();
        }

        [[nodiscard]] bool IsValidVictim(RE::Actor* a_victim)
        {
            if (!a_victim || a_victim->IsPlayerRef()) {
                return false;
            }

            // not exposed in the ini on purpose
            if (a_victim->IsPlayerTeammate()) {
                return false;
            }

            if (a_victim->IsCommandedActor()) {
                const auto commander = a_victim->GetCommandingActor();
                if (commander && commander->IsPlayerRef()) {
                    return false;
                }
            }

            return true;
        }

        [[nodiscard]] bool IsFresh(std::uint32_t a_nowMs, std::uint32_t a_stampMs) noexcept
        {
            return (a_nowMs - a_stampMs) <= kHitFreshnessMs;
        }

        [[nodiscard]] bool HasFreshMeleeHit(RE::FormID a_victimID, std::uint32_t a_nowMs) noexcept
        {
            for (const auto& slot : g_hitSlots) {
                const auto entry = slot.entry.load(std::memory_order_acquire);
                if ((entry >> 1) == a_victimID && (entry & 1ull) != 0 && IsFresh(a_nowMs, slot.timeMs.load(std::memory_order_relaxed))) {
                    return true;
                }
            }
            return false;
        }

        void RecordHit(RE::FormID a_victimID, bool a_melee, std::uint32_t a_nowMs) noexcept
        {
            const auto packed = (static_cast<std::uint64_t>(a_victimID) << 1) | (a_melee ? 1ull : 0ull);
            for (auto& slot : g_hitSlots) {
                const auto entry = slot.entry.load(std::memory_order_acquire);
                if ((entry >> 1) == a_victimID) {
                    slot.timeMs.store(a_nowMs, std::memory_order_relaxed);
                    slot.entry.store(packed, std::memory_order_release);
                    return;
                }
            }
            auto& slot = g_hitSlots[g_hitCursor.fetch_add(1, std::memory_order_relaxed) % kSlotCount];
            slot.timeMs.store(a_nowMs, std::memory_order_relaxed);
            slot.entry.store(packed, std::memory_order_release);
        }

        [[nodiscard]] bool ConsumeFreshHit(RE::FormID a_victimID, std::uint32_t a_nowMs, bool& a_outMelee) noexcept
        {
            bool found = false;
            bool melee = false;
            std::uint32_t bestAge = kHitFreshnessMs + 1u;
            for (auto& slot : g_hitSlots) {
                const auto entry = slot.entry.load(std::memory_order_acquire);
                if ((entry >> 1) != a_victimID) {
                    continue;
                }
                const auto age = a_nowMs - slot.timeMs.load(std::memory_order_relaxed);
                slot.entry.store(0u, std::memory_order_release);
                if (age <= kHitFreshnessMs && age < bestAge) {
                    found = true;
                    melee = (entry & 1ull) != 0;
                    bestAge = age;
                }
            }
            a_outMelee = melee;
            return found;
        }

        void ClearPendingKill(RE::FormID a_victimID) noexcept
        {
            for (auto& slot : g_pendingKills) {
                if (slot.victimID.load(std::memory_order_acquire) == a_victimID) {
                    auto expected = a_victimID;
                    slot.victimID.compare_exchange_strong(expected, 0u, std::memory_order_acq_rel);
                }
            }
        }

        void RecordPendingKill(RE::FormID a_victimID, float a_xp, std::uint16_t a_level, std::uint32_t a_nowMs) noexcept
        {
            for (auto& slot : g_pendingKills) {
                if (slot.victimID.load(std::memory_order_acquire) == a_victimID) {
                    slot.xp.store(a_xp, std::memory_order_relaxed);
                    slot.victimLevel.store(a_level, std::memory_order_relaxed);
                    slot.timeMs.store(a_nowMs, std::memory_order_relaxed);
                    slot.victimID.store(a_victimID, std::memory_order_release);
                    return;
                }
            }
            auto& slot = g_pendingKills[g_pendingCursor.fetch_add(1, std::memory_order_relaxed) % kSlotCount];
            slot.xp.store(a_xp, std::memory_order_relaxed);
            slot.victimLevel.store(a_level, std::memory_order_relaxed);
            slot.timeMs.store(a_nowMs, std::memory_order_relaxed);
            slot.victimID.store(a_victimID, std::memory_order_release);
        }

        [[nodiscard]] bool HasFreshPendingKill(RE::FormID a_victimID, std::uint32_t a_nowMs) noexcept
        {
            for (auto& slot : g_pendingKills) {
                if (slot.victimID.load(std::memory_order_acquire) != a_victimID) {
                    continue;
                }
                if (IsFresh(a_nowMs, slot.timeMs.load(std::memory_order_relaxed))) {
                    return true;
                }
                auto expected = a_victimID;
                slot.victimID.compare_exchange_strong(expected, 0u, std::memory_order_acq_rel);
            }
            return false;
        }

        [[nodiscard]] bool ConsumeFreshPendingKill(RE::FormID a_victimID, std::uint32_t a_nowMs, float& a_outXP, std::uint16_t& a_outLevel) noexcept
        {
            for (auto& slot : g_pendingKills) {
                if (slot.victimID.load(std::memory_order_acquire) != a_victimID) {
                    continue;
                }
                const auto stamp = slot.timeMs.load(std::memory_order_relaxed);
                const auto xp = slot.xp.load(std::memory_order_relaxed);
                const auto level = slot.victimLevel.load(std::memory_order_relaxed);
                auto expected = a_victimID;
                if (!slot.victimID.compare_exchange_strong(expected, 0u, std::memory_order_acq_rel)) {
                    continue;
                }
                if (IsFresh(a_nowMs, stamp)) {
                    a_outXP = xp;
                    a_outLevel = level;
                    return true;
                }
            }
            return false;
        }

        [[nodiscard]] HitKind ClassifyHitSource(const RE::TESHitEvent* a_event, RE::FormID a_victimID, std::uint32_t a_nowMs, bool a_hasPending)
        {
            if (a_event->source == kUnarmedFormID) {
                return HitKind::kMelee;
            }

            const auto form = RE::TESForm::LookupByID(a_event->source);
            if (!form) {
                return HitKind::kNonMelee;
            }

            // TESObjectWEAP::IsMelee covers hand-to-hand and 1H/2H melee weapons while excluding bows, staves, and crossbows (CommonLibSSE-NG/src/RE/T/TESObjectWEAP.cpp:59-73)
            if (const auto weapon = form->As<RE::TESObjectWEAP>()) {
                return weapon->IsMelee() ? HitKind::kMelee : HitKind::kNonMelee;
            }

            // preserve melee attribution when a melee weapon enchantment or contact hit spell rides along with a fresh melee hit or pending one-shot kill, excluding staff enchantments (CommonLibSSE-NG/include/RE/M/MagicSystem.h:73-84)
            const auto magic = form->As<RE::MagicItem>();
            const bool contactRider = magic && a_event->projectile == 0 && magic->GetDelivery() == RE::MagicSystem::Delivery::kTouch && magic->GetSpellType() != RE::MagicSystem::SpellType::kStaffEnchantment;
            if (contactRider && (a_hasPending || HasFreshMeleeHit(a_victimID, a_nowMs))) {
                return HitKind::kIgnoreRider;
            }

            return HitKind::kNonMelee;
        }

        void AwardKillXP(float a_xp, RE::FormID a_killerID, RE::FormID a_victimID, std::uint16_t a_victimLevel)
        {
            auto* customSkills = CustomSkillsAPI::GetInterface();
            if (!customSkills) {
                if (!g_warnedInterfaceNotReady.exchange(true)) {
                    logger::warn("Custom Skills Framework interface is not ready; Stances kill XP cannot be awarded yet.");
                }
                return;
            }

            if (g_warnedInterfaceNotReady.exchange(false)) {
                logger::info("Custom Skills Framework interface is now available; Stances kill XP awards resumed.");
            }

            if (a_xp <= 0.0f) {
                return;
            }

            // skill-use magnitude, csf applies the Stances.json formula
            customSkills->AdvanceSkill(SKILL_ID, a_xp);

            if (Settings::DebugLoggingCached()) {
                logger::info("Advanced {} by {} skill-use magnitude. killer=0x{:08X} victim=0x{:08X} victimLevel={}", SKILL_ID, a_xp, a_killerID, a_victimID, a_victimLevel);
            }
        }
    }

    void InstallKillAttributionHooks()
    {
        static std::once_flag installed;
        std::call_once(installed, [] {
            const auto slot = REL::Relocate<std::size_t>(0x10E, 0x10E, 0x110);

            REL::Relocation<std::uintptr_t> actorVtbl{ RE::VTABLE_Actor[0] };
            KillImplHook<0>::func = actorVtbl.write_vfunc(slot, KillImplHook<0>::thunk);

            REL::Relocation<std::uintptr_t> characterVtbl{ RE::VTABLE_Character[0] };
            KillImplHook<1>::func = characterVtbl.write_vfunc(slot, KillImplHook<1>::thunk);

            logger::info("Actor::KillImpl attribution hooks installed.");
        });
    }

    void ResetKillAttribution() noexcept
    {
        for (auto& slot : g_hitSlots) {
            slot.entry.store(0u, std::memory_order_release);
            slot.timeMs.store(0u, std::memory_order_relaxed);
        }
        for (auto& slot : g_pendingKills) {
            slot.victimID.store(0u, std::memory_order_release);
            slot.timeMs.store(0u, std::memory_order_relaxed);
        }
    }

    RE::BSEventNotifyControl HitAttributionSink::ProcessEvent(const RE::TESHitEvent* a_event, [[maybe_unused]] RE::BSTEventSource<RE::TESHitEvent>* a_source)
    {
        if (!a_event || !a_event->target || !a_event->cause || !a_event->cause->IsPlayerRef()) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const auto victim = a_event->target->As<RE::Actor>();
        if (!victim || victim->IsPlayerRef()) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const auto victimID = victim->GetFormID();
        const auto nowMs = RE::GetDurationOfApplicationRunTime();
        const bool hasPending = HasFreshPendingKill(victimID, nowMs);
        if (victim->IsDead() && !hasPending) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const auto kind = ClassifyHitSource(a_event, victimID, nowMs, hasPending);
        if (kind == HitKind::kIgnoreRider) {
            return RE::BSEventNotifyControl::kContinue;
        }

        const bool melee = kind == HitKind::kMelee;
        if (hasPending) {
            float xp = 0.0f;
            std::uint16_t level = 0;
            if (ConsumeFreshPendingKill(victimID, nowMs, xp, level)) {
                if (melee) {
                    const auto player = RE::PlayerCharacter::GetSingleton();
                    AwardKillXP(xp, player ? player->GetFormID() : 0x14u, victimID, level);
                } else if (Settings::DebugLoggingCached()) {
                    logger::info("Kill was not made in melee; no Stances XP awarded.");
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        }

        RecordHit(victimID, melee, nowMs);
        return RE::BSEventNotifyControl::kContinue;
    }

    RE::BSEventNotifyControl KillXPEventSink::ProcessEvent(const RE::ActorKill::Event* a_event, [[maybe_unused]] RE::BSTEventSource<RE::ActorKill::Event>* a_source)
    {
        if (!a_event) {
            return RE::BSEventNotifyControl::kContinue;
        }

        auto* eventKiller = a_event->killer;
        auto* victim = a_event->victim;
        auto* killer = ResolveTrueKiller(victim, eventKiller);

        if (!IsPlayerKill(killer) || !IsValidVictim(victim)) {
            if (Settings::DebugLoggingCached() && IsPlayerKill(eventKiller) && !IsPlayerKill(killer) && victim) {
                logger::info(
                    "Ignored attributed player kill; true attacker was not the player. trueAttacker=0x{:08X} victim=0x{:08X}",
                    killer ? killer->GetFormID() : 0u,
                    victim->GetFormID());
            }
            return RE::BSEventNotifyControl::kContinue;
        }

        StanceManager::HandlePlayerKill();

        const auto victimID = victim->GetFormID();
        const auto nowMs = RE::GetDurationOfApplicationRunTime();
        const auto xp = Settings::CalculateKillXP(victim);

        bool wasMelee = false;
        if (ConsumeFreshHit(victimID, nowMs, wasMelee)) {
            ClearPendingKill(victimID);
            if (!wasMelee) {
                if (Settings::DebugLoggingCached()) {
                    logger::info("Kill was not made in melee; no Stances XP awarded.");
                }
                return RE::BSEventNotifyControl::kContinue;
            }
            AwardKillXP(xp, killer->GetFormID(), victimID, victim->GetLevel());
            return RE::BSEventNotifyControl::kContinue;
        }

        // one-shot kills can dispatch ActorKill before TESHitEvent, so defer to the matching hit event within the freshness window
        RecordPendingKill(victimID, xp, victim->GetLevel(), nowMs);
        return RE::BSEventNotifyControl::kContinue;
    }
}
