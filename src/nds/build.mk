# Run from the repository root. Reuse the game's archive rules, not the SDL
# executable targets. Host, DS and replay objects must never be interchanged.
# make nds [SIM=1] or make nds-host
DS_DIR := src/nds
NDS_OUT ?= build/nds
DS_NAME := wip3ds$(if $(filter 1,$(SIM)),-sim)
override BUILD := $(NDS_OUT)/$(if $(filter 1,$(DS_HOST)),host,$(DS_NAME))
DS_FLAGS := -O2 -g -ffunction-sections -fdata-sections -MMD -MP
DS_DEFS := $(EXTRA_CFLAGS) $(EXTRA_DEFS) $(XDEFS) $(EXTRA_DS_DEFS)
DS_DRIVER := $(DS_DIR)/stubs.c
ifeq ($(SIM),1)
DS_DEFS += -DSHIP_NO_DISPLAY -DSHIP_NO_SPU -DDS_SIM
DS_DRIVER += $(DS_DIR)/src-sim/simdrv.c $(NDS_OUT)/sim_record.c
else
DS_DRIVER += $(DS_DIR)/drv.c src/spu.c
ifneq ($(DS_HOST),1)
DS_DRIVER += $(DS_DIR)/dashboard.c
endif
endif

ifeq ($(DS_HOST),1)
DS_DRIVER += $(DS_DIR)/host/host.c $(DS_DIR)/host/heapwrap.c src/log.c
DS_WRAPS := ship_heap_alloc_rear ship_heap_alloc_front ship_heap_free ship_heap_reset
ifneq ($(MWRAP),)
DS_DRIVER += $(DS_DIR)/host/mwrap.c
DS_WRAPS += malloc calloc free
endif
else
export BLOCKSDS ?= /opt/blocksds/core
export WONDERFUL_TOOLCHAIN ?= /opt/wonderful
ARM_NONE_EABI_PATH ?= $(WONDERFUL_TOOLCHAIN)/toolchain/gcc-arm-none-eabi/bin
DS_PREFIX := $(patsubst %/,%,$(ARM_NONE_EABI_PATH))/arm-none-eabi-
CC := $(DS_PREFIX)gcc
AR := $(DS_PREFIX)ar
ifeq ($(DS_DSI),1)
DS_SPECS := $(BLOCKSDS)/sys/crts/dsi_arm9.specs
else
DS_SPECS := $(DS_DIR)/patches/ds_arm9.specs
ifeq ($(DS_DEBUG_RAM),1)
DS_MEMORY := $(DS_DIR)/patches/ds_arm9_8m.mem
else
DS_MEMORY := $(BLOCKSDS)/sys/crts/ds_arm9.mem
endif
endif
DS_ARCH := -mcpu=arm946e-s+nofp -specs=$(DS_SPECS)
ifeq ($(DS_DEBUG_RAM),1)
DS_ARCH += -DSHIP_DS_DEBUG_RAM
endif
DS_FLAGS += $(DS_ARCH) -I$(BLOCKSDS)/libs/libnds/include
# PSY-Z uses int and int32_t interchangeably. Keep the SDK's native long
# typedefs in libnds-facing code, but use int throughout the game and driver.
DS_GAME_ABI := -marm -fsigned-char -fno-short-enums \
	-U__INT32_TYPE__ -U__UINT32_TYPE__ -D__INT32_TYPE__=int -D__UINT32_TYPE__=unsigned\ int
$(BUILD)/game/%.o $(BUILD)/driver/%.o: private override CFLAGS += $(DS_GAME_ABI)
# Size-optimize setup and menu code without slowing down the race kernels.
DS_COLD := game_main game_race game_frontend game_frontend_draw game_frontend_input \
	port_settings pause_menu game_race_menu font_resources record_name time_trial
$(DS_COLD:%=$(BUILD)/game/%.o): private override CFLAGS += -Os -mthumb
DS_DEFS += -DSHIP_DS -DSHIP_DS_PACKED -D_POSIX_MONOTONIC_CLOCK=1
DS_DRIVER += src/psx/scenery.c
# DS3D queues track jobs rather than allocating software polygon pools.
# Leave headroom above the 22-course single and split-screen sweeps.
DS_DEFS := -DSHIP_HEAP_TEMP_OVERRIDE=0xD0000 -DSHIP_HEAP_MAIN_OVERRIDE=0x52000 $(DS_DEFS)
ifneq ($(SIM),1)
DS_DEFS += -DSHIP_DS3D
ifneq ($(DS_DSI),1)
DS_MEMORY += $(DS_DIR)/patches/menu.ld
DS_ARCH += -DSHIP_DS_MENU
DS_DEFS += -DSHIP_DS_MENU
endif
endif
DS_WRAPS := __aeabi_uldivmod __aeabi_ldivmod
ifneq ($(SIM),1)
ifneq ($(filter -DDS_MEMORY_STATS,$(DS_DEFS)),)
DS_WRAPS += malloc calloc realloc memalign ship_heap_alloc_front ship_heap_alloc_rear
endif
endif
ifeq ($(DS_HW_DIV32),1)
DS_WRAPS += __aeabi_idiv __aeabi_idivmod __aeabi_uidiv __aeabi_uidivmod
endif
ifneq ($(filter -DDS3D_TIMING -DDS3D_TIMING=%,$(DS_DEFS)),)
DS_DEFS += -DDS_STATS
endif
ifneq ($(filter -DDS_STATS -DDS_STATS=%,$(DS_DEFS)),)
DS_WRAPS += spu_ds_run ship_sound_update
endif
endif

override CFLAGS := $(DS_FLAGS) $(DS_DEFS)
ASSETS ?= $(if $(XDG_DATA_HOME),$(XDG_DATA_HOME),$(HOME)/.local/share)/ship3out/assets
PSX_ASSETS := $(ASSETS)
include Makefile
.DEFAULT_GOAL := ds-rom
.DELETE_ON_ERROR:
.PHONY: ds-game ds-extra ds-host ds-rom ds-assets ds-force

# Only the desktop music providers require SDL. The driver supplies those
# interfaces, but still needs the game's own game_music and cdda objects.
DS_MAIN := $(BUILD)/game/game-main-ds.a
$(DS_MAIN): $(filter-out $(GAME_MUSIC_OBJS),$(GAME_MAIN_OBJS))
	rm -f $@
	$(AR) rcs $@ $^
DS_LIBS := $(DS_MAIN) $(filter-out $(BUILD)/game/game-main.a,$(GAME_MAIN_LIBS))
DS_OBJS := $(patsubst %.c,$(BUILD)/driver/%.o,$(DS_DRIVER))
DS_WRAP_FLAGS := $(foreach sym,$(DS_WRAPS),-Wl,--wrap=$(sym))

ds-game: $(DS_LIBS)
ds-extra: $(DS_OBJS)
$(BUILD)/driver/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(GAME_GRAPHICS_CFLAGS) -Ithird_party -I$(DS_DIR) $(CFLAGS) -c -o $@ $<

ds-host: $(NDS_OUT)/g2
$(NDS_OUT)/g2: $(DS_OBJS) $(DS_LIBS)
	$(CC) $(LDFLAGS) -no-pie -Wl,--gc-sections $(DS_WRAP_FLAGS) -o $@ $(DS_OBJS) $(call GROUP_LIBS,$(DS_LIBS)) -lm -pthread

DS_ELF := $(NDS_OUT)/$(DS_NAME).elf
DS_ROM := $(NDS_OUT)/$(DS_NAME).nds
DS_PLATFORM := $(patsubst $(DS_DIR)/arm9/%,$(BUILD)/arm9/%.o,$(wildcard $(DS_DIR)/arm9/*.c $(DS_DIR)/arm9/*.s))
$(BUILD)/arm9/%.c.o: $(DS_DIR)/arm9/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -mthumb -Wall -Iinclude -Isrc -I$(DS_DIR) -c -o $@ $<
$(BUILD)/arm9/%.s.o: $(DS_DIR)/arm9/%.s
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -mthumb -x assembler-with-cpp -c -o $@ $<

ifeq ($(DS_DIV_ITCM),1)
DS_PLATFORM += $(BUILD)/divitcm/_divsi3.o $(BUILD)/divitcm/_udivsi3.o
$(BUILD)/divitcm/%.o:
	@mkdir -p $(@D)
	$(AR) p $(shell $(CC) $(DS_ARCH) -mthumb -print-libgcc-file-name) $*.o > $@
	$(DS_PREFIX)objcopy --rename-section .text=.itcm.text.libgcc$* $@
endif

$(DS_ELF): $(DS_PLATFORM) $(DS_OBJS) $(DS_LIBS) $(DS_MEMORY) $(BLOCKSDS)/libs/libnds/lib/libnds9.a
	@mkdir -p $(@D)
	$(CC) $(DS_ARCH) -mthumb $(LDFLAGS) -Wl,-Map,$(@:.elf=.map) $(DS_WRAP_FLAGS) -o $@ \
		$(DS_PLATFORM) $(DS_OBJS) -L$(BLOCKSDS)/libs/libnds/lib \
		-Wl,--start-group $(DS_LIBS) -lnds9 -lm -lc -Wl,--end-group

NITROFSDIR ?= $(BUILD)/nitrofs
ARM7ELF ?= $(BLOCKSDS)/sys/arm7/main_core/arm7_maxmod.elf
GAME_ICON ?= $(BLOCKSDS)/sys/icon.gif
# A directory timestamp alone doesn't track changes to nested asset files.
ds-assets: $(NITROFSDIR)/.nitrofs
$(NITROFSDIR)/.nitrofs: ds-force $(PSX)/tracks.stamp
	python3 $(DS_DIR)/assets.py "$(ASSETS)" "$(NITROFSDIR)" "$(PSX)/tracks"

ds-rom: $(DS_ROM)
$(DS_ROM): $(DS_ELF) $(ARM7ELF) $(GAME_ICON) $(NITROFSDIR)/.nitrofs
ifneq ($(filter -DSHIP_DS_MENU,$(DS_ARCH)),)
	$(DS_PREFIX)objcopy -O binary -j .ds_menu $(DS_ELF) "$(NITROFSDIR)/menu.bin"
else
	rm -f "$(NITROFSDIR)/menu.bin"
endif
	$(BLOCKSDS)/tools/ndstool/ndstool -c $@ -7 $(ARM7ELF) -9 $(DS_ELF) \
		-b $(GAME_ICON) 'Wip3out;Nintendo DS;ship3out' -d "$(NITROFSDIR)"

# Some root archive recipes don't include their .d files. Track those too,
# and invalidate existing objects when changing SDK, flags or profiling mode.
DS_CONFIG := $(BUILD)/ds-config
$(DS_CONFIG): ds-force
	@mkdir -p $(@D)
	@printf '%s\n' '$(subst ','"'"',$(CC) $(CFLAGS) $(DS_GAME_ABI) $(DS_WRAP_FLAGS) $(DS_PLATFORM) $(LDFLAGS))' > $@.tmp
	@if cmp -s $@.tmp $@; then rm $@.tmp; else mv $@.tmp $@; fi
DS_DEPS := $(shell if test -d $(BUILD); then find $(BUILD) -name '*.d'; fi)
-include $(filter-out $(MAKEFILE_LIST),$(DS_DEPS))
$(DS_DEPS:.d=.o) $(DS_OBJS) $(DS_PLATFORM): .EXTRA_PREREQS := $(DS_CONFIG) $(DS_DIR)/build.mk $(DS_SPECS)
ds-game ds-extra ds-host ds-rom: $(DS_CONFIG)

SDROOT ?= sdroot
SDIMAGE ?= $(NDS_OUT)/image.bin
.PHONY: ds-clean ds-dump ds-sdimage ds-dldipatch
ds-clean:
	rm -rf $(BUILD) $(DS_ELF) $(DS_ROM) $(NDS_OUT)/$(DS_NAME).map $(NDS_OUT)/$(DS_NAME).dump

ds-dump: $(DS_ELF)
	$(DS_PREFIX)objdump -h -C -S $< > $(NDS_OUT)/$(DS_NAME).dump

ds-sdimage:
	@mkdir -p $(dir $(SDIMAGE))
	$(BLOCKSDS)/tools/mkfatimg/mkfatimg -t $(SDROOT) $(SDIMAGE)

ds-dldipatch: $(DS_ROM)
	$(BLOCKSDS)/tools/dldipatch/dldipatch patch $(BLOCKSDS)/sys/dldi_r4/r4tf.dldi $<
