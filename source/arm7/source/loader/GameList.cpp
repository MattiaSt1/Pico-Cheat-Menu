#include "common.h"
#include "ParasiteDefinitions.h"
#include "FileHelpers.h"
#include "GameList.h"

static bool isFree(const parasite_game_entry_t& entry)
{
    return entry.gameCode == 0 && entry.headerCrc == 0;
}

parasite_game_entry_t gameList_getEntry(const nds_header_ntr_t* romHeader)
{
    return { romHeader->gameCode, romHeader->headerCrc };
}

/// @brief Looks for an entry from the start of the file. Returns false if it is not there; \p offset is then the end of
///        the list.
static bool findEntry(FIL* file, const parasite_game_entry_t& wanted, u32& offset)
{
    parasite_game_entry_t entry;
    for (offset = 0; file_readAt(file, offset, &entry, sizeof(entry)); offset += sizeof(entry))
    {
        if (entry.gameCode == wanted.gameCode && entry.headerCrc == wanted.headerCrc)
            return true;
    }
    return false;
}

bool gameList_contains(const char* path, const parasite_game_entry_t& game)
{
    FIL file;
    if (isFree(game) || f_open(&file, path, FA_READ) != FR_OK)
        return false;
    u32 offset;
    bool found = findEntry(&file, game, offset);
    f_close(&file);
    return found;
}

bool gameList_set(const char* path, const parasite_game_entry_t& game, bool listed)
{
    if (isFree(game))
        return false;
    FIL file;
    if (f_open(&file, path, FA_OPEN_ALWAYS | FA_READ | FA_WRITE) != FR_OK)
        return false;
    const parasite_game_entry_t freeEntry = { 0, 0 };
    u32 offset;
    bool saved = true;
    if (findEntry(&file, game, offset) != listed)
    {
        // A new entry takes the place of the first free one, or else comes at the end.
        if (listed)
            findEntry(&file, freeEntry, offset);
        UINT written;
        saved = f_lseek(&file, offset) == FR_OK &&
            f_write(&file, listed ? &game : &freeEntry, sizeof(game), &written) == FR_OK && written == sizeof(game);
    }
    return f_close(&file) == FR_OK && saved;
}
