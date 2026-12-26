#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The top screen of the status screen: the game, the progress of the parasite and why something does not work.

/// @brief Draws the top screen on its canvas.
void topScreen_draw(const parasite_mailbox_t* box);

/// @brief Shows the animated icon of the game, if it has one, on top of the top screen. Must be called in every frame.
/// @param redraw Whether the top screen was drawn again, with the icon that does not move.
void topScreen_updateIcon(const parasite_mailbox_t* box, bool redraw);
