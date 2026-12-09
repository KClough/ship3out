#ifndef SPEED_CLASS_H
#define SPEED_CLASS_H

#include <psyz/types.h>

typedef struct {
    u8 grip[4];
    u8 cap[4];
    u8 pickup_enabled[2][4][8]; /* [kind][class][pickup slot] */
    u16 route;
    u8 backward_warning_route_bytes[2]; /* 95%: Little-endian route used by the warning icon when looking back. */
    s16 sky_center_y; /* 95%: Center height assigned to the sky grid. */
    s16 sky_edge_drop; /* 95%: Vertical drop at the sky grid edge. */
    s16 sky_row_spacing; /* 95%: Vertical spacing of the sky grid rows. */
    s16 grid_azimuth_offset; /* 95%: Azimuth offset applied to the grid. */
    u16 start_section_route; /* 95%: Route index used to locate the start section. */
    u8 lap_origin_route_bytes[2]; /* 99%: Little-endian route index used as the lap-distance origin. */
    s16 route_icon_sense; /* 95%: Compared with track mirroring to choose the warning icon sense. */
    u8 camera_routes_enabled; /* 99%: Enables loading of circuit camera-route settings. */
    u8 grid_primitive_variant; /* 95%: Selects the texture-strip pattern in grid primitive setup. */
} SpeedClass;

extern SpeedClass race_speed_class; /* Retail: DAT_801d7450. */

#endif
