/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "event_scene.h"
void ship_effect_fountains_register(BackdropState *state, const EventScript *scripts,
                                    int16_t count)
{
    static const char *const names[4] = {"FOUNTAIN_4", "FOUNTAIN_5", "FOUNTAIN_6", "FOUNTAIN_7"};
    for (unsigned i = 0; i < 4; ++i) {
        ObjectHeader *object = ship_event_object_find(scripts, count, names[i]);
        if (object) ship_effect_fountain_register(state, object);
    }
}
