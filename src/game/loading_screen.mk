# Native loading callback and its real frame/text/sound dependency closure.
GAME_LOADING_UNITS := startup_services disc controller_driver loading_screen frame_draw frame_present startup_loading startup_assets frontend_state frontend_race pause_menu nfe_state nfe_save nfe_draw race_setup resident_basics
GAME_LOADING_UNITS += race_restart race_finish record_name movie_next nfe_pages port_text
PORT_TEXT_HEADERS := src/game/port_text.h src/game/frontend_language.h src/game/cyrillic.h \
    src/game/languages/keys.inc $(wildcard src/game/languages/*.h)
GAME_LOADING_SRCS := $(addprefix src/game/,$(addsuffix .c,$(GAME_LOADING_UNITS)))
GAME_LOADING_HEADERS := src/game/nfe_draw.h src/game/nfe_save.h src/game/nfe_state.h src/game/startup_services.h src/game/disc.h src/game/controller_driver.h src/psyz/pad_native.h src/game/pause_menu.h src/game/frontend_race.h src/game/frontend_state.h src/game/startup_assets.h src/game/startup_loading.h src/game/loading_screen.h src/game/frame_present.h src/game/resource_runtime.h src/game/frame.h src/game/display.h src/game/text.h $(SPU_STATE_HEADERS)
GAME_LOADING_HEADERS += src/game/race_restart.h src/game/race_finish.h src/game/record_name.h src/game/movie_stream.h src/game/nfe_pages.h
GAME_LOADING_OBJS := $(addprefix $(BUILD)/game/loading/,$(addsuffix .o,$(GAME_LOADING_UNITS)))
$(GAME_LOADING_OBJS): $(BUILD)/game/loading/%.o: src/game/%.c $(GAME_LOADING_HEADERS) src/game/loading_screen.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(BUILD)/game/loading-screen.a: $(GAME_LOADING_OBJS)
	rm -f $@
	$(AR) rcs $@ $^
all: $(BUILD)/game/loading-screen.a
-include $(GAME_LOADING_OBJS:.o=.d)

LOADING_TEST_LIBS := $(BUILD)/game/loading-screen.a $(BUILD)/game/cd-stream.a $(BUILD)/game/camera.a $(BUILD)/game/sound-game.a $(GAME_TEST_LIBS) $(BUILD)/game/sound-state.a $(BUILD)/game/sound-reverb.a $(SOUND_INIT_LIBS)
$(BUILD)/game/check-loading-screen-sanitize $(BUILD)/game/check-loading-screen: tests/game_startup.inc tests/game_services.inc tests/game_race_samples.inc tests/game_frontend_race.inc tests/game_pause.inc
$(BUILD)/game/check-loading-screen-sanitize $(BUILD)/game/check-loading-screen: tests/roster_capture.h $(SEMANTIC_HEADERS)
$(BUILD)/game/check-loading-screen-sanitize $(BUILD)/game/check-loading-screen: tests/game_race_restart.inc
$(BUILD)/game/check-loading-screen-sanitize $(BUILD)/game/check-loading-screen: tests/game_race_finish.inc
$(BUILD)/game/check-loading-screen-sanitize $(BUILD)/game/check-loading-screen: tests/game_record_name.inc
LOADING_SANITIZE_SRCS := $(sort $(GAME_LOADING_SRCS) src/game/sound_init.c $(SOUND_DEVICE_SRCS) src/game/model_instance_clone.c $(GAME_SANITIZE_SRCS) $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) src/spu.c)
LOADING_SANITIZE_SRCS += src/game/resident_game.c src/game/pickup_cancel.c src/psyz/cd_stream.c
$(BUILD)/game/check-loading-screen-sanitize: $(CD_STREAM_VENDOR) src/psyz/cd_stream.h
$(BUILD)/game/check-loading-screen-sanitize: $(PORT_TEXT_HEADERS)
LOADING_MUSIC_SRCS := src/game/game_music.c src/game/music_playlist.c
# Link the real chooser and folder navigation without the streaming backend.
LOADING_MUSIC_FLAGS := -Ithird_party $(SDL_CFLAGS) -ffunction-sections -Wl,--gc-sections
LOADING_CAPTURE_FLAGS := -Wl,--wrap=gpu_gp0,--wrap=gpu_gp0_list,--wrap=spu_write_reg
$(BUILD)/game/check-loading-screen-sanitize $(BUILD)/game/check-loading-screen: $(LOADING_MUSIC_SRCS) src/game/game_main.h src/game/music_playlist.h
$(BUILD)/game/check-loading-screen: tests/game_runtime.c $(GAME_LOADING_HEADERS) $(LOADING_TEST_LIBS) $(BUILD)/config.o src/spu.c src/game/loading_screen.mk Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(LOADING_MUSIC_FLAGS) -DSHIP_LOADING_SCREEN $(CFLAGS) $(LDFLAGS) $(LOADING_CAPTURE_FLAGS) -o $@ $< $(LOADING_MUSIC_SRCS) $(BUILD)/config.o $(call GROUP_LIBS,$(LOADING_TEST_LIBS)) src/spu.c $(SDL_LIBS) -lm
$(BUILD)/game/check-loading-screen-sanitize: tests/game_runtime.c $(GAME_LOADING_HEADERS) $(LOADING_SANITIZE_SRCS) $(GAME_FIXTURE_LIBS) $(BUILD)/game/model-instances.a $(BUILD)/game/psyz.a $(BUILD)/config.o src/game/loading_screen.mk Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(LOADING_MUSIC_FLAGS) -I$(PSYZ)/decomp/src/libspu -DSHIP_LOADING_SCREEN $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer $(LOADING_CAPTURE_FLAGS) -o $@ $< $(LOADING_MUSIC_SRCS) $(LOADING_SANITIZE_SRCS) $(BUILD)/config.o $(call GROUP_LIBS,$(GAME_FIXTURE_LIBS) $(BUILD)/game/model-instances.a $(BUILD)/game/psyz.a) $(SDL_LIBS) -lm
check-game-loading-screen: $(BUILD)/game/check-loading-screen-sanitize $(BUILD)/game/check-loading-screen
	$(call RUN_CAPTURE,$(BUILD)/game/check-loading-screen,$(BUILD)/game/loading-screen-native.bin,loading-screen.bin,loading)
	$(call RUN_CAPTURE,$(BUILD)/game/check-loading-screen-sanitize,$(BUILD)/game/loading-screen-sanitize.bin,loading-screen.bin,loading)
game-checks: check-game-loading-screen
CONTROLLER_DRIVER_FLAGS := -Wl,--wrap=PadGetState -Wl,--wrap=PadSetActAlign
$(BUILD)/game/check-controller-driver: tests/controller_driver.c $(GAME_LOADING_HEADERS) $(LOADING_TEST_LIBS) src/game/loading_screen.mk Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) $(CONTROLLER_DRIVER_FLAGS) -o $@ $< -Wl,--start-group $(LOADING_TEST_LIBS) -Wl,--end-group
$(BUILD)/game/check-controller-driver-sanitize: tests/controller_driver.c src/game/controller_driver.c $(GAME_LOADING_HEADERS) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) $(LOADING_TEST_LIBS) src/game/loading_screen.mk Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer $(CONTROLLER_DRIVER_FLAGS) -o $@ $< src/game/controller_driver.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) -Wl,--start-group $(LOADING_TEST_LIBS) -Wl,--end-group
check-controller-driver: $(BUILD)/game/check-controller-driver-sanitize $(BUILD)/game/check-controller-driver
	$(BUILD)/game/check-controller-driver $(BUILD)/game/controller-driver-native.bin
	tools/check_capture.sh $(BUILD)/game/controller-driver-native.bin controller-driver.bin
	$(BUILD)/game/check-controller-driver-sanitize $(BUILD)/game/controller-driver-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/controller-driver-sanitize.bin controller-driver.bin
game-checks: check-controller-driver
NFE_STATE_CFLAGS := $(GAME_GRAPHICS_CFLAGS) -I$(PSYZ)/decomp/src/libgpu
NFE_STATE_SRCS := src/gte.c src/game/nfe_draw.c src/game/effect_flat_line.c src/game/race_setup.c src/game/effect_random.c src/game/nfe_save.c src/game/texture_upload.c src/game/graphics_state.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/game/nfe_state.c src/game/challenge_track.c src/game/text_map_symbols.c \
    src/game/code_flags_set.c src/game/progression_unlock.c src/game/nfe_pages.c src/game/port_text.c src/game/cyrillic.c src/game/challenge_track_order.c \
    src/game/racer_primary.c src/game/racer_secondary.c \
    src/game/archive.c src/game/resource_lzss.c \
    $(GAME_FRAME_SRCS) src/game/scene_record.c $(GAME_SKY_SRCS) $(GAME_HEAP_SRCS) $(GAME_HEAP_SUPPORT)
NFE_STATE_HEADERS := src/game/game_scalars.h src/game/nfe_draw.h src/game/frontend_race.h src/game/frontend_state.h src/game/effects.h src/game/nfe_save.h src/game/nfe_state.h src/game/control_map.h src/game/types/player_profile.h \
    src/game/types/code_state.h src/game/types/roster_entry.h src/game/progression.h src/game/nfe_pages.h src/game/race_selection.h
NFE_STATE_HEADERS += $(PORT_TEXT_HEADERS)
$(BUILD)/game/check-nfe-state: tests/nfe_state.c $(NFE_STATE_HEADERS) $(NFE_STATE_SRCS) src/game/loading_screen.mk Makefile
	$(CC) $(NFE_STATE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(NFE_STATE_SRCS) $(TEST_ASSETS_LINK) -lm
$(BUILD)/game/check-nfe-state-sanitize: tests/nfe_state.c $(NFE_STATE_HEADERS) $(NFE_STATE_SRCS) src/game/loading_screen.mk Makefile
	$(CC) $(NFE_STATE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(NFE_STATE_SRCS) $(TEST_ASSETS_LINK) -lm
NFE_STATE_TARGETS := $(addprefix $(BUILD)/game/check-nfe-state,-sanitize) $(BUILD)/game/check-nfe-state
$(NFE_STATE_TARGETS): tests/nfe_save.inc tests/nfe_draw.inc tests/nfe_card.inc tests/nfe_pages.inc | $(BUILD)/game
$(NFE_STATE_TARGETS): tests/roster_capture.h $(SEMANTIC_HEADERS)
$(NFE_STATE_TARGETS): LDFLAGS += -Wl,--wrap=gpu_gp0
check-nfe-state: $(NFE_STATE_TARGETS)
	$(call RUN_CAPTURE,$(BUILD)/game/check-nfe-state,$(BUILD)/game/nfe-native.bin,nfe.bin)
	$(call RUN_CAPTURE,$(BUILD)/game/check-nfe-state-sanitize,$(BUILD)/game/nfe-sanitize.bin,nfe.bin)
game-checks: check-nfe-state
.PHONY: check-game-loading-screen check-controller-driver check-nfe-state

check-game-race-restart: $(BUILD)/game/check-loading-screen $(BUILD)/game/check-loading-screen-sanitize
	$(call RUN_CAPTURE,$(BUILD)/game/check-loading-screen,$(BUILD)/game/race-restart-native.bin,race-restart.bin,restart)
	$(call RUN_CAPTURE,$(BUILD)/game/check-loading-screen-sanitize,$(BUILD)/game/race-restart-sanitize.bin,race-restart.bin,restart)
game-checks: check-game-race-restart
.PHONY: check-game-race-restart

check-game-race-finish: $(BUILD)/game/check-loading-screen $(BUILD)/game/check-loading-screen-sanitize
	$(BUILD)/game/check-loading-screen $(BUILD)/game/race-finish-native.bin finish
	tools/check_capture.sh $(BUILD)/game/race-finish-native.bin race-finish.bin
	$(BUILD)/game/check-loading-screen-sanitize $(BUILD)/game/race-finish-sanitize.bin finish
	tools/check_capture.sh $(BUILD)/game/race-finish-sanitize.bin race-finish.bin
game-checks: check-game-race-finish
.PHONY: check-game-race-finish

check-game-record-name: $(BUILD)/game/check-loading-screen $(BUILD)/game/check-loading-screen-sanitize
	$(call RUN_CAPTURE,$(BUILD)/game/check-loading-screen,$(BUILD)/game/record-name-native.bin,record-name.bin,name)
	$(call RUN_CAPTURE,$(BUILD)/game/check-loading-screen-sanitize,$(BUILD)/game/record-name-sanitize.bin,record-name.bin,name)
game-checks: check-game-record-name
.PHONY: check-game-record-name
