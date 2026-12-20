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
PSX_HOST += archive_open language_select circuit_points circuit_triangles port_settings
PSX_SRCS := $(filter-out $(addprefix src/game/,$(addsuffix .c,$(PSX_HOST))),$(wildcard src/game/*.c src/game/data/*.c)) \
    $(wildcard src/psx/*.c)
PSX_OBJS := $(PSX)/psx/entry.o $(PSX_SRCS:src/%.c=$(PSX)/%.o)
# Keep the per-frame simulation and geometry kernels at -O3. Size-optimize
# code that runs at startup, on load or in the frontend.
PSX_COLD := $(filter $(PSX)/game/frontend% $(PSX)/game/game_frontend% $(PSX)/game/nfe% \
    $(PSX)/game/startup% $(PSX)/game/card% $(PSX)/game/heap_% $(PSX)/game/archive% \
    $(PSX)/game/port_settings% $(PSX)/game/game_race_menu.o $(PSX)/game/progression% \
    $(PSX)/game/game_main.o $(PSX)/game/game_race.o $(PSX)/game/model_loader.o \
    $(PSX)/game/animation_assets.o $(PSX)/game/texture_% $(PSX)/game/scene_models.o \
    $(PSX)/game/race_assets% $(PSX)/game/circuit_config% \
    $(PSX)/game/circuit_sections.o $(PSX)/game/circuit_objects.o $(PSX)/game/circuit_laps.o \
    $(PSX)/game/recording% $(PSX)/game/challenge% $(PSX)/game/standings% $(PSX)/game/pause% \
    $(PSX)/game/menu_% $(PSX)/game/race_result% $(PSX)/game/race_models_build.o \
    $(PSX)/game/%_init.o $(PSX)/game/%_load.o $(PSX)/game/%_reset.o \
    $(PSX)/game/music% $(PSX)/game/text_% \
    $(PSX)/psx/archive_open.o $(PSX)/psx/cd.o,$(PSX_OBJS))
$(PSX_COLD): private PSX_FLAGS += -Os
# LTO otherwise inlines the loaders and pause screens back into the main loop.
$(PSX)/psx/main.o $(PSX)/unlocked/main.o $(PSX)/hold/main.o $(PSX)/30fps/psx/main.o: private PSX_FLAGS += -Os
# Never inline an overlay into the resident DMA handoff.
$(PSX)/psx/cold.o: private PSX_FLAGS += -Os -fno-lto
PSX_LD := $(wildcard src/psx/*.ld)
PSX_IMAGES := $(PSX)/ship3out $(PSX)/unlocked/ship3out $(PSX)/30fps/ship3out $(PSX)/hold/ship3out
PSX_UNLOCKED_OBJS := $(subst $(PSX)/psx/main.o,$(PSX)/unlocked/main.o,$(PSX_OBJS))
PSX_CAPPED := psx/main game/frame_vblank game/frame_wait
PSX_CAPPED_OBJS := $(filter-out $(PSX_CAPPED:%=$(PSX)/%.o),$(PSX_OBJS)) \
    $(PSX_CAPPED:%=$(PSX)/30fps/%.o)

.PHONY: psx psx-unlocked psx-30fps psx-hold
psx: $(PSX)/ship3out.iso
# Benchmark only: race display flips on DMA completion, not every two fields.
psx-unlocked: $(PSX)/unlocked/ship3out.iso
# Both use fixed PAL gameplay. Hold leaves the previous page on scanout.
psx-30fps: $(PSX)/30fps/ship3out.iso
psx-hold: $(PSX)/hold/ship3out.iso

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
$(PSX)/unlocked/main.o: src/psx/main.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -DSHIP_PSX_UNLOCKED -MMD -MP -c $< -o $@
$(PSX)/hold/main.o: src/psx/main.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -DSHIP_PSX_FIXED -MMD -MP -c $< -o $@
$(PSX)/30fps/%.o: src/%.c src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	@$(PSX_CC) $(PSX_FLAGS) -DSHIP_PSX_FIXED -DSHIP_PSX_30FPS -MMD -MP -c $< -o $@
$(PSX)/psx/entry.o: src/psx/entry.S src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	$(PSX_CC) $(PSX_FLAGS) -c $< -o $@
$(PSX)/ship3out.elf: $(PSX_OBJS)
$(PSX)/unlocked/ship3out.elf: $(PSX_UNLOCKED_OBJS)
$(PSX)/30fps/ship3out.elf: $(PSX_CAPPED_OBJS)
$(PSX)/hold/ship3out.elf: $(subst $(PSX)/30fps/psx/main.o,$(PSX)/hold/main.o,$(PSX_CAPPED_OBJS))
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
$(PSX_IMAGES:=.iso): %.iso: %.bin %.menu %.boot %.loader %.cold src/psx/disc.py $(PSX_ASSETS)/files/SCES_028.45 \
    $(PSX_ASSETS)/files/WIPEOUT3/NFE.PB $(PSX)/tracks.stamp
	python3 src/psx/disc.py $< "$(PSX_ASSETS)/files" $@ $(PSX)/tracks
-include $(PSX_OBJS:.o=.d) $(PSX)/unlocked/main.d $(PSX)/hold/main.d $(PSX_CAPPED:%=$(PSX)/30fps/%.d)
