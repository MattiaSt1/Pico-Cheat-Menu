#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// What the launcher passed to the parasite, as if it were Pico Loader. It is copied before anything else, since it can
// be anywhere in main memory.

/// @brief Returns whether the given rom path names the boot file of the DSpico (\see PARASITE_BOOT_FILE_NAME).
bool launcherData_isBootFile(const char* romPath, u32 maximumLength);

/// @brief Copies the DLDI driver of the launcher to the memory after the mailbox. It stays relocated for its address
///        in the launcher. The driver may overlap the mailbox or the copy (the WRFUxxed exploit keeps it at
///        0x02000100), so it is copied with memmove and before the mailbox is cleared. Stores the size of the
///        copy in \p copySize. Returns \c nullptr if there is no valid driver.
const void* launcherData_copyDldiDriver(u32& copySize);

/// @brief Copies the cheats passed by the launcher to the mailbox. After a soft reset of the game, Pico Loader passes
///        back the cheat list of the parasite: then only the enabled cheats after the marker are kept, without those of
///        the locked values, which end with the cheat search of the game.
void launcherData_copyCheats(parasite_mailbox_t* box);
