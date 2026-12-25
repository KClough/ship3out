#ifndef SHIP_PSYZ_MEMORY_H
#define SHIP_PSYZ_MEMORY_H
#include <stdbool.h>
#include <stddef.h>

typedef bool (*ShipPsyzVisit)(void *ctx, void *data, size_t bytes);

bool ship_psyz_kernel_memory(ShipPsyzVisit visit, void *ctx);
bool ship_psyz_pad_memory(ShipPsyzVisit visit, void *ctx);
bool ship_psyz_gte_memory(ShipPsyzVisit visit, void *ctx);
bool ship_psyz_display_memory(ShipPsyzVisit visit, void *ctx);
bool ship_psyz_queue_memory(ShipPsyzVisit visit, void *ctx);
bool ship_psyz_gp0_memory(ShipPsyzVisit visit, void *ctx);
bool ship_gpu_memory(ShipPsyzVisit visit, void *ctx);
bool ship_psyz_mix_memory(ShipPsyzVisit visit, void *ctx);
bool ship_psyz_voice_memory(ShipPsyzVisit visit, void *ctx);
bool ship_spu_memory(ShipPsyzVisit visit, void *ctx);

/* Only the worker links every device. The machine is suspended between race
 * updates; game arenas, callback code and controller bindings stay installed.
 * Regenerate the host scanout from restored VRAM before presenting. */
static inline bool ship_psyz_memory(ShipPsyzVisit visit, void *ctx)
{
    return ship_psyz_kernel_memory(visit, ctx) && ship_psyz_pad_memory(visit, ctx) &&
           ship_psyz_gte_memory(visit, ctx) && ship_psyz_display_memory(visit, ctx) &&
           ship_psyz_queue_memory(visit, ctx) && ship_psyz_gp0_memory(visit, ctx) &&
           ship_gpu_memory(visit, ctx) && ship_psyz_mix_memory(visit, ctx) &&
           ship_psyz_voice_memory(visit, ctx) && ship_spu_memory(visit, ctx);
}
#endif
