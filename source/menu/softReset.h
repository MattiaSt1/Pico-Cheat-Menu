#pragma once

// The soft reset of the menu: starts the game again, also if the game has no soft reset of its own.
//
// A game with a soft reset calls OS_ResetSystem of the SDK, which stops both processors. Pico Loader changes that
// function so that it boots /_pico/picoLoader7.bin and picoLoader9.bin again. Not every game has the function, so this
// does the same without the code of the game: it stops the arm7 through the marker cheat, loads the two files, which
// are those of the parasite, and boots them with the same parameters. From there on, both kinds of soft reset are the
// same (see arm7/source/loader/LauncherData.h).
//
// Returning to Pico Launcher works the same way, but passes the path of the boot file of the DSpico instead of the
// cheat list, like an application that exits to the launcher. The parasite then restarts
// the console, which boots the DSpico again. A DS cannot do that: there, the parasite only loads the real Pico Loader.

#include "menuState.h"

/// @brief Returns whether the parasite has prepared the soft reset for this game.
bool softReset_canRestartGame(void);

/// @brief Returns whether the parasite has found its own files and Pico Launcher.
bool softReset_canStartLauncher(void);

/// @brief Starts the game again. Only returns if the arm7 of the game does not react. The touch hook must be off.
/// @param numberOfCheats The number of cheats in the cheat list, including the marker. They stay on.
void softReset_restartGame(u32 numberOfCheats);

/// @brief Returns to Pico Launcher. Only returns if the arm7 of the game does not react. The touch hook must be off.
void softReset_startLauncher(void);
