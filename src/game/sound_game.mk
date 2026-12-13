# Native game rules that end in sound playback.
# Checked by check-sound-voices against the retail instructions.
SOUND_GAME_UNITS := challenge_checkpoint pause_request kill_zones droid_update pickup_sound weapon_mine_hit target_acquire missile_lock_on pickup_pads gate_hazard_update racer_damage weapon_projectile shield_update pickup11_status pickup5_status mine_update track_wave missile_update targeted_missile shield_launch pickup11_launch pickup5_launch mine_launch track_wave_launch projectile_launch drain_launch drain_update missile_aim missile_launch missile_launch_minus missile_launch_plus targeted_missile_launch gate_hazard_launch pickup_install pickup_fire pickup_cancel pickup_trigger pickup_discard surface_contact wall_hit wall_scrape wall_contact wall_collision section_projection physics_step player_control ai_control ship_collision start_control ship_update output_list
SOUND_GAME_SRCS := $(addprefix src/game/,$(addsuffix .c,$(SOUND_GAME_UNITS)))
SOUND_GAME_OBJS := $(addprefix $(BUILD)/game/sound-game/,$(addsuffix .o,$(SOUND_GAME_UNITS)))
SOUND_GAME_HEADERS := src/game/race_rules.h src/game/rescue_droid.h src/game/droid_state.h src/game/output_list.h src/game/types/output_list_entry.h src/game/sound_game.h src/game/racer_effects.h src/game/ship_neighbor.h src/game/ship_control.h src/game/ship_geometry.h src/game/gate_hazard.h src/game/racer_damage.h src/game/weapon_projectile.h src/game/weapon_mine.h src/game/track_wave.h src/game/weapon_missile.h src/game/weapon_dispatch.h src/game/weapon_drain.h src/game/record_models.h src/game/pickup_install.h src/game/surface_contact.h src/game/wall_response.h src/game/ship_physics.h src/game/player_control.h src/game/ai_control.h src/game/ship_collision.h src/game/start_control.h src/game/ship_update.h src/game/camera_simulation.h $(SPU_STATE_HEADERS)
# The units' helpers outside $(GAME_SANITIZE_SRCS), which the sanitizer build
# also compiles (the status launchers install the racer clone draws).
SOUND_GAME_HELPERS := src/game/effect_debris_burst.c src/game/racer_effect_bit.c src/game/effect_debris_spawn.c src/game/model_light_pulse.c src/game/view_toggle.c

$(SOUND_GAME_OBJS): $(BUILD)/game/sound-game/%.o: src/game/%.c $(SOUND_GAME_HEADERS) src/game/sound_game.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/game/sound-game.a: $(SOUND_GAME_OBJS)
	rm -f $@
	$(AR) rcs $@ $^

$(BUILD)/game/check-sound-voices: $(BUILD)/game/sound-game.a $(BUILD)/game/camera.a $(GAME_TEST_LIBS) $(SOUND_GAME_HEADERS)
$(BUILD)/game/check-sound-voices-sanitize: $(SOUND_GAME_SRCS) $(SOUND_GAME_HELPERS) $(GAME_SANITIZE_SRCS) $(SOUND_GAME_HEADERS)

all: $(BUILD)/game/sound-game.a
-include $(SOUND_GAME_OBJS:.o=.d)
