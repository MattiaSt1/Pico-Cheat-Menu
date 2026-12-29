#include "common.h"
#include <stddef.h>
#include <string.h>
#include <libtwl/i2c/i2cMcu.h>
#include "wifiCrc.h"
#include "ConsoleReset.h"

/// @brief Main memory where the system menu of the DSi, or the 3DS, looks for the title to boot after a restart.
#define AUTOLOAD_ADDRESS        0x02000300
#define AUTOLOAD_MAGIC          0x434E4C54 // "TLNC"
#define AUTOLOAD_VERSION        1
#define AUTOLOAD_FLAGS_CARD     0x13 // valid, boots the DS card
#define AUTOLOAD_TITLE_CARD     0x43415254 // "CART"; a 3DS crashes with the title id of the DSpico

/// @brief The parameters at AUTOLOAD_ADDRESS.
typedef struct
{
    u32 magic;
    u8 version;
    u8 length; // of the part that the CRC covers, from previousTitle on
    u16 crc;
    u32 previousTitle[2];
    u32 title[2];
    u32 flags;
    u32 reserved;
} autoload_t;

static_assert(sizeof(autoload_t) == 32, "The size is given by the system menu");

void consoleReset_run()
{
    // Without this flag, the console performs a cold boot and ignores the parameters. On a DS, no MCU responds.
    if (!mcu_setWarmBootFlag(true))
        return;

    autoload_t autoload = { };
    autoload.magic = AUTOLOAD_MAGIC;
    autoload.version = AUTOLOAD_VERSION;
    autoload.length = sizeof(autoload_t) - offsetof(autoload_t, previousTitle);
    autoload.previousTitle[0] = AUTOLOAD_TITLE_CARD;
    autoload.title[0] = AUTOLOAD_TITLE_CARD;
    autoload.flags = AUTOLOAD_FLAGS_CARD;
    autoload.crc = crc16_update(0xFFFF, (const u8*)autoload.previousTitle, autoload.length);
    memcpy((void*)AUTOLOAD_ADDRESS, &autoload, sizeof(autoload));

    // Sent only once, since the MCU must not receive another command while it restarts the console.
    mcu_hardReset();
    while (true);
}
