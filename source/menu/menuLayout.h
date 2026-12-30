#pragma once

// Rows and positions that several screens of the in-game cheat menu have in common.

#include "menuText.h"
#include "menuUi.h"

// More characters than a row can show, since it has ROW_SPRITES characters and spaces.
#define ROW_TEXT_LENGTH         44

/// @brief Returns the height of the top of the given row of the card.
u32 menuLayout_getRowY(u32 row);

/// @brief Returns the height of the thumb of the scrollbar next to the given number of rows, at the position from 0 to
///        last.
int menuLayout_getThumbY(u32 rows, u32 position, u32 last);

/// @brief Returns the width of the longest position in a list with the given number of entries, "<count>/<count>" with
///        the widest digits.
/// @param length If not NULL, receives the number of characters.
u32 menuLayout_getPositionWidth(u32 count, u32* length);

/// @brief Writes the position of the cursor in a list to the header, next to the time.
void menuLayout_putPosition(text_row_t* row, u32 number, u32 count);

/// @brief Draws a row of the card with a text in the middle.
void menuLayout_drawCenteredRow(const char* text, int textY, u32 color);

/// @brief Draws a horizontal line at the given height.
void menuLayout_drawLine(int y);

/// @brief Writes the function of a button to the footer. Returns the position of the next button, which leaves room for
///        \p widest, so that the buttons do not move when the text changes.
u32 menuLayout_putKey(text_row_t* row, u32 x, const char* keys, const char* widest);

/// @brief Writes the two keys that the screens after the list have in the same place: \p keys with what A does, at most
///        as wide as "Change", and B. Returns the position of the next key.
u32 menuLayout_putMainKeys(text_row_t* row, const char* keys);

/// @brief Writes the other keys of the number editor from \p x on.
void menuLayout_putDigitKeys(text_row_t* row, u32 x);

/// @brief Writes a text in the middle of a box.
void menuLayout_putBoxText(text_row_t* row, u32 x, u32 width, const char* text, u32 color);

/// @brief Writes a button with its text. A disabled one is only an outline. The box of the selected one is placed
///        with menuUi_setBox.
void menuLayout_putButton(text_row_t* row, u32 x, u32 width, const char* text, bool selected, bool enabled);
