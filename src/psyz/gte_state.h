#ifndef SHIP_PSYZ_GTE_STATE_H
#define SHIP_PSYZ_GTE_STATE_H
#include "wipe/gte.h"

/* Bind the machine-owned GTE before mixing SDK and explicit game operations.
 * No register copy, reset or allocation. The previous owner is returned for
 * nested scopes; every bound object must outlive the scope. Single machine
 * thread, like the SDK's kernel/GPU state. Standalone SDK calls initially use
 * a zero-initialized SDK-owned GTE. NULL is not a substitute for an owner. */
Gte *ship_psyz_gte_bind(Gte *state);
#endif
