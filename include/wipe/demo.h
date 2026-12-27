/* Recorded input, as text:
 *
 *   hold PAD FRAMES          PAD (pad.h bits, hex) held for FRAMES frames;
 *                            its upper half is port 1's buttons
 *   hold PAD FRAMES AXES0 AXES1
 *                            optional packed stick bytes for both ports (hex);
 *                            0 means digital, as for a hold with no axes
 *   pads 2                   a second controller is plugged in (port 1);
 *                            without it only port 0 is, and PAD has no
 *                            upper half
 *   sync menu FRAME          the recording machine reached a menu on FRAME
 *   screen ID                the presses after it were made on screen ID
 *   sync race FRAME CLOCK [START]
 *                            it reached the line on FRAME, the race clock at
 *                            CLOCK; START is how E entered the race: its
 *                            clock ticks, then LinkStart's words
 *   first CLOCK             race clock one field after a zero-clock line;
 *                            4 means one update, 8 means two already ran
 *   early [next] [restart R] E's third update in the race since the last
 *                            `sync race`, or since in-race restart R (as
 *                            LinkFrame counts them), started the field after
 *                            its second (below); `next`: the second drew and
 *                            committed its sound the field after the first
 *   second late [sample] [restart R]
 *                            the same race's second update started the field
 *                            after the first update's next (its third kept
 *                            its field); `sample`: that field passed before
 *                            the second's sample (80123250), not after it
 *   begun                    the race since the last `sync race` started
 *                            (8012324c) the field before its line
 *   check FRAME HASH         its picture on FRAME
 *   dev BITS                 dev: harness bits (wipe/dev.h) from the next hold
 *                            on, for race frames only
 *   text KEY...              native sessions: the next hold's one field also
 *                            typed these keys (hex, LinkAsk.text), which a
 *                            replay sends again
 *
 * The holds before the first sync are one word a frame from boot.  After a
 * `sync menu` a press is keyed to the screen it was made on, so a machine that
 * loads at another pace makes the same choices; after a `sync race` it is one
 * word for each race frame from the line.  Race frames count racing turns: an
 * in-race restart's setup takes none.  The game updates every second
 * field, and loading decides whether its first race update comes two fields
 * after the line or one: race frames count as if two, so a machine whose
 * update came a field early skips one word there.  Menus and races may follow
 * each other any number of times.  Frames spent loading take no input: a
 * machine keeps holding what the input either side of them has in common.
 * Loading may take any time, so START is a record of E's entry, not a target;
 * G takes only its display page parity and the opening update
 * timings (`first`, `early` and `second late`), which follow E's CPU
 * and GPU time on the first pictures after the line or a
 * restart (wipe/link.h). */
/* Native session recordings (--record) instead play one exact worker input
 * per request to G, including boot, with no E compensation or menu/race
 * alignment. Their `session` includes the card and initial settings;
 * `music-seed` preserves the boot playlist state, or is absent for a
 * deterministic PAL-counter seed. `port` changes settings for the next run,
 * and `check` names a request by its count from boot (one per PAL field in
 * Stock PAL). The settings carry the Simulation Rate and Input Lag each
 * request was sent with, which playback sends again: a race recorded at a
 * detached rate replays at that rate. `actions MASK REQUESTS` uses one bit per
 * RaceAction (the existing enum values are wire IDs), with port 2 in the upper
 * half. Menus and old recordings use `hold` with pad bits instead. Either run
 * can append both ports' packed stick samples, rumble capability mask and
 * proportional airbrakes.
 * `# indexed-session 1` enables the race capture clock even if no race
 * finishes. Each `# begin-race` … `# end-race` block contains a complete
 * independent native race tape with each line prefixed by `#|`.
 *
 * Native auto-recordings carry one race. `race` names the mode, league,
 * class, track and teams; `seeds` preserves the grid/start RNGs and page.
 * Tournament `points` are points per racer in previous rounds. Optional
 * `ghost` hex lines carry the loaded time trial only, not a game save.
 * `resume N …` calls the normal pause exit on the next request's Nth pause
 * update, with its control history and dimmer but no menu button presses.
 * Words and checks start at the line, after loading, not at boot. */
#ifndef WIPE_DEMO_H
#define WIPE_DEMO_H

#include "wipe/link.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Legacy checks are scheduled by machine field, labelled by race frame. */
#define DEMO_CHECK_EVERY 97

typedef enum { DEMO_BOOT, DEMO_MENU, DEMO_RACE } DemoPart;

typedef struct Demo Demo;

/* One machine's way through a recording. */
typedef struct {
    size_t   part, run;
    uint32_t used;             /* frames of `run` spent */
    uint32_t race_frames;      /* race words spent in this part */
    uint32_t held;             /* the last pad given (port 1 in the upper half) */
    uint32_t screen;           /* the screen its last menu frame showed */
    uint32_t menu_alias;       /* first recorded menu screen, if this machine's ID differs */
    uint32_t spent_screen;
    uint32_t spent[8];         /* pads given on spent_screen */
    unsigned spent_n;
    unsigned skipped;          /* menu presses never made: the screen went by */
    uint32_t dev;              /* dev: DEV_* bits of the word demo_pad last gave */
    uint32_t words;            /* native sessions: the words given so far */
    bool     race_actions;     /* this request came from actions, not a raw hold */
    LinkSettings settings;     /* for native sessions only */
    LinkControllers controllers; /* the last field's sticks and native extras */
    const LinkInputMenu *input_menu; /* exact replay, NULL when not shown */
    uint8_t text[LINK_TEXT_KEYS]; /* for native sessions only: keys typed on the last word */
    uint32_t menu_tap;         /* one touch activation on the last word */
    const LinkRaceResume *resume;  /* a race demo's pause exit on this request */
} DemoCursor;

/* A place in a recording, including any input not yet written. */
typedef struct {
    long     offset;
    DemoPart part;
    uint32_t screen;
    bool     screen_written, idle_pending, race_actions;
    uint32_t pad, idle, count, dev, words;
    LinkSettings settings;
    LinkControllers controllers;
    LinkInputMenu input_menu;
    LinkRaceResume resume;
} DemoMark;

Demo *demo_load(const char *path, char *err, size_t len);
bool demo_indexed(const Demo *d);
/* Embedded races are numbered from 1, in finish order. Neither operation
 * loads the session's controls, card or checks. */
Demo *demo_load_race(const char *path, uint32_t number, char *err, size_t len);
bool demo_list_races(const char *path, FILE *out, char *err, size_t len);
/* Both leave the completed recording available for publication. */
bool demo_index_race(Demo *session, Demo *race);
Demo *demo_play_copy(Demo *race, char *err, size_t len);
/* Input requests in a native tape or writer, including a pending hold. */
uint32_t demo_words(const Demo *d);
/* Apply the viewer's profile without changing recorded controls or boot state. */
void demo_apply_profile(Demo *d, const LinkSettings *profile);
/* The browser reads only the header for listing, and loads the full tape on play. */
bool demo_race_preview(const char *path, LinkRaceSetup *race);
bool demo_recording_path(char *path, size_t size, const char *directory, const char *name);
/* A NULL path records into an anonymous temporary stream. */
Demo *demo_create(const char *path);
/* Start a new recording from a native session or saved race, then record each
 * consumed request. The caller supplies fresh picture checks from playback. */
Demo *demo_rerecord(const Demo *source);
uint32_t demo_rerecord_field(Demo *d, const DemoCursor *cursor);
/* Native session recordings carry the initial port settings and card.
 * Race demos use the same input words, but carry no card.
 * Card state: -1 legacy demo, else 0 no card, 1 empty card, 2 game file,
 * plus DEMO_CARD_AUTO when G loads the card at boot and saves it on change. */
enum { DEMO_CARD_MASK = 3, DEMO_CARD_AUTO = 4 };
int demo_session(const Demo *d);
/* `original`: the game options G is asked to take at startup; present 0 for none. */
bool demo_record_session(Demo *d, const LinkSettings *settings, const LinkOriginal *original,
                         const char *card_directory, uint32_t music_seed);
/* The recorded game options, all zero for recordings without them. */
LinkOriginal demo_original(const Demo *d);
/* The initial playlist state, or zero for recordings without one. */
uint32_t demo_music_seed(const Demo *d);
bool demo_restore_card(const Demo *d, const char *file);
/* The same selection, timing and ghost size constraints as a race header. */
bool demo_race_valid(const LinkRaceSetup *race);
/* Writes the race header and any time-trial ghost before its input words. */
bool demo_record_race(Demo *d, const LinkSettings *settings, const LinkRaceSetup *race, const uint8_t *ghost);
/* Attach the pause exit to the next recorded request. */
void demo_record_resume(Demo *d, const LinkRaceResume *resume);
/* The race selection, or NULL for a legacy or exact-session recording. */
const LinkRaceSetup *demo_race_setup(const Demo *d);
const uint8_t *demo_race_ghost(const Demo *d);
/* Hidden playback fields still consume their inputs, without presentation or
 * wall-clock pacing. NULL is live play; only race-only tapes skip loading. */
bool demo_frame_hidden(const Demo *d, bool entered, const LinkFrame *frame);
/* The settings a native session starts with. */
LinkSettings demo_settings(const Demo *d);
/* `text`: the keys typed this request (LinkAsk.text), zero after the last.
 * Returns the request's count from boot, which its `check` names. */
uint32_t demo_record_field(Demo *d, uint32_t pad, LinkControllers controllers, uint32_t dev,
                           const LinkSettings *settings, const uint8_t text[LINK_TEXT_KEYS]);
uint32_t demo_record_menu_field(Demo *d, LinkControllers controllers, uint32_t dev,
                                const LinkSettings *settings, const uint8_t text[LINK_TEXT_KEYS], uint32_t tap);
/* Like demo_record_field, but the pad came from the assigned race controls. */
uint32_t demo_record_race_field(Demo *d, uint32_t pad, LinkControllers controllers, uint32_t dev,
                                const LinkSettings *settings, const uint8_t text[LINK_TEXT_KEYS]);
/* Record the controller UI snapshot sent with the next field, or NULL
 * outside the controller menus. Only changes are written. */
void demo_record_input_menu(Demo *d, const LinkInputMenu *menu);
/* Publishes a completed race with a dated filename in `directory`, which must exist. */
bool demo_publish(Demo *d, const char *directory, char *path, size_t capacity);
/* Controllers plugged in: 2 after `pads 2`, else 1. */
unsigned demo_pads(const Demo *d);
/* Finishes a recording. */
void  demo_close(Demo *d);

/* `start`: how I entered this race, or NULL. */
void demo_record_part(Demo *d, DemoPart part, uint32_t frame, uint32_t clock, const LinkStart *start);
void demo_record_first(Demo *d, uint32_t clock);
/* Written once, before any input, when a second controller is plugged in. */
void demo_record_pads(Demo *d, unsigned pads);
/* A frame's input, with where the machine was when it read it. */
void demo_record(Demo *d, LinkPhase phase, uint32_t screen, uint32_t pad, LinkControllers controllers);
void demo_record_check(Demo *d, uint32_t frame, uint64_t hash);
/* The current race's, or restart `restart`'s (nonzero), third update started
 * the field after its second, as LINK_EARLY_* `early` says. */
void demo_record_early(Demo *d, uint32_t restart, uint32_t early);
/* The current race's, or restart `restart`'s, second update came a field
 * late, as LINK_SECOND_* `second` says. */
void demo_record_second(Demo *d, uint32_t restart, uint32_t second);
/* The current race's start (8012324c) ran the field before its line. */
void demo_record_begun(Demo *d);
/* dev: harness bits (wipe/dev.h) for the input recorded after them, written
 * as a `dev` line when they change. */
void demo_record_dev(Demo *d, uint32_t bits);
/* Mark the recording's place, go back to a mark, or write the recording so far to PATH.
 * The fast mark leaves buffered writes pending until rewind or a normal flush. */
bool demo_record_mark_fast(Demo *d, DemoMark *mark);
bool demo_record_mark(Demo *d, DemoMark *mark);
bool demo_record_rewind(Demo *d, const DemoMark *mark);
/* Lab builds also accept loaded races, before any viewer profile overrides. */
bool demo_record_copy(const Demo *d, const char *path);

/* Moves the cursor to the recording's next part of this kind. */
void     demo_enter(const Demo *d, DemoCursor *c, DemoPart part);
/* Whether the current part has no more recorded input, even if a menu follows. */
bool demo_part_over(const Demo *d, const DemoCursor *c);
bool demo_has_next_part(const Demo *d, const DemoCursor *c);
/* The pad for a machine's next frame, given where its last one left it. */
uint32_t demo_pad(const Demo *d, DemoCursor *c, LinkPhase phase, uint32_t screen);
/* Drops the next race word unplayed; false if it differs from the pad just
 * given, which then stood in for it. */
bool     demo_skip(const Demo *d, DemoCursor *c);
/* The recorded picture of race frame `k` of the cursor's part, counted from
 * the first frame after the line. */
bool     demo_check(const Demo *d, const DemoCursor *c, uint32_t k, uint64_t *hash);
/* How E entered the recording's race `n`; zero when it does not say. */
LinkStart demo_race_start(const Demo *d, uint32_t n);
/* Whether G needs an extra field before the first update's work. */
bool      demo_race_late(const Demo *d, uint32_t n);
/* Whether race `n`'s start (8012324c) and first update sample came the field
 * before its line turn. */
bool      demo_race_begun(const Demo *d, uint32_t n);
/* LINK_EARLY_*: whether the recording's race `n` had its third update the
 * field after its second, and where its second drew. */
uint32_t  demo_race_early(const Demo *d, uint32_t n);
/* The same for in-race restart `restart`, as LinkFrame counts them. */
uint32_t  demo_restart_early(const Demo *d, uint32_t restart);
/* LINK_SECOND_*: whether race `n`, or in-race restart `restart`, had its
 * second update a field late. */
uint32_t  demo_race_second(const Demo *d, uint32_t n);
uint32_t  demo_restart_second(const Demo *d, uint32_t restart);
/* A start as the `sync race` line spells it. */
#define DEMO_START_TEXT (21 + 11 * LINK_START_WORDS)
void demo_start_text(char text[DEMO_START_TEXT], const LinkStart *start);
/* Whether the cursor has used up the recording. */
bool     demo_over(const Demo *d, const DemoCursor *c);
uint32_t demo_check_count(const Demo *d);

#endif
