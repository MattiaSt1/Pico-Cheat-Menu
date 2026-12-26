#pragma once

// Controls the in-game cheat menu with the touch screen: a button at the bottom does the same as the button of the
// console, a tap on a row selects it and presses A, and the pen scrolls the lists. The screens then handle the buttons
// that the pen presses like those of the console.

#include "utilities.h"

/// @brief Handles the touch screen. Returns the buttons that the pen holds or presses in this frame.
u32 touchControl_update(void);
