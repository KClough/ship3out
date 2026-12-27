/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "effects.h"
#include "scene_overlay.h"
void ship_effect_lock_on(ShipRenderer *renderer, const Ship *ship, ShipLockOn *state,
                         const QuadTextureResource *texture, int32_t mode, bool suppressed,
                         const ShipLockOnOverlay overlays[2])
{
    if (ship->pickup != 7 || mode == 2 || suppressed)
        return;
    for (unsigned slot = 0; slot < 2; ++slot) {
        int32_t weight = state->weight[slot];
        if ((ship->flags & 0x40) && state->visible[slot] == 1 && ship->target[slot] != -1 &&
            weight < 13 && !state->blocked[slot]) {
            POLY_FT4 *packet = (void *)renderer->packets;
            renderer->packets += sizeof *packet;
            setPolyFT4(packet);
            setSemiTrans(packet, 1);
            const VECTOR *v = state->vertices[slot];
            setXY4(packet, v[0].vx, v[0].vy, v[3].vx, v[3].vy, v[1].vx, v[1].vy, v[2].vx, v[2].vy);
            packet->u0 = texture->u_top_left[0];
            packet->v0 = texture->v_top_left[0];
            packet->u1 = texture->u_top_right[0];
            packet->v1 = texture->v_top_right[0];
            packet->u2 = texture->u_bottom_left[0];
            packet->v2 = texture->v_bottom_left[0];
            packet->u3 = texture->u_bottom_right[0];
            packet->v3 = texture->v_bottom_right[0];
            packet->r0 = packet->g0 = packet->b0 = (int32_t)((uint32_t)(12 - weight) << 6) / 12;
            packet->clut = texture->header.component_2_or_clut;
            packet->tpage =
                getTPage(texture->header.component_0_or_depth, 1, texture->pixel_x, texture->pixel_y);
            ship_renderer_link(renderer->ot, packet);
            if (ship_scene_on && overlays && overlays[slot].view.screen) {
                const ShipLockOnOverlay *overlay = &overlays[slot];
                static const uint8_t order[4] = {0, 3, 1, 2};
                SceneOverlay draw = { .corners = 4,
                    .anchor = {overlay->anchor[0], overlay->anchor[1], overlay->anchor[2]} };
                for (unsigned k = 0; k < 4; k++)
                    for (unsigned a = 0; a < 2; a++) draw.xy[k][a] = overlay->xy[order[k]][a];
                ship_overlay_ft4_material(&draw, packet);
                if (ship_scene_classic_live) draw.target_ship = ship->target[slot]+1;
                ship_scene_overlay(&draw, &overlay->view);
                if (ship_scene_classic_live)
                    ship_scene_classic_patch(packet, SCENE_PATCH_ANCHOR, ship_scene_overlay_count()-1);
            }
        }
        state->phase[slot] += 128 - (int32_t)((uint32_t)weight * 255) / 12;
        if (weight >= 2)
            state->weight[slot] = weight - 1;
    }
}
