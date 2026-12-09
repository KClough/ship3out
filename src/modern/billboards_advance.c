/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "billboards.h"

void ship_billboards_advance(Gte *gte, ShipBillboards *scene)
{
    for (s32 i = scene->loaded; i < scene->count; ++i) {
        QuadRecord *record = &scene->records[i];
        if (!(record->flags & 2)) {
            record->flags = 0;
            continue;
        }
        u32 width = record->unk0c, height = record->unk0e;
        record->unk0c = width + (width >> 3);
        record->unk0e = height + (height >> 3);
        record->unk12 = (u16)record->unk12 + 64;
        gte_write_ctrl(gte, 21, 0);
        gte_write_ctrl(gte, 22, 0);
        gte_write_ctrl(gte, 23, 64 << 4);
        /* Retail writes only RGB of its local packed color. The fourth byte
         * is indeterminate stack residue, not a color/primitive attribute. */
        u32 rgb = record->unk15 | ((u32)record->unk16 << 8) | ((u32)record->unk17 << 16);
        gte_write_data(gte, 6, rgb);
        gte_write_data(gte, 8, 0x800);
        gte_execute(gte, 0x4a780010);
        rgb = gte_read_data(gte, 22);
        record->unk15 = rgb;
        record->unk16 = rgb >> 8;
        record->unk17 = rgb >> 16;
        if (record->unk15 < 0x20 && record->unk16 < 0x20 && record->unk17 < 0x20) {
            record->flags = 0;
        } else {
            u32 count = (u16)(((record->flags >> 4) & 0x3f) - 1);
            record->flags = count == 0 ? 0 : (count << 4) | 0x8003;
        }
    }
    scene->count = scene->loaded;
}
