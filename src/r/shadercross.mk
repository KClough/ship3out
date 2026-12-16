# SDL_shadercross translates R's SPIR-V to MSL (Metal) and DXIL (Direct3D 12)
# at build time, so the program embeds every format and links nothing new.
# The tool is a host program: one copy under build/deps serves every BUILD,
# and a target build's compiler and flags must not reach its CMake.
SHADERCROSS_DEPS := build/deps/shadercross
SHADERCROSS_COMMIT := 1ff05bec573988a98ef9e0260b4da44f512b8367
SHADERCROSS_SHA256 := 60aae35ff71bd1d5f85b363e9d077a86bb27dd36333c42685e56c2fd541174d2
# SDL_shadercross's own SPIRV-Cross submodule pin.
SPIRV_CROSS_COMMIT := 1a6169566c73d3da552748fc372fe2bbb856e46e
SPIRV_CROSS_SHA256 := 0f295b214b164e42a1d21537c8da7b44569806c16220dda9798558edfaacd11e
# SDL_shadercross's prebuilt DXC pin. Microsoft ships libdxcompiler and the
# signing libdxil for Linux x86-64 and Windows only, so DXIL builds on Linux
# x86-64 hosts; other hosts get a tool without DXIL.
DXC_URL := https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.9.2602/linux_dxc_2026_02_20.x86_64.tar.gz
DXC_SHA256 := a1d3e3b5e1c5685b3eb27d5e8890e41d87df45def05112a2d6f1a63a931f7d60
ifeq ($(shell uname -sm),Linux x86_64)
SHADERCROSS_DXC := ON
# Keep cached shadercross relocatable without dropping non-system SDL3 paths.
SHADERCROSS_RPATH := -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON -DCMAKE_INSTALL_RPATH_USE_LINK_PATH=ON \
    -DCMAKE_INSTALL_RPATH='$$ORIGIN/../src/external/DirectXShaderCompiler-binaries/linux/lib'
else
SHADERCROSS_DXC := OFF
endif

SHADERCROSS := $(SHADERCROSS_DEPS)/build/shadercross
SHADERCROSS_CMAKE := env -u CC -u CXX -u AR -u CFLAGS -u CXXFLAGS -u CPPFLAGS -u LDFLAGS cmake
SHADERCROSS_ARCHIVES := $(SHADERCROSS_DEPS)/SDL_shadercross.tar.gz $(SHADERCROSS_DEPS)/SPIRV-Cross.tar.gz \
    $(if $(filter ON,$(SHADERCROSS_DXC)),$(SHADERCROSS_DEPS)/dxc.tar.gz)

# url, sha256
define SHADERCROSS_FETCH
	mkdir -p $(@D)
	curl -fsSL -o $@.tmp $1
	echo "$2  $@.tmp" | shasum -a 256 -c -
	mv $@.tmp $@
endef
$(SHADERCROSS_DEPS)/SDL_shadercross.tar.gz:
	$(call SHADERCROSS_FETCH,https://github.com/libsdl-org/SDL_shadercross/archive/$(SHADERCROSS_COMMIT).tar.gz,$(SHADERCROSS_SHA256))
$(SHADERCROSS_DEPS)/SPIRV-Cross.tar.gz:
	$(call SHADERCROSS_FETCH,https://github.com/KhronosGroup/SPIRV-Cross/archive/$(SPIRV_CROSS_COMMIT).tar.gz,$(SPIRV_CROSS_SHA256))
$(SHADERCROSS_DEPS)/dxc.tar.gz:
	$(call SHADERCROSS_FETCH,$(DXC_URL),$(DXC_SHA256))

# SPIRV-Cross installs static, so the tool's only shared dependencies are the
# host SDL3 and, with DXIL, DXC beside the source tree, found by RUNPATH.
$(SHADERCROSS): $(SHADERCROSS_ARCHIVES) src/r/shadercross.mk
	rm -rf $(SHADERCROSS_DEPS)/src $(SHADERCROSS_DEPS)/spirv-cross $(SHADERCROSS_DEPS)/spirv-cross-build \
	    $(SHADERCROSS_DEPS)/prefix $(SHADERCROSS_DEPS)/build
	mkdir -p $(SHADERCROSS_DEPS)/src $(SHADERCROSS_DEPS)/spirv-cross
	tar -xzf $(SHADERCROSS_DEPS)/SDL_shadercross.tar.gz --strip-components=1 -C $(SHADERCROSS_DEPS)/src
	tar -xzf $(SHADERCROSS_DEPS)/SPIRV-Cross.tar.gz --strip-components=1 -C $(SHADERCROSS_DEPS)/spirv-cross
	$(if $(filter ON,$(SHADERCROSS_DXC)),mkdir -p $(SHADERCROSS_DEPS)/src/external/DirectXShaderCompiler-binaries/linux && \
	    tar -xzf $(SHADERCROSS_DEPS)/dxc.tar.gz -C $(SHADERCROSS_DEPS)/src/external/DirectXShaderCompiler-binaries/linux)
	$(SHADERCROSS_CMAKE) -S $(SHADERCROSS_DEPS)/spirv-cross -B $(SHADERCROSS_DEPS)/spirv-cross-build \
	    -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$(abspath $(SHADERCROSS_DEPS)/prefix) \
	    -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DSPIRV_CROSS_SHARED=OFF -DSPIRV_CROSS_STATIC=ON \
	    -DSPIRV_CROSS_CLI=OFF -DSPIRV_CROSS_ENABLE_TESTS=OFF -DSPIRV_CROSS_ENABLE_CPP=OFF -DSPIRV_CROSS_ENABLE_UTIL=OFF
	+$(SHADERCROSS_CMAKE) --build $(SHADERCROSS_DEPS)/spirv-cross-build
	$(SHADERCROSS_CMAKE) --install $(SHADERCROSS_DEPS)/spirv-cross-build
	$(SHADERCROSS_CMAKE) -S $(SHADERCROSS_DEPS)/src -B $(SHADERCROSS_DEPS)/build -DCMAKE_BUILD_TYPE=Release \
	    -DCMAKE_PREFIX_PATH=$(abspath $(SHADERCROSS_DEPS)/prefix) -DSDLSHADERCROSS_VENDORED=OFF \
	    -DSDLSHADERCROSS_SPIRVCROSS_SHARED=OFF -DSDLSHADERCROSS_SHARED=OFF -DSDLSHADERCROSS_STATIC=ON \
	    -DSDLSHADERCROSS_CLI=ON -DSDLSHADERCROSS_INSTALL=OFF -DSDLSHADERCROSS_DXC=$(SHADERCROSS_DXC) $(SHADERCROSS_RPATH)
	+$(SHADERCROSS_CMAKE) --build $(SHADERCROSS_DEPS)/build --target shadercross
