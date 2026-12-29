#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The cheat list that the parasite passes to the real Pico Loader (\see cheat_menu_list_header_t).

/// @brief Builds the cheat list for the real Pico Loader: the marker, the launcher cheats as they are (Pico Loader
///        preprocesses them), room to turn on more cheats, the resident part with the DLDI driver, and room
///        for the DNS hook if the console has a Wi-Fi connection (\see cheatList_installDnsHook).
/// @param dsiModeAddress The address of the list if the game starts in DSi mode, or 0 (\see
///        gameRom_findDsiModeListAddress).
cheat_menu_list_header_t* cheatList_build(const parasite_mailbox_t* box, u32 activeCheatsSize, u32 imageSize,
    u32 dsiModeAddress);

/// @brief Builds the cheat list for a game without the cheat menu: the same list, but without a menu image and without
///        room for more cheats. It applies the settings and identifies the game to the parasite after a soft reset.
cheat_menu_list_header_t* cheatList_buildForSettings(const parasite_mailbox_t* box);

/// @brief Returns whether a game without the cheat menu needs that list. If not, the real Pico Loader starts it without
///        any changes by the parasite.
bool cheatList_isNeededForSettings(const parasite_mailbox_t* box);

/// @brief Makes the marker cheat set the language of the game, if the settings choose one. The installer completes it.
void cheatList_setLanguage(const parasite_mailbox_t* box);

/// @brief Adds the DNS hook at the end of the cheat list, if the settings choose a DNS server and the console has a
///        Wi-Fi connection. Otherwise its room is removed from the list.
void cheatList_installDnsHook(const parasite_mailbox_t* box);
