#include "common.h"
#include "ParasiteDefinitions.h"
#include "FileHelpers.h"
#include "GameModeSettings.h"

parasite_mode_entry_t gameModeSettings_getEntry(const nds_header_ntr_t* romHeader)
{
    return { romHeader->gameCode, romHeader->headerCrc };
}

bool gameModeSettings_load(const parasite_mode_entry_t& game)
{
    FIL file;
    if (f_open(&file, PARASITE_DS_MODE_PATH, FA_READ) != FR_OK)
        return false;
    bool found = false;
    parasite_mode_entry_t entry;
    for (u32 offset = 0; !found && file_readAt(&file, offset, &entry, sizeof(entry)); offset += sizeof(entry))
        found = entry.gameCode == game.gameCode && entry.headerCrc == game.headerCrc;
    f_close(&file);
    return found;
}

void gameModeSettings_save(const parasite_mode_entry_t& game, bool startInDsMode)
{
    FIL file;
    if (f_open(&file, PARASITE_DS_MODE_PATH, FA_OPEN_ALWAYS | FA_READ | FA_WRITE) != FR_OK)
        return;
    // The entry of the game, or else the first free entry, or else a new one at the end.
    parasite_mode_entry_t entry;
    u32 freeOffset = ~0u;
    u32 offset = 0;
    bool found = false;
    while (file_readAt(&file, offset, &entry, sizeof(entry)))
    {
        found = entry.gameCode == game.gameCode && entry.headerCrc == game.headerCrc;
        if (found)
            break;
        if (freeOffset == ~0u && entry.gameCode == 0 && entry.headerCrc == 0)
            freeOffset = offset;
        offset += sizeof(entry);
    }
    if (found != startInDsMode)
    {
        entry = startInDsMode ? game : parasite_mode_entry_t { 0, 0 };
        if (startInDsMode && freeOffset != ~0u)
            offset = freeOffset;
        UINT written;
        if (f_lseek(&file, offset) == FR_OK)
            f_write(&file, &entry, sizeof(entry), &written);
    }
    f_close(&file);
}
