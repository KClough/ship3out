# Pristine sources shared by the Windows and Android cross-builds.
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

$(SDL_RELEASE_SRC)/CMakeLists.txt: $(SDL_RELEASE_SRC).tar.gz
	tar -xzf $< -C $(RELEASE_DEPS)
	touch $@

$(FLAC_RELEASE_SRC)/CMakeLists.txt: $(FLAC_RELEASE_SRC).tar.xz
	tar -xJf $< -C $(RELEASE_DEPS)
	touch $@
