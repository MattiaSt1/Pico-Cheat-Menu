#pragma once

// The cheats of the user for the game ("My cheats"), which are saved from the results of the cheat search (see
// common/MyCheatDefinitions.h). They are read when the menu opens. Changes that must not be lost are saved right away;
// whether a cheat is on is saved when the menu is closed.

#include "menuState.h"
#include "MyCheatDefinitions.h"

/// @brief Reads the cheats. Returns false if they cannot be read; there are none then and no cheat can be saved.
bool myCheats_load(void);

/// @brief Returns whether cheats can be saved.
bool myCheats_isAvailable(void);

/// @brief Writes the cheats to the SD card. Returns false on failure.
bool myCheats_save(void);

/// @brief Writes the cheats to the SD card if cheats were turned on or off since the last time.
bool myCheats_saveChanges(void);

u32 myCheats_getCount(void);

/// @brief Returns the number of cheats that are on.
u32 myCheats_getEnabledCount(void);

const my_cheat_t* myCheats_get(u32 index);

/// @brief Returns the index of the cheat for the given address in the current mode of the console, or -1.
int myCheats_find(u32 address);

/// @brief Returns whether the cheat was found in the current mode of the console. In the other mode it cannot be on.
bool myCheats_isForCurrentMode(u32 index);

bool myCheats_isEnabled(u32 index);
void myCheats_setEnabled(u32 index, bool enabled);

/// @brief Adds a cheat. There must be less than MY_CHEATS_MAX.
void myCheats_add(const char* name, u32 address, u32 value, u32 size, bool enabled);

/// @brief Removes a cheat. The ones after it move up.
void myCheats_remove(u32 index);

/// @brief Changes the name, of which only the first MY_CHEAT_NAME_LENGTH characters are kept.
void myCheats_setName(u32 index, const char* name);

void myCheats_setValue(u32 index, u32 value);

/// @brief Writes the cheats that are on in the format of the cheat list.
/// @param dst The destination in the cheat list.
/// @param capacity The room at dst in bytes.
/// @param count Receives the number of cheats written.
/// @return The number of bytes written. Cheats that do not fit are skipped.
u32 myCheats_writeCheats(u8* dst, u32 capacity, u32* count);
