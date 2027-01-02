#pragma once
#include <nds/ndstypes.h>
#include <stdbool.h>

// The words that the ARM9 and the ARM7 of a game send to each other through the FIFO. The SDK keeps the functions that
// receive them in a table on each processor, one for each tag. The DNS hook and the Wi-Fi bridge find the table of the
// ARM7 and replace functions in it, so they work with all versions of the SDK. All of this runs on the ARM7.

#define REG_FIFO_CNT                (*(vu16*)0x04000184)
#define REG_FIFO_SEND               (*(vu32*)0x04000188)
#define FIFO_CNT_SEND_FULL          (1 << 1)

/// @brief The interrupt handler of the ARM7 of the game.
#define PXI_HOOK_IRQ_HANDLER        (*(vu32*)0x0380FFFC)
#define PXI_HOOK_IRQ_FIFO_RECEIVE   18

/// @brief The tags for which the ARM7 of the game has a function (OSSystemWork::pxiHandleChecker), one bit for each
///        tag. In DS mode, main memory is mirrored, so this address is valid for all games.
#define PXI_HANDLED_TAGS            (*(vu32*)0x02FFFF8C)
#define PXI_TAG_COUNT               32
#define PXI_TAG_NVRAM               4
#define PXI_TAG_WM                  10

/// @brief A command consists of several words. The low 16 bits of each word are its value.
#define PXI_COMMAND_FIRST_WORD      (1 << 25)
#define PXI_COMMAND_LAST_WORD       (1 << 24)

/// @brief How many words of a function are searched for the addresses that it uses.
#define PXI_HOOK_SEARCH_WORDS       128

typedef void (*pxi_callback_t)(u32 tag, u32 data, u32 error);

static inline bool pxiHook_isMainMemory(u32 address)
{
    return address >> 24 == 2;
}

/// @brief Returns whether the ARM7 of the game can have a table or an interrupt handler at the given address.
static inline bool pxiHook_isRam(u32 address)
{
    return pxiHook_isMainMemory(address) || (address >= 0x03000000 && address < 0x03810000 - PXI_TAG_COUNT * 4);
}

/// @brief Returns whether the ARM7 of the game can have a function at the given address. The wireless functions of many
///        games are in VRAM.
static inline bool pxiHook_isCode(u32 address)
{
    return pxiHook_isRam(address) || (address >= 0x06000000 && address < 0x06040000);
}

/// @brief Sends a word to the ARM9. The FIFO must not be full.
static inline void pxiHook_send(u32 tag, u32 data)
{
    REG_FIFO_SEND = (data << 6) | tag;
}

/// @brief Returns whether the table of the game is at the given address: it has a function for exactly those tags that
///        the ARM7 of the game announced to the ARM9.
static inline bool pxiHook_isTable(u32 address, u32 handledTags)
{
    if ((address & 3) || !pxiHook_isRam(address))
        return false;
    const u32* table = (const u32*)address;
    for (u32 i = 0; i < PXI_TAG_COUNT; i++)
    {
        if ((table[i] != 0) != ((handledTags >> i) & 1) || (table[i] != 0 && !pxiHook_isCode(table[i])))
            return false;
    }
    return true;
}

/// @brief Finds the table of the game, or returns 0. The interrupt handler uses the address of the table of interrupt
///        functions; the function for words from the ARM9 uses the address of the table that the hooks need.
static inline pxi_callback_t* pxiHook_findTable(u32 handledTags)
{
    u32 handler = PXI_HOOK_IRQ_HANDLER & ~3;
    if (!pxiHook_isRam(handler))
        return 0;
    for (u32 i = 0; i < PXI_HOOK_SEARCH_WORDS; i++)
    {
        u32 irqTable = ((const u32*)handler)[i];
        if ((irqTable & 3) || !pxiHook_isRam(irqTable))
            continue;
        u32 function = ((const u32*)irqTable)[PXI_HOOK_IRQ_FIFO_RECEIVE] & ~3;
        if (!pxiHook_isRam(function))
            continue;
        for (u32 j = 0; j < PXI_HOOK_SEARCH_WORDS; j++)
        {
            // The compiler may use the address of a variable next to the table.
            u32 address = ((const u32*)function)[j];
            for (u32 offset = 0; offset <= 8; offset += 4)
            {
                if (pxiHook_isTable(address + offset, handledTags))
                    return (pxi_callback_t*)(address + offset);
            }
        }
    }
    return 0;
}
