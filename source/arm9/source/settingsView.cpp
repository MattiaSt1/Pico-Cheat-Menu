#include <nds/ndstypes.h>
#include "dnsAddress.h"
#include "core/mini-printf.h"
#include "widgets.h"
#include "screenBands.h"
#include "listView.h"
#include "statusState.h"
#include "settingsView.h"

#define TABS_Y                  (CONTENT_Y - 5)
#define TABS_HEIGHT             18
#define TABS_RADIUS             8
#define TABS_BORDER             2 // around the tab that is open
#define TABS_KEY_X              12
#define TABS_KEY_GAP            6
#define TABS_RIGHT              (CARD_X + CARD_WIDTH)
#define SETTINGS_LIST_Y         (TABS_Y + TABS_HEIGHT + 4)
#define SETTINGS_ROW_HEIGHT     14
#define SETTINGS_LIST_PADDING   3
#define SETTINGS_GROUP_GAP      5 // between two groups, with a line in the middle
#define SETTINGS_TEXT_Y         3
#define SETTINGS_VALUE_X        112 // the arrow at the left of the values
#define SETTINGS_PREVIOUS_LEFT  (SETTINGS_VALUE_X - 8) // where the arrows can be touched
#define SETTINGS_PREVIOUS_RIGHT (SETTINGS_VALUE_X + 20)
#define SETTINGS_NEXT_LEFT      (CONTENT_RIGHT - 20)
#define SETTINGS_ABOUT_HEIGHT   14 // from a line to the next one
#define SETTINGS_ABOUT_MIDDLE   11 // from the top of the first line to the middle of both

/// @brief A value of a setting: its name, and what it does in two lines.
struct ValueText
{
    const char* name;
    const char* about[2];
};

/// @brief A setting and its values. The language and the DNS server are handled separately.
struct SettingText
{
    const char* name;
    ValueText values[3];
};

static const SettingText sSettings[SETTING_ROW_COUNT] =
{
    { "In-game menu", {
        { "On", { "The cheat menu can be opened in the", "game." } },
        { "Off", { "Games start without the cheat menu.", "The other settings still apply." } } } },
    { "After a restart", {
        { "Start the game", { "When you restart the game, it starts", "again right away." } },
        { "Show this menu", { "When you restart the game, the menu", "before the game is shown first." } } } },
    { "Game language", { } },
    { "CPU", {
        { "Console", { "The speed that the console uses without", "Pico Cheat Menu." } },
        { "134 MHz", { "DS games run faster than on a DS. Use", "67 MHz if a game has problems." } },
        { "67 MHz", { "DS games run at the speed of a DS.", "" } } } },
    { "Wi-Fi", {
        { "Console", { "The connections that the game uses", "without Pico Cheat Menu." } },
        { "DSi / 3DS", { "DS games also use the connections of a", "DSi or 3DS, with WPA2 networks." } },
        { "DS", { "DS games only use the connections for", "DS games: open or WEP networks." } } } },
    { "DNS", { } }
};

/// @brief What the CPU shows while it is locked: on a console that cannot run at 134 MHz, or for a game in DSi mode.
static const ValueText sLockedCpu =
    { "67 MHz only", { "This console runs at 67 MHz.", "Only a DSi or 3DS can run at 134 MHz." } };
static const ValueText sDsiModeCpu =
    { "134 MHz", { "DSi mode starts games at 134 MHz.", "It can only be changed in DS mode." } };

/// @brief What the Wi-Fi shows while it is locked: on a DS, or for a game in DSi mode.
static const ValueText sLockedWifi =
    { "DS only", { "This console only has the connections", "for DS games: open or WEP networks." } };
static const ValueText sDsiModeWifi =
    { "DSi / 3DS", { "Games in DSi mode use the connections", "of the DSi or 3DS by themselves." } };

/// @brief The texts of settings without effect on the game, by reason, starting after \see SETTINGS_LOCK_NONE.
static const ValueText sLocked[] =
{
    { "Not used", { "It has no effect on homebrew.", "" } },
    { "Not used", { "Not enough memory in this game.", "" } },
    { "Not used", { "This Pico Loader version does not", "support it." } }
};

/// @brief Returns the texts of a locked setting.
static const ValueText& getLockedText(u32 setting)
{
    if (setting == SETTING_CPU)
        return gSettingsEditor.isDs ? sLockedCpu : sDsiModeCpu;
    if (setting == SETTING_WIFI && gSettingsEditor.isDs)
        return sLockedWifi;
    if (setting == SETTING_WIFI && gSettingsEditor.gameInDsiMode)
        return sDsiModeWifi;
    return sLocked[gSettingsEditor.lock - SETTINGS_LOCK_HOMEBREW];
}

const char* settingsView_getName(u32 setting)
{
    return sSettings[setting].name;
}

const char* settingsView_getValueName(u32 setting, u32 value)
{
    switch (setting)
    {
        case SETTING_LANGUAGE:  return listView_getLanguageName(value);
        case SETTING_DNS:       return listView_getServerName(value);
        default:                return sSettings[setting].values[value].name;
    }
}

/// @brief Returns the effective value of a setting in the open tab: that of the game, or that of all games.
static u32 getValue(u32 setting)
{
    return gSettingsEditor.forGame ? setting_getValue(gSettingsEditor.slots, setting) : gSettingsEditor.slots[setting];
}

/// @brief Draws a value in the middle between the two arrows.
static void drawValue(u32 y, const char* name, u32 rgb)
{
    const u32 left = SETTINGS_VALUE_X + ui_getTextWidth(UI_SYMBOL_LEFT, gFontSmall);
    const u32 right = CONTENT_RIGHT - ui_getTextWidth(UI_SYMBOL_RIGHT, gFontSmall);
    ui_drawSmall(gBottomCanvas, ui_getCenteredX(left, right - left, name, gFontSmall), y, name, rgb);
}

/// @brief Draws a setting that is locked: gray and without arrows. The cursor still stops on it, to show why.
static void drawLocked(u32 setting, u32 y, u32 touchTop)
{
    const bool selected = gSettingsEditor.cursor == setting || statusState_isPressed(TOUCH_OPEN_LIST, setting);
    if (selected)
        ui_drawFocus(gBottomCanvas, CARD_X + 3, y, CARD_WIDTH - 6, SETTINGS_ROW_HEIGHT, 5);
    // The gray of the other rows is too dark on the cursor.
    const u32 rgb = selected ? RGB_DIM : RGB_DISABLED;
    ui_drawSmall(gBottomCanvas, CONTENT_X, y + SETTINGS_TEXT_Y, sSettings[setting].name, rgb);
    drawValue(y + SETTINGS_TEXT_Y, getLockedText(setting).name, rgb);
    gTouchAreas.Add(CARD_X, touchTop, CARD_X + CARD_WIDTH, y + SETTINGS_ROW_HEIGHT, TOUCH_OPEN_LIST, setting);
}

/// @brief Draws a setting with its value between two arrows. Touching an arrow changes the value, and touching anything
///        else opens the list of the values.
/// @param touchTop Where the row can be touched from, which is higher than \p y if there is a gap above it.
static void drawSetting(u32 setting, u32 y, u32 touchTop)
{
    const ui_canvas_t canvas = gBottomCanvas;
    // The buttons act on the setting under the cursor.
    const u32 keys = setting == gSettingsEditor.cursor ? gHeldKeys : 0;
    const bool previousPressed = statusState_isPressed(TOUCH_SETTING_PREVIOUS, setting) || (keys & CHEAT_MENU_KEY_LEFT);
    const bool nextPressed = statusState_isPressed(TOUCH_SETTING_NEXT, setting) || (keys & CHEAT_MENU_KEY_RIGHT);
    const bool pressed = previousPressed || nextPressed || statusState_isPressed(TOUCH_OPEN_LIST, setting) ||
        (keys & CHEAT_MENU_KEY_A);
    const bool selected = pressed || setting == gSettingsEditor.cursor;
    if (pressed)
        ui_drawPressed(canvas, CARD_X + 3, y, CARD_WIDTH - 6, SETTINGS_ROW_HEIGHT, 5);
    else if (selected)
        ui_fillRound(canvas, CARD_X + 3, y, CARD_WIDTH - 6, SETTINGS_ROW_HEIGHT, 5, ui_color(RGB_ACCENT));
    const u32 bottom = y + SETTINGS_ROW_HEIGHT;
    gTouchAreas.Add(SETTINGS_PREVIOUS_LEFT, touchTop, SETTINGS_PREVIOUS_RIGHT, bottom, TOUCH_SETTING_PREVIOUS,
        setting);
    gTouchAreas.Add(SETTINGS_NEXT_LEFT, touchTop, CARD_X + CARD_WIDTH, bottom, TOUCH_SETTING_NEXT, setting);
    gTouchAreas.Add(CARD_X, touchTop, CARD_X + CARD_WIDTH, bottom, TOUCH_OPEN_LIST, setting);

    y += SETTINGS_TEXT_Y;
    const u32 arrowRgb = selected ? RGB_WHITE : RGB_DISABLED;
    const u32 nextX = CONTENT_RIGHT - ui_getTextWidth(UI_SYMBOL_RIGHT, gFontSmall);
    ui_drawSmall(canvas, CONTENT_X, y, sSettings[setting].name, RGB_WHITE);
    ui_drawSmall(canvas, SETTINGS_VALUE_X, y, UI_SYMBOL_LEFT, previousPressed ? RGB_CYAN : arrowRgb);
    ui_drawSmall(canvas, nextX, y, UI_SYMBOL_RIGHT, nextPressed ? RGB_CYAN : arrowRgb);
    // The default value is green.
    const u32 slot = gSettingsEditor.GetSlot(setting);
    const bool isDefault = slot == 0;
    const bool isAuto = gSettingsEditor.forGame && slot == SETTING_GAME_AUTO;
    drawValue(y, isAuto ? "Auto" : settingsView_getValueName(setting, getValue(setting)),
        isDefault && !selected ? RGB_LIGHT_GREEN : RGB_WHITE);
}

/// @brief Returns where a row of the list starts, or the end of the last row for \p row SETTING_ROW_COUNT.
static u32 getRowY(u32 row)
{
    u32 y = SETTINGS_LIST_Y + SETTINGS_LIST_PADDING + row * SETTINGS_ROW_HEIGHT;
    for (u32 i = 1; i <= row && i < SETTING_ROW_COUNT; i++)
    {
        if (setting_startsNewGroup(i))
            y += SETTINGS_GROUP_GAP;
    }
    return y;
}

/// @brief Draws a line of the text in the middle between the list and the footer.
static void drawAboutLine(u32 line, const char* text, u32 rgb)
{
    const u32 listBottom = getRowY(SETTING_ROW_COUNT) + SETTINGS_LIST_PADDING;
    const u32 y = (listBottom + FOOTER_Y) / 2 - SETTINGS_ABOUT_MIDDLE;
    ui_drawSmall(gBottomCanvas, CONTENT_X, y + line * SETTINGS_ABOUT_HEIGHT, text, rgb);
}

/// @brief Draws the description of the value of a setting.
static void drawAboutValue(u32 setting)
{
    const ValueText& value = sSettings[setting].values[getValue(setting)];
    for (u32 i = 0; i < 2; i++)
        drawAboutLine(i, value.about[i], RGB_TEXT);
}

static void drawAboutLanguage()
{
    if (getValue(SETTING_LANGUAGE) == GAME_LANGUAGE_CONSOLE)
        drawAboutLine(0, "The game uses the console's language.", RGB_TEXT);
    else
        drawAboutLine(0, "Used if the game has this language.", RGB_TEXT);
}

/// @brief Draws the purpose of the DNS server, and its address or the reason why it is not used.
static void drawAboutDns(const parasite_mailbox_t* box)
{
    drawAboutLine(0, "The server for online play.", RGB_TEXT);
    char buffer[DNS_ADDRESS_TEXT_SIZE];
    if (!parasite_hasWifiConnection(box))
        drawAboutLine(1, "No Wi-Fi connection", RGB_YELLOW);
    else
    {
        drawAboutLine(1, listView_getAddressText(gSettingsEditor.slots[SETTING_CUSTOM_DNS], getValue(SETTING_DNS),
            buffer), RGB_WHITE);
    }
}

/// @brief Draws the description of a setting that applies when the console starts the game in DS mode.
/// @param locked Whether that is only possible after the console was restarted.
static void drawAboutDsMode(u32 setting, bool locked)
{
    if (locked)
    {
        drawAboutLine(0, "This is used when you start the game", RGB_YELLOW);
        drawAboutLine(1, "from the launcher again.", RGB_YELLOW);
        return;
    }
    drawAboutValue(setting);
}

/// @brief Draws the description of the Wi-Fi connections, or the reason why the game does not have those of the DSi.
static void drawAboutWifi(const parasite_mailbox_t* box)
{
    if (getValue(SETTING_WIFI) == WIFI_DSI && box->wifiBridgeCount == 0 && !box->wifiBridgeLocked)
    {
        drawAboutLine(0, "No DSi or 3DS connection is set up in", RGB_YELLOW);
        drawAboutLine(1, "the internet settings of the console.", RGB_YELLOW);
        return;
    }
    drawAboutDsMode(SETTING_WIFI, getValue(SETTING_WIFI) == WIFI_DSI && box->wifiBridgeLocked);
}

/// @brief Draws the time until the default settings are restored, or a confirmation.
static void drawAboutReset()
{
    const u32 seconds = gSettingsEditor.ResetSeconds();
    if (seconds == 0)
    {
        drawAboutLine(0, gSettingsEditor.forGame ? "This game uses the settings of All games." :
            "All settings are reset to default.", RGB_LIGHT_GREEN);
        return;
    }
    char countdown[32];
    mini_snprintf(countdown, sizeof(countdown), "Reset to default in %u...", seconds);
    drawAboutLine(0, gSettingsEditor.forGame ? "Hold R to reset this game's settings." :
        "Hold R to reset the settings of All games.", RGB_TEXT);
    drawAboutLine(1, countdown, RGB_YELLOW);
}

/// @brief Draws the description of the selected value, or the state of the settings.
static void drawAbout(const parasite_mailbox_t* box)
{
    const u32 setting = gSettingsEditor.cursor;
    if (gSettingsEditor.state == SettingsEditor::SAVING)
    {
        const bool preparing = box->error == PARASITE_ERROR_TURNED_OFF &&
            setting_getValue(gSettingsEditor.slots, SETTING_PARASITE) == PARASITE_ON;
        drawAboutLine(0, preparing ? "Preparing the in-game menu..." : "Saving to SD...", RGB_WHITE);
    }
    else if (gSettingsEditor.IsResetting())
        drawAboutReset();
    else if (gSettingsEditor.failed)
    {
        drawAboutLine(0, "Can't save to SD: the settings only", RGB_LIGHT_RED);
        drawAboutLine(1, "apply to this start.", RGB_LIGHT_RED);
    }
    else if (gSettingsEditor.IsLocked(setting))
    {
        for (u32 i = 0; i < 2; i++)
            drawAboutLine(i, getLockedText(setting).about[i], RGB_TEXT);
    }
    else
    {
        switch (setting)
        {
            case SETTING_LANGUAGE:  drawAboutLanguage(); break;
            case SETTING_CPU:       drawAboutDsMode(setting, box->cpuClockLocked); break;
            case SETTING_WIFI:      drawAboutWifi(box); break;
            case SETTING_DNS:       drawAboutDns(box); break;
            default:                drawAboutValue(setting); break;
        }
    }
}

/// @brief Draws one of the two tabs.
static void drawTab(u32 x, u32 width, const char* name, bool forGame)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const bool open = (gSettingsEditor.forGame != 0) == forGame;
    const bool available = !forGame || gSettingsEditor.hasGame;
    if (statusState_isPressed(TOUCH_SETTINGS_TAB, forGame))
        ui_drawPressed(canvas, x, TABS_Y, width, TABS_HEIGHT, TABS_RADIUS);
    else if (open)
    {
        ui_fillRound(canvas, x + TABS_BORDER, TABS_Y + TABS_BORDER, width - 2 * TABS_BORDER,
            TABS_HEIGHT - 2 * TABS_BORDER, TABS_RADIUS - TABS_BORDER, ui_color(RGB_CHOSEN));
    }
    ui_drawSmall(canvas, ui_getCenteredX(x, width, name, gFontSmall),
        TABS_Y + (TABS_HEIGHT - gFontSmall->capitalHeight) / 2, name,
        open ? RGB_WHITE : (available ? RGB_TEXT : RGB_DISABLED));
    if (available)
        gTouchAreas.Add(x, HEADER_HEIGHT, x + width, SETTINGS_LIST_Y, TOUCH_SETTINGS_TAB, forGame);
}

/// @brief Draws the two tabs, next to the button that changes between them.
static void drawTabs()
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 left = ui_drawKey(canvas, TABS_KEY_X, TABS_Y + (TABS_HEIGHT - gFontSmall->capitalHeight) / 2, "Select",
        gHeldKeys & CHEAT_MENU_KEY_SELECT) + TABS_KEY_GAP;
    const u32 width = (TABS_RIGHT - left) / 2;
    ui_fillRound(canvas, left, TABS_Y, 2 * width, TABS_HEIGHT, TABS_RADIUS, ui_color(RGB_WELL));
    drawTab(left, width, "This game", true);
    drawTab(left + width, width, "All games", false);
}

void settingsView_draw(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    screenBands_drawHeader(canvas, UI_SYMBOL_GEAR " Settings");
    if (gSettingsEditor.state == SettingsEditor::LIST)
        screenBands_drawHeaderButton("R", "Reset", TOUCH_HOLD_RESET, gSettingsEditor.resetFrames != 0);
    drawTabs();
    ui_drawCard(canvas, SETTINGS_LIST_Y, getRowY(SETTING_ROW_COUNT) + SETTINGS_LIST_PADDING - SETTINGS_LIST_Y);
    u32 previousBottom = getRowY(0);
    for (u32 i = 0; i < SETTING_ROW_COUNT; i++)
    {
        const u32 y = getRowY(i);
        if (y != previousBottom)
        {
            ui_fillRect(canvas, CONTENT_X, previousBottom + SETTINGS_GROUP_GAP / 2, CONTENT_RIGHT - CONTENT_X, 1,
                ui_color(RGB_CARD_BORDER));
        }
        if (gSettingsEditor.IsLocked(i))
            drawLocked(i, y, previousBottom);
        else
            drawSetting(i, y, previousBottom);
        previousBottom = y + SETTINGS_ROW_HEIGHT;
    }
    drawAbout(box);
}
