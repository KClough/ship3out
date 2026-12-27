#define _GNU_SOURCE
#ifdef _WIN32
#define _POSIX_C_SOURCE 200809L /* mingw's localtime_r */
#endif
#include "wipe/demo.h"
#include "wipe/dev.h"
#include "wipe/config.h"
#include "wipe/scene.h"
#include "wipe/pal.h"
#include "wipe/pad.h"
#include "wipe/race_action_pad.h"
#include "wipe/file_replace.h"
#include "wipe/temp_file.h"
#include "wipe/card_image.h"

#include <errno.h>
#include <ctype.h>
#include <inttypes.h>
#include <stddef.h>
#include <sys/stat.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define NO_SCREEN 0xFFFFFFFFu
#define WORDS_MAX (50u * 60 * 60 * 24)
#define INDEX_HEADER "# indexed-session 1\n"
#define INDEX_BEGIN "# begin-race\n"
#define INDEX_END "# end-race\n"
#define TAPE_LINE (2 * sizeof(LinkInputMenu) + 16)

typedef struct {
    uint32_t screen;           /* NO_SCREEN outside a menu */
    uint32_t count;
    uint32_t pad;              /* port 0 low half, port 1 high half */
    uint32_t idle;             /* held on the frames that took no input before it */
    bool     has_idle, race_actions;
    uint32_t dev;              /* dev: DEV_* bits from the last `dev` line */
    LinkSettings settings;     /* for native sessions only */
    LinkControllers controllers;
    uint8_t text[LINK_TEXT_KEYS]; /* native sessions: typed on this field; only with count 1 */
    uint32_t menu_tap;         /* native session: tap on this field; only with count 1 */
    uint32_t resume;           /* one-based index into pause exits; only with count 1 */
    uint32_t input_menu;       /* one-based index into the saved UI snapshots */
} Run;
/* early: the recording machine's third race update started the field after
 * its second (LINK_EARLY_*, NEXT when the second drew the field after the
 * first); second: its second update came a field late (LINK_SECOND_*); late:
 * its first update came the field after its line; begun: its start
 * (8012324c) and first update sample came the field before it. */
typedef struct { DemoPart kind; size_t first; uint32_t frames; LinkStart start; uint32_t early, second; bool late, begun; } Part;
typedef struct { uint32_t restart, early, second; } RestartTiming;
typedef struct { size_t part; uint32_t k; uint64_t hash; } Check;

struct Demo {
    FILE    *out;
#ifdef SHIP_LAB
    FILE *source;             /* Original race, independent of the viewer profile. */
#endif
    bool indexed;
    FILE *index;              /* Loaded session's opaque race blocks, for rerecording only. */
    LinkSettings session;
    LinkOriginal original;
    uint32_t music_seed;
    uint8_t *card;
    size_t card_bytes;
    unsigned card_state;
    DemoPart rec_part;
    uint32_t screen;
    bool     screen_written, idle_pending, race_actions;
    uint32_t pad, idle;
    LinkControllers controllers;
    LinkInputMenu input_menu;
    unsigned pads;             /* controllers plugged in: 1, or 2 after `pads 2` */
    uint32_t count;
    uint32_t dev;              /* dev: the DEV_* bits last written */
    uint32_t words;            /* native sessions: fields recorded from boot */
    LinkRaceResume resume;     /* race demos: pause exit for the next recorded field */
    LinkRaceSetup race;       /* direct entry, independent of G's in-memory state */
    uint8_t *ghost;
    size_t ghost_cap;

    Run   *runs;
    size_t run_n, run_cap;
    LinkInputMenu *menus;
    size_t menu_n, menu_cap;
    LinkRaceResume *resumes;
    size_t resume_n, resume_cap;
    Part  *parts;
    size_t part_n, part_cap;
    Check *checks;
    size_t check_n, check_cap;
    RestartTiming *restarts;   /* restarts, counted as LinkFrame does, recorded `early` or `second` */
    size_t restart_n, restart_cap;
};

static bool grow(void **items, size_t *cap, size_t need, size_t size)
{
    if (need <= *cap) return true;
    size_t want = *cap ? *cap * 2 : 64;
    while (want < need) want *= 2;
    void *p = realloc(*items, want * size);
    if (!p) return false;
    *items = p;
    *cap = want;
    return true;
}

/* Restart `restart`'s recorded timing, added when new; NULL out of memory. */
static RestartTiming *restart_timing(Demo *d, uint32_t restart)
{
    for (size_t i = 0; i < d->restart_n; i++)
        if (d->restarts[i].restart == restart) return &d->restarts[i];
    if (!grow((void **)&d->restarts, &d->restart_cap, d->restart_n + 1, sizeof *d->restarts)) return NULL;
    d->restarts[d->restart_n] = (RestartTiming){ restart, LINK_EARLY_NONE, LINK_SECOND_NONE };
    return &d->restarts[d->restart_n++];
}

/* ---- recording ---------------------------------------------------------- */

Demo *demo_create(const char *path)
{
    Demo *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->out = path ? fopen(path, "w+b") : ship_tmpfile();
    if (!d->out) {
        free(d);
        return NULL;
    }
    fputs("# ship3out recorded input: hold PAD FRAMES; sync menu FRAME; screen ID; sync race FRAME CLOCK [START];\n"
          "# hold may append the two ports' packed stick samples (hex; 0 for digital).\n"
          "# pads 2 (a second controller is plugged in; PAD's upper half is its buttons);\n"
          "# first CLOCK (race clock one field after a zero-clock line);\n"
          "# early [next] [restart R] (that race's, or restart R's, third update started the field after its second;\n"
          "#   next: the second drew the field after the first);\n"
          "# second late [sample] [restart R] (its second update came a field late; sample: before its sample);\n"
          "# begun (that race's start came the field before its line);\n"
          "# idle PAD (held while no input was taken);\n"
          "# check FRAME HASH.\n", d->out);
    return d;
}

static void print_settings(FILE *out, const LinkSettings *s)
{
    fprintf(out, "%u %u %u %u %u %u %u", s->flags, s->scale, s->aspect, s->dither,
            s->draw_distance, s->r_resolution, s->r_box);
}

static void print_video_settings(FILE *out, const LinkSettings *s)
{
    fprintf(out, " %u %u %u %u", s->r_fps, s->r_box_limit, s->input_devices, s->video_preset);
    if (s->race_timing || s->rewind_mode) fprintf(out, " %u", s->race_timing);
    if (s->rewind_mode) fprintf(out, " %u", s->rewind_mode);
    fputc('\n', out);
}

/* The session's opening lines: settings, card state, playlist seed, card
 * bytes and game options. */
static bool write_session(Demo *d, const LinkSettings *s, const LinkOriginal *original, unsigned state,
                          const uint8_t *card, size_t bytes, uint32_t music_seed)
{
    d->session = *s;
    d->music_seed = music_seed;
    if (d->indexed) fputs(INDEX_HEADER, d->out);
    fputs("session ", d->out);
    print_settings(d->out, s);
    fprintf(d->out, " %u", state);
    print_video_settings(d->out, s);
    if (music_seed) fprintf(d->out, "music-seed %08" PRIx32 "\n", music_seed);
    fputs("# Native driving: actions MASK REQUESTS [AXES1 AXES2 RUMBLE AIRBRAKES]; "
          "MASK is a RaceAction bitset per player.\n", d->out);
    for (size_t i = 0; i < bytes;) {
        fputs("card ", d->out);
        const size_t end = bytes - i < 96 ? bytes : i + 96;
        for (; i < end; ++i) fprintf(d->out, "%02x", card[i]);
        fputc('\n', d->out);
    }
    /* original PRESENT, then hex: value bytes, button halfwords, name bytes. */
    const uint32_t present = original->present & LINK_ORIGINAL_ALL;
    if (present) {
        fprintf(d->out, "original %u ", present);
        for (size_t i = 0; i < sizeof original->value; ++i) fprintf(d->out, "%02x", original->value[i]);
        for (size_t p = 0; p < 2; ++p)
            for (size_t i = 0; i < 8; ++i) fprintf(d->out, "%04x", original->buttons[p][i]);
        for (size_t p = 0; p < 2; ++p)
            for (size_t i = 0; i < sizeof original->names[p]; ++i)
                fprintf(d->out, "%02x", (unsigned char)original->names[p][i]);
        fputc('\n', d->out);
    }
    return !ferror(d->out);
}

bool demo_record_session(Demo *d, const LinkSettings *s, const LinkOriginal *original, const char *directory,
                         uint32_t music_seed)
{
    /* Exact sessions use the card's autoload and autosave. */
    unsigned state = DEMO_CARD_AUTO | (directory ? 1 : 0);
    uint8_t card[CARD_GAME_BYTES];
    size_t bytes = 0;
    if (directory) {
        struct stat st;
        if (!stat(directory, &st) && S_ISREG(st.st_mode)) {
            uint8_t image[MC_SIZE];
            CardImageFile game;
            if (!mc_read(directory, image)) return false;
            if (mc_find(image, CARD_GAME_FILE, &game)) {
                state = DEMO_CARD_AUTO | 2;
                bytes = game.size < sizeof card ? game.size : sizeof card;
                for (size_t i = 0; i < bytes; i += MC_BLOCK)
                    memcpy(card + i, image + game.blocks[i / MC_BLOCK] * MC_BLOCK,
                           bytes - i < MC_BLOCK ? bytes - i : MC_BLOCK);
            }
        } else {
            char path[1100];
            if (snprintf(path, sizeof path, "%s/%s", directory, CARD_GAME_FILE) >= (int)sizeof path)
                return false;
            FILE *in = fopen(path, "rb");
            if (in) {
                state = DEMO_CARD_AUTO | 2;
                bytes = fread(card, 1, sizeof card, in);
                const bool ok = !ferror(in);
                fclose(in);
                if (!ok) return false;
            } else if (errno != ENOENT) {
                return false;
            }
        }
    }
    d->indexed = true;
    return write_session(d, s, original, state, card, bytes, music_seed);
}

static const char *const race_modes[] = {
    [LINK_RACE_SINGLE] = "single-race", [LINK_RACE_TRIAL] = "time-trial",
    [LINK_RACE_TOURNAMENT] = "tournament", [LINK_RACE_CHALLENGE] = "challenge",
};
static const char *const race_leagues[] = {"classic", "wipeout", "prototype"};
static const char *const race_speeds[] = {"vector", "venom", "rapier", "phantom"};
/* Circuit IDs, not the order in the Wipeout track picker. */
static const char *const race_tracks[] = {
    NULL, "porto-kora", "sampa-run", "hi-fumii", "p-mar-project", "stanza-inter", "mega-mall", "manor-top", "terminal",
    "prototype-1", "prototype-2", "prototype-3", "prototype-4", "prototype-5", "prototype-6",
    "talons-reach", "altima-vii", "sagarmatha", "phenitia-park", "terramax", "gare-d-europa", "odessa-keys", "arridos-iv",
};
static const char *const race_teams[] = {
    "feisar", "qirex", "ag-systems", "auricom", "pirhana", "assegai", "goteki-45", "icaras",
    [LINK_RACE_NO_TEAM] = "-",
};
#define ARRAY_LEN(a) (sizeof(a) / sizeof *(a))

static bool valid_race_selection(const LinkRaceSetup *r)
{
    return r->mode && r->mode < ARRAY_LEN(race_modes) && r->league < ARRAY_LEN(race_leagues) &&
           r->speed < ARRAY_LEN(race_speeds) && r->track && r->track < ARRAY_LEN(race_tracks) &&
           r->team[0] < LINK_RACE_NO_TEAM && r->team[1] <= LINK_RACE_NO_TEAM &&
           r->entrants >= (r->team[1] == LINK_RACE_NO_TEAM ? 1u : 2u) &&
           r->entrants <= (r->team[1] == LINK_RACE_NO_TEAM ? 12u : 8u) &&
           (r->mode == LINK_RACE_TOURNAMENT ? r->round < LINK_RACE_ROUNDS && r->entrants == 8 : !r->round) &&
           (r->mode == LINK_RACE_CHALLENGE ? r->league != LINK_RACE_PROTOTYPE && r->challenge_kind < 4 &&
                                            r->challenge_slot < 8 : !r->challenge_kind && !r->challenge_slot) &&
           (r->mode != LINK_RACE_TRIAL || (r->entrants == 2 && r->team[1] == LINK_RACE_NO_TEAM)) &&
           !(r->rules & ~LINK_RACE_RULES);
}

bool demo_race_valid(const LinkRaceSetup *r)
{
    return valid_race_selection(r) && r->page <= 1 && r->pal_phase < PSX_FRAME_PAL_DEN &&
           (r->ghost_bytes ? r->mode == LINK_RACE_TRIAL && r->ghost_bytes >= LINK_TRIAL_IMAGE_BYTES &&
               r->ghost_bytes <= LINK_TRIAL_MAX_BYTES && (r->ghost_bytes - LINK_TRIAL_IMAGE_BYTES) % LINK_TRIAL_POSE_BYTES == 0
               : !(r->rules & LINK_RACE_DETACHED_GHOST));
}

static bool write_race(Demo *d, const LinkRaceSetup *r, const uint8_t *ghost)
{
    d->race = *r;
    fprintf(d->out, "race %s %s %s %s %s %s grid %u round %u challenge %u %u rules %x\n",
            race_modes[r->mode], race_leagues[r->league], race_speeds[r->speed], race_tracks[r->track],
            race_teams[r->team[0]], race_teams[r->team[1]], r->entrants, r->round + 1,
            r->challenge_kind, r->challenge_slot, r->rules);
    fputs("# seeds GRID MASTER PICKUP QUERY EFFECTS; display page and fractional PAL phase at the line\n", d->out);
    fprintf(d->out, "seeds %08x %08x %08x %08x %08x page %u pal %u\n",
            r->grid_seed, r->master_seed, r->pickup_seed, r->query_seed, r->effects_seed, r->page, r->pal_phase);
    for (size_t i = 0; i < r->ghost_bytes;) {
        fputs("ghost ", d->out);
        const size_t end = r->ghost_bytes - i < 96 ? r->ghost_bytes : i + 96;
        for (; i < end; ++i) fprintf(d->out, "%02x", ghost[i]);
        fputc('\n', d->out);
    }
    return !ferror(d->out);
}

bool demo_record_race(Demo *d, const LinkSettings *s, const LinkRaceSetup *r, const uint8_t *ghost)
{
    return demo_race_valid(r) && write_session(d, s, &r->original, 0, NULL, 0, 0) && write_race(d, r, ghost);
}

static bool copy_stream(FILE *in, FILE *out);

Demo *demo_rerecord(const Demo *source)
{
    if (demo_session(source) < 0) return NULL;
    Demo *d = demo_create(NULL);
    if (!d) return NULL;
    /* Use the original boot state, not the replay's writable card or the
     * viewer's current settings. A race starts at the line, not at boot. */
    d->indexed = source->indexed;
    if (!write_session(d, &source->session, &source->original, source->card_state,
                       source->card, source->card_bytes, source->music_seed) ||
        (source->race.mode && !write_race(d, &source->race, source->ghost)) ||
        (source->index && !copy_stream(source->index, d->out))) {
        demo_close(d);
        return NULL;
    }
    demo_record_pads(d, source->pads);
    return d;
}

void demo_record_resume(Demo *d, const LinkRaceResume *resume)
{
    d->resume = *resume;
}

const LinkRaceSetup *demo_race_setup(const Demo *d)
{
    return d && d->race.mode ? &d->race : NULL;
}

bool demo_frame_hidden(const Demo *d, bool entered, const LinkFrame *frame)
{
    return d && ((d->race.mode && (!entered || frame->loading)) ||
                 frame->pause_picture || (frame->phase == PHASE_RACE && frame->halt == 1));
}

const uint8_t *demo_race_ghost(const Demo *d)
{
    return d->ghost;
}

LinkSettings demo_settings(const Demo *d)
{
    return d->session;
}

void demo_apply_profile(Demo *d, const LinkSettings *profile)
{
    /* A run carries a complete port snapshot, even when only the bindings
     * changed. Keep its input layout, menu protocol and field ordering. */
    const uint32_t mask = LINK_SETTINGS_SIM_RATE | LINK_SETTINGS_SIM_MASK | LINK_SETTINGS_INPUT_LAG |
        LINK_SETTINGS_INPUT_LAG_ORIGINAL | LINK_SETTINGS_R_PROJECTION | LINK_SETTINGS_R_VSYNC_OFF |
        LINK_SETTINGS_PRESENTATION | LINK_SETTINGS_PRESENTATION_ORIGINAL | LINK_SETTINGS_MUSIC |
        LINK_SETTINGS_FULLSCREEN | LINK_SETTINGS_TURBO;
    for (size_t i = 0; i <= d->run_n; ++i) {
        LinkSettings *s = i ? &d->runs[i - 1].settings : &d->session;
        s->flags = (s->flags & ~mask) | (profile->flags & mask);
        s->race_timing = profile->race_timing;
        s->scale = profile->scale;
        s->aspect = profile->aspect;
        s->dither = profile->dither;
        s->draw_distance = profile->draw_distance;
        s->r_resolution = profile->r_resolution;
        s->r_box = profile->r_box;
        s->r_fps = profile->r_fps;
        s->r_box_limit = profile->r_box_limit;
        if (s->video_preset) s->video_preset = profile->video_preset;
    }
}

bool demo_indexed(const Demo *d)
{
    return d && d->indexed;
}

int demo_session(const Demo *d)
{
    return d && d->session.flags ? (int)d->card_state : -1;
}

LinkOriginal demo_original(const Demo *d)
{
    return d ? d->original : (LinkOriginal){0};
}

uint32_t demo_music_seed(const Demo *d)
{
    return d ? d->music_seed : 0;
}

bool demo_restore_card(const Demo *d, const char *file)
{
    FILE *out = fopen(file, "wb");
    if (!out) return false;
    const bool ok = !d->card_bytes || fwrite(d->card, 1, d->card_bytes, out) == d->card_bytes;
    return fclose(out) == 0 && ok;
}

void demo_record_pads(Demo *d, unsigned pads)
{
    if (pads == 2) fputs("pads 2\n", d->out);
}

static void print_pad(FILE *out, const char *what, uint32_t pad)
{
    fprintf(out, pad >> 16 ? "%s %08x" : "%s %04x", what, pad);
}

/* Translate each port independently. Unmapped pad bits need a raw hold;
 * unassigned bits in an action run make that run invalid. */
static bool translate_actions(uint32_t input, uint32_t *output, bool encode)
{
    _Static_assert(RACE_ACTIONS <= 16, "two action masks in one word");
    *output = 0;
    for (unsigned a = 0; input && a < RACE_ACTIONS; ++a) {
        const uint32_t action = 1u << a, pad = race_action_pad[a];
        const uint32_t from = encode ? pad : action, to = encode ? action : pad;
        if (input & from) *output |= to;
        if (input & (from << 16)) *output |= to << 16;
        input &= ~(from | (from << 16));
    }
    return input == 0;
}

static bool write_hold(FILE *out, const Demo *d)
{
    uint32_t actions;
    if (d->race_actions && translate_actions(d->pad, &actions, true))
        print_pad(out, "actions", actions);
    else
        print_pad(out, "hold", d->pad);
    if (fprintf(out, " %u", d->count) < 0) return false;
    const LinkControllers *p = &d->controllers;
    if (!d->session.flags && (p->axes[0] || p->axes[1]))
        return fprintf(out, " %08x %08x\n", p->axes[0], p->axes[1]) >= 0;
    if (p->airbrakes)
        return fprintf(out, " %08x %08x %x %08x\n", p->axes[0], p->axes[1], p->rumble, p->airbrakes) >= 0;
    if ((p->axes[0] || p->axes[1] || p->rumble) &&
        fprintf(out, " %08x %08x %x", p->axes[0], p->axes[1], p->rumble) < 0) return false;
    return fputc('\n', out) != EOF;
}

static void flush_hold(Demo *d)
{
    if (d->count) write_hold(d->out, d);
    d->count = 0;
}

void demo_start_text(char text[DEMO_START_TEXT], const LinkStart *start)
{
    int n = snprintf(text, DEMO_START_TEXT, "%llu",
                     (unsigned long long)start->instructions_hi << 32 | start->instructions_lo);
    for (unsigned i = 0; i < LINK_START_WORDS; i++)
        n += snprintf(text + n, DEMO_START_TEXT - (size_t)n, " %u", start->word[i]);
}

void demo_record_part(Demo *d, DemoPart part, uint32_t frame, uint32_t clock, const LinkStart *start)
{
    flush_hold(d);
    if (part != DEMO_RACE) fprintf(d->out, "sync menu %u\n", frame);
    else if (!start) fprintf(d->out, "sync race %u %u\n", frame, clock);
    else {
        char text[DEMO_START_TEXT];
        demo_start_text(text, start);
        fprintf(d->out, "sync race %u %u %s\n", frame, clock, text);
    }
    d->rec_part = part;
    d->screen_written = false;
}

void demo_record(Demo *d, LinkPhase phase, uint32_t screen, uint32_t pad, LinkControllers controllers)
{
    if ((d->rec_part == DEMO_MENU && phase != PHASE_MENU) || (d->rec_part == DEMO_RACE && phase != PHASE_RACE)) {
        d->idle = pad;
        d->idle_pending = true;
        return;
    }
    if (d->rec_part == DEMO_MENU && (!d->screen_written || screen != d->screen)) {
        flush_hold(d);
        fprintf(d->out, "screen %08x\n", screen);
        d->screen = screen;
        d->screen_written = true;
    }
    if (d->idle_pending) {
        flush_hold(d);
        print_pad(d->out, "idle", d->idle);
        fputc('\n', d->out);
        d->idle_pending = false;
    }
    if (pad != d->pad || memcmp(&d->controllers, &controllers, sizeof controllers)) flush_hold(d);
    d->pad = pad;
    d->controllers = controllers;
    d->count++;
}

void demo_record_check(Demo *d, uint32_t frame, uint64_t hash)
{
    flush_hold(d);
    fprintf(d->out, "check %u %016llx\n", frame, (unsigned long long)hash);
}

/* Written when learnt, ahead of the hold still open, which stays one run. */
void demo_record_first(Demo *d, uint32_t clock)
{
    fprintf(d->out, "first %u\n", clock);
}

void demo_record_early(Demo *d, uint32_t restart, uint32_t early)
{
    const char *next = early == LINK_EARLY_NEXT ? " next" : "";
    if (restart) fprintf(d->out, "early%s restart %u\n", next, restart);
    else fprintf(d->out, "early%s\n", next);
}

void demo_record_second(Demo *d, uint32_t restart, uint32_t second)
{
    const char *sample = second == LINK_SECOND_SAMPLE ? " sample" : "";
    if (restart) fprintf(d->out, "second late%s restart %u\n", sample, restart);
    else fprintf(d->out, "second late%s\n", sample);
}

void demo_record_begun(Demo *d)
{
    fputs("begun\n", d->out);
}

/* dev: harness bits (wipe/dev.h) for the words recorded after them. */
void demo_record_dev(Demo *d, uint32_t bits)
{
    if (bits == d->dev) return;
    flush_hold(d);
    fprintf(d->out, "dev %x\n", bits);
    d->dev = bits;
}

/* The snapshot bytes each controls layout records. */
enum { OLD_MAP_ROWS = 15 };

static size_t input_menu_size(uint32_t inputs)
{
    if (inputs & LINK_INPUT_MAPPINGS) return sizeof(LinkInputMenu);
    if (inputs & LINK_INPUT_SPLIT_BINDINGS) return offsetof(LinkInputMenu, map_labels);
    return inputs & LINK_INPUT_DEVICE_LABELS ? offsetof(LinkInputMenu, axis_labels) : offsetof(LinkInputMenu, clear);
}

void demo_record_input_menu(Demo *d, const LinkInputMenu *menu)
{
    static const LinkInputMenu empty = {0};
    if (!menu) menu = &empty;
    if (!memcmp(&d->input_menu, menu, sizeof *menu)) return;
    flush_hold(d);
    d->input_menu = *menu;
    fputs("controls ", d->out);
    if (menu == &empty) {
        fputs("-\n", d->out);
        return;
    }
    static const char digits[] = "0123456789abcdef";
    const unsigned char *bytes = (const unsigned char *)menu;
    char hex[2 * sizeof *menu + 1];
    const bool legacy = (d->session.input_devices & LINK_INPUT_MAPPINGS) && menu->legacy_hotkeys;
    const size_t size = input_menu_size(d->session.input_devices);
    size_t used = 0;
    for (size_t i = 0; i < size; i++) {
        unsigned char value = bytes[i];
        if (legacy) {
            /* Keep old tapes byte-for-byte: omit the extra rows from each
             * page and don't serialize the decoder's layout marker. */
            if (i == offsetof(LinkInputMenu, legacy_hotkeys)) value = 0;
            if (i >= offsetof(LinkInputMenu, map_labels) &&
                (i - offsetof(LinkInputMenu, map_labels)) % sizeof menu->map_labels[0] >=
                    OLD_MAP_ROWS * sizeof menu->map_labels[0][0]) continue;
        }
        hex[used++] = digits[value >> 4];
        hex[used++] = digits[value & 15];
    }
    hex[used++] = '\n';
    fwrite(hex, 1, used, d->out);
}

static void record_settings(Demo *d, const LinkSettings *settings)
{
    if (memcmp(&d->session, settings, sizeof *settings)) {
        flush_hold(d);
        d->session = *settings;
        fputs("port ", d->out);
        print_settings(d->out, settings);
        print_video_settings(d->out, settings);
    }
}

static uint32_t record_field(Demo *d, uint32_t pad, bool race_actions, LinkControllers controllers,
                             uint32_t dev, const uint8_t text[LINK_TEXT_KEYS], uint32_t tap)
{
    demo_record_dev(d, dev);
    if (d->race_actions != race_actions) {
        flush_hold(d);
        d->race_actions = race_actions;
    }
    const bool has_text = text && text[0];
    if (!has_text && !tap && !d->resume.update) {
        demo_record(d, PHASE_ELSEWHERE, NO_SCREEN, pad, controllers);
        return ++d->words;
    }
    /* A tap, typed keys and a resume belong to this field alone. */
    flush_hold(d);
    if (tap) fprintf(d->out, "menu-tap %x\n", tap);
    if (has_text) {
        fputs("text", d->out);
        for (unsigned i = 0; i < LINK_TEXT_KEYS && text[i]; ++i) fprintf(d->out, " %02x", text[i]);
        fputc('\n', d->out);
    }
    if (d->resume.update) {
        const LinkRaceResume *r = &d->resume;
        fprintf(d->out, "resume %u held %08x controls %x %x dim %d %d\n",
                r->update, r->held, r->controls[0], r->controls[1], r->dim, r->dim_step);
        d->resume.update = 0;
    }
    demo_record(d, PHASE_ELSEWHERE, NO_SCREEN, pad, controllers);
    flush_hold(d);
    return ++d->words;
}

uint32_t demo_rerecord_field(Demo *d, const DemoCursor *cursor)
{
    /* A port change can alter the byte layout of the controls snapshot. */
    record_settings(d, &cursor->settings);
    demo_record_input_menu(d, cursor->input_menu);
    if (cursor->resume) demo_record_resume(d, cursor->resume);
    return record_field(d, cursor->held, cursor->race_actions, cursor->controllers,
                        cursor->dev, cursor->text, cursor->menu_tap);
}

uint32_t demo_record_field(Demo *d, uint32_t pad, LinkControllers controllers, uint32_t dev,
                           const LinkSettings *settings, const uint8_t text[LINK_TEXT_KEYS])
{
    record_settings(d, settings);
    return record_field(d, pad, false, controllers, dev, text, 0);
}

uint32_t demo_record_menu_field(Demo *d, LinkControllers controllers, uint32_t dev,
                                const LinkSettings *settings, const uint8_t text[LINK_TEXT_KEYS], uint32_t tap)
{
    record_settings(d, settings);
    return record_field(d, 0, false, controllers, dev, text, tap);
}

uint32_t demo_record_race_field(Demo *d, uint32_t pad, LinkControllers controllers, uint32_t dev,
                                const LinkSettings *settings, const uint8_t text[LINK_TEXT_KEYS])
{
    record_settings(d, settings);
    return record_field(d, pad, true, controllers, dev, text, 0);
}

bool demo_record_mark_fast(Demo *d, DemoMark *mark)
{
    /* The stream position includes buffered output. Flush only when branching. */
    if (ferror(d->out)) return false;
    const long at = ftell(d->out);
    if (at < 0) return false;
    *mark = (DemoMark){ at, d->rec_part, d->screen, d->screen_written, d->idle_pending,
                        d->race_actions, d->pad, d->idle, d->count, d->dev, d->words,
                        d->session, d->controllers, d->input_menu, d->resume };
    return true;
}

bool demo_record_mark(Demo *d, DemoMark *mark)
{
    return !fflush(d->out) && demo_record_mark_fast(d, mark);
}

bool demo_record_rewind(Demo *d, const DemoMark *mark)
{
    if (fflush(d->out) || ftruncate(fileno(d->out), mark->offset) || fseek(d->out, mark->offset, SEEK_SET))
        return false;
    d->rec_part = mark->part;
    d->screen = mark->screen;
    d->screen_written = mark->screen_written;
    d->idle_pending = mark->idle_pending;
    d->race_actions = mark->race_actions;
    d->pad = mark->pad;
    d->idle = mark->idle;
    d->count = mark->count;
    d->dev = mark->dev;
    d->words = mark->words;
    d->session = mark->settings;
    d->controllers = mark->controllers;
    d->input_menu = mark->input_menu;
    d->resume = mark->resume;
    return true;
}

static bool copy_stream(FILE *in, FILE *out)
{
    if (ferror(in) || fflush(in)) return false;
    const off_t end = ftello(in);
    if (end < 0 || fseeko(in, 0, SEEK_SET)) return false;
    char buf[65536];
    bool ok = true;
    for (off_t off = 0; ok && off < end;) {
        size_t want = end - off < (off_t)sizeof buf ? (size_t)(end - off) : sizeof buf;
        ok = fread(buf, 1, want, in) == want && fwrite(buf, 1, want, out) == want;
        off += (off_t)want;
    }
    /* The recording carries on from where it was. */
    return !fseeko(in, end, SEEK_SET) && ok;
}

/* Copy the anonymous or explicit recording, including its pending hold. */
static bool copy_recording(const Demo *d, FILE *out)
{
#ifdef SHIP_LAB
    if (!d->out) return d->source && copy_stream(d->source, out);
#endif
    return copy_stream(d->out, out) && (!d->count || write_hold(out, d));
}

/* Inline blocks make the ordinary byte-offset rewind mark sufficient:
 * rewinding across a finish truncates the block and its ordinal together. */
bool demo_index_race(Demo *session, Demo *race)
{
    if (!demo_indexed(session) || !session->out || !demo_race_setup(race) || !race->out || !race->words)
        return false;
    flush_hold(race);
    if (ferror(race->out) || fseeko(race->out, 0, SEEK_SET)) return false;
    FILE *out = session->out;
    fputs(INDEX_BEGIN, out);
    char line[TAPE_LINE];
    while (fgets(line, sizeof line, race->out)) {
        if (line[0] == '#') continue;
        fputs("#|", out);
        fputs(line, out);
    }
    if (ferror(race->out) || fseeko(race->out, 0, SEEK_END)) return false;
    return fputs(INDEX_END, out) >= 0 && !ferror(out);
}

static bool save_recording(const Demo *d, char *tmp, const char *path, bool replace)
{
    int fd = mkstemp(tmp);
    if (fd < 0) return false;
    FILE *out = fdopen(fd, "wb");
    bool ok = out && copy_recording(d, out);
    if (out) ok = fclose(out) == 0 && ok;
    else close(fd);
    if (ok && replace) ok = ship_file_replace(tmp, path);
    else if (ok) {
#if defined(_WIN32) || defined(__SWITCH__)
        /* Windows and Horizon rename without replacing an existing file. */
        ok = rename(tmp, path) == 0;
#else
        ok = link(tmp, path) == 0;
        /* exFAT and FAT cards have no hard links: rename, but never over an existing file. */
        if (!ok && errno != EEXIST && access(path, F_OK) != 0 && errno == ENOENT) ok = rename(tmp, path) == 0;
#endif
    }
    unlink(tmp);
    return ok;
}

bool demo_record_copy(const Demo *d, const char *path)
{
    /* --replay and --record may name the same file. */
    char tmp[1100];
    return snprintf(tmp, sizeof tmp, "%s.XXXXXX", path) < (int)sizeof tmp &&
           save_recording(d, tmp, path, true);
}

bool demo_publish(Demo *d, const char *directory, char *path, size_t capacity)
{
    struct timespec now;
    struct tm date;
    char stamp[24], tmp[1100];
    const LinkRaceSetup *r = &d->race;
    const bool split = r->team[1] != LINK_RACE_NO_TEAM;
    const char *mode = split && r->mode == LINK_RACE_SINGLE ? "two-player" : race_modes[r->mode];
    if (clock_gettime(CLOCK_REALTIME, &now) || !localtime_r(&now.tv_sec, &date) ||
        !strftime(stamp, sizeof stamp, "%Y-%m-%d_%H-%M-%S", &date) ||
        snprintf(path, capacity, "%s/%s.%09ld-%s-%s-%s-%s%s%s.dmo", directory, stamp, now.tv_nsec,
                 mode, race_leagues[r->league], race_tracks[r->track], race_teams[r->team[0]],
                 split ? "-" : "", split ? race_teams[r->team[1]] : "") >= (int)capacity ||
        snprintf(tmp, sizeof tmp, "%s/.pending.XXXXXX", directory) >= (int)sizeof tmp)
        return false;
    return save_recording(d, tmp, path, false);
}

void demo_close(Demo *d)
{
    if (!d) return;
    if (d->out) {
        flush_hold(d);
        fclose(d->out);
    }
    if (d->index) fclose(d->index);
#ifdef SHIP_LAB
    if (d->source) fclose(d->source);
#endif
    free(d->card);
    free(d->ghost);
    free(d->runs);
    free(d->menus);
    free(d->resumes);
    free(d->parts);
    free(d->checks);
    free(d->restarts);
    free(d);
}

/* ---- playback ----------------------------------------------------------- */

static bool add_part(Demo *d, DemoPart kind)
{
    if (!grow((void **)&d->parts, &d->part_cap, d->part_n + 1, sizeof *d->parts)) return false;
    d->parts[d->part_n++] = (Part){ .kind = kind, .first = d->run_n };
    return true;
}

static bool read_card_line(Demo *d, const char *hex)
{
    const size_t chars = strcspn(hex, "\r\n");
    if ((d->card_state & DEMO_CARD_MASK) != 2 || chars == 0 || chars % 2 ||
        d->card_bytes + chars / 2 > CARD_GAME_BYTES)
        return false;
    if (!d->card && !(d->card = malloc(CARD_GAME_BYTES))) return false;
    for (size_t i = 0; i < chars; i += 2) {
        unsigned byte = 0;
        for (unsigned n = 0; n < 2; ++n) {
            const unsigned c = (unsigned char)hex[i + n];
            if (c >= '0' && c <= '9') byte = byte * 16 + c - '0';
            else if (c >= 'a' && c <= 'f') byte = byte * 16 + c - 'a' + 10;
            else return false;
        }
        d->card[d->card_bytes++] = (uint8_t)byte;
    }
    return true;
}

static bool hex_bytes(const char **text, uint8_t *out, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        const unsigned hi = (unsigned char)(*text)[0];
        if (!isxdigit(hi)) return false;
        const unsigned lo = (unsigned char)(*text)[1];
        if (!isxdigit(lo)) return false;
        out[i] = (uint8_t)((hi <= '9' ? hi - '0' : (hi | 32) - 'a' + 10) * 16 +
                           (lo <= '9' ? lo - '0' : (lo | 32) - 'a' + 10));
        *text += 2;
    }
    return true;
}

/* These IDs are local to the format; the file carries the names. */
static unsigned race_id(const char *name, const char *const *names, unsigned count)
{
    for (unsigned i = 0; i < count; ++i)
        if (names[i] && !strcmp(names[i], name)) return i;
    return UINT32_MAX;
}

static bool read_race_line(LinkRaceSetup *r, const char *text)
{
    char mode[24], league[24], speed[24], track[24], team[2][24];
    int used = 0;
    if (r->mode ||
        sscanf(text, "%23s %23s %23s %23s %23s %23s grid %u round %u challenge %u %u rules %x %n",
               mode, league, speed, track, team[0], team[1], &r->entrants, &r->round,
               &r->challenge_kind, &r->challenge_slot, &r->rules, &used) != 11 ||
        !used || text[used] || !r->round || r->round > LINK_RACE_ROUNDS)
        return false;
    r->mode = race_id(mode, race_modes, ARRAY_LEN(race_modes));
    r->league = race_id(league, race_leagues, ARRAY_LEN(race_leagues));
    r->speed = race_id(speed, race_speeds, ARRAY_LEN(race_speeds));
    r->track = race_id(track, race_tracks, ARRAY_LEN(race_tracks));
    for (unsigned i = 0; i < 2; ++i) r->team[i] = race_id(team[i], race_teams, ARRAY_LEN(race_teams));
    --r->round;
    return true;
}

bool demo_recording_path(char *path, size_t size, const char *directory, const char *name)
{
    const size_t n = strlen(name);
    if (n <= 4 || n >= LINK_RECORDING_NAME || strpbrk(name, "/\\:") || strcmp(name + n - 4, ".dmo"))
        return false;
    const int length = snprintf(path, size, "%s/%s", directory, name);
    return length >= 0 && (size_t)length < size;
}

bool demo_race_preview(const char *path, LinkRaceSetup *race)
{
    FILE *file = fopen(path, "r");
    if (!file) return false;
    *race = (LinkRaceSetup){0};
    char text[512];
    bool session = false, valid = false;
    while (fgets(text, sizeof text, file)) {
        if (text[0] == '#') continue;
        if (!session && !strncmp(text, "session ", 8)) {
            unsigned card;
            session = sscanf(text + 8, "%*u %*u %*u %*u %*u %*u %*u %u", &card) == 1 && !card;
            if (!session) break;
        } else if (session && !strncmp(text, "original ", 9)) {
            continue;
        } else {
            valid = session && !strncmp(text, "race ", 5) && read_race_line(race, text + 5) &&
                    valid_race_selection(race);
            break;
        }
    }
    fclose(file);
    return valid;
}

static bool read_ghost_line(Demo *d, const char *hex)
{
    const size_t chars = strcspn(hex, "\r\n"), bytes = chars / 2;
    if (!chars || chars % 2 || bytes > LINK_TRIAL_MAX_BYTES - d->race.ghost_bytes ||
        !grow((void **)&d->ghost, &d->ghost_cap, d->race.ghost_bytes + bytes, 1) ||
        !hex_bytes(&hex, d->ghost + d->race.ghost_bytes, bytes))
        return false;
    d->race.ghost_bytes += (uint32_t)bytes;
    return true;
}

static bool read_original_line(Demo *d, const char *text)
{
    LinkOriginal *o = &d->original;
    int used = 0;
    if (o->present || sscanf(text, "%u %n", &o->present, &used) != 1 || !o->present ||
        o->present & ~LINK_ORIGINAL_ALL)
        return false;
    const char *hex = text + used;
    uint8_t buttons[32];
    if (!hex_bytes(&hex, o->value, sizeof o->value) || !hex_bytes(&hex, buttons, sizeof buttons) ||
        !hex_bytes(&hex, (uint8_t *)o->names, sizeof o->names))
        return false;
    for (size_t i = 0; i < 16; ++i)
        o->buttons[i / 8][i % 8] = (uint16_t)(buttons[i * 2] << 8 | buttons[i * 2 + 1]);
    return strspn(hex, "\r\n") == strlen(hex);
}

static bool valid_input_label(const char *text, size_t cap)
{
    for (size_t i = 0; i < cap; i++) {
        const char c = text[i];
        if (!c) return true;
        if (!(c >= 'A' && c <= 'Z') && !(c >= '0' && c <= '9') &&
            c != ' ' && c != '/' && c != '-') return false;
    }
    return false;
}

static bool read_input_menu(Demo *d, const char *text, uint32_t *current, uint32_t inputs)
{
    const size_t len = strcspn(text, "\r\n");
    if (len == 1 && *text == '-') {
        *current = 0;
        return true;
    }
    LinkInputMenu menu = {0};
    const size_t size = input_menu_size(inputs);
    const bool mappings = inputs & LINK_INPUT_MAPPINGS;
    /* The first mapping layout had 15 rows per page. Decode each page at
     * its own stride and preserve the old Reset/Done positions on replay. */
    const size_t prefix = offsetof(LinkInputMenu, map_labels);
    const size_t old_page = OLD_MAP_ROWS * sizeof menu.map_labels[0][0];
    if (mappings && len == 2 * (prefix + LINK_MAP_PAGES * old_page)) {
        if (!hex_bytes(&text, (uint8_t *)&menu, prefix)) return false;
        for (unsigned p = 0; p < LINK_MAP_PAGES; ++p)
            if (!hex_bytes(&text, (uint8_t *)menu.map_labels[p], old_page)) return false;
        menu.legacy_hotkeys = 1;
    } else if (len != 2 * size || !hex_bytes(&text, (uint8_t *)&menu, size)) return false;
    if (menu.status > LINK_CAPTURE_CONFLICT || menu.port >= (mappings ? LINK_MAP_PAGES : 2) ||
        (mappings ? menu.kind && menu.kind != LINK_BIND_MAP :
         menu.kind >= (inputs & LINK_INPUT_UNIFIED_BINDINGS ? LINK_BIND_COMMAND_KINDS : LINK_BIND_KINDS)) ||
        menu.action >= (mappings ? (menu.legacy_hotkeys ? OLD_MAP_ROWS : LINK_MAP_ROWS) : RACE_ACTIONS) ||
        !valid_input_label(menu.candidate, sizeof menu.candidate))
        return false;
    for (unsigned page = 0; page < LINK_MAP_PAGES; page++)
        for (unsigned row = 0; row < LINK_MAP_ROWS; row++)
            for (unsigned s = 0; s < LINK_MAP_SLOTS; s++)
                if (!valid_input_label(menu.map_labels[page][row][s], LINK_INPUT_LABEL)) return false;
    if ((inputs & LINK_INPUT_ADAPTIVE_PORTS) && (menu.port_features & ~LINK_PORT_FEATURES)) return false;
    for (unsigned i = 0; i < LINK_PAD_SLOTS; i++)
        if (!valid_input_label(menu.devices[i], LINK_PAD_LABEL)) return false;
    for (unsigned p = 0; p < 2; p++) {
        if (menu.choice[p] > LINK_PAD_FIRST + LINK_PAD_SLOTS || menu.active[p] >= LINK_PAD_FIRST + LINK_PAD_SLOTS)
            return false;
        if (!valid_input_label(menu.clear[p], LINK_INPUT_LABEL) || !valid_input_label(menu.cancel[p], LINK_INPUT_LABEL))
            return false;
        for (unsigned k = 0; k < LINK_BIND_KINDS; k++)
            for (unsigned a = 0; a < RACE_ACTIONS; a++)
                if (!valid_input_label(k == LINK_BIND_AXIS ? menu.axis_labels[p][a] : menu.labels[p][k][a], LINK_INPUT_LABEL)) return false;
    }
    if (!grow((void **)&d->menus, &d->menu_cap, d->menu_n + 1, sizeof *d->menus)) return false;
    d->menus[d->menu_n++] = menu;
    *current = (uint32_t)d->menu_n;
    return true;
}

static bool valid_settings(const LinkSettings *s)
{
    const uint32_t max = s->flags & LINK_SETTINGS_VIDEO_V2 ? SCALE_MAX : SCALE_RECORDED_MAX;
    const uint32_t inputs = s->input_devices;
    const unsigned p1 = inputs & LINK_INPUT_DEVICE_MASK;
    const unsigned p2 = (inputs >> LINK_INPUT_DEVICE_BITS) & LINK_INPUT_DEVICE_MASK;
    const unsigned player_layout = LINK_INPUT_ACTION_MENU | LINK_INPUT_CONTROL_SETUP | LINK_INPUT_PLAYER_BRAKES;
    const bool player_brakes = (inputs & ~(LINK_INPUT_BRAKE_VALUES | LINK_INPUT_DEVICE_LABELS |
                                         LINK_INPUT_ADAPTIVE_PORTS | LINK_INPUT_SPLIT_BINDINGS |
                                         LINK_INPUT_UNIFIED_BINDINGS | LINK_INPUT_RETAIL_TRIAL |
                                         LINK_INPUT_PAIRED_AXES | LINK_INPUT_SIM_LOCKED |
                                         LINK_INPUT_FIXED_DISPLAY | LINK_INPUT_TOUCH | LINK_INPUT_TOUCH_OPTIONS |
                                         LINK_INPUT_OSD_MASK | LINK_INPUT_CLASSIC_OPTION |
                                         LINK_INPUT_RETIRED_CLASSIC_BACKGROUND | LINK_INPUT_MAPPINGS |
                                         ((inputs & LINK_INPUT_MAPPINGS) ?
                                          LINK_INPUT_COMPACT_MENU | LINK_INPUT_VIDEO_V3 | LINK_INPUT_PLAYER_MENU |
                                          LINK_INPUT_RECORDING_MODES | ((inputs & LINK_INPUT_RECORDING_MODES)
                                              ? LINK_INPUT_RECORDING_OFF : 0) : 0))) == player_layout &&
        (!(inputs & LINK_INPUT_RETIRED_CLASSIC_BACKGROUND) || (inputs & LINK_INPUT_CLASSIC_OPTION)) &&
        link_osd_mode(s) < OSD_MODES &&
        ((inputs & LINK_INPUT_TOUCH) ? link_touch_overlay(inputs) < TOUCH_OVERLAY_COUNT
                                    : !(inputs & LINK_INPUT_TOUCH_OPTIONS)) &&
        (link_settings_brakes(s, 0) & LINK_BRAKE_FEEDBACK_MASK) != LINK_BRAKE_FEEDBACK_MASK &&
        (link_settings_brakes(s, 1) & LINK_BRAKE_FEEDBACK_MASK) != LINK_BRAKE_FEEDBACK_MASK;
    const bool valid_inputs = player_brakes || (inputs & ~LINK_INPUT_CONTROL_SETUP) == LINK_INPUT_ACTION_MENU ||
        (inputs < 2 * LINK_INPUT_DEVICE_SELECT && p1 < INPUT_DEVICE_COUNT && p2 < INPUT_DEVICE_COUNT);
    const unsigned preset = s->video_preset & ~VIDEO_HAS_CUSTOM;
    if (s->video_preset && (preset < VIDEO_CLASSIC || preset > VIDEO_CUSTOM)) return false;
    return s->rewind_mode <= LINK_REWIND_ON && s->race_timing <= LINK_TIMING_SIMULATION &&
           (s->flags & LINK_SETTINGS_ENABLED) &&
           s->scale <= max && s->aspect <= ASPECT_OFF &&
           s->dither <= COLOUR_TRUE && (s->draw_distance <= SCENE_DRAW_ALL || s->draw_distance == SCENE_DRAW_ORIGINAL) &&
           s->r_resolution <= R_SCALE_MAX && s->r_box <= R_SCALE_MAX &&
           s->r_fps < R_FPS_COUNT && s->r_box_limit <= R_SCALE_MAX &&
           valid_inputs && ((s->flags & LINK_SETTINGS_SIM_MASK) >> LINK_SETTINGS_SIM_SHIFT) <= LINK_RACE_MAX_STEPS;
}

/* Keep only the header for listing, or stream the block verbatim into a
 * scratch file for full-session rerecord. Never decode unselected inputs. */
static bool skip_race(FILE *f, FILE *index, LinkRaceSetup *setup)
{
    char line[TAPE_LINE + 2];
    if (index && fputs(INDEX_BEGIN, index) < 0) return false;
    while (fgets(line, sizeof line, f)) {
        if (index && fputs(line, index) < 0) return false;
        if (!strcmp(line, INDEX_END)) return !setup || valid_race_selection(setup);
        if (strncmp(line, "#|", 2)) return false;
        if (setup && !strncmp(line + 2, "race ", 5) && !read_race_line(setup, line + 7)) return false;
    }
    return false;
}

static Demo *load_tape(FILE *f, const char *path, bool embedded, char *err, size_t len)
{
#ifdef SHIP_LAB
    const off_t start = ftello(f);
#endif
    Demo *d = calloc(1, sizeof *d);
    bool ok = d && add_part(d, DEMO_BOOT);
    uint32_t screen = NO_SCREEN, line = 0, words = 0;
    uint32_t idle = 0, kept = 0, dev = 0;
    bool has_idle = false, missed = false;
    bool infer_first = false;
    uint8_t keys[LINK_TEXT_KEYS] = {0};
    bool has_keys = false;
    uint32_t resume = 0;
    uint32_t tap = 0;
    bool seeded = false;
    LinkSettings current = {0};
    uint32_t input_menu = 0;
    char buffer[TAPE_LINE + 2];
    bool ended = false;
    unsigned n = 0;
    while (ok && fgets(buffer, sizeof buffer, f)) {
        const char *text = buffer;
        if (embedded) {
            if (!strcmp(text, INDEX_END)) {
                ended = true;
                break;
            }
            if (strncmp(text, "#|", 2)) {
                ok = false;
                break;
            }
            text += 2;
        }
        n++;
        unsigned a, b;
        LinkControllers controllers = {0};
        unsigned long long h;
        int fields;
        Part *part = &d->parts[d->part_n - 1];
        if (!strcmp(text, INDEX_HEADER)) {
            ok = !embedded && !d->indexed && !d->session.flags && !words;
            d->indexed = true;
        } else if (!strcmp(text, INDEX_BEGIN)) {
            if (d->indexed && !d->index) d->index = ship_tmpfile();
            ok = d->index && skip_race(f, d->index, NULL);
        } else if (!strcmp(text, INDEX_END) || !strncmp(text, "#|", 2)) {
            ok = false;
        }
        if (text[0] == '#') continue;
        const bool actions = !strncmp(text, "actions ", 8);
        if (!strncmp(text, "session ", 8)) {
            LinkSettings *s = &d->session;
            ok = !d->run_n && !s->flags && d->part_n == 1 &&
                 sscanf(text + 8, "%u %u %u %u %u %u %u %u %u %u %u %u %u %u", &s->flags, &s->scale, &s->aspect,
                        &s->dither, &s->draw_distance, &s->r_resolution, &s->r_box, &d->card_state,
                        &s->r_fps, &s->r_box_limit, &s->input_devices, &s->video_preset, &s->race_timing,
                        &s->rewind_mode) >= 8 &&
                 valid_settings(s) &&
                 (d->card_state & DEMO_CARD_MASK) <= 2 && d->card_state <= (DEMO_CARD_AUTO | 2);
            current = *s;
        } else if (!strncmp(text, "music-seed ", 11)) {
            const char *seed = text + 11;
            uint8_t bytes[4];
            ok = d->session.flags && !d->run_n && d->part_n == 1 && !d->music_seed &&
                 hex_bytes(&seed, bytes, sizeof bytes) && strspn(seed, "\r\n") == strlen(seed);
            if (ok) {
                d->music_seed = (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 |
                                (uint32_t)bytes[2] << 8 | bytes[3];
                ok = d->music_seed != 0;
            }
        } else if (!strncmp(text, "card ", 5)) {
            ok = !d->run_n && d->part_n == 1 && read_card_line(d, text + 5);
        } else if (!strncmp(text, "original ", 9)) {
            ok = d->session.flags && !d->run_n && d->part_n == 1 && read_original_line(d, text + 9);
        } else if (!strncmp(text, "race ", 5)) {
            ok = d->session.flags && !d->card_state && !d->run_n && d->part_n == 1 &&
                 read_race_line(&d->race, text + 5);
        } else if (!strncmp(text, "seeds ", 6)) {
            LinkRaceSetup *r = &d->race;
            int used = 0;
            ok = r->mode && !seeded && !d->run_n &&
                 sscanf(text + 6, "%x %x %x %x %x page %u pal %u %n", &r->grid_seed, &r->master_seed,
                        &r->pickup_seed, &r->query_seed, &r->effects_seed, &r->page, &r->pal_phase, &used) == 7 &&
                 used && !text[6 + used];
            seeded = ok;
        } else if (!strncmp(text, "ghost ", 6)) {
            ok = d->race.mode == LINK_RACE_TRIAL && !d->run_n && read_ghost_line(d, text + 6);
        } else if (!strncmp(text, "resume ", 7)) {
            LinkRaceResume r;
            int used = 0;
            ok = d->race.mode && !resume &&
                 sscanf(text + 7, "%u held %x controls %x %x dim %d %d %n",
                        &r.update, &r.held, &r.controls[0], &r.controls[1], &r.dim, &r.dim_step, &used) == 6 &&
                 used && !text[7 + used] && r.update && r.dim >= 0 && r.dim <= 32 &&
                 r.dim_step >= -8 && r.dim_step <= 8 &&
                 grow((void **)&d->resumes, &d->resume_cap, d->resume_n + 1, sizeof *d->resumes);
            if (ok) {
                d->resumes[d->resume_n++] = r;
                resume = (uint32_t)d->resume_n;
            }
        } else if (!strncmp(text, "port ", 5)) {
            current.r_fps = R_FPS_DISPLAY;
            current.r_box_limit = 0;
            current.input_devices = 0;
            current.video_preset = 0;
            current.race_timing = LINK_TIMING_RETAIL;
            current.rewind_mode = LINK_REWIND_UNAVAILABLE;
            ok = d->session.flags &&
                 sscanf(text + 5, "%u %u %u %u %u %u %u %u %u %u %u %u %u", &current.flags, &current.scale,
                        &current.aspect, &current.dither, &current.draw_distance, &current.r_resolution,
                        &current.r_box, &current.r_fps, &current.r_box_limit, &current.input_devices,
                        &current.video_preset, &current.race_timing, &current.rewind_mode) >= 7 && valid_settings(&current);
        } else if (!strncmp(text, "controls ", 9)) {
            ok = (current.input_devices & LINK_INPUT_ACTION_MENU) != 0 &&
                 read_input_menu(d, text + 9, &input_menu, current.input_devices);
        } else if (sscanf(text, "sync menu %u", &a) == 1) {
            if (d->session.flags) { ok = false; break; }
            ok = add_part(d, DEMO_MENU);
            screen = NO_SCREEN;
            has_idle = false;
        } else if (sscanf(text, "sync race %u", &a) == 1) {
            if (d->session.flags) { ok = false; break; }
            ok = add_part(d, DEMO_RACE);
            int used = 0;
            if (ok && sscanf(text, "sync race %*u %u", &b) == 1) d->parts[d->part_n - 1].late = b == 0;
            infer_first = false;
            if (ok && sscanf(text, "sync race %*u %*u %llu%n", &h, &used) == 1) {
                LinkStart start = { (uint32_t)h, (uint32_t)(h >> 32), { 0 } };
                unsigned i = 0;
                for (int more; i < LINK_START_WORDS && sscanf(text + used, "%u%n", &b, &more) == 1; used += more)
                    start.word[i++] = b;
                if (i == LINK_START_WORDS) {
                    Part *race = &d->parts[d->part_n - 1];
                    race->start = start;
                    infer_first = race->late;
                }
            }
            line = a;
            has_idle = false;
        } else if (sscanf(text, "first %u", &a) == 1 && part->kind == DEMO_RACE) {
            /* Zero at the line can be a sample between clearing the clock
             * and advancing it. If the next field already saw update two,
             * delaying G would make it skip an input the recording used. */
            part->late = part->late && a < 8;
            infer_first = false;
        } else if (sscanf(text, "screen %x", &a) == 1) {
            screen = a;
        } else if (sscanf(text, "idle %x", &a) == 1) {
            idle = a;
            has_idle = true;
        } else if (sscanf(text, "miss %x", &a) == 1) {
            kept = a;
            missed = true;
        } else if (sscanf(text, "pads %u", &a) == 1 && (a == 1 || a == 2)) {
            d->pads = a;
        } else if (sscanf(text, "dev %x", &a) == 1) { /* dev: */
#ifndef SHIP_LAB
            /* A controller disconnect is ordinary input. State injections
             * require the harness; ignoring them would silently change the race. */
            if (a & ~DEV_UNPLUG_MASK) {
                snprintf(err, len, "%s:%u: recording requires the developer build", path, n);
                demo_close(d);
                return NULL;
            }
#endif
            dev = a;
        } else if (!strncmp(text, "menu-tap ", 9)) {
            char extra;
            ok = d->session.flags && !d->race.mode && !tap && sscanf(text + 9, "%x %c", &a, &extra) == 1 &&
                 a >> 8 && (a & 255) && (a & 255) <= LINK_MENU_TARGETS;
            if (ok) tap = a;
        } else if (!strncmp(text, "text ", 5)) {
            const char *at = text + 5;
            unsigned key;
            int used;
            memset(keys, 0, sizeof keys);
            ok = d->session.flags != 0;
            for (unsigned i = 0; ok && sscanf(at, "%x%n", &key, &used) == 1; at += used, ++i) {
                ok = i < LINK_TEXT_KEYS && (key == '\b' || key == '\n' || (key >= ' ' && key < 0x7f));
                if (ok) keys[i] = (uint8_t)key;
            }
            has_keys = keys[0] != 0;
            ok = ok && has_keys;
            if (!ok) break;
        } else if ((fields = sscanf(text, actions ? "actions %x %u %x %x %x %x" : "hold %x %u %x %x %x %x",
                                   &a, &b, &controllers.axes[0], &controllers.axes[1],
                                   &controllers.rumble, &controllers.airbrakes)) >= 2 && b) {
            if (actions && (!d->session.flags || (d->pads != 2 && a >> 16) || !translate_actions(a, &a, false))) {
                ok = false;
                break;
            }
            const unsigned ports = d->pads == 2 ? 3 : 1;
            ok = (fields == 2 || ((d->session.flags ? fields >= 4 : fields == 4) &&
                 ((!controllers.axes[1] && !(controllers.airbrakes >> 16)) || ports == 3) &&
                 !(controllers.rumble & ~ports))) &&
                 b <= WORDS_MAX - words && (!has_keys || b == 1) && (!resume || b == 1) &&
                 (!tap || (b == 1 && !a && !actions && !missed)) &&
                 grow((void **)&d->runs, &d->run_cap, d->run_n + 2, sizeof *d->runs);
            if (!ok) break;
            words += b;
            uint32_t at = part->kind == DEMO_MENU ? screen : NO_SCREEN;
            if (part->kind == DEMO_RACE) part->frames += b;
            if (missed) {
                d->runs[d->run_n++] = (Run){ .screen = at, .count = 1, .pad = kept, .idle = idle,
                    .has_idle = has_idle, .dev = dev, .settings = current };
                has_idle = missed = false;
                if (!--b) continue;
            }
            d->runs[d->run_n++] = (Run){ .screen = at, .count = b, .pad = a, .idle = idle, .has_idle = has_idle,
                .race_actions = actions, .dev = dev, .settings = current, .controllers = controllers, .input_menu = input_menu };
            has_idle = false;
            if (has_keys) memcpy(d->runs[d->run_n - 1].text, keys, sizeof keys);
            d->runs[d->run_n - 1].resume = resume;
            d->runs[d->run_n - 1].menu_tap = tap;
            tap = 0;
            has_keys = false;
            resume = 0;
        } else if (sscanf(text, "check %u %llx", &a, &h) == 2 && a > line &&
                   (d->session.flags || part->kind == DEMO_RACE)) {
            ok = grow((void **)&d->checks, &d->check_cap, d->check_n + 1, sizeof *d->checks);
            if (!ok) break;
            uint32_t k = d->session.flags ? a : a - line - 1;
            /* Older E tapes lack `first`. A skipped word puts the label
             * one past the scheduled field. Use only the first check, in
             * the opening interval, before restart setup can shift it. */
            if (infer_first) {
                if (k >= 1 && k <= DEMO_CHECK_EVERY && k == part->frames && a % DEMO_CHECK_EVERY == 0)
                    part->late = false;
                infer_first = false;
            }
            if (d->session.flags && (a != words || (d->check_n && k <= d->checks[d->check_n - 1].k))) {
                ok = false;
                break;
            }
            d->checks[d->check_n++] = (Check){ d->part_n - 1, k, h };
            if (part->frames < k + 1) part->frames = k + 1;
        } else if ((sscanf(text, "early restart %u", &a) == 1 || sscanf(text, "early next restart %u", &a) == 1) && a) {
            RestartTiming *r = restart_timing(d, a);
            ok = r != NULL;
            if (ok) r->early = strncmp(text, "early next", 10) ? LINK_EARLY_SAME : LINK_EARLY_NEXT;
        } else if ((sscanf(text, "second late restart %u", &a) == 1 ||
                    sscanf(text, "second late sample restart %u", &a) == 1) && a) {
            RestartTiming *r = restart_timing(d, a);
            ok = r != NULL;
            if (ok) r->second = strncmp(text, "second late sample", 18) ? LINK_SECOND_CLOCK : LINK_SECOND_SAMPLE;
        } else if (!strcmp(text, "early\n") && part->kind == DEMO_RACE) {
            part->early = LINK_EARLY_SAME;
            part->late = false; /* `early` already implies two updates by race frame 0. */
        } else if (!strcmp(text, "early next\n") && part->kind == DEMO_RACE) {
            part->early = LINK_EARLY_NEXT;
            part->late = false;
        } else if (!strcmp(text, "second late\n") && part->kind == DEMO_RACE) {
            part->second = LINK_SECOND_CLOCK;
        } else if (!strcmp(text, "second late sample\n") && part->kind == DEMO_RACE) {
            part->second = LINK_SECOND_SAMPLE;
        } else if (!strcmp(text, "begun\n") && part->kind == DEMO_RACE) {
            part->begun = true;
        }
    }
    /* Never treat a short read as a complete tape for in-place rerecording. */
    if (ferror(f) || (d && d->index && fflush(d->index))) {
        snprintf(err, len, "cannot read %s", path);
        demo_close(d);
        return NULL;
    }
    if (!ok || tap || (embedded && (!ended || !d->race.mode)) ||
        (d->indexed && (!d->session.flags || d->race.mode))) {
        snprintf(err, len, "%s:%u: invalid or oversized demo", path, n);
        demo_close(d);
        return NULL;
    }
    if (!d->pads) d->pads = 1;
    if (d->race.mode && (!seeded || resume || !d->run_n || d->part_n != 1 || !demo_race_valid(&d->race) ||
                         (d->race.team[1] != LINK_RACE_NO_TEAM && d->pads != 2))) {
        snprintf(err, len, "%s: invalid race setup", path);
        demo_close(d);
        return NULL;
    }
    d->race.original = d->original;
    for (size_t i = 0; i < d->run_n && d->pads == 1; i++)
        if (d->runs[i].pad >> 16 || d->runs[i].idle >> 16) {
            snprintf(err, len, "%s: a second controller's buttons without `pads 2`", path);
            demo_close(d);
            return NULL;
        }
    if (!d->run_n && !d->check_n) {
        snprintf(err, len, "%s: no recorded input", path);
        demo_close(d);
        return NULL;
    }
#ifdef SHIP_LAB
    if (d->race.mode) {
        const off_t end = ftello(f);
        d->source = ship_tmpfile();
        bool saved = d->source && start >= 0 && end >= 0 && !fseeko(f, start, SEEK_SET);
        while (saved && fgets(buffer, sizeof buffer, f)) {
            if (embedded && !strcmp(buffer, INDEX_END)) break;
            saved = fputs(buffer + (embedded ? 2 : 0), d->source) >= 0;
        }
        if (!saved || ferror(f) || ftello(f) != end || fflush(d->source)) {
            snprintf(err, len, "cannot retain race from %s", path);
            demo_close(d);
            return NULL;
        }
    }
#endif
    d->words = words;
    return d;
}

Demo *demo_play_copy(Demo *race, char *err, size_t len)
{
    if (!demo_race_setup(race) || !race->out) {
        snprintf(err, len, "not a recorded race");
        return NULL;
    }
    flush_hold(race);
    FILE *f = race->out;
    if (ferror(f) || fseeko(f, 0, SEEK_SET)) {
        snprintf(err, len, "cannot rewind recorded race");
        return NULL;
    }
    Demo *d = load_tape(f, "recorded race", false, err, len);
    if (fseeko(f, 0, SEEK_END)) {
        snprintf(err, len, "cannot restore recorded race");
        demo_close(d);
        return NULL;
    }
    return d;
}

/* Stop at the selected block, or list all complete blocks. */
static bool scan_index(FILE *f, const char *path, uint32_t number, FILE *out, char *err, size_t len)
{
    char line[TAPE_LINE + 2];
    bool indexed = false;
    uint32_t count = 0;
    while (fgets(line, sizeof line, f)) {
        if (!strcmp(line, INDEX_HEADER)) {
            if (indexed) goto invalid;
            indexed = true;
        } else if (!strcmp(line, INDEX_BEGIN)) {
            if (!indexed || count == UINT32_MAX) goto invalid;
            if (++count == number) return true;
            LinkRaceSetup r = {0};
            if (!skip_race(f, NULL, out ? &r : NULL)) goto invalid;
            if (out && fprintf(out, "%u: %s %s %s %s %s %s round %u\n", count,
                               race_modes[r.mode], race_leagues[r.league], race_speeds[r.speed],
                               race_tracks[r.track], race_teams[r.team[0]], race_teams[r.team[1]], r.round + 1) < 0)
                goto invalid;
        } else if (!strcmp(line, INDEX_END) || !strncmp(line, "#|", 2)) {
            goto invalid;
        }
    }
    if (ferror(f)) goto invalid;
    if (!indexed) snprintf(err, len, "%s: not an indexed session", path);
    else if (!out) snprintf(err, len, "%s: race %u not found (%u completed)", path, number, count);
    else {
        if (!count && fputs("No completed races.\n", out) < 0) goto invalid;
        return true;
    }
    return false;
invalid:
    snprintf(err, len, "%s: cannot read race index", path);
    return false;
}

bool demo_list_races(const char *path, FILE *out, char *err, size_t len)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(err, len, "cannot read %s", path);
        return false;
    }
    bool ok = scan_index(f, path, 0, out, err, len);
    fclose(f);
    return ok;
}

static Demo *load_file(const char *path, uint32_t number, char *err, size_t len)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        snprintf(err, len, "cannot read %s", path);
        return NULL;
    }
    Demo *d = NULL;
    if (!number || scan_index(f, path, number, NULL, err, len))
        d = load_tape(f, path, number != 0, err, len);
    if (fclose(f)) {
        snprintf(err, len, "cannot read %s", path);
        demo_close(d);
        return NULL;
    }
    return d;
}

Demo *demo_load(const char *path, char *err, size_t len)
{
    return load_file(path, 0, err, len);
}

Demo *demo_load_race(const char *path, uint32_t number, char *err, size_t len)
{
    if (!number) {
        snprintf(err, len, "race numbers start at 1");
        return NULL;
    }
    return load_file(path, number, err, len);
}

uint32_t demo_words(const Demo *d)
{
    return d->words;
}

unsigned demo_pads(const Demo *d)
{
    return d->pads;
}

LinkStart demo_race_start(const Demo *d, uint32_t n)
{
    for (size_t p = 0; p < d->part_n; p++)
        if (d->parts[p].kind == DEMO_RACE && !n--) return d->parts[p].start;
    return (LinkStart){ 0 };
}

uint32_t demo_race_early(const Demo *d, uint32_t n)
{
    for (size_t p = 0; p < d->part_n; p++)
        if (d->parts[p].kind == DEMO_RACE && !n--) return d->parts[p].early;
    return LINK_EARLY_NONE;
}

uint32_t demo_race_second(const Demo *d, uint32_t n)
{
    for (size_t p = 0; p < d->part_n; p++)
        if (d->parts[p].kind == DEMO_RACE && !n--) return d->parts[p].second;
    return LINK_SECOND_NONE;
}

bool demo_race_late(const Demo *d, uint32_t n)
{
    for (size_t p = 0; p < d->part_n; p++)
        if (d->parts[p].kind == DEMO_RACE && !n--) return d->parts[p].late;
    return false;
}

bool demo_race_begun(const Demo *d, uint32_t n)
{
    for (size_t p = 0; p < d->part_n; p++)
        if (d->parts[p].kind == DEMO_RACE && !n--) return d->parts[p].begun;
    return false;
}

uint32_t demo_restart_early(const Demo *d, uint32_t restart)
{
    for (size_t i = 0; i < d->restart_n; i++)
        if (d->restarts[i].restart == restart) return d->restarts[i].early;
    return LINK_EARLY_NONE;
}

uint32_t demo_restart_second(const Demo *d, uint32_t restart)
{
    for (size_t i = 0; i < d->restart_n; i++)
        if (d->restarts[i].restart == restart) return d->restarts[i].second;
    return LINK_SECOND_NONE;
}

static size_t part_end(const Demo *d, size_t p)
{
    return p + 1 < d->part_n ? d->parts[p + 1].first : d->run_n;
}

bool demo_part_over(const Demo *d, const DemoCursor *c)
{
    return c->part >= d->part_n || c->run >= part_end(d, c->part);
}

bool demo_has_next_part(const Demo *d, const DemoCursor *c)
{
    return c->part + 1 < d->part_n;
}

/* Whether this pad was given on that screen: a press still held when the
 * screen changed was made, whatever is left of it. */
static bool spent_on(const DemoCursor *c, uint32_t screen, uint32_t pad)
{
    if (screen != c->spent_screen) return false;
    for (unsigned i = 0; i < c->spent_n; i++)
        if (c->spent[i] == pad) return true;
    return false;
}

static void drop_run(const Demo *d, DemoCursor *c)
{
    const Run *r = &d->runs[c->run];
    if (r->pad && r->screen != NO_SCREEN && !spent_on(c, r->screen, r->pad)) c->skipped++;
    c->run++;
    c->used = 0;
}

static bool screen_later(const Demo *d, size_t from, size_t end, uint32_t screen)
{
    for (size_t i = from + 1; i < end; i++)
        if (d->runs[i].screen == screen) return true;
    return false;
}

void demo_enter(const Demo *d, DemoCursor *c, DemoPart part)
{
    size_t next = c->part + 1;
    while (next < d->part_n && d->parts[next].kind != part) next++;
    size_t to = next < d->part_n ? d->parts[next].first : d->run_n;
    while (c->run < to) drop_run(d, c);
    c->part = next;
    c->race_frames = 0;
    /* The first front-end screen ID can differ from the recording's. Keep
     * its first menu block available until the machine shows a screen the
     * recording actually knows. */
    c->menu_alias = 0xFFFFFFFFu;
    if (next < d->part_n && d->parts[next].kind == DEMO_MENU && c->run < part_end(d, next))
        c->menu_alias = d->runs[c->run].screen;
}

/* A press waits for its screen, and a machine that moves on to a screen the
 * recording reaches later drops it.  Moves on, not merely shows one: back from
 * a race the front end still names its last screen until it loads the next.
 * A frame that takes nothing -- a load, or a screen this machine is slower to
 * leave than the recording's was -- holds what the recording says was held
 * there, or else what the input either side has in common, so a button held
 * across it is not pressed twice. */
uint32_t demo_pad(const Demo *d, DemoCursor *c, LinkPhase phase, uint32_t screen)
{
    bool moved = phase == PHASE_MENU && screen != c->screen;
    if (phase == PHASE_MENU) c->screen = screen;
    const Run *take = NULL;
    c->dev = 0; /* dev: */
    c->controllers = (LinkControllers){0};
    c->input_menu = NULL;
    memset(c->text, 0, sizeof c->text);
    c->menu_tap = 0;
    c->resume = NULL;
    if (c->part < d->part_n) {
        DemoPart kind = d->parts[c->part].kind;
        size_t end = part_end(d, c->part);
        if (kind == DEMO_BOOT) {
            if (c->run < end) take = &d->runs[c->run];
        } else if (kind == DEMO_RACE && phase == PHASE_RACE) {
            c->race_frames++;
            if (c->run >= end) return c->held = 0;
            take = &d->runs[c->run];
        } else if (kind == DEMO_MENU && phase == PHASE_MENU && screen == NO_SCREEN) {
            /* Race exit before the front end names a screen: nothing is
             * held, as after the race part's last run. */
            return c->held = 0;
        } else if (kind == DEMO_MENU && phase == PHASE_MENU) {
            bool alias = c->menu_alias != 0xFFFFFFFFu;
            if (alias) {
                /* E's language page is screen 1; a recording that starts its
                 * menu at screen 0 has no word for it.  Give that page its
                 * local X without spending the screen-0 block: spending it
                 * here advances the cursor through every later screen and
                 * leaves ship selection with X already held. */
                if (screen == 1 && c->menu_alias == 0) {
                    c->held = PAD_CROSS;
                    return c->held;
                }
                for (size_t i = c->run; i < end; i++)
                    if (d->runs[i].screen == screen) {
                        alias = false;
                        c->menu_alias = 0xFFFFFFFFu;
                        break;
                    }
            }
            while (moved && !alias && c->run < end && d->runs[c->run].screen != screen && screen_later(d, c->run, end, screen))
                drop_run(d, c);
            if (c->run < end && (d->runs[c->run].screen == screen || alias)) {
                take = &d->runs[c->run];
                if (screen != c->spent_screen) {
                    c->spent_screen = screen;
                    c->spent_n = 0;
                }
                if (!spent_on(c, screen, take->pad) && c->spent_n < sizeof c->spent / sizeof *c->spent)
                    c->spent[c->spent_n++] = take->pad;
            }
        }
    }
    if (take) {
        c->held = take->pad;
        c->dev = take->dev; /* dev: */
        c->controllers = take->controllers;
        if (d->session.flags) {
            c->settings = take->settings;
            c->race_actions = take->race_actions;
            if (take->input_menu) c->input_menu = &d->menus[take->input_menu - 1];
            memcpy(c->text, take->text, sizeof c->text);
            c->menu_tap = take->menu_tap;
            c->resume = take->resume ? &d->resumes[take->resume - 1] : NULL;
            c->words++;
        }
        if (++c->used == take->count) {
            c->run++;
            c->used = 0;
        }
        return c->held;
    }
    if (c->run >= d->run_n) return c->held = 0;
    const Run *next = &d->runs[c->run];
    c->held = next->has_idle && !c->used ? next->idle : c->held & next->pad;
    return c->held;
}

bool demo_skip(const Demo *d, DemoCursor *c)
{
    if (c->part >= d->part_n || d->parts[c->part].kind != DEMO_RACE) return true;
    c->race_frames++;
    if (c->run >= part_end(d, c->part)) return c->held == 0;
    const Run *r = &d->runs[c->run];
    bool same = r->pad == c->held && !memcmp(&r->controllers, &c->controllers, sizeof r->controllers);
    if (++c->used == r->count) {
        c->run++;
        c->used = 0;
    }
    return same;
}

bool demo_check(const Demo *d, const DemoCursor *c, uint32_t k, uint64_t *hash)
{
    size_t lo = 0, hi = d->check_n;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        const Check *m = &d->checks[mid];
        if (m->part < c->part || (m->part == c->part && m->k < k)) lo = mid + 1;
        else hi = mid;
    }
    if (lo == d->check_n || d->checks[lo].part != c->part || d->checks[lo].k != k) return false;
    *hash = d->checks[lo].hash;
    return true;
}

bool demo_over(const Demo *d, const DemoCursor *c)
{
    if (c->part >= d->part_n) return true;
    if (c->part + 1 < d->part_n) return false;
    const Part *p = &d->parts[c->part];
    return p->kind == DEMO_RACE ? c->race_frames >= p->frames : c->run >= d->run_n;
}

uint32_t demo_check_count(const Demo *d)
{
    return (uint32_t)d->check_n;
}
