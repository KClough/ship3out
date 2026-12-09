# Included near the end of Makefile.
EVENT_RETARGET_SOURCE := src/modern/event_retarget.c
EVENT_RETARGET_HEADERS := src/modern/event_retarget.h src/modern/texture_store.h \
    src/modern/resources.h src/modern/heap.h src/modern/asset.h \
    $(PSYZ)/psyz/include/psyz/types.h src/modern/game/variable_records.h src/modern/game/quad_texture.h src/modern/game/heap_blk.h \
    src/modern/files.h
EVENT_RETARGET_FRAGMENT := src/modern/event_retarget.mk
EVENT_RETARGET_OBJECT := $(BUILD)/modern/event-retarget/event_retarget.o

$(EVENT_RETARGET_OBJECT): $(EVENT_RETARGET_SOURCE) $(EVENT_RETARGET_HEADERS) $(EVENT_RETARGET_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/event-retarget.a: $(EVENT_RETARGET_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/modern/check-event-retarget: tests/modern_event_retarget.c $(EVENT_RETARGET_HEADERS) $(BUILD)/modern/event-retarget.a $(EVENT_RETARGET_FRAGMENT) Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/event-retarget.a

$(BUILD)/modern/check-event-retarget-sanitize: tests/modern_event_retarget.c $(EVENT_RETARGET_SOURCE) $(EVENT_RETARGET_HEADERS) $(EVENT_RETARGET_FRAGMENT) Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(EVENT_RETARGET_SOURCE)

check-event-retarget: $(BUILD)/modern/check-event-retarget $(BUILD)/modern/check-event-retarget-sanitize
	$(BUILD)/modern/check-event-retarget $(BUILD)/modern/event-retarget-native.bin
	tools/check_capture.sh $(BUILD)/modern/event-retarget-native.bin event-retarget.bin
	$(BUILD)/modern/check-event-retarget-sanitize $(BUILD)/modern/event-retarget-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/event-retarget-sanitize.bin event-retarget.bin

all: $(BUILD)/modern/event-retarget.a
check-modern-checks: check-event-retarget

.PHONY: check-event-retarget
-include $(EVENT_RETARGET_OBJECT:.o=.d)
