MDEC_OBJECT := $(BUILD)/modern/game-main/mdec.o
MDEC_HEADER := src/modern/mdec.h
MDEC_SOURCE := src/modern/mdec.c
MDEC_FRAGMENT := src/modern/mdec.mk

# Runs the callable core the native64 movie port uses.
$(BUILD)/modern/check-mdec: tests/mdec_contract.c $(MDEC_HEADER) $(VLC_HEADER) $(VLC_LIBRARY) $(MDEC_OBJECT) $(MDEC_FRAGMENT) Makefile | $(BUILD)/modern
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(VLC_LIBRARY) $(MDEC_OBJECT) -lm $(TEST_ASSETS_LINK)
$(BUILD)/modern/check-mdec-sanitize: tests/mdec_contract.c $(MDEC_HEADER) $(VLC_HEADER) $(VLC_SOURCE) $(MDEC_SOURCE) $(MDEC_FRAGMENT) Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(VLC_SOURCE) $(MDEC_SOURCE) $(TEST_ASSETS_LINK)

check-mdec: $(BUILD)/modern/check-mdec $(BUILD)/modern/check-mdec-sanitize
	$(call RUN_CAPTURE,$(BUILD)/modern/check-mdec,$(BUILD)/modern/mdec-native.bin,mdec.bin)
	$(call RUN_CAPTURE,$(BUILD)/modern/check-mdec-sanitize,$(BUILD)/modern/mdec-sanitize.bin,mdec.bin)
.PHONY: check-mdec
