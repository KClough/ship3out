#ifndef SHIP_PSX_H
#define SHIP_PSX_H

#include "game_main.h"

/* Fixed-address services and the console's one game instance. */
extern ShipGame game;
long ChangeClearRCnt(long counter, long clear);
#ifdef SHIP_PSX_2MB
enum { PSX_BOOT_CODE = 0x4000 };
#else
enum { PSX_BOOT_CODE = 0x3000 };
#endif
enum { PSX_BOOT_BANKS = 0x3a000 };
typedef enum { PSX_LOGO, PSX_SAMPLES, PSX_BANKS } PsxStartupStage;
void psx_load_startup(ShipGame *game, PsxStartupStage stage);
void psx_music_init(ShipGame *game);
extern bool psx_racing;
void psx_cold_init(void);
void psx_pause(void);
void psx_results(void);
void psx_restart(int32_t mode, int32_t clock);

extern uint32_t psx_tick_ms;
extern const bool psx_fixed;
extern const bool psx_interpolate;
void psx_publish_pad(ShipGame *source);
void psx_sample_world(ShipGame *source, int index, ShipWorldView *world, bool running);
void psx_begin_samples(void);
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
/* Weight of the previous pose: Q12 for scanline sampling, sixths for
 * the original fixed cadence. Neither path divides per component. */
static inline int32_t psx_blend(int32_t old, int32_t now, int phase)
{
#ifdef SHIP_PSX_DYNAMIC
    /* Widen the products before adding: even opposite int32 endpoints
     * must not overflow their difference. */
    return (int32_t)(((int64_t)old * phase + (int64_t)now * (4096 - phase)) >> 12);
#else
    /* MULT high word and sign correction truncate /6 toward zero. */
    int32_t delta = (old - now) * phase;
    return now + ((int32_t)(((int64_t)delta * 0x2aaaaaab) >> 32) - (delta >> 31));
#endif
}

/* When head_only is set, only entries[value] is valid in the result. */
const RacerResetBlock *psx_sample_trail(const RacerResetBlock *block, bool head_only);
void psx_draw_motion(ViewCamera *view, unsigned phase, bool endpoint);
void psx_finish_sample(void);

#endif
