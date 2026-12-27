#define _GNU_SOURCE
#include "../host/capture.h"
#include "../host/comparison.h"
#include "harness.h"
#include "../host/window.h"
#include "wipe/dev.h"
#include "wipe/pad.h"
#include "wipe/platform.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#ifdef SHIP_PROCESSES
#include <sys/wait.h>

/* The window's own state goes back; what belongs to the process and the
 * screen (pid, socket, buffers, sound, the picture on show) stays. */
static void dev_restore_machine(Machine *m, const Machine *saved)
{
    const Machine now = *m;
    *m = *saved;
    m->pid = now.pid;
    m->fd = now.fd;
    m->thread = now.thread;
    m->rgb = now.rgb;
    m->rgb_cap = now.rgb_cap;
    m->classic_rgb = now.classic_rgb;
    m->video = now.video;
    m->video_cap = now.video_cap;
    m->video_version = now.video_version;
    m->video_pitch = now.video_pitch;
    m->last.video = now.last.video;
    m->last.width = now.last.width;
    m->last.height = now.last.height;
    memcpy(m->stream, now.stream, sizeof m->stream);
    m->xa_rate = now.xa_rate;
    m->xa_serial = now.xa_serial;
    m->texture = now.texture;
    m->tex_w = now.tex_w;
    m->tex_h = now.tex_h;
    m->hash_valid = false;
    m->frames = now.frames;
    m->physics = now.physics;
    m->tex_display = 0;
    m->semantic = now.semantic;
    m->psx = now.psx;
    memcpy(m->pcm, now.pcm, sizeof m->pcm);
    m->spu_writes = now.spu_writes;
    m->spu_state = now.spu_state;
    m->scene = now.scene;
    m->race_ghost = now.race_ghost;
    m->race_ghost_cap = now.race_ghost_cap;
}

/* A snapshot is a fork of G's process, so G needs one of its own. */
static bool dev_forks(const Machine *machines, int count)
{
    for (int i = 0; i < count; i++)
        if (machines[i].thread) {
            dev_say("fork-based snapshots need --g-process\n");
            return false;
        }
    return true;
}

static bool dev_busy(const Dev *dev, int count)
{
    for (int i = 0; i < count; i++)
        if (dev->saving[i] >= 0 || dev->ask[i]) {
            dev_say("busy: a save or load has not reached every machine yet\n");
            return true;
        }
    return false;
}

static void dev_save(Dev *dev, const char *name, const Machine *machines, int count, Demo *recording)
{
    if (!dev_forks(machines, count) || dev_busy(dev, count)) return;
    DevSlot *s = NULL;
    for (int i = 0; i < DEV_SLOTS && !s; i++)
        if (dev->slot[i].used && !strcmp(dev->slot[i].name, name)) s = &dev->slot[i];
    for (int i = 0; i < DEV_SLOTS && !s; i++)
        if (!dev->slot[i].used) s = &dev->slot[i];
    if (!s) {
        dev_say("all %d snapshots are taken\n", DEV_SLOTS);
        return;
    }
    for (int i = 0; i < count; i++)
        if (s->used && s->snapshot[i] > 0) kill(s->snapshot[i], SIGKILL);
    const int index = (int)(s - dev->slot);
    snprintf(s->name, sizeof s->name, "%s", name);
    s->used = true;
    s->live = dev->live;
    memcpy(s->machine, machines, (size_t)count * sizeof *machines);
    s->marked = recording && demo_record_mark(recording, &s->mark);
    for (int i = 0; i < count; i++) {
        s->snapshot[i] = 0;
        dev->ask[i] = DEV_SAVE | DEV_SLOT_BITS(index);
        dev->saving[i] = index;
    }
    dev_say("saving %s at frame %u\n", name, machines[0].last.frame);
    if (!recording) return;
    char path[sizeof ((DevSlot *)0)->name + 4];
    snprintf(path, sizeof path, "%s.dmo", name);
    if (demo_record_copy(recording, path)) dev_say("wrote %s\n", path);
    else dev_say("cannot write %s\n", path);
}

static void dev_load(Dev *dev, const char *name, Machine *machines, int count, Demo *recording,
                     Semantic **semantic, bool *semantic_any)
{
    if (!dev_forks(machines, count) || dev_busy(dev, count)) return;
    DevSlot *s = NULL;
    for (int i = 0; i < DEV_SLOTS && !s; i++)
        if (dev->slot[i].used && !strcmp(dev->slot[i].name, name)) s = &dev->slot[i];
    if (!s) {
        dev_say("no snapshot %s\n", name);
        return;
    }
    if (recording && !(s->marked && demo_record_rewind(recording, &s->mark))) {
        dev_say("cannot take the recording back to %s\n", name);
        return;
    }
    for (int i = 0; i < count; i++) {
        Machine *m = &machines[i];
        if (m->kind == MACHINE_G) {
            /* The live process goes; the snapshot forks the one that
             * takes the next ask. */
            kill(m->pid, SIGKILL);
            waitpid(m->pid, NULL, 0);
            kill(s->snapshot[i], SIGUSR1);
        } else {
            dev->ask[i] = DEV_LOAD | DEV_SLOT_BITS(s - dev->slot);
        }
        dev_restore_machine(m, &s->machine[i]);
    }
    dev->live = s->live;
    if (*semantic_any) {
        for (int c = 1; c < count; c++) {
            semantic_free(semantic[c]);
            semantic[c] = NULL;
        }
        *semantic_any = false;
        dev_say("semantic comparison stops at a load\n");
    }
    dev->loads++;
    dev_say("loaded %s: frame %u\n", name, machines[0].last.frame);
}
#endif

/* Picture differences so far, against the reference. */
static uint32_t dev_pictures_differ(const uint32_t *different, int count)
{
    uint32_t n = 0;
    for (int c = 1; c < count; c++) n += different[c];
    return n;
}

static bool dev_until_met(const Dev *dev, const Machine *machines, int count, Semantic *const *semantic,
                          const uint32_t *different)
{
    const Machine *ref = &machines[0];
    switch (dev->until) {
    case DEV_UNTIL_NONE:   return true;
    case DEV_UNTIL_FRAME:  return ref->last.frame >= dev->until_value;
    case DEV_UNTIL_RACE:   return ref->part == DEMO_RACE && ref->race_k >= dev->until_value;
    case DEV_UNTIL_SCREEN: return ref->last.screen == dev->until_value;
    case DEV_UNTIL_PHASE:  return ref->last.phase == dev->until_value;
    case DEV_UNTIL_MENU:   return ref->last.halt != 0;
    case DEV_UNTIL_FINISH: return ref->last.finishes != dev->until_value;
    case DEV_UNTIL_DIFFER:
        if (dev_pictures_differ(different, count) != dev->until_pictures) return true;
        for (int c = 1; c < count; c++) {
            if (!semantic[c]) continue;
            char note[64];
            semantic_note(semantic[c], note, sizeof note);
            /* A passing note counts updates; a failing one is in capitals. */
            if (strncmp(note, "semantic:", 9) && strcmp(note, dev->until_note[c])) return true;
        }
        return false;
    }
    abort();
}

/* `until COND [MAX]`, after the word. */
static bool dev_until_begin(Dev *dev, const char *args, const Machine *machines, int count,
                            Semantic *const *semantic, const uint32_t *different)
{
    static const struct { const char *name; DevUntil until; int base; } conds[] = {
        { "frame", DEV_UNTIL_FRAME, 0 }, { "race", DEV_UNTIL_RACE, 0 }, { "screen", DEV_UNTIL_SCREEN, 16 },
        { "phase", DEV_UNTIL_PHASE, 0 }, { "menu", DEV_UNTIL_MENU, -1 }, { "finish", DEV_UNTIL_FINISH, -1 },
        { "differ", DEV_UNTIL_DIFFER, -1 },
    };
    char cond[16];
    int used = 0;
    if (sscanf(args, " %15s%n", cond, &used) != 1) return false;
    const char *p = args + used;
    char *end;
    for (size_t i = 0; i < sizeof conds / sizeof conds[0]; i++) {
        if (strcmp(cond, conds[i].name)) continue;
        /* `finish` waits for the reference's next completed race. */
        uint32_t value = conds[i].until == DEV_UNTIL_FINISH ? machines[0].last.finishes : 0;
        if (conds[i].base >= 0) {
            value = (uint32_t)strtoul(p, &end, conds[i].base);
            if (end == p) return false;
            p = end;
        }
        unsigned long max = strtoul(p, &end, 0);
        dev->until = conds[i].until;
        dev->until_value = value;
        dev->until_left = end == p ? 100000 : max;
        dev->until_pictures = dev_pictures_differ(different, count);
        for (int c = 1; c < count; c++)
            if (semantic[c]) semantic_note(semantic[c], dev->until_note[c], sizeof dev->until_note[c]);
        snprintf(dev->until_text, sizeof dev->until_text, "%s", args + strspn(args, " "));
        return true;
    }
    return false;
}

/* Signals and FIFO commands, between turns. */
void dev_turn(Dev *dev, Machine *machines, int count, Demo *recording, Semantic **semantic,
                     const ViewList *view, const Machine *classic_picture,
                     bool *semantic_any, const char *shot_dir, RGpu *r_gpu, uint32_t r_drawn_frame,
                     const uint32_t *different, bool *requested_r, bool *paused, bool *step, bool *running)
{
#ifndef SHIP_PROCESSES
    (void)recording;
    (void)semantic_any;
#endif
    const unsigned signals = dev_signals();
    if (signals & 1) {
        /* The brake: it stops a `step` or `until` and stays paused;
         * otherwise it toggles pause. */
        *paused = dev->steps || dev->until || !*paused;
        if (dev->steps || dev->until) dev_say("stopped\n");
        dev->steps = 0;
        dev->until = DEV_UNTIL_NONE;
        dev_say("%s at frame %u\n", *paused ? "paused" : "running", machines[0].last.frame);
    }
    if (signals & 2) {
        dev->autopilot = !dev->autopilot;
        dev_say("autopilot %s\n", dev->autopilot ? "on" : "off");
    }
    char line[512], word[16], arg[300];
    /* Commands after a `step` or `until` wait for it, so a script can queue
     * them. */
    while (!dev->steps && !dev->until && dev_command(line, sizeof line)) {
        const int n = sscanf(line, "%15s %299s", word, arg);
        unsigned value;
        int turns = 1;
        if (n < 1) continue;
        if (!strcmp(word, "pause")) {
            *paused = true;
            dev_say("paused at frame %u\n", machines[0].last.frame);
        } else if (!strcmp(word, "go")) {
            *paused = false;
        } else if (!strcmp(word, "step")) {
            *paused = true;
            dev->steps = n == 2 ? (unsigned)strtoul(arg, NULL, 0) : 1;
        } else if (!strcmp(word, "until")) {
            if (dev_until_begin(dev, line + 5, machines, count, semantic, different)) *paused = true;
            else dev_say("until what: %s\n", line);
        } else if (!strcmp(word, "echo")) {
            dev_say("%s\n", line + 4 + strspn(line + 4, " "));
        } else if (!strcmp(word, "pad") && sscanf(line, "pad %x %d", &value, &turns) >= 1) {
            dev->pad = value;
            dev->pad_turns = turns > 0 ? turns : -1;
        } else if (!strcmp(word, "autopilot") && n == 2) {
            dev->autopilot = !strcmp(arg, "on");
            dev_say("autopilot %s\n", dev->autopilot ? "on" : "off");
        } else if (!strcmp(word, "pickup") && n == 2 && sscanf(arg, "%u", &value) == 1 && value <= 15) {
            dev->pickup = value;
            dev_say("pickup %u\n", value);
        } else if (!strcmp(word, "warp") && n == 2 && sscanf(arg, "%u", &value) == 1 && value <= 15) {
            dev->warp = value;
            dev_say("warp %u\n", value);
        } else if (!strcmp(word, "unplug") && n == 2 && sscanf(arg, "%u", &value) == 1 && value <= 3) {
            dev->unplugged = value;
            dev_say("unplug %u\n", value);
        } else if (!strcmp(word, "rescue") && n == 2) {
            dev->rescue = !strcmp(arg, "on");
            dev_say("rescue %s\n", dev->rescue ? "on" : "off");
        } else if (!strcmp(word, "view") && n == 2 && (!strcmp(arg, "r") || !strcmp(arg, "c"))) {
            if (requested_r) *requested_r = arg[0] == 'r';
            dev_say(requested_r ? "view %s\n" : "view: only solo game runs with R switch\n", arg);
        } else if (!strcmp(word, "status")) {
            dev_say("%s%s%s%s\n", *paused ? "paused" : "running", dev->live ? ", live" : "",
                    dev->autopilot ? dev->warp ? ", autopilot, warp" : ", autopilot" : dev->pickup ? ", pickup" : "",
                    dev->unplugged ? ", unplugged" : "");
            for (int i = 0; i < count; i++) {
                const Machine *m = &machines[i];
                dev_say("[%c] frame %u phase %u screen %x race frame %u clock %u menu %u pad %04x\n", tag_of(m),
                        m->last.frame, m->last.phase, m->last.screen, m->race_k, m->last.race_clock, m->last.halt,
                        m->sent);
            }
            if (count > 1) dev_say("%u picture differences\n", dev_pictures_differ(different, count));
        } else if (!strcmp(word, "semantic")) {
            bool any = false;
            for (int c = 1; c < count; c++) {
                if (!semantic[c]) continue;
                any = true;
                semantic_report(semantic[c], stdout, false);
                if (dev_reply() && dev_reply() != stdout) semantic_report(semantic[c], dev_reply(), false);
            }
            if (!any) dev_say("no semantic comparison in this run\n");
            fflush(dev_reply());
        } else if (!strcmp(word, "peek") && n == 2) {
            int entity = -1;
            sscanf(line, "%*s %*s %d", &entity);
            unsigned rows = 0;
            for (int c = 1; c < count; c++)
                if (semantic[c] && dev_reply()) rows += semantic_peek(semantic[c], arg, entity, dev_reply());
            if (!rows) dev_say("peek %s: no rows\n", arg);
            fflush(dev_reply());
        } else if (!strcmp(word, "shot")) {
            const char *dir = n == 2 ? arg : shot_dir;
            for (int i = 0; i < count; i++)
                if (picture_on_view(view, -1, i) && machines[i].last.width &&
                    (machines[i].last.picture == LINK_PICTURE_RGB || machines[i].classic_rgb) &&
                    write_shot(dir, &machines[i], scanout_name(&machines[i])))
                    dev_say("wrote %s/%s-%u.png\n", dir, scanout_name(&machines[i]), machines[i].last.frame);
            if (classic_picture && classic_picture->last.width && write_shot(dir, classic_picture, "c"))
                dev_say("wrote %s/c-%u.png\n", dir, classic_picture->last.frame);
            if (r_gpu && r_drawn_frame && write_r_shot(r_gpu, dir, r_drawn_frame))
                dev_say("wrote %s/r-%u.png\n", dir, r_drawn_frame);
        } else if (!strcmp(word, "practice") && n == 2) {
            SDL_strlcpy(dev->practice, arg, sizeof dev->practice);
            dev->time_key = LINK_HOTKEY_QUICK_LOAD;
            break;
        } else if (!strcmp(word, "review") || !strcmp(word, "bookmark")) {
            dev->review = !strcmp(word, "review");
            dev->bookmark = !dev->review;
            break;
        } else if (!strcmp(word, "seek") && n == 2) {
            dev->seek = (unsigned)strtoul(arg, NULL, 0);
            break;
        } else if (!strcmp(word, "back") || !strcmp(word, "quick-save") ||
                   !strcmp(word, "quick-load") || !strcmp(word, "state-slot") || !strcmp(word, "state-rate")) {
            if (!strcmp(word, "back")) dev->back = n == 2 ? (unsigned)strtoul(arg, NULL, 0) : 1;
            else dev->time_key = !strcmp(word, "quick-save") ? LINK_HOTKEY_QUICK_SAVE :
                !strcmp(word, "quick-load") ? LINK_HOTKEY_QUICK_LOAD :
                !strcmp(word, "state-slot") ? LINK_HOTKEY_STATE_SLOT : LINK_HOTKEY_STATE_RATE;
            break;
        } else if (!strcmp(word, "timeline")) {
            const LinkFrame *f = &machines[0].last;
            dev_say("timeline %u..%u clock %u phase %u state %08x\n", f->history_first,
                    f->history_word, f->race_clock, f->race_tick, f->history_witness);
        } else if (!strcmp(word, "save") && n == 2) {
#ifndef SHIP_PROCESSES
            dev_say("fork-based snapshots need Linux or macOS\n");
#else
            dev_save(dev, arg, machines, count, recording);
#endif
        } else if (!strcmp(word, "load") && n == 2) {
#ifndef SHIP_PROCESSES
            dev_say("fork-based snapshots need Linux or macOS\n");
#else
            dev_load(dev, arg, machines, count, recording, semantic, semantic_any);
#endif
        } else if (!strcmp(word, "quit")) {
            *running = false;
        } else {
            dev_say("not a command: %s\n", line);
        }
    }
    if (dev->until) {
        if (dev_until_met(dev, machines, count, semantic, different)) {
            dev_say("%s: met at frame %u, race frame %u\n", dev->until_text, machines[0].last.frame, machines[0].race_k);
            dev->until = DEV_UNTIL_NONE;
        } else if (!dev->until_left) {
            dev_say("%s: not met; paused at frame %u\n", dev->until_text, machines[0].last.frame);
            dev->until = DEV_UNTIL_NONE;
        } else {
            dev->until_left--;
            *step = true;
        }
    }
    if (*paused && dev->steps) {
        *step = true;
        dev->steps--;
    }
}

/* The live pad's harness part: a held `pad`, and autopilot's or `pickup`'s
 * Circle pulses (two race frames on, two off) while the reference races. */
uint32_t dev_live_pad(Dev *dev, const Machine *ref)
{
    uint32_t pad = dev->pad;
    if (dev->pad_turns > 0 && !--dev->pad_turns) dev->pad = 0;
    if ((dev->autopilot || dev->pickup) && ref->part == DEMO_RACE && ref->last.phase == PHASE_RACE && !ref->last.halt
        && ref->race_k >> 1 & 1)
        pad |= PAD_CIRCLE;
    return pad;
}

/* After a turn: the process answering, and the snapshot a save left. */
void dev_received(Dev *dev, Machine *machines, int count)
{
    for (int i = 0; i < count; i++) {
        Machine *m = &machines[i];
        if (!m->asked) continue;
        if (m->last.pid) m->pid = (pid_t)m->last.pid;
        if (dev->saving[i] < 0 || dev->ask[i]) continue;
        DevSlot *s = &dev->slot[dev->saving[i]];
        s->snapshot[i] = (pid_t)m->last.snapshot;
        dev->saving[i] = -1;
        if (m->kind == MACHINE_G && !s->snapshot[i]) {
            fprintf(stderr, "[%c] dev: no snapshot came back\n", tag_of(m));
            abort();
        }
    }
}

void dev_close(Dev *dev)
{
#ifdef SHIP_PROCESSES
    for (int i = 0; i < DEV_SLOTS; i++)
        for (int k = 0; k < DEV_MACHINES; k++)
            if (dev->slot[i].used && dev->slot[i].snapshot[k] > 0) kill(dev->slot[i].snapshot[k], SIGKILL);
#else
    (void)dev;
#endif
}
/* --- end dev ------------------------------------------------------------- */
