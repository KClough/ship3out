# M's libspu frontend.
SPU_VOICE_SOURCE := src/psyz/spu_voice.c src/psyz/spu_pitch.c src/psyz/spu_alloc.c src/psyz/spu_transfer.c src/psyz/spu_reverb.c src/psyz/spu_init.c
SPU_VOICE_VENDOR := $(addprefix $(PSYZ)/decomp/src/libspu/,s_stc.c s_rmp.c)
SPU_VOICE_CFLAGS := $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libspu
SPU_VOICE_OBJECT := $(SPU_VOICE_SOURCE:src/psyz/%.c=$(BUILD)/modern/psyz/%.o)
SPU_VOICE_LIBRARY := $(BUILD)/modern/spu-voice.a
SPU_VOICE_DEPS := src/psyz/spu_voice.mk src/psyz/spu_dma.h $(SPU_COMMON_VENDOR_HEADERS) src/psyz/pal.h include/wipe/spu.h $(PSYZ)/psyz/src/internal.h \
    src/psyz/data/spu_fine_pitch_table.c src/psyz/data/spu_semitone_pitch_table.c

$(SPU_VOICE_OBJECT): $(BUILD)/modern/psyz/%.o: src/psyz/%.c $(SPU_VOICE_VENDOR) $(SPU_VOICE_DEPS) Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(SPU_VOICE_LIBRARY): $(SPU_VOICE_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/modern/check-spu-voice: tests/psyz_spu_voice.c $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=spu_read_reg,--wrap=spu_write_reg -o $@ $< $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c

$(BUILD)/modern/check-spu-voice-sanitize: tests/psyz_spu_voice.c $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=spu_read_reg,--wrap=spu_write_reg -o $@ $< $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-spu-voice: $(BUILD)/modern/check-spu-voice $(BUILD)/modern/check-spu-voice-sanitize
	$(BUILD)/modern/check-spu-voice $(BUILD)/modern/spu-voice-native.bin
	tools/check_capture.sh $(BUILD)/modern/spu-voice-native.bin spu-voice.bin
	$(BUILD)/modern/check-spu-voice-sanitize $(BUILD)/modern/spu-voice-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/spu-voice-sanitize.bin spu-voice.bin
	$(BUILD)/modern/check-spu-voice $(BUILD)/modern/spu-voice-timing-native.bin timed
	tools/check_capture.sh $(BUILD)/modern/spu-voice-timing-native.bin spu-voice-timing.bin
	$(BUILD)/modern/check-spu-voice-sanitize $(BUILD)/modern/spu-voice-timing-sanitize.bin timed
	tools/check_capture.sh $(BUILD)/modern/spu-voice-timing-sanitize.bin spu-voice-timing.bin


$(BUILD)/modern/check-spu-alloc: tests/psyz_spu_alloc.c $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c

$(BUILD)/modern/check-spu-alloc-sanitize: tests/psyz_spu_alloc.c $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-spu-alloc: $(BUILD)/modern/check-spu-alloc $(BUILD)/modern/check-spu-alloc-sanitize
	$(BUILD)/modern/check-spu-alloc $(BUILD)/modern/spu-alloc-native.bin
	tools/check_capture.sh $(BUILD)/modern/spu-alloc-native.bin spu-alloc.bin
	$(BUILD)/modern/check-spu-alloc-sanitize $(BUILD)/modern/spu-alloc-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/spu-alloc-sanitize.bin spu-alloc.bin

check-modern-checks: check-spu-alloc
.PHONY: check-spu-alloc


$(BUILD)/modern/check-spu-transfer: tests/psyz_spu_transfer.c $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c

$(BUILD)/modern/check-spu-transfer-sanitize: tests/psyz_spu_transfer.c $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-spu-transfer: $(BUILD)/modern/check-spu-transfer $(BUILD)/modern/check-spu-transfer-sanitize
	$(BUILD)/modern/check-spu-transfer $(BUILD)/modern/spu-transfer-native.bin
	tools/check_capture.sh $(BUILD)/modern/spu-transfer-native.bin spu-transfer.bin
	$(BUILD)/modern/check-spu-transfer-sanitize $(BUILD)/modern/spu-transfer-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/spu-transfer-sanitize.bin spu-transfer.bin

check-modern-checks: check-spu-transfer
.PHONY: check-spu-transfer

SPU_REVERB_GAME := src/modern/sound_reverb.c
SPU_REVERB_HEADERS := src/modern/sound_reverb.h

$(BUILD)/modern/psyz/sound_reverb.o: $(SPU_REVERB_GAME) $(SPU_REVERB_HEADERS) src/psyz/spu_voice.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/sound-reverb.a: $(BUILD)/modern/psyz/sound_reverb.o
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/modern/check-spu-reverb: tests/psyz_spu_reverb.c $(BUILD)/modern/sound-reverb.a $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c $(SPU_VOICE_DEPS) $(SPU_REVERB_HEADERS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/sound-reverb.a $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c

$(BUILD)/modern/check-spu-reverb-sanitize: tests/psyz_spu_reverb.c $(SPU_REVERB_GAME) $(SPU_REVERB_HEADERS) $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(SPU_REVERB_GAME) $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-spu-reverb: $(BUILD)/modern/check-spu-reverb $(BUILD)/modern/check-spu-reverb-sanitize
	$(BUILD)/modern/check-spu-reverb $(BUILD)/modern/spu-reverb-native.bin
	tools/check_capture.sh $(BUILD)/modern/spu-reverb-native.bin spu-reverb.bin
	$(BUILD)/modern/check-spu-reverb-sanitize $(BUILD)/modern/spu-reverb-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/spu-reverb-sanitize.bin spu-reverb.bin

all: $(BUILD)/modern/sound-reverb.a
check-modern-checks: check-spu-reverb
.PHONY: check-spu-reverb


$(BUILD)/modern/check-spu-scheduling: tests/psyz_spu_schedule.c $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=spu_read_reg,--wrap=spu_write_reg -o $@ $< $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c

$(BUILD)/modern/check-spu-scheduling-sanitize: tests/psyz_spu_schedule.c $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=spu_read_reg,--wrap=spu_write_reg -o $@ $< $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-spu-scheduling: $(BUILD)/modern/check-spu-scheduling $(BUILD)/modern/check-spu-scheduling-sanitize
	$(BUILD)/modern/check-spu-scheduling $(BUILD)/modern/spu-scheduling-native.bin
	tools/check_capture.sh $(BUILD)/modern/spu-scheduling-native.bin spu-scheduling.bin
	$(BUILD)/modern/check-spu-scheduling-sanitize $(BUILD)/modern/spu-scheduling-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/spu-scheduling-sanitize.bin spu-scheduling.bin

check-modern-checks: check-spu-scheduling
.PHONY: check-spu-scheduling
-include $(BUILD)/modern/psyz/sound_reverb.d

all: $(SPU_VOICE_LIBRARY)
check-modern-checks: check-spu-voice
.PHONY: check-spu-voice
-include $(SPU_VOICE_OBJECT:.o=.d)

SPU_STATE_GAME := src/modern/sound_state.c src/modern/sound_voices.c src/modern/sound_spatial.c src/modern/sound_geometry.c src/modern/sound_engine.c src/modern/sound_effects.c src/modern/sound_music.c
SPU_STATE_DATA := src/modern/data/panning_gain_table.c
SPU_STATE_OBJECT := $(SPU_STATE_GAME:src/modern/%.c=$(BUILD)/modern/psyz/%.o)
SPU_STATE_HEADERS := src/modern/sound_state.h src/modern/sound_spatial.h src/modern/sound_geometry.h src/modern/sound_engine.h src/modern/sound_effects.h src/modern/sound_music.h src/modern/sound_reverb.h src/modern/asset.h src/modern/game/racer.h src/modern/game/ship.h src/modern/game/view.h src/modern/game/event_script.h src/modern/game/object_header.h src/modern/game/transform_object.h

$(SPU_STATE_OBJECT): $(BUILD)/modern/psyz/%.o: src/modern/%.c $(SPU_STATE_HEADERS) src/psyz/spu_voice.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/psyz/data/panning_gain_table.o: $(SPU_STATE_DATA) src/psyz/spu_voice.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/sound-state.a: $(SPU_STATE_OBJECT) $(BUILD)/modern/psyz/data/panning_gain_table.o
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/modern/check-sound-state: tests/psyz_sound_state.c $(BUILD)/modern/sound-state.a $(BUILD)/modern/sound-reverb.a $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c $(SPU_VOICE_DEPS) $(SPU_STATE_HEADERS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/sound-state.a $(BUILD)/modern/sound-reverb.a $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c

$(BUILD)/modern/check-sound-state-sanitize: tests/psyz_sound_state.c $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SPU_STATE_HEADERS) $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-sound-state: $(BUILD)/modern/check-sound-state $(BUILD)/modern/check-sound-state-sanitize
	$(BUILD)/modern/check-sound-state $(BUILD)/modern/sound-state-native.bin
	tools/check_capture.sh $(BUILD)/modern/sound-state-native.bin sound-state.bin
	$(BUILD)/modern/check-sound-state-sanitize $(BUILD)/modern/sound-state-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/sound-state-sanitize.bin sound-state.bin

all: $(BUILD)/modern/sound-state.a
check-modern-checks: check-sound-state
.PHONY: check-sound-state
-include $(SPU_STATE_OBJECT:.o=.d) $(BUILD)/modern/psyz/panning_gain_table.d


$(BUILD)/modern/check-sound-reset-timing: tests/sound_reset_timing.c $(BUILD)/modern/sound-state.a $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c $(SPU_VOICE_DEPS) $(SPU_STATE_HEADERS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=spu_write_reg -o $@ $< $(BUILD)/modern/sound-state.a $(SPU_VOICE_LIBRARY) $(BUILD)/modern/psyz.a src/spu.c

$(BUILD)/modern/check-sound-reset-timing-sanitize: tests/sound_reset_timing.c src/modern/sound_state.c $(SPU_STATE_HEADERS) $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=spu_write_reg -o $@ $< src/modern/sound_state.c $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c

check-sound-reset-timing: $(BUILD)/modern/check-sound-reset-timing $(BUILD)/modern/check-sound-reset-timing-sanitize
	$(BUILD)/modern/check-sound-reset-timing $(BUILD)/modern/sound-reset-timing-native.bin
	tools/check_capture.sh $(BUILD)/modern/sound-reset-timing-native.bin sound-reset-timing.bin
	$(BUILD)/modern/check-sound-reset-timing-sanitize $(BUILD)/modern/sound-reset-timing-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/sound-reset-timing-sanitize.bin sound-reset-timing.bin

check-modern-checks: check-sound-reset-timing
.PHONY: check-sound-reset-timing


EVENT_ACTION_LIBS := $(BUILD)/modern/events.a $(BUILD)/modern/event-core.a \
    $(BUILD)/modern/event-orient.a $(BUILD)/modern/event-translate.a \
    $(BUILD)/modern/event-retarget.a $(BUILD)/modern/event-reroute.a $(BUILD)/modern/resources.a
EVENT_ACTION_SOURCES := src/modern/events.c src/modern/event_data.c $(EVENT_CORE_SRCS) \
    src/modern/event_orient.c src/modern/event_translate.c \
    src/modern/event_retarget.c src/modern/event_reroute.c src/modern/object_recolour.c
EVENT_ACTION_HEADERS := src/modern/events.h src/modern/event_data.h src/modern/event_core.h \
    src/modern/event_orient.h src/modern/event_translate.h src/modern/event_retarget.h src/modern/event_reroute.h \
    src/modern/texture_store.h src/modern/resources.h src/modern/heap.h src/modern/files.h \
    src/modern/game/quad_texture.h src/modern/game/variable_records.h


$(BUILD)/modern/check-ship-collisions: tests/psyz_ship_collisions.c
$(BUILD)/modern/check-sound-voices: tests/psyz_sound_voices.c tests/weapon_records.h
$(BUILD)/modern/check-ship-collisions $(BUILD)/modern/check-sound-voices: $(BUILD)/modern/sound-game.a $(BUILD)/modern/camera.a $(BUILD)/modern/effect-construction.a $(GAME_TEST_LIBS) $(EVENT_ACTION_LIBS) $(EVENT_ACTION_HEADERS) $(BUILD)/modern/sound-state.a $(BUILD)/modern/sound-reverb.a $(SPU_VOICE_LIBRARY) src/spu.c $(SPU_VOICE_DEPS) $(SPU_STATE_HEADERS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter tests/%.c,$^) -Wl,--start-group $(BUILD)/modern/sound-game.a $(BUILD)/modern/camera.a $(BUILD)/modern/effect-construction.a $(GAME_TEST_LIBS) $(EVENT_ACTION_LIBS) $(BUILD)/modern/sound-state.a $(BUILD)/modern/sound-reverb.a $(SPU_VOICE_LIBRARY) -Wl,--end-group src/spu.c -lm

$(BUILD)/modern/check-sound-voices-sanitize: tests/psyz_sound_voices.c tests/weapon_records.h $(EVENT_ACTION_SOURCES) $(EVENT_ACTION_HEADERS) $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SPU_STATE_HEADERS) $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c src/gte.c $(SPU_VOICE_DEPS) Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(sort $(SOUND_GAME_SRCS) $(SOUND_GAME_HELPERS) $(GAME_SANITIZE_SRCS) $(EVENT_ACTION_SOURCES) $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c src/gte.c) -lm

$(BUILD)/modern/check-ship-collisions $(BUILD)/modern/check-sound-voices $(BUILD)/modern/check-sound-voices-sanitize: tests/psyz_game_fixture.inc tests/psyz_ship_collisions.inc
$(BUILD)/modern/check-sound-voices $(BUILD)/modern/check-sound-voices-sanitize: tests/psyz_ship_physics.inc

check-sound-voices: $(BUILD)/modern/check-sound-voices $(BUILD)/modern/check-sound-voices-sanitize
	$(BUILD)/modern/check-sound-voices $(BUILD)/modern/sound-voices-native.bin
	tools/check_capture.sh $(BUILD)/modern/sound-voices-native.bin sound-voices.bin
	$(BUILD)/modern/check-sound-voices-sanitize $(BUILD)/modern/sound-voices-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/sound-voices-sanitize.bin sound-voices.bin

check-modern-checks: check-sound-voices
.PHONY: check-sound-voices


$(BUILD)/modern/check-sound-music: tests/sound_music.c src/modern/sound_music.h $(BUILD)/modern/sound-state.a src/psyz/spu_voice.mk Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/sound-state.a

$(BUILD)/modern/check-sound-music-sanitize: tests/sound_music.c src/modern/sound_music.c src/modern/sound_music.h src/psyz/spu_voice.mk Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< src/modern/sound_music.c

check-sound-music: $(BUILD)/modern/check-sound-music $(BUILD)/modern/check-sound-music-sanitize
	$(BUILD)/modern/check-sound-music $(BUILD)/modern/sound-music-native.bin
	tools/check_capture.sh $(BUILD)/modern/sound-music-native.bin sound-music.bin
	$(BUILD)/modern/check-sound-music-sanitize $(BUILD)/modern/sound-music-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/sound-music-sanitize.bin sound-music.bin

check-modern-checks: check-sound-music
.PHONY: check-sound-music
