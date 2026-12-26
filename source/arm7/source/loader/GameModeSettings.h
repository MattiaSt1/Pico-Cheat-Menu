#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "ndsHeader.h"

// The file with the games that start in DS mode on a console in DSi mode (\see PARASITE_DS_MODE_PATH).

/// @brief Returns the entry of the given game in \see PARASITE_DS_MODE_PATH.
parasite_mode_entry_t gameModeSettings_getEntry(const nds_header_ntr_t* romHeader);

/// @brief Returns whether the given game was set to start in DS mode.
bool gameModeSettings_load(const parasite_mode_entry_t& game);

/// @brief Saves whether the given game starts in DS mode. Only the entry of the game is written, so that a failed write
///        does not change the other games. If saving fails, the choice still applies to this start.
void gameModeSettings_save(const parasite_mode_entry_t& game, bool startInDsMode);
