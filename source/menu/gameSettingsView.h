#pragma once

// The screen with the settings of the game that runs. They can only be changed before the game starts.

#include "menuUi.h"

/// @brief Opens the screen.
void gameSettingsView_open(void);

/// @brief Draws the settings.
void gameSettingsView_draw(void);

/// @brief Writes the functions of the buttons to the footer.
void gameSettingsView_putKeys(text_row_t* row);

/// @brief Handles the keys.
void gameSettingsView_handleKeys(u32 pressed);
