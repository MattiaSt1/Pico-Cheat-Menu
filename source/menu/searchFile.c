#include "searchFile.h"
#include "cheatMenuFile.h"

cheat_search_state_t gSearch __attribute__((aligned(32)));
static bool sLoaded;

bool searchFile_isAvailable(void)
{
    return gData->searchRunCount != 0;
}

u32 searchFile_getSectorCount(void)
{
    u32 count = 0;
    for (u32 i = 0; i < gData->searchRunCount; i++)
        count += gData->searchRuns[i].count;
    return count;
}

bool cheatSearch_transferSectors(u32 sector, u32 count, void* buffer, bool write)
{
    // The same cache maintenance as for the sectors of the database (see cheatData.c), since the driver may use DMA.
    // The buffer is either a buffer of the menu or the memory of the game, whose values are written to the snapshot.
    u32 size = count * CHEAT_MENU_SECTOR_SIZE;
    cheatmenu_cleanDataCache(buffer, size);
    bool ok = sectorRuns_transfer((const dldi_header_t*)gResident->dldiDriver, gData->searchRuns,
        gData->searchRunCount, sector, count, buffer, write);
    if (!write)
    {
        cheatmenu_cleanDataCache(buffer, size);
        cheatmenu_invalidateDataCache(buffer, size);
    }
    return ok;
}

bool searchFile_load(void)
{
    if (!sLoaded && searchFile_isAvailable() && cheatSearch_load(&gSearch))
        sLoaded = true;
    return sLoaded;
}

u32 searchFile_getLockCount(void)
{
    return sLoaded ? gSearch.lockCount : gResident->lockCheatCount;
}
