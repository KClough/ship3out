#ifndef PARTICLE_POOL_H
#define PARTICLE_POOL_H

#include <psyz/types.h>

typedef struct {
    u32 data0;
    u32 data1;
    u32 data2;
    u32 position_pad; /* 97%: Untouched word after position XYZ. */
    u16 velocity_x;
    u16 velocity_y;
    u16 velocity_z;
    u16 velocity_pad; /* 97%: Untouched halfword after velocity XYZ. */
    u16 acceleration_x;
    u16 acceleration_y;
    u16 acceleration_z;
    u32 src_word;
    struct Section *section;
    u32 progress;
    u32 progress_rate;
    u32 kind;
    u8 id;
    u8 kind_pad_0; /* 97%: Untouched byte after the particle kind. */
    u8 kind_pad_1; /* 97%: Untouched byte after the particle kind. */
    u8 kind_pad_2; /* 97%: Untouched byte after the particle kind. */
    u32 stack_arg0;
    u32 stack_arg1;
    u8 active;
    u8 active_pad_0; /* 97%: Untouched byte after the active flag. */
    u8 active_pad_1; /* 97%: Untouched byte after the active flag. */
    u8 active_pad_2; /* 97%: Untouched byte after the active flag. */
    u32 rotation;
    u32 spin; /* 98%: Spawner's spin argument; no native motion reader found. */
    u32 tail_pad_0; /* 97%: Untouched word in the record tail. */
    u32 tail_pad_1; /* 97%: Untouched word in the record tail. */
    u32 tail_pad_2; /* 97%: Untouched word in the record tail. */
} ParticleRecord;

typedef struct {
    u32 slot_prefix; /* 97%: Only slot zero is initialized as a pool header. */
    ParticleRecord body;
} ParticlePoolRecord;

extern u32 DAT_801762bc[];
extern u32 DAT_801e2178[];
extern ParticlePoolRecord *DAT_801e1b20;

#endif
