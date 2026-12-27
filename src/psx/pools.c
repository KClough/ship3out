#include "psx.h"

static ShipSpawnView spawns;
static uint8_t weather_offset;

void psx_keep_pools(const ShipSpawnView *projected, uint8_t offset)
{
    weather_offset = offset;
    if (projected->candidates) spawns = *projected;
    else spawns.candidates = spawns.visible = 0;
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
