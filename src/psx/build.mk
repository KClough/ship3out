# Bare metal. Keep the SDK and linker out of desktop builds.
PSX := $(BUILD)/psx
PSX_IMAGE := $(PSX)/ship3out
PSX_ASSETS ?= $(or $(XDG_DATA_HOME),$(HOME)/.local/share)/ship3out/assets
PSX_GCC ?= $(abspath $(PSX)/gcc/bin)
PSX_CC := $(PSX_GCC)/mipsel-none-elf-gcc
PSX_LIBC := $(abspath $(PSX)/libc)
PSX_FLAGS := -march=r3000 -msoft-float -mno-abicalls -fno-pic -G0 -mno-check-zero-division \
    -O3 -flto=auto -ffunction-sections -fdata-sections -fwrapv -fno-strict-aliasing \
    -std=gnu11 -DSHIP_PSX -D__psyz -DPSYZ_RAW_GPU -DPSYZ_RETAIL_LAYOUT \
    -isystem $(PSX_LIBC)/include -Isrc/psx/include -Ithird_party/psyz/psyz/include \
    -Iinclude -Isrc/game/types -Isrc/game -Isrc/psyz -I$(BUILD)/languages
PSX_HOST := sim_main sim_input machine_main machine_process game_stack semantic_native raster_worker disc file_backend \
    music_playlist music_decode music_source cdda recording_browser game_movie mdec str frame_redraw scene_record gpu_footer_data
PSX_HOST += archive_open language_select font_layout circuit_triangles port_settings
PSX_SRCS := $(filter-out $(addprefix src/game/,$(addsuffix .c,$(PSX_HOST))),$(wildcard src/game/*.c src/game/data/*.c)) \
    $(wildcard src/psx/*.c)
PSX_OBJS := $(PSX)/psx/entry.o $(PSX_SRCS:src/%.c=$(PSX)/%.o)
PSX_LD := $(wildcard src/psx/*.ld)

# Keep the hot race kernels at -O3 through LTO. Size-optimize everything else.
PSX_HOT := renderer renderer_clip model_renderer game_world billboards_submit \
    game_race_physics ai_control physics_step wall_contact \
    game_models game_race_draw game_race_trails ship_collision \
    ship_orientation transform_rotation transform_camera_rotation section_projection \
    scene_submit effect_rotation effect_trail_points effect_oriented_points effect_walk_section \
    events event_operation effect_flare
$(filter-out $(PSX_HOT:%=$(PSX)/game/%.o),$(PSX_OBJS)): private PSX_FLAGS += -Os
# Jump tables cannot refer into overlays.
$(PSX)/psx/main.o: private PSX_FLAGS += -fno-jump-tables
$(PSX)/psx/movies.o: private PSX_FLAGS += -fno-lto
$(PSX_IMAGE).elf: private PSX_FLAGS += -fno-peel-loops -fno-unswitch-loops -fno-ipa-cp-clone

.PHONY: psx psx-chd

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
$(PSX)/psx/entry.o: src/psx/entry.S src/psx/build.mk | $(PSX_LIBC)/lib/libc.a
	@mkdir -p $(@D)
	$(PSX_CC) $(PSX_FLAGS) -c $< -o $@
# Console UI and TTY diagnostics use strings and integers. Keep 64-bit
# formatting, but don't pull picolibc's floating-point conversions into RAM.
$(PSX_IMAGE).elf: $(PSX_OBJS) $(PSX_LD) $(PSX_LIBC)/lib/libc.a
	@$(PSX_CC) $(PSX_FLAGS) -nostdlib $(addprefix -T,$(PSX_LD)) \
	    -Wl,--gc-sections,-Map,$(@:.elf=.map) \
	    -Wl,--defsym=vfprintf=__l_vfprintf -o $@ $(filter %.o,$^) -L$(PSX_LIBC)/lib -lc -lgcc
	$(PSX_GCC)/mipsel-none-elf-size $@
$(PSX_IMAGE).program: $(PSX_IMAGE).elf
	$(PSX_GCC)/mipsel-none-elf-objcopy -O binary -R .frontend -R .boot -R .loader -R .race_extra $< $@
$(PSX_IMAGE).extra: $(PSX_IMAGE).elf
	$(PSX_GCC)/mipsel-none-elf-objcopy -O binary -j .race_extra $< $@
$(PSX_IMAGE).boot: $(PSX_IMAGE).elf
	$(PSX_GCC)/mipsel-none-elf-objcopy -O binary -j .boot $< $@
$(PSX_IMAGE).loader: $(PSX_IMAGE).elf
	$(PSX_GCC)/mipsel-none-elf-objcopy -O binary -j .loader $< $@
$(PSX_IMAGE).menu: $(PSX_IMAGE).elf
	$(PSX_GCC)/mipsel-none-elf-objcopy -O binary -j .frontend $< $@
# Import switches can replace the entire set with older files. Compare both
# names and contents, leaving the timestamp alone for an unchanged import.
PSX_TRACKS := "$(PSX_ASSETS)/files"/WIPEOUT*/TRACK*.PBP
.PHONY: psx-tracks-force
$(PSX)/tracks.inputs: psx-tracks-force
	@mkdir -p $(@D)
	@cksum $(PSX_TRACKS) > $@.tmp
	@if cmp -s $@.tmp $@; then rm $@.tmp; else mv $@.tmp $@; fi
$(PSX)/tracks.stamp: src/psx/pack.py $(PSX)/tracks.inputs
	python3 $< $(PSX)/tracks $(PSX_TRACKS)
	@touch $@
$(PSX)/font-tool: tools/psx_fonts.c src/game/font_layout.c src/game/texture_unpack.c src/game/resource_lzss.c \
    src/game/cyrillic.h src/game/language_catalog.h src/game/languages/catalog.inc src/game/languages/cyrillic.inc \
    src/game/font_metrics.h src/game/font_cyrillic.h src/game/text_resources.h \
    src/game/text.h src/game/types/glyph.h src/psx/include/psx_fonts.h
	@mkdir -p $(@D)
	$(CC) $(GAME_GRAPHICS_CFLAGS) -O2 $(filter %.c,$^) -o $@
PSX_MOVIES := $(addprefix $(PSX_ASSETS)/files/,PSYG.STR PSYGLEED.STR WO3.STR)
$(PSX)/data.iso: $(addprefix $(PSX_IMAGE).,program menu boot loader extra) src/psx/disc.py $(PSX_ASSETS)/files/SCES_028.45 \
    $(PSX_MOVIES) src/psx/movies.py src/psx/boot_logo.py $(LANGUAGE_INPUTS) \
    $(PSX_ASSETS)/files/WIPEOUT3/NFE.PB $(PSX)/tracks.stamp $(PSX)/font-tool src/psx/pack.py
	python3 -B src/psx/disc.py $< "$(PSX_ASSETS)/files" $@ $(PSX)/tracks $(PSX)/font-tool

$(PSX)/sector-tool: tools/psx_sectors.c $(CHDR_SRC)/unity.c
	@mkdir -p $(@D)
	$(CC) -O2 $(CHDR_CPPFLAGS) $< $(CHDR_SRC)/src/libchdr_cdrom.c -o $@

# The manifest names audio files with spaces. Check their timestamps in
# Python rather than passing filenames through make's word splitting.
PSX_DISC_INPUTS := $(PSX)/data.iso $(PSX_ASSETS)/manifest.txt $(PSX)/sector-tool
psx psx-chd: $(PSX_DISC_INPUTS) src/psx/cue.py
	python3 src/psx/cue.py $(PSX_DISC_INPUTS) $(PSX_IMAGE).$(if $(filter psx,$@),cue,chd)
ifneq ($(filter psx,$(MAKECMDGOALS)),)
psx-chd: | psx
endif

-include $(PSX_OBJS:.o=.d)
