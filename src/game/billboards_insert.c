/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "billboards.h"
#include "ship_abort.h"
void ship_billboards_insert(ShipBillboards *scene, const s32 position[3], u16 width,
    u16 height, u16 flags, s16 angle, u8 texture, const u8 rgb[3], uint32_t motion_key)
{
    if (scene->block_insertion) return;
    /* Retail probes the next record before checking its limit. Testing the
     * limit first preserves the result without a read beyond the 64 slots. */
    while (scene->count - scene->loaded < 64 && (scene->records[scene->count].flags & 2))
        ++scene->count;
    if (scene->count - scene->loaded >= 64) return;
    if (scene->count < 0 || (size_t)scene->count >= scene->capacity) abort();
#ifdef SHIP_NO_DISPLAY
    (void)motion_key;
#else
    scene->transient_keys[scene->count - scene->loaded] = motion_key;
#endif
    QuadRecord *record = &scene->records[scene->count++];
    for (unsigned i = 0; i < 3; ++i) record->pos[i] = position[i];
    record->unk0c = width; record->unk0e = height; record->flags = flags | 0x8000;
    record->unk12 = angle; record->unk14 = texture;
    record->unk15 = rgb[0]; record->unk16 = rgb[1]; record->unk17 = rgb[2];
}
