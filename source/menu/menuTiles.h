#pragma once

// The tiles and the palettes of the in-game cheat menu. All sprites of the menu use tiles that are drawn here, once
// when the menu opens: the glyphs of the font, the buttons of the console and the parts of the screen.

#include "menuUi.h"

/// @brief The sprites of the sub engine have their tiles in VRAM bank I.
#define VRAM_SUB_OBJ            ((vu32*)0x06600000)

/// @brief The number of buttons, from KEY_ICON_A on.
#define KEY_COUNT               7

// ---- Positions that the tiles depend on ----

// The selection bar is at the bottom of its sprites. The empty part above it would add to the many sprites in the lines
// of the memory row if it was below the bar.
#define BAR_TOP                 (16 - ROW_HEIGHT)

// The edges of the card start right below the header.
#define EDGE_Y                  HEADER_HEIGHT
#define EDGE_WIDTH              16

// The bottom of the card: the background of the memory row, the border of the card and the line of the footer.
#define BOTTOM_Y                MEMORY_ROW_Y

#define EDGE_SPRITE_COUNT       5 // for each side

// ---- Tiles ----

#define TITLE_TILE              0 // four sprites of 32x16
#define TITLE_TILE_COUNT        32
#define HEADER_TILE             (TITLE_TILE + TITLE_TILE_COUNT) // 64x32
#define BOTTOM_TILE             (HEADER_TILE + 32) // 64x32
#define EDGE_TILE               (BOTTOM_TILE + 32) // 16x32, from the top to the bottom
#define BAR_TILE                (EDGE_TILE + EDGE_SPRITE_COUNT * 8) // 32x16: the left end and the middle
#define KEY_TILE                (BAR_TILE + 2 * 8) // 16x16: the parts of all buttons
#define KEY_PART_COUNT          13
#define CHECK_MARK_TILE         (KEY_TILE + KEY_PART_COUNT * 4) // 16x16
#define LINE_TILE               (CHECK_MARK_TILE + 4) // 32x8
#define THUMB_TILE              (LINE_TILE + 4) // 8x16
#define PROGRESS_TILE           (THUMB_TILE + 2) // 8x8: 0-8 filled columns, the empty and the filled left end
#define GAUGE_TILE              (PROGRESS_TILE + 11) // 8x8: 4 full ones, the one where the gauge ends and 4 empty ones
#define CLOCK_FRAME_TILE        (GAUGE_TILE + 9) // 32x16: the left half of the frame, mirrored for the right one
#define GLYPH_TILE              (CLOCK_FRAME_TILE + 8)

/// @brief The first tile that the menu does not use.
#define MENU_TILE_COUNT         (GLYPH_TILE + MENU_FONT_TILE_COUNT)

// ---- Palettes ----

/// @brief Every text has a palette with its three levels in the colors 1-3. The other colors of these palettes are used
///        by the shapes that are drawn on the same background.
enum
{
    PALETTE_BAR_WHITE = COLOR_HEADER_TEXT + 1,
    PALETTE_BAR_DIM,
    PALETTE_BAR_YELLOW,
    PALETTE_BAR_GREEN,
    TEXT_PALETTE_COUNT,

    PALETTE_HEADER = TEXT_PALETTE_COUNT,
    PALETTE_FRAME,
    PALETTE_COUNT
};

// ---- Functions ----

/// @brief Clears the tiles of the menu and draws all of them, except for the title.
void menuTiles_upload(void);

/// @brief Sets the colors of the sprites.
void menuTiles_setPalettes(void);

/// @brief Converts a color (0xRRGGBB) to a color of the hardware.
u16 menuTiles_getColor(u32 rgb);

/// @brief Draws a title (\see TITLE_CHEAT_MENU), unless it is already there. Returns its width in tiles.
u32 menuTiles_setTitle(u32 title);

/// @brief Fills the bottom of the card with the background of the memory row, or makes it transparent.
void menuTiles_showMemoryRow(bool visible);

/// @brief Draws the tile of the gauge where the filled part ends, after the given number of pixels (0-7).
void menuTiles_setGaugeEnd(u32 pixels);

/// @brief Returns the glyph of a character, or that of '?' if the font does not have it.
const menu_glyph_t* menuTiles_getGlyph(char c);

/// @brief Returns the first tile of a button, counted from KEY_ICON_A. A button has a sprite for every 16 pixels.
u32 menuTiles_getKeyTile(u32 key);

/// @brief Returns the width of a button in pixels.
u32 menuTiles_getKeyWidth(u32 key);
