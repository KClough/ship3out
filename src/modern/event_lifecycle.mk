# Native event metadata and restoration.
EVENT_LIFECYCLE_UNITS := event_sound_slot event_classify event_emitters animation_restore event_object_find event_scene_build effect_fountain_register object_prefix_find effect_fountains_register
EVENT_LIFECYCLE_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(EVENT_LIFECYCLE_UNITS)))
EVENT_LIFECYCLE_OBJS := $(addprefix $(BUILD)/modern/event-lifecycle/,$(addsuffix .o,$(EVENT_LIFECYCLE_UNITS)))
EVENT_LIFECYCLE_HEADERS := src/modern/model_geometry.h src/modern/model_geometry_internal.h src/modern/event_scene.h src/modern/event_lifecycle.h src/modern/animation_assets.h src/modern/event_data.h src/modern/event_core.h $(SPU_STATE_HEADERS)
EVENT_LIFECYCLE_LIBS := $(BUILD)/modern/event-lifecycle.a $(EVENT_ACTION_LIBS) $(BUILD)/modern/sound-state.a $(BUILD)/modern/sound-reverb.a $(SPU_VOICE_LIBRARY) $(BUILD)/modern/heap.a $(BUILD)/modern/psyz.a $(BUILD)/modern/backdrop.a
EVENT_LIFECYCLE_SANITIZE := $(EVENT_LIFECYCLE_SRCS) $(EVENT_ACTION_SOURCES) $(SPU_STATE_GAME) $(SPU_STATE_DATA) $(SPU_REVERB_GAME) $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) $(MODERN_HEAP_SRCS) $(MODERN_HEAP_SUPPORT) src/modern/matrix_copy.c src/modern/model_vertices.c src/modern/circuit_nearest_section.c src/modern/circuit_nearest_object.c src/spu.c src/gte.c

$(EVENT_LIFECYCLE_OBJS): $(BUILD)/modern/event-lifecycle/%.o: src/modern/%.c $(EVENT_LIFECYCLE_HEADERS) src/modern/event_lifecycle.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/event-lifecycle.a: $(EVENT_LIFECYCLE_OBJS)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/modern/check-event-lifecycle: tests/modern_event_lifecycle.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_LIFECYCLE_LIBS) src/spu.c src/gte.c src/modern/event_lifecycle.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(EVENT_LIFECYCLE_LIBS) -Wl,--end-group src/spu.c src/gte.c

$(BUILD)/modern/check-event-lifecycle-sanitize: tests/modern_event_lifecycle.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_LIFECYCLE_SANITIZE) $(SPU_VOICE_VENDOR) $(SPU_VOICE_DEPS) src/modern/event_lifecycle.mk Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(EVENT_LIFECYCLE_SANITIZE)

check-event-lifecycle: $(BUILD)/modern/check-event-lifecycle $(BUILD)/modern/check-event-lifecycle-sanitize
	$(BUILD)/modern/check-event-lifecycle $(BUILD)/modern/event-lifecycle-native.bin
	tools/check_capture.sh $(BUILD)/modern/event-lifecycle-native.bin event-lifecycle.bin
	$(BUILD)/modern/check-event-lifecycle-sanitize $(BUILD)/modern/event-lifecycle-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/event-lifecycle-sanitize.bin event-lifecycle.bin

all: $(BUILD)/modern/event-lifecycle.a

$(BUILD)/modern/check-event-scene: tests/modern_event_scene.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_LIFECYCLE_LIBS) src/spu.c src/gte.c src/modern/event_lifecycle.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< src/spu.c src/gte.c -Wl,--start-group $(EVENT_LIFECYCLE_LIBS) -Wl,--end-group

$(BUILD)/modern/check-event-scene-sanitize: tests/modern_event_scene.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_LIFECYCLE_SANITIZE) $(SPU_VOICE_VENDOR) $(SPU_VOICE_DEPS) src/modern/event_lifecycle.mk Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(EVENT_LIFECYCLE_SANITIZE)

check-event-scene: $(BUILD)/modern/check-event-scene $(BUILD)/modern/check-event-scene-sanitize
	$(BUILD)/modern/check-event-scene $(BUILD)/modern/event-scene-native.bin
	tools/check_capture.sh $(BUILD)/modern/event-scene-native.bin event-scene.bin
	$(BUILD)/modern/check-event-scene-sanitize $(BUILD)/modern/event-scene-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/event-scene-sanitize.bin event-scene.bin

check-modern-checks: check-event-lifecycle check-event-scene
EVENT_STEP_LIBS := $(BUILD)/modern/event-scene-step.a $(EVENT_LIFECYCLE_LIBS) $(GAME_TEST_LIBS)
EVENT_STEP_SANITIZE := $(sort src/modern/event_scene_step.c src/modern/droid_draw.c $(EVENT_LIFECYCLE_SANITIZE) $(GAME_SANITIZE_SRCS))
$(BUILD)/modern/event-scene-step.o: src/modern/event_scene_step.c $(EVENT_LIFECYCLE_HEADERS) src/modern/events.h src/modern/game_renderer.h src/modern/effects.h src/modern/event_lifecycle.mk Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(BUILD)/modern/droid-draw.o: src/modern/droid_draw.c src/modern/rescue_droid.h src/modern/droid_state.h src/modern/events.h src/modern/game_renderer.h src/modern/effects.h src/modern/transform_ops.h src/modern/event_lifecycle.mk Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(BUILD)/modern/event-scene-step.a: $(BUILD)/modern/event-scene-step.o $(BUILD)/modern/droid-draw.o
	$(AR) rcs $@ $^
$(BUILD)/modern/check-event-step: tests/modern_event_step.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_STEP_LIBS) src/spu.c src/modern/event_lifecycle.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(EVENT_STEP_LIBS) -Wl,--end-group src/spu.c
$(BUILD)/modern/check-event-step-sanitize: tests/modern_event_step.c $(EVENT_LIFECYCLE_HEADERS) $(EVENT_STEP_SANITIZE) $(SPU_VOICE_VENDOR) $(SPU_VOICE_DEPS) src/modern/event_lifecycle.mk Makefile | $(BUILD)/modern
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fwrapv -o $@ $< $(EVENT_STEP_SANITIZE)
check-event-step: $(BUILD)/modern/check-event-step $(BUILD)/modern/check-event-step-sanitize
	$(BUILD)/modern/check-event-step $(BUILD)/modern/event-step-native.bin
	tools/check_capture.sh $(BUILD)/modern/event-step-native.bin event-step.bin
	$(BUILD)/modern/check-event-step-sanitize $(BUILD)/modern/event-step-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/event-step-sanitize.bin event-step.bin
all: $(BUILD)/modern/event-scene-step.a
check-modern-checks: check-event-step
.PHONY: check-event-lifecycle check-event-scene check-event-step
-include $(EVENT_LIFECYCLE_OBJS:.o=.d) $(BUILD)/modern/event-scene-step.d $(BUILD)/modern/droid-draw.d
