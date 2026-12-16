# Windows: the window with G as its thread, cross-built with mingw-w64.
# E and machine processes are desktop-POSIX only.
WIN_BUILD ?= build/windows
WIN_CC ?= x86_64-w64-mingw32-gcc
WIN_AR ?= x86_64-w64-mingw32-gcc-ar
WIN_DEPS := $(WIN_BUILD)/deps
WIN_SDL_PREFIX := $(WIN_DEPS)/sdl
WIN_SDL_CMAKE := $(WIN_DEPS)/cmake-$(SDL_RELEASE)
WIN_SDL_LIB := $(WIN_SDL_PREFIX)/lib/libSDL3.a
WIN_FLAC_PREFIX := $(WIN_DEPS)/flac
WIN_FLAC_LIB := $(WIN_FLAC_PREFIX)/lib/libFLAC.a
WIN_DISC_ENCODER := $(if $(filter 1,$(MUSIC_CODECS)),$(WIN_FLAC_LIB))

.PHONY: windows
windows: $(WIN_SDL_LIB) $(WIN_DISC_ENCODER)
	$(MAKE) CC="$(WIN_CC)" AR="$(WIN_AR)" BUILD="$(WIN_BUILD)" LTO=1 \
	    SDL_CFLAGS="-I$(WIN_SDL_PREFIX)/include" \
	    SDL_LIBS="$$(PKG_CONFIG_LIBDIR=$(WIN_SDL_PREFIX)/lib/pkgconfig pkg-config --static --libs sdl3)" \
	    FLAC_CFLAGS="-I$(WIN_FLAC_PREFIX)/include -DFLAC__NO_DLL" FLAC_LIBS= \
	    "$(WIN_BUILD)/ship3out.exe"

ifneq ($(findstring mingw32,$(CC)),)
# Static, so the program runs without the toolchain's DLLs; winpthread
# provides clock_gettime. A console program, so logs and errors show.
$(BUILD)/ship3out.exe: $(UPDATE_OBJ)
$(BUILD)/ship3out.exe: $(WINDOW_OBJS) $(WINDOW_G_OBJS) $(GAME_MAIN_LIBS) $(WIN_DISC_ENCODER) $(BUILD)/windows/ship3out-res.o src/windows/build.mk
	$(CC) $(CFLAGS) $(LDFLAGS) -static -mconsole -o $@ $(filter %.o,$^) $(call GROUP_LIBS,$(filter %.a,$^)) $(filter-out -mwindows,$(SDL_LIBS)) $(UPDATE_LIBS) -lwinpthread -lm

WINDRES ?= $(patsubst %gcc,%windres,$(CC))
$(BUILD)/windows/ship3out-res.o: src/windows/ship3out.rc src/icon/ship3out.ico
	@mkdir -p $(@D)
	$(WINDRES) -O coff -o $@ $<
endif

$(WIN_SDL_LIB): $(SDL_RELEASE_SRC)/CMakeLists.txt src/windows/build.mk
	cmake -S $(SDL_RELEASE_SRC) -B $(WIN_SDL_CMAKE) -DCMAKE_BUILD_TYPE=Release \
	    -DCMAKE_TOOLCHAIN_FILE=$(abspath $(SDL_RELEASE_SRC))/build-scripts/cmake-toolchain-mingw64-x86_64.cmake \
	    -DCMAKE_INSTALL_PREFIX=$(abspath $(WIN_SDL_PREFIX)) \
	    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF
	+cmake --build $(WIN_SDL_CMAKE)
	cmake --install $(WIN_SDL_CMAKE)

# libFLAC alone: no Ogg, programs, threads or GCC's stack protector runtime.
$(WIN_FLAC_LIB): $(FLAC_RELEASE_SRC)/CMakeLists.txt $(SDL_RELEASE_SRC)/CMakeLists.txt src/windows/build.mk
	cmake -S $(FLAC_RELEASE_SRC) -B $(WIN_DEPS)/cmake-flac -DCMAKE_BUILD_TYPE=Release \
	    -DCMAKE_TOOLCHAIN_FILE=$(abspath $(SDL_RELEASE_SRC))/build-scripts/cmake-toolchain-mingw64-x86_64.cmake \
	    -DCMAKE_INSTALL_PREFIX=$(abspath $(WIN_FLAC_PREFIX)) -DBUILD_SHARED_LIBS=OFF -DWITH_OGG=OFF \
	    -DBUILD_CXXLIBS=OFF -DBUILD_PROGRAMS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_TESTING=OFF -DBUILD_DOCS=OFF \
	    -DINSTALL_MANPAGES=OFF -DENABLE_MULTITHREADING=OFF -DWITH_STACK_PROTECTOR=OFF -DWITH_FORTIFY_SOURCE=OFF
	+cmake --build $(WIN_DEPS)/cmake-flac
	cmake --install $(WIN_DEPS)/cmake-flac
