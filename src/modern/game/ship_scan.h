#ifndef SHIP_SCAN_H
#define SHIP_SCAN_H

#include <psyz/types.h>

typedef struct {
    s16 lap_position;
    s16 ship_index;

} ShipListEntry;

/* ShipListEntry seen without its halfword alignment: the list rebuild
 * stores both fields as byte pairs. */
typedef struct __attribute__((packed)) {
    s16 lap_position;
    s16 ship_index;
} ShipListView;

extern ShipListEntry DAT_801985e0[];
extern s16 DAT_801973d0;

#endif
