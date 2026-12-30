#pragma once

// The state of the cheat search in the cheat search file (see cheatSearch.h).

#include "cheatSearch.h"
#include "menuState.h"

#pragma GCC visibility push(hidden)

/// @brief The state of the cheat search. It is valid once searchFile_load returned true.
extern cheat_search_state_t gSearch;

#pragma GCC visibility pop

/// @brief Returns whether the parasite could prepare the cheat search file.
bool searchFile_isAvailable(void);

/// @brief Returns the size of the file.
u32 searchFile_getSectorCount(void);

/// @brief Reads the state of the cheat search the first time it is needed after the menu was opened. Returns false if
///        there is no cheat search or its state cannot be read.
bool searchFile_load(void);

/// @brief Returns the number of locked values: that of the search if it was read, or else that of the cheat list.
u32 searchFile_getLockCount(void);
