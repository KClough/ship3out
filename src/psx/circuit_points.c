/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "circuit_ops.h"

void ship_circuit_load_points(ShipCircuitResources *resources, bool mirror)
{
    /* The archive expands directly into the mutable circuit array. */
    Circuit *c = &resources->circuit;
    c->point_count = ship_archive_entry_size() / sizeof(TrackPoint);
    c->points = ship_archive_entry(1);
    if (mirror) ship_circuit_mirror_points(c);
    ship_archive_next();
}
