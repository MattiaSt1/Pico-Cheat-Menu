// The ARM9 part of the switch from DSi mode to DS mode, as Pico Loader does it (handleWramConfigCommand and
// handleSwitchToDSModeCommand in arm9/source/main.cpp). See arm7/source/loader/DsMode.cpp.

#include <nds/ndstypes.h>
#include <libtwl/mem/memTwlWram.h>
#include <libtwl/sys/twlScfg.h>
#include "dsMode.h"

#define REG_WRAMCNT             (*(vu8*)0x04000247)
#define WRAMCNT_ARM7            3

#define SCFG_CLK_CPU_134_MHZ    (1 << 0)
#define SCFG_CLK_TWL_WRAM       (1 << 7)

/// @brief SCFG_EXT for 4 MB of main memory without the DSi hardware, except the shared TWL WRAM. The VRAM extensions
///        stay on and SCFG stays unlocked: the real Pico Loader turns both off right before it starts the game.
#define SCFG_EXT_DS_MODE        (0x83000000 | (1 << 13))

// Both functions run from the ITCM, since the clock of the ARM9 changes.

[[gnu::noinline, gnu::section(".itcm")]]
void dsMode_setCpuClock(bool cpuBoost)
{
    u32 clock = cpuBoost ? SCFG_CLK_CPU_134_MHZ : 0;
    if ((REG_SCFG_CLK & SCFG_CLK_CPU_134_MHZ) == clock)
        return;
    REG_SCFG_CLK ^= SCFG_CLK_CPU_134_MHZ;
    // Wait until the clock is stable.
    for (u32 i = 0; i < 8; i++)
        asm volatile("nop");
}

[[gnu::noinline, gnu::section(".itcm")]]
void dsMode_giveWramToArm7()
{
    REG_SCFG_CLK |= SCFG_CLK_TWL_WRAM;
    for (u32 i = 0; i < MEM_TWL_WRAM_A_SLOT_COUNT; i++)
        mem_setTwlWramABlockMapping(MEM_TWL_WRAM_A_ARM7, i, i);
}

[[gnu::noinline, gnu::section(".itcm")]]
void dsMode_switchArm9(bool cpuBoost)
{
    parasite_waitSync(PARASITE_SYNC_ARM7_DS_MODE);

    // The other parts of the shared TWL WRAM are not used.
    REG_WRAMCNT = WRAMCNT_ARM7;
    REG_MBK6 = 0;
    REG_MBK7 = 0;
    REG_MBK8 = 0;
    dsMode_giveWramToArm7();
    REG_MBK2 = 0;
    REG_MBK3 = 0;
    REG_MBK4 = 0;
    REG_MBK5 = 0;

    for (u32 address = PARASITE_NDMA_REGISTERS; address < PARASITE_NDMA_REGISTERS_END; address += 4)
        *(vu32*)address = 0;

    dsMode_setCpuClock(cpuBoost);
    REG_SCFG_EXT = SCFG_EXT_DS_MODE;
    parasite_sendSync(PARASITE_SYNC_ARM9_DS_MODE);
}
