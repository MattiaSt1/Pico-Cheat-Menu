#pragma once
#include "ParasiteDefinitions.h"

// The settings file of the parasite (\see PARASITE_SETTINGS_PATH), which can be changed on the settings screen and with
// any text editor. The games that are an exception to a setting are in a list of their own (see GameList.h).

/// @brief Loads the settings for the game in parasite_mailbox_t::game to the mailbox. A setting that is missing in the
///        settings file, or whose line is not valid, has its default value. The file is then written again.
void parasiteSettings_load(parasite_mailbox_t* box);

/// @brief Saves the settings in the mailbox. The settings file is written again as a whole. Returns false on an error.
bool parasiteSettings_save(const parasite_mailbox_t* box);
