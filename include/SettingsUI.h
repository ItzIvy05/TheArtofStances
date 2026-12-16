#pragma once

namespace Stances::SettingsUI
{
    void Register();

    // false without flick
    bool ProcessHotkeys(RE::InputEvent* const* a_event);
}
