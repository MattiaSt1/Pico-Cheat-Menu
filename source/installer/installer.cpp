// Installer of the in-game cheat menu.
//
// The ARM9 part of the parasite copies the installer to the ITCM and patches the real Pico Loader so that it jumps to
// the installer instead of to the game, once the game is loaded and patched. The installer then:
//   1. finds the cheat list in the ARM7 memory of the game, where Pico Loader placed it, or moves it to the end of the
//      main memory (see cheat_menu_list_stub_t), and sets the language;
//   2. relocates the DLDI driver of the resident part for its final address;
//   3. chooses the memory with the game's code that the menu image replaces while the menu is open;
//   4. hooks OS_IrqHandler of the game, so that the resident part runs on every interrupt.
// Without the menu, only the first two steps are needed: the cheat list then has no menu image.
// Finally entry.s starts the game. installer_header.status holds the progress of the installer.
//
// When the real Pico Loader starts Pico Launcher, the installer repairs the launcher in memory instead: it writes to
// the exception vectors through the address 0x01000000, which builds with a recent BlocksDS no longer allow. It then
// stops with "Data abort", unless no exception handler is set, as when the DSpico starts it.

#include <nds/ndstypes.h>
#include "ParasiteDefinitions.h"
#include "GameScanner.h"
#include "ndsHeader.h"
#include "dldiHeader.h"

/// @brief Defined in entry.s.
extern "C" parasite_installer_header_t installer_header;
extern "C" void installer_flush();
extern "C" void installer_runClockLoop();

#define REG_TM3CNT_L            (*(vu16*)0x0400010C)
#define REG_TM3CNT_H            (*(vu16*)0x0400010E)
#define TMCNT_H_ENABLE          (1 << 7)

/// @brief The language in the settings of the DSi, in the memory that Pico Loader prepares for a game in DSi mode.
#define DSI_SETTINGS_LANGUAGE   0x02000406

/// @brief The duration of \see installer_runClockLoop in cycles of the ARM9.
#define INSTALLER_CLOCK_LOOP_CYCLES     (256 * 12)

static_assert(sizeof(cheat_menu_resident_t) == 160, "Must match the header in resident/entry.s");
static_assert(sizeof(parasite_installer_header_t) == 20, "Must match the header in installer/entry.s");

/// @brief Adds delta to every word in [begin, end) that points into [oldStart, oldEnd).
static void relocateRange(u32* begin, u32* end, u32 oldStart, u32 oldEnd, u32 delta)
{
    for (; begin < end; begin++)
    {
        if (*begin >= oldStart && *begin < oldEnd)
            *begin += delta;
    }
}

/// @brief Relocates the DLDI driver at \p driver for the given address, where the game sees it. The bss of the driver
///        keeps the state that the launcher left.
static void relocateDldi(dldi_header_t* driver, u32 address)
{
    u32 oldStart = driver->driverStartAddress;
    u32 oldEnd = driver->driverEndAddress;
    u32 delta = address - oldStart;
    u8* bytes = (u8*)driver;
    if (driver->fixFlags & DLDI_FIX_ALL)
    {
        relocateRange((u32*)(bytes + sizeof(dldi_header_t)), (u32*)(bytes + oldEnd - oldStart), oldStart, oldEnd,
            delta);
    }
    else
    {
        if (driver->fixFlags & DLDI_FIX_GLUE)
        {
            relocateRange((u32*)(bytes + driver->glueStartAddress - oldStart),
                (u32*)(bytes + driver->glueEndAddress - oldStart), oldStart, oldEnd, delta);
        }
        if (driver->fixFlags & DLDI_FIX_GOT)
        {
            relocateRange((u32*)(bytes + driver->gotStartAddress - oldStart),
                (u32*)(bytes + driver->gotEndAddress - oldStart), oldStart, oldEnd, delta);
        }
    }
    // The address fields of the header, from driverStartAddress on, except driverMagic and featureFlags.
    u32* fields = &driver->driverStartAddress;
    for (u32 i = 0; i < 16; i++)
    {
        if (i != 8 && i != 9 && fields[i] != 0)
            fields[i] += delta;
    }
}

/// @brief Finds the cheat list with the given length in [start, end). Pico Loader places it at the start of the ARM7
///        main memory arena of the game.
static cheat_menu_list_header_t* findList(u32 start, u32 end, u32 length)
{
    for (u32 address = start; address + sizeof(cheat_menu_list_header_t) <= end; address += 4)
    {
        auto list = (cheat_menu_list_header_t*)address;
        if (list->length == length && list->markerLength == CHEAT_MENU_MARKER_LENGTH &&
            list->marker[0] == CHEAT_MENU_MARKER_OPCODE && list->marker[1] == CHEAT_MENU_LIST_MAGIC0 &&
            list->marker[3] == CHEAT_MENU_LIST_MAGIC1 && list->marker[5] + list->marker[7] == length &&
            length <= end - address)
        {
            return list;
        }
    }
    return nullptr;
}

/// @brief Finds the ARM9 binary of the game and the data of the SDK in it. Returns \c nullptr if this data is not valid.
/// @param size Receives the size of the binary with the autoloads, which are still where they were loaded, before the
///        autoload list. The size in the header is too small if the binary was compressed.
static const game_scanner_module_params_t* findModuleParams(const nds_header_ntr_t* rom, u32 arenaEnd, u32& size)
{
    if (rom->arm9LoadAddress < 0x02000000 || rom->arm9LoadAddress >= arenaEnd ||
        rom->arm9Size > arenaEnd - rom->arm9LoadAddress)
        return nullptr;
    auto code = (const u32*)rom->arm9LoadAddress;
    int moduleParams = gameScanner_findModuleParams(code, rom->arm9Size / 4);
    if (moduleParams < 0)
        return nullptr;
    auto params = (const game_scanner_module_params_t*)(code + moduleParams);
    u32 stride = gameScanner_getAutoloadStride(params, rom->unitCode);
    if (params->autoloadListStart < rom->arm9LoadAddress || params->autoloadListEnd < params->autoloadListStart ||
        params->autoloadListEnd >= arenaEnd || (params->autoloadListEnd - params->autoloadListStart) % stride)
        return nullptr;
    size = params->autoloadListEnd - rom->arm9LoadAddress;
    if (size < rom->arm9Size)
        size = rom->arm9Size;
    return params;
}

/// @brief Moves the cheat list from the ITCM to the end of the main memory of the game, which then ends before it, and
///        completes the stub in the ARM7 memory. Returns \c nullptr if this is not possible; nothing has changed then.
static cheat_menu_list_header_t* moveList(u32 length)
{
    auto rom = (const nds_header_ntr_t*)0x02FFFE00;
    u32 size;
    if (!findModuleParams(rom, PARASITE_DSI_ARENA_END, size))
        return nullptr;
    cheat_menu_list_stub_t* stub = nullptr;
    for (u32 address = PARASITE_DSI_LIST_START; address + sizeof(*stub) <= PARASITE_DSI_LIST_END; address += 4)
    {
        auto candidate = (cheat_menu_list_stub_t*)address;
        if (candidate->length == sizeof(*stub) && candidate->marker[1] == CHEAT_MENU_LIST_MAGIC0 &&
            candidate->marker[3] == CHEAT_MENU_STUB_MAGIC1)
        {
            stub = candidate;
            break;
        }
    }
    u32* code = (u32*)rom->arm9LoadAddress;
    u32 literal;
    const int instruction = stub ? gameScanner_findArenaEnd(code, size / 4, &literal) : -1;
    if (instruction < 0)
        return nullptr;
    const u32 address = parasite_getMovedListAddress(length);
    gameScanner_setArenaEnd(code, instruction, literal, address);
    auto source = (const u32*)PARASITE_MOVED_LIST_SOURCE;
    for (u32 i = 0; i < length / 4; i++)
        ((u32*)address)[i] = source[i];
    stub->list = address;
    return (cheat_menu_list_header_t*)address;
}

/// @brief Removes the breakpoints that Pico Launcher writes to the exception vectors: mov rN, #0x01000000, followed by
///        str rM, [rN, #0xC] and str rM, [rN, #0x10]. They are only for debugging.
static void removeBreakpoints(u32* code, u32 wordCount)
{
    const u32 searchWords = 8; // how far the stores can be from the first instruction
    const u32 nop = 0xE1A00000;
    for (u32 i = 0; i + searchWords < wordCount; i++)
    {
        if ((code[i] & 0xFFFF0FFF) != 0xE3A00401)
            continue;
        u32 store = 0xE580000C | (code[i] & 0xF000) << 4;
        u32* prefetchAbort = nullptr;
        for (u32 j = i + 1; j <= i + searchWords; j++)
        {
            if (!prefetchAbort && (code[j] & 0xFFFF0FFF) == store)
            {
                prefetchAbort = &code[j];
            }
            else if (prefetchAbort && code[j] == *prefetchAbort + 4)
            {
                *prefetchAbort = nop;
                code[j] = nop;
                return;
            }
        }
    }
}

/// @brief Repairs Pico Launcher in memory.
static void repairLauncher()
{
    auto rom = (const nds_header_ntr_t*)0x02FFFE00;
    if (rom->arm9LoadAddress >= 0x02000000 && rom->arm9LoadAddress < 0x02400000 &&
        rom->arm9Size <= 0x02400000 - rom->arm9LoadAddress)
        removeBreakpoints((u32*)rom->arm9LoadAddress, rom->arm9Size / 4);
    installer_flush();
}

/// @brief Sets the language of the game, if the cheat list specifies one. The game has not started yet, and Pico Loader
///        has already loaded the user settings of the console.
static void setLanguage(cheat_menu_list_header_t* list, bool dsiMode)
{
    if (list->language[0] != CHEAT_MENU_LANGUAGE_OPCODE)
        return;
    const u32 language = list->language[1];
    // The byte also contains other settings, which the marker cheat must preserve.
    auto userSettings = (vu8*)CHEAT_MENU_LANGUAGE_ADDRESS;
    list->language[1] = (*userSettings & ~CHEAT_MENU_LANGUAGE_MASK) | language;
    *userSettings = list->language[1];
    // In DSi mode, the game reads the settings of the DSi, which it does not load again.
    if (dsiMode)
        *(vu8*)DSI_SETTINGS_LANGUAGE = language;
}

/// @brief Returns whether the ARM9 runs at 134 MHz instead of 67 MHz. It is measured, since the register with the clock
///        can no longer be read in DS mode.
static bool isCpuBoosted()
{
    // The timer runs at 33.5 MHz: half the clock of the ARM9, or a quarter of it with the boost.
    REG_TM3CNT_H = 0;
    REG_TM3CNT_L = 0;
    REG_TM3CNT_H = TMCNT_H_ENABLE;
    installer_runClockLoop();
    u32 time = REG_TM3CNT_L;
    REG_TM3CNT_H = 0;
    return time < INSTALLER_CLOCK_LOOP_CYCLES * 3 / 8;
}

extern "C" void installer_run()
{
    auto& header = installer_header;
    bool dsiMode = ((*(vu32*)0x04004008 >> 14) & 3) >= 2; // SCFG_EXT: more than 4 MB of main memory
    if (header.listLength == 0)
    {
        repairLauncher();
        return;
    }

    header.status = PARASITE_INSTALLER_STATUS_NO_CHEAT_LIST;
    // The ARM7 dedicated main memory. In DS mode it is mirrored every 4 MB and Pico Loader may write it through another
    // mirror; the game, and so the resident part, use the 0x023xxxxx addresses.
    cheat_menu_list_header_t* list = header.movesList ? moveList(header.listLength) : dsiMode ?
        findList(PARASITE_DSI_LIST_START, PARASITE_DSI_LIST_END, header.listLength) : nullptr;
    if (!list && !header.movesList)
        list = findList(0x02380000, 0x02400000, header.listLength);
    if (!list && !dsiMode)
        list = findList(0x02B80000, 0x02C00000, header.listLength);
    if (!list)
        return;
    u32 writtenAddress = (u32)list;
    u32 seenAddress = dsiMode ? writtenAddress : 0x02000000 | (writtenAddress & 0x003FFFFF);
    // Converts an address where the installer writes to the address where the game sees the same memory.
    auto toGameAddress = [&](const void* address) { return (u32)address - writtenAddress + seenAddress; };
    auto resident = (cheat_menu_resident_t*)((u8*)list + list->marker[5]);
    setLanguage(list, dsiMode);

    auto driver = (dldi_header_t*)((u8*)resident + resident->dldiOffset);
    relocateDldi(driver, toGameAddress(driver));
    resident->dldiDriver = (const void*)toGameAddress(driver);
    // Without a menu image, the settings are applied and the game keeps its code.
    if (resident->imageSectors == 0)
    {
        header.status = PARASITE_INSTALLER_STATUS_INSTALLED;
        installer_flush();
        return;
    }

    header.status = PARASITE_INSTALLER_STATUS_INVALID_SDK_DATA;
    auto rom = (const nds_header_ntr_t*)0x02FFFE00;
    u32 arenaEnd = dsiMode ? 0x02F80000 : 0x023E0000;
    u32 scanSize;
    auto params = findModuleParams(rom, arenaEnd, scanSize);
    if (!params)
        return;
    u32* code = (u32*)rom->arm9LoadAddress;
    u32 stride = gameScanner_getAutoloadStride(params, rom->unitCode);
    u32 continueWords;
    int irqHandler = gameScanner_findIrqHandler(code, scanSize / 4, &continueWords);
    header.status = PARASITE_INSTALLER_STATUS_NO_IRQ_HANDLER;
    if (irqHandler < 0)
        return;
    u32 irqHandlerAddress = gameScanner_getFinalAddress((u32)(code + irqHandler), code, rom->arm9LoadAddress, params,
        stride);

    // The parasite has already checked that the menu image fits (gameRom_isSupported).
    header.status = PARASITE_INSTALLER_STATUS_NO_MENU_MEMORY;
    u32 menuSize = resident->imageSectors * CHEAT_MENU_SECTOR_SIZE;
    if (menuSize == 0 || params->autoloadStart > arenaEnd ||
        menuSize > gameScanner_getMenuMemorySize(rom->arm9LoadAddress, params, irqHandlerAddress, continueWords))
        return;

    resident->list = (cheat_menu_list_header_t*)toGameAddress(list);
    resident->menuAddress = gameScanner_getMenuAddress(rom->arm9LoadAddress);
    resident->searchMemorySize = cheatSearch_getMemorySize(seenAddress,
        dsiMode ? CHEAT_SEARCH_MEMORY_SIZE_DSI : CHEAT_SEARCH_MEMORY_SIZE_DS);
    resident->dsiMode = dsiMode;
    resident->cpuBoost = !dsiMode && isCpuBoosted();
    resident->irqHandlerContinueAddress = irqHandlerAddress + continueWords * 4;
    // The code for the second part of the fast hook is in the static ARM9 binary, which is not moved. The menu image
    // must not replace it.
    int fastHook = gameScanner_findFastHookCode(code, rom->arm9Size / 4);
    if (fastHook >= 0 && (continueWords == 13 || gameScanner_isKnownIrqHandlerEnd(code + irqHandler + continueWords)))
    {
        u32 address = (u32)(code + fastHook);
        if (address < params->autoloadStart && (address + GAME_SCANNER_FAST_HOOK_WORDS * 4 <= resident->menuAddress ||
            address >= resident->menuAddress + menuSize))
        {
            resident->fastHookAddress = address;
            resident->irqHandlerWords = continueWords;
        }
    }
    resident->cardLockAddress = params->sdkVersion >= 0x05000000 ? 0x02FFFFE0 : 0x027FFFE0;

    // The game protects the ARM7 memory from the ARM9 (a protection region without access). The first words of
    // OS_IrqHandler are therefore replaced by code that saves the access permissions, allows read/write access in
    // every protection region for data and instructions, and jumps to the hook of the resident part. The hook restores
    // the data permissions and does what the replaced instructions did.
    u32* hook = code + irqHandler;
    hook[0] = 0xEE150F50; // mrc p15, 0, r0, c5, c0, 2 (data access permissions)
    hook[1] = 0xEE151F70; // mrc p15, 0, r1, c5, c0, 3 (instruction access permissions)
    hook[2] = 0xE3A02033; // mov r2, #0x33
    hook[3] = 0xE1822402; // orr r2, r2, r2, lsl #8
    hook[4] = 0xE1822802; // orr r2, r2, r2, lsl #16
    hook[5] = 0xEE052F50; // mcr p15, 0, r2, c5, c0, 2
    hook[6] = 0xEE052F70; // mcr p15, 0, r2, c5, c0, 3
    hook[7] = 0xE51FF004; // ldr pc, [pc, #-4]
    hook[8] = toGameAddress(resident) + resident->irqHookOffset;
    header.status = PARASITE_INSTALLER_STATUS_INSTALLED;
    installer_flush();
}
