#pragma once
#include "WifiBridgeDefinitions.h"

/// @brief The header of the bridge, in entry.s.
extern wifi_bridge_t wifiBridge_header;

/// @brief Runs the bridge in the vblank interrupt of the game, once per frame.
void wifiBridge_update(void);
