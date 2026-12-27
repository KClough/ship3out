/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "circuit_ops.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>

void ship_circuit_load_points(ShipCircuitResources *resources,bool mirror)
{
#if defined(SHIP_PSX) || defined(SHIP_DS_PACKED)
    /* The archive expands directly into the mutable circuit array. */
    Circuit *c = &resources->circuit;
    c->point_count = ship_archive_entry_size() / sizeof(TrackPoint);
    c->points = ship_archive_entry(1);
    if (mirror) ship_circuit_mirror_points(c);
    ship_archive_next();
#else
 const u8 *wire=ship_archive_entry(0);u32 count=ship_archive_entry_size()/16;
 Circuit *c=&resources->circuit;c->point_count=count;
 if(count>UINT32_MAX/sizeof(*c->points))abort();
 c->points=ship_heap_alloc_rear(ship_temp_heap,count*sizeof(*c->points));if(!c->points)abort();
 for(u32 i=0;i<count;++i)c->points[i]=(TrackPoint){(s32)ship_asset_u32(wire+i*16),(s32)ship_asset_u32(wire+i*16+4),(s32)ship_asset_u32(wire+i*16+8)};
 if(mirror)ship_circuit_mirror_points(c);
 ship_archive_next();
#endif
}
