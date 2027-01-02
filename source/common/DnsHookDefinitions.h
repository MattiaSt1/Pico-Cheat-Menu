#pragma once
#include <nds/ndstypes.h>

// Interface between the parasite and the DNS hook, a small program in the cheat list that replaces the DNS server of
// the Wi-Fi connections for the game (see dnsHook/dnsHook.c). The parasite adds it after the DLDI driver of the
// resident part, and the marker cheat runs it on the ARM7 in every frame (cheat_menu_list_header_t::wifiCall).
//
// Layout: dns_hook_t, its code, and a copy of the pages of the firmware flash with the Wi-Fi settings (see dnsPages.h).

/// @brief Size of a page of the firmware flash.
#define DNS_HOOK_PAGE_SIZE              0x100

/// @brief Offsets in the page of a Wi-Fi connection: the primary and the secondary DNS server, the status and the
///        checksum of everything before it.
#define WIFI_CONNECTION_DNS             0xC8
#define WIFI_CONNECTION_STATUS          0xE7
#define WIFI_CONNECTION_CRC             0xFE

/// @brief Status of a connection that is not set up.
#define WIFI_CONNECTION_NOT_SET_UP      0xFF

/// @brief The Wi-Fi settings of all consoles: the pages of the connections 1-3 and one more page, before the user
///        settings. The DSi and the 3DS have the three connections for games in DSi mode below them, with two pages
///        each; the DNS servers are in the first one.
#define WIFI_SETTINGS_NTR_PAGES         4
#define WIFI_SETTINGS_NTR_CONNECTIONS   0b0111
#define WIFI_SETTINGS_TWL_PAGES         (6 + WIFI_SETTINGS_NTR_PAGES)
#define WIFI_SETTINGS_TWL_CONNECTIONS   (0b010101 | (WIFI_SETTINGS_NTR_CONNECTIONS << 6))
#define WIFI_SETTINGS_MAX_CONNECTIONS   6

/// @brief Free memory after the copy of the pages, since they get larger when the game stores its Nintendo WFC ID in
///        them or when the user sets up a connection in the game.
#define DNS_HOOK_SPARE_SIZE             256

/// @brief Header of the DNS hook. The hook is position independent.
typedef struct
{
    /// @brief The first instruction (read-only). The marker cheat jumps to it.
    u32 entry;

    /// @brief Offset of the function that takes the place of a callback of the game (read-only).
    u32 callbackOffset;

    /// @brief Size of the hook in memory, including its zero-initialized data (read-only). The pages follow it.
    u32 totalSize;

    /// @brief The DNS server that the game uses as primary and as secondary one (set by the parasite).
    u32 dns;

    /// @brief Address in the flash and number of the pages (set by the parasite).
    u32 pagesAddress;
    u32 pageCount;

    /// @brief The pages with the DNS servers of a connection, one bit for each page (set by the parasite).
    u32 connectionPages;

    /// @brief Size of the memory for the copy of the pages, which follows the hook (set by the parasite).
    u32 pagesSize;

    /// @brief The DNS servers that the console has for each connection, while the copy has the chosen one (set by the
    ///        parasite and updated by the hook).
    u32 consoleDns[WIFI_SETTINGS_MAX_CONNECTIONS][2];
} dns_hook_t;
