// The only C code of the menu that runs on the ARM7. Makefile.blob compiles it for the ARM7 and in ARM state, in which
// the marker cheat jumps to it. It must not call functions of the other files.

#include "arm7Reader.h"
#include "rtcReader.h"

#define REG_KEYXY               (*(vu16*)0x04000136)

void arm7Reader_run(void)
{
    gArm7Report.keys = REG_KEYXY + 1;
    if (gArm7Report.time == 0 && !rtcReader_isBusy())
        gArm7Report.time = ARM7_TIME_READ | rtcReader_read();
}
