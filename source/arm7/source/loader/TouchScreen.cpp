// The touch screen, for the status screen and for the in-game menu (see touchReader.h in common).

#include "common.h"
#include <string.h>
#include <libtwl/spi/spiCodec.h>
#include "touchReader.h"
#include "TouchScreen.h"
#include "UserSettings.h"
#include "touchHook_bin.h"

// Settings of the codec that GBATEK does not describe completely. They are those of libnds (cdcTouchInit).
#define CODEC_REG_PAGE3_TOUCH_CONTROL   0x0E
#define CODEC_TOUCH_CONTROL_ENABLE      (1 << 7)

static touch_calibration_t sCalibration;
static bool sDsiMode;
static u32 sState;

/// @brief Changes the bits of a codec register that are set in \p mask.
static void changeCodecRegister(u8 reg, u8 mask, u8 value)
{
    codec_writeRegister(reg, (codec_readRegister(reg) & ~mask) | value);
}

/// @brief Sets the codec up to measure where the pen is, in case the launcher does not use the touch screen. The game
///        sets it up again.
static void startCodec()
{
    codec_setPage(CODEC_PAGE_3);
    if (codec_readRegister(CODEC_REG_PAGE_CONTROL) != CODEC_PAGE_3)
        return; // the launcher left it in its DS compatible mode
    changeCodecRegister(CODEC_REG_PAGE3_TOUCH_CONTROL, CODEC_TOUCH_CONTROL_ENABLE, 0);
    changeCodecRegister(CODEC_REG_PAGE3_SAR_ADC_CONTROL_1, 0x18, 0x18);
    codec_writeRegister(CODEC_REG_PAGE3_SCAN_MODE_TIMER, 0xA0);
    changeCodecRegister(CODEC_REG_PAGE3_TOUCH_CONTROL, 0x78, 0x28);
    codec_writeRegister(CODEC_REG_PAGE3_SAR_ADC_CONTROL_2, 0x87);
    changeCodecRegister(CODEC_REG_PAGE3_PANEL_VOLTAGE_STABILIZATION, 0x07, 0x04);
    changeCodecRegister(CODEC_REG_PAGE3_PRECHARGE_SENSE, 0x77, 0x46);
    changeCodecRegister(CODEC_REG_PAGE3_DEBOUNCE_TIME_PEN_UP_DETECTION, 0x07, 0);
    changeCodecRegister(CODEC_REG_PAGE3_TOUCH_CONTROL, CODEC_TOUCH_CONTROL_ENABLE, CODEC_TOUCH_CONTROL_ENABLE);
}

void touchScreen_start(bool consoleInDsiMode)
{
    userSettings_loadTouchCalibration(sCalibration);
    sDsiMode = consoleInDsiMode;
    if (sDsiMode)
        startCodec();
}

u32 touchScreen_read()
{
    sState = touch_read(&sCalibration, sDsiMode, sState);
    return sState;
}

u32 touchScreen_getHookSize()
{
    return ((const touch_hook_t*)touchHook_bin)->totalSize;
}

void touchScreen_writeHook(void* memory)
{
    memcpy(memory, touchHook_bin, touchHook_bin_size);
    ((touch_hook_t*)memory)->calibration = sCalibration;
}
