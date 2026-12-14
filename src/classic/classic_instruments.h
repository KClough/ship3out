#ifndef SHIP_CLASSIC_INSTRUMENTS_H
#define SHIP_CLASSIC_INSTRUMENTS_H

#include "../scene/scene.h"

/* Slots are in glyph submission order, even though the OT draws them backwards.
 * Recompute the advances as well as the UVs: the fonts need not be monospaced. */
static void classic_instrument_digit(const SceneHudDigits *digits, unsigned slot,
                                     const SceneRacePlayer *player, uint32_t *words,
                                     const uint32_t *original)
{
    uint32_t value = digits->value;
    if (player) {
        if (digits->source == SCENE_HUD_SPEED)
            value = player->speed_hundredths;
        else if (digits->source == SCENE_HUD_CHECK_CLOCK)
            value = value > player->clock_advance ? value - player->clock_advance : 0;
        else
            value += player->clock_advance;
    }

    uint8_t codes[SCENE_HUD_DIGIT_LIMIT];
    unsigned count = 0;
    if (digits->format == SCENE_HUD_DECIMAL) {
        uint32_t whole = value / 100;
        if (whole > 99999) whole = 99999;
        if (whole >= 10000) codes[count++] = whole / 10000;
        if (whole >= 1000) codes[count++] = whole / 1000 % 10;
        codes[count++] = whole / 100 % 10;
        codes[count++] = whole / 10 % 10;
        codes[count++] = whole % 10;
        codes[count++] = 11;
    } else if (digits->format != SCENE_HUD_FRACTION) {
        codes[count++] = value / 6000 % 10;
        codes[count++] = 10;
        codes[count++] = value / 1000 % 6;
        codes[count++] = value / 100 % 10;
        if (digits->format == SCENE_HUD_LAP) codes[count++] = 11;
    }
    if (digits->format != SCENE_HUD_TIME) {
        codes[count++] = value / 10 % 10;
        codes[count++] = value % 10;
    }
    if (slot >= count) {
        /* Unused speed carries have zero area and keep the original material. */
        words[1] = words[3] = words[5] = words[7] = 0;
        return;
    }
    int x = digits->x - 1;
    for (unsigned i = 0; i < slot; ++i) x += 2 * digits->glyph[codes[i]][2] + 2;
    const uint8_t *glyph = digits->glyph[codes[slot]];
    for (unsigned k = 0; k < 4; ++k) {
        const unsigned at = 1 + k * 2;
        const uint8_t u = glyph[0] + ((k & 1) ? glyph[2] + 1 : 0);
        const uint8_t v = glyph[1] + ((k & 2) ? digits->height : 0);
        words[at] = (original[at] & 0xffff0000u) | (uint16_t)(x + ((k & 1) ? 2 * glyph[2] + 1 : 0));
        words[at + 1] = (original[at + 1] & 0xffff0000u) | u | (uint32_t)v << 8;
    }
}

static void classic_instruments_patch(const DecodedScene *scene, unsigned v, unsigned kind,
                                      unsigned index, uint32_t *words, const uint32_t *original)
{
    const DecodedView *view = &scene->views[v];
    const bool digit = kind == SCENE_PATCH_DIGIT;
    const size_t i = view->remastered.overlays_first + (digit ? index / SCENE_HUD_DIGIT_LIMIT : index);
    if (i >= view->remastered.overlays_end) return;
    const ROverlay *overlay = &scene->remastered.overlays[i];
    const SceneRacePlayer *player = NULL;
    for (unsigned p = 0; p < SCENE_RACE_PLAYERS; ++p) {
        if (scene->motion.player[p].hud_view == view->view.view + 1) {
            player = &scene->motion.player[p];
            break;
        }
    }
    if (digit) {
        if (overlay->head.type == SCENE_HUD_DIGITS)
            classic_instrument_digit(&overlay->digits, index % SCENE_HUD_DIGIT_LIMIT, player, words, original);
        return;
    }
    const SceneOverlay *draw = &overlay->draw;
    if (!player || overlay->head.type != SCENE_OVERLAY || !(draw->space & SCENE_OVERLAY_GAUGE)) return;
    const unsigned gauge = draw->gauge.index;
    const float level = player->gauges[gauge % SCENE_GAUGES];
    const int fill = level >= 1 ? draw->gauge.width : level > 0 ? (int)(level * draw->gauge.width + 0.5f) : 0;
    const int delta = fill - draw->gauge.original;
    /* Shift the right edge of a fill and both edges of its cap. */
    for (unsigned k = 0; k < 4; ++k) {
        if ((k & 1) || gauge >= SCENE_GAUGES) {
            const unsigned at = 1 + k * 2;
            words[at] = (original[at] & 0xffff0000u) | (uint16_t)((int16_t)original[at] + delta);
        }
    }
}

#endif
