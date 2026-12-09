/* Shared native common attributes, SCES_028.45 80165c20. Register state
 * belongs to wipe's mixer; SDK work retires before each actual bus access.
 * Retains PSY-Z's libspu semantics (third_party/psyz/decomp/LICENSE). */
#include <stdbool.h>
#include <stdint.h>
#include <libspu.h>
#include "pal.h"
#include "wipe/spu.h"

static uint16_t master_volume(bool use_mode, int16_t mode, int16_t volume,
                              uint32_t *work)
{
    bool sweep = false;
    if (use_mode) {
        *work += 5;
        if ((uint16_t)mode < 8u) {
            *work += 8;
            sweep = mode != 0;
        } else {
            *work += 2;
        }
    } else {
        *work += 2;
    }
    *work += 6;
    if (!sweep) return (uint16_t)volume & 0x7fffu;
    *work += 5u + (volume >= 0x80 ? 1u : volume < 0 ? 3u : 4u);
    return (uint16_t)(0x8000u + ((uint16_t)(mode - 1) << 12)) |
           (uint16_t)(volume >= 0x80 ? 0x7f : volume < 0 ? 0 : volume);
}

void SpuSetCommonAttr(SpuCommonAttr *attr)
{
    const uint32_t mask = (uint32_t)attr->mask;
    const bool all = mask == 0;
    uint32_t work = 6, paid = 0;
    for (unsigned i = 0; i < 2; ++i) {
        if (i) work += 2;
        if (!all) work += i ? 2 : 3;
        if (all || (mask & (1u << i))) {
            if (!all) work += 2;
            uint16_t value = master_volume(all || (mask & (4u << i)),
                i ? attr->mvolmode.right : attr->mvolmode.left,
                i ? attr->mvol.right : attr->mvol.left, &work);
            ship_psyz_advance_by(work - 1 - paid);
            paid = work - 1;
            spu_write_reg(0x1f801d80u + 2u * i, value);
        }
    }
    static const uint32_t volume_mask[4] = {0x40, 0x80, 0x400, 0x800};
    for (unsigned i = 0; i < 4; ++i) {
        work += all ? 2 : 4;
        if (all || (mask & volume_mask[i])) {
            work += 5;
            ship_psyz_advance_by(work - 1 - paid);
            paid = work - 1;
            uint16_t value = i == 0 ? attr->cd.volume.left :
                i == 1 ? attr->cd.volume.right :
                i == 2 ? attr->ext.volume.left : attr->ext.volume.right;
            spu_write_reg(0x1f801db0u + 2u * i, value);
        }
    }
    static const uint32_t flag_mask[4] = {0x100, 0x200, 0x1000, 0x2000};
    static const uint16_t control_mask[4] = {4, 1, 8, 2};
    for (unsigned i = 0; i < 4; ++i) {
        work += all ? 2 : 4;
        if (all || (mask & flag_mask[i])) {
            ship_psyz_advance_by(work + 7 - paid);
            paid = work + 7;
            uint16_t control = spu_read_reg(0x1f801daau);
            bool enabled = i == 0 ? attr->cd.reverb : i == 1 ? attr->cd.mix :
                i == 2 ? attr->ext.reverb : attr->ext.mix;
            if (enabled) control |= control_mask[i];
            else control &= (uint16_t)~control_mask[i];
            ship_psyz_advance_by(3);
            paid += 3;
            spu_write_reg(0x1f801daau, control);
            work += 11;
        }
    }
    ship_psyz_advance_by(work - paid);
    ship_psyz_advance_atomic(2);
}
