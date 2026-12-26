#include "common.h"
#include <stddef.h>
#include <libtwl/i2c/i2cMcu.h>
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
    u8 length; // of the part that the crc covers, from previousTitle on
    u16 crc;
    u32 previousTitle[2];
    u32 title[2];
    u32 flags;
    u32 reserved;
} autoload_t;

static_assert(sizeof(autoload_t) == 32, "The size is given by the system menu");

/// @brief Returns the CRC-16 (polynomial 0xA001, initial value 0xFFFF) of the given data.
static u16 getCrc16(const vu8* data, u32 length)
{
    u32 crc = 0xFFFF;
    for (u32 i = 0; i < length; i++)
    {
        crc ^= data[i];
        for (u32 bit = 0; bit < 8; bit++)
            crc = crc & 1 ? crc >> 1 ^ 0xA001 : crc >> 1;
    }
    return crc;
}

void consoleReset_run()
{
    // Without this flag, the console starts as if it was turned on and ignores the parameters. A DS has no MCU that
    // answers.
    if (!mcu_setWarmBootFlag(true))
        return;

    auto autoload = (volatile autoload_t*)AUTOLOAD_ADDRESS;
    autoload->magic = AUTOLOAD_MAGIC;
    autoload->version = AUTOLOAD_VERSION;
    autoload->length = sizeof(autoload_t) - offsetof(autoload_t, previousTitle);
    autoload->previousTitle[0] = AUTOLOAD_TITLE_CARD;
    autoload->previousTitle[1] = 0;
    autoload->title[0] = AUTOLOAD_TITLE_CARD;
    autoload->title[1] = 0;
    autoload->flags = AUTOLOAD_FLAGS_CARD;
    autoload->reserved = 0;
    autoload->crc = getCrc16((const vu8*)autoload->previousTitle, autoload->length);

    // Only once: the MCU must not get another command while it restarts the console.
    mcu_hardReset();
    while (true);
}
