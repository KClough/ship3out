#ifndef SHIP_GAME_HUD_RESOURCES_H
#define SHIP_GAME_HUD_RESOURCES_H
#include "texture_store.h"
#include <libgpu.h>
#include "hud_blink.h"

typedef struct {
    POLY_FT4 pickup_narrow_quads[3]; /* Retail: DAT_801ce19c. */
    POLY_FT4 rival_arrow_quads[3], route_icon_quads[3]; /* Retail: DAT_801ce994, DAT_801cd9ac. */
} ShipHudQuads;

typedef struct {
    QuadTextureResource *pickup_and_rival_textures[6]; /* Retail: DAT_801ce954. */
    QuadTextureResource *frame_textures[6]; /* Retail: DAT_801cea20. */
    QuadTextureResource *split_frame_textures[3]; /* Retail: DAT_801cda44. */
    QuadTextureResource *full_energy_textures[3]; /* Retail: DAT_801ce944. */
    QuadTextureResource *full_bar_textures[2]; /* Retail: DAT_801cea0c. */
    QuadTextureResource *full_thrust_textures[2]; /* Retail: DAT_801cda3c. */
    QuadTextureResource *compact_bar_textures[2]; /* Retail: DAT_801ce194. */
    QuadTextureResource *compact_thrust_textures[1]; /* Retail: DAT_801ce950. */
    QuadTextureResource *compact_energy_textures[3]; /* Retail: DAT_801cea14. */
    QuadTextureResource *lap_time_marker_textures[3]; /* Retail: DAT_801cea3c. */
    QuadTextureResource *pickup_icon_textures[14]; /* Retail: DAT_801cda50. */
    QuadTextureResource *direction_icon_textures[5]; /* Retail: DAT_801ce96c. */
    QuadTextureResource *split_border_texture; /* Retail: DAT_801cea38. */
    s16 compact_hud_icon_texture_base; /* Retail: DAT_801cda2c. */
    s16 full_hud_icon_texture_base; /* Retail: DAT_801cda28. */
    ShipHudQuads *quads;
    HudBlink route_icon_blinks[15]; /* Retail: DAT_801ce890. */
    HudBlink energy_icon_blinks[15]; /* Retail: DAT_801ce818. */
    s32 standing_flash_timers[15]; /* Retail: DAT_801ce908. */
} ShipHudResources;

/* Original embedded banks, in 80104ce4 call order:
 * 80042650, 800427d8, 80042a34, 800423bc, 80042bd8, 80042354,
 * 80042434, 80042494, 800424d8, 800425c8, 80042c34, 80043768,
 * 800463c8, 800421d0. These are asset identities, not mapped addresses. */
void ship_hud_decode(ShipTextureStore *store, ShipTextureBatch *batch,
                     const void *const banks[14], ShipHudResources *hud);
void ship_hud_load(ShipTextureStore *store, ShipTextureBatch *batch,
                   const void *const banks[14], ShipHudResources *hud);
#endif
