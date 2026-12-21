#ifdef SHIP_PSX
#include "psx.h"
#include "game_state.h"
#include "screen_overlay.h"

static struct {
    ShipHudWidgets widgets;
    ShipHudPlan plan;
    ShipHudReadout views[2];
    unsigned slot;
    int ship, phase, previous_phase;
    bool visible, pair;
    int dim, fade, previous_fade;
} hud;

void psx_reset_hud(void)
{
    hud.ship = -1;
    hud.fade = -1;
}

/* These deltas are bounded by one update. Round to the nearest displayed
 * unit so the clock doesn't systematically lose a hundredth. */
static int mix(int old, int now, int weight)
{
    const int32_t delta = ((uint32_t)old - (uint32_t)now) * weight + 2048;
    return (int32_t)((uint32_t)now + (delta >> 12));
}

void psx_keep_overlay(int dim, int fade)
{
    hud.dim = dim;
    hud.previous_fade = hud.fade;
    hud.fade = fade;
}

void psx_draw_overlay(unsigned weight)
{
    ShipGameHost *host = game.host;
    /* Retail dim is a switch: every positive level selects the same
     * half-blend. Fade is subtractive, including the last step to clear. */
    ship_screen_dim(&host->renderer, hud.dim, host->display.dither_bits);
    int fade = hud.fade;
    if (weight && hud.previous_fade >= 0)
        fade = mix(hud.previous_fade, fade < 0 ? 0 : fade, weight);
    ship_screen_fade(&host->renderer, &(ShipScreenOverlay){.value = fade}, fade, host->display.dither_bits);
}

void psx_prepare_hud(int index)
{
    ShipHudFrame frame;
    ShipHudWidgets *widgets = &hud.widgets;
    hud.visible = ship_game_race_hud_update(&game, index, widgets, &frame, &hud.plan) && !game.race_menu.hide_hud;
    const Racer *racer = &race_racers[index];
    const int ship = hud.visible && hud.plan.racing ? racer->ship_index : -1;
    hud.pair = ship >= 0 && ship == hud.ship;
    hud.ship = ship;
    if (ship >= 0) {
        hud.slot ^= 1;
        hud.previous_phase = hud.phase;
        hud.phase = widgets->phase;
        ship_hud_sample(&hud.views[hud.slot], widgets, &frame, race_ships, race_racers, racer);
    }
}

void psx_draw_hud(unsigned weight)
{
    if (!hud.visible) return;
    ShipHudWidgets *widgets = &hud.widgets;
    ShipHudReadout sample;
    const ShipHudReadout *view = &hud.views[hud.slot];
    if (hud.pair) {
        widgets->phase = mix(hud.previous_phase, hud.phase, weight);
        if (weight) {
            const ShipHudReadout *old = &hud.views[hud.slot ^ 1];
            sample = *view;
            sample.race_time = mix(old->race_time, view->race_time, weight);
            const unsigned lap = view->lap ? view->lap - 1 : 0;
            if (lap < 5) sample.lap_times[lap] = mix(old->lap_times[lap], view->lap_times[lap], weight);
            /* A checkpoint bonus is an award, not elapsed time. */
            if (old->position.checkpoint > view->position.checkpoint)
                sample.position.checkpoint = mix(old->position.checkpoint, view->position.checkpoint, weight);
            sample.displacement = mix(old->displacement, view->displacement, weight);
            sample.thrust = mix(old->thrust, view->thrust, weight);
            sample.energy = mix(old->energy, view->energy, weight);
            sample.fraction = mix(old->fraction, view->fraction, weight);
            view = &sample;
        }
    }

    ShipGameHost *host = game.host;
    ShipRaceVisual *visual = game.race.visual;
    ShipExtendedTextRenderer *extended = &host->fonts.renderer;
    /* The demo tag shares the bank with menus and controller text. The
     * regular HUD glyphs instead follow this picture's packet cursor. */
    extended->base.head = host->renderer.ot;
    extended->base.next = host->text_packets + visual->text_index;
    static ShipTextRenderer text;
    text = extended->base;
    text.next = (POLY_FT4 *)host->renderer.packets;
    widgets->renderer = &host->renderer;
    widgets->text = &text;
    widgets->textures = (const QuadTextureResource *const *)game.texture_table;
    widgets->layout = &ship_hud_retail_layout;
    widgets->dither = host->display.dither_bits;
    widgets->buffer = host->frame.index;
    widgets->font_override = game.session.quit;
    ship_hud_emit(widgets, extended, (const uint8_t *const *)game.language.strings, view, &hud.plan);
    visual->text_index = (uint32_t)(extended->base.next - host->text_packets);
}
#endif
