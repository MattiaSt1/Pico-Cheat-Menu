// The only C code of the menu that runs on the ARM7. Makefile.blob compiles it for the ARM7 and in ARM state, in which
// the marker cheat jumps to it. It must not call functions of the other files.

#include "clockReader.h"
#include "rtcReader.h"

void clockReader_run(void)
{
    if (gClockAnswer.answer == 0 && !rtcReader_isBusy())
        gClockAnswer.answer = CLOCK_ANSWERED | rtcReader_read();
}
