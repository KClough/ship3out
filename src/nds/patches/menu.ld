/* The ARM9 loads menu code from NitroFS only after boot, then resets the
 * whole arena for a race. Neither member belongs in a boot load segment. */
SECTIONS
{
    OVERLAY ALIGN(32) : NOCROSSREFS {
        .ds_menu {
            . = 32; /* ship_temp_heap header, also one ARM9 cache line */
            *(.text.ship_game_frontend_* .text.frontend_* .text.ship_game_save .text.load_image*)
            *(.text.ship_frontend_texture_stretch* .text.ship_frontend_record_pages*
              .text.ship_frontend_challenge_page* .text.ship_frontend_class_page*)
            . = ALIGN(32);
            __ds_menu_end = .;
        }
        .ds_heaps { *(.noinit.ds_heaps) }
    } >ewram :NONE
}
INSERT AFTER .bss;
