# UAM compiles GLSL to deko3d's DKSH for the Switch: R's shaders and SDL's
# GPU renderer shaders. The pinned fork (goose-fixes) adds Maxwell
# dual-issue barrier fixes and resolves gl_FragCoord's Y transform. A host
# program: cache each variant separately, without target compilers or flags.
ifeq ($(RYUBING),1)
UAM_DEPS := build/deps/uam-ryubing
UAM_PATCH := src/switch/uam.patch
else
UAM_DEPS := build/deps/uam
endif
UAM_REPO := https://github.com/HueponiK/uam.git
UAM_COMMIT := f92e27e1c991250143d736cf1b6920228b08d735
UAM := $(UAM_DEPS)/build/uam
UAM_ENV := env -u CC -u CXX -u AR -u CFLAGS -u CXXFLAGS -u CPPFLAGS -u LDFLAGS

# The pin reads the build_as_library option without declaring it.
$(UAM): src/r/uam.mk $(UAM_PATCH)
	rm -rf $(UAM_DEPS)
	git init -q $(UAM_DEPS)
	git -C $(UAM_DEPS) fetch -q --depth=1 $(UAM_REPO) $(UAM_COMMIT)
	git -C $(UAM_DEPS) checkout -q --detach FETCH_HEAD
ifeq ($(RYUBING),1)
	git -C $(UAM_DEPS) apply $(abspath $(UAM_PATCH))
endif
	echo "option('build_as_library', type: 'boolean', value: false)" > $(UAM_DEPS)/meson_options.txt
	$(UAM_ENV) meson setup $(UAM_DEPS)/build $(UAM_DEPS) --buildtype=release > /dev/null
	+$(UAM_ENV) ninja -C $(UAM_DEPS)/build
	touch $@

# UAM has no -D: a shader's defines (NAME or NAME=VALUE) follow its #version
# line. deko3d's GLSL has no descriptor sets; sdl3-nx binds each resource
# kind from slot 0, which is the binding a shader gives within SDL_GPU's set
# for that kind, so set qualifiers are dropped.
# source, stage (vert, frag or comp), defines, output
define UAM_COMPILE
	{ head -n 1 $1; $(foreach d,$3,printf '#define %s\n' '$(subst =, ,$d)';) tail -n +2 $1; } | \
	    sed -E 's/set *= *[0-9]+ *, *//' > $4.glsl
	$(UAM) -s $2 -o $4 $4.glsl
endef
UAM_STAGE_vertex := vert
UAM_STAGE_fragment := frag
UAM_STAGE_compute := comp
