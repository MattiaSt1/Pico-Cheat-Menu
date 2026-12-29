#pragma once
#include <nds/ndstypes.h>

// Drawing for the status screen: rectangles, rounded panels, gradients and antialiased text.
//
// Both screens are drawn in main memory as bitmaps with one byte per pixel, and then copied to VRAM. The bytes are
// colors of a palette that both screens share. Colors are added to the palette when they are first used, including the
// colors in between of antialiased edges.

#define SCREEN_WIDTH            256
#define SCREEN_HEIGHT           192

/// @brief A bitmap of a screen, in the memory at \see PARASITE_SCREEN_BUFFERS_ADDRESS.
typedef u8* ui_canvas_t;

/// @brief A character of a font. The position of its pixels is relative to the pen and the top of the capital letters.
typedef struct
{
    u16 dataOffset;
    u8 width;
    u8 height;
    s8 left;
    s8 top;
    u8 advance;
} ui_glyph_t;

/// @brief A font with the characters from 0x20 on, up to 0xFF (Latin-1).
typedef struct
{
    const u8* data;
    const ui_glyph_t* glyphs;
    u32 capitalHeight;
} ui_font_t;

// The symbols of the fonts.
#define UI_SYMBOL_UP            "\x80"
#define UI_SYMBOL_DOWN          "\x81"
#define UI_SYMBOL_LEFT          "\x82"
#define UI_SYMBOL_RIGHT         "\x83"
#define UI_SYMBOL_CHECK         "\x84"
#define UI_SYMBOL_CROSS         "\x85"
#define UI_SYMBOL_GEAR          "\x86"

extern const ui_font_t* const gFontSmall;
extern const ui_font_t* const gFontLarge;
/// @brief The font of the game code and of the signature. It only has the characters A-Z, 0-9 and those of the
///        signature.
extern const ui_font_t* const gFontTiny;

/// @brief The canvases of the top and the bottom screen.
extern const ui_canvas_t gTopCanvas;
extern const ui_canvas_t gBottomCanvas;

/// @brief Copies the canvases, which must have been drawn, to the screens and turns both screens on. The top screen
///        takes VRAM B, the bottom screen VRAM H and I.
void ui_showScreens();

/// @brief Turns the bottom screen off and releases its VRAM. The top screen stays until VRAM B is cleared.
void ui_hideBottomScreen();

/// @brief Copies the rows [\p top, \p bottom) of a canvas to its screen.
void ui_present(ui_canvas_t canvas, u32 top = 0, u32 bottom = SCREEN_HEIGHT);

/// @brief Returns the palette index of a 15-bit color as used by the hardware.
u32 ui_addColor(u32 bgr555);

/// @brief Returns the palette index of a color (0xRRGGBB).
u32 ui_color(u32 rgb);

/// @brief Fills a rectangle.
void ui_fillRect(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 color);

/// @brief Fills a rectangle with a vertical gradient between two colors (0xRRGGBB), dithered to hide the steps.
void ui_fillGradient(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 topRgb, u32 bottomRgb);

/// @brief Fills a rectangle with round corners. Only the columns left of \p clipRight are drawn.
/// @param radius The radius of the corners, at most 9.
void ui_fillRound(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 radius, u32 color,
    u32 clipRight = SCREEN_WIDTH);

/// @brief Draws text with the top of the capital letters at \p y. Text that would go past \p right ends with "...".
///        Returns the x position after the text.
u32 ui_drawText(ui_canvas_t canvas, u32 x, u32 y, const char* text, const ui_font_t* font, u32 color,
    u32 right = SCREEN_WIDTH);

/// @brief Returns the width of the text in pixels.
u32 ui_getTextWidth(const char* text, const ui_font_t* font);

/// @brief Returns the middle between the first and the last visible pixel of the text, in sixths of a pixel from where
///        the text starts. The space that the font leaves around the characters does not count.
u32 ui_getTextMiddle(const char* text, const ui_font_t* font);

/// @brief Draws the icon of a game: 32x32 pixels in tiles of 8x8 pixels with 4 bits. Color 0 is transparent.
void ui_drawIcon(ui_canvas_t canvas, u32 x, u32 y, const u32* tiles, const u16* palette);

/// @brief Draws an icon like \see ui_drawIcon, but directly on the top screen instead of its canvas. The colors of the
///        icon do not take room in the palette, and the transparent pixels get the color \p backgroundRgb.
void ui_presentIcon(u32 x, u32 y, const u32* tiles, const u16* palette, bool mirrorX, bool mirrorY,
    u32 backgroundRgb);
