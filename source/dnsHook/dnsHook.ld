/* Linker script of the DNS hook. The blob is linked at address 0 and must be position independent: it runs
   wherever Pico Loader places the cheat list. */
OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(dnsHook_header)

SECTIONS
{
    . = 0;
    .text :
    {
        KEEP(*(.header))
        *(.text .text.*)
        *(.rodata .rodata.*)
        *(.data .data.*)
        . = ALIGN(4);
    }

    .bss (NOLOAD) :
    {
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(32);
        __blob_end = .;
    }

    .got : { *(.got .got.plt) }
    ASSERT(SIZEOF(.got) == 0, "The DNS hook must not use a GOT")

    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) *(.note*) }
}
