#pragma once

// Editor for the name of a cheat of the user. It takes the place of the open screen: the name, and below it a
// keyboard.

#include "menuUi.h"

/// @brief What nameEditor_handleKeys did with the keys.
enum
{
    NAME_EDITOR_CONTINUE,
    NAME_EDITOR_CONFIRMED,
    NAME_EDITOR_CANCELLED
};

/// @brief Starts editing a name.
/// @param name The name to change, or an empty string for a new name.
/// @param defaultNumber An empty name becomes "Cheat <defaultNumber>".
void nameEditor_start(const char* name, u32 defaultNumber);

/// @brief Returns whether a name is edited.
bool nameEditor_isOpen(void);

/// @brief Returns the edited name, without spaces at its end.
const char* nameEditor_getName(void);

/// @brief Handles the keys while a name is edited: the directions select a key of the keyboard and A uses it. The key
///        "Save" confirms the name. The key "Exit" and B cancel the change. These close the editor. Returns one of the
///        values above.
u32 nameEditor_handleKeys(u32 keys, u32 pressed);

/// @brief Writes the functions of the buttons to the footer.
void nameEditor_putKeys(text_row_t* row);

/// @brief Places the box of the selected key.
void nameEditor_drawSelection(void);

/// @brief Writes the header.
void nameEditor_drawHeader(text_row_t* row);

/// @brief Draws the rows of the editor.
void nameEditor_draw(void);
