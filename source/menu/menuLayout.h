#pragma once

// Rows and positions that several screens of the in-game cheat menu have in common.

#include "menuText.h"
#include "menuUi.h"

/// @brief At least this many pixels are between the texts at the left and at the right of the header.
#define HEADER_GAP              8

// More characters than a row can show, since it has ROW_SPRITES characters and spaces.
#define ROW_TEXT_LENGTH         44

/// @brief Returns the height of the top of the given row of the card.
u32 menuLayout_getRowY(u32 row);

/// @brief Returns the height of the thumb of the scrollbar next to the given number of rows, at the position from 0 to
///        last.
int menuLayout_getThumbY(u32 rows, u32 position, u32 last);

/// @brief Writes the position of the cursor in a list to the end of the header. Returns the position of its start.
u32 menuLayout_putPosition(text_row_t* row, u32 number, u32 count);

/// @brief Draws a row of the card with a text in the middle.
void menuLayout_drawCenteredRow(const char* text, int textY, u32 color);

/// @brief Draws a horizontal line at the given height.
void menuLayout_drawLine(int y);
