#pragma once
#include <nds/ndstypes.h>

// The touch screen, for the status screen.

/// @brief Loads the calibration of the console and prepares the touch screen for \see touchScreen_read.
void touchScreen_start(bool consoleInDsiMode);

/// @brief Reads the touch screen. Called once per frame.
/// @return The state (\see TOUCH_STATE).
u32 touchScreen_read();
