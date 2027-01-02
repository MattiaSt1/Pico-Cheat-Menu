// The Wi-Fi settings of the console, and the DNS server that replaces theirs for the game.
//
// The settings are in the firmware flash. Their place depends on the size of the flash (DS, iQue DS or DSi), so it is
// calculated from the address of the user settings in the firmware header. All consoles have three connections there,
// on the 3DS those of "Nintendo DS Connections". The DSi has three more below them, which only games in DSi mode use:
// the connections 4-6. On the 3DS they are the connections 1-3 of its own internet settings. (GBATEK, "DS Firmware
// Wifi Internet Access Points"; for the 3DS, loadNetworks in https://github.com/jsillick/gen4-modern-wifi)
//
// The parasite only reads the flash. The DNS hook, a small program that stays in the memory of the game, provides the
// chosen DNS server (see dnsHook/dnsHook.c), so the connections of the console never change. The Wi-Fi bridge does the
// same if a game in DS mode uses the connections for games in DSi mode (see WifiBridge.h).

#include "common.h"
#include <string.h>
#include <libtwl/spi/spiFlash.h>
#include "dnsPages.h"
#include "ParasiteDefinitions.h"
#include "UserSettings.h"
#include "WifiSettings.h"
#include "wifiCrc.h"
#include "dnsHook_bin.h"

/// @brief Only the 128 KB flash of the DSi and the 3DS has the connections for games in DSi mode: there, the user
///        settings are below this address. The firmware header of the DSi also has a version for these connections (at
///        0x1FE), but it is not known whether the 3DS sets it.
#define FLASH_USER_SETTINGS_TWL_MAXIMUM 0x20000

/// @brief Address in the flash of the pages with the connections of all consoles, and whether the flash also has the
///        connections for games in DSi mode, below these pages.
static u32 sNtrPagesAddress;
static bool sHasTwlPages;

/// @brief Size of the copy of the pages in the DNS hook.
static u32 sPagesSize;

/// @brief Returns the address in the flash and the number of the pages with the connections that the game can use.
static u32 getPages(bool dsiGame, u32& pageCount, u32& connectionPages)
{
    bool twlPages = dsiGame && sHasTwlPages;
    pageCount = twlPages ? WIFI_SETTINGS_TWL_PAGES : WIFI_SETTINGS_NTR_PAGES;
    connectionPages = twlPages ? WIFI_SETTINGS_TWL_CONNECTIONS : WIFI_SETTINGS_NTR_CONNECTIONS;
    return sNtrPagesAddress - (pageCount - WIFI_SETTINGS_NTR_PAGES) * DNS_HOOK_PAGE_SIZE;
}

bool wifiSettings_hasValidCrc(const u8* page)
{
    u32 crc = page[WIFI_CONNECTION_CRC] | (page[WIFI_CONNECTION_CRC + 1] << 8);
    return wifi_getCrc(page, WIFI_CONNECTION_CRC) == crc;
}

void wifiSettings_updateCrc(u8* page)
{
    u32 crc = wifi_getCrc(page, WIFI_CONNECTION_CRC);
    page[WIFI_CONNECTION_CRC] = crc;
    page[WIFI_CONNECTION_CRC + 1] = crc >> 8;
}

bool wifiSettings_isConnection(const u8* page)
{
    return page[WIFI_CONNECTION_STATUS] != WIFI_CONNECTION_NOT_SET_UP && wifiSettings_hasValidCrc(page);
}

u32 wifiSettings_getPagesAddress()
{
    return sNtrPagesAddress;
}

u32 wifiSettings_getTwlPagesAddress()
{
    return sHasTwlPages
        ? sNtrPagesAddress - (WIFI_SETTINGS_TWL_PAGES - WIFI_SETTINGS_NTR_PAGES) * DNS_HOOK_PAGE_SIZE
        : 0;
}

u32 wifiSettings_countConnections(bool dsiGame)
{
    u32 userSettings = userSettings_getAddress();
    if (userSettings == 0)
        return 0;
    sNtrPagesAddress = userSettings - WIFI_SETTINGS_NTR_PAGES * DNS_HOOK_PAGE_SIZE;
    sHasTwlPages = userSettings < FLASH_USER_SETTINGS_TWL_MAXIMUM;

    u32 pageCount, connectionPages;
    u32 pagesAddress = getPages(dsiGame, pageCount, connectionPages);
    u32 count = 0;
    sPagesSize = DNS_HOOK_SPARE_SIZE;
    for (u32 i = 0; i < pageCount; i++)
    {
        bool connection = (connectionPages >> i) & 1;
        u8 page[DNS_HOOK_PAGE_SIZE];
        flash_readBytes(pagesAddress + i * DNS_HOOK_PAGE_SIZE, page, sizeof(page));
        if (connection && wifiSettings_isConnection(page))
            count++;
        sPagesSize += dnsPages_getWordCount(dnsPages_getMask(page, connection)) * 4;
    }
    return count;
}

u32 wifiSettings_getDnsHookSize()
{
    return ((const dns_hook_t*)dnsHook_bin)->totalSize + sPagesSize;
}

void wifiSettings_writeDnsHook(void* memory, u32 dns, bool dsiGame)
{
    auto hook = (dns_hook_t*)memory;
    memset(hook, 0, wifiSettings_getDnsHookSize());
    memcpy(hook, dnsHook_bin, dnsHook_bin_size);
    hook->dns = dns;
    hook->pagesAddress = getPages(dsiGame, hook->pageCount, hook->connectionPages);
    hook->pagesSize = sPagesSize;
    u32* consoleDns = hook->consoleDns[0];
    u32* pages = (u32*)((u8*)hook + hook->totalSize);
    for (u32 i = 0; i < hook->pageCount; i++)
    {
        alignas(4) u8 page[DNS_HOOK_PAGE_SIZE];
        flash_readBytes(hook->pagesAddress + i * DNS_HOOK_PAGE_SIZE, page, sizeof(page));
        bool connection = (hook->connectionPages >> i) & 1;
        if (connection)
        {
            // The copy has the chosen DNS server. The hook needs those of the console when the game writes the page.
            if (wifiSettings_isConnection(page))
            {
                const u32 newDns[2] = { dns, dns };
                memcpy(consoleDns, page + WIFI_CONNECTION_DNS, sizeof(newDns));
                memcpy(page + WIFI_CONNECTION_DNS, newDns, sizeof(newDns));
                wifiSettings_updateCrc(page);
            }
            consoleDns += 2;
        }
        u32 mask = dnsPages_getMask(page, connection);
        dnsPages_write(pages, page, mask);
        pages += dnsPages_getWordCount(mask);
    }
}
