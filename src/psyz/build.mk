PSYZ := third_party/psyz
PSYZ_CFLAGS := -std=gnu11 -Wall -Wextra -D__psyz -DPSYZ_RETAIL_LAYOUT -DPSYZ_RAW_GPU \
    -fwrapv -fno-strict-aliasing -I$(PSYZ)/psyz/include -I$(PSYZ)/decomp/src/libgpu -Iinclude -Isrc/psyz -Isrc/modern -Isrc/modern/game
PSYZ_SOURCES := $(PSYZ)/psyz/src/psyz/libgpu.c $(PSYZ)/psyz/src/psyz/libgte.c \
    $(PSYZ)/psyz/src/psyz/libgte_sw_sqrt.c $(PSYZ)/psyz/src/psyz/kernel.c \
    $(PSYZ)/decomp/src/libgpu/sys.c $(PSYZ)/decomp/src/libgpu/ext.c $(PSYZ)/decomp/src/libgpu/prim.c \
    $(PSYZ)/decomp/src/libgte/sqrtbl.c $(PSYZ)/decomp/src/libgte/msc02.c $(PSYZ)/decomp/src/libgte/ratan.c
PSYZ_HOST_SOURCES := src/psyz/pad.c src/psyz/cd_mix.c src/psyz/backend.c src/psyz/gpu_backend.c src/psyz/gpu_queue.c src/psyz/display_env.c src/gpu.c \
    src/modern/gpu_footer_data.c src/modern/data/rsin_quarter_wave_table.c
PSYZ_OBJS := $(PSYZ_SOURCES:$(PSYZ)/%.c=$(BUILD)/modern/psyz/%.o) \
    $(BUILD)/modern/psyz/pad.o $(BUILD)/modern/psyz/cd_mix.o $(BUILD)/modern/psyz/backend.o $(BUILD)/modern/psyz/gpu_backend.o $(BUILD)/modern/psyz/gpu_queue.o $(BUILD)/modern/psyz/display_env.o \
    $(BUILD)/modern/psyz/gpu.o $(BUILD)/modern/psyz/data/rsin_quarter_wave_table.o \
    $(BUILD)/modern/psyz/gpu_footer_data.o $(BUILD)/modern/psyz/card.o

$(BUILD)/modern/psyz/%.o: $(PSYZ)/%.c
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/psyz/%.o: src/psyz/%.c
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/psyz/gpu.o: src/gpu.c
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/psyz/gpu_footer_data.o: src/modern/gpu_footer_data.c
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/psyz/data/rsin_quarter_wave_table.o: src/modern/data/rsin_quarter_wave_table.c
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/psyz.a: $(PSYZ_OBJS)
	$(AR) rcs $@ $^

all: $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-math-psyz: tests/modern_math.c $(BUILD)/modern/psyz.a
	$(CC) $(PSYZ_CFLAGS) -DSHIP_MATH_PSYZ $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-math-psyz-sanitize: tests/modern_math.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) -Isrc/modern/game -DSHIP_MATH_PSYZ $(CFLAGS) $(LDFLAGS) \
	    -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-modern-psyz: $(BUILD)/modern/check-math-psyz $(BUILD)/modern/check-math-psyz-sanitize
	$(BUILD)/modern/check-math-psyz $(BUILD)/modern/math.bin
	tools/check_capture.sh $(BUILD)/modern/math-psyz.bin math.bin
	$(BUILD)/modern/check-math-psyz-sanitize $(BUILD)/modern/math-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/math-psyz-sanitize.bin math.bin

$(BUILD)/modern/check-gte-psyz: tests/psyz_gte.c src/gte.c $(BUILD)/modern/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out %.mk %.h,$^)

# Instrument the SDK.
$(BUILD)/modern/check-gte-psyz-sanitize: tests/psyz_gte.c $(BUILD)/modern/renderer/gte.o $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	$(CC) $(PSYZ_CFLAGS) -Isrc/modern/game $(CFLAGS) $(LDFLAGS) \
	    -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-modern-psyz-gte: $(BUILD)/modern/check-gte-psyz $(BUILD)/modern/check-gte-psyz-sanitize
	$(BUILD)/modern/check-gte-psyz
	$(BUILD)/modern/check-gte-psyz-sanitize

$(BUILD)/modern/check-gpu-psyz: tests/psyz_gpu.c $(BUILD)/modern/psyz.a
	$(CC) $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libgpu $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-gpu-psyz-sanitize: tests/psyz_gpu.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	$(CC) $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libgpu -Isrc/modern/game $(CFLAGS) $(LDFLAGS) \
	    -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-modern-psyz-gpu: $(BUILD)/modern/check-gpu-psyz $(BUILD)/modern/check-gpu-psyz-sanitize
	$(BUILD)/modern/check-gpu-psyz
	$(BUILD)/modern/check-gpu-psyz-sanitize

$(BUILD)/modern/check-gpu-clear-psyz: tests/psyz_gpu_clear.c $(BUILD)/modern/psyz.a
	$(CC) $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libgpu $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-gpu-clear-psyz-sanitize: tests/psyz_gpu_clear.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	$(CC) $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libgpu -Isrc/modern/game $(CFLAGS) $(LDFLAGS) \
	    -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-modern-psyz-clear: $(BUILD)/modern/check-gpu-clear-psyz $(BUILD)/modern/check-gpu-clear-psyz-sanitize
	$(BUILD)/modern/check-gpu-clear-psyz $(BUILD)/modern/gpu-clear-psyz.bin
	tools/check_capture.sh $(BUILD)/modern/gpu-clear-psyz.bin gpu-clear.bin
	$(BUILD)/modern/check-gpu-clear-psyz-sanitize $(BUILD)/modern/gpu-clear-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/gpu-clear-psyz-sanitize.bin gpu-clear.bin

$(BUILD)/modern/check-front-psyz: tests/psyz_front.c $(BUILD)/modern/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -Wl,--wrap=gpu_gp1 -o $@ $< $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-front-psyz-sanitize: tests/psyz_front.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/psyz/build.mk
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -Wl,--wrap=gpu_gp1 -o $@ $(filter-out %.mk %.h,$^)

check-modern-psyz-front: $(BUILD)/modern/check-front-psyz $(BUILD)/modern/check-front-psyz-sanitize
	$(BUILD)/modern/check-front-psyz $(BUILD)/modern/front-psyz.bin
	tools/check_capture.sh $(BUILD)/modern/front-psyz.bin front.bin
	$(BUILD)/modern/check-front-psyz-sanitize $(BUILD)/modern/front-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/front-psyz-sanitize.bin front.bin

$(BUILD)/modern/check-pal-psyz: tests/psyz_pal.c $(BUILD)/modern/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-pal-psyz-sanitize: tests/psyz_pal.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/psyz/build.mk
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-modern-psyz-pal: $(BUILD)/modern/check-pal-psyz $(BUILD)/modern/check-pal-psyz-sanitize
	$(BUILD)/modern/check-pal-psyz $(BUILD)/modern/pal-psyz.bin
	tools/check_capture.sh $(BUILD)/modern/pal-psyz.bin pal.bin
	$(BUILD)/modern/check-pal-psyz-sanitize $(BUILD)/modern/pal-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/pal-psyz-sanitize.bin pal.bin

$(BUILD)/modern/check-audio-psyz: tests/psyz_audio_clock.c src/spu.c $(BUILD)/modern/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< src/spu.c $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-audio-psyz-sanitize: tests/psyz_audio_clock.c src/spu.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/psyz/build.mk
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-modern-psyz-audio: $(BUILD)/modern/check-audio-psyz $(BUILD)/modern/check-audio-psyz-sanitize
	$(BUILD)/modern/check-audio-psyz $(BUILD)/modern/audio-psyz.bin
	tools/check_capture.sh $(BUILD)/modern/audio-psyz.bin audio.bin
	$(BUILD)/modern/check-audio-psyz-sanitize $(BUILD)/modern/audio-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/audio-psyz-sanitize.bin audio.bin

$(BUILD)/modern/check-normal-psyz: tests/psyz_normal.c $(BUILD)/modern/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/psyz.a

$(BUILD)/modern/check-normal-psyz-sanitize: tests/psyz_normal.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-modern-psyz-normal: $(BUILD)/modern/check-normal-psyz $(BUILD)/modern/check-normal-psyz-sanitize
	$(BUILD)/modern/check-normal-psyz $(BUILD)/modern/normal-psyz.bin
	tools/check_capture.sh $(BUILD)/modern/normal-psyz.bin normal.bin
	$(BUILD)/modern/check-normal-psyz-sanitize $(BUILD)/modern/normal-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/normal-psyz-sanitize.bin normal.bin

$(BUILD)/modern/check-geometry-psyz: tests/psyz_geometry.c src/gte.c $(BUILD)/modern/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $(filter-out %.mk %.h,$^)

$(BUILD)/modern/check-geometry-psyz-sanitize: tests/psyz_geometry.c $(BUILD)/modern/renderer/gte.o $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)

check-modern-psyz-geometry: $(BUILD)/modern/check-geometry-psyz $(BUILD)/modern/check-geometry-psyz-sanitize
	$(BUILD)/modern/check-geometry-psyz $(BUILD)/modern/geometry-psyz.bin
	tools/check_capture.sh $(BUILD)/modern/geometry-psyz.bin geometry.bin
	$(BUILD)/modern/check-geometry-psyz-sanitize $(BUILD)/modern/geometry-psyz-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/geometry-psyz-sanitize.bin geometry.bin

check-modern-psyz: check-modern-psyz-geometry check-modern-psyz-normal check-modern-psyz-gte check-modern-psyz-gpu check-modern-psyz-clear check-modern-psyz-pal check-modern-psyz-audio check-modern-psyz-front check-modern-psyz-card
check-modern-checks: check-modern-psyz
.PHONY: check-modern-psyz check-modern-psyz-gte check-modern-psyz-gpu check-modern-psyz-clear check-modern-psyz-front check-modern-psyz-pal check-modern-psyz-audio check-modern-psyz-normal check-modern-psyz-geometry check-modern-psyz-card
PSYZ_TESTS := $(foreach name,math gte gpu gpu-clear front pal audio normal geometry card,$(BUILD)/modern/check-$(name)-psyz $(BUILD)/modern/check-$(name)-psyz-sanitize)

$(BUILD)/modern/check-card-psyz: tests/psyz_card.c $(BUILD)/modern/psyz.a
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(BUILD)/modern/psyz.a
$(BUILD)/modern/check-card-psyz-sanitize: tests/psyz_card.c src/psyz/card.c $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/psyz/build.mk
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $(filter-out %.mk %.h,$^)
check-modern-psyz-card: $(BUILD)/modern/check-card-psyz $(BUILD)/modern/check-card-psyz-sanitize
	$(BUILD)/modern/check-card-psyz
	$(BUILD)/modern/check-card-psyz-sanitize
$(BUILD)/modern/check-card-psyz $(BUILD)/modern/check-card-psyz-sanitize: include/wipe/card_image.h
PSYZ_HEADERS := $(wildcard $(PSYZ)/psyz/include/*.h $(PSYZ)/psyz/include/psyz/*.h $(PSYZ)/decomp/src/libgpu/*.h) \
    src/psyz/cd_audio.h src/psyz/card.h src/psyz/pad_native.h src/psyz/pal.h src/psyz/gte_state.h src/modern/gte_native.h src/psyz/tick_scale.h src/modern/asset.h src/modern/gpu_packets.h include/wipe/pal.h
$(PSYZ_OBJS) $(PSYZ_TESTS): src/psyz/build.mk
$(PSYZ_TESTS): $(PSYZ_HEADERS)
-include $(PSYZ_OBJS:.o=.d)
