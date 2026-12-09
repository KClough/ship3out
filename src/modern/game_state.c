/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_state.h"

CountdownState race_countdown_state;
s16 countdown_seconds, countdown_frames, race_link_enabled, serial_link_phase;
s16 DAT_801d1b24, DAT_801d1b28, serial_link_probe_frames, serial_link_reset_halfword;
s16 serial_link_dtr_toggle, serial_link_rts_toggle;
s32 serial_link_dsr_sample, serial_link_cts_sample;
s32 serial_link_previous_cts_sample, serial_link_previous_dsr_sample;
s32 menu_state_93c;
s16 menu_mode;
u8 race_link_mode, race_force_class_one;
s32 race_primary_racer_index, race_secondary_racer_index, race_remote_primary_index, race_remote_secondary_index;
s32 race_phase, race_split_screen, race_replay_target_index;
s32 race_roster_ready;
RosterEntry *race_roster_entry;
CodeState frontend_code_state;

PlayerProfile player_profile;
RaceFlags race_cheat_flags;
_Static_assert(sizeof race_cheat_flags == 0x8018ae44 - 0x8018ae34, "Cheat flags end at the code state");

Racer race_racers[16];
u16 race_racer_count;
Racer *race_primary_racer, *race_secondary_racer, *race_active_racer;
s32 racer_class_index;
/* The extra row keeps class 6's horizontal split, with 4/3 vertical magnification. */
s32 racer_class_projection_width[SHIP_RACER_CLASS_COUNT] = {320, 320, 427, 374, 320, 640, 480, 320, 160, 240, 320, 213, 266, 480};
s32 racer_class_projection_scale_x[SHIP_RACER_CLASS_COUNT] = {512, 512, 512, 512, 512, 512, 512, 256, 256, 256, 256, 256, 256, 512};
s32 racer_class_camera_left[SHIP_RACER_CLASS_COUNT] = {0, -104, 0, -45, -313, 0, -104, 156, 0, 104, 104, 0, 62, -104};
s32 racer_class_camera_right[SHIP_RACER_CLASS_COUNT] = {160, 56, 160, 115, -152, 160, 56, 316, 160, 264, 264, 160, 222, 56};
s32 racer_class_projection_height[SHIP_RACER_CLASS_COUNT] = {256, 192, 256, 224, 128, 256, 192, 512, 256, 384, 284, 256, 320, 144};
s32 racer_class_projection_scale_y[SHIP_RACER_CLASS_COUNT] = {256, 256, 256, 256, 128, 128, 128, 256, 256, 256, 256, 256, 256, 128};
CameraTracking race_camera_tracking;
u8 racer_ship_by_slot[16] = {0, 3, 4, 5, 6, 7, 8, 2, 1, 11, 10, 9, 12, 13, 14, 0}; /* 801734bc: 16 grid slots */
Ship *race_ships;

u16 texture_slot_count, rescue_droid_texture_base;
u8 model_uses_embedded_transform = 1, event_script_flags;
u32 cosmetic_random = 0x12345678;
