# Nintendo Switch homebrew: the window with M as its thread, built with
# devkitPro's devkitA64 and libnx on sdl3-nx (SDL 3 with SDL_GPU on deko3d).
# E and machine processes are desktop-POSIX only.
DEVKITPRO ?= /opt/devkitpro
SWITCH_BUILD ?= build/switch
SWITCH_TOOLS := $(DEVKITPRO)/devkitA64/bin/aarch64-none-elf-
SWITCH_ARCH := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
# Physics must match the x86-64 desktop builds bit for bit. GNU C lets GCC
# fuse a * b + c into one fused multiply-add, which AArch64 has and baseline
# x86-64 does not, and that rounds once instead of twice. The flag rides in
# CC so every unit (game, PSY-Z, GTE, window) and the link step get it.
SWITCH_FP := -ffp-contract=off
# Link-time optimisation lets GCC inline the GTE, PSY-Z and small game
# helpers across units. It rides in CC like the FP flag, so the compile and
# the link both see it and command-line CFLAGS cannot drop it.
SWITCH_LTO := -flto=auto
# Nothing reads errno after a math call, so sqrt and lround can be single
# instructions; both round exactly as the library does.
SWITCH_MATH := -fno-math-errno
SWITCH_CC := $(SWITCH_TOOLS)gcc $(SWITCH_ARCH) $(SWITCH_FP) $(SWITCH_LTO) $(SWITCH_MATH) -D__SWITCH__ -isystem $(DEVKITPRO)/libnx/include
SWITCH_DEPS := $(SWITCH_BUILD)/deps
SWITCH_SDL_REV := 07ea26a3ca7b60bac414823f0f45e8738c61c217
SWITCH_SDL := $(SWITCH_DEPS)/sdl3-nx
SWITCH_SDL_PREFIX := $(SWITCH_DEPS)/sdl
SWITCH_SDL_LIB := $(SWITCH_SDL_PREFIX)/lib/libSDL3.a
ifeq ($(MUSIC_CODECS),1)
SWITCH_FLAC_LIBS = $$(PKG_CONFIG_LIBDIR=$(DEVKITPRO)/portlibs/switch/lib/pkgconfig pkg-config --static --libs flac)
endif
SWITCH_TITLE := ship3out
SWITCH_AUTHOR := ship3out
SWITCH_VERSION := 1.0.0

.PHONY: switch
switch: $(SWITCH_SDL_LIB) $(UAM)
	$(MAKE) CC="$(SWITCH_CC)" AR="$(SWITCH_TOOLS)gcc-ar" BUILD="$(SWITCH_BUILD)" \
	    SDL_CFLAGS="-I$(SWITCH_SDL_PREFIX)/include" \
	    SDL_LIBS="$$(PKG_CONFIG_LIBDIR=$(SWITCH_SDL_PREFIX)/lib/pkgconfig pkg-config --static --libs sdl3)" \
	    FLAC_CFLAGS="-I$(DEVKITPRO)/portlibs/switch/include" \
	    FLAC_LIBS="$(SWITCH_FLAC_LIBS)" \
	    "$(SWITCH_BUILD)/ship3out.nro"

ifneq ($(findstring aarch64-none-elf,$(CC)),)
# The GTE runs for every vertex the renderer transforms, lights or clips;
# -O3 suits its small integer stages. The rest of the game stays at -O2.
$(BUILD)/modern/renderer/gte.o: CFLAGS += -O3
$(BUILD)/modern/renderer/gte.o: src/switch/build.mk

# switch.specs locates the libnx runtime through the environment.
$(BUILD)/ship3out.elf: $(WINDOW_OBJS) $(WINDOW_M_OBJS) $(GAME_MAIN_LIBS) $(SWITCH_SDL_LIB) src/switch/build.mk
	DEVKITPRO=$(DEVKITPRO) $(CC) -specs=$(DEVKITPRO)/libnx/switch.specs $(CFLAGS) $(LDFLAGS) -Wl,-Map,$@.map -o $@ $(filter %.o,$^) \
	    $(call GROUP_LIBS,$(filter-out $(SWITCH_SDL_LIB),$(filter %.a,$^))) $(DISC_FLAC_LIBS) $(SDL_LIBS) -L$(DEVKITPRO)/portlibs/switch/lib -L$(DEVKITPRO)/libnx/lib -lnx -lm

$(BUILD)/ship3out.nacp: src/switch/build.mk
	$(DEVKITPRO)/tools/bin/nacptool --create "$(SWITCH_TITLE)" "$(SWITCH_AUTHOR)" "$(SWITCH_VERSION)" $@

$(BUILD)/ship3out.nro: $(BUILD)/ship3out.elf $(BUILD)/ship3out.nacp src/icon/ship3out.jpg
	$(DEVKITPRO)/tools/bin/elf2nro $< $@ --nacp=$(BUILD)/ship3out.nacp --icon=src/icon/ship3out.jpg
endif

# sdl3-nx at a pinned revision. SDL's GPU renderer draws with DKSH builds of
# its own shaders (src/switch/render, GLSL ports of its HLSL), which the
# patch includes on deko3d. The SDL build must not see a target build's
# compiler or flags.
SWITCH_RENDER_SHADERS := linepoint.vert tri_color.vert tri_texture.vert \
    color.frag texture_rgb.frag texture_rgba.frag texture_advanced.frag
SWITCH_RENDER_DKSH := $(SWITCH_RENDER_SHADERS:%=$(SWITCH_DEPS)/render/%.dksh)
SWITCH_SDL_DKSH := $(SWITCH_SDL)/src/render/gpu/shaders/dksh.h
SWITCH_ENV := env -u CC -u CXX -u AR -u CFLAGS -u CXXFLAGS -u CPPFLAGS -u LDFLAGS DEVKITPRO=$(DEVKITPRO)

$(SWITCH_SDL)/.ship3out-$(SWITCH_SDL_REV): src/switch/sdl3-nx.patch
	rm -rf $(SWITCH_SDL)
	git init -q $(SWITCH_SDL)
	git -C $(SWITCH_SDL) fetch -q --depth=1 https://github.com/nx-mod/sdl3-nx.git $(SWITCH_SDL_REV)
	git -C $(SWITCH_SDL) checkout -q --detach FETCH_HEAD
	git -C $(SWITCH_SDL) apply $(abspath src/switch/sdl3-nx.patch)
	touch $@

$(SWITCH_DEPS)/render/%.dksh: src/switch/render/% $(UAM) src/r/uam.mk
	mkdir -p $(@D)
	$(call UAM_COMPILE,$<,$(subst .,,$(suffix $*)),,$@)

# SDL_shaders_gpu.c names each shader <name>_<stage>_private.
$(SWITCH_SDL_DKSH): $(SWITCH_RENDER_DKSH) $(SWITCH_SDL)/.ship3out-$(SWITCH_SDL_REV)
	for f in $(SWITCH_RENDER_DKSH); do \
	    printf 'static const unsigned char %s_private[] = {\n' "$$(basename $$f .dksh | tr . _)"; \
	    xxd -i < $$f; printf '};\n'; \
	done > $@.tmp
	mv $@.tmp $@

$(SWITCH_SDL_LIB): $(SWITCH_SDL_DKSH) src/switch/build.mk
	$(SWITCH_ENV) cmake -S $(SWITCH_SDL) -B $(SWITCH_DEPS)/sdl-build -G Ninja \
	    -DCMAKE_TOOLCHAIN_FILE=$(DEVKITPRO)/cmake/Switch.cmake -DCMAKE_BUILD_TYPE=Release \
	    -DCMAKE_INSTALL_PREFIX=$(abspath $(SWITCH_SDL_PREFIX)) \
	    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_TEST_LIBRARY=OFF
	+$(SWITCH_ENV) cmake --build $(SWITCH_DEPS)/sdl-build
	$(SWITCH_ENV) cmake --install $(SWITCH_DEPS)/sdl-build
