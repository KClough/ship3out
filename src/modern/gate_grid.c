/* Derived from ag3-decomp; game-code notice: src/modern/UPSTREAM_NOTICE. */
#include "ship_geometry.h"

static int32_t add(int32_t a, int32_t b) { return (int32_t)((uint32_t)a + (uint32_t)b); }

void ship_gate_grid(Position *position, const Circuit *circuit, const TrackFace *face)
{
    const TrackPoint *near = &circuit->points[face->point[2]], *far = &circuit->points[face->point[1]];
    const int32_t normal[3] = {face->normal.vx, face->normal.vy, face->normal.vz};
    const int32_t start[3] = {near->vx, near->vy, near->vz}, end[3] = {far->vx, far->vy, far->vz};
    const int32_t scales[3] = {position->scale, position->scale >> 1, 0};
    for (unsigned axis = 0; axis < 3; ++axis) {
        const int32_t middle = add(start[axis], (int32_t)((uint32_t)end[axis] - (uint32_t)start[axis]) >> 1);
        const int32_t columns[3] = {start[axis], middle, end[axis]};
        for (unsigned row = 0; row < 3; ++row) {
            const int32_t lift = (int32_t)((uint32_t)normal[axis] * (uint32_t)scales[row]) >> 12;
            for (unsigned column = 0; column < 3; ++column) {
                int32_t *cell = axis == 0 ? &position->grid[row * 3 + column].vx
                              : axis == 1 ? &position->grid[row * 3 + column].vy
                                          : &position->grid[row * 3 + column].vz;
                *cell = add(columns[column], lift);
            }
        }
    }
    for (unsigned i = 0; i < 9; ++i) {
        const VECTOR *cell = &position->grid[i];
        int16_t *narrow = position->grid_short[i];
        if (i & 1) {
            narrow[1] = (int16_t)cell->vx;
            narrow[2] = (int16_t)cell->vy;
            narrow[0] = (int16_t)cell->vz;
        } else {
            narrow[0] = (int16_t)cell->vx;
            narrow[1] = (int16_t)cell->vy;
            narrow[2] = (int16_t)cell->vz;
        }
    }
    /* Retail's fifth pass narrows a tenth "grid" entry that is grid_short's
     * own first bytes, rotated like every odd entry: its vz halfword lands
     * on grid_spill and its vx/vy halfwords on target.vx. */
    position->grid_spill = position->grid_short[1][1];
    position->target.vx = (int32_t)((uint32_t)(uint16_t)position->grid_short[0][0] |
                                    (uint32_t)(uint16_t)position->grid_short[0][2] << 16);
}
