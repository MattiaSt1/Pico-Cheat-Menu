#pragma once
#include "ParasiteDefinitions.h"

// The settings files of the parasite (\see PARASITE_SETTINGS_PATH), which can be changed on the settings screen and
// with any text editor. A game with settings of its own has a file in \see PARASITE_GAME_SETTINGS_PATH.

/// @brief Loads the settings for the game in parasite_mailbox_t::game to the mailbox. A setting that is missing in the
///        settings file, or whose line is not valid, has its default value. The file is then written again. In the file
///        of the game, such a setting has the value for all games.
void parasiteSettings_load(parasite_mailbox_t* box);

/// @brief Applies the settings requested by the settings screen to this start.
void parasiteSettings_apply(parasite_mailbox_t* box);

/// @brief Saves the settings in the mailbox. The files are written again as a whole. Returns false on an error.
bool parasiteSettings_save(const parasite_mailbox_t* box);
