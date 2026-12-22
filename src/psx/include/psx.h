#ifndef SHIP_PSX_H
#define SHIP_PSX_H

#include "game_main.h"
#include "race_view.h"
#include "weapon_dispatch.h"

/* Fixed-address services and the console's one game instance. */
extern ShipGame game;
extern bool psx_expanded_ram;
long ChangeClearRCnt(long counter, long clear);
enum { PSX_BOOT_CODE = 0x4000 };
enum { PSX_BOOT_BANKS = 0x3a000 };
typedef enum { PSX_LOGO, PSX_SAMPLES, PSX_BANKS } PsxStartupStage;
void psx_load_startup(ShipGame *game, PsxStartupStage stage);
void psx_autoload_begin(ShipGame *game);
void psx_music_init(ShipGame *game);
bool psx_music_play_at(uint8_t *msf);
extern bool psx_racing;

typedef enum {
    PSX_FPS_PAL, PSX_FPS_30, PSX_FPS_50, PSX_FPS_60, PSX_FPS_UNLIMITED, PSX_FPS_COUNT
} PsxFps;
extern PsxFps psx_fps, psx_menu_fps;
extern bool psx_boot_ntsc, psx_menu_ntsc, psx_ntsc;
extern uint8_t psx_field_phase;
/* Both positions use the retail card coordinates, centred at (16, 18). */
typedef struct { uint8_t x, y; } PsxPosition;
extern PsxPosition psx_ntsc_position, psx_menu_position;
void psx_video_setup(ShipDisplay *display, bool ntsc, PsxPosition position);
void psx_video_apply(PsxFps fps, bool ntsc, PsxPosition position);
extern volatile uint16_t psx_field_line;

extern uint32_t psx_tick_ms;
void psx_publish_pad(ShipGame *source);
void psx_sample_world(ShipGame *source, int index, ShipWorldView *world, bool running);
void psx_begin_samples(void);
void psx_reset_samples(void);
void psx_present_sample(void);

extern bool psx_sampling, psx_drawing_motion, psx_endpoint;
void psx_begin_motion(void);
void psx_keep_weapon(unsigned slot, const ShipWeaponSample *sample);
void psx_keep_birds(unsigned projected);
void psx_keep_droid(unsigned racer);
void psx_keep_flash(int index);
void psx_draw_objects(unsigned weight);
int psx_ship_offset(unsigned index, unsigned axis);
void psx_offset_marker(ShipMarkerSample *marker);
void psx_reset_hud(void);
void psx_keep_overlay(int dim, int fade);
void psx_draw_overlay(unsigned weight);
void psx_prepare_hud(int index, const ShipHudVisit *);
void psx_draw_hud(unsigned weight);
void psx_draw_controller(void);
void psx_keep_pools(const ShipSpawnView *, uint8_t weather_offset);
void psx_draw_pools(void);
void psx_publish_pools(const ShipSpawnView *, uint8_t weather_offset);
void psx_draw_tail(void);
void psx_keep_scenery(const ObjectHeader *model);
void psx_queue_scenery(ShipGameRenderer *renderer, ShipModelQueue *queue);
/* Q12 weight of the previous pose. No division per component. */
static inline int32_t psx_blend(int32_t old, int32_t now, int phase)
{
    /* Widen the products before adding: even opposite int32 endpoints
     * must not overflow their difference. */
    return (int32_t)(((int64_t)old * phase + (int64_t)now * (4096 - phase)) >> 12);
}

static inline void psx_blend_pose(MATRIX *out, const MATRIX *old, const MATRIX *now, int weight)
{
    for (unsigned a = 0; a < 3; ++a) {
        out->t[a] = psx_blend(old->t[a], now->t[a], weight);
        for (unsigned b = 0; b < 3; ++b) {
            /* Unlike world positions, a halfword delta times Q12 fits in a word. */
            int delta = old->m[a][b] - now->m[a][b];
            out->m[a][b] = now->m[a][b] + ((delta * weight) >> 12);
        }
    }
}

/* When head_only is set, only entries[value] is valid in the result. */
const RacerResetBlock *psx_sample_trail(const RacerResetBlock *block, bool head_only);
void psx_draw_motion(ViewCamera *view, unsigned phase, bool endpoint);
void psx_service_display(void);
void psx_finish_sample(void);

#endif
