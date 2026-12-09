/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "game_scalars.h"

void ship_cd_frame_location(uint32_t frame, int32_t frame_time, CdlLOC *location)
{
    frame += (uint32_t)frame_time;
    location->track = 1;
    location->minute = (uint8_t)(frame / 45000u * 16u + frame / 4500u % 10u);
    location->second = (uint8_t)(frame % 4500u / 750u * 16u + frame % 4500u / 75u % 10u);
    location->sector = (uint8_t)(frame % 75u / 10u * 16u + frame % 75u % 10u);
}
