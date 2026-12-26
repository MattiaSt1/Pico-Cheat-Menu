#pragma once
#include <nds/ndstypes.h>
#include "graphics.h"
#include "uiStyle.h"

// What the parts of the status screen are made of: cards, small text and the buttons of the console. The colors are
// 0xRRGGBB (see uiStyle.h).

// Both screens have cards of this width.
#define CARD_X                  8
#define CARD_WIDTH              (SCREEN_WIDTH - 2 * CARD_X)
#define CARD_RADIUS             7
#define CONTENT_X               18
#define CONTENT_RIGHT           (SCREEN_WIDTH - CONTENT_X)

// The halves of a button that are pressed with the pen (\see ui_drawKey).
#define UI_KEY_LEFT_HALF        (1 << 0)
#define UI_KEY_RIGHT_HALF       (1 << 1)
#define UI_KEY_WHOLE            (UI_KEY_LEFT_HALF | UI_KEY_RIGHT_HALF)

/// @brief Draws text in the small font. Returns the x position after it.
u32 ui_drawSmall(ui_canvas_t canvas, u32 x, u32 y, const char* text, u32 rgb, u32 right = SCREEN_WIDTH);

/// @brief Draws text in the small font that ends at \p right.
void ui_drawSmallRight(ui_canvas_t canvas, u32 right, u32 y, const char* text, u32 rgb);

/// @brief Returns where text starts whose visible part is in the middle of \p width pixels from \p x on.
u32 ui_getCenteredX(u32 x, u32 width, const char* text, const ui_font_t* font);

/// @brief Draws text in the middle of the card. Text that is wider than the card is cut.
void ui_drawCentered(ui_canvas_t canvas, u32 y, const char* text, const ui_font_t* font, u32 rgb);

/// @brief Splits text into lines that are at most \p width pixels wide in the small font, at spaces if possible. The
///        last of the \p maximumLines lines keeps the rest of the text. Changes \p text, which must have room for one
///        more character per line. Returns the number of lines.
u32 ui_wrapText(char* text, u32 width, const char** lines, u32 maximumLines);

/// @brief Draws the background of something that the pen presses.
void ui_drawPressed(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 radius);

/// @brief Draws an empty card. A pressed or a selected card has another color.
void ui_drawCard(ui_canvas_t canvas, u32 y, u32 height, bool pressed = false, bool selected = false);

/// @brief Returns the width of a button of the console. Buttons with a single letter are round.
u32 ui_getKeyWidth(const char* name);

/// @brief Draws a button of the console, with its name at the height of text at \p y. The halves in
///        \p pressedHalves are drawn as pressed (\see UI_KEY_WHOLE). Returns the x position after the button.
u32 ui_drawKey(ui_canvas_t canvas, u32 x, u32 y, const char* name, u32 pressedHalves = 0, u32 rgb = RGB_KEY);

/// @brief Draws the buttons of a combination, with "+" between them if there is room.
void ui_drawHotkey(ui_canvas_t canvas, u32 y, u32 hotkey);
