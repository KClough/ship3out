#ifndef SHIP_E_CARD_H
#define SHIP_E_CARD_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool inserted[2];
    char work[1200];
} ECardMount;

const char *e_card_mount(ECardMount *mount, const char *directory, bool snapshot);
bool e_card_commit(ECardMount *mount, const char *directory);
void e_card_unmount(ECardMount *mount);

#endif
