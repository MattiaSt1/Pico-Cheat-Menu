#pragma once

// The state that all parts of the in-game cheat menu share.

#include "utilities.h"

/// @brief The screens of the menu.
enum
{
    SCREEN_LIST,
    SCREEN_DESCRIPTION,
    SCREEN_OPTIONS,
    SCREEN_GAME_SETTINGS,
    SCREEN_SEARCH_OPTIONS,
    SCREEN_SEARCH_RESULTS,
    SCREEN_RESULT,
    SCREEN_MY_CHEAT
};

// Hidden visibility makes the compiler use pc-relative instead of GOT-based access.
#pragma GCC visibility push(hidden)

/// @brief The resident part, which stays in the memory of the game while the menu is closed.
extern cheat_menu_resident_t* gResident;

/// @brief The cheat menu data of the game, in the menu image.
extern cheat_menu_data_t* gData;

/// @brief The open screen (\see SCREEN_LIST).
extern u32 gScreen;

/// @brief Whether cheats or locked values changed, so that the cheat list is written again when the menu is closed.
extern bool gCheatsChanged;

#pragma GCC visibility pop

/// @brief Returns the part of the cheat menu data at the given offset.
static inline void* menuState_getDataPart(u32 offset)
{
    return (u8*)gData + offset;
}
