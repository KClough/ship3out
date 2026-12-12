# Native game entry (retail main 80116128) and staged boot captures.
GAME_MAIN_UNITS := game_main game_state game_frontend game_frontend_draw game_frontend_input game_race game_race_loop game_race_menu game_race_physics game_race_draw game_race_trails game_music game_movie nfe_cards executable_data port_settings settings_game
GAME_MAIN_UNITS += time_trial race_entry recording_browser cdda music_playlist music_decode
ifeq ($(findstring emcc,$(CC)),)
GAME_MAIN_UNITS += music_source
MUSIC_SOURCE_SRCS := src/modern/music_source.c
endif
GAME_MAIN_HEADERS := src/modern/game_main.h src/modern/game_state.h src/modern/game_race.h src/modern/game_race_menu.h src/modern/nfe_runtime.h src/modern/nfe_cards.h src/modern/executable_data.h src/modern/cpu_profile.h src/modern/race_entry.h src/psyz/card.h $(MODERN_LOADING_HEADERS)
GAME_MAIN_OBJS := $(addprefix $(BUILD)/modern/game-main/,$(addsuffix .o,$(GAME_MAIN_UNITS)))
$(addprefix $(BUILD)/modern/game-main/,music_playlist.o music_decode.o music_source.o): GAME_UNIT_CFLAGS += $(SDL_CFLAGS)
$(BUILD)/modern/game-main/music_decode.o: GAME_UNIT_CFLAGS += $(MUSIC_CPPFLAGS) $(MUSIC_DECODER_CFLAGS)
$(GAME_MAIN_OBJS): $(BUILD)/modern/game-main/%.o: src/modern/%.c $(GAME_MAIN_HEADERS) src/modern/game_main.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) -Ithird_party $(GAME_UNIT_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(BUILD)/modern/game-main/music_decode.o: $(MUSIC_CONFIG)
$(BUILD)/modern/game-main.a: $(GAME_MAIN_OBJS)
	rm -f $@
	$(AR) rcs $@ $^
all: $(BUILD)/modern/game-main.a
-include $(GAME_MAIN_OBJS:.o=.d)

GAME_MAIN_LIBS := $(BUILD)/modern/game-main.a $(LOADING_TEST_LIBS) $(MODEL_INSTANCE_LIBS) $(BUILD)/modern/billboards.a $(BUILD)/modern/event-scene-step.a $(EVENT_LIFECYCLE_LIBS) $(BUILD)/modern/effect-construction.a $(BUILD)/modern/game-movie-core.a $(BUILD)/modern/vlc.a
GAME_MAIN_HOST := src/spu.c src/log.c $(MUSIC_FLAC_SRC)
GAME_MAIN_RASTER := src/modern/raster_worker.c

MUSIC_TEST_SRCS := tests/music.c src/modern/music_playlist.c src/modern/music_decode.c src/modern/cdda.c src/log.c $(MUSIC_FLAC_SRC) $(MUSIC_SOURCE_SRCS)
MUSIC_TEST_HEADERS := src/modern/music_playlist.h src/modern/music_decode.h src/modern/music_source.h src/modern/cdda.h include/wipe/log.h
ifeq ($(MUSIC_CODECS),1)
MUSIC_TEST_HEADERS += third_party/dr_flac.h
endif
$(BUILD)/modern/check-music: $(MUSIC_TEST_SRCS) $(MUSIC_TEST_HEADERS) $(MUSIC_CONFIG) src/modern/game_main.mk
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) -Ithird_party $(SDL_CFLAGS) $(MUSIC_CPPFLAGS) $(MUSIC_DECODER_CFLAGS) \
	    $(CFLAGS) $(LDFLAGS) -o $@ $(MUSIC_TEST_SRCS) $(SDL_LIBS) $(MUSIC_DECODER_LIBS) -lm
.PHONY: check-music
check-music: $(BUILD)/modern/check-music
	$<
check-modern-checks: check-music

.PHONY: check-raster-worker
$(BUILD)/modern/check-raster-worker: tests/raster_worker.c src/modern/raster_worker.c src/modern/raster_worker.h src/gpu.c include/wipe/gpu.h
	mkdir -p $(dir $@)
	$(CC) $(WARN) $(CPPFLAGS) -Isrc/modern $(CFLAGS) $(LDFLAGS) -pthread -o $@ tests/raster_worker.c src/modern/raster_worker.c src/gpu.c
check-raster-worker: $(BUILD)/modern/check-raster-worker
	SHIP3OUT_RASTER_THREADS=1 $< 1
	SHIP3OUT_RASTER_THREADS=2 $< 2
	SHIP3OUT_RASTER_THREADS=4 $< 4
	SHIP3OUT_RASTER_THREADS=8 $< 8
	SHIP3OUT_RASTER_THREADS=16 $< 16
	env -u SHIP3OUT_RASTER_THREADS $< auto
check-modern-checks: check-raster-worker

$(BUILD)/modern/game-movie-core.a: $(BUILD)/modern/game-main/mdec.o $(BUILD)/modern/game-main/str.o
	rm -f $@
	$(AR) rcs $@ $^
$(BUILD)/modern/game-main/mdec.o: src/modern/mdec.c src/modern/mdec.h Makefile src/modern/game_main.mk
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -c -o $@ $<
$(BUILD)/modern/game-main/str.o: src/modern/str.c src/modern/str.h src/modern/cd.h Makefile src/modern/game_main.mk
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -c -o $@ $<

# Standalone native-width machine. No guest linker script.
.PHONY: machine-m
machine-m: $(BUILD)/ship3out-machine-m

$(BUILD)/ship3out-machine-m: $(GAME_MAIN_RASTER) src/modern/raster_worker.h
$(BUILD)/ship3out-machine-m: src/modern/machine_main.c src/modern/machine_process.c src/modern/game_stack.c src/modern/semantic_native.c src/semantic_registry.c $(GAME_MAIN_LIBS) $(GAME_MAIN_HEADERS) $(GAME_MAIN_HOST) include/wipe/semantic.h include/wipe/semantic_fields.h include/wipe/semantic_pools.h include/wipe/dev.h include/wipe/link.h include/wipe/machine_m.h include/wipe/platform.h src/modern/game_stack.h src/modern/semantic_native.h src/modern/game_main.mk Makefile
$(BUILD)/ship3out-machine-m: $(BUILD)/demo.o $(DISC_IMAGE_OBJS) $(BUILD)/config.o
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(SDL_CFLAGS) -Ithird_party $(CFLAGS) $(LDFLAGS) -pthread -o $@ src/modern/machine_main.c $(GAME_MAIN_RASTER) src/modern/machine_process.c src/modern/game_stack.c src/modern/semantic_native.c src/semantic_registry.c $(call GROUP_LIBS,$(GAME_MAIN_LIBS)) $(GAME_MAIN_HOST) $(BUILD)/demo.o $(DISC_IMAGE_OBJS) $(TEST_ASSETS_LINK) $(DISC_FLAC_LIBS) $(MUSIC_DECODER_LIBS) -lm

# M as a thread of the window: the same sources, compiled as M, without the
# process main. The window's own log, registry and SPU objects serve both.
WINDOW_M_SRCS := src/modern/machine_main.c src/modern/game_stack.c src/modern/semantic_native.c $(MUSIC_FLAC_SRC)
WINDOW_M_SRCS += $(GAME_MAIN_RASTER)
ifneq ($(findstring emcc,$(CC)),)
WINDOW_M_SRCS += src/web/asset.c
endif
WINDOW_M_OBJS := $(patsubst src/%.c,$(BUILD)/window-m/%.o,$(WINDOW_M_SRCS))
$(WINDOW_M_OBJS): $(BUILD)/window-m/%.o: src/%.c $(GAME_MAIN_HEADERS) src/modern/game_main.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(SDL_CFLAGS) -Ithird_party $(CFLAGS) -MMD -MP -c -o $@ $<
-include $(WINDOW_M_OBJS:.o=.d)
$(BUILD)/ship3out: $(WINDOW_M_OBJS) $(GAME_MAIN_LIBS)

# Floating-point parity: every target must print the x86-64 build's digest.
# Each unit includes one game source to drive its static helpers.
FP_PARITY_UNITS := 0 1 2 3 4 5 6
FP_PARITY_OBJS := $(FP_PARITY_UNITS:%=$(BUILD)/modern/fp-parity-units/unit%.o)
$(FP_PARITY_OBJS): $(BUILD)/modern/fp-parity-units/unit%.o: tests/fp_parity.c $(GAME_MAIN_HEADERS) src/modern/game_main.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) -Ithird_party $(CFLAGS) -DFP_PARITY_UNIT=$* -MMD -MP -c -o $@ $<
-include $(FP_PARITY_OBJS:.o=.d)
$(BUILD)/modern/fp-parity: $(FP_PARITY_OBJS) $(GAME_MAIN_LIBS) src/spu.c
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(FP_PARITY_OBJS) \
	    $(call GROUP_LIBS,$(GAME_MAIN_LIBS)) src/spu.c -lm
.PHONY: fp-parity
fp-parity: $(BUILD)/modern/fp-parity
	$<

.PHONY: check-game-stack
$(BUILD)/modern/check-game-stack: tests/game_stack.c src/modern/game_stack.c src/modern/game_stack.h src/modern/ship_abort.h | $(BUILD)/modern
	$(CC) $(WARN) -Isrc/modern $(CFLAGS) $(LDFLAGS) -o $@ $(filter %.c,$^)
check-game-stack: $(BUILD)/modern/check-game-stack
	$<
check-modern-checks: check-game-stack

# Both sides play race1.dmo's frontend presses through the same reader.
GAME_BOOT_STAGES := boot startup frontend pages assets init poll draw entry idle start speed class track team grid trails begin scene prepare restart input ships progress finish post effects world view projection worlddraw hud shipdraw shadows trailupdate viewobjects vieweffects traildraw viewtail viewflush framepresent
GAME_BOOT_SPLIT_STAGES := split split-eliminator split-legacy
$(BUILD)/modern/check-game-boot: tests/game_boot.c tests/frontend_cards.inc tests/frontend_music.inc tests/frontend_movies.inc tests/frontend_split.inc $(GAME_MAIN_LIBS) $(GAME_MAIN_HEADERS) $(GAME_MAIN_HOST) src/demo.c include/wipe/race_action_pad.h src/modern/game_main.mk Makefile $(DISC_IMAGE_OBJS) $(BUILD)/config.o
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(SDL_CFLAGS) -Ithird_party $(CFLAGS) $(LDFLAGS) -o $@ $< $(call GROUP_LIBS,$(GAME_MAIN_LIBS)) $(GAME_MAIN_HOST) src/demo.c $(DISC_IMAGE_OBJS) $(TEST_ASSETS_LINK) $(DISC_FLAC_LIBS) $(MUSIC_DECODER_LIBS) -lm
$(BUILD)/modern/check-game-boot: tests/roster_capture.h $(SEMANTIC_HEADERS)
ifneq ($(strip $(DISC_IMAGE_OBJS)),)
.PHONY: check-disc-image
check-disc-image: $(BUILD)/ship3out $(BUILD)/modern/check-game-boot
	tools/check_disc_image.sh "$(IMAGE)" "$(BUILD)"
.PHONY: check-disc-zip
check-disc-zip: $(BUILD)/ship3out
	python3 tests/disc_zip.py $<
endif
check-game-boot: $(BUILD)/modern/check-game-boot
	set -e; for stage in $(GAME_BOOT_STAGES) cards music movies updates detached-actions; do \
	    capture=$(BUILD)/modern/game-$$stage-native.bin; \
	    case " $(GAME_BOOT_STAGES) " in *" $$stage "*) compare="tools/check_capture.sh $$capture game-$$stage.bin";; *) compare=:;; esac; \
	    $(call RUN_ASSET_CHECK,$(BUILD)/modern/check-game-boot $$stage $$capture,$$compare); \
	    [ ! -e $(SKIPPED_CHECKS)/$@ ] || break; \
	done
check-game-boot-split: $(BUILD)/modern/check-game-boot
	set -e; for stage in $(GAME_BOOT_SPLIT_STAGES); do \
	    $(call RUN_ASSET_CHECK,$< $$stage $(BUILD)/modern/game-$$stage-native.bin); \
	    [ ! -e $(SKIPPED_CHECKS)/$@ ] || break; \
	done
check-modern-checks: check-game-boot check-game-boot-split
.PHONY: check-game-boot check-game-boot-split

$(BUILD)/modern/check-semantic-native: tests/semantic_native.c src/modern/semantic_native.c src/semantic_registry.c $(BUILD)/demo.o src/modern/semantic_native.h $(GAME_MAIN_LIBS) $(GAME_MAIN_HEADERS) $(GAME_MAIN_HOST) $(wildcard include/wipe/semantic*.h) src/modern/game_main.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) -Ithird_party $(CFLAGS) $(LDFLAGS) -o $@ tests/semantic_native.c src/modern/semantic_native.c src/semantic_registry.c $(call GROUP_LIBS,$(GAME_MAIN_LIBS)) $(GAME_MAIN_HOST) $(BUILD)/demo.o $(SDL_LIBS) $(MUSIC_DECODER_LIBS) -lm
check-semantic-native: $(BUILD)/modern/check-semantic-native
	$<
check-semantic: check-semantic-native
.PHONY: check-semantic-native
