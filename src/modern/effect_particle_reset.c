/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "effects.h"

void ship_effect_particle_reset(ShipParticleStorage *storage)
{
    for (unsigned i = 0; i < 31; ++i)
        storage->records[i].body.active = 0;
}
