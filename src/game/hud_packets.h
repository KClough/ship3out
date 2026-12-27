#ifndef SHIP_GAME_HUD_PACKETS_H
#define SHIP_GAME_HUD_PACKETS_H
#include "display.h"
#include "racer.h"
typedef struct {
    s16 flash_rgb[3], amounts[15];
    u8 force_flash;
} ShipHudFlash;
/* Decay the active ship's amount and consume force_flash. The last step
 * still flashes at zero; -1 means there is no flash to emit. */
int32_t ship_hud_flash_advance(ShipHudFlash *flash, unsigned index);

typedef struct {
    ShipDisplay *display;
    const Racer *racers;
    s16 buffer;
    /* Retail 801e9de0/801e9e44 and the points hold one per frame buffer:
     * three, as split-screen's 800ee338(3) makes. */
    DR_MODE flash_modes[3]; TILE flashes[3];
    TILE_1 points[32][3]; s32 point_count;
} ShipHudPackets;
void ship_hud_points_init(ShipHudPackets *hud);
void ship_hud_point(ShipHudPackets *hud,s16 x,s16 y,u8 r,u8 g,u8 b,s32 z,u8 semi);
void ship_hud_flash_emit(ShipHudPackets *hud, const ShipHudFlash *flash, int32_t index);
#endif
