#pragma once
#include <nds/ndstypes.h>
#include <stdbool.h>

// The worker runs the Wi-Fi driver next to the game. The driver waits for the Wi-Fi module most of the time, but all of
// the bridge runs in interrupts of the game, which have to be short. The worker therefore has its own stack: it runs
// for a few scanlines, then the interrupt returns, and the next one continues where the worker stopped.

/// @brief Converts milliseconds to the unit of \see worker_getTime, which is a scanline (63.6 microseconds).
#define WORKER_MS(ms)               ((ms) * 63 / 4)

/// @brief Prepares the worker. It starts with the first call of \see worker_run.
/// @param function The code of the worker, which never returns.
void worker_init(void (*function)(void));

/// @brief Counts the frames for the clock of the worker. Must be called once per frame in the vblank interrupt.
void worker_countFrame(void);

/// @brief Runs the worker for a while. Does nothing if the worker is what called it.
/// @param lines The time in scanlines after which the worker returns at the next opportunity.
void worker_run(u32 lines);

/// @brief Returns the time in scanlines (\see WORKER_MS).
u32 worker_getTime(void);

/// @brief Returns from \see worker_run and continues with its next call. This and the following functions must only be
///        called by the worker.
void worker_yield(void);

/// @brief Returns from \see worker_run if the time of the worker is over.
void worker_check(void);

/// @brief Waits about one scanline, for something that is short.
void worker_pause(void);

/// @brief Sets whether the worker keeps the processor while it waits, instead of returning. The game stands still then,
///        so this is only for what must not be interrupted. It starts with a new call of \see worker_run.
void worker_setBlocking(bool blocking);

/// @brief Waits for at least the given number of milliseconds, without taking time from the game.
void worker_sleep(u32 ms);
