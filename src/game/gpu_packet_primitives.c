/* Retail PsyQ primitives have a packed 32-bit tag (length in byte 3),
 * then RGB and opcode (code in byte 7). The PSY-Z header under __psyz
 * deliberately uses a wider two-word OT tag, so its setPoly/setlen macros
 * must not write directly into the original guest packets. These writers
 * touch exactly the bytes modified by the retail entry points. */
#include "gpu_packet_primitives.h"
#include <stdint.h>

static void packet_set_code(void *packet,uint8_t length,uint8_t opcode)
{
    uint8_t *p=(uint8_t *)packet;
    p[3]=length;
    p[7]=opcode;
}

static void packet_set_flag(void *packet,int enabled,uint8_t flag)
{
    uint8_t *p=(uint8_t *)packet;
    p[7]=enabled ? (uint8_t)(p[7]|flag) : (uint8_t)(p[7]&~flag);
}

void ship_gpu_poly_f4(POLY_F4 *packet) { packet_set_code(packet,5,0x28); }
void ship_gpu_poly_ft3(POLY_FT3 *packet) { packet_set_code(packet,7,0x24); }
void ship_gpu_poly_ft4(POLY_FT4 *packet) { packet_set_code(packet,9,0x2c); }
void ship_gpu_poly_g3(POLY_G3 *packet) { packet_set_code(packet,6,0x30); }
void ship_gpu_poly_g4(POLY_G4 *packet) { packet_set_code(packet,8,0x38); }
void ship_gpu_tile(TILE *packet) { packet_set_code(packet,3,0x60); }
void ship_gpu_semitrans(void *packet,int enabled) { packet_set_flag(packet,enabled,0x02); }
void ship_gpu_shadetex(void *packet,int enabled) { packet_set_flag(packet,enabled,0x01); }

void ship_gpu_draw_stp(DR_STP *packet,int enabled)
{
    uint8_t *p=(uint8_t *)packet;
    p[3]=2;
    p[4]=(uint8_t)(enabled!=0);
    p[5]=0; p[6]=0; p[7]=0xe6;
    p[8]=0; p[9]=0; p[10]=0; p[11]=0;
}
