#ifndef CAMERA_TRACKING_H
#define CAMERA_TRACKING_H

#include <psyz/types.h>

typedef struct {
    s32 velocity_delta[3];
    u8 velocity_delta_pad[4]; /* 85%: Retained word after the XYZ velocity delta. */
    s32 velocity_accumulator[3];
    u8 velocity_accumulator_pad[4]; /* 85%: Retained word after the XYZ accumulator. */
    s32 lag_offset[3];
    u8 lag_offset_pad[4]; /* 85%: Retained word after the XYZ lag offset. */
    s32 unknown_30;
    s32 unknown_34;
    s32 unknown_38;
    s32 previous_velocity[3];
} CameraTracking;

extern CameraTracking race_camera_tracking; /* Retail: DAT_8017ed38. */

#endif
