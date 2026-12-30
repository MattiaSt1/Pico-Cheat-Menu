#include "menuTiles.h"
#include "menuIcons.h"
#include "uiStyle.h"

#define PALETTE_OBJ_SUB         ((vu16*)0x05000600)

#define GLYPH_COUNT             (sizeof(sGlyphs) / sizeof(sGlyphs[0]))
#define FIRST_GLYPH             0x20

// The parts of the screen that are drawn here.
#define BAR_RADIUS              5
#define KEY_LABEL_LENGTH        6
#define KEY_HEIGHT              14
#define PROGRESS_HEIGHT         6
#define PROGRESS_RADIUS         3
#define GAUGE_HEIGHT            2

#define RGB_BAR_DIM             0xA8D0F8
#define RGB_BAR_GREEN           0xA0F8C0
#define RGB_HEADER              0x2D498F // the middle of the header

/// @brief The background and the color of the texts.
static const u32 sTextColors[TEXT_PALETTE_COUNT][2] =
{
    { RGB_CARD, RGB_WHITE },
    { RGB_CARD, RGB_TEXT },
    { RGB_CARD, RGB_DIM },
    { RGB_CARD, RGB_DISABLED },
    { RGB_CARD, RGB_YELLOW },
    { RGB_CARD, RGB_LIGHT_GREEN },
    { RGB_CARD, RGB_CYAN },
    { RGB_CARD, RGB_LIGHT_RED },
    { RGB_HEADER, RGB_WHITE },
    { RGB_HEADER, RGB_TEXT },
    { RGB_ACCENT, RGB_WHITE },
    { RGB_ACCENT, RGB_BAR_DIM },
    { RGB_ACCENT, RGB_YELLOW },
    { RGB_ACCENT, RGB_BAR_GREEN }
};

_Static_assert(PALETTE_COUNT == 16, "There are 16 palettes");
_Static_assert(ICON_FIRST_TILE + ICON_FIRST_COUNT * ICON_TILE_COUNT <= CLOCK_FRAME_TILE &&
    ICON_LAST_TILE + (MENU_ICON_COUNT - ICON_FIRST_COUNT) * ICON_TILE_COUNT <= GLYPH_TILE, "There is room for the icons");

// The colors of the check mark, in COLOR_WHITE and PALETTE_BAR_WHITE: the levels of the disc and of the mark on it.
#define CHECK_DISC              4
#define CHECK_MARK              7
// The colors of the buttons, in COLOR_DIM: the levels of the edge, of the button and of its label.
#define KEY_EDGE                4
#define KEY_FACE                7
#define KEY_LABEL               10
// The colors of the frame of the time, in COLOR_HEADER_TEXT: the levels of the border and of the inside.
#define CLOCK_BORDER            4
#define CLOCK_INSIDE            7
#define CLOCK_RADIUS            5
// The boxes use the same colors as the frame of the time, in the palettes from BOX_PALETTE_FIELD on.
#define RGB_CLOCK_BORDER        0x6888D0
#define RGB_BUTTON_BORDER       0x5878C0
#define RGB_SELECTED_BORDER     0x80C8F8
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
// The colors of the frame of an icon: the levels of the corners that mark the selected one, of the border and of the
// inside. The icons are drawn for this background.
#define ICON_CORNER             1
#define ICON_BORDER             4
#define ICON_INSIDE             7
#define ICON_CORNER_WIDTH       2
#define ICON_CORNER_LENGTH      13
#define ICON_CORNER_RADIUS      6
#define ICON_BORDER_OFFSET      3 // from the corners to the border
#define ICON_BORDER_RADIUS      6
#define RGB_ICON_BACKGROUND     0x2C427C

/// @brief The buttons, from KEY_ICON_A on: the label, the width and where the label starts, so that its pixels are in
///        the middle of the button.
static const struct
{
    char label[KEY_LABEL_LENGTH + 1];
    u8 width;
    u8 labelX;
} sKeys[KEY_COUNT] =
{
    { "A", 14, 3 }, { "B", 14, 3 }, { "R", 15, 4 }, { "Select", 42, 4 },
    { SYMBOL_UP SYMBOL_DOWN, 22, 4 }, { SYMBOL_LEFT SYMBOL_RIGHT, 22, 4 }
};

// ---- State ----

/// @brief The first tile of every button.
static u16 sKeyTiles[KEY_COUNT];
/// @brief The title in the tiles + 1, or 0 if there is none.
static u32 sTitle;
/// @brief Whether the tiles of the bottom of the card have the background of the memory row.
static bool sMemoryRowVisible;
/// @brief Whether the icons are in the tiles.
static bool sIconsVisible;

// ---- Tiles ----

/// @brief A group of sprites next to each other, with 1 << columnShift tiles per row and 1 << sizeShift tiles per
///        sprite.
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

/// @brief Converts a row of 8 pixels with 2 bits to a row of a tile.
static u32 expandRow(u32 pixels)
{
    u32 row = 0;
    for (u32 i = 0; i < 8; i++)
        row |= ((pixels >> (i * 2)) & 3) << (i * 4);
    return row;
}

/// @brief Returns how much of a pixel (0-3) is inside of a rectangle with round corners.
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

/// @brief Returns a step of a gradient for a value in sixteenths of a step, with an ordered dither pattern.
static u32 ditherStep(u32 value, u32 x, u32 y)
{
    static const u8 sDither[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    return (value + sDither[y & 3][x & 3]) >> 4;
}

const menu_glyph_t* menuTiles_getGlyph(char c)
{
    u32 index = (u32)(u8)c - FIRST_GLYPH;
    return &sGlyphs[index < GLYPH_COUNT ? index : '?' - FIRST_GLYPH];
}

static canvas_t getGlyphCanvas(const menu_glyph_t* glyph)
{
    canvas_t canvas = { GLYPH_TILE + glyph->cell * 2, glyph->columns - 1, glyph->columns };
    return canvas;
}

/// @brief Creates the tiles of the glyphs.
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

/// @brief Draws a character over other pixels, with the colors from firstColor on for its three levels.
static void drawGlyph(const canvas_t* canvas, u32 x, char c, u32 firstColor)
{
    const menu_glyph_t* glyph = menuTiles_getGlyph(c);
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

/// @brief Creates the tiles of the header, the bottom of the card, without the memory row, and the edges of the card.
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

/// @brief Creates the tiles of the buttons: a button with its label and a darker edge below it.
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

/// @brief Draws a box, or the part of it that the tiles show, like the frame of the time.
/// @param x The position of the first column in the box.
/// @param columns The number of columns to draw.
static void drawBox(const canvas_t* canvas, u32 x, u32 columns, u32 width)
{
    for (u32 y = 0; y < CLOCK_FRAME_HEIGHT; y++)
    {
        for (u32 i = 0; i < columns; i++)
        {
            int boxX = x + i;
            u32 border = getRoundLevel(boxX, y, width, CLOCK_FRAME_HEIGHT, CLOCK_RADIUS);
            u32 inside = getRoundLevel(boxX - 1, (int)y - 1, width - 2, CLOCK_FRAME_HEIGHT - 2, CLOCK_RADIUS - 1);
            if (inside != 0)
                setPixel(canvas, i, y, CLOCK_INSIDE + inside - 1);
            else if (border != 0)
                setPixel(canvas, i, y, CLOCK_BORDER + border - 1);
        }
    }
}

/// @brief Creates the other tiles of the menu.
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

    const canvas_t clock = { CLOCK_FRAME_TILE, 2, 3 };
    drawBox(&clock, 0, 32, SCREEN_WIDTH);
    const canvas_t boxMiddle = { BOX_MIDDLE_TILE, 2, 3 };
    drawBox(&boxMiddle, 32, 32, SCREEN_WIDTH);
    const canvas_t smallBox = { SMALL_BOX_TILE, 1, 2 };
    drawBox(&smallBox, 0, 16, SCREEN_WIDTH);

    for (u32 digit = 0; digit < 10; digit++)
    {
        const canvas_t canvas = { LARGE_DIGIT_TILE + digit * 2, 0, 1 };
        for (u32 y = 0; y < LARGE_DIGIT_HEIGHT; y++)
        {
            *getTileRow(&canvas, 0, MENU_TITLE_CAPITAL_Y + y) =
                expandRow(sLargeDigitRows[digit * LARGE_DIGIT_HEIGHT + y]);
        }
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

/// @brief Draws the upper left part of the frame of an icon.
static void drawIconFrame(void)
{
    const canvas_t canvas = { ICON_FRAME_TILE, 2, 4 };
    for (u32 y = 0; y < 32; y++)
    {
        for (u32 x = 0; x < 32; x++)
        {
            int insideX = (int)x - ICON_BORDER_OFFSET;
            int insideY = (int)y - ICON_BORDER_OFFSET;
            u32 corner = getRoundLevel(x, y, SCREEN_WIDTH, SCREEN_WIDTH, ICON_CORNER_RADIUS);
            u32 hole = getRoundLevel((int)x - ICON_CORNER_WIDTH, (int)y - ICON_CORNER_WIDTH, SCREEN_WIDTH, SCREEN_WIDTH,
                ICON_CORNER_RADIUS - ICON_CORNER_WIDTH);
            u32 border = getRoundLevel(insideX, insideY, SCREEN_WIDTH, SCREEN_WIDTH, ICON_BORDER_RADIUS);
            u32 inside = getRoundLevel(insideX - 1, insideY - 1, SCREEN_WIDTH, SCREEN_WIDTH, ICON_BORDER_RADIUS - 1);
            if (inside != 0)
                setPixel(&canvas, x, y, ICON_INSIDE + inside - 1);
            else if (border != 0)
                setPixel(&canvas, x, y, ICON_BORDER + border - 1);
            else if (corner > hole && x < ICON_CORNER_LENGTH && y < ICON_CORNER_LENGTH)
                setPixel(&canvas, x, y, ICON_CORNER + corner - hole - 1);
        }
    }
}

static void clearTiles(u32 first, u32 end)
{
    for (u32 i = first * 8; i < end * 8; i++)
        VRAM_SUB_OBJ[i] = 0;
}

void menuTiles_upload(void)
{
    clearTiles(0, MENU_TILE_COUNT);
    uploadGlyphs();
    uploadFrame();
    uploadKeys();
    uploadShapes();
}

u32 menuTiles_setTitle(u32 title)
{
    const u32 columns = sTitleColumns[title];
    if (sTitle == title + 1)
        return columns;
    sTitle = title + 1;
    const canvas_t canvas = { TITLE_TILE, 2, 3 };
    const u16* rows = sTitleRows;
    for (u32 i = 0; i < title; i++)
        rows += sTitleColumns[i] * 16;
    for (u32 y = 0; y < 16; y++)
    {
        for (u32 column = 0; column < TITLE_TILE_COUNT / 2; column++)
            *getTileRow(&canvas, column, y) = column < columns ? expandRow(*rows++) : 0;
    }
    return columns;
}

void menuTiles_showMemoryRow(bool visible)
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

void menuTiles_setGaugeEnd(u32 pixels)
{
    u32 full = (1u << (pixels * 4)) - 1;
    u32 row = (GAUGE_FULL * 0x11111111u & full) | (GAUGE_EMPTY * 0x11111111u & ~full);
    for (u32 y = 0; y < GAUGE_HEIGHT; y++)
        VRAM_SUB_OBJ[(GAUGE_TILE + 4) * 8 + y] = row;
}

u32 menuTiles_getKeyTile(u32 key)
{
    return sKeyTiles[key];
}

u32 menuTiles_getKeyWidth(u32 key)
{
    return sKeys[key].width;
}

// ---- Colors ----

/// @brief Returns the color that is the given number of steps away from a color (0xRRGGBB) on the way to another color.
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

/// @brief Sets three colors of a palette: the levels between a background and a color.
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

/// @brief Sets the colors on the selection bar.
static void setBarPalettes(void)
{
    for (u32 i = PALETTE_BAR_WHITE; i < TEXT_PALETTE_COUNT; i++)
        setLevels(i, 1, sTextColors[i][0], sTextColors[i][1]);
    setLevels(PALETTE_BAR_WHITE, CHECK_DISC, RGB_ACCENT, RGB_GREEN);
    setLevels(PALETTE_BAR_WHITE, CHECK_MARK, RGB_GREEN, RGB_WHITE);
}

/// @brief Sets the colors of the icons and of their frames, in the palettes of the selection bar.
static void setIconPalettes(void)
{
    for (u32 i = 0; i < MENU_ICON_COLORS; i++)
    {
        PALETTE_OBJ_SUB[PALETTE_ICON * 16 + 1 + i] = sIconColors[i];
        PALETTE_OBJ_SUB[PALETTE_ICON_DISABLED * 16 + 1 + i] = sIconDisabledColors[i];
    }
    setLevels(PALETTE_ICON_FRAME, ICON_CORNER, RGB_CARD, RGB_CARD);
    setLevels(PALETTE_ICON_FRAME, ICON_BORDER, RGB_CARD, RGB_BUTTON_BORDER);
    setLevels(PALETTE_ICON_FRAME, ICON_INSIDE, RGB_BUTTON_BORDER, RGB_ICON_BACKGROUND);
    setLevels(PALETTE_ICON_FRAME_SELECTED, ICON_CORNER, RGB_CARD, RGB_CYAN);
    setLevels(PALETTE_ICON_FRAME_SELECTED, ICON_BORDER, RGB_CARD, RGB_SELECTED_BORDER);
    setLevels(PALETTE_ICON_FRAME_SELECTED, ICON_INSIDE, RGB_SELECTED_BORDER, RGB_ICON_BACKGROUND);
}

u32 menuTiles_getIconTile(u32 icon)
{
    if (icon < ICON_FIRST_COUNT)
        return ICON_FIRST_TILE + icon * ICON_TILE_COUNT;
    return ICON_LAST_TILE + (icon - ICON_FIRST_COUNT) * ICON_TILE_COUNT;
}

bool menuTiles_areIconsVisible(void)
{
    return sIconsVisible;
}

void menuTiles_showIcons(bool visible)
{
    sIconsVisible = visible;
    clearTiles(BAR_TILE, KEY_TILE);
    clearTiles(ICON_FIRST_TILE, CLOCK_FRAME_TILE);
    clearTiles(ICON_LAST_TILE, GLYPH_TILE);
    if (!visible)
    {
        setBarPalettes();
        uploadKeys();
        uploadShapes();
        return;
    }
    setIconPalettes();
    drawIconFrame();
    const u32* rows = sIconRows;
    for (u32 icon = 0; icon < MENU_ICON_COUNT; icon++)
    {
        const canvas_t canvas = { menuTiles_getIconTile(icon), 2, 4 };
        for (u32 y = 0; y < 32; y++)
        {
            for (u32 column = 0; column < 4; column++)
                *getTileRow(&canvas, column, y) = *rows++;
        }
    }
}

void menuTiles_setPalettes(void)
{
    for (u32 i = 0; i < PALETTE_BAR_WHITE; i++)
        setLevels(i, 1, sTextColors[i][0], sTextColors[i][1]);
    setBarPalettes();

    setLevels(COLOR_WHITE, CHECK_DISC, RGB_CARD, RGB_GREEN);
    setLevels(COLOR_WHITE, CHECK_MARK, RGB_GREEN, RGB_WHITE);
    setLevels(COLOR_DIM, KEY_EDGE, RGB_CARD, RGB_KEY_EDGE);
    setLevels(COLOR_DIM, KEY_FACE, RGB_CARD, RGB_KEY);
    setLevels(COLOR_DIM, KEY_LABEL, RGB_KEY, RGB_KEY_TEXT);
    setLevels(COLOR_HEADER_TEXT, CLOCK_BORDER, RGB_HEADER, RGB_CLOCK_BORDER);
    setLevels(COLOR_HEADER_TEXT, CLOCK_INSIDE, RGB_CLOCK_BORDER, RGB_CARD);
    static const u32 sBoxColors[][2] =
    {
        { RGB_CARD_BORDER, RGB_CARD }, { RGB_BUTTON_BORDER, RGB_HEADER }, { RGB_SELECTED_BORDER, RGB_ACCENT }
    };
    static const u8 sBoxPalettes[] = { BOX_PALETTE_FIELD, BOX_PALETTE_BUTTON, BOX_PALETTE_SELECTED };
    for (u32 i = 0; i < sizeof(sBoxPalettes); i++)
    {
        setLevels(sBoxPalettes[i], CLOCK_BORDER, RGB_CARD, sBoxColors[i][0]);
        setLevels(sBoxPalettes[i], CLOCK_INSIDE, sBoxColors[i][0], sBoxColors[i][1]);
    }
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

u16 menuTiles_getColor(u32 rgb)
{
    return mix(rgb, rgb, 0, 1);
}
