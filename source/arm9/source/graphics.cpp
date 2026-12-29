#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "uiStyle.h"
#include "graphics.h"
#include "uiFont.h"

#define REG_DISPCNT             (*(vu32*)0x04000000)
#define REG_MASTER_BRIGHT       (*(vu16*)0x0400006C)
#define REG_VRAMCNT_B           (*(vu8*)0x04000241)
#define REG_VRAMCNT_H           (*(vu8*)0x04000248)
#define REG_VRAMCNT_I           (*(vu8*)0x04000249)
#define REG_POWCNT              (*(vu16*)0x04000304)
#define REG_DISPCNT_SUB         (*(vu32*)0x04001000)
#define REG_BG3CNT_SUB          (*(vu16*)0x0400100E)
#define REG_BG3PA_SUB           (*(vu16*)0x04001030)
#define REG_BG3PB_SUB           (*(vu16*)0x04001032)
#define REG_BG3PC_SUB           (*(vu16*)0x04001034)
#define REG_BG3PD_SUB           (*(vu16*)0x04001036)
#define REG_BG3X_SUB            (*(vu32*)0x04001038)
#define REG_BG3Y_SUB            (*(vu32*)0x0400103C)
#define REG_BLDCNT_SUB          (*(vu16*)0x04001050)
#define REG_MASTER_BRIGHT_SUB   (*(vu16*)0x0400106C)
#define PALETTE_BG_SUB          ((vu16*)0x05000400)

#define VRAMCNT_DISABLED        0
#define VRAMCNT_B_LCDC          0x80
#define VRAMCNT_HI_BG_SUB       0x81 // VRAM H at 0x06200000 and VRAM I at 0x06208000, 48 KB together
#define DISPCNT_VRAM_B_DISPLAY  ((2 << 16) | (1 << 18)) // VRAM display mode, showing VRAM B
#define DISPCNT_BACKDROP_ONLY   (1 << 16) // normal display mode without layers
#define DISPCNT_BG3_BITMAP      ((1 << 16) | (1 << 11) | 5) // normal display mode with only BG3, in BG mode 5
#define BGCNT_BITMAP_256        ((1 << 14) | (1 << 7)) // 256x256 pixels with 256 colors, at the start of the BG VRAM
#define POWCNT_LCD              (1 << 0)
#define POWCNT_2D_MAIN          (1 << 1)
#define POWCNT_2D_SUB           (1 << 9)
#define POWCNT_MAIN_ON_TOP      (1 << 15)

// VRAM B in LCDC mode, a 256x192 bitmap with 16-bit pixels.
#define TOP_FRAMEBUFFER         ((vu16*)0x06820000)
#define BOTTOM_FRAMEBUFFER      ((vu32*)0x06200000)

#define BLEND_CACHE_SIZE        128
#define COLOR_CACHE_SIZE        128
#define MAXIMUM_RADIUS          9

const ui_font_t* const gFontSmall = &sFontSmall;
const ui_font_t* const gFontLarge = &sFontLarge;
const ui_font_t* const gFontTiny = &sFontTiny;
const ui_canvas_t gTopCanvas = (ui_canvas_t)PARASITE_SCREEN_BUFFERS_ADDRESS;
const ui_canvas_t gBottomCanvas = (ui_canvas_t)PARASITE_SCREEN_BUFFERS_ADDRESS + SCREEN_WIDTH * SCREEN_HEIGHT;

// The variables are in VRAM, which ignores 8-bit writes, so they are all words or halfwords.
static u16 sPalette[256];
static u32 sPaletteCount;
/// @brief Whether the bottom screen shows its canvas, so that new colors are added to its palette right away.
static u32 sBottomScreenOn;
/// @brief The palette indices of blended colors: the key has the two colors, the value the two steps between them.
static u32 sBlendKeys[BLEND_CACHE_SIZE];
static u32 sBlendValues[BLEND_CACHE_SIZE];

/// @brief The palette indices of colors that were used: the color in the upper halfword, then 0x100 | the index.
static u32 sColorCache[COLOR_CACHE_SIZE];
/// @brief The levels of the pixels in the rows of round corners, with two bits per pixel, or 0 if not known yet.
static u32 sCornerLevels[MAXIMUM_RADIUS + 1][MAXIMUM_RADIUS];

void ui_showScreens()
{
    REG_DISPCNT_SUB = DISPCNT_BACKDROP_ONLY;
    REG_VRAMCNT_B = VRAMCNT_B_LCDC;
    REG_VRAMCNT_H = VRAMCNT_HI_BG_SUB;
    REG_VRAMCNT_I = VRAMCNT_HI_BG_SUB;
    REG_POWCNT = POWCNT_LCD | POWCNT_2D_MAIN | POWCNT_2D_SUB | POWCNT_MAIN_ON_TOP;
    for (u32 i = 0; i < sPaletteCount; i++)
        PALETTE_BG_SUB[i] = sPalette[i];
    sBottomScreenOn = true;
    ui_present(gTopCanvas);
    ui_present(gBottomCanvas);
    REG_BG3CNT_SUB = BGCNT_BITMAP_256;
    REG_BG3PA_SUB = 0x100;
    REG_BG3PB_SUB = 0;
    REG_BG3PC_SUB = 0;
    REG_BG3PD_SUB = 0x100;
    REG_BG3X_SUB = 0;
    REG_BG3Y_SUB = 0;
    REG_BLDCNT_SUB = 0;
    REG_MASTER_BRIGHT = 0;
    REG_MASTER_BRIGHT_SUB = 0;
    REG_DISPCNT = DISPCNT_VRAM_B_DISPLAY;
    REG_DISPCNT_SUB = DISPCNT_BG3_BITMAP;
}

void ui_hideBottomScreen()
{
    sBottomScreenOn = false;
    REG_DISPCNT_SUB = DISPCNT_BACKDROP_ONLY;
    PALETTE_BG_SUB[0] = 0;
    REG_BG3CNT_SUB = 0;
    REG_VRAMCNT_H = VRAMCNT_DISABLED;
    REG_VRAMCNT_I = VRAMCNT_DISABLED;
}

void ui_present(ui_canvas_t canvas, u32 top, u32 bottom)
{
    auto source = (const u32*)(canvas + top * SCREEN_WIDTH);
    u32 words = (bottom - top) * (SCREEN_WIDTH / 4);
    if (canvas == gBottomCanvas)
    {
        vu32* destination = BOTTOM_FRAMEBUFFER + top * (SCREEN_WIDTH / 4);
        while (words--)
            *destination++ = *source++;
        return;
    }
    vu16* destination = TOP_FRAMEBUFFER + top * SCREEN_WIDTH;
    while (words--)
    {
        u32 pixels = *source++;
        destination[0] = sPalette[pixels & 0xFF];
        destination[1] = sPalette[(pixels >> 8) & 0xFF];
        destination[2] = sPalette[(pixels >> 16) & 0xFF];
        destination[3] = sPalette[pixels >> 24];
        destination += 4;
    }
}

/// @brief Returns the index of a color in the palette. A new color is added to it.
static u32 findColor(u32 bgr555)
{
    for (u32 i = 0; i < sPaletteCount; i++)
    {
        if (sPalette[i] == bgr555)
            return i;
    }
    if (sPaletteCount == 256)
    {
        // The palette is full: use the closest color.
        u32 best = 0;
        u32 bestDistance = ~0u;
        for (u32 i = 0; i < 256; i++)
        {
            u32 distance = 0;
            for (u32 shift = 0; shift < 15; shift += 5)
            {
                int difference = (int)((sPalette[i] >> shift) & 31) - (int)((bgr555 >> shift) & 31);
                distance += difference * difference;
            }
            if (distance < bestDistance)
            {
                bestDistance = distance;
                best = i;
            }
        }
        return best;
    }
    sPalette[sPaletteCount] = bgr555;
    if (sBottomScreenOn)
        PALETTE_BG_SUB[sPaletteCount] = bgr555;
    return sPaletteCount++;
}

u32 ui_addColor(u32 bgr555)
{
    bgr555 &= 0x7FFF;
    u32& entry = sColorCache[(bgr555 ^ (bgr555 >> 7)) % COLOR_CACHE_SIZE];
    if (entry >> 8 != (bgr555 << 8 | 1))
        entry = bgr555 << 16 | 0x100 | findColor(bgr555);
    return entry & 0xFF;
}

u32 ui_color(u32 rgb)
{
    return ui_addColor(((rgb >> 19) & 31) | (((rgb >> 11) & 31) << 5) | (((rgb >> 3) & 31) << 10));
}

/// @brief Returns the color between \p background (level 0) and \p color (level 3).
static u32 blend(u32 color, u32 background, u32 level)
{
    if (level == 0 || color == background)
        return background;
    if (level == 3)
        return color;
    u32 key = 0x10000 | (color << 8) | background;
    u32 slot = (color * 31 + background) % BLEND_CACHE_SIZE;
    if (sBlendKeys[slot] != key)
    {
        u32 from = sPalette[background];
        u32 to = sPalette[color];
        u32 steps[2] = { 0, 0 };
        for (u32 shift = 0; shift < 15; shift += 5)
        {
            u32 a = (from >> shift) & 31;
            u32 b = (to >> shift) & 31;
            steps[0] |= ((2 * a + b + 1) / 3) << shift;
            steps[1] |= ((a + 2 * b + 1) / 3) << shift;
        }
        sBlendValues[slot] = ui_addColor(steps[0]) | (ui_addColor(steps[1]) << 8);
        sBlendKeys[slot] = key;
    }
    return level == 1 ? sBlendValues[slot] & 0xFF : sBlendValues[slot] >> 8;
}

/// @brief Fills pixels of a row with a pattern of four pixels, which starts at a multiple of four.
static void fillSpan(u8* row, u32 x, u32 end, u32 pattern)
{
    while (x < end && (x & 3))
    {
        row[x] = pattern >> ((x & 3) * 8);
        x++;
    }
    for (; x + 4 <= end; x += 4)
        *(u32*)(row + x) = pattern;
    for (; x < end; x++)
        row[x] = pattern >> ((x & 3) * 8);
}

void ui_fillRect(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 color)
{
    u8* row = canvas + y * SCREEN_WIDTH;
    for (u32 i = 0; i < height; i++, row += SCREEN_WIDTH)
        fillSpan(row, x, x + width, color * 0x01010101);
}

void ui_fillGradient(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 topRgb, u32 bottomRgb)
{
    // An ordered dither pattern, in sixteenths.
    static const u8 sDither[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    u8* row = canvas + y * SCREEN_WIDTH;
    for (u32 i = 0; i < height; i++, row += SCREEN_WIDTH)
    {
        u32 values[3]; // in sixteenths of a 5-bit step
        for (u32 channel = 0; channel < 3; channel++)
        {
            u32 from = (topRgb >> (16 - channel * 8)) & 0xFF;
            u32 to = (bottomRgb >> (16 - channel * 8)) & 0xFF;
            values[channel] = (from * (height - 1 - i) + to * i) * 2 / (height - 1);
        }
        u32 pattern = 0;
        for (u32 column = 0; column < 4; column++)
        {
            u32 bgr555 = 0;
            for (u32 channel = 0; channel < 3; channel++)
            {
                u32 value = (values[channel] + sDither[(y + i) & 3][column]) >> 4;
                bgr555 |= (value > 31 ? 31 : value) << (channel * 5);
            }
            pattern |= ui_addColor(bgr555) << (column * 8);
        }
        fillSpan(row, x, x + width, pattern);
    }
}

/// @brief Returns the levels (\see uiStyle_getCornerLevel) of the pixels in a row of a round corner, from the first one
///        in the lowest bits.
static u32 getCornerLevels(u32 row, u32 radius)
{
    u32& levels = sCornerLevels[radius][row];
    if (levels == 0)
    {
        u32 newLevels = 0;
        for (u32 x = 0; x < radius; x++)
            newLevels |= uiStyle_getCornerLevel(x, row, radius) << (2 * x);
        levels = newLevels;
    }
    return levels;
}

void ui_fillRound(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 radius, u32 color, u32 clipRight)
{
    u32 right = x + width;
    for (u32 i = 0; i < height; i++)
    {
        u8* row = canvas + (y + i) * SCREEN_WIDTH;
        u32 edge = i < radius ? i : (height - 1 - i < radius ? height - 1 - i : radius);
        u32 inset = 0;
        if (edge < radius)
        {
            for (u32 levels = getCornerLevels(edge, radius); inset < radius; inset++, levels >>= 2)
            {
                u32 level = levels & 3;
                if (level == 3)
                    break; // the rest of the row is inside
                if (x + inset < clipRight)
                    row[x + inset] = blend(color, row[x + inset], level);
                if (right - 1 - inset < clipRight)
                    row[right - 1 - inset] = blend(color, row[right - 1 - inset], level);
            }
        }
        u32 end = right - inset;
        fillSpan(row, x + inset, end < clipRight ? end : clipRight, color * 0x01010101);
    }
}

static const ui_glyph_t* getGlyph(char c, const ui_font_t* font)
{
    return &font->glyphs[(u8)c < 0x20 ? 0 : (u8)c - 0x20];
}

static void drawGlyph(ui_canvas_t canvas, u32 x, u32 y, const ui_glyph_t* glyph, const ui_font_t* font, u32 color)
{
    const u8* data = font->data + glyph->dataOffset;
    int left = (int)x + glyph->left;
    int top = (int)y + glyph->top;
    for (int i = 0; i < glyph->height; i++)
    {
        for (int j = 0; j < glyph->width; j++)
        {
            u32 level = (data[j >> 2] >> ((j & 3) * 2)) & 3;
            if (level && left + j >= 0 && left + j < SCREEN_WIDTH && top + i >= 0 && top + i < SCREEN_HEIGHT)
            {
                u8* pixel = canvas + (top + i) * SCREEN_WIDTH + left + j;
                *pixel = blend(color, *pixel, level);
            }
        }
        data += (glyph->width + 3) >> 2;
    }
}

u32 ui_getTextWidth(const char* text, const ui_font_t* font)
{
    u32 width = 0;
    for (; *text != 0; text++)
        width += getGlyph(*text, font)->advance;
    return width;
}

/// @brief Returns the highest level (0-3) of the pixels in a column of a character.
static u32 getColumnLevel(const ui_glyph_t* glyph, const ui_font_t* font, u32 column)
{
    const u8* data = font->data + glyph->dataOffset + (column >> 2);
    u32 highest = 0;
    for (u32 i = 0; i < glyph->height; i++, data += (glyph->width + 3) >> 2)
    {
        u32 level = (*data >> ((column & 3) * 2)) & 3;
        if (level > highest)
            highest = level;
    }
    return highest;
}

u32 ui_getTextMiddle(const char* text, const ui_font_t* font)
{
    // The first and the last column of the text are only partly covered: both ends are in thirds of a pixel.
    auto glyph = getGlyph(*text, font);
    int left = (glyph->left + 1) * 3 - (int)getColumnLevel(glyph, font, 0);
    int x = 0;
    for (; text[1] != 0; text++)
        x += getGlyph(*text, font)->advance;
    glyph = getGlyph(*text, font);
    int right = (x + glyph->left + glyph->width - 1) * 3 + (int)getColumnLevel(glyph, font, glyph->width - 1);
    return left + right;
}

u32 ui_drawText(ui_canvas_t canvas, u32 x, u32 y, const char* text, const ui_font_t* font, u32 color, u32 right)
{
    bool cut = x + ui_getTextWidth(text, font) > right;
    if (cut)
        right -= ui_getTextWidth("...", font);
    for (; *text != 0; text++)
    {
        auto glyph = getGlyph(*text, font);
        if (cut && x + glyph->advance > right)
            break;
        drawGlyph(canvas, x, y, glyph, font, color);
        x += glyph->advance;
    }
    if (cut)
    {
        for (u32 i = 0; i < 3; i++)
        {
            drawGlyph(canvas, x, y, getGlyph('.', font), font, color);
            x += getGlyph('.', font)->advance;
        }
    }
    return x;
}

void ui_drawIcon(ui_canvas_t canvas, u32 x, u32 y, const u32* tiles, const u16* palette)
{
    u8 colors[16];
    for (u32 i = 1; i < 16; i++)
        colors[i] = ui_addColor(palette[i]);
    for (u32 i = 0; i < 32; i++)
    {
        u8* row = canvas + (y + i) * SCREEN_WIDTH + x;
        for (u32 tile = 0; tile < 4; tile++, row += 8)
        {
            u32 pixels = tiles[((i >> 3) * 4 + tile) * 8 + (i & 7)];
            for (u32 j = 0; j < 8; j++, pixels >>= 4)
            {
                if (pixels & 15)
                    row[j] = colors[pixels & 15];
            }
        }
    }
}

void ui_presentIcon(u32 x, u32 y, const u32* tiles, const u16* palette, bool mirrorX, bool mirrorY,
    u32 backgroundRgb)
{
    u16 colors[16];
    colors[0] = sPalette[ui_color(backgroundRgb)];
    for (u32 i = 1; i < 16; i++)
        colors[i] = palette[i] & 0x7FFF;
    vu16* destination = TOP_FRAMEBUFFER + y * SCREEN_WIDTH + x;
    for (u32 i = 0; i < 32; i++, destination += SCREEN_WIDTH)
    {
        u32 row = mirrorY ? 31 - i : i;
        for (u32 j = 0; j < 32; j++)
        {
            u32 column = mirrorX ? 31 - j : j;
            u32 pixels = tiles[((row >> 3) * 4 + (column >> 3)) * 8 + (row & 7)];
            destination[j] = colors[(pixels >> ((column & 7) * 4)) & 15];
        }
    }
}
