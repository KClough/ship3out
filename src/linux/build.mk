# Native Linux packaging; keep the worker and profiler paths relative to ship3out.
APPIMAGE_ARCH := $(shell uname -m)
.PHONY: appimage appImage
ifneq ($(filter Linux-x86_64 Linux-aarch64,$(shell uname -s)-$(APPIMAGE_ARCH)),)
APPIMAGE := $(BUILD)/ship3out-$(APPIMAGE_ARCH).AppImage

# The AppImage ships the release SDL with src/sdl3-release.patch instead of the
# build host's, so R gets read-only depth on Vulkan and skips the depth copy
# every frame. The patch adds a field to SDL_GPUDepthStencilTargetInfo, so the
# AppImage's programs are compiled against its headers in their own build
# directory, never mixed with objects built against the system SDL.
ifeq ($(APPIMAGE_SDL),)
APPIMAGE_BUILD ?= $(BUILD)/appimage
APPIMAGE_SDL_PREFIX := $(BUILD)/deps/appimage-sdl
APPIMAGE_SDL_CMAKE := $(BUILD)/deps/cmake-appimage-$(SDL_RELEASE)
APPIMAGE_SDL_LIB := $(APPIMAGE_SDL_PREFIX)/lib/libSDL3.so
APPIMAGE_SDL_PC := PKG_CONFIG_LIBDIR="$(abspath $(APPIMAGE_SDL_PREFIX))/lib/pkgconfig" pkg-config
# What players get from a distribution's SDL. SDL leaves out a backend whose
# development files are missing, so stop rather than ship one without it.
APPIMAGE_SDL_NEEDS := SDL_VIDEO_DRIVER_X11 SDL_VIDEO_DRIVER_X11_XINPUT2 SDL_VIDEO_DRIVER_X11_XRANDR \
    SDL_VIDEO_DRIVER_X11_XCURSOR SDL_VIDEO_DRIVER_X11_XFIXES SDL_VIDEO_DRIVER_WAYLAND \
    SDL_VIDEO_DRIVER_WAYLAND_DYNAMIC_LIBDECOR SDL_VIDEO_VULKAN SDL_GPU_VULKAN \
    SDL_AUDIO_DRIVER_PIPEWIRE SDL_AUDIO_DRIVER_PULSEAUDIO SDL_AUDIO_DRIVER_ALSA \
    SDL_JOYSTICK_LINUX SDL_JOYSTICK_HIDAPI SDL_UDEV_DYNAMIC HAVE_DBUS_DBUS_H

appimage appImage: $(APPIMAGE_SDL_LIB)
	+$(MAKE) BUILD="$(APPIMAGE_BUILD)" APPIMAGE_SDL="$(abspath $(APPIMAGE_SDL_PREFIX))" \
	    SDL_CFLAGS="$$($(APPIMAGE_SDL_PC) --cflags sdl3)" SDL_LIBS="$$($(APPIMAGE_SDL_PC) --libs sdl3)" \
	    "$(APPIMAGE_BUILD)/$(notdir $(APPIMAGE))"
	cp -f "$(APPIMAGE_BUILD)/$(notdir $(APPIMAGE))" "$(APPIMAGE)"

# Every backend loads its system libraries at run time, as a distribution's
# SDL does, so the library needs nothing beyond glibc.
$(APPIMAGE_SDL_LIB): $(SDL_RELEASE_SRC)/CMakeLists.txt src/linux/build.mk
	cmake -S $(SDL_RELEASE_SRC) -B $(APPIMAGE_SDL_CMAKE) -DCMAKE_BUILD_TYPE=Release \
	    -DCMAKE_INSTALL_PREFIX=$(abspath $(APPIMAGE_SDL_PREFIX)) -DCMAKE_INSTALL_LIBDIR=lib \
	    -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_DEPS_SHARED=ON -DSDL_TEST_LIBRARY=OFF
	@set -eu; cfg=$(APPIMAGE_SDL_CMAKE)/include-config-release/build_config/SDL_build_config.h; missing=; \
	for d in $(APPIMAGE_SDL_NEEDS); do grep -q "^#define $$d " "$$cfg" || missing="$$missing $$d"; done; \
	if [ -n "$$missing" ]; then echo "The AppImage's SDL would lack:$$missing." \
	    "Install the development packages that $(SDL_RELEASE_SRC)/docs/README-linux.md lists." >&2; exit 1; fi
	+cmake --build $(APPIMAGE_SDL_CMAKE)
	cmake --install $(APPIMAGE_SDL_CMAKE)
	touch $@
else
appimage appImage: $(APPIMAGE)

LINUXDEPLOY_RELEASE := 1-alpha-20251107-1
LINUXDEPLOY := $(BUILD)/deps/linuxdeploy-$(LINUXDEPLOY_RELEASE)/linuxdeploy-$(APPIMAGE_ARCH).AppImage
LINUXDEPLOY_SHA_x86_64 := c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d
LINUXDEPLOY_SHA_aarch64 := 620095110d693282b8ebeb244a95b5e911cf8f65f76c88b4b47d16ae6346fcff
APPIMAGE_RUNTIME_RELEASE := 20251108
APPIMAGE_RUNTIME := $(BUILD)/deps/type2-runtime-$(APPIMAGE_RUNTIME_RELEASE)/runtime-$(APPIMAGE_ARCH)
APPIMAGE_RUNTIME_SHA_x86_64 := 2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
APPIMAGE_RUNTIME_SHA_aarch64 := 00cbdfcf917cc6c0ff6d3347d59e0ca1f7f45a6df1a428a0d6d8a78664d87444

$(LINUXDEPLOY): private URL := https://github.com/linuxdeploy/linuxdeploy/releases/download/$(LINUXDEPLOY_RELEASE)
$(LINUXDEPLOY): private SHA := $(LINUXDEPLOY_SHA_$(APPIMAGE_ARCH))
$(APPIMAGE_RUNTIME): private URL := https://github.com/AppImage/type2-runtime/releases/download/$(APPIMAGE_RUNTIME_RELEASE)
$(APPIMAGE_RUNTIME): private SHA := $(APPIMAGE_RUNTIME_SHA_$(APPIMAGE_ARCH))
$(LINUXDEPLOY) $(APPIMAGE_RUNTIME):
	mkdir -p $(@D)
	curl -fsSL -o $@.tmp $(URL)/$(@F)
	echo "$(SHA)  $@.tmp" | sha256sum -c -
	chmod +x $@.tmp && mv $@.tmp $@

APPIMAGE_BINS := $(BUILD)/ship3out $(E_MACHINE) $(BUILD)/ship3out-machine-g
# Every hicolor size and the SVG go in usr/share/icons. linuxdeploy links the
# SVG into the AppDir root, but .DirIcon, which file managers and AppImage
# integration show, takes a root PNG when there is one: give it 256 px.
APPIMAGE_ICONS := $(wildcard src/icon/hicolor/*/apps/ship3out.png) src/icon/ship3out.svg
$(APPIMAGE): $(APPIMAGE_BINS) $(R_PROFILE_LIBRARY) src/linux/ship3out.desktop $(APPIMAGE_ICONS) src/linux/build.mk $(LINUXDEPLOY) $(APPIMAGE_RUNTIME)
	@set -eu; stage=$$(mktemp -d "$(@D)/appimage.XXXXXX"); trap 'rm -rf "$$stage"' EXIT; \
	mkdir -p "$$stage/AppDir/usr/bin" "$$stage/AppDir/usr/share/icons/hicolor/scalable/apps"; \
	cp -R src/icon/hicolor "$$stage/AppDir/usr/share/icons"; \
	cp src/icon/ship3out.svg "$$stage/AppDir/usr/share/icons/hicolor/scalable/apps"; \
	cp src/icon/hicolor/256x256/apps/ship3out.png "$$stage/AppDir"; \
	$(if $(R_PROFILE_LIBRARY),install -m755 "$(R_PROFILE_LIBRARY)" "$$stage/AppDir/usr/bin";) \
	LD_LIBRARY_PATH="$(APPIMAGE_SDL)/lib$${LD_LIBRARY_PATH:+:$$LD_LIBRARY_PATH}" \
	APPIMAGE_EXTRACT_AND_RUN=1 LDAI_RUNTIME_FILE="$(abspath $(APPIMAGE_RUNTIME))" \
	LDAI_OUTPUT="$$(realpath "$$stage")/$(@F)" "$(LINUXDEPLOY)" --appdir "$$stage/AppDir" \
		$(foreach exe,$(APPIMAGE_BINS),--executable "$(exe)") --desktop-file src/linux/ship3out.desktop \
		--output appimage; \
	grep -qaF SDL.gpu.device.read_only_depth "$$stage/AppDir/usr/lib/libSDL3.so.0" || \
		{ echo 'The AppImage did not get the patched SDL.' >&2; exit 1; }; \
	mv "$$stage/$(@F)" "$@"
endif
else
appimage appImage:
	@echo 'AppImage packaging requires a native x86_64 or aarch64 Linux build.' >&2; exit 1
endif
