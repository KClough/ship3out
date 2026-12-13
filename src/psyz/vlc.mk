VLC_SOURCE := src/psyz/vlc_decode.c
VLC_HEADER := src/psyz/vlc_decode.h
VLC_OBJECT := $(BUILD)/game/psyz/vlc_decode.o
VLC_LIBRARY := $(BUILD)/game/vlc.a
VLC_FRAGMENT := src/psyz/vlc.mk

$(VLC_OBJECT): $(BUILD)/game/psyz/%.o: src/psyz/%.c $(VLC_HEADER) $(VLC_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(VLC_LIBRARY): $(VLC_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^

# Native and sanitize builds run the C port of 8015bdc4/8015be10.
$(BUILD)/game/check-vlc: tests/psyz_vlc.c $(VLC_HEADER) $(VLC_LIBRARY) $(VLC_FRAGMENT) Makefile | $(BUILD)/game
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(VLC_LIBRARY) $(TEST_ASSETS_LINK)
$(BUILD)/game/check-vlc-sanitize: tests/psyz_vlc.c $(VLC_SOURCE) $(VLC_HEADER) $(VLC_FRAGMENT) Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(VLC_SOURCE) $(TEST_ASSETS_LINK)

check-vlc: $(BUILD)/game/check-vlc $(BUILD)/game/check-vlc-sanitize
	$(call RUN_CAPTURE,$(BUILD)/game/check-vlc,$(BUILD)/game/vlc-native.bin,vlc.bin)
	$(call RUN_CAPTURE,$(BUILD)/game/check-vlc-sanitize,$(BUILD)/game/vlc-sanitize.bin,vlc.bin)

all: $(VLC_LIBRARY)
game-checks: check-vlc check-mdec
.PHONY: check-vlc
-include $(VLC_OBJECT:.o=.d)
