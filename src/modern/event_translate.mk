# Included near the end of Makefile.
EVENT_TRANSLATE_SOURCE := src/modern/event_translate.c
EVENT_TRANSLATE_HEADERS := src/modern/event_translate.h \
    $(PSYZ)/psyz/include/psyz/types.h src/modern/game/event_script.h src/modern/game/object_header.h src/modern/game/transform_object.h src/modern/game/variable_records.h
EVENT_TRANSLATE_FRAGMENT := src/modern/event_translate.mk
EVENT_TRANSLATE_OBJECT := $(BUILD)/modern/event-translate/event_translate.o

$(EVENT_TRANSLATE_OBJECT): $(EVENT_TRANSLATE_SOURCE) $(EVENT_TRANSLATE_HEADERS) $(EVENT_TRANSLATE_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/event-translate.a: $(EVENT_TRANSLATE_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/modern/check-event-translate: tests/modern_event_translate.c $(EVENT_TRANSLATE_HEADERS) $(BUILD)/modern/event-translate.a $(EVENT_TRANSLATE_FRAGMENT) Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/event-translate.a

$(BUILD)/modern/check-event-translate-sanitize: tests/modern_event_translate.c $(EVENT_TRANSLATE_SOURCE) $(EVENT_TRANSLATE_HEADERS) $(EVENT_TRANSLATE_FRAGMENT) Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(EVENT_TRANSLATE_SOURCE)

check-event-translate: $(BUILD)/modern/check-event-translate $(BUILD)/modern/check-event-translate-sanitize
	$(BUILD)/modern/check-event-translate $(BUILD)/modern/event-translate-native.bin
	tools/check_capture.sh $(BUILD)/modern/event-translate-native.bin event-translate.bin
	$(BUILD)/modern/check-event-translate-sanitize $(BUILD)/modern/event-translate-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/event-translate-sanitize.bin event-translate.bin

all: $(BUILD)/modern/event-translate.a
check-modern-checks: check-event-translate

.PHONY: check-event-translate
-include $(EVENT_TRANSLATE_OBJECT:.o=.d)
