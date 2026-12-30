#pragma once

// Formats the numbers that the in-game cheat menu shows.

#include "utilities.h"

// Digits of the largest number that the menu shows, 4294967295.
#define MAX_DIGITS              10
// Characters of the longest position in a list, such as 12/345.
#define POSITION_LENGTH         (2 * MAX_DIGITS + 1)

/// @brief Removes the digit with the given place from *value and returns it. Place 0 is the first of MAX_DIGITS digits.
u32 menuText_takeDigit(u32* value, u32 place);

/// @brief Formats a decimal number without division. Returns its length.
u32 menuText_formatNumber(char* dst, u32 value);

/// @brief Formats "<number>/<count>". Returns its length, which is at most POSITION_LENGTH.
u32 menuText_formatPosition(char* dst, u32 number, u32 count);

/// @brief Returns the name of the size of a value: 1, 2 or 4 bytes.
const char* menuText_getSizeName(u32 size);

/// @brief Formats a number as 8 hexadecimal digits.
void menuText_formatHex(char* dst, u32 value);
