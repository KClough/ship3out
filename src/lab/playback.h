#ifndef SHIP_LAB_PLAYBACK_H
#define SHIP_LAB_PLAYBACK_H

#include "../host/turn.h"

bool lab_playback_controls(Host *host, HostTurn *turn);
void lab_limit_rewind(HostPlayback *player, PlaybackTurn *replay);
bool lab_verify_playback(HostPlayback *player, const Machine *ref, bool headless);
bool lab_next_verification(Lab *lab, uint32_t word);

#endif
