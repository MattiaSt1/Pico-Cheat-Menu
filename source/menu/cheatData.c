#include "cheatData.h"
#include "../include/picoLoader7.h"
#include "cheatMenuFile.h"
#include "cheatSearch.h"
#include "myCheats.h"

#define SECTOR_CACHE_SIZE       4

/// @brief Large enough for the cheat search as well, which uses this memory while it runs.
_Static_assert(SECTOR_CACHE_SIZE * CHEAT_MENU_SECTOR_SIZE >= CHEAT_SEARCH_BITS_SIZE, "The result bits must fit");

static u8 sSectorCache[SECTOR_CACHE_SIZE][CHEAT_MENU_SECTOR_SIZE] __attribute__((aligned(32)));
static u32 sSectorCacheTags[SECTOR_CACHE_SIZE]; // block sector + 1, or 0 if the slot is empty
static u32 sSectorCacheNext;

/// @brief Whether the database could not be read.
static bool sError;

bool cheatData_hasError(void)
{
    return sError;
}

bool cheatData_takeError(void)
{
    bool error = sError;
    sError = false;
    return error;
}

void cheatData_setError(void)
{
    sError = true;
}

void* cheatData_getCacheMemory(u32* sectors)
{
    memset(sSectorCacheTags, 0, sizeof(sSectorCacheTags));
    *sectors = SECTOR_CACHE_SIZE;
    return sSectorCache;
}

/// @brief Returns the given sector of the game's block in usrcheat.dat, counted from the first sector of the block,
///        through the sector cache. Returns NULL and remembers the error if the sector cannot be read.
static const u8* getBlockSector(u32 blockSector)
{
    for (u32 i = 0; i < SECTOR_CACHE_SIZE; i++)
    {
        if (sSectorCacheTags[i] == blockSector + 1)
            return sSectorCache[i];
    }

    u32 sector = blockSector;
    for (u32 i = 0; i < gData->sectorRunCount; i++)
    {
        const cheat_menu_sector_run_t* run = &gData->sectorRuns[i];
        if (sector >= run->count)
        {
            sector -= run->count;
            continue;
        }
        u32 slot = sSectorCacheNext;
        sSectorCacheNext = (slot + 1) % SECTOR_CACHE_SIZE;
        sSectorCacheTags[slot] = 0;
        // The driver may copy the data with the CPU or with DMA. Cleaning the cache before the transfer prevents dirty
        // lines from being written back over the data later; cleaning and invalidating it afterwards keeps the data
        // that the CPU wrote and makes the data written by DMA visible.
        const dldi_header_t* driver = (const dldi_header_t*)gResident->dldiDriver;
        cheatmenu_cleanDataCache(sSectorCache[slot], CHEAT_MENU_SECTOR_SIZE);
        if (!((dldi_read_func_t)driver->readSectorsFuncAddress)(run->sector + sector, 1, sSectorCache[slot]))
            break;
        cheatmenu_cleanDataCache(sSectorCache[slot], CHEAT_MENU_SECTOR_SIZE);
        cheatmenu_invalidateDataCache(sSectorCache[slot], CHEAT_MENU_SECTOR_SIZE);
        sSectorCacheTags[slot] = blockSector + 1;
        return sSectorCache[slot];
    }
    sError = true;
    return NULL;
}

/// @brief Reads the byte at the given offset of the game's block. Returns false and remembers the error on failure.
static bool readByte(u32 offset, u8* value)
{
    if (offset >= gData->blockSize)
    {
        sError = true;
        return false;
    }
    u32 position = offset + gData->blockSectorOffset;
    const u8* sector = getBlockSector(position / CHEAT_MENU_SECTOR_SIZE);
    if (!sector)
        return false;
    *value = sector[position % CHEAT_MENU_SECTOR_SIZE];
    return true;
}

/// @brief Reads the little-endian word at the given offset of the game's block. Returns false on failure.
static bool readWord(u32 offset, u32* value)
{
    u32 result = 0;
    for (u32 i = 0; i < 4; i++)
    {
        u8 byte;
        if (!readByte(offset + i, &byte))
            return false;
        result |= (u32)byte << (i * 8);
    }
    *value = result;
    return true;
}

bool cheatData_skipString(u32* offset, u32 end)
{
    u8 c;
    do
    {
        if (*offset >= end)
        {
            sError = true;
            return false;
        }
        if (!readByte((*offset)++, &c))
            return false;
    } while (c != 0);
    return true;
}

u32 cheatData_readUtf8(u32* offset, u32 end)
{
    u8 c;
    if (*offset >= end || !readByte(*offset, &c))
        return 0;
    (*offset)++;
    if (c < 0x80)
        return c;
    u32 count = c >= 0xC2 && c <= 0xDF ? 1 : (c >= 0xE0 && c <= 0xEF ? 2 : (c >= 0xF0 && c <= 0xF4 ? 3 : 0));
    if (count == 0)
        return '?';
    u32 codePoint = c & (0x3F >> count);
    for (u32 i = 0; i < count; i++)
    {
        if (*offset >= end || !readByte(*offset, &c) || (c & 0xC0) != 0x80)
            return '?';
        (*offset)++;
        codePoint = (codePoint << 6) | (c & 0x3F);
    }
    // Overlong encodings, surrogates and values beyond Unicode are invalid.
    static const u32 sMinimum[] = { 0x80, 0x800, 0x10000 };
    if (codePoint < sMinimum[count - 1] || codePoint > 0x10FFFF || (codePoint >= 0xD800 && codePoint <= 0xDFFF))
        return '?';
    return codePoint;
}

/// @brief ASCII replacements for the Latin-1 characters 0xC0-0xFF, which the font does not have (letters lose their
///        accents).
static const char sLatin1ToAscii[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";

char cheatData_toDisplayChar(u32 codePoint)
{
    if (codePoint < 0x7F)
        return (char)codePoint;
    if (codePoint >= 0xC0 && codePoint <= 0xFF)
        return sLatin1ToAscii[codePoint - 0xC0];
    return '?';
}

/// @brief Reads the zero-terminated UTF-8 name at the given offset for display, at most maxLength characters. Returns
///        its length.
static u32 readName(u32 offset, char* dst, u32 maxLength)
{
    u32 length = 0;
    u32 c;
    while (length < maxLength && (c = cheatData_readUtf8(&offset, gData->blockSize)) != 0)
        dst[length++] = cheatData_toDisplayChar(c);
    dst[length] = 0;
    return length;
}

u32 cheatData_getItemOffset(u32 item)
{
    const void* offsets = menuState_getDataPart(gData->itemOffsetsOffset);
    if (gData->itemOffsetShift)
        return ((const u16*)offsets)[item] << gData->itemOffsetShift;
    return ((const u32*)offsets)[item];
}

u32 cheatData_getItemEnd(u32 item)
{
    return item + 1 < gData->itemCount ? cheatData_getItemOffset(item + 1) : gData->blockSize;
}

u32 cheatData_getItemFlags(u32 item)
{
    u32 flags = 0;
    readWord(cheatData_getItemOffset(item), &flags);
    return flags;
}

u32 cheatData_getFolderSize(u32 folderItem, u32 flags)
{
    u32 size = flags & ITEM_SIZE_MASK;
    u32 maximum = gData->itemCount - folderItem - 1;
    return size < maximum ? size : maximum;
}

u32 cheatData_readItemName(u32 item, char* dst, u32 maxLength)
{
    return readName(cheatData_getItemOffset(item) + 4, dst, maxLength);
}

/// @brief Returns the number of opcode words of the given cheat item and stores the offset of the first one in *offset.
///        Returns 0 if the cheat has no opcodes or cannot be read (which is remembered as an error).
static u32 findCheatOpcodes(u32 item, u32* offset)
{
    u32 end = cheatData_getItemEnd(item);
    *offset = cheatData_getItemOffset(item) + 4;
    // The name and the note are followed by the number of opcode words, aligned to 4 bytes from the start of the block.
    if (!cheatData_skipString(offset, end) || !cheatData_skipString(offset, end))
        return 0;
    *offset = (*offset + 3) & ~3;
    u32 wordCount;
    if (!readWord(*offset, &wordCount))
        return 0;
    *offset += 4;
    if ((wordCount & 1) || *offset > end || wordCount > (end - *offset) / 4)
    {
        sError = true;
        return 0;
    }
    return wordCount;
}

u32 cheatData_readOpcodes(u32 item, u32* dst, u32 maxWords)
{
    u32 offset;
    u32 wordCount = findCheatOpcodes(item, &offset);
    if (wordCount > maxWords)
        return OPCODES_DO_NOT_FIT;
    for (u32 i = 0; i < wordCount; i++)
    {
        if (!readWord(offset + i * 4, &dst[i]))
            return 0;
    }
    return wordCount;
}

u32 cheatData_getMyFolder(void)
{
    return gData->itemCount + gData->extraCheatCount;
}

bool cheatData_isEnabled(u32 index)
{
    if (index > cheatData_getMyFolder())
        return myCheats_isEnabled(index - cheatData_getMyFolder() - 1);
    const u8* bits = (const u8*)menuState_getDataPart(gData->enabledBitsOffset);
    return (bits[index >> 3] >> (index & 7)) & 1;
}

/// @brief Returns the size of the given cheat in the cheat list: its length and its opcodes.
static u32 getCheatSize(u32 index)
{
    if (index < gData->itemCount)
    {
        u32 offset;
        return 4 + findCheatOpcodes(index, &offset) * 4;
    }
    const u8* extraCheat = (const u8*)menuState_getDataPart(gData->extraCheatsOffset);
    for (u32 i = gData->itemCount; i < index; i++)
        extraCheat += 4 + ((const pload_cheat_t*)extraCheat)->length;
    return 4 + ((const pload_cheat_t*)extraCheat)->length;
}

void cheatData_setEnabled(u32 index, bool enabled)
{
    if (cheatData_isEnabled(index) == enabled)
        return;
    if (index > cheatData_getMyFolder())
    {
        myCheats_setEnabled(index - cheatData_getMyFolder() - 1, enabled);
        return;
    }
    u8* bits = (u8*)menuState_getDataPart(gData->enabledBitsOffset);
    bits[index >> 3] ^= 1 << (index & 7);
    u32 size = getCheatSize(index);
    u32* total = &gData->enabledCheatsSize;
    if (enabled)
        *total += size;
    else
        *total -= size < *total ? size : *total; // the size may have been smaller, if the cheat could not be read
}

void cheatData_disableAll(void)
{
    memset(menuState_getDataPart(gData->enabledBitsOffset), 0, (gData->itemCount + gData->extraCheatCount + 7) >> 3);
    gData->enabledCheatsSize = 0;
    for (u32 i = 0; i < myCheats_getCount(); i++)
        myCheats_setEnabled(i, false);
}

bool cheatData_save(void)
{
    u32 bytes = (gData->persistentSize + CHEAT_MENU_SECTOR_SIZE - 1) & ~(CHEAT_MENU_SECTOR_SIZE - 1);
    cheatmenu_cleanDataCache(gData, bytes);
    return cheatMenuFile_transfer(gResident, cheatmenu_header.dataOffset / CHEAT_MENU_SECTOR_SIZE,
        bytes / CHEAT_MENU_SECTOR_SIZE, gData, true);
}
