// The user settings of the console in the firmware flash (GBATEK, "DS Firmware User Settings").

#include "common.h"
#include <libtwl/spi/spiFlash.h>
#include "UserSettings.h"

/// @brief In the firmware header: the address of the user settings divided by 8.
#define FLASH_USER_SETTINGS_OFFSET  0x20

/// @brief Range of plausible addresses of the user settings, from the 128 KB flash of the DSi and the 3DS to the 512 KB
///        flash of the iQue DS.
#define FLASH_USER_SETTINGS_MINIMUM 0x1F000
#define FLASH_USER_SETTINGS_MAXIMUM 0x80000

/// @brief There are two copies of the user settings. A change replaces the older one, and its counter is then one higher
///        than that of the other copy.
#define USER_SETTINGS_COPY_SIZE     0x100
#define USER_SETTINGS_CRC_SIZE      0x70
#define USER_SETTINGS_COUNTER_MASK  0x7F

/// @brief The start of a copy of the user settings, up to its checksum.
typedef struct
{
    u8 other[0x58];

    /// @brief The calibration of the touch screen: what it measures at two points, and their pixels, counted from 1.
    struct
    {
        u16 measuredX;
        u16 measuredY;
        u8 pixelX;
        u8 pixelY;
    } touchPoints[2];
    u8 other2[0xC];

    u16 counter;
    u16 crc;
} user_settings_t;

static_assert(sizeof(user_settings_t) == USER_SETTINGS_CRC_SIZE + 4);

u32 userSettings_getAddress()
{
    u8 offset[2];
    flash_readBytes(FLASH_USER_SETTINGS_OFFSET, offset, sizeof(offset));
    u32 address = (offset[0] | (offset[1] << 8)) * 8;
    return address >= FLASH_USER_SETTINGS_MINIMUM && address < FLASH_USER_SETTINGS_MAXIMUM &&
        address % USER_SETTINGS_COPY_SIZE == 0 ? address : 0;
}

/// @brief Returns the checksum of a copy of the user settings: CRC-16 with the polynomial 0xA001, starting with 0xFFFF.
static u32 getCrc(const user_settings_t& settings)
{
    u32 crc = 0xFFFF;
    for (u32 i = 0; i < USER_SETTINGS_CRC_SIZE; i++)
    {
        crc ^= ((const u8*)&settings)[i];
        for (u32 bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ (crc & 1 ? 0xA001 : 0);
    }
    return crc;
}

/// @brief Calculates the conversion of one coordinate. Returns false if the two points are not plausible.
static bool getConversion(int measured1, int measured2, int pixel1, int pixel2, int& scale, int& offset)
{
    if (measured1 == measured2 || pixel1 == pixel2)
        return false;
    scale = ((pixel2 - pixel1) << 16) / (measured2 - measured1);
    // Half a pixel, so that the conversion rounds to the nearest pixel.
    offset = ((pixel1 - 1) << 16) - measured1 * scale + (1 << 15);
    return scale > 0;
}

void userSettings_loadTouchCalibration(touch_calibration_t& calibration)
{
    u32 address = userSettings_getAddress();
    bool loaded = false;
    u32 counter = 0;
    for (u32 i = 0; address != 0 && i < 2; i++)
    {
        user_settings_t settings;
        flash_readBytes(address + i * USER_SETTINGS_COPY_SIZE, (u8*)&settings, sizeof(settings));
        if (settings.crc != getCrc(settings) ||
            (loaded && settings.counter != ((counter + 1) & USER_SETTINGS_COUNTER_MASK)))
            continue;
        const auto& first = settings.touchPoints[0];
        const auto& second = settings.touchPoints[1];
        touch_calibration_t copy;
        if (getConversion(first.measuredX, second.measuredX, first.pixelX, second.pixelX, copy.scaleX, copy.offsetX) &&
            getConversion(first.measuredY, second.measuredY, first.pixelY, second.pixelY, copy.scaleY, copy.offsetY))
        {
            calibration = copy;
            counter = settings.counter;
            loaded = true;
        }
    }
    if (loaded)
        return;
    // The whole range of the touch screen, which is close to every calibration.
    getConversion(0x0100, 0x0F00, 1, 256, calibration.scaleX, calibration.offsetX);
    getConversion(0x00E0, 0x0F20, 1, 192, calibration.scaleY, calibration.offsetY);
}
