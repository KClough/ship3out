WASM_BUILD ?= build/web
EMCC ?= emcc
EMAR ?= emar
EMCMAKE ?= emcmake
EMXX ?= em++

WEB_DEPS := $(WASM_BUILD)/deps
WEB_EMSDK_VERSION := 7.0.5
WEB_EMSDK_REV := 5ae2b4675db7bf3f066f9b2c74f6e45837e2c0dd

# Keep native builds independent of Emscripten. A configured SDK or
# emcmake on PATH takes precedence over the project-local download.
ifneq ($(filter wasm wasm-serve wasm-window wasm-disc-import,$(MAKECMDGOALS)),)
ifeq ($(or $(EMSDK),$(shell command -v $(firstword $(EMCMAKE)) 2>/dev/null)),)
EMSDK := $(WEB_DEPS)/emsdk-$(WEB_EMSDK_VERSION)
WEB_SDK_CONFIG := $(EMSDK)/.emscripten
WEB_OBJ := $(WASM_BUILD)/obj-$(WEB_EMSDK_VERSION)

$(WEB_SDK_CONFIG):
	git init -q $(EMSDK)
	git -C $(EMSDK) fetch -q --depth=1 https://github.com/emscripten-core/emsdk.git $(WEB_EMSDK_REV)
	git -C $(EMSDK) checkout -q --detach $(WEB_EMSDK_REV)
	$(EMSDK)/emsdk install $(WEB_EMSDK_VERSION)
	$(EMSDK)/emsdk activate $(WEB_EMSDK_VERSION)
endif

# The recursive build and FFmpeg also invoke SDK tools by name.
ifneq ($(EMSDK),)
wasm-disc-import wasm-window: export PATH := $(abspath $(EMSDK)/upstream/emscripten):$(PATH)
endif
endif

# Emscripten does not guarantee ABI compatibility across releases.
WEB_OBJ ?= $(WASM_BUILD)/obj-external
WEB_DEBUG ?= 0
WEB_LINK_CFLAGS = $(if $(filter 1,$(WEB_DEBUG)),$(CFLAGS) -g,$(filter-out -g -g0 -g1 -g2 -g3,$(CFLAGS)))
WEB_LINK_FLAGS := $(WASM_BUILD)/.link-flags
.PHONY: force-web-link-flags
$(WEB_LINK_FLAGS): force-web-link-flags
	mkdir -p $(@D)
	@printf '%s\n' '$(WEB_OBJ)' '$(WEB_LINK_CFLAGS)' > $@.tmp
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@
WEB_CHDR := $(CHDR_SRC)
WEB_CHDR_BUILD := $(WEB_OBJ)/chdr-build
WEB_FLAC := $(WEB_DEPS)/libflacjs
WEB_SDL := $(WEB_DEPS)/sdl
WEB_SDL_BUILD := $(WEB_OBJ)/sdl-build
WEB_SDL_REV := ba84b5c2b62ae97f948e183016bfcaa7e4d213d7
WEB_DISC_FILES := disc-import.js disc-image.js zip.js
WEB_WINDOW_FILES := game-page.js assets.js saves.js
WEB_DISC_ASSETS := $(addprefix $(WASM_BUILD)/,$(WEB_DISC_FILES) disc-track-names.js disc-worker.js \
    ship3out-disc-chd.js ship3out-disc-chd.wasm libchdr.LICENSE)
ifeq ($(MUSIC_CODECS),1)
WEB_DISC_ASSETS += $(addprefix $(WASM_BUILD)/,libflac.min.wasm.js libflac.min.wasm.wasm libflac.LICENSE)
WEB_DISC_ASSETS += $(WASM_BUILD)/ffmpeg.LICENSE
endif
WEB_RELEASE := $(WEB_DISC_ASSETS) $(addprefix $(WASM_BUILD)/,$(WEB_WINDOW_FILES) ship3out.js ship3out.wasm)

.PHONY: wasm wasm-disc-import wasm-window wasm-serve
wasm: wasm-disc-import wasm-window
	python3 tools/package_web.py $(WASM_BUILD) $(WEB_RELEASE)

# Every interface, HTTP and HTTPS; the certificate outlives clean builds.
WEB_BIND ?= 0.0.0.0
WEB_TLS ?= $(HOME)/.config/ship3out/tls
wasm-serve: wasm
	python3 tools/serve_web.py --web $(WASM_BUILD) --bind $(WEB_BIND) --self-signed $(WEB_TLS) $(WEB_SERVE_ARGS)

ifeq ($(MUSIC_CODECS),1)
include src/web/music_av.mk
endif

# G is a thread of the window; the page then needs cross-origin isolation.
wasm-window: $(WEB_SDL_BUILD)/libSDL3.a $(addprefix $(WASM_BUILD)/,$(WEB_WINDOW_FILES))
	$(MAKE) CC="$(EMCC) -pthread" AR="$(EMAR)" BUILD="$(WEB_OBJ)" WEB_OBJ="$(WEB_OBJ)" SDL_CFLAGS="-I$(WEB_SDL)/include" \
	    "$(WASM_BUILD)/ship3out.js" "$(WASM_BUILD)/ship3out.wasm"

ifneq ($(findstring emcc,$(CC)),)
$(WASM_BUILD)/ship3out.js $(WASM_BUILD)/ship3out.wasm &: $(WINDOW_OBJS) $(BUILD)/web/window.o $(WINDOW_G_OBJS) \
                                               $(GAME_MAIN_LIBS) $(WEB_SDL_BUILD)/libSDL3.a $(WEB_AV_LIBS) src/web/library.js $(WEB_LINK_FLAGS)
	$(EMXX) $(WEB_LINK_CFLAGS) $(filter %.o,$^) $(call GROUP_LIBS,$(filter %.a,$^)) -lm --js-library src/web/library.js \
	    --use-port=emdawnwebgpu -lidbfs.js -pthread -sPTHREAD_POOL_SIZE=2 -sASYNCIFY=1 -sASYNCIFY_STACK_SIZE=65536 \
	    -sSTACK_SIZE=1048576 -sINITIAL_MEMORY=64MB -sALLOW_MEMORY_GROWTH=1 -sMODULARIZE=1 -sEXPORT_NAME=createShipWindow \
	    -sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE='$$Browser' \
	    -sENVIRONMENT=web,worker -sEXPORTED_RUNTIME_METHODS=FS,IDBFS,ENV,Asyncify,callMain -o $(WASM_BUILD)/ship3out.js

$(BUILD)/web/window.o: src/web/window.c src/web/window.h
	mkdir -p $(dir $@)
	$(CC) $(WARN) $(CPPFLAGS) $(CFLAGS) -c -o $@ $<
endif

wasm-disc-import: $(WEB_DISC_ASSETS)

# Pin SDL's experimental WebGPU backend (upstream PR 16020).
$(WEB_SDL)/.ship3out-$(WEB_SDL_REV):
	git init -q $(WEB_SDL)
	git -C $(WEB_SDL) cat-file -e "$(WEB_SDL_REV)^{commit}" 2>/dev/null || \
	    git -C $(WEB_SDL) fetch -q --depth=1 https://github.com/libsdl-org/SDL.git $(WEB_SDL_REV)
	git -C $(WEB_SDL) checkout -q --detach $(WEB_SDL_REV)
	touch $@

$(WEB_SDL)/.ship3out-patches: $(WEB_SDL)/.ship3out-$(WEB_SDL_REV) src/web/sdl-webgpu.patch
	git -C $(WEB_SDL) restore --source=$(WEB_SDL_REV) \
	    include/SDL3/SDL_gpu.h src/render/gpu/SDL_shaders_gpu.c src/gpu/webgpu/SDL_gpu_webgpu.c \
	    src/timer/unix/SDL_systimer.c
	git -C $(WEB_SDL) apply $(abspath src/web/sdl-webgpu.patch)
	touch $@

$(WEB_SDL_BUILD)/libSDL3.a: $(WEB_SDL)/.ship3out-patches src/web/build.mk | $(WEB_SDK_CONFIG)
	$(EMCMAKE) cmake -S $(WEB_SDL) -B $(WEB_SDL_BUILD) -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-pthread \
	    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_WEBGPU=ON -DSDL_PTHREADS=ON
	+cmake --build $(WEB_SDL_BUILD) --target SDL3-static

$(addprefix $(WASM_BUILD)/,$(WEB_DISC_FILES) $(filter-out assets.js,$(WEB_WINDOW_FILES))): $(WASM_BUILD)/%: src/web/%
	mkdir -p $(dir $@)
	cp $< $@

$(WASM_BUILD)/assets.js $(WASM_BUILD)/disc-worker.js: $(WASM_BUILD)/%: src/web/% src/web/build.mk force-music-config
	mkdir -p $(@D)
	@{ printf 'const musicCodecs = %s;\n' '$(MUSIC_CODECS)'; cat $<; } > $@.tmp
	@cmp -s $@.tmp $@ && rm $@.tmp || mv $@.tmp $@

$(WASM_BUILD)/disc-track-names.js: src/disc_track_names.inc
	mkdir -p $(@D)
	{ printf 'export const discTrackNames = [\n'; cat $<; printf '];\n'; } > $@

$(WEB_CHDR_BUILD)/libchdr-static.a: $(CHDR_SRC)/unity.c src/web/build.mk | $(WEB_SDK_CONFIG)
	rm -rf $(WEB_CHDR_BUILD)
	$(EMCMAKE) cmake -S $(WEB_CHDR) -B $(WEB_CHDR_BUILD) -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=OFF -DMINIZ_ARCHIVE_APIS=ON -DMINIZ_STDIO=ON
	+cmake --build $(WEB_CHDR_BUILD) --target chdr-static

$(WASM_BUILD)/ship3out-disc-chd.js $(WASM_BUILD)/ship3out-disc-chd.wasm &: src/web/chd.c src/disc_zip.c src/disc_zip.h $(WEB_CHDR_BUILD)/libchdr-static.a
	$(EMCC) -O3 -Wall -Wextra -I$(WEB_CHDR)/include -I$(WEB_CHDR)/deps/miniz-3.1.1 $(filter-out %.h,$^) $(WEB_CHDR_BUILD)/deps/*/*.a \
	    --no-entry -lworkerfs.js -sENVIRONMENT=worker -sMODULARIZE=1 -sEXPORT_NAME=createShipCHD \
	    -sALLOW_MEMORY_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=FS,WORKERFS,HEAPU8,UTF8ToString \
	    -sEXPORTED_FUNCTIONS=_malloc,_free -o $(WASM_BUILD)/ship3out-disc-chd.js

$(WEB_FLAC)/package.json:
	mkdir -p $(WEB_FLAC)
	npm pack --silent --pack-destination $(WEB_DEPS) libflacjs@5.6.0
	tar -xzf $(WEB_DEPS)/libflacjs-5.6.0.tgz --strip-components=1 -C $(WEB_FLAC)

$(WASM_BUILD)/libflac.min.wasm.js $(WASM_BUILD)/libflac.min.wasm.wasm: $(WASM_BUILD)/%: $(WEB_FLAC)/package.json
	cp $(WEB_FLAC)/dist/$* $@

$(WASM_BUILD)/libflac.LICENSE: $(WEB_FLAC)/package.json
	cp $(WEB_FLAC)/LICENSE $@

$(WASM_BUILD)/libchdr.LICENSE: $(CHDR_SRC)/unity.c
	cp $(WEB_CHDR)/LICENSE.txt $@
