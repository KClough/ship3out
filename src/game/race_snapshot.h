/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_RACE_SNAPSHOT_H
#define SHIP_RACE_SNAPSHOT_H
#include "race_view.h"
#include "race_fleet.h"
#include "race_notify.h"
#include "race_effect_visit.h"

/* One authored visit. The stable pools, track, camera, grid and trail rings
 * are borrowed until the next visit. Capture only decisions or old values
 * overwritten during this visit. DMA and recorded scenes retain their own
 * output; neither may retain a pointer into this transient snapshot. */
typedef struct {
    ShipWorldView world;
    ShipHudVisit hud;
    ShipFleetVisit fleet;
    ShipTrailVisit trails;
    ShipEffectVisit effects;
    ShipNotifyVisit notify;
    int32_t index;
    int controller;
} ShipRaceSnapshot;

#ifndef SHIP_PSX
/* Synchronous consumer of one borrowed view at a time. Only the retained
 * scene or Classic packet stream can outlive consume(). */
typedef struct ShipRaceOutput {
    const ShipWorldSink *selection;
    void (*begin)(ShipGame *);
    void (*consume)(ShipGame *, const ShipRaceSnapshot *, bool first, const struct ShipRaceOutput *);
    void (*submit)(ShipGame *, int32_t index);
    void (*flip)(ShipGame *);
    bool skip_scene;
} ShipRaceOutput;
#endif

/* Both outputs may be NULL. Director views select their own world later. */
void ship_game_race_update_view(ShipGame *, int32_t index, ShipRaceSnapshot *, const ShipWorldSink *selection);
void ship_game_race_draw_view(ShipGame *, const ShipRaceSnapshot *, bool first, bool skip_scene);

#endif
