# Only Linux links distro libraries (linuxdeploy bundles the same libraries in
# the AppImage). The other targets use system HTTPS plus static libcrypto.
UPDATE_SSL := openssl-3.5.9
UPDATE_SRC := build/deps
UPDATE_PREFIX = $(abspath $(BUILD)/deps/update-crypto)
ifneq ($(findstring linux-android,$(CC)),)
UPDATE_HTTP := src/update/http_android.c
UPDATE_SSL_ENV = ANDROID_NDK_ROOT="$(ANDROID_NDK)" PATH="$(ANDROID_LLVM):$$PATH"
UPDATE_SSL_TARGET = android-arm64 -D__ANDROID_API__=$(ANDROID_MIN_SDK)
UPDATE_OS_LIBS := -ldl
else ifneq ($(findstring mingw,$(CC)),)
UPDATE_HTTP := src/update/http_win.c
UPDATE_SSL_TARGET := mingw64 --cross-compile-prefix=x86_64-w64-mingw32-
UPDATE_OS_LIBS := -lwinhttp -lws2_32 -lgdi32 -lcrypt32 -lbcrypt -ladvapi32 -luser32
else ifeq ($(shell uname -s),Darwin)
UPDATE_HTTP := src/update/http_macos.m
UPDATE_HTTP_FLAGS := -fobjc-arc -fblocks
UPDATE_SSL_TARGET := $(if $(filter arm64,$(shell uname -m)),darwin64-arm64-cc,darwin64-x86_64-cc)
UPDATE_OS_LIBS := -framework Foundation -framework Security -lobjc
else
UPDATE_HTTP := src/update/http_curl.c
UPDATE_CFLAGS = $(shell pkg-config --cflags 'libcrypto >= 3.5' libcurl)
UPDATE_LIBS = $(shell pkg-config --libs 'libcrypto >= 3.5' libcurl)
endif

ifneq ($(UPDATE_SSL_TARGET),)
UPDATE_READY := $(BUILD)/deps/update-crypto/lib/libcrypto.a
UPDATE_CFLAGS = -I$(UPDATE_PREFIX)/include
UPDATE_LIBS = $(UPDATE_READY) $(UPDATE_OS_LIBS)
$(UPDATE_SRC)/$(UPDATE_SSL).tar.gz:
	@mkdir -p $(@D)
	@set -eu; tmp=$$(mktemp '$@.XXXXXX'); trap 'rm -f "$$tmp"' EXIT; \
	    curl -fsSL -o "$$tmp" "https://github.com/openssl/openssl/releases/download/$(UPDATE_SSL)/$(@F)"; mv "$$tmp" "$@"
$(UPDATE_READY): $(UPDATE_SRC)/$(UPDATE_SSL).tar.gz src/update/deps.mk
	echo '603f5602e2eef00d77fbd429d34dcd5822bb301757a1bc9cdb24c670f1eb859a  $<' | shasum -a 256 -c -
	mkdir -p $(UPDATE_PREFIX)/src
	tar -xf $< -C $(UPDATE_PREFIX)/src
	cd $(UPDATE_PREFIX)/src/$(UPDATE_SSL) && env -u CC -u AR $(UPDATE_SSL_ENV) ./Configure $(UPDATE_SSL_TARGET) --prefix=$(UPDATE_PREFIX) --libdir=lib \
	    no-shared no-ssl no-module no-dso no-engine no-legacy no-tests no-docs no-apps no-autoload-config no-filenames \
	    no-ml-kem no-ml-dsa no-ec no-dsa no-dh no-cmp no-cms no-ocsp no-ts -Os -ffunction-sections -fdata-sections
	+$(MAKE) -C $(UPDATE_PREFIX)/src/$(UPDATE_SSL) install_dev
endif
