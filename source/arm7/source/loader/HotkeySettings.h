#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The file with the combination that opens the in-game menu (\see PARASITE_HOTKEY_PATH).

/// @brief Loads the combination. Returns the default one if the file is missing, truncated or invalid.
u32 hotkeySettings_load();

/// @brief Saves the combination requested by the hotkey editor of the ARM9 part and, on success, makes it the
///        combination of the resident part. The result is reported in parasite_mailbox_t::hotkeyStatus.
void hotkeySettings_save(parasite_mailbox_t* box);
