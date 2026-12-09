# Included near the end of Makefile.
EVENT_REROUTE_SOURCE := src/modern/event_reroute.c
EVENT_REROUTE_HEADERS := src/modern/event_reroute.h src/modern/texture_store.h \
    src/modern/resources.h src/modern/asset.h src/modern/heap.h src/modern/files.h \
    $(PSYZ)/psyz/include/psyz/types.h src/modern/game/variable_records.h src/modern/game/quad_texture.h src/modern/game/heap_blk.h
EVENT_REROUTE_FRAGMENT := src/modern/event_reroute.mk
EVENT_REROUTE_OBJECT := $(BUILD)/modern/event-reroute/event_reroute.o

$(EVENT_REROUTE_OBJECT): $(EVENT_REROUTE_SOURCE) $(EVENT_REROUTE_HEADERS) $(EVENT_REROUTE_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/event-reroute.a: $(EVENT_REROUTE_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/modern/check-event-reroute: tests/modern_event_reroute.c $(EVENT_REROUTE_HEADERS) $(BUILD)/modern/event-reroute.a $(EVENT_REROUTE_FRAGMENT) Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/event-reroute.a

$(BUILD)/modern/check-event-reroute-sanitize: tests/modern_event_reroute.c $(EVENT_REROUTE_SOURCE) $(EVENT_REROUTE_HEADERS) $(EVENT_REROUTE_FRAGMENT) Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(EVENT_REROUTE_SOURCE)

check-event-reroute: $(BUILD)/modern/check-event-reroute $(BUILD)/modern/check-event-reroute-sanitize
	$(BUILD)/modern/check-event-reroute $(BUILD)/modern/event-reroute-native.bin
	tools/check_capture.sh $(BUILD)/modern/event-reroute-native.bin event-reroute.bin
	$(BUILD)/modern/check-event-reroute-sanitize $(BUILD)/modern/event-reroute-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/event-reroute-sanitize.bin event-reroute.bin

all: $(BUILD)/modern/event-reroute.a
check-modern-checks: check-event-reroute

.PHONY: check-event-reroute
-include $(EVENT_REROUTE_OBJECT:.o=.d)
