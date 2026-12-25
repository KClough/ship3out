/* Link probes only. The stock --g-process save parks an entire fork of G.
 * The decoder sees the PAL pad sample for the full 40 ms on both paths;
 * no physics, AI, RNG or collision result is injected. */
#include "game_main.h"
#include "game_state.h"
#include "wall_response.h"
#include "player_control.h"
#include "pal.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static ShipGame *game;
static FILE *logfile;
static pid_t original;
static int tape;
static unsigned wall, calls, flags, kind, steer, pitch, throttle;
static int loss;
static struct { uint8_t pad[8]; uint16_t brakes; int32_t polls; } sample;

/* Record separate witnesses to the fork, not a substitute serialization.
 * The parked snapshot forks once for each reload, before processing an ask. */
pid_t __real_fork(void);
pid_t __wrap_fork(void)
{
    if (game) {
        char name[4096];
        static int seq;
        snprintf(name, sizeof name, "%s/state%d", getenv("BRANCH_DIR"), seq++);
        FILE *f = fopen(name, "wb");
        if (!f || !fwrite(game, sizeof *game, 1, f) || !fwrite(ship_psyz_clock(), sizeof(ShipPsyzClock), 1, f)
            || !fwrite(race_ships, sizeof *race_ships * race_racer_count, 1, f)
            || !fwrite(race_racers, sizeof race_racers, 1, f) || fclose(f)) abort();
    }
    return __real_fork();
}

bool __real_ship_game_race_controls(ShipGame *, const ShipRaceInput *);
bool __wrap_ship_game_race_controls(ShipGame *g, const ShipRaceInput *in)
{
    if (!game) {
        game = g;
        original = getpid();
        char name[4096];
        snprintf(name, sizeof name, "%s/input.bin", getenv("BRANCH_DIR"));
        tape = open(name, O_RDWR | O_CREAT | O_TRUNC, 0600);
        snprintf(name, sizeof name, "%s/steps.csv", getenv("BRANCH_DIR"));
        logfile = fopen(name, "a");
        if (!logfile || tape < 0) abort();
        setvbuf(logfile, NULL, _IOLBF, 0);
        fprintf(logfile,"pid,tick,steps,phase,field,ticks,flags,kind,steer,pitch,throttle,calls,x,y,z,vx,vy,vz,yaw,wall,loss,clock,fleet\n");
    }
    if (race_split_screen || (getpid() == original && g->motion_step.count)) {
        fprintf(stderr, "Rate review requires a single-player Stock PAL recording.\n");
        exit(2);
    }
    /* The sample ordinal, unlike the race clock, survives pauses and restarts. */
    static off_t next;
    off_t offset = next++ * sizeof sample;
    if (getpid() == original) {
        memcpy(sample.pad, in->pad[0], 8);
        sample.brakes = in->brakes[0];
        sample.polls = in->polls;
        if (pwrite(tape, &sample, sizeof sample, offset) != sizeof sample) abort();
    } else {
        ssize_t n = pread(tape, &sample, sizeof sample, offset);
        /* The PAL control run plays out the remaining recording after the clip. */
        if (!n && !g->motion_step.count) return __real_ship_game_race_controls(g, in);
        if (n != sizeof sample) abort();
        if (!g->motion_step.count && (memcmp(sample.pad, in->pad[0], 8) ||
            sample.brakes != in->brakes[0] || sample.polls != in->polls)) abort();
    }
    if (!g->motion_step.count) return __real_ship_game_race_controls(g, in);
    ShipRaceInput held = {.pad = {sample.pad}, .brakes = {sample.brakes}, .polls = sample.polls};
    return __real_ship_game_race_controls(g, &held);
}

bool __real_ship_game_race_integrate(ShipGame *, unsigned, const ShipRaceInput *);
bool __wrap_ship_game_race_integrate(ShipGame *g, unsigned phase, const ShipRaceInput *in)
{
    ShipRaceInput held = {.pad = {sample.pad}, .brakes = {sample.brakes}};
    return __real_ship_game_race_integrate(g, phase, phase && in ? &held : in);
}

void __real_ship_player_control(Ship *, int32_t, const volatile ControlState *, const ShipPlayerControl *);
void __wrap_ship_player_control(Ship *ships, int32_t i, const volatile ControlState *ctl, const ShipPlayerControl *in)
{
    if (i == race_primary_racer_index) {
        calls++; flags = ctl->flags; kind = ctl->kind; steer = ctl->steer_axis;
        pitch = ctl->pitch_axis; throttle = ctl->throttle_axis;
    }
    __real_ship_player_control(ships,i,ctl,in);
}
void __real_ship_damage(const ShipDamage *, int32_t, int32_t, int32_t);
void __wrap_ship_damage(const ShipDamage *d, int32_t id, int32_t i, int32_t amount)
{
    const int before = d->fractions[i];
    __real_ship_damage(d,id,i,amount);
    if (id == 0x81 && i == race_primary_racer_index) { wall |= 1; loss += d->fractions[i] - before; }
}
void __real_ship_wall_soft(Ship *, const TrackFace *, int32_t, Racer *, int32_t, int16_t *, bool);
void __wrap_ship_wall_soft(Ship *s, const TrackFace *f, int32_t d, Racer *r, int32_t i, int16_t *levels, bool split)
{
    if (s->ship_index == race_primary_racer_index) wall |= 2;
    __real_ship_wall_soft(s,f,d,r,i,levels,split);
}
void __real_ship_wall_scrape(Ship *, const TrackFace *, const TrackPoint *, int32_t, int32_t, int32_t, const ShipWallResponse *);
void __wrap_ship_wall_scrape(Ship *s, const TrackFace *f, const TrackPoint *p, int32_t spin, int32_t d, int32_t depth, const ShipWallResponse *in)
{
    if (s->ship_index == race_primary_racer_index) wall |= 4;
    __real_ship_wall_scrape(s,f,p,spin,d,depth,in);
}
static void endpoint(unsigned phase)
{
    const Ship *s = &race_ships[race_primary_racer_index];
    const ShipPsyzClock *t = ship_psyz_clock();
    unsigned fleet = 2166136261u;
    const unsigned char *b = (const unsigned char *)race_ships;
    for (size_t j = 0; j < sizeof *race_ships * race_racer_count; ++j) fleet = (fleet ^ b[j]) * 16777619u;
    fprintf(logfile,"%d,%d,%u,%u,%llu,%llu,%u,%u,%u,%u,%u,%u,%d,%d,%d,%d,%d,%d,%d,%u,%d,%d,%u\n",
        (int)getpid(),game->race.frame_clock,game->motion_step.count,phase,(unsigned long long)t->fields,(unsigned long long)t->ticks,
        flags,kind,steer,pitch,throttle,calls,s->pos.vx,s->pos.vy,s->pos.vz,s->vel.vx,s->vel.vy,s->vel.vz,s->angle[0],wall,loss,game->race.timing.ticks,fleet);
    wall = calls = loss = 0;
}
bool __real_ship_game_race_frame(ShipGame *, ShipRaceTick *);
bool __wrap_ship_game_race_frame(ShipGame *g, ShipRaceTick *tick)
{
    bool ok = __real_ship_game_race_frame(g,tick);
    if (ok) endpoint(0);
    return ok;
}
bool __real_ship_game_race_substep(ShipGame *, unsigned);
bool __wrap_ship_game_race_substep(ShipGame *g, unsigned phase)
{
    bool ok = __real_ship_game_race_substep(g,phase);
    endpoint(phase);
    return ok;
}
