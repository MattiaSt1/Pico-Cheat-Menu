#pragma once

// The list of the cheats of the game, the first screen of the in-game cheat menu.
//
// The list has all cheats from usrcheat.dat, with their folders, followed by the launcher cheats that are not in the
// database. If the user has saved cheats, a folder with them comes first. An entry is a position in the current
// list: the root list or the cheats of the open folder. Only the rows that can be visible are kept in memory. The row
// below the list shows how much of the room in the cheat list the enabled cheats take.

#include "menuUi.h"

// The number of entries that are visible. The memory row is below the list.
#define LIST_VISIBLE_ROWS       (CARD_ROWS - 1)

// The full name of the selected entry has at most this many characters.
#define SELECTED_NAME_LENGTH    96

/// @brief Shows the list at the position where the menu was closed the last time.
void cheatListView_start(void);

/// @brief Reads what the list shows from the database. Called before each frame while the list is open.
void cheatListView_update(void);

/// @brief Advances the animations of the list by one frame.
void cheatListView_animate(void);

/// @brief Returns the number of entries of the current list.
u32 cheatListView_getEntryCount(void);

/// @brief Returns whether the list has rows to show: it has at least one entry, or it is a folder.
bool cheatListView_hasRows(void);

/// @brief Returns the selected entry and the first visible one of the root list, also while a folder is open.
void cheatListView_getRootPosition(u32* cursor, u32* top);

/// @brief Returns the item of the selected entry in the database, or its index as in cheatData_isEnabled.
u32 cheatListView_getSelectedItem(void);

/// @brief Returns the full name of the selected entry.
const char* cheatListView_getSelectedName(void);

/// @brief Updates the list after cheats of the user were added, changed, turned on or off, or deleted.
void cheatListView_updateMyCheats(void);

/// @brief Starts the animation of a new list, without movement of the bar.
void cheatListView_resetAnimation(void);

/// @brief Places the selection bar and the thumb of the scrollbar, or hides them.
void cheatListView_drawSelection(void);

/// @brief Draws the header: the title, or the name of the open folder, and the position of the cursor in the list.
void cheatListView_drawHeader(text_row_t* row);

/// @brief Draws the rows of the list and the memory row, or a text if the game has no cheats.
void cheatListView_draw(void);

/// @brief Writes the keys of the list: what A does with the selected entry, how to leave the list, and the other
///        screens. The keys have the same meaning on all screens: A uses what is selected and B goes back.
void cheatListView_putKeys(text_row_t* row);

/// @brief Handles the keys in the list. Returns false when the menu is to be closed.
bool cheatListView_handleKeys(u32 keys, u32 pressed);
