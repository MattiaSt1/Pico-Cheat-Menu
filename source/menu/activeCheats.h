#pragma once

// The cheats in the cheat list, which the ARM7 cheat engine of Pico Loader runs on every vblank.

#include "menuState.h"

/// @brief Writes the enabled cheats to the cheat list after the marker, up to the resident part, and stores the new
///        number of cheats in *numberOfCheats, with the marker. The cheats of the locked values and those of the user
///        come first: the parasite made room for the former in any case, and it finds both through their numbers in
///        the resident part. If the
///        state of the cheat search cannot be read, the cheats of the locked values stay as they are. The cheat engine
///        only runs the marker while the menu is open. Returns false if not all enabled cheats fit in the list; see
///        cheatData_hasError for read errors.
bool activeCheats_update(u32* numberOfCheats);

/// @brief Returns the room in the cheat list for the enabled cheats and the cheats of the locked values.
u32 activeCheats_getCapacity(void);

/// @brief Returns how much of the room the enabled cheats and the cheats of the locked values take. It is larger than
///        the room if they do not fit.
u32 activeCheats_getUsedSize(void);
