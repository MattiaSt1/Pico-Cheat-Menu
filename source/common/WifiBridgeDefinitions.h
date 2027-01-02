#pragma once
#include <nds/ndstypes.h>
#include "DnsHookDefinitions.h"

// Interface between the parasite and the Wi-Fi bridge: a program that lets a game in DS mode use the internet
// connections that only games in DSi mode can use otherwise, with WPA or WPA2 (see wifiBridge/wifiBridge.c).
//
// The bridge is in the shared WRAM of the DSi (WRAM-A), which a console in DS mode does not use. It takes no memory of
// the game, and it stays there when the game is reset. The parasite maps the memory to the ARM7 when it switches the
// console to DS mode, copies the bridge there and fills in the fields of its header. The marker cheat runs the bridge
// on the ARM7 in every frame (cheat_menu_list_header_t::wifiCall).

/// @brief The memory of the bridge, as the ARM7 sees it. A DS repeats the shared WRAM here, which games only use from
///        0x037F8000 on.
#define WIFI_BRIDGE_ADDRESS             0x03700000
#define WIFI_BRIDGE_MEMORY_SIZE         0x00040000

/// @brief The connections for games in DSi mode: each has two pages in the firmware flash. The first one has the same
///        layout as those of the other connections, and the second one has the key of the network.
#define WIFI_BRIDGE_TWL_CONNECTIONS     3
#define WIFI_BRIDGE_CONNECTION_COUNT    3

/// @brief Offsets in the pages of a connection, in addition to \see WIFI_CONNECTION_DNS.
#define WIFI_CONNECTION_SSID            0x40
#define WIFI_CONNECTION_SSID_SIZE       32
#define WIFI_CONNECTION_WEP_KEYS        0x80
#define WIFI_CONNECTION_WEP_KEYS_SIZE   0x40
#define WIFI_CONNECTION_WEP_MODE        0xE6
#define WIFI_CONNECTION_SSID_LENGTH     0xE8 // only for games in DSi mode
#define WIFI_CONNECTION_MTU             0xEA
#define WIFI_CONNECTION_NUMBER          0xEF
#define WIFI_CONNECTION_USER_ID         0xF0 // the Nintendo WFC ID, up to the checksum
#define WIFI_CONNECTION_PMK             0x100
#define WIFI_CONNECTION_PASSWORD        0x120
#define WIFI_CONNECTION_PASSWORD_SIZE   64
#define WIFI_CONNECTION_WPA_TYPE        0x181

/// @brief The security of a connection. The values of WPA and WPA2 are those of \see WIFI_CONNECTION_WPA_TYPE.
enum
{
    WIFI_SECURITY_OPEN,
    WIFI_SECURITY_WEP,
    WIFI_SECURITY_WPA_TKIP = 4,
    WIFI_SECURITY_WPA2_TKIP,
    WIFI_SECURITY_WPA_AES,
    WIFI_SECURITY_WPA2_AES
};

/// @brief A connection that the game can use, with everything that is needed to join the network.
typedef struct
{
    u8 ssid[WIFI_CONNECTION_SSID_SIZE];
    u8 ssidLength;  ///< 0 if there is no connection.
    u8 security;    ///< \see WIFI_SECURITY_OPEN
    u8 wepMode;     ///< The size of the WEP key: 1 = 5 bytes, 2 = 13 bytes, 3 = 16 bytes.
    u8 reserved;
    u8 wepKey[16];
    u8 pmk[32];     ///< The key of the network for WPA and WPA2, which the console calculates from the password.
} wifi_bridge_connection_t;

/// @brief Header of the bridge, at \see WIFI_BRIDGE_ADDRESS.
typedef struct
{
    /// @brief The first instruction (read-only). The marker cheat jumps to it.
    u32 entry;

    /// @brief The function that calculates the key of a network with WPA or WPA2 (read-only): void (const char*
    ///        password, u32 passwordLength, const u8* ssid, u32 ssidLength, u8* pmk). It takes a few seconds.
    u32 calculatePmk;

    /// @brief The size of the bridge in memory, including its zero-initialized data (read-only).
    u32 totalSize;

    /// @brief Address in the flash of the pages with the connections of all consoles (set by the parasite).
    u32 pagesAddress;

    /// @brief The pages as they are in the flash (set by the parasite and updated by the bridge).
    u8 realPages[WIFI_SETTINGS_NTR_PAGES][DNS_HOOK_PAGE_SIZE];

    /// @brief The pages as the game sees them (set by the parasite and updated by the bridge). Every connection is one
    ///        without a key, or with a WEP key, since the game does not know any others.
    u8 gamePages[WIFI_SETTINGS_NTR_PAGES][DNS_HOOK_PAGE_SIZE];

    /// @brief The connections in the pages that the game sees (set by the parasite).
    wifi_bridge_connection_t connections[WIFI_BRIDGE_CONNECTION_COUNT];

    /// @brief The MAC address of the console (set by the parasite).
    u8 macAddress[6];
    u8 reserved[2];
} wifi_bridge_t;
