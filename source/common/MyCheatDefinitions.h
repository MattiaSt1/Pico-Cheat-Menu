#pragma once

// The cheats that the user saves from the results of the cheat search ("My cheats").
//
// The cheats of all games are in one file. It is an array of my_cheats_t, one sector for each game with cheats of its
// own. While a game runs there is no file system, so the parasite looks for the sector of the game when it starts, or
// for a free one, and passes it to the menu. A sector is only used once the menu has saved a cheat in it, and it is
// free again once the last cheat is deleted.
//
// A cheat stays on when the game is restarted, but it is off when the launcher starts the game: some games keep the
// value at another address the next time, where writing it before the game is ready could crash the game or damage its
// save data.

#include <nds/ndstypes.h>
#include "CheatMenuDefinitions.h"

/// @brief Path of the file on the SD card.
#define MY_CHEATS_PATH                  PARASITE_FOLDER_PATH "/mycheats.bin"

/// @brief Value of my_cheats_t::magic in a sector that is in use.
#define MY_CHEATS_MAGIC                 0x3143594D

/// @brief The longest name of a cheat, without the 0 at its end.
#define MY_CHEAT_NAME_LENGTH            21

/// @brief Bits of my_cheat_t::flags.
#define MY_CHEAT_ENABLED                (1 << 0)
/// @brief The cheat was found in DSi mode. The same game keeps its values elsewhere in DS mode.
#define MY_CHEAT_DSI_MODE               (1 << 1)

/// @brief A cheat that writes a value in every frame.
typedef struct
{
    /// @brief The address of the value, as the game sees it.
    u32 address;

    u32 value;

    /// @brief The size of the value in bytes: 1, 2 or 4.
    u8 size;

    u8 flags;

    /// @brief The name in ASCII, zero-terminated.
    char name[MY_CHEAT_NAME_LENGTH + 1];
} my_cheat_t;

/// @brief The cheats of a game, a sector of the file.
typedef struct
{
    u32 magic;

    /// @brief The game, as in parasite_game_entry_t.
    u32 gameCode;
    u32 headerCrc;

    u32 count;
    u32 reserved[4];
    my_cheat_t cheats[MY_CHEATS_MAX];
} my_cheats_t;

#ifdef __cplusplus
static_assert(sizeof(my_cheats_t) == CHEAT_MENU_SECTOR_SIZE, "The cheats of a game must fill a sector");
#else
_Static_assert(sizeof(my_cheats_t) == CHEAT_MENU_SECTOR_SIZE, "The cheats of a game must fill a sector");
#endif

/// @brief Returns whether a sector has cheats. Any other sector is free.
static inline bool myCheats_isUsed(const my_cheats_t* cheats)
{
    if (cheats->magic != MY_CHEATS_MAGIC || cheats->count == 0 || cheats->count > MY_CHEATS_MAX)
        return false;
    for (u32 i = 0; i < cheats->count; i++)
    {
        const my_cheat_t* cheat = &cheats->cheats[i];
        if ((cheat->size != 1 && cheat->size != 2 && cheat->size != 4) || (cheat->address & (cheat->size - 1)) ||
            cheat->address < CHEAT_SEARCH_MEMORY_START ||
            cheat->address >= CHEAT_SEARCH_MEMORY_START + CHEAT_SEARCH_MEMORY_SIZE_DSI ||
            cheat->name[MY_CHEAT_NAME_LENGTH] != 0)
            return false;
    }
    return true;
}
