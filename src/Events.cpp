#include "Events.h"

#include "CustomSkillsAPI.h"
#include "KillXP.h"
#include "StanceForms.h"
#include "StanceManager.h"
#include "Widget.h"

namespace Stances::Events
{
    namespace
    {
        class MenuEventSink final : public REX::Singleton<MenuEventSink>, public RE::BSTEventSink<RE::MenuOpenCloseEvent>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, [[maybe_unused]] RE::BSTEventSource<RE::MenuOpenCloseEvent>* a_source) override
            {
                if (!a_event) {
                    return RE::BSEventNotifyControl::kContinue;
                }

                if (!a_event->opening) {
                    StanceManager::RefreshUnlockedCache();
                }
                Widget::NotifyMenuEvent(a_event->menuName.c_str(), a_event->opening);
                return RE::BSEventNotifyControl::kContinue;
            }
        };

        // the stats menu, papyrus and the console all add the player's perks through this
        struct AddPerk
        {
            static void thunk(RE::PlayerCharacter* a_this, RE::BGSPerk* a_perk, std::uint32_t a_rank)
            {
                func(a_this, a_perk, a_rank);
                StanceManager::NotifyPerkAdded(a_perk);
            }

            static inline REL::Relocation<decltype(thunk)> func;
        };

        // skips the hook so no stance gets applied
        void UnlockAspects()
        {
            const auto player = RE::PlayerCharacter::GetSingleton();
            if (!player) {
                return;
            }
            for (const auto perk : { StanceForms::bearPerk, StanceForms::wolfPerk, StanceForms::hawkPerk }) {
                if (perk && !player->HasPerk(perk)) {
                    AddPerk::func(player, perk, 0);
                }
            }
            StanceManager::RefreshUnlockedCache();
        }

        void ReadTrainingBook(const RE::TESObjectBOOK* a_book)
        {
            const bool master = a_book == StanceForms::masterBook;
            if (!master && a_book != StanceForms::trainingBookA && a_book != StanceForms::trainingBookB) {
                return;
            }

            const auto skills = CustomSkillsAPI::GetInterface();
            if (!skills) {
                logger::error("Custom Skills Framework interface is not ready; training book skipped.");
                return;
            }

            if (master) {
                UnlockAspects();
            }

            skills->IncrementSkill(CustomSkillsAPI::SKILL_ID, master ? 5 : 1);
        }

        // only sent on the player's first read
        class BookReadSink final : public REX::Singleton<BookReadSink>, public RE::BSTEventSink<RE::BooksRead::Event>
        {
        public:
            RE::BSEventNotifyControl ProcessEvent(const RE::BooksRead::Event* a_event, [[maybe_unused]] RE::BSTEventSource<RE::BooksRead::Event>* a_source) override
            {
                if (a_event && a_event->book) {
                    ReadTrainingBook(a_event->book);
                }

                return RE::BSEventNotifyControl::kContinue;
            }
        };
    }

    void Register()
    {
        REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_PlayerCharacter[0] };
        AddPerk::func = vtbl.write_vfunc(0xFB, AddPerk::thunk);

        InstallKillAttributionHooks();

        if (const auto books = RE::BooksRead::GetEventSource()) {
            books->AddEventSink(BookReadSink::GetSingleton());
            logger::info("BooksRead event sink registered.");
        } else {
            logger::critical("Failed to get BooksRead event source.");
        }

        if (const auto holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESHitEvent>(HitAttributionSink::GetSingleton());
            logger::info("TESHitEvent sink registered.");
        } else {
            logger::critical("Failed to get ScriptEventSourceHolder.");
        }

        auto* source = RE::ActorKill::GetEventSource();
        if (!source) {
            logger::critical("Failed to get ActorKill event source.");
        } else {
            source->AddEventSink(KillXPEventSink::GetSingleton());
            logger::info("ActorKill event sink registered.");
        }

        const auto ui = RE::UI::GetSingleton();
        if (!ui) {
            logger::error("UI singleton unavailable; menu event sink not registered.");
            return;
        }

        ui->AddEventSink(MenuEventSink::GetSingleton());
        logger::info("Menu event sink registered.");
    }
}
