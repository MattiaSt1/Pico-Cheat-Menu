/* Linker script of the Wi-Fi bridge, which runs at WIFI_BRIDGE_ADDRESS (see WifiBridgeDefinitions.h). */
OUTPUT_FORMAT("elf32-littlearm")
OUTPUT_ARCH(arm)
ENTRY(wifiBridge_header)

MEMORY
{
    wram (rwx) : ORIGIN = 0x03700000, LENGTH = 256K
}

SECTIONS
{
    .text :
    {
        KEEP(*(.header))
        *(.text .text.*)
        *(.glue_7 .glue_7t .v4_bx)
        *(.rodata .rodata.*)
        *(.data .data.*)
        . = ALIGN(4);
    } >wram

    .bss (NOLOAD) :
    {
        *(.bss .bss.*)
        *(COMMON)
        . = ALIGN(32);
        __bridge_end = .;
    } >wram

    __bridge_size = __bridge_end - ORIGIN(wram);

    /DISCARD/ : { *(.ARM.exidx*) *(.ARM.attributes) *(.comment) *(.note*) }
}
