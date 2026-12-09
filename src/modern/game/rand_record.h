#ifndef RAND_RECORD_H
#define RAND_RECORD_H

#include <psyz/types.h>

typedef struct {
    s32 value;
    u8  mode;
    s8  untouched;
    s16 seed;
    s16 a;
    s16 b;
    s16 c;
} RandRecord;

typedef struct {
    s16 x;
    s16 y;
    s16 z;
    s16 size;
} RandomEntry;

s32 FUN_80104aa0(void);

#endif
