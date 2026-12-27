#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The list of DNS servers on the bottom screen, which can be edited (see dnsEditor.h).

/// @brief Draws the list on the background of the bottom screen.
void dnsListView_draw(const parasite_mailbox_t* box);

/// @brief Returns the name of a server (\see DNS_SERVER_DEFAULT).
const char* dnsListView_getServerName(u32 server);

/// @brief Returns the address of a server as text, or what the game gets instead.
/// @param settings The settings, with the address of the custom server.
/// @param buffer Room for DNS_ADDRESS_TEXT_SIZE characters (see dnsAddress.h).
const char* dnsListView_getAddressText(const u32* settings, u32 server, char* buffer);
