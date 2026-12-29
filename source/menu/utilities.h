#pragma once

// Helpers that all parts of the in-game cheat menu use. The menu is linked without a C library and without the
// division routines of the compiler.

#include <stddef.h>
#include <nds/ndstypes.h>
#include "CheatMenuDefinitions.h"

#define REG_VCOUNT              (*(vu16*)0x04000006)

/// @brief Defined in entry.s. Hidden visibility makes the compiler use pc-relative instead of GOT-based access.
extern cheat_menu_image_header_t cheatmenu_header __attribute__((visibility("hidden")));
void cheatmenu_cleanDataCache(const void* start, u32 size) __attribute__((visibility("hidden")));
void cheatmenu_invalidateDataCache(const void* start, u32 size) __attribute__((visibility("hidden")));

/// @brief The compiler may emit calls to these.
void* memset(void* dst, int value, size_t count);
void* memcpy(void* dst, const void* src, size_t count);

/// @brief Returns the length of a string, without the 0 at its end.
u32 stringLength(const char* string);

/// @brief Unsigned division.
u32 divide(u32 numerator, u32 denominator);

/// @brief Sets a word that the ARM7 reads. The ARM7 does not see the data cache of the ARM9.
void setSharedWord(vu32* word, u32 value);

/// @brief Waits for the start of the next vblank.
void waitVBlank(void);
