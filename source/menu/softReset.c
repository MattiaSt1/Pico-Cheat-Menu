#include "softReset.h"
#include "../include/picoLoader7.h"
#include "cheatData.h"
#include "cheatMenuFile.h"
#include "ParasiteDefinitions.h"

#define REG_DISPCNT             (*(vu32*)0x04000000)
#define REG_DISPCNT_SUB         (*(vu32*)0x04001000)
#define REG_IPC_SYNC            (*(vu16*)0x04000180)
#define REG_IPC_FIFO_CONTROL    (*(vu16*)0x04000184)
#define REG_IPC_FIFO_RECEIVE    (*(vu32*)0x04100000)
#define REG_VRAMCNT_A           (*(vu8*)0x04000240)
#define REG_VRAMCNT_C           (*(vu8*)0x04000242)
#define REG_VRAMCNT_D           (*(vu8*)0x04000243)
#define REG_POWCNT              (*(vu16*)0x04000304)

// The registers of a 2D engine from BG0CNT to MASTER_BRIGHT, relative to its DISPCNT. Those of the main engine also
// include the display capture, which writes to VRAM.
#define ENGINE_REGISTERS        0x08
#define ENGINE_REGISTERS_END    0x70

#define PALETTE_BG              (*(vu16*)0x05000000)
#define PALETTE_BG_SUB          (*(vu16*)0x05000400)
#define VRAM_LCDC_A             ((vu32*)0x06800000)
#define VRAM_LCDC_C             ((vu32*)0x06840000)

// The control registers of the DMA channels.
#define DMA_CONTROL             0x040000B8
#define DMA_STRIDE              0x0C
#define NDMA_CONTROL            0x0400411C
#define NDMA_STRIDE             0x1C
#define DMA_CHANNELS            4

// Normal display mode without any layer: only the backdrop.
#define DISPCNT_BACKDROP        (1 << 16)

#define IPC_SYNC_OUTPUT_MASK    0x4F00 // the value for the arm7 and whether its interrupt is on

#define IPC_FIFO_RECEIVE_EMPTY  (1 << 8)

#define POWCNT_LCD              (1 << 0)
#define POWCNT_2D_MAIN          (1 << 1)
#define POWCNT_2D_SUB           (1 << 9)

#define VRAMCNT_LCDC            0x80
#define VRAMCNT_C_ARM7          0x82 // at 0x06000000 of the arm7
#define VRAMCNT_D_ARM7          0x8A // at 0x06020000 of the arm7

// The memory that both processors share, relative to the page of the SDK card lock: at 0x027FF000 or, with the TWL SDK,
// at 0x02FFF000.
#define SHARED_PAGE_MASK        0xFFFFF000
#define SHARED_RESET_PARAMETER  0xC20 // of OS_ResetSystem, which the game reads when it starts
#define SHARED_ROM_OFFSET       0xC2C // the start of the game in the rom
#define SHARED_ARM7_ENTRY       0xE34 // in the rom header; Pico Loader recognizes a soft reset by it

/// @brief The arm7 gets this many frames to react. After the first ones, the messages of the arm7 are discarded.
#define ARM7_FRAMES             30
#define ARM7_FRAMES_UNDISTURBED 4

/// @brief How often the IPC sync register is read until the arm7 must have sent a value back, which takes it a few
///        microseconds.
#define ECHO_READS              1000

/// @brief Defined in entry.s.
void cheatmenu_stopArm7(void) __attribute__((visibility("hidden")));
void cheatmenu_startLoader(void) __attribute__((visibility("hidden")));

/// @brief Sets a word that the arm7 reads. The arm7 does not see the data cache of the arm9.
static void setSharedWord(vu32* word, u32 value)
{
    *word = value;
    cheatmenu_cleanDataCache((const void*)word, sizeof(*word));
}

/// @brief Returns whether the arm7 sends the given value back.
static bool isEchoed(u32 value)
{
    REG_IPC_SYNC = value << 8;
    for (u32 i = 0; i < ECHO_READS; i++)
    {
        if ((REG_IPC_SYNC & 0xF) == value)
            return true;
    }
    return false;
}

/// @brief Discards the messages that the arm7 has sent to the game. The game does not receive them while the menu is
///        open. Once the FIFO is full, the arm7 can be stuck in an interrupt handler that waits until it can send the
///        next one, for example about a sound stream. It then no longer runs the cheat engine.
static void discardMessages(void)
{
    while (!(REG_IPC_FIFO_CONTROL & IPC_FIFO_RECEIVE_EMPTY))
        (void)REG_IPC_FIFO_RECEIVE;
}

/// @brief Makes the arm7 run cheatmenu_stopArm7. Returns false if it does not within ARM7_FRAMES frames; it then never
///        will.
static bool stopArm7(void)
{
    vu32* call = &gResident->list->touchCall[2];
    u32 sync = REG_IPC_SYNC & IPC_SYNC_OUTPUT_MASK;
    REG_IPC_SYNC = 0xF << 8; // 0 would start the parasite
    // The jump comes last, since the marker cheat may run at any time.
    setSharedWord(&call[1], (u32)cheatmenu_stopArm7);
    setSharedWord(&call[0], CHEAT_MENU_TOUCH_CALL_JUMP);
    bool stopped = false;
    for (u32 i = 0; i <= ARM7_FRAMES && !stopped; i++)
    {
        // After the last frame, the arm7 can no longer start.
        if (i == ARM7_FRAMES)
            setSharedWord(&call[0], CHEAT_MENU_TOUCH_CALL_RETURN);
        waitVBlank();
        if (i >= ARM7_FRAMES_UNDISTURBED)
            discardMessages();
        // One value alone could be what the game has sent last.
        stopped = isEchoed(5) && isEchoed(10);
    }
    if (!stopped)
        REG_IPC_SYNC = sync;
    return stopped;
}

/// @brief Stops the DMA channels and makes both screens black.
static void stopHardware(void)
{
    for (u32 i = 0; i < DMA_CHANNELS; i++)
    {
        *(vu32*)(DMA_CONTROL + i * DMA_STRIDE) = 0;
        if (gResident->dsiMode)
            *(vu32*)(NDMA_CONTROL + i * NDMA_STRIDE) = 0;
    }
    REG_POWCNT |= POWCNT_LCD | POWCNT_2D_MAIN | POWCNT_2D_SUB;
    REG_DISPCNT = DISPCNT_BACKDROP;
    REG_DISPCNT_SUB = DISPCNT_BACKDROP;
    PALETTE_BG = 0;
    PALETTE_BG_SUB = 0;
    for (u32 offset = ENGINE_REGISTERS; offset < ENGINE_REGISTERS_END; offset += 4)
    {
        *(vu32*)((u32)&REG_DISPCNT + offset) = 0;
        *(vu32*)((u32)&REG_DISPCNT_SUB + offset) = 0;
    }
    // A display capture in progress ends with the frame.
    waitVBlank();
}

/// @brief Loads a file to VRAM, which ignores 8-bit writes, so it cannot be the destination of the DLDI driver. The
///        game cannot continue at this point, so a sector that cannot be read is read again until it can.
static void loadToVram(const cheat_menu_file_t* file, vu32* destination)
{
    u32 bufferSectors;
    u32* buffer = (u32*)cheatData_getCacheMemory(&bufferSectors);
    for (u32 sector = 0; sector < file->sectorCount; sector += bufferSectors)
    {
        u32 count = file->sectorCount - sector;
        if (count > bufferSectors)
            count = bufferSectors;
        u32 size = count * CHEAT_MENU_SECTOR_SIZE;
        // The driver may copy the data with the cpu or with DMA (see cheatData.c).
        cheatmenu_cleanDataCache(buffer, size);
        while (!sectorRuns_transfer((const dldi_header_t*)gResident->dldiDriver, file->runs, file->runCount, sector,
            count, buffer, false));
        cheatmenu_cleanDataCache(buffer, size);
        cheatmenu_invalidateDataCache(buffer, size);
        for (u32 i = 0; i < size / sizeof(u32); i++)
            *destination++ = buffer[i];
    }
}

/// @brief Stops the game and loads the parasite to VRAM, still mapped to the arm9. Returns the header for the
///        parameters, or NULL if the arm7 of the game does not react.
static volatile pload_header7_t* loadParasite(void)
{
    if (!stopArm7())
        return NULL;
    stopHardware();
    REG_VRAMCNT_A = VRAMCNT_LCDC;
    REG_VRAMCNT_C = VRAMCNT_LCDC;
    REG_VRAMCNT_D = VRAMCNT_LCDC;
    loadToVram(&gData->loader9, VRAM_LCDC_A);
    loadToVram(&gData->loader7, VRAM_LCDC_C);
    volatile pload_header7_t* header = (volatile pload_header7_t*)VRAM_LCDC_C;
    header->bootDrive = PLOAD_BOOT_DRIVE_DLDI;
    return header;
}

/// @brief Starts the parasite with the parameters in its header.
static void startParasite(void)
{
    REG_VRAMCNT_C = VRAMCNT_C_ARM7;
    REG_VRAMCNT_D = VRAMCNT_D_ARM7;
    cheatmenu_startLoader();
}

/// @brief Copies a string to VRAM, which ignores 8-bit writes.
static void copyStringToVram(volatile char* destination, const char* string)
{
    vu16* output = (vu16*)destination;
    u32 last;
    do
    {
        u32 first = (u8)*string++;
        last = first != 0 ? (u8)*string++ : 0;
        *output++ = first | last << 8;
    } while (last != 0);
}

/// @brief Returns whether the parasite has found its own files.
static bool isParasiteLocated(void)
{
    return gData->loader9.sectorCount != 0 && gData->loader7.sectorCount != 0;
}

bool softReset_canRestartGame(void)
{
    return gData->gameRestarts && isParasiteLocated();
}

bool softReset_canStartLauncher(void)
{
    return gData->launcherExists && isParasiteLocated();
}

void softReset_restartGame(u32 numberOfCheats)
{
    volatile pload_header7_t* header = loadParasite();
    if (!header)
        return;
    // The parameters are the same as those of the code that Pico Loader adds to OS_ResetSystem.
    gResident->list->numberOfCheats = numberOfCheats;
    header->v3.cheats = (const pload_cheats_t*)gResident->list;
    u32 sharedPage = gResident->cardLockAddress & SHARED_PAGE_MASK;
    *(vu32*)(sharedPage + SHARED_RESET_PARAMETER) = 0;
    *(vu32*)(sharedPage + SHARED_ROM_OFFSET) = 0;
    *(vu32*)(sharedPage + SHARED_ARM7_ENTRY) = (u32)header->entryPoint;
    startParasite();
}

void softReset_startLauncher(void)
{
    volatile pload_header7_t* header = loadParasite();
    if (!header)
        return;
    header->dldiDriver = (void*)gResident->dldiDriver;
    copyStringToVram(header->loadParams.romPath, PARASITE_BOOT_FILE_PATH);
    copyStringToVram(header->loadParams.savePath, PARASITE_CONSOLE_RESET_PATH);
    startParasite();
}
