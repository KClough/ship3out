/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#ifndef SHIP_MODERN_RESIDENT_BASICS_H
#define SHIP_MODERN_RESIDENT_BASICS_H
#include "circuit_config.h"
#include <stdint.h>

/* The entry addresses here are independent resident C conversions. Their
 * owners are native pointers/scalars; no guest memory map is needed by M. */
void ship_circuit_config_clear(CircuitConfig *config); /* 800f4c34 */
void ship_challenge_characters(const uint8_t *lookup, const uint8_t src[9],
                               uint8_t dst[9]);       /* 80102884 */
uint32_t ship_recording_legacy_result(void);           /* 80104994 */
int32_t ship_recording_secondary_result(void);         /* 801049a4 */
char *ship_team_name(char *const *mixed, char *const *upper,
                     int32_t index, int32_t uppercase); /* 80117b40 */
char *ship_artist_name(char *const *mixed, char *const *upper,
                       int32_t index, int32_t uppercase); /* 80117b7c */
void ship_controller_clear_deferred(int32_t *state);    /* 8011ff04 */
int32_t ship_claim_once(uint32_t *state);               /* 8012c1a4 */
#endif
