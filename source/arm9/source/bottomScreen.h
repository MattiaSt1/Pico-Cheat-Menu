#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The bottom screen of the status screen: the options, one of the editors, or that the game cannot start.

/// @brief Draws the bottom screen on its canvas, without the bar that moves, and sets what can be touched.
void bottomScreen_draw(const parasite_mailbox_t* box);

/// @brief Draws the bar that moves in every frame, if the open screen has one: the countdown, or how long a button has
///        been held in the hotkey editor. Returns false if the bar did not change.
/// @param redraw Whether the bottom screen was drawn again.
/// @param top Receives the first row of the bar.
/// @param bottom Receives the row after the bar.
bool bottomScreen_drawBar(const parasite_mailbox_t* box, bool redraw, u32& top, u32& bottom);
