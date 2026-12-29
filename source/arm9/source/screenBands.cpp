#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "widgets.h"
#include "statusState.h"
#include "screenBands.h"

/// @brief The commit of the build, passed by Build.bat (a '+' at the end means uncommitted changes).
#ifndef PARASITE_COMMIT
#define PARASITE_COMMIT         "unknown"
#endif

#define HEADER_TITLE_Y          8
#define BUTTON_Y                (HEADER_TEXT_Y - 5)
#define BUTTON_HEIGHT           19
#define BUTTON_RADIUS           7
#define BUTTON_GAP              4 // between the button of the console and the text
#define BUTTON_PADDING          6
#define CLOCK_HEIGHT            16 // of the frame around the time
#define CLOCK_PADDING           6
#define CLOCK_RADIUS            6
#define FOOTER_TEXT_Y           (FOOTER_Y + 6)

void screenBands_drawHeader(ui_canvas_t canvas, const char* title)
{
    ui_fillGradient(canvas, 0, 0, SCREEN_WIDTH, HEADER_HEIGHT - 1, RGB_HEADER_TOP, RGB_HEADER_BOTTOM);
    ui_fillRect(canvas, 0, HEADER_HEIGHT - 1, SCREEN_WIDTH, 1, ui_color(RGB_CYAN));
    ui_drawText(canvas, BAND_MARGIN, HEADER_TITLE_Y, title, gFontLarge, ui_color(RGB_WHITE));
}

void screenBands_drawHeaderText(ui_canvas_t canvas, const char* text, u32 rgb)
{
    ui_drawSmallRight(canvas, SCREEN_WIDTH - BAND_MARGIN, HEADER_TEXT_Y, text, rgb);
}

/// @brief Draws two digits, each in the middle of a place with the width of the widest digit. Returns the end of the
///        second place.
static u32 drawClockDigits(ui_canvas_t canvas, u32 x, const char* digits)
{
    const u32 width = ui_getTextWidth("0", gFontSmall);
    for (; *digits != 0; digits++, x += width)
    {
        const char digit[] = { *digits, 0 };
        ui_drawSmall(canvas, x + (width - ui_getTextWidth(digit, gFontSmall) + 1) / 2, HEADER_TEXT_Y, digit, RGB_WHITE);
    }
    return x;
}

u32 screenBands_drawHeaderClock(ui_canvas_t canvas, u32 time)
{
    clock_digits_t hour, minute;
    clock_formatTime(time, hour, minute);
    const u32 textWidth = ui_getTextWidth("00:00", gFontSmall);
    const u32 left = SCREEN_WIDTH - BAND_MARGIN - CLOCK_PADDING - textWidth;
    const u32 frameLeft = left - CLOCK_PADDING;
    const u32 frameWidth = textWidth + 2 * CLOCK_PADDING;
    const u32 frameTop = HEADER_TEXT_Y - (CLOCK_HEIGHT - gFontSmall->capitalHeight) / 2;
    ui_fillRound(canvas, frameLeft, frameTop, frameWidth, CLOCK_HEIGHT, CLOCK_RADIUS, ui_color(RGB_CARD_BORDER));
    ui_fillRound(canvas, frameLeft + 1, frameTop + 1, frameWidth - 2, CLOCK_HEIGHT - 2, CLOCK_RADIUS - 1,
        ui_color(RGB_WELL));
    const u32 x = drawClockDigits(canvas, left, hour);
    drawClockDigits(canvas, ui_drawSmall(canvas, x, HEADER_TEXT_Y, ":", RGB_WHITE), minute);
    return frameLeft;
}

void screenBands_drawHeaderButton(const char* key, const char* text, TouchAction action, bool pressed, bool selected,
    bool atLeft)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 textOffset = ui_getKeyWidth(key) + BUTTON_GAP;
    const u32 contentWidth = textOffset + ui_getTextWidth(text, gFontSmall);
    const u32 keyX = atLeft ? BAND_MARGIN : SCREEN_WIDTH - BAND_MARGIN - contentWidth;
    const u32 left = keyX - BUTTON_PADDING;
    const u32 width = contentWidth + 2 * BUTTON_PADDING;
    if (pressed)
        ui_drawPressed(canvas, left, BUTTON_Y, width, BUTTON_HEIGHT, BUTTON_RADIUS);
    else if (selected)
    {
        ui_fillRound(canvas, left, BUTTON_Y, width, BUTTON_HEIGHT, BUTTON_RADIUS, ui_color(RGB_CYAN));
        ui_fillRound(canvas, left + 1, BUTTON_Y + 1, width - 2, BUTTON_HEIGHT - 2, BUTTON_RADIUS - 1,
            ui_color(RGB_CARD_SELECTED));
    }
    ui_drawKey(canvas, keyX, HEADER_TEXT_Y, key, pressed);
    ui_drawSmall(canvas, keyX + textOffset, HEADER_TEXT_Y, text, RGB_WHITE);
    gTouchAreas.Add(atLeft ? 0 : left - BUTTON_PADDING, 0, atLeft ? left + width + BUTTON_PADDING : SCREEN_WIDTH,
        CONTENT_Y, action);
}

void screenBands_drawFooter()
{
    const ui_canvas_t canvas = gBottomCanvas;
    ui_fillRect(canvas, 0, FOOTER_Y, SCREEN_WIDTH, 1, ui_color(RGB_CARD_BORDER));
    ui_fillRect(canvas, 0, FOOTER_Y + 1, SCREEN_WIDTH, SCREEN_HEIGHT - FOOTER_Y - 1, ui_color(RGB_CARD));
    const u32 commitX = ui_drawSmall(canvas, BAND_MARGIN, FOOTER_TEXT_Y, "Commit ", RGB_DIM);
    ui_drawSmall(canvas, commitX, FOOTER_TEXT_Y, PARASITE_COMMIT, RGB_WHITE);
    const u32 right = SCREEN_WIDTH - BAND_MARGIN;
    ui_drawSmallRight(canvas, right, FOOTER_TEXT_Y, PARASITE_VERSION, RGB_WHITE);
    ui_drawSmallRight(canvas, right - ui_getTextWidth(PARASITE_VERSION, gFontSmall), FOOTER_TEXT_Y, "Version ",
        RGB_DIM);
}
