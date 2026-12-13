#ifndef OBJECT_HEADER_H
#define OBJECT_HEADER_H

#include <psyz/types.h>
#include "variable_records.h"
#include "transform_object.h"

/* Object chunk header: the record list followed by its transform */
typedef struct ObjectHeader {
    VariableRecordList list;
    TransformObject *transform;
    struct ObjectHeader *next;
} ObjectHeader;

typedef struct {
    u8 type;
    u8 render_flags; /* 97%: Wire flags used by the texture/blend decode. */
    u16 page;
    u8 uv[6];
    s16 texture;
    u8 vertex_indices[3];
    u8 code;
} PrimGT3;

typedef union {
    u8 *bytes;
    VariableRecord *rec;
    PrimGT3 *gt3;
} PrimCursor;

#endif
