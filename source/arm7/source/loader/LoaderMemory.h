#pragma once
#include <nds/ndstypes.h>
#include "CheatMenuDefinitions.h"

// Memory for data that the arm9 part, the real Pico Loader or the game uses after the arm7 part.

/// @brief Rounds up to a multiple of 32, the alignment of everything that is reserved.
static inline u32 loaderMemory_align32(u32 value)
{
    return (value + 31) & ~31u;
}

/// @brief Rounds up to a multiple of the size of a sector of the SD card.
static inline u32 loaderMemory_alignToSector(u32 value)
{
    return (value + CHEAT_MENU_SECTOR_SIZE - 1) & ~(CHEAT_MENU_SECTOR_SIZE - 1);
}

/// @brief Allocates memory after the mailbox, 32-byte aligned, for data that the arm9 part or the real Pico Loader
///        uses. This memory is never freed. Returns \c nullptr if there is not enough room.
void* loaderMemory_reserve(u32 size);
