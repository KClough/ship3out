#ifndef ROSTER_ENTRY_H
#define ROSTER_ENTRY_H

#include <psyz/types.h>

typedef struct {
    s32 startup_tag;
    u8 track_id;
    u8 boot_random_roll;
    u8 speed_class;
    u8 saved_race_phase;
    u8 music_selection;
    u8 saved_music_selection;
    u8 mono_audio;
    s16 race_menu_state;
    u8 p1_twist_center_offset;
    s8 p2_twist_center_offset;
    u8 p1_twist_endpoint;
    u8 p2_twist_endpoint;
    u8 p1_twist_dead_zone;
    u8 p2_twist_dead_zone;
    s16 music_volume;
    s16 sfx_volume;
    /* Retained in the memory-card settings image; no gameplay consumer. */
    s16 card_word_0c;
    s16 card_word_0e;
    u8 card_entry_04;
    u8 weapons_enabled;
    u8 card_entry_06;
    u8 camera_preset;
    s16 display_offset_x;
    s16 display_offset_y;
    char local_p1_name[9];
    char local_p2_name[9];
    char remote_p1_name[9];
    char remote_p2_name[9];
    u8 split_vertical;
    u8 widescreen;
    u8 ship_class_pool[4];
    u8 entrant_count;
    u8 configured_grid_size;
    u8 checkpoints_enabled;
    u8 p1_rumble_enabled;
    u8 p2_rumble_enabled;
    s8 track_group;
} RosterEntry;

#endif