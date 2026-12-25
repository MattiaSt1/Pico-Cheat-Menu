#pragma once
#include <nds/ndstypes.h>
#include "TouchDefinitions.h"

// The user settings of the console in the firmware flash. The parasite only reads them.

/// @brief Returns the address of the user settings in the flash. The Wi-Fi settings are below them. Returns 0 if the
///        address is not plausible.
u32 userSettings_getAddress();

/// @brief Loads the calibration of the touch screen.
void userSettings_loadTouchCalibration(touch_calibration_t& calibration);
