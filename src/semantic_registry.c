/* The semantic registry: every compared observation's name, contract,
 * provenance per machine, classification and per-profile policy, plus the
 * audit inventory of examined state. Field-backed rows come from
 * wipe/semantic_fields.h. docs/semantic-registry.md is generated from this
 * file (`make semantic-catalogue`); check-semantic fails when it is stale.
 * Both the window (comparison, catalogue) and the machines (the guest
 * extraction reads `guest`) link it. */
#include "wipe/semantic.h"
#include "wipe/semantic_guest.h"

#include <string.h>

/* Unresolved retained storage stays required after adjacent semantic values
 * acquire native exporters, except the constant bird category, the sound
 * driver bytes that no instruction ever addresses, the user-approved
 * never-read roster boot roll, and the user-approved reset-ring, bird,
 * particle, debris and backdrop bytes no writer touches. All are excluded from E-M; no
 * native padding/zero values are invented, and raw values stay in the samples. */
#define SOUND_RETAINED_DEAD(id) \
    (SEM_##id == SEM_SOUND_RETAINED_6C || SEM_##id == SEM_SOUND_RETAINED_6E || \
     SEM_##id == SEM_SOUND_RETAINED_73 || SEM_##id == SEM_SOUND_CURSOR_RETAINED)
#define RESET_RESIDUE_OF(b, id) \
    (SEM_##id == SEM_RESET_##b##_DIRECTION_PAD || SEM_##id == SEM_RESET_##b##_AXIS_B_PAD || \
     SEM_##id == SEM_RESET_##b##_AXIS_A_PAD || SEM_##id == SEM_RESET_##b##_CENTER_PAD || \
     SEM_##id == SEM_RESET_##b##_CODE || SEM_##id == SEM_RESET_##b##_FLAG_TAIL)
#define RESET_RESIDUE(id) (RESET_RESIDUE_OF(A, id) || RESET_RESIDUE_OF(B, id) || RESET_RESIDUE_OF(C, id))
#define RESET_PAYLOAD_OF(b, id) \
    (SEM_##id == SEM_RESET_##b##_DIRECTION || SEM_##id == SEM_RESET_##b##_AXIS_B || \
     SEM_##id == SEM_RESET_##b##_AXIS_A || SEM_##id == SEM_RESET_##b##_CENTER || SEM_##id == SEM_RESET_##b##_COLOR)
#define RESET_PAYLOAD(id) (RESET_PAYLOAD_OF(A, id) || RESET_PAYLOAD_OF(B, id) || RESET_PAYLOAD_OF(C, id))
#define BIRD_RESIDUE(id) \
    (SEM_##id == SEM_BIRD_PAD_07 || SEM_##id == SEM_BIRD_PAD_0B || SEM_##id == SEM_BIRD_PAD_0E || \
     SEM_##id == SEM_BIRD_PAD_2C || SEM_##id == SEM_BIRD_PAD_3C || SEM_##id == SEM_BIRD_PAD_4C || \
     SEM_##id == SEM_BIRD_PAD_5C || SEM_##id == SEM_BIRD_PAD_6C || SEM_##id == SEM_BIRD_PAD_7C || \
     SEM_##id == SEM_BIRD_PAD_8C || SEM_##id == SEM_BIRD_PAD_9C || SEM_##id == SEM_BIRD_PAD_B7 || \
     SEM_##id == SEM_BIRD_STATE_UNTOUCHED || SEM_##id == SEM_BIRD_STATE_TAIL)
#define BIRD_ACTIVATED(id) (SEM_##id == SEM_BIRD_DEPTH_CLASS || SEM_##id == SEM_BIRD_HEADING)
#define EFFECT_RESIDUE(id) \
    (SEM_##id == SEM_PARTICLE_PAD_00 || SEM_##id == SEM_PARTICLE_PAD_0C || SEM_##id == SEM_PARTICLE_PAD_16 || \
     SEM_##id == SEM_PARTICLE_PAD_1E || SEM_##id == SEM_PARTICLE_PAD_35 || SEM_##id == SEM_PARTICLE_PAD_41 || \
     SEM_##id == SEM_PARTICLE_PAD_4C || SEM_##id == SEM_DEBRIS_PAD_0C || SEM_##id == SEM_DEBRIS_PAD_1C || \
     SEM_##id == SEM_DEBRIS_PAD_23 || SEM_##id == SEM_DEBRIS_PAD_2F)
#define TRAIL_RESIDUE(id) \
    (SEM_##id == SEM_TRAIL_PAD_0C || SEM_##id == SEM_TRAIL_PAD_1C || SEM_##id == SEM_TRAIL_PAD_23 || \
     SEM_##id == SEM_TRAIL_PAD_27 || SEM_##id == SEM_TRAIL_PAD_2F)
#define BACKDROP_RESIDUE(id) \
    (SEM_##id == SEM_BACKDROP_SPRITE_PAD_0C || SEM_##id == SEM_BACKDROP_SPRITE_PAD_17 || \
     SEM_##id == SEM_BACKDROP_OBJECT_PAD_0C || SEM_##id == SEM_BACKDROP_OBJECT_PAD_1C || \
     SEM_##id == SEM_BACKDROP_OBJECT_PAD_2C || SEM_##id == SEM_BACKDROP_OBJECT_PAD_3C || \
     SEM_##id == SEM_BACKDROP_OBJECT_PAD_4C)
#define EXCLUDED_E_M(id) \
    (SEM_##id == SEM_BIRD_UNUSED_COUNT || SOUND_RETAINED_DEAD(id) || SEM_##id == SEM_RACE_SETUP_BOOT_ROLL || \
     RESET_RESIDUE(id) || BIRD_RESIDUE(id) || EFFECT_RESIDUE(id) || TRAIL_RESIDUE(id) || BACKDROP_RESIDUE(id))
#define VOICE_END(id) (SEM_##id == SEM_VOICE_STATE || SEM_##id == SEM_SLOT_HEADER || SEM_##id == SEM_SLOT_IN_USE)
#define RETAIL_WEAPON_ONLY(id) (SEM_##id == SEM_WEAPON_UNKNOWN_48 || SEM_##id == SEM_WEAPON_UNKNOWN_55)
#define M_IMPLEMENTED(id) (SEM_##id != SEM_SOUND_RETAINED_6C && SEM_##id != SEM_SOUND_RETAINED_6E && \
                           SEM_##id != SEM_SOUND_RETAINED_73 && SEM_##id != SEM_SOUND_CURSOR_RETAINED && \
                           SEM_##id != SEM_BIRD_UNUSED_COUNT && !RETAIL_WEAPON_ONLY(id))
#define CLASSIC_REQUIRED { [SEM_PROFILE_E_M] = SEM_REQUIRED }
#define RACE1 "race1.dmo: race entry, flyby/countdown, racing, finish"
/* Rows compare only in the race: at each (re)start and update. Session entry
 * (before loading) and exit (after the race) are seams, not compared
 * (registry 34). */
#define RACE_BOUNDARIES (SEM_AT_BIT(SEM_AT_START) | SEM_AT_BIT(SEM_AT_UPDATE))
#define INFLUENCE(meaning) \
    (SEM_MEANING_##meaning == SEM_MEANING_ESTABLISHED ? SEM_INFLUENCE_DIRECT : SEM_INFLUENCE_UNRESOLVED)
#define FIELD_POLICY(id) \
    (SEM_##id == SEM_DEBRIS_CODE || SEM_##id == SEM_PARTICLE_CODE || RETAIL_WEAPON_ONLY(id) \
        ? SEM_DIAGNOSTIC : SEM_REQUIRED)
#define POLICY_REASON(id, meaning) \
    (SEM_##id == SEM_RACE_POLL_TIME || SEM_##id == SEM_RACE_PULSE_CLOCK \
         ? "user-approved relative comparator (registry 29): ship_controller_install zeroes the poll " \
           "clock at boot and front-end open, so its value at a start counts menu and loading fields " \
           "M does not match; in-race gain and pulse age are compared exactly. The absolute " \
           "(poll_time & 63) cursor phase is not compared; pictures stay required" \
         : SEM_##id == SEM_RACE_SCORES \
         ? "user-approved boundary exception: exact at race start, updates and exit; 8017c484 is " \
           "BSS and 8012bb58 calls 8010271c to clear all fifteen words before the first start; " \
           "session-entry contents are front-end scratch, not a score" \
         : SEM_##id == SEM_RACE_PREVIOUS_TIME \
         ? "required zero/nonzero equivalence: the only reader tests the zero sentinel before " \
           "updating race timing; distinct nonzero stamps select the same branch. Raw values are " \
           "retained in samples; missing/invalid data and zero/nonzero disagreements still fail" \
         : SEM_##id == SEM_DEBRIS_CODE \
         ? "diagnostic: retail's value is unwritten stack residue; its only reader copies it into " \
           "GPU-ignored LINE_G2 p1 padding. RGB stays required in tail_color" \
         : SEM_##id == SEM_PARTICLE_CODE \
         ? "diagnostic: burst values are unwritten stack residue; the only reader passes it " \
           "through DPCS into the FT4 colour word, which setcode then overwrites. RGB stays required" \
         : SEM_##id == SEM_WEAPON_UNKNOWN_48 \
         ? "retail-only diagnostic at +0x48..+0x4b: no access in the audited weapon paths; M does not store " \
           "this word. The retail oracle watches for unexpected accesses; launch heading XYZ stays required" \
         : SEM_##id == SEM_WEAPON_UNKNOWN_55 \
         ? "retail-only diagnostic at +0x55..+0x57: no access in the audited weapon paths; " \
           "M does not store these bytes. The retail oracle watches for unexpected accesses; kind and hooks stay required" \
         : SEM_##id == SEM_BIRD_UNUSED_COUNT \
         ? "excluded: constructor writes zero before its only allocation-guard/size reads; " \
           "there are no nonzero writers, and native64 omits the constant category; " \
           "see bird_init.c and ShipBirds" \
         : SOUND_RETAINED_DEAD(id) \
         ? "excluded: no retail instruction addresses these bytes. A full scan of the " \
           "executable finds no displacement, materialised base or computed pointer for " \
           "0x80175e6c/6e/6f/73/79/7a/7b, and the block's only computed pointer is the " \
           "0x80175e7c panning table. Every named neighbour stays required; see " \
           "ag3-oracle:tools/psx_disassemble.py and ag3-oracle:tools/psx_address_refs.py" \
         : SEM_##id == SEM_RACE_SETUP_BOOT_ROLL \
         ? "user-approved exclusion: roster +6 is rand() % 15 seeded by srand(GetRCnt(RCntCNT1)) " \
           "at boot (80117790 stores it at 801178e0), so its value is boot timing. " \
           "ag3-oracle:tools/psx_pointer_refs.py follows all 178 loads of the roster pointer 801d1b7c, its " \
           "race alias 801d733c and the NFE/race-context entries 800fd484, 80104858 and 8012bc90: " \
           "the writer is the only access covering +6 (42 cover +5). No NFE or native code " \
           "reads it. Prefix +0..5 and tail +7..0x1d stay required" \
         : RESET_RESIDUE(id) \
         ? "user-approved exclusion: no writer touches these reset-ring bytes. FUN_8011686c does " \
           "not clear, 80145744 clears only value and flag, and insertion (8014733c/8014aad4) " \
           "writes VECTOR xyz, RGB and flag; tips never write +0x43 and the main trail's CODE is " \
           "an unwritten retail stack byte (native 0) that reaches only setcode-overwritten or " \
           "GPU-ignored colour-word top bytes. Late race1-3 samples differ only here; every " \
           "written component agrees" \
         : RESET_PAYLOAD(id) \
         ? "user-approved first-write gate: exact once a slot's first insertion of the session is " \
           "observed (ring index moves onto it or its flag is set); before that the slot holds " \
           "allocator residue from front-end heap history and is absent. One side writing a slot " \
           "the other has not is asymmetric presence and fails" \
         : BIRD_RESIDUE(id) \
         ? "user-approved exclusion: no writer touches these bird bytes. ship_bird_init allocates " \
           "count * 0xcc (800f8580..8594) and each 16-byte record (800fb174) from FUN_8011686c, which " \
           "does not clear; every 8018811c reference lies in 800f8464..800fc800 and none stores to " \
           "these entry offsets, and the record resets 800fc63c/800fc760 store only +0/4/6/8/a/c. " \
           "The only read, 800f9d04, copies +0x2c into the VECTOR pad 8012ed50 ignores. Written " \
           "neighbours stay required" \
         : SEM_##id == SEM_BIRD_SHOWN \
         ? "user-approved residue gate: exact from the session's first bird update, whose " \
           "proximity pass (800fa364 selector 3) signals every bird; before it the byte is " \
           "allocator residue, read only by that update's wake test, and absent" \
         : BIRD_ACTIVATED(id) \
         ? "user-approved residue gate: exact once either side shows the bird written after the " \
           "first bird update (depth_class: +0x02 and +0x03, projection 800fa1xx is its only " \
           "writer; heading: +0x03 or +0x04 with steer 800fb284 (+0x06 0) as a mode-0 leader or " \
           "in mode 1 or 3, or drift 800f9b6c (+0x06 1) as a leader); before that it is " \
           "allocator residue nothing reads, and absent" \
         : EFFECT_RESIDUE(id) \
         ? "user-approved exclusion: no writer touches these particle/debris bytes. FUN_8011686c " \
           "does not clear; particle init 80138f30 writes only block word 0 and the active bytes, " \
           "spawn 80140568 and sequence 80140c50/80140d28 skip them, debris init 8013bc38 writes " \
           "only +0x2c/+0x2e and the spawners 8013cc54/8013cd30/8013ced0/8013cff4/80140fdc skip " \
           "them. No reader uses them; debris +0x23 reaches LINE_G2 p0's code byte, which " \
           "8013d450 overwrites. Written neighbours stay required" \
         : TRAIL_RESIDUE(id) \
         ? "user-approved exclusion (registry 32): no writer touches these trail-ring bytes. " \
           "FUN_8011686c does not clear, init 8013bb24 writes only +0x2c/+0x2e, burst 8013c830 " \
           "writes +0x20..22, +0x24..26, +0x28 and +0x2c..2e, and update 8013bdec writes only " \
           "position/velocity xyz and +0x2c/+0x2d. Render 8013d4e8 copies +0x23/+0x27 with the " \
           "colour words into LINE_G4 p0 code/p1/p2/p3 (setcode and p2/p3 = 0 overwrite three) " \
           "and leaves them in scratchpad words 3..6, where kind-3 particles in 8013982c read " \
           "scratchpad word 3+i as a size scale: retail heap residue can reach the picture, " \
           "which stays required. Written neighbours stay required" \
         : SEM_##id == SEM_PARTICLE_LIFE \
         ? "user-approved kind gate: exact while that side's kind is 3 or 4. Only sequence " \
           "80140c50/80140d28 writes it, and update 80139704 and render 8013a0e8 read it only for " \
           "those kinds; a kind 0..2 spawn (80140568) keeps the previous occupant's or allocator " \
           "value, and is absent. kind stays exact" \
         : BACKDROP_RESIDUE(id) \
         ? "user-approved exclusion: no writer touches these backdrop bytes. FUN_8011686c does " \
           "not clear the sprite (65 x 0x18) or object (10 x 0x64) banks; sprite respawn 8013e740, " \
           "object respawn 8013e8a0, init 8013d888 and update 8013dd80 write only the xyz words, " \
           "velocity, life, flags, fade and variant, and the renderers 8013e030/8013e338 read only " \
           "xyz halfwords. Written neighbours stay required" \
         : SEM_##id == SEM_BACKDROP_OBJECT_FADE \
         ? "user-approved group gate: exact once either side's effect.backdrop.flags shows the " \
           "object's group live this session. Only update 8013dd80 writes it, for groups whose " \
           "flag it sets, and the quad renderer reads it only for those groups; before the " \
           "group's first live update it is allocator residue, and absent. flags stay exact" \
         : VOICE_END(id) \
         ? "user-approved voice-end gate: ship_sound_update (8012115c) frees a voice and its slot " \
           "when SpuGetKeyStatus reads the sample's end, and where in the field that read lands is " \
           "CPU and SPU timing (race3 u3002 with GOOSE_AUDIO_LOCK; race1 u1177 and race2 u1291 " \
           "without). One update sample where one side has just freed voice v (flags and unknown_0c 0) " \
           "while the other still plays it on the same owner slot, without the completion callback, " \
           "and only the freeing side's slot is clear (flags and unknown_00 0, unknown_04 equal) is " \
           "absent for v and that slot; the next sample is exact. The free writes no SPU register, " \
           "and sound.effects compares every write" \
         : SEM_MEANING_##meaning == SEM_MEANING_ESTABLISHED \
               ? "game state with established readers" \
               : "game state whose meaning is provisional: compared exactly until an audit classifies it")

#define SHIP_IDENTITY                                                          \
    "ship slot k = row k of the race's fifteen-ship array; extraction checks " \
    "the row's ship_index (+0x15a) is k"
#define SHIP_VALIDITY                                                          \
    "sampled at every start and update; the array is constructed before the " \
    "start boundary (80132f38 places all fifteen ships). A bad array pointer " \
    "or ship_index != k is invalid"
#define SHIP_SHARED                                                            \
    "retail Ship layout offsets checked against the guest extraction"
#define RACER_IDENTITY "racer k = row k of DAT_801910e0[], k < race.racers"
#define RACER_VALIDITY                                                          \
    "sampled at every start and update; rows at or past the live count (u16 " \
    "80198628) are absent; a count above 16 is invalid"
#define RACER_SHARED                                                           \
    "retail Racer layout offsets checked against the guest extraction"
#define GLOBAL_SHARED "the retail address that E reads from guest RAM"
#define TRANSFORM_VALIDITY                                                           \
    "; a SECTION reference must be zero (absent) or name a section of the loaded " \
    "circuit (*801985d4, sections +0x14, count +0x08, 0x40 bytes each); FACE similarly " \
    "uses faces +0x10, count +0x04, stride 0x18; both reject misalignment and invalid array extents; CODE "     \
    "must be zero (absent) or a KSEG0 code address, resolved to its original role (identical " \
    "8015bc90/8015bc98/8015b444 no-ops share 8015bc90; identical 801599c4/8015b188 model draws share " \
    "8015b188); M maps actual native hooks to the same roles. REFERENCE must be null (absent) or an exact " \
    "registered owner row, canonicalized to owner ID * SEM_ENTITY_MAX + row index (first owner if aliased). " \
    "BIRD_MODEL uses the first matching model slot: gulls 1..17, bbirds 18..33"

/* Camera and HUD state is presentation, the sound driver's records are the
 * sound output's behaviour, the rest is game logic. Classic presentation is
 * strict. previous_time requires zero/nonzero equivalence. poll_time and
 * pulse_clock are exact-required from actual race start through exit because
 * their phase/age affect cursors and HUD smoothing. Pre-start duration is not
 * required. No fitted offset or loading-time compensation is applied. */
#define ROLE_OF(sub)                                                                                         \
    (SEM_SUB_##sub == SEM_SUB_CAMERA || SEM_SUB_##sub == SEM_SUB_HUD || SEM_SUB_##sub == SEM_SUB_ANIMATION ? SEM_ROLE_PRESENTATION                  \
     : SEM_SUB_##sub == SEM_SUB_SOUND                                ? SEM_ROLE_OUTPUT                        \
                                                                     : SEM_ROLE_LOGIC)
#define FIELD_INFLUENCE(sub, meaning)                                                                        \
    (SEM_MEANING_##meaning != SEM_MEANING_ESTABLISHED ? SEM_INFLUENCE_UNRESOLVED                            \
     : ROLE_OF(sub) == SEM_ROLE_LOGIC                ? SEM_INFLUENCE_DIRECT                                 \
                                                     : SEM_INFLUENCE_PRESENTATION)

/* Defaults are conservative: unknown numeric fields need reader/writer audit;
 * known references require canonical identities, never host address bytes.
 * Demonstrated unread stack bytes and the omitted constant category are inapplicable. */
#define N64_DEAD(id) (SEM_##id == SEM_DEBRIS_CODE || SEM_##id == SEM_PARTICLE_CODE)
#define N64_INFO(id, mean, xf) { \
    N64_DEAD(id) || EXCLUDED_E_M(id) || RETAIL_WEAPON_ONLY(id) ? SEM_N64_NO : \
    SEM_XFORM_##xf != SEM_XFORM_NONE ? SEM_N64_CANONICAL : \
    SEM_MEANING_##mean == SEM_MEANING_ESTABLISHED ? SEM_N64_YES : SEM_N64_AUDIT, \
    SEM_##id == SEM_BIRD_UNUSED_COUNT ? "Original constructor writes zero before its only allocation guard/size reads; no nonzero writers. Native64 omits this constant category, not a live bird count (bird_init.c; birds.h)." : \
    SOUND_RETAINED_DEAD(id) ? "No instruction in the retail executable addresses these bytes, so native64 has no behaviour to own; the audited scan is reproducible with ag3-oracle:tools/psx_address_refs.py." : \
    RETAIL_WEAPON_ONLY(id) ? "No native field; retained only in retail captures and watched by ag3-oracle." : \
    SEM_##id == SEM_RACE_SETUP_BOOT_ROLL ? "Write-only boot-timing residue: no retail, NFE or native reader, so native64 has no behaviour that depends on its value." : \
    RESET_RESIDUE(id) ? "Never-written reset-ring padding, flag tail and CODE byte: heap residue or an unwritten stack byte that reaches neither game state nor a GPU-read byte, so native64 has nothing to own." : \
    BIRD_RESIDUE(id) ? "Never-written bird entry and record bytes: allocator residue whose only read lands in an ignored VECTOR pad, so native64 has nothing to own." : \
    EFFECT_RESIDUE(id) ? "Never-written particle/debris record bytes: allocator residue that is never read, or only copied into a GPU code byte setcode overwrites, so native64 has nothing to own." : \
    TRAIL_RESIDUE(id) ? "Never-written trail-ring bytes: allocator residue with no game-state reader; native64 has nothing to own. Retail's only path to output is 8013982c's scratchpad scale read." : \
    BACKDROP_RESIDUE(id) ? "Never-written backdrop sprite/object bytes: allocator residue that is never read, so native64 has nothing to own." : \
    N64_DEAD(id) ? "Unwritten stack CODE byte copied only to unread GPU packet padding; no native64 semantic value (see evidence)." : \
    SEM_XFORM_##xf != SEM_XFORM_NONE ? "Compare the referenced object/function role in canonical form, never pointer bytes or native layout." : \
    SEM_MEANING_##mean == SEM_MEANING_ESTABLISHED ? "Named game/device value or output; compare in the declared units, independently of native storage layout." : \
    "Meaning or consumers not fully audited; retained bytes may mix semantic state with layout-only storage. Not an exclusion." }

#define FIELD_COMMON(id, nm, off, ty, ar, xf, sub, mean, comps, un, desc, ev)                                  \
    .name = nm, .description = desc, .subsystem = SEM_SUB_##sub, .type = SEM_##ty, .arity = ar,             \
    .components = comps, .units = un, .evidence = ev, .role = ROLE_OF(sub),   \
    .modality = SEM_SUB_##sub == SEM_SUB_SOUND ? SEM_MODALITY_AUDIO \
                : SEM_SUB_##sub == SEM_SUB_PROGRESSION ? SEM_MODALITY_PERSISTENCE : SEM_MODALITY_STATE,                    \
    .influence = FIELD_INFLUENCE(sub, mean), .time = SEM_TIME_UPDATE,                                    \
    .comparator = SEM_##id == SEM_RACE_PREVIOUS_TIME ? "zero/nonzero equivalence"                        \
                  : RESET_PAYLOAD(id) ? "exact after the slot's first insertion"                         \
                  : SEM_##id == SEM_BIRD_SHOWN ? "exact after the session's first bird update"         \
                  : BIRD_ACTIVATED(id) ? "exact after the bird's first activation"                     \
                  : SEM_##id == SEM_PARTICLE_LIFE ? "exact while kind is 3 or 4"                       \
                  : SEM_##id == SEM_WEAPON_SECTION ? "exact while life is nonzero"                       \
                  : SEM_##id == SEM_BACKDROP_OBJECT_FADE ? "exact once the object's group has been live" \
                  : RETAIL_WEAPON_ONLY(id) ? "retail capture only"                                     \
                  : VOICE_END(id) ? "exact except the one sample a voice end lands one update apart"  \
                  : SEM_##id == SEM_RACE_POLL_TIME ? "exact gain over each update from update 1 on" \
                  : SEM_##id == SEM_RACE_PULSE_CLOCK ? "exact age poll_time - pulse_clock once either side's stamp " \
                                                       "has moved since the start" : "exact", \
    .policy = { [SEM_PROFILE_E_M] = EXCLUDED_E_M(id) ? SEM_EXCLUDED : FIELD_POLICY(id) }, \
    .policy_reason = POLICY_REASON(id, mean), .meaning = SEM_MEANING_##mean,        \
    .native64 = N64_INFO(id, mean, xf), \
    .scenarios = RACE1

/* A field of a guest owner: `where` names the owner for E's source, `native`
 * the M owner that would hold it. */
#define OWNED_ENTRY(id, nm, member, ...) OWNED_ENTRY_WITH_GUEST(member, id, nm, member, __VA_ARGS__)
#define OWNED_ENTRY_WITH_GUEST(guest_member, id, nm, member, off, ty, ar, xf, sub, mean, comps, un, desc, ev,   \
                               owner, sc, n, ident, valid, where, native, shared)                              \
    [SEM_##id] = {                                                                                             \
        FIELD_COMMON(id, nm, off, ty, ar, xf, sub, mean, comps, un, desc, ev),                                  \
        .scope = sc, .entities = n, .entity_identity = ident, \
        .boundaries = RACE_BOUNDARIES,                                                                         \
        .source = { [SEM_MACHINE_E] = { where " +" #off " (" #guest_member ")", true },                         \
                    [SEM_MACHINE_M] = { RETAIL_WEAPON_ONLY(id) ? "not stored in native CallbackRecord" : \
                                       (owner) == SEM_OWNER_WEAPON ? "semantic_native.c: CallbackRecord" : \
                                       "semantic_native.c: " native #member, M_IMPLEMENTED(id) } },           \
        .guest = { owner, off, SEM_XFORM_##xf }, .layout_sharing = shared,                                      \
        .validity = valid TRANSFORM_VALIDITY,                                                                   \
    },

#define CAMERA_IDENTITY "racer k's camera: the one its row's +0x368 points at"
#define CAMERA_VALIDITY                                                          \
    "sampled at every start and update for each live racer; a null camera, "     \
    "object or matrix pointer is absent; one outside RAM is invalid"
#define CAMERA_SHARED "retail camera layout offsets checked against the guest extraction"
#define WEAPON_IDENTITY                                                          \
    "pool slot k of the thirty records at *801d4b08: which slot a weapon "       \
    "takes is the original allocator's order, part of the contract"
#define WEAPON_VALIDITY                                                          \
    "sampled at every start and update, every slot whether live or spent: a "    \
    "spent record keeps its last values; a bad pool pointer is invalid"
#define WEAPON_SHARED "retail weapon layout offsets checked against the guest extraction"
#define SOUND_VALIDITY "sampled at every start and update, every record whether in use or not"
#define SOUND_SHARED                                                             \
    "retail voice layout offsets checked against the guest extraction; M's " \
    "sound_state.h records copy in and out of these rows at matching offsets"

#define SHIP_ENTRY(...)                                                                                      \
    OWNED_ENTRY(__VA_ARGS__, SEM_OWNER_SHIP, SEM_SCOPE_SHIP, SEM_GUEST_SHIP_COUNT, SHIP_IDENTITY,            \
                SHIP_VALIDITY, "guest Ship row", "ShipRacerRuntime.ships[k].", SHIP_SHARED)
#define RACER_ENTRY(id, nm, member, ...) RACER_LAYOUT_ENTRY(member, id, nm, member, __VA_ARGS__)
#define RACER_RECORDING_ENTRY(F, id, nm, guest, member, ...) RACER_LAYOUT_ENTRY(guest, id, nm, member, __VA_ARGS__)
#define RACER_LAYOUT_ENTRY(guest, id, nm, member, ...) \
    OWNED_ENTRY_WITH_GUEST(guest, id, nm, member, __VA_ARGS__, SEM_OWNER_RACER, SEM_SCOPE_RACER, \
                          SEM_GUEST_RACER_MAX, RACER_IDENTITY, RACER_VALIDITY, "guest Racer row",    \
                          "ShipRacerRuntime.racers[k].", RACER_SHARED)
#define CAMERA_ENTRY(...)                                                                                    \
    OWNED_ENTRY(__VA_ARGS__, SEM_OWNER_CAMERA, SEM_SCOPE_CAMERA, SEM_GUEST_RACER_MAX, CAMERA_IDENTITY,      \
                CAMERA_VALIDITY, "guest ViewCamera", "the racer camera's ", CAMERA_SHARED)
#define CAMERA_OBJECT_ENTRY(...)                                                                             \
    OWNED_ENTRY(__VA_ARGS__, SEM_OWNER_CAMERA_OBJECT, SEM_SCOPE_CAMERA, SEM_GUEST_RACER_MAX, CAMERA_IDENTITY, \
                CAMERA_VALIDITY, "guest ViewObject of the camera", "the racer camera object's ", CAMERA_SHARED)
#define CAMERA_MATRIX_ENTRY(...)                                                                             \
    OWNED_ENTRY(__VA_ARGS__, SEM_OWNER_CAMERA_MATRIX, SEM_SCOPE_CAMERA, SEM_GUEST_RACER_MAX, CAMERA_IDENTITY, \
                CAMERA_VALIDITY, "guest MATRIX of the camera object", "the racer camera matrix's ",           \
                CAMERA_SHARED)
#define WEAPON_ENTRY(...)                                                                                    \
    OWNED_ENTRY(__VA_ARGS__, SEM_OWNER_WEAPON, SEM_SCOPE_WEAPON, SEM_GUEST_WEAPON_COUNT, WEAPON_IDENTITY,   \
                WEAPON_VALIDITY, "guest Weapon record", "the weapon pool record's ", WEAPON_SHARED)
#define VOICE_ENTRY(...)                                                                                     \
    OWNED_ENTRY(__VA_ARGS__, SEM_OWNER_SOUND_VOICE, SEM_SCOPE_SOUND_VOICE, SEM_GUEST_SOUND_COUNT,           \
                "voice channel k of DAT_801d63ec[24]", SOUND_VALIDITY, "guest SpuChannel",                  \
                "ShipSoundChannel ", SOUND_SHARED)
#define SLOT_ENTRY(...)                                                                                      \
    OWNED_ENTRY(__VA_ARGS__, SEM_OWNER_SOUND_SLOT, SEM_SCOPE_SOUND_SLOT, SEM_GUEST_SOUND_COUNT,             \
                "effect slot k of DAT_801d674c[24]", SOUND_VALIDITY, "guest SfxSlot", "ShipSoundSlot ",     \
                SOUND_SHARED)
#define POOL_IDENTITY(id, access, root, offset, stride, count, sub, ident, ev) \
    static const char pool_identity_##id[] = ident;
SEM_POOL_OWNERS(POOL_IDENTITY)
#undef POOL_IDENTITY
#define POOL_ENTRY(owner, ...) \
    OWNED_ENTRY(__VA_ARGS__, SEM_OWNER_##owner, SEM_SCOPE_POOL, SEM_POOL_##owner##_COUNT, \
                pool_identity_##owner, "start/update (progression also entry/exit); retained numeric slots; " \
                "particle section applies only while active (init leaves it unconstructed, spawn writes it); " \
                "null pools, unused backdrop groups, gated particle/debris records, disabled or gated trail pairs, unreachable trail slots 62/63 and lap entries beyond race.route_count absent; " \
                "lap count must fit the 640-entry capacity and current circuit section count; " \
                "out-of-RAM ranges or bad counts invalid", \
                "guest pool " #owner, "M's " #owner " member ", GLOBAL_SHARED)
#define GLOBAL_ENTRY(id, nm, member, off, ty, ar, xf, sub, mean, comps, un, desc, ev)                \
    [SEM_##id] = {                                                                                   \
        FIELD_COMMON(id, nm, off, ty, ar, xf, sub, mean, comps, un, desc, ev),                        \
        .scope = SEM_SCOPE_GLOBAL, .entities = 1, .entity_identity = "the race",                         \
        .boundaries = RACE_BOUNDARIES,                                                                   \
        .source = { [SEM_MACHINE_E] = { "guest RAM " #off, true },                                    \
                    [SEM_MACHINE_M] = { "semantic_native.c: native owner of " #off, M_IMPLEMENTED(id) } }, \
        .guest = { SEM_OWNER_GLOBAL, off, SEM_XFORM_##xf }, .layout_sharing = GLOBAL_SHARED,          \
        .validity = "sampled at every race start/update" TRANSFORM_VALIDITY,                           \
    },

const SemDef SEM_REGISTRY[SEM_OBS_COUNT] = {
    [SEM_LIFECYCLE_FIELD_SESSION] = {
        .name = "lifecycle.field_since_session",
        .description = "PAL fields (vertical blanks) since the race session was entered, including "
                       "loading/setup before the first start; diagnostic elapsed time",
        .subsystem = SEM_SUB_LIFECYCLE, .scope = SEM_SCOPE_GLOBAL, .entities = 1,
        .entity_identity = "the session",
        .type = SEM_U32, .arity = 1, .components = "fields",
        .units = "PAL fields, 0 at the session entry boundary",
        .source = {
            [SEM_MACHINE_E] = { "emulated vertical blank count at the boundary minus that at 8012268c entry", true },
            [SEM_MACHINE_M] = { "ShipPsyzClock.fields minus the native session-entry field", true },
        },
        .layout_sharing = "a clock count, not a layout",
        .evidence = "8012268c is the race session; main 80116128 calls it",
        .validity = "every race start and update of every session",
        .boundaries = RACE_BOUNDARIES,
        .role = SEM_ROLE_DIAGNOSTIC, .modality = SEM_MODALITY_STATE, .influence = SEM_INFLUENCE_UNRESOLVED,
        .time = SEM_TIME_FIELD, .comparator = "exact",
        .policy = { [SEM_PROFILE_E_M] = SEM_DIAGNOSTIC },
        .policy_reason = "initial loading/setup duration is diagnostic-only; a faster load leaves a constant "
                         "offset without changing race cadence. lifecycle.field_since_start and gameplay "
                         "clocks still gate post-start timing",
        .meaning = SEM_MEANING_ESTABLISHED, .scenarios = RACE1,
        .native64 = {SEM_N64_YES, "Relative PAL duration is meaningful; initial loading duration remains diagnostic by policy."},
    },
    [SEM_LIFECYCLE_FIELD_START] = {
        .name = "lifecycle.field_since_start",
        .description = "PAL fields since the first update-loop entry of the current (re)start",
        .subsystem = SEM_SUB_LIFECYCLE, .scope = SEM_SCOPE_GLOBAL, .entities = 1,
        .entity_identity = "the current start of the session",
        .type = SEM_U32, .arity = 1, .components = "fields",
        .units = "PAL fields, 0 at the start boundary",
        .source = {
            [SEM_MACHINE_E] = { "emulated vertical blank count minus that at the first 8012324c after the last 80123060 setup", true },
            [SEM_MACHINE_M] = { "ShipPsyzClock.fields minus the first native update-loop entry after restart", true },
        },
        .layout_sharing = "a clock count, not a layout",
        .evidence = "80123060 arms a start before per-start setup; its first 8012324c entry, after the "
                    "last setup call 80116ec0, anchors elapsed race fields just before update 80123250. "
                    "801247f4 can revisit 8012324c without setup; that does not re-anchor. Restarts "
                    "return to 80123060 through 801247b8/801247c0 and arm a new origin",
        .validity = "start and update boundaries",
        .boundaries = SEM_AT_BIT(SEM_AT_START) | SEM_AT_BIT(SEM_AT_UPDATE),
        .role = SEM_ROLE_LOGIC, .modality = SEM_MODALITY_STATE, .influence = SEM_INFLUENCE_DIRECT,
        .time = SEM_TIME_FIELD, .comparator = "exact",
        .policy = CLASSIC_REQUIRED,
        .policy_reason = "elapsed fields since each start enforce update cadence independently of initial "
                         "loading duration. User-approved boundary exception (registry 30): not sampled at "
                         "session exit, which follows race_exit's exit loading screen and music fade",
        .meaning = SEM_MEANING_ESTABLISHED, .scenarios = RACE1 " (one start; no restart yet)",
        .native64 = {SEM_N64_YES, "Relative PAL fields enforce native update cadence without comparing absolute boot clocks."},
    },
    [SEM_RNG_BIOS_STATE] = {
        .name = "rng.bios_state",
        .description = "the BIOS rand() generator's latent state, whether or not the session draws from it",
        .subsystem = SEM_SUB_RACE, .scope = SEM_SCOPE_GLOBAL, .entities = 1, .entity_identity = "the generator",
        .type = SEM_U32, .arity = 1, .components = "state",
        .units = "LCG state: state * 1103515245 + 12345 per draw, draw = (state >> 16) & 0x7fff",
        .source = {
            [SEM_MACHINE_E] = { "tapped BIOS A0:2F/30 state (retro_goose_bios_rand)", true },
            [SEM_MACHINE_M] = { "ShipBiosRandom.state (bios_libc.h)", true },
        },
        .layout_sharing = "the HLE BIOS's own state, outside guest RAM",
        .evidence = "main 80116128 seeds srand from root counter F2000001 (80162c80) at boot, before the "
                    "menu, then 80117790 draws once for the roster; race1 draws nothing in the race",
        .validity = "every race start and update",
        .boundaries = RACE_BOUNDARIES,
        .role = SEM_ROLE_DIAGNOSTIC, .modality = SEM_MODALITY_STATE, .influence = SEM_INFLUENCE_UNRESOLVED,
        .time = SEM_TIME_EVENT, .comparator = "exact",
        .policy = { [SEM_PROFILE_E_M] = SEM_DIAGNOSTIC },
        .policy_reason = "the seed comes from boot timing; until the session draws, nothing consumes it. "
                         "rng.session_draws gates every draw the session makes",
        .meaning = SEM_MEANING_ESTABLISHED, .scenarios = RACE1,
        .native64 = {SEM_N64_YES, "The BIOS RNG algorithm and state affect gameplay; pre-draw boot seed differences remain diagnostic."},
    },
    [SEM_RNG_SESSION_DRAWS] = {
        .name = "rng.session_draws",
        .description = "the random draws the race session consumed: how many, and the generator state "
                       "after the last; equal states after equal counts mean every draw was equal, since "
                       "the generator is a bijection",
        .subsystem = SEM_SUB_RACE, .scope = SEM_SCOPE_GLOBAL, .entities = 1, .entity_identity = "the generator",
        .type = SEM_U32, .arity = 2, .components = "draws,state_after_last",
        .units = "draws since the session entry boundary; LCG state, 0 while the session has drawn nothing",
        .source = {
            [SEM_MACHINE_E] = { "tapped BIOS A0:2F draw count and state (retro_goose_bios_rand)", true },
            [SEM_MACHINE_M] = { "ShipBiosRandom.draws and state (bios_libc.h)", true },
        },
        .layout_sharing = "the HLE BIOS's own state, outside guest RAM",
        .evidence = "BIOS A0:2F is the game's rand; native rand calls go through the guest stub 80162cb8",
        .validity = "every race start and update",
        .boundaries = RACE_BOUNDARIES,
        .role = SEM_ROLE_LOGIC, .modality = SEM_MODALITY_STATE, .influence = SEM_INFLUENCE_DIRECT,
        .time = SEM_TIME_EVENT, .comparator = "exact",
        .policy = CLASSIC_REQUIRED, .policy_reason = "random draws decide gameplay",
        .native64 = {SEM_N64_YES, "Draw count and resulting RNG state affect future native gameplay."},
        .meaning = SEM_MEANING_ESTABLISHED, .scenarios = RACE1 " (no draws in the race)",
    },
    SEM_SHIP_FIELDS(SHIP_ENTRY)
    SEM_RACER_FIELDS_WITH_RECORDING(RACER_ENTRY, RACER_RECORDING_ENTRY)
    SEM_CAMERA_FIELDS(CAMERA_ENTRY)
    SEM_CAMERA_OBJECT_FIELDS(CAMERA_OBJECT_ENTRY)
    SEM_CAMERA_MATRIX_FIELDS(CAMERA_MATRIX_ENTRY)
    SEM_WEAPON_FIELDS(WEAPON_ENTRY)
    SEM_SOUND_VOICE_FIELDS(VOICE_ENTRY)
    SEM_SOUND_SLOT_FIELDS(SLOT_ENTRY)
    SEM_GLOBAL_FIELDS(GLOBAL_ENTRY)
    SEM_POOL_FIELDS(POOL_ENTRY)
};

#define ROW(owner, field, at, note) { owner, field, at, SEM_AUDIT_UNRESOLVED, NULL, note }

/* Ship rows are tiled by registered observations (check-semantic proves
 * it), so only the identity byte appears here. Everything else is state
 * examined but not yet registered. */
const SemAuditEntry SEM_AUDIT[] = {
    { "Ship", "ship_index", "+0x15a", SEM_AUDIT_COVERED, "ship[].physics.position",
      "the slot identity every ship observation validates" },
    /* Racer rows are tiled by registered observations but for these
     * pointers (check-semantic proves it): each needs a canonical identity
     * for what it points at, not its address. */
    { "Racer", "reset blocks A/B/C", "+0x4c/+0x50/+0x54", SEM_AUDIT_REGISTERED,
      "effect.reset_a[].index", "all three block headers and seven retained entries per racer; reference topology canonicalized" },
    { "Racer", "DRAWENV A/B", "+0xe4/+0xe8", SEM_AUDIT_REGISTERED,
      "hud.drawenv_a[].clip", "both 28-byte environments tiled, including clip, offset, texture window, flags and colour" },
    ROW("Racer", "recording.bits", "+0x200", "the local recording's u16 bitstream; its buffer is not audited"),
    ROW("Racer", "remote.bits", "+0x2ec", "the remote recording's bitstream; its buffer is not audited"),
    ROW("Racer", "unknown_338, unknown_340", "+0x338", "pointers whose targets are not audited"),
    { "Racer", "camera", "+0x368", SEM_AUDIT_COVERED, "camera[].rotation",
      "dereferenced: camera[].* compare the ViewCamera, its object's position and its matrix, not the address" },
    { "Racer", "camera_transform and full camera transforms", "+0x36c", SEM_AUDIT_REGISTERED,
      "racer[].camera.transform_reference", "racers_allocate.c identifies this as camera.object.rotation; both full 0x50-byte TransformObject records are tiled, including retained cache, padding and tail" },
    ROW("ViewCamera", "object, other viewports", "ViewCamera +0x00",
        "the object pointer is dereferenced; cameras not reached from a racer row are not sampled"),
    { "weapons", "scene reservations and pickup reservations", "801d7344, 80178364, 801ea988",
      SEM_AUDIT_REGISTERED, "weapon.scene[].reserved", "all 92 entries reserved/tail halfwords and per-ship/type-four reservations; scene model pointer targets remain unresolved below" },
    ROW("weapons", "scene node/model object graphs", "SceneNodeEntry.node", "only reservation and retained tail state registered; node object/primitive/transform ownership is not complete"),
    { "world", "ambient birds and their private random state", "8018811c", SEM_AUDIT_REGISTERED,
      "world.bird[].position", "all count-selected bird rows tiled, section/face/callback identities canonicalized; private RandRecord followed" },
    { "world", "backdrop groups, sprites and objects", "801e21f4", SEM_AUDIT_REGISTERED,
      "effect.backdrop.counts", "all four group capacities, up to 64 sprites and 9 objects per group; invalid group/count fails, unused groups absent" },
    ROW("world", "track objects, hazards, gates and billboards", "scene owners", "scene graphs, mutable circuit geometry and world event ownership not complete"),
    { "effects", "particle pool, allocation stack, debris and trail rings", "801e1b20, 801e1b10, 801e1f08",
      SEM_AUDIT_REGISTERED, "effect.particle[].active", "all 31 particle records, 128 debris and 64 optional trail records tiled; free stack order and ring cursors registered" },
    ROW("effects", "trail resources, weather and other dynamic event/spawn pools", "801def08 and event owners",
        "TrailResource/TrailChoices graph, weather lanes, event scripts, callbacks and spawn pool ownership not complete"),
    { "HUD", "rival arrow, route icon", "Racer +0xf8, +0x108", SEM_AUDIT_REGISTERED, "racer[].hud.rival_arrow",
      "racer[].hud.route_icon also" },
    { "HUD", "energy and route blink owners, energy easing, widget timers", "801ce818, 801ce890, 801ea998",
      SEM_AUDIT_REGISTERED, "hud.energy.blink[]", "all 15 energy/route blink records tiled; energy targets, display/fraction, timers, pause/shade/disable, score/tally inputs registered" },
    ROW("HUD", "flash globals, packet/resource mutation and text state", "hud owners",
        "shared drawable resources and their animation/state feedback are not yet fully audited"),
    { "race", "lap, lap times, race time, progress, place", "Ship +0xf0..+0x165, Racer +0x59",
      SEM_AUDIT_REGISTERED, "ship[].race.lap", "ship[].race.lap_times/time/progress and racer[].race.place also" },
    { "race", "wreck counters, lap slots and finish persistence", "801e9da4, 80194b98, 80188a10, 8018ae44",
      SEM_AUDIT_REGISTERED, "race.lap_slot[].position", "all 640 LapSlots tiled, wrecks registered; 352 records, awards, unlock rows, championship bests and pending name-entry state sampled through session exit" },
    ROW("progression", "profile alternative views, league/results/challenge state", "80188a10 remainder, 8018ad40/8018ad88",
        "record/award/unlock/best rows registered; remaining profile bytes and overlapping persistent owners need semantic classification"),
    { "sound", "non-music SPU output from the line", "SPU mix", SEM_AUDIT_COVERED, "sound.effects",
      "every SPU register write of every race part, as events and as a canonical render (sound.effects.render); "
      "writes before the line are not paired" },
    { "sound", "voice channels and effect slots", "801d63ec, 801d674c", SEM_AUDIT_REGISTERED,
      "sound.voice[].pitch", "sound.voice[].* and sound.slot[].* tile both records" },
    { "sound", "sample table, driver controls, engine and spatial state", "801d59ec, 80175e68, 801e14fc",
      SEM_AUDIT_REGISTERED, "sound.sample[].size", "all 128 sample rows tiled; driver release/cursor/mute/upload/control bytes, engine pulse/reverb and all spatial gain/slot/source/mapping/position/listener records registered" },
    { "video", "scanout pictures from the line", "GPU", SEM_AUDIT_COVERED, "video.picture",
      "every race frame; the race-entry loading pictures before the line are not paired" },
    ROW("lifecycle", "loading/setup state between session entry and the first start", "8012268c",
        "globals, profile state and the race configuration are sampled at entry/exit as well as start/update; intermediate loading state, pictures and sound are not paired"),
    ROW("static inventory", "all original BSS and initialized data-map regions", "docs/semantic-state-inventory.md",
        "byte-exact BSS declaration inventory and observed-byte accounting; unmapped/unknown static state is not assumed irrelevant"),
    ROW("dynamic inventory", "every direct primary allocator reference in original src C bodies", "docs/semantic-state-inventory.md",
        "allocation source inventory is independent of replay reachability; constructors, aliases, reclamation and indirect/overlay allocation need dispositions"),
};

#define OUT_REQUIRED CLASSIC_REQUIRED
#define OUT_EXCLUDED { [SEM_PROFILE_E_M] = SEM_EXCLUDED }
#define LINE_COVERAGE "every race part from the line (the first frame the race clock runs) to its end, paired " \
                      "by race frame; race-entry loading before the line is not paired; its duration difference " \
                      "is diagnostic-only (lifecycle.field_since_session)"

const SemOutputDef SEM_OUTPUTS[SEM_OUT_COUNT] = {
    [SEM_OUT_PICTURE] = {
        .name = "video.picture",
        .description = "the presented picture",
        .capture = "the machine's scanout as sent over the link (LinkFrame width x height RGB), before the "
                   "window scales it or draws its overlay",
        .comparator = "the window's lockstep picture check: equal dimensions and FNV-64 of the RGB bytes; "
                      "--desync-dir keeps both pictures of each episode's first frame",
        .evidence = "the window's lockstep pairs both machines' race frame k of the same race part",
        .coverage = LINE_COVERAGE,
        .policy = OUT_REQUIRED,
        .policy_reason = "classic M pictures must be the original's",
        .native64 = {SEM_N64_YES, "Classic-port scanout pixels are observable independently of host pointer width."},
    },
    [SEM_OUT_EFFECTS] = {
        .name = "sound.effects",
        .description = "what the game tells the SPU: key on/off, voice pitch and volume, and global sound "
                       "registers, which carry all sound but music",
        .capture = "every SPU register halfword the machine writes (LinkSpuWrite), by race frame",
        .comparator = "events, one to one, at most one race frame apart: a key on (start and loop address, "
                      "pitch, volumes, ADSR from the registers it keys) pairs by content, not voice; pitch, "
                      "volume and key off writes pair in order within the paired notes; every other global "
                      "register write pairs in order per register. An unpaired event, a differing field or "
                      "an offset over one frame fails. Offsets and key ons on another voice are counted",
        .evidence = "the SDK reaches the SPU only through register stores",
        .coverage = LINE_COVERAGE,
        .policy = OUT_REQUIRED,
        .policy_reason = "with music off, every remaining sound must be the original's, to the frame",
        .native64 = {SEM_N64_CANONICAL, "Compare note/event content by role, not hardware voice assignment or native pointers."},
    },
    [SEM_OUT_RENDER] = {
        .name = "sound.effects.render",
        .description = "the waveform of sound.effects' writes, without their place within the frame",
        .capture = "both sides' SPU writes, each applied at the start of its race frame to the window's own "
                   "SPU (spu.c), from the reference's SPU state at the line; a fixed sample count per race frame",
        .comparator = "exact: sample by sample, as sound.diagnostic.samples; a sound RAM upload during the race "
                      "cannot be rendered and fails",
        .evidence = "the same SPU code and start for both: only the two write streams differ",
        .coverage = LINE_COVERAGE,
        .policy = OUT_REQUIRED,
        .policy_reason = "the sound must be the original's, waveform for waveform",
        .native64 = {SEM_N64_YES, "Render equivalent effect events from the same SPU start state."},
    },
    [SEM_OUT_SAMPLES] = {
        .name = "sound.diagnostic.samples",
        .description = "the SPU's output: every voice and the reverb, which carry all sound but music",
        .capture = "the SPU stream sent over the link (spu_take, 16-bit stereo at 44100 Hz), before the window's "
                   "audio streams, gain and device resampling",
        .comparator = "exact: sample by sample by index within the race part, independent of how frames chunk "
                      "it; a side emitting more samples in a part is a duration mismatch",
        .evidence = "the machines mix the SPU with no CD input (hal.c spu_run passes none to spu_run_cd): CD "
                    "audio and XA leave on their own streams, so this stream holds no music. --music off only "
                    "mutes the window's CD and XA streams",
        .coverage = LINE_COVERAGE,
        .policy = { [SEM_PROFILE_E_M] = SEM_EXCLUDED },
        .policy_reason = "a register write's place within the frame moves its sound by samples; "
                         "sound.effects bounds that",
        .native64 = {SEM_N64_YES, "PCM is observable on native64 too; its current profile exclusion concerns sub-frame timing, not applicability."},
    },
    [SEM_OUT_MUSIC] = {
        .name = "sound.music",
        .description = "CD audio and XA streams",
        .capture = "the link's CD and XA streams",
        .comparator = "none: counted only",
        .evidence = "the drive's CD-DA and XA decoders, separate from the SPU stream",
        .coverage = "counted from the line",
        .policy = OUT_EXCLUDED,
        .policy_reason = "music is out of scope; its emitted frames are counted so the exclusion stays visible",
        .native64 = {SEM_N64_YES, "Music output remains meaningful on native64; exclusion is this profile's scope, not pointer-width incompatibility."},
    },
};

const size_t SEM_AUDIT_COUNT = sizeof SEM_AUDIT / sizeof *SEM_AUDIT;

const char *sem_boundary_name(SemBoundary b)
{
    static const char *const names[SEM_AT_COUNT] = { "session entry", "start", "update", "session exit" };
    return b < SEM_AT_COUNT ? names[b] : "?";
}

const char *sem_status_name(SemStatus s)
{
    static const char *const names[SEM_STATUS_COUNT] = { "ok", "absent", "unavailable", "invalid" };
    return s < SEM_STATUS_COUNT ? names[s] : "?";
}

const char *sem_profile_name(SemProfile p)
{
    static const char *const names[SEM_PROFILE_COUNT] = { "E-M classic" };
    return p < SEM_PROFILE_COUNT ? names[p] : "?";
}

const char *sem_subsystem_name(SemSubsystem s)
{
    static const char *const names[SEM_SUB_COUNT] = {
        "lifecycle", "race", "physics", "control", "AI", "weapons", "camera", "animation", "HUD", "sound",
        "video", "progression",
    };
    return s < SEM_SUB_COUNT ? names[s] : "?";
}

const char *sem_machine_name(SemMachine m)
{
    static const char *const names[SEM_MACHINE_COUNT] = { "E", "M" };
    return m < SEM_MACHINE_COUNT ? names[m] : "?";
}

uint32_t sem_pool_live_offset(SemOwner owner)
{
    switch (owner) {
    /* Retail particles sit after a four-byte arena header, so the record's own gate
     * byte at +0x40 is +0x44 in the shared row model. Debris records have no header. */
    case SEM_OWNER_PARTICLE: return 0x44;
    case SEM_OWNER_DEBRIS: return 0x2c;
    default: return SEM_POOL_ALWAYS_LIVE;
    }
}

const char *sem_policy_name(SemPolicy p)
{
    static const char *const names[] = { "required", "diagnostic", "excluded" };
    return p <= SEM_EXCLUDED ? names[p] : "?";
}

static const char *type_name(SemType t)
{
    static const char *const names[] = { "s32", "u32", "s16", "u16", "s8", "u8" };
    return names[t];
}

static const char *scope_name(SemScope s)
{
    static const char *const names[] = { "global", "ship", "racer", "racer camera", "weapon", "sound voice",
                                         "sound slot", "pool" };
    return names[s];
}

static const char *role_name(SemRole r)
{
    static const char *const names[] = { "logic", "presentation", "output", "diagnostic" };
    return names[r];
}

static const char *modality_name(SemModality m)
{
    static const char *const names[] = { "state", "video", "audio", "input", "persistence" };
    return names[m];
}

static const char *influence_name(SemInfluence i)
{
    static const char *const names[] = { "direct", "feedback", "presentation only", "unresolved" };
    return names[i];
}

static const char *time_name(SemTime t)
{
    static const char *const names[] = { "simulation update", "PAL field", "render", "audio sample",
                                         "event" };
    return names[t];
}

static const char *audit_name(SemAudit a)
{
    static const char *const names[] = { "registered", "covered", "irrelevant", "unresolved" };
    return names[a];
}

const char *sem_native64_name(SemNative64 status)
{
    static const char *const names[] = {"needs audit", "yes", "canonicalize", "no"};
    return names[status];
}

static SemNative64Info audit_native64(const SemAuditEntry *entry)
{
    if (entry->observation)
        for (unsigned i = 0; i < SEM_OBS_COUNT; ++i)
            if (!strcmp(entry->observation, SEM_REGISTRY[i].name)) return SEM_REGISTRY[i].native64;
    if (entry->disposition == SEM_AUDIT_IRRELEVANT)
        return (SemNative64Info){SEM_N64_NO, entry->note};
    return (SemNative64Info){SEM_N64_AUDIT, "Owner/lifetime/consumers need audit; byte coverage alone does not establish native64 applicability."};
}

void sem_catalogue(FILE *out)
{
    fprintf(out, "# Semantic registry\n\n"
                 "Generated by `make semantic-catalogue` from `src/semantic_registry.c` (registry version "
                 "%d). Do not edit; `make check-semantic` fails when this file is stale.\n\n",
            SEM_REGISTRY_VERSION);
    fputs("Required policies apply when exercised. Valid rows with no comparable values are "
          "coverage-only NOT EXERCISED, not requirements for that run. Missing/invalid data, "
          "one-sided presence and actual differences still fail; an entirely unexercised "
          "comparison cannot pass. Native64 applicability is separate from extraction availability, "
          "policy and results: yes, canonicalize, no, or needs audit. It never changes comparison policy.\n\n", out);
    fprintf(out, "## Observations\n\n| Name | Subsystem | Scope | Type | %s | Native64 applicability |\n"
                 "| --- | --- | --- | --- | --- | --- |\n",
            sem_profile_name(SEM_PROFILE_E_M));
    for (int i = 0; i < SEM_OBS_COUNT; i++) {
        const SemDef *d = &SEM_REGISTRY[i];
        fprintf(out, "| `%s` | %s | %s x%u | %s[%u] | %s | %s |\n", d->name, sem_subsystem_name(d->subsystem),
                scope_name(d->scope), d->entities, type_name(d->type), d->arity,
                sem_policy_name(d->policy[SEM_PROFILE_E_M]),
                sem_native64_name(d->native64.status));
    }
    for (int i = 0; i < SEM_OBS_COUNT; i++) {
        const SemDef *d = &SEM_REGISTRY[i];
        fprintf(out, "\n### `%s`\n\n%s.\n\n", d->name, d->description);
        fprintf(out, "- Wire id: %d\n", i);
        fprintf(out, "- Native64 applicability: %s — %s\n", sem_native64_name(d->native64.status), d->native64.reason);
        fprintf(out, "- Entity: %s\n", d->entity_identity);
        fprintf(out, "- Value: %s[%u] (%s); %s\n", type_name(d->type), d->arity, d->components, d->units);
        switch (d->guest.transform) {
        case SEM_XFORM_NONE: break;
        case SEM_XFORM_SECTION:
            fputs("- Canonical form: the referenced section's index, not its address\n", out);
            break;
        case SEM_XFORM_CODE:
            fputs("- Canonical form: the original function entry the code pointer names\n", out);
            break;
        case SEM_XFORM_REFERENCE:
            fputs("- Canonical form: registered owner id * SEM_ENTITY_MAX + row index; first owner if aliased\n", out);
            break;
        case SEM_XFORM_FACE:
            fputs("- Canonical form: the referenced face's index, not its address\n", out);
            break;
        case SEM_XFORM_BIRD_MODEL:
            fputs("- Canonical form: first matching model slot; gulls 1..17, bbirds 18..33\n", out);
            break;
        }
        fputs("- Sampled at:", out);
        for (int b = 0; b < SEM_AT_COUNT; b++)
            if (d->boundaries & SEM_AT_BIT(b)) fprintf(out, " %s;", sem_boundary_name((SemBoundary)b));
        fputc('\n', out);
        fprintf(out, "- Validity: %s\n", d->validity);
        fprintf(out, "- Classification: %s, %s, influence %s, %s time, comparator %s\n", role_name(d->role),
                modality_name(d->modality), influence_name(d->influence), time_name(d->time), d->comparator);
        fprintf(out, "- Meaning: %s\n", d->meaning == SEM_MEANING_ESTABLISHED ? "established" : "provisional");
        fprintf(out, "- Evidence: %s\n", d->evidence);
        fputs("- Sources:\n", out);
        for (int m = 0; m < SEM_MACHINE_COUNT; m++)
            fprintf(out, "  - %s: %s%s\n", sem_machine_name((SemMachine)m), d->source[m].source,
                    d->source[m].implemented ? "" : " (not implemented)");
        fprintf(out, "- Layout sharing: %s\n", d->layout_sharing);
        fprintf(out, "- Policy: %s\n", d->policy_reason);
        fprintf(out, "- Scenarios: %s\n", d->scenarios);
    }
    fprintf(out, "\n## Outputs\n\n| Name | %s | Native64 applicability |\n| --- | --- | --- |\n",
            sem_profile_name(SEM_PROFILE_E_M));
    for (int i = 0; i < SEM_OUT_COUNT; i++) {
        const SemOutputDef *d = &SEM_OUTPUTS[i];
        fprintf(out, "| `%s` | %s | %s |\n", d->name, sem_policy_name(d->policy[SEM_PROFILE_E_M]),
                sem_native64_name(d->native64.status));
    }
    for (int i = 0; i < SEM_OUT_COUNT; i++) {
        const SemOutputDef *d = &SEM_OUTPUTS[i];
        fprintf(out, "\n### `%s`\n\n%s.\n\n- Capture: %s\n- Comparator: %s\n- Evidence: %s\n- Coverage: %s\n"
                     "- Policy: %s\n",
                d->name, d->description, d->capture, d->comparator, d->evidence, d->coverage, d->policy_reason);
        fprintf(out, "- Native64 applicability: %s — %s\n", sem_native64_name(d->native64.status), d->native64.reason);
    }
    size_t counts[SEM_AUDIT_UNRESOLVED + 1] = { 0 };
    for (size_t i = 0; i < SEM_AUDIT_COUNT; i++) counts[SEM_AUDIT[i].disposition]++;
    fprintf(out, "\n## Audit inventory\n\n%zu entries: %zu registered, %zu covered, %zu irrelevant, "
                 "%zu unresolved.\n\n| Owner | Field | Where | Disposition | Observation | Note | Native64 applicability | Native64 rationale |\n"
                 "| --- | --- | --- | --- | --- | --- | --- | --- |\n",
            SEM_AUDIT_COUNT, counts[SEM_AUDIT_REGISTERED], counts[SEM_AUDIT_COVERED],
            counts[SEM_AUDIT_IRRELEVANT], counts[SEM_AUDIT_UNRESOLVED]);
    for (size_t i = 0; i < SEM_AUDIT_COUNT; i++) {
        const SemAuditEntry *a = &SEM_AUDIT[i];
        SemNative64Info n64 = audit_native64(a);
        fprintf(out, "| %s | %s | %s | %s | %s | %s | %s | %s |\n", a->owner, a->field, a->where, audit_name(a->disposition),
                a->observation ? a->observation : "", a->note ? a->note : "", sem_native64_name(n64.status), n64.reason);
    }
}
