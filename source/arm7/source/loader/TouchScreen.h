#pragma once
#include <nds/ndstypes.h>

// The touch screen, for the status screen and for the in-game menu.

/// @brief Loads the calibration of the console and prepares the touch screen for \see touchScreen_read.
void touchScreen_start(bool consoleInDsiMode);

/// @brief Reads the touch screen. Called once per frame.
/// @return The state (\see TOUCH_STATE).
u32 touchScreen_read();

/// @brief Returns the size of the touch hook.
u32 touchScreen_getHookSize();

/// @brief Writes the touch hook with the calibration of the console to \p memory, whose address must be a multiple of 32
///        in the game.
void touchScreen_writeHook(void* memory);
