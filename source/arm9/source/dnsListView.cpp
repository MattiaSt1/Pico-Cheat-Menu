#include <nds/ndstypes.h>
#include "dnsAddress.h"
#include "widgets.h"
#include "screenBands.h"
#include "statusState.h"
#include "dnsListView.h"

#define DNS_LIST_Y              CONTENT_Y
#define DNS_LIST_ROW_HEIGHT     20
#define DNS_LIST_HEIGHT         (DNS_SERVER_COUNT * DNS_LIST_ROW_HEIGHT + 6)
#define DNS_LIST_NAME_X         34
#define DNS_LIST_TEXT_Y         6

const char* dnsListView_getServerName(u32 server)
{
    static const char* const sNames[DNS_SERVER_COUNT] =
    {
        "Kaeru WFC", "Wiimmfi", "AltWFC", "WiiLink WFC", "Custom", "Console settings"
    };
    return sNames[server];
}

const char* dnsListView_getAddressText(const u32* settings, u32 server, char* buffer)
{
    if (server == DNS_SERVER_CONSOLE)
        return "Not changed";
    return dnsAddress_toText(dnsServer_getAddress(server, settings[SETTING_CUSTOM_DNS]), buffer);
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
    screenBands_drawHeader(canvas, "DNS");
    if (gDnsEditor.invalid)
        screenBands_drawHeaderText(canvas, "Not a valid address", RGB_LIGHT_RED);
    else if (box->wifiConnectionCount == 0)
        screenBands_drawHeaderText(canvas, "No Wi-Fi connection", RGB_YELLOW);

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
        if (i == gDnsEditor.settings[SETTING_DNS])
            ui_drawSmall(canvas, CONTENT_X, y, UI_SYMBOL_CHECK, selected ? RGB_WHITE : RGB_LIGHT_GREEN);
        ui_drawSmall(canvas, DNS_LIST_NAME_X, y, dnsListView_getServerName(i),
            recommended && !selected ? RGB_LIGHT_GREEN : RGB_WHITE);
        if (i == DNS_SERVER_CUSTOM && editing)
        {
            drawDnsDigits(CONTENT_RIGHT - 3, y);
            continue;
        }
        char buffer[DNS_ADDRESS_TEXT_SIZE];
        ui_drawSmallRight(canvas, CONTENT_RIGHT, y, dnsListView_getAddressText(gDnsEditor.settings, i, buffer),
            selected ? RGB_WHITE : RGB_DIM);
    }
}
