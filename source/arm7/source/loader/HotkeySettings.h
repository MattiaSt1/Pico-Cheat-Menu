#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The file with the combination that opens the in-game menu (\see PARASITE_HOTKEY_PATH).

/// @brief Loads the combination. A missing, truncated or invalid
///        file gives the default combination.
u32 hotkeySettings_load();

/// @brief Saves the combination requested by the hotkey editor of the arm9 part and, on success, makes it the
///        combination of the resident part. The result is reported in parasite_mailbox_t::hotkeyStatus.
void hotkeySettings_save(parasite_mailbox_t* box);
