#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The list of the values of a setting on the bottom screen (see listEditor.h).

/// @brief Draws the list on the background of the bottom screen.
void listView_draw(const parasite_mailbox_t* box);

/// @brief Returns the name of a language (\see GAME_LANGUAGE_CONSOLE).
const char* listView_getLanguageName(u32 language);

/// @brief Returns the name of a server (\see DNS_SERVER_DEFAULT).
const char* listView_getServerName(u32 server);

/// @brief Returns the address of a server as text, or a description if it has none.
/// @param customAddress The address of the custom server.
/// @param buffer Room for DNS_ADDRESS_TEXT_SIZE characters (see dnsAddress.h).
const char* listView_getAddressText(u32 customAddress, u32 server, char* buffer);
