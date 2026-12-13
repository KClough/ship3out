# Included near the end of the main Makefile. Native event decoding and partial
# matrix copy.
EVENT_CORE_UNITS := event_operation matrix_copy_part
EVENT_CORE_SRCS := $(addprefix src/game/,$(addsuffix .c,$(EVENT_CORE_UNITS)))
EVENT_CORE_OBJS := $(addprefix $(BUILD)/game/event-core/,$(addsuffix .o,$(EVENT_CORE_UNITS)))
EVENT_CORE_HEADERS := src/game/event_core.h src/game/transform_ops.h $(PSYZ)/psyz/include/psyz/types.h

$(EVENT_CORE_OBJS): $(BUILD)/game/event-core/%.o: src/game/%.c $(EVENT_CORE_HEADERS) src/game/event_core.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/event-core.a: $(EVENT_CORE_OBJS)
	rm -f $@
	$(AR) rcs $@ $^

all: $(BUILD)/game/event-core.a
game-checks: check-event-core

$(BUILD)/game/check-event-core: tests/game_event_core.c $(EVENT_CORE_HEADERS) $(BUILD)/game/event-core.a src/game/event_core.mk Makefile
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/event-core.a

$(BUILD)/game/check-event-core-sanitize: tests/game_event_core.c $(EVENT_CORE_HEADERS) $(EVENT_CORE_SRCS) src/game/event_core.mk Makefile | $(BUILD)/game
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(EVENT_CORE_SRCS)

check-event-core: $(BUILD)/game/check-event-core $(BUILD)/game/check-event-core-sanitize
	$(BUILD)/game/check-event-core $(BUILD)/game/event-core-native.bin
	tools/check_capture.sh $(BUILD)/game/event-core-native.bin event-core.bin
	$(BUILD)/game/check-event-core-sanitize $(BUILD)/game/event-core-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/event-core-sanitize.bin event-core.bin

-include $(EVENT_CORE_OBJS:.o=.d)
.PHONY: check-event-core
