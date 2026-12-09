#ifndef CALLBACK_H
#define CALLBACK_H

#include <psyz/types.h>

typedef struct ShipWeapons ShipWeapons;

typedef struct CallbackRecord {
    s16 active;
    s16 floor_distance_or_wave_steps; /* 97%: Missile distance to the floor face or wave rise steps. */
    u8 kind_data[2]; /* 90%: Byte 0 is kind-specific; byte 1 is unresolved. */
    s16 scene_slot;
    struct Section *section;
    s32 dir[4]; /* 97%: XYZ projectile direction; fourth word is unresolved. */
    s32 vel_x;
    s32 vel_y;
    s32 vel_z;
    u8 velocity_pad[4]; /* 97%: Retained fourth word of the velocity slot. */
    s32 x;
    s32 y;
    s32 z;
    s32 pos_pad;
    s32 launch_heading[3];
    s16 angle_x;
    s16 angle_y;
    s16 angle_z;
    u8 target_ship;
    u8 ship_index;
    u8 kind;
    /* Typed native hooks over the dispatch context (weapon_dispatch.h). */
    void (*callback)(struct CallbackRecord *, const ShipWeapons *);
    void (*notify)(struct CallbackRecord *, const ShipWeapons *);
} CallbackRecord;

#endif
