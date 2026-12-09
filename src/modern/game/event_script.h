#ifndef EVENT_SCRIPT_H
#define EVENT_SCRIPT_H

#include <libgte.h>

typedef struct EventScript {
    u8 flags;
    u8 flags_pad[3]; /* 99%: Retail word-alignment bytes after flags. */
    void *obj;
    MATRIX matrix[2];
    MATRIX base;
    s32 unknown_70;
    s16 active[6];
    s16 pos[6];
    u8 counter[6];
    u8 counter_pad[2]; /* 99%: Retail word-alignment bytes after the six counters. */
    s32 last[6];
    u8 pending[6];
    u8 pending_pad[2]; /* 99%: Retail word-alignment bytes after the six pending flags. */
    const u8 *stream[6];
} EventScript;

/* One frame's script and the byte value reported by FUN_800e55c4. */
typedef struct {
    EventScript *script;
    u8 value;
} ScriptValue;

#endif
