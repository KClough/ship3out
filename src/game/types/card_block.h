#ifndef CARD_BLOCK_H
#define CARD_BLOCK_H

#include <psyz/types.h>

/* One memory-card block in the NFE save list (DAT_801d1d48[port][15]):
 * port bank stride 0x528. name is the card file name; its last three
 * characters are the save's hex code. */
typedef struct {
    u8 code[8];
    u8 code_end;
    u8 unknown_09;
    u8 type;
    char name[32];
    char text[32];
    u8 flag;
    u8 uv[8];
    u16 clut_x;
    u16 clut_y;
} CardBlock;

#endif
