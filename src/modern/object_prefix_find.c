/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_scene.h"
#include "bios_libc.h"
#include <string.h>
ObjectHeader *ship_object_prefix_find(ObjectHeader *head, const char *query)
{
    for (ObjectHeader *object = head; object; object = object->next)
        if (ship_bios_strncmp(object->list.name, query, strlen(query)) == 0)
            return object;
    return NULL;
}
