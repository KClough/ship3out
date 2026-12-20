#include "psx.h"
#include "game_state.h"
#include "camera_projection.h"
#include "gte_native.h"
#include "ship_abort.h"
#include <string.h>

/* Keep the selected LOD, articulation and tint; never visit ship updates
 * again for a second presentation. Slots are keyed by ship, not draw order. */
typedef struct {
    const ObjectHeader *node;
    MATRIX pose;
    uint32_t color;
    bool hull;
} Part;

typedef struct {
    Part parts[15][3];
    unsigned order[15], count[15], used;
} Fleet;

static Fleet fleet[2];
static unsigned current;
static MATRIX mixed[15][3];
typedef struct {
    VECTOR pos;
    int32_t dir[3], up_axis[3], lateral_x, lateral_y, lateral_z;
} Axes;
static Axes previous[15];
static Ship sampled[15];
static RacerResetBlock ring;
static unsigned trail_weight;
static bool have_trails;
static int32_t trail_fade;
static uint32_t trail_seed;

unsigned psx_deferred;
bool psx_drawing_motion, psx_endpoint;
const Ship *psx_render_ships;

void psx_begin_motion(void)
{
    current ^= 1;
    fleet[current].used = 0;
    memset(fleet[current].count, 0, sizeof fleet[current].count);
    have_trails = false;
}

void psx_capture_parts(unsigned index, ShipModelQueue *queue, int first)
{
    Fleet *f = &fleet[current];
    const unsigned count = queue->count - first;
    if (count > 3 || f->used >= 15) abort();
    f->order[f->used++] = index;
    f->count[index] = count;
    for (unsigned j = 0; j < count; ++j) {
        const unsigned i = first + j;
        const ObjectHeader *node = queue->nodes[i];
        const MATRIX *local = queue->poses[i] ? queue->poses[i] : (const MATRIX *)node->transform;
        f->parts[index][j] = (Part){node, *local, queue->colors[i], false};
    }
    queue->count = first;
}

void psx_capture_hull(unsigned index, const ObjectHeader *node, const uint8_t *color, bool lit)
{
    Fleet *f = &fleet[current];
    if (f->used >= 15 || (lit && node->list.vertex_count >= 171)) abort();
    f->order[f->used++] = index;
    f->count[index] = 1;
    const uint32_t tint = color[0] | (unsigned)color[1] << 8 | (unsigned)color[2] << 16;
    f->parts[index][0] = (Part){node, *(const MATRIX *)node->transform, tint, lit};
}

void psx_capture_trails(int32_t fade, uint32_t road_seed)
{
    have_trails = true;
    trail_fade = fade;
    trail_seed = road_seed;
}

static int32_t blend(int32_t old, int32_t now, int weight)
{
    return now + (old - now) * weight / 6;
}

static bool nearby(int32_t old, int32_t now)
{
    return (uint32_t)old - (uint32_t)now + 8192 < 16384;
}

static void blend_vector(VECTOR *v, const VECTOR *old, int weight)
{
    v->vx = blend(old->vx, v->vx, weight);
    v->vy = blend(old->vy, v->vy, weight);
    v->vz = blend(old->vz, v->vz, weight);
}

static void sample_axes(unsigned weight)
{
    psx_render_ships = race_ships;
    if (psx_endpoint || (!(psx_deferred & PSX_SHADOWS) && !have_trails)) return;
    if (weight) psx_render_ships = sampled;
    for (unsigned i = 0; i < 15; ++i) {
        if (!(psx_deferred & PSX_SHADOWS) && i != (unsigned)race_active_racer->ship_index) continue;
        const Ship *now = &race_ships[i];
        Axes *old = &previous[i];
        Ship *out = &sampled[i];
        if (weight) {
            out->cls = now->cls;
            out->flags = now->flags;
            out->flags_ec = now->flags_ec;
            out->section = now->section;
            out->view_mask = now->view_mask;
            out->pos = now->pos;
            if (nearby(old->pos.vx, now->pos.vx) && nearby(old->pos.vy, now->pos.vy) && nearby(old->pos.vz, now->pos.vz)) {
                blend_vector(&out->pos, &old->pos, weight);
                for (unsigned j = 0; j < 3; ++j) {
                    out->dir[j] = blend(old->dir[j], now->dir[j], weight);
                    out->up_axis[j] = blend(old->up_axis[j], now->up_axis[j], weight);
                }
                out->lateral_x = blend(old->lateral_x, now->lateral_x, weight);
                out->lateral_y = blend(old->lateral_y, now->lateral_y, weight);
                out->lateral_z = blend(old->lateral_z, now->lateral_z, weight);
            } else {
                memcpy(out->dir, now->dir, sizeof out->dir);
                memcpy(out->up_axis, now->up_axis, sizeof out->up_axis);
                out->lateral_x = now->lateral_x;
                out->lateral_y = now->lateral_y;
                out->lateral_z = now->lateral_z;
            }
        }
        old->pos = now->pos;
        memcpy(old->dir, now->dir, sizeof old->dir);
        memcpy(old->up_axis, now->up_axis, sizeof old->up_axis);
        old->lateral_x = now->lateral_x;
        old->lateral_y = now->lateral_y;
        old->lateral_z = now->lateral_z;
    }
}

/* One insertion per PAL tick: the next older point is this point's
 * previous pose. Never wrap the tail back to the nozzle. */
const RacerResetBlock *psx_sample_trail(const RacerResetBlock *in, bool head_only)
{
    const int weight = trail_weight;
    int i = in->value;
    if (!weight || !in->entries[i].flag) return in;
    RacerResetBlock *out = &ring;
    *out = *in;
    for (int n = 1; n < game.race.trail_count; ++n) {
        RacerResetEntry *v = &out->entries[i];
        if (++i == game.race.trail_count) i = 0;
        const RacerResetEntry *old = &in->entries[i];
        if (!v->flag || !old->flag) break;
        if (!nearby(old->center.vx, v->center.vx) || !nearby(old->center.vy, v->center.vy) ||
            !nearby(old->center.vz, v->center.vz)) break;
        blend_vector(&v->center, &old->center, weight);
        if (head_only) break;
        blend_vector(&v->axis_a, &old->axis_a, weight);
        blend_vector(&v->axis_b, &old->axis_b, weight);
    }
    return out;
}

static void draw_fleet(ShipGameRenderer *render, ShipRaceVisual *visual, ViewCamera *eye, unsigned weight)
{
    const Fleet *f = &fleet[current], *last = &fleet[current ^ 1];
    ShipModelQueue *queue = &visual->model_queue;
    for (unsigned k = 0; k < f->used; ++k) {
        const unsigned i = f->order[k];
        for (unsigned j = 0; j < f->count[i]; ++j) {
            const Part *p = &f->parts[i][j], *old = &last->parts[i][j];
            const MATRIX *pose = &p->pose;
            if (weight && j < last->count[i] && old->node == p->node &&
                nearby(old->pose.t[0], pose->t[0]) && nearby(old->pose.t[1], pose->t[1]) &&
                nearby(old->pose.t[2], pose->t[2])) {
                MATRIX *m = &mixed[i][j];
                for (unsigned a = 0; a < 3; ++a) {
                    m->t[a] = blend(old->pose.t[a], pose->t[a], weight);
                    for (unsigned b = 0; b < 3; ++b)
                        m->m[a][b] = blend(old->pose.m[a][b], pose->m[a][b], weight);
                }
                pose = m;
            }
            if (p->hull) {
                const VariableRecordList *list = &p->node->list;
                ViewObject local = {0};
                memcpy(&local, pose, sizeof *pose);
                const ShipHull hull = {.vertices = (const int16_t *)list->table,
                    .sections = (const uint8_t *)list->records, .transform = &local, .light = pose,
                    .vertex_last = list->vertex_count, .section_count = (uint16_t)list->count,
                    .workspace = visual->hull_workspace};
                ship_effect_hull(render->renderer, &hull, eye, (const uint8_t *)&p->color);
            } else {
                ship_model_queue_push(render, queue, p->node, 1, p->color, 0);
                queue->poses[queue->count - 1] = pose;
            }
        }
    }
}

void psx_draw_motion(ViewCamera *view, unsigned weight, bool endpoint)
{
    ShipRaceVisual *visual = game.race.visual;
    ShipGameRenderer *render = &game.host->game_renderer;
    ShipRenderer *renderer = render->renderer;
    ShipEffects *effects = &visual->effects;
    ViewCamera *eye = visual->eye, *camera = effects->camera;
    ShipRenderer *saved = effects->renderer;
    visual->eye = effects->camera = view;
    effects->renderer = renderer;
    psx_endpoint = endpoint;
    psx_drawing_motion = true;
    sample_axes(weight);
    const MATRIX *rotation = (const MATRIX *)view->object->rotation;
    SetGeomOffset(race_active_racer->geom_offset_x, race_active_racer->geom_offset_y);
    ship_world_projection(renderer->gte, rotation->m, render->aspect, render->screen, render->distance);
    draw_fleet(render, visual, view, weight);
    if (psx_deferred & PSX_SHADOWS) ship_game_race_view_shadows(&game);
    if (have_trails) {
        trail_weight = weight;
        ship_game_race_view_trails_draw(&game, trail_fade, trail_seed);
    }
    ShipModelQueue *queue = &visual->model_queue;
    if (queue->count) {
        /* Supply the sampled parent to the ordinary model renderer. */
        queue->parents[0] = (const TransformObject *)game.race.camera.object;
        ship_gte_compose_transform(renderer->gte, rotation, (const MATRIX *)view->object, &queue->parent_pose[0]);
        ship_game_render_models(render, queue);
    }
    psx_endpoint = psx_drawing_motion = false;
    visual->eye = eye;
    effects->camera = camera;
    effects->renderer = saved;
}
