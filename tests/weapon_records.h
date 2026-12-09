/* Frozen component captures preserve the retail layout. Native adapters
 * skip the unused heading tail and never copy the raw retail hook bytes. */
#ifndef TESTS_WEAPON_RECORDS_H
#define TESTS_WEAPON_RECORDS_H
#include "callback.h"
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <libgte.h>
#include "track.h"

typedef struct {
    s16 life;
    s16 height;
    u8 flags;
    u8 unknown_05;
    s16 slot;
    Section *section;
    s32 dir[3];
    u8 dir_pad[4];
    s32 vel[3];
    u8 velocity_pad[4];
    VECTOR pos;
    u8 launch_heading_bytes[0x10];
    s16 angle_x;
    s16 angle_y;
    u8 angle_z_bytes[2];
    s8 target;
    u8 owner;
    u8 type;
    u8 retail_hook_bytes[0xb]; /* Opaque tail in frozen retail captures. */
} Weapon;

_Static_assert(offsetof(Weapon, section) == offsetof(CallbackRecord, section) &&
               offsetof(Weapon, dir) == offsetof(CallbackRecord, dir) &&
               offsetof(Weapon, launch_heading_bytes[12]) - offsetof(Weapon, dir) ==
                   offsetof(CallbackRecord, angle_x) - offsetof(CallbackRecord, dir) &&
               offsetof(Weapon, type) - offsetof(Weapon, angle_x) ==
                   offsetof(CallbackRecord, kind) - offsetof(CallbackRecord, angle_x),
               "weapon record views");
enum {
    WEAPON_RECORD_BODY = offsetof(Weapon, launch_heading_bytes[12]) - offsetof(Weapon, dir),
    WEAPON_RECORD_TAIL = offsetof(Weapon, type) + 1 - offsetof(Weapon, angle_x)
};

static inline bool callback_records_equal(const CallbackRecord *a, const CallbackRecord *b)
{
    return !memcmp(a, b, offsetof(CallbackRecord, kind) + 1) &&
           a->callback == b->callback && a->notify == b->notify;
}

static inline void weapon_records_store(CallbackRecord *records, const Weapon *weapons, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        memcpy(&records[i], &weapons[i], offsetof(Weapon, section));
        records[i].section = weapons[i].section;
        memcpy((uint8_t *)&records[i] + offsetof(CallbackRecord, dir),
               (const uint8_t *)&weapons[i] + offsetof(Weapon, dir), WEAPON_RECORD_BODY);
        memcpy((uint8_t *)&records[i] + offsetof(CallbackRecord, angle_x),
               (const uint8_t *)&weapons[i] + offsetof(Weapon, angle_x), WEAPON_RECORD_TAIL);
        records[i].callback = records[i].notify = NULL;
    }
}

static inline void weapon_records_load(Weapon *weapons, const CallbackRecord *records, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        assert(!records[i].callback && !records[i].notify);
        memcpy(&weapons[i], &records[i], offsetof(Weapon, section));
        weapons[i].section = records[i].section;
        memcpy((uint8_t *)&weapons[i] + offsetof(Weapon, dir),
               (const uint8_t *)&records[i] + offsetof(CallbackRecord, dir), WEAPON_RECORD_BODY);
        memcpy((uint8_t *)&weapons[i] + offsetof(Weapon, angle_x),
               (const uint8_t *)&records[i] + offsetof(CallbackRecord, angle_x), WEAPON_RECORD_TAIL);
    }
}
#endif
