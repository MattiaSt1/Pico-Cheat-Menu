#include "menuUi.h"
#include "cheatMenuFile.h"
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
#define VRAM_SUB_OBJ            ((vu32*)0x06600000)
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
#define OBJ_SIZE_16X16          (1 << 14) // attribute 1 size of the sprites
#define OBJ_SIZE_32X8           (1 << 14)
#define OBJ_SIZE_32X16          (2 << 14)
#define OBJ_SIZE_16X32          (2 << 14)
#define OBJ_SIZE_64X32          (3 << 14)

// ---- Sprites ----

// From the front to the back: the text of the header and the memory row, the edges of the card at the left and at the
// right, the header and the bottom of the card, the thumb of the scrollbar, the two sets of sprites for the rows and
// the selection bar. The header and the memory row hide the rows that slide behind them while the list scrolls.
#define FRONT_SPRITES           0
#define FRONT_SPRITE_COUNT      HEADER_TEXT_SPRITES
#define EDGE_SPRITES            (FRONT_SPRITES + FRONT_SPRITE_COUNT)
#define EDGE_SPRITE_COUNT       5 // for each side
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
#define BAR_RADIUS              5
// The bar is at the bottom of its sprites. The empty part above it would add to the many sprites in the lines of the
// memory row if it was below the bar.
#define BAR_TOP                 (16 - ROW_HEIGHT)
#define THUMB_X                 (BAR_X + BAR_WIDTH + 2)

// The edges of the card start right below the header.
#define EDGE_Y                  HEADER_HEIGHT
#define EDGE_WIDTH              16

// The bottom of the card: the background of the memory row, the border of the card and the line of the footer.
#define BOTTOM_Y                MEMORY_ROW_Y

// The line of the memory row.
#define GAUGE_Y                 (MEMORY_ROW_Y + 1)
#define GAUGE_HEIGHT            2
#define GAUGE_SPRITE_COUNT      ((MEMORY_RIGHT - MEMORY_LEFT) / 32)

// The rows of a glyph with pixels: a row has been displayed after this many lines.
#define GLYPH_HEIGHT            13
// The space between the end of a scrolling text and its start, which follows it.
#define SCROLL_GAP              16

// ---- Tiles ----

typedef struct
{
    u16 palette[256];
    u16 oam[OAM_ENTRY_COUNT][3]; // attributes 0-2; attribute 3 is not changed
} saved_sprites_t;

#define GLYPH_COUNT             (sizeof(sGlyphs) / sizeof(sGlyphs[0]))
#define FIRST_GLYPH             0x20

#define KEY_FIRST_CHAR          0x90
#define KEY_COUNT               7
#define KEY_LABEL_LENGTH        6
#define KEY_HEIGHT              14
#define KEY_TEXT_GAP            2 // between a button and what it does

#define PROGRESS_CELLS          27
#define PROGRESS_X              ((SCREEN_WIDTH - PROGRESS_CELLS * 8) / 2)
#define PROGRESS_HEIGHT         6
#define PROGRESS_RADIUS         3
#define PROGRESS_TEXT_Y         84
#define PROGRESS_BAR_Y          102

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
#define GLYPH_TILE              (GAUGE_TILE + 9)
// The sprites and the colors of the game are saved in the tiles that the menu does not need.
#define SAVED_STATE_TILE        (GLYPH_TILE + MENU_FONT_TILE_COUNT)
#define TILE_LIMIT              512 // 16 KB, the size of VRAM bank I
#define TILE_VRAM_SECTORS       (TILE_LIMIT * 32 / CHEAT_MENU_SECTOR_SIZE)

_Static_assert(SAVED_STATE_TILE * 32 + sizeof(saved_sprites_t) <= TILE_LIMIT * 32, "The tiles fit in VRAM bank I");
_Static_assert(TILE_VRAM_SECTORS == CHEAT_MENU_VRAM_SECTORS, "The cheat menu file has room for the tiles");

// ---- Palettes ----

// Every text has a palette with its three levels in the colors 1-3. The other colors of these palettes are used by the
// shapes that are drawn on the same background.
enum
{
    PALETTE_BAR_WHITE = COLOR_HEADER_SIGNATURE + 1,
    PALETTE_BAR_DIM,
    PALETTE_BAR_YELLOW,
    PALETTE_BAR_GREEN,
    TEXT_PALETTE_COUNT,

    PALETTE_HEADER = TEXT_PALETTE_COUNT,
    PALETTE_FRAME,
    PALETTE_COUNT
};

_Static_assert(PALETTE_COUNT == 16, "There are 16 palettes");

#define RGB_BAR_DIM             0xA8D0F8
#define RGB_BAR_GREEN           0xA0F8C0
#define RGB_HEADER              0x2D498F // the middle of the header

// The background and the color of the texts.
static const u32 sTextColors[TEXT_PALETTE_COUNT][2] =
{
    { RGB_CARD, RGB_WHITE },
    { RGB_CARD, RGB_TEXT },
    { RGB_CARD, RGB_DIM },
    { RGB_CARD, RGB_DISABLED },
    { RGB_CARD, RGB_YELLOW },
    { RGB_CARD, RGB_LIGHT_GREEN },
    { RGB_CARD, RGB_CYAN },
    { RGB_HEADER, RGB_WHITE },
    { RGB_HEADER, RGB_TEXT },
    { RGB_HEADER, RGB_SIGNATURE },
    { RGB_ACCENT, RGB_WHITE },
    { RGB_ACCENT, RGB_BAR_DIM },
    { RGB_ACCENT, RGB_YELLOW },
    { RGB_ACCENT, RGB_BAR_GREEN }
};

// The palettes of the colors on the selection bar.
static const u8 sBarPalettes[CARD_COLOR_COUNT] =
{
    PALETTE_BAR_WHITE, PALETTE_BAR_WHITE, PALETTE_BAR_DIM, PALETTE_BAR_DIM, PALETTE_BAR_YELLOW, PALETTE_BAR_GREEN,
    PALETTE_BAR_WHITE
};

// The colors of the check mark, in COLOR_WHITE and PALETTE_BAR_WHITE: the levels of the disc and of the mark on it.
#define CHECK_DISC              4
#define CHECK_MARK              7
// The colors of the buttons, in COLOR_DIM: the levels of the edge, of the button and of its label.
#define KEY_EDGE                4
#define KEY_FACE                7
#define KEY_LABEL               10
// The colors of the bars, in COLOR_TEXT: the levels of the selection bar and of the empty part of the progress.
#define BAR_ACCENT              4
#define BAR_WELL                7
// The colors of the gauge, in COLOR_GREEN and COLOR_YELLOW.
#define GAUGE_FULL              4
#define GAUGE_EMPTY             5

// The colors of the header: the gradient, the line below it, and the background and the border of the card.
#define HEADER_GRADIENT         1
#define HEADER_GRADIENT_STEPS   12
#define HEADER_LINE             13
#define HEADER_BACKGROUND       14
#define HEADER_CARD_BORDER      15
// The colors of the frame: the background from the header to the footer, the border of the card, the footer, and the
// levels between the border and the background at the top, the background at the bottom and the card.
#define FRAME_GRADIENT          1
#define FRAME_GRADIENT_STEPS    6
#define FRAME_BORDER            7
#define FRAME_CARD              8
#define FRAME_BORDER_TOP        9
#define FRAME_BORDER_BOTTOM     11
#define FRAME_BORDER_CARD       13

// The buttons, from KEY_ICON_A on: the label, the width and where the label starts, so that its pixels are in the
// middle of the button.
static const struct
{
    char label[KEY_LABEL_LENGTH + 1];
    u8 width;
    u8 labelX;
} sKeys[KEY_COUNT] =
{
    { "A", 14, 3 }, { "B", 14, 3 }, { "R", 15, 4 }, { "Start", 37, 4 }, { "Select", 42, 4 },
    { SYMBOL_UP SYMBOL_DOWN, 22, 4 }, { SYMBOL_LEFT SYMBOL_RIGHT, 22, 4 }
};

// What the buttons do in the left and in the right half.
static const u16 sKeyBits[KEY_COUNT][2] =
{
    { KEY_A, KEY_A }, { KEY_B, KEY_B }, { KEY_R, KEY_R }, { KEY_START, KEY_START }, { KEY_SELECT, KEY_SELECT },
    { KEY_UP, KEY_DOWN }, { KEY_LEFT, KEY_RIGHT }
};

// The parts of the screen with a button can be touched up to this many pixels around the button and its text.
#define KEY_TOUCH_MARGIN        (FOOTER_KEY_GAP / 2)
#define KEY_TOUCH_ABOVE         8
#define KEY_TOUCH_BELOW         16
#define KEY_AREA_COUNT          8

// ---- State ----

// A button on the screen with its text, for menuUi_getKeyAt.
typedef struct
{
    u8 key;
    u8 left;
    u8 middle; // of the button without its text
    u8 right;
    u8 textY;
} key_area_t;

// The buttons in the current frame.
static key_area_t sKeyAreas[KEY_AREA_COUNT];
static u32 sKeyAreaCount;
// The first tile of every button.
static u16 sKeyTiles[KEY_COUNT];
// The title in the tiles + 1, or 0 if there is none.
static u32 sTitle;
// Whether the tiles of the bottom of the card have the background of the memory row.
static bool sMemoryRowVisible;
// The set of sprites of the next row and, for each set, the line after which its previous row has been displayed.
static u32 sRowSet;
static int sFreeLine[2];

// The state of the sub engine that the menu changes, except for the tiles, the sprites and their colors.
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

// ---- Tiles ----

// A group of sprites next to each other, with 1 << columnShift tiles per row and 1 << sizeShift tiles per sprite.
typedef struct
{
    u16 tile;
    u8 columnShift;
    u8 sizeShift;
} canvas_t;

static vu32* getTileRow(const canvas_t* canvas, u32 column, u32 y)
{
    u32 tile = canvas->tile + ((column >> canvas->columnShift) << canvas->sizeShift) +
        ((y >> 3) << canvas->columnShift) + (column & ((1 << canvas->columnShift) - 1));
    return &VRAM_SUB_OBJ[tile * 8 + (y & 7)];
}

static void setPixel(const canvas_t* canvas, u32 x, u32 y, u32 color)
{
    vu32* row = getTileRow(canvas, x >> 3, y);
    u32 shift = (x & 7) * 4;
    *row = (*row & ~(15u << shift)) | (color << shift);
}

// Converts a row of 8 pixels with 2 bits to a row of a tile.
static u32 expandRow(u32 pixels)
{
    u32 row = 0;
    for (u32 i = 0; i < 8; i++)
        row |= ((pixels >> (i * 2)) & 3) << (i * 4);
    return row;
}

// Returns how much of a pixel (0-3) is inside of a rectangle with round corners.
static u32 getRoundLevel(int x, int y, int width, int height, int radius)
{
    if (x < 0 || y < 0 || x >= width || y >= height)
        return 0;
    if (x >= width - x)
        x = width - 1 - x;
    if (y >= height - y)
        y = height - 1 - y;
    return x >= radius || y >= radius ? 3 : uiStyle_getCornerLevel(x, y, radius);
}

// Returns a step of a gradient for a value in sixteenths of a step, with an ordered dither pattern.
static u32 ditherStep(u32 value, u32 x, u32 y)
{
    static const u8 sDither[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    return (value + sDither[y & 3][x & 3]) >> 4;
}

static const menu_glyph_t* getGlyph(char c)
{
    u32 index = (u32)(u8)c - FIRST_GLYPH;
    return &sGlyphs[index < GLYPH_COUNT ? index : '?' - FIRST_GLYPH];
}

static canvas_t getGlyphCanvas(const menu_glyph_t* glyph)
{
    canvas_t canvas = { GLYPH_TILE + glyph->cell * 2, glyph->columns - 1, glyph->columns };
    return canvas;
}

// Creates the tiles of the glyphs.
static void uploadGlyphs(void)
{
    const u16* rows = sGlyphRows;
    for (u32 i = 0; i < GLYPH_COUNT; i++)
    {
        const menu_glyph_t* glyph = &sGlyphs[i];
        canvas_t canvas = getGlyphCanvas(glyph);
        for (u32 y = 0; y < glyph->height; y++)
        {
            for (u32 column = 0; column < glyph->columns; column++)
                *getTileRow(&canvas, column, glyph->top + y) = expandRow(*rows++);
        }
    }
}

// Draws a character over other pixels, with the colors from firstColor on for its three levels.
static void drawGlyph(const canvas_t* canvas, u32 x, char c, u32 firstColor)
{
    const menu_glyph_t* glyph = getGlyph(c);
    canvas_t source = getGlyphCanvas(glyph);
    for (u32 y = 0; y < 16; y++)
    {
        for (u32 i = 0; i < glyph->columns * 8; i++)
        {
            u32 level = (*getTileRow(&source, i >> 3, y) >> ((i & 7) * 4)) & 15;
            if (level != 0)
                setPixel(canvas, x + i, y, firstColor + level - 1);
        }
    }
}

// Creates the tiles of the header, the bottom of the card, without the memory row, and the edges of the card.
static void uploadFrame(void)
{
    const canvas_t header = { HEADER_TILE, 3, 5 };
    const canvas_t bottom = { BOTTOM_TILE, 3, 5 };
    for (u32 x = 0; x < 64; x++)
    {
        for (u32 y = 0; y < HEADER_HEIGHT - 1; y++)
        {
            // 11 steps in 18 lines.
            u32 value = (y * 2503) >> 8;
            setPixel(&header, x, y, HEADER_GRADIENT + ditherStep(value, x, y));
        }
        setPixel(&header, x, HEADER_HEIGHT - 1, HEADER_LINE);
        for (u32 y = HEADER_HEIGHT; y < CARD_Y; y++)
            setPixel(&header, x, y, HEADER_BACKGROUND);
        setPixel(&header, x, CARD_Y, HEADER_CARD_BORDER);

        // The footer below its line has the color of the backdrop.
        for (u32 line = CARD_BOTTOM - 1; line <= FOOTER_Y; line++)
        {
            bool border = line == CARD_BOTTOM - 1 || line == FOOTER_Y;
            setPixel(&bottom, x, line - BOTTOM_Y, border ? FRAME_BORDER : FRAME_GRADIENT + FRAME_GRADIENT_STEPS - 1);
        }
    }

    for (u32 y = 0; y < FOOTER_Y - EDGE_Y; y++)
    {
        const canvas_t edge = { EDGE_TILE + (y >> 5) * 8, 1, 3 };
        int cardY = (int)(EDGE_Y + y) - CARD_Y;
        for (u32 x = 0; x < EDGE_WIDTH; x++)
        {
            // Only the left edge of the card is inside of the sprite. The inside of the card stays transparent.
            int cardX = (int)x - CARD_X;
            u32 border = getRoundLevel(cardX, cardY, SCREEN_WIDTH, CARD_HEIGHT, CARD_RADIUS);
            u32 inside = getRoundLevel(cardX - 1, cardY - 1, SCREEN_WIDTH, CARD_HEIGHT - 2, CARD_RADIUS - 1);
            u32 color;
            if (inside == 3)
                continue;
            else if (inside != 0)
                color = FRAME_BORDER_CARD + inside - 1;
            else if (border == 3)
                color = FRAME_BORDER;
            else if (border != 0)
                color = (cardY < CARD_HEIGHT / 2 ? FRAME_BORDER_TOP : FRAME_BORDER_BOTTOM) + border - 1;
            else
                color = FRAME_GRADIENT + ditherStep((y * 134) >> 8, x, y); // 5 steps in 153 lines
            setPixel(&edge, x, y & 31, color);
        }
    }
}

// Creates the tiles of the buttons: a button with its label and a darker edge below it.
static void uploadKeys(void)
{
    u32 tile = KEY_TILE;
    for (u32 i = 0; i < KEY_COUNT; i++)
    {
        u32 width = sKeys[i].width;
        const canvas_t canvas = { tile, 1, 2 };
        sKeyTiles[i] = tile;
        for (u32 y = 0; y <= KEY_HEIGHT; y++)
        {
            for (u32 x = 0; x < width; x++)
            {
                u32 face = getRoundLevel(x, y, width, KEY_HEIGHT, KEY_HEIGHT / 2);
                u32 edge = getRoundLevel(x, (int)y - 1, width, KEY_HEIGHT, KEY_HEIGHT / 2);
                if (face != 0 && face >= edge)
                    setPixel(&canvas, x, y, KEY_FACE + face - 1);
                else if (edge != 0)
                    setPixel(&canvas, x, y, KEY_EDGE + edge - 1);
            }
        }
        u32 x = sKeys[i].labelX;
        for (const char* c = sKeys[i].label; *c != 0; c++)
        {
            drawGlyph(&canvas, x, *c, KEY_LABEL);
            x += menuUi_getAdvance(*c);
        }
        tile += ((width + 15) >> 4) * 4;
    }
}

// Creates the other tiles of the menu.
static void uploadShapes(void)
{
    const canvas_t checkMark = { CHECK_MARK_TILE, 1, 2 };
    drawGlyph(&checkMark, 0, SYMBOL_DISC[0], CHECK_DISC);
    drawGlyph(&checkMark, 2, SYMBOL_CHECK[0], CHECK_MARK);

    const canvas_t bar = { BAR_TILE, 2, 3 };
    for (u32 y = 0; y < ROW_HEIGHT; y++)
    {
        for (u32 x = 0; x < 64; x++)
        {
            u32 level = getRoundLevel(x, y, SCREEN_WIDTH, ROW_HEIGHT, BAR_RADIUS);
            if (level != 0)
                setPixel(&bar, x, BAR_TOP + y, BAR_ACCENT + level - 1);
        }
    }

    for (u32 i = 0; i < 4; i++)
        VRAM_SUB_OBJ[(LINE_TILE + i) * 8 + ROW_TEXT_OFFSET] = FRAME_BORDER * 0x11111111;

    // The thumb is 3 pixels wide with round ends.
    const canvas_t thumb = { THUMB_TILE, 0, 1 };
    for (u32 y = 0; y < THUMB_HEIGHT; y++)
    {
        bool end = y == 0 || y == THUMB_HEIGHT - 1;
        *getTileRow(&thumb, 0, y) = end ? 0x131 : 0x333;
    }

    for (u32 i = 0; i < 9; i++)
    {
        for (u32 y = 0; y < GAUGE_HEIGHT; y++)
            VRAM_SUB_OBJ[(GAUGE_TILE + i) * 8 + y] = (i < 4 ? GAUGE_FULL : GAUGE_EMPTY) * 0x11111111u;
    }

    const canvas_t progress = { PROGRESS_TILE, 0, 0 };
    for (u32 y = 0; y < PROGRESS_HEIGHT; y++)
    {
        for (u32 x = 0; x < 8; x++)
        {
            for (u32 filled = 0; filled <= 8; filled++)
                setPixel(&progress, filled * 8 + x, y + 1, (x < filled ? BAR_ACCENT : BAR_WELL) + 2);
            u32 level = getRoundLevel(x, y, SCREEN_WIDTH, PROGRESS_HEIGHT, PROGRESS_RADIUS);
            if (level != 0)
            {
                setPixel(&progress, 9 * 8 + x, y + 1, BAR_WELL + level - 1);
                setPixel(&progress, 10 * 8 + x, y + 1, BAR_ACCENT + level - 1);
            }
        }
    }
}

static void uploadTitle(u32 title)
{
    const canvas_t canvas = { TITLE_TILE, 2, 3 };
    const u16* rows = sTitleRows;
    for (u32 i = 0; i < title; i++)
        rows += sTitleColumns[i] * 16;
    for (u32 y = 0; y < 16; y++)
    {
        for (u32 column = 0; column < TITLE_TILE_COUNT / 2; column++)
            *getTileRow(&canvas, column, y) = column < sTitleColumns[title] ? expandRow(*rows++) : 0;
    }
}

// ---- Colors ----

// Returns the color that is the given number of steps away from a color (0xRRGGBB) on the way to another color.
static u16 mix(u32 from, u32 to, u32 step, u32 steps)
{
    u32 color = 0;
    for (u32 i = 0; i < 3; i++)
    {
        u32 shift = 16 - i * 8;
        u32 sum = ((from >> shift) & 0xFF) * (steps - step) + ((to >> shift) & 0xFF) * step;
        color |= (divide(sum, steps) >> 3) << (i * 5);
    }
    return color;
}

// Sets three colors of a palette: the levels between a background and a color.
static void setLevels(u32 palette, u32 firstColor, u32 background, u32 color)
{
    for (u32 i = 1; i <= 3; i++)
        PALETTE_OBJ_SUB[palette * 16 + firstColor + i - 1] = mix(background, color, i, 3);
}

static void setGradient(u32 palette, u32 firstColor, u32 steps, u32 from, u32 to)
{
    for (u32 i = 0; i < steps; i++)
        PALETTE_OBJ_SUB[palette * 16 + firstColor + i] = mix(from, to, i, steps - 1);
}

static void setColor(u32 palette, u32 index, u32 color)
{
    PALETTE_OBJ_SUB[palette * 16 + index] = mix(color, color, 0, 1);
}

static void setPalettes(void)
{
    for (u32 i = 0; i < TEXT_PALETTE_COUNT; i++)
        setLevels(i, 1, sTextColors[i][0], sTextColors[i][1]);

    setLevels(COLOR_WHITE, CHECK_DISC, RGB_CARD, RGB_GREEN);
    setLevels(COLOR_WHITE, CHECK_MARK, RGB_GREEN, RGB_WHITE);
    setLevels(PALETTE_BAR_WHITE, CHECK_DISC, RGB_ACCENT, RGB_GREEN);
    setLevels(PALETTE_BAR_WHITE, CHECK_MARK, RGB_GREEN, RGB_WHITE);
    setLevels(COLOR_DIM, KEY_EDGE, RGB_CARD, RGB_KEY_EDGE);
    setLevels(COLOR_DIM, KEY_FACE, RGB_CARD, RGB_KEY);
    setLevels(COLOR_DIM, KEY_LABEL, RGB_KEY, RGB_KEY_TEXT);
    setLevels(COLOR_TEXT, BAR_ACCENT, RGB_CARD, RGB_ACCENT);
    setLevels(COLOR_TEXT, BAR_WELL, RGB_CARD, RGB_WELL);
    setColor(COLOR_GREEN, GAUGE_FULL, RGB_GREEN);
    setColor(COLOR_GREEN, GAUGE_EMPTY, RGB_WELL);
    setColor(COLOR_YELLOW, GAUGE_FULL, RGB_YELLOW);
    setColor(COLOR_YELLOW, GAUGE_EMPTY, RGB_WELL);

    setGradient(PALETTE_HEADER, HEADER_GRADIENT, HEADER_GRADIENT_STEPS, RGB_HEADER_TOP, RGB_HEADER_BOTTOM);
    setColor(PALETTE_HEADER, HEADER_LINE, RGB_CYAN);
    setColor(PALETTE_HEADER, HEADER_BACKGROUND, RGB_BACKGROUND_DARK);
    setColor(PALETTE_HEADER, HEADER_CARD_BORDER, RGB_CARD_BORDER);

    setGradient(PALETTE_FRAME, FRAME_GRADIENT, FRAME_GRADIENT_STEPS, RGB_BACKGROUND_DARK, RGB_BACKGROUND_LIGHT);
    setLevels(PALETTE_FRAME, FRAME_BORDER_TOP, RGB_BACKGROUND_DARK, RGB_CARD_BORDER);
    setLevels(PALETTE_FRAME, FRAME_BORDER_BOTTOM, RGB_BACKGROUND_LIGHT, RGB_CARD_BORDER);
    setLevels(PALETTE_FRAME, FRAME_BORDER_CARD, RGB_CARD_BORDER, RGB_CARD);
    setColor(PALETTE_FRAME, FRAME_BORDER, RGB_CARD_BORDER);
    setColor(PALETTE_FRAME, FRAME_CARD, RGB_CARD);
}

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

// Copies the tiles of VRAM bank I, which must be in LCDC mode, to the sectors of the cheat menu file after the game's
// code, or back. The buffer is cleaned and invalidated like in the menu, since the driver may use DMA.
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

static inline volatile saved_sprites_t* getSavedSprites(void)
{
    return (volatile saved_sprites_t*)&VRAM_SUB_OBJ[SAVED_STATE_TILE * 8];
}

// Restores the state in sSaved.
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
    PALETTE_BG_SUB[0] = mix(RGB_CARD, RGB_CARD, 0, 1);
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
    volatile saved_sprites_t* saved = getSavedSprites();
    for (u32 i = 0; i < 256; i++)
        saved->palette[i] = PALETTE_OBJ_SUB[i];
    for (u32 i = 0; i < OAM_ENTRY_COUNT; i++)
    {
        for (u32 j = 0; j < 3; j++)
            saved->oam[i][j] = OAM_SUB[i * 4 + j];
    }
    setPalettes();
    for (u32 i = 0; i < SAVED_STATE_TILE * 8; i++)
        VRAM_SUB_OBJ[i] = 0;
    uploadGlyphs();
    uploadFrame();
    uploadKeys();
    uploadShapes();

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
    volatile const saved_sprites_t* saved = getSavedSprites();
    for (u32 i = 0; i < 256; i++)
        PALETTE_OBJ_SUB[i] = saved->palette[i];
    for (u32 i = 0; i < OAM_ENTRY_COUNT; i++)
    {
        for (u32 j = 0; j < 3; j++)
            OAM_SUB[i * 4 + j] = saved->oam[i][j];
    }
    REG_VRAMCNT_I = VRAMCNT_LCDC;
    // The game needs its tiles, so a failed transfer is tried again, like the one of the game's code.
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
    sKeyAreaCount = 0;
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

void menuUi_setThumb(bool visible, int y)
{
    if (visible)
        setSprite(THUMB_SPRITE, THUMB_X, y, OBJ_TALL, 0, THUMB_TILE, COLOR_DIM);
    else
        hideSprites(THUMB_SPRITE, 1);
}

void menuUi_showMemoryRow(bool visible)
{
    if (visible == sMemoryRowVisible)
        return;
    sMemoryRowVisible = visible;
    const canvas_t bottom = { BOTTOM_TILE, 3, 5 };
    for (u32 line = MEMORY_ROW_Y; line < CARD_BOTTOM - 1; line++)
    {
        for (u32 column = 0; column < 8; column++)
            *getTileRow(&bottom, column, line - BOTTOM_Y) = visible ? FRAME_CARD * 0x11111111u : 0;
    }
}

// Waits until the given line is displayed, after the end of vblank.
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

// Adds a sprite to a row. Its top is at the top of the cells of the glyphs.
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
    // The tile where the gauge ends.
    u32 fullPixels = (1u << ((pixels & 7) * 4)) - 1;
    u32 end = (GAUGE_FULL * 0x11111111u & fullPixels) | (GAUGE_EMPTY * 0x11111111u & ~fullPixels);
    for (u32 y = 0; y < GAUGE_HEIGHT; y++)
        VRAM_SUB_OBJ[(GAUGE_TILE + 4) * 8 + y] = end;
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
    const menu_glyph_t* glyph = getGlyph(c);
    if (glyph->height == 0)
        return;
    bool wide = glyph->columns != 1;
    putSprite(row, x, wide ? 0 : OBJ_TALL, wide ? OBJ_SIZE_16X16 : 0, GLYPH_TILE + glyph->cell * 2, palette);
}

u32 menuUi_getAdvance(char c)
{
    return getGlyph(c)->advance;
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
    if (sTitle != title + 1)
    {
        uploadTitle(title);
        sTitle = title + 1;
    }
    u32 columns = sTitleColumns[title];
    for (u32 i = 0; i < columns; i += 4)
        putSprite(row, HEADER_LEFT + i * 8, OBJ_WIDE, OBJ_SIZE_32X16, TITLE_TILE + i * 2, COLOR_HEADER_WHITE);
    return HEADER_LEFT + columns * 8;
}

static bool isKey(char c)
{
    return (u8)c >= KEY_FIRST_CHAR && (u8)c < KEY_FIRST_CHAR + KEY_COUNT;
}

// Writes a text with buttons, or only returns the position after it if there is no row.
static u32 layOutKeys(text_row_t* row, u32 x, const char* keys, u32 color)
{
    key_area_t* area = NULL;
    for (const char* c = keys; *c != 0; c++)
    {
        if (!isKey(*c))
        {
            if (row)
                putGlyph(row, x, *c, color);
            x += menuUi_getAdvance(*c);
            if (area)
                area->right = x;
            continue;
        }
        if (c != keys && c[-1] != ' ')
            x += FOOTER_KEY_GAP;
        u32 key = (u8)*c - KEY_FIRST_CHAR;
        u32 width = sKeys[key].width;
        for (u32 part = 0; row && part * 16 < width; part++)
            putSprite(row, x + part * 16, 0, OBJ_SIZE_16X16, sKeyTiles[key] + part * 4, COLOR_DIM);
        if (row && sKeyAreaCount < KEY_AREA_COUNT)
        {
            area = &sKeyAreas[sKeyAreaCount++];
            area->key = key;
            area->left = x;
            area->middle = x + (width >> 1);
            area->textY = row->textY;
        }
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

u32 menuUi_getKeyAt(u32 x, u32 y)
{
    for (const key_area_t* area = sKeyAreas; area != &sKeyAreas[sKeyAreaCount]; area++)
    {
        if (x + KEY_TOUCH_MARGIN >= area->left && x < area->right + KEY_TOUCH_MARGIN &&
            y + KEY_TOUCH_ABOVE >= area->textY && y < area->textY + KEY_TOUCH_BELOW)
            return sKeyBits[area->key][x >= area->middle];
    }
    return 0;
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
