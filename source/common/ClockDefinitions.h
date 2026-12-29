#pragma once
#include <nds/ndstypes.h>

// The time of the console, in the form in which the ARM7 passes it to the ARM9. Only the ARM7 can read it (see
// rtcReader.h). The status screen receives it through the mailbox, the in-game menu through menu/clockReader.h.

/// @brief The time in one word: CLOCK_TIME_VALID with the hour (0-23) and the minute, both in BCD, or
///        CLOCK_TIME_UNKNOWN.
#define CLOCK_TIME_UNKNOWN      0
#define CLOCK_TIME_VALID        (1u << 31)
#define CLOCK_TIME(hour, minute) (CLOCK_TIME_VALID | ((hour) << 8) | (minute))

/// @brief The digits of the hour or of the minute, with the 0 at the end.
typedef char clock_digits_t[3];

/// @brief Writes the digits of a valid time. The hour and the minute are separate, so that the colon between them never
///        moves.
static inline void clock_formatTime(u32 time, clock_digits_t hour, clock_digits_t minute)
{
    hour[0] = '0' + ((time >> 12) & 0xF);
    hour[1] = '0' + ((time >> 8) & 0xF);
    hour[2] = 0;
    minute[0] = '0' + ((time >> 4) & 0xF);
    minute[1] = '0' + (time & 0xF);
    minute[2] = 0;
}
