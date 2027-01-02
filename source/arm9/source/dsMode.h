#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "ndsHeader.h"

// The choice between DS mode and DSi mode for a game that supports both, on a DSi.

/// @brief Returns whether the console runs in DSi mode, checked like the real Pico Loader does.
static inline bool dsMode_isConsoleInDsiMode()
{
    return (*(vu16*)0x04004000 & 3) == 1; // SCFG_ROM
}

/// @brief Returns whether the game could start both in DS mode and in DSi mode. Games for the DS only and for the DSi
///        only have a single mode, and a console in DS mode, even if the settings forced it, cannot return to DSi mode.
///        After a soft reset, the mode stays, since the game may have locked the registers that switch it.
static inline bool dsMode_hasBothModes(const parasite_mailbox_t* box)
{
    return !box->softReset && dsMode_isConsoleInDsiMode() && PARASITE_SUPPORTS_BOTH_MODES(box->romUnitCode);
}

/// @brief Returns whether the console switches to DS mode for a game that would start in DSi mode otherwise.
static inline bool dsMode_isChosen(const parasite_mailbox_t* box)
{
    return dsMode_hasBothModes(box) && box->startInDsMode;
}

/// @brief Returns whether the game starts in DSi mode.
static inline bool dsMode_startsInDsiMode(const parasite_mailbox_t* box)
{
    return dsMode_isConsoleInDsiMode() && (box->romUnitCode & NDS_HEADER_UNIT_CODE_SUPPORTS_DSI_MODE) &&
        !dsMode_isChosen(box);
}

/// @brief Changes the clock of the ARM9 to 134 MHz or to the 67 MHz of a DS. The registers of the DSi must not be
///        locked yet.
void dsMode_setCpuClock(bool cpuBoost);

/// @brief Gives the part A of the shared TWL WRAM to the ARM7, for the Wi-Fi bridge (see WifiBridgeDefinitions.h).
void dsMode_giveWramToArm7();

/// @brief Switches the console to DS mode, together with the ARM7 part (\see dsMode_switchArm7).
/// @param cpuBoost Whether the ARM9 runs at 134 MHz in DS mode instead of 67 MHz.
void dsMode_switchArm9(bool cpuBoost);
