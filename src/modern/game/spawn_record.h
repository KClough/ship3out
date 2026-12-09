#ifndef SPAWN_RECORD_H
#define SPAWN_RECORD_H

#include <libgte.h>

typedef struct {
    s32 x, y, z;
    u8 active, tint_rgb[3];
    s16 enabled, count, life, owner, duration, initial_duration;
    VECTOR a, b;
    u8 discarded_particle_basis_bytes[0x10]; /* 98%: XYZ basis for an unspawned mode-2 particle; fourth word unresolved. */
    s32 angle, drift, zero, kind, size, random, scale, decay, state;
    s32 unknown_70;
} SpawnRecord;
extern SpawnRecord DAT_801d4758[4];

#endif
