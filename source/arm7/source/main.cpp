// ARM7 part of the Pico Cheat Parasite.
//
// The launcher boots the parasite as if it were Pico Loader. The ARM7 part copies what the launcher passed (the load
// parameters, the DLDI driver and the cheats) to the mailbox, mounts the SD card with the DLDI driver and loads the
// real Pico Loader from /_pico/loader/. Then it prepares the in-game cheat menu of the game:
//   1. It checks that the ARM9 binary of the game contains the SDK function that the menu hooks (OS_IrqHandler)
//      and has enough memory for the menu.
//   2. It indexes the cheats of the game in usrcheat.dat (CheatDatabase).
//   3. It writes the menu image (the menu code and the cheat menu data) to the cheat menu file, and prepares the cheat
//      search file. The menu is installed even if the game has no cheats, so that the cheat search can be used.
//   4. It builds the cheat list for the real Pico Loader: the marker, the launcher cheats, room for more cheats, the
//      resident part of the menu with a copy of the DLDI driver, and the DNS hook. Without the menu, the cheat list
//      only has what the other settings need.
//   5. If a game in DS mode uses the Wi-Fi connections for games in DSi mode, it copies the Wi-Fi bridge to its memory
//      (WifiBridge).
// Meanwhile the ARM9 part shows the progress on the status screen. It then decides whether the real Pico Loader can run
// the menu and boots it (see arm9/source/main.cpp). If the settings turn the menu off, it is only prepared once the
// settings screen turns it on.
//
// If the user returns to Pico Launcher from the status screen, the ARM7 part restarts a DSi or 3DS. On a DS, the real
// Pico Loader boots Pico Launcher instead of the game.
//
// A soft reset of the game does all this again, but only shows the status screen if the settings ask for it (see
// loader/LauncherData.h).

#include "common.h"
#include <stdlib.h>
#include <string.h>
#include <libtwl/mem/memTwlWram.h>
#include "globalHeap.h"
#include "loader/CheatDatabase.h"
#include "loader/CheatList.h"
#include "loader/CheatPreprocessor.h"
#include "loader/ConsoleReset.h"
#include "loader/DldiDriver.h"
#include "loader/DsMode.h"
#include "loader/DspicoDriver.h"
#include "loader/FileHelpers.h"
#include "loader/GameList.h"
#include "loader/GameRom.h"
#include "loader/HotkeySettings.h"
#include "loader/LauncherData.h"
#include "loader/LoaderMemory.h"
#include "loader/MenuFiles.h"
#include "loader/MyCheats.h"
#include "loader/ParasiteSettings.h"
#include "loader/TouchScreen.h"
#include "loader/WifiBridge.h"
#include "loader/WifiSettings.h"
#include "ParasiteDefinitions.h"
#include "ndsHeader.h"
#include "rtcReader.h"

/// @brief Address in ARM7 WRAM of the stub that hands over to the real Pico Loader (handoff.s).
#define HANDOFF_STUB_ADDRESS    0x0380F000

#define REG_VCOUNT              (*(vu16*)0x04000006)
#define FIRST_VBLANK_LINE       192

/// @brief How often the time is read, in frames.
#define CLOCK_FRAMES            60

/// @brief Maximum sizes of the binaries of the real Pico Loader.
#define REAL_LOADER7_MAX_SIZE   0x40000
#define REAL_LOADER9_MAX_SIZE   0x20000

FATFS gFatFs;
DldiDriver* gDiskDriver;

extern "C" void __libc_init_array();
extern "C" u8 arm7HandoffStart[], arm7HandoffEnd[];

/// @brief Reports a fatal error to the ARM9 part, which shows it on the status screen, and stops.
[[noreturn]] static void fail(u32 error)
{
    ((parasite_mailbox_t*)PARASITE_MAILBOX_ADDRESS)->error = error;
    while (true);
}

/// @brief Deletes the files that older versions of the parasite created. All other files in the folder of Pico Loader
///        stay.
static void deleteOldFiles()
{
    static const char* const sPaths[] = { PARASITE_OLD_FILE_PATHS };
    for (auto path : sPaths)
        f_unlink(path);
}

/// @brief Loads the given file into reserved memory. Returns \c nullptr if it is missing, empty, larger than
///        \p maximumSize or cannot be read.
static void* loadFile(const char* path, u32 maximumSize, u32& size)
{
    FIL file;
    if (f_open(&file, path, FA_READ) != FR_OK)
        return nullptr;
    size = f_size(&file);
    void* data = size != 0 && size <= maximumSize ? loaderMemory_reserve((size + 3) & ~3) : nullptr;
    if (data && !file_readAt(&file, 0, data, size))
        data = nullptr;
    f_close(&file);
    return data;
}

/// @brief Prepares the cheat menu of the game and stores its cheat list in \p preparedList. Returns why the cheat menu
///        cannot be installed, or \see PARASITE_ERROR_NONE.
static u32 prepareCheatMenu(parasite_mailbox_t* box, const u8* romHeader,
    const cheat_menu_list_header_t*& preparedList)
{
    // If the game had the menu before a soft reset, it is supported. The check is skipped, since it is the slowest
    // step.
    u32 menuMemorySize = 0;
    if (!box->hadCheatMenu && !gameRom_isSupported((const nds_header_ntr_t*)romHeader, menuMemorySize))
        return PARASITE_ERROR_GAME_UNSUPPORTED;

    CheatDatabase database;
    auto launcherCheats = (const pload_cheats_t*)box->launcherCheats;
    database.Load(romHeader, launcherCheats, box->softReset, PARASITE_MAX_ACTIVE_CHEATS_SIZE);

    // The launcher cheats that are not in the database are stored in the menu image, preprocessed like Pico Loader
    // does, so that the menu can copy them to the cheat list as they are.
    pload_cheats_t* processedCheats = nullptr;
    if (launcherCheats)
    {
        processedCheats = (pload_cheats_t*)malloc(launcherCheats->length);
        if (!processedCheats)
            return PARASITE_ERROR_OUT_OF_MEMORY;
        memcpy(processedCheats, launcherCheats, launcherCheats->length);
        auto cheat = &processedCheats->firstCheat;
        for (u32 i = 0; i < processedCheats->numberOfCheats; i++)
        {
            CheatPreprocessor().PreprocessCheat(cheat);
            cheat = (pload_cheat_t*)((u8*)cheat + 4 + cheat->length);
        }
    }
    u32 imageSize;
    const u8* image = menuFiles_buildImage(database, processedCheats, imageSize);
    free(processedCheats);
    if (!image)
        return PARASITE_ERROR_OUT_OF_MEMORY;
    if (!box->hadCheatMenu && imageSize > menuMemorySize)
        return PARASITE_ERROR_NO_MENU_MEMORY;
    auto data = (cheat_menu_data_t*)(image + ((const cheat_menu_image_header_t*)image)->dataOffset);
    menuFiles_prepareSearch(data, imageSize);
    auto header = (const nds_header_ntr_t*)romHeader;
    menuFiles_prepareSoftReset(data, gameRom_isDsiWare(header), box->launcherExists);
    // Without cheats, the menu has nothing to offer if the cheat search is not available either.
    if (database.GetCheatCount() == 0 && data->searchRunCount == 0)
        return PARASITE_ERROR_NO_SEARCH_FILE;
    const bool dsiMode = box->consoleInDsiMode && gameRom_supportsDsiMode(box);
    my_cheats_t myCheats;
    myCheats_prepare(box, dsiMode, data, myCheats);
    // The cheat list also has room for the cheats of the values that the cheat search locks, and for those of the user.
    u32 activeCheatsSize = database.GetActiveCheatsSize() +
        (CHEAT_SEARCH_MAX_LOCKS + myCheats.count) * VALUE_CHEAT_SIZE;
    // The ARM7 memory of a game in DSi mode has little room for the list, so it is moved out of it if possible.
    const u32 dsiModeAddress = dsiMode ? gameRom_findDsiModeListAddress(header) : 0;
    const bool movesList = dsiMode && gameRom_canMoveList(header);
    auto list = cheatList_build(box, activeCheatsSize, imageSize, movesList ? 0 : dsiModeAddress);
    if (movesList && list && list->length > PARASITE_MOVED_LIST_MAX_SIZE)
        list = cheatList_build(box, activeCheatsSize, imageSize, dsiModeAddress);
    if (!list)
        return PARASITE_ERROR_OUT_OF_MEMORY;
    cheatList_addMyCheats(list, &myCheats);
    auto resident = (cheat_menu_resident_t*)((u8*)list + list->marker[5]);
    if (!menuFiles_writeImage(image, imageSize, resident))
        return PARASITE_ERROR_MENU_FILE;
    preparedList = list;
    box->cheatCount = database.GetCheatCount();
    box->databaseStatus = database.GetStatus();
    return PARASITE_ERROR_NONE;
}

/// @brief Turns the cheat menu on or off, as the settings say, and stores why it is off. The cheat menu is prepared
///        when it is on for the first time. Without it, a cheat list for the other settings is built if needed. A game
///        without memory for cheats never gets any.
/// @param romHeader The header of the ROM, or \c nullptr if it cannot be read.
static void updateCheatMenu(parasite_mailbox_t* box, const u8* romHeader)
{
    static bool sPrepared;
    static u32 sError;
    static const cheat_menu_list_header_t* sMenuList;
    static const cheat_menu_list_header_t* sSettingsList;
    const bool arenaFull = romHeader && gameRom_isArm7ArenaFull((const nds_header_ntr_t*)romHeader);
    const bool turnedOn = box->settings[SETTING_PARASITE] == PARASITE_ON;
    if (arenaFull)
    {
        // The launcher cheats would crash the game as well, so it starts without any cheats, whatever the settings say.
        box->launcherCheats = nullptr;
    }
    else if (turnedOn && !sPrepared)
    {
        sPrepared = true;
        sError = romHeader ? prepareCheatMenu(box, romHeader, sMenuList) : PARASITE_ERROR_GAME_UNSUPPORTED;
    }
    box->error = arenaFull ? PARASITE_ERROR_NO_GAME_MEMORY : (turnedOn ? sError : PARASITE_ERROR_TURNED_OFF);
    box->installCheatMenu = box->error == PARASITE_ERROR_NONE;
    const bool needsSettingsList = !box->installCheatMenu && romHeader && !arenaFull &&
        cheatList_isNeededForSettings(box);
    if (needsSettingsList && !sSettingsList)
        sSettingsList = cheatList_buildForSettings(box);
    box->cheatList = box->installCheatMenu ? sMenuList : (needsSettingsList ? sSettingsList : nullptr);
    cheatList_prepareMove(box, (const nds_header_ntr_t*)romHeader);
}

/// @brief Returns why the settings of the game that need a cheat list have no effect (\see SETTINGS_LOCK_NONE).
static u32 findSettingsLock(const parasite_mailbox_t* box, const nds_header_ntr_t* romHeader)
{
    if (gameRom_isArm7ArenaFull(romHeader))
        return SETTINGS_LOCK_NO_GAME_MEMORY;
    // Checking for homebrew reads the ARM9 binary, so it is skipped if the menu is installed, which rules homebrew out.
    if (!box->installCheatMenu && gameRom_isHomebrew(romHeader))
        return SETTINGS_LOCK_HOMEBREW;
    return SETTINGS_LOCK_NONE;
}

/// @brief Applies the settings requested by the settings screen to this start and saves them.
static void changeSettings(parasite_mailbox_t* box, const u8* romHeader)
{
    parasiteSettings_apply(box);
    updateCheatMenu(box, romHeader);
    box->settingsStatus = parasiteSettings_save(box) ? PARASITE_SAVE_DONE : PARASITE_SAVE_FAILED;
}

/// @brief Copies what the launcher passed to the mailbox, which is cleared first.
static parasite_mailbox_t* copyLauncherData()
{
    u32 dldiDriverSize;
    const void* dldiDriver = launcherData_copyDldiDriver(dldiDriverSize);
    auto box = (parasite_mailbox_t*)PARASITE_MAILBOX_ADDRESS;
    memset(box, 0, sizeof(*box));
    box->dldiDriver = dldiDriver;
    box->dldiDriverSize = dldiDriverSize;
    box->hotkey = CHEAT_MENU_DEFAULT_HOTKEY;
    static_assert(sizeof(gLoaderHeader) <= sizeof(box->launcherHeader));
    memcpy(box->launcherHeader, &gLoaderHeader, sizeof(gLoaderHeader));
    const auto& romPath = gLoaderHeader.loadParams.romPath;
    static_assert(sizeof(romPath) == sizeof(box->romPath));
    memcpy(box->romPath, romPath, sizeof(box->romPath) - 1);
    box->softReset = launcherData_isSoftReset();
    // Without the driver from the cheat list, the game had no cheat list of the parasite before the soft reset.
    box->passThrough = launcherData_isBootFile(romPath, sizeof(romPath)) || (box->softReset && !dldiDriver);
    box->showStatusScreen = !box->passThrough && !box->softReset;
    launcherData_copyCheats(box);
    launcherData_copyResidentData(box);
    return box;
}

/// @brief Returns the driver for the SD card, ready to use: a working copy of the DLDI driver that is relocated for its
///        address in the heap, or the built-in driver after a soft reset without a DLDI driver. Returns \c nullptr if
///        there is none.
static dldi_header_t* prepareDriver(const parasite_mailbox_t* box)
{
    if (gLoaderHeader.bootDrive != PLOAD_BOOT_DRIVE_DLDI)
        return nullptr;
    if (!box->dldiDriver)
        return box->softReset ? dspicoDriver_get() : nullptr;
    auto driver = (dldi_header_t*)malloc(box->dldiDriverSize);
    if (!driver)
        return nullptr;
    memcpy(driver, box->dldiDriver, box->dldiDriverSize);
    DldiDriver workDriver(driver);
    workDriver.Relocate();
    workDriver.PrepareForUse();
    return driver;
}

/// @brief Waits until the ARM9 part has decided how the game starts. Meanwhile, it passes the input that only the ARM7
///        can read to the status screen, and saves the combination or the settings on request.
/// @param romHeader The header of the ROM, or \c nullptr if it cannot be read.
static void waitForArm9Decision(parasite_mailbox_t* box, const u8* romHeader)
{
    bool frameHandled = false;
    u32 clockFrames = 0;
    while (parasite_receivedSync() != PARASITE_SYNC_ARM9_DECIDED)
    {
        // X is only in REG_KEYXY of the ARM7 (0 while held). On the status screen, it stops the countdown.
        box->heldKeyX = ~*(vu16*)0x04000136 & 1;
        // The touch screen is read once per frame.
        bool vblank = REG_VCOUNT >= FIRST_VBLANK_LINE;
        if (vblank && !frameHandled && !box->passThrough)
        {
            box->touchState = touchScreen_read();
            if (++clockFrames == CLOCK_FRAMES)
            {
                clockFrames = 0;
                box->clockTime = rtcReader_read();
            }
        }
        frameHandled = vblank;
        if (box->hotkeyStatus == PARASITE_SAVE_REQUESTED)
            hotkeySettings_save(box);
        if (box->settingsStatus == PARASITE_SAVE_REQUESTED)
            changeSettings(box, romHeader);
    }
}

/// @brief Hands over to the real Pico Loader. The ARM9 part now maps VRAM C and D, where this code runs, to itself to
///        copy the real Pico Loader there. A small stub in ARM7 WRAM waits for it and jumps to the real Pico Loader
///        (handoff.s). No code in VRAM may run after this point.
[[noreturn]] static void startRealLoader(const parasite_mailbox_t* box)
{
    memcpy((void*)HANDOFF_STUB_ADDRESS, arm7HandoffStart, arm7HandoffEnd - arm7HandoffStart);
    auto realHeader = (const pload_header7_t*)box->realLoader7;
    ((void (*)(void*))HANDOFF_STUB_ADDRESS)(realHeader->entryPoint);
    while (true);
}

extern "C" void loaderMain()
{
    // Some launchers start the ARM7 part while their ARM9 still runs from main memory: the WRFUxxed exploit (DSi)
    // jumps to the ARM7 before the ARM9, and its code and DLDI driver are at 0x02000100, where the mailbox is. Main
    // memory may only change once the ARM9 part runs.
    parasite_waitSync(PARASITE_SYNC_ARM9_STARTED);

    // Copy what the launcher passed before the ARM9 part may change any mappings or memory.
    bool resetConsole = launcherData_takeConsoleReset();
    auto box = copyLauncherData();
    box->clockTime = rtcReader_read();
    parasite_sendSync(PARASITE_SYNC_LAUNCHER_DATA_COPIED);
    parasite_waitSync(PARASITE_SYNC_CARD_TO_ARM7);
    heap_init();
    __libc_init_array();

    // The SD card.
    auto driver = prepareDriver(box);
    if (!driver)
        fail(PARASITE_ERROR_NO_DLDI);
    DldiDriver disk(driver);
    gDiskDriver = &disk;
    if (!disk.Startup() || f_mount(&gFatFs, "fat:", 1) != FR_OK)
        fail(PARASITE_ERROR_SD_CARD);
    f_chdrive("fat:");

    // The settings, and what the status screen shows about the game: its banner and the mode that was last chosen for
    // it.
    alignas(4) u8 romHeaderBuffer[512];
    const u8* romHeader = nullptr;
    bool savedStartInDsMode = false;
    if (!box->passThrough)
    {
        deleteOldFiles();
        f_mkdir(PARASITE_FOLDER_PATH); // fails if the folder exists already
        if (gameRom_readHeader(romHeaderBuffer))
            romHeader = romHeaderBuffer;
        auto header = (const nds_header_ntr_t*)romHeader;
        if (header)
        {
            box->game = gameList_getEntry(header);
            gameRom_findPath(box);
        }
        box->supportsCpuBoost |= box->consoleInDsiMode;
        box->cpuClockLocked = box->softReset && !box->consoleInDsiMode;
        parasiteSettings_load(box);
        if (box->settings[SETTING_SOFT_RESET] == SOFT_RESET_TO_MENU)
            box->showStatusScreen = true;
        // From this point on, everything runs as on a DS, including the real Pico Loader and the game.
        if (box->settings[SETTING_GAME_MODE] == GAME_MODE_FORCE_DS && box->consoleInDsiMode)
        {
            dsMode_switchArm7(box->game.gameCode);
            box->consoleInDsiMode = false;
            box->dsModeForced = true;
        }
        if (header)
        {
            if (box->showStatusScreen)
                gameRom_loadBanner(box, header);
            // A game that is reset stays in its mode.
            if (!box->softReset)
            {
                savedStartInDsMode = PARASITE_SUPPORTS_BOTH_MODES(header->unitCode) &&
                    gameList_contains(PARASITE_DS_MODE_PATH, box->game);
                box->startInDsMode = savedStartInDsMode;
            }
            box->romUnitCode = header->unitCode;
        }
    }

    box->launcherExists = f_stat(PARASITE_BOOT_FILE_PATH, nullptr) == FR_OK;

    // The real Pico Loader.
    box->step = PARASITE_STEP_REAL_LOADER;
    box->realLoader7 = loadFile(PARASITE_REAL_LOADER7_PATH, REAL_LOADER7_MAX_SIZE, box->realLoader7Size);
    box->realLoader9 = loadFile(PARASITE_REAL_LOADER9_PATH, REAL_LOADER9_MAX_SIZE, box->realLoader9Size);
    if (!box->realLoader7 || !box->realLoader9 || box->realLoader7Size < sizeof(pload_header7_t))
        fail(PARASITE_ERROR_REAL_LOADER);

    // The cheat menu, except for the boot file of the DSpico. The combination is loaded and the Wi-Fi connections are
    // counted before the step changes, since the status screen shows them as soon as it does.
    if (!box->passThrough)
    {
        box->hotkey = hotkeySettings_load();
        box->wifiConnectionCount = wifiSettings_countConnections(gameRom_supportsDsiMode(box));
        if (wifiBridge_isAvailable(box))
            box->wifiBridgeCount = wifiBridge_countConnections();
        else
            box->wifiBridgeLocked = box->supportsCpuBoost;
        touchScreen_start(box->consoleInDsiMode);
    }
    box->step = PARASITE_STEP_CHEAT_MENU;
    if (!box->passThrough)
        updateCheatMenu(box, romHeader);
    // The ARM9 part may give a part of this memory to the Wi-Fi bridge.
    if (box->consoleInDsiMode)
        mem_unlockAllTwlWram();
    parasite_sendSync(PARASITE_SYNC_PREPARED);
    // Only the settings screen needs these, so the status screen does not have to wait for them.
    if (romHeader && box->showStatusScreen)
    {
        box->settingsLock = findSettingsLock(box, (const nds_header_ntr_t*)romHeader);
        box->gameLanguages = gameRom_findLanguages((const nds_header_ntr_t*)romHeader);
    }
    waitForArm9Decision(box, romHeader);
    // The mode that was chosen on the status screen. If saving fails, it still applies to this start.
    bool startInDsMode = box->startInDsMode;
    if (startInDsMode != savedStartInDsMode)
        gameList_set(PARASITE_DS_MODE_PATH, box->game, startInDsMode);
    // If this returns, the real Pico Loader starts Pico Launcher instead.
    if (resetConsole || box->startLauncher)
        consoleReset_run();
    if (box->switchToDsMode)
        dsMode_switchArm7(box->game.gameCode);
    if (!box->passThrough)
    {
        cheatList_storeSettings(box);
        cheatList_setLanguage(box);
        cheatList_installWifi(box);
        cheatList_preprocess(box);
    }
    // The real Pico Loader recognizes the soft reset by its own entry point. Pico Launcher must not start that way, so
    // the entry point left by the soft reset of the game is cleared.
    if (box->softReset)
    {
        ((nds_header_ntr_t*)PARASITE_SHARED_ROM_HEADER)->arm7EntryAddress =
            box->startLauncher ? 0 : (u32)((const pload_header7_t*)box->realLoader7)->entryPoint;
    }
    startRealLoader(box);
}
