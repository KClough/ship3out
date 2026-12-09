# Actual native heap/geometry/SDK closure.
EFFECT_CONSTRUCTION_UNITS := backdrop_bounds backdrop_init weather_init weather_direction weather_point_respawn weather_lanes_init \
    weather_update effect_banks effect_debris_camera effect_debris_spawn effect_section_debris effect_eligible \
    racer_effect_bit effect_debris_burst effect_trail_burst effect_wreck_smoke output_list_render effect_update \
    effect_substep
EFFECT_CONSTRUCTION_SOURCES := $(addprefix src/modern/,$(addsuffix .c,$(EFFECT_CONSTRUCTION_UNITS)))
EFFECT_CONSTRUCTION_OBJECTS := $(addprefix $(BUILD)/modern/effect-construction/,$(addsuffix .o,$(EFFECT_CONSTRUCTION_UNITS)))
EFFECT_CONSTRUCTION_HEADERS := src/modern/racer_effects.h src/modern/effect_simulation.h src/modern/backdrop_storage.h src/modern/weather_simulation.h $(BACKDROP_HEADERS) $(EVENT_LIFECYCLE_HEADERS) src/modern/asset.h src/modern/game/lane_table.h src/modern/game/track.h
EFFECT_CONSTRUCTION_LIBS := $(BUILD)/modern/effect-construction.a $(EVENT_LIFECYCLE_LIBS) $(GAME_TEST_LIBS)
EFFECT_CONSTRUCTION_SANITIZE := $(sort $(EFFECT_CONSTRUCTION_SOURCES) $(GAME_SANITIZE_SRCS) src/modern/racer_button_held.c src/modern/racer_type_zero.c src/modern/racer_type_zero_mode_one.c $(EVENT_LIFECYCLE_SANITIZE) $(BACKDROP_SOURCES) src/modern/effect_random.c src/modern/effect_screen_sprite.c src/modern/effect_flare.c $(MATH_CORE) $(MATH_TABLE))

$(EFFECT_CONSTRUCTION_OBJECTS): $(BUILD)/modern/effect-construction/%.o: src/modern/%.c $(EFFECT_CONSTRUCTION_HEADERS) src/modern/effect_construction.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/effect-construction.a: $(EFFECT_CONSTRUCTION_OBJECTS)
	rm -f $@
	$(AR) rcs $@ $^

$(BUILD)/modern/check-effect-construction: tests/modern_effect_construction.c $(EFFECT_CONSTRUCTION_HEADERS) $(EFFECT_CONSTRUCTION_LIBS) src/modern/effect_construction.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(EFFECT_CONSTRUCTION_LIBS) -Wl,--end-group
$(BUILD)/modern/check-effect-construction-sanitize: tests/modern_effect_construction.c $(EFFECT_CONSTRUCTION_HEADERS) $(EFFECT_CONSTRUCTION_SANITIZE) src/modern/effect_construction.mk Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) -I$(PSYZ)/decomp/src/libgpu -I$(PSYZ)/decomp/src/libspu $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(EFFECT_CONSTRUCTION_SANITIZE)

check-effect-construction: $(BUILD)/modern/check-effect-construction $(BUILD)/modern/check-effect-construction-sanitize
	$(BUILD)/modern/check-effect-construction $(BUILD)/modern/effect-construction-native.bin $(BUILD)/modern/effect-construction-native-code.bin
	tools/check_capture.sh $(BUILD)/modern/effect-construction-native.bin effect-construction.bin
	$(BUILD)/modern/check-effect-construction-sanitize $(BUILD)/modern/effect-construction-sanitize.bin $(BUILD)/modern/effect-construction-sanitize-code.bin
	tools/check_capture.sh $(BUILD)/modern/effect-construction-sanitize.bin effect-construction.bin
	cmp $(BUILD)/modern/effect-construction-native-code.bin $(BUILD)/modern/effect-construction-sanitize-code.bin

all: $(BUILD)/modern/effect-construction.a
check-modern-checks: check-effect-construction
.PHONY: check-effect-construction

OUTPUT_RENDER_HEADERS := src/modern/output_list.h src/modern/game/output_list_entry.h
OUTPUT_RENDER_LIBS := $(EFFECT_CONSTRUCTION_LIBS) $(GAME_TEST_LIBS)
OUTPUT_RENDER_SANITIZE := $(sort $(GAME_SANITIZE_SRCS) src/modern/output_list_render.c src/modern/effect_eligible.c)
$(BUILD)/modern/check-output-render: tests/modern_output_render.c $(OUTPUT_RENDER_HEADERS) $(OUTPUT_RENDER_LIBS) src/modern/effect_construction.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(OUTPUT_RENDER_LIBS) -Wl,--end-group
$(BUILD)/modern/check-output-render-sanitize: tests/modern_output_render.c $(OUTPUT_RENDER_HEADERS) $(OUTPUT_RENDER_SANITIZE) $(BUILD)/modern/psyz.a src/modern/effect_construction.mk Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(OUTPUT_RENDER_SANITIZE) $(BUILD)/modern/psyz.a
check-output-render: $(BUILD)/modern/check-output-render $(BUILD)/modern/check-output-render-sanitize
	$(BUILD)/modern/check-output-render $(BUILD)/modern/output-render-native.bin $(BUILD)/modern/output-render-native-code.bin
	tools/check_capture.sh $(BUILD)/modern/output-render-native.bin output-render.bin
	$(BUILD)/modern/check-output-render-sanitize $(BUILD)/modern/output-render-sanitize.bin $(BUILD)/modern/output-render-sanitize-code.bin
	tools/check_capture.sh $(BUILD)/modern/output-render-sanitize.bin output-render.bin
	cmp $(BUILD)/modern/output-render-native-code.bin $(BUILD)/modern/output-render-sanitize-code.bin
check-modern-checks: check-output-render
.PHONY: check-output-render
-include $(EFFECT_CONSTRUCTION_OBJECTS:.o=.d)
