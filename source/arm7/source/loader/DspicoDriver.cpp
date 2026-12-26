// Reads the SD card of the DSpico with the commands that Pico Loader uses in games (DSPicoReadSdSectorsPatchCode.s).

#include "common.h"
#include "DspicoDriver.h"

#define REG_CARD_CONTROL_HIGH   (*(vu8*)0x040001A1)
#define CARD_CONTROL_ROM_MODE   0x80
#define REG_CARD_ROM_CONTROL    (*(vu32*)0x040001A4)
#define CARD_ROM_DATA_READY     (1u << 23)
#define CARD_ROM_BUSY           (1u << 31)
#define REG_CARD_COMMAND        ((vu8*)0x040001A8)
#define REG_CARD_DATA           (*(vu32*)0x04100010)

#define COMMAND_REQUEST_READ    0xE3
#define COMMAND_POLL_READY      0xE4
#define COMMAND_GET_DATA        0xE5

/// @brief Values of \see REG_CARD_ROM_CONTROL that start the commands, which return 0, 4 and 512 bytes.
#define REQUEST_READ_SETTINGS   0xA0406000
#define POLL_READY_SETTINGS     0xA7446000
#define GET_DATA_SETTINGS       0xA1444000

#define SECTOR_SIZE             512

/// @brief Sends a command and stores the \p size bytes that it returns.
static void sendCommand(u8 command, u32 parameter, u32 settings, u8* data, u32 size)
{
    REG_CARD_CONTROL_HIGH = CARD_CONTROL_ROM_MODE;
    REG_CARD_COMMAND[0] = command;
    for (u32 i = 1; i < 4; i++)
        REG_CARD_COMMAND[i] = 0;
    for (u32 i = 0; i < 4; i++)
        REG_CARD_COMMAND[4 + i] = parameter >> (24 - 8 * i);
    REG_CARD_ROM_CONTROL = settings;
    const u8* end = data + size;
    u32 control;
    do
    {
        control = REG_CARD_ROM_CONTROL;
        if (control & CARD_ROM_DATA_READY)
        {
            u32 word = REG_CARD_DATA;
            for (u32 i = 0; i < 4 && data < end; i++)
                *data++ = word >> (8 * i);
        }
    } while (control & CARD_ROM_BUSY);
}

static void waitUntilReady()
{
    u32 ready;
    do
        sendCommand(COMMAND_POLL_READY, 0, POLL_READY_SETTINGS, (u8*)&ready, sizeof(ready));
    while (ready == 0);
}

static bool startup()
{
    return true; // the card was set up when the game started
}

static bool readSectors(u32 sector, u32 count, void* destination)
{
    auto data = (u8*)destination;
    sendCommand(COMMAND_REQUEST_READ, sector, REQUEST_READ_SETTINGS, nullptr, 0);
    waitUntilReady();
    for (; count != 0; count--)
    {
        sendCommand(COMMAND_GET_DATA, 0, GET_DATA_SETTINGS, data, SECTOR_SIZE);
        data += SECTOR_SIZE;
        waitUntilReady();
    }
    return true;
}

static bool writeSectors(u32, u32, const void*)
{
    return false;
}

dldi_header_t* dspicoDriver_get()
{
    static dldi_header_t sDriver;
    sDriver.startupFuncAddress = (u32)startup;
    sDriver.readSectorsFuncAddress = (u32)readSectors;
    sDriver.writeSectorsFuncAddress = (u32)writeSectors;
    return &sDriver;
}
