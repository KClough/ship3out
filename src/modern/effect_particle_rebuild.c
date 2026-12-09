/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_particle_rebuild(ShipParticleStorage *storage)
{
    storage->free_count = 0;
    for (unsigned i = 0; i < 31; ++i)
        if (storage->records[i].body.active == 0)
            storage->free_indices[storage->free_count++] = i;
}
