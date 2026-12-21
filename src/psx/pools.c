#include "psx.h"

static ShipSpawnView spawns;
static uint8_t weather_offset;

void psx_keep_pools(const ShipSpawnView *projected, uint8_t offset)
{
    ShipGameRace *race = &game.race;
    ShipPoolSample *sample = &race->effects_update.pool_sample;
    static uint16_t active[SHIP_EVENT_CAPACITY];
    sample->active = active;
    weather_offset = offset;
    if (projected->candidates) spawns = *projected;
    else spawns.candidates = spawns.visible = 0;

    /* The scene emits after this pass, but before even the first picture.
     * Only the next three slots per emitter can be overwritten. */
    const ShipEventStorage *events = race->event_records;
    sample->first = events->index + 1;
    sample->count = 3 * race->events.emitters.count;
    for (unsigned n = 0; n < sample->count; ++n) {
        unsigned i = (sample->first + n) & events->mask;
        if (i == events->mask) continue;
        if (events->records[i].active) sample->previous[n] = events->records[i];
        else sample->previous[n].active = 0;
    }
    sample->particles = 0;
    for (unsigned i = 0; i < SCENE_PARTICLE_COUNT; ++i)
        if (race->particles.records[i].body.active) sample->particles |= 1u << i;
}

void psx_draw_pools(void)
{
    ShipGameRace *race = &game.race;
    ShipEffects *effects = &race->visual->effects;
    effects->dither = game.host->display.dither_enabled;
    effects->pool_sample = &race->effects_update.pool_sample;
    /* Reprojection rebases the anchors in place. Always start with the
     * driving eye's pre-advance positions, including culled candidates. */
    if (spawns.candidates) {
        ShipSpawnView view = spawns;
        ship_effect_spawns_reproject(effects->renderer->gte, race->active_camera->object,
                                     effects->camera->object, &view);
        psx_publish_pools(&view, weather_offset);
    } else psx_publish_pools(&spawns, weather_offset);
    effects->pool_sample = NULL;
}
