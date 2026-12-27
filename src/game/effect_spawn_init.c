/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
void ship_effect_spawn_init(ShipSpawnEffects *state, const QuadTextureResource *const textures[3])
{
#ifdef SHIP_NO_DISPLAY
    (void)textures;
#endif
    for (unsigned slot = 0; slot < 4; ++slot) {
        SpawnRecord *record = &state->records[slot];
        record->x = record->y = record->z = 0;
        record->active = 0;
        record->tint_rgb[0] = record->tint_rgb[1] = record->tint_rgb[2] = 255;
        record->enabled = 0;
        record->owner = -1;
        record->count = 1;
        record->life = 0;
#ifndef SHIP_NO_DISPLAY
        for (unsigned buffer = 0; buffer < 3; ++buffer)
            for (unsigned bank = 0; bank < 3; ++bank) {
                POLY_FT4 *packet = &state->packets[bank][slot][buffer];
                const QuadTextureResource *texture = textures[bank];
                setPolyFT4(packet);
                setSemiTrans(packet, 1);
                if (!bank) {
                    packet->r0 = packet->g0 = packet->b0 = 128;
                    setXY4(packet, 128, 64, 192, 64, 128, 128, 192, 128);
                }
                packet->u0 = texture->u_top_left[0];
                packet->v0 = texture->v_top_left[0];
                packet->u1 = texture->u_top_right[0];
                packet->v1 = texture->v_top_right[0];
                packet->u2 = texture->u_bottom_left[0];
                packet->v2 = texture->v_bottom_left[0];
                packet->u3 = texture->u_bottom_right[0];
                packet->v3 = texture->v_bottom_right[0];
                packet->tpage = getTPage(0, 1, texture->pixel_x, texture->pixel_y);
            }
#endif
    }
}
