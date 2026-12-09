# Included near the end of the main Makefile. Native event decoding and partial
# matrix copy.
EVENT_CORE_UNITS := event_operation matrix_copy_part
EVENT_CORE_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(EVENT_CORE_UNITS)))
EVENT_CORE_OBJS := $(addprefix $(BUILD)/modern/event-core/,$(addsuffix .o,$(EVENT_CORE_UNITS)))
EVENT_CORE_HEADERS := src/modern/event_core.h src/modern/transform_ops.h $(PSYZ)/psyz/include/psyz/types.h

$(EVENT_CORE_OBJS): $(BUILD)/modern/event-core/%.o: src/modern/%.c $(EVENT_CORE_HEADERS) src/modern/event_core.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/event-core.a: $(EVENT_CORE_OBJS)
	rm -f $@
	$(AR) rcs $@ $^

all: $(BUILD)/modern/event-core.a
check-modern-checks: check-event-core

$(BUILD)/modern/check-event-core: tests/modern_event_core.c $(EVENT_CORE_HEADERS) $(BUILD)/modern/event-core.a src/modern/event_core.mk Makefile
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/event-core.a

$(BUILD)/modern/check-event-core-sanitize: tests/modern_event_core.c $(EVENT_CORE_HEADERS) $(EVENT_CORE_SRCS) src/modern/event_core.mk Makefile | $(BUILD)/modern
	$(CC) $(MODERN_GRAPHICS_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(EVENT_CORE_SRCS)

check-event-core: $(BUILD)/modern/check-event-core $(BUILD)/modern/check-event-core-sanitize
	$(BUILD)/modern/check-event-core $(BUILD)/modern/event-core-native.bin
	tools/check_capture.sh $(BUILD)/modern/event-core-native.bin event-core.bin
	$(BUILD)/modern/check-event-core-sanitize $(BUILD)/modern/event-core-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/event-core-sanitize.bin event-core.bin

-include $(EVENT_CORE_OBJS:.o=.d)
.PHONY: check-event-core
