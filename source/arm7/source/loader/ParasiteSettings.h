#pragma once
#include <nds/ndstypes.h>

// The settings file of the parasite (\see PARASITE_SETTINGS_PATH), which can be changed with any text editor.

/// @brief The content of the settings file.
typedef struct
{
    /// @brief "parasite: on" or "parasite: off". Off boots the real Pico Loader without the cheat menu.
    bool parasiteOn;

    /// @brief "menu: auto" or "menu: DS force". Forced, a console in DSi mode switches to DS mode before the status
    ///        screen, and the game starts in DS mode too.
    bool forceDsMode;

    /// @brief "soft reset: game" or "soft reset: menu". After a soft reset, the game starts again right away, or the
    ///        status screen is shown first.
    bool menuAfterSoftReset;
} parasite_settings_t;

/// @brief Loads the settings file. If it is missing or not valid, it is created again with the default settings.
parasite_settings_t parasiteSettings_load();
