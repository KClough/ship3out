#ifndef SHIP_MODERN_RACER_RUNTIME_H
#define SHIP_MODERN_RACER_RUNTIME_H
#include "display.h"
#include "game_renderer.h"
#include "racer.h"
#include "ship.h"
#include "input_state.h"
#include "camera_tracking.h"
#include "hud_packets.h"
typedef struct {
    s32 d,b38,b6c,ba0,bd4,c08;
} ShipRacerClass;
typedef struct {
    void (*camera)(ViewCamera *,Racer *);
    void (*player)(Ship *,s32,s32,ControlState *);
    void (*ai)(Ship *,s32);
} ShipRacerCallbacks;
typedef struct {
    Racer *racers; size_t capacity; u16 count;
    Ship *ships; ShipDisplay *display; ShipGameRenderer *game; ShipHudPackets *hud;
    ShipRacerClass parameters; ShipRacerCallbacks callbacks;
    CameraTracking *tracking;
    s32 primary,secondary,excluded[2],viewport_mode,race_mode;
    u8 participant_mode;
    const u8 *entrant_slots; u8 entrant_count;
    Racer *selected,*active,*extra;
} ShipRacerRuntime;
/* 801339a4: narrows count to u16, allocates a camera plus two full transforms
 * per row, zeroes the primary row's 0x3000-byte remote recording, then calls
 * the actual native reset. Other remote owners survive. Arena owns storage;
 * allocation failure aborts, as retail would fault when using the result. */
void ship_racers_allocate(ShipRacerRuntime *runtime, int32_t count);
/* 80134330: restart one backed racer, with the camera/player/AI identities
 * supplied by the caller (retail 800e8e14/80119d50/800e5088). They differ
 * from full-field reset's camera and start-control identities. */
void ship_racer_restart(ShipRacerRuntime *runtime, int32_t index,
                        const ShipRacerCallbacks *callbacks);
void ship_racers_init(ShipRacerRuntime *runtime);
void ship_racers_reset(ShipRacerRuntime *runtime);
void ship_racer_projection(ShipGameRenderer *game,const ShipRacerClass *parameters);
void ship_camera_tracking_reset(CameraTracking *tracking);
ViewCamera *ship_camera_start(ViewCamera *camera,Section *section);
#endif
