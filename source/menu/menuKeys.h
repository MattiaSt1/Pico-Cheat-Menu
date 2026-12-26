#pragma once

// The buttons of the console, for the in-game cheat menu (see KEY_A in menuUi.h).

#include "menuUi.h"

/// @brief Returns the pressed keys as set bits.
u32 menuKeys_read(void);

/// @brief Returns the direction keys to act on in this frame: the ones just pressed and, while they are held, the held
///        ones after REPEAT_DELAY frames and then every REPEAT_RATE frames. Keys that were already held when the menu
///        opened do not repeat until they are pressed again.
u32 menuKeys_repeatDirections(u32 keys, u32 pressed);
