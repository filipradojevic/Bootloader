MEMORY
{
    LOADER   (rx)  : ORIGIN = 0x00000000, LENGTH = 28K
    SETTINGS (r)   : ORIGIN = 0x00007000, LENGTH = 4K
    RESERVED (rw)  : ORIGIN = 0x00008000, LENGTH = 32K
    PROGRAM  (rwx) : ORIGIN = 0x00010000, LENGTH = 224K
    UPDATE   (rwx) : ORIGIN = 0x00048000, LENGTH = 224K
    RAM      (rwx) : ORIGIN = 0x10000000, LENGTH = 32K
    USB_RAM  (rwx) : ORIGIN = 0x2007C000, LENGTH = 16K
    ETH_RAM  (rwx) : ORIGIN = 0x20080000, LENGTH = 16K
}

ENTRY(Reset_Handler)

SECTIONS
{
    .text :
    {
        KEEP(*(.isr_vector))
        *(.text*)
        *(.rodata*)
        KEEP(*(.init))
        KEEP(*(.fini))
        . = ALIGN(4);
        __etext = .;
    } > LOADER

    .data : AT(__etext)
    {
        __data_start__ = .;
        *(.data*)
        . = ALIGN(4);
        __data_end__ = .;
    } > RAM

    /* ← NOVO: IAP funkcije, LMA u LOADER Flash, VMA u USB_RAM */
    .iap_ram : AT(__etext + SIZEOF(.data))
    {
        . = ALIGN(4);
        __iap_ram_start__ = .;
        *(.iap_ram)
        . = ALIGN(4);
        __iap_ram_end__ = .;
    } > USB_RAM

    __iap_ram_load__ = LOADADDR(.iap_ram);   /* adresa u Flash-u odakle kopiramo */

    .bss :
    {
        . = ALIGN(4);
        __bss_start__ = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end__ = .;
    } > RAM

    .heap :
    {
        __HeapBase = .;
        __end__ = .;
        end = __end__;
        *(.heap*)
        __HeapLimit = .;
    } > RAM

    .stack_dummy :
    {
        *(.stack)
    } > RAM

    __StackTop   = ORIGIN(RAM) + LENGTH(RAM);
    __StackLimit = __StackTop - SIZEOF(.stack_dummy);
    PROVIDE(__stack = __StackTop);

    ASSERT(__StackLimit >= __HeapLimit, "region RAM overflowed with stack")

    .AHBSRAM0 (NOLOAD): { *(AHBSRAM0) } > USB_RAM
    .AHBSRAM1 (NOLOAD): { *(AHBSRAM1) } > ETH_RAM
}