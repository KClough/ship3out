# G's libspu frontend.
SPU_VOICE_SOURCE := src/psyz/spu_voice.c src/psyz/spu_pitch.c src/psyz/spu_alloc.c src/psyz/spu_transfer.c src/psyz/spu_reverb.c src/psyz/spu_init.c
SPU_VOICE_VENDOR := $(addprefix $(PSYZ)/decomp/src/libspu/,s_stc.c s_rmp.c)
SPU_VOICE_CFLAGS := $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libspu
SPU_VOICE_OBJECT := $(SPU_VOICE_SOURCE:src/psyz/%.c=$(BUILD)/game/psyz/%.o)
SPU_VOICE_LIBRARY := $(BUILD)/game/spu-voice.a
SPU_VOICE_DEPS := src/psyz/spu_voice.mk src/psyz/spu_dma.h $(SPU_COMMON_VENDOR_HEADERS) src/psyz/pal.h include/wipe/spu.h $(PSYZ)/psyz/src/internal.h \
    src/psyz/data/spu_fine_pitch_table.c src/psyz/data/spu_semitone_pitch_table.c

$(SPU_VOICE_OBJECT): $(BUILD)/game/psyz/%.o: src/psyz/%.c $(SPU_VOICE_VENDOR) $(SPU_VOICE_DEPS) Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(SPU_VOICE_LIBRARY): $(SPU_VOICE_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/game/check-spu-voice: tests/psyz_spu_voice.c $(SPU_VOICE_LIBRARY) $(BUILD)/game/psyz.a src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=spu_read_reg,--wrap=spu_write_reg -o $@ $< $(SPU_VOICE_LIBRARY) $(BUILD)/game/psyz.a src/spu.c

$(BUILD)/game/check-spu-voice-sanitize: tests/psyz_spu_voice.c $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=spu_read_reg,--wrap=spu_write_reg -o $@ $< $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-spu-voice: $(BUILD)/game/check-spu-voice $(BUILD)/game/check-spu-voice-sanitize
	$(BUILD)/game/check-spu-voice $(BUILD)/game/spu-voice-native.bin
	tools/check_capture.sh $(BUILD)/game/spu-voice-native.bin spu-voice.bin
	$(BUILD)/game/check-spu-voice-sanitize $(BUILD)/game/spu-voice-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/spu-voice-sanitize.bin spu-voice.bin
	$(BUILD)/game/check-spu-voice $(BUILD)/game/spu-voice-timing-native.bin timed
	tools/check_capture.sh $(BUILD)/game/spu-voice-timing-native.bin spu-voice-timing.bin
	$(BUILD)/game/check-spu-voice-sanitize $(BUILD)/game/spu-voice-timing-sanitize.bin timed
	tools/check_capture.sh $(BUILD)/game/spu-voice-timing-sanitize.bin spu-voice-timing.bin


$(BUILD)/game/check-spu-alloc: tests/psyz_spu_alloc.c $(SPU_VOICE_LIBRARY) $(BUILD)/game/psyz.a src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(SPU_VOICE_LIBRARY) $(BUILD)/game/psyz.a src/spu.c

$(BUILD)/game/check-spu-alloc-sanitize: tests/psyz_spu_alloc.c $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-spu-alloc: $(BUILD)/game/check-spu-alloc $(BUILD)/game/check-spu-alloc-sanitize
	$(BUILD)/game/check-spu-alloc $(BUILD)/game/spu-alloc-native.bin
	tools/check_capture.sh $(BUILD)/game/spu-alloc-native.bin spu-alloc.bin
	$(BUILD)/game/check-spu-alloc-sanitize $(BUILD)/game/spu-alloc-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/spu-alloc-sanitize.bin spu-alloc.bin

game-checks: check-spu-alloc
.PHONY: check-spu-alloc


$(BUILD)/game/check-spu-transfer: tests/psyz_spu_transfer.c $(SPU_VOICE_LIBRARY) $(BUILD)/game/psyz.a src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(SPU_VOICE_LIBRARY) $(BUILD)/game/psyz.a src/spu.c

$(BUILD)/game/check-spu-transfer-sanitize: tests/psyz_spu_transfer.c $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-spu-transfer: $(BUILD)/game/check-spu-transfer $(BUILD)/game/check-spu-transfer-sanitize
	$(BUILD)/game/check-spu-transfer $(BUILD)/game/spu-transfer-native.bin
	tools/check_capture.sh $(BUILD)/game/spu-transfer-native.bin spu-transfer.bin
	$(BUILD)/game/check-spu-transfer-sanitize $(BUILD)/game/spu-transfer-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/spu-transfer-sanitize.bin spu-transfer.bin

game-checks: check-spu-transfer
.PHONY: check-spu-transfer

SPU_REVERB_GAME := src/game/sound_reverb.c
SPU_REVERB_HEADERS := src/game/sound_reverb.h src/game/sound_state.h src/game/types/countdown_state.h
SOUND_DEVICE_LIBS := $(BUILD)/game/sound-init.a $(SPU_COMMON_LIBRARY) $(SPU_VOICE_LIBRARY)
SOUND_DEVICE_SRCS := src/game/sound_spu.c $(SPU_COMMON_SOURCE) $(SPU_VOICE_SOURCE)

$(BUILD)/game/psyz/sound_reverb.o: $(SPU_REVERB_GAME) $(SPU_REVERB_HEADERS) src/psyz/spu_voice.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/sound-reverb.a: $(BUILD)/game/psyz/sound_reverb.o
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/game/check-spu-reverb: tests/psyz_spu_reverb.c $(BUILD)/game/sound-reverb.a $(SOUND_DEVICE_LIBS) $(BUILD)/game/psyz.a src/spu.c $(SPU_VOICE_DEPS) $(SPU_REVERB_HEADERS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/sound-reverb.a $(SOUND_DEVICE_LIBS) $(BUILD)/game/psyz.a src/spu.c

$(BUILD)/game/check-spu-reverb-sanitize: tests/psyz_spu_reverb.c $(SPU_REVERB_GAME) $(SPU_REVERB_HEADERS) $(SOUND_DEVICE_SRCS) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(SPU_REVERB_GAME) $(SOUND_DEVICE_SRCS) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-spu-reverb: $(BUILD)/game/check-spu-reverb $(BUILD)/game/check-spu-reverb-sanitize
	$(BUILD)/game/check-spu-reverb $(BUILD)/game/spu-reverb-native.bin
	tools/check_capture.sh $(BUILD)/game/spu-reverb-native.bin spu-reverb.bin
	$(BUILD)/game/check-spu-reverb-sanitize $(BUILD)/game/spu-reverb-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/spu-reverb-sanitize.bin spu-reverb.bin

all: $(BUILD)/game/sound-reverb.a
game-checks: check-spu-reverb
.PHONY: check-spu-reverb


$(BUILD)/game/check-spu-scheduling: tests/psyz_spu_schedule.c $(SPU_VOICE_LIBRARY) $(BUILD)/game/psyz.a src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=spu_read_reg,--wrap=spu_write_reg -o $@ $< $(SPU_VOICE_LIBRARY) $(BUILD)/game/psyz.a src/spu.c

$(BUILD)/game/check-spu-scheduling-sanitize: tests/psyz_spu_schedule.c $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=spu_read_reg,--wrap=spu_write_reg -o $@ $< $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-spu-scheduling: $(BUILD)/game/check-spu-scheduling $(BUILD)/game/check-spu-scheduling-sanitize
	$(BUILD)/game/check-spu-scheduling $(BUILD)/game/spu-scheduling-native.bin
	tools/check_capture.sh $(BUILD)/game/spu-scheduling-native.bin spu-scheduling.bin
	$(BUILD)/game/check-spu-scheduling-sanitize $(BUILD)/game/spu-scheduling-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/spu-scheduling-sanitize.bin spu-scheduling.bin

game-checks: check-spu-scheduling
.PHONY: check-spu-scheduling
-include $(BUILD)/game/psyz/sound_reverb.d

all: $(SPU_VOICE_LIBRARY)
game-checks: check-spu-voice
.PHONY: check-spu-voice
-include $(SPU_VOICE_OBJECT:.o=.d)

SPU_STATE_GAME := src/game/sound_state.c src/game/sound_voices.c src/game/sound_spatial.c src/game/sound_geometry.c src/game/sound_engine.c src/game/sound_effects.c src/game/sound_music.c
SPU_STATE_DATA := src/game/data/panning_gain_table.c
SPU_STATE_OBJECT := $(SPU_STATE_GAME:src/game/%.c=$(BUILD)/game/psyz/%.o)
SPU_STATE_HEADERS := $(SPU_REVERB_HEADERS) src/game/sound_spatial.h src/game/sound_geometry.h src/game/sound_engine.h src/game/sound_effects.h src/game/sound_music.h src/game/asset.h src/game/types/racer.h src/game/types/ship.h src/game/types/view.h src/game/types/event_script.h src/game/types/object_header.h src/game/types/transform_object.h

$(SPU_STATE_OBJECT): $(BUILD)/game/psyz/%.o: src/game/%.c $(SPU_STATE_HEADERS) src/psyz/spu_voice.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/psyz/data/panning_gain_table.o: $(SPU_STATE_DATA) src/psyz/spu_voice.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/sound-state.a: $(SPU_STATE_OBJECT) $(BUILD)/game/psyz/data/panning_gain_table.o
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/game/check-sound-state: tests/psyz_sound_state.c $(BUILD)/game/sound-state.a $(BUILD)/game/sound-reverb.a $(SOUND_DEVICE_LIBS) $(BUILD)/game/psyz.a src/spu.c $(SPU_VOICE_DEPS) $(SPU_STATE_HEADERS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/sound-state.a $(BUILD)/game/sound-reverb.a $(SOUND_DEVICE_LIBS) $(BUILD)/game/psyz.a src/spu.c

$(BUILD)/game/check-sound-state-sanitize: tests/psyz_sound_state.c $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SPU_STATE_HEADERS) $(SOUND_DEVICE_SRCS) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SOUND_DEVICE_SRCS) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-sound-state: $(BUILD)/game/check-sound-state $(BUILD)/game/check-sound-state-sanitize
	$(BUILD)/game/check-sound-state $(BUILD)/game/sound-state-native.bin
	tools/check_capture.sh $(BUILD)/game/sound-state-native.bin sound-state.bin
	$(BUILD)/game/check-sound-state-sanitize $(BUILD)/game/sound-state-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/sound-state-sanitize.bin sound-state.bin

all: $(BUILD)/game/sound-state.a
game-checks: check-sound-state
.PHONY: check-sound-state
-include $(SPU_STATE_OBJECT:.o=.d) $(BUILD)/game/psyz/panning_gain_table.d


$(BUILD)/game/check-sound-reset-timing: tests/sound_reset_timing.c $(BUILD)/game/sound-state.a $(SOUND_DEVICE_LIBS) $(BUILD)/game/psyz.a src/spu.c $(SPU_VOICE_DEPS) $(SPU_STATE_HEADERS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=spu_write_reg -o $@ $< $(BUILD)/game/sound-state.a $(SOUND_DEVICE_LIBS) $(BUILD)/game/psyz.a src/spu.c

$(BUILD)/game/check-sound-reset-timing-sanitize: tests/sound_reset_timing.c src/game/sound_state.c $(SPU_STATE_HEADERS) $(SOUND_DEVICE_SRCS) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=spu_write_reg -o $@ $< src/game/sound_state.c $(SOUND_DEVICE_SRCS) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-sound-reset-timing: $(BUILD)/game/check-sound-reset-timing $(BUILD)/game/check-sound-reset-timing-sanitize
	$(BUILD)/game/check-sound-reset-timing $(BUILD)/game/sound-reset-timing-native.bin
	tools/check_capture.sh $(BUILD)/game/sound-reset-timing-native.bin sound-reset-timing.bin
	$(BUILD)/game/check-sound-reset-timing-sanitize $(BUILD)/game/sound-reset-timing-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/sound-reset-timing-sanitize.bin sound-reset-timing.bin

game-checks: check-sound-reset-timing
.PHONY: check-sound-reset-timing


EVENT_ACTION_LIBS := $(BUILD)/game/events.a $(BUILD)/game/event-core.a \
    $(BUILD)/game/event-orient.a $(BUILD)/game/event-translate.a \
    $(BUILD)/game/event-retarget.a $(BUILD)/game/event-reroute.a $(BUILD)/game/resources.a
EVENT_ACTION_SOURCES := src/game/events.c src/game/event_data.c $(EVENT_CORE_SRCS) \
    src/game/event_orient.c src/game/event_translate.c \
    src/game/event_retarget.c src/game/event_reroute.c src/game/object_recolour.c
EVENT_ACTION_HEADERS := src/game/events.h src/game/event_data.h src/game/event_core.h \
    src/game/event_orient.h src/game/event_translate.h src/game/event_retarget.h src/game/event_reroute.h \
    src/game/texture_store.h src/game/resources.h src/game/heap.h src/game/files.h \
    src/game/types/quad_texture.h src/game/types/variable_records.h


$(BUILD)/game/check-ship-collisions: tests/psyz_ship_collisions.c
$(BUILD)/game/check-sound-voices: tests/psyz_sound_voices.c tests/weapon_records.h
$(BUILD)/game/check-ship-collisions $(BUILD)/game/check-sound-voices: $(BUILD)/game/sound-game.a $(BUILD)/game/camera.a $(BUILD)/game/effect-construction.a $(GAME_TEST_LIBS) $(EVENT_ACTION_LIBS) $(EVENT_ACTION_HEADERS) $(BUILD)/game/sound-state.a $(BUILD)/game/sound-reverb.a $(SOUND_DEVICE_LIBS) src/spu.c $(SPU_VOICE_DEPS) $(SPU_STATE_HEADERS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter tests/%.c,$^) -Wl,--start-group $(BUILD)/game/sound-game.a $(BUILD)/game/camera.a $(BUILD)/game/effect-construction.a $(GAME_TEST_LIBS) $(EVENT_ACTION_LIBS) $(BUILD)/game/sound-state.a $(BUILD)/game/sound-reverb.a $(SOUND_DEVICE_LIBS) -Wl,--end-group src/spu.c -lm

$(BUILD)/game/check-sound-voices-sanitize: tests/psyz_sound_voices.c tests/weapon_records.h $(EVENT_ACTION_SOURCES) $(EVENT_ACTION_HEADERS) $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SPU_STATE_HEADERS) $(SOUND_DEVICE_SRCS) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c src/gte.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(sort $(SOUND_GAME_SRCS) $(SOUND_GAME_HELPERS) $(GAME_SANITIZE_SRCS) $(EVENT_ACTION_SOURCES) $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SOUND_DEVICE_SRCS) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c src/gte.c) -lm

$(BUILD)/game/check-ship-collisions $(BUILD)/game/check-sound-voices $(BUILD)/game/check-sound-voices-sanitize: tests/psyz_game_fixture.inc tests/psyz_ship_collisions.inc
$(BUILD)/game/check-sound-voices $(BUILD)/game/check-sound-voices-sanitize: tests/psyz_ship_physics.inc

check-sound-voices: $(BUILD)/game/check-sound-voices $(BUILD)/game/check-sound-voices-sanitize
	$(BUILD)/game/check-sound-voices $(BUILD)/game/sound-voices-native.bin
	$(BUILD)/game/check-sound-voices-sanitize $(BUILD)/game/sound-voices-sanitize.bin
	cmp $(BUILD)/game/sound-voices-native.bin $(BUILD)/game/sound-voices-sanitize.bin

game-checks: check-sound-voices
.PHONY: check-sound-voices


$(BUILD)/game/check-sound-music: tests/sound_music.c src/game/sound_music.h $(BUILD)/game/sound-state.a src/psyz/spu_voice.mk Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/sound-state.a

$(BUILD)/game/check-sound-music-sanitize: tests/sound_music.c src/game/sound_music.c src/game/sound_music.h src/psyz/spu_voice.mk Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< src/game/sound_music.c

check-sound-music: $(BUILD)/game/check-sound-music $(BUILD)/game/check-sound-music-sanitize
	$(BUILD)/game/check-sound-music $(BUILD)/game/sound-music-native.bin
	tools/check_capture.sh $(BUILD)/game/sound-music-native.bin sound-music.bin
	$(BUILD)/game/check-sound-music-sanitize $(BUILD)/game/sound-music-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/sound-music-sanitize.bin sound-music.bin

game-checks: check-sound-music
.PHONY: check-sound-music
