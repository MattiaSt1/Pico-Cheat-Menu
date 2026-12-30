#pragma once

// The X button and the time of the console, which only the ARM7 can read, for the in-game cheat menu.
//
// The ARM7 of the game keeps running while the menu is open, and runs the marker cheat in every vblank. While the menu
// is open, a jump to arm7Reader_run is added to it (cheat_menu_list_header_t::arm7Call). If the ARM7 never runs it, the
// menu shows no time and X does nothing.

#include <nds/ndstypes.h>

/// @brief Lets the ARM7 run the code of the menu, and receives what it has read. Called once per frame.
void menuArm7_update(void);

/// @brief Makes sure that the ARM7 does not run code of the menu anymore, until the next \see menuArm7_update.
void menuArm7_stop(void);

/// @brief Returns whether X is held. If it was already held when the menu opened, it does not count until it is
///        released, like the other buttons.
bool menuArm7_isXHeld(void);

/// @brief Returns the time (\see CLOCK_TIME) with ARM7_TIME_READ, or 0 if the ARM7 has not read it yet.
u32 menuArm7_getTime(void);

/// @brief Lets the ARM7 read the time again.
void menuArm7_requestTime(void);
