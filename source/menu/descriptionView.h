#pragma once

// The description of a cheat or a folder: its name and its note from usrcheat.dat.
//
// The note stays on the SD card: only the visible rows are kept in memory. All reads stay within the note and take
// place before drawing.

#include "menuUi.h"

/// @brief Opens the description view with the note of the selected entry.
void descriptionView_open(void);

/// @brief Places the thumb of the scrollbar, or hides it.
void descriptionView_drawSelection(void);

/// @brief Draws the rows of the name, the line and the visible rows of the note.
void descriptionView_draw(void);

/// @brief Handles the keys in the description view: the directions scroll a long note.
void descriptionView_handleKeys(u32 keys, u32 pressed);

/// @brief Returns the keys that can be used on the screen, for menuUi_putKeys.
const char* descriptionView_getKeys(void);
