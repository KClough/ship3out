/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_lifecycle.h"
#include "bios_libc.h"
#include <string.h>

ObjectHeader *ship_event_object_find(const EventScript *scripts, int16_t count,
                                      const char *name)
{
    for (int32_t i = 0; i < count; ++i) {
        ObjectHeader *object = scripts[i].obj;
        if (ship_bios_strncmp(object->list.name, name, strlen(name)) == 0) {
            return object;
        }
    }
    return NULL;
}
