#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The Wi-Fi settings of the console and the DNS server that the game gets instead of theirs.

/// @brief Finds the Wi-Fi settings in the firmware flash and returns the number of connections that are set up and that
///        the game can use.
/// @param dsiGame Whether the game can use the connections for games in DSi mode.
u32 wifiSettings_countConnections(bool dsiGame);

/// @brief Returns the size of the DNS hook with its copy of the Wi-Fi settings, for the connections that were counted
///        last.
u32 wifiSettings_getDnsHookSize();

/// @brief Writes the DNS hook with the Wi-Fi settings of the console to \p memory.
/// @param dns The address of the DNS server.
/// @param dsiGame See \see wifiSettings_countConnections.
void wifiSettings_writeDnsHook(void* memory, u32 dns, bool dsiGame);
