// ARM9 part of the Pico Cheat Parasite.
//
// While the ARM7 part works (see arm7/source/main.cpp), the ARM9 part shows its progress on the status screen. Then it
// decides whether the real Pico Loader can run the cheat menu: it must accept cheats from the launcher (API version 3),
// its jumpToArm9EntryPoint must be found, and its ITCM section must leave room for the installer. If so, the installer
// is copied to the ITCM and the real Pico Loader is patched to jump to it instead of to the game. Finally the
// parameters of the launcher are passed to the real Pico Loader, which is booted.
//
// On a DSi, a game that supports both modes can start in DS mode instead: the console then switches to DS mode before
// the real Pico Loader is booted (see arm7/source/loader/DsMode.cpp). It also does so for a game in DS mode that uses
// the Wi-Fi connections for games in DSi mode (see arm7/source/loader/WifiBridge.h). If the settings force DS mode, it
// switches before the ARM7 part prepares the cheat menu instead.
//
// The status screen can also return to Pico Launcher, the DSpico boot file. The real Pico Loader then boots it
// instead of the game, unless the ARM7 part restarts the console (see arm7/source/loader/ConsoleReset.h).
//
// When the launcher boots the DSpico boot file, the real Pico Loader is booted as soon as the ARM7 part is ready; the
// status screen only appears if the ARM7 part fails. The same applies to a soft reset of a game, unless the settings
// request the status screen. The installer also runs before the boot file, to repair Pico Launcher (see installer.cpp).

#include <nds/ndstypes.h>
#include <string.h>
#include "ParasiteDefinitions.h"
#include "GameScanner.h"
#include "../../include/picoLoader7.h"
#include "installer_bin.h"
#include "statusScreen.h"
#include "dsMode.h"

#define REG_EXMEMCNT            (*(vu16*)0x04000204)
#define EXMEMCNT_CARD_ARM7      (1 << 11)

/// @brief The real Pico Loader clears the top screen when it starts, so the result stays on the status screen for this
///        many seconds before the game starts, with a countdown (\see statusScreen_isPaused); A starts the game right
///        away.
#define RESULT_SECONDS          5

/// @brief Copies the real Pico Loader to VRAM and boots it, together with the ARM7 (handoff.s).
extern "C" void bootRealLoader(const void* loader9, u32 loader9Size, const void* loader7, u32 loader7Size);

/// @brief Returns where the real Pico Loader jumps to the game, or \c nullptr if it cannot run the installer.
static u32* findJumpToGame(const parasite_mailbox_t* box)
{
    int jumpToArm9 = gameScanner_findPicoLoaderJumpToArm9((const u32*)box->realLoader9, box->realLoader9Size / 4);
    u32 itcmEnd = gameScanner_picoItcmEnd((const u32*)box->realLoader9, box->realLoader9Size);
    if (jumpToArm9 < 0 || itcmEnd < 0x01000000 || itcmEnd > PARASITE_STASH_ADDRESS ||
        installer_bin_size > PARASITE_STASH_END - PARASITE_STASH_ADDRESS)
        return nullptr;
    return (u32*)box->realLoader9 + jumpToArm9;
}

/// @brief Copies the installer to the ITCM and patches the real Pico Loader to jump to it instead of to the game.
/// @param listLength The length of the cheat list, or 0 if the installer repairs Pico Launcher.
static void prepareInstaller(u32* jumpToGame, u32 listLength)
{
    static_assert(installer_bin_size <= PARASITE_INSTALLER_MAX_SIZE);
    memcpy((void*)PARASITE_STASH_ADDRESS, installer_bin, installer_bin_size);
    auto installer = (parasite_installer_header_t*)PARASITE_STASH_ADDRESS;
    installer->listLength = listLength;
    jumpToGame[0] = 0xE51FF004; // ldr pc, [pc, #-4]
    jumpToGame[1] = installer->entryPoint;
}

/// @brief Turns the cheat menu off if the real Pico Loader cannot run it.
static void checkCheatMenu(parasite_mailbox_t* box, bool supported)
{
    if (!box->installCheatMenu || supported)
        return;
    box->installCheatMenu = false;
    box->error = PARASITE_ERROR_LOADER_UNSUPPORTED;
}

/// @brief Patches the real Pico Loader so that a DSi keeps its I2C bus on when the loader switches it to DS mode.
///        Otherwise, the cheat menu can only return to Pico Launcher without restarting the console.
static void keepI2cInDsMode(u32* loader7, u32 wordCount)
{
    const u32 scfgExtAddress = 0x04004008; // follows the value in the literal pool
    for (u32 i = 0; i + 1 < wordCount; i++)
    {
        if (loader7[i] == PARASITE_DS_MODE_SCFG_EXT && loader7[i + 1] == scfgExtAddress)
            loader7[i] |= PARASITE_SCFG_EXT_I2C;
    }
}

/// @brief Patches the real Pico Loader so that the ARM9 runs at 134 MHz when the loader switches a DSi to DS mode,
///        instead of the 67 MHz of a DS. The loader then locks the clock, so it stays that way until the console
///        restarts. Without the known function in the loader, the clock stays at 67 MHz.
static void boostCpuInDsMode(u32* loader9, u32 wordCount)
{
    int setClock = gameScanner_findPicoLoaderSetArm9Clock(loader9, wordCount);
    if (setClock < 0)
        return;
    // The function ignores the requested clock and always sets 134 MHz.
    loader9[setClock + 1] = 0xE3A00001; // mov r0, #1
    loader9[setClock + 2] = 0xE1A00000; // nop
    loader9[setClock + 3] = 0xE1A00000; // nop
}

/// @brief Replaces what the launcher passed, so that the real Pico Loader boots Pico Launcher instead of the game.
static void chooseLauncher(parasite_mailbox_t* box)
{
    auto header = (pload_header7_t*)box->launcherHeader;
    header->bootDrive = PLOAD_BOOT_DRIVE_DLDI;
    memset(&header->loadParams, 0, sizeof(header->loadParams));
    memset(&header->v2, 0, sizeof(header->v2));
    strcpy(header->loadParams.romPath, PARASITE_BOOT_FILE_PATH);
    box->installCheatMenu = false;
    box->cheatList = nullptr;
    box->launcherCheats = nullptr;
    box->startLauncher = true;
}

extern "C" void loaderMain()
{
    // The launcher may still have been running from main memory until it jumped here (see the ARM7 part).
    parasite_sendSync(PARASITE_SYNC_ARM9_STARTED);
    parasite_waitSync(PARASITE_SYNC_LAUNCHER_DATA_COPIED);
    auto box = (parasite_mailbox_t*)PARASITE_MAILBOX_ADDRESS;
    // The ARM7 part reads the SD card through the DS card slot. The data cache of the ARM9 is off, so the ARM9 sees
    // what the ARM7 writes to the mailbox.
    REG_EXMEMCNT |= EXMEMCNT_CARD_ARM7;
    box->consoleInDsiMode = dsMode_isConsoleInDsiMode();
    parasite_sendSync(PARASITE_SYNC_CARD_TO_ARM7);

    // An error stops the ARM7 part before it is prepared. The error then stays on the status screen in any case, since
    // the game cannot start.
    bool inForcedDsMode = false;
    while (parasite_receivedSync() != PARASITE_SYNC_PREPARED)
    {
        if (box->showStatusScreen || box->error != PARASITE_ERROR_NONE)
            statusScreen_show();
        if (!inForcedDsMode && parasite_receivedSync() == PARASITE_SYNC_ARM7_DS_MODE)
        {
            dsMode_switchArm9(parasite_usesCpuBoost(box));
            inForcedDsMode = true;
        }
        statusScreen_update(box);
    }

    auto realHeader = (pload_header7_t*)box->realLoader7;
    auto launcherHeader = (const pload_header7_t*)box->launcherHeader;
    u32* jumpToGame = findJumpToGame(box);
    const bool menuSupported = realHeader->apiVersion >= 3 && jumpToGame;
    box->loaderSupportsList = menuSupported;
    checkCheatMenu(box, menuSupported);
    if (box->showStatusScreen)
    {
        box->step = PARASITE_STEP_DONE;
        const u32 frames = RESULT_SECONDS * STATUS_SCREEN_FRAMES_PER_SECOND;
        for (u32 remaining = frames; remaining != 0;)
        {
            statusScreen_setCountdown(remaining, frames);
            statusScreen_update(box);
            checkCheatMenu(box, menuSupported); // the settings may have turned it on
            if (statusScreen_launcherRequested())
            {
                chooseLauncher(box);
                break;
            }
            // The ARM7 part and the real Pico Loader wait while an editor is open, and the countdown starts again after
            // it closes.
            if (statusScreen_editorActive())
                remaining = frames;
            else if (statusScreen_startRequested())
                remaining = 0;
            else if (statusScreen_restartsCountdown())
                remaining = frames;
            else if (!statusScreen_isPaused())
                remaining--;
        }
    }

    // The choices on the status screen are final now.
    if (!menuSupported)
        box->cheatList = nullptr;
    if (box->cheatList)
    {
        prepareInstaller(jumpToGame, box->cheatList->length);
        keepI2cInDsMode((u32*)box->realLoader7, box->realLoader7Size / 4);
    }
    else if (((box->passThrough && !box->softReset) || box->startLauncher) && jumpToGame)
        prepareInstaller(jumpToGame, 0);
    // A console that is already in DS mode keeps its clock.
    const bool cpuBoost = parasite_usesCpuBoost(box);
    if (cpuBoost && box->consoleInDsiMode)
        boostCpuInDsMode((u32*)box->realLoader9, box->realLoader9Size / 4);
    if (inForcedDsMode)
        dsMode_setCpuClock(cpuBoost);
    realHeader->dldiDriver = (void*)box->dldiDriver;
    realHeader->bootDrive = launcherHeader->bootDrive;
    realHeader->loadParams = launcherHeader->loadParams;
    if (realHeader->apiVersion >= 2)
        realHeader->v2 = launcherHeader->v2;
    if (realHeader->apiVersion >= 3)
    {
        realHeader->v3.cheats = box->cheatList ? (const pload_cheats_t*)box->cheatList :
            (const pload_cheats_t*)box->launcherCheats;
    }

    statusScreen_finish();
    // The Wi-Fi bridge needs hardware that the real Pico Loader would turn off when it switches to DS mode.
    box->useWifiBridge = box->cheatList && parasite_wantsWifiBridge(box) && !dsMode_startsInDsiMode(box);
    const bool switchToDsMode = !box->startLauncher &&
        (dsMode_isChosen(box) || (box->useWifiBridge && dsMode_isConsoleInDsiMode()));
    if (switchToDsMode || !box->cheatList)
        box->listStub = nullptr;
    if (box->listStub)
        realHeader->v3.cheats = (const pload_cheats_t*)box->listStub;
    box->switchToDsMode = switchToDsMode;
    parasite_sendSync(PARASITE_SYNC_ARM9_DECIDED);
    if (switchToDsMode)
        dsMode_switchArm9(cpuBoost);
    parasite_waitSync(PARASITE_SYNC_ARM7_IN_WRAM);
    // The ARM7 part may have shortened the cheat list after the DNS server was chosen.
    if (box->cheatList)
    {
        auto installer = (parasite_installer_header_t*)PARASITE_STASH_ADDRESS;
        installer->listLength = box->cheatList->length;
        installer->movesList = box->listStub != nullptr;
        if (box->listStub)
            memcpy((void*)PARASITE_MOVED_LIST_SOURCE, box->cheatList, box->cheatList->length);
    }
    bootRealLoader(box->realLoader9, (box->realLoader9Size + 1) & ~1, box->realLoader7,
        (box->realLoader7Size + 1) & ~1);
    while (true);
}
