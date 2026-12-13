#ifndef STANDINGS_H
#define STANDINGS_H

#include <psyz/types.h>

/* Championship standings, sorted by points: racer name, points and ship index. */
typedef struct {
    char name[12];
    s32 points;
    s32 ship;
} Standing;

#endif
