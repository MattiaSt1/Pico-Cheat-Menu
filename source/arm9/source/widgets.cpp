#include <nds/ndstypes.h>
#include <string.h>
#include "ParasiteDefinitions.h"
#include "widgets.h"

#define KEY_HEIGHT              14

u32 ui_drawSmall(ui_canvas_t canvas, u32 x, u32 y, const char* text, u32 rgb, u32 right)
{
    return ui_drawText(canvas, x, y, text, gFontSmall, ui_color(rgb), right);
}

void ui_drawSmallRight(ui_canvas_t canvas, u32 right, u32 y, const char* text, u32 rgb)
{
    ui_drawSmall(canvas, right - ui_getTextWidth(text, gFontSmall), y, text, rgb);
}

u32 ui_getCenteredX(u32 x, u32 width, const char* text, const ui_font_t* font)
{
    return (3 * (2 * x + width) - ui_getTextMiddle(text, font) + 3) / 6;
}

void ui_drawCentered(ui_canvas_t canvas, u32 y, const char* text, const ui_font_t* font, u32 rgb)
{
    u32 x = ui_getTextWidth(text, font) < CARD_WIDTH ? ui_getCenteredX(CARD_X, CARD_WIDTH, text, font) : CARD_X;
    ui_drawText(canvas, x, y, text, font, ui_color(rgb), CARD_X + CARD_WIDTH);
}

u32 ui_wrapText(char* text, u32 width, const char** lines, u32 maximumLines)
{
    u32 lineCount = 0;
    lines[lineCount++] = text;
    while (lineCount < maximumLines && ui_getTextWidth(text, gFontSmall) > width)
    {
        // The longest start of the text that fits, up to its last space.
        u32 length = 0;
        u32 lastSpace = 0;
        u32 lineWidth = 0;
        while (true)
        {
            const char c[2] = { text[length], 0 };
            lineWidth += ui_getTextWidth(c, gFontSmall);
            if (lineWidth > width)
                break;
            if (c[0] == ' ')
                lastSpace = length;
            length++;
        }
        if (lastSpace != 0)
        {
            text[lastSpace] = 0;
            text += lastSpace + 1;
        }
        else
        {
            memmove(text + length + 1, text + length, strlen(text + length) + 1);
            text[length] = 0;
            text += length + 1;
        }
        lines[lineCount++] = text;
    }
    return lineCount;
}

/// @brief Draws a round rectangle with a border of one pixel.
static void drawPanel(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 radius, u32 borderRgb, u32 rgb)
{
    ui_fillRound(canvas, x, y, width, height, radius, ui_color(borderRgb));
    ui_fillRound(canvas, x + 1, y + 1, width - 2, height - 2, radius - 1, ui_color(rgb));
}

void ui_drawPressed(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 radius)
{
    drawPanel(canvas, x, y, width, height, radius, RGB_CYAN, RGB_PRESSED);
}

void ui_drawFocus(ui_canvas_t canvas, u32 x, u32 y, u32 width, u32 height, u32 radius)
{
    ui_fillRound(canvas, x, y, width, height, radius, ui_color(RGB_WHITE));
    ui_fillRound(canvas, x + FOCUS_BORDER, y + FOCUS_BORDER, width - 2 * FOCUS_BORDER, height - 2 * FOCUS_BORDER,
        radius - FOCUS_BORDER, ui_color(RGB_CARD_SELECTED));
}

void ui_drawCard(ui_canvas_t canvas, u32 y, u32 height, bool pressed, bool selected)
{
    if (pressed)
        ui_drawPressed(canvas, CARD_X, y, CARD_WIDTH, height, CARD_RADIUS);
    else if (selected)
        ui_drawFocus(canvas, CARD_X, y, CARD_WIDTH, height, CARD_RADIUS);
    else
        drawPanel(canvas, CARD_X, y, CARD_WIDTH, height, CARD_RADIUS, RGB_CARD_BORDER, RGB_CARD);
}

u32 ui_getKeyWidth(const char* name)
{
    u32 width = name[1] == 0 ? KEY_HEIGHT : ui_getTextWidth(name, gFontSmall) + 8;
    // The name can only be drawn at a whole pixel. With this width, that is the middle of the button, up to a sixth of
    // a pixel.
    u32 rest = (3 * width - ui_getTextMiddle(name, gFontSmall)) % 6;
    return rest >= 2 && rest <= 4 ? width + 1 : width;
}

u32 ui_drawKey(ui_canvas_t canvas, u32 x, u32 y, const char* name, bool pressed)
{
    u32 width = ui_getKeyWidth(name);
    if (pressed)
        y++;
    else
        ui_fillRound(canvas, x, y - 2, width, KEY_HEIGHT, 7, ui_color(RGB_KEY_EDGE));
    ui_fillRound(canvas, x, y - 3, width, KEY_HEIGHT, 7, ui_color(pressed ? RGB_CYAN : RGB_KEY));
    ui_drawSmall(canvas, ui_getCenteredX(x, width, name, gFontSmall), y, name, RGB_KEY_TEXT);
    return x + width;
}

void ui_drawHotkey(ui_canvas_t canvas, u32 y, u32 hotkey)
{
    static const struct { u32 key; const char* name; } sButtons[] =
    {
        { CHEAT_MENU_KEY_L, "L" }, { CHEAT_MENU_KEY_R, "R" },
        { CHEAT_MENU_KEY_UP, UI_SYMBOL_UP }, { CHEAT_MENU_KEY_DOWN, UI_SYMBOL_DOWN },
        { CHEAT_MENU_KEY_LEFT, UI_SYMBOL_LEFT }, { CHEAT_MENU_KEY_RIGHT, UI_SYMBOL_RIGHT },
        { CHEAT_MENU_KEY_A, "A" }, { CHEAT_MENU_KEY_B, "B" },
        { CHEAT_MENU_KEY_START, "Start" }, { CHEAT_MENU_KEY_SELECT, "Select" }
    };
    const u32 plusWidth = ui_getTextWidth("+", gFontSmall) + 6;
    u32 width = 0;
    for (const auto& button : sButtons)
    {
        if (hotkey & button.key)
            width += (width ? plusWidth : 0) + ui_getKeyWidth(button.name);
    }
    bool showPlus = width <= CONTENT_RIGHT - CONTENT_X;
    u32 x = CONTENT_X;
    for (const auto& button : sButtons)
    {
        if (!(hotkey & button.key))
            continue;
        if (x != CONTENT_X)
        {
            if (showPlus)
                ui_drawSmall(canvas, x + 3, y, "+", RGB_DIM);
            x += showPlus ? plusWidth : 3;
        }
        x = ui_drawKey(canvas, x, y, button.name);
    }
}
