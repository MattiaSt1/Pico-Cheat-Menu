#pragma once
#include <nds/ndstypes.h>
#include "CheatDatabase.h"
#include "CheatMenuDefinitions.h"

// The files that the in-game menu uses: the cheat menu file with the menu image, and the cheat search file.

/// @brief Builds the menu image: the menu code, followed by the cheat menu data of the game at a sector boundary.
const u8* menuFiles_buildImage(const CheatDatabase& database, const pload_cheats_t* processedCheats, u32& imageSize);

/// @brief Writes the menu image to the cheat menu file, which gets its full size, and stores the sector runs of the
///        file in the resident part.
bool menuFiles_writeImage(const u8* image, u32 imageSize, cheat_menu_resident_t* resident);

/// @brief Prepares the cheat search file for the menu. The cheat search is optional: if the file cannot be prepared,
///        the menu has no cheat search and the SD card keeps its free space.
void menuFiles_prepareSearch(cheat_menu_data_t* data, u32 imageSize);

/// @brief Finds the two files of the parasite, which the menu needs to start the game again or to return to Pico
///        Launcher. If a file is missing or too fragmented, the menu cannot do either.
/// @param isDsiWare Whether the game is DSiWare, which Pico Loader cannot start again.
/// @param launcherExists Whether the boot file of the DSpico is on the SD card.
void menuFiles_prepareSoftReset(cheat_menu_data_t* data, bool isDsiWare, bool launcherExists);
