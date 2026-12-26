#pragma once

// Editor for a number, one decimal digit at a time: the search value or the value of a result.

#include "menuUi.h"

/// @brief What numberEditor_handleKeys did with the keys.
enum
{
    NUMBER_EDITOR_CONTINUE,
    NUMBER_EDITOR_CONFIRMED,
    NUMBER_EDITOR_CANCELLED
};

/// @brief Starts editing the given number, which must fit in the given size in bytes, with its last digit selected.
void numberEditor_start(u32 value, u32 size);

/// @brief Closes the editor.
void numberEditor_close(void);

/// @brief Returns whether a number is edited.
bool numberEditor_isOpen(void);

/// @brief Returns the edited number, limited to the largest value of the given size in bytes.
u32 numberEditor_getValue(u32 size);

/// @brief Handles the keys while a number is edited: Left and Right select a digit, Up and Down change it, A confirms
///        the number and B cancels the change, which both close the editor. Returns one of the values above.
u32 numberEditor_handleKeys(u32 keys, u32 pressed);

/// @brief Returns the width of the digits in pixels.
u32 numberEditor_getWidth(void);

/// @brief Writes the digits of the number from x on. The selected digit is yellow.
void numberEditor_put(text_row_t* row, u32 x);

/// @brief Selects the digit that is x pixels from the start of the number. If it is selected already, returns the
///        button that changes it, or else 0.
u32 numberEditor_touch(u32 x);
