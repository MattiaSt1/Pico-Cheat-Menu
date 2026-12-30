#pragma once
#include <nds/ndstypes.h>
#include "MyCheatDefinitions.h"
#include "ParasiteDefinitions.h"

/// @brief Loads the cheats that the user has saved for the game, and finds the sector where the menu saves them. After
///        a soft reset, the cheats that were on stay on; otherwise all of them are turned off.
/// @param dsiMode Whether the game runs in DSi mode.
/// @param data Receives the sector and the game. The sector is 0 if the file cannot be used.
/// @param cheats Receives the cheats. The count is 0 if there are none.
void myCheats_prepare(const parasite_mailbox_t* box, bool dsiMode, cheat_menu_data_t* data, my_cheats_t& cheats);
