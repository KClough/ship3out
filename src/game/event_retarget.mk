# Included near the end of Makefile.
EVENT_RETARGET_SOURCE := src/game/event_retarget.c
EVENT_RETARGET_HEADERS := src/game/event_retarget.h src/game/texture_store.h \
    src/game/resources.h src/game/heap.h src/game/asset.h \
    $(PSYZ)/psyz/include/psyz/types.h src/game/types/variable_records.h src/game/types/quad_texture.h src/game/types/heap_blk.h \
    src/game/files.h
EVENT_RETARGET_FRAGMENT := src/game/event_retarget.mk
EVENT_RETARGET_OBJECT := $(BUILD)/game/event-retarget/event_retarget.o

$(EVENT_RETARGET_OBJECT): $(EVENT_RETARGET_SOURCE) $(EVENT_RETARGET_HEADERS) $(EVENT_RETARGET_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/event-retarget.a: $(EVENT_RETARGET_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/game/check-event-retarget: tests/game_event_retarget.c $(EVENT_RETARGET_HEADERS) $(BUILD)/game/event-retarget.a $(EVENT_RETARGET_FRAGMENT) Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/event-retarget.a

$(BUILD)/game/check-event-retarget-sanitize: tests/game_event_retarget.c $(EVENT_RETARGET_SOURCE) $(EVENT_RETARGET_HEADERS) $(EVENT_RETARGET_FRAGMENT) Makefile | $(BUILD)/game
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -o $@ $< $(EVENT_RETARGET_SOURCE)

check-event-retarget: $(BUILD)/game/check-event-retarget $(BUILD)/game/check-event-retarget-sanitize
	$(BUILD)/game/check-event-retarget $(BUILD)/game/event-retarget-native.bin
	tools/check_capture.sh $(BUILD)/game/event-retarget-native.bin event-retarget.bin
	$(BUILD)/game/check-event-retarget-sanitize $(BUILD)/game/event-retarget-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/event-retarget-sanitize.bin event-retarget.bin

all: $(BUILD)/game/event-retarget.a
game-checks: check-event-retarget

.PHONY: check-event-retarget
-include $(EVENT_RETARGET_OBJECT:.o=.d)
