#include "common.h"
#include <string.h>
#include "FileHelpers.h"
#include "MyCheats.h"

static bool writeSector(FIL* file, u32 offset, const my_cheats_t& cheats)
{
    UINT written;
    return f_lseek(file, offset) == FR_OK && f_write(file, &cheats, sizeof(cheats), &written) == FR_OK &&
        written == sizeof(cheats) && f_sync(file) == FR_OK;
}

/// @brief Looks for the cheats of the game. If there are none, \p cheats is empty and \p offset is the first free
///        sector, or the end of the file.
static void findCheats(FIL* file, const parasite_game_entry_t& game, my_cheats_t& cheats, u32& offset)
{
    // If the last write did not complete a sector, it is written again.
    const u32 end = f_size(file) & ~(sizeof(cheats) - 1);
    u32 freeOffset = end;
    for (offset = 0; offset < end; offset += sizeof(cheats))
    {
        // A sector that cannot be read could have cheats, so it is not free.
        if (!file_readAt(file, offset, &cheats, sizeof(cheats)))
            continue;
        if (!myCheats_isUsed(&cheats))
        {
            if (freeOffset == end)
                freeOffset = offset;
        }
        else if (cheats.gameCode == game.gameCode && cheats.headerCrc == game.headerCrc)
        {
            return;
        }
    }
    offset = freeOffset;
    memset(&cheats, 0, sizeof(cheats));
}

/// @brief Turns off the cheats that must not be on when the game starts. Returns whether there were any.
static bool turnOffCheats(my_cheats_t& cheats, bool softReset, bool dsiMode)
{
    bool changed = false;
    for (u32 i = 0; i < cheats.count; i++)
    {
        auto& cheat = cheats.cheats[i];
        bool sameMode = ((cheat.flags & MY_CHEAT_DSI_MODE) != 0) == dsiMode;
        if ((cheat.flags & MY_CHEAT_ENABLED) && !(softReset && sameMode))
        {
            cheat.flags &= ~MY_CHEAT_ENABLED;
            changed = true;
        }
    }
    return changed;
}

void myCheats_prepare(const parasite_mailbox_t* box, bool dsiMode, cheat_menu_data_t* data, my_cheats_t& cheats)
{
    data->myCheatsSector = 0;
    memset(&cheats, 0, sizeof(cheats));
    FIL file;
    if (!parasite_hasGame(box) || f_open(&file, MY_CHEATS_PATH, FA_OPEN_ALWAYS | FA_READ | FA_WRITE) != FR_OK)
        return;
    u32 offset;
    findCheats(&file, box->game, cheats, offset);
    // The menu cannot make the file longer.
    bool ok = offset + sizeof(cheats) <= f_size(&file) || writeSector(&file, offset, cheats);
    // If the cheats cannot be turned off in the file, the menu must not show them as on.
    if (ok && turnOffCheats(cheats, box->softReset, dsiMode))
        ok = writeSector(&file, offset, cheats);
    // Moving to the last byte of the sector makes FatFs find its cluster, also at the start of a cluster.
    if (ok && f_lseek(&file, offset + sizeof(cheats) - 1) == FR_OK)
    {
        const FATFS* fs = file.obj.fs;
        u32 sectorInCluster = offset / CHEAT_MENU_SECTOR_SIZE % fs->csize;
        data->myCheatsSector = fs->database + (file.clust - 2) * fs->csize + sectorInCluster;
        data->gameCode = box->game.gameCode;
        data->headerCrc = box->game.headerCrc;
    }
    f_close(&file);
    if (data->myCheatsSector == 0)
        memset(&cheats, 0, sizeof(cheats));
}
