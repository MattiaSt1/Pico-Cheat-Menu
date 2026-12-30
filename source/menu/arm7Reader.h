#pragma once

// The part of the in-game cheat menu that runs on the ARM7 (see menuArm7.h): it reads what the ARM9 cannot read.

#include "ClockDefinitions.h"

/// @brief This bit is set in the time from the ARM7 (\see CLOCK_TIME). The time may be unknown.
#define ARM7_TIME_READ          (1u << 30)

/// @brief What the ARM7 has read. It has a data cache line of the ARM9 of its own, so that the ARM9 never writes the line
///        back while the ARM7 changes it.
typedef struct
{
    /// @brief The time with \see ARM7_TIME_READ, or 0 if the ARM9 asks for it and the ARM7 has not read it yet.
    vu32 time;

    /// @brief REG_KEYXY + 1, so that it is not 0 after the first time that the ARM7 has read it.
    vu32 keys;
} __attribute__((aligned(32))) arm7_report_t;

#pragma GCC visibility push(hidden)

extern arm7_report_t gArm7Report;

/// @brief Reads the X button and, when the ARM9 asks for it, the time, on the ARM7. The marker cheat runs it in every
///        vblank interrupt of the game. If the game is in the middle of a transfer with the clock, the time is not read
///        yet: the next vblank repeats the attempt.
void arm7Reader_run(void);

#pragma GCC visibility pop
