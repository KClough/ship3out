/* Native: Classic's frozen display for a checkpoint or renderer switch. */
#include "frame.h"
#include "scene_submit.h"
#include "wipe/gpu.h"

bool ship_frame_redraw(uint32_t serial, int origin[2])
{
    bool skipped;
    const ShipClassicPicture *picture = ship_scene_picture(serial, origin, &skipped);
    if (!picture) return false;
    if (!skipped) return true;
    if (!picture->count) return false;
    gpu_aside_begin();
    size_t at = 0;
    for (unsigned i = 0; i < picture->skies; i++) {
        const ShipClassicSky *sky = &picture->sky[i];
        gpu_gp0_list(picture->words + at, (int)(sky->at - at));
        ship_sky_redraw(sky);
        at = sky->at;
    }
    gpu_gp0_list(picture->words + at, (int)(picture->count - at));
    gpu_aside_end();
    ship_scene_drawn(serial);
    return true;
}
