#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The Wi-Fi settings of the console, and the DNS server that replaces theirs for the game.

/// @brief Finds the Wi-Fi settings in the firmware flash and returns the number of connections that are set up and that
///        the game can use.
/// @param dsiGame Whether the game can use the connections for games in DSi mode.
u32 wifiSettings_countConnections(bool dsiGame);

/// @brief Returns the address in the flash of the pages with the connections of all consoles. The connections must have
///        been counted before.
u32 wifiSettings_getPagesAddress();

/// @brief Returns the address in the flash of the pages with the connections for games in DSi mode, or 0 if the console
///        does not have them. The connections must have been counted before.
u32 wifiSettings_getTwlPagesAddress();

/// @brief Returns whether a page has a connection that is set up.
bool wifiSettings_isConnection(const u8* page);

/// @brief Returns whether the checksum of a page is correct.
bool wifiSettings_hasValidCrc(const u8* page);

/// @brief Calculates the checksum of a page after a change.
void wifiSettings_updateCrc(u8* page);

/// @brief Returns the size of the DNS hook with its copy of the Wi-Fi settings, for the connections that were counted
///        last.
u32 wifiSettings_getDnsHookSize();

/// @brief Writes the DNS hook with the Wi-Fi settings of the console to \p memory.
/// @param dns The address of the DNS server.
/// @param dsiGame See \see wifiSettings_countConnections.
void wifiSettings_writeDnsHook(void* memory, u32 dns, bool dsiGame);
