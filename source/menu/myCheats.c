#include "myCheats.h"
#include "cheatMenuFile.h"

static my_cheats_t sCheats __attribute__((aligned(32)));
static bool sAvailable;
static bool sChanged;

/// @brief Reads or writes the sector of the game, with the same cache maintenance as in searchFile.c.
static bool transfer(bool write)
{
    const cheat_menu_sector_run_t run = { gData->myCheatsSector, 1 };
    cheatmenu_cleanDataCache(&sCheats, sizeof(sCheats));
    bool ok = sectorRuns_transfer((const dldi_header_t*)gResident->dldiDriver, &run, 1, 0, 1, &sCheats, write);
    if (!write)
    {
        cheatmenu_cleanDataCache(&sCheats, sizeof(sCheats));
        cheatmenu_invalidateDataCache(&sCheats, sizeof(sCheats));
    }
    return ok;
}

bool myCheats_load(void)
{
    if (gData->myCheatsSector == 0)
        return true;
    sAvailable = transfer(false);
    // A free sector can have the deleted cheats of another game.
    if (!sAvailable || !myCheats_isUsed(&sCheats) || sCheats.gameCode != gData->gameCode ||
        sCheats.headerCrc != gData->headerCrc)
        memset(&sCheats, 0, sizeof(sCheats));
    return sAvailable;
}

bool myCheats_isAvailable(void)
{
    return sAvailable;
}

bool myCheats_save(void)
{
    sCheats.magic = MY_CHEATS_MAGIC;
    sCheats.gameCode = gData->gameCode;
    sCheats.headerCrc = gData->headerCrc;
    bool ok = transfer(true);
    if (ok)
        sChanged = false;
    return ok;
}

bool myCheats_saveChanges(void)
{
    return !sChanged || myCheats_save();
}

u32 myCheats_getCount(void)
{
    return sCheats.count;
}

u32 myCheats_getEnabledCount(void)
{
    u32 count = 0;
    for (u32 i = 0; i < sCheats.count; i++)
        count += myCheats_isEnabled(i);
    return count;
}

const my_cheat_t* myCheats_get(u32 index)
{
    return &sCheats.cheats[index];
}

int myCheats_find(u32 address)
{
    for (u32 i = 0; i < sCheats.count; i++)
    {
        if (sCheats.cheats[i].address == address && myCheats_isForCurrentMode(i))
            return i;
    }
    return -1;
}

bool myCheats_isForCurrentMode(u32 index)
{
    return ((sCheats.cheats[index].flags & MY_CHEAT_DSI_MODE) != 0) == (gResident->dsiMode != 0);
}

bool myCheats_isEnabled(u32 index)
{
    return sCheats.cheats[index].flags & MY_CHEAT_ENABLED;
}

void myCheats_setEnabled(u32 index, bool enabled)
{
    if (myCheats_isEnabled(index) == enabled)
        return;
    sCheats.cheats[index].flags ^= MY_CHEAT_ENABLED;
    sChanged = true;
}

void myCheats_add(const char* name, u32 address, u32 value, u32 size, bool enabled)
{
    u32 index = sCheats.count++;
    my_cheat_t* cheat = &sCheats.cheats[index];
    cheat->address = address;
    cheat->value = value;
    cheat->size = size;
    cheat->flags = (enabled ? MY_CHEAT_ENABLED : 0) | (gResident->dsiMode ? MY_CHEAT_DSI_MODE : 0);
    myCheats_setName(index, name);
}

void myCheats_remove(u32 index)
{
    sCheats.count--;
    for (u32 i = index; i < sCheats.count; i++)
        sCheats.cheats[i] = sCheats.cheats[i + 1];
}

void myCheats_setName(u32 index, const char* name)
{
    char* dst = sCheats.cheats[index].name;
    u32 length = stringLength(name);
    if (length > MY_CHEAT_NAME_LENGTH)
        length = MY_CHEAT_NAME_LENGTH;
    memset(dst, 0, MY_CHEAT_NAME_LENGTH + 1);
    memcpy(dst, name, length);
}

void myCheats_setValue(u32 index, u32 value)
{
    sCheats.cheats[index].value = value;
}

u32 myCheats_writeCheats(u8* dst, u32 capacity, u32* count)
{
    u32 used = 0;
    *count = 0;
    for (u32 i = 0; i < sCheats.count && capacity - used >= VALUE_CHEAT_SIZE; i++)
    {
        const my_cheat_t* cheat = &sCheats.cheats[i];
        if (!myCheats_isEnabled(i))
            continue;
        valueCheat_write((u32*)(dst + used), cheat->address, cheat->value, cheat->size);
        used += VALUE_CHEAT_SIZE;
        (*count)++;
    }
    return used;
}
