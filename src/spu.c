/* The sound processor: twenty-four ADPCM voices under gaussian interpolation,
 * counter-based envelopes and volume sweeps, pitch modulation, noise, and the
 * Mednafen reverb network. spu_run supplies silent CD input; G can also
 * supply decoded CD audio explicitly. */

#include "wipe/spu.h"
#include "spu_gauss.h"

#include <stdbool.h>
#include <string.h>

#define SPU_VOICES    24
#define SPU_RAM_SIZE  (512u * 1024u)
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

#define RING_FRAMES 16384u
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

void spu_state_load(const uint8_t *in)
{
    SPU_STATE(STATE_LOAD)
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
static void voice_key_on(Voice *v)
{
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

static bool voice_noise(unsigned n)  { return (non >> n) & 1u; }

static void sample_voice(unsigned n, int32_t *out_l, int32_t *out_r)
{
    Voice *v = &voice[n];
    if (v->phase == PH_OFF && !(spucnt & 0x40)) {
        v->last_volume = 0;
        *out_l = *out_r = 0;
        return;
    }

    if (!v->has_samples) {
        if (v->key_on_delay) {
            /* ENDX clears on the delay's first sample. */
            if (v->key_on_delay == 4) endx &= ~(1u << n);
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
        int32_t sample = voice_noise(n) ? (int16_t)(uint16_t)noise_level
                                        : voice_interpolate(v);
        volume = (sample * (int16_t)v->regs[VR_ENVX]) >> 15;
    }
    v->last_volume = volume;

    if (v->phase != PH_OFF) voice_tick_adsr(v);

    uint16_t step = v->regs[VR_PITCH];
    if (n > 0 && (pmon >> n) & 1u) {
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
            endx |= 1u << n;
            v->current_address = v->regs[VR_REPEAT] & ~1u;
            if (!(v->block_flags & 0x02) && !voice_noise(n))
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
            for (int k = 0; k < 10; k++) /* (the taps are the same from both ends) */
                acc += RSC[k] * ((int32_t)src[2 * k] + src[38 - 2 * k]);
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
            for (int k = 0; k < 10; k++)
                acc += RSC[k] * ((int32_t)src[k] + src[19 - k]);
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
    uint32_t ron = eon;

    for (unsigned n = 0; n < SPU_VOICES; n++) {
        int32_t l, r;
        sample_voice(n, &l, &r);
        left_sum += l;
        right_sum += r;
        if (ron & 1u) { rev_in_l += l; rev_in_r += r; }
        ron >>= 1;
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

/* ---- many frames at once --------------------------------------------------
 * The same samples as mix_frame's, a voice at a time in runs over which its level and block stay the same. Only
 * where voices do not depend on each other or on what the mix writes to sound RAM meanwhile (block_ready). */

enum { BLOCK_FRAMES = 128 };
static int16_t gauss_taps[256][4];

/* Whether a voice comes to its repeat address within a block of frames. */
static bool voice_repeats(const Voice *v)
{
    const uint32_t pitch = v->regs[VR_PITCH] > 0x3FFF ? 0x3FFF : v->regs[VR_PITCH];
    uint32_t at = ((uint32_t)v->current_address * 8) & RAM_MASK;
    for (uint32_t left = BLOCK_FRAMES * pitch / (28u << 12) + 2; left; --left, at = (at + 16) & RAM_MASK) {
        const uint8_t flags = ram[at + 1];
        if (flags & 4) return false; /* (it repeats from here) */
        if (flags & 1) return flags & 2;
    }
    return false;
}

static bool block_ready(void)
{
    if (kon || koff || pmon || non || (spucnt & 0x40)) return false;
    const uint32_t top = spucnt & 0x80 ? rev_base * 2 : SPU_RAM_SIZE;
    for (unsigned n = 0; n < SPU_VOICES; ++n) {
        const Voice *v = &voice[n];
        if (v->phase == PH_OFF) continue;
        const uint32_t at = (uint32_t)v->current_address * 8, loop = (uint32_t)v->regs[VR_REPEAT] * 8;
        if (at < 0x1000 || at + 512 > top) return false;
        if ((loop < 0x1000 || loop + 512 > top) && voice_repeats(v)) return false;
    }
    return true;
}

typedef struct { int32_t l, r; } Pair;

static void voice_run(unsigned n, unsigned frames, Pair *sum, Pair *send, int16_t *capture)
{
    Voice *v = &voice[n];
    unsigned i = 0;
    if (v->phase != PH_OFF && (v->left.envelope_active || v->right.envelope_active)) {
        for (; i < frames; ++i) {
            int32_t l, r;
            sample_voice(n, &l, &r);
            sum[i].l += l, sum[i].r += r;
            if (send) send[i].l += l, send[i].r += r;
            if (capture) capture[i] = (int16_t)clamp16(v->last_volume);
        }
        return;
    }
    const int32_t left = v->left.current_level, right = v->right.current_level;
    const uint32_t step = v->regs[VR_PITCH] > 0x3FFF ? 0x3FFF : v->regs[VR_PITCH];
    while (i < frames && v->phase != PH_OFF) {
        if (!v->has_samples) {
            if (v->key_on_delay) {
                if (v->key_on_delay == 4) endx &= ~(1u << n);
                v->key_on_delay--;
                v->last_volume = 0;
                if (capture) capture[i] = 0;
                ++i;
                continue;
            }
            uint8_t block[16];
            read_adpcm_block(v->current_address, block);
            voice_decode_block(v, block);
            v->has_samples = true;
            if ((v->block_flags & 0x04) && !v->ignore_loop_address) v->regs[VR_REPEAT] = v->current_address;
        }
        /* To the block's end, or to the envelope's next change. */
        const int16_t level = (int16_t)v->regs[VR_ENVX];
        Env *e = &v->adsr;
        unsigned run = frames - i;
        if (step) {
            const unsigned left_in_block = ((28u << 12) - v->counter + step - 1) / step;
            if (left_in_block < run) run = left_in_block;
        }
        uint32_t inc = e->counter_increment;
        const bool reached = v->phase != PH_SUSTAIN &&
            (v->phase == PH_DECAY ? level < v->adsr_target :
             e->decreasing ? level <= v->adsr_target : level >= v->adsr_target);
        /* A held level at its limit is set to the same value at every tick: only the counter goes on. */
        const bool held = v->phase == PH_SUSTAIN && !e->phase_invert &&
            (e->decreasing ? level == 0 : level == 0x7FFF && e->step >= 0);
        if (inc) {
            if (e->exponential && !e->decreasing && level >= 0x6000) {
                if (e->rate >= 44) inc >>= 2;
                else if (e->rate >= 40) inc >>= 1;
            }
            if (inc && !held) {
                const unsigned still = (0x8000 - e->counter + inc - 1) / inc - 1;
                if (still < run) run = still;
            }
        }
        const bool event = reached || !run;
        if (event) run = 1;
        uint32_t counter = v->counter;
        int32_t volume = 0;
        if (level) {
            const int16_t *samples = v->block_samples;
            Pair *to = sum + i, *also = send ? send + i : NULL;
            for (unsigned k = 0; k < run; ++k, counter += step) {
                const int16_t *g = gauss_taps[(counter >> 4) & 0xFF], *s = samples + ((counter >> 12) & 0x1F);
                int32_t out = ((int32_t)g[0] * s[0]) >> 14;
                out += ((int32_t)g[1] * s[1]) >> 14;
                out += ((int32_t)g[2] * s[2]) >> 14;
                out += ((int32_t)g[3] * s[3]) >> 14;
                volume = ((out >> 1) * level) >> 15;
                const int32_t l = (volume * left) >> 15, r = (volume * right) >> 15;
                to[k].l += l, to[k].r += r;
                if (also) also[k].l += l, also[k].r += r;
                if (capture) capture[i + k] = (int16_t)clamp16(volume);
            }
        } else {
            counter += run * step;
            if (capture) memset(capture + i, 0, run * sizeof *capture);
        }
        v->counter = counter;
        v->last_volume = volume;
        if (event) voice_tick_adsr(v);
        else if (held && inc) {
            const unsigned first = (0x8000 - e->counter + inc - 1) / inc, every = (0x8000 + inc - 1) / inc;
            e->counter = run < first ? e->counter + run * inc : (run - first) % every * inc;
        } else e->counter += run * inc;
        i += run;
        if (((v->counter >> 12) & 0x1F) >= 28) {
            v->counter -= 28u << 12;
            v->has_samples = false;
            v->current_address += 2;
            if (v->block_flags & 0x01) {
                endx |= 1u << n;
                v->current_address = v->regs[VR_REPEAT] & ~1u;
                if (!(v->block_flags & 0x02)) voice_force_off(v);
            }
        }
    }
    if (i < frames) {
        v->last_volume = 0;
        if (capture) memset(capture + i, 0, (frames - i) * sizeof *capture);
    }
}

static void mix_block(int16_t *out, const int16_t *cd, unsigned frames)
{
    static bool taps;
    if (!taps) {
        for (unsigned i = 0; i < 256; ++i) {
            gauss_taps[i][0] = gauss[0x0FF - i], gauss_taps[i][1] = gauss[0x1FF - i];
            gauss_taps[i][2] = gauss[0x100 + i], gauss_taps[i][3] = gauss[i];
        }
        taps = true;
    }
    static Pair sum[BLOCK_FRAMES], send[BLOCK_FRAMES];
    static int16_t capture[2][BLOCK_FRAMES];
    memset(sum, 0, frames * sizeof *sum);
    memset(send, 0, frames * sizeof *send);
    for (unsigned n = 0; n < SPU_VOICES; ++n)
        voice_run(n, frames, sum, (eon >> n) & 1u ? send : NULL, n == 1 ? capture[0] : n == 3 ? capture[1] : NULL);
    if (!(spucnt & 0x4000)) {
        memset(sum, 0, frames * sizeof *sum);
        memset(send, 0, frames * sizeof *send);
    }
    const bool cd_on = cd && (spucnt & 1) && !cd_muted;
    for (unsigned i = 0; i < frames; ++i) {
        if (cd_on) {
            const int32_t l = ((int32_t)cd[i * 2] * cd_vol[0]) >> 15, r = ((int32_t)cd[i * 2 + 1] * cd_vol[1]) >> 15;
            sum[i].l += l, sum[i].r += r;
            if (spucnt & 4) send[i].l += l, send[i].r += r;
        }
        update_noise();
        int32_t rev_l, rev_r;
        process_reverb(clamp16(send[i].l), clamp16(send[i].r), &rev_l, &rev_r);
        out[i * 2] = (int16_t)((clamp16(sum[i].l + rev_l) * main_vol[0].current_level) >> 15);
        out[i * 2 + 1] = (int16_t)((clamp16(sum[i].r + rev_r) * main_vol[1].current_level) >> 15);
        sweep_tick(&main_vol[0]);
        sweep_tick(&main_vol[1]);
        write_capture(0, cd ? cd[i * 2] : 0);
        write_capture(1, cd ? cd[i * 2 + 1] : 0);
        write_capture(2, capture[0][i]);
        write_capture(3, capture[1][i]);
        capture_position = (uint16_t)((capture_position + 2) % 0x400);
    }
    capture_half = capture_position >= 0x200;
}

/* Key off/on latches after mixing each even sample tick. */
static void apply_keys(void)
{
    uint32_t off = koff, on = kon;
    koff = kon = 0;
    for (unsigned n = 0; n < SPU_VOICES; n++) {
        if (off & 1u) voice_key_off(&voice[n]);
        off >>= 1;
        if (on & 1u) voice_key_on(&voice[n]);
        on >>= 1;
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
        if (block_ready()) {
            unsigned count = frames - i;
            if (count > BLOCK_FRAMES) count = BLOCK_FRAMES;
            if (count > RING_FRAMES - ring_head) count = (unsigned)(RING_FRAMES - ring_head);
            const size_t room = (ring_tail + RING_FRAMES - ring_head - 1) % RING_FRAMES;
            mix_block(&ring[ring_head * 2], cd ? cd + i * 2 : NULL, count);
            ring_head = (ring_head + count) % RING_FRAMES;
            if (count > room) ring_tail = (ring_head + 1) % RING_FRAMES;
            i += count - 1;
            continue;
        }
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

void spu_write_ram(uint32_t addr, const uint8_t *data, uint32_t size)
{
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
        if (!(value & 0x40)) irq9_flag = false;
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
