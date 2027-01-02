#include "hardware.h"
#include "worker.h"

#define LINES_PER_FRAME             263
#define FIRST_VBLANK_LINE           192

#define STACK_WORDS                 2048

/// @brief The registers that worker_switchStack restores: r4-r11 and lr.
#define SAVED_REGISTERS             9

/// @brief Defined in entry.s.
void worker_switchStack(u32* savedStack, u32 newStack);

static u32 sStack[STACK_WORDS] __attribute__((aligned(8)));
static u32 sWorkerStack;
static u32 sGameStack;
static bool sRunning;
static bool sBlocking;
static u32 sFrames;
static u32 sLastTime;
static u32 sEndTime;

void worker_init(void (*function)(void))
{
    u32* top = sStack + STACK_WORDS - SAVED_REGISTERS - 1; // the stack stays aligned to 8 bytes
    top[SAVED_REGISTERS - 1] = (u32)function;
    sWorkerStack = (u32)top;
}

void worker_countFrame(void)
{
    sFrames++;
}

u32 worker_getTime(void)
{
    u32 line = (REG_VCOUNT + LINES_PER_FRAME - FIRST_VBLANK_LINE) % LINES_PER_FRAME;
    u32 time = sFrames * LINES_PER_FRAME + line;
    // Nothing else counts the frames while the worker does not return.
    if (sBlocking && line < sLastTime % LINES_PER_FRAME)
    {
        sFrames++;
        time += LINES_PER_FRAME;
    }
    // Another interrupt can come between the start of the vblank and the call of worker_countFrame.
    if ((s32)(time - sLastTime) > 0)
        sLastTime = time;
    return sLastTime;
}

static bool isTimeOver(void)
{
    return (s32)(worker_getTime() - sEndTime) >= 0;
}

void worker_run(u32 lines)
{
    if (sRunning)
        return;
    sRunning = true;
    sEndTime = worker_getTime() + lines;
    worker_switchStack(&sGameStack, sWorkerStack);
    sRunning = false;
}

void worker_yield(void)
{
    if (!sBlocking)
        worker_switchStack(&sWorkerStack, sGameStack);
}

void worker_setBlocking(bool blocking)
{
    if (blocking && !sBlocking)
        worker_yield();
    sBlocking = blocking;
}

void worker_check(void)
{
    if (isTimeOver())
        worker_yield();
}

void worker_pause(void)
{
    worker_check();
    u32 line = REG_VCOUNT;
    while (REG_VCOUNT == line);
}

void worker_sleep(u32 ms)
{
    u32 start = worker_getTime();
    do
        worker_yield();
    while (worker_getTime() - start < WORKER_MS(ms));
}
