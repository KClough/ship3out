CD_STREAM_SOURCE := src/psyz/cd_stream.c src/psyz/cd_stream_receive.c
CD_STREAM_HEADER := src/psyz/cd_stream.h src/modern/movie_stream.h src/modern/game/movie.h
CD_STREAM_VENDOR := $(addprefix $(PSYZ)/decomp/src/libcd/,c_002.c c_003.c c_004.c c_005.c c_007.c c_008.c c_009.c c_010.c libcd_stream.h)
CD_STREAM_OBJECT := $(addprefix $(BUILD)/modern/psyz/,cd_stream.o cd_stream_receive.o cd_callbacks.o)
CD_STREAM_LIBRARY := $(BUILD)/modern/cd-stream.a
CD_STREAM_FRAGMENT := src/psyz/cd_stream.mk

$(CD_STREAM_OBJECT): $(BUILD)/modern/psyz/%.o: src/psyz/%.c $(CD_STREAM_HEADER) $(CD_STREAM_VENDOR) $(CD_STREAM_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(CD_STREAM_LIBRARY): $(CD_STREAM_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^

$(BUILD)/modern/check-cd-stream: tests/psyz_cd_stream.c $(CD_STREAM_HEADER) $(CD_STREAM_LIBRARY) $(BUILD)/modern/loading-screen.a $(CD_STREAM_FRAGMENT) Makefile | $(BUILD)/modern
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(CD_STREAM_LIBRARY) $(BUILD)/modern/loading-screen.a -Wl,--end-group
$(BUILD)/modern/check-cd-stream-sanitize: tests/psyz_cd_stream.c $(CD_STREAM_SOURCE) src/modern/movie_next.c $(CD_STREAM_HEADER) $(CD_STREAM_VENDOR) $(CD_STREAM_FRAGMENT) Makefile | $(BUILD)/modern
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(CD_STREAM_SOURCE) src/modern/movie_next.c

$(BUILD)/modern/check-cd-stream-sanitize $(BUILD)/modern/check-cd-stream: tests/psyz_cd_stream_receive.inc tests/psyz_cd_stream_receive_cases.inc
$(BUILD)/modern/check-cd-callbacks: tests/psyz_cd_callbacks.c $(CD_STREAM_LIBRARY) $(BUILD)/modern/psyz.a $(CD_STREAM_FRAGMENT) Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(CD_STREAM_LIBRARY) $(BUILD)/modern/psyz.a -Wl,--end-group
$(BUILD)/modern/check-cd-callbacks-sanitize: tests/psyz_cd_callbacks.c src/psyz/cd_callbacks.c $(CD_STREAM_SOURCE) $(CD_STREAM_HEADER) $(CD_STREAM_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) $(CD_STREAM_FRAGMENT) Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< src/psyz/cd_callbacks.c $(CD_STREAM_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)

check-cd-stream: $(BUILD)/modern/check-cd-stream $(BUILD)/modern/check-cd-stream-sanitize $(BUILD)/modern/check-cd-callbacks $(BUILD)/modern/check-cd-callbacks-sanitize
	$(BUILD)/modern/check-cd-stream $(BUILD)/modern/cd-stream-native.bin
	tools/check_capture.sh $(BUILD)/modern/cd-stream-native.bin cd-stream.bin
	$(BUILD)/modern/check-cd-stream-sanitize $(BUILD)/modern/cd-stream-sanitize.bin
	tools/check_capture.sh $(BUILD)/modern/cd-stream-sanitize.bin cd-stream.bin
	$(BUILD)/modern/check-cd-callbacks
	$(BUILD)/modern/check-cd-callbacks-sanitize

all: $(CD_STREAM_LIBRARY)
check-modern-checks: check-cd-stream
.PHONY: check-cd-stream
-include $(CD_STREAM_OBJECT:.o=.d)
