/* Retail 800e54dc, 801364ac, 801373f4, 8013782c, 80137a0c.
 * Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "sound_engine.h"
#include "object_header.h"

void ship_sound_sources_register(ShipSoundSpatial *spatial, ShipSoundGeometry *geometry,
                                 const ScriptValue *records, int16_t count,
                                 const uint8_t *configuration)
{
    for (int32_t i = 0; i < count; ++i) {
        const ObjectHeader *object = records[i].script->obj;
        const TransformObject *transform = object->transform;
        unsigned row = (unsigned)i+12;
        geometry->positions[row].vx = transform->local_tx;
        geometry->positions[row].vy = transform->local_ty;
        spatial->source[row].sample = records[i].value+47;
        geometry->positions[row].vz = transform->local_tz;
        if (configuration[5] == 8) {
            if (i < 6 || i == 8) spatial->source[row].sample = -1;
        } else spatial->source[row].gain = 8192;
    }
}

void ship_sound_engine_start(ShipSoundState *sound, ShipSoundSpatial *spatial,
                             ShipSoundGeometry *geometry, ShipSoundEngine *engine)
{
    if (engine->active != 0) return;
    engine->active = 1;
    ship_sound_voices_reset(sound);
    for (unsigned column = 0; column < 2; ++column) {
        for (unsigned row = 0; row < 4; ++row) {
            spatial->slot[row][column] = ship_sound_play_protected(sound,
                (unsigned)spatial->samples[row == 1 ? 15 : 3], 0, 15, 15,
                row == 3 ? 256 : 255, row == 0 ? 8 : 0, (ShipSoundPhase){0,0});
        }
    }
    ship_sound_spatial_reset(spatial);
    for (unsigned column = 0; column < 2; ++column) {
        ShipSoundTracking *tracking = &geometry->tracking[column];
        tracking->changed = 1;
        tracking->camera_mode = 0;
        tracking->previous_handler = 0;
        for (unsigned axis = 0; axis < 3; ++axis) tracking->previous_position[axis] = 0;
    }
}

void ship_sound_engine_update(ShipSoundState *sound, ShipSoundSpatial *spatial,
                              ShipSoundGeometry *geometry, ShipSoundEngine *engine,
                              const Ship *ship, const Section *camera_section,
                              ShipCountdown countdown, ShipSoundPhase phase)
{
    unsigned column = ship->ship_index != geometry->racers[geometry->selected[0]].ship_index;
    if (engine->pulse[column] > 0) engine->pulse[column] -= 10;
    phase.right = ship_sound_spatial_update(sound,spatial,4,column,192,15,15,
                                           engine->pulse[column],countdown,phase.right);
    if (ship->flags_ec & 0x8000u) {
        phase = ship_sound_spatial_volume(sound,spatial,(int16_t)spatial->slot[0][column],1,0,column,phase);
        ship_sound_spatial_volume(sound,spatial,(int16_t)spatial->slot[1][column],1,1,column,phase);
        return;
    }
    if ((camera_section->flags & 1u) && engine->reverb_blocked == 0) {
        if (engine->reverb_gate == 1) {
            engine->reverb_level = (int32_t)((uint32_t)engine->reverb_level+10u);
            if (engine->reverb_level > 100) engine->reverb_level = 100;
        } else {
            engine->reverb_level = (int32_t)((uint32_t)engine->reverb_level-10u);
            if (engine->reverb_level < 0) engine->reverb_level = 0;
        }
        ship_sound_reverb_depth(&sound->reverb,(uint8_t)engine->reverb_level);
    } else {
        engine->reverb_level = (int32_t)((uint32_t)engine->reverb_level-10u);
        if (engine->reverb_level < 0) engine->reverb_level = 0;
        ship_sound_reverb_depth(&sound->reverb,(uint8_t)engine->reverb_level);
        engine->reverb_gate = 1;
    }
    int32_t speed = (int32_t)((uint32_t)ship->speed + ((uint32_t)(int32_t)ship->thrust_scalar << 6));
    int16_t level = (int16_t)((int32_t)((uint32_t)speed << 12) >> 23);
    if (level > 128) level = 128;
    int32_t pitch = speed >> 9;
    uint32_t voice = (uint32_t)spatial->slot[0][column];
    if (ship->flags & 4u) {
        ship_sound_pan(sound,voice,15,phase);
        phase = ship_sound_pan_second(sound,voice,15,phase);
        level += 64;
        if (level > 230) level = 230;
        level -= level >> 2;
        ship_sound_pitch(sound,(uint32_t)(int32_t)(int16_t)voice,pitch+127);
        phase.left = (int32_t)0x801d0000u;
        phase = ship_sound_spatial_volume(sound,spatial,(int16_t)voice,level,0,column,phase);
    } else {
        phase = ship_sound_pan_second(sound,voice,22,phase);
        phase.right = ship_sound_ship_update(sound,spatial,geometry,column,ship->ship_index,
                                             (int32_t)voice,0,8192,phase.right);
    }
    level = (ship->left_airbrake + ship->right_airbrake) >> 2;
    if (level > 128) level = 128;
    int32_t scale = ship->speed >> 8;
    if (scale > 128) scale = 128;
    level = (level*scale) >> 7;
    level += scale;
    if (level > 230) level = 230;
    phase = ship_sound_spatial_volume(sound,spatial,(int16_t)spatial->slot[1][column],
                                      level-(level >> 2),1,column,phase);
    level = ship->left_airbrake >> 4;
    if (!(ship->flags & 4u)) level >>= 1;
    if (level > 15) level = 15;
    int32_t balance = 15-level;
    level = ship->right_airbrake >> 4;
    if (!(ship->flags & 4u)) level >>= 2;
    if (level > 15) level = 15;
    balance += level;
    ship_sound_pan(sound,(uint32_t)spatial->slot[1][column],(uint8_t)balance,phase);
    if (geometry->tracking[column].changed == 0)
        ship_sound_listener_update(sound,spatial,geometry,column,countdown,(int32_t)column,phase.right);
}

void ship_sound_engine_auxiliary(ShipSoundState *sound, ShipSoundSpatial *spatial,
                                 ShipSoundGeometry *geometry, unsigned column,
                                 int32_t first_ship, int32_t second_ship,
                                 uint8_t countdown_second, ShipSoundPhase phase)
{
    if (countdown_second == 1) return;
    const int32_t ships[] = {first_ship,second_ship};
    for (unsigned i = 0; i < 2; ++i) {
        unsigned row = i+2;
        int32_t voice = spatial->slot[row][column];
        if (ships[i] >= 0)
            phase.right = ship_sound_ship_update(sound,spatial,geometry,column,
                (unsigned)ships[i],voice,row,8192,phase.right);
        else phase = ship_sound_volume(sound,(uint32_t)(int32_t)(int16_t)voice,0,phase);
    }
}

void ship_sound_scene_mute(ShipSoundState *sound, ShipSoundSpatial *spatial,
                           ShipSoundPhase phase)
{
    for (unsigned column = 0; column < 2; ++column)
        for (unsigned row = 0; row < 4; ++row)
            phase = ship_sound_volume(sound,(uint32_t)(int32_t)(int16_t)spatial->slot[row][column],0,phase);
    for (unsigned row = 4; row < 32; ++row)
        for (unsigned column = 0; column < 2; ++column)
            ship_sound_spatial_update(sound,spatial,row,column,255,15,15,-1,0,phase.right);
}

void ship_sound_engine_stop(ShipSoundState *sound, ShipSoundSpatial *spatial,
                            ShipSoundEngine *engine, uint32_t incoming_mask)
{
    if (engine->active == 0) return;
    engine->active = 0;
    for (unsigned column = 0; column < 2; ++column)
        for (unsigned row = 0; row < 4; ++row)
            incoming_mask = ship_sound_stop(sound,(uint32_t)spatial->slot[row][column],incoming_mask);
    for (unsigned row = 4; row < 32; ++row)
        for (unsigned column = 0; column < 2; ++column)
            ship_sound_spatial_update(sound,spatial,row,column,255,15,15,-1,0,0);
}
