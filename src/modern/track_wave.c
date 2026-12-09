/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "weapon_dispatch.h"
#include "ship_abort.h"
#include "track_wave.h"
#include "camera_simulation.h"
#include "circuit_ops.h"
#include "birds.h"
#include "racer_effects.h"
#include "sound_geometry.h"
#include "track_geometry.h"

extern const uint8_t speed_increments[12];

static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }

static Ship *ship_at(const ShipDamage *damage, int32_t index)
{
    if (index < 0 || index > 14) abort(); /* past the 15 ships */
    return &damage->ships[index];
}

static void set_position(CallbackRecord *record, const Section *section)
{
    record->x = section->pos[0];
    record->y = section->pos[1];
    record->z = section->pos[2];
}

static void play(const ShipTrackWave *in, int16_t sample, VECTOR position, int16_t gain)
{
    const ShipDamage *damage = in->damage;
    ship_sound_position_play(damage->sound, damage->spatial, sample, 0, position, in->first, gain);
    if (in->second)
        ship_sound_position_play(damage->sound, damage->spatial, sample, 0, position, in->second, gain);
}

/* A ship on the wave's section is thrown (type-zero racers) or slowed. */
static void hit_ship(CallbackRecord *record, const ShipTrackWave *in, int32_t i)
{
    const ShipDamage *damage = in->damage;
    Ship *ship = &damage->ships[i];
    const bool type_zero = ship_racer_type_zero(damage->racers, i);
    if (!type_zero) {
        ship->speed >>= 2;
        ship->vel.vx >>= 2;
        ship->vel.vy >>= 2;
        ship->vel.vz >>= 2;
    } else {
        /* Retail asks each query twice. */
        ship->angle[0] = (int16_t)(ship->angle[0] + (ship_random_peek(in->random_a, in->random_b) & 0xff));
        ship->angle[2] = (int16_t)(ship_random_wide_peek(in->random_a, in->random_b) & 0xff);
        ship->rate[0] = (int16_t)((ship_random_peek(in->random_a, in->random_b) - 0x4000) >> 5);
        ship->rate[2] = (int16_t)((ship_random_wide_peek(in->random_a, in->random_b) - 0x4000) >> 5);
        ship->vel.vx = add(ship->vel.vx, ship->up_axis[0]);
        ship->vel.vy = add(ship->vel.vy, ship->up_axis[1]);
        ship->vel.vz = add(ship->vel.vz, ship->up_axis[2]);
    }
    int16_t sample = 1, gain = 6400;
    if (ship->flags & 0x4000) {
        sample = 24;
        gain = 8000;
    }
    if (ship->flags_ec & 0x20000) {
        sample = 25;
        gain = 6400;
    }
    play(in, sample, ship->pos, gain);
    ship_effect_particle_burst(in->particles, in->random, &ship->pos, ship->section);
    ship_damage(damage, 12, i, 0);
    if (damage->energies[i] == 100)
        ship_kill_credit(damage->racers, damage->wrecks, damage->racer_count, i, record->ship_index,
                         damage->phase, in->scores, in->tallies, in->league);
}

/* Laid mines (type 6) and the type-4 pickup on the section are cleared. */
static void clear_weapon(const ShipTrackWave *in, CallbackRecord *weapon, int32_t entry)
{
    if (entry < 0 || entry > 91) abort(); /* past the 92 scene entries */
    weapon->active = -1;
    in->entries[entry].reserved = 0;
    play(in, 1, (VECTOR){weapon->x, weapon->y, weapon->z, 0}, 6400);
}

/* Marks within 80 sections ahead (with 20 of any flags-8 branch while the
 * main section is marked) and behind (flags-4 branches) step down; past 40
 * sections each marked one steps down twice. */
static void lower_around(Circuit *circuit, Section *start, bool ahead)
{
    Section *section = start;
    for (int32_t j = 0; j < 80; ++j) {
        Section *branch = section->branch;
        if (branch && (branch->flags & (ahead ? 8 : 4))) {
            for (int32_t m = 0; m < 20; ++m) {
                if (section->wave_mark != 0) ship_section_lower(circuit, branch);
                branch = ahead ? branch->next : branch->prev;
            }
        }
        section = ahead ? section->next : section->prev;
        if (section->wave_mark != 0) ship_section_lower(circuit, section);
        if (j > 40 && section->wave_mark != 0) ship_section_lower(circuit, section);
    }
}

static void flatten_around(Circuit *circuit, Section *start, bool ahead)
{
    Section *section = start;
    for (int32_t j = 0; j < 80; ++j) {
        Section *branch = section->branch;
        if (branch && (branch->flags & (ahead ? 8 : 4))) {
            for (int32_t m = 0; m < 30; ++m) {
                ship_section_flatten(circuit, branch);
                branch = ahead ? branch->next : branch->prev;
            }
        }
        if (ahead) {
            section = section->next;
            ship_section_flatten(circuit, section);
        } else {
            ship_section_flatten(circuit, section);
            section = section->prev;
        }
    }
}

/* Marks do not change inside the skip, so examining more sections than the
 * circuit holds means it never ends. */
static void skip_marked(CallbackRecord *record, const Circuit *circuit, const Section *section,
                        bool ahead)
{
    int32_t examined = 0;
    while (section->wave_mark != 0) {
        if (++examined > circuit->section_count) abort(); /* retail spins forever */
        set_position(record, ahead ? section->next : section->prev);
        section = section->next;
    }
}

void ship_track_wave_update(CallbackRecord *record, const ShipWeapons *weapons)
{
    const ShipTrackWave *in = weapons->wave;
    const ShipDamage *damage = in->damage;
    Circuit *circuit = in->circuit;
    const int32_t speed_index = damage->thrust_control + (in->speed_flag ? 4 : 0);
    if (speed_index < 0 || speed_index > 11) abort(); /* past speed_increments */
    *in->distance = (uint8_t)(*in->distance + speed_increments[speed_index] * (uint32_t)in->speed_scale);
    const unsigned steps = *in->distance >> 4;
    int32_t count = 0;
    for (unsigned iter = 0; iter < steps; ++iter) {
        record->section = ship_effect_walk_section(record->section,
            (VECTOR){record->x, record->y, record->z, 0}, damage->walk_mode);
        ship_bird_wake(in->birds, record->section);
        Section *section = record->section;
        const Section *next = section->next, *prev = section->prev;
        for (int32_t i = 0; i < 15; ++i) {
            const Ship *ship = &damage->ships[i];
            if (section == ship->section && i != record->ship_index && !(ship->flags_ec & 0x8000))
                hit_ship(record, in, i);
        }
        for (int32_t i = 0; i < 30; ++i) {
            CallbackRecord *weapon = &in->weapons[i];
            const uint32_t type = weapon->kind;
            if (weapon->active > 0 && section == weapon->section) {
                if (type == 6) {
                    clear_weapon(in, weapon, weapon->scene_slot);
                } else if (type == 4) {
                    *in->reservation = 0;
                    clear_weapon(in, weapon, 0);
                }
            }
            if (iter == 0 && type == 10)
                ++count;
        }
        for (int32_t j = 0; j < record->floor_distance_or_wave_steps; ++j)
            ship_section_raise(circuit, section);
        ship_wave_spray(in->events, in->random, circuit, section, record->kind_data[0] & 0x40);
        lower_around(circuit, record->section, true);
        lower_around(circuit, record->section, false);
        for (int32_t i = 0; i < damage->racer_count; ++i) {
            if (i > 14) abort(); /* past the 15 racers */
            if (!ship_racer_type_zero(damage->racers, i)) continue;
            Section *marked = ship_at(damage, damage->racers[i].ship_index)->section;
            if (!marked) abort(); /* a racing ship always has a section */
            if (marked->wave_mark > 0) {
                ship_section_flatten(circuit, marked);
                ship_section_flatten(circuit, marked->next);
                ship_section_flatten(circuit, marked->prev);
            }
        }
        const uint8_t flags = record->kind_data[0];
        record->kind_data[0] = (uint8_t)(((flags + 1) & 3) | (flags & 0x40));
        const bool ahead = record->kind_data[0] & 0x40;
        const Section *first = ahead ? next : prev;
        const Section *second = ahead ? next->prev : prev->next;
        const Section *third = ahead ? next->prev->prev : prev->next->next;
        set_position(record, first);
        const Section *owner = ship_at(damage, record->ship_index)->section;
        const bool near = owner == first || owner == second || owner == third;
        if (near)
            set_position(record, ahead ? next->next : prev->prev);
        skip_marked(record, circuit, first, ahead);
        if (record->floor_distance_or_wave_steps < 8 && record->active >= 9)
            ++record->floor_distance_or_wave_steps;
        if (record->floor_distance_or_wave_steps > 0 && record->active < 9)
            --record->floor_distance_or_wave_steps;
    }
    record->active = (int16_t)((uint32_t)record->active - (uint32_t)in->speed_scale);
    if (record->active <= 0) {
        record->active = 0;
        flatten_around(circuit, record->section, false);
        flatten_around(circuit, record->section, true);
        if (count == 1)
            for (int32_t m = 0; m < circuit->section_count; ++m)
                ship_section_flatten(circuit, &circuit->sections[m]);
    }
    *in->distance &= 0xf;
}
