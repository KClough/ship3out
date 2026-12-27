#ifndef SHIP_HOST_RECEIVE_H
#define SHIP_HOST_RECEIVE_H

#include "machine.h"
#include "../osd.h"
#include "../scene/scene.h"

const uint8_t *native_picture(const Machine *m);
bool verification_hash(Machine *m);
bool frozen_picture(Machine *m, const DecodedScene *source, uint32_t distance, DecodedScene **out);
bool scene_matches(const DecodedScene *scene, const LinkFrame *frame, bool remastered);
bool receive(Machine *m, Route route, const Demo *playback, bool display_sync, bool music, Osd *profile);

#endif
