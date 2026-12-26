#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// What the launcher passed to the parasite, as if it were Pico Loader. It is copied before anything else, since it can
// be anywhere in main memory.
//
// Games that restart themselves (a soft reset, for example with L + R + Start + Select) also end up here: Pico Loader
// changes OS_ResetSystem of the game so that it boots /_pico/picoLoader7.bin and picoLoader9.bin again, which are those
// of the parasite. The soft reset of the cheat menu, which works in every game, does the same (see menu/softReset.h).
// Neither passes the DLDI driver or the path of the rom, so both come from the resident part of the cheat menu in the
// cheat list. If the game had no cheat menu, the real Pico Loader does the soft reset alone; the parasite then only
// loads it, with the driver in DspicoDriver.h.

/// @brief Returns whether the given rom path names the boot file of the DSpico (\see PARASITE_BOOT_FILE_NAME).
bool launcherData_isBootFile(const char* romPath, u32 maximumLength);

/// @brief Returns whether the cheat menu returns to Pico Launcher (\see PARASITE_CONSOLE_RESET_PATH), and clears that
///        request, so that the real Pico Loader does not take it for the path of a save file.
bool launcherData_takeConsoleReset();

/// @brief Returns whether the game was reset instead of started by the launcher, checked like Pico Loader does. The
///        launcher always passes the path of a rom, so data that an earlier game left in memory does not matter.
bool launcherData_isSoftReset();

/// @brief Copies the DLDI driver of the launcher to the memory after the mailbox. It stays relocated for its address
///        in the launcher. The driver may overlap the mailbox or the copy (the WRFUxxed exploit keeps it at
///        0x02000100), so it is copied with memmove and before the mailbox is cleared. Stores the size of the
///        copy in \p copySize. After a soft reset, the driver comes from the cheat list of the parasite. Returns
///        \c nullptr if there is no valid driver.
const void* launcherData_copyDldiDriver(u32& copySize);

/// @brief Copies the cheats passed by the launcher to the mailbox. After a soft reset of the game, Pico Loader passes
///        back the cheat list of the parasite: then only the enabled cheats after the marker are kept, without those of
///        the locked values, which end with the cheat search of the game.
void launcherData_copyCheats(parasite_mailbox_t* box);

/// @brief After a soft reset, copies where the rom is on the SD card from the cheat list of the parasite.
void launcherData_copyRomLocation(parasite_mailbox_t* box);
