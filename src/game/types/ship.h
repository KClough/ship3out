#ifndef SHIP_H
#define SHIP_H

#include <libgte.h>
#include "track.h"

typedef struct {
    SVECTOR origin;
    SVECTOR bounds[2];
    u8 trail_center_bytes[0x10]; /* 96%: First three words are the transformed trail center; last word unresolved. */
    s32 dir[3];
    u8 dir_pad[4];
    s32 lateral_x;
    s32 lateral_y;
    s32 lateral_z;
    u8 lateral_axis_pad[4]; /* 99%: Fourth lateral word; forwarded but ignored by the retail glow corner builder. */
    s32 up_axis[3];
    u8 up_axis_pad[4]; /* 99%: Fourth up-axis word; forwarded but ignored by the retail glow corner builder. */
    VECTOR pos;
    VECTOR vel;
    s32 acc[3];
    s32 unknown_84;
    s32 thrust[3];
    u8 unknown_94[0x44];
    void (*handler)();
    Section *section;
    Section *last_section;
    u32 flags;
    u32 hud_warning_draw_count;
    u32 flags_ec;
    s32 race_progress;
    s32 camera_distance_sq;
    s32 lap_times[5];
    s32 completed_lap_time;
    s32 timer;
    s32 race_time;
    s32 phase0;
    s16 grid_slot;
    s16 angle[3];
    s16 rate[3];
    s16 yaw_bias;
    s16 mass;
    s16 left_airbrake;
    s16 right_airbrake;
    u16 speed;
    s16 thrust_scalar;
    s16 base_max_thrust;
    s16 ship_class;
    s16 skip_ground_angles; /* 99%: Nonzero skips the grounded angular corrections. */
    s16 steering_response;
    s16 yaw_rate_limit;
    s16 base_drag_divisor;
    s16 ground_response_divisor;
    u8 track_lateral_offset_bytes[2];
    s16 update_displacement;
    u16 speed_add;
    u16 speed_cap;
    s16 boost;
    s16 previous_lap_position;
    s16 unknown_150;
    s16 autopilot_time_left;
    s16 ai_jump_timer; /* 99%: AI countdown reloaded on approaching a jump. */
    s16 unknown_156;
    s16 lap_slot;
    u8 ship_index;
    u8 view_mask;
    u8 unknown_15c;
    u8 cls;
    u8 grid_participant;
    u8 pickup;
    u8 last_rolled_pickup;
    u8 pickup_trigger_down_held;
    s8 target[2];
    s8 unknown_164;
    s8 lap_number;
    u8 backward_crossing_debt;
    u8 active;
    s8 hover_force_coefficient;
    u8 unknown_169[3];
} Ship;

/* Ship's dir triple and the +0x34 word after it, read as one VECTOR. */
typedef struct {
    u8 ship_prefix[0x28];
    VECTOR dir;
} ShipDirection;

void FUN_800e4c74(Ship *ships, s16 index, s16 *out_lateral, s16 *out_longitudinal);

#endif
