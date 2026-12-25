#pragma once
#include <nds/ndstypes.h>

/// @brief Returns the checksum of the Wi-Fi settings: CRC-16 with the polynomial 0xA001, starting with 0. Each byte
///        takes a few instructions instead of a loop over its bits, since the DNS hook uses it in an interrupt.
static inline u32 wifi_getCrc(const u8* data, u32 size)
{
    u32 crc = 0;
    while (size--)
    {
        u32 index = (crc ^ *data++) & 0xFF;
        u32 parity = index ^ (index >> 4);
        parity = (0x6996 >> (parity & 0xF)) & 1;
        crc = (crc >> 8) ^ (index << 6) ^ (index << 7) ^ (parity ? 0xC001 : 0);
    }
    return crc;
}
