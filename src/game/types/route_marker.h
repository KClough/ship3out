#ifndef ROUTE_MARKER_H
#define ROUTE_MARKER_H

#include <libgte.h>
#include "track.h"

typedef struct {
    MATRIX transform;
    TrackFace *face;
    Section *section;
    TrackVector edge_midpoint;
    s32 edge_midpoint_pad; /* 89%: Retained word after the edge midpoint XYZ. */
    TrackVector next_midpoint;
    s32 next_midpoint_pad; /* 89%: Retained word after the next midpoint XYZ. */
    s16 state;
    s16 width;
} RouteMarker;

extern RouteMarker DAT_801d736c[];

#endif
