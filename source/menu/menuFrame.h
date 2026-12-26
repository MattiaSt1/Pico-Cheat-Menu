#pragma once

// Draws the frames of the in-game cheat menu: the open screen with its header and its footer, which shows the keys of
// the screen or a message.

#include "utilities.h"

/// @brief Shows a message in the footer for two seconds.
void menuFrame_showMessage(const char* message);

/// @brief Shows a message until another one takes its place. NULL removes the message.
void menuFrame_setMessage(const char* message);

/// @brief Removes the message in the next frame. Returns false if there is none.
bool menuFrame_dismissMessage(void);

/// @brief Advances the animations by one frame and draws the menu in the next vblank. Also used by the loops that wait
///        for something, so that the menu stays on screen.
void menuFrame_present(void);

/// @brief Shows a message until it disappears. Used after the menu was closed, when there is nothing left to do.
void menuFrame_showMessageAndWait(const char* message);

/// @brief Draws the header of the open screen.
void menuFrame_drawHeader(void);
