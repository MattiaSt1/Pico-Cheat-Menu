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
#define FOOTER_Y                173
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

void screenBands_drawHeaderButton(const char* key, const char* text, TouchAction action, bool pressed, bool selected)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 textX = SCREEN_WIDTH - BAND_MARGIN - ui_getTextWidth(text, gFontSmall);
    const u32 keyX = textX - BUTTON_GAP - ui_getKeyWidth(key);
    const u32 left = keyX - BUTTON_PADDING;
    const u32 width = SCREEN_WIDTH - BAND_MARGIN + BUTTON_PADDING - left;
    if (pressed)
        ui_drawPressed(canvas, left, BUTTON_Y, width, BUTTON_HEIGHT, BUTTON_RADIUS);
    else if (selected)
    {
        ui_fillRound(canvas, left, BUTTON_Y, width, BUTTON_HEIGHT, BUTTON_RADIUS, ui_color(RGB_CYAN));
        ui_fillRound(canvas, left + 1, BUTTON_Y + 1, width - 2, BUTTON_HEIGHT - 2, BUTTON_RADIUS - 1,
            ui_color(RGB_CARD_SELECTED));
    }
    ui_drawKey(canvas, keyX, HEADER_TEXT_Y, key, pressed);
    ui_drawSmall(canvas, textX, HEADER_TEXT_Y, text, RGB_WHITE);
    gTouchAreas.Add(left - BUTTON_PADDING, 0, SCREEN_WIDTH, CONTENT_Y, action);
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
