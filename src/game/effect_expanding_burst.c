/* Derived from ag3-decomp; game-code notice: src/game/UPSTREAM_NOTICE. */
#include "weapon_dispatch.h"
#include "effects_internal.h"
#include "expanding_burst.h"
#include "racer_effects.h"
#include "ship_abort.h"

static int32_t burst_divide(int32_t numerator, int32_t divisor)
{
    if (!divisor || (numerator == INT32_MIN && divisor == -1))
        abort(); /* Retail break 7 / break 6. */
    return numerator / divisor;
}

/* SetFarColor(far << 4), ldrgb, lddp, DPCS, strgb. */
static CVECTOR depth_cue(Gte *g, CVECTOR color, const int32_t far[3], int32_t depth)
{
    for (unsigned a = 0; a < 3; ++a)
        gte_write_ctrl(g, 21 + a, (uint32_t)far[a] << 4);
    gte_write_data(g, 6, color.r | (uint32_t)color.g << 8 | (uint32_t)color.b << 16 |
                             (uint32_t)color.cd << 24);
    gte_write_data(g, 8, (uint32_t)depth);
    gte_execute(g, 0x4a780010);
    const uint32_t rgb = gte_read_data(g, 22);
    return (CVECTOR){(uint8_t)rgb, (uint8_t)(rgb >> 8), (uint8_t)(rgb >> 16), (uint8_t)(rgb >> 24)};
}

void ship_effect_expanding_burst(CallbackRecord *record, const ShipWeapons *weapons)
{
    const ShipExpandingBurst *in = weapons->burst;
    if (!ship_racer_type_zero(in->racers, record->ship_index))
        return;
    ShipBurstSample sample = {0};
    const int32_t first = (int32_t)((uint32_t)in->start * 5u);
    if (first < record->active) {
        const int32_t n = (int32_t)((uint32_t)record->active - (uint32_t)first);
        const int32_t d = (int32_t)(((uint32_t)in->length - (uint32_t)in->start) * 5u);
        sample.multiplier = burst_divide((int32_t)((uint32_t)n << 4), d);
        sample.depth = burst_divide((int32_t)((uint32_t)n << 12), d);
        sample.size = burst_divide((int32_t)((uint32_t)n << 9), d);
    } else {
        sample.depth = ship_effect_random(in->random_state) & 0x7ff;
        VECTOR position = {record->x, record->y, record->z, 0};
        sample.face = ship_effect_surface_anchor(in->gte, in->circuit, record->section, &position);
        record->x = position.vx;
        record->y = position.vy;
        record->z = position.vz;
        sample.size = 0x200;
    }
    /* The 32 particle toggles cancel. Only the core pair changes parity. */
    *in->alternation ^= 1;
    sample.circuit = in->circuit;
    sample.owner = ship_weapon_scene_owner(weapons, record);
    sample.origin[0] = record->x;
    sample.origin[1] = record->y;
    sample.origin[2] = record->z;
    sample.angle = (int16_t)((uint16_t)record->active << 4);
    sample.alternation = *in->alternation;
    /* Launch clears this byte; the projectile update sets it on release. */
    if (sample.owner && record->active > 0 && record->kind_data[0])
        sample.released_section = record->section;
    *weapons->output = (ShipWeaponOutput){.kind = SHIP_WEAPON_BURST, .burst = sample};
}

void ship_effect_burst_billboards(const ShipWeaponView *view, const ShipBurstSample *sample)
{
    const Circuit *circuit = sample->circuit;
    const uint32_t owner = sample->owner;
    const int32_t *origin = sample->origin;
    const uint32_t key = owner ? SCENE_EFFECT_KEY_WEAPON | ((owner & 0xffffu) << 6) : 0;
    Gte *g = view->effects->renderer->gte;
    CVECTOR color = {16, 96, 192, 0};
    const int16_t angle = sample->angle;
    int32_t i = sample->size;
    if (!sample->face) {
        static const int32_t far[3] = {48, 28, 92};
        const int32_t multiplier = sample->multiplier, depth = sample->depth;
        if (ship_scene_classic_live && owner) {
            int32_t *saved = view->billboards->burst_origin[owner & 31u];
            for (unsigned a = 0; a < 3; ++a) saved[a] = origin[a];
        }
        for (unsigned k = 0; k < 32; ++k) {
            color = depth_cue(g, color, far, depth);
            const RandomEntry *entry = &view->entries[k];
            const int16_t offset[3] = {entry->x, entry->y, entry->z};
            s32 pos[3];
            for (unsigned a = 0; a < 3; ++a)
                pos[a] = (int32_t)((uint32_t)origin[a] +
                                   (uint32_t)((int32_t)((uint32_t)offset[a] * (uint32_t)multiplier) >> 4));
            const u8 rgb[3] = {color.r, color.g, color.b};
            ship_billboards_insert(view->billboards, pos, (u16)entry->size, (u16)entry->size, 1, angle, 1,
                                   rgb, key ? key | k : 0);
        }
    } else {
        static const int32_t black[3] = {0, 0, 0};
        color = depth_cue(g, (CVECTOR){28, 60, 224, color.cd}, black, sample->depth);
        const VECTOR position = {origin[0], origin[1], origin[2], 0};
        const uint8_t *begin = view->effects->renderer->packets;
        ship_effect_surface_glow(view->effects, circuit, sample->face, &position, color,
                                 true, key ? key | 36u : 0);
        if (ship_scene_classic_live && key)
            ship_scene_classic_replace(begin, view->effects->renderer->packets);
    }
    u8 rgb[3] = {0x30, 0x6c, 0xf8};
    if (i > 0x200)
        i = 0x200;
    const int32_t half = i >> 1;
    const Section *section = sample->released_section;
    uint32_t core = key;
    if (ship_scene_on && key && section) {
        core = SCENE_EFFECT_KEY_PLASMA | (key & 0x0fffffffu);
        ship_scene_floor_contacts(core | SCENE_PLASMA_FLOOR, section, circuit);
        if (!(section->flags & 2)) {
            for (int32_t j = 0; j < section->face_count; j++) {
                const TrackFace *face = &circuit->faces[section->face + j];
                if (face->flags & 1) continue;
                const TrackPoint *p = &circuit->points[face->point[0]];
                const SceneWallPlane plane = {{p->vx, p->vy, p->vz},
                                             {face->normal.vx, face->normal.vy, face->normal.vz}};
                ship_scene_contact(core | SCENE_PLASMA_WALLS, &plane);
            }
        }
    }
    ship_billboards_insert(view->billboards, origin, (u16)half, (u16)half, 1, angle, 1, rgb, core ? core | 32u : 0);
    const unsigned shift = sample->alternation ? 2 : 4;
    for (unsigned c = 0; c < 3; ++c)
        rgb[c] >>= shift;
    const int32_t width = sample->alternation ? half : i;
    ship_billboards_insert(view->billboards, origin, (u16)width, (u16)width, 1, (s16)-angle, 1, rgb,
                           core ? core | 33u : 0);
}
