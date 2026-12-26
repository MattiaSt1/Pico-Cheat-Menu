#pragma once

// The list of the cheats of the game, the first screen of the in-game cheat menu.
//
// The list has all cheats from usrcheat.dat, with their folders, followed by the launcher cheats that are not in the
// database. An entry is a position in the current list: the root list or the cheats of the open folder. Only the rows
// that can be visible are kept in memory. The row below the list shows how much of the room in the cheat list the
// enabled cheats take.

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

/// @brief Returns whether the list has more entries than are visible.
bool cheatListView_hasScrollbar(void);

/// @brief Returns whether the list has rows to show: it has at least one entry, or it is a folder.
bool cheatListView_hasRows(void);

/// @brief Returns the selected entry.
u32 cheatListView_getCursor(void);

/// @brief Returns the first visible entry.
u32 cheatListView_getTop(void);

/// @brief Returns the selected entry and the first visible one of the root list, also while a folder is open.
void cheatListView_getRootPosition(u32* cursor, u32* top);

/// @brief Returns the item of the selected entry in the database, or the number of items plus its index for an extra
///        cheat.
u32 cheatListView_getSelectedItem(void);

/// @brief Returns the full name of the selected entry.
const char* cheatListView_getSelectedName(void);

/// @brief Selects the given entry, limited to the list, and scrolls the list to show it.
void cheatListView_setCursor(int cursor);

/// @brief Starts the animation of a new list, without movement of the bar.
void cheatListView_resetAnimation(void);

/// @brief Selects the entry at the given height. Returns the button that a tap on it presses, or 0 if there is no
///        entry.
u32 cheatListView_touch(u32 y);

/// @brief Places the selection bar and the thumb of the scrollbar, or hides them.
void cheatListView_drawSelection(void);

/// @brief Draws the header: the title, or the name of the open folder, and the position of the cursor in the list.
void cheatListView_drawHeader(text_row_t* row);

/// @brief Draws the rows of the list and the memory row, or a text if the game has no cheats.
void cheatListView_draw(void);

/// @brief Writes the keys of the list: what A does with the selected entry, how to leave the list, and the other
///        screens.
void cheatListView_putKeys(text_row_t* row);

/// @brief Handles the keys in the list. Returns false when the menu is to be closed.
bool cheatListView_handleKeys(u32 keys, u32 pressed);
