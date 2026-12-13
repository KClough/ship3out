# Shared native model geometry and backdrop simulation.
BACKDROP_UNITS := backdrop_sprite_respawn backdrop_object_respawn backdrop_update model_vertices model_bounds
BACKDROP_SOURCES := $(addprefix src/game/,$(addsuffix .c,$(BACKDROP_UNITS)))
BACKDROP_OBJECTS := $(addprefix $(BUILD)/game/backdrop/,$(addsuffix .o,$(BACKDROP_UNITS)))
BACKDROP_HEADERS := src/game/backdrop_simulation.h src/game/model_geometry.h src/game/model_geometry_internal.h src/game/gte_math.h src/game/types/backdrop.h src/game/types/variable_records.h src/game/types/object_header.h src/game/types/transform_object.h src/game/types/view.h
BACKDROP_LIBS := $(BUILD)/game/backdrop.a $(BUILD)/game/game.a $(BUILD)/game/math.a
BACKDROP_SANITIZE := $(BACKDROP_SOURCES) src/game/effect_random.c $(MATH_CORE) $(MATH_TABLE) src/game/data/rsin_quarter_wave_table.c src/gte.c

$(BACKDROP_OBJECTS): $(BUILD)/game/backdrop/%.o: src/game/%.c $(BACKDROP_HEADERS) src/game/backdrop.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/backdrop.a: $(BACKDROP_OBJECTS)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/game/check-backdrop: tests/game_backdrop.c $(BACKDROP_HEADERS) $(BACKDROP_LIBS) src/game/backdrop.mk Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(BACKDROP_LIBS) -Wl,--end-group

$(BUILD)/game/check-backdrop-sanitize: tests/game_backdrop.c $(BACKDROP_HEADERS) $(BACKDROP_SANITIZE) src/game/backdrop.mk Makefile | $(BUILD)/game
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(BACKDROP_SANITIZE)

check-backdrop: $(BUILD)/game/check-backdrop $(BUILD)/game/check-backdrop-sanitize
	$(BUILD)/game/check-backdrop $(BUILD)/game/backdrop-native.bin
	tools/check_capture.sh $(BUILD)/game/backdrop-native.bin backdrop.bin
	$(BUILD)/game/check-backdrop-sanitize $(BUILD)/game/backdrop-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/backdrop-sanitize.bin backdrop.bin

all: $(BUILD)/game/backdrop.a
game-checks: check-backdrop
.PHONY: check-backdrop
-include $(BACKDROP_OBJECTS:.o=.d)
