#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// Status screen of the parasite. The top screen shows the game, the progress of the parasite and whether the cheat menu
// is available. The bottom screen shows what can be changed before the game starts (the mode, the combination that
// opens the cheat menu and the DNS server), the countdown and the commit of the build. It can be controlled with the
// buttons and with the touch screen.

#define STATUS_SCREEN_FRAMES_PER_SECOND 60

/// @brief Shows the status screen at the next \see statusScreen_update.
void statusScreen_show();

/// @brief Turns the bottom screen off and its backdrop back to black, the color that the real Pico Loader and the game
///        expect.
void statusScreen_finish();

/// @brief Waits for the start of the next vblank. If the status screen is shown, it then draws what changed in
///        \p box.
void statusScreen_update(parasite_mailbox_t* box);

/// @brief Returns whether the hotkey editor or the list of DNS servers is open. The game does not start until it is
///        closed.
bool statusScreen_editorActive();

/// @brief Sets the frames left before the game starts, out of \p total frames, shown once the cheat menu is decided.
void statusScreen_setCountdown(u32 remaining, u32 total);

/// @brief Returns whether A was pressed to start the game right away, once the cheat menu is decided. An A that is
///        still held from the launcher, or from an editor, only counts after it is released.
bool statusScreen_startRequested();

/// @brief Returns whether the countdown is stopped: while X is held, or after the touch screen was used to stop it.
bool statusScreen_isPaused();
