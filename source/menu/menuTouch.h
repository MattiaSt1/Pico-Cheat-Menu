#pragma once

// The touch screen for the in-game cheat menu. Only the arm7 can read it: the touch hook in the menu image does it in
// every frame while the menu is open (see touchHook/touchHook.c).

#include "utilities.h"
#include "TouchDefinitions.h"

/// @brief Turns the touch hook on.
/// @param hook The touch hook in the menu image.
void menuTouch_start(cheat_menu_resident_t* resident, touch_hook_t* hook);

/// @brief Turns the touch hook off. The hook may still run until the next vblank.
void menuTouch_stop(void);

/// @brief Gets the state of the touch screen. Called once per frame.
/// @return What the user does with the pen.
const touch_input_t* menuTouch_update(void);
