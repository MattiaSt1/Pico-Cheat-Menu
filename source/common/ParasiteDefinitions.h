#pragma once

// Shared definitions of the Pico Cheat Parasite: its ARM7 part, its ARM9 part and the installer.
//
// The parasite takes the place of Pico Loader (picoLoader7.bin and picoLoader9.bin in /_pico/), so the launcher boots
// it as if it were Pico Loader. The parasite loads the real Pico Loader from /_pico/loader/ and boots it with the
// parameters of the launcher. Before that, it prepares the in-game cheat menu of the game and adds it to the cheat list
// that Pico Loader receives (see CheatMenuDefinitions.h).

#include "CheatMenuDefinitions.h"
#include "cheatMenuHotkey.h"
#include "ClockDefinitions.h"
#include "dnsServers.h"
#include "settings.h"
#include "TouchDefinitions.h"

/// @brief The version of the parasite, shown on the status screen.
#define PARASITE_VERSION                "0.0.6"

/// @brief The files of the parasite itself, where the launcher looks for Pico Loader.
#define PARASITE_LOADER9_PATH           "/_pico/picoLoader9.bin"
#define PARASITE_LOADER7_PATH           "/_pico/picoLoader7.bin"

#define PARASITE_REAL_LOADER9_PATH      "/_pico/loader/picoLoader9.bin"
#define PARASITE_REAL_LOADER7_PATH      "/_pico/loader/picoLoader7.bin"
#define PARASITE_USRCHEAT_PATH          "/_pico/usrcheat.dat"

/// @brief The combination that opens the cheat menu, for all games: a little-endian u32 with KEYINPUT bits
///        (\see cheatMenuHotkey.h).
#define PARASITE_HOTKEY_PATH            PARASITE_FOLDER_PATH "/hotkey.bin"

/// @brief The games that start in DS mode on a DSi although they also support DSi mode (see
///        arm7/source/loader/GameList.h).
#define PARASITE_DS_MODE_PATH           PARASITE_FOLDER_PATH "/dsmode.bin"

/// @brief Returns whether a game with the given unit code runs both in DS mode and in DSi mode: it has DSi features
///        (bit 1) and is not only for the DSi (bit 0).
#define PARASITE_SUPPORTS_BOTH_MODES(unitCode)  (((unitCode) & 3) == 2)

/// @brief Values of parasite_mailbox_t::hotkeyStatus and parasite_mailbox_t::settingsStatus. The status screen requests
///        a save while the ARM7 part waits for \see PARASITE_SYNC_ARM9_DECIDED, and the ARM7 part reports the result
///        once everything else in the mailbox is up to date. If the hotkey cannot be saved, the previous one stays.
///        Settings that cannot be saved still apply to this start.
#define PARASITE_SAVE_IDLE              0
#define PARASITE_SAVE_REQUESTED         1
#define PARASITE_SAVE_DONE              2
#define PARASITE_SAVE_FAILED            3

/// @brief The files that only older versions of the parasite used. They are deleted without being read.
#define PARASITE_OLD_FILE_PATHS         "/_pico/cheatmenu.bin", "/_pico/cheatsearch.bin", \
                                        "/_pico/cheatmenu-hotkey.bin", "/_pico/cheatmenu-dsmode.bin", \
                                        PARASITE_FOLDER_PATH "/dns.bin", PARASITE_FOLDER_PATH "/nocpuboost.bin"

/// @brief The settings for all games (\see SETTING_PARASITE), a text file.
#define PARASITE_SETTINGS_PATH          PARASITE_FOLDER_PATH "/settings.txt"

/// @brief The folder with a text file for each game with settings of its own.
#define PARASITE_GAME_SETTINGS_PATH     PARASITE_FOLDER_PATH "/games"

/// @brief The path of the ROM that was last started, since Pico Loader does not pass it after a soft reset (see
///        arm7/source/loader/GameRom.h).
#define PARASITE_ROM_PATH_PATH          PARASITE_FOLDER_PATH "/rom.bin"

/// @brief Name of the boot file of the DSpico (usually Pico Launcher). Pico Loader boots it, for example, when an
///        application returns to the launcher; the parasite then starts the real Pico Loader right away, without the
///        status screen and without the cheat menu. The name is compared without regard to case.
#define PARASITE_BOOT_FILE_NAME         "_picoboot.nds"

/// @brief Path of the boot file, with the drive as in the paths that Pico Launcher passes to Pico Loader.
#define PARASITE_BOOT_FILE_PATH         "fat:/" PARASITE_BOOT_FILE_NAME

/// @brief The cheat menu passes this as the path of the save file when it returns to Pico Launcher. The parasite then
///        restarts the console if it can (see arm7/source/loader/ConsoleReset.h).
#define PARASITE_CONSOLE_RESET_PATH     "restart"

/// @brief The value that Pico Loader writes to SCFG_EXT of the ARM7 to switch to DS mode, and the bit that keeps the
///        I2C bus on. The cheat menu needs the bus to restart the console when it returns to Pico Launcher.
#define PARASITE_DS_MODE_SCFG_EXT       0x12A03000
#define PARASITE_SCFG_EXT_I2C           (1 << 22)

/// @brief The header of the running game (nds_header_ntr_t), in the memory that the ARM9 and the ARM7 share. On a soft
///        reset, the code that Pico Loader added to the game stores the ARM7 entry point of the loader in it, and the
///        loader recognizes the soft reset by it.
#define PARASITE_SHARED_ROM_HEADER      0x02FFFE00

/// @brief Main memory where the ARM7 part passes data to the ARM9 part (\see parasite_mailbox_t), followed by memory
///        for the data that it prepares. Main memory is free at this point, since the launcher no longer runs.
#define PARASITE_MAILBOX_ADDRESS        0x02000000
#define PARASITE_MAILBOX_SIZE           0x00100000

/// @brief Main memory where the ARM7 part decompresses the ARM9 binary of the game.
#define PARASITE_SCRATCH_ADDRESS        0x02100000
#define PARASITE_SCRATCH_SIZE           0x00280000

/// @brief Main memory where the ARM9 part draws the two screens (\see graphics.h), 48 KB each.
#define PARASITE_SCREEN_BUFFERS_ADDRESS 0x02380000

/// @brief Part of the ARM9 ITCM for the installer. Pico Loader uses the start of the ITCM and never clears the rest.
#define PARASITE_STASH_ADDRESS          0x01002000
#define PARASITE_STASH_END              0x01008000

/// @brief Upper limit of the room in the cheat list for the cheats that are turned on in the menu. The room is as large
///        as all cheats of the game together, up to this size, but never smaller than the launcher cheats. The room for
///        the cheats of locked values is added to it. The cheat list is in the small ARM7 memory of the game.
#define PARASITE_MAX_ACTIVE_CHEATS_SIZE 4096

/// @brief The room that the cheat list always keeps for cheats that are turned on in the menu, if the cheats of the
///        game need it.
#define PARASITE_MIN_FREE_CHEATS_SIZE   1024

/// @brief The ARM7 memory of a game in DSi mode, where Pico Loader places the cheat list. The memory that the ARM9 and
///        the ARM7 share follows it. It starts with a copy of the ROM header and unused memory, which the list may
///        replace.
#define PARASITE_DSI_LIST_START         0x02F80000u
#define PARASITE_DSI_SHARED_MEMORY      0x02FFC000u
#define PARASITE_DSI_LIST_END           0x02FFD7B0u

/// @brief The end of the main memory that a game in DSi mode uses on the ARM9. If the function of the game that returns
///        it is known (\see gameScanner_findArenaEnd), the cheat list goes there instead, and the main memory of the
///        game ends before it.
#define PARASITE_DSI_ARENA_END          0x02F80000u
#define PARASITE_MOVED_LIST_ALIGNMENT   4096

/// @brief The maximum size of the installer, and of the cheat list that it moves, which follows it in the ITCM.
#define PARASITE_INSTALLER_MAX_SIZE     0x1000
#define PARASITE_MOVED_LIST_MAX_SIZE    (PARASITE_STASH_END - PARASITE_STASH_ADDRESS - PARASITE_INSTALLER_MAX_SIZE)
#define PARASITE_MOVED_LIST_SOURCE      (PARASITE_STASH_ADDRESS + PARASITE_INSTALLER_MAX_SIZE)

/// @brief Returns the address of a cheat list at the end of the main memory of the game.
static inline u32 parasite_getMovedListAddress(u32 length)
{
    return PARASITE_DSI_ARENA_END - ((length + PARASITE_MOVED_LIST_ALIGNMENT - 1) &
        ~(PARASITE_MOVED_LIST_ALIGNMENT - 1));
}

/// @brief Values exchanged through the IPC sync register between the two processors, in this order.
#define PARASITE_SYNC_ARM9_STARTED          7 // ARM9: it runs from VRAM, so the ARM7 part may change main memory
#define PARASITE_SYNC_LAUNCHER_DATA_COPIED  1 // ARM7: the launcher data is in the mailbox
#define PARASITE_SYNC_CARD_TO_ARM7          2 // ARM9: the ARM7 has access to the DS card slot
#define PARASITE_SYNC_PREPARED              3 // ARM7: the real Pico Loader is loaded and the cheat menu is prepared
#define PARASITE_SYNC_ARM9_DECIDED          6 // ARM9: the ARM7 can hand over to the real Pico Loader
#define PARASITE_SYNC_ARM7_IN_WRAM          4 // ARM7: it waits outside of VRAM (handoff.s)
#define PARASITE_SYNC_BOOT_REAL_LOADER      5 // ARM9: the real Pico Loader is in VRAM (handoff.s)

/// @brief Exchanged to switch a DSi to DS mode: between \see PARASITE_SYNC_ARM9_DECIDED and
///        \see PARASITE_SYNC_ARM7_IN_WRAM if the game starts in DS mode (parasite_mailbox_t::switchToDsMode), or before
///        \see PARASITE_SYNC_PREPARED if the settings force DS mode (\see GAME_MODE_FORCE_DS).
#define PARASITE_SYNC_ARM7_DS_MODE          8 // ARM7: its part of the switch to DS mode is done
#define PARASITE_SYNC_ARM9_DS_MODE          9 // ARM9: the console is in DS mode

/// @brief The registers of the four DMA channels of the DSi, which each processor has.
#define PARASITE_NDMA_REGISTERS             0x04004104
#define PARASITE_NDMA_REGISTERS_END         0x04004174

/// @brief Steps of the parasite, shown on the status screen. The ARM7 part sets the steps up to the cheat menu; the
///        ARM9 part sets \see PARASITE_STEP_DONE once it has decided whether to install the cheat menu.
#define PARASITE_STEP_SD_CARD               0
#define PARASITE_STEP_REAL_LOADER           1
#define PARASITE_STEP_CHEAT_MENU            2
#define PARASITE_STEP_DONE                  3

/// @brief Why the parasite stopped at the SD card or real loader step (fatal), or why the cheat menu is off.
#define PARASITE_ERROR_NONE                 0
#define PARASITE_ERROR_NO_DLDI              1
#define PARASITE_ERROR_SD_CARD              2
#define PARASITE_ERROR_REAL_LOADER          3
#define PARASITE_ERROR_TURNED_OFF           4
#define PARASITE_ERROR_GAME_UNSUPPORTED     5
#define PARASITE_ERROR_NO_SEARCH_FILE       6
#define PARASITE_ERROR_NO_GAME_MEMORY       7 // also turns the launcher cheats off, see gameRom_isArm7ArenaFull
#define PARASITE_ERROR_OUT_OF_MEMORY        8
#define PARASITE_ERROR_MENU_FILE            9
#define PARASITE_ERROR_LOADER_UNSUPPORTED   10
#define PARASITE_ERROR_NO_MENU_MEMORY       11 // the menu image does not fit in the code of the game

/// @brief Why the language, the DNS server and what happens after a soft reset cannot be set for the game: Pico Loader
///        does not run the cheat list that applies them.
#define SETTINGS_LOCK_NONE                  0
#define SETTINGS_LOCK_HOMEBREW              1
#define SETTINGS_LOCK_NO_GAME_MEMORY        2 // \see PARASITE_ERROR_NO_GAME_MEMORY
#define SETTINGS_LOCK_LOADER_UNSUPPORTED    3

/// @brief The IPC sync register (REG_IPC_SYNC). Bits 0-3 hold the value sent by the other processor, bits 8-11 the
///        value sent to it.
#define PARASITE_REG_IPC_SYNC               (*(vu16*)0x04000180)

/// @brief Sends \p value to the other processor.
static inline void parasite_sendSync(u32 value)
{
    PARASITE_REG_IPC_SYNC = value << 8;
}

/// @brief Returns the last value sent by the other processor.
static inline u32 parasite_receivedSync()
{
    return PARASITE_REG_IPC_SYNC & 0xF;
}

/// @brief Waits until the other processor sends \p value.
static inline void parasite_waitSync(u32 value)
{
    while (parasite_receivedSync() != value);
}

/// @brief A game in a list of games, such as \see PARASITE_DS_MODE_PATH. The header CRC distinguishes games without a
///        game code of their own, such as homebrew.
typedef struct
{
    u32 gameCode;
    u32 headerCrc;
} parasite_game_entry_t;

/// @brief The icon and the title of the game from the banner of the ROM.
typedef struct
{
    /// @brief 32x32 pixels in tiles of 8x8 pixels with 4 bits, and their colors.
    u32 iconTiles[128];
    u16 iconPalette[16];

    /// @brief The English title in UTF-16, up to three lines separated by '\n' (the last one is the publisher).
    u16 title[128];
} parasite_banner_t;

/// @brief The animated icon in the banner of a game with DSi features, as it is in the ROM.
typedef struct
{
    u32 tiles[8][128];
    u16 palettes[8][16];

    /// @brief What is shown one after the other (\see PARASITE_ICON_FRAMES), up to an entry of 0 frames. Then the
    ///        animation starts again.
    u16 sequence[64];
} parasite_icon_animation_t;

/// @brief The parts of an entry of parasite_icon_animation_t::sequence: the time in frames, the tiles, the palette and
///        whether the icon is mirrored.
#define PARASITE_ICON_FRAMES(entry)         ((entry) & 0xFF)
#define PARASITE_ICON_TILES(entry)          (((entry) >> 8) & 7)
#define PARASITE_ICON_PALETTE(entry)        (((entry) >> 11) & 7)
#define PARASITE_ICON_MIRROR_X              (1 << 14)
#define PARASITE_ICON_MIRROR_Y              (1 << 15)

/// @brief Data passed from the ARM7 part to the ARM9 part, at \see PARASITE_MAILBOX_ADDRESS.
typedef struct
{
    /// @brief Copy of the header of the parasite as filled in by the launcher (a pload_header7_t).
    u8 launcherHeader[1088];

    /// @brief True if the launcher boots the DSpico boot file (\see PARASITE_BOOT_FILE_NAME): the real Pico Loader is
    ///        booted without the status screen and without the cheat menu.
    u32 passThrough;

    /// @brief True after a soft reset of the game. Pico Loader then only passes the boot drive and the cheat list, see
    ///        arm7/source/loader/LauncherData.h.
    u32 softReset;

    /// @brief Whether the status screen is shown even without an error. After a soft reset, the ARM7 part sets it once
    ///        it has loaded the settings, if they request it (\see SOFT_RESET_TO_MENU).
    volatile u32 showStatusScreen;

    /// @brief Where the ROM of the game is on the SD card, since its path is not known after a soft reset: its first
    ///        cluster and its size in bytes.
    u32 romStartCluster;
    u32 romSize;

    /// @brief The path of the ROM, or an empty string if it is not known.
    char romPath[256];

    /// @brief The binaries of the real Pico Loader.
    const void* realLoader9;
    u32 realLoader9Size;
    const void* realLoader7;
    u32 realLoader7Size;

    /// @brief Whether the console runs in DSi mode. The ARM9 part sets it before \see PARASITE_SYNC_CARD_TO_ARM7, since
    ///        the launcher may have locked the registers that indicate it on the ARM7. The ARM7 part clears it if the
    ///        settings force DS mode.
    u32 consoleInDsiMode;

    /// @brief Whether the ARM7 part has switched a console in DSi mode to DS mode, since the settings force DS mode.
    ///        Only a restart of the console brings DSi mode back.
    u32 dsModeForced;

    /// @brief Whether the ARM9 of the console can run at 134 MHz: that of a DSi or 3DS, also if it is in DS mode now.
    u32 supportsCpuBoost;

    /// @brief Whether the clock of the ARM9 can no longer change, since a DSi was already in DS mode before a soft
    ///        reset. Only a restart of the console unlocks it.
    u32 cpuClockLocked;

    /// @brief Whether the game had the cheat menu before a soft reset.
    u32 hadCheatMenu;

    /// @brief What the ARM7 part passes to the real Pico Loader if the installer moves the cheat list to the end of the
    ///        main memory of a game in DSi mode, or \c nullptr if the list goes to the ARM7 memory.
    const cheat_menu_list_stub_t* listStub;

    /// @brief The game in the lists of games (\see parasite_game_entry_t), or all zero if its header cannot be read.
    parasite_game_entry_t game;

    /// @brief The settings that apply to the game (\see SETTING_PARASITE), except when \see passThrough. The ARM7 part
    ///        loads them before it switches to DS mode or sets \see PARASITE_STEP_REAL_LOADER.
    volatile u32 settings[SETTING_COUNT];

    /// @brief The stored settings from which \see settings is determined (\see SETTING_SLOT_COUNT).
    volatile u32 settingSlots[SETTING_SLOT_COUNT];

    /// @brief The stored settings that the settings screen requests to apply and save, and the state of the request
    ///        (\see PARASITE_SAVE_IDLE).
    volatile u32 requestedSlots[SETTING_SLOT_COUNT];
    volatile u32 settingsStatus;

    /// @brief The languages that the ROM probably has, a bit for each value of \see SETTING_LANGUAGE. It is 0 until the
    ///        ARM7 part has looked for them, after \see PARASITE_SYNC_PREPARED.
    volatile u32 gameLanguages;

    /// @brief Why the settings of the game that need a cheat list have no effect (\see SETTINGS_LOCK_NONE). The ARM7
    ///        part determines it at the same time as the languages.
    volatile u32 settingsLock;

    /// @brief Whether the real Pico Loader can run the installer, which the cheat list requires. The ARM9 part sets it
    ///        after \see PARASITE_SYNC_PREPARED.
    u32 loaderSupportsList;

    /// @brief Copy of the DLDI driver of the launcher, still relocated for its original address. After a soft reset, it
    ///        comes from the cheat list, or is \c nullptr if the game had no cheat list of the parasite.
    const void* dldiDriver;
    u32 dldiDriverSize;

    /// @brief Copy of the launcher cheats (pload_cheats_t, not preprocessed), or \c nullptr. The ARM7 part clears it if
    ///        the game has no memory for cheats (\see PARASITE_ERROR_NO_GAME_MEMORY).
    const void* launcherCheats;

    /// @brief True if the cheat menu is prepared. The ARM9 part clears it if the real Pico Loader cannot run the menu;
    ///        the launcher cheats are then passed to the real Pico Loader instead of \see cheatList. The ARM7 part
    ///        changes it when the settings screen turns the menu on or off.
    volatile u32 installCheatMenu;

    /// @brief The cheat list that the parasite built: the one with the cheat menu when \see installCheatMenu, or else
    ///        one that only applies the settings. It is \c nullptr if the game needs neither of them.
    const cheat_menu_list_header_t* volatile cheatList;

    /// @brief The current step (\see PARASITE_STEP_SD_CARD) and the error (\see PARASITE_ERROR_NONE), shown on the
    ///        status screen while the ARM7 part works.
    volatile u32 step;
    volatile u32 error;

    /// @brief Number of cheats in the cheat menu, when \see installCheatMenu.
    u32 cheatCount;

    /// @brief Whether the cheats of the game in usrcheat.dat could be read (\see CHEAT_DATABASE_OK), when
    ///        \see installCheatMenu.
    u32 databaseStatus;

    /// @brief The banner of the game, once \see bannerLoaded is set. It stays unset if the ROM has no banner.
    parasite_banner_t banner;
    volatile u32 bannerLoaded;

    /// @brief The animated icon of the game, if \see iconAnimated is set. It is loaded before \see bannerLoaded is set.
    parasite_icon_animation_t iconAnimation;
    volatile u32 iconAnimated;

    /// @brief The unit code in the header of the game, to show whether the game starts in DS or DSi mode. Like
    ///        \see startInDsMode, it is set before \see PARASITE_STEP_REAL_LOADER.
    u32 romUnitCode;

    /// @brief Whether the game starts in DS mode although it supports DSi mode. The ARM7 part loads the last choice for
    ///        the game, the status screen changes it, and the ARM7 part saves it after
    ///        \see PARASITE_SYNC_ARM9_DECIDED.
    volatile u32 startInDsMode;

    /// @brief Set by the ARM9 part before \see PARASITE_SYNC_ARM9_DECIDED if both processors switch the console to DS
    ///        mode before they boot the real Pico Loader.
    volatile u32 switchToDsMode;

    /// @brief Whether the boot file of the DSpico is on the SD card, so that the status screen can return to it
    ///        (usually Pico Launcher). It is set before \see PARASITE_STEP_REAL_LOADER.
    volatile u32 launcherExists;

    /// @brief Set by the ARM9 part before \see PARASITE_SYNC_ARM9_DECIDED if the boot file of the DSpico starts instead
    ///        of the game. The ARM7 part restarts the console for it if it can (see arm7/source/loader/ConsoleReset.h).
    volatile u32 startLauncher;

    /// @brief The combination that opens the cheat menu, loaded by the ARM7 part before it sets
    ///        \see PARASITE_STEP_CHEAT_MENU.
    volatile u32 hotkey;

    /// @brief The combination that the hotkey editor requests to save, and the state of the request
    ///        (\see PARASITE_SAVE_IDLE).
    volatile u32 requestedHotkey;
    volatile u32 hotkeyStatus;

    /// @brief Number of Wi-Fi connections that are set up on the console, once \see PARASITE_STEP_CHEAT_MENU is set.
    u32 wifiConnectionCount;

    /// @brief Number of connections for games in DSi mode that are set up, if a game in DS mode can use them with the
    ///        Wi-Fi bridge (see arm7/source/loader/WifiBridge.h). It is set at the same time.
    u32 wifiBridgeCount;

    /// @brief Whether a DSi can only use the Wi-Fi bridge once the game is started from the launcher again: Pico Loader
    ///        has switched the console to DS mode, which turned off what the bridge needs.
    u32 wifiBridgeLocked;

    /// @brief Set by the ARM9 part before \see PARASITE_SYNC_ARM9_DECIDED if the game uses the Wi-Fi bridge. The
    ///        console is in DS mode then, or switches to it (\see switchToDsMode).
    volatile u32 useWifiBridge;

    /// @brief Nonzero while X is held, which only the ARM7 can read. The ARM7 part updates it while it waits for the
    ///        ARM9 part to decide.
    volatile u32 heldKeyX;

    /// @brief The state of the touch screen (\see TOUCH_STATE), updated once per frame at the same time.
    volatile u32 touchState;

    /// @brief The time of the console (\see CLOCK_TIME). The ARM7 part reads it when it starts, and then once per
    ///        second while it waits for the ARM9 part to decide.
    volatile u32 clockTime;
} parasite_mailbox_t;

/// @brief Returns whether the header of the game could be read, so that the game can have settings of its own.
static inline bool parasite_hasGame(const parasite_mailbox_t* box)
{
    return box->game.gameCode != 0 || box->game.headerCrc != 0;
}

/// @brief Returns whether the game has a Wi-Fi connection for online play, with the Wi-Fi bridge or without it.
static inline bool parasite_hasWifiConnection(const parasite_mailbox_t* box)
{
    return box->wifiConnectionCount != 0 || box->wifiBridgeCount != 0;
}

/// @brief Returns whether a DSi runs the game with the ARM9 at 134 MHz in DS mode (\see SETTING_CPU). Does not check
///        that the console can do it (\see parasite_mailbox_t::supportsCpuBoost).
static inline bool parasite_usesCpuBoost(const parasite_mailbox_t* box)
{
    return !box->passThrough && !box->startLauncher && box->settings[SETTING_CPU] == CPU_134_MHZ;
}

/// @brief Returns whether the game uses the Wi-Fi bridge if it starts in DS mode (\see SETTING_WIFI).
static inline bool parasite_wantsWifiBridge(const parasite_mailbox_t* box)
{
    return !box->passThrough && !box->startLauncher && box->settings[SETTING_WIFI] == WIFI_DSI && box->supportsCpuBoost &&
        box->wifiBridgeCount != 0;
}

/// @brief Values of parasite_installer_header_t::status, the progress of the installer (for debugging).
#define PARASITE_INSTALLER_STATUS_PENDING           0
#define PARASITE_INSTALLER_STATUS_INSTALLED         1
#define PARASITE_INSTALLER_STATUS_INVALID_SDK_DATA  2
#define PARASITE_INSTALLER_STATUS_NO_IRQ_HANDLER    3
#define PARASITE_INSTALLER_STATUS_NO_CHEAT_LIST     4
#define PARASITE_INSTALLER_STATUS_NO_MENU_MEMORY    5

/// @brief Header of the installer, at \see PARASITE_STASH_ADDRESS.
typedef struct
{
    /// @brief Entry point of the installer (read-only). The real Pico Loader jumps there instead of to the game, with
    ///        r0 = the ARM9 entry point of the game.
    u32 entryPoint;

    /// @brief Size of the installer (read-only).
    u32 size;

    /// @brief Length of the cheat list, to recognize it in the ARM7 memory of the game. It is 0 if the real Pico Loader
    ///        starts Pico Launcher instead of a game.
    u32 listLength;

    /// @brief The progress of the installer, \see PARASITE_INSTALLER_STATUS_PENDING.
    volatile u32 status;

    /// @brief 1 if the cheat list is at \see PARASITE_MOVED_LIST_SOURCE and the ARM7 memory only has the stub.
    u32 movesList;
} parasite_installer_header_t;
