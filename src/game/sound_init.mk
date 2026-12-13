# G-only game initializer and common sound controls.
SOUND_INIT_HEADERS := src/game/sound_init.h $(SPU_STATE_HEADERS) src/psyz/cd_audio.h include/wipe/spu.h
SOUND_INIT_OBJECTS := $(BUILD)/game/psyz/sound_init.o
SOUND_INIT_LIBS := $(BUILD)/game/sound-init.a $(SPU_COMMON_LIBRARY) $(SPU_VOICE_LIBRARY) $(BUILD)/game/psyz.a

$(BUILD)/game/psyz/sound_init.o: src/game/sound_init.c $(SOUND_INIT_HEADERS) src/game/sound_init.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(BUILD)/game/sound-init.a: $(SOUND_INIT_OBJECTS)
	rm -f $@
	$(AR) rcs $@ $^

$(BUILD)/game/check-sound-init: tests/psyz_sound_init.c $(SOUND_INIT_LIBS) $(SOUND_INIT_HEADERS) src/spu.c src/game/sound_init.mk Makefile
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(SOUND_INIT_LIBS) -Wl,--end-group src/spu.c
$(BUILD)/game/check-sound-init-sanitize: tests/psyz_sound_init.c src/game/sound_init.c $(SOUND_INIT_HEADERS) $(SPU_COMMON_SOURCE) $(SPU_VOICE_SOURCE) $(SPU_VOICE_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c src/game/sound_init.mk Makefile
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< src/game/sound_init.c $(SPU_COMMON_SOURCE) $(SPU_VOICE_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/spu.c
check-sound-init: $(BUILD)/game/check-sound-init $(BUILD)/game/check-sound-init-sanitize
	$(BUILD)/game/check-sound-init
	$(BUILD)/game/check-sound-init-sanitize
all: $(BUILD)/game/sound-init.a
game-checks: check-sound-init
.PHONY: check-sound-init
-include $(SOUND_INIT_OBJECTS:.o=.d)
