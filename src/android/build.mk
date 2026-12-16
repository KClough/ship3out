# Android ARM64: SDL's activity loads libSDL3.so and libmain.so.
ANDROID_SDK ?= $(or $(ANDROID_HOME),$(ANDROID_SDK_ROOT),/opt/android-sdk)
ANDROID_NDK ?= $(or $(ANDROID_NDK_HOME),$(lastword $(sort $(wildcard $(ANDROID_SDK)/ndk/*))))
ANDROID_BUILD ?= build/android
ANDROID_MIN_SDK := 28
ANDROID_TARGET_SDK := 35
ANDROID_TOOLS ?= $(lastword $(sort $(wildcard $(ANDROID_SDK)/build-tools/*)))
ANDROID_JAR ?= $(lastword $(sort $(wildcard $(ANDROID_SDK)/platforms/android-*/android.jar)))
ANDROID_LLVM := $(ANDROID_NDK)/toolchains/llvm/prebuilt/linux-x86_64/bin
ANDROID_CC := $(ANDROID_LLVM)/aarch64-linux-android$(ANDROID_MIN_SDK)-clang
ANDROID_CMAKE := cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=$(abspath $(ANDROID_NDK))/build/cmake/android.toolchain.cmake \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-$(ANDROID_MIN_SDK) -DCMAKE_BUILD_TYPE=Release
ANDROID_ENV := env -u CC -u CXX -u AR -u CFLAGS -u CXXFLAGS -u CPPFLAGS -u LDFLAGS
ANDROID_SDL_BUILD := $(ANDROID_BUILD)/$(SDL_RELEASE)
ANDROID_SDL_LIB := $(ANDROID_SDL_BUILD)/libSDL3.so
ANDROID_FLAC_BUILD := $(ANDROID_BUILD)/flac
ANDROID_FLAC_LIB := $(ANDROID_FLAC_BUILD)/src/libFLAC/libFLAC.a
ANDROID_DISC_ENCODER := $(if $(filter 1,$(MUSIC_CODECS)),$(ANDROID_FLAC_LIB))
ANDROID_JAVA := $(SDL_RELEASE_SRC)/android-project/app/src/main/java
ANDROID_STAGE := $(ANDROID_BUILD)/apk
ANDROID_KEYSTORE ?= $(HOME)/.android/ship3out.keystore
ANDROID_RES := $(wildcard src/android/res/*/*)

.PHONY: android android-native
android: $(ANDROID_BUILD)/ship3out.apk

android-native: $(ANDROID_SDL_LIB) $(ANDROID_DISC_ENCODER)
	$(MAKE) CC="$(ANDROID_CC) -fPIC" AR="$(ANDROID_LLVM)/llvm-ar" BUILD="$(ANDROID_BUILD)" \
	    SDL_CFLAGS="-I$(SDL_RELEASE_SRC)/include" \
	    FLAC_CFLAGS="-I$(FLAC_RELEASE_SRC)/include" FLAC_LIBS= \
	    "$(ANDROID_BUILD)/libmain.so"

ifneq ($(findstring linux-android,$(CC)),)
$(BUILD)/libmain.so: $(UPDATE_OBJ)
ifneq ($(UPDATE_OBJ),)
ANDROID_UPDATE_LINK := -Wl,--exclude-libs=libcrypto.a
endif
$(BUILD)/libmain.so: $(WINDOW_OBJS) $(WINDOW_G_OBJS) $(GAME_MAIN_LIBS) $(ANDROID_DISC_ENCODER) $(ANDROID_SDL_LIB) src/android/build.mk
	$(CC) $(CFLAGS) $(LDFLAGS) -shared -Wl,-soname,libmain.so -Wl,--no-undefined -o $@ \
	    $(filter %.o,$^) $(call GROUP_LIBS,$(filter %.a,$^)) $(UPDATE_LIBS) $(ANDROID_UPDATE_LINK) $(ANDROID_SDL_LIB) -llog -lm

$(BUILD)/android/perf_hint.o: | $(BUILD)/android
$(BUILD)/android:
	mkdir -p $@
endif

$(ANDROID_SDL_LIB): $(SDL_RELEASE_SRC)/CMakeLists.txt src/android/build.mk
	$(ANDROID_ENV) $(ANDROID_CMAKE) -S $(SDL_RELEASE_SRC) -B $(ANDROID_SDL_BUILD) \
	    -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
	    -DSDL_TEST_LIBRARY=OFF -DSDL_ANDROID_JAR=OFF
	+$(ANDROID_ENV) cmake --build $(ANDROID_SDL_BUILD)

$(ANDROID_FLAC_LIB): $(FLAC_RELEASE_SRC)/CMakeLists.txt src/android/build.mk
	$(ANDROID_ENV) $(ANDROID_CMAKE) -S $(FLAC_RELEASE_SRC) -B $(ANDROID_FLAC_BUILD) \
	    -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DBUILD_SHARED_LIBS=OFF -DWITH_OGG=OFF \
	    -DBUILD_CXXLIBS=OFF -DBUILD_PROGRAMS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_TESTING=OFF -DBUILD_DOCS=OFF \
	    -DINSTALL_MANPAGES=OFF -DENABLE_MULTITHREADING=OFF
	+$(ANDROID_ENV) cmake --build $(ANDROID_FLAC_BUILD) --target FLAC

ANDROID_GAME_JAVA := $(wildcard src/android/*.java) $(if $(filter 1,$(AUTO_UPDATE)),$(wildcard src/android/update/*.java))
ANDROID_DEX := $(ANDROID_STAGE)/java-$(AUTO_UPDATE)/classes.dex
$(ANDROID_DEX): $(SDL_RELEASE_SRC)/CMakeLists.txt src/android/build.mk $(ANDROID_GAME_JAVA)
	mkdir -p $(@D)/classes
	javac --release 8 -encoding UTF-8 -classpath $(ANDROID_JAR) -d $(@D)/classes $(ANDROID_JAVA)/org/libsdl/app/*.java $(ANDROID_GAME_JAVA)
	jar cf $(@D)/sdl.jar -C $(@D)/classes .
	$(ANDROID_TOOLS)/d8 --min-api $(ANDROID_MIN_SDK) --lib $(ANDROID_JAR) --output $(@D) $(@D)/sdl.jar

$(ANDROID_KEYSTORE):
	mkdir -p $(@D)
	keytool -genkeypair -keystore $@ -storetype PKCS12 -alias androiddebugkey -storepass android \
	    -keyalg RSA -keysize 2048 -validity 10000 -dname 'CN=Android Debug,O=Android,C=US'

$(ANDROID_BUILD)/ship3out.apk: android-native $(ANDROID_DEX) $(ANDROID_KEYSTORE) src/android/AndroidManifest.xml $(ANDROID_RES)
	mkdir -p $(ANDROID_STAGE)/lib/arm64-v8a
	$(ANDROID_LLVM)/llvm-strip --strip-unneeded $(ANDROID_SDL_LIB) -o $(ANDROID_STAGE)/lib/arm64-v8a/libSDL3.so
	$(ANDROID_LLVM)/llvm-strip --strip-unneeded $(ANDROID_BUILD)/libmain.so -o $(ANDROID_STAGE)/lib/arm64-v8a/libmain.so
	$(CC) -E -P -x assembler-with-cpp -DAUTO_UPDATE=$(AUTO_UPDATE) src/android/AndroidManifest.xml -o $(ANDROID_STAGE)/AndroidManifest.xml
	$(ANDROID_TOOLS)/aapt2 compile --dir src/android/res -o $(ANDROID_STAGE)/res.zip
	$(ANDROID_TOOLS)/aapt2 link -I $(ANDROID_JAR) --manifest $(ANDROID_STAGE)/AndroidManifest.xml \
	    $(if $(RELEASE),--replace-version --version-code $(RELEASE) --version-name $(RELEASE).0) \
	    --min-sdk-version $(ANDROID_MIN_SDK) --target-sdk-version $(ANDROID_TARGET_SDK) -o $(ANDROID_STAGE)/unsigned.apk \
	    $(ANDROID_STAGE)/res.zip
	zip -q -0 -j $(ANDROID_STAGE)/unsigned.apk $(ANDROID_DEX)
	cd $(ANDROID_STAGE) && zip -q -0 unsigned.apk lib/arm64-v8a/libSDL3.so lib/arm64-v8a/libmain.so
	$(ANDROID_TOOLS)/zipalign -f -P 16 4 $(ANDROID_STAGE)/unsigned.apk $(ANDROID_STAGE)/aligned.apk
	$(ANDROID_TOOLS)/apksigner sign --ks $(ANDROID_KEYSTORE) --ks-pass pass:android \
	    --v4-signing-enabled false --out $@ $(ANDROID_STAGE)/aligned.apk
