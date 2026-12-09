/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_NFE_DRAW_H
#define SHIP_MODERN_NFE_DRAW_H
#include "renderer.h"
#include "quad_texture.h"

typedef struct {
    uint8_t active;
    POLY_FT4 polys[2];
} ShipFrontendTextureSlot;

typedef struct {
    ShipRenderer *renderer;
    ShipFrontendTextureSlot *slots; /* 512 caller-owned slots. */
    const QuadTextureResource *const *textures;
    const uint16_t *depth;
    unsigned buffer;
} ShipFrontendDraw;

/* 800c271c / 800c5abc. Only RGB is defined in the retail local colour;
 * M stores CODE zero and guards any later full-word GTE read. */
void ship_frontend_texture(ShipFrontendDraw *, const QuadTextureResource *, int16_t x,
                            int16_t y, uint8_t doubled, uint8_t flags);
void ship_frontend_texture_stretch(ShipFrontendDraw *, const QuadTextureResource *, int16_t x,
                                    int16_t y, int16_t height, uint8_t mode);
/* 800c2e0c / 800c3b7c. The texture table supplies entries 53..55 and 46. */
void ship_frontend_card_rating(ShipFrontendDraw *, int32_t x, int32_t y, uint32_t mode);
void ship_frontend_box(ShipFrontendDraw *, int32_t x, int32_t y, int32_t width,
                       int32_t height, int32_t hidden);
#endif
