#pragma once

// Drawing of the in-game cheat menu, in the style of the status screen (see common/uiStyle.h).
//
// The menu is drawn on the sub engine, which is on the bottom screen while the menu is open. Everything it changes is
// saved before and restored afterwards, so the game's graphics are not affected; only registers that can be read back
// are changed. For that reason everything is a sprite: the background layers have registers that cannot be read back.
//
// The screen has a header, a card with the content and a footer. The backdrop has the color of the card, and sprites
// draw everything around it. Every character is a sprite with a glyph of the font, whose pixels select one of three
// levels between the background and the text. Since 128 sprites are not enough for a screen of text, the rows below the
// header are drawn with two sets of sprites that are rewritten while the screen is displayed: each row is written as
// soon as the row that used the same set before it has been displayed.
//
// The memory row at the bottom of the card shows how much memory is in use. It is in front of the other rows, which
// slide behind it while the list scrolls.
//
// A frame is drawn in this order:
//   1. in vblank: menuUi_beginFrame, menuUi_setBar, menuUi_setThumb and the header (menuUi_beginHeader);
//   2. menuUi_showMemoryRow, and the rows of the card from the top to the bottom (menuUi_beginRow);
//   3. the memory row, if it is shown (menuUi_beginMemoryRow), which uses the sprites of the header;
//   4. the footer, which is a row as well (menuUi_beginRow).

#include "utilities.h"
#include "menuFont.h"

#define SCREEN_WIDTH            256

// The header is a band with a line below it.
#define HEADER_HEIGHT           20
#define HEADER_TEXT_Y           6
#define HEADER_LEFT             10
#define HEADER_TEXT_SPRITES     33 // characters, except spaces, in the header; a title takes up to 4
#define HEADER_GAP              5  // between the texts; the last character of a text has another free column
// The time at the end of the header, in a frame. The place stays free while the time is not known.
#define CLOCK_SPRITES           7 // the characters and the two halves of the frame
#define CLOCK_COLON_WIDTH       3
#define CLOCK_PADDING           5
#define CLOCK_FRAME_WIDTH       (4 * DIGIT_WIDTH + CLOCK_COLON_WIDTH + 2 * CLOCK_PADDING)
#define CLOCK_FRAME_HEIGHT      14
#define CLOCK_FRAME_X           (SCREEN_WIDTH - 6 - CLOCK_FRAME_WIDTH)
#define CLOCK_X                 (CLOCK_FRAME_X + CLOCK_PADDING)
#define HEADER_TEXT_RIGHT       (CLOCK_FRAME_X - HEADER_GAP)
// The card, with its border.
#define CARD_X                  5
#define CARD_Y                  23
#define CARD_HEIGHT             147
#define CARD_BOTTOM             (CARD_Y + CARD_HEIGHT)
#define CARD_RADIUS             7
// The footer, from its line on.
#define FOOTER_Y                173
#define FOOTER_TEXT_Y           179
#define FOOTER_LEFT             6
#define FOOTER_RIGHT            (SCREEN_WIDTH - FOOTER_LEFT)
#define FOOTER_KEY_GAP          5 // between what a button does and the next button

// The rows of the card, and the text in a row with the selection bar.
#define FIRST_ROW_Y             (CARD_Y + 2)
#define ROW_HEIGHT              13
#define ROW_TEXT_OFFSET         3
// The boxes around fields and buttons, which are also the selection on the screens that have them.
#define BOX_HEIGHT              14
#define BOX_TEXT_OFFSET         3
#define BOX_SMALL_WIDTH         32
// The icons of the options with their frame, including the marks around the selected one.
#define ICON_WIDTH              64
#define ICON_HEIGHT             48
#define CONTENT_LEFT            14
#define CONTENT_RIGHT           237

/// @brief The number of rows that fit in the card.
#define CARD_ROWS               11
/// @brief The memory row takes the place of the last row. It has a line that is filled like a gauge above its text.
#define MEMORY_ROW_Y            (FIRST_ROW_Y + (CARD_ROWS - 1) * ROW_HEIGHT)
#define MEMORY_TEXT_Y           (MEMORY_ROW_Y + 5)
#define MEMORY_LEFT             16
#define MEMORY_RIGHT            (SCREEN_WIDTH - MEMORY_LEFT)

/// @brief The height of the thumb of the scrollbar.
#define THUMB_HEIGHT            16
/// @brief Number of characters, except spaces, that fit in a row of the card.
#define ROW_SPRITES             34
/// @brief Pixels per digit of numbers whose digits stay in place, and per digit of hexadecimal numbers.
#define DIGIT_WIDTH             7
#define HEX_DIGIT_WIDTH         8

// The buttons, as bits of KEYINPUT.
#define KEY_A                   (1 << 0)
#define KEY_B                   (1 << 1)
#define KEY_SELECT              (1 << 2)
#define KEY_START               (1 << 3)
#define KEY_RIGHT               (1 << 4)
#define KEY_LEFT                (1 << 5)
#define KEY_UP                  (1 << 6)
#define KEY_DOWN                (1 << 7)
#define KEY_R                   (1 << 8)
#define KEY_L                   (1 << 9)
#define KEY_MASK                0x3FF
#define KEY_X                   (1 << 10) // not in the register of the ARM9 (see menuArm7.h)
#define KEY_DIRECTIONS          (KEY_RIGHT | KEY_LEFT | KEY_UP | KEY_DOWN)

// The buttons in a text of menuUi_putKeys.
#define KEY_ICON_A              "\x90"
#define KEY_ICON_B              "\x91"
#define KEY_ICON_R              "\x92"
#define KEY_ICON_SELECT         "\x93"
#define KEY_ICON_UP_DOWN        "\x94"
#define KEY_ICON_LEFT_RIGHT     "\x95"

/// @brief The colors of a text. On the selection bar, the menu uses the variants that can be read there.
enum
{
    COLOR_WHITE,
    COLOR_TEXT,
    COLOR_DIM,
    COLOR_DISABLED,
    COLOR_YELLOW,
    COLOR_GREEN,
    COLOR_CYAN,
    COLOR_RED, // not on the selection bar
    CARD_COLOR_COUNT,

    // For the header.
    COLOR_HEADER_WHITE = CARD_COLOR_COUNT,
    COLOR_HEADER_TEXT
};

/// @brief A row of text that is being written.
typedef struct
{
    vu16* next; // the next free sprite
    vu16* end;
    int textY;  // the top of the capital letters
    bool onBar; // the row is on the selection bar
} text_row_t;

/// @brief Saves the state of the sub engine and prepares it for the menu. The screen shows only the backdrop until the
///        first frame.
/// @param resident The resident part. Part of the state goes to the cheat menu file.
/// @param buffer Memory for the transfer, aligned to 32 bytes.
/// @param bufferSectors The size of the buffer in sectors.
/// @return False if the state cannot be saved. Nothing is changed then.
bool menuUi_start(const cheat_menu_resident_t* resident, void* buffer, u32 bufferSectors);

/// @brief Restores the state of the sub engine.
void menuUi_stop(const cheat_menu_resident_t* resident, void* buffer, u32 bufferSectors);

/// @brief Shows the menu, without the rows of the previous frame.
void menuUi_beginFrame(void);

/// @brief Places the selection bar behind the row that starts at line \p y, or hides it.
void menuUi_setBar(bool visible, int y);

/// @brief Places the box of the selected field, button or row behind the row whose text starts BOX_TEXT_OFFSET below
///        line \p y. It takes the place of the selection bar. The width is from 21 to BOX_SMALL_WIDTH or from 40 to 256
///        pixels.
void menuUi_setBox(u32 x, u32 width, int y);

/// @brief Places the thumb of the scrollbar at line \p y, or hides it.
void menuUi_setThumb(bool visible, int y);

/// @brief Makes room for the memory row at the bottom of the card, or removes it.
void menuUi_showMemoryRow(bool visible);

/// @brief Makes the icons available, or everything that cannot be shown together with them (\see menuTiles_showIcons).
///        Must be called after menuUi_beginFrame and before menuUi_setBar. If that changes, the content of the card is empty for a moment.
void menuUi_showIcons(bool visible);

/// @brief Starts to write the header.
void menuUi_beginHeader(text_row_t* row);

/// @brief Starts to write the memory row, once the header has been displayed. Its line shows how much \p used is of
///        \p max, in COLOR_GREEN or COLOR_YELLOW.
void menuUi_beginMemoryRow(text_row_t* row, u32 used, u32 max, u32 color);

/// @brief Starts to write a row of the card. The text starts at line \p textY. Waits until the row before the previous
///        one has been displayed.
void menuUi_beginRow(text_row_t* row, int textY, bool onBar);

/// @brief Ends a row or the header: hides the sprites that it does not use.
void menuUi_endRow(text_row_t* row);

/// @brief Returns the width of a character in pixels.
u32 menuUi_getAdvance(char c);

/// @brief Returns the width of a text in pixels.
u32 menuUi_getTextWidth(const char* text);

/// @brief Returns how many characters of a text fit in the given width and number of sprites.
u32 menuUi_getFittingLength(const char* text, int width, u32 sprites);

/// @brief Returns after how many pixels a scrolling text is back at its start, or 0 if it fits and does not scroll.
u32 menuUi_getScrollLength(const char* text, u32 width, u32 sprites);

/// @brief Writes a text from \p x on. A text that does not fit before \p right ends with an ellipsis.
/// @return The position after the text.
u32 menuUi_putText(text_row_t* row, u32 x, const char* text, u32 right, u32 color);

/// @brief Writes a text that ends at \p right. Returns the position of its start.
u32 menuUi_putTextRight(text_row_t* row, u32 right, const char* text, u32 color);

/// @brief Writes a text in the middle of the screen.
void menuUi_putTextCentered(text_row_t* row, const char* text, u32 color);

/// @brief Writes the characters of a text that are completely between \p left and \p right when it is scrolled to the
///        left by \p offset pixels. The text follows itself after a gap, so that it can scroll in a loop. While it is
///        not scrolled, a text that does not fit ends with an ellipsis.
void menuUi_putScrollingText(text_row_t* row, u32 left, u32 right, const char* text, u32 offset, u32 color);

/// @brief Writes a number with \p digitWidth pixels per digit.
void menuUi_putDigits(text_row_t* row, u32 x, const char* digits, u32 digitWidth, u32 color);

/// @brief Writes the frame of the time in the header, behind what was written before.
void menuUi_putClockFrame(text_row_t* row);

/// @brief Writes a box that is not selected, behind what was written before: a button, or a field with a value. The
///        texts on a button need COLOR_HEADER_WHITE or COLOR_HEADER_TEXT.
void menuUi_putBox(text_row_t* row, u32 x, u32 width, bool button);

/// @brief Starts to write a row of icons in the card, from line \p y on.
void menuUi_beginIconRow(text_row_t* row, int y);

/// @brief Writes an icon (see menuIcons.h) in a frame of ICON_WIDTH x ICON_HEIGHT pixels from \p x on. The selected one
///        has marks around its corners, and one that cannot be used is gray.
void menuUi_putIcon(text_row_t* row, u32 x, u32 icon, bool selected, bool enabled);

/// @brief Writes a number, which can contain commas, in the size of the titles. Returns the position after it.
u32 menuUi_putLargeNumber(text_row_t* row, u32 x, const char* number, u32 color);

/// @brief Writes the mark of a cheat that is on.
void menuUi_putCheckMark(text_row_t* row, u32 x);

/// @brief Writes a horizontal line.
void menuUi_putLine(text_row_t* row);

/// @brief Writes one of the titles (\see TITLE_CHEAT_MENU) to the header. Returns the position after the title.
u32 menuUi_putTitle(text_row_t* row, u32 title);

/// @brief Writes what buttons do, such as KEY_ICON_A "Open" KEY_ICON_B "Back", from \p x on. Returns the position after
///        the text.
u32 menuUi_putKeys(text_row_t* row, u32 x, const char* keys, u32 color);

/// @brief Returns the width of a text with buttons in pixels.
u32 menuUi_getKeysWidth(const char* keys);

/// @brief Draws the progress of a search in the middle of the card. The drawing stays on the screen without being
///        written again. The first call must be in vblank or after menuUi_beginFrame.
void menuUi_drawProgress(const char* text, u32 percent);
