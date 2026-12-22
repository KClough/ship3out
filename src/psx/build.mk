# Bare metal. Keep the SDK and linker out of desktop builds.
PSX := $(BUILD)/psx
PSX_ASSETS ?= $(or $(XDG_DATA_HOME),$(HOME)/.local/share)/ship3out/assets
PSX_GCC ?= $(abspath $(PSX)/gcc/bin)
PSX_CC := $(PSX_GCC)/mipsel-none-elf-gcc
PSX_LIBC := $(abspath $(PSX)/libc)
PSX_FLAGS := -march=r3000 -msoft-float -mno-abicalls -fno-pic -G0 -mno-check-zero-division \
    -O3 -flto=auto -ffunction-sections -fdata-sections -fwrapv -fno-strict-aliasing \
    -std=gnu11 -DSHIP_PSX -D__psyz -DPSYZ_RAW_GPU -DPSYZ_RETAIL_LAYOUT \
    -isystem $(PSX_LIBC)/include -Isrc/psx/include -Ithird_party/psyz/psyz/include \
    -Iinclude -Isrc/game/types -Isrc/game -Isrc/psyz
PSX_HOST := sim_main sim_input machine_main machine_process game_stack semantic_native raster_worker disc file_backend \
    music_playlist music_decode music_source cdda recording_browser game_movie mdec str frame_redraw scene_record gpu_footer_data
PSX_HOST += archive_open language_select font_layout circuit_points circuit_triangles port_settings port_text
PSX_SRCS := $(filter-out $(addprefix src/game/,$(addsuffix .c,$(PSX_HOST))),$(wildcard src/game/*.c src/game/data/*.c)) \
    $(wildcard src/psx/*.c)
PSX_OBJS := $(PSX)/psx/entry.o $(PSX_SRCS:src/%.c=$(PSX)/%.o)
# Keep the projection and physics kernels specialized. Limit code expansion
# in the rest of the frame, and size-optimize setup and event-specific paths.
PSX_KERNELS := renderer renderer_clip model_renderer game_world billboards_submit \
    game_race_physics ai_control physics_step wall_contact
PSX_SMALL := frontend% game_frontend% nfe% startup% card% heap_% archive% \
    game_race_menu.o progression% game_main.o game_race.o model_loader.o texture_% \
    scene_models.o race_assets% circuit_config% circuit_sections.o circuit_objects.o \
    circuit_laps.o record% challenge% standings% pause% menu_% race_result% \
    race_models_build.o %_init.o %_load.o %_reset.o music% text_% weapon% targeted% \
    homing% drain% bird% droid% gate% camera_replay% camera_route% race_setup% \
    race_progress% race_grid% race_unload% pickup% animation% link% save% time_trial% \
    route_marker% ship_grid% racer_restart% game_state%
PSX_SMALL_OBJS := $(filter $(PSX_SMALL:%=$(PSX)/game/%),$(PSX_OBJS)) \
    $(PSX)/psx/archive_open.o $(PSX)/psx/cd.o
PSX_COMPACT := -fno-peel-loops -fno-unswitch-loops -fno-ipa-cp-clone
$(filter-out $(PSX_SMALL_OBJS) $(PSX_KERNELS:%=$(PSX)/game/%.o) $(PSX)/psx/main.o \
    $(PSX)/psx/cold.o $(PSX)/psx/entry.o,$(PSX_OBJS)): private PSX_FLAGS += $(PSX_COMPACT)
$(PSX_SMALL_OBJS): private PSX_FLAGS += -Os
# A jump table in shared rodata cannot refer into an overlay.
$(PSX)/psx/main.o $(PSX)/unlocked/main.o $(PSX)/hold/main.o $(PSX)/30fps/psx/main.o: private PSX_FLAGS += -Os -fno-jump-tables
$(PSX)/interpolated/psx/main.o $(PSX)/vsync/psx/main.o: private PSX_FLAGS += -Os -fno-jump-tables
$(PSX)/psx/main.o: private PSX_FLAGS += -DSHIP_PSX_FIXED -DSHIP_PSX_DYNAMIC -DPSX_DEFAULT_FPS=PSX_FPS_PAL
$(PSX)/vsync/psx/main.o: private PSX_FLAGS += -DPSX_DEFAULT_FPS=PSX_FPS_50
$(PSX)/30fps/psx/main.o: private PSX_FLAGS += -DPSX_DEFAULT_FPS=PSX_FPS_30
# Never inline an overlay into the resident DMA handoff.
$(PSX)/psx/cold.o: private PSX_FLAGS += -Os -fno-lto
PSX_LD := $(wildcard src/psx/*.ld)
PSX_IMAGES := $(PSX)/ship3out $(PSX)/unlocked/ship3out $(PSX)/30fps/ship3out $(PSX)/hold/ship3out
PSX_IMAGES += $(PSX)/2mb/ship3out $(PSX)/interpolated/ship3out $(PSX)/vsync/ship3out
PSX_IMAGES += $(PSX)/2mb-30fps/ship3out
$(PSX_IMAGES:=.elf): private PSX_FLAGS += $(PSX_COMPACT)
PSX_UNLOCKED_OBJS := $(subst $(PSX)/psx/main.o,$(PSX)/unlocked/main.o,$(PSX_OBJS))
PSX_TIMING := game/frame_vblank game/frame_wait
PSX_VIDEO := game/game_frontend game/game_frontend_input game/game_frontend_draw
$(PSX_VIDEO:%=$(PSX)/interpolated/%.o): private PSX_FLAGS += -Os
PSX_DYNAMIC := $(PSX_TIMING) $(PSX_VIDEO)
PSX_DYNAMIC_OBJS := $(filter-out $(PSX)/psx/main.o $(PSX_DYNAMIC:%=$(PSX)/%.o),$(PSX_OBJS)) \
    $(PSX_DYNAMIC:%=$(PSX)/interpolated/%.o)

# Stock PAL: optimize the hot race kernels for speed, the rest for size.
# Keep speed optimization at LTO so the hot kernels can inline helpers.
# Both stock defaults use the same two-page renderer and PAL simulation.
PSX_STOCK := $(PSX)/2mb
PSX_STOCK_OBJS := $(PSX_OBJS:$(PSX)/%=$(PSX_STOCK)/%)
PSX_STOCK_HOT := $(PSX_KERNELS) game_models game_race_draw game_race_trails ship_collision \
    ship_orientation transform_rotation transform_camera_rotation section_projection \
    scene_submit effect_rotation effect_trail_points effect_oriented_points effect_walk_section \
    events event_operation effect_flare
$(PSX_STOCK_OBJS): private PSX_FLAGS += -DSHIP_PSX_2MB
$(filter-out $(PSX_STOCK_HOT:%=$(PSX_STOCK)/game/%.o),$(PSX_STOCK_OBJS)): private PSX_FLAGS += -Os
$(PSX_DYNAMIC:%=$(PSX_STOCK)/%.o): private PSX_FLAGS += -DSHIP_PSX_DYNAMIC
$(PSX_STOCK)/psx/main.o: private PSX_FLAGS += -DSHIP_PSX_FIXED -DSHIP_PSX_DYNAMIC -DPSX_DEFAULT_FPS=PSX_FPS_PAL -fno-jump-tables
$(PSX_STOCK)/psx/cold.o: private PSX_FLAGS += -fno-lto
$(PSX_STOCK)/ship3out.elf $(PSX)/2mb-30fps/ship3out.elf: private PSX_FLAGS += -Wl,--defsym=__stock_ram=1
$(PSX_STOCK)/ship3out.elf: $(PSX_STOCK_OBJS)
$(PSX)/2mb-30fps/ship3out.elf: $(subst $(PSX_STOCK)/psx/main.o,$(PSX)/2mb-30fps/main.o,$(PSX_STOCK_OBJS))

.PHONY: psx psx-2mb psx-2mb-30fps psx-unlocked psx-30fps psx-hold psx-interpolated psx-vsync
psx-2mb: $(PSX_STOCK)/ship3out.iso
psx-2mb-30fps: $(PSX)/2mb-30fps/ship3out.iso
psx: $(PSX)/ship3out.iso
# Benchmark only: race display flips on DMA completion, not every two fields.
psx-unlocked: $(PSX)/unlocked/ship3out.iso
# The 4 MiB playable images share Video Setup and differ only in its default.
psx-30fps: $(PSX)/30fps/ship3out.iso
psx-hold: $(PSX)/hold/ship3out.iso
# Fixed PAL input and simulation; sample motion until the next tick.
psx-interpolated: $(PSX)/interpolated/ship3out.iso
psx-vsync: $(PSX)/vsync/ship3out.iso

# The toolchain zip includes MIPS-I soft-float libgcc. Override PSX_GCC with
# an installed bin directory on hosts other than x86-64 Linux.
ifeq ($(PSX_GCC),$(abspath $(PSX)/gcc/bin))
$(PSX_CC):
	mkdir -p $(PSX)/gcc
	curl -fLsS https://github.com/Lameguy64/PSn00bSDK/releases/download/v0.24/gcc-mipsel-none-elf-12.3.0-linux.zip -o $(PSX)/gcc.zip
	echo '228f031a25cf2687d8845fd1421f625bafc211fa27da428e458e80d030a726f8  $(PSX)/gcc.zip' | sha256sum -c -
	unzip -oq $(PSX)/gcc.zip -d $(PSX)/gcc
endif

$(PSX_LIBC)/lib/libc.a: src/psx/mips.ini | $(PSX_CC)
	mkdir -p $(PSX)
	curl -fLsS https://codeload.github.com/picolibc/picolibc/tar.gz/refs/tags/1.8.10 -o $(PSX)/libc.tar.gz
	echo 'd1fc2a20f217472f8d9da084a519a25678e8d91852a41c7f3f1840d3508f7163  $(PSX)/libc.tar.gz' | sha256sum -c -
	tar -C $(PSX) -xzf $(PSX)/libc.tar.gz
	PATH="$(PSX_GCC):$$PATH" meson setup $(PSX)/libc-build $(PSX)/picolibc-1.8.10 --cross-file $< \
	    --prefix=$(PSX_LIBC) --libdir=lib -Dspecsdir=$(PSX_LIBC)/lib -Dmultilib=false -Dpicocrt=false \
	    -Dsemihost=false -Dsingle-thread=true -Dthread-local-storage=false -Dbuildtype=minsize
	PATH="$(PSX_GCC):$$PATH" ninja -C $(PSX)/libc-build install

$(PSX)/%.o: src/%.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -MMD -MP -c $< -o $@
$(PSX_STOCK)/%.o: src/%.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -MMD -MP -c $< -o $@
$(PSX)/2mb-30fps/main.o: src/psx/main.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -Os -fno-jump-tables -DSHIP_PSX_2MB -DSHIP_PSX_FIXED \
	    -DSHIP_PSX_DYNAMIC -DPSX_DEFAULT_FPS=PSX_FPS_30 -MMD -MP -c $< -o $@
$(PSX)/unlocked/main.o: src/psx/main.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -DSHIP_PSX_UNLOCKED -MMD -MP -c $< -o $@
$(PSX)/hold/main.o: src/psx/main.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -DSHIP_PSX_FIXED -MMD -MP -c $< -o $@
$(PSX)/30fps/psx/main.o $(PSX)/vsync/psx/main.o: src/psx/main.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -DSHIP_PSX_FIXED -DSHIP_PSX_DYNAMIC -MMD -MP -c $< -o $@
$(PSX)/interpolated/%.o: src/%.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -DSHIP_PSX_FIXED -DSHIP_PSX_DYNAMIC -MMD -MP -c $< -o $@
# Hold is the original no-interpolation control, with a 30 FPS flip ceiling.
$(PSX)/hold/game/%.o: src/game/%.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -DSHIP_PSX_HOLD -MMD -MP -c $< -o $@
$(PSX)/psx/entry.o $(PSX_STOCK)/psx/entry.o: src/psx/entry.S src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	$(PSX_CC) $(PSX_FLAGS) -c $< -o $@
$(PSX)/ship3out.elf: $(PSX_DYNAMIC_OBJS) $(PSX)/psx/main.o
$(PSX)/unlocked/ship3out.elf: $(PSX_UNLOCKED_OBJS)
$(PSX)/30fps/ship3out.elf: $(PSX_DYNAMIC_OBJS) $(PSX)/30fps/psx/main.o
$(PSX)/interpolated/ship3out.elf: $(PSX_DYNAMIC_OBJS) $(PSX)/interpolated/psx/main.o
$(PSX)/vsync/ship3out.elf: $(PSX_DYNAMIC_OBJS) $(PSX)/vsync/psx/main.o
$(PSX)/hold/ship3out.elf: $(filter-out $(PSX)/psx/main.o $(PSX_TIMING:%=$(PSX)/%.o),$(PSX_OBJS)) \
    $(PSX)/hold/main.o $(PSX_TIMING:%=$(PSX)/hold/%.o)
# Console UI and TTY diagnostics use strings and integers. Keep 64-bit
# formatting, but don't pull picolibc's floating-point conversions into RAM.
$(PSX_IMAGES:=.elf): $(PSX_LD) $(PSX_LIBC)/lib/libc.a
	@$(PSX_CC) $(PSX_FLAGS) -nostdlib $(addprefix -T,$(PSX_LD)) -Wl,--gc-sections,-Map,$(@:.elf=.map) \
	    -Wl,--defsym=vfprintf=__l_vfprintf -o $@ $(filter %.o,$^) -L$(PSX_LIBC)/lib -lc -lgcc
	$(PSX_GCC)/mipsel-none-elf-size $@
$(PSX_IMAGES:=.bin): %.bin: %.elf
	$(PSX_GCC)/mipsel-none-elf-objcopy -O binary -R .frontend -R .boot -R .loader -R .pause -R .results -R .restart $< $@
$(PSX_IMAGES:=.cold): %.cold: %.elf
	$(PSX_GCC)/mipsel-none-elf-objcopy -O binary -j .pause -j .results -j .restart $< $@
$(PSX_IMAGES:=.boot): %.boot: %.elf
	$(PSX_GCC)/mipsel-none-elf-objcopy -O binary -j .boot $< $@
$(PSX_IMAGES:=.loader): %.loader: %.elf
	$(PSX_GCC)/mipsel-none-elf-objcopy -O binary -j .loader $< $@
$(PSX_IMAGES:=.menu): %.menu: %.elf
	$(PSX_GCC)/mipsel-none-elf-objcopy -O binary -j .frontend $< $@
PSX_TRACKS := $(wildcard $(PSX_ASSETS)/files/WIPEOUT*/TRACK*.PBP)
$(PSX)/tracks.stamp: src/psx/pack.py $(PSX_TRACKS)
	python3 $< $(PSX)/tracks $(PSX_TRACKS)
	@touch $@
$(PSX)/font-tool: tools/psx_fonts.c src/game/font_layout.c src/game/texture_unpack.c src/game/resource_lzss.c \
    src/game/cyrillic.h src/game/languages/ru.h src/game/font_cyrillic.h src/game/text_resources.h \
    src/game/text.h src/game/types/glyph.h src/psx/include/psx_fonts.h
	@mkdir -p $(@D)
	$(CC) $(GAME_GRAPHICS_CFLAGS) -O2 $(filter %.c,$^) -o $@
$(PSX_IMAGES:=.iso): %.iso: %.bin %.menu %.boot %.loader %.cold src/psx/disc.py $(PSX_ASSETS)/files/SCES_028.45 \
    $(PSX_ASSETS)/files/WIPEOUT3/NFE.PB $(PSX)/tracks.stamp $(PSX)/font-tool src/psx/pack.py
	python3 src/psx/disc.py $< "$(PSX_ASSETS)/files" $@ $(PSX)/tracks $(PSX)/font-tool
-include $(PSX_OBJS:.o=.d) $(PSX)/unlocked/main.d $(PSX)/hold/main.d $(PSX_TIMING:%=$(PSX)/hold/%.d)
-include $(PSX_STOCK_OBJS:.o=.d) $(PSX)/2mb-30fps/main.d
-include $(PSX_DYNAMIC:%=$(PSX)/interpolated/%.d) $(PSX)/interpolated/psx/main.d $(PSX)/vsync/psx/main.d $(PSX)/30fps/psx/main.d
