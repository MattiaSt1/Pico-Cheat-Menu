#pragma once

// The screen of a result of the cheat search, with everything that can be done with it: change its value, lock it, or
// save it as a cheat of the user.

#include "menuUi.h"

/// @brief Opens the screen of the result at the given address. The search must have it as a result.
void resultView_open(u32 address);

/// @brief Places the box of the selected field or button.
void resultView_drawSelection(void);

/// @brief Draws the rows of the screen.
void resultView_draw(void);

/// @brief Writes the functions of the buttons to the footer.
void resultView_putKeys(text_row_t* row);

/// @brief Handles the keys.
void resultView_handleKeys(u32 keys, u32 pressed);
