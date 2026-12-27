#pragma once
#include <nds/ndstypes.h>
#include "cheatMenuHotkey.h"

/// @brief Repeats a button that is held, at the speed of the in-game menu.
struct KeyRepeat
{
    /// @brief Holding a button repeats it after DELAY frames, then every RATE frames.
    static constexpr u32 DELAY = 20;
    static constexpr u32 RATE = 4;

    static constexpr u32 KEY_DIRECTIONS = CHEAT_MENU_KEY_UP | CHEAT_MENU_KEY_DOWN | CHEAT_MENU_KEY_LEFT |
        CHEAT_MENU_KEY_RIGHT;

    u32 timer; ///< Frames until the button that is held repeats, or 0 if it was not pressed on this screen.

    /// @brief Returns the buttons that act in this frame. Must be called in every frame.
    /// @param keys The buttons that are held.
    /// @param pressed The buttons that are held since this frame.
    /// @param repeatedKeys The buttons that repeat. The others are ignored.
    u32 Update(u32 keys, u32 pressed, u32 repeatedKeys = KEY_DIRECTIONS)
    {
        if (pressed & repeatedKeys)
        {
            timer = DELAY;
            return pressed & repeatedKeys;
        }
        u32 held = keys & repeatedKeys;
        if (held == 0 || timer == 0 || --timer != 0)
            return 0;
        timer = RATE;
        return held;
    }
};
