#ifndef BACKDROP_H
#define BACKDROP_H

#include <libgte.h>

/* Particle point: world position, per-frame velocity and remaining life. */
typedef struct {
    s32 x;
    s32 y;
    s32 z;
    s32 position_pad; /* 99%: Untouched fourth word of the sprite position storage. */
    s16 vx;
    s16 vy;
    s16 vz;
    u8 life;
    u8 life_pad; /* 99%: Untouched byte after sprite life. */
} BackdropSprite;

/* Particle segment: spawn line, current endpoints, velocity, end flags and
   life. `variant` selects the group's spawn position. */
typedef struct {
    VECTOR start;
    VECTOR end;
    VECTOR p0;
    VECTOR p1;
    s32 vx;
    s32 vy;
    s32 vz;
    s32 velocity_pad; /* 99%: Untouched fourth word of the velocity storage. */
    s32 flag_50;
    s32 flag_54;
    s32 life;
    s32 fade;
    s32 variant;
} BackdropObject;

/* Per-group origin, four spawn positions and their spawn spreads. */
typedef struct {
    VECTOR origin;
    VECTOR position[4];
    VECTOR delta[4];
} BackdropGroup;

typedef struct {
    s32 sprite_count;
    s32 tile_count;
    s32 dot_bank_stride;
    s32 object_count;
    s32 poly_count;
    s32 group_count;
    s32 unknown_18;
    BackdropSprite *sprites[4];
    BackdropObject *objects[4];
    BackdropGroup groups[4];
    u8 flags[4];
} BackdropState;

#endif
