/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "billboards.h"
#include "asset.h"
#include "ship_abort.h"

void ship_billboards_load(ShipBillboards *scene, const ShipTextureStore *textures)
{
    scene->loaded = 0;
    scene->loaded_texture_base = textures->count;
    scene->textures = (const QuadTextureResource *const *)textures->textures;
    const u8 *source = ship_archive_entry(0);
    u32 size = ship_archive_entry_size();
    if (!source || size < 4) abort();
    s32 records = (s32)ship_asset_be32(source);
    if (records < 0 || (u32)records > (size - 4) / 28) abort();
    s32 loaded = records < 512 ? records : 511;
    size_t capacity = (size_t)loaded + 64;
    if (capacity < (u32)records) capacity = (u32)records;
    if (capacity > UINT32_MAX / sizeof(QuadRecord)) abort();
    QuadRecord *out = ship_heap_alloc_rear(ship_temp_heap, capacity * sizeof *out);
    if (!out) abort();
    for (s32 i = 0; i < records; ++i) {
        const u8 *wire = source + 4 + (size_t)i * 28;
        bool decode = i < loaded;
        for (unsigned j = 0; j < 3; ++j)
            out[i].pos[j] = decode ? (s32)ship_asset_be32(wire + j * 4) : (s32)ship_asset_u32(wire + j * 4);
        if (decode && textures->mirror) out[i].pos[0] = (s32)(0u - (u32)out[i].pos[0]);
        out[i].unk0c = decode ? ship_asset_be16(wire + 12) : ship_asset_u16(wire + 12);
        out[i].unk0e = decode ? ship_asset_be16(wire + 14) : ship_asset_u16(wire + 14);
        out[i].flags = decode ? ship_asset_be16(wire + 16) : ship_asset_u16(wire + 16);
        out[i].unk12 = decode ? 0 : (s16)ship_asset_u16(wire + 18);
        out[i].unk14 = wire[20]; out[i].unk15 = wire[21];
        out[i].unk16 = wire[22]; out[i].unk17 = wire[23];
        out[i].owner = NULL; /* Serialized placeholder is not a host pointer. */
    }
    ship_archive_next();
    scene->records = out;
    scene->loaded = scene->count = loaded;
    scene->capacity = capacity;
}

void ship_billboards_bind(ShipBillboards *scene, ShipCircuitResources *circuit, Gte *gte)
{
    for (s32 i = 0; i < scene->loaded; ++i) {
        QuadRecord *record = &scene->records[i];
        Section *section = ship_circuit_nearest_section(circuit, gte, record->pos);
        if (!section) abort();
        record->owner = ship_circuit_nearest_object(circuit, record->pos, section);
#ifndef SHIP_NO_DISPLAY
        scene->owner_indices[i] = ship_circuit_object_index(circuit, record->owner);
#endif
    }
}
