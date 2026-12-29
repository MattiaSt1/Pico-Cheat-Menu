#pragma once

// The part of the clock of the in-game cheat menu that runs on the ARM7 (see menuClock.h).

#include "ClockDefinitions.h"

/// @brief This bit is set in the answer of the ARM7, next to the time (\see CLOCK_TIME). The time may be unknown.
#define CLOCK_ANSWERED          (1u << 30)

/// @brief The answer of the ARM7, or 0 until it has read the time. It has a data cache line of the ARM9 of its own, so
///        that the ARM9 never writes the line back while the ARM7 changes it.
typedef struct
{
    vu32 answer;
} __attribute__((aligned(32))) clock_answer_t;

#pragma GCC visibility push(hidden)

extern clock_answer_t gClockAnswer;

/// @brief Reads the time, on the ARM7. The marker cheat runs it in the vblank interrupt of the game. If the game is in
///        the middle of a transfer with the clock, there is no answer yet: the next vblank repeats the attempt.
void clockReader_run(void);

#pragma GCC visibility pop
