/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "route_markers.h"
#include "ship_abort.h"

void ship_route_markers_draw(ShipGameRenderer *game, ShipModelQueue *queue, int32_t mode,
                             int32_t count, const RouteMarker markers[3], ObjectHeader nodes[3],
                             const ShipRouteMarkerDraw *draw)
{
    if ((draw->route_option == 0 && draw->game_mode != 8) || draw->game_mode == 7)
        return;
    if (count > 3)
        abort(); /* 800f29e8 builds only markers 0..2 */
    for (int32_t i = 0; i < count; ++i)
        ship_route_marker_draw(game, queue, mode, &markers[i], &nodes[i], draw, (unsigned)i);
}
