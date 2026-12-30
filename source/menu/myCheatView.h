#pragma once

// The screen of a cheat of the user, which changes its name and its value or deletes it.

#include "menuUi.h"

/// @brief Opens the screen of the given cheat (see myCheats.h).
void myCheatView_open(u32 index);

/// @brief Places the selection bar behind the selected row.
void myCheatView_drawSelection(void);

/// @brief Writes the header.
void myCheatView_drawHeader(text_row_t* row);

/// @brief Draws the rows of the screen.
void myCheatView_draw(void);

/// @brief Writes the functions of the buttons to the footer.
void myCheatView_putKeys(text_row_t* row);

/// @brief Handles the keys.
void myCheatView_handleKeys(u32 keys, u32 pressed);
