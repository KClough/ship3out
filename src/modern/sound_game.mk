# Native game rules that end in sound playback.
# Checked by check-sound-voices against the retail instructions.
SOUND_GAME_UNITS := challenge_checkpoint pause_request kill_zones droid_update pickup_sound weapon_mine_hit target_acquire missile_lock_on pickup_pads gate_hazard_update racer_damage weapon_projectile shield_update pickup11_status pickup5_status mine_update track_wave missile_update targeted_missile shield_launch pickup11_launch pickup5_launch mine_launch track_wave_launch projectile_launch drain_launch drain_update missile_aim missile_launch missile_launch_minus missile_launch_plus targeted_missile_launch gate_hazard_launch pickup_install pickup_fire pickup_cancel pickup_trigger pickup_discard surface_contact wall_hit wall_scrape wall_contact wall_collision section_projection physics_step player_control ai_control ship_collision start_control ship_update output_list
SOUND_GAME_SRCS := $(addprefix src/modern/,$(addsuffix .c,$(SOUND_GAME_UNITS)))
SOUND_GAME_OBJS := $(addprefix $(BUILD)/modern/sound-game/,$(addsuffix .o,$(SOUND_GAME_UNITS)))
SOUND_GAME_HEADERS := src/modern/race_rules.h src/modern/rescue_droid.h src/modern/droid_state.h src/modern/output_list.h src/modern/game/output_list_entry.h src/modern/sound_game.h src/modern/racer_effects.h src/modern/ship_neighbor.h src/modern/ship_control.h src/modern/ship_geometry.h src/modern/gate_hazard.h src/modern/racer_damage.h src/modern/weapon_projectile.h src/modern/weapon_mine.h src/modern/track_wave.h src/modern/weapon_missile.h src/modern/weapon_dispatch.h src/modern/weapon_drain.h src/modern/record_models.h src/modern/pickup_install.h src/modern/surface_contact.h src/modern/wall_response.h src/modern/ship_physics.h src/modern/player_control.h src/modern/ai_control.h src/modern/ship_collision.h src/modern/start_control.h src/modern/ship_update.h src/modern/camera_simulation.h $(SPU_STATE_HEADERS)
# The units' helpers outside $(GAME_SANITIZE_SRCS), which the sanitizer build
# also compiles (the status launchers install the racer clone draws).
SOUND_GAME_HELPERS := src/modern/effect_debris_burst.c src/modern/racer_effect_bit.c src/modern/effect_debris_spawn.c src/modern/model_light_pulse.c src/modern/view_toggle.c

$(SOUND_GAME_OBJS): $(BUILD)/modern/sound-game/%.o: src/modern/%.c $(SOUND_GAME_HEADERS) src/modern/sound_game.mk Makefile
	mkdir -p $(dir $@)
	$(CC) $(SPU_VOICE_CFLAGS) $(CFLAGS) -MMD -MP -c -o $@ $<

$(BUILD)/modern/sound-game.a: $(SOUND_GAME_OBJS)
	rm -f $@
	$(AR) rcs $@ $^

$(BUILD)/modern/check-sound-voices: $(BUILD)/modern/sound-game.a $(BUILD)/modern/camera.a $(GAME_TEST_LIBS) $(SOUND_GAME_HEADERS)
$(BUILD)/modern/check-sound-voices-sanitize: $(SOUND_GAME_SRCS) $(SOUND_GAME_HELPERS) $(GAME_SANITIZE_SRCS) $(SOUND_GAME_HEADERS)

all: $(BUILD)/modern/sound-game.a
-include $(SOUND_GAME_OBJS:.o=.d)
