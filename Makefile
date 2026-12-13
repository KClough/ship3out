.DEFAULT_GOAL := all

# Only the top-level make chooses a default. Recursive builds share its
# jobserver; don't pass a new parallelism flag to the dependency builders.
ifeq ($(MAKELEVEL),0)
ifeq ($(filter -j% --jobserver%,$(MAKEFLAGS)),)
DEFAULT_JOBS := $(shell nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 1)
MAKEFLAGS += -j$(DEFAULT_JOBS)
endif
endif

CC     ?= cc
CFLAGS ?= -O2 -g
# Physics must match on every platform bit for bit. GNU C lets GCC and Clang
# fuse a * b + c into one fused multiply-add where the CPU has one (AArch64
# always does: Switch, Android, Apple silicon, ARM Linux; baseline x86-64
# does not), and that rounds once instead of twice. override keeps the flag
# when CFLAGS comes from the command line; target-specific CFLAGS += still
# add to it, but a plain global CFLAGS += after this line would be ignored.
override CFLAGS += -ffp-contract=off
# Nothing reads errno after a math call, so sqrt and lround can be single
# instructions; both round exactly as the library does.
override CFLAGS += -fno-math-errno
# LTO=1 adds link-time optimisation, which lets the compiler inline the GTE,
# PSY-Z and the many small game helpers across files. For release builds:
# make windows turns it on; on Linux and macOS use make LTO=1 in a clean
# build directory. Tests that wrap functions with -Wl,--wrap can't intercept
# calls that LTO has inlined, so run the checks without it. GCC objects are
# fat, so archives made with plain ar still link.
ifeq ($(LTO),1)
ifneq ($(findstring clang,$(shell $(CC) --version 2>/dev/null)),)
override CFLAGS += -flto
else
override CFLAGS += -flto=auto -ffat-lto-objects
endif
endif
CPPFLAGS += -Iinclude -Ithird_party -MMD -MP
WARN   := -std=c11 -Wall -Wextra
SDL_CFLAGS := $(shell pkg-config --cflags sdl3)
SDL_LIBS   := $(shell pkg-config --libs sdl3)
GLSLC ?= glslc

BUILD ?= build

MUSIC_CODECS ?= 1
ifneq ($(MUSIC_CODECS),0)
ifneq ($(MUSIC_CODECS),1)
$(error MUSIC_CODECS must be 0 or 1)
endif
endif
MUSIC_HAS_SNDFILE := 0
ifeq ($(MUSIC_CODECS),1)
MUSIC_FLAC_SRC := src/dr_flac_impl.c
ifeq ($(strip $(findstring emcc,$(CC))$(findstring mingw32,$(CC))$(findstring aarch64-none-elf,$(CC))$(findstring linux-android,$(CC))),)
MUSIC_SNDFILE ?= $(shell pkg-config --exists sndfile && echo 1 || echo 0)
ifeq ($(MUSIC_SNDFILE),1)
MUSIC_HAS_SNDFILE := 1
SNDFILE_CFLAGS ?= $(shell pkg-config --cflags sndfile)
SNDFILE_LIBS ?= $(shell pkg-config --libs sndfile)
MUSIC_DECODER_CFLAGS := $(SNDFILE_CFLAGS)
MUSIC_DECODER_LIBS := $(SNDFILE_LIBS)
endif
endif
endif
MUSIC_CPPFLAGS := -DSHIP_MUSIC_CODECS=$(MUSIC_CODECS) -DSHIP_MUSIC_SNDFILE=$(MUSIC_HAS_SNDFILE)
MUSIC_CONFIG := $(BUILD)/.music-config

.PHONY: force-music-config
$(MUSIC_CONFIG): force-music-config | $(BUILD)
	@printf '%s\n' '$(MUSIC_CPPFLAGS)' '$(MUSIC_DECODER_CFLAGS)' '$(MUSIC_DECODER_LIBS)' > $@.tmp
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@

# The window is a 64-bit SDL program; M runs as one of its threads. The
# semantic registry is shared: the window compares with it, E's guest
# extraction reads its field table. The window renders sound effects with
# M's SPU.
SHARED_SRCS  := src/log.c src/semantic_registry.c src/spu.c
WINDOW_SRCS  := src/main.c src/config.c src/host_input.c src/demo.c src/dev.c src/link_pipe.c src/semantic.c src/r/r_scene.c src/r/r_gpu.c src/r/r_profile.c src/r/r_world.c src/r/r_track.c src/r/r_models.c src/r/r_trace.c $(SHARED_SRCS)
WINDOW_SRCS += src/shot_png.c src/menu_ink.c src/menu_touch.c src/osd.c
ifneq ($(or $(findstring linux-android,$(CC)),$(findstring emcc,$(CC))),)
WINDOW_SRCS += src/touch_pad.c
endif
ifneq ($(findstring linux-android,$(CC)),)
WINDOW_SRCS += src/android/perf_hint.c
endif
WINDOW_OBJS  := $(WINDOW_SRCS:src/%.c=$(BUILD)/%.o)
WINDOW_OBJS += $(addprefix $(BUILD)/mr_,present.o models.o circuit.o sky.o raster.o)
include src/disc_import.mk

# Desktop relaunches can carry authorization to focus a Wayland window.
ifneq ($(filter %-linux-gnu %-linux-musl,$(shell $(CC) -dumpmachine 2>/dev/null)),)
WAYLAND_PROTOCOLS := $(shell pkg-config --variable=pkgdatadir wayland-protocols)
ACTIVATION_XML := $(WAYLAND_PROTOCOLS)/staging/xdg-activation/xdg-activation-v1.xml
ifneq ($(shell command -v wayland-scanner >/dev/null && pkg-config --exists wayland-client && \
    test -f "$(ACTIVATION_XML)" && echo yes),)
ACTIVATION_HEADER := $(BUILD)/xdg-activation-client.h
ACTIVATION_CODE := $(BUILD)/xdg-activation.c
WINDOW_OBJS += $(BUILD)/xdg-activation.o
ACTIVATION_LIBS := $(shell pkg-config --libs wayland-client)
$(BUILD)/main.o: CPPFLAGS += -DSHIP_WAYLAND_ACTIVATION -I$(BUILD) $(shell pkg-config --cflags wayland-client)
$(BUILD)/main.o: $(ACTIVATION_HEADER)
$(ACTIVATION_HEADER): $(ACTIVATION_XML) | $(BUILD)
	wayland-scanner client-header $< $@
$(ACTIVATION_CODE): $(ACTIVATION_XML) | $(BUILD)
	wayland-scanner private-code $< $@
$(BUILD)/xdg-activation.o: $(ACTIVATION_CODE)
	$(CC) $(CFLAGS) $(shell pkg-config --cflags wayland-client) -c -o $@ $<
endif
endif
# M links the window's copies; they keep M's overflow and aliasing rules.
$(SHARED_SRCS:src/%.c=$(BUILD)/%.o): CFLAGS += -fwrapv -fno-strict-aliasing

# UBSan links C test binaries against libubsan.so, which in turn needs the
# compiler's libstdc++.so.6. Some GCC installations keep that C++ runtime
# outside ld's default indirect-dependency search path, so add its directory.
# Darwin's ld64 does not accept -rpath-link and uses libc++ instead.
ifneq ($(shell uname -s),Darwin)
LIBSTDCXX := $(shell $(CC) -print-file-name=libstdc++.so.6)
ifneq ($(filter /%,$(LIBSTDCXX)),)
LDFLAGS += -Wl,-rpath-link,$(patsubst %/,%,$(dir $(LIBSTDCXX)))
endif
endif

# GNU ld groups archives to resolve cycles. ld64 has no group option, so give
# each archive repeated lazy passes instead of force-loading duplicate members.
ifeq ($(shell uname -s),Darwin)
GROUP_LIBS = $(1) $(1) $(1)
else
GROUP_LIBS = -Wl,--start-group $(1) -Wl,--end-group
endif

# PSY-Z belongs exclusively to M.
include src/psyz/build.mk

# Maintained sources build for M at native width. Imports are explicit staged
# tools, never normal prerequisites.
MODERN_HEAP_UNITS := heap_alloc_rear heap_alloc_front heap_init \
    heap_release_block heap_diagnostics
MODERN_HEAP_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_HEAP_UNITS)))
MODERN_HEAP_SUPPORT := src/modern/bios_libc.c src/modern/heap_state.c src/modern/data/movie_heap_and_front_end_strings.c
MODERN_HEAP_OBJS := $(addprefix $(BUILD)/modern/,$(addsuffix .o,$(MODERN_HEAP_UNITS))) \
    $(BUILD)/modern/bios_libc.o $(BUILD)/modern/heap_state.o $(BUILD)/modern/heap_data.o
MODERN_ABI_CFLAGS := -std=gnu11 -Wall -Wextra -Werror=pointer-to-int-cast -Werror=int-to-pointer-cast \
    -fwrapv -fno-strict-aliasing -D__psyz -DPSYZ_RAW_GPU -DPSYZ_RETAIL_LAYOUT -I$(PSYZ)/psyz/include
MODERN_CFLAGS := $(MODERN_ABI_CFLAGS) -Isrc/modern/game -Isrc/modern -Isrc/psyz

MODERN_LOADER_UNITS := model_loader file_loader file_size file_backend archive archive_open resource_complete resource_lzss
MODERN_LOADER_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_LOADER_UNITS))) \
    src/modern/display_dither.c
MODERN_FRAME_UNITS := frame_state frame_init frame_resize frame_claim frame_submit frame_upload frame_vblank frame_complete frame_enter frame_leave frame_wait frame_barrier frame_mask frame_reset frame_color frame_restore_draw frame_redraw
MODERN_FRAME_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_FRAME_UNITS)))
MODERN_TEXTURE_UNITS := texture_bank_quarters texture_bank_tiles texture_banks texture_indices hud_resources effect_textures texture_game texture_opaque texture_unpack texture_publish texture_publish_opaque texture_publish_alternate \
    $(MODERN_FRAME_UNITS) scene_record
MODERN_TEXTURE_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_TEXTURE_UNITS))) src/gte.c
MODERN_TEXT_RESOURCE_UNITS := language_normalize language_select font_resources
MODERN_TEXT_RESOURCE_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_TEXT_RESOURCE_UNITS)))
MODERN_CIRCUIT_UNITS := section_raise section_lower section_flatten section_next circuit_mirror_sections circuit_mirror_points circuit_mirror_faces circuit_clear_marks billboards_load billboards_insert circuit_nearest_section circuit_nearest_object circuit_number_routes circuit_points circuit_faces circuit_sections circuit_visibility circuit_triangle_source circuit_triangles circuit_overlap circuit_objects circuit_face_slots circuit_laps circuit_config_load circuit_routes
MODERN_CIRCUIT_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_CIRCUIT_UNITS)))
MODERN_SCENE_LOAD_UNITS := animation_assets event_data scene_models droid_load $(MODERN_TEXT_RESOURCE_UNITS)
MODERN_SCENE_LOAD_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_SCENE_LOAD_UNITS)))
include src/modern/model_instances.mk
MODERN_RECORD_UNITS := winding_swap3 winding_swap4 winding_swap_uv3 winding_swap_uv4 winding_swap_colours4 winding_swap_colours3 object_recolour matrix_copy
MODERN_RECORD_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_RECORD_UNITS)))
MODERN_RESOURCE_UNITS := scene_resources texture_upload $(MODERN_RECORD_UNITS) $(MODERN_CIRCUIT_UNITS) $(MODERN_SCENE_LOAD_UNITS) $(MODERN_TEXTURE_UNITS) $(MODERN_LOADER_UNITS)
MODERN_RESOURCE_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_RESOURCE_UNITS)))
MODERN_RESOURCE_OBJS := $(addprefix $(BUILD)/modern/graphics/,$(addsuffix .o,$(MODERN_RESOURCE_UNITS)))

MODERN_BILLBOARD_SRCS := src/modern/billboards_submit.c src/modern/billboards_advance.c
MODERN_BILLBOARD_OBJS := $(BUILD)/modern/graphics/billboards_submit.o $(BUILD)/modern/graphics/billboards_advance.o
MODERN_GRAPHICS_UNITS := grid_primitives text text_extended scene_submit scene_transform scene_transform_scale backdrop_setup transform_rotation
MODERN_GRAPHICS_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_GRAPHICS_UNITS)))
MODERN_GRAPHICS_HEADERS := src/modern/game/grid_primitive_set.h $(addprefix $(PSYZ)/psyz/include/,psyz/types.h libgpu.h libgte.h) src/modern/game/speed_class.h
MODERN_NATIVE_TRIG_SRCS := src/modern/data/rsin_quarter_wave_table.c
# text.c records link-menu glyphs into ship_frame_current (frame_state.c).
MODERN_GRAPHICS_SUPPORT := src/modern/graphics_state.c src/modern/scene_record.c src/modern/frame_state.c $(MODERN_NATIVE_TRIG_SRCS) src/gte.c
MODERN_GRAPHICS_OBJS := $(addprefix $(BUILD)/modern/graphics/,$(addsuffix .o,$(MODERN_GRAPHICS_UNITS))) \
    $(addprefix $(BUILD)/modern/graphics/,graphics_state.o scene_record.o frame_state.o rsin_quarter_wave_table.o)
MODERN_GRAPHICS_CFLAGS := $(MODERN_ABI_CFLAGS) -Isrc/modern/game -Isrc/modern -Iinclude -Isrc/psyz

RENDERER_TABLES := src/modern/data/view_camera_lookup_block.c src/modern/data/view_camera_index_block.c
RENDERER_CLIP := src/modern/renderer_clip.c
RENDERER_CORE := src/modern/renderer.c src/modern/model_renderer.c $(RENDERER_CLIP)
RENDERER_NATIVE_OBJS := $(BUILD)/modern/renderer/renderer.o $(BUILD)/modern/renderer/model_renderer.o $(BUILD)/modern/renderer/renderer_clip.o $(BUILD)/modern/renderer/gte.o
MATH_CORE := src/modern/gte_math.c
MATH_TABLE := src/modern/data/square_root_coefficients.c
MATH_CFLAGS := $(MODERN_ABI_CFLAGS) -Iinclude -Isrc/modern
MATH_NATIVE_OBJS := $(BUILD)/modern/math/gte_math.o $(BUILD)/modern/math/square_root_coefficients.o \
    $(BUILD)/modern/graphics/rsin_quarter_wave_table.o $(BUILD)/modern/renderer/gte.o

TEXT_CORE := src/modern/text.c
TEXT_HEADERS := src/modern/text.h src/modern/renderer.h src/modern/game/glyph.h src/modern/game/quad_texture.h src/modern/game/variable_records.h
TEXT_HEADERS += src/modern/scene_overlay.h src/modern/scene_record.h include/wipe/scene.h
TEXT_EXTENDED_CORE := src/modern/text_extended.c

$(BUILD)/modern/graphics/text.o $(BUILD)/modern/graphics/text_extended.o: $(TEXT_HEADERS)

$(BUILD)/modern/check-text: tests/modern_text.c $(TEXT_HEADERS) $(BUILD)/modern/graphics.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/graphics.a $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-text-sanitize: tests/modern_text.c $(TEXT_HEADERS) $(TEXT_CORE) $(TEXT_EXTENDED_CORE) src/modern/scene_record.c src/modern/frame_state.c src/gte.c $(MODERN_GRAPHICS_HEADERS) $(BUILD)/modern/psyz.a Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(TEXT_CORE) $(TEXT_EXTENDED_CORE) src/modern/scene_record.c src/modern/frame_state.c src/gte.c $(BUILD)/modern/psyz.a

check-modern-text: $(BUILD)/modern/check-text $(BUILD)/modern/check-text-sanitize
	$(BUILD)/modern/check-text $(BUILD)/modern/text-native.bin
	tools/check_capture.sh $(BUILD)/modern/text-native.bin text.bin
	$(BUILD)/modern/check-text-sanitize $(BUILD)/modern/text-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/text-sanitize.bin text.bin

all: $(BUILD)/modern/billboards.a $(BUILD)/modern/resources.a $(BUILD)/ship3out $(BUILD)/modern/heap.a $(BUILD)/modern/graphics.a $(BUILD)/modern/renderer.a $(BUILD)/modern/math.a $(BUILD)/modern/events.o $(BUILD)/modern/event_data.o

# Keep editor commands synchronized with the real ABI/SDK/overlay recipes.
# The dry-run collector must not recursively collect itself.
ifneq ($(GENERATING_COMPDB),1)
all: compdb
endif
compdb: | $(BUILD)
	python3 tools/compile_commands.py --compiler '$(CC)'

.PHONY: diffs
# Diff the last comparison's captures in the user screenshots directory. Needs Pillow.
diffs:
	python3 tools/desync_diff.py

.PHONY: compdb

$(BUILD)/modern/events.o: src/modern/events.c src/modern/events.h src/modern/event_data.h \
    src/modern/event_core.h src/modern/event_orient.h src/modern/event_translate.h \
    src/modern/event_retarget.h src/modern/event_reroute.h src/modern/sound_effects.h \
    src/modern/sound_state.h src/modern/sound_spatial.h src/modern/texture_store.h src/modern/asset.h Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/events.a: $(BUILD)/modern/events.o $(BUILD)/modern/event_data.o
	rm -f $@
	$(AR) rcs $@ $^

all: $(BUILD)/modern/events.a

$(BUILD)/modern/event_data.o: src/modern/event_data.h

$(BUILD)/modern/events.o: src/modern/game/event_script.h src/modern/game/object_header.h src/modern/game/variable_records.h src/modern/game/transform_object.h

$(BUILD)/modern/math/gte_math.o: $(MATH_CORE) src/modern/gte_math.h include/wipe/gte.h Makefile | $(BUILD)/modern/math
	$(CC) $(MATH_CFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD)/modern/math/square_root_coefficients.o: $(MATH_TABLE) Makefile | $(BUILD)/modern/math
	$(CC) $(MATH_CFLAGS) -Isrc/modern/game $(CFLAGS) -c -o $@ $<

$(BUILD)/modern/math.a: $(MATH_NATIVE_OBJS)
	$(AR) rcs $@ $^

$(BUILD)/modern/check-math: tests/modern_math.c src/modern/gte_math.h $(BUILD)/modern/math.a Makefile
	$(CC) $(MATH_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/math.a

$(BUILD)/modern/check-math-sanitize: tests/modern_math.c src/modern/gte_math.h $(MATH_CORE) $(MATH_TABLE) src/modern/data/rsin_quarter_wave_table.c src/gte.c Makefile | $(BUILD)/modern
	$(CC) $(MATH_CFLAGS) -Isrc/modern/game $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(MATH_CORE) $(MATH_TABLE) src/modern/data/rsin_quarter_wave_table.c src/gte.c

check-modern-math: $(BUILD)/modern/check-math $(BUILD)/modern/check-math-sanitize
	$(BUILD)/modern/check-math $(BUILD)/modern/math-native.bin
	tools/check_capture.sh $(BUILD)/modern/math-native.bin math.bin
	$(BUILD)/modern/check-math-sanitize $(BUILD)/modern/math-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/math-sanitize.bin math.bin

$(BUILD)/modern/renderer/renderer.o: src/modern/renderer.c src/modern/renderer.h $(MODERN_GRAPHICS_HEADERS) Makefile | $(BUILD)/modern/renderer
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD)/modern/renderer/renderer_clip.o: $(RENDERER_CLIP) src/modern/renderer.h $(MODERN_GRAPHICS_HEADERS) Makefile | $(BUILD)/modern/renderer
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -c -o $@ $<

# The GTE runs for every vertex the renderer transforms, lights or clips;
# -O3 suits its small integer stages. The rest of the game stays at -O2.
$(BUILD)/modern/renderer/gte.o: src/gte.c include/wipe/gte.h Makefile | $(BUILD)/modern/renderer
	$(CC) $(WARN) $(CPPFLAGS) -fwrapv $(CFLAGS) -O3 -c -o $@ $<

$(BUILD)/modern/renderer/model_renderer.o: src/modern/model_renderer.c src/modern/renderer.h src/modern/billboard_shape.h include/wipe/scene.h $(MODERN_GRAPHICS_HEADERS) Makefile | $(BUILD)/modern/renderer
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD)/modern/renderer.a: $(RENDERER_NATIVE_OBJS)
	$(AR) rcs $@ $^

$(BUILD)/modern/check-renderer: tests/modern_renderer.c src/modern/renderer.h $(RENDERER_TABLES) $(MODERN_GRAPHICS_HEADERS) $(BUILD)/modern/renderer.a $(BUILD)/modern/graphics.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(RENDERER_TABLES) $(BUILD)/modern/renderer.a $(BUILD)/modern/graphics.a $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-renderer-sanitize: tests/modern_renderer.c src/modern/renderer.h src/modern/billboard_shape.h include/wipe/scene.h $(RENDERER_CORE) $(RENDERER_TABLES) $(MODERN_GRAPHICS_HEADERS) src/gte.c src/gpu.c $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(RENDERER_CORE) $(RENDERER_TABLES) src/gte.c src/gpu.c $(BUILD)/modern/psyz.a

check-modern-renderer: $(BUILD)/modern/check-renderer $(BUILD)/modern/check-renderer-sanitize
	$(BUILD)/modern/check-renderer $(BUILD)/modern/renderer-native.bin
	tools/check_capture.sh $(BUILD)/modern/renderer-native.bin renderer.bin
	$(BUILD)/modern/check-renderer-sanitize $(BUILD)/modern/renderer-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/renderer-sanitize.bin renderer.bin

$(BUILD)/modern/billboards.a: $(MODERN_BILLBOARD_OBJS)
	$(AR) rcs $@ $^

$(MODERN_BILLBOARD_OBJS): $(BUILD)/modern/graphics/%.o: src/modern/%.c src/modern/billboards.h src/modern/billboard_shape.h src/modern/scene_effect.h src/modern/scene_record.h include/wipe/scene.h Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(addprefix $(BUILD)/modern/graphics/,file_loader.o file_size.o file_backend.o archive.o model_loader.o): src/modern/file_io.h src/modern/files.h


MODERN_GAME_UNITS := gpu_packet_primitives track_path ship_appearance route_marker_build event_clock droid_steer ship_view_proximity face_glow_pulse challenge_start pause_blocked weapon_record_bursts ship_grid_place ship_grid_boost ship_race_construct ship_grid_restart recording_grid_restore recording_restart recording_save progression_awards challenge_reset race_progress_reset view_allocate racers_allocate racer_restart screen_dim screen_fade view_position weapon_callbacks weapon_notifies weapon_idle weapon_idle_launch homing_launch drain_draw homing_steer homing_update wave_spray gate_grid effect_square_points effect_oriented_points effect_glow_box effect_glow_sample effect_expanding_burst effect_spawn_emit effect_spawn_step effect_spawns lock_on_project lock_on_targets transform_camera_rotation byte_swap16 words6_set racer_button_held mode_alternate_set menu_value_set sound_pair_set racer_input_edges racer_mark_active racer_idle_elapsed racer_clear_pressed random_signed bird_record_reset bird_record_reset_disabled random_wide_peek text_map_symbols text_parse_number cd_frame_location record_size byte_swap32 byte_reverse4 effect_copy_xy4 effect_copy_xyz4 matrix_set_translation code_flags_set track_alternate challenge_class challenge_track racer_primary racer_secondary racer_feedback_configure random_next pickup_draw ship_airbrakes ship_start_countdown vector_zero ship_ai_setup ship_ai_hover light_back_color light_color_identity light_matrix_identity scalar_abs random_peek random_offset_peek ship_face_offsets ship_face_edge_forward ship_face_edge_reverse ship_wander_edge ship_avoidance ship_neighbor_forward ship_neighbor_active ship_boost_speed vector_magnitude inverse_angle angle_fold vector_copy ship_models_intersect vector_dot vector_cross vector_delta ship_surface_push weapon_plane_projection ship_active_order racer_reset_flags racers_disabled triangle_angle signed_shift racer_type_zero_mode_zero racer_feedback_reset racer_feedback_request racer_feedback_effect ship_wall_soft racer_type_zero racer_type_zero_mode_one ship_section_nearest ship_section_containing ship_orientation vector_angle race_place race_timing race_points race_records control_map_defaults control_latch control_decode control_hold recording_play recording_play_remote recording_begin control_frame ship_neighbor model_vertex_transform quad_angle face_contains progression_unlock progression_track material_animate frame_state frame_enter frame_leave frame_mask frame_init frame_submit frame_complete frame_vblank frame_claim frame_upload frame_barrier frame_reset frame_resize frame_color frame_restore_draw frame_wait controller_take controller_pad controller_record controller_clock controller_delay controller_publish controller_calibrate text_string text_string_width text_character text_signed text_race_time effect_spawn_init effect_lock_on hud_layout text_number hud_border hud_pulse hud_energy hud_icon_frame hud_icon hud_plate hud_split_border hud_corners_load hud_corners_mirror hud_corners_flip hud_corners_rotate hud_corners_rotate_back hud_route_icon hud_rival_arrow hud_bar_frames hud_race_timer hud_lap_times hud_pickup hud_standing text_extended_string text_extended_integer text_extended_time text_extended_button hud_draw race_result_finish race_result standings_sort standings_list standings_round standings_championship challenge_track_order challenge_craft_order challenge_next_slot challenge_encode records_screen next_course challenge_summary challenge_report pickup_weights pickup_roll pickup_roll_ai weapons_reset track_weapons_reset weapon_type_flag effect_particle_burst kill_credit effect_near_section effect_plane_distance effect_normalize effect_surface_glow effect_shadow_init effect_shadows effect_weather text_semi effect_texture_rect effect_screen_sprite effect_screen_shade effect_flat_quad effect_flat_triangle effect_flat_line effect_debris_init effect_particle_init effect_event_init effect_event_spawn effect_particle_rebuild effect_particle_spawn effect_particle_reset effect_particle_update effect_event_update effect_particle_sequence effect_walk_section effect_hull effect_particles effect_events effect_random effect_rotation effect_debris_update effect_trails effect_debris effect_drawmode effect_backdrop_quads effect_backdrop effect_flare effect_screen_fan effect_axis_fan effect_trail_points effect_gouraud_quad effect_ship_trail effect_texture_quad effect_marker effect_normal effect_face_basis game_camera_matrix game_camera_direction game_visibility game_models record_model_draw record_model_pitch_draw record_model_first_draw gate_hazard_draw racer_clone_stamp_draw racer_clone_animate_draw route_marker_draw route_markers_draw bird_reset bird_turn bird_grid_place bird_choose_target bird_drift bird_signal bird_mode_step bird_steer bird_frame bird_draw bird_place bird_regroup bird_gull_model bird_bbird_model bird_layout bird_gulls bird_bbirds bird_restart bird_init bird_proximity bird_wake bird_update bird_project game_world display_dither display_init racer_projection game_projection camera_tracking_reset camera_start racers_reset racers_init hud_points_init hud_point hud_flash recording_buttons recording_buttons_apply recording_read_buttons recording_read_remote_buttons recording_write_1b recording_write_1a recording_write_19 recording_read_1b recording_read_remote_1b recording_read_1a recording_read_remote_1a recording_read_19 recording_read_remote_19 recording_write track_return
MODERN_GAME_UNITS += racer_rumble_step matrix_euler effect_track_glow
MODERN_GAME_TABLES := inverse_cosine_angles view_camera_lookup_block view_camera_index_block hud_layout_modes race_hud_labels_and_tables pickup_type_labels check_sound_name format_round_names challenge_result_strings medal_labels challenge_increment_profiles challenge_time_limits cheat_activation_messages ship_class_red ship_class_green ship_class_blue weapon_damage_table speed_increments class_effect_multipliers
MODERN_GAME_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_GAME_UNITS))) \
    $(addprefix src/modern/data/,$(addsuffix .c,$(MODERN_GAME_TABLES)))
MODERN_GAME_OBJS := $(addprefix $(BUILD)/modern/game/,$(addsuffix .o,$(MODERN_GAME_UNITS))) \
    $(addprefix $(BUILD)/modern/game/data/,$(addsuffix .o,$(MODERN_GAME_TABLES)))
$(addprefix $(BUILD)/modern/game/,$(addsuffix .o,$(MODERN_GAME_UNITS))): $(BUILD)/modern/game/%.o: src/modern/%.c Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(addprefix $(BUILD)/modern/game/data/,$(addsuffix .o,$(MODERN_GAME_TABLES))): $(BUILD)/modern/game/data/%.o: src/modern/data/%.c Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(BUILD)/modern/game.a: $(MODERN_GAME_OBJS)
	rm -f $@
	$(AR) rcs $@ $^
all: $(BUILD)/modern/game.a
-include $(MODERN_GAME_OBJS:.o=.d)

$(BUILD)/modern/resources.a: $(MODERN_RESOURCE_OBJS) $(BUILD)/modern/renderer/gte.o
	rm -f $@
	$(AR) rcs $@ $^

$(filter $(BUILD)/modern/graphics/%,$(MODERN_RESOURCE_OBJS)): $(BUILD)/modern/graphics/%.o: src/modern/%.c src/modern/resources.h src/modern/heap.h src/modern/graphics.h $(MODERN_GRAPHICS_HEADERS) Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(addprefix $(BUILD)/modern/graphics/,$(addsuffix .o,$(MODERN_GRAPHICS_UNITS))): $(BUILD)/modern/graphics/%.o: src/modern/%.c src/modern/scene_submit.h $(MODERN_GRAPHICS_HEADERS) src/modern/gpu_packets.h src/modern/graphics.h Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(addprefix $(BUILD)/modern/graphics/,scene_record.o scene_submit.o circuit_triangles.o section_raise.o section_lower.o section_flatten.o): src/modern/scene_record.h include/wipe/scene.h

$(BUILD)/modern/graphics/graphics_state.o: $(BUILD)/modern/graphics/%.o: src/modern/%.c $(MODERN_GRAPHICS_HEADERS) src/modern/gpu_packets.h src/modern/graphics.h Makefile | $(BUILD)/modern/graphics
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
-include $(MODERN_BILLBOARD_OBJS:.o=.d) $(MODERN_RESOURCE_OBJS:.o=.d) $(MODERN_GRAPHICS_OBJS:.o=.d)

$(BUILD)/modern/graphics/rsin_quarter_wave_table.o: src/modern/data/rsin_quarter_wave_table.c Makefile | $(BUILD)/modern/graphics
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD)/modern/graphics.a: $(MODERN_GRAPHICS_OBJS) $(BUILD)/modern/renderer/gte.o
	rm -f $@
	$(AR) rcs $@ $^

$(BUILD)/modern/check-graphics: tests/modern_graphics.c $(MODERN_GRAPHICS_HEADERS) src/modern/graphics.h $(BUILD)/modern/graphics.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -o $@ $< $(BUILD)/modern/graphics.a $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-graphics-sanitize: tests/modern_graphics.c $(MODERN_GRAPHICS_SRCS) $(MODERN_GRAPHICS_SUPPORT) $(MODERN_GRAPHICS_HEADERS) src/modern/gpu_packets.h src/modern/graphics.h $(BUILD)/modern/psyz.a Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -o $@ $< $(MODERN_GRAPHICS_SRCS) $(MODERN_GRAPHICS_SUPPORT) $(BUILD)/modern/psyz.a

check-modern-graphics: $(BUILD)/modern/check-graphics $(BUILD)/modern/check-graphics-sanitize
	$(BUILD)/modern/check-graphics $(BUILD)/modern/graphics-native.bin
	$(BUILD)/modern/check-graphics-sanitize $(BUILD)/modern/graphics-sanitize.bin
	cmp $(BUILD)/modern/graphics-native.bin $(BUILD)/modern/graphics-sanitize.bin

$(BUILD)/modern/%.o: src/modern/%.c src/modern/game/heap_blk.h $(PSYZ)/psyz/include/psyz/types.h Makefile | $(BUILD)/modern
	$(CC) $(MODERN_CFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD)/modern/heap_state.o: src/modern/heap_state.c src/modern/heap.h src/modern/game/heap_blk.h Makefile | $(BUILD)/modern
	$(CC) $(MODERN_CFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD)/modern/heap_data.o: src/modern/data/movie_heap_and_front_end_strings.c $(PSYZ)/psyz/include/psyz/types.h Makefile | $(BUILD)/modern
	$(CC) $(MODERN_CFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD)/modern/heap.a: $(MODERN_HEAP_OBJS)
	$(AR) rcs $@ $^

$(BUILD)/modern/check-heap: tests/modern_heap.c src/modern/heap.h src/modern/game/heap_blk.h $(BUILD)/modern/heap.a Makefile | $(BUILD)/modern
	$(CC) $(MODERN_CFLAGS) $(CFLAGS) $(LDFLAGS) -Isrc/modern -o $@ $< $(BUILD)/modern/heap.a

$(BUILD)/modern/check-heap-lifecycle: tests/modern_heap_lifecycle.c src/modern/heap.h src/modern/game/heap_blk.h $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a Makefile | $(BUILD)/modern
	$(CC) $(MODERN_CFLAGS) $(CFLAGS) $(LDFLAGS) -Isrc/modern -o $@ $< $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-heap-sanitize: tests/modern_heap.c src/modern/heap.h src/modern/game/heap_blk.h $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a Makefile | $(BUILD)/modern
	$(CC) $(MODERN_CFLAGS) $(CFLAGS) $(LDFLAGS) -Isrc/modern -O1 -fsanitize=address,undefined \
	    -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-heap-lifecycle-sanitize: tests/modern_heap_lifecycle.c src/modern/heap.h src/modern/game/heap_blk.h $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a Makefile | $(BUILD)/modern
	$(CC) $(MODERN_CFLAGS) $(CFLAGS) $(LDFLAGS) -Isrc/modern -O1 -fsanitize=address,undefined \
	    -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a

check-modern-checks: $(BUILD)/modern/check-heap $(BUILD)/modern/check-heap-sanitize \
    $(BUILD)/modern/check-heap-lifecycle $(BUILD)/modern/check-heap-lifecycle-sanitize check-modern-graphics check-modern-renderer check-modern-math check-modern-text
	$(BUILD)/modern/check-heap
	$(BUILD)/modern/check-heap-sanitize
	$(BUILD)/modern/check-heap-lifecycle
	$(BUILD)/modern/check-heap-lifecycle-sanitize

# check-modern-checks collects every check; this wrapper names the checks
# skipped for missing retail assets last, even when other checks failed.
check-modern:
	@rm -rf $(SKIPPED_CHECKS); status=0; $(MAKE) --no-print-directory check-modern-checks || status=$$?; \
	if ls $(SKIPPED_CHECKS)/* >/dev/null 2>&1; then \
	    echo "warning: skipped for missing retail assets: $$(cd $(SKIPPED_CHECKS) && echo *)" >&2; fi; \
	exit $$status

$(BUILD)/check-log: tests/log.c src/log.c include/wipe/log.h Makefile
	@mkdir -p $(dir $@)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^)

check-log: $(BUILD)/check-log tests/log.py
	python3 tests/log.py $(BUILD)/check-log
check-modern-checks: check-log
.PHONY: check-log

# Check guest registry coverage and the semantic comparator.
# The catalogue is generated from the registry and must be current.
SEMANTIC_HEADERS := include/wipe/semantic.h include/wipe/semantic_fields.h include/wipe/semantic_pools.h include/wipe/semantic_guest.h
$(BUILD)/modern/check-semantic: tests/semantic.c src/semantic.c src/semantic_registry.c src/log.c src/spu.c include/wipe/log.h $(SEMANTIC_HEADERS) Makefile | $(BUILD)/modern
	$(CC) $(WARN) -Iinclude -Ithird_party $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^)

semantic-catalogue: $(BUILD)/modern/check-semantic
	$< --catalogue > docs/semantic-registry.md
	python3 tools/semantic_inventory.py --existing docs/semantic-state-inventory.md --layout $< --output docs/semantic-state-inventory.md
	$(MAKE) semantic-html

# HTML consumes the checked-in generated Markdown; no decomp checkout or C
# toolchain is needed when only browsing the existing catalogue.
semantic-html: tools/semantic_html.py tools/semantic_html.html docs/semantic-registry.md docs/semantic-state-inventory.md
	python3 tools/semantic_html.py --output $(BUILD)/semantic-catalogue.html

check-semantic-html: tests/semantic_html.py tools/semantic_html.py tools/semantic_html.html tools/semantic_inventory.py
	python3 tests/semantic_html.py

$(BUILD)/modern/check-semantic-guest: tests/semantic_guest.c src/semantic_guest.c src/semantic_registry.c $(SEMANTIC_HEADERS) Makefile | $(BUILD)/modern
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^)

check-semantic: $(BUILD)/modern/check-semantic $(BUILD)/modern/check-semantic-guest check-semantic-html
	$(BUILD)/modern/check-semantic
	$(BUILD)/modern/check-semantic-guest
	$(BUILD)/modern/check-semantic --catalogue | cmp - docs/semantic-registry.md || { echo "docs/semantic-registry.md is stale: make semantic-catalogue"; exit 1; }
	python3 tools/semantic_inventory.py --existing docs/semantic-state-inventory.md --layout $(BUILD)/modern/check-semantic --check docs/semantic-state-inventory.md
check-modern-checks: check-semantic
.PHONY: check-semantic check-semantic-html semantic-catalogue semantic-html

# Resource entrypoints run in M with real heap/GPU dependencies.

$(BUILD)/modern/check-scene-resources: tests/modern_scene_resources.c src/modern/resources.h $(BUILD)/modern/resources.a $(BUILD)/modern/heap.a $(BUILD)/modern/graphics.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -o $@ $< $(BUILD)/modern/resources.a $(BUILD)/modern/heap.a $(BUILD)/modern/graphics.a $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-scene-resources-sanitize: tests/modern_scene_resources.c src/modern/resources.h src/modern/scene_resources.c src/modern/texture_upload.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(MODERN_GRAPHICS_SRCS) $(MODERN_GRAPHICS_SUPPORT) $(MODERN_FRAME_SRCS) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -o $@ $< $(sort src/modern/scene_resources.c src/modern/texture_upload.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(MODERN_GRAPHICS_SRCS) $(MODERN_GRAPHICS_SUPPORT) $(MODERN_FRAME_SRCS)) $(BUILD)/modern/psyz.a

check-modern-scene-resources: $(BUILD)/modern/check-scene-resources-sanitize $(BUILD)/modern/check-scene-resources
	$(BUILD)/modern/check-scene-resources $(BUILD)/modern/scene-resources-native.bin
	tools/check_capture.sh $(BUILD)/modern/scene-resources-native.bin scene-resources.bin
	$(BUILD)/modern/check-scene-resources-sanitize $(BUILD)/modern/scene-resources-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/scene-resources-sanitize.bin scene-resources.bin

check-modern-checks: check-modern-scene-resources
.PHONY: check-modern-scene-resources


$(BUILD)/modern/check-scene-submit: tests/modern_scene_submit.c src/modern/scene_submit.h $(BUILD)/modern/graphics.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0_list -o $@ $< $(BUILD)/modern/graphics.a $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-scene-submit-sanitize: tests/modern_scene_submit.c src/modern/scene_submit.h $(MODERN_GRAPHICS_SRCS) $(MODERN_GRAPHICS_SUPPORT) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0_list -o $@ $< $(MODERN_GRAPHICS_SRCS) $(MODERN_GRAPHICS_SUPPORT) $(BUILD)/modern/psyz.a

check-modern-scene-submit: $(BUILD)/modern/check-scene-submit-sanitize $(BUILD)/modern/check-scene-submit
	$(BUILD)/modern/check-scene-submit $(BUILD)/modern/scene-submit-native.bin
	tools/check_capture.sh $(BUILD)/modern/scene-submit-native.bin scene-submit.bin
	$(BUILD)/modern/check-scene-submit-sanitize $(BUILD)/modern/scene-submit-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/scene-submit-sanitize.bin scene-submit.bin


$(BUILD)/modern/check-billboards: tests/modern_billboards.c src/modern/billboards.h $(BUILD)/modern/billboards.a $(BUILD)/modern/renderer.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -o $@ $< $(BUILD)/modern/billboards.a $(BUILD)/modern/renderer.a $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-billboards-sanitize: tests/modern_billboards.c src/modern/billboards.h $(MODERN_BILLBOARD_SRCS) $(RENDERER_CORE) src/gte.c $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -o $@ $< $(MODERN_BILLBOARD_SRCS) $(RENDERER_CORE) src/gte.c $(BUILD)/modern/psyz.a

check-modern-billboards: $(BUILD)/modern/check-billboards-sanitize $(BUILD)/modern/check-billboards
	$(BUILD)/modern/check-billboards $(BUILD)/modern/billboards-native.bin
	tools/check_capture.sh $(BUILD)/modern/billboards-native.bin billboards.bin
	$(BUILD)/modern/check-billboards-sanitize $(BUILD)/modern/billboards-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/billboards-sanitize.bin billboards.bin


$(BUILD)/modern/check-files: tests/modern_files.c src/modern/file_io.h src/modern/files.h $(BUILD)/modern/resources.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/resources.a

$(BUILD)/modern/check-files-sanitize: tests/modern_files.c src/modern/file_io.h src/modern/files.h src/modern/file_loader.c src/modern/file_size.c src/modern/file_backend.c Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< src/modern/file_loader.c src/modern/file_size.c src/modern/file_backend.c

check-modern-files: $(BUILD)/modern/check-files-sanitize $(BUILD)/modern/check-files
	$(BUILD)/modern/check-files $(BUILD)/modern/files-native.bin
	tools/check_capture.sh $(BUILD)/modern/files-native.bin files.bin
	$(BUILD)/modern/check-files-sanitize $(BUILD)/modern/files-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/files-sanitize.bin files.bin


$(BUILD)/modern/check-scene-models: tests/modern_scene_models.c $(BUILD)/modern/resources.a $(BUILD)/modern/graphics.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -o $@ $< $(BUILD)/modern/resources.a $(BUILD)/modern/graphics.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

$(BUILD)/modern/check-scene-models-sanitize: tests/modern_scene_models.c $(MODERN_SCENE_LOAD_SRCS) $(MODERN_RECORD_SRCS) $(MODERN_TEXTURE_SRCS) src/modern/texture_upload.c src/modern/graphics_state.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -o $@ $< $(MODERN_SCENE_LOAD_SRCS) $(MODERN_RECORD_SRCS) $(MODERN_TEXTURE_SRCS) src/modern/texture_upload.c src/modern/graphics_state.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

# Native M scene-owner adapters. A component gate, not a game M.
check-modern-scene-models: $(BUILD)/modern/check-scene-models $(BUILD)/modern/check-scene-models-sanitize
	$(call RUN_CAPTURE,$(BUILD)/modern/check-scene-models,$(BUILD)/modern/scene-models-native.bin,scene-models.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-scene-models-sanitize,$(BUILD)/modern/scene-models-sanitize.bin,scene-models.bin)
check-modern-checks: check-modern-scene-models
.PHONY: check-modern-scene-models

GAME_TEST_LIBS := $(addprefix $(BUILD)/modern/,game.a model-instances.a resources.a renderer.a graphics.a heap.a math.a psyz.a)
GAME_FIXTURE_LIBS := $(addprefix $(BUILD)/modern/,sound-game.a sound-state.a effect-construction.a spu-voice.a)
GAME_SANITIZE_SRCS := src/modern/text.c $(TEXT_EXTENDED_CORE) $(MATH_CORE) $(MATH_TABLE) $(MODERN_GAME_SRCS) $(MODERN_RESOURCE_SRCS) $(RENDERER_CORE) \
    src/modern/scene_transform.c src/modern/scene_transform_scale.c src/modern/grid_primitives.c src/modern/backdrop_setup.c src/modern/model_shade_pulse.c src/modern/model_texture_stamp.c $(MODERN_NATIVE_TRIG_SRCS) src/gte.c src/modern/graphics_state.c $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT)
# Sanitizer tests compile all component sources directly (rather than archive
# members). A source shared by two component groups must be linked just once.
GAME_SANITIZE_SRCS := $(sort $(GAME_SANITIZE_SRCS))
$(BUILD)/modern/check-racer-construction: tests/modern_racer_construction.c $(GAME_TEST_LIBS) Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(GAME_TEST_LIBS) -Wl,--end-group $(TEST_ASSETS_LINK)
RACER_SANITIZE_LIBS := $(GAME_FIXTURE_LIBS) $(BUILD)/modern/model-instances.a $(BUILD)/modern/psyz.a
$(BUILD)/modern/check-racer-construction-sanitize: tests/modern_racer_construction.c $(GAME_SANITIZE_SRCS) $(RACER_SANITIZE_LIBS) src/spu.c Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(GAME_SANITIZE_SRCS) src/spu.c $(call GROUP_LIBS,$(RACER_SANITIZE_LIBS)) $(TEST_ASSETS_LINK) -lm
check-modern-racer-construction: $(BUILD)/modern/check-racer-construction $(BUILD)/modern/check-racer-construction-sanitize
	$(call RUN_CAPTURE,$(BUILD)/modern/check-racer-construction,$(BUILD)/modern/racer-construction-native.bin,racer-construction.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-racer-construction-sanitize,$(BUILD)/modern/racer-construction-sanitize.bin,racer-construction.bin)
check-modern-checks: check-modern-racer-construction
.PHONY: check-modern-racer-construction

$(BUILD)/modern/check-ship-construction: tests/modern_ship_construction.c src/modern/ship_construction.h src/modern/recording_restart.h $(GAME_TEST_LIBS) Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(GAME_TEST_LIBS) -Wl,--end-group $(TEST_ASSETS_LINK)
$(BUILD)/modern/check-ship-construction-sanitize: tests/modern_ship_construction.c src/modern/ship_construction.h src/modern/recording_restart.h $(GAME_SANITIZE_SRCS) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(GAME_SANITIZE_SRCS) $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)
check-modern-ship-construction: $(BUILD)/modern/check-ship-construction $(BUILD)/modern/check-ship-construction-sanitize
	$(call RUN_CAPTURE,$(BUILD)/modern/check-ship-construction,$(BUILD)/modern/ship-construction-native.bin,ship-construction.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-ship-construction-sanitize,$(BUILD)/modern/ship-construction-sanitize.bin,ship-construction.bin)
check-modern-checks: check-modern-ship-construction
.PHONY: check-modern-ship-construction

SHIP_PHYSICS_LIBS := $(GAME_TEST_LIBS) $(GAME_FIXTURE_LIBS) $(BUILD)/modern/sound-reverb.a $(BUILD)/modern/camera.a
$(BUILD)/modern/check-ship-physics: tests/modern_ship_physics.c $(SHIP_PHYSICS_LIBS) src/spu.c Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< src/spu.c $(call GROUP_LIBS,$(SHIP_PHYSICS_LIBS)) -lm

.PHONY: check-ship-collisions
check-ship-collisions: $(BUILD)/modern/check-ship-physics $(BUILD)/modern/check-ship-collisions
	$(BUILD)/modern/check-ship-physics
	$(BUILD)/modern/check-ship-collisions
check-modern-checks: check-ship-collisions

RACE_RESOURCE_LIBS := $(GAME_TEST_LIBS) $(BUILD)/modern/billboards.a
$(BUILD)/modern/check-race-resources: tests/modern_race_resources.c $(RACE_RESOURCE_LIBS) Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -o $@ $< -Wl,--start-group $(RACE_RESOURCE_LIBS) -Wl,--end-group $(TEST_ASSETS_LINK) -lm
RACE_RESOURCE_SANITIZE_SRCS := $(sort $(GAME_SANITIZE_SRCS) $(MODERN_BILLBOARD_SRCS) src/modern/scene_submit.c src/modern/transform_rotation.c)
RACE_RESOURCE_SANITIZE_LIBS := $(GAME_FIXTURE_LIBS) $(BUILD)/modern/model-instances.a $(BUILD)/modern/psyz.a
$(BUILD)/modern/check-race-resources-sanitize: tests/modern_race_resources.c $(RACE_RESOURCE_SANITIZE_SRCS) $(RACE_RESOURCE_SANITIZE_LIBS) src/spu.c Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -o $@ $< $(RACE_RESOURCE_SANITIZE_SRCS) src/spu.c $(call GROUP_LIBS,$(RACE_RESOURCE_SANITIZE_LIBS)) $(TEST_ASSETS_LINK) -lm
check-modern-race-resources: $(BUILD)/modern/check-race-resources $(BUILD)/modern/check-race-resources-sanitize
	$(call RUN_ASSET_CHECK,$(BUILD)/modern/check-race-resources $(BUILD)/modern/race-resources.bin)
	$(call RUN_ASSET_CHECK,$(BUILD)/modern/check-race-resources-sanitize $(BUILD)/modern/race-resources-sanitize.bin,cmp $(BUILD)/modern/race-resources.bin $(BUILD)/modern/race-resources-sanitize.bin)
check-modern-checks: check-modern-race-resources
.PHONY: check-modern-race-resources

$(BUILD)/modern/check-effects: tests/modern_effects.c $(GAME_TEST_LIBS) Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -o $@ $< -Wl,--start-group $(GAME_TEST_LIBS) -Wl,--end-group -lm
$(BUILD)/modern/check-effects-sanitize: tests/modern_effects.c $(GAME_SANITIZE_SRCS) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -o $@ $< $(GAME_SANITIZE_SRCS) $(BUILD)/modern/psyz.a -lm
check-modern-effects: $(BUILD)/modern/check-effects-sanitize $(BUILD)/modern/check-effects
	$(BUILD)/modern/check-effects $(BUILD)/modern/effects-native.bin
	tools/check_capture.sh $(BUILD)/modern/effects-native.bin effects.bin
	$(BUILD)/modern/check-effects-sanitize $(BUILD)/modern/effects-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/effects-sanitize.bin effects.bin
check-modern-checks: check-modern-effects
.PHONY: check-modern-effects

$(BUILD)/modern/check-effect-lifecycle: tests/modern_effect_lifecycle.c src/modern/effects.h src/modern/race_rules.h src/modern/game/particle_pool.h $(GAME_TEST_LIBS) Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(GAME_TEST_LIBS) -Wl,--end-group
$(BUILD)/modern/check-effect-lifecycle-sanitize: tests/modern_effect_lifecycle.c src/modern/effects.h src/modern/race_rules.h src/modern/game/particle_pool.h $(GAME_SANITIZE_SRCS) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(GAME_SANITIZE_SRCS) $(BUILD)/modern/psyz.a
check-modern-effect-lifecycle: $(BUILD)/modern/check-effect-lifecycle $(BUILD)/modern/check-effect-lifecycle-sanitize
	$(BUILD)/modern/check-effect-lifecycle $(BUILD)/modern/effect-lifecycle-native.bin
	tools/check_capture.sh $(BUILD)/modern/effect-lifecycle-native.bin effect-lifecycle.bin
	$(BUILD)/modern/check-effect-lifecycle-sanitize $(BUILD)/modern/effect-lifecycle-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/effect-lifecycle-sanitize.bin effect-lifecycle.bin
check-modern-checks: check-modern-effect-lifecycle
.PHONY: check-modern-effect-lifecycle


# Checks find retail disc files through tests/test_assets.h. Exit 77 means the
# executable lacked a disc asset: it warned and ran what it could, its capture
# is never compared, and check-modern names the skipped checks last.
# RUN_ASSET_CHECK: $(1) command, $(2) run after a complete run.
# RUN_CAPTURE: $(1) executable, $(2) capture, $(3) recorded name, $(4) mode.
SKIPPED_CHECKS := $(BUILD)/skipped-checks
TEST_ASSETS_LINK := $(BUILD)/config.o $(SDL_LIBS)
RUN_ASSET_CHECK = status=0; SHIP_TEST_CAPTURE=1 $(1) || status=$$?; case $$status in \
    0) rm -f $(SKIPPED_CHECKS)/$@; $(or $(2),:);; \
    77) mkdir -p $(SKIPPED_CHECKS); touch $(SKIPPED_CHECKS)/$@;; *) exit $$status;; esac
RUN_CAPTURE = $(call RUN_ASSET_CHECK,$(1) $(2) $(4),tools/check_capture.sh $(2) $(3))
$(addprefix $(BUILD)/modern/check-,$(foreach t,archive circuit models text-resources race-assets race-resources \
    racer-construction scene-models ship-construction texture-store mdec vlc nfe-state game loading-screen,$(t) $(t)-sanitize) game-boot): \
    $(BUILD)/config.o tests/test_assets.h
$(BUILD)/modern/check-game: tests/modern_game.c $(GAME_TEST_LIBS) $(GAME_FIXTURE_LIBS) $(BUILD)/config.o src/spu.c Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -o $@ $< $(BUILD)/config.o src/spu.c $(call GROUP_LIBS,$(GAME_TEST_LIBS) $(GAME_FIXTURE_LIBS)) $(SDL_LIBS) -lm
$(BUILD)/modern/check-game-sanitize: tests/modern_game.c $(GAME_SANITIZE_SRCS) $(GAME_FIXTURE_LIBS) $(BUILD)/modern/model-instances.a $(BUILD)/modern/psyz.a $(BUILD)/config.o src/spu.c Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -o $@ $< $(GAME_SANITIZE_SRCS) $(BUILD)/config.o src/spu.c $(call GROUP_LIBS,$(GAME_FIXTURE_LIBS) $(BUILD)/modern/model-instances.a $(BUILD)/modern/psyz.a) $(SDL_LIBS) -lm
check-modern-game: $(BUILD)/modern/check-game-sanitize $(BUILD)/modern/check-game
	$(call RUN_CAPTURE,$(BUILD)/modern/check-game,$(BUILD)/modern/game-native.bin,game.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-game-sanitize,$(BUILD)/modern/game-sanitize.bin,game.bin)
check-modern-checks: check-modern-game
.PHONY: check-modern-game

$(BUILD)/modern/check-game-sanitize $(BUILD)/modern/check-game: tests/modern_race_awards.inc tests/weapon_records.h
$(BUILD)/modern/check-game-sanitize $(BUILD)/modern/check-game: tests/roster_capture.h $(SEMANTIC_HEADERS)
check-modern-race-awards: $(BUILD)/modern/check-game-sanitize $(BUILD)/modern/check-game
	$(BUILD)/modern/check-game $(BUILD)/modern/race-awards-native.bin awards
	tools/check_capture.sh $(BUILD)/modern/race-awards-native.bin race-awards.bin
	$(BUILD)/modern/check-game-sanitize $(BUILD)/modern/race-awards-sanitize.bin awards
	tools/check_capture.sh $(BUILD)/modern/race-awards-sanitize.bin race-awards.bin
check-modern-checks: check-modern-race-awards
.PHONY: check-modern-race-awards

$(BUILD)/modern/check-game-sanitize $(BUILD)/modern/check-game: tests/modern_markers.inc tests/modern_prepare.inc src/modern/route_markers.h src/modern/ship_appearance.h src/modern/track_path.h
check-race-prepare: $(BUILD)/modern/check-game-sanitize $(BUILD)/modern/check-game
	$(call RUN_CAPTURE,$(BUILD)/modern/check-game,$(BUILD)/modern/prepare-native.bin,prepare.bin,prepare)
	$(call RUN_CAPTURE,ASAN_OPTIONS=detect_leaks=0 $(BUILD)/modern/check-game-sanitize,$(BUILD)/modern/prepare-sanitize.bin,prepare.bin,prepare)
check-modern-checks: check-race-prepare
.PHONY: check-race-prepare
check-route-markers: $(BUILD)/modern/check-game-sanitize $(BUILD)/modern/check-game
	$(call RUN_CAPTURE,$(BUILD)/modern/check-game,$(BUILD)/modern/markers-native.bin,markers.bin,markers)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-game-sanitize,$(BUILD)/modern/markers-sanitize.bin,markers.bin,markers)
check-modern-checks: check-route-markers
.PHONY: check-route-markers


$(BUILD)/modern/check-circuit: tests/modern_circuit.c $(BUILD)/modern/resources.a $(BUILD)/modern/renderer.a $(BUILD)/modern/graphics.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -o $@ $< $(BUILD)/modern/resources.a $(BUILD)/modern/renderer.a $(BUILD)/modern/graphics.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

$(BUILD)/modern/check-circuit-sanitize: tests/modern_circuit.c $(MODERN_CIRCUIT_SRCS) $(RENDERER_CORE) $(MODERN_SCENE_LOAD_SRCS) $(MODERN_RECORD_SRCS) $(MODERN_TEXTURE_SRCS) src/modern/texture_upload.c src/modern/graphics_state.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -o $@ $< $(MODERN_CIRCUIT_SRCS) $(RENDERER_CORE) $(MODERN_SCENE_LOAD_SRCS) $(MODERN_RECORD_SRCS) $(MODERN_TEXTURE_SRCS) src/modern/texture_upload.c src/modern/graphics_state.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

check-modern-circuit: $(BUILD)/modern/check-circuit-sanitize $(BUILD)/modern/check-circuit
	$(call RUN_CAPTURE,$(BUILD)/modern/check-circuit,$(BUILD)/modern/circuit-native.bin,circuit.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-circuit-sanitize,$(BUILD)/modern/circuit-sanitize.bin,circuit.bin)

check-modern-checks: check-modern-circuit
.PHONY: check-modern-circuit


$(BUILD)/modern/check-text-resources: tests/modern_text_resources.c $(BUILD)/modern/resources.a $(BUILD)/modern/graphics.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/resources.a $(BUILD)/modern/graphics.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

$(BUILD)/modern/check-text-resources-sanitize: tests/modern_text_resources.c $(MODERN_SCENE_LOAD_SRCS) $(MODERN_RECORD_SRCS) $(MODERN_TEXTURE_SRCS) src/modern/texture_upload.c src/modern/graphics_state.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(MODERN_SCENE_LOAD_SRCS) $(MODERN_RECORD_SRCS) $(MODERN_TEXTURE_SRCS) src/modern/texture_upload.c src/modern/graphics_state.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

check-modern-text-resources: $(BUILD)/modern/check-text-resources-sanitize $(BUILD)/modern/check-text-resources
	$(call RUN_CAPTURE,$(BUILD)/modern/check-text-resources,$(BUILD)/modern/text-resources-native.bin,text-resources.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-text-resources-sanitize,$(BUILD)/modern/text-resources-sanitize.bin,text-resources.bin)

check-modern-checks: check-modern-text-resources
.PHONY: check-modern-text-resources


$(BUILD)/modern/check-texture-store: tests/modern_texture_store.c $(BUILD)/modern/resources.a $(BUILD)/modern/graphics.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -o $@ $< $(BUILD)/modern/resources.a $(BUILD)/modern/graphics.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

$(BUILD)/modern/check-texture-store-sanitize: tests/modern_texture_store.c $(MODERN_TEXTURE_SRCS) src/modern/texture_upload.c src/modern/graphics_state.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -o $@ $< $(MODERN_TEXTURE_SRCS) src/modern/texture_upload.c src/modern/graphics_state.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

check-modern-texture-store: $(BUILD)/modern/check-texture-store-sanitize $(BUILD)/modern/check-texture-store
	$(call RUN_CAPTURE,$(BUILD)/modern/check-texture-store,$(BUILD)/modern/texture-store-native.bin,texture-store.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-texture-store-sanitize,$(BUILD)/modern/texture-store-sanitize.bin,texture-store.bin)

check-modern-checks: check-modern-texture-store
.PHONY: check-modern-texture-store


$(BUILD)/modern/check-resource-runtime: tests/modern_resource_runtime.c src/modern/display_dither.c $(BUILD)/modern/resources.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< src/modern/display_dither.c $(BUILD)/modern/resources.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-resource-runtime-sanitize: tests/modern_resource_runtime.c $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a

check-modern-resource-runtime: $(BUILD)/modern/check-resource-runtime-sanitize $(BUILD)/modern/check-resource-runtime
	$(BUILD)/modern/check-resource-runtime $(BUILD)/modern/resource-runtime-native.bin
	tools/check_capture.sh $(BUILD)/modern/resource-runtime-native.bin resource-runtime.bin
	$(BUILD)/modern/check-resource-runtime-sanitize $(BUILD)/modern/resource-runtime-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/resource-runtime-sanitize.bin resource-runtime.bin

check-modern-checks: check-modern-resource-runtime
.PHONY: check-modern-resource-runtime


$(BUILD)/modern/check-archive: tests/modern_archive.c src/modern/file_io.h src/modern/files.h $(BUILD)/modern/resources.a $(BUILD)/modern/heap.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/resources.a $(BUILD)/modern/heap.a $(TEST_ASSETS_LINK)

$(BUILD)/modern/check-archive-sanitize: tests/modern_archive.c src/modern/file_io.h src/modern/files.h $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

check-modern-archive: $(BUILD)/modern/check-archive-sanitize $(BUILD)/modern/check-archive
	$(call RUN_CAPTURE,$(BUILD)/modern/check-archive,$(BUILD)/modern/archive-native.bin,archive.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-archive-sanitize,$(BUILD)/modern/archive-sanitize.bin,archive.bin)


$(BUILD)/modern/check-models: tests/modern_models.c src/modern/file_io.h src/modern/files.h $(MODEL_INSTANCE_HEADERS) $(MODERN_LOADER_SRCS) $(MODEL_INSTANCE_LIBS) $(BUILD)/modern/heap.a $(BUILD)/modern/renderer/gte.o $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(BUILD)/modern/resources.a $(MODEL_INSTANCE_LIBS) $(BUILD)/modern/heap.a $(BUILD)/modern/renderer/gte.o $(BUILD)/modern/psyz.a -Wl,--end-group $(TEST_ASSETS_LINK)

$(BUILD)/modern/check-models-sanitize: tests/modern_models.c src/modern/file_io.h src/modern/files.h $(MODEL_INSTANCE_HEADERS) $(MODEL_INSTANCE_SANITIZE) $(MODERN_LOADER_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(MODERN_LOADER_SRCS) $(MODEL_INSTANCE_SANITIZE) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

check-modern-models: $(BUILD)/modern/check-models-sanitize $(BUILD)/modern/check-models
	$(call RUN_CAPTURE,$(BUILD)/modern/check-models,$(BUILD)/modern/models-native.bin,models.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-models-sanitize,$(BUILD)/modern/models-sanitize.bin,models.bin)


RACE_ASSET_LIBS := $(MODEL_INSTANCE_LIBS) $(BUILD)/modern/resources.a $(BUILD)/modern/graphics.a $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a
RACE_ASSET_SANITIZE := $(sort $(MODERN_LOADER_SRCS) $(MODEL_INSTANCE_SANITIZE) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT))
$(BUILD)/modern/check-race-assets: tests/modern_race_assets.c $(MODEL_INSTANCE_HEADERS) $(RACE_ASSET_LIBS) Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -o $@ $< -Wl,--start-group $(RACE_ASSET_LIBS) -Wl,--end-group $(TEST_ASSETS_LINK)

$(BUILD)/modern/check-race-assets-sanitize: tests/modern_race_assets.c $(MODEL_INSTANCE_HEADERS) $(RACE_ASSET_SANITIZE) $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -o $@ $< $(RACE_ASSET_SANITIZE) $(BUILD)/modern/psyz.a $(TEST_ASSETS_LINK)

check-modern-race-assets: $(BUILD)/modern/check-race-assets-sanitize $(BUILD)/modern/check-race-assets
	$(call RUN_CAPTURE,$(BUILD)/modern/check-race-assets,$(BUILD)/modern/race-assets-native.bin,race-assets.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-race-assets-sanitize,$(BUILD)/modern/race-assets-sanitize.bin,race-assets.bin)

.PHONY: check-modern-race-assets
check-modern-checks: check-modern-scene-submit check-modern-billboards check-modern-files check-modern-archive check-modern-models check-modern-race-assets
.PHONY: check-modern-models
.PHONY: check-modern-archive
.PHONY: check-modern-files
.PHONY: check-modern-scene-submit

$(BUILD)/modern/check-counters: tests/counters.c $(BUILD)/modern/psyz.a Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-counters-sanitize: tests/counters.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out Makefile %.mk %.h,$^)

check-counters: $(BUILD)/modern/check-counters $(BUILD)/modern/check-counters-sanitize
	$(BUILD)/modern/check-counters $(BUILD)/modern/counters-native.bin
	tools/check_capture.sh $(BUILD)/modern/counters-native.bin counters.bin
	$(BUILD)/modern/check-counters-sanitize $(BUILD)/modern/counters-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/counters-sanitize.bin counters.bin
check-modern-checks: check-counters check-counter-sdk
.PHONY: check-counters check-counter-sdk

$(BUILD)/modern/check-counter-sdk: tests/counter_sdk.c $(BUILD)/modern/psyz.a Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-counter-sdk-sanitize: tests/counter_sdk.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out Makefile %.mk %.h,$^)

check-counter-sdk: $(BUILD)/modern/check-counter-sdk $(BUILD)/modern/check-counter-sdk-sanitize
	$(BUILD)/modern/check-counter-sdk $(BUILD)/modern/counter-sdk-native.bin
	tools/check_capture.sh $(BUILD)/modern/counter-sdk-native.bin counter-sdk.bin
	$(BUILD)/modern/check-counter-sdk-sanitize $(BUILD)/modern/counter-sdk-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/counter-sdk-sanitize.bin counter-sdk.bin

AUTO_UPDATE ?= 0
ifeq ($(AUTO_UPDATE),1)
ifeq ($(strip $(findstring emcc,$(CC))$(findstring aarch64-none-elf,$(CC))),)
ifeq ($(shell printf '%s\n' '$(RELEASE)' | grep -Ex '[1-9][0-9]{0,9}' | awk '$$1 <= 2147483647'),)
$(error AUTO_UPDATE=1 requires a positive numeric RELEASE)
endif
include src/update/deps.mk
UPDATE_OBJ := $(BUILD)/release-update.o $(BUILD)/release-http.o
$(BUILD)/release-public.h: src/update/public.pem | $(BUILD)
	xxd -i -n ship_public_key $< > $@.tmp && mv $@.tmp $@
$(BUILD)/main.o: CPPFLAGS += -DSHIP_RELEASE=$(RELEASE)
$(BUILD)/release-update.o: src/update/release.c src/update/install.h src/update/transport.h $(UPDATE_READY) $(BUILD)/release-public.h $(CHDR_SRC)/unity.c | $(BUILD)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) $(SDL_CFLAGS) $(UPDATE_CFLAGS) -I$(BUILD) -I$(CHDR_SRC)/deps/miniz-3.1.1 -c -o $@ $<
$(BUILD)/release-http.o: $(UPDATE_HTTP) src/update/transport.h $(UPDATE_READY) | $(BUILD)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) $(SDL_CFLAGS) $(UPDATE_CFLAGS) $(UPDATE_HTTP_FLAGS) -c -o $@ $<
ifeq ($(findstring linux-android,$(CC))$(filter Darwin,$(shell uname -s)),)
$(BUILD)/deps/chdr.o: CPPFLAGS += -DMINIZ_STDIO
$(BUILD)/check-release-update: tests/release_update.c src/update/release.c src/update/install.h $(BUILD)/release-http.o $(BUILD)/release-public.h $(BUILD)/deps/chdr.o
	$(CC) $(WARN) $(CFLAGS) $(SDL_CFLAGS) $(UPDATE_CFLAGS) -I$(BUILD) -I$(CHDR_SRC)/deps/miniz-3.1.1 -Wl,--wrap=curl_easy_perform -o $@ $< $(filter %.o,$^) $(UPDATE_LIBS) $(SDL_LIBS)
.PHONY: check-release-update
check-release-update: $(BUILD)/check-release-update
	python3 tests/release_update.py $<
endif
endif
else ifneq ($(AUTO_UPDATE),0)
$(error AUTO_UPDATE must be 0 or 1)
endif
.PHONY: force-update-build sign-release
$(BUILD)/.update-release: force-update-build | $(BUILD)
	@printf '%s\n' '$(AUTO_UPDATE):$(RELEASE)' > $@.tmp; cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@
$(BUILD)/main.o $(BUILD)/deps/chdr.o: $(BUILD)/.update-release
UPDATE_SIGN_KEY ?= $(HOME)/.android/ship3out-update-slh-dsa-sha2-256s.pem
sign-release:
	@set -eu; test "$$(basename "$(MANIFEST)")" = SHA512SUMS; tmp=$$(mktemp "$(MANIFEST).sig.XXXXXX"); trap 'rm -f "$$tmp"' EXIT; \
	    openssl pkeyutl -sign -rawin -inkey "$(UPDATE_SIGN_KEY)" -in "$(MANIFEST)" -out "$$tmp"; \
	    openssl pkeyutl -verify -rawin -pubin -inkey src/update/public.pem -in "$(MANIFEST)" -sigfile "$$tmp"; \
	    chmod 644 "$$tmp"; mv "$$tmp" "$(MANIFEST).sig"

$(BUILD)/ship3out: $(UPDATE_OBJ)
$(BUILD)/ship3out: $(WINDOW_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -pthread -o $@ $(filter %.o,$^) $(call GROUP_LIBS,$(filter %.a,$^)) $(SDL_LIBS) $(UPDATE_LIBS) $(ACTIVATION_LIBS) $(DISC_FLAC_LIBS) $(MUSIC_DECODER_LIBS) -lm

# SDL exposes no GPU timestamps. The optional Vulkan loader adapter uses only
# public Vulkan entry points; keep it beside the executable for runtime lookup.
# Every desktop build with Vulkan headers gets it; the runtime gate is SDL's
# active GPU backend.
ifeq ($(strip $(findstring emcc,$(CC))$(findstring aarch64-none-elf,$(CC))$(findstring linux-android,$(CC))),)
VULKAN_CFLAGS ?= $(shell pkg-config --cflags vulkan 2>/dev/null) $(if $(VULKAN_SDK),-I"$(VULKAN_SDK)/include")
ifneq ($(shell printf '\043include <vulkan/vulkan.h>\n' | $(CC) $(filter-out -MMD -MP,$(CPPFLAGS)) $(VULKAN_CFLAGS) -E -x c - >/dev/null 2>&1 && echo yes),)
ifneq ($(findstring mingw,$(CC)),)
R_PROFILE_LIBRARY := $(BUILD)/r_vulkan_profile.dll
R_PROFILE_SHARED := -shared
R_PROFILE_DL :=
else ifeq ($(shell uname -s),Darwin)
R_PROFILE_LIBRARY := $(BUILD)/r_vulkan_profile.dylib
R_PROFILE_SHARED := -dynamiclib
R_PROFILE_DL :=
else
R_PROFILE_LIBRARY := $(BUILD)/r_vulkan_profile.so
R_PROFILE_SHARED := -fPIC -shared
R_PROFILE_DL := -ldl
endif
$(BUILD)/ship3out: $(R_PROFILE_LIBRARY)
$(R_PROFILE_LIBRARY): src/r/r_vulkan_profile.c src/r/r_profile_vk.h Makefile | $(BUILD)
	$(CC) $(WARN) $(CPPFLAGS) $(VULKAN_CFLAGS) $(CFLAGS) $(R_PROFILE_SHARED) $(LDFLAGS) -o $@ $< $(R_PROFILE_DL)
# OPAQUE DIAGNOSTIC BEGIN
$(R_PROFILE_LIBRARY): src/r/r_opaque_profile.h
# OPAQUE DIAGNOSTIC END

ifeq ($(findstring mingw,$(CC)),)
.PHONY: check-r-profile
check-r-profile: $(BUILD)/check-r-profile $(R_PROFILE_LIBRARY)
	$(BUILD)/check-r-profile $(R_PROFILE_LIBRARY)

$(BUILD)/check-r-profile: tests/r_vulkan_profile.c src/r/r_profile_vk.h $(BUILD)/r/r_profile.o Makefile | $(BUILD)
	$(CC) $(WARN) $(CPPFLAGS) $(SDL_CFLAGS) $(VULKAN_CFLAGS) -Isrc $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/r/r_profile.o $(SDL_LIBS) $(R_PROFILE_DL)
endif
endif
endif

.PHONY: check-controller-input
check-controller-input: $(BUILD)/check-controller-input
	$(BUILD)/check-controller-input

$(BUILD)/check-controller-input: tests/controller_input.c $(BUILD)/host_input.o $(BUILD)/config.o $(BUILD)/demo.o Makefile
	$(CC) $(WARN) $(CPPFLAGS) $(SDL_CFLAGS) -Isrc $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out Makefile,$^) $(SDL_LIBS)

.PHONY: check-touch-pad
check-touch-pad: $(BUILD)/check-touch-pad
	$(BUILD)/check-touch-pad

$(BUILD)/check-touch-pad: tests/touch_pad.c $(BUILD)/touch_pad.o $(BUILD)/menu_touch.o Makefile
	$(CC) $(WARN) $(CPPFLAGS) $(SDL_CFLAGS) -Isrc $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out Makefile,$^) $(SDL_LIBS)

.PHONY: check-demo-actions
check-demo-actions: $(BUILD)/check-demo-actions
	$(BUILD)/check-demo-actions

$(BUILD)/check-demo-actions: tests/demo_actions.c $(BUILD)/demo.o Makefile
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out Makefile,$^)

.PHONY: check-osd
check-osd: $(BUILD)/check-osd
	$(BUILD)/check-osd

$(BUILD)/check-osd: tests/osd.c $(BUILD)/osd.o Makefile
	$(CC) $(WARN) $(CPPFLAGS) $(SDL_CFLAGS) -Isrc $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out Makefile,$^) $(SDL_LIBS)

.PHONY: check-cpu-profile
check-cpu-profile: $(BUILD)/check-cpu-profile
	$(BUILD)/check-cpu-profile

$(BUILD)/check-cpu-profile: tests/cpu_profile.c src/modern/cpu_profile.h include/wipe/link.h Makefile | $(BUILD)
	$(CC) $(WARN) $(CPPFLAGS) -D_POSIX_C_SOURCE=200809L -Isrc $(CFLAGS) $(LDFLAGS) -o $@ $<
check-modern-checks: check-controller-input check-touch-pad check-demo-actions check-osd check-cpu-profile

.PHONY: check-link-pipe
check-link-pipe: $(BUILD)/check-link-pipe
	$(BUILD)/check-link-pipe

$(BUILD)/check-link-pipe: tests/link_pipe.c $(BUILD)/link_pipe.o Makefile
	$(CC) $(WARN) $(CPPFLAGS) -D_POSIX_C_SOURCE=200809L $(SDL_CFLAGS) -Isrc $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out Makefile,$^) $(SDL_LIBS)
check-modern-checks: check-link-pipe

.PHONY: check-mr-camera
check-mr-camera: $(BUILD)/modern/check-mr-camera
	$<
check-modern-checks: check-mr-camera

$(BUILD)/mr_raster.o: src/gpu.c src/mr_raster.h include/wipe/gpu.h Makefile | $(BUILD)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) -DSHIP_MR_RASTER -fwrapv -fno-strict-aliasing -c -o $@ $<

$(BUILD)/mr_%.o: src/modern/mr_%.c Makefile | $(BUILD)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(SDL_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

-include $(BUILD)/mr_circuit.d $(BUILD)/mr_models.d $(BUILD)/mr_sky.d
$(BUILD)/modern/check-mr-camera: tests/mr_camera.c src/modern/mr_camera.h src/modern/mr_track.h src/modern/mr_ot.h src/modern/camera_projection.h src/r/scene_camera.h $(BUILD)/mr_sky.o $(BUILD)/mr_models.o $(BUILD)/mr_circuit.o $(BUILD)/mr_raster.o $(RENDERER_TABLES) $(BUILD)/modern/renderer.a $(BUILD)/r/r_scene.o $(BUILD)/modern/psyz.a Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(SDL_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(RENDERER_TABLES) $(filter %.o %.a,$^) $(SDL_LIBS)

.PHONY: check-r-scene
check-r-scene: $(BUILD)/check-r-scene
	$(BUILD)/check-r-scene
check-modern-checks: check-r-scene

$(BUILD)/check-r-scene: tests/r_scene.c $(BUILD)/r/r_scene.o Makefile
	$(CC) $(WARN) $(CPPFLAGS) -Isrc $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out Makefile,$^)

# E: the GooseStation libretro core, loaded at run time. It links the same
# semantic extractor and SPU renderer as the window.
E_MACHINE := $(BUILD)/ship3out-machine-e
E_MACHINE_SRCS := src/emulator/e_machine.c src/emulator/e_card.c src/semantic_guest.c src/semantic_registry.c src/spu.c src/log.c
$(E_MACHINE): $(E_MACHINE_SRCS) src/emulator/libretro_min.h src/emulator/e_card.h include/wipe/card_image.h include/wipe/file_replace.h include/wipe/link.h include/wipe/log.h include/wipe/spu.h include/wipe/dev.h $(SEMANTIC_HEADERS) | $(BUILD)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) -o $@ $(filter %.c,$^) -ldl -lm
all: $(E_MACHINE)

.PHONY: machines
machines: $(E_MACHINE) machine-m

$(BUILD)/main.o $(BUILD)/config.o $(BUILD)/host_input.o $(BUILD)/link_pipe.o $(BUILD)/menu_ink.o $(BUILD)/osd.o $(BUILD)/r/r_gpu.o $(BUILD)/r/r_profile.o $(BUILD)/r/r_world.o $(BUILD)/r/r_track.o $(BUILD)/r/r_models.o $(BUILD)/r/r_trace.o: WARN += $(SDL_CFLAGS)
$(BUILD)/touch_pad.o $(BUILD)/menu_touch.o: WARN += $(SDL_CFLAGS)
$(BUILD)/r/r_scene.o $(BUILD)/r/r_gpu.o $(BUILD)/r/r_profile.o $(BUILD)/r/r_world.o $(BUILD)/r/r_track.o $(BUILD)/r/r_models.o $(BUILD)/r/r_trace.o: | $(BUILD)/r
$(BUILD)/r/r_world.o $(BUILD)/r/r_track.o $(BUILD)/r/r_gpu.o: CPPFLAGS += -I$(BUILD)/r
$(BUILD)/r/r_world.o: $(BUILD)/r/r_world_vert.h $(BUILD)/r/r_world_frag.h $(BUILD)/r/r_track_vert.h \
    $(BUILD)/r/r_track_frag.h $(BUILD)/r/r_model_vert.h $(BUILD)/r/r_model_frag.h
$(BUILD)/r/r_world.o: $(BUILD)/r/r_sky_frag.h
$(BUILD)/r/r_track.o: $(BUILD)/r/r_track_indices.h
$(BUILD)/r/r_gpu.o: $(BUILD)/r/r_box_vert.h $(BUILD)/r/r_box_frag.h $(BUILD)/r/r_box_compute.h
R_SHADER_HEADERS := $(addprefix $(BUILD)/r/,r_box_vert.h r_box_frag.h r_box_compute.h r_world_vert.h r_world_frag.h \
    r_track_vert.h r_track_frag.h r_model_vert.h r_model_frag.h r_sky_frag.h r_track_indices.h)
# The Switch's late sky takes its depth from the vertex shader (r_world.c).
ifneq ($(findstring aarch64-none-elf,$(CC)),)
R_SHADER_HEADERS += $(addprefix $(BUILD)/r/,r_sky_vert.h r_sky_early_frag.h)
$(BUILD)/r/r_world.o: $(BUILD)/r/r_sky_vert.h $(BUILD)/r/r_sky_early_frag.h
endif
include src/r/shadercross.mk
include src/r/uam.mk
# Each shader header holds SPIR-V (WGSL on the web) and the SDL_shadercross
# translations named here: msl for macOS's Metal, dxil for Direct3D 12.
ifneq ($(findstring emcc,$(CC)),)
R_SHADER_CROSS ?=
else ifneq ($(findstring aarch64-none-elf,$(CC)),)
R_SHADER_CROSS ?=
else ifneq ($(findstring mingw32,$(CC)),)
R_SHADER_CROSS ?= $(if $(filter ON,$(SHADERCROSS_DXC)),dxil)
else ifeq ($(shell uname -s),Darwin)
R_SHADER_CROSS ?= msl
else
R_SHADER_CROSS ?=
endif
R_SHADER_TOOLS += $(if $(strip $(R_SHADER_CROSS)),$(SHADERCROSS))
R_SHADER_DEFS := $(if $(filter msl,$(R_SHADER_CROSS)),-DR_SHADER_MSL) $(if $(filter dxil,$(R_SHADER_CROSS)),-DR_SHADER_DXIL)
# The objects that select a format rebuild with the headers when the set changes.
R_SHADER_STAMP := $(BUILD)/r/shader-formats
$(BUILD)/main.o $(BUILD)/r/r_gpu.o $(BUILD)/r/r_world.o $(BUILD)/r/r_track.o: CPPFLAGS += $(R_SHADER_DEFS)
$(BUILD)/main.o $(BUILD)/r/r_gpu.o $(BUILD)/r/r_world.o $(BUILD)/r/r_track.o $(R_SHADER_HEADERS): $(R_SHADER_STAMP)
.PHONY: r-shader-formats
$(R_SHADER_STAMP): r-shader-formats | $(BUILD)/r
	@printf '%s\n' '$(strip $(R_SHADER_CROSS))' | cmp -s - $@ || printf '%s\n' '$(strip $(R_SHADER_CROSS))' > $@
$(filter %_vert.h,$(R_SHADER_HEADERS)): R_SHADER_STAGE := vertex
$(filter %_frag.h,$(R_SHADER_HEADERS)): R_SHADER_STAGE := fragment
$(BUILD)/r/r_track_indices.h: R_SHADER_STAGE := compute
$(BUILD)/r/r_box_compute.h: R_SHADER_STAGE := compute
# format (msl or dxil): translate $@.spv, or $@.<format>.spv compiled with
# R_SHADER_FLAGS_<format>, and append it as <name>_<format>.
# DXC's warnings on SPIRV-Cross's HLSL show only when translation fails.
R_SHADER_FLAGS_dxil := -DD3D12
R_SHADER_TRANSLATE = $(if $(R_SHADER_FLAGS_$1),$(GLSLC) -O $(R_SHADER_FLAGS) $(R_SHADER_FLAGS_$1) \
    $(filter %.vert %.frag %.comp,$^) -o $@.$1.spv && ) \
    $(SHADERCROSS) $@$(if $(R_SHADER_FLAGS_$1),.$1).spv -s SPIRV -d $(if $(filter msl,$1),MSL,DXIL) -t $(R_SHADER_STAGE) -o $@.$1 \
    2> $@.log || { cat $@.log; exit 1; }; \
    { printf '_Alignas(4) static const unsigned char %s_$1[] = {\n' '$(basename $(@F))'; xxd -i < $@.$1; printf '};\n'; } >> $@.tmp;
ifneq ($(findstring emcc,$(CC)),)
R_SHADER_FLAGS := -DWEBGPU
R_NAGA := $(BUILD)/deps/naga/dist/node.js
R_SHADER_TOOLS := src/web/shader-header.mjs $(R_NAGA)
R_SHADER_EMBED = node src/web/shader-header.mjs $(R_NAGA) $(basename $(@F)) $@.spv
# Naga's SPIR-V reader negates vertex Y. SDL GPU and WGSL use the same convention.
$(filter %_vert.h,$(R_SHADER_HEADERS)): R_SHADER_FLAGS += -finvert-y
$(R_NAGA):
	mkdir -p $(BUILD)/deps/naga
	npm pack --silent --pack-destination $(BUILD)/deps naga-wasm@30.2.0
	tar -xzf $(BUILD)/deps/naga-wasm-30.2.0.tgz --strip-components=1 -C $(BUILD)/deps/naga
else ifneq ($(findstring aarch64-none-elf,$(CC)),)
# The Switch: DKSH from UAM, the base format, as SDL_GPU_SHADERFORMAT_PRIVATE.
# UAM predefines DEKO3D. Vulkan's gl_VertexIndex is OpenGL's gl_VertexID:
# both count from the draw's first or base vertex.
R_SHADER_TOOLS := $(UAM)
R_SHADER_COMPILE = $(call UAM_COMPILE,$(filter %.vert %.frag %.comp,$^),$(UAM_STAGE_$(R_SHADER_STAGE)),\
    gl_VertexIndex=gl_VertexID $(patsubst -D%,%,$(R_SHADER_FLAGS)),$@.dksh)
R_SHADER_EMBED = { printf '_Alignas(4) static const unsigned char %s[] = {\n' '$(basename $(@F))'; xxd -i < $@.dksh; printf '};\n'; }
else
R_SHADER_EMBED = { printf '_Alignas(4) static const unsigned char %s[] = {\n' '$(basename $(@F))'; xxd -i < $@.spv; printf '};\n'; }
endif
R_SHADER_COMPILE ?= $(GLSLC) -O $(R_SHADER_FLAGS) $(filter %.vert %.frag %.comp,$^) -o $@.spv
$(BUILD)/r/r_box_vert.h: src/r/r_box.vert
$(BUILD)/r/r_box_frag.h: src/r/r_box.frag
$(BUILD)/r/r_box_compute.h: src/r/r_box_compute.comp
$(BUILD)/r/r_world_vert.h: src/r/r_world.vert
$(BUILD)/r/r_world_frag.h: src/r/r_world.frag
$(BUILD)/r/r_track_vert.h: src/r/r_track.vert
$(BUILD)/r/r_track_frag.h: src/r/r_world.frag
$(BUILD)/r/r_track_frag.h: R_SHADER_FLAGS += -DTRACK_SHADOWS
$(BUILD)/r/r_model_vert.h: src/r/r_model.vert
$(BUILD)/r/r_model_frag.h: src/r/r_world.frag
$(BUILD)/r/r_model_frag.h: R_SHADER_FLAGS += -DMODEL_BLEND
$(BUILD)/r/r_sky_frag.h: src/r/r_world.frag
$(BUILD)/r/r_sky_frag.h: R_SHADER_FLAGS += -DSKY_DRAW
$(BUILD)/r/r_sky_vert.h: src/r/r_world.vert
$(BUILD)/r/r_sky_vert.h: R_SHADER_FLAGS += -DSKY_EARLY_Z
$(BUILD)/r/r_sky_early_frag.h: src/r/r_world.frag
$(BUILD)/r/r_sky_early_frag.h: R_SHADER_FLAGS += -DSKY_DRAW -DSKY_EARLY_Z
$(BUILD)/r/r_track_indices.h: src/r/r_track_indices.comp
$(R_SHADER_HEADERS): $(R_SHADER_TOOLS) Makefile | $(BUILD)/r
	$(R_SHADER_COMPILE)
	$(R_SHADER_EMBED) > $@.tmp
	$(foreach f,$(R_SHADER_CROSS),$(call R_SHADER_TRANSLATE,$f))
	mv $@.tmp $@

$(BUILD)/%.o: src/%.c | $(BUILD)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<

$(BUILD) $(BUILD)/r $(BUILD)/modern $(BUILD)/modern/graphics $(BUILD)/modern/renderer $(BUILD)/modern/math:
	mkdir -p $@

# Explicit codec dependencies also cover one-shot sanitizer builds, which do
# not emit the SDK object rules' automatic dependency files.
$(MODERN_RESOURCE_OBJS) $(BUILD)/modern/renderer/model_renderer.o $(BUILD)/modern/renderer/renderer.o \
$(addprefix $(BUILD)/modern/,check-heap-sanitize check-heap-lifecycle-sanitize \
check-scene-resources-sanitize check-renderer-sanitize check-billboards-sanitize \
check-archive-sanitize check-models-sanitize): src/modern/asset.h

MODERN_LOADER_HEADERS := src/modern/circuit_resources.h src/modern/circuit_ops.h src/modern/text_resources.h src/modern/scene_models.h src/modern/animation_assets.h src/modern/model_winding.h src/modern/asset.h src/modern/game/track_object.h src/modern/texture_store.h src/modern/hud_resources.h src/modern/resource_runtime.h src/psyz/pal.h src/modern/model_loader.h src/modern/file_io.h src/modern/files.h \
    src/modern/game/object_header.h src/modern/game/variable_records.h src/modern/game/transform_object.h src/modern/game/quad_texture.h
$(addprefix $(BUILD)/modern/,check-circuit check-circuit-sanitize check-text-resources check-text-resources-sanitize check-scene-models check-scene-models-sanitize) \
$(addprefix $(BUILD)/modern/graphics/,$(addsuffix .o,$(MODERN_CIRCUIT_UNITS))) \
$(addprefix $(BUILD)/modern/graphics/,$(addsuffix .o,$(MODERN_SCENE_LOAD_UNITS))) \
$(addprefix $(BUILD)/modern/graphics/,$(addsuffix .o,$(MODERN_RECORD_UNITS))) \
$(addprefix $(BUILD)/modern/graphics/,$(addsuffix .o,$(MODERN_TEXTURE_UNITS))) \
$(addprefix $(BUILD)/modern/,check-texture-store check-texture-store-sanitize) \
$(BUILD)/modern/graphics/texture_upload.o \
$(BUILD)/modern/graphics/resource_complete.o $(BUILD)/modern/graphics/archive.o \
$(addprefix $(BUILD)/modern/,check-resource-runtime check-resource-runtime-sanitize) \
$(BUILD)/modern/graphics/model_loader.o \
$(addprefix $(BUILD)/modern/,check-models check-models-sanitize check-archive-sanitize \
check-scene-resources-sanitize): $(MODERN_LOADER_HEADERS)

clean:
	rm -rf $(BUILD)

include src/modern/event_core.mk
include src/modern/event_translate.mk
include src/modern/event_retarget.mk
include src/modern/event_reroute.mk
include src/psyz/spu_common.mk
include src/psyz/spu_voice.mk
include src/psyz/cd_stream.mk
include src/psyz/vlc.mk
include src/modern/mdec.mk

# The SDK's clock and register access cross spu_platform.c's seams; its
# events, DMA4 completion and critical sections are the M kernel's.
include src/modern/sound_init.mk
include src/modern/sound_game.mk
include src/modern/event_orient.mk
include src/modern/backdrop.mk
include src/modern/event_lifecycle.mk
include src/modern/effect_construction.mk
include src/modern/camera_simulation.mk
include src/modern/loading_screen.mk
include src/modern/game_main.mk
include src/web/build.mk
include src/release_deps.mk
include src/linux/build.mk
include src/macos/build.mk
include src/windows/build.mk
include src/switch/build.mk
include src/android/build.mk

.PHONY: all clean check-modern check-modern-checks check-modern-graphics check-modern-renderer check-modern-math check-modern-text
-include $(WINDOW_OBJS:.o=.d) $(BUILD)/modern/events.d

# Synthetic native-width smoke for converted resident helpers.
$(BUILD)/modern/check-resident-native: tests/modern_resident.c \
    src/modern/resident_basics.c src/modern/resident_game.c \
    src/modern/resident_basics.h src/modern/resident_game.h Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ \
	    tests/modern_resident.c src/modern/resident_basics.c src/modern/resident_game.c
check-modern-resident: $(BUILD)/modern/check-resident-native
	$(BUILD)/modern/check-resident-native
check-modern-checks: check-modern-resident
.PHONY: check-modern-resident
