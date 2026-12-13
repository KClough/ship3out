MDEC_OBJECT := $(BUILD)/game/game-main/mdec.o
MDEC_HEADER := src/game/mdec.h
MDEC_SOURCE := src/game/mdec.c
MDEC_FRAGMENT := src/game/mdec.mk

# Runs the callable core the native64 movie port uses.
$(BUILD)/game/check-mdec: tests/mdec_contract.c $(MDEC_HEADER) $(VLC_HEADER) $(VLC_LIBRARY) $(MDEC_OBJECT) $(MDEC_FRAGMENT) Makefile | $(BUILD)/game
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(VLC_LIBRARY) $(MDEC_OBJECT) -lm $(TEST_ASSETS_LINK)
$(BUILD)/game/check-mdec-sanitize: tests/mdec_contract.c $(MDEC_HEADER) $(VLC_HEADER) $(VLC_SOURCE) $(MDEC_SOURCE) $(MDEC_FRAGMENT) Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(VLC_SOURCE) $(MDEC_SOURCE) $(TEST_ASSETS_LINK)

check-mdec: $(BUILD)/game/check-mdec $(BUILD)/game/check-mdec-sanitize
	$(call RUN_CAPTURE,$(BUILD)/game/check-mdec,$(BUILD)/game/mdec-native.bin,mdec.bin)
	$(call RUN_CAPTURE,$(BUILD)/game/check-mdec-sanitize,$(BUILD)/game/mdec-sanitize.bin,mdec.bin)
.PHONY: check-mdec
