#pragma once
#include <stdbool.h>
#include "DnsHookDefinitions.h"

// The copy of the Wi-Fi settings in the DNS hook. Most of the settings are empty, and the copy stays in the small ARM7
// memory of the game, so only the parts that are not empty are stored. The parasite writes the copy and the hook reads
// and changes it.
//
// The pages follow each other. A page starts with a mask that has a bit for each of its blocks of 8 bytes, followed by
// the blocks whose bit is set. All other blocks consist of the same byte: 0xFF in a page that starts with 0xFF, which
// was never used, or else 0.

#define DNS_PAGE_BLOCK_SIZE             8
#define DNS_PAGE_BLOCK_COUNT            (DNS_HOOK_PAGE_SIZE / DNS_PAGE_BLOCK_SIZE)

/// @brief The blocks with the DNS servers and with the checksum of a connection. They are always stored, so that the
///        hook can change them in place.
#define DNS_PAGE_DNS_BLOCK              (WIFI_CONNECTION_DNS / DNS_PAGE_BLOCK_SIZE)
#define DNS_PAGE_CRC_BLOCK              (WIFI_CONNECTION_CRC / DNS_PAGE_BLOCK_SIZE)

static inline u32 dnsPages_countBits(u32 value)
{
    u32 count = 0;
    for (; value != 0; value &= value - 1)
        count++;
    return count;
}

/// @brief Returns the size of a stored page with the given mask, in words.
static inline u32 dnsPages_getWordCount(u32 mask)
{
    return 1 + dnsPages_countBits(mask) * (DNS_PAGE_BLOCK_SIZE / 4);
}

/// @brief Returns the page with the given index, or the end of the pages for the number of pages.
static inline u32* dnsPages_find(u32* pages, u32 index)
{
    while (index--)
        pages += dnsPages_getWordCount(*pages);
    return pages;
}

/// @brief Returns the byte that the blocks that are not stored consist of.
static inline u8 dnsPages_getEmptyByte(const u8* data)
{
    return data[0] == 0xFF ? 0xFF : 0;
}

/// @brief Returns the mask to store a page.
/// @param data The page, at any address.
/// @param connection Whether the page has the DNS servers of a connection.
static inline u32 dnsPages_getMask(const u8* data, bool connection)
{
    u8 empty = dnsPages_getEmptyByte(data);
    // The first block determines the byte that the empty blocks consist of.
    u32 mask = connection ? (1u << DNS_PAGE_DNS_BLOCK) | (1u << DNS_PAGE_CRC_BLOCK) : 0;
    if (empty != 0)
        mask |= 1;
    for (u32 i = 0; i < DNS_HOOK_PAGE_SIZE; i++)
    {
        if (data[i] != empty)
            mask |= 1u << (i / DNS_PAGE_BLOCK_SIZE);
    }
    return mask;
}

/// @brief Writes a page at the place of a stored page. There must be exactly enough room for it.
static inline void dnsPages_write(u32* page, const u8* data, u32 mask)
{
    *page = mask;
    u8* block = (u8*)(page + 1);
    for (u32 i = 0; i < DNS_HOOK_PAGE_SIZE; i++)
    {
        if ((mask >> (i / DNS_PAGE_BLOCK_SIZE)) & 1)
            *(vu8*)block++ = data[i];
    }
}
