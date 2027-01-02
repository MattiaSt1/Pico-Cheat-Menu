#pragma once
#include "pxiHook.h"

// Takes the place of the wireless manager of the SDK while the game is online. Its requests to look for networks, to
// join one and to send data go to the Wi-Fi module of the DSi (see wifi.h), and the answers look like those of the
// wireless manager. It receives all other requests itself.
//
// The original part of the design, which requests the module handles and what the game expects from them, comes from
// gen4-wpa by John Adler (arm7/src/wm_twl.c, Apache License 2.0, see licenses/apache-2.0.txt).

/// @brief Handles a request of the ARM9. Returns false if it is for the original wireless manager.
/// @param data The word from the ARM9, which is the address of the request.
/// @param original The function of the game for these words. Some requests are passed to it later.
bool wirelessManager_receive(u32 data, pxi_callback_t original);

/// @brief Returns whether the worker has something to do.
bool wirelessManager_isActive(void);

/// @brief The code of the worker (see worker.h).
void wirelessManager_run(void);

/// @brief Sends the waiting callbacks to the ARM9, as far as it is ready for them.
void wirelessManager_sendCallbacks(void);
