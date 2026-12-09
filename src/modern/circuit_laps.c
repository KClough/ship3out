/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "circuit_resources.h"
#include "asset.h"
#include "ship_abort.h"
#include <string.h>
void ship_circuit_laps(ShipCircuitResources *resources,LapSlot *slots,size_t capacity,s32 count,u16 origin_route)
{
    s32 keep_going = 1;
    u16 *buffer;
    s16 *out;
    Section *section;
    s32 position;
    s32 i;
    s32 origin;
    Circuit *circuit=&resources->circuit;
    if(count<0||count>circuit->section_count||(size_t)count>capacity)abort();
    for(s32 n=0;n<circuit->section_count;++n)if(circuit->sections[n].route<0||(size_t)circuit->sections[n].route>=capacity)abort();



    buffer = ship_heap_alloc_front(ship_temp_heap, 2048);
    if (buffer == NULL) {
        abort();
    }
    section = circuit->sections;

    out = (s16 *)buffer;
    position = 0;
    do {
        slots[section->route].pos = position;
        slots[section->route].x = 0;
        slots[section->route].y = 0;
        slots[section->route].z = 0;
        if(out >= (s16 *)buffer+1023)abort();
        *out++ = section->route;
        if (section->branch != NULL && (section->branch->flags & 8)) {
            Section *fork_section;
            s32 branch_count;
            s32 main_count;
            s32 main_pos;
            s32 branch_pos;
            s32 branch_step;
            s32 main_step;
            s32 span;
            s32 follow;

            fork_section = section;
            branch_count = 0;
            section = section->branch;
            main_pos = position << 8;
            branch_pos = main_pos;
            follow = 1;
            do {
                section = section->next;
                branch_count++;
                if (section->branch != NULL) {
                    follow = 0;
                }
            } while (follow != 0);
            follow = 1;
            main_count = 1;
            section = fork_section->next;
            section = section->next;
            do {
                section = section->next;
                main_count++;
                if (section->branch != NULL) {
                    follow = 0;
                }
            } while (follow != 0);
            main_count += 2;
            if (main_count >= branch_count) {
                span = branch_count;
                branch_step = 1024;
                main_step = (branch_count << 10) / main_count;
            } else {
                span = main_count;
                branch_step = (main_count << 10) / branch_count;
                main_step = 1024;
            }
            section = fork_section->branch;
            for (i = 0; i < branch_count; i++) {
                slots[section->route].pos = branch_pos >> 8;
                slots[section->route].x = 0;
                slots[section->route].y = 0;
                slots[section->route].z = 0;
                section = section->next;
                branch_pos += branch_step;
            }
            section = fork_section;
            for (i = 0; i < main_count; i++) {
                slots[section->route].pos = main_pos >> 8;
                slots[section->route].x = 0;
                slots[section->route].y = 0;
                slots[section->route].z = 0;
                main_pos += main_step;
                if(out >= (s16 *)buffer+1023)abort();
        *out++ = section->route;
                section = section->next;
            }
            position += span * 4;
            slots[section->route].pos = position;
            slots[section->route].x = 0;
            slots[section->route].y = 0;
            slots[section->route].z = 0;
            if(out >= (s16 *)buffer+1023)abort();
        *out++ = section->route;
            if (section == circuit->sections) {
                keep_going = 0;
            }
        }
        section = section->next;
        position += 4;
        if (section == circuit->sections) {
            keep_going = 0;
        }
    } while (keep_going != 0);
    *out = -1;
    section = circuit->sections;
    resources->lap_length = position;
    for (i = 0; i < count; i++, section++) {
        TrackFace *face = &circuit->faces[section->face];
        if (!(face->flags & 1)) {
            do {
                face++;
            } while (!(face->flags & 1));
        }
        slots[section->route].x = circuit->points[face->point[0]].vx;
        slots[section->route].y = circuit->points[face->point[0]].vy;
        slots[section->route].z = circuit->points[face->point[0]].vz;
    }
    origin = (s16)(origin_route * 4);
    resources->origin_route = 9999;
    for (i = 0; i < count; i++) {
        s16 pos = slots[i].pos - origin;
        if (pos >= resources->lap_length) {
            pos -= resources->lap_length;
        }
        if (pos < 0) {
            pos += resources->lap_length;
        }
        slots[i].pos = pos;
        if (pos == 0) {
            resources->origin_route = i;
        }
    }
    ship_heap_free(ship_temp_heap, (uintptr_t)buffer);
}
