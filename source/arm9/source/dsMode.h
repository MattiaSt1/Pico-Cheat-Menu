#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The choice between DS mode and DSi mode for a game that supports both, on a DSi.

/// @brief Returns whether the console runs in DSi mode, checked like the real Pico Loader does.
static inline bool dsMode_isConsoleInDsiMode()
{
    return (*(vu16*)0x04004000 & 3) == 1; // SCFG_ROM
}

/// @brief Returns whether the game could start both in DS mode and in DSi mode. Games for the DS only and for the DSi
///        only have a single mode, and a console in DS mode cannot go back to DSi mode. After a soft reset, the mode
///        stays, since the game may have locked the registers that switch it.
static inline bool dsMode_hasBothModes(const parasite_mailbox_t* box)
{
    return !box->softReset && dsMode_isConsoleInDsiMode() && PARASITE_SUPPORTS_BOTH_MODES(box->romUnitCode);
}

/// @brief Returns whether the mode of the game can be selected: the settings do not force DS mode.
static inline bool dsMode_canSelect(const parasite_mailbox_t* box)
{
    return dsMode_hasBothModes(box) && box->settings[SETTING_GAME_MODE] == GAME_MODE_AUTO;
}

/// @brief Returns whether the console switches to DS mode for a game that would start in DSi mode otherwise.
static inline bool dsMode_isChosen(const parasite_mailbox_t* box)
{
    return dsMode_hasBothModes(box) && (box->startInDsMode || box->settings[SETTING_GAME_MODE] == GAME_MODE_FORCE_DS);
}

/// @brief Changes the clock of the arm9 to 134 MHz or to the 67 MHz of a DS. The registers of the DSi must not be
///        locked yet.
void dsMode_setCpuClock(bool cpuBoost);

/// @brief Switches the console to DS mode, together with the arm7 part (\see dsMode_switchArm7).
/// @param cpuBoost Whether the arm9 runs at 134 MHz in DS mode instead of 67 MHz.
void dsMode_switchArm9(bool cpuBoost);
