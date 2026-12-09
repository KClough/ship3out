# LGPL-only, with no encoders, subprocesses, or network/file URL protocols.
WEB_AV_REV := 8.1.1
WEB_AV_SRC := build/deps/ffmpeg-$(WEB_AV_REV)
WEB_AV_SHA256 := b6863adde98898f42602017462871b5f6333e65aec803fdd7a6308639c52edf3
WEB_AV_BUILD := $(WEB_DEPS)/ffmpeg-build
WEB_AV_CONFIG := $(WEB_AV_BUILD)/ffbuild/config.mak
WEB_AV_LIBS := $(foreach lib,avformat avcodec swresample avutil,$(WEB_AV_BUILD)/lib$(lib)/lib$(lib).a)

$(WEB_AV_SRC).tar.xz:
	mkdir -p $(@D)
	curl --fail --silent --show-error --location https://ffmpeg.org/releases/ffmpeg-$(WEB_AV_REV).tar.xz -o $@.tmp
	mv $@.tmp $@

$(WEB_AV_SRC)/configure: $(WEB_AV_SRC).tar.xz
	printf '%s  %s\n' '$(WEB_AV_SHA256)' '$<' | sha256sum -c -
	tar -xJf $< -C $(dir $(WEB_AV_SRC))
	touch $@

$(WEB_AV_CONFIG): $(WEB_AV_SRC)/configure src/web/music_av.mk
	mkdir -p $(WEB_AV_BUILD)
	cd $(WEB_AV_BUILD) && $(abspath $(WEB_AV_SRC))/configure \
	    --arch=wasm32 --target-os=none --enable-cross-compile --cc='$(EMCC)' --ar='$(EMAR)' \
	    --ranlib='$(EMAR) s' --nm=emnm --extra-cflags=-pthread --extra-ldflags=-pthread \
	    --disable-autodetect --disable-everything --disable-asm --enable-pthreads --disable-network \
	    --disable-programs --disable-doc --disable-debug --disable-avdevice --disable-avfilter --disable-swscale \
	    --enable-small --enable-demuxer=aac,aiff,asf,matroska,mov,mp3,ogg \
	    --enable-parser=aac,mpegaudio \
	    --enable-decoder=aac,alac,mp3,opus,vorbis,wmav1,wmav2,wmapro,wmalossless \
	    --enable-decoder=pcm_s8,pcm_s16be,pcm_s16le,pcm_s24be,pcm_s24le,pcm_s32be,pcm_f32be,pcm_f64be,pcm_alaw,pcm_mulaw

$(WEB_AV_LIBS) &: $(WEB_AV_CONFIG)
	+$(MAKE) -C $(WEB_AV_BUILD)

$(WASM_BUILD)/ffmpeg.LICENSE: $(WEB_AV_SRC)/configure
	mkdir -p $(@D)
	cp $(WEB_AV_SRC)/COPYING.LGPLv2.1 $@

ifneq ($(findstring emcc,$(CC)),)
$(BUILD)/modern/game-main/music_decode.o: GAME_UNIT_CFLAGS += -I$(WEB_AV_SRC) -I$(WEB_AV_BUILD)
$(BUILD)/modern/game-main/music_decode.o: $(WEB_AV_CONFIG)
endif
