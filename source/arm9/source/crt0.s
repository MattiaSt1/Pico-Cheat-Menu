.section ".crt0", "ax"
.arm

.global _start
.type _start, %function
_start:
    // Disable all interrupts (IME).
    ldr r0,= 0x04000208
    strb r0, [r0]
    // Configure CP15: disable the ITCM, the DTCM, the caches and the MPU.
    ldr r0,= 0x00002078
    mcr p15, 0, r0, c1, c0
    mov r0, #0
    // Invalidate the whole instruction cache.
    mcr p15, 0, r0, c7, c5, 0
    // Invalidate the whole data cache.
    mcr p15, 0, r0, c7, c6, 0
    // Drain the write buffer.
    mcr p15, 0, r0, c7, c10, 4
    // Set the address of the DTCM.
    ldr r0,= __dtcm_start + 0xA
    mcr p15, 0, r0, c9, c1, 0
    // Let the ITCM cover the first 32 MB of memory.
    mov r0, #0x20
    mcr p15, 0, r0, c9, c1, 1
    // MPU region 0: I/O, palettes, VRAM and OAM (64 MB).
    ldr r0,= ((1 | (25 << 1)) + 0x04000000)
    mcr	p15, 0, r0, c6, c0, 0
    // MPU region 1: main memory and TWL WRAM (32 MB).
    ldr r0,= ((1 | (24 << 1)) + 0x02000000)
    mcr	p15, 0, r0, c6, c1, 0
    // MPU region 2: GBA slot (32 MB).
    ldr r0,= ((1 | (24 << 1)) + 0x08000000)
    mcr	p15, 0, r0, c6, c2, 0
    // MPU region 3: disabled.
    mov r0, #0
    mcr	p15, 0, r0, c6, c3, 0
    // MPU region 4: disabled.
    mov r0, #0
    mcr	p15, 0, r0, c6, c4, 0
    // MPU region 5: ITCM (32 KB).
    ldr r0,= ((1 | (14 << 1)) + __itcm_start)
    mcr	p15, 0, r0, c6, c5, 0
    // MPU region 6: DTCM (16 KB).
    ldr r0,= ((1 | (13 << 1)) + __dtcm_start)
    mcr	p15, 0, r0, c6, c6, 0
    // MPU region 7: VRAM A in LCDC mode (128 KB).
    ldr r0,= (1 | (16 << 1) | 0x06800000)
    mcr	p15, 0, r0, c6, c7, 0
    // Data access permissions.
    ldr r0,= 0x33300333
    mcr p15, 0, r0, c5, c0, 2
    // Instruction access permissions.
    ldr r0,= 0x30300330
    mcr p15, 0, r0, c5, c0, 3
    // Regions that use the data cache.
    ldr r0,= 0b10000010
    mcr p15, 0, r0, c2, c0, 0
    // Regions that use the instruction cache.
    ldr r0,= 0b10000010
    mcr p15, 0, r0, c2, c0, 1
    // Regions that use the write buffer.
    ldr r0,= 0b10000010
    mcr p15, 0, r0, c3, c0, 0

    // Enable the ITCM, the DTCM, the instruction cache and the MPU. The data cache stays off.
    ldr r0,= 0x00057079
    mcr p15, 0, r0, c1, c0

    // Copy the ITCM section to its address.
    ldr r0,= __itcm_lma
    ldr r2,= __itcm_start
    ldr r1,= __itcm_end
    subs r1, r1, r2
    beq itcm_done
1:
    ldmia r0!, {r3-r10}
    stmia r2!, {r3-r10}
    subs r1, #0x20
    bgt 1b
itcm_done:

    // Copy the DTCM section to its address.
    ldr r0,= __dtcm_lma
    ldr r2,= __dtcm_start
    ldr r1,= __dtcm_end
    subs r1, r1, r2
    beq dtcm_done
1:
    ldmia r0!, {r3-r10}
    stmia r2!, {r3-r10}
    subs r1, #0x20
    bgt 1b
dtcm_done:

    // Clear the bss.
    ldr r0,= __bss_start
    ldr r1,= __bss_end
    cmp r0, r1
    beq bss_done
    mov r2, #0
1:
    str r2, [r0], #4
    cmp r0, r1
    bne 1b
bss_done:
    msr cpsr_c, #0x13 // supervisor mode
    ldr sp,= __dtcm_start + 0x3FC0
    msr cpsr_c, #0x12 // IRQ mode
    ldr sp,= __dtcm_start + 0x3F80
    msr cpsr_c, #0x1F // system mode
    ldr sp,= __dtcm_start + 0x2F7C
    b loaderMain

.pool
.end
