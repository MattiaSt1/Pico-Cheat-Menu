#pragma once

// The screens of the cheat search (see cheatSearch.h): the settings of the next search with its actions, and the
// results once few are left, where a value can be written or locked.

#include "menuUi.h"

// The number of results that are visible, below the row with the names of the columns.
#define RESULT_FIRST_ROW        1
#define RESULT_VISIBLE_ROWS     (CARD_ROWS - RESULT_FIRST_ROW)

/// @brief Opens the screen with the settings of the search.
void searchView_open(void);

/// @brief Returns the selected result.
u32 searchView_getResultCursor(void);

/// @brief Returns the first visible result.
u32 searchView_getResultTop(void);

/// @brief Selects the given result, limited to the results, and scrolls the results to show it.
void searchView_setResultCursor(int cursor);

/// @brief Returns the height of the selected row, which is also the row of the edited number.
u32 searchView_getBarY(void);

/// @brief Draws the header: the title and the number of results, or the position of the cursor in the results.
void searchView_drawHeader(text_row_t* row);

/// @brief Draws the screen with the settings of the search.
void searchView_drawOptions(void);

/// @brief Draws the screen with the results.
void searchView_drawResults(void);

/// @brief Returns the keys that can be used on the open screen of the cheat search.
const char* searchView_getKeys(void);

/// @brief Handles the keys on the screen with the settings of the search.
void searchView_handleOptionKeys(u32 keys, u32 pressed);

/// @brief Handles the keys on the screen with the results.
void searchView_handleResultKeys(u32 keys, u32 pressed);

/// @brief Selects the digit of the edited number at the given position. Returns the button that changes it if it was
///        selected already, or 0.
u32 searchView_touchDigit(u32 x, u32 y);

/// @brief Selects the option at the given position. Returns the button that a tap on it presses, or 0 if there is no
///        option.
u32 searchView_touchOption(u32 x, u32 y);

/// @brief Selects the result at the given position. Returns the button that a tap on it presses, or 0 if there is no
///        result.
u32 searchView_touchResult(u32 x, u32 y);
