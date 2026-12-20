#ifndef SHIP_PSX_H
#define SHIP_PSX_H

#include "game_main.h"

/* Fixed-address services and the console's one game instance. */
extern ShipGame game;
long ChangeClearRCnt(long counter, long clear);
bool psx_load_banks(ShipGame *game);
void psx_music_init(ShipGame *game);

extern uint32_t psx_tick_ms;
extern const bool psx_fixed;
extern const bool psx_interpolate;
void psx_publish_pad(ShipGame *source);
void psx_sample_world(ShipGame *source, int index);
void psx_reset_samples(void);
void psx_present_sample(void);

enum {
    PSX_PLAYER = 1, PSX_OPPONENTS = 2, PSX_SHADOWS = 4,
    PSX_EXHAUST = 8, PSX_TRAILS = 16,
    PSX_ALL = PSX_PLAYER | PSX_OPPONENTS | PSX_SHADOWS | PSX_EXHAUST | PSX_TRAILS,
};
extern volatile unsigned psx_layers;
extern unsigned psx_deferred;
extern bool psx_drawing_motion, psx_endpoint;
extern const Ship *psx_render_ships;
const RacerResetBlock *psx_sample_trail(const RacerResetBlock *block, bool head_only);
void psx_begin_motion(void);
void psx_capture_parts(unsigned index, ShipModelQueue *queue, int first);
void psx_capture_hull(unsigned index, const ObjectHeader *node, const uint8_t *color, bool lit);
void psx_capture_trails(int32_t fade, uint32_t road_seed);
void psx_draw_motion(ViewCamera *view, unsigned phase, bool endpoint);
void psx_finish_sample(void);

#endif
