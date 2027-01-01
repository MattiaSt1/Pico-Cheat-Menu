// Resident part of the in-game cheat menu.
//
// The resident part is a position-independent blob that the parasite places in the cheat list, so that it stays in
// the ARM7 memory of the game while the game runs. The installer hooks OS_IrqHandler of the game, which makes
// resident_irqHook (entry.s) run on every interrupt. On vblank, resident_tick checks the button combination; when it is
// pressed, the resident part:
//   1. turns off all cheats but the marker cheat, which runs the hooks;
//   2. takes the SDK card lock, so that the game does not use the DS card slot in the meantime;
//   3. saves the game's code at menuAddress to the second half of the cheat menu file and loads the menu image there;
//   4. runs the menu, which returns the new number of cheats;
//   5. restores the game's code and turns on the cheats of the new cheat list.
// The game is paused the whole time, since the menu runs inside its interrupt handler.
//
// On the first vblank, resident_tick replaces the hook of the installer with a fast hook, if the installer has found
// room for it. The ARM7 memory is not cached, so running resident_irqHook on every interrupt slows down games that use
// many interrupts, for example one per hblank. The fast hook stays in the code of the game and only calls the resident
// part (resident_vblankHook) on vblank.

#include <nds/ndstypes.h>
#include "cheatMenuFile.h"
#include "cheatMenuHotkey.h"

#define REG_VCOUNT              (*(vu16*)0x04000006)
#define REG_KEYINPUT            (*(vu16*)0x04000130)
#define REG_ROMCTRL             (*(vu32*)0x040001A4)
#define REG_EXMEMCNT            (*(vu16*)0x04000204)
#define REG_IE                  (*(vu32*)0x04000210)
#define REG_IF                  (*(vu32*)0x04000214)

#define EXMEMCNT_CARD_ARM7      (1 << 11)
#define ROMCTRL_BUSY            (1u << 31)
#define IRQ_VBLANK              (1 << 0)

/// @brief Owner ID written to the card lock while the menu holds it. It is outside of the range that OS_GetLockID
///        hands out, so it cannot be mistaken for a lock of the game.
#define CARD_LOCK_ID            0x7F

/// @brief While the game uses the DS card slot, for example to load a level, the menu cannot open. This is retried on
///        every vblank as long as the combination is held, and on this many vblanks after it was released.
#define CARD_LOCK_RETRY_FRAMES  180

/// @brief Number of attempts to read the game's code back from the SD card. The game cannot continue without it.
#define RESTORE_ATTEMPTS        8

typedef u32 (*menu_entry_t)(cheat_menu_resident_t* resident, u32 numberOfCheats);

/// @brief Defined in entry.s. Hidden visibility makes the compiler use pc-relative instead of GOT-based access.
extern cheat_menu_resident_t resident_header __attribute__((visibility("hidden")));
void resident_flushCaches(const void* start, u32 size) __attribute__((visibility("hidden")));
u32 resident_swapWord(u32 value, vu32* address) __attribute__((visibility("hidden")));

extern vu32 resident_irqBaseOffset __attribute__((visibility("hidden")));
void resident_vblankHook(void) __attribute__((visibility("hidden")));

void resident_tick(void);

static u32 sOpenFrames;
static bool sDldiStarted;
static u16 sSavedExmemcnt;

static void waitVBlank(void)
{
    while (REG_VCOUNT == 192);
    while (REG_VCOUNT != 192);
}

/// @brief Takes the SDK card lock (an OSLockWord) the same way as OS_TryLockByWord, and gives the ARM9 access to the
///        DS card slot. Returns false if the game holds the lock.
static bool tryLockCard(void)
{
    vu32* lockWord = (vu32*)resident_header.cardLockAddress;
    if (resident_swapWord(1, lockWord) != 0)
        return false;
    ((vu16*)lockWord)[2] = CARD_LOCK_ID; // OSLockWord::ownerID
    sSavedExmemcnt = REG_EXMEMCNT;
    REG_EXMEMCNT = sSavedExmemcnt & ~EXMEMCNT_CARD_ARM7;
    while (REG_ROMCTRL & ROMCTRL_BUSY);
    return true;
}

/// @brief Releases the card lock taken by tryLockCard.
static void unlockCard(void)
{
    vu32* lockWord = (vu32*)resident_header.cardLockAddress;
    ((vu16*)lockWord)[2] = 0;
    REG_EXMEMCNT = sSavedExmemcnt;
    lockWord[0] = 0;
}

/// @brief Swaps the menu image in, runs the menu and swaps the game's code back.
static void openMenu(void)
{
    cheat_menu_resident_t* resident = &resident_header;
    vu32* numberOfCheats = &resident->list->numberOfCheats;
    u32 cheats = *numberOfCheats;
    // The cheat engine reads the number of cheats once per vblank, so after the next vblank it only runs the marker
    // cheat and the menu may rewrite the others.
    *numberOfCheats = 1;
    resident_flushCaches((const void*)numberOfCheats, sizeof(u32)); // the list can be in cached memory
    const dldi_header_t* driver = (const dldi_header_t*)resident->dldiDriver;
    if (!sDldiStarted)
        sDldiStarted = ((dldi_startup_func_t)driver->startupFuncAddress)();
    waitVBlank();
    waitVBlank();

    u8* menu = (u8*)resident->menuAddress;
    u32 sectors = resident->imageSectors;
    u32 size = sectors * CHEAT_MENU_SECTOR_SIZE;
    resident_flushCaches(menu, size);
    // The game's code goes to the sectors after the menu image.
    if (sDldiStarted && cheatMenuFile_transfer(resident, sectors, sectors, menu, true))
    {
        bool loaded = cheatMenuFile_transfer(resident, 0, sectors, menu, false);
        resident_flushCaches(menu, size);
        const cheat_menu_image_header_t* image = (const cheat_menu_image_header_t*)menu;
        if (loaded && image->entryOffset < image->totalSize && image->totalSize <= image->dataOffset &&
            image->dataOffset < size)
        {
            cheats = ((menu_entry_t)(menu + image->entryOffset))(resident, cheats);
        }
        resident_flushCaches(menu, size);
        for (u32 i = 0; i < RESTORE_ATTEMPTS && !cheatMenuFile_transfer(resident, sectors, sectors, menu, false); i++);
        resident_flushCaches(menu, size);
    }
    *numberOfCheats = cheats;
    resident_flushCaches((const void*)numberOfCheats, sizeof(u32));
}

/// @brief Replaces the hook of the installer with the fast hook. This cannot be done before the game starts, since the
///        second part of the hook replaces code that runs then.
static void installFastHook(cheat_menu_resident_t* resident)
{
    u32* call = (u32*)resident->fastHookAddress;
    u32 words = resident->irqHandlerWords;
    bool isLong = words == 13;
    u32* hook = (u32*)resident->irqHandlerContinueAddress - words;
    u32 i = 0;
    resident->fastHookAddress = 0;

    // The second part allows read/write access in every protection region and jumps to resident_vblankHook.
    call[0] = 0xEE150F50; // mrc p15, 0, r0, c5, c0, 2 (data access permissions)
    call[1] = 0xE3A02033; // mov r2, #0x33
    call[2] = 0xE1822402; // orr r2, r2, r2, lsl #8
    call[3] = 0xE1822802; // orr r2, r2, r2, lsl #16
    call[4] = 0xEE052F50; // mcr p15, 0, r2, c5, c0, 2
    call[5] = 0xEE052F70; // mcr p15, 0, r2, c5, c0, 3
    call[6] = 0xE51FF004; // ldr pc, [pc, #-4]
    call[7] = (u32)resident_vblankHook;
    resident_flushCaches(call, 8 * sizeof(u32));

    hook[i++] = 0xE92D4000;     // stmfd sp!, {lr}
    hook[i++] = 0xE3A0C301;     // mov r12, #0x04000000
    if (isLong)
    {
        hook[i++] = 0xE28CCE21; // add r12, r12, #0x210
        hook[i++] = 0xE51C1008; // ldr r1, [r12, #-8] (IME)
        hook[i++] = 0xE3510000; // cmp r1, #0
        hook[i++] = 0x08BD8000; // ldmeqfd sp!, {pc}
        hook[i++] = 0xE89C0006; // ldmia r12, {r1, r2} (IE, IF)
        hook[i++] = 0xE0111002; // ands r1, r1, r2
    }
    else
    {
        // Shorter, to have room for the test. r12 stays at IME, so the later access to IF has to change.
        hook[i++] = 0xE28CCF82; // add r12, r12, #0x208
        hook[i++] = 0xE89C000F; // ldmia r12, {r0-r3} (IME, -, IE, IF)
        hook[i++] = 0xE0021003; // and r1, r2, r3
        hook[i++] = 0xE0110190; // muls r1, r0, r1 (IME is 0 or 1)
        hook[words + 5] = 0xE58C100C; // str r1, [r12, #0xC]
        resident_irqBaseOffset = 0;
    }
    hook[i++] = 0x08BD8000;     // ldmeqfd sp!, {pc}
    hook[i++] = 0xE3110001;     // tst r1, #1 (vblank)
    hook[i] = 0x1A000000 | ((((u32)call - (u32)&hook[i] - 8) >> 2) & 0xFFFFFF); // bne call
    while (++i < words)
        hook[i] = 0xE1A00000;   // nop
    resident_flushCaches(hook, (words + 6) * sizeof(u32));
}

/// @brief Called on every interrupt by resident_irqHook, and only on vblank by the fast hook, before the game's handler
///        runs.
void resident_tick(void)
{
    if (!(REG_IE & REG_IF & IRQ_VBLANK))
        return;
    if (resident_header.fastHookAddress != 0)
        installFastHook(&resident_header);
    u32 keys = ~REG_KEYINPUT & CHEAT_MENU_KEY_MASK;
    u32 hotkey = resident_header.hotkey;
    if ((keys & hotkey) == hotkey)
        sOpenFrames = CARD_LOCK_RETRY_FRAMES;
    if (sOpenFrames == 0)
        return;
    sOpenFrames--;
    if (!tryLockCard())
        return;
    sOpenFrames = 0;
    // The menu returns once all keys are released, so it does not open again right away.
    openMenu();
    unlockCard();
}
