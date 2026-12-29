#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// Status screen of the parasite. The top screen shows the game, the progress of the parasite and whether the cheat menu
// is available. The bottom screen shows the options for the game (the mode, the combination that opens the cheat menu
// and the settings), the countdown and the commit of the build, and it can return to Pico Launcher. It can be
// controlled with the buttons and with the touch screen.

#define STATUS_SCREEN_FRAMES_PER_SECOND 60

/// @brief Shows the status screen at the next \see statusScreen_update.
void statusScreen_show();

/// @brief Turns the bottom screen off and its backdrop back to black, the color that the real Pico Loader and the game
///        expect.
void statusScreen_finish();

/// @brief Waits for the start of the next vblank. If the status screen is shown, it then draws what changed in
///        \p box.
void statusScreen_update(parasite_mailbox_t* box);

/// @brief Returns whether the hotkey editor or the settings are open. The game does not start until they are closed.
bool statusScreen_editorActive();

/// @brief Sets the frames left before the game starts, out of \p total frames, shown once the cheat menu is decided.
void statusScreen_setCountdown(u32 remaining, u32 total);

/// @brief Returns whether the user requested to start the game right away, once the cheat menu is decided. An A that is
///        still held from the launcher, or from an editor, only counts after it is released.
bool statusScreen_startRequested();

/// @brief Returns whether the user requested to return to Pico Launcher. This is already possible while the game is
///        prepared.
bool statusScreen_launcherRequested();

/// @brief Returns whether the user moved to another option or changed the mode in the last \see statusScreen_update.
///        The countdown then restarts, to leave time for further changes.
bool statusScreen_restartsCountdown();

/// @brief Returns whether the countdown is stopped: after the user stopped it with X or the touch screen, and while the
///        pen presses an area.
bool statusScreen_isPaused();
