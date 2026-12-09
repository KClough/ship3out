# Native Linux packaging; keep the worker and profiler paths relative to ship3out.
APPIMAGE_ARCH := $(shell uname -m)
.PHONY: appimage appImage
ifneq ($(filter Linux-x86_64 Linux-aarch64,$(shell uname -s)-$(APPIMAGE_ARCH)),)
APPIMAGE := $(BUILD)/ship3out-$(APPIMAGE_ARCH).AppImage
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

APPIMAGE_BINS := $(BUILD)/ship3out $(E_MACHINE) $(BUILD)/ship3out-machine-m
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
	APPIMAGE_EXTRACT_AND_RUN=1 LDAI_RUNTIME_FILE="$(abspath $(APPIMAGE_RUNTIME))" \
	LDAI_OUTPUT="$$(realpath "$$stage")/$(@F)" "$(LINUXDEPLOY)" --appdir "$$stage/AppDir" \
		$(foreach exe,$(APPIMAGE_BINS),--executable "$(exe)") --desktop-file src/linux/ship3out.desktop \
		--output appimage; \
	mv "$$stage/$(@F)" "$@"
else
appimage appImage:
	@echo 'AppImage packaging requires a native x86_64 or aarch64 Linux build.' >&2; exit 1
endif
