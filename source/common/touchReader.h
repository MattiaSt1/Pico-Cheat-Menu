#pragma once
#include <nds/ndstypes.h>
#include <libtwl/spi/spi.h>
#include "TouchDefinitions.h"

// Reads the touch screen, on the arm7. The status screen and the touch hook use it.
//
// In DS mode, the touch screen controller measures the position when it gets a command, and REG_KEYXY tells whether the
// pen is down. In DSi mode, the codec measures by itself and has registers with the results. (GBATEK, "DS Touch Screen
// Controller" and "DSi Touchscreen/Sound Controller"; the registers that GBATEK does not know are used like in libnds.)

#define TOUCH_REG_KEYXY                 (*(vu16*)0x04000136)
#define TOUCH_KEYXY_PEN_UP              (1 << 6)

// DS mode. The converter is turned off after each command, except between the measurements of a position: only then does
// the controller watch the pen.
#define TOUCH_CONTROLLER_SPI            (SPICNT_DEVICE_TOUCH | SPICNT_SPEED_2_MHZ)
#define TOUCH_CONTROLLER_WATCH_PEN      0x84
#define TOUCH_CONTROLLER_MEASURE_X      0xD1
#define TOUCH_CONTROLLER_MEASURE_Y      0x91

// DSi mode.
#define TOUCH_CODEC_SPI                 (SPICNT_DEVICE_TOUCH | SPICNT_SPEED_4_MHZ)
#define TOUCH_CODEC_REG_PAGE            0
#define TOUCH_CODEC_PAGE_CONTROL        3
#define TOUCH_CODEC_REG_STATUS          0x09
#define TOUCH_CODEC_STATUS_MASK         0xC0
#define TOUCH_CODEC_STATUS_PEN_UP       0x40
#define TOUCH_CODEC_REG_RESULTS         0x0E
#define TOUCH_CODEC_RESULTS_EMPTY       (1 << 1)
#define TOUCH_CODEC_PAGE_RESULTS        252
#define TOUCH_CODEC_REG_FIRST_RESULT    0x01
#define TOUCH_CODEC_RESULT_INVALID      0xF000

/// @brief Each coordinate is measured this many times. The measurements differ while the pen goes down or up: the
///        position is only valid if the three in the middle are close to each other.
#define TOUCH_SAMPLE_COUNT              5
#define TOUCH_MAXIMUM_DIFFERENCE        48

/// @brief Returns the measurement in the middle, or -1 if the position is not valid.
static inline int touch_getMedian(u32* samples)
{
    for (u32 i = 1; i < TOUCH_SAMPLE_COUNT; i++)
    {
        for (u32 j = i; j > 0 && samples[j - 1] > samples[j]; j--)
        {
            u32 sample = samples[j];
            samples[j] = samples[j - 1];
            samples[j - 1] = sample;
        }
    }
    return samples[3] - samples[1] > TOUCH_MAXIMUM_DIFFERENCE ? -1 : (int)samples[2];
}

static inline u32 touch_toPixel(int measured, int scale, int offset, int size)
{
    int pixel = (measured * scale + offset) >> 16;
    return pixel < 0 ? 0 : (pixel >= size ? size - 1 : pixel);
}

/// @brief Returns the state for the measured position, or \p previous if it is not valid.
static inline u32 touch_getState(const touch_calibration_t* calibration, u32* samplesX, u32* samplesY, u32 previous)
{
    int x = touch_getMedian(samplesX);
    int y = touch_getMedian(samplesY);
    if (x < 0 || y < 0)
        return previous;
    return TOUCH_STATE(touch_toPixel(x, calibration->scaleX, calibration->offsetX, 256),
        touch_toPixel(y, calibration->scaleY, calibration->offsetY, 192));
}

static inline bool touch_isPenDown(void)
{
    spi_transferByte(TOUCH_CONTROLLER_SPI, TOUCH_CONTROLLER_WATCH_PEN);
    spi_transferByte(TOUCH_CONTROLLER_SPI, 0);
    spi_transferLastByte(TOUCH_CONTROLLER_SPI, 0);
    return !(TOUCH_REG_KEYXY & TOUCH_KEYXY_PEN_UP);
}

static inline void touch_measure(u32 command, u32* samples)
{
    // Each command is sent together with the end of the previous result.
    spi_transferByte(TOUCH_CONTROLLER_SPI, command);
    for (u32 i = 0; i < TOUCH_SAMPLE_COUNT; i++)
    {
        u32 high = spi_transferByte(TOUCH_CONTROLLER_SPI, 0);
        u32 low = spi_transferByte(TOUCH_CONTROLLER_SPI, command);
        samples[i] = (((high << 8) | low) >> 3) & 0xFFF;
    }
    spi_transferLastByte(TOUCH_CONTROLLER_SPI, 0);
}

static inline u32 touch_readController(const touch_calibration_t* calibration, u32 previous)
{
    u32 x[TOUCH_SAMPLE_COUNT], y[TOUCH_SAMPLE_COUNT];
    if (!touch_isPenDown())
        return TOUCH_STATE_READ;
    touch_measure(TOUCH_CONTROLLER_MEASURE_X, x);
    touch_measure(TOUCH_CONTROLLER_MEASURE_Y, y);
    if (!touch_isPenDown())
        return TOUCH_STATE_READ;
    return touch_getState(calibration, x, y, previous);
}

static inline u32 touch_readCodecRegister(u32 reg)
{
    spi_transferByte(TOUCH_CODEC_SPI, (reg << 1) | 1);
    return spi_transferLastByte(TOUCH_CODEC_SPI, 0);
}

static inline void touch_setCodecPage(u32 page)
{
    spi_transferByte(TOUCH_CODEC_SPI, TOUCH_CODEC_REG_PAGE << 1);
    spi_transferLastByte(TOUCH_CODEC_SPI, page);
}

/// @brief Reads the touch screen in DSi mode. The current page of the codec must be the one with its control registers.
static inline u32 touch_readCodec(const touch_calibration_t* calibration, u32 previous)
{
    if ((touch_readCodecRegister(TOUCH_CODEC_REG_STATUS) & TOUCH_CODEC_STATUS_MASK) == TOUCH_CODEC_STATUS_PEN_UP ||
        (touch_readCodecRegister(TOUCH_CODEC_REG_RESULTS) & TOUCH_CODEC_RESULTS_EMPTY))
        return TOUCH_STATE_READ;
    touch_setCodecPage(TOUCH_CODEC_PAGE_RESULTS);
    spi_transferByte(TOUCH_CODEC_SPI, (TOUCH_CODEC_REG_FIRST_RESULT << 1) | 1);
    // The measurements of X come first, then those of Y, with two bytes each.
    u32 samples[2 * TOUCH_SAMPLE_COUNT];
    bool valid = true;
    for (u32 i = 0; i < 2 * TOUCH_SAMPLE_COUNT; i++)
    {
        bool last = i == 2 * TOUCH_SAMPLE_COUNT - 1;
        u32 high = spi_transferByte(TOUCH_CODEC_SPI, 0);
        u32 low = last ? spi_transferLastByte(TOUCH_CODEC_SPI, 0) : spi_transferByte(TOUCH_CODEC_SPI, 0);
        samples[i] = (high << 8) | low;
        if (samples[i] & TOUCH_CODEC_RESULT_INVALID)
            valid = false;
    }
    return valid ? touch_getState(calibration, samples, samples + TOUCH_SAMPLE_COUNT, previous) : previous;
}

/// @brief Reads the touch screen.
/// @param dsiMode Whether the console is in DSi mode. The codec may still be in its DS compatible mode: then it ignores
///        the page, and the touch screen is read as in DS mode.
/// @param previous The previous state, which stays while the position is not valid.
/// @return The state (\see TOUCH_STATE).
static inline u32 touch_read(const touch_calibration_t* calibration, bool dsiMode, u32 previous)
{
    if (dsiMode)
    {
        // The game may be interrupted between setting the page and using it, so its page is restored.
        u32 page = touch_readCodecRegister(TOUCH_CODEC_REG_PAGE);
        touch_setCodecPage(TOUCH_CODEC_PAGE_CONTROL);
        if (touch_readCodecRegister(TOUCH_CODEC_REG_PAGE) == TOUCH_CODEC_PAGE_CONTROL)
        {
            u32 state = touch_readCodec(calibration, previous);
            touch_setCodecPage(page);
            return state;
        }
    }
    return touch_readController(calibration, previous);
}
