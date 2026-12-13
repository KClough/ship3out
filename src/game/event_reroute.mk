# Included near the end of Makefile.
EVENT_REROUTE_SOURCE := src/game/event_reroute.c
EVENT_REROUTE_HEADERS := src/game/event_reroute.h src/game/texture_store.h \
    src/game/resources.h src/game/asset.h src/game/heap.h src/game/files.h \
    $(PSYZ)/psyz/include/psyz/types.h src/game/types/variable_records.h src/game/types/quad_texture.h src/game/types/heap_blk.h
EVENT_REROUTE_FRAGMENT := src/game/event_reroute.mk
EVENT_REROUTE_OBJECT := $(BUILD)/game/event-reroute/event_reroute.o

$(EVENT_REROUTE_OBJECT): $(EVENT_REROUTE_SOURCE) $(EVENT_REROUTE_HEADERS) $(EVENT_REROUTE_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/event-reroute.a: $(EVENT_REROUTE_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/game/check-event-reroute: tests/game_event_reroute.c $(EVENT_REROUTE_HEADERS) $(BUILD)/game/event-reroute.a $(EVENT_REROUTE_FRAGMENT) Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/event-reroute.a

$(BUILD)/game/check-event-reroute-sanitize: tests/game_event_reroute.c $(EVENT_REROUTE_SOURCE) $(EVENT_REROUTE_HEADERS) $(EVENT_REROUTE_FRAGMENT) Makefile | $(BUILD)/game
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(EVENT_REROUTE_SOURCE)

check-event-reroute: $(BUILD)/game/check-event-reroute $(BUILD)/game/check-event-reroute-sanitize
	$(BUILD)/game/check-event-reroute $(BUILD)/game/event-reroute-native.bin
	tools/check_capture.sh $(BUILD)/game/event-reroute-native.bin event-reroute.bin
	$(BUILD)/game/check-event-reroute-sanitize $(BUILD)/game/event-reroute-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/event-reroute-sanitize.bin event-reroute.bin

all: $(BUILD)/game/event-reroute.a
game-checks: check-event-reroute

.PHONY: check-event-reroute
-include $(EVENT_REROUTE_OBJECT:.o=.d)
