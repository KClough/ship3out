#ifndef SHIP_GAME_HUD_WIDGETS_H
#define SHIP_GAME_HUD_WIDGETS_H

#include "renderer.h"
#include "roster_entry.h"
#include "ship.h"
#include "racer.h"
#include "hud_resources.h"
#include "text.h"
#include "speed_class.h"
#include "lap_slot.h"
#include "ship_scan.h"

typedef struct {
    const int32_t (*dot_x)[5], (*dot_y)[5];
    const int32_t *thrust_x, *thrust_y, *thrust_right;
    const int32_t *energy_x, *energy_y, *energy_right;
    const int32_t *hundred_x, *hundred_y, *energy_number_x, *energy_number_y;
    const int32_t *icon_position, *speed_x, *speed_y, *thrust_divisors;
    const int32_t *plate_x, *plate_y, *split_plate_x, *split_plate_y, *icon_y;
    const int32_t *route_icon_x, *route_icon_y, *pit_x, *pit_y;
    const int16_t *icon_cycle; /* 21 phases */
    const char *pit_label;
    const int32_t *arrow_x, *arrow_y, *rival_x, *rival_y;
    const int16_t *arrow_table; /* 15 arrows */
    const int32_t *timer_x, *timer_y, *hundredths_x, *hundredths_y;
    const int32_t *timer_plate_x, *timer_plate_y, *timer_banner_x, *timer_banner_y;
    const int32_t (*lap_time_x)[5], (*lap_time_y)[5], (*lap_mark_x)[5], (*lap_mark_y)[5];
    const int32_t *lap_label_x, *lap_label_y, *lap_last_x, *lap_last_y;
    const char *lap_format;
    const int32_t *pickup_icon_x, *pickup_icon_y, *pickup_label_x, *pickup_label_y;
    const int32_t *pickup_x, *pickup_y, *pickup_frame_x, *pickup_frame_y;
    const char *pickup_labels; /* 16 three-byte labels */
    const int32_t *score_x, *score_y, *place_x, *place_y, *field_x, *field_y;
    const int32_t *standing_x, *standing_y, *standing_frame_x, *standing_frame_y;
    const int32_t *split_standing_x, *split_standing_y, *split_standing_frame_x, *split_standing_frame_y;
    const int32_t *check_x, *check_y, *check_time_x, *check_time_y, *check_hundredths_x, *check_hundredths_y;
    const char *check_label;
    const char *demo_tag, *replay_tag, *bracket_open, *bracket_close;
} ShipHudLayout;

typedef struct {
    ShipRenderer *renderer;
    ShipTextRenderer *text;
    ShipHudResources *resources;
    const QuadTextureResource *const *textures;
    const ShipHudLayout *layout;
    int32_t mode, dither, shade, tick, phase, screen_mode, disabled, speed_scale;
    int32_t buffer, font_override; /* display_buffer_index, 801757a8 */
    bool precise_clock;
} ShipHudWidgets;

/* Route-warning inputs: the speed class's route words (801d7498/801d749a)
 * and 999 disable, the challenge rules flag 80173340 and the track mirror
 * byte 801732b0 compared with speed-class word 0x58. */
typedef struct {
    const Circuit *circuit;
    const SpeedClass *speed;
    int32_t challenge;
    uint8_t mirror;
} ShipHudRoute;

/* Rival-arrow inputs: the progress order list/count (801985e0/801973d0) for
 * the forward neighbour, lap slots 80194b98 and positions per lap 801cd9a0. */
typedef struct {
    const Circuit *circuit;
    const ShipListEntry *order;
    int16_t order_count, lap_length;
    const LapSlot *slots;
} ShipHudRival;

/* Lap-time inputs: race phase 80194b90, lap count DAT_801ce98c[config[8]]
 * and the replay byte 801d1b3d. */
typedef struct {
    int32_t phase;
    uint8_t laps, replay;
} ShipHudLaps;

extern const ShipHudLayout ship_hud_retail_layout;

void ship_hud_pulse(ShipHudWidgets *, const Ship *, int32_t control);
void ship_hud_energy(ShipHudWidgets *, const Ship *, const Racer *, int32_t energy,
                     int32_t fraction, HudBlink *);
void ship_hud_border(ShipRenderer *, int32_t mode);
int32_t ship_hud_icon_frame(int32_t kind, int32_t phase, int32_t timer5, int32_t timer11);
int32_t ship_hud_icon(ShipHudWidgets *, const Ship *, int32_t timer5, int32_t timer11);
/* 80109124: 64x16 plate from DAT_801cea28 at layout rows 72/73, or in modes
 * 1 and 2 from DAT_801cda44 at rows 78/79; positions are low halfwords. */
void ship_hud_plate(ShipHudWidgets *);
/* 8010d070: the split-screen counterpart of ship_hud_border, a 64x32 quad
 * from DAT_801cea38 at rows 104/105 with the resource's own u1/u3 and +1 on
 * v2/v3 (wrapping). */
void ship_hud_split_border(ShipHudWidgets *);
/* 8010abfc: the route-warning icon for the viewed ship and its racer/blink
 * (DAT_801ce890) rows. Arms the racer's 0..20 icon phase, scans 26 sections
 * ahead (ship flag 8) or behind for the speed class's route, or tests the
 * section's two faces for the 0x40 hazard; fills this buffer's DAT_801cd9ac
 * quad with the phase's corner permutation and draws it and the PIT label
 * outside modes 1/2. The retail alpha argument is ctx->shade. A phase above
 * 20 aborts: retail would index past its stack copy of the cycle. */
void ship_hud_route_icon(ShipHudWidgets *, const ShipHudRoute *, const Ship *, Racer *,
                         HudBlink *);
/* 8010b8d0: the arrow towards the next ship ahead within 40 positions. The
 * gap picks an angle bucket (9..39, from the lateral face offsets, which also
 * update both ships' unknown_144) or a gap bucket (0..8), mirrored by side,
 * into racer unknown_fc. The shown arrow unknown_f8 steps towards it every
 * second frame (counter unknown_100) and fills this buffer's DAT_801ce994
 * quad, linked while unknown_f8 is not -1. Modes other than 1..4 also link
 * the DAT_801ce960 sprite. A shown arrow outside 0..14 aborts (retail would
 * read past its stack copy of the table). */
void ship_hud_rival_arrow(ShipHudWidgets *, const ShipHudRival *, Ship *ships, int32_t self,
                          Racer *);
/* 80108c10: the thrust and energy bar frames. Modes other than 1..4 use
 * DAT_801cea0c[1] and cap DAT_801ce94c (heights 8/6); modes 1..4 use
 * DAT_801ce194[1] and cap DAT_801cea1c (heights 7/5). Each bar gets a 16x8
 * end piece at its right edge; the energy cap is flipped vertically (UVs and
 * points). The four quads are linked in order after the OT head. Retail's
 * alpha argument is unused. */
void ship_hud_bar_frames(ShipHudWidgets *);
/* 80108534: the race clock. Race phase 7 (80194b90) draws a negative time
 * (bars); otherwise the ship's unknown_114 (clamped at 0) as M:SS in mode 1
 * at rows 44/45, then its hundredths as two digits at rows 46/47 in mode 7
 * for HUD modes 3/4 and 11 otherwise. Modes outside 1..4 then link the
 * DAT_801ce95c plate (rows 62/63) and the flipped DAT_801cea24 banner
 * (rows 70/71). */
void ship_hud_race_timer(ShipHudWidgets *, const Ship *, int32_t race_phase);
/* 80107e18: lap times. HUD mode 0 lists the race's laps (above 5 aborts:
 * retail would read past the ship's five times and the layout rows): phase 7
 * shows bars and future markers; otherwise each time (bars when 0) and a
 * DAT_801cea3c marker: [0] for the current lap (or lap 0 of a replay start),
 * [2] for future laps, [1] for completed ones. Other modes, while racer
 * unknown_380 counts down outside phase 7, show "LAP lap:laps" and, in its
 * first 128 frames or when its low nibble is 9..15, the previous lap's
 * time; a lap outside 2..6 aborts there. */
void ship_hud_lap_times(ShipHudWidgets *, const ShipHudLaps *, const Ship *, Racer *);
/* 801078d4: the held pickup. Modes 1/2 draw nothing without one. A pickup
 * 1..14 shows its DAT_801cda50 icon (rows 54/55, x + 4) while racer
 * unknown_398 is 0 or its low nibble is 8..15, also narrowing this buffer's
 * DAT_801ce19c UVs; a higher pickup aborts there (14 icons). Pickups 1..5,
 * 11, 12 use plate DAT_801ce958 and 6..10, 13 plate DAT_801ce964, with the
 * two-letter label (rows 56/57); others use DAT_801ce954. Ship flag 0x4000
 * or flags_ec 0x30000 make the icon and plate translucent and the label
 * mode 9 instead of 7. The DAT_801cea20 frame (rows 68/69) follows. */
void ship_hud_pickup(ShipHudWidgets *, const Ship *, const Racer *);
/* 80106518 inputs. */
typedef struct {
    int32_t phase;                  /* 80194b90 */
    int32_t clock;                  /* 80173aec */
    int32_t target;                 /* 80194b28 */
    uint8_t game_type;              /* 8018ad40 */
    uint8_t selection_mode;         /* 8018f08c */
    uint8_t checkpoints;            /* config byte 0x87 (DAT_801d1b7c) */
    const uint32_t *scores;         /* 8017c484, per ship */
    const uint8_t *tallies;         /* 8018ad64, per ship; [0x1e] is the total */
    const uint8_t *const *messages; /* 8017bf1c */
} ShipHudStanding;
/* 80106518: place, field size, standing frames, checkpoint time and racer
 * messages for racer row RACER (whose ship_index selects per-ship data)
 * among RACERS[15] and SHIPS[15]. Phase 8 with game type 1/3 draws the score
 * (bit 15 cleared, rows 24/25). Phase 7 draws the viewer's and total tallies
 * (rows 20/21, 22/23); other phases the place and the count of ships without
 * flags_ec 0x8000. The place blinks (clock & 0x1f >= 23) when no live
 * type-zero rival is ahead, unless selection mode 2 in link mode 0; places
 * 1..3 use mode 4 in phases 0, 6, 8. Every number goes through
 * ship_text_signed with two digits, so more than five digits abort. The
 * DAT_801cea20[3]/[4] (rows 74..77) or, in modes 1/2, DAT_801cda44[2]/[1]
 * (rows 82/83, 80/81) quads follow. With checkpoints on or phase 8 (never in
 * phase 7) racer unknown_344 drives the blinking "CHECK" label (rows 28/29,
 * not in modes 1/2) and its time (rows 30..33); otherwise an empty time is
 * drawn. In link mode 0 messages 205 and 327 count down racer unknown_358 /
 * unknown_35c by 3 while shown. */
void ship_hud_standing(ShipHudWidgets *, const ShipHudStanding *, const Ship *, const Racer *, Racer *);

/* 8010d1b0 inputs beyond the widgets' own. The per-ship arrays are indexed
 * by the viewed racer's ship_index. */
typedef struct {
    ShipHudRoute route;
    ShipHudRival rival;
    ShipHudLaps laps;                 /* laps.phase also drives the race clock */
    ShipHudStanding standing;
    ShipExtendedTextRenderer *extended; /* [Demo] tag (own pool 8019beac) */
    void (*reverse_camera)(ViewCamera *, Racer *); /* 800e9510 */
    const int32_t *wrecks;            /* 801e9da4: -1 while the ship races */
    const int32_t *energies;          /* 801ea75c */
    const int32_t *fractions;         /* 801ea798 */
    const int32_t *timers5, *timers11; /* 801e9d68, 801e9e04 */
    const RosterEntry *setup;
    int32_t link_target;              /* 8019be44 */
    int32_t pause;                    /* 80175f70: -1 without the pause menu */
    int32_t view;                     /* 801973cc: 2 is the replay view */
} ShipHudFrame;

typedef struct {
    bool lap_mark, final_lap;
} ShipHudMessages;

typedef struct {
    int32_t frame; /* A disappearing arrow still updates the buffered quad. */
    bool active;
} ShipHudArrowPlan;

typedef struct {
    uint32_t phase;
    int32_t pit_mode; /* Zero omits the label. */
    bool enabled, lit, draw;
} ShipHudRoutePlan;

/* The choices that would be lost by advancing the view before drawing it. */
typedef struct {
    int32_t demo_shade;
    bool demo, racing, replay, border;
    ShipHudMessages messages;
    int16_t lap_banner;
    ShipHudArrowPlan arrow;
    HudBlink energy;
    ShipHudRoutePlan route;
} ShipHudPlan;

/* Once per view. Only screen_mode, disabled, shade and the two blink arrays
 * in resources are inputs from the widgets. Publishes mode and shade; no
 * renderer, text, packet storage, layout or loaded textures are needed. */
ShipHudPlan ship_hud_advance(ShipHudWidgets *, const ShipHudFrame *, Ship *ships, Racer *racers,
                             Racer *racer, int32_t demo);
/* Sample only visible views. Text, textures and packet pools are supplied
 * by the publisher, not retained as aliases to the simulation. */
typedef struct {
    int32_t score;
    int16_t checkpoint;
    uint8_t place, field, place_mode, check_mode;
    bool show_score, checkpoints;
} ShipHudPosition;

typedef struct {
    ShipHudPosition position;
    ShipHudLaps laps;
    int32_t lap_times[5], race_time, energy, fraction, timer5, timer11;
    uint32_t flags, flags_ec;
    int32_t pickup_blink;
    int16_t displacement, thrust, maximum, autopilot;
    int8_t lap, control;
    uint8_t pickup;
} ShipHudReadout;

void ship_hud_sample(ShipHudReadout *, const ShipHudWidgets *, const ShipHudFrame *,
                     const Ship *ships, const Racer *racers, const Racer *racer);
void ship_hud_emit(ShipHudWidgets *, ShipExtendedTextRenderer *, const uint8_t *const *messages,
                   const ShipHudReadout *, const ShipHudPlan *);

/* 8010d1b0: the race HUD for racer row RACER among RACERS and SHIPS. Links
 * a ctx->dither draw mode, sets ctx->mode from the link mode (2: 1 for the
 * link target's own ship, else 2; 1: 3 or 4; otherwise 0) and with DEMO 1
 * links two black bands (rows 0..50, 206..256) and the "[Demo]" tag in the
 * current ctx->shade (8010f3cc font 8, color 7, at 28/190). ctx->shade then
 * becomes 128. A racing ship (wreck -1) outside the pause menu, with
 * ctx->disabled clear and a view other than 2, draws, unless the racer uses
 * the reverse camera: pickup, standing, lap times, clock, rival arrow,
 * plate, energy, thrust, bar frames and route icon, then while energy is
 * below 100, ship flag 8 is clear and its section and the next have no
 * branch, the warning icon for 21 frames (counted in ship unknown_e8) and
 * the border (split border in link modes) afterwards; otherwise unknown_e8
 * resets and the icon draws. In the replay view outside demos it instead
 * blinks "[R]" (clock & 0x1f above 16) or brackets at rows 20/21 (32 apart
 * in link mode 2, else 38). A closing draw mode follows. */
void ship_hud_draw(ShipHudWidgets *, const ShipHudFrame *, Ship *ships, Racer *racers,
                   Racer *racer, int32_t demo);

#endif
