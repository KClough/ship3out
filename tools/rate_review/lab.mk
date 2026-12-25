# Loaded after the desktop Makefile. Neither link wrapper enters a game binary.
ifneq ($(SHIP_LAB),1)
$(error rate-review requires the Lab harness; build via tools/rate_review/capture.py)
endif
REVIEW := $(patsubst %/lab,%,$(BUILD))
LAB := tools/rate_review
HOST_HOOKS := dev_command demo_over demo_pad send r_gpu_draw r_gpu_shot
GAME_HOOKS := fork ship_game_race_controls ship_game_race_integrate ship_game_race_frame \
	ship_game_race_substep ship_player_control ship_damage ship_wall_soft ship_wall_scrape

.PHONY: rate-review
rate-review: $(REVIEW)/ship3out $(REVIEW)/ship3out-machine-g

$(REVIEW):
	mkdir -p $@

$(REVIEW)/ship3out: $(LAB)/host.c $(LAB)/lab.mk $(WINDOW_OBJS) $(WINDOW_G_OBJS) $(GAME_MAIN_LIBS) $(UPDATE_OBJ) | $(REVIEW)
	$(CC) $(WARN) -Iinclude -Isrc $(SDL_CFLAGS) $(CFLAGS) $(LDFLAGS) -pthread -o $@ $< \
		$(foreach hook,$(HOST_HOOKS),-Wl,--wrap=$(hook)) $(filter %.o,$^) $(call GROUP_LIBS,$(filter %.a,$^)) \
		$(SDL_LIBS) $(UPDATE_LIBS) $(ACTIVATION_LIBS) $(DISC_FLAC_LIBS) $(MUSIC_DECODER_LIBS) -lm

$(REVIEW)/ship3out-machine-g: $(LAB)/branch.c $(LAB)/lab.mk $(BUILD)/ship3out-machine-g | $(REVIEW)
	$(CC) $(GAME_GRAPHICS_CFLAGS) $(SDL_CFLAGS) -Ithird_party $(CFLAGS) $(LDFLAGS) -pthread -o $@ $< \
		$(foreach hook,$(GAME_HOOKS),-Wl,--wrap=$(hook)) src/game/machine_main.c $(GAME_MAIN_RASTER) \
		src/game/machine_process.c src/game/game_stack.c src/game/semantic_native.c src/semantic_registry.c \
		$(call GROUP_LIBS,$(GAME_MAIN_LIBS)) $(GAME_MAIN_HOST) $(BUILD)/demo.o $(DISC_IMAGE_OBJS) \
		$(TEST_ASSETS_LINK) $(DISC_FLAC_LIBS) $(MUSIC_DECODER_LIBS) -lm
