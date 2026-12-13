# macOS packaging: build/Ship3out.app with the workers and profiler beside
# ship3out in Contents/MacOS, where machine_path finds them, and every
# non-system dylib copied into Contents/Frameworks.
.PHONY: app macos-app
ifeq ($(shell uname -s),Darwin)
# Room for make_app.py's install_name_tool edits.
LDFLAGS += -Wl,-headerpad_max_install_names
MACOS_APP := $(BUILD)/Ship3out.app
app macos-app: $(MACOS_APP)

MACOS_APP_BINS := $(BUILD)/ship3out $(E_MACHINE) $(BUILD)/ship3out-machine-g $(R_PROFILE_LIBRARY)
$(MACOS_APP): $(MACOS_APP_BINS) src/macos/Info.plist src/icon/ship3out.icns tools/make_app.py src/macos/build.mk
	python3 tools/make_app.py $@ src/macos/Info.plist src/icon/ship3out.icns $(MACOS_APP_BINS)
else
app macos-app:
	@echo 'The .app bundle requires a native macOS build.' >&2; exit 1
endif
