#pragma once
#include <nds/ndstypes.h>

/// @brief Switches a console that runs in DSi mode to DS mode, together with the arm9 part (\see dsMode_switchArm9). It
///        cannot be undone until the console restarts. The arm9 part must be waiting for \see
///        PARASITE_SYNC_ARM7_DS_MODE.
/// @param gameCode The game code of the game, for its speaker volume.
void dsMode_switchArm7(u32 gameCode);
