/* Reset closure: retail 8016ad68, 8016b760 and 801667a0.
 * Game-code notice: src/modern/UPSTREAM_NOTICE.
 * Native DMA is supplied by the kernel, not a mapped PSX DPCR/bus. */
#include <stdint.h>
#include <stdio.h>
#include <libetc.h>
#include <libspu.h>
#include "libspu_private.h"
#include "wipe/spu.h"
#include "pal.h"

#undef SPUR
#undef SPUW
#define SPUR(field) spu_read_reg(0x1f801c00u + offsetof(SPU_RXX, field))
#define SPUW(field, value) \
    spu_write_reg(0x1f801c00u + offsetof(SPU_RXX, field), (uint16_t)(value))

void (* volatile _spu_IRQCallback)(void);

static void init_time(uint32_t *paid, uint32_t elapsed)
{
    ship_psyz_advance_by(elapsed - *paid);
    *paid = elapsed;
}

int _spu_init(int hot)
{
    uint32_t paid = 0;
    init_time(&paid, 14);
    _spu_transMode = 0;
    init_time(&paid, 18);
    _spu_tsa = 0;
    init_time(&paid, 19); SPUW(main_vol.left, 0);
    init_time(&paid, 20); SPUW(main_vol.right, 0);
    init_time(&paid, 21);
    ship_psyz_atomic_begin();
    ship_psyz_advance_by(1); SPUW(spucnt, 0);
    ship_psyz_advance_by(1);
    ship_psyz_atomic_end();
    _spu_Fw1ts();
    paid = 995;
    init_time(&paid, 998); SPUW(main_vol.left, 0);
    init_time(&paid, 999); SPUW(main_vol.right, 0);
    init_time(&paid, 1000);
    unsigned retries = 0;
    while (SPUR(spustat) & 0x7ffu) {
        if (++retries > 0xf00u) {
            printf("SPU:T/O [%s]\n", "wait (reset)");
            break;
        }
        ship_psyz_advance_by(retries == 1 ? 12 : 11);
    }
    init_time(&paid, 1013); _spu_mem_mode_plus = 3;
    init_time(&paid, 1019); _spu_mem_mode_unitM = 7;
    init_time(&paid, 1023); SPUW(data_trans, 4);
    init_time(&paid, 1025); SPUW(rev_vol.left, 0);
    init_time(&paid, 1026); SPUW(rev_vol.right, 0);
    init_time(&paid, 1027); SPUW(key_off[0], 0xffff);
    init_time(&paid, 1028); SPUW(key_off[1], 0xffff);
    init_time(&paid, 1029); SPUW(rev_mode[0], 0);
    init_time(&paid, 1030); SPUW(rev_mode[1], 0);
    for (unsigned i = 0; i < 10; ++i) {
        init_time(&paid, 1031 + 5 * i);
        _spu_RQ[i] = 0;
        if (i != 9) {
            init_time(&paid, 1034 + 5 * i);
            ship_psyz_advance_atomic(2);
            paid += 2;
        }
    }
    init_time(&paid, 1081);
    if (hot) {
        ship_psyz_advance_atomic(2);
    } else {
        static uint8_t dummy[16] = {7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7};
        init_time(&paid, 1089); _spu_tsa = 0x200;
        init_time(&paid, 1090); SPUW(chan_fm[0], 0);
        init_time(&paid, 1091); SPUW(chan_fm[1], 0);
        init_time(&paid, 1092); SPUW(noise_mode[0], 0);
        init_time(&paid, 1093); SPUW(noise_mode[1], 0);
        init_time(&paid, 1094); SPUW(cd_vol.left, 0);
        init_time(&paid, 1095); SPUW(cd_vol.right, 0);
        init_time(&paid, 1096); SPUW(ex_vol.left, 0);
        init_time(&paid, 1097); SPUW(ex_vol.right, 0);
        init_time(&paid, 1098);
        ship_psyz_advance_atomic(2);
        _spu_FwriteByIO(dummy, sizeof dummy);
        ship_psyz_advance_by(6);
        for (unsigned i = 0; i < 24; ++i) {
            SPUW(voice[i].volume.left, 0);
            ship_psyz_advance_by(1); SPUW(voice[i].volume.right, 0);
            ship_psyz_advance_by(1); SPUW(voice[i].pitch, 0x3fff);
            ship_psyz_advance_by(1); SPUW(voice[i].addr, 0x200);
            ship_psyz_advance_by(1); SPUW(voice[i].adsr[0], 0);
            ship_psyz_advance_by(1); SPUW(voice[i].adsr[1], 0);
            ship_psyz_advance_by(3);
            if (i != 23) ship_psyz_advance_atomic(2);
            else ship_psyz_advance_by(2);
        }
        ship_psyz_advance_by(4); SPUW(key_on[0], 0xffff);
        ship_psyz_advance_by(1);
        ship_psyz_atomic_begin();
        ship_psyz_advance_by(1); SPUW(key_on[1], 0xff);
        ship_psyz_advance_by(1);
        ship_psyz_atomic_end();
        for (unsigned i = 0; i < 4; ++i) {
            if (i) ship_psyz_advance_atomic(2);
            _spu_Fw1ts();
        }
        ship_psyz_advance_by(3); SPUW(key_off[0], 0xffff);
        ship_psyz_advance_by(1);
        ship_psyz_atomic_begin();
        ship_psyz_advance_by(1); SPUW(key_off[1], 0xff);
        ship_psyz_advance_by(1);
        ship_psyz_atomic_end();
        for (unsigned i = 0; i < 4; ++i) {
            if (i) ship_psyz_advance_atomic(2);
            _spu_Fw1ts();
        }
        ship_psyz_advance_by(1);
    }
    ship_psyz_advance_by(4); _spu_inTransfer = 1;
    ship_psyz_advance_by(2); SPUW(spucnt, 0xc000);
    ship_psyz_advance_by(2); _spu_transferCallback = NULL;
    ship_psyz_advance_by(2); _spu_IRQCallback = NULL;
    ship_psyz_advance_by(4);
    ship_psyz_advance_atomic(2);
    return 0;
}

void _SpuInit(int hot)
{
    ship_psyz_advance_by(3);
    ship_psyz_advance_atomic(2);
    ResetCallback();
    /* The game installs libetc before sound startup. The installed
     * ResetCallback path is its twelve-instruction wrapper plus thirteen. */
    ship_psyz_advance_by(25);
    ship_psyz_advance_atomic(2);
    _spu_init(hot);
    if (!hot) {
        ship_psyz_advance_by(5);
        for (unsigned i = 24; i-- > 0;) {
            _spu_voice_centerNote[i] = 0xc000;
            ship_psyz_advance_by(2);
            if (i) ship_psyz_advance_atomic(2);
            else ship_psyz_advance_by(2);
        }
    } else {
        ship_psyz_advance_atomic(2);
    }
    ship_psyz_advance_atomic(2);
    SpuStart();
    uint32_t paid = 0;
    init_time(&paid, 6); _spu_rev_flag = 0;
    init_time(&paid, 8); _spu_rev_reserve_wa = 0;
    init_time(&paid, 9); _spu_rev_attr.mode = 0;
    init_time(&paid, 10); _spu_rev_attr.depth.left = 0;
    init_time(&paid, 11); _spu_rev_attr.depth.right = 0;
    init_time(&paid, 12); _spu_rev_attr.delay = 0;
    init_time(&paid, 13); _spu_rev_attr.feedback = 0;
    init_time(&paid, 15); _spu_rev_offsetaddr = _spu_rev_startaddr[0];
    init_time(&paid, 16);
    ship_psyz_advance_atomic(2);
    ship_psyz_advance_by(6);
    ship_psyz_atomic_begin();
    ship_psyz_advance_by(1); SPUW(rev_work_addr, _spu_rev_offsetaddr);
    ship_psyz_advance_by(1);
    ship_psyz_atomic_end();
    ship_psyz_advance_atomic(2);
    paid = 28;
    init_time(&paid, 29); _spu_AllocBlockNum = 0;
    init_time(&paid, 31); _spu_AllocLastNum = 0;
    init_time(&paid, 33); _spu_memList = NULL;
    init_time(&paid, 35); _spu_trans_mode = 0;
    init_time(&paid, 37); _spu_transMode = 0;
    init_time(&paid, 39); _spu_keystat = 0;
    init_time(&paid, 41); _spu_RQmask = 0;
    init_time(&paid, 43); _spu_RQvoice = 0;
    init_time(&paid, 45); _spu_env = 0;
    init_time(&paid, 48);
    ship_psyz_advance_atomic(2);
}

void SpuInit(void)
{
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
    _SpuInit(0);
    ship_psyz_advance_by(2);
    ship_psyz_advance_atomic(2);
}

void SpuInitHot(void)
{
    _SpuInit(1);
}
