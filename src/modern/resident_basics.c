/* Game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "resident_basics.h"

void ship_circuit_config_clear(CircuitConfig *config)
{
    config->route_camera_gate = 0;
}

void ship_challenge_characters(const uint8_t *lookup, const uint8_t src[9],
                               uint8_t dst[9])
{
    /* Deliberately read and write in retail order, including aliases. */
    for (unsigned i=0;i<9;++i)
        dst[i]=lookup[src[i]];
    dst[8]=0;
}

/* These two retail entry points return zero; 80104994 allocates but never
 * writes its 260-byte unused original stack local. */
uint32_t ship_recording_legacy_result(void) { return 0; }
int32_t ship_recording_secondary_result(void) { return 0; }

char *ship_team_name(char *const *mixed, char *const *upper,
                     int32_t index, int32_t uppercase)
{
    return uppercase ? upper[index] : mixed[index];
}
char *ship_artist_name(char *const *mixed, char *const *upper,
                       int32_t index, int32_t uppercase)
{
    return uppercase ? upper[index] : mixed[index];
}
void ship_controller_clear_deferred(int32_t *state) { *state=0; }
int32_t ship_claim_once(uint32_t *state)
{
    if (!*state) return 0;
    *state=0;
    return 1;
}
