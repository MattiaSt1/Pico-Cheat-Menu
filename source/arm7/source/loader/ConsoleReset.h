#pragma once

/// @brief Restarts a DSi or 3DS, which then boots the DS card again, so that Pico Launcher starts as after a cold boot.
///        This is the only way from DS mode back to DSi mode. Does not return, unless the console is a DS or its DSi
///        hardware is locked.
///
/// The start of main memory, including the mailbox, is overwritten before the restart.
void consoleReset_run();
