#include <nds/ndstypes.h>
#include "dnsAddress.h"
#include "widgets.h"
#include "screenBands.h"
#include "statusState.h"
#include "settingsView.h"
#include "listView.h"

#define LIST_Y                  CONTENT_Y
#define LIST_PADDING            3
#define LIST_NAME_X             34
/// @brief The height of a row, unless there are too many of them.
#define LIST_ROW_HEIGHT         20
#define LIST_MAXIMUM_HEIGHT     (FOOTER_Y - LIST_Y - 3)

const char* listView_getLanguageName(u32 language)
{
    static const char* const sNames[GAME_LANGUAGE_COUNT] =
    {
        "Console", "Japanese", "English", "French", "German", "Italian", "Spanish"
    };
    return sNames[language];
}

const char* listView_getServerName(u32 server)
{
    static const char* const sNames[DNS_SERVER_COUNT] =
    {
        "Kaeru WFC", "Wiimmfi", "AltWFC", "WiiLink WFC", "Custom", "Console settings"
    };
    return sNames[server];
}

const char* listView_getAddressText(u32 customAddress, u32 server, char* buffer)
{
    if (server == DNS_SERVER_CONSOLE)
        return "Not changed";
    return dnsAddress_toText(dnsServer_getAddress(server, customAddress), buffer);
}

/// @brief Draws the digits of the custom address so that they end at \p right. The selected digit is yellow. The pen
///        can touch them from \p touchTop to \p touchBottom.
static void drawDnsDigits(u32 right, u32 y, u32 touchTop, u32 touchBottom)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 digitWidth = ui_getTextWidth("0", gFontSmall);
    const u32 dotWidth = ui_getTextWidth(".", gFontSmall);
    u32 x = right - ListEditor::DIGIT_COUNT * digitWidth - (ListEditor::NUMBER_COUNT - 1) * dotWidth;
    ui_fillRound(canvas, x - 5, y - 4, right - x + 10, 16, 5, ui_color(RGB_WELL));
    for (u32 i = 0; i < ListEditor::DIGIT_COUNT; i++)
    {
        if (i != 0 && i % ListEditor::DIGITS_PER_NUMBER == 0)
            x = ui_drawSmall(canvas, x, y, ".", RGB_DIM);
        if (statusState_isPressed(TOUCH_DNS_DIGIT, i))
            ui_drawPressed(canvas, x - 2, y - 4, digitWidth + 4, 16, 4);
        const char digit[2] = { (char)('0' + gListEditor.GetDigit(i)), 0 };
        ui_drawSmall(canvas, x + (digitWidth - ui_getTextWidth(digit, gFontSmall)) / 2, y, digit,
            i == gListEditor.position ? RGB_YELLOW : RGB_WHITE);
        gTouchAreas.Add(x, touchTop, x + digitWidth, touchBottom, TOUCH_DNS_DIGIT, i);
        x += digitWidth;
    }
}

/// @brief Returns the name of a stored value of the setting.
static const char* getName(u32 value)
{
    if (!gListEditor.forGame)
        return settingsView_getValueName(gListEditor.setting, value);
    return value == SETTING_GAME_AUTO ? "Auto" : settingsView_getValueName(gListEditor.setting, value - 1);
}

/// @brief Returns the text next to a stored value: the address of a server, or the value that "Auto" stands for.
static const char* getDetails(u32 value, char buffer[DNS_ADDRESS_TEXT_SIZE])
{
    const u32* slots = gListEditor.slots;
    if (gListEditor.forGame)
    {
        if (value == SETTING_GAME_AUTO)
            return settingsView_getValueName(gListEditor.setting, slots[gListEditor.setting]);
        value--;
    }
    if (gListEditor.setting != SETTING_DNS)
        return "";
    return listView_getAddressText(slots[SETTING_CUSTOM_DNS], value, buffer);
}

void listView_draw(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const bool editing = gListEditor.state == ListEditor::EDIT;
    screenBands_drawHeader(canvas, settingsView_getName(gListEditor.setting));
    if (gListEditor.invalid)
        screenBands_drawHeaderText(canvas, "Not a valid address", RGB_LIGHT_RED);
    else if (gListEditor.setting == SETTING_DNS && !parasite_hasWifiConnection(box))
        screenBands_drawHeaderText(canvas, "No Wi-Fi connection", RGB_YELLOW);
    else
        screenBands_drawHeaderText(canvas, gListEditor.forGame ? "This game" : "All games", RGB_TEXT);

    const u32 slot = gListEditor.GetSlot();
    const SettingOptions options(box, gListEditor.setting, gListEditor.forGame, slot);
    u32 rowHeight = LIST_ROW_HEIGHT;
    while (options.count * rowHeight + 2 * LIST_PADDING > LIST_MAXIMUM_HEIGHT)
        rowHeight--;
    ui_drawCard(canvas, LIST_Y, options.count * rowHeight + 2 * LIST_PADDING);
    u32 rowY = LIST_Y + LIST_PADDING;
    for (u32 i = 0; i < options.count; i++, rowY += rowHeight)
    {
        // The default value is green.
        const u32 value = options.values[i];
        const bool isDefault = value == 0;
        const bool pressed = statusState_isPressed(TOUCH_LIST_ENTRY, value);
        const bool selected = pressed || value == gListEditor.cursor;
        const u32 y = rowY + (rowHeight - gFontSmall->capitalHeight) / 2;
        if (pressed)
            ui_drawPressed(canvas, CARD_X + 3, rowY, CARD_WIDTH - 6, rowHeight, 5);
        else if (selected)
        {
            ui_fillRound(canvas, CARD_X + 3, rowY, CARD_WIDTH - 6, rowHeight, 5,
                ui_color(isDefault ? RGB_GREEN : RGB_ACCENT));
        }
        const bool editingThis = editing && gListEditor.IsCustomServer(value);
        if (!editingThis)
            gTouchAreas.Add(CARD_X, rowY, CARD_X + CARD_WIDTH, rowY + rowHeight, TOUCH_LIST_ENTRY, value);
        if (value == slot)
            ui_drawSmall(canvas, CONTENT_X, y, UI_SYMBOL_CHECK, selected ? RGB_WHITE : RGB_LIGHT_GREEN);
        ui_drawSmall(canvas, LIST_NAME_X, y, getName(value), isDefault && !selected ? RGB_LIGHT_GREEN : RGB_WHITE);
        if (editingThis)
        {
            drawDnsDigits(CONTENT_RIGHT - 3, y, rowY - 3, rowY + rowHeight + 3);
            continue;
        }
        char buffer[DNS_ADDRESS_TEXT_SIZE];
        ui_drawSmallRight(canvas, CONTENT_RIGHT, y, getDetails(value, buffer), selected ? RGB_WHITE : RGB_DIM);
    }
}
