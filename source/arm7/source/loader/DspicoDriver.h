#pragma once
#include "dldiHeader.h"

/// @brief Returns a driver that reads the SD card of the DSpico without the DLDI driver of the launcher, which is not
///        available after a soft reset of a game without a cheat list of the parasite. It is ready to use and cannot
///        write.
dldi_header_t* dspicoDriver_get();
