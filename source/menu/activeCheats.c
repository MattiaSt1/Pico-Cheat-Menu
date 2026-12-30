#include "activeCheats.h"
#include "../include/picoLoader7.h"
#include "cheatData.h"
#include "myCheats.h"
#include "searchFile.h"

// Cheat preprocessing, the same as in arm7/source/loader/CheatPreprocessor.cpp: some cheats contain hacks that modify
// the cheat engine of other cheat devices. They are replaced by the equivalent features of the Pico Loader engine.

static int findOpcode(const pload_cheat_opcode_t* opcodes, int start, int count, u32 a, u32 b)
{
    for (int i = start; i < count; i++)
    {
        if (opcodes[i].a == a && opcodes[i].b == b)
            return i;
    }
    return -1;
}

static void setNop(pload_cheat_opcode_t* opcode)
{
    opcode->a = 0xD4000000;
    opcode->b = 0;
}

/// @brief Replaces the hack that starts with the opcode (startA, startB) and ends with (endA, endB) with nops, and
///        modifies the first opcode in between whose first word is opcodeA.
static void patchHack(pload_cheat_opcode_t* opcodes, int count, u32 startA, u32 startB, u32 endA, u32 endB,
    u32 opcodeA, u32 orValue, u32 subtractValue)
{
    int start = findOpcode(opcodes, 0, count, startA, startB);
    if (start < 0)
        return;
    setNop(&opcodes[start++]);
    int end = findOpcode(opcodes, start, count, endA, endB);
    int searchEnd = end < 0 ? count : end;
    for (int i = start; i < searchEnd; i++)
    {
        if (opcodes[i].a == opcodeA)
        {
            opcodes[i].a = (opcodes[i].a | orValue) - subtractValue;
            break;
        }
    }
    if (end >= 0)
        setNop(&opcodes[end]);
}

static void preprocessCheat(pload_cheat_opcode_t* opcodes, int count)
{
    // Hacks that modify the 0xD4 handler, replaced by the custom data operations of the cheat engine.
    patchHack(opcodes, count, 0x023FE424, 0xE1833004, 0x023FE424, 0xE0833004, 0xD4000000, 1, 0);
    patchHack(opcodes, count, 0x023FE424, 0xE0033004, 0x023FE424, 0xE0833004, 0xD4000000, 2, 0);
    patchHack(opcodes, count, 0x023FE424, 0xE0833004, 0x023FE424, 0xE0833004, 0xD4000000, 0, 0);
    int dbFix = findOpcode(opcodes, 0, count, 0x023FE4D8, 0x0A000003);
    if (dbFix >= 0)
        setNop(&opcodes[dbFix]);
    // Assembly cheats written for the Action Replay DS: the 0x0E code becomes 0xC2 in ARM mode.
    patchHack(opcodes, count, 0x023FE074, 0x012FFF11, 0x023FE074, 0xE3520003, 0xE0000000, 0, 0x1E000000);
}

u32 activeCheats_getCapacity(void)
{
    return gResident->list->marker[5] - sizeof(cheat_menu_list_header_t);
}

u32 activeCheats_getUsedSize(void)
{
    return gData->enabledCheatsSize + (searchFile_getLockCount() + myCheats_getEnabledCount()) * VALUE_CHEAT_SIZE;
}

bool activeCheats_update(u32* numberOfCheats)
{
    cheat_menu_list_header_t* list = gResident->list;
    u8* cheats = (u8*)(list + 1);
    u32 capacity = activeCheats_getCapacity();
    u32 used = 0;
    u32 count = 0;
    bool allFit = true;
    if (searchFile_load())
    {
        used = cheatSearch_writeLockCheats(&gSearch, cheats, capacity, &count);
        gResident->lockCheatCount = count;
    }
    else
    {
        count = gResident->lockCheatCount;
        used = count * VALUE_CHEAT_SIZE;
    }
    // The parasite reads the numbers after a soft reset, on the ARM7.
    u32 myCheatCount;
    used += myCheats_writeCheats(cheats + used, capacity - used, &myCheatCount);
    count += myCheatCount;
    allFit = myCheatCount == myCheats_getEnabledCount();
    gResident->myCheatCount = myCheatCount;
    cheatmenu_cleanDataCache(gResident, sizeof(*gResident));
    for (u32 item = 0; item < gData->itemCount; item++)
    {
        if (!cheatData_isEnabled(item))
            continue;
        pload_cheat_t* cheat = (pload_cheat_t*)(cheats + used);
        u32 maxWords = capacity - used >= 4 ? (capacity - used - 4) / 4 : 0;
        u32 wordCount = cheatData_readOpcodes(item, (u32*)cheat->opcodes, maxWords);
        if (wordCount == OPCODES_DO_NOT_FIT)
        {
            allFit = false;
            continue;
        }
        // Skip cheats without opcodes.
        if (wordCount == 0)
            continue;
        cheat->length = wordCount * 4;
        preprocessCheat(cheat->opcodes, wordCount / 2);
        used += 4 + cheat->length;
        count++;
    }

    // The extra cheats are stored in the cheat menu data, already preprocessed.
    const u8* extraCheat = (const u8*)menuState_getDataPart(gData->extraCheatsOffset);
    for (u32 i = 0; i < gData->extraCheatCount; i++)
    {
        u32 size = 4 + ((const pload_cheat_t*)extraCheat)->length;
        if (cheatData_isEnabled(gData->itemCount + i))
        {
            if (size <= capacity - used)
            {
                memcpy(cheats + used, extraCheat, size);
                used += size;
                count++;
            }
            else
            {
                allFit = false;
            }
        }
        extraCheat += size;
    }

    // The cheat engine runs on the ARM7, which does not see the data cache of the ARM9.
    cheatmenu_cleanDataCache(cheats, used);
    // The marker stays the first cheat.
    *numberOfCheats = 1 + count;
    return allFit;
}
