/* The sound processor: twenty-four ADPCM voices under gaussian interpolation,
 * counter-based envelopes and volume sweeps, pitch modulation, noise, and the
 * Mednafen reverb network. spu_run supplies silent CD input; G can also
 * supply decoded CD audio explicitly. */

#include "wipe/spu.h"
#include "psyz/psyz_memory.h"
#include "spu_gauss.h"

#include <stdbool.h>
#include <string.h>

#define SPU_VOICES    24
#define ALL_VOICES    ((1u << SPU_VOICES) - 1u)
#ifdef SHIP_DS
#define SPU_RAM_SIZE  (16u * 1024u) /* the DS port has no PS1 sound mixing yet */
#else
#define SPU_RAM_SIZE  (512u * 1024u)
#endif
#define SPU_BASE   0x1F801C00u
#define SPU_END    0x1F801E00u
#define RAM_MASK   (SPU_RAM_SIZE - 1u)

/* Null unless a host-side capture wants the write stream; see wipe/spu.h. */
SpuWriteRegHook spu_write_reg_hook;
SpuWriteRamHook spu_write_ram_hook;

/* Global registers, as byte offsets from the base. */
enum {
    R_MVOL_L  = 0x180, R_MVOL_R = 0x182,
    R_VLOUT   = 0x184, R_VROUT  = 0x186,
    R_KON_LO  = 0x188, R_KON_HI = 0x18A,
    R_KOFF_LO = 0x18C, R_KOFF_HI = 0x18E,
    R_PMON_LO = 0x190, R_PMON_HI = 0x192,
    R_NON_LO  = 0x194, R_NON_HI = 0x196,
    R_EON_LO  = 0x198, R_EON_HI = 0x19A,
    R_ENDX_LO = 0x19C, R_ENDX_HI = 0x19E,
    R_MBASE   = 0x1A2, R_IRQ    = 0x1A4,
    R_TSA     = 0x1A6, R_FIFO   = 0x1A8, R_CTRL = 0x1AA,
    R_XCTRL   = 0x1AC, R_STAT   = 0x1AE,
    R_CDVOL_L = 0x1B0, R_CDVOL_R = 0x1B2,
    R_EVOL_L  = 0x1B4, R_EVOL_R  = 0x1B6,
    R_MLEV_L  = 0x1B8, R_MLEV_R  = 0x1BA,
    R_REV     = 0x1C0,           /* 32 halfwords through 0x1FE */
};

/* The reverb registers, 0x1C0..0x1FF in order. */
enum {
    RV_FB_SRC_A = 0,  RV_FB_SRC_B,  RV_IIR_ALPHA, RV_ACC_COEF_A,
    RV_ACC_COEF_B,    RV_ACC_COEF_C, RV_ACC_COEF_D, RV_IIR_COEF,
    RV_FB_ALPHA,      RV_FB_X,
    RV_IIR_DEST_A,    RV_IIR_DEST_A1, RV_ACC_SRC_A,  RV_ACC_SRC_A1,
    RV_ACC_SRC_B,     RV_ACC_SRC_B1,  RV_IIR_SRC_A,  RV_IIR_SRC_A1,
    RV_IIR_DEST_B,    RV_IIR_DEST_B1, RV_ACC_SRC_C,  RV_ACC_SRC_C1,
    RV_ACC_SRC_D,     RV_ACC_SRC_D1,  RV_IIR_SRC_B,  RV_IIR_SRC_B1,
    RV_MIX_DEST_A,    RV_MIX_DEST_A1, RV_MIX_DEST_B, RV_MIX_DEST_B1,
    RV_IN_COEF,       RV_IN_COEF1,
};

/* ---- one envelope -------------------------------------------------------- */

/* The hardware's envelope is a counter, not a shift: every `counter_increment`
 * ticks advance the level by `step`.  Rates below 44 widen the step, rates
 * from 48 slow the counter; 44..47 do neither.  A rate whose mask bits are all
 * set never ticks at all. */
typedef struct {
    uint32_t counter;
    uint16_t counter_increment;
    int16_t  step;
    uint8_t  rate;
    bool     decreasing, exponential, phase_invert;
} Env;

typedef struct {
    Env     env;
    int16_t current_level;
    bool    envelope_active;
} Sweep;

typedef enum { PH_OFF = 0, PH_ATTACK, PH_DECAY, PH_SUSTAIN, PH_RELEASE } Phase;

/* Per-voice register file, halfword by halfword: volume pair, pitch, start
 * address, ADSR pair, live envelope level (what ENVX reads back), repeat. */
enum { VR_VOLL = 0, VR_VOLR = 1, VR_PITCH = 2, VR_ADDR = 3,
       VR_ADSR1 = 4, VR_ADSR2 = 5, VR_ENVX = 6, VR_REPEAT = 7 };

typedef struct {
    uint16_t current_address;        /* in eight-byte units */
    uint16_t regs[8];
    uint32_t counter;                /* bits 4..11 interpolation, 12..16 sample */
    uint8_t  block_flags;
    uint8_t  key_on_delay;           /* silent samples left after a key on */
    int16_t  block_samples[31];      /* 3 carried + 28 decoded */
    int16_t  adpcm_last_samples[2];
    int32_t  last_volume;
    Sweep    left, right;
    Env      adsr;
    uint8_t  phase;
    int16_t  adsr_target;
    bool     has_samples, ignore_loop_address;
} Voice;

static Voice voice[SPU_VOICES];
/* Mixer work list, not device state. A voice stays listed through its first
 * silent PH_OFF sample so capture and pitch modulation see the last sample
 * until then. With RAM IRQ enabled even off voices keep decoding. */
static uint32_t mix_voices;
static uint8_t ram[SPU_RAM_SIZE];

static uint16_t spucnt;
static bool     irq9_flag, capture_half;
static uint16_t irq_address, capture_position;
static uint16_t main_vol_reg[2], tsa_reg, xfer_ctrl;
static Sweep    main_vol[2];
static int16_t  cd_vol[2], ext_vol[2];
static uint32_t kon, koff, endx, pmon, non, eon;
static uint32_t noise_count, noise_level;
static uint16_t rev[32];
static uint16_t vlout, vrout, mbase_reg;
static uint32_t rev_base, rev_cur;
static int16_t  rev_down[2][128];    /* 64 working + 64 mirror */
static int16_t  rev_up[2][64];
static int32_t  rev_pos;

static uint32_t transfer_addr;       /* byte address in sound RAM */

/* ---- the mixed output --------------------------------------------------- */

#ifdef SHIP_DS
#define RING_FRAMES 16u /* the DS's own sound channels play the voices */
#else
#define RING_FRAMES 16384u
#endif
static int16_t  ring[RING_FRAMES * 2];
static size_t   ring_head, ring_tail;
static bool     cd_muted; /* Host playback policy, outside serialized device state. */

static int32_t clamp16(int32_t x)
{
    return x < -0x8000 ? -0x8000 : x > 0x7FFF ? 0x7FFF : x;
}

void spu_reset(void)
{
    memset(voice, 0, sizeof voice);
    mix_voices = 0;
    memset(ram, 0, sizeof ram);
    spucnt = 0;
    irq9_flag = false;
    capture_half = false;
    irq_address = capture_position = 0;
    memset(main_vol_reg, 0, sizeof main_vol_reg);
    memset(main_vol, 0, sizeof main_vol);
    memset(cd_vol, 0, sizeof cd_vol);
    memset(ext_vol, 0, sizeof ext_vol);
    kon = koff = endx = pmon = non = eon = 0;
    noise_count = 0;
    noise_level = 1;
    memset(rev, 0, sizeof rev);
    vlout = vrout = mbase_reg = 0;
    rev_base = rev_cur = 0;
    memset(rev_down, 0, sizeof rev_down);
    memset(rev_up, 0, sizeof rev_up);
    rev_pos = 0;
    transfer_addr = tsa_reg = xfer_ctrl = 0;
    ring_head = ring_tail = 0;
}

/* All state but the output ring. Snapshots use fixed-width members. */
#define SPU_STATE(X) X(voice) X(ram) X(spucnt) X(irq9_flag) X(capture_half) X(irq_address) \
    X(capture_position) X(main_vol_reg) X(tsa_reg) X(xfer_ctrl) X(main_vol) X(cd_vol) X(ext_vol) \
    X(kon) X(koff) X(endx) X(pmon) X(non) X(eon) X(noise_count) X(noise_level) X(rev) X(vlout) \
    X(vrout) X(mbase_reg) X(rev_base) X(rev_cur) X(rev_down) X(rev_up) X(rev_pos) X(transfer_addr)
#define STATE_SIZE(v) + sizeof v
#define STATE_SAVE(v) memcpy(out, &v, sizeof v); out += sizeof v;
#define STATE_LOAD(v) memcpy(&v, in, sizeof v); in += sizeof v;

size_t spu_state_size(void) { return 0 SPU_STATE(STATE_SIZE); }

void spu_state_save(uint8_t *out) { SPU_STATE(STATE_SAVE) }

bool ship_spu_memory(ShipPsyzVisit visit, void *ctx)
{
    /* A race update can start after a field minted samples but before
     * the worker drained them. Preserve that prefix and the mixer mask. */
#define STATE_VISIT(v) if (!visit(ctx, &v, sizeof v)) return false;
    SPU_STATE(STATE_VISIT)
    STATE_VISIT(mix_voices)
    STATE_VISIT(ring_head)
    STATE_VISIT(ring_tail)
    STATE_VISIT(ring)
#undef STATE_VISIT
    return true;
}

void spu_state_load(const uint8_t *in)
{
    SPU_STATE(STATE_LOAD)
    mix_voices = ALL_VOICES; /* Let the first sample retire idle voices. */
    ring_head = ring_tail = 0;
}

/* ---- envelopes ---------------------------------------------------------- */

static void env_reset(Env *e, uint8_t rate, uint8_t rate_mask,
                      bool decreasing, bool exponential, bool phase_invert)
{
    e->rate = rate;
    e->decreasing = decreasing;
    e->exponential = exponential;
    e->phase_invert = phase_invert && !(decreasing && exponential);
    e->counter = 0;
    e->counter_increment = 0x8000;

    int16_t base = (int16_t)(7 - (rate & 3));
    e->step = (int16_t)(((decreasing ^ e->phase_invert) | (decreasing && exponential))
                            ? ~base : base);
    if (rate < 44) {
        /* step is -8..7 and the scale is at most 2048: the product
         * fits int16_t, including decreasing/inverted negative steps. */
        e->step = (int16_t)(e->step * (1 << (11 - (rate >> 2))));
    } else if (rate >= 48) {
        e->counter_increment >>= (rate >> 2) - 11;
        if ((rate & rate_mask) != rate_mask && e->counter_increment < 1)
            e->counter_increment = 1;
    }
}

static bool env_tick(Env *e, int16_t *level)
{
    uint32_t inc = e->counter_increment;
    int32_t step = e->step;
    if (e->exponential) {
        if (e->decreasing) {
            step = (step * *level) >> 15;
        } else if (*level >= 0x6000) {
            if (e->rate < 40) step >>= 2;
            else if (e->rate >= 44) inc >>= 2;
            else { step >>= 1; inc >>= 1; }
        }
    }

    e->counter += inc;
    if (!(e->counter & 0x8000)) return true;
    e->counter = 0;

    /* Whether the envelope keeps ticking. */
    int32_t nl = *level + step;
    if (!e->decreasing) {
        nl = clamp16(nl);
        *level = (int16_t)nl;
        return nl != (step < 0 ? -0x8000 : 0x7FFF);
    }
    if (e->phase_invert) {
        nl = nl < -0x8000 ? -0x8000 : nl > 0 ? 0 : nl;
        *level = (int16_t)nl;
        return nl < 0;
    }
    *level = (int16_t)(nl < 0 ? 0 : nl);
    return *level > 0;
}

static void sweep_reset(Sweep *s, uint16_t reg)
{
    if (!(reg & 0x8000)) {
        s->current_level = (int16_t)(uint16_t)(reg << 1);
        s->envelope_active = false;
        return;
    }
    env_reset(&s->env, (uint8_t)(reg & 0x7F), 0x7F, (reg >> 13) & 1,
              (reg >> 14) & 1, (reg >> 12) & 1);
    s->envelope_active = s->env.counter_increment > 0;
}

static void sweep_tick(Sweep *s)
{
    if (s->envelope_active) s->envelope_active = env_tick(&s->env, &s->current_level);
}

/* ---- keying ------------------------------------------------------------- */

static void voice_update_adsr(Voice *v)
{
    uint32_t a = (uint32_t)v->regs[VR_ADSR1] | ((uint32_t)v->regs[VR_ADSR2] << 16);
    switch ((Phase)v->phase) {
    case PH_OFF:
        v->adsr_target = 0;
        env_reset(&v->adsr, 0, 0, false, false, false);
        return;
    case PH_ATTACK:
        v->adsr_target = 32767;
        env_reset(&v->adsr, (a >> 8) & 0x7F, 0x7F, false, (a >> 15) & 1, false);
        break;
    case PH_DECAY:
        v->adsr_target = (int16_t)(((uint32_t)((a & 0xF) + 1) * 0x800 > 32767)
                                       ? 32767 : ((a & 0xF) + 1) * 0x800);
        env_reset(&v->adsr, ((a >> 4) & 0xF) << 2, 0x1F << 2, true, true, false);
        break;
    case PH_SUSTAIN:
        v->adsr_target = 0;
        env_reset(&v->adsr, (a >> 22) & 0x7F, 0x7F, (a >> 30) & 1, (a >> 31) & 1, false);
        break;
    case PH_RELEASE:
        v->adsr_target = 0;
        env_reset(&v->adsr, ((a >> 16) & 0x1F) << 2, 0x1F << 2, true, (a >> 21) & 1, false);
        break;
    }
}

static Phase next_phase(Phase p)
{
    switch (p) {
    case PH_ATTACK: return PH_DECAY;
    case PH_DECAY:  return PH_SUSTAIN;
    case PH_SUSTAIN: return PH_SUSTAIN;
    default:        return PH_OFF;
    }
}

static void voice_tick_adsr(Voice *v)
{
    if (v->adsr.counter_increment > 0) {
        int16_t lvl = (int16_t)v->regs[VR_ENVX];
        env_tick(&v->adsr, &lvl);
        v->regs[VR_ENVX] = (uint16_t)lvl;
    }
    if (v->phase != PH_SUSTAIN) {
        /* Decay runs through the sustain threshold, even at the maximum level. */
        const int16_t lvl = (int16_t)v->regs[VR_ENVX];
        bool reached = v->phase == PH_DECAY ? lvl < v->adsr_target
                     : v->adsr.decreasing  ? lvl <= v->adsr_target
                                           : lvl >= v->adsr_target;
        if (reached) {
            v->phase = (uint8_t)next_phase((Phase)v->phase);
            voice_update_adsr(v);
        }
    }
}

/* The decoder primes its four-sample interpolation window: the voice is silent
 * for four samples, then starts at sample index 3. */
#ifdef SHIP_DS
static uint32_t ds_keyed; /* voices keyed on since the DS channels were last synced */
#endif
static void voice_key_on(Voice *v)
{
#ifdef SHIP_DS
    ds_keyed |= 1u << (v - voice);
#endif
    v->current_address = v->regs[VR_ADDR] & ~1u;
    v->counter = 3u << 12;
    v->regs[VR_ENVX] = 0;
    v->adpcm_last_samples[0] = v->adpcm_last_samples[1] = 0;
    v->block_samples[28] = v->block_samples[29] = v->block_samples[30] = 0;
    v->has_samples = false;
    v->ignore_loop_address = false;
    v->key_on_delay = 4;
    v->phase = PH_ATTACK;
    voice_update_adsr(v);
}

static void voice_key_off(Voice *v)
{
    if (v->phase == PH_OFF || v->phase == PH_RELEASE) return;
    v->phase = PH_RELEASE;
    voice_update_adsr(v);
}

static void voice_force_off(Voice *v)
{
    v->key_on_delay = 0;
    if (v->phase == PH_OFF) return;
    v->regs[VR_ENVX] = 0;
    v->phase = PH_OFF;
}

/* ---- ADPCM -------------------------------------------------------------- */

static const int8_t FILTER_POS[16] = { 0, 60, 115, 98, 122 };
static const int8_t FILTER_NEG[16] = { 0,  0, -52, -55, -60 };

static bool ram_irq_triggerable(void)
{
    return (spucnt & 0x40) && !irq9_flag;
}

static bool ram_irq_check(uint32_t address)
{
    return (uint32_t)irq_address * 8 == address;
}

static void ram_irq_trigger(void) { irq9_flag = true; }

/* One 16-byte block, wrapped at the end of sound RAM. */
static void read_adpcm_block(uint16_t address, uint8_t *block)
{
    uint32_t a = ((uint32_t)address * 8) & RAM_MASK;
    if (ram_irq_triggerable() && (ram_irq_check(a) || ram_irq_check((a + 8) & RAM_MASK)))
        ram_irq_trigger();
    for (int i = 0; i < 16; i++) {
        block[i] = ram[a];
        a = (a + 1) & RAM_MASK;
    }
}

static void voice_decode_block(Voice *v, const uint8_t *block)
{
    v->block_samples[2] = v->block_samples[30];
    v->block_samples[1] = v->block_samples[29];
    v->block_samples[0] = v->block_samples[28];

    uint8_t shift = block[0] & 0x0F;
    if (shift > 12) shift = 9;
    uint8_t filter = block[0] >> 4;
    int16_t s0 = v->adpcm_last_samples[0];
    int16_t s1 = v->adpcm_last_samples[1];

    for (int i = 0; i < 28; i++) {
        int32_t sample = (int32_t)(int16_t)(uint16_t)
            (((i & 1) ? (block[2 + (i >> 1)] >> 4) : (block[2 + (i >> 1)] & 0x0F)) << 12) >> shift;
        sample += ((int32_t)s0 * FILTER_POS[filter]) >> 6;
        sample += ((int32_t)s1 * FILTER_NEG[filter]) >> 6;
        s1 = s0;
        v->block_samples[3 + i] = s0 = (int16_t)clamp16(sample);
    }
    v->adpcm_last_samples[0] = s0;
    v->adpcm_last_samples[1] = s1;
    v->block_flags = block[1];
}

/* Each product keeps one fractional bit before the sum; rounding only the sum
 * differs from hardware captures. */
static int32_t voice_interpolate(const Voice *v)
{
    unsigned i = (v->counter >> 4) & 0xFF;
    unsigned s = 3 + ((v->counter >> 12) & 0x1F);
    int32_t out = ((int32_t)gauss[0x0FF - i] * v->block_samples[s - 3]) >> 14;
    out += ((int32_t)gauss[0x1FF - i] * v->block_samples[s - 2]) >> 14;
    out += ((int32_t)gauss[0x100 + i] * v->block_samples[s - 1]) >> 14;
    out += ((int32_t)gauss[0x000 + i] * v->block_samples[s]) >> 14;
    return out >> 1;
}

static void sample_voice(Voice *v, uint32_t bit, int32_t *out_l, int32_t *out_r)
{
    if (v->phase == PH_OFF && !(spucnt & 0x40)) {
        v->last_volume = 0;
        mix_voices &= ~bit;
        *out_l = *out_r = 0;
        return;
    }

    if (!v->has_samples) {
        if (v->key_on_delay) {
            /* ENDX clears on the delay's first sample. */
            if (v->key_on_delay == 4) endx &= ~bit;
            v->key_on_delay--;
            v->last_volume = 0;
            *out_l = *out_r = 0;
            return;
        }
        uint8_t block[16];
        read_adpcm_block(v->current_address, block);
        voice_decode_block(v, block);
        v->has_samples = true;
        if ((v->block_flags & 0x04) && !v->ignore_loop_address)
            v->regs[VR_REPEAT] = v->current_address;
    }

    int32_t volume = 0;
    if (v->regs[VR_ENVX] != 0) {
        int32_t sample = (non & bit) ? (int16_t)(uint16_t)noise_level
                                     : voice_interpolate(v);
        volume = (sample * (int16_t)v->regs[VR_ENVX]) >> 15;
    }
    v->last_volume = volume;

    if (v->phase != PH_OFF) voice_tick_adsr(v);

    uint16_t step = v->regs[VR_PITCH];
    if (bit != 1u && (pmon & bit)) {
        int32_t factor = (v[-1].last_volume < -0x8000 ? -0x8000
                          : v[-1].last_volume > 0x7FFF ? 0x7FFF
                          : v[-1].last_volume) + 0x8000;
        step = (uint16_t)(((int32_t)(int16_t)step * factor) >> 15);
    }
    if (step > 0x3FFF) step = 0x3FFF;

    v->counter += step;
    if (((v->counter >> 12) & 0x1F) >= 28) {
        v->counter -= 28u << 12;
        v->has_samples = false;
        v->current_address += 2;
        if (v->block_flags & 0x01) {
            endx |= bit;
            v->current_address = v->regs[VR_REPEAT] & ~1u;
            if (!(v->block_flags & 0x02) && !(non & bit))
                voice_force_off(v);
        }
    }

    *out_l = (volume * v->left.current_level) >> 15;
    *out_r = (volume * v->right.current_level) >> 15;
    sweep_tick(&v->left);
    sweep_tick(&v->right);
}

/* ---- the noise generator ------------------------------------------------ */

static void update_noise(void)
{
    static const uint8_t wave_add[64] = {
        1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0,
        1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0,
        0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1,
        0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1,
    };
    static const uint8_t freq_add[5] = { 0, 84, 140, 180, 210 };

    uint32_t clock = (spucnt >> 8) & 0x3F;
    uint32_t level = (0x8000u >> (clock >> 2)) << 16;

    noise_count += 0x10000u + freq_add[clock & 3];
    if ((noise_count & 0xFFFF) >= freq_add[4]) {
        noise_count += 0x10000;
        noise_count -= freq_add[clock & 3];
    }
    if (noise_count < level) return;
    noise_count %= level;
    noise_level = (noise_level << 1) | wave_add[(noise_level >> 10) & 63];
}

/* ---- the reverb unit ----------------------------------------------------
 * A 39-tap resampler in (every other tap is zero, so twenty coefficients
 * serve), the work area in sound RAM above mBASE, a matching resampler out. */

static const int32_t RSC[20] = {
    -0x0001, 0x0002, -0x000A, 0x0023, -0x0067, 0x010A, -0x0268, 0x0534,
    -0x0B90, 0x2806, 0x2806, -0x0B90, 0x0534, -0x0268, 0x010A, -0x0067,
    0x0023, -0x000A, 0x0002, -0x0001,
};

static uint32_t reverb_memory_address(uint32_t address)
{
    const uint32_t mask = 0x3FFFF;
    uint32_t offset = rev_cur + (address & mask);
    offset += rev_base & (uint32_t)((int32_t)(offset << 13) >> 31);
    return (offset & mask) * 2;
}

static int16_t reverb_read(uint32_t address, int32_t offset)
{
    uint32_t a = reverb_memory_address((address << 2) + (uint32_t)offset);
    uint16_t data = (uint16_t)ram[a] | ((uint16_t)ram[a + 1] << 8);
    return data <= INT16_MAX ? (int16_t)data : (int16_t)((int32_t)data - 65536);
}

static void reverb_write(uint32_t address, int16_t data)
{
    uint32_t a = reverb_memory_address(address << 2);
    uint16_t bits = (uint16_t)data;
    ram[a] = (uint8_t)bits;
    ram[a + 1] = (uint8_t)(bits >> 8);
}

static int32_t iiasm(int16_t insamp)
{
    int32_t alpha = (int16_t)rev[RV_IIR_ALPHA];
    if (alpha == -32768)
        return insamp == -32768 ? 0 : insamp * -65536;
    return insamp * (32768 - alpha);
}

static int32_t neg(int32_t samp) { return samp == -32768 ? 0x7FFF : -samp; }

static void process_reverb(int32_t left_in, int32_t right_in,
                           int32_t *left_out, int32_t *right_out)
{
    rev_down[0][rev_pos] = rev_down[0][rev_pos | 0x40] = (int16_t)left_in;
    rev_down[1][rev_pos] = rev_down[1][rev_pos | 0x40] = (int16_t)right_in;

    int32_t out[2];
    if (rev_pos & 1) {
        int32_t down[2];
        for (unsigned ch = 0; ch < 2; ch++) {
            const int16_t *src = &rev_down[ch][(rev_pos - 38) & 0x3F];
            int32_t acc = 0;
            for (int k = 0; k < 20; k++)
                acc += RSC[k] * (int32_t)src[2 * k];
            down[ch] = clamp16((acc + 0x4000 * (int32_t)src[19]) >> 15);
        }

        for (unsigned ch = 0; ch < 2; ch++) {
            if (spucnt & 0x80) {
                int32_t iir_input_a = clamp16(
                    ((((int32_t)reverb_read(rev[RV_IIR_SRC_A + ch], 0) *
                       (int16_t)rev[RV_IIR_COEF]) >> 14) +
                     (((int32_t)down[ch] * (int16_t)rev[RV_IN_COEF + ch]) >> 14)) >> 1);
                int32_t iir_input_b = clamp16(
                    ((((int32_t)reverb_read(rev[RV_IIR_SRC_B + (ch ^ 1)], 0) *
                       (int16_t)rev[RV_IIR_COEF]) >> 14) +
                     (((int32_t)down[ch] * (int16_t)rev[RV_IN_COEF + ch]) >> 14)) >> 1);

                int32_t iir_a = clamp16(
                    ((((iir_input_a * (int16_t)rev[RV_IIR_ALPHA]) >> 14) +
                      (iiasm(reverb_read(rev[RV_IIR_DEST_A + ch], -1)) >> 14)) >> 1));
                int32_t iir_b = clamp16(
                    ((((iir_input_b * (int16_t)rev[RV_IIR_ALPHA]) >> 14) +
                      (iiasm(reverb_read(rev[RV_IIR_DEST_B + ch], -1)) >> 14)) >> 1));

                reverb_write(rev[RV_IIR_DEST_A + ch], (int16_t)iir_a);
                reverb_write(rev[RV_IIR_DEST_B + ch], (int16_t)iir_b);
            }

            int32_t acc =
                (((int32_t)reverb_read(rev[RV_ACC_SRC_A + ch], 0) *
                  (int16_t)rev[RV_ACC_COEF_A]) >> 14) +
                (((int32_t)reverb_read(rev[RV_ACC_SRC_B + ch], 0) *
                  (int16_t)rev[RV_ACC_COEF_B]) >> 14) +
                (((int32_t)reverb_read(rev[RV_ACC_SRC_C + ch], 0) *
                  (int16_t)rev[RV_ACC_COEF_C]) >> 14) +
                (((int32_t)reverb_read(rev[RV_ACC_SRC_D + ch], 0) *
                  (int16_t)rev[RV_ACC_COEF_D]) >> 14);

            int32_t fb_a = reverb_read(rev[RV_MIX_DEST_A + ch] - rev[RV_FB_SRC_A], 0);
            int32_t fb_b = reverb_read(rev[RV_MIX_DEST_B + ch] - rev[RV_FB_SRC_B], 0);
            int32_t mda = clamp16((acc + ((fb_a * neg((int16_t)rev[RV_FB_ALPHA])) >> 14)) >> 1);
            int32_t mdb = clamp16(fb_a + ((((mda * (int16_t)rev[RV_FB_ALPHA]) >> 14) +
                                           ((fb_b * neg((int16_t)rev[RV_FB_X])) >> 14)) >> 1));

            int16_t upv = (int16_t)clamp16(fb_b + ((mdb * (int16_t)rev[RV_FB_X]) >> 15));
            rev_up[ch][(rev_pos >> 1) | 0x20] = rev_up[ch][rev_pos >> 1] = upv;

            if (spucnt & 0x80) {
                reverb_write(rev[RV_MIX_DEST_A + ch], (int16_t)mda);
                reverb_write(rev[RV_MIX_DEST_B + ch], (int16_t)mdb);
            }
        }

        rev_cur = (rev_cur + 1) & 0x3FFFF;
        if (rev_cur == 0) rev_cur = rev_base;

        for (unsigned ch = 0; ch < 2; ch++) {
            const int16_t *src = &rev_up[ch][((rev_pos >> 1) - 19) & 0x1F];
            int32_t acc = 0;
            for (int k = 0; k < 20; k++)
                acc += RSC[k] * (int32_t)src[k];
            out[ch] = clamp16(acc >> 14);
        }
    } else {
        unsigned idx = (unsigned)(((rev_pos >> 1) - 19) & 0x1F) + 9;
        out[0] = rev_up[0][idx];
        out[1] = rev_up[1][idx];
    }

    rev_pos = (rev_pos + 1) & 0x3F;
    *left_out = (out[0] * (int16_t)vlout) >> 15;
    *right_out = (out[1] * (int16_t)vrout) >> 15;
}

/* ---- one mixed frame ---------------------------------------------------- */

static void write_capture(unsigned index, int16_t value)
{
    uint32_t a = ((uint32_t)index * 0x400) | capture_position;
    uint16_t bits = (uint16_t)value;
    ram[a] = (uint8_t)bits;
    ram[a + 1] = (uint8_t)(bits >> 8);
}

static void mix_frame(int16_t *out, int16_t cd_left, int16_t cd_right)
{
    int32_t left_sum = 0, right_sum = 0, rev_in_l = 0, rev_in_r = 0;

    /* Pitch modulation needs ascending order. Skip gaps relative to v:
     * bits is the remaining work, bit the absolute voice register mask. */
    uint32_t bits = mix_voices, bit = 1u;
    for (Voice *v = voice; bits; ++v, bit <<= 1) {
        unsigned skip = (unsigned)__builtin_ctz(bits);
        v += skip;
        bit <<= skip;
        bits >>= skip + 1;
        int32_t l, r;
        sample_voice(v, bit, &l, &r);
        left_sum += l;
        right_sum += r;
        if (eon & bit) { rev_in_l += l; rev_in_r += r; }
    }

    if (!(spucnt & 0x4000)) {
        left_sum = right_sum = rev_in_l = rev_in_r = 0;
    }

    /* CD input is independent of voice mute/enable, but uses its own
     * enable, signed Q15 gains, optional reverb send and final master gain. */
    if ((spucnt & 1) && !cd_muted) {
        int32_t left=((int32_t)cd_left*cd_vol[0])>>15;
        int32_t right=((int32_t)cd_right*cd_vol[1])>>15;
        left_sum+=left; right_sum+=right;
        if (spucnt & 4) { rev_in_l+=left; rev_in_r+=right; }
    }
    update_noise();

    int32_t rev_l, rev_r;
    process_reverb(clamp16(rev_in_l), clamp16(rev_in_r), &rev_l, &rev_r);
    left_sum += rev_l;
    right_sum += rev_r;

    out[0] = (int16_t)((clamp16(left_sum) * main_vol[0].current_level) >> 15);
    out[1] = (int16_t)((clamp16(right_sum) * main_vol[1].current_level) >> 15);
    sweep_tick(&main_vol[0]);
    sweep_tick(&main_vol[1]);

    /* Capture buffers: CD before input gain, voice 1 and voice 3. */
    write_capture(0, cd_left);
    write_capture(1, cd_right);
    write_capture(2, (int16_t)clamp16(voice[1].last_volume));
    write_capture(3, (int16_t)clamp16(voice[3].last_volume));
    capture_position = (uint16_t)((capture_position + 2) % 0x400);
    capture_half = capture_position >= 0x200;
}

/* Key off/on latches after mixing each even sample tick. */
static void apply_keys(void)
{
    uint32_t off = koff, on = kon;
    koff = kon = 0;
    mix_voices |= on & ALL_VOICES;
    for (uint32_t bits = (on | off) & ALL_VOICES; bits; bits &= bits - 1) {
        unsigned n = (unsigned)__builtin_ctz(bits);
        if ((off >> n) & 1u) voice_key_off(&voice[n]);
        if ((on >> n) & 1u) voice_key_on(&voice[n]);
    }
}

/* ---- the ring ----------------------------------------------------------- */

void spu_set_cd_muted(bool muted)
{
    cd_muted = muted;
}

void spu_run(unsigned frames)
{
    spu_run_cd(NULL, frames);
}

void spu_run_cd(const int16_t *cd, unsigned frames)
{
    for (unsigned i = 0; i < frames; i++) {
        /* Always mixed, drained or not: the guest reads back ENDX and the
         * sweeping volumes.  A full ring drops its oldest frame. */
        size_t next = (ring_head + 1) % RING_FRAMES;
        mix_frame(&ring[ring_head * 2], cd ? cd[i*2] : 0, cd ? cd[i*2+1] : 0);
        if (next == ring_tail)
            ring_tail = (ring_tail + 1) % RING_FRAMES;
        ring_head = next;
        /* The key registers latch every two samples, independent of how
         * audio catch-up partitions calls to spu_run(). */
        if (!(capture_position & 2u) && (kon || koff)) apply_keys();
    }
}

size_t spu_take(int16_t *out, size_t frames)
{
    size_t taken = 0;
    while (taken < frames && ring_tail != ring_head) {
        out[taken * 2 + 0] = ring[ring_tail * 2 + 0];
        out[taken * 2 + 1] = ring[ring_tail * 2 + 1];
        ring_tail = (ring_tail + 1) % RING_FRAMES;
        taken++;
    }
    return taken;
}

size_t spu_queued(void)
{
    return (ring_head + RING_FRAMES - ring_tail) % RING_FRAMES;
}

/* ---- sound RAM ---------------------------------------------------------- */

#ifdef SHIP_DS
uint32_t spu_ds_upload_end, spu_ds_upload_bytes;
static void ds_transcode(uint32_t addr, const uint8_t *data, uint32_t size);
#endif
void spu_write_ram(uint32_t addr, const uint8_t *data, uint32_t size)
{
#ifdef SHIP_DS
    if (addr + size > spu_ds_upload_end) spu_ds_upload_end = addr + size;
    spu_ds_upload_bytes += size;
    ds_transcode(addr, data, size);
#endif
    if (spu_write_ram_hook) spu_write_ram_hook(addr, data, size);
    if (addr >= SPU_RAM_SIZE) return;
    if (size > SPU_RAM_SIZE - addr) size = SPU_RAM_SIZE - addr;
    memcpy(&ram[addr], data, size);
}

void spu_read_ram(uint32_t addr, uint8_t *data, uint32_t size)
{
    if (addr >= SPU_RAM_SIZE) { memset(data, 0, size); return; }
    if (size > SPU_RAM_SIZE - addr) size = SPU_RAM_SIZE - addr;
    memcpy(data, &ram[addr], size);
}

void spu_transfer_done(uint32_t bytes)
{
    transfer_addr += bytes;
}

uint32_t spu_transfer_addr(void) { return transfer_addr; }

/* ---- registers ---------------------------------------------------------- */

uint16_t spu_read_reg(uint32_t phys)
{
    uint32_t off = (phys - SPU_BASE) & ~1u;
    if (off >= (SPU_END - SPU_BASE)) return 0xFFFF;

    if (off < 0x180u)
        return voice[off / 16].regs[(off & 15) / 2];

    switch (off) {
    case R_MVOL_L: return main_vol_reg[0];
    case R_MVOL_R: return main_vol_reg[1];
    case R_VLOUT:  return vlout;
    case R_VROUT:  return vrout;
    case R_KON_LO:  return (uint16_t)kon;
    case R_KON_HI:  return (uint16_t)(kon >> 16);
    case R_KOFF_LO: return (uint16_t)koff;
    case R_KOFF_HI: return (uint16_t)(koff >> 16);
    case R_PMON_LO: return (uint16_t)pmon;
    case R_PMON_HI: return (uint16_t)(pmon >> 16);
    case R_NON_LO:  return (uint16_t)non;
    case R_NON_HI:  return (uint16_t)(non >> 16);
    case R_EON_LO:  return (uint16_t)eon;
    case R_EON_HI:  return (uint16_t)(eon >> 16);
    case R_ENDX_LO: return (uint16_t)endx;
    case R_ENDX_HI: return (uint16_t)(endx >> 16);
    case R_MBASE:   return mbase_reg;
    case R_IRQ:     return irq_address;
    case R_TSA:     return tsa_reg;
    case R_FIFO:    return 0xFFFF;
    case R_CTRL:    return spucnt;
    case R_XCTRL:   return xfer_ctrl;
    case R_STAT:
        return (uint16_t)((spucnt & 0x3F) | (irq9_flag ? 0x40 : 0) |
                          (capture_half ? 0x800 : 0));
    case R_CDVOL_L: return (uint16_t)cd_vol[0];
    case R_CDVOL_R: return (uint16_t)cd_vol[1];
    case R_EVOL_L:  return (uint16_t)ext_vol[0];
    case R_EVOL_R:  return (uint16_t)ext_vol[1];
    case R_MLEV_L:  return (uint16_t)main_vol[0].current_level;
    case R_MLEV_R:  return (uint16_t)main_vol[1].current_level;
    default:
        if (off >= R_REV && off < R_REV + 64)
            return rev[(off - R_REV) / 2];
        return 0xFFFF;
    }
}

void spu_write_reg(uint32_t phys, uint16_t value)
{
    if (spu_write_reg_hook) spu_write_reg_hook(phys, value);
    uint32_t off = (phys - SPU_BASE) & ~1u;
    if (off >= (SPU_END - SPU_BASE)) return;

    if (off < 0x180u) {
        Voice *v = &voice[off / 16];
        switch ((off & 15) / 2) {
        case VR_VOLL:
            v->regs[VR_VOLL] = value;
            sweep_reset(&v->left, value);
            return;
        case VR_VOLR:
            v->regs[VR_VOLR] = value;
            sweep_reset(&v->right, value);
            return;
        case VR_PITCH:
            v->regs[VR_PITCH] = value;
            return;
        case VR_ADDR:
            v->regs[VR_ADDR] = value;
            return;
        case VR_ADSR1:
        case VR_ADSR2:
            v->regs[(off & 15) / 2] = value;
            if (v->phase != PH_OFF) voice_update_adsr(v);
            return;
        case VR_ENVX:
            v->regs[VR_ENVX] = value;
            return;
        case VR_REPEAT:
            /* A write latches unless a loop-start header fetched during the
             * key-on delay's priming still overwrites it. */
            v->ignore_loop_address |= v->key_on_delay <= 1;
            v->regs[VR_REPEAT] = value;
            return;
        }
    }

    switch (off) {
    case R_MVOL_L:
        main_vol_reg[0] = value;
        sweep_reset(&main_vol[0], value);
        return;
    case R_MVOL_R:
        main_vol_reg[1] = value;
        sweep_reset(&main_vol[1], value);
        return;
    case R_VLOUT: vlout = value; return;
    case R_VROUT: vrout = value; return;
    /* Key on/off are triggers that latch every two samples. Minting is
     * field-locked, so no samples run between a field's writes, where the
     * hardware would latch each one: keep every voice a write names until
     * the next latch rather than letting a later write (often 0) erase it.
     * A key off cancels its voice's pending key on, as a key on followed by
     * a key off ends released; a later key on restarts it (off, then on). */
    case R_KON_LO:  kon  |= value; return;
    case R_KON_HI:  kon  |= (uint32_t)value << 16; return;
    case R_KOFF_LO: koff |= value; kon &= ~(uint32_t)value; return;
    case R_KOFF_HI: koff |= (uint32_t)value << 16; kon &= ~((uint32_t)value << 16); return;
    case R_PMON_LO: pmon = (pmon & 0xFFFF0000u) | value; return;
    case R_PMON_HI: pmon = (pmon & 0x0000FFFFu) | ((uint32_t)value << 16); return;
    case R_NON_LO:  non  = (non  & 0xFFFF0000u) | value; return;
    case R_NON_HI:  non  = (non  & 0x0000FFFFu) | ((uint32_t)value << 16); return;
    case R_EON_LO:  eon  = (eon  & 0xFFFF0000u) | value; return;
    case R_EON_HI:  eon  = (eon  & 0x0000FFFFu) | ((uint32_t)value << 16); return;
    case R_ENDX_LO: case R_ENDX_HI:
        return;                       /* read-only: the voices own these bits */
    case R_MBASE:
        mbase_reg = value;
        rev_base = rev_cur = ((uint32_t)value << 2) & 0x3FFFF;
        return;
    case R_IRQ:
        irq_address = value;
        return;
    case R_TSA:
        tsa_reg = value;
        transfer_addr = (uint32_t)value * 8;
        return;
    case R_FIFO:
        if (transfer_addr + 2 <= SPU_RAM_SIZE) {
            ram[transfer_addr + 0] = (uint8_t)(value & 0xFF);
            ram[transfer_addr + 1] = (uint8_t)(value >> 8);
            transfer_addr += 2;
        }
        return;
    case R_CTRL: {
        uint16_t was = spucnt;
        if (!(value & 0x8000) && (was & 0x8000))
            for (unsigned n = 0; n < SPU_VOICES; n++) voice_force_off(&voice[n]);
        spucnt = value;
        if (value & 0x40) mix_voices = ALL_VOICES;
        else irq9_flag = false;
        return;
    }
    case R_XCTRL: xfer_ctrl = value; return;
    case R_STAT:  return;             /* read-only */
    case R_CDVOL_L: cd_vol[0] = (int16_t)value; return;
    case R_CDVOL_R: cd_vol[1] = (int16_t)value; return;
    case R_EVOL_L: ext_vol[0] = (int16_t)value; return;
    case R_EVOL_R: ext_vol[1] = (int16_t)value; return;
    case R_MLEV_L: main_vol[0].current_level = (int16_t)value; return;
    case R_MLEV_R: main_vol[1].current_level = (int16_t)value; return;
    default:
        if (off >= R_REV && off < R_REV + 64) {
            rev[(off - R_REV) / 2] = value;
            return;
        }
        return;
    }
}

/* ---- the DS's own sound channels ----------------------------------------- */

#ifdef SHIP_DS
/* The DS has no PS1 sound chip, but it has 16 hardware channels that play
 * IMA-ADPCM straight from main RAM.  Each sample the game uploads is decoded
 * from PS1 ADPCM and re-encoded as IMA-ADPCM once; the voices then run as
 * bookkeeping only (envelope, play position, ENDX, ENVX, which the game polls),
 * a field at a time, and each keyed voice drives one DS channel.  Nothing is
 * mixed by the CPU.  Reverb, pitch modulation and noise voices are not
 * played. */

#include <stdlib.h>
/* The per-field bookkeeping runs from the ARM9's tightly coupled memory. */
#define DS_FAST __attribute__((section(".itcm.text.spu"), noinline))
#ifdef SPU_DS_DEBUG
#include <stdio.h>
#endif

int  ds_snd_play(int ch, const void *data, uint32_t bytes, int loop, uint32_t loop_words,
                 uint32_t hz, unsigned vol, unsigned pan);
void ds_snd_set(int ch, uint32_t hz, unsigned vol, unsigned pan, unsigned what);
void ds_snd_stop(int ch);
void ds_snd_sync(void);
void ds_snd_flush(const void *data, uint32_t bytes);

#define DS_UNITS    (512u * 1024u / 8u)   /* blocks start on any 8 bytes */
#define DS_CHANNELS 16
#define DS_SAMPLES  320

typedef struct {
    uint32_t start, end;      /* byte addresses in PS1 sound RAM, end exclusive */
    uint32_t *ima;            /* header word, then 8 samples a word */
    uint32_t words;           /* header included */
    uint32_t loop_word;       /* 0: one-shot */
    uint8_t  half;            /* stored at half the rate: played at half the frequency */
    uint8_t  loop_flag;       /* the loop block carries the loop-start flag */
    uint16_t blocks, loop_block;
} DsSample;

/* Advance known samples arithmetically. Retain the keyed sample even when a
 * custom repeat requires walking flags (block == UINT16_MAX): VR_ADDR may
 * already describe the next key-on when the sample is reclaimed. */
typedef struct { int16_t sample; uint16_t block; } DsVoice;
static DsVoice ds_v[SPU_VOICES];

/* Two end/repeat bits per 8-byte address fill LCDC bank I exactly.
 * Keep the loop-start bit separately; VRAM accepts word but not byte writes. */
#ifdef SHIP_DS3D
extern uint32_t *const ds_end_flags;
#else
static uint32_t ds_end_flags[DS_UNITS / 16];
#endif
static uint32_t ds_loop_flags[DS_UNITS / 32];

DS_FAST static unsigned ds_flags_at(uint32_t unit)
{
    unit &= DS_UNITS - 1;
    unsigned end = ds_end_flags[unit >> 4] >> ((unit & 15) * 2);
    unsigned loop = ds_loop_flags[unit >> 5] >> (unit & 31);
    return (end & 3) | ((loop & 1) << 2);
}
static DsSample ds_sample[DS_SAMPLES];
static unsigned ds_nsamples;
static int8_t   ds_channel_of[SPU_VOICES];
static int8_t   ds_voice_of[DS_CHANNELS];
static uint16_t ds_sent_hz[DS_CHANNELS];
static uint8_t  ds_sent_vol[DS_CHANNELS], ds_sent_pan[DS_CHANNELS];
static bool     ds_ready;
uint32_t spu_ds_ima_bytes, spu_ds_keyons, spu_ds_misses, spu_ds_steals, spu_ds_msgs,
         spu_ds_noise, spu_ds_pmon, spu_ds_capped, spu_ds_env_steps, spu_ds_short;

static const uint16_t IMA_STEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230,
    253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327,
    3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487,
    12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767 };
static const int8_t IMA_INDEX[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

typedef struct { int32_t pcm; int32_t index; uint32_t word; unsigned nib; uint32_t *out; } Ima;

/* One sample, mirroring the DS decoder exactly so the two never drift. */
static void ima_put(Ima *e, int32_t sample)
{
    int32_t s = IMA_STEP[e->index], diff = sample - e->pcm, d = s >> 3;
    unsigned nib = 0;
    if (diff < 0) { nib = 8; diff = -diff; }
    if (diff >= s) { nib |= 4; diff -= s; d += s; }
    if (diff >= (s >> 1)) { nib |= 2; diff -= s >> 1; d += s >> 1; }
    if (diff >= (s >> 2)) { nib |= 1; d += s >> 2; }
    if (nib & 8) { e->pcm -= d; if (e->pcm < -0x7FFF) e->pcm = -0x7FFF; }
    else         { e->pcm += d; if (e->pcm >  0x7FFF) e->pcm =  0x7FFF; }
    e->index += IMA_INDEX[nib & 7];
    e->index = e->index < 0 ? 0 : e->index > 88 ? 88 : e->index;
    e->word |= (uint32_t)nib << (e->nib * 4);
    if (++e->nib == 8) { *e->out++ = e->word; e->word = 0; e->nib = 0; }
}

static void ds_release(unsigned n)
{
    int c = ds_channel_of[n];
    if (c < 0) return;
    ds_snd_stop(c);
    spu_ds_msgs++;
    ds_voice_of[c] = -1;
    ds_channel_of[n] = -1;
}

static void ds_drop_samples(uint32_t lo, uint32_t hi)
{
    /* Stop every reader before reclaiming anything. Include stops queued by
     * earlier fields, whose channels no longer have a software owner. */
    for (unsigned n = 0; n < SPU_VOICES; n++) {
        if (ds_v[n].sample < 0) continue;
        const DsSample *s = &ds_sample[ds_v[n].sample];
        if (s->start < hi && s->end > lo) {
            ds_release(n);
            ds_v[n].sample = -1;
        }
    }
    for (unsigned i = ds_nsamples; i-- > 0;) {
        DsSample *s = &ds_sample[i];
        if (s->start >= hi || s->end <= lo) continue;
        ds_snd_sync();
        spu_ds_ima_bytes -= s->words * 4;
        free(s->ima);
        if (i == --ds_nsamples) continue;
        *s = ds_sample[ds_nsamples];
        for (unsigned n = 0; n < SPU_VOICES; n++)
            if (ds_v[n].sample == (int)ds_nsamples) ds_v[n].sample = (int16_t)i;
    }
}

/* An upload is one sample, from its first block to the first end flag; the
 * rounding the transfer adds past that is not a sample. */
static void ds_transcode(uint32_t addr, const uint8_t *data, uint32_t size)
{
    if (!ds_ready) {
        for (int i = 0; i < SPU_VOICES; i++) ds_channel_of[i] = -1, ds_v[i].sample = -1;
        for (int i = 0; i < DS_CHANNELS; i++) ds_voice_of[i] = -1;
        ds_ready = true;
    }
    if ((addr & 7) || addr > 512u * 1024u - 16 || size < 16) return;
    if (size > 512u * 1024u - addr) size = 512u * 1024u - addr;
    uint32_t nblocks = size / 16;
    uint32_t n = 0, loop = 0;
    bool has_loop = false;
    while (n < nblocks) {
        uint8_t f = data[n * 16 + 1];
        if ((f & 4) && !has_loop) { has_loop = true; loop = n; }
        n++;
        if (f & 1) {
            if (!(f & 2)) has_loop = false;
            else if (!has_loop) has_loop = true, loop = 0; /* repeats from the start */
            break;
        }
    }
    /* Only the sample itself: the transfer rounds its length up past the end,
     * and that tail may already belong to the next sample. */
    for (uint32_t off = 0; off < n * 16; off += 8) {
        uint32_t unit = (addr + off) / 8;
        uint32_t flags = off + 16 <= size ? data[off + 1] : 0;
        unsigned shift = (unit & 15) * 2;
        uint32_t *end = &ds_end_flags[unit >> 4];
        *end = (*end & ~(3u << shift)) | ((flags & 3u) << shift);
        uint32_t *loop_start = &ds_loop_flags[unit >> 5];
        uint32_t mask = 1u << (unit & 31);
        *loop_start = (*loop_start & ~mask) | ((flags & 4) ? mask : 0);
    }
    ds_drop_samples(addr, addr + n * 16);
    /* Reverb work area clears overwrite old samples but are not themselves
     * ADPCM. Only scan unterminated transfers for an all-zero payload. */
    if (!(data[(n - 1) * 16 + 1] & 1)) {
        uint32_t i = 0;
        while (i < n * 16 && !data[i]) i++;
        if (i == n * 16) return;
    }

    /* Long samples are kept at half the rate (each pair averaged), which
     * halves their memory; the DS mixes at about 32 kHz anyway. */
    const uint32_t half = n > 256;
    const uint32_t per_block = half ? 14u : 28u;
    /* The loop start has to land on a word, eight samples: pad the front. */
    uint32_t pad = has_loop ? (8u - (per_block * loop) % 8u) % 8u : 0;
    uint32_t total = pad + per_block * n;
    uint32_t words = 1 + (total + 7) / 8;
    if (ds_nsamples == DS_SAMPLES) return;
    uint32_t *ima = malloc(words * 4);
    if (!ima) return;

    Ima e = { 0, 0, 0, 0, ima + 1 };
    ima[0] = 0;
    for (uint32_t i = 0; i < pad; i++) ima_put(&e, 0);
    int32_t s0 = 0, s1 = 0;
    for (uint32_t b = 0; b < n; b++) {
        const uint8_t *block = data + b * 16;
        uint8_t shift = block[0] & 0x0F;
        if (shift > 12) shift = 9;
        uint8_t filter = block[0] >> 4;
        if (filter > 4) filter = 0;
        for (int i = 0; i < 28; i++) {
            int32_t sample = (int32_t)(int16_t)(uint16_t)
                (((i & 1) ? (block[2 + (i >> 1)] >> 4) : (block[2 + (i >> 1)] & 0x0F)) << 12) >> shift;
            sample += (s0 * FILTER_POS[filter]) >> 6;
            sample += (s1 * FILTER_NEG[filter]) >> 6;
            s1 = s0;
            s0 = clamp16(sample);
            if (!half) ima_put(&e, s0);
            else if (i & 1) ima_put(&e, (s0 + s1) >> 1);
        }
    }
    while (e.nib) ima_put(&e, e.pcm);
    ds_snd_flush(ima, words * 4);

    DsSample *s = &ds_sample[ds_nsamples++];
    s->start = addr;
    s->end = addr + n * 16;
    s->ima = ima;
    s->words = words;
    s->loop_word = has_loop ? 1 + (pad + per_block * loop) / 8 : 0;
    s->half = (uint8_t)half;
    s->blocks = (uint16_t)n;
    s->loop_block = (uint16_t)loop;
    s->loop_flag = has_loop && (data[loop * 16 + 1] & 4);
    spu_ds_ima_bytes += words * 4;
#ifdef SPU_DS_DEBUG
    { fprintf(stderr, "spu sample %05x %u blocks loop %d at %u (upload %u)\n", (unsigned)addr, (unsigned)n, has_loop, (unsigned)loop, (unsigned)size); }
#endif
}

/* The envelope over `samples` samples.  Between ticks only the counter
 * moves; runs of ticks that change the level by the same amount are taken at
 * once, and exponential decay is taken in runs short enough (an eighth of
 * the level) that treating each run as linear stays within a few percent. */
DS_FAST static void ds_adsr_advance(Voice *v, uint32_t samples)
{
    while (samples && v->phase != PH_OFF) {
        Env *e = &v->adsr;
        int32_t level = (int16_t)v->regs[VR_ENVX];
        if (v->phase != PH_SUSTAIN) {
            bool reached = v->phase == PH_DECAY ? level < v->adsr_target
                         : e->decreasing ? level <= v->adsr_target
                                         : level >= v->adsr_target;
            if (reached) {
                v->phase = (uint8_t)next_phase((Phase)v->phase);
                voice_update_adsr(v);
                continue;
            }
        }
        uint32_t inc = e->counter_increment;
        int32_t step = e->step;
        const bool exp_down = e->exponential && e->decreasing;
        if (e->exponential) {
            if (e->decreasing) {
                step = (step * level) >> 15;
            } else if (level >= 0x6000) {
                if (e->rate < 40) step >>= 2;
                else if (e->rate >= 44) inc >>= 2;
                else { step >>= 1; inc >>= 1; }
            }
        }
        if (!inc || !step) return;
        /* At the bound already: nothing more changes. */
        const int32_t lo = !e->decreasing ? -0x8000 : e->phase_invert ? -0x8000 : 0;
        const int32_t hi = !e->decreasing ? 0x7FFF : e->phase_invert ? 0 : 0x7FFF;
        if ((step > 0 && level >= hi) || (step < 0 && level <= lo)) return;

        uint32_t need = (0x8000u - e->counter + inc - 1) / inc;
        if (need > samples) { e->counter += inc * samples; return; }
        samples -= need;
        e->counter = 0;
        spu_ds_env_steps++;

        const int32_t mag = step > 0 ? step : -step;
        int32_t room = step > 0 ? hi - level : level - lo;
        if (e->exponential && !e->decreasing && level < 0x6000)
            room = 0x6000 - level;            /* the rate changes there */
        uint32_t limit = (uint32_t)((room + mag - 1) / mag);
        if (exp_down) {
            uint32_t run = (uint32_t)(level / (8 * mag));
            if (run < limit) limit = run;
        }
        if (v->phase != PH_SUSTAIN) {
            int32_t gap = step > 0 ? v->adsr_target - level : level - v->adsr_target;
            uint32_t to_target = gap <= 0 ? 1 : (uint32_t)((gap + mag - 1) / mag);
            if (v->phase == PH_DECAY) to_target++;
            if (to_target < limit) limit = to_target;
        }
        if (limit < 1) limit = 1;
        const uint32_t period = (0x8000u + inc - 1) / inc;
        const uint32_t avail = 1 + samples / period;
        const uint32_t ticks = avail < limit ? avail : limit;
        if (ticks > 1) {
            samples -= (ticks - 1) * period;
            if (ticks == avail) { e->counter = inc * samples; samples = 0; }
        }
        int32_t nl = level + step * (int32_t)ticks;
        nl = nl < lo ? lo : nl > hi ? hi : nl;
        v->regs[VR_ENVX] = (uint16_t)(int16_t)nl;
    }
}

/* Play position over `samples` samples, for ENDX, the repeat address and
 * one-shot voices that end. */
DS_FAST static void ds_position_advance(unsigned n, Voice *v, uint32_t samples)
{
    if (!samples || v->phase == PH_OFF) return;
    DsVoice *d = &ds_v[n];
    if (!v->has_samples) {
        v->block_flags = (uint8_t)ds_flags_at(v->current_address);
        v->has_samples = true;
        if ((v->block_flags & 0x04) && !v->ignore_loop_address)
            v->regs[VR_REPEAT] = v->current_address;
    }
    uint32_t step = v->regs[VR_PITCH];
    if (step > 0x3FFF) step = 0x3FFF;
    v->counter += step * samples;
    uint32_t k = (v->counter >> 12) / 28;
    if (!k) return;
    v->counter -= k * (28u << 12);

    const uint32_t bit = 1u << n;
    if (d->sample >= 0 && d->block != UINT16_MAX && !(non & bit)) {
        const DsSample *s = &ds_sample[d->sample];
        const uint32_t first = s->start / 8;
        uint32_t at = d->block + k;
        if (s->loop_flag && d->block < s->loop_block && at >= s->loop_block && !v->ignore_loop_address)
            v->regs[VR_REPEAT] = (uint16_t)(first + s->loop_block * 2u);
        if (at >= s->blocks) {
            endx |= bit;
            if (!s->loop_word) {
                v->current_address = v->regs[VR_REPEAT] & ~1u;
                voice_force_off(v);
                return;
            }
            const uint32_t loop_at = first + s->loop_block * 2u;
            if ((v->regs[VR_REPEAT] & ~1u) != (loop_at & 0xFFFFu)) {
                /* The game moved the repeat address: walk the flags from there. */
                d->block = UINT16_MAX;
                v->current_address = v->regs[VR_REPEAT] & ~1u;
                v->block_flags = (uint8_t)ds_flags_at(v->current_address);
                return;
            }
            at = s->loop_block + (at - s->blocks) % (s->blocks - s->loop_block);
        }
        d->block = (uint16_t)at;
        v->current_address = (uint16_t)(first + at * 2u);
        v->block_flags = (uint8_t)ds_flags_at(v->current_address);
        return;
    }

    while (k--) {
        v->current_address += 2;
        if (v->block_flags & 0x01) {
            endx |= bit;
            v->current_address = v->regs[VR_REPEAT] & ~1u;
            if (!(v->block_flags & 0x02) && !(non & bit)) {
                voice_force_off(v);
                return;
            }
        }
        v->block_flags = (uint8_t)ds_flags_at(v->current_address);
        if ((v->block_flags & 0x04) && !v->ignore_loop_address)
            v->regs[VR_REPEAT] = v->current_address;
    }
}

static const DsSample *ds_find(uint32_t start)
{
    for (unsigned i = 0; i < ds_nsamples; i++)
        if (ds_sample[i].start == start) return &ds_sample[i];
    return NULL;
}

typedef struct { uint16_t hz; uint8_t vol, pan; } DsMix;

DS_FAST static DsMix ds_mix_of(unsigned n, unsigned half)
{
    const Voice *v = &voice[n];
    int32_t env = (int16_t)v->regs[VR_ENVX];
    if (env < 0) env = -env;
    int32_t l = v->left.current_level, r = v->right.current_level;
    int32_t ml = main_vol[0].current_level, mr = main_vol[1].current_level;
    l = l < 0 ? -l : l; r = r < 0 ? -r : r;
    ml = ml < 0 ? -ml : ml; mr = mr < 0 ? -mr : mr;
    l = (((l * env) >> 15) * ml) >> 15;
    r = (((r * env) >> 15) * mr) >> 15;
    if (!(spucnt & 0x4000)) l = r = 0;
    int32_t sum = l + r;
    unsigned vol = (unsigned)(sum >> 8);
    if (vol > 127) vol = 127;
    unsigned pan = sum ? (unsigned)(r * 127 / sum) : 64;
    uint32_t pitch = v->regs[VR_PITCH];
    if (pitch > 0x3FFF) pitch = 0x3FFF;
    uint32_t f = (pitch * 44100u) >> (12 + half);
    if (f > 0xFFFF) { f = 0xFFFF; spu_ds_capped++; }
    if (f < 1) f = 1;
    return (DsMix){ (uint16_t)f, (uint8_t)vol, (uint8_t)pan };
}

DS_FAST void spu_ds_run(unsigned frames)
{
    if (!ds_ready) return;
    if (kon || koff) apply_keys();
    const uint32_t keyed = ds_keyed;
    ds_keyed = 0;
    DsMix mix[SPU_VOICES];
    uint32_t wanted = 0;
    unsigned count = 0;
    for (unsigned n = 0; n < SPU_VOICES; n++) {
        Voice *v = &voice[n];
        const uint32_t bit = 1u << n;
        DsVoice *d = &ds_v[n];
        if (keyed & bit) {
            ds_release(n);
            spu_ds_keyons++;
            const DsSample *s = ds_find((uint32_t)v->regs[VR_ADDR] * 8);
            d->sample = s ? (int16_t)(s - ds_sample) : -1;
            d->block = 0;
            if (non & bit) spu_ds_noise++;
            else {
                if (pmon & bit) spu_ds_pmon++;
                if (!s) spu_ds_misses++;
            }
        }
        if (v->phase == PH_OFF) continue;
        uint32_t f = frames;
        if (v->key_on_delay) {
            if (v->key_on_delay == 4) endx &= ~(1u << n);
            uint32_t d = v->key_on_delay < f ? v->key_on_delay : f;
            v->key_on_delay = (uint8_t)(v->key_on_delay - d);
            f -= d;
        }
        ds_adsr_advance(v, f);
        /* Latch this field's gain before reaching ENDX clears ENVX. The DS
         * plays the final partial field itself, even for a single block. */
        if (v->phase != PH_OFF && d->sample >= 0 && !(non & bit)) {
            const DsSample *s = &ds_sample[d->sample];
            /* A displaced loop can restart; don't replay a missed attack. */
            if ((keyed & bit) || ds_channel_of[n] >= 0 || s->loop_word) {
                mix[n] = ds_mix_of(n, s->half);
                wanted |= bit;
                count++;
            }
        }
        ds_position_advance(n, v, f);
        if ((keyed & bit) && v->phase == PH_OFF) spu_ds_short++;
    }

    /* Compare all voices at this field's effective hardware volume, keeping
     * incumbents on ties. Decide before sending any starts to the ARM7. */
    while (count > DS_CHANNELS) {
        unsigned victim = 0, lowest = 256;
        for (unsigned n = 0; n < SPU_VOICES; n++) {
            if (!(wanted & (1u << n))) continue;
            unsigned priority = mix[n].vol * 2u + (ds_channel_of[n] >= 0);
            if (priority < lowest) { lowest = priority; victim = n; }
        }
        if (ds_channel_of[victim] >= 0) spu_ds_steals++;
        wanted &= ~(1u << victim);
        count--;
    }
    for (unsigned n = 0; n < SPU_VOICES; n++)
        if (!(wanted & (1u << n))) ds_release(n);

    int next = 0;
    for (unsigned n = 0; n < SPU_VOICES; n++) {
        if (!(wanted & (1u << n))) continue;
        int c = ds_channel_of[n];
        DsMix m = mix[n];
        if (c < 0) {
            while (ds_voice_of[next] >= 0) next++;
            c = next++;
            const DsSample *s = &ds_sample[ds_v[n].sample];
            uint32_t bytes = (s->words - s->loop_word) * 4;
            spu_ds_msgs++;
            if (ds_snd_play(c, s->ima, bytes, s->loop_word != 0, s->loop_word,
                            m.hz, m.vol, m.pan) < 0) continue;
            ds_channel_of[n] = (int8_t)c;
            ds_voice_of[c] = (int8_t)n;
        } else {
            unsigned what = (m.hz != ds_sent_hz[c]) | (m.vol != ds_sent_vol[c]) << 1 |
                            (m.pan != ds_sent_pan[c]) << 2;
            if (!what) continue;
            ds_snd_set(c, m.hz, m.vol, m.pan, what);
            spu_ds_msgs += (what & 1) + ((what >> 1) & 1) + ((what >> 2) & 1);
        }
        ds_sent_hz[c] = m.hz;
        ds_sent_vol[c] = m.vol;
        ds_sent_pan[c] = m.pan;
    }
}
#endif
