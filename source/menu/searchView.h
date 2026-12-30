#pragma once

// The screens of the cheat search (see cheatSearch.h): the settings of the next search with its actions, and the
// results once few are left (see resultView.h for what can be done with one).

#include "menuUi.h"

// The number of results that are visible, below the row with the names of the columns.
#define RESULT_VISIBLE_ROWS     9

/// @brief Opens the screen with the settings of the search.
void searchView_open(void);

/// @brief Places the box of the selected option or result, and the thumb of the scrollbar.
void searchView_drawSelection(void);

/// @brief Draws the header: the title, and the position of the cursor in the results.
void searchView_drawHeader(text_row_t* row);

/// @brief Draws the screen with the settings of the search.
void searchView_drawOptions(void);

/// @brief Draws the screen with the results.
void searchView_drawResults(void);

/// @brief Writes the keys that can be used on the open screen of the cheat search to the footer.
void searchView_putKeys(text_row_t* row);

/// @brief Handles the keys on the screen with the settings of the search.
void searchView_handleOptionKeys(u32 keys, u32 pressed);

/// @brief Handles the keys on the screen with the results.
void searchView_handleResultKeys(u32 keys, u32 pressed);

/// @brief Writes the state of the cheat search back to the cheat search file. Returns false and shows an error on
///        failure.
bool searchView_save(void);

/// @brief Returns whether a cheat keeps the value at the given address: a lock, or a cheat of the user that is on.
bool searchView_isLocked(u32 address);

/// @brief Returns the current value of the given result in the memory of the game.
u32 searchView_readValue(u32 address);
