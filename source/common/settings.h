#pragma once

// The settings of the parasite. The arm7 part loads them from the settings file and saves them (see
// arm7/source/loader/ParasiteSettings.h), and the settings screen of the arm9 part changes them (see
// arm9/source/settingsEditor.h).

/// @brief The settings, in the order of the settings file and of the settings screen.
enum
{
    SETTING_PARASITE,
    SETTING_CPU_BOOST,
    SETTING_GAME_MODE,
    SETTING_SOFT_RESET,
    SETTING_DNS,        ///< The DNS server for online play (\see DNS_SERVER_KAERU).
    SETTING_CUSTOM_DNS, ///< The address of \see DNS_SERVER_CUSTOM, which is kept while another server is chosen.
    SETTING_COUNT
};

/// @brief The number of settings with a row on the settings screen. The custom address is edited in the list of DNS
///        servers instead.
#define SETTING_ROW_COUNT               SETTING_CUSTOM_DNS

// The values of the settings. The default value is always 0.

/// @brief Values of \see SETTING_PARASITE. Off boots the real Pico Loader without the cheat menu.
enum
{
    PARASITE_ON,
    PARASITE_OFF
};

/// @brief Values of \see SETTING_CPU_BOOST. On, a DSi runs games in DS mode with the arm9 at 134 MHz instead of 67 MHz.
///        The boost can also be on for all games except for the one that starts.
enum
{
    CPU_BOOST_ON,
    CPU_BOOST_OFF_FOR_GAME,
    CPU_BOOST_OFF
};

/// @brief Values of \see SETTING_GAME_MODE. Forced, a console in DSi mode switches to DS mode before the status screen,
///        and the game starts in DS mode too.
enum
{
    GAME_MODE_AUTO,
    GAME_MODE_FORCE_DS
};

/// @brief Values of \see SETTING_SOFT_RESET. After a soft reset, the game starts again right away, or the status screen
///        is shown first.
enum
{
    SOFT_RESET_TO_GAME,
    SOFT_RESET_TO_MENU
};
