#pragma once
#include <stdbool.h>
#include <nds/ndstypes.h>
#include <libtwl/sio/sio.h>
#include <libtwl/sio/sioRtc.h>
#include "ClockDefinitions.h"

// Reads the time from the real time clock, on the ARM7. Nothing is ever written to the registers of the clock.
//
// The clock has a serial connection with three lines: chip select, clock (SCK) and data (SIO). A transfer starts when
// chip select goes high while SCK is high. Each side changes the data after SCK goes low, and the other side reads it
// when SCK goes high. After a command byte, the clock sends the requested bytes, the lowest bit first. (GBATEK, "DS
// Real-Time Clock"; the order and the delays are those of libnds.)

/// @brief The lines, in the low byte of REG_RCNT1.
#define RTC_READER_LINES                (*(vu8*)&REG_RCNT1)

/// @brief The lines during a transfer, with SCK low. The data line is an input.
#define RTC_READER_SELECTED             (RCNT1_DIR_RTC_CS_OUTPUT | RCNT1_DIR_RTC_SCK_OUTPUT | RCNT1_DATA_RTC_CS)

/// @brief The command that reads the hour, the minute and the second, to be sent with the lowest bit first.
#define RTC_READER_COMMAND              (RTC_REG_DATA2 | 0x80)

/// @brief The time in the afternoon has this bit in the hour, also in the 24 hour mode.
#define RTC_READER_HOUR_PM              0x40

/// @brief The duration of each level of the lines, in loops of 4 cycles: 5.7 microseconds.
#define RTC_READER_DELAY                48

/// @brief Sets the lines and waits. The loop is in the BIOS (SWI 3, WaitByLoop), so that the ARM7 does not keep the
///        ARM9 from using the main memory when this code runs there.
static inline void rtcReader_setLines(u32 lines)
{
    RTC_READER_LINES = lines;
    register u32 loops asm("r0") = RTC_READER_DELAY;
#ifdef __thumb__
    asm volatile("swi 0x03" : "+r"(loops) : : "r1", "r2", "r3", "cc", "memory");
#else
    asm volatile("swi 0x030000" : "+r"(loops) : : "r1", "r2", "r3", "cc", "memory");
#endif
}

static inline void rtcReader_sendByte(u32 byte)
{
    for (u32 i = 0; i < 8; i++)
    {
        // SCK must only go low once per bit.
        u32 lines = RTC_READER_SELECTED | RCNT1_DIR_RTC_SIO_OUTPUT | ((byte >> i) & RCNT1_DATA_RTC_SIO);
        rtcReader_setLines(lines);
        rtcReader_setLines(lines | RCNT1_DATA_RTC_SCK);
    }
}

static inline u32 rtcReader_receiveByte(void)
{
    u32 byte = 0;
    for (u32 i = 0; i < 8; i++)
    {
        rtcReader_setLines(RTC_READER_SELECTED);
        rtcReader_setLines(RTC_READER_SELECTED | RCNT1_DATA_RTC_SCK);
        byte |= (RTC_READER_LINES & RCNT1_DATA_RTC_SIO) << i;
    }
    return byte;
}

static inline bool rtcReader_isBcd(u32 value, u32 maximum)
{
    return (value & 0xF) <= 9 && value <= maximum;
}

/// @brief Returns whether a transfer is in progress. An interrupt handler must not read the time then, since it has
///        interrupted the transfer.
static inline bool rtcReader_isBusy(void)
{
    return RTC_READER_LINES & RCNT1_DATA_RTC_CS;
}

/// @brief Reads the time, which takes about half a millisecond. A transfer that was never finished is ended.
/// @return The time (\see CLOCK_TIME), or CLOCK_TIME_UNKNOWN if the clock sends something else.
static inline u32 rtcReader_read(void)
{
    // Like libtwl, use the lines in the GPIO mode. It normally is the current mode.
    const u32 mode = REG_RCNT0_L;
    const u32 lines = RTC_READER_LINES & ~RCNT1_DATA_RTC_CS;
    if ((mode & RCNT0_L_MODE_MASK) != RCNT0_L_MODE_GPIO)
        sio_setGpioMode(RCNT0_L_MODE_GPIO);

    const u32 idle = (RTC_READER_SELECTED & ~RCNT1_DATA_RTC_CS) | RCNT1_DATA_RTC_SCK;
    rtcReader_setLines(idle | RCNT1_DIR_RTC_SIO_OUTPUT);
    rtcReader_setLines(idle | RCNT1_DIR_RTC_SIO_OUTPUT | RCNT1_DATA_RTC_CS);
    rtcReader_sendByte(RTC_READER_COMMAND);
    u32 hour = rtcReader_receiveByte();
    const u32 minute = rtcReader_receiveByte();
    const u32 second = rtcReader_receiveByte();
    rtcReader_setLines(idle);

    RTC_READER_LINES = lines;
    if ((mode & RCNT0_L_MODE_MASK) != RCNT0_L_MODE_GPIO)
        REG_RCNT0_L = mode;

    const bool afternoon = hour & RTC_READER_HOUR_PM;
    hour &= ~RTC_READER_HOUR_PM;
    if (!rtcReader_isBcd(hour, 0x23) || !rtcReader_isBcd(minute, 0x59) || !rtcReader_isBcd(second, 0x59))
        return CLOCK_TIME_UNKNOWN;
    // In the 12 hour mode, the hour is 0-11: 12 is added in BCD.
    if (afternoon && hour < 0x12)
        hour += (hour & 0xF) < 8 ? 0x12 : 0x18;
    return CLOCK_TIME(hour, minute);
}
