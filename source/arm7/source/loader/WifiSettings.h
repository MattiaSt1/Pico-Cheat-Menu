#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The Wi-Fi settings of the console and the DNS server that the game gets instead of theirs.

/// @brief Loads the DNS server that was last chosen on the status screen.
void wifiSettings_loadDns(parasite_mailbox_t* box);

/// @brief Saves the DNS server that was chosen on the status screen, if it changed.
void wifiSettings_saveDns(const parasite_mailbox_t* box);

/// @brief Finds the Wi-Fi settings in the firmware flash and returns the number of connections that are set up and that
///        the game can use.
/// @param dsiGame Whether the game can use the connections for games in DSi mode.
u32 wifiSettings_countConnections(bool dsiGame);

/// @brief Returns the size of the DNS hook with its copy of the Wi-Fi settings.
/// @param dsiGame See \see wifiSettings_countConnections.
u32 wifiSettings_getDnsHookSize(bool dsiGame);

/// @brief Writes the DNS hook with the Wi-Fi settings of the console to \p memory.
/// @param dns The address of the DNS server.
/// @param dsiGame See \see wifiSettings_countConnections.
void wifiSettings_writeDnsHook(void* memory, u32 dns, bool dsiGame);
