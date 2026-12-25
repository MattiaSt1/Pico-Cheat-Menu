// DNS hook: gives the game another DNS server for its Wi-Fi connections, without changing the console.
//
// The connections are in the firmware flash. The arm9 of a game reads them through the arm7: it sends a command to the
// NVRAM driver of the arm7, which reads the flash into the memory of the arm9 and sends a reply. The SDK keeps the
// functions that receive such commands in a table, one for each tag. The hook replaces the one of the NVRAM driver. It
// needs no knowledge of the code of the driver, so it works with all versions of the SDK:
//   - A command that reads the Wi-Fi settings is answered by the hook, from a copy that has the chosen DNS server.
//   - A command that writes a page of the Wi-Fi settings (the game stores its Nintendo WFC ID there, or the user
//     changes a connection in the game) is passed on, but until the page is written it has the DNS servers of the
//     console, so that the chosen one never reaches the flash.
//   - All other commands are passed on as they are.
//
// All of it runs in the interrupt handlers of the arm7 of the game (the cheat engine runs in the vblank interrupt), so
// it is never interrupted by itself.

#include <nds/ndstypes.h>
#include <stdbool.h>
#include "DnsHookDefinitions.h"
#include "wifiCrc.h"

#define REG_FIFO_CNT                (*(vu16*)0x04000184)
#define REG_FIFO_SEND               (*(vu32*)0x04000188)
#define FIFO_CNT_SEND_FULL          (1 << 1)

/// @brief The interrupt handler of the arm7 of the game.
#define IRQ_HANDLER                 (*(vu32*)0x0380FFFC)
#define IRQ_FIFO_RECEIVE            18

/// @brief The tags for which the arm7 of the game has a function (OSSystemWork::pxiHandleChecker), one bit for each
///        tag. In DS mode, main memory is mirrored, so this address is valid for all games.
#define ARM7_HANDLED_TAGS           (*(vu32*)0x02FFFF8C)
#define TAG_COUNT                   32
#define TAG_NVRAM                   4

/// @brief A command consists of several words. The low 16 bits of each word are its value.
#define COMMAND_FIRST_WORD          (1 << 25)
#define COMMAND_LAST_WORD           (1 << 24)
#define COMMAND_MAX_WORDS           6

/// @brief Commands of the NVRAM driver. Those from \see NVRAM_PAGE_PROGRAM on also change the flash, but games do not
///        use them for the Wi-Fi settings.
#define NVRAM_READ                  0x23
#define NVRAM_READ_FAST             0x24
#define NVRAM_PAGE_WRITE            0x25
#define NVRAM_PAGE_PROGRAM          0x26
#define NVRAM_SECTOR_ERASE          0x28
#define NVRAM_CHIP_ERASE            0x2B

/// @brief The reply of the driver to a read command that succeeded.
#define NVRAM_REPLY(command)        (COMMAND_FIRST_WORD | COMMAND_LAST_WORD | (((command) | 0x80) << 8))

/// @brief A page that the game wrote keeps what the game wrote for this many frames, since the game reads it back to
///        verify it. Then it gets the chosen DNS server.
#define FRAMES_AFTER_WRITE          60

/// @brief The hook looks for the table once in this many frames, since not all games have one.
#define SEARCH_INTERVAL             8

/// @brief How many words of a function are searched for the addresses that it uses.
#define SEARCH_WORDS                128

typedef void (*callback_t)(u32 tag, u32 data, u32 error);

/// @brief The variables of the hook.
typedef struct
{
    callback_t* table;          // the table of the game
    callback_t callback;        // the function that the hook replaced
    u32 frame;
    u32 wordCount;              // of the command that is being received, or 0
    u32 words[COMMAND_MAX_WORDS];
    u32 readCommand;            // the read command to answer, or 0
    u32 readOffset;             // from the first page
    u32 readSize;
    u8* readBuffer;
    u32 patchFrames;            // frames until the pages get the chosen DNS server, or 0
    u8* writeBuffer;            // the page of the game that has the DNS servers of the console for a write, or 0
    bool started;
    bool disabled;              // the copy of the pages is not valid anymore
    u32 consoleDns[WIFI_SETTINGS_TWL_PAGES][2];
} state_t;

static state_t sState;

static u8* getPage(dns_hook_t* hook, u32 page)
{
    return (u8*)hook + hook->totalSize + page * DNS_HOOK_PAGE_SIZE;
}

static void copyBytes(u8* destination, const u8* source, u32 size)
{
    while (size--)
        *(vu8*)destination++ = *source++;
}

static bool isMainMemory(u32 address)
{
    return address >> 24 == 2;
}

/// @brief Returns whether the arm7 of the game can have a function or a table at the given address.
static bool isRam(u32 address)
{
    return isMainMemory(address) || (address >= 0x03000000 && address < 0x03810000 - TAG_COUNT * 4);
}

/// @brief Returns whether the page has a connection that is set up.
static bool isConnection(const dns_hook_t* hook, u32 page, const u8* data)
{
    return ((hook->connectionPages >> page) & 1) && data[WIFI_CONNECTION_STATUS] != WIFI_CONNECTION_NOT_SET_UP &&
        wifi_getCrc(data, WIFI_CONNECTION_CRC) == *(const u16*)(data + WIFI_CONNECTION_CRC);
}

/// @brief Sets the DNS servers and the checksum of a page, which may be at any address.
static void setDns(u8* data, u32 primary, u32 secondary)
{
    const u32 dns[2] = { primary, secondary };
    copyBytes(data + WIFI_CONNECTION_DNS, (const u8*)dns, sizeof(dns));
    u32 crc = wifi_getCrc(data, WIFI_CONNECTION_CRC);
    data[WIFI_CONNECTION_CRC] = crc;
    data[WIFI_CONNECTION_CRC + 1] = crc >> 8;
}

/// @brief Sets the chosen DNS server in the copy of the pages and remembers those of the console.
static void patchPages(dns_hook_t* hook)
{
    for (u32 i = 0; i < hook->pageCount; i++)
    {
        u8* data = getPage(hook, i);
        const u32* dns = (const u32*)(data + WIFI_CONNECTION_DNS);
        if (!isConnection(hook, i, data))
        {
            // For a new connection that the game may set up here.
            sState.consoleDns[i][0] = 0;
            sState.consoleDns[i][1] = 0;
            continue;
        }
        if (sState.started && dns[0] == hook->dns && dns[1] == hook->dns)
            continue;
        sState.consoleDns[i][0] = dns[0];
        sState.consoleDns[i][1] = dns[1];
        setDns(data, hook->dns, hook->dns);
    }
}

/// @brief Returns whether the table of the game is at the given address: it has a function for exactly those tags that
///        the arm7 of the game announced to the arm9.
static bool isTable(u32 address, u32 handledTags)
{
    if ((address & 3) || !isRam(address))
        return false;
    const u32* table = (const u32*)address;
    for (u32 i = 0; i < TAG_COUNT; i++)
    {
        if ((table[i] != 0) != ((handledTags >> i) & 1) || (table[i] != 0 && !isRam(table[i])))
            return false;
    }
    return true;
}

/// @brief Finds the table of the game. The interrupt handler uses the address of the table of interrupt functions; the
///        function for words from the arm9 uses the address of the table that the hook needs.
static callback_t* findTable(u32 handledTags)
{
    u32 handler = IRQ_HANDLER & ~3;
    if (!isRam(handler))
        return 0;
    for (u32 i = 0; i < SEARCH_WORDS; i++)
    {
        u32 irqTable = ((const u32*)handler)[i];
        if ((irqTable & 3) || !isRam(irqTable))
            continue;
        u32 function = ((const u32*)irqTable)[IRQ_FIFO_RECEIVE] & ~3;
        if (!isRam(function))
            continue;
        for (u32 j = 0; j < SEARCH_WORDS; j++)
        {
            // The compiler may use the address of a variable next to the table.
            u32 address = ((const u32*)function)[j];
            for (u32 offset = 0; offset <= 8; offset += 4)
            {
                if (isTable(address + offset, handledTags))
                    return (callback_t*)(address + offset);
            }
        }
    }
    return 0;
}

/// @brief Answers a command that reads the Wi-Fi settings.
static void answerRead(dns_hook_t* hook)
{
    if (REG_FIFO_CNT & FIFO_CNT_SEND_FULL)
        return;
    copyBytes(sState.readBuffer, getPage(hook, 0) + sState.readOffset, sState.readSize);
    REG_FIFO_SEND = (NVRAM_REPLY(sState.readCommand) << 6) | TAG_NVRAM;
    sState.readCommand = 0;
}

void dnsHook_update(dns_hook_t* hook)
{
    if (!sState.started)
    {
        patchPages(hook);
        sState.started = true;
    }
    if (sState.patchFrames != 0 && --sState.patchFrames == 0)
        patchPages(hook);
    if (sState.readCommand != 0)
        answerRead(hook);

    u32 handledTags = ARM7_HANDLED_TAGS;
    if (!((handledTags >> TAG_NVRAM) & 1))
        return;
    if (!sState.table || !isTable((u32)sState.table, handledTags))
    {
        sState.table = sState.frame++ % SEARCH_INTERVAL == 0 ? findTable(handledTags) : 0;
        if (!sState.table)
            return;
    }
    callback_t callback = (callback_t)((u32)hook + hook->callbackOffset);
    if (sState.table[TAG_NVRAM] != callback)
    {
        sState.callback = sState.table[TAG_NVRAM];
        sState.table[TAG_NVRAM] = callback;
    }
}

/// @brief Handles a command that writes a page of the Wi-Fi settings. The game writes its Nintendo WFC ID to a page that
///        it read before, with the chosen DNS server: then the page gets the DNS servers of the console until the next
///        command, which the game only sends once the page is written. The game stored the page from its cache to main
///        memory before the command and waits for the reply, so it does not notice.
static void preparePageWrite(dns_hook_t* hook, u32 page, u8* buffer)
{
    u8* data = getPage(hook, page);
    copyBytes(data, buffer, DNS_HOOK_PAGE_SIZE);
    const u32* dns = (const u32*)(data + WIFI_CONNECTION_DNS);
    if (isConnection(hook, page, data) && dns[0] == hook->dns && dns[1] == hook->dns)
    {
        setDns(buffer, sState.consoleDns[page][0], sState.consoleDns[page][1]);
        sState.writeBuffer = buffer;
    }
    sState.patchFrames = FRAMES_AFTER_WRITE;
}

/// @brief Handles a complete command. Returns whether the hook answers it, so that the driver does not get it.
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
        if (sState.wordCount != 6 || offset >= pagesSize || size > pagesSize - offset || !isMainMemory(buffer))
            return false;
        // The game gets the answer in the next frame, since it may not be ready for it before it has sent the command.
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
            size == DNS_HOOK_PAGE_SIZE && isMainMemory(buffer))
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
    if (data & COMMAND_FIRST_WORD)
    {
        sState.wordCount = 0;
        if (sState.writeBuffer)
        {
            setDns(sState.writeBuffer, hook->dns, hook->dns);
            sState.writeBuffer = 0;
        }
    }
    else if (sState.wordCount == 0)
    {
        // The hook did not see the start of the command.
        sState.callback(tag, data, error);
        return;
    }
    sState.words[sState.wordCount++] = data;
    if (!(data & COMMAND_LAST_WORD) && sState.wordCount < COMMAND_MAX_WORDS)
        return;
    if (!handleCommand(hook))
    {
        for (u32 i = 0; i < sState.wordCount; i++)
            sState.callback(tag, sState.words[i], error);
    }
    sState.wordCount = 0;
}
