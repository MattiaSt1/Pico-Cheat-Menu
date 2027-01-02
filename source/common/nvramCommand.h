#pragma once
#include <nds/ndstypes.h>
#include "pxiHook.h"

// The commands that the ARM9 of a game sends to the NVRAM driver of its ARM7 to access the firmware flash.

#define NVRAM_COMMAND_MAX_WORDS     6

/// @brief Commands of the NVRAM driver. Those from \see NVRAM_PAGE_PROGRAM on also change the flash.
#define NVRAM_READ                  0x23
#define NVRAM_READ_FAST             0x24
#define NVRAM_PAGE_WRITE            0x25
#define NVRAM_PAGE_PROGRAM          0x26
#define NVRAM_PAGE_ERASE            0x27
#define NVRAM_SECTOR_ERASE          0x28
#define NVRAM_CHIP_ERASE            0x2B

/// @brief The reply of the driver to a command that succeeded.
#define NVRAM_REPLY(command)        (PXI_COMMAND_FIRST_WORD | PXI_COMMAND_LAST_WORD | (((command) | 0x80) << 8))
