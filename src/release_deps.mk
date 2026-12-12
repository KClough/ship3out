# Sources shared by the Windows and Android cross-builds and the Linux
# AppImage. SDL gets src/sdl3-release.patch: read-only depth in its Vulkan and
# Direct3D 12 backends (SDL_PROP_GPU_DEVICE_READ_ONLY_DEPTH_BOOLEAN), so R tests
# against and samples the depth target in one pass instead of copying it every
# frame. Android and the AppImage render with Vulkan, Windows with Direct3D 12.
RELEASE_DEPS ?= build/deps
SDL_RELEASE := SDL3-3.4.20
SDL_RELEASE_SHA256 := f3bb06f55bed9557227a700af2ea62e49497ebdf58037732a731a5fb3ef8581f
SDL_RELEASE_SRC := $(RELEASE_DEPS)/$(SDL_RELEASE)
FLAC_RELEASE := flac-1.5.0
FLAC_RELEASE_SHA256 := f2c1c76592a82ffff8413ba3c4a1299b6c7ab06c734dee03fd88630485c2b920
FLAC_RELEASE_SRC := $(RELEASE_DEPS)/$(FLAC_RELEASE)

$(SDL_RELEASE_SRC).tar.gz:
	mkdir -p $(@D)
	curl -fsSL -o $@.tmp https://github.com/libsdl-org/SDL/releases/download/release-$(patsubst SDL3-%,%,$(SDL_RELEASE))/$(SDL_RELEASE).tar.gz
	echo "$(SDL_RELEASE_SHA256)  $@.tmp" | sha256sum -c -
	mv $@.tmp $@

$(FLAC_RELEASE_SRC).tar.xz:
	mkdir -p $(@D)
	curl -fsSL -o $@.tmp https://downloads.xiph.org/releases/flac/$(FLAC_RELEASE).tar.xz
	echo "$(FLAC_RELEASE_SHA256)  $@.tmp" | sha256sum -c -
	mv $@.tmp $@

# Extracting again restores every file the patch changes.
$(SDL_RELEASE_SRC)/CMakeLists.txt: $(SDL_RELEASE_SRC).tar.gz src/sdl3-release.patch
	tar -xzf $< -C $(RELEASE_DEPS)
	patch -p1 -s -d $(SDL_RELEASE_SRC) < src/sdl3-release.patch
	touch $@

$(FLAC_RELEASE_SRC)/CMakeLists.txt: $(FLAC_RELEASE_SRC).tar.xz
	tar -xJf $< -C $(RELEASE_DEPS)
	touch $@
