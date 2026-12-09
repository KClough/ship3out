# Shared native model geometry and backdrop simulation.
BACKDROP_UNITS := backdrop_sprite_respawn backdrop_object_respawn backdrop_update model_vertices model_bounds
BACKDROP_SOURCES := $(addprefix src/modern/,$(addsuffix .c,$(BACKDROP_UNITS)))
BACKDROP_OBJECTS := $(addprefix $(BUILD)/modern/backdrop/,$(addsuffix .o,$(BACKDROP_UNITS)))
BACKDROP_HEADERS := src/modern/backdrop_simulation.h src/modern/model_geometry.h src/modern/model_geometry_internal.h src/modern/gte_math.h src/modern/game/backdrop.h src/modern/game/variable_records.h src/modern/game/object_header.h src/modern/game/transform_object.h src/modern/game/view.h
BACKDROP_LIBS := $(BUILD)/modern/backdrop.a $(BUILD)/modern/game.a $(BUILD)/modern/math.a
BACKDROP_SANITIZE := $(BACKDROP_SOURCES) src/modern/effect_random.c $(MATH_CORE) $(MATH_TABLE) src/modern/data/rsin_quarter_wave_table.c src/gte.c

$(BACKDROP_OBJECTS): $(BUILD)/modern/backdrop/%.o: src/modern/%.c $(BACKDROP_HEADERS) src/modern/backdrop.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/backdrop.a: $(BACKDROP_OBJECTS)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/modern/check-backdrop: tests/modern_backdrop.c $(BACKDROP_HEADERS) $(BACKDROP_LIBS) src/modern/backdrop.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(BACKDROP_LIBS) -Wl,--end-group

$(BUILD)/modern/check-backdrop-sanitize: tests/modern_backdrop.c $(BACKDROP_HEADERS) $(BACKDROP_SANITIZE) src/modern/backdrop.mk Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(BACKDROP_SANITIZE)

check-backdrop: $(BUILD)/modern/check-backdrop $(BUILD)/modern/check-backdrop-sanitize
	$(BUILD)/modern/check-backdrop $(BUILD)/modern/backdrop-native.bin
	tools/check_capture.sh $(BUILD)/modern/backdrop-native.bin backdrop.bin
	$(BUILD)/modern/check-backdrop-sanitize $(BUILD)/modern/backdrop-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/backdrop-sanitize.bin backdrop.bin

all: $(BUILD)/modern/backdrop.a
check-modern-checks: check-backdrop
.PHONY: check-backdrop
-include $(BACKDROP_OBJECTS:.o=.d)
