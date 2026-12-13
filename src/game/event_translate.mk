# Included near the end of Makefile.
EVENT_TRANSLATE_SOURCE := src/game/event_translate.c
EVENT_TRANSLATE_HEADERS := src/game/event_translate.h \
    $(PSYZ)/psyz/include/psyz/types.h src/game/types/event_script.h src/game/types/object_header.h src/game/types/transform_object.h src/game/types/variable_records.h
EVENT_TRANSLATE_FRAGMENT := src/game/event_translate.mk
EVENT_TRANSLATE_OBJECT := $(BUILD)/game/event-translate/event_translate.o

$(EVENT_TRANSLATE_OBJECT): $(EVENT_TRANSLATE_SOURCE) $(EVENT_TRANSLATE_HEADERS) $(EVENT_TRANSLATE_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/event-translate.a: $(EVENT_TRANSLATE_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/game/check-event-translate: tests/game_event_translate.c $(EVENT_TRANSLATE_HEADERS) $(BUILD)/game/event-translate.a $(EVENT_TRANSLATE_FRAGMENT) Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/event-translate.a

$(BUILD)/game/check-event-translate-sanitize: tests/game_event_translate.c $(EVENT_TRANSLATE_SOURCE) $(EVENT_TRANSLATE_HEADERS) $(EVENT_TRANSLATE_FRAGMENT) Makefile | $(BUILD)/game
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(EVENT_TRANSLATE_SOURCE)

check-event-translate: $(BUILD)/game/check-event-translate $(BUILD)/game/check-event-translate-sanitize
	$(BUILD)/game/check-event-translate $(BUILD)/game/event-translate-native.bin
	tools/check_capture.sh $(BUILD)/game/event-translate-native.bin event-translate.bin
	$(BUILD)/game/check-event-translate-sanitize $(BUILD)/game/event-translate-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/event-translate-sanitize.bin event-translate.bin

all: $(BUILD)/game/event-translate.a
game-checks: check-event-translate

.PHONY: check-event-translate
-include $(EVENT_TRANSLATE_OBJECT:.o=.d)
