#pragma once

#include <CustomSkills/Interfaces.h>

namespace Stances::CustomSkillsAPI
{
    inline constexpr auto SKILL_ID = "TheArtofStance";

    void OnMessage(SKSE::MessagingInterface::Message* a_msg);

    [[nodiscard]] CustomSkills::CustomSkillsInterface* GetInterface() noexcept;
}
