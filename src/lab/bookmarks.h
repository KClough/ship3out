#ifndef SHIP_LAB_BOOKMARKS_H
#define SHIP_LAB_BOOKMARKS_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t words[32];
    unsigned count;
    bool editing;
    char note[96], message[128];
    uint64_t until;
    uint64_t extend_at;
} Bookmarks;

#endif
