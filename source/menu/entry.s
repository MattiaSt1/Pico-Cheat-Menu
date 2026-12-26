// Entry point of the in-game cheat menu: the header of the menu image and helpers that need ARM instructions.

.cpu arm946e-s
.syntax unified

// Header (cheat_menu_image_header_t). It must be at the start of the blob, which is linked at address 0, so the symbol
// addresses below are offsets from the start of the blob.
.section ".header", "ax"
.arm
.global cheatmenu_header
.hidden cheatmenu_header
cheatmenu_header:
    .word cheatmenu_entry       // entryOffset
    .word __blob_end            // totalSize
    .word 0                     // dataOffset
    .word 0                     // touchHookOffset

// u32 cheatmenu_entry(cheat_menu_resident_t* resident, u32 numberOfCheats)
// Called by the resident part once the menu image is loaded. The menu runs on its own stack, since the interrupt
// stack of the game is small.
cheatmenu_entry:
    stmfd sp!, {r4, lr}
    mov r4, sp
    ldr r2, stackTopOffset
1:
    add sp, pc, r2
    blx cheatmenu_main
    mov sp, r4
    ldmfd sp!, {r4, pc}

stackTopOffset:
    .word cheatmenu_stackTop - (1b + 8)

.text
.arm

// void cheatmenu_cleanDataCache(const void* start, u32 size)
// Writes the dirty data cache lines of the given memory back to memory and drains the write buffer.
.global cheatmenu_cleanDataCache
.hidden cheatmenu_cleanDataCache
.type cheatmenu_cleanDataCache, %function
cheatmenu_cleanDataCache:
    add r1, r0, r1
    bic r0, r0, #31
1:
    mcr p15, 0, r0, c7, c10, 1  // clean data cache line
    add r0, r0, #32
    cmp r0, r1
    blo 1b
    mov r0, #0
    mcr p15, 0, r0, c7, c10, 4  // drain write buffer
    bx lr

// void cheatmenu_invalidateDataCache(const void* start, u32 size)
// Discards the data cache lines of the given memory, so that the next reads come from memory.
.global cheatmenu_invalidateDataCache
.hidden cheatmenu_invalidateDataCache
.type cheatmenu_invalidateDataCache, %function
cheatmenu_invalidateDataCache:
    add r1, r0, r1
    bic r0, r0, #31
1:
    mcr p15, 0, r0, c7, c6, 1   // invalidate data cache line
    add r0, r0, #32
    cmp r0, r1
    blo 1b
    bx lr

// void cheatmenu_stopArm7()
// The code that takes the arm7 away from the game for a soft reset. The marker cheat runs it on the arm7, in the vblank
// interrupt of the game (see softReset.c). It turns off the interrupts and everything that runs in the background, and
// then sends every value of the IPC sync register back to the arm9, until the arm9 sends 0: the parasite is in VRAM C
// then, which is mapped to the arm7 at 0x06000000. It returns if the interrupt came in the middle of an SPI transfer,
// for example to the power management, which must not be cut off. The marker cheat then runs it again in the next
// frame.
.global cheatmenu_stopArm7
.hidden cheatmenu_stopArm7
.type cheatmenu_stopArm7, %function
cheatmenu_stopArm7:
    mov r0, #0x04000000
    add r1, r0, #0x180
    ldrh r2, [r1, #0x40]        // SPICNT: busy, or the chip stays selected
    tst r2, #0x880
    bxne lr
    // The stack pointers are those of a console that was just turned on. The parasite sets the one of the system mode.
    ldr r2, arm7StackTop
    msr cpsr_c, #0xD2           // irq mode, interrupts off
    mov sp, r2
    msr cpsr_c, #0xD3           // supervisor mode
    add sp, r2, #0x2C
    msr cpsr_c, #0xDF           // system mode
    mov r3, #0
    str r3, [r0, #0x208]        // IME
    str r3, [r0, #0x210]        // IE
    str r3, [r0, #0xB8]         // DMA channels
    str r3, [r0, #0xC4]
    str r3, [r0, #0xD0]
    str r3, [r0, #0xDC]
    add r2, r0, #0x4100         // the DMA channels of the DSi; a DS ignores this
    str r3, [r2, #0x1C]
    str r3, [r2, #0x38]
    str r3, [r2, #0x54]
    str r3, [r2, #0x70]
    add r2, r0, #0x400          // the 16 sound channels
1:
    str r3, [r2], #0x10
    tst r2, #0x100
    beq 1b
    strh r3, [r2, #8]           // the two sound capture units
    adr r2, arm7WaitLoop
    ldmia r2, {r4-r10}
    ldr r2, arm7WaitAddress
    stmia r2, {r4-r10}
    bx r2

// Runs in the arm7 WRAM. The arm7 has priority over the arm9 in main memory, so a loop there can keep the arm9 from
// fetching its own code, which then hangs. The memory of the game's arm7 is free to use at this point.
arm7WaitLoop:
    ldrh r2, [r1]
    ands r2, r2, #15
    mov r2, r2, lsl #8
    strh r2, [r1]
    bne arm7WaitLoop
    mov r0, #0x06000000
    ldr pc, [r0]                // pload_header7_t::entryPoint

arm7WaitAddress:
    .word 0x0380F000
arm7StackTop:
    .word 0x0380FFB0

// void cheatmenu_startLoader()
// Starts the parasite on both processors, once it is in VRAM and the arm7 runs cheatmenu_stopArm7. The start code of
// the parasite discards the data cache, so everything in it is written to memory first (4 segments of 32 lines).
.global cheatmenu_startLoader
.hidden cheatmenu_startLoader
.type cheatmenu_startLoader, %function
cheatmenu_startLoader:
    mov r1, #0
1:
    mov r0, #0
2:
    orr r2, r1, r0
    mcr p15, 0, r2, c7, c14, 2  // clean and invalidate data cache line by segment and index
    add r0, r0, #32
    cmp r0, #0x400
    bne 2b
    adds r1, r1, #0x40000000
    bne 1b
    mov r0, #0
    mcr p15, 0, r0, c7, c10, 4  // drain write buffer
    mcr p15, 0, r0, c7, c5, 0   // invalidate instruction cache
    mov r1, #0x04000000
    add r1, r1, #0x180          // IPC sync
    strh r0, [r1]
3:
    ldrh r0, [r1]
    tst r0, #15
    bne 3b
    mov r0, #0x06800000         // VRAM A
    bx r0

.section ".bss.cheatmenu_stack", "aw", %nobits
.balign 8
    .space 3072
cheatmenu_stackTop:

.end
