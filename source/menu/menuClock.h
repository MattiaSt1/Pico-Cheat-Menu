#pragma once

// The time of the console in the header of the in-game cheat menu.
//
// Only the ARM7 can read the clock. The ARM7 of the game keeps running while the menu is open, and runs the marker
// cheat in every vblank. When the menu opens and then every ten seconds, a jump to clockReader_run is added to it
// (cheat_menu_list_header_t::arm7Call), until the ARM7 has answered. If it never does, the menu shows no time.

#include "menuUi.h"

/// @brief Asks the ARM7 for the time when it is due, and handles its answer. Called once per frame.
void menuClock_update(void);

/// @brief Makes sure that the ARM7 does not run code of the menu anymore. The next \see menuClock_update asks again.
void menuClock_stop(void);

/// @brief Writes the time to the end of the header, once it is known. The other texts end at HEADER_TEXT_RIGHT.
void menuClock_draw(text_row_t* row);
