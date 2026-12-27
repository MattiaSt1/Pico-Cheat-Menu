#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "ndsHeader.h"

// What the parasite reads from the rom of the game.

/// @brief Reads the first 512 bytes of the rom, its header. Returns false on an error.
bool gameRom_readHeader(void* header);

/// @brief Loads the icon and the title of the game for the status screen, if the rom has a banner.
void gameRom_loadBanner(parasite_mailbox_t* box, const nds_header_ntr_t* romHeader);

/// @brief Returns whether the game can use the Wi-Fi connections for games in DSi mode. It cannot use them in DS mode,
///        but the mode may still change on the status screen.
bool gameRom_supportsDsiMode(const parasite_mailbox_t* box);

/// @brief Returns whether the rom is DSiWare for DSi mode. Pico Loader cannot do a soft reset of it, since it would
///        need the path of the rom.
bool gameRom_isDsiWare(const nds_header_ntr_t* romHeader);

/// @brief Returns whether the game uses almost all of its arm7 main memory arena. Pico Loader places the cheat list
///        at the start of this arena, so with any cheat list, even a single small cheat, the arm7 of the game runs out
///        of memory and the game crashes at boot. The arm7 code is the same as in games that work, so this cannot be
///        told from the game's code: the games are listed by the first three characters of their game code.
bool gameRom_isArm7ArenaFull(const nds_header_ntr_t* romHeader);

/// @brief Returns whether the cheat menu can hook the game: its arm9 binary, decompressed if needed, contains
///        OS_IrqHandler in one of the known variants.
/// @param menuMemorySize Receives the size of the memory that the game has for the menu image, as the installer
///        determines it.
bool gameRom_isSupported(const nds_header_ntr_t* romHeader, u32& menuMemorySize);

/// @brief Returns the address where Pico Loader places the cheat list in DSi mode, or 0 if it cannot be determined.
///        Pico Loader finds OS_GetInitArenaLo in the arm7 binary of the game in the same way
///        (OsGetInitArenaLoPatch.cpp).
u32 gameRom_findDsiModeListAddress(const nds_header_ntr_t* romHeader);
