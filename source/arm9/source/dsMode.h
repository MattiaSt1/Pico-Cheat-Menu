#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The choice between DS mode and DSi mode for a game that supports both, on a DSi.

/// @brief Returns whether the console runs in DSi mode, checked like the real Pico Loader does.
static inline bool dsMode_isConsoleInDsiMode()
{
    return (*(vu16*)0x04004000 & 3) == 1; // SCFG_ROM
}

/// @brief Returns whether the game can start both in DS mode and in DSi mode. Games for the DS only and for the DSi
///        only have a single mode, and a console in DS mode cannot go back to DSi mode. After a soft reset, the mode
///        stays, since the game may have locked the registers that switch it.
static inline bool dsMode_canSelect(const parasite_mailbox_t* box)
{
    return !box->softReset && dsMode_isConsoleInDsiMode() && PARASITE_SUPPORTS_BOTH_MODES(box->romUnitCode);
}

/// @brief Switches the console to DS mode, together with the arm7 part (\see dsMode_switchArm7).
void dsMode_switchArm9();
