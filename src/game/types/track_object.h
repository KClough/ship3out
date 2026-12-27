#ifndef TRACK_OBJECT_H
#define TRACK_OBJECT_H

#include <psyz/types.h>
#include <string.h>
#include "variable_records.h"
#include "view.h"

typedef struct TrackObject {
    VariableRecordList list;
    ViewObject *view;
    struct TrackObject *next;
    s32 x;
    s32 y;
    s32 z;
} TrackObject;

/* Retail track drawing reuses only the first word of the loaded model name. */
static inline u32 ship_track_object_stamp(const TrackObject *object)
{
    u32 stamp;
    const char *name = object->list.name;
#ifdef SHIP_PSX
    /* Packed scenery headers are word-aligned, unlike the name field. */
    name = __builtin_assume_aligned(name, 4);
#endif
    memcpy(&stamp, name, sizeof stamp);
    return stamp;
}

static inline void ship_track_object_set_stamp(TrackObject *object, u32 stamp)
{
    char *name = object->list.name;
#ifdef SHIP_PSX
    name = __builtin_assume_aligned(name, 4);
#endif
    memcpy(name, &stamp, sizeof stamp);
}

extern TrackObject **DAT_801cd984;

#endif
