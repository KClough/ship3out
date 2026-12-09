#ifndef RACER_H
#define RACER_H

#include <libgte.h>
#include "view.h"
#include <libgpu.h>
#include "racer_feedback.h"
#include "recording.h"
#include "droid_state.h"

/* Reset flag at +68 in each 72-byte entry; blocks have a leading word. */
typedef struct {
    VECTOR direction; /* retained trail direction */
    VECTOR axis_b, axis_a, center;
    u8 color[3], color_code; /* 99%: CODE byte from depth cueing, not an RGB channel. */
    u8 flag;
    u8 flag_tail_pad[3]; /* 97%: Retained bytes after the reset entry's active flag. */
} RacerResetEntry;

typedef struct {
    s32 value;
    RacerResetEntry entries[7];
} RacerResetBlock;

typedef struct {
    s32 glow_box_clock;
    s32 glow_brightness;
    s16 glow_box_x;
    s16 glow_box_y;
    s16 glow_box_width;
    s16 glow_box_height;
} RacerTrailState;

extern RacerTrailState DAT_801e5688[];

/* Per-racer trail counter at +00; the second word is a colour/shade flag. */
typedef struct {
    s32 fade_amount;
    s32 fade_to_black;
} RacerTrailPair;

extern RacerTrailPair DAT_801e577c[];

typedef struct Racer {
    u8 control_type; /* 99%: Zero for player-type racers, including remote or replay slots. */
    u8 ship_index;
    u8 local_view_slot;
    u8 participant_enabled; /* 99%: Clear for the excluded pair when participant mode is not 2. */
    u8 player_ordinal; /* 95%: Ordinal assigned to player-type entrants, in reverse entrant order. */
    u32 visibility_override;
    u32 flags_0c;
    u32 pressed_control_flags;
    u32 previous_control_flags;
    u8 control_kind;
    u8 target_19;
    u8 target_1a;
    u8 pitch_axis;
    u32 recording_suppressed_actions;
    u8 pad_sample[0xa];
    u16 held_pad_buttons;
    u16 previous_pad_buttons;
    u16 pressed_pad_buttons;
    u16 held_pad_kind;
    s16 missing_pad_timer;
    ShipRacerFeedback feedback;
    RacerResetBlock *engine_trail_bank;
    RacerResetBlock *wingtip_trail_0;
    RacerResetBlock *wingtip_trail_1;
    u8 destroyed;
    u8 place;
    s32 unknown_d4;             /* 0xd4 */
    u8 unknown_dc;              /* 0xdc */
    s32 unknown_e0;             /* 0xe0 */
    DRAWENV *drawenv_page_0;
    DRAWENV *drawenv_page_1;
    s32 geom_offset_x;             /* 0xec */
    s32 geom_offset_y;             /* 0xf0 */
    s32 unknown_f4;             /* 0xf4 */
    s32 rival_arrow_frame;             /* 0xf8 */
    s32 rival_arrow_target_frame;             /* 0xfc */
    s32 rival_arrow_step_ticks;            /* 0x100 */
    s32 unknown_104;            /* 0x104 */
    s32 route_icon_running;            /* 0x108 */
    s32 route_icon_closing;            /* 0x10c */
    s32 route_icon_substep;            /* 0x110 */
    u32 route_icon_phase;            /* 0x114 */
    Recording recording;
    Recording remote;
    ShipDroid droid;
    void *droid_model;
    s16 checkpoint_time_remaining;
    s16 checkpoint_bonus_last_laps[3];
    u32 f34c;
    u8 lap_best_marks[8];          /* 0x350 */
    s32 lap_mark_flash_timer;            /* 0x358 */
    s32 final_lap_flash_timer;            /* 0x35c */
    s32 camera_sink;            /* 0x360 */
    s16 replay_camera_timer;
    ViewCamera *camera; /* 0x368 */
    ViewObject *camera_transform; /* 0x36c */
    s16 camera_left;            /* 0x370 */
    s16 camera_right;            /* 0x372 */
    s16 unknown_374;            /* 0x374 */
    s16 unknown_376;            /* 0x376 */
    s16 unknown_378;            /* 0x378 */
    s16 unknown_37a;            /* 0x37a */
    s16 lap_banner_timer;
    s32 target[3];              /* 0x384: point the ship is steered to */
    u8 target_pad_bytes[4]; /* 92%: Fourth word after rescue target XYZ. */
    Section *target_section; /* 0x394 */
    s32 pickup_blink_timer;
    void (*f39c)(ViewCamera *, struct Racer *);
    void (*saved_f39c)(ViewCamera *, struct Racer *);
} Racer;

/* Racer seen without its word alignment: the original stores the 0x370
 * halfword as two bytes while the neighbouring 0x372 store stays aligned,
 * and writes the target section pointer and the 0x50 reset block with
 * swl/swr. */
typedef struct __attribute__((packed)) {
    u8 prefix_before_wingtip_trail[0x50]; /* 99%: Packed Racer bytes before the first wingtip trail pointer. */
    RacerResetBlock *wingtip_trail_0; /* 0x50 */
    u8 body_before_camera_bounds[0x31c]; /* 99%: Packed Racer bytes between the wingtip trail and camera bounds. */
    s16 camera_left;
    s16 camera_right;
    u8 body_before_target_section[0x20]; /* 99%: Packed Racer bytes between camera bounds and target section. */
    Section *target_section; /* 0x394 */
    u8 pickup_blink_and_camera_handlers[0xc];
} RacerView;

extern Racer race_racers[];

#endif
