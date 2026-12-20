OUTPUT_ARCH(mips)
ENTRY(_start)
SECTIONS
{
    /* The BIOS loads the executable in the first 2 MiB. The user's SDK
       occupies 8015c318..8017bfff and has fixed references into its BSS. */
    . = 0x80010000;
    .text : { KEEP(*(.entry)) *(.text .text.*) }
    .rodata : { *(.rodata .rodata.* .rdata .rdata.*) }
    .data : { *(.data .data.* .sdata .sdata.*) }
    /* disc.py zero-fills the executable through the fixed SDK boundary.
       The BIOS therefore initializes these objects without a second clear. */
    .low_bss (NOLOAD) : { *(.bss.psx_low) }
    ASSERT(. <= 0x8015c318, "game overlaps PSY-Q")
    . = 0x80200000;
    .bss (NOLOAD) : { *(.bss .bss.* .sbss .sbss.* COMMON) }
    __heap_start = ALIGN(16);
    /* Reserve the top 128 KiB of the 4 MiB map for the stack. */
    __heap_end = 0x803e0000;
    __stack = 0x803ffff0;
    ASSERT(__heap_end - __heap_start >= 0x20000, "not enough room for dynamic race data")
    /DISCARD/ : { *(.reginfo .MIPS.abiflags .pdr .comment .note* .eh_frame*) }
}
