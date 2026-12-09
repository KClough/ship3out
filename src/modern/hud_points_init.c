/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "hud_packets.h"
void ship_hud_points_init(ShipHudPackets *hud)
{
    for(unsigned i=0;i<32;++i)for(unsigned j=0;j<3;++j)SetTile1(&hud->points[i][j]);
    hud->point_count=0;
}
