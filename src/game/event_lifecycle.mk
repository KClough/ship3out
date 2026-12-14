# Native event metadata and restoration.
EVENT_LIFECYCLE_UNITS := event_sound_slot event_classify event_emitters animation_restore event_object_find event_scene_build effect_fountain_register object_prefix_find effect_fountains_register
EVENT_LIFECYCLE_SRCS := $(addprefix src/game/,$(addsuffix .c,$(EVENT_LIFECYCLE_UNITS)))
EVENT_LIFECYCLE_OBJS := $(addprefix $(BUILD)/game/event-lifecycle/,$(addsuffix .o,$(EVENT_LIFECYCLE_UNITS)))
EVENT_LIFECYCLE_HEADERS := src/game/model_geometry.h src/game/model_geometry_internal.h src/game/event_scene.h src/game/event_lifecycle.h src/game/animation_assets.h src/game/event_data.h src/game/event_core.h $(SPU_STATE_HEADERS)
EVENT_LIFECYCLE_LIBS := $(BUILD)/game/event-lifecycle.a $(EVENT_ACTION_LIBS) $(BUILD)/game/sound-state.a $(BUILD)/game/sound-reverb.a $(SPU_VOICE_LIBRARY) $(BUILD)/game/heap.a $(BUILD)/game/psyz.a $(BUILD)/game/backdrop.a
EVENT_LIFECYCLE_SANITIZE := $(EVENT_LIFECYCLE_SRCS) $(EVENT_ACTION_SOURCES) $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) $(GAME_HEAP_SRCS) $(GAME_HEAP_SUPPORT) src/game/matrix_copy.c src/game/model_vertices.c src/game/circuit_nearest_section.c src/game/circuit_nearest_object.c src/spu.c src/gte.c

$(EVENT_LIFECYCLE_OBJS): $(BUILD)/game/event-lifecycle/%.o: src/game/%.c $(EVENT_LIFECYCLE_HEADERS) src/game/event_lifecycle.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/event-lifecycle.a: $(EVENT_LIFECYCLE_OBJS)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/game/check-event-lifecycle: tests/game_event_lifecycle.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_LIFECYCLE_LIBS) src/spu.c src/gte.c src/game/event_lifecycle.mk Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(EVENT_LIFECYCLE_LIBS) -Wl,--end-group src/spu.c src/gte.c

$(BUILD)/game/check-event-lifecycle-sanitize: tests/game_event_lifecycle.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_LIFECYCLE_SANITIZE) $(SPU_VOICE_VENDOR) $(SPU_VOICE_DEPS) src/game/event_lifecycle.mk Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(EVENT_LIFECYCLE_SANITIZE)

check-event-lifecycle: $(BUILD)/game/check-event-lifecycle $(BUILD)/game/check-event-lifecycle-sanitize
	$(BUILD)/game/check-event-lifecycle $(BUILD)/game/event-lifecycle-native.bin
	tools/check_capture.sh $(BUILD)/game/event-lifecycle-native.bin event-lifecycle.bin
	$(BUILD)/game/check-event-lifecycle-sanitize $(BUILD)/game/event-lifecycle-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/event-lifecycle-sanitize.bin event-lifecycle.bin

all: $(BUILD)/game/event-lifecycle.a

$(BUILD)/game/check-event-scene: tests/game_event_scene.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_LIFECYCLE_LIBS) src/spu.c src/gte.c src/game/event_lifecycle.mk Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< src/spu.c src/gte.c -Wl,--start-group $(EVENT_LIFECYCLE_LIBS) -Wl,--end-group

$(BUILD)/game/check-event-scene-sanitize: tests/game_event_scene.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_LIFECYCLE_SANITIZE) $(SPU_VOICE_VENDOR) $(SPU_VOICE_DEPS) src/game/event_lifecycle.mk Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(EVENT_LIFECYCLE_SANITIZE)

check-event-scene: $(BUILD)/game/check-event-scene $(BUILD)/game/check-event-scene-sanitize
	$(BUILD)/game/check-event-scene $(BUILD)/game/event-scene-native.bin
	tools/check_capture.sh $(BUILD)/game/event-scene-native.bin event-scene.bin
	$(BUILD)/game/check-event-scene-sanitize $(BUILD)/game/event-scene-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/event-scene-sanitize.bin event-scene.bin

game-checks: check-event-lifecycle check-event-scene
EVENT_STEP_LIBS := $(BUILD)/game/event-scene-step.a $(EVENT_LIFECYCLE_LIBS) $(GAME_TEST_LIBS)
EVENT_STEP_SANITIZE := $(sort src/game/event_scene_step.c src/game/droid_draw.c $(EVENT_LIFECYCLE_SANITIZE) $(GAME_SANITIZE_SRCS))
$(BUILD)/game/event-scene-step.o: src/game/event_scene_step.c $(EVENT_LIFECYCLE_HEADERS) src/game/events.h src/game/game_renderer.h src/game/effects.h src/game/event_lifecycle.mk Makefile | $(BUILD)/game
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(BUILD)/game/droid-draw.o: src/game/droid_draw.c src/game/rescue_droid.h src/game/droid_state.h src/game/events.h src/game/game_renderer.h src/game/effects.h src/game/transform_ops.h src/game/event_lifecycle.mk Makefile | $(BUILD)/game
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(BUILD)/game/event-scene-step.a: $(BUILD)/game/event-scene-step.o $(BUILD)/game/droid-draw.o
	$(AR) rcs $@ $^
$(BUILD)/game/check-event-step: tests/game_event_step.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_STEP_LIBS) src/spu.c src/game/event_lifecycle.mk Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(EVENT_STEP_LIBS) -Wl,--end-group src/spu.c
$(BUILD)/game/check-event-step-sanitize: tests/game_event_step.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_STEP_SANITIZE) $(RACER_SANITIZE_LIBS) $(SPU_VOICE_VENDOR) $(SPU_VOICE_DEPS) src/game/event_lifecycle.mk Makefile | $(BUILD)/game
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fwrapv -o $@ $< $(EVENT_STEP_SANITIZE) $(call GROUP_LIBS,$(RACER_SANITIZE_LIBS)) -lm
check-event-step: $(BUILD)/game/check-event-step $(BUILD)/game/check-event-step-sanitize
	$(BUILD)/game/check-event-step $(BUILD)/game/event-step-native.bin
	tools/check_capture.sh $(BUILD)/game/event-step-native.bin event-step.bin
	$(BUILD)/game/check-event-step-sanitize $(BUILD)/game/event-step-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/event-step-sanitize.bin event-step.bin
all: $(BUILD)/game/event-scene-step.a
game-checks: check-event-step
.PHONY: check-event-lifecycle check-event-scene check-event-step
-include $(EVENT_LIFECYCLE_OBJS:.o=.d) $(BUILD)/game/event-scene-step.d $(BUILD)/game/droid-draw.d
