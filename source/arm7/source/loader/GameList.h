#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "ndsHeader.h"

// Files that store a choice made for individual games as a list of games: an array of \see parasite_game_entry_t.
// Entries that are all zero are free.

/// @brief Returns the entry of the given game in a list.
parasite_game_entry_t gameList_getEntry(const nds_header_ntr_t* romHeader);

/// @brief Returns whether the given game is in the list. An unknown game, with an entry that is all zero, never is.
bool gameList_contains(const char* path, const parasite_game_entry_t& game);

/// @brief Adds the given game to the list or removes it. Only the entry of the game is written, so that a failed write
///        does not change the other games. Returns false if the list could not be changed.
bool gameList_set(const char* path, const parasite_game_entry_t& game, bool listed);
