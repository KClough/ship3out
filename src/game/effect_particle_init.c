/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
#include "heap.h"
void ship_effect_particle_init(ShipParticleStorage *storage, heap_blk *heap,
                               const QuadTextureResource *const textures[24])
{
    storage->index = 0;
    storage->records = ship_heap_alloc_rear(heap, 32 * sizeof *storage->records);
    storage->records[0].slot_prefix = 0;
    for (unsigned i = 0; i < 31; ++i)
        storage->records[i].body.active = 0;
#ifdef SHIP_NO_DISPLAY
    (void)textures;
#else
    for (unsigned i = 0; i < 24; ++i) {
        POLY_FT4 *packet = &storage->templates[i];
        const QuadTextureResource *texture = textures[i];
        setPolyFT4(packet);
        packet->u0 = texture->u_top_left[0];
        packet->v0 = texture->v_top_left[0];
        packet->u1 = texture->u_top_right[0];
        packet->v1 = texture->v_top_right[0];
        packet->u2 = texture->u_bottom_left[0];
        packet->v2 = texture->v_bottom_left[0];
        packet->u3 = texture->u_bottom_right[0];
        packet->v3 = texture->v_bottom_right[0];
        packet->tpage = getTPage(0, 1, texture->pixel_x, texture->pixel_y);
        packet->clut = (texture->palette_y << 6) | ((texture->palette_x >> 4) & 0x3f);
    }
#endif
}
