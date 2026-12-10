# Native loading callback and its real frame/text/sound dependency closure.
MODERN_LOADING_UNITS := startup_services disc controller_driver loading_screen frame_draw frame_present startup_loading startup_assets frontend_state frontend_race pause_menu nfe_state nfe_save nfe_draw race_setup resident_basics
MODERN_LOADING_UNITS += race_restart race_finish record_name movie_next nfe_pages
MODERN_LOADING_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(MODERN_LOADING_UNITS)))
MODERN_LOADING_HEADERS := src/modern/nfe_draw.h src/modern/nfe_save.h src/modern/nfe_state.h src/modern/startup_services.h src/modern/disc.h src/modern/controller_driver.h src/psyz/pad_native.h src/modern/pause_menu.h src/modern/frontend_race.h src/modern/frontend_state.h src/modern/startup_assets.h src/modern/startup_loading.h src/modern/loading_screen.h src/modern/frame_present.h src/modern/resource_runtime.h src/modern/frame.h src/modern/display.h src/modern/text.h $(SPU_STATE_HEADERS)
MODERN_LOADING_HEADERS += src/modern/race_restart.h src/modern/race_finish.h src/modern/record_name.h src/modern/movie_stream.h src/modern/nfe_pages.h
MODERN_LOADING_OBJS := $(addprefix $(BUILD)/modern/loading/,$(addsuffix .o,$(MODERN_LOADING_UNITS)))
$(MODERN_LOADING_OBJS): $(BUILD)/modern/loading/%.o: src/modern/%.c $(MODERN_LOADING_HEADERS) src/modern/loading_screen.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(BUILD)/modern/loading-screen.a: $(MODERN_LOADING_OBJS)
	rm -f $@
	$(AR) rcs $@ $^
all: $(BUILD)/modern/loading-screen.a
-include $(MODERN_LOADING_OBJS:.o=.d)

LOADING_TEST_LIBS := $(BUILD)/modern/loading-screen.a $(BUILD)/modern/cd-stream.a $(BUILD)/modern/camera.a $(BUILD)/modern/sound-game.a $(GAME_TEST_LIBS) $(BUILD)/modern/sound-state.a $(BUILD)/modern/sound-reverb.a $(SOUND_INIT_LIBS)
$(BUILD)/modern/check-loading-screen-sanitize $(BUILD)/modern/check-loading-screen: tests/modern_startup.inc tests/modern_services.inc tests/modern_race_samples.inc tests/modern_frontend_race.inc tests/modern_pause.inc
$(BUILD)/modern/check-loading-screen-sanitize $(BUILD)/modern/check-loading-screen: tests/roster_capture.h $(SEMANTIC_HEADERS)
$(BUILD)/modern/check-loading-screen-sanitize $(BUILD)/modern/check-loading-screen: tests/modern_race_restart.inc
$(BUILD)/modern/check-loading-screen-sanitize $(BUILD)/modern/check-loading-screen: tests/modern_race_finish.inc
$(BUILD)/modern/check-loading-screen-sanitize $(BUILD)/modern/check-loading-screen: tests/modern_record_name.inc
LOADING_SANITIZE_SRCS := $(sort $(MODERN_LOADING_SRCS) src/modern/sound_init.c $(SPU_COMMON_SOURCE) src/modern/model_instance_clone.c $(GAME_SANITIZE_SRCS) $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SPU_VOICE_SOURCE) src/spu.c)
LOADING_SANITIZE_SRCS += src/modern/resident_game.c src/modern/pickup_cancel.c src/psyz/cd_stream.c
$(BUILD)/modern/check-loading-screen-sanitize: $(CD_STREAM_VENDOR) src/psyz/cd_stream.h
$(BUILD)/modern/check-loading-screen: tests/modern_game.c $(MODERN_LOADING_HEADERS) $(LOADING_TEST_LIBS) $(BUILD)/config.o src/spu.c src/modern/loading_screen.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) -DSHIP_LOADING_SCREEN $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp0 -Wl,--wrap=spu_write_reg -o $@ $< $(BUILD)/config.o $(call GROUP_LIBS,$(LOADING_TEST_LIBS)) src/spu.c $(SDL_LIBS)
$(BUILD)/modern/check-loading-screen-sanitize: tests/modern_game.c $(MODERN_LOADING_HEADERS) $(LOADING_SANITIZE_SRCS) $(GAME_FIXTURE_LIBS) $(BUILD)/modern/model-instances.a $(BUILD)/modern/psyz.a $(BUILD)/config.o src/modern/loading_screen.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) -I$(PSYZ)/decomp/src/libspu -DSHIP_LOADING_SCREEN $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp0 -Wl,--wrap=spu_write_reg -o $@ $< $(LOADING_SANITIZE_SRCS) $(BUILD)/config.o $(call GROUP_LIBS,$(GAME_FIXTURE_LIBS) $(BUILD)/modern/model-instances.a $(BUILD)/modern/psyz.a) $(SDL_LIBS) -lm
check-modern-loading-screen: $(BUILD)/modern/check-loading-screen-sanitize $(BUILD)/modern/check-loading-screen
	$(call RUN_CAPTURE,$(BUILD)/modern/check-loading-screen,$(BUILD)/modern/loading-screen-native.bin,loading-screen.bin,loading)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-loading-screen-sanitize,$(BUILD)/modern/loading-screen-sanitize.bin,loading-screen.bin,loading)
check-modern-checks: check-modern-loading-screen
CONTROLLER_DRIVER_FLAGS := -Wl,--wrap=PadGetState -Wl,--wrap=PadSetActAlign
$(BUILD)/modern/check-controller-driver: tests/controller_driver.c $(MODERN_LOADING_HEADERS) $(LOADING_TEST_LIBS) src/modern/loading_screen.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) $(CONTROLLER_DRIVER_FLAGS) -o $@ $< -Wl,--start-group $(LOADING_TEST_LIBS) -Wl,--end-group
$(BUILD)/modern/check-controller-driver-sanitize: tests/controller_driver.c src/modern/controller_driver.c $(MODERN_LOADING_HEADERS) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) $(LOADING_TEST_LIBS) src/modern/loading_screen.mk Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer $(CONTROLLER_DRIVER_FLAGS) -o $@ $< src/modern/controller_driver.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) -Wl,--start-group $(LOADING_TEST_LIBS) -Wl,--end-group
check-controller-driver: $(BUILD)/modern/check-controller-driver-sanitize $(BUILD)/modern/check-controller-driver
	$(BUILD)/modern/check-controller-driver $(BUILD)/modern/controller-driver-native.bin
	tools/check_capture.sh $(BUILD)/modern/controller-driver-native.bin controller-driver.bin
	$(BUILD)/modern/check-controller-driver-sanitize $(BUILD)/modern/controller-driver-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/controller-driver-sanitize.bin controller-driver.bin
check-modern-checks: check-controller-driver
NFE_STATE_CFLAGS := $(MODERN_GRAPHICS_CFLAGS) -I$(PSYZ)/decomp/src/libgpu
NFE_STATE_SRCS := src/gte.c src/modern/nfe_draw.c src/modern/effect_flat_line.c src/modern/race_setup.c src/modern/effect_random.c src/modern/nfe_save.c src/modern/texture_upload.c src/modern/graphics_state.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/modern/nfe_state.c src/modern/challenge_track.c src/modern/text_map_symbols.c \
    src/modern/code_flags_set.c src/modern/progression_unlock.c src/modern/nfe_pages.c src/modern/challenge_track_order.c \
    src/modern/racer_primary.c src/modern/racer_secondary.c \
    src/modern/archive.c src/modern/resource_lzss.c \
    $(MODERN_FRAME_SRCS) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT)
NFE_STATE_HEADERS := src/modern/game_scalars.h src/modern/nfe_draw.h src/modern/frontend_race.h src/modern/frontend_state.h src/modern/effects.h src/modern/nfe_save.h src/modern/nfe_state.h src/modern/control_map.h src/modern/game/player_profile.h \
    src/modern/game/code_state.h src/modern/game/roster_entry.h src/modern/progression.h src/modern/nfe_pages.h src/modern/race_selection.h
$(BUILD)/modern/check-nfe-state: tests/nfe_state.c $(NFE_STATE_HEADERS) $(NFE_STATE_SRCS) src/modern/loading_screen.mk Makefile
	$(CC) $(NFE_STATE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(NFE_STATE_SRCS) $(TEST_ASSETS_LINK)
$(BUILD)/modern/check-nfe-state-sanitize: tests/nfe_state.c $(NFE_STATE_HEADERS) $(NFE_STATE_SRCS) src/modern/loading_screen.mk Makefile
	$(CC) $(NFE_STATE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(NFE_STATE_SRCS) $(TEST_ASSETS_LINK)
NFE_STATE_TARGETS := $(addprefix $(BUILD)/modern/check-nfe-state,-sanitize) $(BUILD)/modern/check-nfe-state
$(NFE_STATE_TARGETS): tests/nfe_save.inc tests/nfe_draw.inc tests/nfe_card.inc tests/nfe_pages.inc | $(BUILD)/modern
$(NFE_STATE_TARGETS): tests/roster_capture.h $(SEMANTIC_HEADERS)
$(NFE_STATE_TARGETS): LDFLAGS += -Wl,--wrap=gpu_gp0
check-nfe-state: $(NFE_STATE_TARGETS)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-nfe-state,$(BUILD)/modern/nfe-native.bin,nfe.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-nfe-state-sanitize,$(BUILD)/modern/nfe-sanitize.bin,nfe.bin)
check-modern-checks: check-nfe-state
.PHONY: check-modern-loading-screen check-controller-driver check-nfe-state

check-modern-race-restart: $(BUILD)/modern/check-loading-screen $(BUILD)/modern/check-loading-screen-sanitize
	$(call RUN_CAPTURE,$(BUILD)/modern/check-loading-screen,$(BUILD)/modern/race-restart-native.bin,race-restart.bin,restart)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-loading-screen-sanitize,$(BUILD)/modern/race-restart-sanitize.bin,race-restart.bin,restart)
check-modern-checks: check-modern-race-restart
.PHONY: check-modern-race-restart

check-modern-race-finish: $(BUILD)/modern/check-loading-screen $(BUILD)/modern/check-loading-screen-sanitize
	$(BUILD)/modern/check-loading-screen $(BUILD)/modern/race-finish-native.bin finish
	tools/check_capture.sh $(BUILD)/modern/race-finish-native.bin race-finish.bin
	$(BUILD)/modern/check-loading-screen-sanitize $(BUILD)/modern/race-finish-sanitize.bin finish
	tools/check_capture.sh $(BUILD)/modern/race-finish-sanitize.bin race-finish.bin
check-modern-checks: check-modern-race-finish
.PHONY: check-modern-race-finish

check-modern-record-name: $(BUILD)/modern/check-loading-screen $(BUILD)/modern/check-loading-screen-sanitize
	$(call RUN_CAPTURE,$(BUILD)/modern/check-loading-screen,$(BUILD)/modern/record-name-native.bin,record-name.bin,name)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-loading-screen-sanitize,$(BUILD)/modern/record-name-sanitize.bin,record-name.bin,name)
check-modern-checks: check-modern-record-name
.PHONY: check-modern-record-name
