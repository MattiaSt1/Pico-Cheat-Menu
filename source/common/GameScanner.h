#pragma once

// Signature scans in the ARM9 binary of the game and in the real Pico Loader. Shared by the parasite, which checks
// whether a game is supported, and the installer, which hooks the game.

#define GAME_SCANNER_MODULE_PARAMS_MAGIC_BE 0xDEC00621
#define GAME_SCANNER_MODULE_PARAMS_MAGIC_LE 0x2106C0DE

/// @brief Module params of the ARM9 binary, as written by the Nitro SDK (same layout as module_params_ntr_t).
typedef struct
{
    u32 autoloadListStart;
    u32 autoloadListEnd;
    u32 autoloadStart;
    u32 bssStart;
    u32 bssEnd;
    u32 compressedEnd;
    u32 sdkVersion;
    u32 magicBigEndian;
    u32 magicLittleEndian;
} game_scanner_module_params_t;

/// @brief Finds the first occurrence of \p pattern in \p data. Returns its word index, or -1 if it is not found.
static inline int gameScanner_findPattern(const u32* data, u32 wordCount, const u32* pattern, u32 patternWordCount)
{
    for (u32 i = 0; i + patternWordCount <= wordCount; i++)
    {
        u32 j = 0;
        while (j < patternWordCount && data[i + j] == pattern[j])
            j++;
        if (j == patternWordCount)
            return (int)i;
    }
    return -1;
}

/// @brief Finds the module params in the given ARM9 binary. Returns their word index, or -1 if they are not found.
static inline int gameScanner_findModuleParams(const u32* data, u32 wordCount)
{
    static const u32 sMagic[] = { GAME_SCANNER_MODULE_PARAMS_MAGIC_BE, GAME_SCANNER_MODULE_PARAMS_MAGIC_LE };
    int index = gameScanner_findPattern(data, wordCount, sMagic, 2);
    return index < 7 ? -1 : index - 7;
}

/// @brief Finds OS_IrqHandler of the Nitro SDK. Returns its word index, or -1 if it is not found.
/// @param continueWords Receives the number of words at the start of the function that the cheat menu hook replaces.
///        The hook executes their equivalent itself, and execution continues after them.
static inline int gameScanner_findIrqHandler(const u32* data, u32 wordCount, u32* continueWords)
{
    // Only the known variants are accepted, because the hook executes the equivalent of the replaced instructions:
    //   stmfd sp!, {lr}; mov r12, #0x04000000; add r12, r12, #0x210; ldr r1, [r12, #-8] (IME)
    //   cmp r1, #0; return if 0; ldmia r12, {r1, r2} (IE, IF); ands r1, r1, r2; return if 0
    static const u32 sPattern[] =
    {
        0xE92D4000, 0xE3A0C301, 0xE28CCE21, 0xE51C1008, 0xE3510000, 0x08BD8000, 0xE89C0006, 0xE0111002, 0x08BD8000
    };
    // The same instructions, with each return written as beq / b / ldmfd (seen in SDK 4).
    static const u32 sPatternBranches[] =
    {
        0xE92D4000, 0xE3A0C301, 0xE28CCE21, 0xE51C1008, 0xE3510000, 0x0A000000, 0xEA000000, 0xE8BD8000,
        0xE89C0006, 0xE0111002, 0x0A000000, 0xEA000000, 0xE8BD8000
    };
    int index = gameScanner_findPattern(data, wordCount, sPattern, 9);
    if (index >= 0)
    {
        *continueWords = 9;
        return index;
    }
    index = gameScanner_findPattern(data, wordCount, sPatternBranches, 13);
    *continueWords = 13;
    return index;
}

/// @brief Number of words that \see gameScanner_findFastHookCode needs.
#define GAME_SCANNER_FAST_HOOK_WORDS        8

/// @brief Finds the code of the game that sets up the protection regions, which only runs once, when the game starts.
///        Returns the word index of its first write to a protection region, or -1 if it is not found. At least
///        GAME_SCANNER_FAST_HOOK_WORDS words from there on belong to it.
static inline int gameScanner_findFastHookCode(const u32* data, u32 wordCount)
{
    const u32 setRegion0 = 0xEE060F10; // mcr p15, 0, r0, c6, c0, 0
    const u32 setDataPermissions = 0xEE050F50; // mcr p15, 0, r0, c5, c0, 2
    const u32 maxWords = 64;
    for (u32 i = 0; i + maxWords <= wordCount; i++)
    {
        if (data[i] != setRegion0)
            continue;
        for (u32 j = i + GAME_SCANNER_FAST_HOOK_WORDS; j < i + maxWords; j++)
        {
            if (data[j] == setDataPermissions)
                return (int)i;
        }
    }
    return -1;
}

/// @brief Returns whether the instructions after the first 9 of OS_IrqHandler are the known ones, of which only the
///        last one uses r12: mov r3, #0x80000000; clz r0, r1; bics r1, r1, r3, lsr r0; bne; mov r1, r3, lsr r0;
///        str r1, [r12, #4].
static inline bool gameScanner_isKnownIrqHandlerEnd(const u32* data)
{
    static const u32 sPattern[] = { 0xE3A03102, 0xE16F0F11, 0xE1D11033, 0x1AFFFFFC, 0xE1A01033, 0xE58C1004 };
    return gameScanner_findPattern(data, 6, sPattern, 6) == 0;
}

/// @brief Finds the code of OS_GetInitArenaHi that returns the end of the main memory in DSi mode, 0x02F80000, in the
///        games that run in both modes: cmp r0, #0; movne r0, #0x02F80000, or in Thumb state cmp r0, #0; beq;
///        movs r0, #0xBE; lsls r0, r0, #18.
/// @param literal Receives the word index of 0x023E0000, the end in DS mode, in the literals of the function. The game
///        does not use it in DSi mode.
/// @return The halfword index of the instruction that sets r0, or -1 if the function is not found.
static inline int gameScanner_findArenaEnd(const u32* data, u32 wordCount, u32* literal)
{
    const u16* code = (const u16*)data;
    const u32 maxDistance = 64;
    for (u32 i = 0; i + 4 <= wordCount * 2; i++)
    {
        const bool isArm = !(i & 1) && data[i / 2] == 0xE3500000 && data[i / 2 + 1] == 0x13A007BE;
        const bool isThumb = code[i] == 0x2800 && code[i + 1] >> 8 == 0xD0 && code[i + 2] == 0x20BE &&
            code[i + 3] == 0x0480;
        if (!isArm && !isThumb)
            continue;
        const u32 first = (i + 4) / 2 + 1;
        for (u32 j = first; j < first + maxDistance && j < wordCount; j++)
        {
            if (data[j] == 0x023E0000)
            {
                *literal = j;
                return (int)i + 2;
            }
        }
    }
    return -1;
}

/// @brief Makes the function that \see gameScanner_findArenaEnd has found return the given address in DSi mode.
static inline void gameScanner_setArenaEnd(u32* data, int instruction, u32 literal, u32 address)
{
    u16* code = (u16*)data + instruction;
    data[literal] = address;
    if (code[0] == 0x20BE)
    {
        code[0] = 0x4800 | (literal - (instruction + 2) / 2); // ldr r0, literal
        code[1] = 0x46C0; // nop
    }
    else
    {
        data[instruction / 2] = 0x159F0000 | (literal * 4 - (instruction * 2 + 8)); // ldrne r0, literal
    }
}

/// @brief Size of an entry of the ARM9 autoload list. The TWL SDK has 16-byte entries, but games built with it that
///        only run on the DS (unit code 0) have the 12-byte entries of the Nitro SDK. For example, Digimon Story Lost
///        Evolution (BLEJ, SDK 5.3) has 2 entries in 0x18 bytes. If the size of the list only fits the other entry
///        size, that one is used.
static inline u32 gameScanner_getAutoloadStride(const game_scanner_module_params_t* params, u8 unitCode)
{
    u32 listSize = params->autoloadListEnd - params->autoloadListStart;
    u32 stride = params->sdkVersion >= 0x05000000 && unitCode != 0 ? 16 : 12;
    u32 other = stride == 16 ? 12 : 16;
    if (listSize % stride != 0 && listSize % other == 0)
        stride = other;
    return stride;
}

/// @brief Returns the address where the code at the given address of the static ARM9 binary ends up after the
///        autoloads (for example code that is copied to the ITCM).
/// @param data The ARM9 binary, which contains the whole autoload list.
/// @param loadAddress The address of the ARM9 binary in the game.
static inline u32 gameScanner_getFinalAddress(u32 address, const u32* data, u32 loadAddress,
    const game_scanner_module_params_t* params, u32 stride)
{
    u32 source = params->autoloadStart;
    for (u32 entry = params->autoloadListStart; entry < params->autoloadListEnd; entry += stride)
    {
        // autoload_list_entry_t: target address, size, ...
        const u32* fields = data + (entry - loadAddress) / 4;
        if (address >= source && address - source < fields[1])
            return fields[0] + address - source;
        source += fields[1];
    }
    return address;
}

/// @brief Returns the address of the menu image while the menu is open. It replaces memory with the game's code: after
///        the secure area, where Pico Loader puts its own patches, and in the first half of the static ARM9 binary,
///        before its data. The game is paused meanwhile, and neither the ARM7 nor DMA access that code.
static inline u32 gameScanner_getMenuAddress(u32 loadAddress)
{
    return (loadAddress + 0x4000 + 31) & ~31u;
}

/// @brief Returns the size of the memory for the menu image at \see gameScanner_getMenuAddress. The part of
///        OS_IrqHandler that the hook replaces must stay outside of it.
static inline u32 gameScanner_getMenuMemorySize(u32 loadAddress, const game_scanner_module_params_t* params,
    u32 irqHandlerAddress, u32 continueWords)
{
    u32 start = gameScanner_getMenuAddress(loadAddress);
    if (params->autoloadStart <= loadAddress)
        return 0;
    u32 end = loadAddress + (params->autoloadStart - loadAddress) / 2;
    if (irqHandlerAddress + continueWords * 4 > start && irqHandlerAddress < end)
        end = irqHandlerAddress;
    return end > start ? end - start : 0;
}

/// @brief Finds the jumpToArm9EntryPoint function of Pico Loader in picoLoader9.bin. Returns its word index, or -1 if
///        it is not found. The function is hand-written assembly and the same in every fork.
static inline int gameScanner_findPicoLoaderJumpToArm9(const u32* data, u32 wordCount)
{
    // push {r0}; mov r0, #0; mov r1, #0; ...; mov r12, #0; mov lr, #0; pop {pc}
    static const u32 sPattern[] =
    {
        0xE52D0004, 0xE3A00000, 0xE3A01000, 0xE3A02000, 0xE3A03000, 0xE3A04000, 0xE3A05000, 0xE3A06000,
        0xE3A07000, 0xE3A08000, 0xE3A09000, 0xE3A0A000, 0xE3A0B000, 0xE3A0C000, 0xE3A0E000, 0xE49DF004
    };
    return gameScanner_findPattern(data, wordCount, sPattern, 16);
}

/// @brief Finds the function of Pico Loader that sets the clock of the ARM9 (scfg_setArm9Clock) in picoLoader9.bin.
///        Returns the word index of its second instruction, or -1 if it is not found.
static inline int gameScanner_findPicoLoaderSetArm9Clock(const u32* data, u32 wordCount)
{
    // ldrh r2, [r3]; and r1, r2, #1; cmp r1, r0; bxeq lr
    static const u32 sPattern[] = { 0xE1D320B0, 0xE2021001, 0xE1510000, 0x012FFF1E };
    return gameScanner_findPattern(data, wordCount, sPattern, 4);
}

/// @brief Returns the end address of the ITCM section of the real Pico Loader, or 0 if it cannot be determined. It is
///        read from the literal pool of the ITCM copy loop in the startup code of picoLoader9.bin
///        (ldr r0, =lma; ldr r2, =start; ldr r1, =end; subs r1, r1, r2). The installer is only placed in the ITCM if
///        this section ends before it.
static inline u32 gameScanner_picoItcmEnd(const u32* data, u32 size)
{
    u32 words = size / 4;
    if (words > 256)
        words = 256;
    for (u32 i = 0; i + 3 < words; i++)
    {
        if ((data[i] & 0xFFFFF000) != 0xE59F0000 || (data[i + 1] & 0xFFFFF000) != 0xE59F2000 ||
            (data[i + 2] & 0xFFFFF000) != 0xE59F1000 || data[i + 3] != 0xE0511002)
            continue;
        u32 literal = (i + 2) * 4 + 8 + (data[i + 2] & 0xFFF);
        if (!(literal & 3) && literal <= size - 4)
            return data[literal / 4];
    }
    return 0;
}
