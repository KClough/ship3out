#ifndef VARIABLE_RECORDS_H
#define VARIABLE_RECORDS_H

#include <psyz/types.h>

typedef struct {
    s16 component_0_or_depth;
    s16 component_1_or_tpage;
    s16 component_2_or_clut;
} VariableRecordTableEntry;

typedef struct {
    u8 type;
    u8 render_flags; /* 97%: Wire flags tested by the ordinary model blend decode. */
    s16 texture_or_page; /* 98%: Texture index on common textured faces, page on decoded kind 6. */
    u16 clut_or_uv_0; /* 98%: CLUT on common textured faces, first UV pair on kind 6. */
    u16 page_or_uv_1; /* 98%: Page on common textured faces, second UV pair on kind 6. */
    u8 uv_or_texture_bytes[8]; /* 97%: Variant payload: UVs, or texture selector/CLUT in some kinds. */
    u8 vertex_indices[4]; /* Kinds 2, 4 and 8; kind 2 uses only the first three. */
    u8 red;
    u8 green;
    u8 blue;
    u8 color_word_high_byte; /* Not the generated GP0 opcode. */
} VariableRecord;

typedef struct {
    char name[0x10];
    u8 vertex_count;
    u8 unknown_11;
    s16 count;
    s32 xz_radius; /* 98%: Authored horizontal radius in model units, not recomputed from the live mesh. */
    VariableRecordTableEntry *table;
    VariableRecord *records;
} VariableRecordList;

#endif
