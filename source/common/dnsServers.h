#pragma once
#include <nds/ndstypes.h>

// The DNS servers that the status screen offers for the alternative servers of the Nintendo Wi-Fi Connection. The
// chosen one is used as primary and as secondary DNS server.

/// @brief An IPv4 address in the byte order of the Wi-Fi settings of the console: the first number is the first byte.
#define DNS_ADDRESS(a, b, c, d)         ((a) | ((b) << 8) | ((c) << 16) | ((u32)(d) << 24))

/// @brief The choices of the status screen. The numbers are stored in \see PARASITE_DNS_PATH.
#define DNS_SERVER_KAERU                0
#define DNS_SERVER_WIIMMFI              1
#define DNS_SERVER_ALTWFC               2
#define DNS_SERVER_WIILINK              3
#define DNS_SERVER_CUSTOM               4 // the address that was entered on the status screen
#define DNS_SERVER_CONSOLE              5 // the DNS servers that were set on the console
#define DNS_SERVER_COUNT                6

/// @brief The recommended server, used until another one is chosen.
#define DNS_SERVER_DEFAULT              DNS_SERVER_KAERU

/// @brief Returns the address of the given choice, or 0 for \see DNS_SERVER_CONSOLE.
static inline u32 dnsServer_getAddress(u32 server, u32 customAddress)
{
    switch (server)
    {
        case DNS_SERVER_KAERU:      return DNS_ADDRESS(178, 62, 43, 212);
        case DNS_SERVER_WIIMMFI:    return DNS_ADDRESS(95, 217, 77, 181);
        case DNS_SERVER_ALTWFC:     return DNS_ADDRESS(172, 104, 88, 237);
        case DNS_SERVER_WIILINK:    return DNS_ADDRESS(5, 161, 56, 11);
        case DNS_SERVER_CUSTOM:     return customAddress;
        default:                    return 0;
    }
}

/// @brief Returns whether the given address can be used as custom one: 0.0.0.0, with which the game gets the DNS servers
///        from the router, or an address that a server can have, so not another one that starts with 0, the console
///        itself (127.x.x.x), a multicast address or a reserved one.
static inline bool dnsServer_isValidAddress(u32 address)
{
    u32 first = address & 0xFF;
    return address == 0 || (first != 0 && first != 127 && first < 224);
}
