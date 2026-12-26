#pragma once
#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"

// The list of DNS servers on the bottom screen, which can be edited (see dnsEditor.h).

/// @brief Draws the list on the background of the bottom screen.
void dnsListView_draw(const parasite_mailbox_t* box);

/// @brief Returns the name of a server (\see DNS_SERVER_DEFAULT).
const char* dnsListView_getServerName(u32 server);

/// @brief Writes the address of a server as text.
void dnsListView_getAddressText(const parasite_mailbox_t* box, u32 server, char* text, u32 size);
