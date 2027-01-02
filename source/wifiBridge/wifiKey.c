#include <nds/ndstypes.h>
#include "crypto.h"

#define PMK_SIZE        32
#define PMK_ITERATIONS  4096 // defined by WPA

/// @brief Calculates the key of a network, \see wifi_bridge_t::calculatePmk.
void wifiKey_calculatePmk(const char* password, u32 passwordLength, const u8* ssid, u32 ssidLength, u8* pmk)
{
    pbkdf2_sha1((const u8*)password, passwordLength, ssid, ssidLength, PMK_ITERATIONS, pmk, PMK_SIZE);
}
