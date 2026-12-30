#pragma once

// The time of the console in the header of the in-game cheat menu. The ARM7 reads it when the menu opens and then every
// ten seconds (see menuArm7.h). If it never does, the menu shows no time.

#include "menuUi.h"

/// @brief Takes the time from the ARM7, or asks for it when it is due. Called once per frame.
void menuClock_update(void);

/// @brief Writes the time to the end of the header, once it is known. The other texts end at HEADER_TEXT_RIGHT.
void menuClock_draw(text_row_t* row);
