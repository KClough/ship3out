# Included near the end of Makefile.
EVENT_ORIENT_SOURCE := src/modern/event_orient.c
EVENT_ORIENT_HEADERS := src/modern/event_orient.h src/modern/gte_native.h \
    include/wipe/gte.h \
    $(addprefix $(PSYZ)/psyz/include/,psyz/types.h libgte.h) src/modern/game/event_script.h src/modern/game/object_header.h src/modern/game/transform_object.h src/modern/game/variable_records.h
EVENT_ORIENT_FRAGMENT := src/modern/event_orient.mk
EVENT_ORIENT_OBJECT := $(BUILD)/modern/event-orient/event_orient.o

$(EVENT_ORIENT_OBJECT): $(EVENT_ORIENT_SOURCE) $(EVENT_ORIENT_HEADERS) $(EVENT_ORIENT_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/event-orient.a: $(EVENT_ORIENT_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/modern/check-event-orient: tests/modern_event_orient.c $(EVENT_ORIENT_HEADERS) $(BUILD)/modern/event-orient.a \
    $(BUILD)/modern/psyz.a $(BUILD)/modern/renderer/gte.o $(EVENT_ORIENT_FRAGMENT) Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/event-orient.a \
	    $(BUILD)/modern/psyz.a $(BUILD)/modern/renderer/gte.o

$(BUILD)/modern/check-event-orient-sanitize: tests/modern_event_orient.c $(EVENT_ORIENT_SOURCE) $(EVENT_ORIENT_HEADERS) \
    $(BUILD)/modern/psyz.a src/gte.c $(EVENT_ORIENT_FRAGMENT) Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(EVENT_ORIENT_SOURCE) $(BUILD)/modern/psyz.a src/gte.c

check-event-orient: $(BUILD)/modern/check-event-orient $(BUILD)/modern/check-event-orient-sanitize
	$(BUILD)/modern/check-event-orient $(BUILD)/modern/event-orient-native.bin
	tools/check_capture.sh $(BUILD)/modern/event-orient-native.bin event-orient.bin
	$(BUILD)/modern/check-event-orient-sanitize $(BUILD)/modern/event-orient-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/event-orient-sanitize.bin event-orient.bin

all: $(BUILD)/modern/event-orient.a
check-modern-checks: check-event-orient

.PHONY: check-event-orient
-include $(EVENT_ORIENT_OBJECT:.o=.d)
