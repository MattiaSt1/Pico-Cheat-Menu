#pragma once
#include <nds/ndstypes.h>
#include "core/mini-printf.h"

/// @brief The size of the longest address as text, with the 0 at its end.
#define DNS_ADDRESS_TEXT_SIZE           16

/// @brief Writes an address (\see DNS_ADDRESS) as text, such as 178.62.43.212.
/// @param text Room for DNS_ADDRESS_TEXT_SIZE characters.
/// @return \p text.
static inline const char* dnsAddress_toText(u32 address, char* text)
{
    mini_snprintf(text, DNS_ADDRESS_TEXT_SIZE, "%u.%u.%u.%u", address & 0xFF, (address >> 8) & 0xFF,
        (address >> 16) & 0xFF, address >> 24);
    return text;
}
