#pragma once

// The options of the menu, which R opens from the list: everything that is not about the selected cheat. Every
// option is an icon in a grid. The header has the name of the selected one, and an explanation is below the icons.

#include "menuUi.h"

/// @brief What optionsView_handleKeys leaves to the caller.
enum
{
    OPTIONS_CONTINUE,
    OPTIONS_RESTART_GAME,
    OPTIONS_START_LAUNCHER
};

/// @brief Opens the screen.
void optionsView_open(void);

/// @brief Writes the header: the name of the selected option.
void optionsView_drawHeader(text_row_t* row);

/// @brief Draws the icons and the explanation of the selected one.
void optionsView_draw(void);

/// @brief Writes the functions of the buttons to the footer.
void optionsView_putKeys(text_row_t* row);

/// @brief Handles the keys. Returns one of the values above.
u32 optionsView_handleKeys(u32 keys, u32 pressed);
