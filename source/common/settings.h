#pragma once
#include <nds/ndstypes.h>

// The settings of the parasite. The ARM7 part loads them from the settings files and saves them (see
// arm7/source/loader/ParasiteSettings.h), and the settings screen of the ARM9 part changes them (see
// arm9/source/settingsEditor.h). Every game can have its own value of a setting instead of the one for all games.

/// @brief The settings, in the order of the settings file. The first ones are also the rows of the settings screen
///        (\see SETTING_ROW_COUNT). Related settings are grouped (\see setting_startsNewGroup).
enum
{
    SETTING_PARASITE,
    SETTING_SOFT_RESET,
    SETTING_LANGUAGE,
    SETTING_CPU,
    SETTING_WIFI,
    SETTING_DNS,        ///< The DNS server for online play (\see DNS_SERVER_KAERU).
    SETTING_CUSTOM_DNS, ///< The address of \see DNS_SERVER_CUSTOM, which is kept while another server is chosen.
    SETTING_GAME_MODE,  ///< Can only be changed in the settings file.
    SETTING_COUNT
};

/// @brief The number of settings with a row on the settings screen. The custom address, which follows them, is edited
///        in the list of DNS servers instead, and the game mode is not on the screen.
#define SETTING_ROW_COUNT               SETTING_CUSTOM_DNS

/// @brief All stored values: those for all games, in the order of the settings, and then those of the game that starts,
///        for the settings with a row.
#define SETTING_SLOT_COUNT              (SETTING_COUNT + SETTING_ROW_COUNT)

/// @brief Returns where the value of a setting is stored, for all games or for the game that starts.
static inline u32 setting_getSlot(u32 setting, bool forGame)
{
    return forGame ? SETTING_COUNT + setting : setting;
}

/// @brief The value of a setting of a game that uses the value for all games. Any other value of a game is stored as
///        the value of the setting plus 1.
#define SETTING_GAME_AUTO               0

/// @brief Returns whether a setting belongs to another group than the one before it. The groups are the settings of the
///        menu, those of the game, and those that are only in the file. The file and the settings screen separate them.
static inline bool setting_startsNewGroup(u32 setting)
{
    return setting == SETTING_LANGUAGE || setting == SETTING_GAME_MODE;
}

/// @brief Returns the value that applies to the game that starts.
/// @param slots The stored values (\see SETTING_SLOT_COUNT).
static inline u32 setting_getValue(const u32* slots, u32 setting)
{
    const u32 value = setting < SETTING_ROW_COUNT ? slots[setting_getSlot(setting, true)] : SETTING_GAME_AUTO;
    return value == SETTING_GAME_AUTO ? slots[setting] : value - 1;
}

/// @brief The settings of a game in one word, for the in-game menu: 4 bits for every setting with a row, with its value
///        and whether the game has a value of its own.
#define GAME_SETTINGS_BITS              4
#define GAME_SETTINGS_OWN_VALUE         8

/// @brief Returns the bits for a setting of the game.
/// @param slots The stored values (\see SETTING_SLOT_COUNT).
static inline u32 gameSettings_pack(const u32* slots, u32 setting)
{
    const bool hasOwnValue = slots[setting_getSlot(setting, true)] != SETTING_GAME_AUTO;
    return (setting_getValue(slots, setting) | (hasOwnValue ? GAME_SETTINGS_OWN_VALUE : 0)) <<
        (setting * GAME_SETTINGS_BITS);
}

/// @brief Returns the value of a setting.
static inline u32 gameSettings_getValue(u32 settings, u32 setting)
{
    return (settings >> (setting * GAME_SETTINGS_BITS)) & (GAME_SETTINGS_OWN_VALUE - 1);
}

/// @brief Returns whether the game has a value of its own instead of the one for all games.
static inline bool gameSettings_hasOwnValue(u32 settings, u32 setting)
{
    return ((settings >> (setting * GAME_SETTINGS_BITS)) & GAME_SETTINGS_OWN_VALUE) != 0;
}

// The values of the settings. The default value is always 0.

/// @brief Values of \see SETTING_PARASITE. If it is off, games start without the cheat menu, and the other settings
///        still apply.
enum
{
    PARASITE_ON,
    PARASITE_OFF
};

/// @brief Values of \see SETTING_SOFT_RESET. After a soft reset, the game starts again right away, or the status screen
///        is shown first.
enum
{
    SOFT_RESET_TO_GAME,
    SOFT_RESET_TO_MENU
};

/// @brief Values of \see SETTING_LANGUAGE: the language in the user settings that the game reads. It is that of the
///        console or a fixed one; the fixed ones are in the order of the user settings, where Japanese is 0.
enum
{
    GAME_LANGUAGE_CONSOLE,
    GAME_LANGUAGE_JAPANESE,
    GAME_LANGUAGE_ENGLISH,
    GAME_LANGUAGE_FRENCH,
    GAME_LANGUAGE_GERMAN,
    GAME_LANGUAGE_ITALIAN,
    GAME_LANGUAGE_SPANISH,
    GAME_LANGUAGE_COUNT
};

/// @brief Values of \see SETTING_CPU: the clock of the ARM9 for games in DS mode on a DSi. The first value keeps the
///        clock that the console uses without the parasite. A DS always runs at 67 MHz.
enum
{
    CPU_CONSOLE,
    CPU_134_MHZ,
    CPU_67_MHZ,
    CPU_COUNT
};

/// @brief Values of \see SETTING_WIFI: whether games in DS mode on a DSi or 3DS also use the Wi-Fi connections for
///        games in DSi mode, with WPA or WPA2, or only those for games in DS mode. The first value keeps what the
///        console does without the parasite, which is the same as the last one for these games.
enum
{
    WIFI_CONSOLE,
    WIFI_DSI,
    WIFI_DS
};

/// @brief Values of \see SETTING_GAME_MODE. If DS mode is forced, a console in DSi mode switches to DS mode before the
///        status screen, and the game starts in DS mode too.
enum
{
    GAME_MODE_AUTO,
    GAME_MODE_FORCE_DS
};
