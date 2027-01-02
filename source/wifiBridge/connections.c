#include <string.h>
#include "nvramCommand.h"
#include "wifiBridge.h"
#include "wifiCrc.h"
#include "connections.h"

#define PAGES_SIZE                  (WIFI_SETTINGS_NTR_PAGES * DNS_HOOK_PAGE_SIZE)

/// @brief How long \see connections_wereRead returns true, in frames.
#define READ_FRAMES                 (20 * 60)

static u32 sWords[NVRAM_COMMAND_MAX_WORDS];
static u32 sWordCount;
static u32 sReadFrames;

/// @brief The command to answer in the next frame, or 0. The ARM9 may not be ready for the answer before it has sent
///        the whole command.
static u32 sAnsweredCommand;

/// @brief What the command reads, if it is a command that reads.
static u8* sReadBuffer;
static u32 sReadOffset;
static u32 sReadSize;

static void setCrc(u8* page)
{
    u32 crc = wifi_getCrc(page, WIFI_CONNECTION_CRC);
    page[WIFI_CONNECTION_CRC] = crc;
    page[WIFI_CONNECTION_CRC + 1] = crc >> 8;
}

/// @brief Replaces a command that writes a page: the driver writes the page of the flash, with the Nintendo WFC ID that
///        the game wrote. Returns whether the driver receives the command, since the ID has changed.
static bool storeUserId(u32 page)
{
    u8* realPage = wifiBridge_header.realPages[page];
    const u8* gamePage = wifiBridge_header.gamePages[page];
    // The fourth page has no connection.
    const u32 start = page < WIFI_BRIDGE_CONNECTION_COUNT ? WIFI_CONNECTION_USER_ID : 0;
    const u32 end = page < WIFI_BRIDGE_CONNECTION_COUNT ? WIFI_CONNECTION_CRC : DNS_HOOK_PAGE_SIZE;
    if (memcmp(realPage + start, gamePage + start, end - start) == 0)
        return false;
    memcpy(realPage + start, gamePage + start, end - start);
    if (page < WIFI_BRIDGE_CONNECTION_COUNT)
        setCrc(realPage);
    const u32 address = wifiBridge_header.pagesAddress + page * DNS_HOOK_PAGE_SIZE;
    sWords[0] = PXI_COMMAND_FIRST_WORD | (NVRAM_PAGE_WRITE << 8) | (address >> 16);
    sWords[1] = (1 << 16) | (address & 0xFFFF);
    sWords[2] = (2 << 16) | DNS_HOOK_PAGE_SIZE;
    sWords[3] = (3 << 16) | ((u32)realPage >> 16);
    sWords[4] = PXI_COMMAND_LAST_WORD | (4 << 16) | ((u32)realPage & 0xFFFF);
    sWordCount = 5;
    return true;
}

/// @brief Handles a complete command. Returns whether the bridge answers it, so that the driver does not receive it.
static bool handleCommand(void)
{
    const u32 command = (sWords[0] >> 8) & 0xFF;
    const u32 address = ((sWords[0] & 0xFF) << 16) | (sWords[1] & 0xFFFF);
    // From the first page; an address below it becomes a large offset.
    const u32 offset = address - wifiBridge_header.pagesAddress;
    if (offset >= PAGES_SIZE)
        return false;
    const u32 page = offset / DNS_HOOK_PAGE_SIZE;
    const u32 pageOffset = offset % DNS_HOOK_PAGE_SIZE;
    if ((command == NVRAM_READ || command == NVRAM_READ_FAST) && sWordCount == 6)
    {
        sReadSize = (sWords[2] << 16) | (sWords[3] & 0xFFFF);
        sReadBuffer = (u8*)((sWords[4] << 16) | (sWords[5] & 0xFFFF));
        sReadOffset = offset;
        if (sReadSize > PAGES_SIZE - offset || !pxiHook_isMainMemory((u32)sReadBuffer))
            return false;
        sReadFrames = READ_FRAMES;
    }
    else if ((command == NVRAM_PAGE_WRITE || command == NVRAM_PAGE_PROGRAM) && sWordCount == 5)
    {
        const u32 size = sWords[2] & 0xFFFF;
        const u8* data = (const u8*)((sWords[3] << 16) | (sWords[4] & 0xFFFF));
        if (size > DNS_HOOK_PAGE_SIZE - pageOffset || !pxiHook_isMainMemory((u32)data))
            return false;
        memcpy(&wifiBridge_header.gamePages[page][pageOffset], data, size);
        if (storeUserId(page))
            return false;
    }
    else if (command == NVRAM_PAGE_ERASE)
    {
        // The page is written as a whole when the game writes the new content after this.
        memset(wifiBridge_header.gamePages[page], 0xFF, DNS_HOOK_PAGE_SIZE);
    }
    else
        return false;
    sAnsweredCommand = command;
    return true;
}

void connections_receive(u32 tag, u32 data, u32 error, pxi_callback_t driver)
{
    if (data & PXI_COMMAND_FIRST_WORD)
        sWordCount = 0;
    else if (sWordCount == 0)
    {
        // The bridge did not see the start of the command.
        driver(tag, data, error);
        return;
    }
    sWords[sWordCount++] = data;
    if (!(data & PXI_COMMAND_LAST_WORD) && sWordCount < NVRAM_COMMAND_MAX_WORDS)
        return;
    if (!handleCommand())
    {
        for (u32 i = 0; i < sWordCount; i++)
            driver(tag, sWords[i], error);
    }
    sWordCount = 0;
}

void connections_update(void)
{
    if (sReadFrames != 0)
        sReadFrames--;
    if (sAnsweredCommand == 0 || (REG_FIFO_CNT & FIFO_CNT_SEND_FULL))
        return;
    if (sAnsweredCommand == NVRAM_READ || sAnsweredCommand == NVRAM_READ_FAST)
        memcpy(sReadBuffer, &wifiBridge_header.gamePages[0][sReadOffset], sReadSize);
    pxiHook_send(PXI_TAG_NVRAM, NVRAM_REPLY(sAnsweredCommand));
    sAnsweredCommand = 0;
}

bool connections_wereRead(void)
{
    return sReadFrames != 0;
}

const wifi_bridge_connection_t* connections_find(const u8* ssid, u32 ssidLength)
{
    for (u32 i = 0; i < WIFI_BRIDGE_CONNECTION_COUNT; i++)
    {
        const wifi_bridge_connection_t* connection = &wifiBridge_header.connections[i];
        if (connection->ssidLength != 0 && connection->ssidLength == ssidLength &&
            memcmp(connection->ssid, ssid, ssidLength) == 0)
            return connection;
    }
    return 0;
}
