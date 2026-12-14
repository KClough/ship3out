PSYZ := third_party/psyz
PSYZ_CFLAGS := -std=gnu11 -Wall -Wextra -D__psyz -DPSYZ_RETAIL_LAYOUT -DPSYZ_RAW_GPU \
    -fwrapv -fno-strict-aliasing -I$(PSYZ)/psyz/include -I$(PSYZ)/decomp/src/libgpu -Iinclude -Isrc/psyz -Isrc/game -Isrc/game/types
PSYZ_SOURCES := $(PSYZ)/psyz/src/psyz/libgpu.c $(PSYZ)/psyz/src/psyz/libgte.c \
    $(PSYZ)/psyz/src/psyz/libgte_sw_sqrt.c $(PSYZ)/psyz/src/psyz/kernel.c \
    $(PSYZ)/decomp/src/libgpu/sys.c $(PSYZ)/decomp/src/libgpu/ext.c $(PSYZ)/decomp/src/libgpu/prim.c \
    $(PSYZ)/decomp/src/libgte/sqrtbl.c $(PSYZ)/decomp/src/libgte/msc02.c $(PSYZ)/decomp/src/libgte/ratan.c
PSYZ_HOST_SOURCES := src/psyz/pad.c src/psyz/cd_mix.c src/psyz/backend.c src/psyz/gpu_backend.c src/psyz/gpu_queue.c src/psyz/display_env.c src/gpu.c \
    src/game/gpu_footer_data.c src/game/data/rsin_quarter_wave_table.c
PSYZ_OBJS := $(PSYZ_SOURCES:$(PSYZ)/%.c=$(BUILD)/game/psyz/%.o) \
    $(BUILD)/game/psyz/pad.o $(BUILD)/game/psyz/cd_mix.o $(BUILD)/game/psyz/backend.o $(BUILD)/game/psyz/gpu_backend.o $(BUILD)/game/psyz/gpu_queue.o $(BUILD)/game/psyz/display_env.o \
    $(BUILD)/game/psyz/gpu.o $(BUILD)/game/psyz/data/rsin_quarter_wave_table.o \
    $(BUILD)/game/psyz/gpu_footer_data.o $(BUILD)/game/psyz/card.o

$(BUILD)/game/psyz/%.o: $(PSYZ)/%.c
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/psyz/%.o: src/psyz/%.c
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/psyz/gpu.o: src/gpu.c
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/psyz/gpu_footer_data.o: src/game/gpu_footer_data.c
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/psyz/data/rsin_quarter_wave_table.o: src/game/data/rsin_quarter_wave_table.c
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/psyz.a: $(PSYZ_OBJS)
	$(AR) rcs $@ $^

all: $(BUILD)/game/psyz.a

$(BUILD)/game/check-math-psyz: tests/game_math.c $(BUILD)/game/psyz.a
	$(CC) $(PSYZ_CFLAGS) -DSHIP_MATH_PSYZ $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/psyz.a

$(BUILD)/game/check-math-psyz-sanitize: tests/game_math.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) -Isrc/game/types -DSHIP_MATH_PSYZ $(CFLAGS) $(LDFLAGS) \
	    -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-game-psyz: $(BUILD)/game/check-math-psyz $(BUILD)/game/check-math-psyz-sanitize
	$(BUILD)/game/check-math-psyz $(BUILD)/game/math-psyz.bin
	tools/check_capture.sh $(BUILD)/game/math-psyz.bin math.bin
	$(BUILD)/game/check-math-psyz-sanitize $(BUILD)/game/math-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/math-psyz-sanitize.bin math.bin

$(BUILD)/game/check-gte-psyz: tests/psyz_gte.c src/gte.c $(BUILD)/game/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out %.mk %.h,$^)

# Instrument the SDK.
$(BUILD)/game/check-gte-psyz-sanitize: tests/psyz_gte.c $(BUILD)/game/renderer/gte.o $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	$(CC) $(PSYZ_CFLAGS) -Isrc/game/types $(CFLAGS) $(LDFLAGS) \
	    -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-game-psyz-gte: $(BUILD)/game/check-gte-psyz $(BUILD)/game/check-gte-psyz-sanitize
	$(BUILD)/game/check-gte-psyz
	$(BUILD)/game/check-gte-psyz-sanitize

$(BUILD)/game/check-gpu-psyz: tests/psyz_gpu.c $(BUILD)/game/psyz.a
	$(CC) $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libgpu $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/psyz.a

$(BUILD)/game/check-gpu-psyz-sanitize: tests/psyz_gpu.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	$(CC) $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libgpu -Isrc/game/types $(CFLAGS) $(LDFLAGS) \
	    -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-game-psyz-gpu: $(BUILD)/game/check-gpu-psyz $(BUILD)/game/check-gpu-psyz-sanitize
	$(BUILD)/game/check-gpu-psyz
	$(BUILD)/game/check-gpu-psyz-sanitize

$(BUILD)/game/check-gpu-clear-psyz: tests/psyz_gpu_clear.c $(BUILD)/game/psyz.a
	$(CC) $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libgpu $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/psyz.a

$(BUILD)/game/check-gpu-clear-psyz-sanitize: tests/psyz_gpu_clear.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	$(CC) $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libgpu -Isrc/game/types $(CFLAGS) $(LDFLAGS) \
	    -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-game-psyz-clear: $(BUILD)/game/check-gpu-clear-psyz $(BUILD)/game/check-gpu-clear-psyz-sanitize
	$(BUILD)/game/check-gpu-clear-psyz $(BUILD)/game/gpu-clear-psyz.bin
	tools/check_capture.sh $(BUILD)/game/gpu-clear-psyz.bin gpu-clear.bin
	$(BUILD)/game/check-gpu-clear-psyz-sanitize $(BUILD)/game/gpu-clear-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/gpu-clear-psyz-sanitize.bin gpu-clear.bin

$(BUILD)/game/check-front-psyz: tests/psyz_front.c $(BUILD)/game/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp1 -o $@ $< $(BUILD)/game/psyz.a

$(BUILD)/game/check-front-psyz-sanitize: tests/psyz_front.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/psyz/build.mk
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp1 -o $@ $(filter-out %.mk %.h,$^)

check-game-psyz-front: $(BUILD)/game/check-front-psyz $(BUILD)/game/check-front-psyz-sanitize
	$(BUILD)/game/check-front-psyz $(BUILD)/game/front-psyz.bin
	tools/check_capture.sh $(BUILD)/game/front-psyz.bin front.bin
	$(BUILD)/game/check-front-psyz-sanitize $(BUILD)/game/front-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/front-psyz-sanitize.bin front.bin

$(BUILD)/game/check-pal-psyz: tests/psyz_pal.c $(BUILD)/game/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/psyz.a

$(BUILD)/game/check-pal-psyz-sanitize: tests/psyz_pal.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/psyz/build.mk
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-game-psyz-pal: $(BUILD)/game/check-pal-psyz $(BUILD)/game/check-pal-psyz-sanitize
	$(BUILD)/game/check-pal-psyz $(BUILD)/game/pal-psyz.bin
	tools/check_capture.sh $(BUILD)/game/pal-psyz.bin pal.bin
	$(BUILD)/game/check-pal-psyz-sanitize $(BUILD)/game/pal-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/pal-psyz-sanitize.bin pal.bin

$(BUILD)/game/check-audio-psyz: tests/psyz_audio_clock.c src/spu.c $(BUILD)/game/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< src/spu.c $(BUILD)/game/psyz.a

$(BUILD)/game/check-audio-psyz-sanitize: tests/psyz_audio_clock.c src/spu.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/psyz/build.mk
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-game-psyz-audio: $(BUILD)/game/check-audio-psyz $(BUILD)/game/check-audio-psyz-sanitize
	$(BUILD)/game/check-audio-psyz $(BUILD)/game/audio-psyz.bin
	tools/check_capture.sh $(BUILD)/game/audio-psyz.bin audio.bin
	$(BUILD)/game/check-audio-psyz-sanitize $(BUILD)/game/audio-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/audio-psyz-sanitize.bin audio.bin

$(BUILD)/game/check-normal-psyz: tests/psyz_normal.c $(BUILD)/game/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/psyz.a

$(BUILD)/game/check-normal-psyz-sanitize: tests/psyz_normal.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-game-psyz-normal: $(BUILD)/game/check-normal-psyz $(BUILD)/game/check-normal-psyz-sanitize
	$(BUILD)/game/check-normal-psyz $(BUILD)/game/normal-psyz.bin
	tools/check_capture.sh $(BUILD)/game/normal-psyz.bin normal.bin
	$(BUILD)/game/check-normal-psyz-sanitize $(BUILD)/game/normal-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/normal-psyz-sanitize.bin normal.bin

$(BUILD)/game/check-geometry-psyz: tests/psyz_geometry.c src/gte.c $(BUILD)/game/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out %.mk %.h,$^)

$(BUILD)/game/check-geometry-psyz-sanitize: tests/psyz_geometry.c $(BUILD)/game/renderer/gte.o $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-game-psyz-geometry: $(BUILD)/game/check-geometry-psyz $(BUILD)/game/check-geometry-psyz-sanitize
	$(BUILD)/game/check-geometry-psyz $(BUILD)/game/geometry-psyz.bin
	tools/check_capture.sh $(BUILD)/game/geometry-psyz.bin geometry.bin
	$(BUILD)/game/check-geometry-psyz-sanitize $(BUILD)/game/geometry-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/geometry-psyz-sanitize.bin geometry.bin

check-game-psyz: check-game-psyz-geometry check-game-psyz-normal check-game-psyz-gte check-game-psyz-gpu check-game-psyz-clear check-game-psyz-pal check-game-psyz-audio check-game-psyz-front check-game-psyz-card
game-checks: check-game-psyz
.PHONY: check-game-psyz check-game-psyz-gte check-game-psyz-gpu check-game-psyz-clear check-game-psyz-front check-game-psyz-pal check-game-psyz-audio check-game-psyz-normal check-game-psyz-geometry check-game-psyz-card
PSYZ_TESTS := $(foreach name,math gte gpu gpu-clear front pal audio normal geometry card,$(BUILD)/game/check-$(name)-psyz $(BUILD)/game/check-$(name)-psyz-sanitize)

$(BUILD)/game/check-card-psyz: tests/psyz_card.c $(BUILD)/game/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/game/psyz.a
$(BUILD)/game/check-card-psyz-sanitize: tests/psyz_card.c src/psyz/card.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/psyz/build.mk
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)
check-game-psyz-card: $(BUILD)/game/check-card-psyz $(BUILD)/game/check-card-psyz-sanitize
	$(BUILD)/game/check-card-psyz
	$(BUILD)/game/check-card-psyz-sanitize
$(BUILD)/game/check-card-psyz $(BUILD)/game/check-card-psyz-sanitize: include/wipe/card_image.h
PSYZ_HEADERS := $(wildcard $(PSYZ)/psyz/include/*.h $(PSYZ)/psyz/include/psyz/*.h $(PSYZ)/decomp/src/libgpu/*.h) \
    src/psyz/cd_audio.h src/psyz/card.h src/psyz/pad_native.h src/psyz/pal.h src/psyz/gte_state.h src/game/gte_native.h src/psyz/tick_scale.h src/game/asset.h src/game/gpu_packets.h include/wipe/pal.h
$(PSYZ_OBJS) $(PSYZ_TESTS): src/psyz/build.mk
$(PSYZ_TESTS): $(PSYZ_HEADERS)
-include $(PSYZ_OBJS:.o=.d)
