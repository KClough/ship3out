/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "circuit_ops.h"

void ship_circuit_load_points(ShipCircuitResources *resources, bool mirror)
{
    /* pack.py drops the fourth word so LZSS writes straight to the rear heap. */
    _Static_assert(sizeof(TrackPoint) == 12, "packed PSX track point");
    Circuit *c = &resources->circuit;
    c->point_count = ship_archive_entry_size() / sizeof(TrackPoint);
    c->points = ship_archive_entry(1);
    if (mirror) ship_circuit_mirror_points(c);
    ship_archive_next();
}
