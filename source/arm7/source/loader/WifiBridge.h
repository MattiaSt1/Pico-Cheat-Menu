#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The parasite's part of the Wi-Fi bridge, which lets a game in DS mode use the connections for games in DSi mode, with
// WPA or WPA2 (see wifiBridge/wifiBridge.c and WifiBridgeDefinitions.h).

/// @brief Returns whether the bridge can run on this console, now or after it switches to DS mode.
///        Always false on a DS or DS Lite, without touching any hardware. \see parasite_mailbox_t::supportsCpuBoost must
///        be set.
bool wifiBridge_isAvailable(const parasite_mailbox_t* box);

/// @brief Returns the number of connections for games in DSi mode that are set up on the console. The connections must
///        have been counted with \see wifiSettings_countConnections before.
u32 wifiBridge_countConnections();

/// @brief Copies the bridge to its memory, with the connections of the console. The console must be in DS mode.
/// @param useDns Whether the connections get the DNS server \p dns instead of those that they have.
void wifiBridge_install(bool useDns, u32 dns);
