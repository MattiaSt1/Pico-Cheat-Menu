// The Wi-Fi settings of the console and the DNS server that the game gets instead of theirs.
//
// The settings are in the firmware flash. Their place depends on the size of the flash (DS, iQue DS or DSi), so it is
// calculated from the address of the user settings in the firmware header. All consoles have three connections there,
// on the 3DS those of "Nintendo DS Connections". The DSi has three more below them, which only games in DSi mode use:
// the connections 4-6. On the 3DS they are the connections 1-3 of its own internet settings. (GBATEK, "DS Firmware
// Wifi Internet Access Points"; for the 3DS, loadNetworks in https://github.com/jsillick/gen4-modern-wifi)
//
// The parasite only reads the flash. The game gets the chosen DNS server from the DNS hook, a small program that stays
// in its memory (see dnsHook/dnsHook.c), so the connections of the console never change.

#include "common.h"
#include <string.h>
#include <libtwl/spi/spiFlash.h>
#include "DnsHookDefinitions.h"
#include "ParasiteDefinitions.h"
#include "WifiSettings.h"
#include "wifiCrc.h"
#include "dnsHook_bin.h"

/// @brief In the firmware header: the address of the user settings divided by 8.
#define FLASH_USER_SETTINGS_OFFSET      0x20

/// @brief Range of plausible addresses of the user settings, from the 128 KB flash of the DSi and the 3DS to the 512 KB
///        flash of the iQue DS. Only the 128 KB flash has the connections for games in DSi mode. The firmware header of
///        the DSi also has a version for them (at 0x1FE), but it is not known whether the 3DS sets it.
#define FLASH_USER_SETTINGS_MINIMUM     0x1F000
#define FLASH_USER_SETTINGS_TWL_MAXIMUM 0x20000
#define FLASH_USER_SETTINGS_MAXIMUM     0x80000

static parasite_dns_t sSavedDns;

/// @brief Address in the flash of the pages with the connections of all consoles, and whether the flash also has the
///        connections for games in DSi mode, below these pages.
static u32 sNtrPagesAddress;
static bool sHasTwlPages;

static bool isValidDns(const parasite_dns_t& dns)
{
    return dns.server < DNS_SERVER_COUNT &&
        (dns.server != DNS_SERVER_CUSTOM || dnsServer_isValidAddress(dns.customAddress));
}

void wifiSettings_loadDns(parasite_mailbox_t* box)
{
    // A missing, truncated or invalid file gives the recommended server.
    FIL file;
    bool valid = false;
    if (f_open(&file, PARASITE_DNS_PATH, FA_READ) == FR_OK)
    {
        UINT bytesRead;
        valid = f_size(&file) == sizeof(sSavedDns) &&
            f_read(&file, &sSavedDns, sizeof(sSavedDns), &bytesRead) == FR_OK && bytesRead == sizeof(sSavedDns) &&
            isValidDns(sSavedDns);
        f_close(&file);
    }
    if (!valid)
        sSavedDns = { DNS_SERVER_DEFAULT, 0 };
    box->dnsServer = sSavedDns.server;
    box->dnsCustomAddress = sSavedDns.customAddress;
}

void wifiSettings_saveDns(const parasite_mailbox_t* box)
{
    const parasite_dns_t dns = { box->dnsServer, box->dnsCustomAddress };
    if (dns.server == sSavedDns.server && dns.customAddress == sSavedDns.customAddress)
        return;
    // The file is overwritten in place, so that a failed write leaves the previous choice. If saving fails, the choice
    // still applies to this start.
    FIL file;
    if (f_open(&file, PARASITE_DNS_PATH, FA_OPEN_ALWAYS | FA_WRITE) != FR_OK)
        return;
    UINT written;
    if (f_write(&file, &dns, sizeof(dns), &written) == FR_OK && written == sizeof(dns))
        f_truncate(&file);
    f_close(&file);
}

/// @brief Returns the address in the flash and the number of the pages with the connections that the game can use.
static u32 getPages(bool dsiGame, u32& pageCount, u32& connectionPages)
{
    bool twlPages = dsiGame && sHasTwlPages;
    pageCount = twlPages ? WIFI_SETTINGS_TWL_PAGES : WIFI_SETTINGS_NTR_PAGES;
    connectionPages = twlPages ? WIFI_SETTINGS_TWL_CONNECTIONS : WIFI_SETTINGS_NTR_CONNECTIONS;
    return sNtrPagesAddress - (pageCount - WIFI_SETTINGS_NTR_PAGES) * DNS_HOOK_PAGE_SIZE;
}

u32 wifiSettings_countConnections(bool dsiGame)
{
    u8 offset[2];
    flash_readBytes(FLASH_USER_SETTINGS_OFFSET, offset, sizeof(offset));
    u32 userSettings = (offset[0] | (offset[1] << 8)) * 8;
    if (userSettings < FLASH_USER_SETTINGS_MINIMUM || userSettings >= FLASH_USER_SETTINGS_MAXIMUM ||
        userSettings % DNS_HOOK_PAGE_SIZE != 0)
        return 0;
    sNtrPagesAddress = userSettings - WIFI_SETTINGS_NTR_PAGES * DNS_HOOK_PAGE_SIZE;
    sHasTwlPages = userSettings < FLASH_USER_SETTINGS_TWL_MAXIMUM;

    u32 pageCount, connectionPages;
    u32 pagesAddress = getPages(dsiGame, pageCount, connectionPages);
    u32 count = 0;
    for (u32 i = 0; i < pageCount; i++)
    {
        if (!((connectionPages >> i) & 1))
            continue;
        u8 page[DNS_HOOK_PAGE_SIZE];
        flash_readBytes(pagesAddress + i * DNS_HOOK_PAGE_SIZE, page, sizeof(page));
        u32 crc = page[WIFI_CONNECTION_CRC] | (page[WIFI_CONNECTION_CRC + 1] << 8);
        if (page[WIFI_CONNECTION_STATUS] != WIFI_CONNECTION_NOT_SET_UP &&
            wifi_getCrc(page, WIFI_CONNECTION_CRC) == crc)
            count++;
    }
    return count;
}

u32 wifiSettings_getDnsHookSize(bool dsiGame)
{
    u32 pageCount, connectionPages;
    getPages(dsiGame, pageCount, connectionPages);
    return ((const dns_hook_t*)dnsHook_bin)->totalSize + pageCount * DNS_HOOK_PAGE_SIZE;
}

void wifiSettings_writeDnsHook(void* memory, u32 dns, bool dsiGame)
{
    auto hook = (dns_hook_t*)memory;
    memset(hook, 0, wifiSettings_getDnsHookSize(dsiGame));
    memcpy(hook, dnsHook_bin, dnsHook_bin_size);
    hook->dns = dns;
    hook->pagesAddress = getPages(dsiGame, hook->pageCount, hook->connectionPages);
    flash_readBytes(hook->pagesAddress, (u8*)hook + hook->totalSize, hook->pageCount * DNS_HOOK_PAGE_SIZE);
}
