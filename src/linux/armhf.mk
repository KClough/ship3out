# Debian armhf baseline: ARMv7-A with VFPv3-D16, no NEON required. Keep host programs (notably
# wayland-scanner) on PATH and all target headers and libraries in the sysroot.
ARMHF_BUILD ?= $(BUILD)/armhf
ARMHF_PACKAGE ?= $(BUILD)/ship3out-linux-armhf.tar.gz
ARMHF_ROOT := $(abspath $(ARMHF_BUILD)/sysroot)
ARMHF_CMAKE := $(ARMHF_BUILD)/armv7-a/cmake-$(SDL_RELEASE)
ARMHF_SDL := $(ARMHF_CMAKE)/libSDL3.a
ARMHF_FLAGS := --target=arm-linux-gnueabihf --gcc-toolchain=$(ARMHF_ROOT)/usr \
    -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard -fuse-ld=lld -Wno-unused-command-line-argument

.PHONY: armhf
armhf: $(ARMHF_SDL)
	+$(MAKE) BUILD="$(ARMHF_BUILD)/armv7-a/obj" ARMHF_BUILD="$(ARMHF_BUILD)" ARMHF_PACKAGE="$(ARMHF_PACKAGE)" \
	    CC="clang $(ARMHF_FLAGS) --sysroot=$(ARMHF_ROOT) -D_FILE_OFFSET_BITS=64" AR=llvm-ar \
	    CFLAGS="-O3 -DNDEBUG" LDFLAGS=-s LTO=1 MUSIC_SNDFILE=0 \
	    SDL_CFLAGS="-I$(SDL_RELEASE_SRC)/include" SDL_LIBS="$(ARMHF_SDL) -ldl -latomic" \
	    FLAC_CFLAGS= FLAC_LIBS="-l:libFLAC.a -l:libogg.a" "$(ARMHF_PACKAGE)"

# Debian 12.15 (Bookworm). The archive snapshot retains packages superseded
# on the live mirror. Verify each download before extracting anything.
ifneq ($(filter armhf,$(MAKECMDGOALS)),)
ARMHF_DEBS := $(ARMHF_BUILD)/debs
ARMHF_FILES := $(filter pool/%,$(file <src/linux/armhf.sha256))
$(ARMHF_DEBS)/pool/%.deb: src/linux/armhf.sha256
	@mkdir -p $(@D)
	@set -eu; path=pool/$*.deb; echo "Fetching $(@F)"; \
	curl -fsSL -o $@.tmp "https://deb.debian.org/debian/$$path" || \
	    curl -fsSL -o $@.tmp "https://snapshot.debian.org/archive/debian/20260712T000000Z/$$path"; \
	awk -v path="$$path" '$$2 == path {print $$1 "  $@.tmp"}' $< | sha256sum -c --quiet -; \
	mv $@.tmp $@

$(ARMHF_ROOT)/.ready: $(addprefix $(ARMHF_DEBS)/,$(ARMHF_FILES)) src/linux/armhf.sha256
	rm -rf $(ARMHF_ROOT)
	mkdir -p $(ARMHF_ROOT)
	@set -e; for deb in $(filter %.deb,$^); do ar p "$$deb" data.tar.xz | tar -xJf - -C $(ARMHF_ROOT); done
	touch $@

$(ARMHF_SDL): $(SDL_RELEASE_SRC)/CMakeLists.txt $(ARMHF_ROOT)/.ready src/linux/armhf.mk
	PKG_CONFIG_PATH= PKG_CONFIG_SYSROOT_DIR=$(ARMHF_ROOT) \
	PKG_CONFIG_LIBDIR=$(ARMHF_ROOT)/usr/lib/arm-linux-gnueabihf/pkgconfig:$(ARMHF_ROOT)/usr/share/pkgconfig \
	cmake -S $(SDL_RELEASE_SRC) -B $(ARMHF_CMAKE) -DCMAKE_BUILD_TYPE=Release \
	    -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=armv7l -DCMAKE_C_COMPILER=clang \
	    -DCMAKE_SYSROOT=$(ARMHF_ROOT) -DCMAKE_C_FLAGS="$(ARMHF_FLAGS)" -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER \
	    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF
	@set -e; for d in SDL_VIDEO_DRIVER_X11 SDL_VIDEO_DRIVER_WAYLAND SDL_VIDEO_DRIVER_KMSDRM \
	    SDL_VIDEO_RENDER_OGL_ES2 SDL_AUDIO_DRIVER_ALSA SDL_AUDIO_DRIVER_PULSEAUDIO; do \
	    grep -q "^#define $$d " $(ARMHF_CMAKE)/include-config-release/build_config/SDL_build_config.h || \
	        { echo "ARM SDL missing $$d" >&2; exit 1; }; done
	+cmake --build $(ARMHF_CMAKE)
	touch $@
endif

ifneq ($(filter $(ARMHF_PACKAGE),$(MAKECMDGOALS)),)
$(WINDOW_OBJS) $(WINDOW_G_OBJS) $(GAME_MUSIC_OBJS): $(ARMHF_SDL)
ARMHF_BINS := $(BUILD)/ship3out $(E_MACHINE) $(BUILD)/ship3out-machine-g
$(ARMHF_PACKAGE): $(ARMHF_BINS) LICENSE README.md src/linux/armhf.mk
	@mkdir -p $(@D)
	@set -eu; stage=$$(mktemp -d "$(@D)/armhf.XXXXXX"); trap 'rm -rf "$$stage"' EXIT; \
	dir="$$stage/ship3out-armhf"; mkdir "$$dir"; \
	cp $(ARMHF_BINS) LICENSE README.md "$$dir"; \
	cp $(SDL_RELEASE_SRC)/LICENSE.txt "$$dir/SDL-LICENSE.txt"; \
	for lib in flac ogg; do cp $(ARMHF_ROOT)/usr/share/doc/lib$$lib-dev/copyright "$$dir/$$lib-copyright"; done; \
	tar -C "$$stage" -czf "$$stage/$(@F)" ship3out-armhf; mv "$$stage/$(@F)" "$@"
endif
