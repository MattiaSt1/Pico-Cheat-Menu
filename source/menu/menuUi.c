#include "menuUi.h"
#include "cheatMenuFile.h"
#include "menuTiles.h"
#include "uiStyle.h"

// ---- Hardware ----

#define REG_DISPCNT_SUB         (*(vu32*)0x04001000)
#define REG_BLDCNT_SUB          (*(vu16*)0x04001050)
#define REG_MASTER_BRIGHT_SUB   (*(vu16*)0x0400106C)
#define REG_VRAMCNT_D           (*(vu8*)0x04000243)
#define REG_VRAMCNT_I           (*(vu8*)0x04000249)
#define REG_POWCNT              (*(vu16*)0x04000304)

#define PALETTE_BG_SUB          ((vu16*)0x05000400)
#define PALETTE_OBJ_SUB         ((vu16*)0x05000600)
#define OAM_SUB                 ((vu16*)0x07000400)
#define VRAM_LCDC_I             ((vu32*)0x068A0000)

#define OAM_ENTRY_COUNT         128

#define VRAMCNT_ENABLE          0x80
#define VRAMCNT_D_SUB_OBJ       (VRAMCNT_ENABLE | 4)
#define VRAMCNT_I_SUB_OBJ       (VRAMCNT_ENABLE | 2)
#define VRAMCNT_LCDC            VRAMCNT_ENABLE

#define POWCNT_LCD              (1 << 0)
#define POWCNT_2D_SUB           (1 << 9)
#define POWCNT_SUB_AT_BOTTOM    (1 << 15)

// Normal display mode without any layer: only the backdrop. A forced blank would be white.
#define DISPCNT_BACKDROP        (1 << 16)
// Normal display mode, sprites on, 1D sprite tile mapping with a 32 byte boundary, OAM accessible during hblank.
#define DISPCNT_MENU            (DISPCNT_BACKDROP | (1 << 23) | (1 << 12) | (1 << 4))

#define OBJ_DISABLED            (1 << 9)
#define OBJ_WIDE                (1 << 14) // attribute 0 shape of 32x8, 32x16 and 64x32 sprites
#define OBJ_TALL                (1 << 15) // attribute 0 shape of 8x16 and 16x32 sprites
#define OBJ_FLIP                (1 << 12) // attribute 1: horizontal flip
#define OBJ_FLIP_VERTICAL       (1 << 13)
#define OBJ_SIZE_16X16          (1 << 14) // attribute 1 size of the sprites
#define OBJ_SIZE_32X8           (1 << 14)
#define OBJ_SIZE_32X16          (2 << 14)
#define OBJ_SIZE_32X32          (2 << 14)
#define OBJ_SIZE_16X32          (2 << 14)
#define OBJ_SIZE_64X32          (3 << 14)

// ---- Sprites ----

// From the front to the back: the text of the header and the memory row, the edges of the card at the left and at the
// right, the header and the bottom of the card, the thumb of the scrollbar, the two sets of sprites for the rows and
// the selection bar. The header and the memory row hide the rows that slide behind them while the list scrolls.
#define FRONT_SPRITES           0
#define FRONT_SPRITE_COUNT      HEADER_TEXT_SPRITES
#define EDGE_SPRITES            (FRONT_SPRITES + FRONT_SPRITE_COUNT)
#define HEADER_SPRITES          (EDGE_SPRITES + 2 * EDGE_SPRITE_COUNT)
#define BAND_SPRITE_COUNT       (SCREEN_WIDTH / 64)
#define BOTTOM_SPRITES          (HEADER_SPRITES + BAND_SPRITE_COUNT)
#define THUMB_SPRITE            (BOTTOM_SPRITES + BAND_SPRITE_COUNT)
#define SET_SPRITES             (THUMB_SPRITE + 1)
#define BAR_SPRITES             (SET_SPRITES + 2 * ROW_SPRITES)
#define BAR_SPRITE_COUNT        8

_Static_assert(BAR_SPRITES + BAR_SPRITE_COUNT <= OAM_ENTRY_COUNT, "Too many sprites");

// The selection bar.
#define BAR_X                   (CARD_X + 4)
#define BAR_WIDTH               (SCREEN_WIDTH - 2 * BAR_X - 6) // leaves room for the thumb
#define THUMB_X                 (BAR_X + BAR_WIDTH + 2)

// The line of the memory row.
#define GAUGE_Y                 (MEMORY_ROW_Y + 1)
#define GAUGE_SPRITE_COUNT      ((MEMORY_RIGHT - MEMORY_LEFT) / 32)

// The rows of a glyph with pixels: a row has been displayed after this many lines.
#define GLYPH_HEIGHT            13
#define CAPITAL_HEIGHT          8
#define LARGE_DIGIT_WIDTH       9
// The space between the end of a scrolling text and its start, which follows it.
#define SCROLL_GAP              16

// ---- Tiles ----

#define KEY_FIRST_CHAR          0x90
#define KEY_TEXT_GAP            2 // between a button and what it does

#define PROGRESS_CELLS          27
#define PROGRESS_X              ((SCREEN_WIDTH - PROGRESS_CELLS * 8) / 2)
#define PROGRESS_TEXT_Y         84
#define PROGRESS_BAR_Y          102

// The colors of the sprites of the game are saved in the tiles that the menu does not need.
#define SAVED_PALETTE_TILE      MENU_TILE_COUNT
#define SAVED_PALETTE_COLORS    256
#define TILE_LIMIT              512 // 16 KB, the size of VRAM bank I
#define TILE_VRAM_SECTORS       (TILE_LIMIT * 32 / CHEAT_MENU_SECTOR_SIZE)

_Static_assert(SAVED_PALETTE_TILE * 32 + SAVED_PALETTE_COLORS * 2 <= TILE_LIMIT * 32, "The tiles fit in VRAM bank I");
_Static_assert(TILE_VRAM_SECTORS == CHEAT_MENU_VRAM_SECTORS, "The cheat menu file has room for the tiles");

/// @brief The palettes of the colors on the selection bar.
static const u8 sBarPalettes[CARD_COLOR_COUNT] =
{
    PALETTE_BAR_WHITE, PALETTE_BAR_WHITE, PALETTE_BAR_DIM, PALETTE_BAR_DIM, PALETTE_BAR_YELLOW, PALETTE_BAR_GREEN,
    PALETTE_BAR_WHITE, PALETTE_BAR_WHITE
};

// ---- State ----

// The set of sprites of the next row and, for each set, the line after which its previous row has been displayed.
static u32 sRowSet;
static int sFreeLine[2];

/// @brief The state of the sub engine that the menu changes, except for the tiles, the sprites and their colors.
static struct
{
    u32 dispCnt;
    u16 powCnt;
    u16 bldCnt;
    u16 masterBright;
    u16 backdrop;
    u8 vramCntD;
    u8 vramCntI;
} sSaved;

/// @brief The attributes 0-2 of the sprites of the game; attribute 3 is not changed.
static u16 sSavedOam[OAM_ENTRY_COUNT][3];

// ---- Sub engine ----

static void setSprite(u32 sprite, int x, int y, u32 shape, u32 size, u32 tile, u32 palette)
{
    vu16* oam = &OAM_SUB[sprite * 4];
    oam[1] = (x & 0x1FF) | size;
    oam[2] = tile | (palette << 12);
    oam[0] = (y & 0xFF) | shape;
}

static void hideSprites(u32 firstSprite, u32 count)
{
    for (u32 i = 0; i < count; i++)
        OAM_SUB[(firstSprite + i) * 4] = OBJ_DISABLED;
}

/// @brief Copies the tiles of VRAM bank I, which must be in LCDC mode, to the sectors of the cheat menu file after the
///        game's code, or back. The buffer is cleaned and invalidated like in the menu, since the driver may use DMA.
static bool transferTiles(const cheat_menu_resident_t* resident, void* buffer, u32 bufferSectors, bool save)
{
    vu32* tiles = VRAM_LCDC_I;
    u32* words = (u32*)buffer;
    u32 sector = 2 * resident->imageSectors;
    u32 left = TILE_VRAM_SECTORS;
    while (left != 0)
    {
        u32 count = left < bufferSectors ? left : bufferSectors;
        u32 size = count * CHEAT_MENU_SECTOR_SIZE;
        if (save)
        {
            for (u32 i = 0; i < size / 4; i++)
                words[i] = tiles[i];
        }
        cheatmenu_cleanDataCache(buffer, size);
        if (!cheatMenuFile_transfer(resident, sector, count, buffer, save))
            return false;
        if (!save)
        {
            cheatmenu_cleanDataCache(buffer, size);
            cheatmenu_invalidateDataCache(buffer, size);
            for (u32 i = 0; i < size / 4; i++)
                tiles[i] = words[i];
        }
        tiles += size / 4;
        sector += count;
        left -= count;
    }
    return true;
}

static inline vu16* getSavedPalette(void)
{
    return (vu16*)&VRAM_SUB_OBJ[SAVED_PALETTE_TILE * 8];
}

/// @brief Restores the state in sSaved.
static void restoreState(void)
{
    REG_VRAMCNT_I = sSaved.vramCntI;
    REG_VRAMCNT_D = sSaved.vramCntD;
    PALETTE_BG_SUB[0] = sSaved.backdrop;
    REG_MASTER_BRIGHT_SUB = sSaved.masterBright;
    REG_BLDCNT_SUB = sSaved.bldCnt;
    REG_POWCNT = sSaved.powCnt;
    REG_DISPCNT_SUB = sSaved.dispCnt;
}

bool menuUi_start(const cheat_menu_resident_t* resident, void* buffer, u32 bufferSectors)
{
    sSaved.powCnt = REG_POWCNT;
    sSaved.dispCnt = REG_DISPCNT_SUB;
    sSaved.bldCnt = REG_BLDCNT_SUB;
    sSaved.masterBright = REG_MASTER_BRIGHT_SUB;
    sSaved.vramCntD = REG_VRAMCNT_D;
    sSaved.vramCntI = REG_VRAMCNT_I;
    REG_POWCNT = sSaved.powCnt | POWCNT_LCD | POWCNT_2D_SUB | POWCNT_SUB_AT_BOTTOM;
    sSaved.backdrop = PALETTE_BG_SUB[0];
    PALETTE_BG_SUB[0] = menuTiles_getColor(RGB_CARD);
    REG_BLDCNT_SUB = 0;
    REG_MASTER_BRIGHT_SUB = 0;
    REG_DISPCNT_SUB = DISPCNT_BACKDROP;
    REG_VRAMCNT_I = VRAMCNT_LCDC;
    if (!transferTiles(resident, buffer, bufferSectors, true))
    {
        restoreState();
        return false;
    }

    // Bank D mapped to sub engine sprites would overlap with bank I.
    if ((sSaved.vramCntD & 0x87) == VRAMCNT_D_SUB_OBJ)
        REG_VRAMCNT_D = VRAMCNT_LCDC;
    REG_VRAMCNT_I = VRAMCNT_I_SUB_OBJ;
    vu16* savedPalette = getSavedPalette();
    for (u32 i = 0; i < SAVED_PALETTE_COLORS; i++)
        savedPalette[i] = PALETTE_OBJ_SUB[i];
    for (u32 i = 0; i < OAM_ENTRY_COUNT; i++)
    {
        for (u32 j = 0; j < 3; j++)
            sSavedOam[i][j] = OAM_SUB[i * 4 + j];
    }
    menuTiles_setPalettes();
    menuTiles_upload();

    // The sprites that keep their tile and position.
    hideSprites(0, OAM_ENTRY_COUNT);
    for (u32 i = 0; i < BAND_SPRITE_COUNT; i++)
    {
        setSprite(HEADER_SPRITES + i, i * 64, 0, OBJ_WIDE, OBJ_SIZE_64X32, HEADER_TILE, PALETTE_HEADER);
        setSprite(BOTTOM_SPRITES + i, i * 64, BOTTOM_Y, OBJ_WIDE, OBJ_SIZE_64X32, BOTTOM_TILE, PALETTE_FRAME);
    }
    for (u32 i = 0; i < EDGE_SPRITE_COUNT; i++)
    {
        u32 y = EDGE_Y + i * 32;
        u32 tile = EDGE_TILE + i * 8;
        setSprite(EDGE_SPRITES + 2 * i, 0, y, OBJ_TALL, OBJ_SIZE_16X32, tile, PALETTE_FRAME);
        setSprite(EDGE_SPRITES + 2 * i + 1, SCREEN_WIDTH - EDGE_WIDTH, y, OBJ_TALL, OBJ_SIZE_16X32 | OBJ_FLIP, tile,
            PALETTE_FRAME);
    }
    return true;
}

void menuUi_stop(const cheat_menu_resident_t* resident, void* buffer, u32 bufferSectors)
{
    REG_DISPCNT_SUB = DISPCNT_BACKDROP;
    const vu16* savedPalette = getSavedPalette();
    for (u32 i = 0; i < SAVED_PALETTE_COLORS; i++)
        PALETTE_OBJ_SUB[i] = savedPalette[i];
    for (u32 i = 0; i < OAM_ENTRY_COUNT; i++)
    {
        for (u32 j = 0; j < 3; j++)
            OAM_SUB[i * 4 + j] = sSavedOam[i][j];
    }
    REG_VRAMCNT_I = VRAMCNT_LCDC;
    // The game needs its tiles, so a failed transfer is repeated, as for the code of the game.
    for (u32 i = 0; i < 8 && !transferTiles(resident, buffer, bufferSectors, false); i++);
    restoreState();
}

// ---- Rows ----

void menuUi_beginFrame(void)
{
    REG_DISPCNT_SUB = DISPCNT_MENU;
    hideSprites(SET_SPRITES, 2 * ROW_SPRITES);
    sRowSet = 0;
    sFreeLine[0] = 0;
    sFreeLine[1] = 0;
}

void menuUi_setBar(bool visible, int y)
{
    if (!visible)
    {
        hideSprites(BAR_SPRITES, BAR_SPRITE_COUNT);
        return;
    }
    y -= BAR_TOP;
    for (u32 i = 0; i < BAR_SPRITE_COUNT - 1; i++)
    {
        setSprite(BAR_SPRITES + 1 + i, BAR_X + i * 32, y, OBJ_WIDE, OBJ_SIZE_32X16, i == 0 ? BAR_TILE : BAR_TILE + 8,
            COLOR_TEXT);
    }
    // The right end covers a part of the last sprite.
    setSprite(BAR_SPRITES, BAR_X + BAR_WIDTH - 32, y, OBJ_WIDE, OBJ_SIZE_32X16 | OBJ_FLIP, BAR_TILE, COLOR_TEXT);
}

/// @brief A sprite of a box.
typedef struct
{
    u32 x;
    u32 size; // attribute 1 without the position
    u16 shape;
    u16 tile;
} box_sprite_t;

static u32 getBoxSpriteCount(u32 width)
{
    return width <= 64 ? 2 : 2 + ((width - 64 + 31) >> 5);
}

/// @brief Returns a sprite of a box: the left end, the right end and then the middle, from the left to the right. The
///        last sprite of the middle may cover a part of the one before. The ends of a small box are smaller.
static box_sprite_t getBoxSprite(u32 index, u32 x, u32 width)
{
    bool small = width <= BOX_SMALL_WIDTH;
    box_sprite_t sprite = { x, small ? OBJ_SIZE_16X16 : OBJ_SIZE_32X16, small ? 0 : OBJ_WIDE,
        small ? SMALL_BOX_TILE : CLOCK_FRAME_TILE };
    if (index == 1)
    {
        sprite.x = x + width - (small ? 16 : 32);
        sprite.size |= OBJ_FLIP;
    }
    else if (index > 1)
    {
        u32 position = x + 32 * (index - 1);
        u32 last = x + width - 64;
        sprite.x = position < last ? position : last;
        sprite.tile = BOX_MIDDLE_TILE;
    }
    return sprite;
}

void menuUi_setBox(u32 x, u32 width, int y)
{
    u32 count = getBoxSpriteCount(width);
    hideSprites(BAR_SPRITES + count, BAR_SPRITE_COUNT - count);
    for (u32 i = 0; i < count; i++)
    {
        box_sprite_t sprite = getBoxSprite(i, x, width);
        setSprite(BAR_SPRITES + i, sprite.x, y, sprite.shape, sprite.size, sprite.tile, BOX_PALETTE_SELECTED);
    }
}

void menuUi_setThumb(bool visible, int y)
{
    if (visible)
        setSprite(THUMB_SPRITE, THUMB_X, y, OBJ_TALL, 0, THUMB_TILE, COLOR_DIM);
    else
        hideSprites(THUMB_SPRITE, 1);
}

void menuUi_showMemoryRow(bool visible)
{
    menuTiles_showMemoryRow(visible);
}

void menuUi_showIcons(bool visible)
{
    if (visible == menuTiles_areIconsVisible())
        return;
    // Nothing on the screen may use the tiles that change: the selection and the memory row.
    menuUi_setBar(false, 0);
    menuUi_setThumb(false, 0);
    for (u32 i = FRONT_SPRITES; i < FRONT_SPRITES + FRONT_SPRITE_COUNT; i++)
    {
        if ((OAM_SUB[i * 4] & 0xFF) >= HEADER_HEIGHT)
            hideSprites(i, 1);
    }
    menuTiles_showIcons(visible);
    waitVBlank();
}

/// @brief Waits until the given line is displayed, after the end of vblank.
static void waitForLine(int line)
{
    while (REG_VCOUNT >= 192);
    while (REG_VCOUNT < line);
}

static void beginRow(text_row_t* row, u32 firstSprite, u32 count, int textY)
{
    row->next = &OAM_SUB[firstSprite * 4];
    row->end = row->next + count * 4;
    row->textY = textY;
    row->onBar = false;
}

void menuUi_beginHeader(text_row_t* row)
{
    beginRow(row, FRONT_SPRITES, FRONT_SPRITE_COUNT, HEADER_TEXT_Y);
}

void menuUi_beginRow(text_row_t* row, int textY, bool onBar)
{
    u32 set = sRowSet;
    if (sFreeLine[set] != 0)
        waitForLine(sFreeLine[set]);
    sFreeLine[set] = textY - MENU_FONT_CAPITAL_Y + GLYPH_HEIGHT;
    sRowSet = set ^ 1;
    beginRow(row, SET_SPRITES + set * ROW_SPRITES, ROW_SPRITES, textY);
    row->onBar = onBar;
}

void menuUi_endRow(text_row_t* row)
{
    for (; row->next != row->end; row->next += 4)
        *row->next = OBJ_DISABLED;
}

/// @brief Adds a sprite to a row. Its top is at the top of the cells of the glyphs.
static void putSprite(text_row_t* row, u32 x, u32 shape, u32 size, u32 tile, u32 palette)
{
    if (row->next == row->end)
        return;
    // The sprite still has the position of the previous row, where it must not show its new tile or size.
    row->next[0] = OBJ_DISABLED;
    row->next[1] = x | size;
    row->next[2] = tile | (palette << 12);
    row->next[0] = ((row->textY - MENU_FONT_CAPITAL_Y) & 0xFF) | shape;
    row->next += 4;
}

void menuUi_beginMemoryRow(text_row_t* row, u32 used, u32 max, u32 color)
{
    const u32 width = GAUGE_SPRITE_COUNT * 32;
    u32 pixels = used >= max ? width : divide(used * width, max);
    if (pixels == 0 && used != 0)
        pixels = 1;
    waitForLine(HEADER_HEIGHT);
    menuTiles_setGaugeEnd(pixels & 7);
    beginRow(row, FRONT_SPRITES, FRONT_SPRITE_COUNT, GAUGE_Y + MENU_FONT_CAPITAL_Y);
    for (u32 i = 0; i < GAUGE_SPRITE_COUNT; i++)
    {
        int left = (int)pixels - (int)i * 32;
        u32 tile = left >= 32 ? 0 : (left <= 0 ? 5 : 4 - (left >> 3));
        putSprite(row, MEMORY_LEFT + i * 32, OBJ_WIDE, OBJ_SIZE_32X8, GAUGE_TILE + tile, color);
    }
    row->textY = MEMORY_TEXT_Y;
}

static u32 getPalette(const text_row_t* row, u32 color)
{
    return row->onBar ? sBarPalettes[color] : color;
}

static void putGlyph(text_row_t* row, u32 x, char c, u32 palette)
{
    const menu_glyph_t* glyph = menuTiles_getGlyph(c);
    if (glyph->height == 0)
        return;
    bool wide = glyph->columns != 1;
    putSprite(row, x, wide ? 0 : OBJ_TALL, wide ? OBJ_SIZE_16X16 : 0, GLYPH_TILE + glyph->cell * 2, palette);
}

u32 menuUi_getAdvance(char c)
{
    return menuTiles_getGlyph(c)->advance;
}

u32 menuUi_getTextWidth(const char* text)
{
    u32 width = 0;
    for (; *text != 0; text++)
        width += menuUi_getAdvance(*text);
    return width;
}

u32 menuUi_getFittingLength(const char* text, int width, u32 sprites)
{
    u32 length = 0;
    for (; text[length] != 0; length++)
    {
        width -= menuUi_getAdvance(text[length]);
        if (width < 0 || (text[length] != ' ' && sprites-- == 0))
            break;
    }
    return length;
}

u32 menuUi_getScrollLength(const char* text, u32 width, u32 sprites)
{
    if (text[menuUi_getFittingLength(text, width, sprites)] == 0)
        return 0;
    return menuUi_getTextWidth(text) + SCROLL_GAP;
}

u32 menuUi_putText(text_row_t* row, u32 x, const char* text, u32 right, u32 color)
{
    u32 palette = getPalette(row, color);
    u32 sprites = (row->end - row->next) >> 2;
    u32 length = menuUi_getFittingLength(text, (int)right - (int)x, sprites);
    bool cut = text[length] != 0;
    if (cut && sprites != 0)
    {
        int width = (int)right - (int)x - (int)menuUi_getAdvance(SYMBOL_ELLIPSIS[0]);
        length = menuUi_getFittingLength(text, width, sprites - 1);
    }
    for (u32 i = 0; i < length; i++)
    {
        putGlyph(row, x, text[i], palette);
        x += menuUi_getAdvance(text[i]);
    }
    if (cut)
    {
        putGlyph(row, x, SYMBOL_ELLIPSIS[0], palette);
        x += menuUi_getAdvance(SYMBOL_ELLIPSIS[0]);
    }
    return x;
}

u32 menuUi_putTextRight(text_row_t* row, u32 right, const char* text, u32 color)
{
    u32 x = right - menuUi_getTextWidth(text);
    menuUi_putText(row, x, text, right, color);
    return x;
}

void menuUi_putTextCentered(text_row_t* row, const char* text, u32 color)
{
    u32 width = menuUi_getTextWidth(text);
    u32 x = width < CONTENT_RIGHT - CONTENT_LEFT ? (SCREEN_WIDTH - width) >> 1 : CONTENT_LEFT;
    menuUi_putText(row, x, text, SCREEN_WIDTH - CONTENT_LEFT, color);
}

void menuUi_putScrollingText(text_row_t* row, u32 left, u32 right, const char* text, u32 offset, u32 color)
{
    if (offset == 0)
    {
        menuUi_putText(row, left, text, right, color);
        return;
    }
    u32 palette = getPalette(row, color);
    int x = (int)left - (int)offset;
    for (const char* c = text;; c++)
    {
        if (*c == 0)
        {
            c = text;
            x += SCROLL_GAP;
        }
        int end = x + menuUi_getAdvance(*c);
        if (end > (int)right)
            break;
        if (x >= (int)left)
            putGlyph(row, x, *c, palette);
        x = end;
    }
}

void menuUi_putDigits(text_row_t* row, u32 x, const char* digits, u32 digitWidth, u32 color)
{
    u32 palette = getPalette(row, color);
    for (; *digits != 0; digits++, x += digitWidth)
        putGlyph(row, x + ((digitWidth - menuUi_getAdvance(*digits) + 1) >> 1), *digits, palette);
}

void menuUi_putClockFrame(text_row_t* row)
{
    putSprite(row, CLOCK_FRAME_X, OBJ_WIDE, OBJ_SIZE_32X16, CLOCK_FRAME_TILE, COLOR_HEADER_TEXT);
    putSprite(row, CLOCK_FRAME_X + CLOCK_FRAME_WIDTH - 32, OBJ_WIDE, OBJ_SIZE_32X16 | OBJ_FLIP, CLOCK_FRAME_TILE,
        COLOR_HEADER_TEXT);
}

void menuUi_putBox(text_row_t* row, u32 x, u32 width, bool button)
{
    // The box ends one line after the glyphs.
    sFreeLine[sRowSet ^ 1] = row->textY - BOX_TEXT_OFFSET + BOX_HEIGHT;
    u32 palette = button ? BOX_PALETTE_BUTTON : BOX_PALETTE_FIELD;
    u32 count = getBoxSpriteCount(width);
    for (u32 i = 0; i < count; i++)
    {
        box_sprite_t sprite = getBoxSprite(i, x, width);
        putSprite(row, sprite.x, sprite.shape, sprite.size, sprite.tile, palette);
    }
}

void menuUi_beginIconRow(text_row_t* row, int y)
{
    menuUi_beginRow(row, y + MENU_FONT_CAPITAL_Y, false);
    sFreeLine[sRowSet ^ 1] = y + ICON_HEIGHT;
}

void menuUi_putIcon(text_row_t* row, u32 x, u32 icon, bool selected, bool enabled)
{
    const int textY = row->textY;
    row->textY = textY + (ICON_HEIGHT - 32) / 2;
    putSprite(row, x + (ICON_WIDTH - 32) / 2, 0, OBJ_SIZE_32X32, menuTiles_getIconTile(icon),
        enabled ? PALETTE_ICON : PALETTE_ICON_DISABLED);
    for (u32 i = 0; i < 4; i++)
    {
        const bool right = i & 1;
        const bool bottom = i & 2;
        row->textY = textY + (bottom ? ICON_HEIGHT - 32 : 0);
        putSprite(row, x + (right ? ICON_WIDTH - 32 : 0), 0,
            OBJ_SIZE_32X32 | (right ? OBJ_FLIP : 0) | (bottom ? OBJ_FLIP_VERTICAL : 0), ICON_FRAME_TILE,
            selected ? PALETTE_ICON_FRAME_SELECTED : PALETTE_ICON_FRAME);
    }
    row->textY = textY;
}

u32 menuUi_putLargeNumber(text_row_t* row, u32 x, const char* number, u32 color)
{
    // The digits end at the same height as those of a normal text.
    const int offset = MENU_TITLE_CAPITAL_Y + LARGE_DIGIT_HEIGHT - (MENU_FONT_CAPITAL_Y + CAPITAL_HEIGHT);
    u32 palette = getPalette(row, color);
    for (; *number != 0; number++)
    {
        if (*number < '0' || *number > '9')
        {
            putGlyph(row, x, *number, palette);
            x += menuUi_getAdvance(*number);
            continue;
        }
        row->textY -= offset;
        putSprite(row, x, OBJ_TALL, 0, LARGE_DIGIT_TILE + (*number - '0') * 2, palette);
        row->textY += offset;
        x += LARGE_DIGIT_WIDTH;
    }
    return x;
}

void menuUi_putCheckMark(text_row_t* row, u32 x)
{
    putSprite(row, x, 0, OBJ_SIZE_16X16, CHECK_MARK_TILE, getPalette(row, COLOR_WHITE));
}

void menuUi_putLine(text_row_t* row)
{
    for (u32 x = CONTENT_LEFT + 2; x + 32 <= SCREEN_WIDTH - CONTENT_LEFT; x += 32)
        putSprite(row, x, OBJ_WIDE, OBJ_SIZE_32X8, LINE_TILE, PALETTE_FRAME);
}

u32 menuUi_putTitle(text_row_t* row, u32 title)
{
    u32 columns = menuTiles_setTitle(title);
    // One line higher than the other texts, so that the tail of a letter does not touch the line below the header.
    text_row_t titleRow = *row;
    titleRow.textY--;
    for (u32 i = 0; i < columns; i += 4)
        putSprite(&titleRow, HEADER_LEFT + i * 8, OBJ_WIDE, OBJ_SIZE_32X16, TITLE_TILE + i * 2, COLOR_HEADER_WHITE);
    row->next = titleRow.next;
    return HEADER_LEFT + columns * 8;
}

static bool isKey(char c)
{
    return (u8)c >= KEY_FIRST_CHAR && (u8)c < KEY_FIRST_CHAR + KEY_COUNT;
}

/// @brief Writes a text with buttons, or only returns the position after it if there is no row.
static u32 layOutKeys(text_row_t* row, u32 x, const char* keys, u32 color)
{
    for (const char* c = keys; *c != 0; c++)
    {
        if (!isKey(*c))
        {
            if (row)
                putGlyph(row, x, *c, color);
            x += menuUi_getAdvance(*c);
            continue;
        }
        if (c != keys && c[-1] != ' ')
            x += FOOTER_KEY_GAP;
        u32 key = (u8)*c - KEY_FIRST_CHAR;
        u32 width = menuTiles_getKeyWidth(key);
        for (u32 part = 0; row && part * 16 < width; part++)
            putSprite(row, x + part * 16, 0, OBJ_SIZE_16X16, menuTiles_getKeyTile(key) + part * 4, COLOR_DIM);
        x += width + KEY_TEXT_GAP;
    }
    return x;
}

u32 menuUi_putKeys(text_row_t* row, u32 x, const char* keys, u32 color)
{
    return layOutKeys(row, x, keys, color);
}

u32 menuUi_getKeysWidth(const char* keys)
{
    return layOutKeys(NULL, 0, keys, 0);
}

void menuUi_drawProgress(const char* text, u32 percent)
{
    // The text and the bar use one set of sprites each, so they stay on the screen.
    text_row_t row;
    beginRow(&row, SET_SPRITES, ROW_SPRITES, PROGRESS_TEXT_Y);
    menuUi_putTextCentered(&row, text, COLOR_WHITE);
    menuUi_endRow(&row);

    beginRow(&row, SET_SPRITES + ROW_SPRITES, ROW_SPRITES, PROGRESS_BAR_Y);
    u32 pixels = divide(percent * PROGRESS_CELLS * 8, 100);
    for (u32 i = 0; i < PROGRESS_CELLS; i++)
    {
        u32 filled = pixels <= i * 8 ? 0 : (pixels - i * 8 >= 8 ? 8 : pixels - i * 8);
        bool last = i == PROGRESS_CELLS - 1;
        u32 tile = i == 0 || last ? (filled == 8 ? 10 : 9) : filled;
        putSprite(&row, PROGRESS_X + i * 8, 0, last ? OBJ_FLIP : 0, PROGRESS_TILE + tile, COLOR_TEXT);
    }
    menuUi_endRow(&row);
}
