#include <nds/ndstypes.h>
#include "dnsAddress.h"
#include "core/mini-printf.h"
#include "widgets.h"
#include "screenBands.h"
#include "dnsListView.h"
#include "statusState.h"
#include "settingsView.h"

#define SETTINGS_LIST_Y         CONTENT_Y
#define SETTINGS_ROW_HEIGHT     18
#define SETTINGS_LIST_HEIGHT    (SETTING_ROW_COUNT * SETTINGS_ROW_HEIGHT + 6)
#define SETTINGS_TEXT_Y         5
#define SETTINGS_VALUE_X        112 // the arrow at the left of the values
#define SETTINGS_PREVIOUS_LEFT  (SETTINGS_VALUE_X - 8) // where the arrows can be touched
#define SETTINGS_PREVIOUS_RIGHT (SETTINGS_VALUE_X + 20)
#define SETTINGS_NEXT_LEFT      (CONTENT_RIGHT - 20)
#define SETTINGS_ABOUT_Y        141 // in the middle between the list and the footer
#define SETTINGS_ABOUT_HEIGHT   14

/// @brief A value of a setting: its name, and what it does in two lines.
struct ValueText
{
    const char* name;
    const char* about[2];
};

/// @brief A setting and its values. Those of the DNS server come from the list of servers.
struct SettingText
{
    const char* name;
    ValueText values[3];
};

static const SettingText sSettings[SETTING_ROW_COUNT] =
{
    { "In-game menu", {
        { "On", { "The cheat menu can be opened in the", "game, and the DNS server is used." } },
        { "Off", { "The game starts without the menu and", "without the DNS server." } } } },
    { "CPU boost", {
        { "On", { "DS games run at 134 MHz, not at 67.", "Turn it off if a game has problems." } },
        { "Off for this game", { "This game runs at 67 MHz, all other", "DS games run at 134 MHz." } },
        { "Off", { "All DS games run at 67 MHz.", "" } } } },
    { "Game mode", {
        { "Auto", { "Games with DSi features start in DSi", "mode, unless you choose DS mode." } },
        { "Always DS mode", { "Games with DSi features start in DS", "mode too." } } } },
    { "After a restart", {
        { "Start the game", { "When you restart the game, it starts", "again right away." } },
        { "Show this menu", { "When you restart the game, the menu", "before the game is shown first." } } } },
    { "DNS", { } }
};

static const char* getValueName(u32 setting, u32 value)
{
    return setting == SETTING_DNS ? dnsListView_getServerName(value) : sSettings[setting].values[value].name;
}

/// @brief Draws a setting with its value between two arrows. Touching an arrow changes the value, and touching anything
///        else does the same as A.
static void drawSetting(u32 setting, u32 y)
{
    const ui_canvas_t canvas = gBottomCanvas;
    const u32 value = gSettingsEditor.values[setting];
    // The buttons act on the setting under the cursor.
    const u32 keys = setting == gSettingsEditor.cursor ? gHeldKeys : 0;
    const bool previousPressed = statusState_isPressed(TOUCH_SETTING_PREVIOUS, setting) || (keys & CHEAT_MENU_KEY_LEFT);
    const bool nextPressed = statusState_isPressed(TOUCH_SETTING_NEXT, setting) || (keys & CHEAT_MENU_KEY_RIGHT);
    const bool pressed = previousPressed || nextPressed || statusState_isPressed(TOUCH_USE_SETTING, setting) ||
        (keys & CHEAT_MENU_KEY_A);
    const bool selected = pressed || setting == gSettingsEditor.cursor;
    if (pressed)
        ui_drawPressed(canvas, CARD_X + 3, y, CARD_WIDTH - 6, SETTINGS_ROW_HEIGHT, 5);
    else if (selected)
        ui_fillRound(canvas, CARD_X + 3, y, CARD_WIDTH - 6, SETTINGS_ROW_HEIGHT, 5, ui_color(RGB_ACCENT));
    const u32 bottom = y + SETTINGS_ROW_HEIGHT;
    gTouchAreas.Add(SETTINGS_PREVIOUS_LEFT, y, SETTINGS_PREVIOUS_RIGHT, bottom, TOUCH_SETTING_PREVIOUS, setting);
    gTouchAreas.Add(SETTINGS_NEXT_LEFT, y, CARD_X + CARD_WIDTH, bottom, TOUCH_SETTING_NEXT, setting);
    gTouchAreas.Add(CARD_X, y, CARD_X + CARD_WIDTH, bottom, TOUCH_USE_SETTING, setting);

    y += SETTINGS_TEXT_Y;
    const u32 arrowRgb = selected ? RGB_WHITE : RGB_DISABLED;
    const u32 nextX = CONTENT_RIGHT - ui_getTextWidth(UI_SYMBOL_RIGHT, gFontSmall);
    ui_drawSmall(canvas, CONTENT_X, y, sSettings[setting].name, RGB_WHITE);
    ui_drawSmall(canvas, SETTINGS_VALUE_X, y, UI_SYMBOL_LEFT, previousPressed ? RGB_CYAN : arrowRgb);
    ui_drawSmall(canvas, nextX, y, UI_SYMBOL_RIGHT, nextPressed ? RGB_CYAN : arrowRgb);
    // The default value is green.
    const char* name = getValueName(setting, value);
    const u32 valueLeft = SETTINGS_VALUE_X + ui_getTextWidth(UI_SYMBOL_LEFT, gFontSmall);
    ui_drawSmall(canvas, ui_getCenteredX(valueLeft, nextX - valueLeft, name, gFontSmall), y, name,
        value == 0 && !selected ? RGB_LIGHT_GREEN : RGB_WHITE);
}

static void drawAboutLine(u32 line, const char* text, u32 rgb)
{
    ui_drawSmall(gBottomCanvas, CONTENT_X, SETTINGS_ABOUT_Y + line * SETTINGS_ABOUT_HEIGHT, text, rgb);
}

/// @brief Draws what the DNS server is for, and its address or why it is not used.
static void drawAboutDns(const parasite_mailbox_t* box)
{
    const u32* values = gSettingsEditor.values;
    drawAboutLine(0, "The server for online play in all games.", RGB_TEXT);
    char buffer[DNS_ADDRESS_TEXT_SIZE];
    if (values[SETTING_PARASITE] == PARASITE_OFF)
        drawAboutLine(1, "Not used while the in-game menu is off", RGB_YELLOW);
    else if (box->wifiConnectionCount == 0)
        drawAboutLine(1, "No Wi-Fi connection", RGB_YELLOW);
    else
        drawAboutLine(1, dnsListView_getAddressText(values, values[SETTING_DNS], buffer), RGB_WHITE);
}

/// @brief Draws when the default settings are restored, or that they are.
static void drawAboutReset()
{
    const u32 seconds = gSettingsEditor.ResetSeconds();
    if (seconds == 0)
    {
        drawAboutLine(0, "All settings are reset to default.", RGB_LIGHT_GREEN);
        return;
    }
    char countdown[32];
    mini_snprintf(countdown, sizeof(countdown), "Reset to default in %u...", seconds);
    drawAboutLine(0, "Hold R to reset all settings.", RGB_TEXT);
    drawAboutLine(1, countdown, RGB_YELLOW);
}

/// @brief Draws what the selected value does, or what happens to the settings.
static void drawAbout(const parasite_mailbox_t* box)
{
    const u32 setting = gSettingsEditor.cursor;
    const u32 value = gSettingsEditor.values[setting];
    if (gSettingsEditor.state == SettingsEditor::SAVING)
    {
        const bool preparing = box->error == PARASITE_ERROR_TURNED_OFF &&
            gSettingsEditor.values[SETTING_PARASITE] == PARASITE_ON;
        drawAboutLine(0, preparing ? "Preparing the in-game menu..." : "Saving to SD...", RGB_WHITE);
    }
    else if (gSettingsEditor.IsResetting())
        drawAboutReset();
    else if (gSettingsEditor.failed)
    {
        drawAboutLine(0, "Can't save to SD: the settings only", RGB_LIGHT_RED);
        drawAboutLine(1, "apply to this start.", RGB_LIGHT_RED);
    }
    else if (setting == SETTING_DNS)
        drawAboutDns(box);
    else if (setting == SETTING_GAME_MODE && value == GAME_MODE_AUTO && box->dsModeForced)
    {
        drawAboutLine(0, "DSi mode is back after the console is", RGB_YELLOW);
        drawAboutLine(1, "turned off and on again.", RGB_YELLOW);
    }
    else
    {
        for (u32 i = 0; i < 2; i++)
            drawAboutLine(i, sSettings[setting].values[value].about[i], RGB_TEXT);
    }
}

void settingsView_draw(const parasite_mailbox_t* box)
{
    const ui_canvas_t canvas = gBottomCanvas;
    screenBands_drawHeader(canvas, UI_SYMBOL_GEAR " Settings");
    if (gSettingsEditor.state == SettingsEditor::LIST)
        screenBands_drawHeaderButton("R", "Reset", TOUCH_HOLD_RESET, gSettingsEditor.resetFrames != 0);
    ui_drawCard(canvas, SETTINGS_LIST_Y, SETTINGS_LIST_HEIGHT);
    for (u32 i = 0; i < SETTING_ROW_COUNT; i++)
        drawSetting(i, SETTINGS_LIST_Y + 3 + i * SETTINGS_ROW_HEIGHT);
    drawAbout(box);
}
