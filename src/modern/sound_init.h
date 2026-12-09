/* Native game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_SOUND_INIT_H
#define SHIP_MODERN_SOUND_INIT_H
#include "sound_state.h"

/* 80120c44. allocation_records is caller-owned, naturally aligned storage for
 * 129 SDK SPU_MALLOC records (128 usable plus terminal), retained until the
 * next SDK allocator initialization. Original unreset game fields survive.
 * Approved M correction in this and common_volume: mask remains zero,
 * master modes are DIRECT, external volume/reverb/mix explicit inputs. */
void ship_sound_initialize(ShipSoundState *sound, uint8_t mode, void *allocation_records);
/* SpuCommonAttr ext fields. Retail never writes them, so the SDK commits
 * stack residue; M passes zero. Nonzero reverb/mix enable those inputs. */
typedef struct { int16_t left, right; int32_t reverb, mix; } ShipSoundExternal;
/* 801220ac: store low-byte master/CD levels, update real common attributes
 * and CdMix. Only mode exactly 1 selects the half-level mono matrix. */
void ship_sound_common_volume(ShipSoundState *sound, int32_t left, int32_t right,
                              int32_t level, int32_t scale, ShipSoundExternal external);
/* 80122378: enabled-only output-mode update followed by full-scale commit. */
void ship_sound_output_mode(ShipSoundState *sound, uint8_t mode, ShipSoundExternal external);
/* 80122518, 80122548, 80122650: real commits, including while disabled. */
void ship_sound_master_volume(ShipSoundState *sound, uint8_t left, uint8_t right);
void ship_sound_cd_volume(ShipSoundState *sound, uint8_t level);
void ship_sound_scale(ShipSoundState *sound, uint8_t scale);
#endif
