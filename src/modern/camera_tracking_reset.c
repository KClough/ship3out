/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "racer_runtime.h"
void ship_camera_tracking_reset(CameraTracking *tracking)
{
    tracking->unknown_30=64;tracking->unknown_38=32;tracking->unknown_34=8;
    for(unsigned i=0;i<3;++i){tracking->velocity_delta[i]=0;tracking->velocity_accumulator[i]=0;
        tracking->lag_offset[i]=0;tracking->previous_velocity[i]=0;}
}
