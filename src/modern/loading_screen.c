/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "loading_screen.h"
#include "scene_record.h"
#include <assert.h>

static ShipLoadingScreen *loading_screen;

ShipLoadingScreen *ship_loading_bind(ShipLoadingScreen *screen)
{
    ShipLoadingScreen *previous = loading_screen;
    loading_screen = screen;
    return previous;
}

static void loading_draw(ShipLoadingScreen *screen, bool suffix)
{
    ShipFramePresentation *presentation = screen->presentation;
    ShipFrame *frame = presentation->frame;
    ship_frame_claim(frame);
    if (ship_scene_on) ship_scene_ui();
    screen->text->next = (void *)frame->renderer->packets;
    screen->text->head = frame->renderer->ot;
    int32_t x = ship_text_string(screen->text, screen->label, 28, 48, 15,
                                 screen->link_mode, screen->font_override);
    /* Retail's immutable data_8016e820_15 format is exactly "_". There are
     * no substitutions; pass its character directly instead of copying it
     * through the original 64-byte sprintf local. */
    if (suffix)
        ship_text_string(screen->text, (const uint8_t *)"_", x + 29, 48, 15,
                         screen->link_mode, screen->font_override);
    frame->renderer->packets = (void *)screen->text->next;
    ship_frame_color(frame, 0x6b, 0x63, 0x5a);
    ship_frame_draw(presentation, -1);
    ship_frame_present(presentation, &screen->resources->loading);
}

void ship_loading_finish_pair(ShipLoadingScreen *screen)
{
    assert(screen && !screen->active);
    if (!screen->resources->loading || screen->resources->phase <= 0 ||
        screen->resources->phase > 24) return;
    screen->active = 1;
    loading_draw(screen, true);
    /* Mark the submitted suffix so a field during teardown cannot draw it twice. */
    screen->resources->phase = 25;
    screen->active = 0;
}

void ship_loading_screen(void)
{
    ShipLoadingScreen *screen = loading_screen;
    assert(screen);
    if (screen->active) {
        return;
    }
    screen->active = 1;
    /* Keep these separate reads: sound completion during presentation may
     * change the live phase before retail tests the second drawing branch. */
    if (screen->resources->phase == 0) loading_draw(screen, false);
    if (screen->resources->phase == 24) loading_draw(screen, true);
    if (screen->resources->phase == 48) screen->resources->phase = 0;
    else screen->resources->phase = (int16_t)((uint16_t)screen->resources->phase + 1u);
    const CountdownState *countdown = screen->presentation->countdown;
    ship_sound_update(screen->presentation->sound, ship_countdown(countdown->halt, countdown->countdown_phase));
    screen->active = 0;
}
