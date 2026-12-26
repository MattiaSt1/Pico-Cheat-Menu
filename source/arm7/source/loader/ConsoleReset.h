#pragma once

/// @brief Restarts a DSi or 3DS, which then boots the DS card again, so that Pico Launcher starts as after turning
///        on the console. This is the only way from DS mode back to DSi mode. Does not return, unless the console is
///        a DS or its DSi hardware is locked.
///
/// The start of main memory is overwritten before the restart, also the mailbox.
void consoleReset_run();
