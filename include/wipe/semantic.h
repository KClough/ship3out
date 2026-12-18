/* Named semantic observations: what a machine's game state means, compared
 * across machines by name and entity, never by address or native layout.
 *
 * Each machine extracts canonical values from its own representation at
 * shared lifecycle boundaries and sends them over the link in the explicit
 * little-endian encoding below. The window compares the two streams under a
 * profile. The registry (src/semantic_registry.c) is the single definition
 * of names, contracts, provenance, classification and policy; the catalogue
 * is generated from it by `make semantic-catalogue`. */
#ifndef WIPE_SEMANTIC_H
#define WIPE_SEMANTIC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "wipe/link.h"
#include "wipe/semantic_fields.h"
#include "wipe/semantic_pools.h"

/* Bumped whenever an observation's identity, contract, wire id or compared-set
 * policy changes. Registry 42 drops three reset-only droid halfwords and
 * separates the return timer from the orientation row. Registry 41 replaces
 * the packed race setup observations with named roster fields, skipping the retired retail bytes and retaining
 * all four card fields and the boot-roll policy. Registry 40 drops the racer
 * grid-reset fields G no longer
 * stores: racer[].unknown_d4, unknown_dc, unknown_e0 and unknown_104 go, and
 * unknown_ec and unknown_370 narrow to their first two members (the dropped
 * unknown_f4 and unknown_374..37a only ever take the grid reset's constants).
 * ag3-oracle's retired-span table watches the dropped retail bytes.
 * Registry 39 drops the racer, camera and sound bytes G no
 * longer stores: racer[].unknown_5a/7a/9a/ba and unknown_33d go, unknown_d8
 * and unknown_37c narrow to unknown_dc and unknown_380, camera[].unknown_0e
 * goes and camera[].tail narrows to flag_1c, sound.voice[].unknown_20 and
 * sound.slot[].tail go, and unknown_02/2f4/328/364 shrink to their kept bytes.
 * ag3-oracle's retired-span table watches the dropped retail bytes.
 * Registry 37 lets a voice's pitch and volume written the
 * frame before its key on set up that note when the key on's frame has none:
 * E's sound commit can straddle a blank (user-approved). Registry 36 renames world.craft to world.bird: the table
 * holds only gulls and BBirds. Registry 35 renames world.craft[].vector_80 to heading (the
 * flock heading followers copy from their leader) and compares it only once
 * the bird writes it, as a leader or circling (user-approved). Registry 34 compares every row only in the race, at starts
 * and updates: session entry (before loading) and exit (after the race) are
 * no longer compared (user-approved). Registry 33 makes weapon[].section absent on a free record
 * (life 0), whose pointer still names the previous circuit (user-approved).
 * Registry 32 names the trail-ring record fields and splits
 * off and excludes their never-written bytes (user-approved). Registry 31 passes a voice end that lands one update apart
 * in sound.voice[].state and sound.slot[].header/in_use (user-approved).
 * Registry 30 drops lifecycle.field_since_start from session
 * exit, which follows race_exit's exit loading screen and music fade
 * (user-approved). Registry 29 compares race.poll_time as its gain over each
 * update from update 1 on and race.pulse_clock as its age once a stamp moves
 * (user-approved). Registry 28 splits backdrop object VECTORs into xyz and pad,
 * excludes the never-written backdrop sprite/object bytes, and compares
 * object fade once the group has been live (user-approved). Registry 27 names the particle and debris record fields,
 * splits off and excludes their never-written bytes, and compares particle
 * life only while kind is 3 or 4 (user-approved). Registry 26 splits world.bird[] rows into written values and
 * never-written pads, excludes the pads, compares shown after the session's
 * first bird update and depth_class/heading once the bird writes them
 * (user-approved). Registry 25 splits each reset-ring entry into its written
 * xyz/RGB/flag and never-written pads, CODE and flag tail, excludes the latter,
 * and compares a slot's payload only after its first insertion (user-approved).
 * Registry 24 splits the setup prefix around roster +6, a
 * never-read boot-timing roll, and excludes only that byte (user-approved).
 * Registry 23 excludes race.scores from session entry: 8017c484
 * is BSS, cleared by 8010271c from 8012bb58 before the first start, so entry
 * contents are front-end scratch. Registry 22 switched guest extraction to
 * GooseStation. Registry 21 classified ship camera
 * distance/view masks; registry 20 treated trail pairs with a clear even-record
 * gate as absent; registry 19 did the same for individual particle/debris
 * records. */
#define SEM_REGISTRY_VERSION 42

/* Where a machine samples. Every boundary is a point in the original race
 * session function 8012268c. */
typedef enum {
    SEM_AT_SESSION_ENTER,   /* 8012268c: race session entered from the front end */
    SEM_AT_START,           /* first 8012324c after setup: (re)start before first update */
    SEM_AT_UPDATE,          /* 80123250: between two simulation updates */
    SEM_AT_SESSION_EXIT,    /* 801247fc: the session's shared epilogue */
    SEM_AT_COUNT
} SemBoundary;

#define SEM_AT_BIT(b) (1u << (b))

/* Wire ids, in registry order; SEM_REGISTRY_VERSION changes with them. */
#define SEM_FIELD_ID(id, ...) SEM_##id,
typedef enum {
    SEM_LIFECYCLE_FIELD_SESSION,
    SEM_LIFECYCLE_FIELD_START,
    SEM_RNG_BIOS_STATE,
    SEM_RNG_SESSION_DRAWS,
    SEM_SHIP_FIELDS(SEM_FIELD_ID)
    SEM_RACER_FIELDS(SEM_FIELD_ID)
    SEM_CAMERA_FIELDS(SEM_FIELD_ID)
    SEM_CAMERA_OBJECT_FIELDS(SEM_FIELD_ID)
    SEM_CAMERA_MATRIX_FIELDS(SEM_FIELD_ID)
    SEM_WEAPON_FIELDS(SEM_FIELD_ID)
    SEM_SOUND_VOICE_FIELDS(SEM_FIELD_ID)
    SEM_SOUND_SLOT_FIELDS(SEM_FIELD_ID)
    SEM_GLOBAL_FIELDS(SEM_FIELD_ID)
#define SEM_POOL_FIELD_ID(owner, id, ...) SEM_##id,
    SEM_POOL_FIELDS(SEM_POOL_FIELD_ID)
#undef SEM_POOL_FIELD_ID
    SEM_OBS_COUNT
} SemObs;
#undef SEM_FIELD_ID

/* Absent: the entity legitimately has no value here. Unavailable: this
 * machine has no extractor. Invalid: the source failed validation. Only OK
 * carries values; the other three never compare equal to a value. */
typedef enum { SEM_OK, SEM_ABSENT, SEM_UNAVAILABLE, SEM_INVALID, SEM_STATUS_COUNT } SemStatus;

/* ---- wire encoding ------------------------------------------------------
 * A frame's samples are concatenated. Every word is a little-endian u32.
 *   sample: SEM_MAGIC, boundary, session, start, update, items, words
 *           then `words` words of items
 *   item:   obs | entity << 16, status | arity << 8, then arity value words
 * Signed values are sign-extended to 32 bits, unsigned zero-extended, per
 * the registry type. Session/start/update count from zero: sessions over the
 * run, starts within a session, updates within a start. */
#define SEM_MAGIC        0x53454d31u   /* "SEM1" */
#define SEM_OVERFLOW     0x53454d58u   /* the frame's samples did not fit: a failure */
#define SEM_HEADER_WORDS 7u
#define SEM_ARITY_MAX    32u
#define SEM_ENTITY_MAX   1024u

typedef struct {
    uint32_t boundary, session, start, update;
} SemKey;

static inline void sem_put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static inline uint32_t sem_get32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* ---- registry ----------------------------------------------------------- */

typedef enum {
    SEM_SUB_LIFECYCLE, SEM_SUB_RACE, SEM_SUB_PHYSICS, SEM_SUB_CONTROL, SEM_SUB_AI,
    SEM_SUB_WEAPONS, SEM_SUB_CAMERA, SEM_SUB_ANIMATION, SEM_SUB_HUD, SEM_SUB_SOUND,
    SEM_SUB_VIDEO, SEM_SUB_PROGRESSION, SEM_SUB_COUNT
} SemSubsystem;

typedef enum { SEM_ROLE_LOGIC, SEM_ROLE_PRESENTATION, SEM_ROLE_OUTPUT, SEM_ROLE_DIAGNOSTIC } SemRole;
typedef enum { SEM_MODALITY_STATE, SEM_MODALITY_VIDEO, SEM_MODALITY_AUDIO, SEM_MODALITY_INPUT,
               SEM_MODALITY_PERSISTENCE } SemModality;
typedef enum { SEM_INFLUENCE_DIRECT, SEM_INFLUENCE_FEEDBACK, SEM_INFLUENCE_PRESENTATION,
               SEM_INFLUENCE_UNRESOLVED } SemInfluence;
typedef enum { SEM_TIME_UPDATE, SEM_TIME_FIELD, SEM_TIME_RENDER, SEM_TIME_AUDIO, SEM_TIME_EVENT } SemTime;
typedef enum { SEM_SCOPE_GLOBAL, SEM_SCOPE_SHIP, SEM_SCOPE_RACER, SEM_SCOPE_CAMERA, SEM_SCOPE_WEAPON,
               SEM_SCOPE_SOUND_VOICE, SEM_SCOPE_SOUND_SLOT, SEM_SCOPE_POOL } SemScope;
typedef enum { SEM_S32, SEM_U32, SEM_S16, SEM_U16, SEM_S8, SEM_U8 } SemType;
/* Required when exercised; valid absence on both sides is coverage-only.
 * Missing/invalid data and asymmetric presence are still required failures. */
typedef enum { SEM_REQUIRED, SEM_DIAGNOSTIC, SEM_EXCLUDED } SemPolicy;
/* Whether a meaning is established from original readers/writers, or only a
 * provisional label still waiting for that evidence. */
typedef enum { SEM_MEANING_ESTABLISHED, SEM_MEANING_PROVISIONAL } SemMeaning;

typedef enum {
    SEM_PROFILE_E_G,     /* GooseStation emulator E, game machine G */
    SEM_PROFILE_COUNT
} SemProfile;

typedef enum { SEM_MACHINE_E, SEM_MACHINE_G, SEM_MACHINE_COUNT } SemMachine;

typedef struct {
    const char *source;     /* owner/member/accessor, or original address and offsets */
    bool implemented;       /* the machine emits it today */
} SemSource;

/* Where the guest model keeps a field-backed observation. */
typedef enum {
    SEM_OWNER_NONE, SEM_OWNER_SHIP, SEM_OWNER_RACER,
    SEM_OWNER_CAMERA,           /* the ViewCamera racer +0x368 points at */
    SEM_OWNER_CAMERA_OBJECT,    /* the ViewObject that camera's +0x00 points at */
    SEM_OWNER_CAMERA_MATRIX,    /* the MATRIX that object's +0x44 points at */
    SEM_OWNER_WEAPON, SEM_OWNER_SOUND_VOICE, SEM_OWNER_SOUND_SLOT,
#define SEM_POOL_OWNER_ID(id, ...) SEM_OWNER_##id,
    SEM_POOL_OWNERS(SEM_POOL_OWNER_ID)
#undef SEM_POOL_OWNER_ID
    SEM_OWNER_GLOBAL
} SemOwner;
#define SEM_POOL_COUNT(id, access, root, offset, stride, count, ...) enum { SEM_POOL_##id##_COUNT = count };
SEM_POOL_OWNERS(SEM_POOL_COUNT)
#undef SEM_POOL_COUNT

/* A pool record can be gated by one byte inside it: the original's consumers skip
 * the record before reading any other field when that byte is clear (particle
 * update 801396dc, debris update 8013be4c), and the reset paths leave the remaining
 * bytes holding allocator residue. A record in that state is not an object, so it is
 * absent rather than compared; live records stay exact. SEM_POOL_ALWAYS_LIVE means
 * every slot of the pool is an object. */
#define SEM_POOL_ALWAYS_LIVE 0xffffffffu
uint32_t sem_pool_live_offset(SemOwner owner);
typedef enum { SEM_XFORM_NONE, SEM_XFORM_SECTION, SEM_XFORM_CODE, SEM_XFORM_REFERENCE, SEM_XFORM_FACE,
               SEM_XFORM_BIRD_MODEL } SemTransform;

typedef struct {
    SemOwner owner;
    uint32_t offset;        /* within the owner's row, or the original address */
    SemTransform transform;
} SemGuest;

/* Applicability is not exporter availability, profile policy or a run result.
 * Unknown meanings stay unaudited even when their bytes are currently required. */
typedef enum { SEM_N64_AUDIT, SEM_N64_YES, SEM_N64_CANONICAL, SEM_N64_NO } SemNative64;
typedef struct { SemNative64 status; const char *reason; } SemNative64Info;

typedef struct {
    const char  *name;          /* stable semantic name; [] marks the entity index */
    const char  *description;
    SemSubsystem subsystem;
    SemScope     scope;
    unsigned     entities;      /* 1 for global */
    const char  *entity_identity;
    SemType      type;
    unsigned     arity;
    const char  *components;    /* comma-separated component names */
    const char  *units;         /* units, fixed-point scale and coordinate space */
    SemSource    source[SEM_MACHINE_COUNT];
    SemGuest     guest;         /* the guest extraction E reads; owner NONE for lifecycle */
    const char  *layout_sharing; /* how the guest extraction's layout is checked */
    const char  *evidence;      /* original readers/writers and native counterparts */
    const char  *validity;      /* phases, lifetime, legitimate absence */
    unsigned     boundaries;    /* SEM_AT_BIT set */
    SemRole      role;
    SemModality  modality;
    SemInfluence influence;
    SemTime      time;
    const char  *comparator;
    SemPolicy    policy[SEM_PROFILE_COUNT];
    const char  *policy_reason;
    SemMeaning   meaning;
    SemNative64Info native64;   /* does semantic comparison make sense for native64? */
    const char  *scenarios;
} SemDef;

/* Examined state and its disposition, so the registry cannot silently become
 * a small whitelist. */
typedef enum {
    SEM_AUDIT_REGISTERED,    /* a registered observation names it */
    SEM_AUDIT_COVERED,       /* another observation covers it, within stated limits */
    SEM_AUDIT_IRRELEVANT,    /* implementation-only or dead for the contract, with evidence */
    SEM_AUDIT_UNRESOLVED     /* meaning or coverage still open */
} SemAudit;

typedef struct {
    const char *owner;      /* structure or global */
    const char *field;
    const char *where;      /* original offset/address; native owner where it differs */
    SemAudit    disposition;
    const char *observation; /* registered/covering observation, or NULL */
    const char *note;       /* evidence, limits or what remains open */
} SemAuditEntry;

extern const SemDef SEM_REGISTRY[SEM_OBS_COUNT];
extern const SemAuditEntry SEM_AUDIT[];
extern const size_t SEM_AUDIT_COUNT;

const char *sem_boundary_name(SemBoundary b);
const char *sem_status_name(SemStatus s);
const char *sem_profile_name(SemProfile p);
const char *sem_subsystem_name(SemSubsystem s);
const char *sem_machine_name(SemMachine m);
const char *sem_policy_name(SemPolicy p);
const char *sem_native64_name(SemNative64 status);

/* The registry as markdown: the human-readable catalogue. */
void sem_catalogue(FILE *out);

/* ---- outputs ------------------------------------------------------------
 * What the machines emit, compared exactly under the same profiles. Outputs
 * are keyed by race part (a seam of the window's demo) and position within
 * it: a presented race frame, or a stereo sample index. */
typedef enum {
    SEM_OUT_PICTURE,    /* the emulated scanout, before host scaling */
    SEM_OUT_EFFECTS,    /* the SPU's register events, a frame either way */
    SEM_OUT_RENDER,     /* both SPU write streams rendered from frame starts */
    SEM_OUT_SAMPLES,    /* the SPU's output, sample by sample */
    SEM_OUT_MUSIC,      /* CD audio and XA streams */
    SEM_OUT_COUNT
} SemOutput;

typedef struct {
    const char *name;
    const char *description;
    const char *capture;        /* where the window takes it from */
    const char *comparator;
    const char *evidence;       /* why the capture holds exactly this signal */
    const char *coverage;       /* what is paired and what is not */
    SemPolicy   policy[SEM_PROFILE_COUNT];
    const char *policy_reason;
    SemNative64Info native64;
} SemOutputDef;

extern const SemOutputDef SEM_OUTPUTS[SEM_OUT_COUNT];

/* ---- comparison --------------------------------------------------------- */

typedef struct Semantic Semantic;

/* `machines` are the reference and candidate, in that order. `manifest`
 * records what the run compares: scenario, configuration, music setting. */
Semantic *semantic_new(SemProfile profile, const SemMachine machines[2], const char *const names[2],
                       const char *manifest);
void semantic_free(Semantic *s);

/* One frame's samples from side 0 (reference) or 1 (candidate). Pairs and
 * compares whatever both sides have produced, describing first differences
 * on `out`. Malformed input fails the run; it is never skipped. */
void semantic_feed(Semantic *s, int side, const uint8_t *bytes, size_t length, FILE *out);

/* Two G workers answering the same request. Validate the native stream in
 * registry order and count exactly matching samples, without E/G tolerances. */
bool semantic_mirror(uint32_t matched[SEM_AT_COUNT], const uint8_t *classic, size_t classic_bytes,
                     const uint8_t *remastered, size_t remastered_bytes, char *error, size_t size);

/* The window's lockstep picture check for race frame `frame` of race part
 * `part`: whether both machines presented the same picture. */
void semantic_picture(Semantic *s, uint32_t part, uint32_t frame, bool same, FILE *out);

/* Stereo frames `side` emitted on `output` during race part `part`, in
 * stream order. Chunking is free; the samples are compared by their index
 * in the part. When either side starts a later part, or at the finish, one
 * side having emitted more of the part than the other is a duration
 * mismatch. Music is counted, never compared. */
void semantic_sound(Semantic *s, int side, SemOutput output, uint32_t part, const int16_t *pcm, uint32_t frames,
                    FILE *out);

/* The SPU register writes `side` made in its next race frame of race part
 * `part`, and the sound RAM uploads it started. Events are paired and
 * rendered when the part settles and as the reference's state allows. */
void semantic_spu(Semantic *s, int side, uint32_t part, const LinkSpuWrite *writes, uint32_t n, uint32_t uploads,
                  FILE *out);

/* The reference's SPU state at the start of race part `part`'s first frame:
 * where both canonical renders start. */
void semantic_spu_state(Semantic *s, uint32_t part, const uint8_t *state, size_t bytes, FILE *out);

/* The run ended: anything one side produced and the other did not is an
 * unmatched lifecycle sample. */
void semantic_finish(Semantic *s, FILE *out);

/* Required observations and outputs agree wherever exercised, no required
 * data was missing or invalid, and both lifecycles agreed. Valid unexercised
 * rows are coverage information, not requirements for this run. At least one
 * required value or output must actually have been compared. */
bool semantic_passed(const Semantic *s);

void semantic_note(const Semantic *s, char *out, size_t size);
/* Default: differing/incomplete rows and totals. Verbose also lists agreed
 * and unexercised rows. Exclusion metadata remains visible in either mode. */
void semantic_report(const Semantic *s, FILE *out, bool verbose);
/* dev: the harness `peek` (wipe/dev.h): the last paired sample's values of
 * the rows whose names start with `prefix` (entity < 0: every entity).
 * Returns the rows written. */
unsigned semantic_peek(const Semantic *s, const char *prefix, int entity, FILE *out);

#endif
