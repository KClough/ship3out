#include "psx.h"
#include "game_state.h"
#include "gte_native.h"

/* Callback slots, not model pointers, identify flying weapons. Several
 * callbacks may place the same mesh during a single update. */
static struct {
    unsigned kind;
    union {
        ShipModelPose model;
        ShipMarkerSample marker;
        ShipBurstSample burst;
    };
    MATRIX previous;
} weapons[30];
static uint32_t live, last, continuous, birds, droids;
static int flash;

void psx_begin_motion(void)
{
    last = live;
    live = continuous = birds = droids = 0;
}

void psx_keep_weapon(unsigned slot, const ShipWeaponSample *sample)
{
    if (sample->kind == SHIP_WEAPON_NONE) return;
    const uint32_t bit = 1u << slot;
    switch (sample->kind) {
    case SHIP_WEAPON_DRAIN:
        weapons[slot].marker = sample->marker;
        break;
    case SHIP_WEAPON_BURST:
        weapons[slot].burst = sample->burst;
        break;
    default: {
        const ShipModelPose *now = &sample->model.pose;
        ShipModelPose *old = &weapons[slot].model;
        if ((last & bit) && weapons[slot].kind == sample->kind && old->node == now->node) {
            bool near = true;
            for (unsigned a = 0; a < 3; ++a)
                if ((uint32_t)now->local.t[a] - (uint32_t)old->local.t[a] + 8192 >= 16384) near = false;
            if (near) {
                continuous |= bit;
                weapons[slot].previous = old->local;
            }
        }
        *old = *now;
        break;
    }
    }
    live |= bit;
    weapons[slot].kind = sample->kind;
}

void psx_keep_birds(unsigned projected)
{
    birds = projected;
}

void psx_keep_droid(unsigned racer)
{
    droids |= 1u << racer;
}

void psx_keep_flash(int index)
{
    flash = index;
}

/* Observation (including offscreen retirement and wing phase) has
 * already happened. Only the point LOD stores camera-relative pixels. */
static void draw_birds(ShipGameRenderer *render, ShipRaceVisual *visual)
{
    const ShipBirds *flock = &game.race.birds;
    ShipBirdSamples samples;
    samples.projected = birds;
    const ViewObject *eye = visual->eye->object;
    Gte *gte = render->renderer->gte;
    for (int i = 0; i < flock->count; ++i) {
        const BirdEntry *bird = &flock->entries[i];
        if (!(birds & (1u << i)) || bird->depth_class != 1) continue;
        ship_gte_vector(gte, 0, bird->x + eye->x, bird->y + eye->y, bird->z + eye->z);
        gte_execute(gte, SHIP_GTE_RTPS);
        samples.point[i].xy = gte_read_data(gte, 14);
        samples.point[i].depth = gte_read_data(gte, 19);
        if (!samples.point[i].depth) samples.projected &= ~(1u << i);
    }
    ship_bird_emit(flock, &samples, &visual->hud_packets, render, &visual->model_queue);
}

void psx_draw_objects(unsigned weight)
{
    ShipRaceVisual *visual = game.race.visual;
    ShipGameRenderer *render = &game.host->game_renderer;
    ShipModelQueue *queue = &visual->model_queue;
    if (birds) draw_birds(render, visual);
    ship_output_render(&visual->outputs, &visual->effects, visual->eye);
    for (unsigned i = 0, mask = droids; mask; mask >>= 1, ++i)
        if (mask & 1) ship_model_queue_push(render, queue, race_racers[i].droid_model, 0, 0, 0);
    for (unsigned i = 0, mask = live; mask; mask >>= 1, ++i) {
        if (!(mask & 1)) continue;
        if (weapons[i].kind == SHIP_WEAPON_DRAIN) {
            ShipMarkerSample marker = weapons[i].marker;
            psx_offset_marker(&marker);
            ship_effect_marker(&visual->effects, &marker);
        } else if (weapons[i].kind == SHIP_WEAPON_BURST) {
            const ShipWeaponView view = {.effects = &visual->effects, .billboards = &game.race.billboards,
                                         .entries = game.random_entries};
            ship_effect_burst_billboards(&view, &weapons[i].burst);
        } else {
            ShipModelPose pose = weapons[i].model;
            if (weight && (continuous & (1u << i))) {
                const MATRIX *old = &weapons[i].previous;
                for (unsigned a = 0; a < 3; ++a) {
                    pose.local.t[a] = psx_blend(old->t[a], pose.local.t[a], weight);
                    for (unsigned b = 0; b < 3; ++b)
                        pose.local.m[a][b] = psx_blend(old->m[a][b], pose.local.m[a][b], weight);
                }
            }
            ship_model_queue_pose(render, queue, &pose, 0, 0);
        }
    }
    ship_hud_flash_emit(&visual->hud_packets, &game.hud_flash, flash);
}
