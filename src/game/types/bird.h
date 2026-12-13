#ifndef BIRD_H
#define BIRD_H

#include <psyz/types.h>
#include "track.h"

typedef struct {
    u8 species;
    u8 bird_id;
    u8 active;
    u8 shown;
    u8 update_offscreen;
    u8 placement_mode;
    u8 movement_kind;
    u8 movement_kind_pad; /* 98%: Untouched byte before group_id. */
    s16 group_id;
    u8 deactivate_out_of_range;
    u8 deactivation_pad; /* 98%: Untouched byte before depth_class. */
    s16 depth_class;
    u8 depth_class_pad[2]; /* 98%: Untouched bytes before the depth cutoffs. */
    s32 near_depth;
    s32 far_depth;
    Section *section;
    TrackFace *face;
    s32 x;
    s32 y;
    s32 z;
    u8 position_pad[4];
    s32 velocity_x;
    s32 velocity_y;
    s32 velocity_z;
    u8 velocity_pad[4]; /* 98%: Untouched fourth word of the velocity storage. */
    s32 steering_x;
    s32 steering_y;
    s32 steering_z;
    u8 steering_pad[4]; /* 98%: Untouched fourth word of the steering storage. */
    s32 home_x;
    s32 home_y;
    s32 home_z;
    u8 home_pad[4]; /* 98%: Untouched fourth word of the home-position storage. */
    s32 landing_offset_x;
    s32 landing_offset_y; /* 95%: Written with X/Z; landing uses target_y directly. */
    s32 landing_offset_z;
    u8 landing_offset_pad[4]; /* 98%: Untouched fourth word of the landing-offset storage. */
    s32 wander_offset_x;
    s32 wander_offset_y;
    s32 wander_offset_z;
    u8 wander_offset_pad[4]; /* 98%: Untouched fourth word of the wander-offset storage. */
    s32 heading_x; /* flock heading: steer/drift write it on a leader or circling bird; followers read their leader's */
    s32 heading_y;
    s32 heading_z;
    u8 heading_pad[4]; /* 98%: Untouched fourth word of the heading storage. */
    s32 target_x;
    s32 target_y;
    s32 target_z;
    u8 target_pad[4]; /* 98%: Untouched fourth word of the target-position storage. */
    s16 flight_speed_scale;
    s16 orbit_phase_or_timer;
    s16 wander_phase;
    s16 angle_x;
    s16 angle_y;
    s16 angle_z;
    s16 yaw_error;
    s16 pitch_error;
    s16 roll_rate;
    u8 level_pitch;
    u8 level_roll;
    u8 point_red;
    u8 point_green;
    u8 point_blue;
    u8 point_color_pad; /* 98%: Untouched byte after the distant point RGB. */
    s32 unknown_b8;
    u8 *state;
    void *retail_frame_callback;
    void *retail_regroup_callback;
    void *wing_frames;
} BirdEntry;

extern BirdEntry *DAT_8018811c;

typedef struct {
    u8 disabled;
    u8 count;
    u8 mode;
    u8 section_pad; /* 90%: Retail layout byte before the section pointer. */
    Section *section;
    u8 selector;
    u8 selector_pad[3]; /* 90%: Retail tail bytes after the selector. */
} BirdSetup;

extern BirdSetup DAT_801879e4[];

#endif
