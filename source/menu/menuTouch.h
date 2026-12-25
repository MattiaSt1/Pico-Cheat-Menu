#pragma once

// The touch screen for the in-game cheat menu. Only the arm7 can read it: the touch hook in the cheat list does it in
// every frame while the menu is open (see touchHook/touchHook.c).

#include "utilities.h"
#include "TouchDefinitions.h"

/// @brief Turns the touch hook on.
void menuTouch_start(cheat_menu_resident_t* resident);
/// @brief Turns the touch hook off.
void menuTouch_stop(void);

/// @brief Gets the state of the touch screen. Called once per frame.
/// @return What the user does with the pen.
const touch_input_t* menuTouch_update(void);
