# Shared native common attributes with SDK-owned clock and register operations.
#
# This fragment is included after src/psyz/build.mk (PSYZ/PSYZ_CFLAGS) and
# after the common build variables. Only M component/check targets are added.
SPU_COMMON_SOURCE := src/psyz/spu_common.c
SPU_COMMON_VENDOR_HEADERS := \
    $(PSYZ)/decomp/src/libspu/libspu_private.h \
    $(PSYZ)/decomp/src/libspu/libdma.h \
    $(PSYZ)/psyz/include/libspu.h \
    $(PSYZ)/psyz/include/common.h \
    $(PSYZ)/psyz/include/psyz.h \
    $(PSYZ)/psyz/include/psyz/spu.h \
    $(PSYZ)/psyz/include/psyz/types.h
SPU_COMMON_CFLAGS := $(PSYZ_CFLAGS) -I$(PSYZ)/decomp/src/libspu
SPU_COMMON_OBJECT := $(BUILD)/modern/psyz/spu_common.o
SPU_COMMON_LIBRARY := $(BUILD)/modern/spu-common.a
SPU_COMMON_BACKEND := src/spu.c
SPU_COMMON_BACKEND_HEADERS := include/wipe/spu.h src/spu_gauss.h
SPU_COMMON_FRAGMENT := src/psyz/spu_common.mk

$(SPU_COMMON_OBJECT): $(SPU_COMMON_SOURCE) \
    $(SPU_COMMON_VENDOR_HEADERS) src/psyz/pal.h \
    $(SPU_COMMON_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_COMMON_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(SPU_COMMON_LIBRARY): $(SPU_COMMON_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^


$(BUILD)/modern/check-spu-common: tests/psyz_spu_common.c \
    $(SPU_COMMON_LIBRARY) $(BUILD)/modern/psyz.a $(SPU_COMMON_BACKEND) \
    $(SPU_COMMON_BACKEND_HEADERS) $(SPU_COMMON_FRAGMENT) Makefile \
    | $(BUILD)/modern
	$(CC) $(SPU_COMMON_CFLAGS) $(CFLAGS) $(LDFLAGS) \
	    -Wl,--wrap=spu_read_reg,--wrap=spu_write_reg -o $@ $< \
	    $(SPU_COMMON_LIBRARY) $(BUILD)/modern/psyz.a $(SPU_COMMON_BACKEND)

$(BUILD)/modern/check-spu-common-sanitize: tests/psyz_spu_common.c \
    $(SPU_COMMON_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) src/psyz/pal.h \
    $(SPU_COMMON_VENDOR_HEADERS) $(SPU_COMMON_BACKEND) \
    $(SPU_COMMON_BACKEND_HEADERS) $(SPU_COMMON_FRAGMENT) Makefile \
    | $(BUILD)/modern
	$(CC) $(SPU_COMMON_CFLAGS) $(CFLAGS) $(LDFLAGS) \
	    -O1 -fsanitize=address,undefined -fno-sanitize-recover=all \
	    -fno-omit-frame-pointer -Wl,--wrap=spu_read_reg,--wrap=spu_write_reg \
	    -o $@ $< $(SPU_COMMON_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) \
	    $(SPU_COMMON_BACKEND)

check-spu-common: \
    $(BUILD)/modern/check-spu-common $(BUILD)/modern/check-spu-common-sanitize
	$(BUILD)/modern/check-spu-common $(BUILD)/modern/spu-common-native.bin
	tools/check_capture.sh $(BUILD)/modern/spu-common-native.bin spu-common.bin
	$(BUILD)/modern/check-spu-common-sanitize $(BUILD)/modern/spu-common-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/spu-common-sanitize.bin spu-common.bin
	$(BUILD)/modern/check-spu-common $(BUILD)/modern/spu-common-timing-native.bin timed
	tools/check_capture.sh $(BUILD)/modern/spu-common-timing-native.bin spu-common-timing.bin
	$(BUILD)/modern/check-spu-common-sanitize $(BUILD)/modern/spu-common-timing-sanitize.bin timed
	tools/check_capture.sh $(BUILD)/modern/spu-common-timing-sanitize.bin spu-common-timing.bin

all: $(SPU_COMMON_LIBRARY)
check-modern-checks: check-spu-common

.PHONY: check-spu-common
-include $(SPU_COMMON_OBJECT:.o=.d)
