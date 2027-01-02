#pragma once
#include <nds/ndstypes.h>
#include <stdbool.h>
#include "pxiHook.h"
#include "WifiBridgeDefinitions.h"

// The connections that the game sees. The game reads and writes the pages of the three connections for games in DS mode
// in the firmware flash, with commands for the NVRAM driver of its ARM7. The bridge answers these commands with its own
// pages, so the game sees the connections of the DSi or 3DS, as connections without a key.
//
// Only the Nintendo WFC ID, which the game stores in the same pages, is ever written to the flash. The connections of
// the console never change, and what the user changes in the settings of a game only lasts until the game ends.

/// @brief Handles a word that the ARM9 sent to the NVRAM driver.
/// @param driver The function of the game for these words.
void connections_receive(u32 tag, u32 data, u32 error, pxi_callback_t driver);

/// @brief Sends the answer to the last command of the game if it is due. Must be called once per frame.
void connections_update(void);

/// @brief Returns whether the game has read the connections during the last seconds.
bool connections_wereRead(void);

/// @brief Finds the connection with a name, or returns \c nullptr.
const wifi_bridge_connection_t* connections_find(const u8* ssid, u32 ssidLength);
