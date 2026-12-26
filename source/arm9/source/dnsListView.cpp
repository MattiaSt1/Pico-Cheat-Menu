#include <nds/ndstypes.h>
#include <string.h>
#include "core/mini-printf.h"
#include "widgets.h"
#include "statusState.h"
#include "dnsListView.h"

#define DNS_LIST_Y              27
#define DNS_LIST_ROW_HEIGHT     20
#define DNS_LIST_HEIGHT         (DNS_SERVER_COUNT * DNS_LIST_ROW_HEIGHT + 6)
#define DNS_LIST_NAME_X         34
#define DNS_LIST_TEXT_Y         6
#define DNS_HELP_Y              159
#define DNS_HELP_TOUCH_TOP      9 // above and below the text
#define DNS_HELP_TOUCH_BOTTOM   16

const char* dnsListView_getServerName(u32 server)
{
    static const char* const sNames[DNS_SERVER_COUNT] =
    {
        "Kaeru WFC", "Wiimmfi", "AltWFC", "WiiLink WFC", "Custom", "Console settings"
    };
    return sNames[server];
}

void dnsListView_getAddressText(const parasite_mailbox_t* box, u32 server, char* text, u32 size)
{
    u32 address = dnsServer_getAddress(server, box->dnsCustomAddress);
    if (server == DNS_SERVER_CONSOLE)
        strcpy(text, "Not changed");
    else
    {
        mini_snprintf(text, size, "%u.%u.%u.%u", address & 0xFF, (address >> 8) & 0xFF, (address >> 16) & 0xFF,
            address >> 24);
    }
}

/// @brief Draws a button and what it does. Touching them presses the button \p key. A button with two directions is
///        held instead: \p key, or \p secondKey if the right half is touched. Returns the x position for the next
///        button.
static u32 drawKeyHelp(ui_canvas_t canvas, u32 x, u32 y, const char* name, const char* text, u32 key, u32 secondKey = 0)
{
    const u32 left = x - 3;
    const u32 top = y - DNS_HELP_TOUCH_TOP;
    const u32 bottom = y + DNS_HELP_TOUCH_BOTTOM;
    const u32 middle = x + ui_getKeyWidth(name) / 2;
    u32 pressedHalves = 0;
    if (!secondKey)
        pressedHalves = statusState_isPressed(TOUCH_PRESS_KEYS, key) ? UI_KEY_WHOLE : 0;
    else if (statusState_isPressed(TOUCH_HOLD_KEYS, key))
        pressedHalves = UI_KEY_LEFT_HALF;
    else if (statusState_isPressed(TOUCH_HOLD_KEYS, secondKey))
        pressedHalves = UI_KEY_RIGHT_HALF;
    x = ui_drawKey(canvas, x, y, name, pressedHalves);
    x = ui_drawSmall(canvas, x + 3, y, text, pressedHalves ? RGB_WHITE : RGB_TEXT) + 5;
    if (secondKey)
    {
        gTouchAreas.Add(left, top, middle, bottom, TOUCH_HOLD_KEYS, key);
        gTouchAreas.Add(middle, top, x - 3, bottom, TOUCH_HOLD_KEYS, secondKey);
    }
    else
        gTouchAreas.Add(left, top, x - 3, bottom, TOUCH_PRESS_KEYS, key);
    return x;
}

/// @brief Draws the digits of the custom address so that they end at \p right. The selected digit is yellow.
static void drawDnsDigits(u32 right, u32 y)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 digitWidth = ui_getTextWidth("0", gFontSmall);
    const u32 dotWidth = ui_getTextWidth(".", gFontSmall);
    u32 x = right - DnsEditor::DIGIT_COUNT * digitWidth - (DnsEditor::NUMBER_COUNT - 1) * dotWidth;
    ui_fillRound(canvas, x - 5, y - 4, right - x + 10, 16, 5, ui_color(RGB_WELL));
    for (u32 i = 0; i < DnsEditor::DIGIT_COUNT; i++)
    {
        if (i != 0 && i % DnsEditor::DIGITS_PER_NUMBER == 0)
            x = ui_drawSmall(canvas, x, y, ".", RGB_DIM);
        if (statusState_isPressed(TOUCH_DNS_DIGIT, i))
            ui_drawPressed(canvas, x - 2, y - 4, digitWidth + 4, 16, 4);
        const char digit[2] = { (char)('0' + gDnsEditor.GetDigit(i)), 0 };
        ui_drawSmall(canvas, x + (digitWidth - ui_getTextWidth(digit, gFontSmall)) / 2, y, digit,
            i == gDnsEditor.position ? RGB_YELLOW : RGB_WHITE);
        gTouchAreas.Add(x, y - DNS_LIST_TEXT_Y - 3, x + digitWidth, y + DNS_LIST_ROW_HEIGHT - DNS_LIST_TEXT_Y + 3,
            TOUCH_DNS_DIGIT, i);
        x += digitWidth;
    }
}

void dnsListView_draw(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    bool editing = gDnsEditor.state == DnsEditor::EDIT;
    ui_drawText(canvas, CARD_X + 4, 10, "DNS", gFontLarge, ui_color(RGB_WHITE));
    if (gDnsEditor.invalid)
        ui_drawSmallRight(canvas, CONTENT_RIGHT, 12, "Not a valid address", RGB_LIGHT_RED);
    else if (box->wifiConnectionCount == 0)
        ui_drawSmallRight(canvas, CONTENT_RIGHT, 12, "No Wi-Fi connection", RGB_YELLOW);

    ui_drawCard(canvas, DNS_LIST_Y, DNS_LIST_HEIGHT);
    u32 rowY = DNS_LIST_Y + 3;
    for (u32 i = 0; i < DNS_SERVER_COUNT; i++)
    {
        // The recommended server is green.
        bool recommended = i == DNS_SERVER_DEFAULT;
        bool pressed = statusState_isPressed(TOUCH_DNS_SERVER, i);
        bool selected = pressed || i == gDnsEditor.cursor;
        u32 y = rowY + DNS_LIST_TEXT_Y;
        if (pressed)
            ui_drawPressed(canvas, CARD_X + 3, rowY, CARD_WIDTH - 6, DNS_LIST_ROW_HEIGHT, 5);
        else if (selected)
        {
            ui_fillRound(canvas, CARD_X + 3, rowY, CARD_WIDTH - 6, DNS_LIST_ROW_HEIGHT, 5,
                ui_color(recommended ? RGB_GREEN : RGB_ACCENT));
        }
        if (!editing || i != DNS_SERVER_CUSTOM)
            gTouchAreas.Add(CARD_X, rowY, CARD_X + CARD_WIDTH, rowY + DNS_LIST_ROW_HEIGHT, TOUCH_DNS_SERVER, i);
        rowY += DNS_LIST_ROW_HEIGHT;
        if (i == box->dnsServer)
            ui_drawSmall(canvas, CONTENT_X, y, UI_SYMBOL_CHECK, selected ? RGB_WHITE : RGB_LIGHT_GREEN);
        ui_drawSmall(canvas, DNS_LIST_NAME_X, y, dnsListView_getServerName(i),
            recommended && !selected ? RGB_LIGHT_GREEN : RGB_WHITE);
        if (i == DNS_SERVER_CUSTOM && editing)
        {
            drawDnsDigits(CONTENT_RIGHT - 3, y);
            continue;
        }
        char address[16];
        dnsListView_getAddressText(box, i, address, sizeof(address));
        ui_drawSmallRight(canvas, CONTENT_RIGHT, y, address, selected ? RGB_WHITE : RGB_DIM);
    }

    // Everything stays in place when the text for A changes and when the address is edited.
    static const char sUpDown[] = UI_SYMBOL_UP " " UI_SYMBOL_DOWN;
    bool canEdit = !editing && gDnsEditor.cursor == DNS_SERVER_CUSTOM;
    u32 x = drawKeyHelp(canvas, CARD_X + 2, DNS_HELP_Y, "A", canEdit ? "Edit" : "Select", CHEAT_MENU_KEY_A);
    if (canEdit)
        x += ui_getTextWidth("Select", gFontSmall) - ui_getTextWidth("Edit", gFontSmall);
    x = drawKeyHelp(canvas, x, DNS_HELP_Y, "B", "Back", CHEAT_MENU_KEY_B);
    if (editing)
    {
        x = drawKeyHelp(canvas, x, DNS_HELP_Y, UI_SYMBOL_LEFT " " UI_SYMBOL_RIGHT, "Move", CHEAT_MENU_KEY_LEFT,
            CHEAT_MENU_KEY_RIGHT);
        drawKeyHelp(canvas, x, DNS_HELP_Y, sUpDown, "Change", CHEAT_MENU_KEY_UP, CHEAT_MENU_KEY_DOWN);
    }
    else
        drawKeyHelp(canvas, x, DNS_HELP_Y, sUpDown, "Move", CHEAT_MENU_KEY_UP, CHEAT_MENU_KEY_DOWN);
}
