#ifndef SHIP_HOST_AUDIO_H
#define SHIP_HOST_AUDIO_H

#include "machine.h"

int host_start_media(void);
void play(Machine *m, int src, const int16_t *pcm, uint32_t frames, Route route, bool display_sync, bool music);
void clear_sound(Machine *machines, int count);

#endif
