// DNS hook: replaces the DNS server of the Wi-Fi connections for the game, without changing the settings of the
// console.
//
// The connections are in the firmware flash. The ARM9 of a game reads them through the ARM7: it sends a command to the
// NVRAM driver of the ARM7, which reads the flash into the memory of the ARM9 and sends a reply. The hook replaces the
// function that receives these commands (see pxiHook.h):
//   - A command that reads the Wi-Fi settings is answered by the hook, from a copy that has the chosen DNS server
//     (see dnsPages.h).
//   - A command that writes a page of the Wi-Fi settings (the game stores its Nintendo WFC ID there, or the user
//     changes a connection in the game) is passed on, but until the page is written it has the DNS servers of the
//     console, so that the chosen one never reaches the flash.
//   - All other commands are passed on as they are.
//
// All of it runs in the interrupt handlers of the ARM7 of the game (the cheat engine runs in the vblank interrupt), so
// it is never interrupted by itself.

#include <nds/ndstypes.h>
#include <stdbool.h>
#include "dnsPages.h"
#include "nvramCommand.h"
#include "pxiHook.h"
#include "wifiCrc.h"

/// @brief A page that the game wrote keeps what the game wrote for this many frames, since the game reads it back to
///        verify it. Then it receives the chosen DNS server.
#define FRAMES_AFTER_WRITE          60

/// @brief The hook looks for the table once in this many frames, since not all games have one.
#define SEARCH_INTERVAL             8

/// @brief Defined in entry.s.
void dnsHook_call(u32 tag, u32 data, u32 error, pxi_callback_t callback) __attribute__((visibility("hidden")));

/// @brief The variables of the hook.
typedef struct
{
    pxi_callback_t* table;      // the table of the game
    pxi_callback_t callback;    // the function that the hook replaced
    u32 frame;
    u32 wordCount;              // of the command that is being received, or 0
    u32 words[NVRAM_COMMAND_MAX_WORDS];
    u32 readCommand;            // the read command to answer, or 0
    u32 readOffset;             // from the first page
    u32 readSize;
    u8* readBuffer;
    u32 patchFrames;            // frames until the pages that the game wrote get the chosen DNS server, or 0
    u32 patchMask;              // these pages, one bit for each page
    u8* writeBuffer;            // the page of the game that has the DNS servers of the console for a write, or 0
    bool disabled;              // the copy of the pages is not valid anymore
} state_t;

static state_t sState;

static u32* getPages(dns_hook_t* hook)
{
    return (u32*)((u8*)hook + hook->totalSize);
}

static void copyBytes(u8* destination, const u8* source, u32 size)
{
    while (size--)
        *(vu8*)destination++ = *source++;
}

/// @brief Reads a part of the copy of the pages.
/// @param offset The start of the part, from the first page.
static void readPages(dns_hook_t* hook, u8* destination, u32 offset, u32 size)
{
    u32 end = offset + size;
    u32 position = offset & ~(DNS_HOOK_PAGE_SIZE - 1);
    const u32* page = dnsPages_find(getPages(hook), offset / DNS_HOOK_PAGE_SIZE);
    while (position < end)
    {
        u32 mask = *page;
        const u8* block = (const u8*)(page + 1);
        u8 empty = (mask & 1) ? dnsPages_getEmptyByte(block) : 0;
        for (u32 i = 0; i < DNS_PAGE_BLOCK_COUNT; i++, mask >>= 1, position += DNS_PAGE_BLOCK_SIZE)
        {
            for (u32 j = position < offset ? offset - position : 0; j < DNS_PAGE_BLOCK_SIZE && position + j < end; j++)
                *(vu8*)destination++ = (mask & 1) ? block[j] : empty;
            if (mask & 1)
                block += DNS_PAGE_BLOCK_SIZE;
        }
        page = (const u32*)block;
    }
}

/// @brief Replaces a page in the copy. Returns false if there is not enough memory for it; the copy then stays as it
///        is.
/// @param data The page, at any address.
static bool storePage(dns_hook_t* hook, u32 index, const u8* data)
{
    u32* pages = getPages(hook);
    u32* page = dnsPages_find(pages, index);
    u32 mask = dnsPages_getMask(data, (hook->connectionPages >> index) & 1);
    u32* source = page + dnsPages_getWordCount(*page);
    u32* destination = page + dnsPages_getWordCount(mask);
    // The pages after it move, those at the end first if they move up.
    u32 count = dnsPages_find(pages, hook->pageCount) - source;
    if ((u32)((u8*)(destination + count) - (u8*)pages) > hook->pagesSize)
        return false;
    if (destination < source)
    {
        for (u32 i = 0; i < count; i++)
            ((vu32*)destination)[i] = source[i];
    }
    else if (destination > source)
    {
        while (count--)
            ((vu32*)destination)[count] = source[count];
    }
    dnsPages_write(page, data, mask);
    return true;
}

/// @brief Returns whether the page has a connection that is set up.
/// @param data The page, at any address.
static bool isConnection(const dns_hook_t* hook, u32 page, const u8* data)
{
    return ((hook->connectionPages >> page) & 1) && data[WIFI_CONNECTION_STATUS] != WIFI_CONNECTION_NOT_SET_UP &&
        wifi_getCrc(data, WIFI_CONNECTION_CRC) ==
        (data[WIFI_CONNECTION_CRC] | ((u32)data[WIFI_CONNECTION_CRC + 1] << 8));
}

/// @brief Returns the DNS servers that the console has for the connection in the given page.
static u32* getConsoleDns(dns_hook_t* hook, u32 page)
{
    return hook->consoleDns[dnsPages_countBits(hook->connectionPages & ((1u << page) - 1))];
}

/// @brief Changes the DNS servers of a connection and its checksum.
/// @param dnsData The DNS servers in the page, at any address.
/// @param crcData The checksum in the page, at any address.
static void setDns(u8* dnsData, u8* crcData, u32 primary, u32 secondary)
{
    // The checksum starts with 0, so the checksum of the changed bits gives the bits of the checksum that change. All
    // bytes between the DNS servers and the checksum stay the same.
    u8 changes[WIFI_CONNECTION_CRC - WIFI_CONNECTION_DNS];
    const u32 dns[2] = { primary, secondary };
    for (u32 i = 0; i < sizeof(changes); i++)
    {
        u8 value = i < sizeof(dns) ? ((const u8*)dns)[i] : 0;
        changes[i] = i < sizeof(dns) ? dnsData[i] ^ value : 0;
        if (i < sizeof(dns))
            dnsData[i] = value;
    }
    u32 crc = wifi_getCrc(changes, sizeof(changes));
    crcData[0] ^= crc;
    crcData[1] ^= crc >> 8;
}

/// @brief Sets the chosen DNS server in the pages of the copy that the game wrote.
static void patchPages(dns_hook_t* hook)
{
    for (u32 i = 0; i < hook->pageCount; i++)
    {
        if (!((sState.patchMask >> i) & 1))
            continue;
        u32* page = dnsPages_find(getPages(hook), i);
        u8* blocks = (u8*)(page + 1);
        u32 dnsBlock = dnsPages_countBits(*page & ((1u << DNS_PAGE_DNS_BLOCK) - 1));
        u32 crcBlock = dnsPages_countBits(*page & ((1u << DNS_PAGE_CRC_BLOCK) - 1));
        setDns(blocks + dnsBlock * DNS_PAGE_BLOCK_SIZE + WIFI_CONNECTION_DNS % DNS_PAGE_BLOCK_SIZE,
            blocks + crcBlock * DNS_PAGE_BLOCK_SIZE + WIFI_CONNECTION_CRC % DNS_PAGE_BLOCK_SIZE, hook->dns, hook->dns);
    }
    sState.patchMask = 0;
}

/// @brief Answers a command that reads the Wi-Fi settings.
static void answerRead(dns_hook_t* hook)
{
    if (REG_FIFO_CNT & FIFO_CNT_SEND_FULL)
        return;
    readPages(hook, sState.readBuffer, sState.readOffset, sState.readSize);
    pxiHook_send(PXI_TAG_NVRAM, NVRAM_REPLY(sState.readCommand));
    sState.readCommand = 0;
}

void dnsHook_update(dns_hook_t* hook)
{
    if (sState.patchFrames != 0 && --sState.patchFrames == 0)
        patchPages(hook);
    if (sState.readCommand != 0)
        answerRead(hook);

    u32 handledTags = PXI_HANDLED_TAGS;
    if (!((handledTags >> PXI_TAG_NVRAM) & 1))
        return;
    if (!sState.table || !pxiHook_isTable((u32)sState.table, handledTags))
    {
        sState.table = sState.frame++ % SEARCH_INTERVAL == 0 ? pxiHook_findTable(handledTags) : 0;
        if (!sState.table)
            return;
    }
    pxi_callback_t callback = (pxi_callback_t)((u32)hook + hook->callbackOffset);
    if (sState.table[PXI_TAG_NVRAM] != callback)
    {
        sState.callback = sState.table[PXI_TAG_NVRAM];
        sState.table[PXI_TAG_NVRAM] = callback;
    }
}

/// @brief Handles a command that writes a page of the Wi-Fi settings. The game writes its Nintendo WFC ID to a page
///        that it read before, with the chosen DNS server: the page therefore contains the DNS servers of the console
///        until the next command, which the game only sends once the page is written. The game stored the page from its
///        cache to main memory before the command and waits for the reply, so the change has no effect on it.
static void preparePageWrite(dns_hook_t* hook, u32 page, u8* buffer)
{
    // Without a copy of the page, the game uses the settings of the console from now on.
    if (!storePage(hook, page, buffer))
        sState.disabled = true;
    sState.patchMask &= ~(1u << page);
    if (!((hook->connectionPages >> page) & 1))
        return;
    u32 dns[2] = { 0, 0 }; // for a new connection that the game may set up here
    u32* consoleDns = getConsoleDns(hook, page);
    if (isConnection(hook, page, buffer))
    {
        copyBytes((u8*)dns, buffer + WIFI_CONNECTION_DNS, sizeof(dns));
        if (dns[0] == hook->dns && dns[1] == hook->dns)
        {
            setDns(buffer + WIFI_CONNECTION_DNS, buffer + WIFI_CONNECTION_CRC, consoleDns[0], consoleDns[1]);
            sState.writeBuffer = buffer;
            return;
        }
        sState.patchMask |= 1u << page;
        sState.patchFrames = FRAMES_AFTER_WRITE;
    }
    consoleDns[0] = dns[0];
    consoleDns[1] = dns[1];
}

/// @brief Handles a complete command. Returns whether the hook answers it, so that the driver does not receive it.
static bool handleCommand(dns_hook_t* hook)
{
    const u32* words = sState.words;
    u32 command = (words[0] >> 8) & 0xFF;
    u32 address = ((words[0] & 0xFF) << 16) | (words[1] & 0xFFFF);
    // From the first page; an address below it becomes a large offset.
    u32 offset = address - hook->pagesAddress;
    u32 pagesSize = hook->pageCount * DNS_HOOK_PAGE_SIZE;
    if (sState.disabled)
        return false;
    if (command == NVRAM_READ || command == NVRAM_READ_FAST)
    {
        u32 size = (words[2] << 16) | (words[3] & 0xFFFF);
        u32 buffer = (words[4] << 16) | (words[5] & 0xFFFF);
        if (sState.wordCount != 6 || offset >= pagesSize || size > pagesSize - offset || !pxiHook_isMainMemory(buffer))
            return false;
        // The answer is sent in the next frame, since it may not be ready for it before it has sent the command.
        sState.readOffset = offset;
        sState.readSize = size;
        sState.readBuffer = (u8*)buffer;
        sState.readCommand = command;
        return true;
    }
    if (command == NVRAM_PAGE_WRITE)
    {
        u32 size = words[2] & 0xFFFF;
        u32 buffer = (words[3] << 16) | (words[4] & 0xFFFF);
        if (sState.wordCount == 5 && offset < pagesSize && offset % DNS_HOOK_PAGE_SIZE == 0 &&
            size == DNS_HOOK_PAGE_SIZE && pxiHook_isMainMemory(buffer))
            preparePageWrite(hook, offset / DNS_HOOK_PAGE_SIZE, (u8*)buffer);
        else if (address < hook->pagesAddress + pagesSize && address + size > hook->pagesAddress)
            sState.disabled = true;
    }
    else if ((command >= NVRAM_PAGE_PROGRAM && command <= NVRAM_SECTOR_ERASE) || command == NVRAM_CHIP_ERASE)
        sState.disabled = true;
    return false;
}

void dnsHook_receive(u32 tag, u32 data, u32 error, dns_hook_t* hook)
{
    if (data & PXI_COMMAND_FIRST_WORD)
    {
        sState.wordCount = 0;
        if (sState.writeBuffer)
        {
            setDns(sState.writeBuffer + WIFI_CONNECTION_DNS, sState.writeBuffer + WIFI_CONNECTION_CRC, hook->dns,
                hook->dns);
            sState.writeBuffer = 0;
        }
    }
    else if (sState.wordCount == 0)
    {
        // The hook did not see the start of the command.
        dnsHook_call(tag, data, error, sState.callback);
        return;
    }
    sState.words[sState.wordCount++] = data;
    if (!(data & PXI_COMMAND_LAST_WORD) && sState.wordCount < NVRAM_COMMAND_MAX_WORDS)
        return;
    if (!handleCommand(hook))
    {
        for (u32 i = 0; i < sState.wordCount; i++)
            dnsHook_call(tag, sState.words[i], error, sState.callback);
    }
    sState.wordCount = 0;
}
