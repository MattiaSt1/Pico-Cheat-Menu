#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "ndsHeader.h"

// What the parasite reads from the ROM of the game.

/// @brief Reads the first 512 bytes of the ROM, its header. Returns false on an error.
bool gameRom_readHeader(void* header);

/// @brief Finds the path of the ROM after a soft reset, since Pico Loader does not pass it. Requires that the header
///        has been read. It is saved on the SD card when the launcher starts the game.
void gameRom_findPath(parasite_mailbox_t* box);

/// @brief Returns the languages that the game probably has, as in parasite_mailbox_t::gameLanguages. A ROM does not
///        list them: the region in the game code determines which ones are possible, and the names of the files and the
///        titles in the banner show which of these exist. If they are not conclusive, all possible languages are
///        returned.
u32 gameRom_findLanguages(const nds_header_ntr_t* romHeader);

/// @brief Loads the icon and the title of the game for the status screen, if the ROM has a banner.
void gameRom_loadBanner(parasite_mailbox_t* box, const nds_header_ntr_t* romHeader);

/// @brief Returns whether the game supports DSi mode. The mode in which it starts can still change on the status
///        screen.
bool gameRom_supportsDsiMode(const parasite_mailbox_t* box);

/// @brief Returns whether the ROM is DSiWare for DSi mode. Pico Loader cannot do a soft reset of it, since it would
///        need the path of the ROM.
bool gameRom_isDsiWare(const nds_header_ntr_t* romHeader);

/// @brief Returns whether the ROM is homebrew: its ARM9 binary does not contain what the Nintendo SDK stores in every
///        game. Pico Loader does not run cheats in homebrew.
bool gameRom_isHomebrew(const nds_header_ntr_t* romHeader);

/// @brief Returns whether the game uses almost all of its ARM7 main memory arena. Pico Loader places the cheat list at
///        the start of this arena, so with any cheat list, even a single small cheat, the ARM7 of the game runs out of
///        memory and the game crashes at boot. The ARM7 code is the same as in games that work, so these games cannot
///        be detected. They are listed by the first three characters of their game code.
bool gameRom_isArm7ArenaFull(const nds_header_ntr_t* romHeader);

/// @brief Returns whether the cheat menu can hook the game: its ARM9 binary, decompressed if needed, contains
///        OS_IrqHandler in one of the known variants.
/// @param menuMemorySize Receives the size of the memory that the game has for the menu image, calculated as in the
///        installer.
bool gameRom_isSupported(const nds_header_ntr_t* romHeader, u32& menuMemorySize);

/// @brief Returns whether the installer can place the cheat list at the end of the main memory of a game in DSi mode
///        (\see cheat_menu_list_stub_t). This reads the ARM9 binary, unless \see gameRom_isSupported has done so.
bool gameRom_canMoveList(const nds_header_ntr_t* romHeader);

/// @brief Sets the result of \see gameRom_canMoveList, if it is known from the start before a soft reset.
void gameRom_setCanMoveList(bool canMove);

/// @brief Returns the address where Pico Loader places the cheat list in DSi mode, or 0 if it cannot be determined.
///        Pico Loader finds OS_GetInitArenaLo in the ARM7 binary of the game in the same way
///        (OsGetInitArenaLoPatch.cpp).
u32 gameRom_findDsiModeListAddress(const nds_header_ntr_t* romHeader);
