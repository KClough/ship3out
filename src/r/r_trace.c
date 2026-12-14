/* dev: SHIP3OUT_R_TRACE=FILE writes, for every race scene R reads (each PAL
 * update and each PAL 2X-8X substep), the value each breathing effect shows
 * at that scene's phase. The expressions repeat the presenter's: keep them
 * in step with r_track.vert (pad, glow), r_model.vert (model, fade),
 * r_world.c emit_overlays (overlay), r_track.c r_track_shadows (shadow) and
 * r_world.c emit (camera). Columns:
 *   serial  the PAL scene's number; phase/steps its substep
 *   kind    pad, glow, model, fade, overlay, shadow, shadow_axis, fan,
 *           ribbon (emitted head tint), reflection (broad fan), reflection_glint, camera, aim
 *   view    the scene view; id the track mesh, model owner, ship, or the
 *           overlay's place among this view's ramped overlays
 *   face    the instance's first ramped (model) or fading (fade) face
 *   r,g,b   RGB, or XYZ for camera, aim, fan, reflections or shadow axis
 *   w       fade: the next frame's weight; camera/aim/fan: 1 for live motion;
 *           ribbon: first segment's edge length in world units;
 *           reflection_glint: sampled half-width in source pixels
 *   frame   fade: the current frame's tpage << 16 | clut;
 *           reflections or the ribbon's adjacent ring: R | G << 8 | B << 16
 * Goes with the harness. */
#include "r_trace.h"
#include "r_track.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE *trace;

bool r_trace_open(void)
{
    const char *path = getenv("SHIP3OUT_R_TRACE");
    if (!path || !*path) return false;
    trace = fopen(path, "w");
    if (!trace) {
        fprintf(stderr, "[R] cannot write %s\n", path);
        exit(1);
    }
    fputs("serial,phase,steps,race_clock,kind,view,id,face,r,g,b,w,frame\n", trace);
    return true;
}

void r_trace_close(void)
{
    if (trace) fclose(trace);
    trace = NULL;
}

static void row(const DecodedScene *scene, uint32_t race_clock, const char *kind, unsigned view, uint32_t id,
                unsigned face, const float rgb[3], float w, uint32_t frame)
{
    fprintf(trace, "%u,%u,%u,%u,%s,%u,%u,%u,%.3f,%.3f,%.3f,%.4f,%u\n", scene->field.serial, scene->motion.phase,
            scene->motion.steps, race_clock, kind, view, id, face, rgb[0], rgb[1], rgb[2], w, frame);
}

void r_trace_scene(const DecodedScene *scene, uint32_t race_clock)
{
    if (!trace || !scene->field.serial || (scene->field.head.flags & SCENE_FIELD_UI)) return;
    /* A field without a new scene or substep reads the same scene again. */
    static uint32_t last_serial, last_phase;
    if (scene->field.serial == last_serial && scene->motion.phase == last_phase) return;
    last_serial = scene->field.serial;
    last_phase = scene->motion.phase;
    const float phase = scene->motion.steps > 1 ? (float)scene->motion.phase / scene->motion.steps : 0;
    for (unsigned v = 0; v < scene->view_count; v++) {
        const DecodedView *view = &scene->views[v];
        for (size_t i = view->first; i < view->sky_first; i++) {
            const SceneDraw *draw = &scene->draws[i];
            const unsigned pulse = draw->pad_pulse;
            if (!(pulse & 0xc000u)) continue;
            float rgb[3];
            for (unsigned a = 0; a < 3; a++) rgb[a] = draw->color[0][a];
            if ((pulse & 0x8000u) && phase != 0) {
                static const float lit[2][3] = { {251, 5, 163}, {0, 163, 129} }, gold[3] = {229, 200, 0};
                const float *base = lit[(pulse >> 12) & 1];
                const float t = fabsf(sinf(((float)(pulse & 4095u) + 128 * phase) * (6.2831853f / 4096)));
                for (unsigned a = 0; a < 3; a++) rgb[a] = base[a] + (gold[a] - base[a]) * t;
            }
            if ((pulse & 0xc000u) == SCENE_PULSE_GLOW) {
                /* Pit faces breathe together: follow the first one seen moving. */
                static uint32_t glow_mesh = UINT32_MAX;
                static const float glow[3] = {16, 96, 192};
                bool moving = false;
                for (unsigned a = 0; a < 3; a++) {
                    const float next = (float)(pulse & 255u) * glow[a] / 256;
                    moving |= fabsf(next - rgb[a]) >= 1;
                    rgb[a] += (next - rgb[a]) * phase;
                }
                if (glow_mesh == UINT32_MAX && moving) glow_mesh = draw->mesh;
                if (draw->mesh != glow_mesh) continue;
            }
            row(scene, race_clock, pulse & 0x8000u ? "pad" : "glow", v, draw->mesh, 0, rgb, 0, 0);
        }
        for (size_t at = view->remastered.instances_first; at < view->remastered.instances_end;) {
            const SceneInstance *instance = (const void *)(scene->remastered.instances + at);
            at += instance->head.bytes;
            const SceneModelFace *faces = (const void *)(instance + 1);
            const size_t count = (instance->head.bytes - sizeof *instance) / sizeof *faces;
            bool ramped = false, faded = false;
            for (size_t f = 0; f < count && !(ramped && faded); f++) {
                const SceneModelFace *face = &faces[f];
                if (!ramped && (face->flags & SCENE_DRAW_RAMP)) {
                    ramped = true;
                    float rgb[3];
                    for (unsigned a = 0; a < 3; a++)
                        rgb[a] = face->color[0][a] + (face->next_rgb[a] - face->color[0][a]) * phase;
                    row(scene, race_clock, "model", v, instance->owner, (unsigned)f, rgb, 0, 0);
                }
                if (!faded && (face->flags & SCENE_DRAW_FADE) && face->total) {
                    faded = true;
                    const float none[3] = {0};
                    const float weight = scene->motion.steps > 1 ? (face->done + phase) / face->total : 0;
                    row(scene, race_clock, "fade", v, instance->owner, (unsigned)f, none, weight,
                        (uint32_t)face->tpage << 16 | face->clut);
                }
            }
        }
        uint32_t ramps = 0;
        for (size_t i = view->remastered.overlays_first; i < view->remastered.overlays_end; i++) {
            const ROverlay *record = &scene->remastered.overlays[i];
            if (record->head.type == SCENE_HUD_DIGITS || !(record->draw.flags & SCENE_DRAW_RAMP)) continue;
            const SceneOverlay *src = &record->draw;
            float rgb[3];
            for (unsigned a = 0; a < 3; a++)
                rgb[a] = src->color[0][a] + (src->next_rgb[a] - src->color[0][a]) * phase;
            row(scene, race_clock, "overlay", v, ramps++, 0, rgb, 0, (uint32_t)src->tpage << 16 | src->clut);
        }
        RShadowProjection shadows[SCENE_SHIP_COUNT] = {0};
        r_track_shadows(shadows, &view->view, view, &scene->previous_views[v], &scene->motion, phase);
        for (unsigned ship = 0; ship < SCENE_SHIP_COUNT; ship++) {
            const SceneShadow *shadow = &view->shadows[ship];
            if (shadows[ship].material[2]) {
                const float *u = shadows[ship].uv[0];
                const float axis[3] = {4096 * u[0], 4096 * u[1], 4096 * u[2]};
                row(scene, race_clock, "shadow_axis", v, ship, 0, axis, 0, 0);
            }
            if (!shadow->head.type || !memcmp(shadow->rgb, shadow->next_rgb, sizeof shadow->rgb)) continue;
            float rgb[3];
            for (unsigned a = 0; a < 3; a++) rgb[a] = shadow->rgb[a] + (shadow->next_rgb[a] - shadow->rgb[a]) * phase;
            row(scene, race_clock, "shadow", v, ship, 0, rgb, 0, 0);
        }
        /* Follow one world-space center per exhaust fan layer. */
        for (size_t i = view->effects_first; i < view->effects_end; i++) {
            const DecodedEffect *record = &scene->effects[i];
            const SceneEffect *src = &record->draw;
            if ((src->motion_key & (15u << 28)) != SCENE_EFFECT_KEY_EXHAUST ||
                src->kind != SCENE_EFFECT_FAN)
                continue;
            const unsigned layer = (src->motion_key >> 20) & 255u;
            if (src->motion_key & 0xfffffu) continue; /* one center per fan layer */
            const SceneRacePose *live = scene_live_pose(&scene->motion, layer / SCENE_EXHAUST_LAYERS);
            const int32_t *anchor = src->sprite.anchor;
            float xyz[3];
            for (unsigned a = 0; a < 3; ++a) {
                if (live && (scene->motion.phase || live->pitch_fraction)) {
                    double pos = live->position[a];
                    for (unsigned k = 0; k < 3; ++k)
                        pos += live->rotation[a * 3 + k] * (1.0 / 4096) *
                            ((double)anchor[k] - view->view.position[k] - live->origin[k]);
                    xyz[a] = (float)pos;
                } else {
                    xyz[a] = (float)((int64_t)anchor[a] - view->view.position[a]);
                }
            }
            row(scene, race_clock, "fan", v, layer, 0, xyz, live != NULL, 0);
        }
        const bool stepped = scene->step_phase && scene->step_phase == scene->motion.phase;
        const DecodedEffect *effects = stepped ? scene->step_effects : scene->effects;
        const unsigned id = view->view.view;
        const size_t first = stepped ? scene->step_first[id] : view->effects_first;
        const size_t end = stepped ? scene->step_end[id] : view->effects_end;
        const RRoadSample *road = &scene->remastered.road_samples[scene->remastered.road_sample][id];
        uint32_t ribbons = 0;
        for (size_t i = first; i < end; ++i) {
            const SceneEffect *src = &effects[i].draw;
            const unsigned layer = (src->motion_key >> 20) & 255u;
            if ((stepped || (src->space & SCENE_EFFECT_STEPPED)) &&
                (src->motion_key & (15u << 28)) == SCENE_EFFECT_KEY_EXHAUST &&
                layer % SCENE_EXHAUST_LAYERS == SCENE_EXHAUST_RIBBON) {
                const unsigned ship = layer / SCENE_EXHAUST_LAYERS;
                if (ship >= SCENE_SHIP_COUNT || (ribbons & (1u << ship))) continue;
                ribbons |= 1u << ship;
                /* First face is older, head, older, head. Record actual
                 * submitted vertices, not a reconstruction of the palette. */
                const float rgb[] = {src->color[1][0], src->color[1][1], src->color[1][2]};
                float length2 = 0;
                for (unsigned a = 0; a < 3; ++a) {
                    const float delta = (float)((int64_t)src->xyz[0][a] - src->xyz[1][a]);
                    length2 += delta * delta;
                }
                row(scene, race_clock, "ribbon", v, ship, 0, rgb, sqrtf(length2),
                    src->color[0][0] | (uint32_t)src->color[0][1] << 8 | (uint32_t)src->color[0][2] << 16);
                continue;
            }
            const bool glint = src->kind == SCENE_EFFECT_ROAD_GLINT;
            if (!glint && src->kind != SCENE_EFFECT_ROAD_GLOW) continue;
            const int32_t *p = glint ? src->glint.center : src->road.center;
            const float xyz[] = {(float)p[0], (float)p[1], (float)p[2]};
            const unsigned key = src->motion_key & 0x0fffffffu;
            const uint8_t *rgb = glint ? src->color[0] : src->road.rgb;
            const uint32_t tint = rgb[0] | (uint32_t)rgb[1] << 8 | (uint32_t)rgb[2] << 16;
            row(scene, race_clock, glint ? "reflection_glint" : "reflection",
                v, glint ? key / SCENE_ROAD_GLINTS : src->road.ship,
                glint ? key % SCENE_ROAD_GLINTS : src->road.first[0], xyz,
                glint ? road->glint_pixels[key] : stepped, tint);
        }
        if (!view->view.screen) continue;
        const int32_t *position = view->view.position;
        float aim[3] = {view->view.rotation[6], view->view.rotation[7], view->view.rotation[8]};
        float live = 0;
        for (unsigned p = 0; p < SCENE_RACE_PLAYERS; p++)
            if (scene->motion.player[p].view == v + 1) {
                position = scene->motion.player[p].camera;
                memcpy(aim, scene->motion.player[p].camera_rotation + 6, sizeof aim);
                live = 1;
                break;
            }
        const float xyz[3] = { (float)position[0], (float)position[1], (float)position[2] };
        row(scene, race_clock, "camera", v, v, 0, xyz, live, 0);
        row(scene, race_clock, "aim", v, v, 0, aim, live, 0);
    }
    fflush(trace);
}
