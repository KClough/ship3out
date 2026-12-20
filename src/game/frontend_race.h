/* Game-code notice: src/game/UPSTREAM_NOTICE. */
#ifndef SHIP_GAME_FRONTEND_RACE_H
#define SHIP_GAME_FRONTEND_RACE_H
#include "frontend_state.h"
#include "nfe_state.h"
#include "challenge_result.h"
#include "challenge_settings.h"
#include "wipe/link.h"
#include "menu_text.h"
#include "sound_effects.h"
#include "callback.h"
#include "ship.h"

typedef struct {
    Ship *ships;
    uint8_t *classes, *entrants;
    uint32_t *random;
    int32_t split, primary, secondary, selected, phase;
    uint8_t link_status, mirrored;
    const uint8_t *race, *championship;
    uint8_t remote_track;
    ChallengeResult *challenge;
    const ChallengeSettings (*settings)[4][8];
    int32_t *recording_mode, *result_mode, *roster_ready, *pickup_level;
    uint8_t *speed_flag;
    int8_t *limits;
} ShipRaceSetup;
/* Retail 800fcc1c / 800fd484. */
void ship_race_entrants(ShipRaceSetup *, int32_t first, int32_t second, RosterEntry *);
void ship_race_configure(ShipRaceSetup *, RosterEntry *);
/* 800ce1c8: publish the selected challenge, then configure its real grid. */
void ship_frontend_challenge_start(ShipRaceSetup *, RosterEntry *,
                                    const ShipFrontendMenuPage *, const ShipFrontendSelection *);

enum { SHIP_RACER_CLASS_WIDE_HORIZONTAL = 13, SHIP_RACER_CLASS_COUNT };
int32_t ship_race_projection_class(const LinkSettings *, int32_t split, bool retail_wide);

typedef struct {
    const ShipFrontendMenuPage *pages; /* 801d1bd4, pages 2..9, 26, 32, 39, 40, 43 */
    uint8_t *tracks;                   /* 8017be44: three mode tracks, then 8017be47 */
    uint8_t *font_selection;           /* 80175794, little-endian halfword */
    uint8_t *font_value;               /* 80175778 */
    const uint8_t *class_ranges;       /* 80175ca0, eleven bytes */
    ChallengeResult *challenge;        /* 8018ad40 */
    uint8_t *tallies, *league;         /* 8018ad64 (0x24), 8018ad88 (0xac) */
    uint8_t *link_status;              /* 8018f08c */
    int16_t link;                      /* 80173ac0 */
    int32_t *phase, *roster_ready;     /* 80194b90, 80173340 */
    int32_t *split, *primary, *secondary, *class_index; /* 8018ae94, 8019be44, 8018ae98, racer_class_index */
    const LinkSettings *settings;      /* NULL for retail projection */
} ShipFrontendRaceStart;
/* 800c3f58: publish the selected menu mode's tracks, phase, challenge/
 * championship/split-screen owners and racer slots into ENTRY. The mode is
 * re-read from the live link status at each retail 800c05b0 call. Class-one
 * tracks require page 5/6/7 selections 0..7. */
void ship_frontend_race_start(const ShipFrontendRaceStart *, RosterEntry *);

typedef struct {
    ShipMenuInput *input;
    ShipMenuText *text;
    Racer *racers;
    RosterEntry *setup;
    CountdownState *countdown;
    CallbackRecord *records;
    ShipSoundState *sound;
    ShipSoundSpatial *spatial;
    int32_t primary;
    uint16_t count;
    int16_t *link;
    int32_t *phase, *recording_mode, *level, *selection, *confirmation;
    int32_t *fade, *options, *statistics, *course, *course_yes, *page;
    uint32_t *claimed;
    uint8_t *exit_pending, *music, *effects, *track;
    unsigned confirm_touch_view;
    bool publish_targets; /* The output frame owns hit boxes, not tap consumption. */
} ShipRaceMenu;
/* Retail 80129458 / 8012a494 / 8014bc6c. */
void ship_menu_restart_confirm(ShipRaceMenu *, int32_t clock, const uint8_t *cursor);
enum { SHIP_MENU_BACK_TO_RACE = -1 };
void ship_menu_action(ShipRaceMenu *, int32_t action);
void ship_weapon_sound_restore(const CallbackRecord records[30], const Racer *, int32_t primary,
                               ShipSoundState *, ShipSoundSpatial *, const CountdownState *);
#endif
