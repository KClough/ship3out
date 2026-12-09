/* Native definitions of the retail globals that main and the ported modules
 * share by name. Retail initialized values come from the data section; the
 * rest start zero, as retail BSS. Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_GAME_STATE_H
#define SHIP_MODERN_GAME_STATE_H
#include "game/player_profile.h"
#include "camera_tracking.h"
#include "code_state.h"
#include "countdown_state.h"
#include "frontend_race.h"
#include "racer_runtime.h"
#include "race_flags.h"
#include "roster_entry.h"
#include "scene.h"

/* Session (80115730) and selection. */
extern CountdownState race_countdown_state; /* Retail: DAT_801d1b3c. */
extern s16 countdown_seconds, countdown_frames, serial_link_phase;
extern s16 race_link_enabled; /* Retail: DAT_80173ac0. */
extern s16 DAT_801d1b24, DAT_801d1b28, serial_link_probe_frames;
/* Retail 80115470 drives SIO1; native only clears these fields at startup. */
extern s16 serial_link_dtr_toggle; /* 801d1b34: alternates DTR in mode 1. */
extern s16 serial_link_rts_toggle; /* 801d1b38: alternates RTS in mode 0. */
extern s32 serial_link_dsr_sample; /* 801d1b08: status bit 7, stored as 0 or 1. */
extern s32 serial_link_cts_sample; /* 801d1b0c: status bit 8, stored as 0 or 2. */
extern s32 serial_link_previous_cts_sample; /* 801d1b50 */
extern s32 serial_link_previous_dsr_sample; /* 801d1b54 */
/* Retail DAT_801d1b78: reset to zero; no known reader. M has no SIO link driver. */
extern s16 serial_link_reset_halfword;
extern s32 menu_state_93c;
extern s16 menu_mode;
extern u8 race_link_mode; /* Retail: DAT_8018f08c. */
extern u8 race_force_class_one; /* Retail: DAT_801973a4, set for tracks 13 and 14. */
extern s32 race_primary_racer_index; /* Retail: DAT_8019be44. */
extern s32 race_split_screen; /* Retail: DAT_8018ae94. */
extern s32 race_secondary_racer_index; /* Retail: DAT_8018ae98. */
extern s32 race_remote_primary_index; /* Retail: DAT_8019be9c. */
extern s32 race_remote_secondary_index; /* Retail: DAT_8019bea0. */
extern s32 race_phase; /* Retail: DAT_80194b90. */
extern s32 race_replay_target_index; /* Retail: DAT_80194b28. */
extern s32 race_roster_ready; /* Retail: DAT_80173340. challenge rules / split-screen gate */
extern RosterEntry *race_roster_entry; /* Retail: DAT_801d1b7c. */
extern CodeState frontend_code_state; /* Retail: DAT_8018ae44. */

/* Racers (801339a4) and their class parameters (80173b00..80173c3b). Retail
 * reserves 16 rows (801910e0..80194b20); race unload 80124954 clears the
 * spare row 15. */
extern Racer race_racers[16]; /* Retail: DAT_801910e0. */
extern u16 race_racer_count; /* Retail: DAT_80198628. */
extern Racer *race_active_racer; /* Retail: DAT_801a5840. */
extern Racer *race_primary_racer; /* Retail: DAT_8018f084. */
extern Racer *race_secondary_racer; /* Retail: DAT_8018f088. */
extern s32 racer_class_index;
extern s32 racer_class_projection_width[SHIP_RACER_CLASS_COUNT]; /* Retail: DAT_80173b04. */
extern s32 racer_class_projection_scale_x[SHIP_RACER_CLASS_COUNT]; /* Retail: DAT_80173b38. */
extern s32 racer_class_camera_left[SHIP_RACER_CLASS_COUNT]; /* Retail: DAT_80173b6c. */
extern s32 racer_class_camera_right[SHIP_RACER_CLASS_COUNT]; /* Retail: DAT_80173ba0. */
extern s32 racer_class_projection_height[SHIP_RACER_CLASS_COUNT]; /* Retail: DAT_80173bd4. */
extern s32 racer_class_projection_scale_y[SHIP_RACER_CLASS_COUNT]; /* Retail: DAT_80173c08. */
extern u8 racer_ship_by_slot[16];
extern Ship *race_ships;

/* Startup resources (80104ac4, 8012482c). */
extern u16 texture_slot_count; /* Retail: DAT_80173ad2. */
extern u16 rescue_droid_texture_base;
extern u8 model_uses_embedded_transform, event_script_flags;
/* 80104aa0's shift/xor state: effects, ambient birds, sound pitch, startup
 * model scatter and the attract course. Race rules and AI use the stateless
 * 80104a1c peeks instead, so no gameplay state depends on it. */
extern u32 cosmetic_random;
#endif
