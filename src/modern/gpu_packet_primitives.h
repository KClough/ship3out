/* Fixed-layout retail GPU packet initializers, using the maintained PSY-Z
 * implementations of the original psyq/libgpu.h macros. */
#ifndef SHIP_MODERN_GPU_PACKET_PRIMITIVES_H
#define SHIP_MODERN_GPU_PACKET_PRIMITIVES_H
#include <libgpu.h>

void ship_gpu_poly_f4(POLY_F4 *packet);
void ship_gpu_poly_ft3(POLY_FT3 *packet);
void ship_gpu_poly_ft4(POLY_FT4 *packet);
void ship_gpu_poly_g3(POLY_G3 *packet);
void ship_gpu_poly_g4(POLY_G4 *packet);
void ship_gpu_tile(TILE *packet);
void ship_gpu_semitrans(void *packet,int enabled);
void ship_gpu_shadetex(void *packet,int enabled);
void ship_gpu_draw_stp(DR_STP *packet,int enabled);
#endif
