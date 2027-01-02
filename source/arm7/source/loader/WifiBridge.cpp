// The connections for games in DSi mode have two pages each in the firmware flash. The first one is that of the other
// connections, and the second one has the key for WPA or WPA2. (GBATEK, "DS Firmware Wifi Internet Access Points")
//
// A game in DS mode knows three connections. The bridge first offers it those for games in DSi mode that are set up, in
// their order, and then those for games in DS mode.

#include "common.h"
#include <string.h>
#include <libtwl/i2c/i2cMcu.h>
#include <libtwl/spi/spiFlash.h>
#include "WifiBridgeDefinitions.h"
#include "WifiSettings.h"
#include "WifiBridge.h"
#include "wifiBridge_bin.h"

/// @brief Turns the Wi-Fi module of the DSi on, and lets the game use the hardware of the DS until the bridge needs the
///        module.
#define MCU_WIFI_ON                     0x13
#define REG_WIFI_SELECT                 (*(vu16*)0x04004C04)
#define WIFI_SELECT_NTR                 (1 << 8)

/// @brief The size of a block in the SDIO controller of the module, a register that keeps what is written to it.
#define REG_SDIO_BLOCK_SIZE             (*(vu16*)0x04004A26)
#define SDIO_TEST_BLOCK_SIZE            0x40

/// @brief Where the MAC address of the console is in the flash.
#define FLASH_MAC_ADDRESS               0x36

/// @brief The type of WPA of a connection without it, in the second page of a connection for games in DSi mode.
#define WPA_TYPE_NONE                   0

/// @brief The WEP modes from this one on are those of keys that were entered as text. The key is stored in the same
///        way.
#define WEP_MODE_TEXT                   4
#define WEP_MODE_MAXIMUM                7

/// @brief The two pages of a connection, read as a whole.
#define TWL_CONNECTION_SIZE             (2 * DNS_HOOK_PAGE_SIZE)

typedef void (*calculate_pmk_t)(const char* password, u32 passwordLength, const u8* ssid, u32 ssidLength, u8* pmk);

/// @brief Returns whether the ARM7 has access to the SDIO controller of the module.
static bool hasSdio()
{
    const u32 old = REG_SDIO_BLOCK_SIZE;
    REG_SDIO_BLOCK_SIZE = SDIO_TEST_BLOCK_SIZE;
    bool works = REG_SDIO_BLOCK_SIZE == SDIO_TEST_BLOCK_SIZE;
    REG_SDIO_BLOCK_SIZE = 2 * SDIO_TEST_BLOCK_SIZE;
    works &= REG_SDIO_BLOCK_SIZE == 2 * SDIO_TEST_BLOCK_SIZE;
    REG_SDIO_BLOCK_SIZE = old;
    return works;
}

bool wifiBridge_isAvailable(const parasite_mailbox_t* box)
{
    // Only a DSi or 3DS has the memory and the module. A DS repeats 32 KB of other memory at the address of the bridge,
    // so nothing may be written there, not even for a test.
    if (!box->supportsCpuBoost)
        return false;
    if (box->consoleInDsiMode)
        return true;
    // The console can be a DSi without access to the memory or to the module, if Pico Loader or the launcher has
    // switched it to DS mode.
    auto bridge = (vu32*)WIFI_BRIDGE_ADDRESS;
    auto mirror = (vu32*)(WIFI_BRIDGE_ADDRESS + WIFI_BRIDGE_MEMORY_SIZE - 0x10000);
    const u32 old = *bridge;
    const u32 oldMirror = *mirror;
    *bridge = ~old;
    const bool hasMemory = *bridge == ~old && *mirror == oldMirror;
    *bridge = old;
    return hasMemory && hasSdio();
}

/// @brief Returns the length of the name of the network of a connection for games in DSi mode.
static u32 getTwlSsidLength(const u8* pages)
{
    const u32 length = pages[WIFI_CONNECTION_SSID_LENGTH];
    if (length != 0 && length <= WIFI_CONNECTION_SSID_SIZE)
        return length;
    return strnlen((const char*)pages + WIFI_CONNECTION_SSID, WIFI_CONNECTION_SSID_SIZE);
}

/// @brief Returns whether a connection for games in DSi mode uses WPA or WPA2. Only the second page tells: the status
///        in the first one also depends on how the connection was set up, and may have other values on the 3DS.
static bool usesWpa(const u8* pages)
{
    const u32 type = pages[WIFI_CONNECTION_WPA_TYPE];
    return type >= WIFI_SECURITY_WPA_TKIP && type <= WIFI_SECURITY_WPA2_AES &&
        wifiSettings_hasValidCrc(pages + DNS_HOOK_PAGE_SIZE);
}

/// @brief Reads a connection for games in DSi mode. Returns false if it is not set up or has an unknown security.
static bool readTwlConnection(u32 index, u8 pages[TWL_CONNECTION_SIZE])
{
    const u32 address = wifiSettings_getTwlPagesAddress();
    if (address == 0)
        return false;
    flash_readBytes(address + index * TWL_CONNECTION_SIZE, pages, TWL_CONNECTION_SIZE);
    if (!wifiSettings_isConnection(pages) || getTwlSsidLength(pages) == 0)
        return false;
    return usesWpa(pages) ||
        (pages[WIFI_CONNECTION_WPA_TYPE] == WPA_TYPE_NONE && pages[WIFI_CONNECTION_WEP_MODE] <= WEP_MODE_MAXIMUM);
}

u32 wifiBridge_countConnections()
{
    u32 count = 0;
    for (u32 i = 0; i < WIFI_BRIDGE_TWL_CONNECTIONS; i++)
    {
        u8 pages[TWL_CONNECTION_SIZE];
        count += readTwlConnection(i, pages);
    }
    return count;
}

/// @brief Stores what is needed to join the network of a connection.
/// @param page The page of the connection. Its second page follows it if the security is WPA or WPA2.
static void writeConnection(wifi_bridge_connection_t* connection, const u8* page, u32 ssidLength, u32 security)
{
    memcpy(connection->ssid, page + WIFI_CONNECTION_SSID, ssidLength);
    connection->ssidLength = ssidLength;
    connection->security = security;
    if (security == WIFI_SECURITY_WEP)
    {
        connection->wepMode = page[WIFI_CONNECTION_WEP_MODE] % WEP_MODE_TEXT;
        memcpy(connection->wepKey, page + WIFI_CONNECTION_WEP_KEYS, sizeof(connection->wepKey));
    }
    if (security < WIFI_SECURITY_WPA_TKIP)
        return;
    memcpy(connection->pmk, page + WIFI_CONNECTION_PMK, sizeof(connection->pmk));
    bool hasPmk = false;
    for (u8 byte : connection->pmk)
        hasPmk |= byte != 0;
    if (!hasPmk)
    {
        auto calculatePmk = (calculate_pmk_t)((const wifi_bridge_t*)WIFI_BRIDGE_ADDRESS)->calculatePmk;
        auto password = (const char*)page + WIFI_CONNECTION_PASSWORD;
        calculatePmk(password, strnlen(password, WIFI_CONNECTION_PASSWORD_SIZE), connection->ssid, ssidLength,
            connection->pmk);
    }
}

/// @brief Adds a connection for games in DSi mode to those that the game sees, as one that the game knows.
static void addTwlConnection(wifi_bridge_t* bridge, u32 index, const u8* pages)
{
    const u32 security = usesWpa(pages) ? pages[WIFI_CONNECTION_WPA_TYPE] :
        (pages[WIFI_CONNECTION_WEP_MODE] != 0 ? WIFI_SECURITY_WEP : WIFI_SECURITY_OPEN);
    writeConnection(&bridge->connections[index], pages, getTwlSsidLength(pages), security);

    u8* page = bridge->gamePages[index];
    memcpy(page, pages, WIFI_CONNECTION_STATUS);
    // The name and the password of a proxy server: games in DS mode do not have any.
    memset(page, 0, WIFI_CONNECTION_SSID);
    // Only the four WEP keys and the name of the network are left of what is before the addresses.
    memset(page + WIFI_CONNECTION_SSID + WIFI_CONNECTION_SSID_SIZE, 0,
        WIFI_CONNECTION_WEP_KEYS - WIFI_CONNECTION_SSID - WIFI_CONNECTION_SSID_SIZE);
    if (security != WIFI_SECURITY_WEP)
    {
        memset(page + WIFI_CONNECTION_WEP_KEYS, 0, WIFI_CONNECTION_WEP_KEYS_SIZE);
        page[WIFI_CONNECTION_WEP_MODE] = 0;
    }
    memcpy(page + WIFI_CONNECTION_MTU, pages + WIFI_CONNECTION_MTU, sizeof(u16));
}

/// @brief Fills the pages that the game sees and the connections for them.
static void addConnections(wifi_bridge_t* bridge, bool useDns, u32 dns)
{
    u32 count = 0;
    for (u32 i = 0; i < WIFI_BRIDGE_TWL_CONNECTIONS; i++)
    {
        alignas(4) u8 pages[TWL_CONNECTION_SIZE];
        if (readTwlConnection(i, pages))
            addTwlConnection(bridge, count++, pages);
    }
    for (u32 i = 0; i < WIFI_BRIDGE_CONNECTION_COUNT && count < WIFI_BRIDGE_CONNECTION_COUNT; i++)
    {
        const u8* page = bridge->realPages[i];
        if (!wifiSettings_isConnection(page))
            continue;
        const u32 ssidLength = strnlen((const char*)page + WIFI_CONNECTION_SSID, WIFI_CONNECTION_SSID_SIZE);
        writeConnection(&bridge->connections[count], page, ssidLength,
            page[WIFI_CONNECTION_WEP_MODE] != 0 ? WIFI_SECURITY_WEP : WIFI_SECURITY_OPEN);
        memcpy(bridge->gamePages[count++], page, DNS_HOOK_PAGE_SIZE);
    }
    for (u32 i = 0; i < WIFI_BRIDGE_CONNECTION_COUNT; i++)
    {
        u8* page = bridge->gamePages[i];
        if (i >= count)
            page[WIFI_CONNECTION_STATUS] = WIFI_CONNECTION_NOT_SET_UP;
        else if (useDns)
        {
            const u32 newDns[2] = { dns, dns };
            memcpy(page + WIFI_CONNECTION_DNS, newDns, sizeof(newDns));
        }
        page[WIFI_CONNECTION_NUMBER] = i < count ? 1 << i : 0;
        // The Nintendo WFC ID of the console is in each page.
        memcpy(page + WIFI_CONNECTION_USER_ID, bridge->realPages[i] + WIFI_CONNECTION_USER_ID,
            WIFI_CONNECTION_CRC - WIFI_CONNECTION_USER_ID);
        wifiSettings_updateCrc(page);
    }
}

void wifiBridge_install(bool useDns, u32 dns)
{
    auto bridge = (wifi_bridge_t*)WIFI_BRIDGE_ADDRESS;
    memcpy(bridge, wifiBridge_bin, wifiBridge_bin_size);
    memset((u8*)bridge + wifiBridge_bin_size, 0, bridge->totalSize - wifiBridge_bin_size);
    bridge->pagesAddress = wifiSettings_getPagesAddress();
    flash_readBytes(bridge->pagesAddress, bridge->realPages[0], sizeof(bridge->realPages));
    flash_readBytes(FLASH_MAC_ADDRESS, bridge->macAddress, sizeof(bridge->macAddress));
    const u32 lastPage = WIFI_SETTINGS_NTR_PAGES - 1; // it has no connection
    memcpy(bridge->gamePages[lastPage], bridge->realPages[lastPage], DNS_HOOK_PAGE_SIZE);
    addConnections(bridge, useDns, dns);

    REG_WIFI_SELECT |= WIFI_SELECT_NTR;
    mcu_writeReg(MCU_REG_WIFI, MCU_WIFI_ON);
}
