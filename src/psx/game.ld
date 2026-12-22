OUTPUT_ARCH(mips)
ENTRY(_start)
/* Only the resident handoff may enter an overlay, never a resident
   callback, a saved function pointer or another overlay. */
NOCROSSREFS_TO(.frontend .text .rodata .data .boot .loader .movies)
NOCROSSREFS_TO(.movies .text .rodata .data .frontend .loader .pause .results .restart)
NOCROSSREFS_TO(.boot .text .rodata .data .frontend .loader)
NOCROSSREFS_TO(.loader .text .rodata .data .frontend .boot .movies)
NOCROSSREFS_TO(.pause .text .rodata .data .boot .loader .frontend)
NOCROSSREFS_TO(.results .text .rodata .data .boot .loader .frontend)
NOCROSSREFS_TO(.restart .text .rodata .data .boot .loader .frontend)
NOCROSSREFS(.pause .results .restart .boot .loader .frontend)
/* The course arena sits between the resident program and the fixed SDK.
   Leave 64 KiB for malloc below the SDK work area on all consoles. */
course_base = 0x800b8000;
globals_end = 0x801d9000;
/* The retail assembly renderer is absent. disc.py writes the prepared
   font tables here, ending before initialized game data at 80173218. */
psx_fonts = 0x8016f94c;
MEMORY
{
    program : ORIGIN = 0x80010000, LENGTH = course_base - 0x80010000
    globals : ORIGIN = 0x8017c000, LENGTH = globals_end - 0x8017c000
    course  : ORIGIN = course_base, LENGTH = 0x8015c000 - course_base
}
SECTIONS
{
    /* The menu runs from the course arena before it contains a circuit.
       Keep pause, results and all shared helpers in the resident image. */
    OVERLAY ORIGIN(course) : {
        /* Leave room for the arena's first heap header while running. */
        .boot {
            . = 32;
            *(.boot_entry .text.psx_load_startup* .text.game_data_open* .text.ship_game_open*
              .text.ship_game_boot* .text.ship_game_startup* .text.ship_startup_clear*)
            . = ALIGN(2048);
            __boot_end = .;
        }
        .loader {
            . = 32;
            *(.load_entry .text.ship_game_race_resources* .text.ship_game_race_build*
              .text.ship_scene_load_resources* .text.ship_race_models_build* .text.race_grid*
              .text.ship_route_marker_model* .text.ship_section_markers_build*
              .text.ship_circuit_markers_build* .text.ship_circuit_load_*
              .text.ship_circuit_mirror_* .text.ship_circuit_fix_triangles*
              .text.ship_circuit_face_slots* .text.psx_load_scenery* .text.race_circuit*
              .text.ship_billboards_load* .text.ship_race_assets_load* .text.preview_copy*
              .text.ship_model_palette_remap* .text.ship_model_texture_rebase*)
            . = ALIGN(2048);
            __loader_end = .;
        }
        .frontend {
            *(.menu_entry .text.ship_game_frontend_* .text.frontend_*
              .text.ship_frontend_texture_stretch* .text.ship_frontend_record_pages*
              .text.ship_frontend_challenge_page* .text.ship_frontend_class_page*
              .text.ship_game_save .text.ship_game_save.* .text.load_image*)
            /* Switch tables follow their instructions; pooled strings
               may also belong to resident save and autoload paths. */
            INPUT_SECTION_FLAGS (!SHF_MERGE) *(.rodata.ship_game_frontend_* .rodata.frontend_*)
            . = ALIGN(2048);
            __menu_end = .;
        }
    } > course
    __arena = ABSOLUTE(ORIGIN(course));
    /* The BIOS loads the player once above the largest boot CD window.
       The free course heap grows towards it during playback. After boot,
       the full arena (including the VLC decoder prefix) is reusable. */
    .movies 0x80159000 : AT(ADDR(.movies)) {
        *movies.o(.text .text.* .rodata .rodata.* .data .data.* .bss .bss.*)
        *(.text.ship_movie_clear* .text.ship_movie_input*)
    } > course
    ASSERT(ADDR(.movies) + SIZEOF(.movies) <= 0x8015bdc4, "movie player overlaps VLC decoder")
    ASSERT(LENGTH(course) == 0xa4000, "course arena must match SHIP_GAME_TEMP_BYTES")
    ASSERT(SIZEOF(.boot) <= 0x4000, "boot exceeds CD window prefix")
    ASSERT(SIZEOF(.loader) < LENGTH(course), "loader exceeds course heap")
    ASSERT(SIZEOF(.frontend) < LENGTH(course), "frontend exceeds course heap")
    __heap_start = globals_end;
    /* The BIOS loads the executable in the first 2 MiB. The user's SDK
       occupies 8015bdc4..8017bfff and has fixed references into its BSS. */
    .handoff : { KEEP(*(.entry)) *(.handoff) } > program
    /* One executable slot, three DMA-aligned images backed by SPU RAM.
       Only resident handoffs may switch banks. Keep switch tables local. */
    OVERLAY ALIGN(512) : AT(0x81000000) {
        .pause {
            *(.text.ship_game_race_pause* .rodata.ship_game_race_pause*)
            . = ALIGN(64);
        }
        .results {
            *(.text.ship_game_race_results* .rodata.ship_game_race_results*)
            . = ALIGN(64);
        }
        .restart {
            *(.text.ship_game_race_restart* .text.ship_game_race_reset.*
              .rodata.ship_game_race_restart* .rodata.ship_game_race_reset.*)
            . = ALIGN(64);
        }
    } > program
    __cold_slot = ABSOLUTE(ADDR(.pause));
    __pause_size = SIZEOF(.pause);
    __results_size = SIZEOF(.results);
    __restart_size = SIZEOF(.restart);
    ASSERT(__pause_size && __results_size && __restart_size, "missing SPU overlay")
    ASSERT(__pause_size + __results_size + __restart_size <= 32768, "SPU overlay budget exceeded")
    .text : AT(ADDR(.text)) {
        /* Keep the hot projection passes and their helpers together
           instead of letting unrelated code shift their 4 KiB cache slots. */
        *(.text.draw_world.* .text.ship_game_draw_world* .text.psx_render_scenery .text.scenery_untextured)
        *(.text.ship_effect_four* .text.ship_effect_rtps* .text.ship_effect_screen.*
          .text.ship_effect_uv.* .text.race_effects_publish*)
        *(.text .text.*)
    } > program
    .rodata : { *(.rodata .rodata.* .rdata .rdata.*) } > program
    .data : { *(.data .data.* .sdata .sdata.*) } > program
    /* disc.py zero-fills the executable through the fixed SDK boundary.
       The BIOS therefore initializes these objects without a second clear. */
    /* Separate input sections let --gc-sections discard sampling storage
       even if LTO emits it in the same object as the resident game. */
    .low_bss (NOLOAD) : { *(.bss.psx_*) } > program
    /* Retail's game globals, below the fixed SDK work area near 801ea000.
       Keep the separate course arena out of this range. */
    .bss (NOLOAD) : { *(.bss .bss.* .sbss .sbss.* COMMON) } > globals
    __heap_end = 0x801e9000;
    __stack = 0x801ffff0;
    ASSERT(__heap_end - __heap_start >= 0x10000, "not enough room for dynamic race data")
    /DISCARD/ : { *(.reginfo .MIPS.abiflags .pdr .comment .note* .eh_frame*) }
}
