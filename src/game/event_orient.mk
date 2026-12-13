# Included near the end of Makefile.
EVENT_ORIENT_SOURCE := src/game/event_orient.c
EVENT_ORIENT_HEADERS := src/game/event_orient.h src/game/gte_native.h \
    include/wipe/gte.h \
    $(addprefix $(PSYZ)/psyz/include/,psyz/types.h libgte.h) src/game/types/event_script.h src/game/types/object_header.h src/game/types/transform_object.h src/game/types/variable_records.h
EVENT_ORIENT_FRAGMENT := src/game/event_orient.mk
EVENT_ORIENT_OBJECT := $(BUILD)/game/event-orient/event_orient.o

$(EVENT_ORIENT_OBJECT): $(EVENT_ORIENT_SOURCE) $(EVENT_ORIENT_HEADERS) $(EVENT_ORIENT_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/event-orient.a: $(EVENT_ORIENT_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/game/check-event-orient: tests/game_event_orient.c $(EVENT_ORIENT_HEADERS) $(BUILD)/game/event-orient.a \
    $(BUILD)/game/psyz.a $(BUILD)/game/renderer/gte.o $(EVENT_ORIENT_FRAGMENT) Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/event-orient.a \
	    $(BUILD)/game/psyz.a $(BUILD)/game/renderer/gte.o

$(BUILD)/game/check-event-orient-sanitize: tests/game_event_orient.c $(EVENT_ORIENT_SOURCE) $(EVENT_ORIENT_HEADERS) \
    $(BUILD)/game/psyz.a src/gte.c $(EVENT_ORIENT_FRAGMENT) Makefile | $(BUILD)/game
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(EVENT_ORIENT_SOURCE) $(BUILD)/game/psyz.a src/gte.c

check-event-orient: $(BUILD)/game/check-event-orient $(BUILD)/game/check-event-orient-sanitize
	$(BUILD)/game/check-event-orient $(BUILD)/game/event-orient-native.bin
	tools/check_capture.sh $(BUILD)/game/event-orient-native.bin event-orient.bin
	$(BUILD)/game/check-event-orient-sanitize $(BUILD)/game/event-orient-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/event-orient-sanitize.bin event-orient.bin

all: $(BUILD)/game/event-orient.a
game-checks: check-event-orient

.PHONY: check-event-orient
-include $(EVENT_ORIENT_OBJECT:.o=.d)
