#pragma once
#include <nds/ndstypes.h>

// The hotkey editor on the bottom screen (see hotkeyEditor.h).

#define EDITOR_BAR_Y            164
#define EDITOR_BAR_HEIGHT       5

/// @brief Draws the editor on the background of the bottom screen, without its bar.
void hotkeyEditorView_draw();

/// @brief Draws how long Start or X have been held in the hotkey editor. Returns false if the bar did not change.
bool hotkeyEditorView_drawBar(bool redraw);
