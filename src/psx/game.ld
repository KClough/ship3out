OUTPUT_ARCH(mips)
ENTRY(_start)
/* Only the resident handoff may call back into menu code. */
NOCROSSREFS_TO(.frontend .text)
MEMORY
{
    program : ORIGIN = 0x80010000, LENGTH = 0x8015c318 - 0x80010000
    globals : ORIGIN = 0x8017c000, LENGTH = 0x801e9000 - 0x8017c000
    course  : ORIGIN = 0x80200000, LENGTH = 0x803e0000 - 0x80200000
}
SECTIONS
{
    /* The menu runs from the course arena before it contains a circuit.
       Keep pause, results and all shared helpers in the resident image. */
    OVERLAY ORIGIN(course) : {
        .course { *(.bss.psx_temp) }
        .frontend {
            *(.menu_entry .text.ship_game_frontend_* .text.frontend_*)
            . = ALIGN(2048);
            __menu_end = .;
        }
    } > course
    ASSERT(SIZEOF(.frontend) < SIZEOF(.course), "frontend exceeds course heap")
    __heap_start = ADDR(.course) + SIZEOF(.course);
    /* The BIOS loads the executable in the first 2 MiB. The user's SDK
       occupies 8015c318..8017bfff and has fixed references into its BSS. */
    .handoff : { KEEP(*(.entry)) *(.handoff) } > program
    .text : { *(.text .text.*) } > program
    .rodata : { *(.rodata .rodata.* .rdata .rdata.*) } > program
    .data : { *(.data .data.* .sdata .sdata.*) } > program
    /* disc.py zero-fills the executable through the fixed SDK boundary.
       The BIOS therefore initializes these objects without a second clear. */
    .low_bss (NOLOAD) : { *(.bss.psx_low) } > program
    /* Retail's game globals, below the fixed SDK work area near 801ea000.
       Keep the separate course arena out of this range. */
    .bss (NOLOAD) : { *(.bss .bss.* .sbss .sbss.* COMMON) } > globals
    /* Reserve the top 128 KiB of the 4 MiB map for the stack. */
    __heap_end = ORIGIN(course) + LENGTH(course);
    __stack = 0x803ffff0;
    ASSERT(__heap_end - __heap_start >= 0x20000, "not enough room for dynamic race data")
    /DISCARD/ : { *(.reginfo .MIPS.abiflags .pdr .comment .note* .eh_frame*) }
}
