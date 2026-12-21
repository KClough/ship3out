#include "psx.h"
#include "game_state.h"
#include "camera_projection.h"
#include "gte_native.h"
#include "ship_abort.h"
#include <string.h>

static MATRIX mixed[15][3];
static RacerResetBlock ring;
static unsigned trail_weight;

unsigned psx_deferred;
bool psx_drawing_motion, psx_endpoint;

static bool nearby(int32_t old, int32_t now)
{
    return (uint32_t)old - (uint32_t)now + 8192 < 16384;
}

static void blend_vector(VECTOR *v, const VECTOR *old, int weight)
{
    if (old->vx != v->vx) v->vx = psx_blend(old->vx, v->vx, weight);
    if (old->vy != v->vy) v->vy = psx_blend(old->vy, v->vy, weight);
    if (old->vz != v->vz) v->vz = psx_blend(old->vz, v->vz, weight);
}


static void draw_shadows(ShipRaceVisual *visual, unsigned weight, unsigned buffer)
{
    const ShipShadowFrame *current = &visual->shadow_frame[visual->fleet_slot];
    if (!current->count) return;
    const ShipShadowFrame *last = &visual->shadow_frame[visual->fleet_slot ^ 1];
    static ShipShadowFrame mixed_shadows;
    if (weight) {
        mixed_shadows.count = current->count;
        mixed_shadows.enabled = current->enabled;
        mixed_shadows.classic_grid = current->classic_grid;
        for (unsigned i = 0; i < current->count; ++i) {
            ShipShadowCaster *out = &mixed_shadows.casters[i];
            *out = current->casters[i];
            for (unsigned k = 0; k < last->count; ++k) {
                const ShipShadowCaster *old = &last->casters[k];
                if (old->id != out->id) continue;
                if (!nearby(old->pos.vx, out->pos.vx) || !nearby(old->pos.vy, out->pos.vy) ||
                    !nearby(old->pos.vz, out->pos.vz)) break;
                blend_vector(&out->pos, &old->pos, weight);
                for (unsigned a = 0; a < 3; ++a) {
                    out->dir[a] = psx_blend(old->dir[a], out->dir[a], weight);
                    out->side[a] = psx_blend(old->side[a], out->side[a], weight);
                }
                break;
            }
        }
        current = &mixed_shadows;
    }
    ship_effect_shadows(&visual->effects, current, &game.race.circuit.circuit, visual->shadows, buffer);
}

/* One insertion per PAL tick: the next older point is this point's
 * previous pose. Never wrap the tail back to the nozzle. */
const RacerResetBlock *psx_sample_trail(const RacerResetBlock *in, bool head_only)
{
    const int weight = trail_weight;
    int i = in->value;
    if (!weight || !in->entries[i].flag) return in;
    RacerResetBlock *out = &ring;
    /* Nozzle consumers use only the head. Ribbon sections use their
     * two axes directly and never read the nozzle direction. */
    if (head_only) {
        out->value = i;
        out->entries[i] = in->entries[i];
    } else {
        *out = *in;
    }
    const int count = game.race.visual->trails.count;
    for (int n = 1; n < count; ++n) {
        RacerResetEntry *v = &out->entries[i];
        if (++i == count) i = 0;
        const RacerResetEntry *old = &in->entries[i];
        if (!v->flag || !old->flag) break;
        if (!nearby(old->center.vx, v->center.vx) || !nearby(old->center.vy, v->center.vy) ||
            !nearby(old->center.vz, v->center.vz)) break;
        blend_vector(&v->center, &old->center, weight);
        if (head_only) blend_vector(&v->direction, &old->direction, weight);
        blend_vector(&v->axis_a, &old->axis_a, weight);
        blend_vector(&v->axis_b, &old->axis_b, weight);
        if (head_only) break;
    }
    return out;
}

static void draw_fleet(ShipGameRenderer *render, ShipRaceVisual *visual, ViewCamera *eye, unsigned weight)
{
    const ShipFleetFrame *f = &visual->fleet[visual->fleet_slot];
    const ShipFleetFrame *last = &visual->fleet[visual->fleet_slot ^ 1];
    ShipModelQueue *queue = &visual->model_queue;
    for (unsigned k = 0; k < f->used; ++k) {
        const unsigned i = f->order[k];
        if (!(psx_deferred & (i == f->player ? PSX_PLAYER : PSX_OPPONENTS))) continue;
        const ShipBodyFrame *p = &f->body[i], *old = &last->body[i];
        for (unsigned part = 1; part <= p->count; ++part) {
            /* PAL queues both brakes before the body. */
            const unsigned j = part == p->count ? 0 : part;
            const ObjectHeader *node = ship_body_model(&game.race.models, p, j);
            const MATRIX *pose = &p->pose[j], *previous_pose = &old->pose[j];
            if (weight && j < old->count && old->kind == p->kind && old->model == p->model &&
                nearby(previous_pose->t[0], pose->t[0]) && nearby(previous_pose->t[1], pose->t[1]) &&
                nearby(previous_pose->t[2], pose->t[2])) {
                MATRIX *m = &mixed[i][j];
                for (unsigned a = 0; a < 3; ++a) {
                    m->t[a] = psx_blend(previous_pose->t[a], pose->t[a], weight);
                    for (unsigned b = 0; b < 3; ++b)
                        m->m[a][b] = psx_blend(previous_pose->m[a][b], pose->m[a][b], weight);
                }
                pose = m;
            }
            if (p->kind == SHIP_LIT_HULL) {
                const VariableRecordList *list = &node->list;
                ViewObject local = {0};
                memcpy(&local, pose, sizeof *pose);
                const ShipHull hull = {.vertices = (const int16_t *)list->table,
                    .sections = (const uint8_t *)list->records, .transform = &local, .light = pose,
                    .vertex_last = list->vertex_count, .section_count = (uint16_t)list->count,
                    .workspace = visual->hull_workspace};
                ship_effect_hull(render->renderer, &hull, eye, (const uint8_t *)&p->tint);
            } else {
                ship_model_queue_push(render, queue, node, 1, p->tint, 0);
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
    const MATRIX *rotation = (const MATRIX *)view->object->rotation;
    const ShipCameraFrame *frame = &visual->published[0];
    SetGeomOffset(frame->geometry[0], frame->geometry[1]);
    ship_world_projection(renderer->gte, rotation->m, frame->lens.aspect, frame->lens.screen, frame->lens.distance);
    draw_fleet(render, visual, view, weight);
    if (psx_deferred & PSX_SHADOWS) draw_shadows(visual, weight, endpoint ? 2 : game.host->frame.index);
    if (psx_deferred & (PSX_TRAILS | PSX_EXHAUST)) {
        trail_weight = weight;
        ship_game_race_view_trails_draw(&game, &visual->trails);
    }
    /* The previous page can become due while we build this one. Service
     * it before the fleet packet walk and before the endpoint splice. */
    psx_service_display();
    ShipModelQueue *queue = &visual->model_queue;
    if (queue->count) {
        /* Supply the sampled parent to the ordinary model renderer. */
        queue->parents[0] = (const TransformObject *)game.race.camera.object;
        ship_gte_compose_transform(renderer->gte, rotation, (const MATRIX *)view->object, &queue->parent_pose[0]);
        ship_game_render_models(render, queue);
    }
    psx_service_display();
    psx_endpoint = psx_drawing_motion = false;
    visual->eye = eye;
    effects->camera = camera;
    effects->renderer = saved;
}
