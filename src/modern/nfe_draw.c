/* Retail NFE texture quads, stretched panels, card ratings and box borders.
 * Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "nfe_draw.h"
#include "asset.h"
#include "effects.h"
#include "scene_overlay.h"
#include "ship_abort.h"

static POLY_FT4 *claim(ShipFrontendDraw *state, unsigned *index)
{
    if (state->buffer >= 2) abort();
    while (*index < 512 && state->slots[*index].active) ++*index;
    if (*index == 512) abort();
    state->slots[*index].active = 1;
    POLY_FT4 *packet = &state->slots[*index].polys[state->buffer];
    setPolyFT4(packet);
    return packet;
}

static uint32_t adjusted_rgb(ShipFrontendDraw *state, uint8_t gray, uint32_t origin)
{
    Gte *gte = state->renderer->gte;
    for (unsigned i = 21; i < 24; ++i) gte_write_ctrl(gte, i, 0);
    /* Retail leaves CODE on the stack unwritten. Keep it unavailable, not
     * silently defined by the zero used for native storage. */
    gte_write_rgbc_undefined(gte, gray * 0x010101u, origin);
    gte_write_data(gte, 8, *state->depth);
    gte_execute(gte, 0x4a780010);
    return gte_read_rgb(gte, 22);
}

void ship_frontend_texture(ShipFrontendDraw *state, const QuadTextureResource *texture,
                            int16_t x, int16_t y, uint8_t doubled, uint8_t flags)
{
    unsigned index = 0;
    POLY_FT4 *p = claim(state, &index);
    bool half = flags & 4, unadjusted = flags & 8, mirror = flags & 16;
    flags &= (uint8_t)~28u;
    setSemiTrans(p, flags != 0);
    if (mirror && (int16_t)ship_asset_u16(texture->u_top_right) == 255) {
        p->u0 = texture->u_top_right[0]; p->v0 = texture->v_top_left[0];
        p->u1 = texture->u_top_left[0]; p->v1 = texture->v_top_right[0];
        p->u2 = texture->u_bottom_right[0]; p->v2 = texture->v_bottom_left[0] + 1;
        p->u3 = texture->u_bottom_left[0]; p->v3 = texture->v_bottom_right[0] + 1;
        p->x0 = p->x2 = x + (int16_t)texture->pixel_width * 4 - 1;
        p->x1 = p->x3 = x;
    } else {
        p->u0 = texture->u_top_left[0]; p->v0 = texture->v_top_left[0];
        p->u1 = texture->u_top_right[0] + 1; p->v1 = texture->v_top_right[0];
        p->u2 = texture->u_bottom_left[0]; p->v2 = texture->v_bottom_left[0] + 1;
        p->u3 = texture->u_bottom_right[0] + 1; p->v3 = texture->v_bottom_right[0] + 1;
        p->x0 = p->x2 = x;
        p->x1 = p->x3 = x + (int16_t)texture->pixel_width * (doubled ? 8 : 4);
    }
    p->y0 = p->y1 = y;
    p->y2 = p->y3 = y + texture->pixel_height;
    p->tpage = (((uint16_t)texture->pixel_y & 0x100) >> 4) |
        (((uint16_t)texture->pixel_x & 0x3ff) >> 6) |
        (((uint16_t)texture->pixel_y & 0x200) << 2) | (flags == 2 ? 0x40 : 0);
    uint8_t gray = flags == 2 ? (half ? 32 : 64) : (half ? 64 : 128);
    uint32_t rgb = unadjusted ? gray * 0x010101u : adjusted_rgb(state, gray, 0x800c271c);
    p->r0 = rgb; p->g0 = rgb >> 8; p->b0 = rgb >> 16;
    p->clut = texture->header.component_2_or_clut;
    ship_overlay_link_ft4(state->renderer->ot, p);
}

void ship_frontend_texture_stretch(ShipFrontendDraw *state, const QuadTextureResource *texture,
                                    int16_t x, int16_t y, int16_t height, uint8_t mode)
{
    unsigned index = 0;
    POLY_FT4 *top = claim(state, &index);
    setSemiTrans(top, mode != 0);
    top->x0 = top->x2 = x;
    top->x1 = top->x3 = x + (int16_t)texture->pixel_width * 4;
    top->y0 = top->y1 = y;
    top->y2 = top->y3 = y + texture->pixel_height;
    top->u0 = texture->u_top_left[0]; top->v0 = texture->v_top_left[0];
    top->u1 = texture->u_top_right[0] + 1; top->v1 = texture->v_top_right[0];
    top->u2 = texture->u_bottom_left[0]; top->v2 = texture->v_bottom_left[0] + 1;
    top->u3 = texture->u_bottom_right[0] + 1; top->v3 = texture->v_bottom_right[0] + 1;
    uint16_t page = (((uint16_t)texture->pixel_y & 0x100) >> 4) |
        (((uint16_t)texture->pixel_x & 0x3ff) >> 6) |
        (((uint16_t)texture->pixel_y & 0x200) << 2) | (mode == 2 ? 0x40 : 0);
    uint8_t gray = mode == 2 ? 64 : 128;
    top->tpage = page;
    uint32_t rgb = adjusted_rgb(state, gray, 0x800c5abc);
    top->r0 = rgb; top->g0 = rgb >> 8; top->b0 = rgb >> 16;
    top->clut = texture->header.component_2_or_clut;

    POLY_FT4 *bottom = claim(state, &index);
    setSemiTrans(bottom, mode != 0);
    int16_t stretch = height - texture->pixel_height + 2;
    bottom->x0 = bottom->x2 = x;
    bottom->x1 = bottom->x3 = x + (int16_t)texture->pixel_width * 4;
    bottom->y0 = bottom->y1 = y + texture->pixel_height;
    bottom->y2 = bottom->y3 = stretch + y + texture->pixel_height;
    int32_t middle = ((int16_t)ship_asset_u16(texture->v_bottom_left) -
                      (int16_t)ship_asset_u16(texture->v_top_left)) >> 1;
    bottom->u0 = texture->u_top_left[0]; bottom->v0 = texture->v_top_left[0] + middle;
    bottom->u1 = texture->u_top_right[0] + 1; bottom->v1 = texture->v_top_right[0] + middle;
    bottom->u2 = texture->u_bottom_left[0]; bottom->v2 = texture->v_bottom_left[0] + 1;
    bottom->u3 = texture->u_bottom_right[0] + 1; bottom->v3 = texture->v_bottom_right[0] + 1;
    bottom->tpage = page;
    bottom->clut = texture->header.component_2_or_clut;
    rgb = adjusted_rgb(state, gray, 0x800c5abc);
    bottom->r0 = rgb; bottom->g0 = rgb >> 8; bottom->b0 = rgb >> 16;
    ship_overlay_link_ft4(state->renderer->ot, top);
    ship_overlay_link_ft4(state->renderer->ot, bottom);
}

void ship_frontend_card_rating(ShipFrontendDraw *state, int32_t x, int32_t y, uint32_t mode)
{
    uint16_t ids[2] = {0, 0};
    switch (mode) {
    case 1: ids[0] = 54; break;
    case 2: ids[0] = ids[1] = 54; break;
    case 3: ids[0] = 55; ids[1] = 54; break;
    case 4: ids[0] = ids[1] = 55; break;
    }
    ship_frontend_texture(state, state->textures[53], (int16_t)((uint32_t)x - 4), (int16_t)y, 0, 2);
    if (ids[0]) ship_frontend_texture(state, state->textures[ids[0]], (int16_t)x, (int16_t)y, 0, 2);
    if (ids[1]) ship_frontend_texture(state, state->textures[ids[1]], (int16_t)((uint32_t)x + 8), (int16_t)y, 0, 2);
}

void ship_frontend_box(ShipFrontendDraw *state, int32_t x, int32_t y, int32_t width,
                       int32_t height, int32_t hidden)
{
    if (hidden) return;
    uint32_t right = (uint32_t)x + (uint32_t)width;
    uint32_t bottom = (uint32_t)y + (uint32_t)height;
    int16_t lines[4][2][2] = {
        {{x, y}, {right - 14, y}}, {{x, y}, {x, bottom}},
        {{right, (uint32_t)y + 8}, {right, bottom}},
        {{x, bottom}, {right, bottom}}
    };
    for (unsigned i = 0; i < 4; ++i)
        ship_effect_flat_line(state->renderer, lines[i], 0, (CVECTOR){0, 0, 0, 0}, 0);
    ship_frontend_texture(state, state->textures[46], (int16_t)(right - 14), (int16_t)y, 0, 0);
}
