/* Retail 8011e054/8011fe24/8011e1c4/8011e69c/8011e964/8011ec6c/8011ee24;
 * game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "output_list.h"
#include <libgte.h>
#include "ship_abort.h"

static const uint8_t colors[2][4][3] = {
    {{255,64,64},{192,192,92},{32,192,64},{0,0,0}},
    {{64,192,64},{64,64,192},{192,64,32},{0,0,0}}
};

void ship_output_reset(ShipOutputList *list)
{
    for (int32_t i = 0; i < list->count; ++i)
        list->records[i].kind = 0;
}

void ship_output_init(ShipOutputList *list, heap_blk *heap, Circuit *circuit, uint8_t mode)
{
    int32_t route = mode == 7 ? 114 : mode == 20 ? 420 : mode == 21 ? 349 : 999;
    list->section = NULL;
    list->count = route == 999 ? 3 : 127;
    list->records = ship_heap_alloc_rear(heap, (list->count + 1) * sizeof *list->records);
    list->free_indices = ship_heap_alloc_rear(heap, (list->count + 1) * sizeof *list->free_indices);
    list->reusable_indices = ship_heap_alloc_rear(heap, (list->count + 1) * sizeof *list->reusable_indices);
    if (route != 999) {
        list->section = circuit->sections;
        while (list->section->route != route)
            list->section = list->section->next;
    }
    ship_output_reset(list);
}

void ship_output_rebuild(ShipOutputList *list, ShipParticleStorage *particles)
{
    list->free_count = list->reusable_count = 0;
    for (int32_t i = 0; i < list->count; ++i) {
        OutputListEntry *entry = &list->records[i];
        if (entry->kind == 0)
            list->free_indices[list->free_count++] = i;
        else if (entry->reuse_locked == 0)
            list->reusable_indices[list->reusable_count++] = i;
    }
    ship_effect_particle_rebuild(particles);
}

static int32_t claim(ShipOutputList *list)
{
    if (list->free_count != 0)
        return list->free_indices[--list->free_count];
    if (list->reusable_count != 0)
        return list->reusable_indices[--list->reusable_count];
    return -1;
}

void ship_output_section(ShipOutputList *list, Circuit *circuit, uint32_t *random,
                         uint8_t suppressed)
{
    if (suppressed == 1 || (ship_effect_random(random) & 15))
        return;
    int32_t index = claim(list);
    if (index < 0)
        return;
    TrackFace *face = &circuit->faces[list->section->face + list->section->face_count - 1];
    TrackPoint *point = &circuit->points[face->point[0]];
    OutputListEntry *entry = &list->records[index];
    entry->kind = 3;
    entry->reuse_locked = 1;
    int32_t jitter = ship_effect_random(random);
    entry->position[0] = (uint32_t)point->vx + (uint32_t)(jitter & 2047) - 1024u;
    entry->position[1] = point->vy;
    jitter = ship_effect_random(random);
    entry->velocity[0] = 0;
    entry->velocity[1] = -480;
    entry->velocity[2] = 0;
    entry->position[2] = (uint32_t)point->vz + (uint32_t)(jitter & 2047) - 1024u;
    entry->rotation[0] = ((ship_effect_random(random) & 7) - 3) * 128;
    entry->rotation[1] = 3072;
    entry->rotation[2] = ((ship_effect_random(random) & 7) - 3) * 128;
    for (unsigned axis = 0; axis < 3; ++axis) {
        int32_t first = ship_effect_random(random), second = ship_effect_random(random);
        entry->color[axis] = (first & 1) + (second & 1) + (ship_effect_random(random) & 1);
    }
    entry->lifetime = 40;
    entry->section = list->section;
}

void ship_output_radial(ShipOutputList *list, uint32_t *random, VECTOR position, int32_t count)
{
    if (count == 0)
        abort();
    int32_t step = 4096 / count, angle = 0;
    for (int32_t i = 0; i < count; ++i) {
        int32_t x = ((32 * rcos(angle)) >> 12) - ((32 * rsin(angle)) >> 12);
        int32_t z = ((32 * rsin(angle)) >> 12) + ((32 * rcos(angle)) >> 12);
        angle = (uint32_t)angle + (uint32_t)step;
        int32_t index = claim(list);
        if (index < 0)
            continue;
        OutputListEntry *entry = &list->records[index];
        entry->kind = 5;
        entry->reuse_locked = 1;
        entry->position[0] = position.vx;
        entry->position[1] = position.vy;
        entry->position[2] = position.vz;
        entry->velocity[0] = x * 2;
        entry->velocity[1] = -1;
        entry->velocity[2] = z * 2;
        entry->rotation[0] = -x * 2;
        entry->rotation[1] = 1024;
        entry->rotation[2] = -z * 2;
        for (unsigned axis = 0; axis < 3; ++axis)
            entry->color[axis] = ship_effect_random(random) % 2;
        int32_t life = (ship_effect_random(random) & 15) + 32;
        entry->fade_parameters[0] = 255;
        entry->lifetime = life;
        entry->fade_parameters[1] = (entry->fade_parameters[0] >> 1) / life;
    }
}

void ship_output_glow(ShipOutputList *list, VECTOR position, int32_t mode, uint8_t red,
                      uint8_t green, uint8_t blue, int32_t intensity, int32_t life)
{
    int32_t index = claim(list);
    if (index < 0)
        return;
    OutputListEntry *entry = &list->records[index];
    entry->kind = 6;
    entry->reuse_locked = 1;
    entry->position[0] = position.vx;
    entry->position[1] = position.vy;
    entry->position[2] = position.vz;
    entry->color[0] = red;
    for (unsigned axis = 0; axis < 3; ++axis)
        entry->velocity[axis] = entry->rotation[axis] = 0;
    entry->color[1] = green;
    entry->color[2] = blue;
    entry->fade_parameters[0] = intensity;
    entry->lifetime = life;
    if (life == 0)
        abort();
    entry->fade_parameters[1] = entry->fade_parameters[0] / life;
    entry->fade_parameters[2] = mode;
}

void ship_output_update(ShipOutputList *list, const ShipOutputStep *step)
{
    if (list->section != NULL && step->alternate == 0)
        ship_output_section(list, step->circuit, step->random, step->section_suppressed);
    for (int32_t i = 0; i < list->count; ++i) {
        OutputListEntry *entry = &list->records[i];
        VECTOR zero = {0,0,0,0};
        switch (entry->kind) {
        case 3: {
            int32_t particles = (entry->lifetime >> 4) + 1;
            for (unsigned axis = 0; axis < 3; ++axis) {
                entry->velocity[axis] = (uint16_t)entry->velocity[axis] + (entry->rotation[axis] >> 8);
                entry->position[axis] = (uint32_t)entry->position[axis] + (uint32_t)(int32_t)entry->velocity[axis];
            }
            if (particles != -1) do {
                VECTOR offset;
                offset.vx = (ship_effect_random(step->random) & 63) - 31;
                offset.vy = ship_effect_random(step->random) & 63;
                offset.vz = (ship_effect_random(step->random) & 63) - 31;
                uint8_t red, green, blue;
                if ((ship_effect_random(step->random) & 7) == 1) {
                    red = green = blue = 255;
                } else {
                    const uint8_t *color = colors[0][entry->color[0]];
                    red = color[0];
                    green = color[1] + (ship_effect_random(step->random) & 15);
                    blue = color[2] + (ship_effect_random(step->random) & 15);
                }
                VECTOR position = {entry->position[0],entry->position[1],entry->position[2],0};
                ship_effect_event_spawn(step->events,3,&position,&offset,&zero,
                    red | (uint32_t)green << 8 | (uint32_t)blue << 16,255,4);
            } while ((particles = (uint32_t)particles - 1u) != -1);
            if (entry->lifetime == 1) {
                VECTOR position = {entry->position[0],entry->position[1],entry->position[2],0};
                ship_sound_position_play(step->sound,step->spatial,4,0,position,step->first_camera,8160);
                if (step->second_camera != NULL)
                    ship_sound_position_play(step->sound,step->spatial,4,0,position,step->second_camera,8160);
                ship_output_radial(list,step->random,position,16);
                ship_output_glow(list,position,64,255,255,255,255,16);
                ship_output_glow(list,position,220,128,64,0,255,32);
            }
            break;
        }
        case 5:
        case 7: {
            unsigned kind = entry->kind;
            for (unsigned axis = 0; axis < 3; ++axis) {
                entry->velocity[axis] = (uint16_t)entry->velocity[axis] + (entry->rotation[axis] >> 8);
                entry->position[axis] = (uint32_t)entry->position[axis] + (uint32_t)(int32_t)entry->velocity[axis];
            }
            if (entry->fade_parameters[0] >= entry->fade_parameters[1])
                entry->fade_parameters[0] -= entry->fade_parameters[1];
            else
                entry->lifetime = 0;
            if (kind == 5 && (ship_effect_random(step->random) & 3) != 1)
                break;
            VECTOR offset;
            offset.vx = (ship_effect_random(step->random) & 15) - 8;
            offset.vy = ship_effect_random(step->random) & (kind == 5 ? 31 : 15);
            offset.vz = (ship_effect_random(step->random) & 15) - 8;
            uint8_t red, green, blue;
            if (kind == 7) {
                red = (ship_effect_random(step->random) & 63) - 128;
                green = (ship_effect_random(step->random) & 63) + 96;
                blue = ship_effect_random(step->random) & 63;
            } else if ((ship_effect_random(step->random) & 7) == 1) {
                red = green = blue = 255;
            } else {
                const uint8_t *color = colors[1][entry->color[2]];
                red = color[0];
                green = color[1] + (ship_effect_random(step->random) & 15);
                blue = color[2] + (ship_effect_random(step->random) & 15);
            }
            VECTOR position = {entry->position[0],entry->position[1],entry->position[2],0};
            ship_effect_event_spawn(step->events,kind == 5 ? 3 : 2,&position,&offset,&zero,
                red | (uint32_t)green << 8 | (uint32_t)blue << 16,kind == 5 ? 220 : 409,kind == 5 ? 4 : 5);
            break;
        }
        case 6:
            if (entry->fade_parameters[0] >= entry->fade_parameters[1])
                entry->fade_parameters[0] -= entry->fade_parameters[1];
            else
                entry->lifetime = 0;
            break;
        }
        if (entry->kind != 0 && (entry->lifetime = (uint32_t)entry->lifetime - 1u) <= 0)
            entry->kind = 0;
    }
}
