#pragma once
#include <nds/ndstypes.h>
#include "MyCheatDefinitions.h"
#include "ParasiteDefinitions.h"
#include "ndsHeader.h"

// The cheat list that the parasite passes to the real Pico Loader (\see cheat_menu_list_header_t).

/// @brief Builds the cheat list for the real Pico Loader: the marker, the launcher cheats as they are (Pico Loader
///        preprocesses them), room to turn on more cheats, the resident part with the DLDI driver, and room
///        for the DNS hook if the console has a Wi-Fi connection (\see cheatList_installWifi).
/// @param dsiModeAddress The address of the list if the game starts in DSi mode, or 0 (\see
///        gameRom_findDsiModeListAddress).
cheat_menu_list_header_t* cheatList_build(const parasite_mailbox_t* box, u32 activeCheatsSize, u32 imageSize,
    u32 dsiModeAddress);

/// @brief Adds the cheats of the user that are on to a cheat list with the cheat menu, before the launcher cheats.
void cheatList_addMyCheats(cheat_menu_list_header_t* list, const my_cheats_t* myCheats);

/// @brief Builds the cheat list for a game without the cheat menu: the same list, but without a menu image and without
///        room for more cheats. It applies the settings and identifies the game to the parasite after a soft reset.
cheat_menu_list_header_t* cheatList_buildForSettings(const parasite_mailbox_t* box);

/// @brief Returns whether a game without the cheat menu needs that list. If not, the real Pico Loader starts it without
///        any changes by the parasite.
bool cheatList_isNeededForSettings(const parasite_mailbox_t* box);

/// @brief Stores the settings of the game for the in-game menu, which shows them.
void cheatList_storeSettings(const parasite_mailbox_t* box);

/// @brief Makes the marker cheat set the language of the game, if the settings choose one. The installer completes it.
void cheatList_setLanguage(const parasite_mailbox_t* box);

/// @brief Sets parasite_mailbox_t::listStub, so that the installer moves the cheat list to the end of the main memory,
///        if the game starts in DSi mode and this is possible (\see gameRom_canMoveList).
void cheatList_prepareMove(parasite_mailbox_t* box, const nds_header_ntr_t* romHeader);

/// @brief Preprocesses the cheats of a list that the installer moves, since Pico Loader only sees the stub.
void cheatList_preprocess(const parasite_mailbox_t* box);

/// @brief Makes the marker cheat run what the game needs for its Wi-Fi connections: the Wi-Fi bridge, which also
///        provides the DNS server of the settings, or the DNS hook, which is added at the end of the cheat list if the
///        settings choose a server and the console has a connection. Otherwise its room is removed from the list. The
///        console must be in the mode of the game already.
void cheatList_installWifi(const parasite_mailbox_t* box);
