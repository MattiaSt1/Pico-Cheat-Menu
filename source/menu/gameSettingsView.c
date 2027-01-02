#include "gameSettingsView.h"
#include "dnsServers.h"
#include "menuLayout.h"
#include "menuState.h"
#include "menuText.h"
#include "settings.h"

// A row for each setting, a line and a row with an explanation.
#define NAME_X                  16
#define VALUE_X                 116
#define SETTINGS_Y              34
#define ROW_DISTANCE            16
#define LINE_GAP                4

/// @brief What the screen shows, from the top.
enum
{
    ROW_MODE,
    ROW_CPU,
    ROW_LANGUAGE,
    ROW_WIFI,
    ROW_DNS,
    ROW_RESTART,
    ROW_COUNT
};

#define LINE_Y                  (SETTINGS_Y + ROW_COUNT * ROW_DISTANCE + LINE_GAP)
#define HINT_Y                  (LINE_Y + 11)

/// @brief A row: the name, the value and whether the game has its own value.
typedef struct
{
    const char* name;
    const char* value;
    bool ownValue;
} setting_row_t;

void gameSettingsView_open(void)
{
    gScreen = SCREEN_GAME_SETTINGS;
}

static const char* getLanguageName(u32 language)
{
    switch (language)
    {
        case GAME_LANGUAGE_JAPANESE:    return "Japanese";
        case GAME_LANGUAGE_ENGLISH:     return "English";
        case GAME_LANGUAGE_FRENCH:      return "French";
        case GAME_LANGUAGE_GERMAN:      return "German";
        case GAME_LANGUAGE_ITALIAN:     return "Italian";
        case GAME_LANGUAGE_SPANISH:     return "Spanish";
        default:                        return "Console";
    }
}

/// @brief Returns the name of a DNS server, or the address of the custom one.
/// @param address Room for the address.
static const char* getServerName(u32 server, char* address)
{
    switch (server)
    {
        case DNS_SERVER_KAERU:      return "Kaeru WFC";
        case DNS_SERVER_WIIMMFI:    return "Wiimmfi";
        case DNS_SERVER_ALTWFC:     return "AltWFC";
        case DNS_SERVER_WIILINK:    return "WiiLink WFC";
        case DNS_SERVER_CONSOLE:    return "Console settings";
        default:                    break;
    }
    char* end = address;
    for (u32 i = 0; i < 4; i++)
    {
        if (i != 0)
            *end++ = '.';
        end += menuText_formatNumber(end, (gResident->customDns >> (i * 8)) & 0xFF);
    }
    return address;
}

/// @brief Returns the speed at which the game runs. In DSi mode, the setting has no effect.
static const char* getCpuName(u32 value)
{
    if (gResident->dsiMode)
        return "134 MHz";
    if (value == CPU_CONSOLE)
        return "67 MHz (console)";
    return gResident->cpuBoost ? "134 MHz" : "67 MHz";
}

/// @brief Returns whose Wi-Fi connections the game uses. The setting only has an effect in DS mode on a DSi or 3DS.
static const char* getWifiName(u32 value)
{
    if (!gResident->supportsCpuBoost)
        return "DS";
    if (gResident->dsiMode || value == WIFI_DSI)
        return "DSi / 3DS";
    return value == WIFI_CONSOLE ? "DS (console)" : "DS";
}

/// @param address Room for an address.
static setting_row_t getRow(u32 index, char* address)
{
    static const u8 sSettings[ROW_COUNT] =
    {
        SETTING_GAME_MODE, SETTING_CPU, SETTING_LANGUAGE, SETTING_WIFI, SETTING_DNS, SETTING_SOFT_RESET
    };
    const u32 setting = sSettings[index];
    setting_row_t row = { "Runs in", gResident->dsiMode ? "DSi mode" : "DS mode", false };
    if (setting >= SETTING_ROW_COUNT)
        return row;
    const u32 value = gameSettings_getValue(gResident->settings, setting);
    row.ownValue = gameSettings_hasOwnValue(gResident->settings, setting);
    switch (index)
    {
        case ROW_CPU:
            row.name = "CPU";
            row.value = getCpuName(value);
            row.ownValue &= !gResident->dsiMode;
            break;
        case ROW_LANGUAGE:
            row.name = "Game language";
            row.value = getLanguageName(value);
            break;
        case ROW_WIFI:
            row.name = "Wi-Fi";
            row.value = getWifiName(value);
            row.ownValue &= gResident->supportsCpuBoost && !gResident->dsiMode;
            break;
        case ROW_DNS:
            row.name = "DNS";
            row.value = getServerName(value, address);
            break;
        default:
            row.name = "After a restart";
            row.value = value == SOFT_RESET_TO_MENU ? "Show the menu" : "Start the game";
            break;
    }
    return row;
}

void gameSettingsView_draw(void)
{
    text_row_t row;
    for (u32 i = 0; i < ROW_COUNT; i++)
    {
        char address[4 * (MAX_DIGITS + 1)];
        const setting_row_t setting = getRow(i, address);
        menuUi_beginRow(&row, SETTINGS_Y + i * ROW_DISTANCE, false);
        menuUi_putText(&row, NAME_X, setting.name, VALUE_X, COLOR_TEXT);
        menuUi_putText(&row, VALUE_X, setting.value, CONTENT_RIGHT, setting.ownValue ? COLOR_GREEN : COLOR_WHITE);
        menuUi_endRow(&row);
    }
    menuLayout_drawLine(LINE_Y);
    menuUi_beginRow(&row, HINT_Y, false);
    menuUi_putText(&row, NAME_X, "Change them before the game starts.", SCREEN_WIDTH - 8, COLOR_DIM);
    menuUi_endRow(&row);
}

void gameSettingsView_putKeys(text_row_t* row)
{
    menuUi_putKeys(row, FOOTER_LEFT, KEY_ICON_B "Back", COLOR_TEXT);
}

void gameSettingsView_handleKeys(u32 pressed)
{
    if (pressed & KEY_B)
        gScreen = SCREEN_OPTIONS;
}
