# Actual native heap/geometry/SDK closure.
EFFECT_CONSTRUCTION_UNITS := backdrop_bounds backdrop_init weather_init weather_direction weather_point_respawn weather_lanes_init \
    weather_update effect_banks effect_debris_camera effect_debris_spawn effect_section_debris effect_eligible \
    racer_effect_bit effect_debris_burst effect_trail_burst effect_wreck_smoke output_list_render effect_update \
    effect_substep
EFFECT_CONSTRUCTION_SOURCES := $(addprefix src/game/,$(addsuffix .c,$(EFFECT_CONSTRUCTION_UNITS)))
EFFECT_CONSTRUCTION_OBJECTS := $(addprefix $(BUILD)/game/effect-construction/,$(addsuffix .o,$(EFFECT_CONSTRUCTION_UNITS)))
EFFECT_CONSTRUCTION_HEADERS := src/game/racer_effects.h src/game/effect_simulation.h src/game/backdrop_storage.h src/game/weather_simulation.h $(BACKDROP_HEADERS) $(EVENT_LIFECYCLE_HEADERS) src/game/asset.h src/game/types/lane_table.h src/game/types/track.h
EFFECT_CONSTRUCTION_LIBS := $(BUILD)/game/effect-construction.a $(EVENT_LIFECYCLE_LIBS) $(GAME_TEST_LIBS)
EFFECT_CONSTRUCTION_SANITIZE := $(sort $(EFFECT_CONSTRUCTION_SOURCES) $(GAME_SANITIZE_SRCS) src/game/racer_button_held.c src/game/racer_type_zero.c src/game/racer_type_zero_mode_one.c $(EVENT_LIFECYCLE_SANITIZE) $(BACKDROP_SOURCES) src/game/effect_random.c src/game/effect_screen_sprite.c src/game/effect_flare.c $(MATH_CORE) $(MATH_TABLE))

$(EFFECT_CONSTRUCTION_OBJECTS): $(BUILD)/game/effect-construction/%.o: src/game/%.c $(EFFECT_CONSTRUCTION_HEADERS) src/game/effect_construction.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/effect-construction.a: $(EFFECT_CONSTRUCTION_OBJECTS)
	rm -f $@
	$(AR) rcs $@ $^

$(BUILD)/game/check-effect-construction: tests/game_effect_construction.c $(EFFECT_CONSTRUCTION_HEADERS) $(EFFECT_CONSTRUCTION_LIBS) src/game/effect_construction.mk Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(EFFECT_CONSTRUCTION_LIBS) -Wl,--end-group
$(BUILD)/game/check-effect-construction-sanitize: tests/game_effect_construction.c $(EFFECT_CONSTRUCTION_HEADERS) $(EFFECT_CONSTRUCTION_SANITIZE) $(RACER_SANITIZE_LIBS) $(SPU_VOICE_VENDOR) $(SPU_VOICE_DEPS) src/game/effect_construction.mk Makefile | $(BUILD)/game
	$(CC) $(GAME_GRAPHICS_CFLAGS) -I$(PSYZ)/decomp/src/libgpu -I$(PSYZ)/decomp/src/libspu $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(EFFECT_CONSTRUCTION_SANITIZE) $(call GROUP_LIBS,$(RACER_SANITIZE_LIBS)) -lm

check-effect-construction: $(BUILD)/game/check-effect-construction $(BUILD)/game/check-effect-construction-sanitize
	$(BUILD)/game/check-effect-construction $(BUILD)/game/effect-construction-native.bin $(BUILD)/game/effect-construction-native-code.bin
	tools/check_capture.sh $(BUILD)/game/effect-construction-native.bin effect-construction.bin
	$(BUILD)/game/check-effect-construction-sanitize $(BUILD)/game/effect-construction-sanitize.bin $(BUILD)/game/effect-construction-sanitize-code.bin
	tools/check_capture.sh $(BUILD)/game/effect-construction-sanitize.bin effect-construction.bin
	cmp $(BUILD)/game/effect-construction-native-code.bin $(BUILD)/game/effect-construction-sanitize-code.bin

all: $(BUILD)/game/effect-construction.a
game-checks: check-effect-construction
.PHONY: check-effect-construction

OUTPUT_RENDER_HEADERS := src/game/output_list.h src/game/types/output_list_entry.h
OUTPUT_RENDER_LIBS := $(EFFECT_CONSTRUCTION_LIBS) $(GAME_TEST_LIBS)
OUTPUT_RENDER_SANITIZE := $(sort $(GAME_SANITIZE_SRCS) src/game/output_list_render.c src/game/effect_eligible.c src/spu.c)
$(BUILD)/game/check-output-render: tests/game_output_render.c $(OUTPUT_RENDER_HEADERS) $(OUTPUT_RENDER_LIBS) src/game/effect_construction.mk Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(OUTPUT_RENDER_LIBS) -Wl,--end-group
$(BUILD)/game/check-output-render-sanitize: tests/game_output_render.c $(OUTPUT_RENDER_HEADERS) $(OUTPUT_RENDER_SANITIZE) $(RACER_SANITIZE_LIBS) src/game/effect_construction.mk Makefile | $(BUILD)/game
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(OUTPUT_RENDER_SANITIZE) $(call GROUP_LIBS,$(RACER_SANITIZE_LIBS)) -lm
check-output-render: $(BUILD)/game/check-output-render $(BUILD)/game/check-output-render-sanitize
	$(BUILD)/game/check-output-render $(BUILD)/game/output-render-native.bin $(BUILD)/game/output-render-native-code.bin
	tools/check_capture.sh $(BUILD)/game/output-render-native.bin output-render.bin
	$(BUILD)/game/check-output-render-sanitize $(BUILD)/game/output-render-sanitize.bin $(BUILD)/game/output-render-sanitize-code.bin
	tools/check_capture.sh $(BUILD)/game/output-render-sanitize.bin output-render.bin
	cmp $(BUILD)/game/output-render-native-code.bin $(BUILD)/game/output-render-sanitize-code.bin
game-checks: check-output-render
.PHONY: check-output-render
-include $(EFFECT_CONSTRUCTION_OBJECTS:.o=.d)
