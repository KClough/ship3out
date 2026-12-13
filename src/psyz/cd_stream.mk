CD_STREAM_SOURCE := src/psyz/cd_stream.c src/psyz/cd_stream_receive.c
CD_STREAM_HEADER := src/psyz/cd_stream.h src/game/movie_stream.h src/game/types/movie.h
CD_STREAM_VENDOR := $(addprefix $(PSYZ)/decomp/src/libcd/,c_002.c c_003.c c_004.c c_005.c c_007.c c_008.c c_009.c c_010.c libcd_stream.h)
CD_STREAM_OBJECT := $(addprefix $(BUILD)/game/psyz/,cd_stream.o cd_stream_receive.o cd_callbacks.o)
CD_STREAM_LIBRARY := $(BUILD)/game/cd-stream.a
CD_STREAM_FRAGMENT := src/psyz/cd_stream.mk

$(CD_STREAM_OBJECT): $(BUILD)/game/psyz/%.o: src/psyz/%.c $(CD_STREAM_HEADER) $(CD_STREAM_VENDOR) $(CD_STREAM_FRAGMENT) Makefile
	mkdir -p $(dir $@)
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<
$(CD_STREAM_LIBRARY): $(CD_STREAM_OBJECT)
	rm -f $@
	$(AR) rcs $@ $^

$(BUILD)/game/check-cd-stream: tests/psyz_cd_stream.c $(CD_STREAM_HEADER) $(CD_STREAM_LIBRARY) $(BUILD)/game/loading-screen.a $(CD_STREAM_FRAGMENT) Makefile | $(BUILD)/game
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(CD_STREAM_LIBRARY) $(BUILD)/game/loading-screen.a -Wl,--end-group
$(BUILD)/game/check-cd-stream-sanitize: tests/psyz_cd_stream.c $(CD_STREAM_SOURCE) src/game/movie_next.c $(CD_STREAM_HEADER) $(CD_STREAM_VENDOR) $(CD_STREAM_FRAGMENT) Makefile | $(BUILD)/game
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< $(CD_STREAM_SOURCE) src/game/movie_next.c

$(BUILD)/game/check-cd-stream-sanitize $(BUILD)/game/check-cd-stream: tests/psyz_cd_stream_receive.inc tests/psyz_cd_stream_receive_cases.inc
$(BUILD)/game/check-cd-callbacks: tests/psyz_cd_callbacks.c $(CD_STREAM_LIBRARY) $(BUILD)/game/psyz.a $(CD_STREAM_FRAGMENT) Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< -Wl,--start-group $(CD_STREAM_LIBRARY) $(BUILD)/game/psyz.a -Wl,--end-group
$(BUILD)/game/check-cd-callbacks-sanitize: tests/psyz_cd_callbacks.c src/psyz/cd_callbacks.c $(CD_STREAM_SOURCE) $(CD_STREAM_HEADER) $(CD_STREAM_VENDOR) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES) $(CD_STREAM_FRAGMENT) Makefile
	$(CC) $(PSYZ_CFLAGS) $(CFLAGS) $(LDFLAGS) -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -o $@ $< src/psyz/cd_callbacks.c $(CD_STREAM_SOURCE) $(PSYZ_SOURCES) $(PSYZ_HOST_SOURCES)

check-cd-stream: $(BUILD)/game/check-cd-stream $(BUILD)/game/check-cd-stream-sanitize $(BUILD)/game/check-cd-callbacks $(BUILD)/game/check-cd-callbacks-sanitize
	$(BUILD)/game/check-cd-stream $(BUILD)/game/cd-stream-native.bin
	tools/check_capture.sh $(BUILD)/game/cd-stream-native.bin cd-stream.bin
	$(BUILD)/game/check-cd-stream-sanitize $(BUILD)/game/cd-stream-sanitize.bin
	tools/check_capture.sh $(BUILD)/game/cd-stream-sanitize.bin cd-stream.bin
	$(BUILD)/game/check-cd-callbacks
	$(BUILD)/game/check-cd-callbacks-sanitize

all: $(CD_STREAM_LIBRARY)
game-checks: check-cd-stream
.PHONY: check-cd-stream
-include $(CD_STREAM_OBJECT:.o=.d)
