/* Decode the game stream once for Classic or Remastered presentation. */
#include "scene.h"
#include "wipe/link.h"
#include "wipe/model_record.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void *reserve(void *array, size_t *capacity, size_t want, size_t stride)
{
    if (want <= *capacity) return array;
    size_t cap = *capacity ? *capacity : 64;
    while (cap < want) cap *= 2;
    void *out = realloc(array, cap * stride);
    if (out) *capacity = cap;
    return out;
}

static bool read_contact(RemasteredSceneData *r, RemasteredViewData *pal, unsigned view, const uint8_t *src)
{
    SceneContact contact;
    memcpy(&contact, src, sizeof contact);
    RStepContacts *list;
    if ((contact.key & 0xf8000000u) == (SCENE_EFFECT_KEY_PARTICLE | SCENE_EFFECT_PRIVATE)) {
        list = &r->private_floors[!pal][view];
    } else if (pal) {
        if (pal->contact_count < R_KEYED_CONTACTS) pal->contacts[pal->contact_count++] = contact;
        return true;
    } else {
        list = &r->step_contacts[view];
        if (list->count == R_KEYED_CONTACTS) return true;
    }
    SceneContact *planes = reserve(list->planes, &list->cap, list->count + 1, sizeof *planes);
    if (!planes) return false;
    list->planes = planes;
    planes[list->count++] = contact;
    return true;
}

static bool read_classic_run(ClassicSceneData *classic, ClassicPackets *s, SceneHeader h, const uint8_t *src)
{
    const unsigned bucket=h.flags&2047, stage=h.flags>>11;
    if (bucket>=SCENE_CLASSIC_BUCKETS || stage>SCENE_CLASSIC_POOL || h.bytes<=sizeof h) return false;
    const size_t first=s->packet_bytes;
    size_t last=first;
    for (size_t at=sizeof h; at<h.bytes;) {
        uint32_t descriptor;
        memcpy(&descriptor,src+at,4);
        at+=4;
        const unsigned count=descriptor&255, kind=(descriptor>>8)&63;
        const unsigned extra=(descriptor>>14)&3, index=descriptor>>16;
        if (!count || count>(h.bytes-at)/4) return false;
        if (descriptor>255) {
            if (!kind || kind>SCENE_PATCH_DIGIT || stage==SCENE_CLASSIC_POOL) return false;
            if (kind==SCENE_PATCH_INDICATOR ? count!=4 && count!=5 : count!=9) return false;
            if (extra && (kind!=SCENE_PATCH_DIGIT || extra>2 || (index&7))) return false;
            ClassicPatch *p=reserve(classic->patches,&classic->patch_cap,classic->patch_count+1+extra,sizeof *p);
            if (!p) return false;
            classic->patches=p;
        }
        const size_t n=count*4, align=sizeof(uintptr_t);
        const size_t bytes=sizeof(ClassicTag)+((n+align-1)&~(align-1));
        uint8_t *buf=reserve(s->packets,&s->packet_cap,s->packet_bytes+bytes*(1+extra),1);
        if (!buf) return false;
        s->packets=buf;
        for (unsigned i=0;i<=extra;++i) {
            last=s->packet_bytes;
            ClassicTag *tag=(void *)(buf+last);
            s->packet_bytes+=bytes;
            *tag=(ClassicTag){s->packet_bytes,count};
            memcpy(tag+1,src+at,n);
            if (kind) {
                ClassicPatch *p=classic->patches+classic->patch_count++;
                *p=(ClassicPatch){.offset=last+sizeof *tag,.kind=kind,.words=count,
                    .index=index+(i ? SCENE_HUD_DIGIT_LIMIT-extra+i-1 : 0)};
                memcpy(p->original,src+at,n);
            }
        }
        at+=n;
    }
    ClassicRun *runs=reserve(s->runs,&s->run_cap,s->run_count+1,sizeof *runs);
    if (!runs) return false;
    s->runs=runs;
    runs[s->run_count++]=(ClassicRun){first,last,classic->instance_bytes,bucket,stage};
    return true;
}

/* Build native links only after the packet arena has stopped growing. */
static void link_packets(ClassicPackets *s)
{
    for (size_t at=0;at<s->packet_bytes;) {
        ClassicTag *tag=(void *)(s->packets+at);
        at=tag->next;
        tag->next=(uintptr_t)(s->packets+at);
    }
}

static void free_packets(ClassicPackets *s)
{
    free(s->runs);
    free(s->packets);
}

static bool read_model(DecodedScene *scene, const SceneHeader *head, const uint8_t *data)
{
    if (head->bytes < sizeof(SceneModel)) return false;
    SceneModel mesh;
    memcpy(&mesh, data, sizeof mesh);
    if (mesh.id != scene->model_count || !mesh.vertices || mesh.vertices > SCENE_MODEL_VERTICES) return false;
    const bool packed = head->type == SCENE_CLASSIC_MODEL;
    const size_t vertices = mesh.vertices + (packed && (mesh.vertices & 1));
    const size_t bytes = vertices * sizeof *scene->points;
    if (head->bytes != sizeof mesh + ((bytes + 3) & ~(size_t)3)) return false;
    DecodedModel *models = reserve(scene->models, &scene->model_cap, scene->model_count + 1, sizeof *models);
    if (!models) return false;
    scene->models = models;
    void *points = reserve(scene->points, &scene->point_cap, scene->point_count + vertices, sizeof *scene->points);
    if (!points) return false;
    scene->points = points;
    DecodedModel *model=&scene->models[scene->model_count++];
    *model=(DecodedModel){.first=scene->point_count,.count=mesh.vertices,.packed=packed};
    memcpy(scene->points + scene->point_count, data + sizeof mesh, bytes);
    /* Classic pairs store X0 Y0 Z0 Z1 X1 Y1; R uses ordinary XYZ. */
    for (size_t i = 0; i < vertices; ++i) {
        const int16_t *p = scene->points[scene->point_count + i];
        for (unsigned a = 0; a < 3; ++a) {
            const int32_t x = p[packed && (i & 1) ? (a + 1) % 3 : a];
            if (!i || x < model->bounds.lo[a]) model->bounds.lo[a] = x;
            if (!i || x > model->bounds.hi[a]) model->bounds.hi[a] = x;
        }
    }
    scene->point_count += vertices;
    return true;
}

static bool store_scenery(DecodedScene *scene, const SceneInstance *pose, size_t semis, bool screen)
{
    const unsigned index = pose->owner - SCENE_OWNER_TRACK;
    if (!scene->resident_world || pose->mode != SCENE_MODEL_WORLD || index >= INT16_MAX) return true;
    if (scene->scenery_bytes + pose->head.bytes > LINK_MAX_SCENE) return false;
    const size_t old = scene->scenery_cap;
    ResidentScenery *p = reserve(scene->scenery, &scene->scenery_cap, index + 1, sizeof *p);
    if (!p) return false;
    scene->scenery = p;
    if (old != scene->scenery_cap) memset(p + old, 0, (scene->scenery_cap - old) * sizeof *p);
    if (p[index].instance) return false;
    SceneInstance *copy = malloc(pose->head.bytes);
    if (!copy) return false;
    memcpy(copy, pose, pose->head.bytes);
    p[index] = (ResidentScenery){copy, semis, screen};
    scene->scenery_bytes += pose->head.bytes;
    return true;
}

/* Expand at the original submission point: retained GP0 runs are anchored
 * to the number of decoded model bytes preceding them, not wire offsets. */
static bool append_classic_instance(ClassicSceneData *c, const SceneInstance *pose)
{
    const size_t bytes = pose->head.bytes;
    if (c->instance_bytes + bytes > LINK_MAX_SCENE) return false;
    uint8_t *p = reserve(c->instances, &c->instance_cap, c->instance_bytes + bytes, 1);
    if (!p) return false;
    memcpy(p + c->instance_bytes, pose, bytes);
    c->instances = p;
    c->instance_bytes += bytes;
    return true;
}

static bool read_classic_instance(DecodedScene *scene, const SceneHeader *head, const uint8_t *data)
{
    if (head->bytes < sizeof(SceneClassicInstance)) return false;
    SceneClassicInstance inst;
    memcpy(&inst, data, sizeof inst);
    if (!inst.primitives || inst.tinted > 1 || inst.has_world > 1 || inst.inline_vertices > SCENE_MODEL_VERTICES ||
        inst.pose.mode > SCENE_MODEL_ORIENTED || (inst.pose.owner && inst.pose.owner < SCENE_OWNER_TRACK) ||
        inst.pose.owner >= SCENE_OWNER_SHIP_EFFECT + SCENE_SHIP_COUNT * 2) return false;
    unsigned vertices = inst.inline_vertices;
    if (vertices) {
        if (inst.pose.mesh != UINT32_MAX) return false;
    } else {
        if (inst.pose.mesh >= scene->model_count || !scene->models[inst.pose.mesh].packed) return false;
        vertices = scene->models[inst.pose.mesh].count;
    }
    size_t at = sizeof inst + inst.has_world*sizeof(SceneClassicBasis) + ((inst.inline_vertices+1)/2)*12;
    for (unsigned i=0; i<inst.primitives; ++i) {
        if (at >= head->bytes) return false;
        const unsigned kind = data[at];
        if (!kind || kind > 8 || ship_model_stride[kind] > head->bytes-at) return false;
        const unsigned n = kind == 3 || kind == 4 || kind >= 7 ? 4 : 3;
        for (unsigned j=0; j<n; ++j)
            if (data[at+ship_model_indices[kind]+j] >= vertices) return false;
        at += ship_model_stride[kind];
    }
    if (at != head->bytes) return false;
    const SceneInstance *pose = (const void *)data;
    return store_scenery(scene, pose, 0, false) && append_classic_instance(&scene->classic, pose);
}

static void clear_scenery(DecodedScene *scene)
{
    for (size_t i = 0; i < scene->scenery_cap; ++i) free(scene->scenery[i].instance);
    free(scene->scenery);
    scene->scenery = NULL;
    scene->scenery_cap = scene->scenery_bytes = 0;
}

static bool append_instance(RemasteredSceneData *r, const SceneInstance *instance)
{
    size_t bytes = instance->head.bytes;
    if (r->instance_bytes + bytes > LINK_MAX_SCENE) return false;
    uint8_t *instances = reserve(r->instances, &r->instance_cap, r->instance_bytes + bytes, 1);
    if (!instances) return false;
    r->instances = instances;
    memcpy(instances + r->instance_bytes, instance, bytes);
    r->instance_bytes += bytes;
    r->model_faces += (bytes - sizeof *instance) / sizeof(SceneModelFace);
    r->model_instances++;
    return true;
}

static bool read_instance(DecodedScene *scene, const SceneHeader *head, const uint8_t *data)
{
    if (head->bytes < sizeof(SceneInstance) + sizeof(SceneModelFace)) return false;
    SceneInstance instance;
    memcpy(&instance, data, sizeof instance);
    const size_t bytes = head->bytes - sizeof instance;
    if (bytes % sizeof(SceneModelFace) || instance.mesh >= scene->model_count || instance.mode > SCENE_MODEL_ORIENTED
        || scene->models[instance.mesh].packed || instance.owner < SCENE_OWNER_TRACK ||
           instance.owner >= SCENE_OWNER_SHIP_EFFECT + SCENE_SHIP_COUNT * 2)
        return false;
    size_t semis = 0;
    bool screen = false;
    for (size_t at = sizeof instance; at < head->bytes; at += sizeof(SceneModelFace)) {
        SceneModelFace face;
        memcpy(&face, data + at, sizeof face);
        if ((face.corners != 3 && face.corners != 4) ||
            (face.flags & ~(SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI | SCENE_DRAW_CULL | SCENE_DRAW_RAMP |
                            SCENE_DRAW_FADE)) ||
            ((face.flags & SCENE_DRAW_FADE) && (!(face.flags & SCENE_DRAW_TEXTURED) || face.done >= face.total)))
            return false;
        for (unsigned k = 0; k < face.corners; k++)
            if (face.indices[k] >= scene->models[instance.mesh].count) return false;
        if (face.flags & SCENE_DRAW_SEMI) ++semis;
        screen |= r_screen_material(&face);
    }
    RemasteredSceneData *r = &scene->remastered;
    r->model_semis += semis;
    r->screen_faces |= screen;
    const SceneInstance *pose = (const void *)data;
    return store_scenery(scene, pose, semis, screen) && append_instance(r, pose);
}

/* Into the scene's effects, or with `step` into its substep block's. */
static bool read_effect(DecodedScene *scene, const uint8_t *data, size_t bytes, bool step)
{
    if (bytes != SCENE_EFFECT_BASE_BYTES && bytes != sizeof(SceneEffect)) return false;
    SceneEffect effect = {0};
    memcpy(&effect, data, bytes);
    const uint8_t space = effect.space & ~SCENE_EFFECT_STEPPED;
    const bool pixels = effect.kind == SCENE_EFFECT_PIXELS || effect.kind == SCENE_EFFECT_SIZED;
    if (!!(effect.space & (SCENE_EFFECT_WALL | SCENE_EFFECT_PARTICLE)) != (bytes == sizeof effect)) return false;
    if (effect.kind > SCENE_EFFECT_SIZED || (step && (effect.space & SCENE_EFFECT_STEPPED)) ||
        (effect.flags & ~(SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI | SCENE_DRAW_CULL)) ||
        (effect.space & ~(SCENE_EFFECT_DECAL | SCENE_EFFECT_HALF | SCENE_EFFECT_WALL |
                          SCENE_EFFECT_FLARE | SCENE_EFFECT_VOLUME | SCENE_EFFECT_PARTICLE |
                          SCENE_EFFECT_STEPPED | SCENE_EFFECT_SOCKET)) ||
        ((effect.space & SCENE_EFFECT_PARTICLE) && (!(effect.space & SCENE_EFFECT_VOLUME) ||
         !pixels || effect.shrink_depth < 0)) ||
        ((effect.space & SCENE_EFFECT_FLARE) &&
         effect.kind != SCENE_EFFECT_FAN && effect.kind != SCENE_EFFECT_POLY) ||
        ((effect.space & SCENE_EFFECT_SOCKET) && ((effect.space & SCENE_EFFECT_HALF) ||
         (effect.kind != SCENE_EFFECT_FAN && effect.kind != SCENE_EFFECT_POLY))) ||
        ((effect.space & SCENE_EFFECT_VOLUME) &&
         !pixels && effect.kind != SCENE_EFFECT_BILLBOARD) ||
        ((effect.space & SCENE_EFFECT_WALL) &&
         ((space & ~(SCENE_EFFECT_VOLUME | SCENE_EFFECT_PARTICLE)) != SCENE_EFFECT_WALL ||
          (!pixels && (effect.kind != SCENE_EFFECT_LINE || effect.corners != 2))))) return false;
    if (effect.kind == SCENE_EFFECT_SIZED) {
        const SceneSpriteScale *scale = &effect.sprite.scale;
        const unsigned group = effect.motion_key & 0xf0000000u;
        if (effect.corners != 4 || effect.flags != (SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI) ||
            scale->mode > SCENE_SIZE_SMOKE) return false;
        if (scale->mode == SCENE_SIZE_SMOKE) {
            if (group != SCENE_EFFECT_KEY_EVENT || scale->size > UINT8_MAX || space != SCENE_EFFECT_VOLUME)
                return false;
        } else {
            const unsigned expected = scale->mode == SCENE_SIZE_PERSPECTIVE ? 0 :
                                      SCENE_EFFECT_PARTICLE | SCENE_EFFECT_VOLUME;
            if (group != SCENE_EFFECT_KEY_PARTICLE || (space & ~SCENE_EFFECT_WALL) != expected)
                return false;
        }
    } else if (effect.kind == SCENE_EFFECT_ROAD_GLOW) {
        if (effect.corners || space || effect.flags || effect.motion_key ||
            effect.road.ship >= SCENE_SHIP_COUNT) return false;
    } else if (effect.kind == SCENE_EFFECT_ROAD_GLINT) {
        if (space || effect.corners != 4 || effect.flags != (SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI) ||
            (effect.motion_key & 0xf0000000u) != SCENE_EFFECT_KEY_GLINT ||
            (effect.motion_key & 0x0fffffffu) >= SCENE_SHIP_COUNT * SCENE_ROAD_GLINTS ||
            (effect.glint.size_jitter != -1 && effect.glint.size_jitter != 1) ||
            ((effect.tpage >> 5) & 3) != 1) return false;
    } else if (effect.kind == SCENE_EFFECT_LINE) {
        if ((effect.corners != 2 && effect.corners != 4) || (effect.flags & SCENE_DRAW_TEXTURED)) return false;
    } else if (effect.kind == SCENE_EFFECT_POLY) {
        if (effect.corners != 3 && effect.corners != 4) return false;
    } else if (effect.corners != (effect.kind == SCENE_EFFECT_FAN ? 3 : 4)) return false;
    DecodedEffect **effects = step ? &scene->step_effects : &scene->effects;
    size_t *count = step ? &scene->step_effect_count : &scene->effect_count;
    DecodedEffect *grown = reserve(*effects, step ? &scene->step_effect_cap : &scene->effect_cap, *count + 1, sizeof *grown);
    if (!grown) return false;
    *effects = grown;
    const size_t cameras = step ? scene->step_effect_camera_count : scene->effect_camera_count;
    grown[(*count)++] = (DecodedEffect){ effect, (uint32_t)cameras - 1 };
    if (effect.kind != SCENE_EFFECT_ROAD_GLOW)
        *(step ? &scene->remastered.step_effect_faces : &scene->remastered.effect_faces) += effect.kind == SCENE_EFFECT_LINE ? effect.corners - 1 : 1;
    return true;
}

static bool read_overlay(RemasteredSceneData *scene, const uint8_t *data, uint32_t camera)
{
    SceneOverlay draw;
    memcpy(&draw, data, sizeof draw);
    if ((draw.corners != 3 && draw.corners != 4) ||
        (draw.flags & ~(SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI | SCENE_DRAW_RAMP | SCENE_DRAW_FADE)) ||
        (draw.space & ~(SCENE_OVERLAY_FIELD | SCENE_OVERLAY_RAW | SCENE_OVERLAY_FILTERED | SCENE_OVERLAY_GAUGE)) ||
        draw.layout >= SCENE_LAYOUT_COUNT ||
        ((draw.space & (SCENE_OVERLAY_RAW | SCENE_OVERLAY_FILTERED)) && !(draw.flags & SCENE_DRAW_TEXTURED)) ||
        ((draw.space & SCENE_OVERLAY_FIELD) && camera != UINT32_MAX) ||
        ((draw.flags & SCENE_DRAW_FADE) &&
         (camera != UINT32_MAX || draw.space & (SCENE_OVERLAY_FIELD | SCENE_OVERLAY_FILTERED | SCENE_OVERLAY_GAUGE) ||
          (draw.flags & (SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI | SCENE_DRAW_RAMP)) !=
              (SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI) ||
          ((draw.tpage >> 5) & 3) != 1 || ((draw.fade.tpage >> 5) & 3) != 1 ||
          draw.fade_time.age >= draw.fade_time.span)) ||
        ((draw.space & SCENE_OVERLAY_GAUGE) &&
         (camera != UINT32_MAX || draw.corners != 4 || draw.gauge.index >= 2 * SCENE_GAUGES)) ||
        (draw.bucket != SCENE_OVERLAY_FRONT && draw.bucket != SCENE_OVERLAY_BACK)) return false;
    ROverlay *overlays = reserve(scene->overlays, &scene->overlay_cap, scene->overlay_count + 1, sizeof *overlays);
    if (!overlays) return false;
    scene->overlays = overlays;
    overlays[scene->overlay_count++] = (ROverlay){ .draw = draw, .camera = camera };
    scene->overlay_quads++;
    return true;
}

static bool read_hud_digits(RemasteredSceneData *scene, const uint8_t *data)
{
    SceneHudDigits digits;
    memcpy(&digits, data, sizeof digits);
    if (digits.source > SCENE_HUD_SPEED || digits.format > SCENE_HUD_LAP ||
        digits.layout >= SCENE_LAYOUT_COUNT || !digits.height ||
        !(digits.flags & SCENE_DRAW_TEXTURED) || (digits.flags & ~(SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI)))
        return false;
    ROverlay *overlays = reserve(scene->overlays, &scene->overlay_cap, scene->overlay_count + 1, sizeof *overlays);
    if (!overlays) return false;
    scene->overlays = overlays;
    overlays[scene->overlay_count++] = (ROverlay){ .digits = digits, .camera = UINT32_MAX };
    scene->overlay_quads += digits.format == SCENE_HUD_TIME ? 4 :
        digits.format == SCENE_HUD_FRACTION ? 3 : SCENE_HUD_DIGIT_LIMIT;
    return true;
}

static bool read_texture(DecodedScene *scene, const SceneHeader *head, const uint8_t *data, bool reset)
{
    SceneTexture tex;
    if (head->bytes < sizeof tex) return false;
    memcpy(&tex, data, sizeof tex);
    size_t pixels = (size_t)tex.w * tex.h * 2;
    if (!tex.w || !tex.h || tex.x + tex.w > SCENE_VRAM_W || tex.y + tex.h > SCENE_VRAM_H
        || head->bytes != sizeof tex + ((pixels + 3) & ~(size_t)3)) return false;
    if (reset && (tex.x || tex.y || tex.w != SCENE_VRAM_W || tex.h != SCENE_VRAM_H)) return false;
    if (!scene->vram) {
        if (!reset) return false;
        scene->vram = malloc(pixels);
        if (!scene->vram) return false;
    }
    for (unsigned row = 0; row < tex.h; row++)
        memcpy(scene->vram + (size_t)(tex.y + row) * SCENE_VRAM_W + tex.x,
               data + sizeof tex + (size_t)row * tex.w * 2, (size_t)tex.w * 2);
    scene->texture_version++;
    scene->remastered.vram_log[scene->texture_version % R_VRAM_LOG] = (RVramWrite){
        scene->texture_version, (uint16_t)tex.y, (uint16_t)(tex.y + tex.h) };
    return true;
}

static int compare_owner(const void *a, const void *b)
{
    const SceneInstance *left = a, *right = b;
    return (left->owner > right->owner) - (left->owner < right->owner);
}

static int compare_effect_key(const void *a, const void *b)
{
    const EffectPose *left = a, *right = b;
    return (left->key > right->key) - (left->key < right->key);
}

static bool remember_poses(DecodedScene *scene)
{
    size_t count = 0, effect_count = 0;
    for (unsigned v = 0; v < scene->view_count; v++) {
        const DecodedView *view = &scene->views[v];
        scene->previous_views[v] = *view;
        scene->pose_end[v] = count;
        const bool classic = view->classic.instances_end != view->classic.instances_first;
        const uint8_t *instances = classic ? scene->classic.instances : scene->remastered.instances;
        for (size_t at = classic ? view->classic.instances_first : view->remastered.instances_first,
                    end = classic ? view->classic.instances_end : view->remastered.instances_end; at < end;) {
            const SceneInstance *pose = (const void *)(instances + at);
            at += pose->head.bytes;
            if (pose->owner < SCENE_OWNER_SHIP) continue;
            SceneInstance *poses = reserve(scene->previous_poses, &scene->pose_cap, count + 1, sizeof *poses);
            if (!poses) return false;
            scene->previous_poses = poses;
            poses[count++] = *pose;
        }
        if (count - scene->pose_end[v] > 1)
            qsort(scene->previous_poses + scene->pose_end[v], count - scene->pose_end[v],
                  sizeof *scene->previous_poses, compare_owner);
        scene->effect_pose_end[v] = effect_count;
        for (size_t i = view->effects_first; i < view->effects_end; i++) {
            const DecodedEffect *effect = &scene->effects[i];
            if (!effect->draw.motion_key || effect->draw.kind == SCENE_EFFECT_ROAD_GLINT ||
                (effect->draw.motion_key & 0xf0000000u) == SCENE_EFFECT_KEY_SPARK) continue;
            EffectPose *poses = reserve(scene->previous_effects, &scene->effect_pose_cap,
                                         effect_count + 1, sizeof *poses);
            if (!poses) return false;
            scene->previous_effects = poses;
            poses[effect_count++] = (EffectPose){ effect->draw.motion_key, (uint32_t)i };
        }
        if (effect_count - scene->effect_pose_end[v] > 1)
            qsort(scene->previous_effects + scene->effect_pose_end[v], effect_count - scene->effect_pose_end[v],
                  sizeof *scene->previous_effects, compare_effect_key);
    }
    scene->pose_end[scene->view_count] = count;
    /* Reuse the old field's geometry in place; sort only keys. */
    if (effect_count) {
        DecodedEffect *draws = scene->previous_effect_draws;
        size_t draw_cap = scene->previous_effect_cap;
        scene->previous_effect_draws = scene->effects;
        scene->previous_effect_cap = scene->effect_cap;
        scene->effects = draws;
        scene->effect_cap = draw_cap;
    }
    scene->effect_pose_end[scene->view_count] = effect_count;
    return true;
}

const SceneInstance *scene_previous_pose(const DecodedScene *scene, unsigned view, uint32_t owner)
{
    const size_t end = scene->pose_end[view + 1];
    size_t lo = scene->pose_end[view], hi = end;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (scene->previous_poses[mid].owner < owner) lo = mid + 1;
        else hi = mid;
    }
    if (lo == end || scene->previous_poses[lo].owner != owner ||
        (lo + 1 < end && scene->previous_poses[lo + 1].owner == owner)) return NULL;
    return &scene->previous_poses[lo];
}

const SceneRacePose *scene_live_pose(const SceneRaceMotion *motion, unsigned ship)
{
    if (ship >= SCENE_SHIP_COUNT) return NULL;
    for (unsigned p = 0; p < SCENE_RACE_PLAYERS; ++p)
        if (motion->player[p].pose.ship == ship + 1) return &motion->player[p].pose;
    return motion->opponent[ship].ship ? &motion->opponent[ship] : NULL;
}

const DecodedEffect *scene_previous_effect(const DecodedScene *scene, unsigned view, uint32_t key)
{
    const size_t end = scene->effect_pose_end[view + 1];
    size_t lo = scene->effect_pose_end[view], hi = end;
    const EffectPose *poses = scene->previous_effects;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (poses[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    if (lo == end || poses[lo].key != key ||
        (lo + 1 < end && poses[lo + 1].key == key)) return NULL;
    return &scene->previous_effect_draws[poses[lo].index];
}

static void clear_step_effects(DecodedScene *scene)
{
    scene->step_effect_count = scene->remastered.step_effect_faces = scene->step_effect_camera_count = 0;
    scene->step_phase = 0;
    memset(scene->step_first, 0, sizeof scene->step_first);
    memset(scene->step_end, 0, sizeof scene->step_end);
    for (unsigned v = 0; v < SCENE_VIEWS_MAX; ++v) {
        scene->remastered.step_contacts[v].count = 0;
        scene->remastered.private_floors[1][v].count = 0;
        scene->classic.step[v].run_count = scene->classic.step[v].packet_bytes = 0;
    }
}

static void sample_road_lights(DecodedScene *scene, bool previous)
{
    scene->remastered.road_previous = previous;
    scene->remastered.road_sample ^= 1u;
    RRoadSample *samples = scene->remastered.road_samples[scene->remastered.road_sample];
    const bool step = scene->step_phase != 0;
    const DecodedEffect *effects = step ? scene->step_effects : scene->effects;
    for (unsigned v = 0; v < scene->view_count; ++v) {
        RRoadSample *sample = &samples[v];
        sample->glows = 0;
        memset(sample->glints, 0, sizeof sample->glints);
        const DecodedView *view = &scene->views[v];
        const size_t first = step ? scene->step_first[v] : view->effects_first;
        const size_t end = step ? scene->step_end[v] : view->effects_end;
        const int32_t *eye = view->view.position;
        float forward[3] = {view->view.rotation[6], view->view.rotation[7], view->view.rotation[8]};
        int32_t distance = view->view.distance;
        for (unsigned p = 0; p < SCENE_RACE_PLAYERS; ++p) {
            const SceneRacePlayer *live = &scene->motion.player[p];
            if (live->view != v + 1) continue;
            eye = live->camera;
            memcpy(forward, live->camera_rotation + 6, sizeof forward);
            if (live->camera_screen) distance = live->camera_distance;
            break;
        }
        for (size_t i = first; i < end; ++i) {
            const SceneEffect *draw = &effects[i].draw;
            if (draw->kind == SCENE_EFFECT_ROAD_GLOW) {
                const unsigned ship = draw->road.ship;
                sample->glows |= 1u << ship;
                sample->glow[ship] = draw->road;
            } else if (draw->kind == SCENE_EFFECT_ROAD_GLINT) {
                const unsigned id = draw->motion_key & 0x0fffffffu;
                sample->glints[id % SCENE_ROAD_GLINTS] |= 1u << (id / SCENE_ROAD_GLINTS);
                memcpy(sample->glint[id], draw->glint.center, sizeof sample->glint[id]);
                /* Sample the legacy depth bands before presentation interpolation. */
                float depth = 0;
                for (unsigned a = 0; a < 3; ++a)
                    depth += forward[a] * (float)((int64_t)draw->glint.center[a] + eye[a]);
                depth = depth * (1.0f / 8192) + (distance >> 1);
                const float bands = depth * (1.0f / 128);
                const int band = bands >= 5 ? 5 : bands > 0 ? (int)bands : 0;
                const int pixels = 6 + draw->glint.size_jitter - band;
                sample->glint_pixels[id] = pixels > 2 ? pixels : 2;
            }
        }
    }
}

bool scene_read(DecodedScene *scene, const uint8_t *section, size_t bytes, uint64_t sample_ns,
                  char *error, size_t error_size)
{
    ClassicSceneData *c = &scene->classic;
    RemasteredSceneData *r = &scene->remastered;
    SceneField field;
    size_t at = 0;
    SceneHeader head = { 0 };
    if (bytes < sizeof field) goto invalid;
    memcpy(&field, section, sizeof field);
    head = field.head;
    const bool ui = head.flags & SCENE_FIELD_UI;
    const bool world = head.flags & SCENE_FIELD_WORLD;
    if (head.type != SCENE_FIELD || head.bytes != sizeof field ||
        (head.flags & ~(SCENE_FIELD_RESET | SCENE_FIELD_UI | SCENE_FIELD_CLASSIC | SCENE_FIELD_WORLD |
                        SCENE_FIELD_FULL | SCENE_FIELD_RETAIL)) ||
        ((head.flags & SCENE_FIELD_FULL) && (head.flags & SCENE_FIELD_RETAIL))
        || (field.serial ? !field.generation || !field.views || field.views > SCENE_VIEWS_MAX
                         || field.display[2] <= 0 || field.display[3] <= 0
                         : field.views || field.generation || ui)) goto invalid;
    bool reset = head.flags & SCENE_FIELD_RESET;
    const bool fresh = field.serial && (reset || field.serial != scene->held);
    if (world && (fresh || ui || !field.serial || field.generation != scene->generation ||
                  field.views != scene->view_count)) goto invalid;
    const bool rebuild = fresh || world;
    const unsigned phase_before = scene->step_phase, steps_before = scene->motion.steps;
    if (fresh) {
        scene->previous = !reset && !ui && !(scene->field.head.flags & SCENE_FIELD_UI) &&
            scene->field.serial && field.generation == scene->generation &&
            field.views == scene->view_count;
        if (scene->previous) {
            if (!remember_poses(scene)) goto invalid;
        } else {
            memset(scene->pose_end, 0, sizeof scene->pose_end);
            memset(scene->effect_pose_end, 0, sizeof scene->effect_pose_end);
        }
    }
    if (!sample_ns || !field.serial || ui) {
        scene->sample_ns = scene->span_ns = 0;
    } else if (fresh) {
        scene->span_ns = 0;
        if (!reset && scene->field.serial && field.generation == scene->generation &&
            field.views == scene->view_count && scene->sample_ns && sample_ns > scene->sample_ns) {
            scene->span_ns = sample_ns - scene->sample_ns;
        }
        scene->sample_ns = sample_ns;
    }
    scene->field = field;
    if (fresh || reset || !field.serial) clear_step_effects(scene);
    if ((fresh || reset || !field.serial) && scene->motion.head.type) {
        scene->motion = (SceneRaceMotion){0};
        ++scene->motion_version;
    }
    if (reset) {
        scene->held = scene->generation = 0;
        scene->resource_epoch++;
        if (scene->meshes) memset(scene->meshes, 0, sizeof(*scene->meshes) * SCENE_MESH_LIMIT);
    }
    const size_t prior_draws = !reset && scene->resident_world && field.generation == scene->generation ?
        scene->draw_count : 0;
    if (rebuild) {
        scene->full_world = (field.head.flags & SCENE_FIELD_FULL) != 0;
        scene->resident_world = scene->full_world || (field.head.flags & SCENE_FIELD_RETAIL);
        scene->view_count = 0;
        for (unsigned v = 0; v < SCENE_VIEWS_MAX; ++v) r->private_floors[0][v].count = 0;
        scene->draw_count = 0;
        r->sky_vertices = r->world_semis = 0;
        r->instance_bytes = r->model_faces = 0;
        c->instance_bytes = 0;
        c->retained.packet_bytes=c->retained.run_count=c->patch_count=0;
        r->model_instances = r->model_semis = 0;
        r->screen_faces = false;
        scene->effect_count = r->effect_faces = scene->effect_camera_count = 0;
        r->overlay_count = r->overlay_quads = 0;
        if (field.generation != scene->generation) {
            clear_scenery(scene);
            c->sky_generation=0;
            scene->model_count = scene->point_count = 0;
            memset(scene->bank_present, 0, sizeof scene->bank_present);
            scene->track_bank_version++;
        }
        if (!scene->meshes) {
            scene->meshes = calloc(SCENE_MESH_LIMIT, sizeof *scene->meshes);
            scene->track_motion = calloc(SCENE_MESH_BATCH, sizeof *scene->track_motion);
            if (!scene->meshes || !scene->track_motion) goto invalid;
        }
    }
    DecodedView view = { 0 };
    size_t effect_camera_first = 0;
    bool scene_started = false;
    int32_t step_view = -1;
    size_t step_camera_first = 0;
    for (at = sizeof field; at < bytes; at += head.bytes) {
        if (bytes - at < sizeof head) goto invalid;
        memcpy(&head, section + at, sizeof head);
        if ((head.flags && head.type != SCENE_CLASSIC_RUN && head.type != SCENE_SCENERY_REF &&
             head.type != SCENE_TRACK_REPEAT && head.type != SCENE_DIRECTOR_ROAD) || head.bytes < sizeof head ||
            head.bytes % 4 || head.bytes > bytes - at) goto invalid;
        if (head.type == SCENE_TEXTURE) {
            if (scene_started || !read_texture(scene, &head, section + at, reset)) goto invalid;
            reset = false;
            continue;
        }
        if (head.type == SCENE_RACE_MOTION) {
            if (reset || !field.serial || scene->view_count != field.views ||
                head.bytes != sizeof scene->motion || head.bytes != bytes - at) goto invalid;
            memcpy(&scene->motion, section + at, sizeof scene->motion);
            if (step_view < 0 && scene->step_phase) clear_step_effects(scene);
            if (scene->motion.phase && scene->motion.phase >= scene->motion.steps) goto invalid;
            ++scene->motion_version;
            for (unsigned p = 0; p < SCENE_RACE_PLAYERS; ++p)
                if (scene->motion.player[p].pose.ship > SCENE_SHIP_COUNT ||
                    scene->motion.player[p].view > field.views ||
                    scene->motion.player[p].hud_view > field.views) goto invalid;
            for (unsigned i = 0; i < SCENE_SHIP_COUNT; ++i)
                if (scene->motion.opponent[i].ship && scene->motion.opponent[i].ship != i + 1) goto invalid;
            continue;
        }
        if (head.type == SCENE_STEP_VIEW) {
            SceneStepView step;
            if (reset || !field.serial || ui || scene->view_count != field.views || head.bytes != sizeof step)
                goto invalid;
            memcpy(&step, section + at, sizeof step);
            if (step_view < 0) clear_step_effects(scene);
            if (!step.phase || step.view >= field.views || (step_view >= 0 && step.view <= (uint32_t)step_view) ||
                (scene->step_phase && step.phase != scene->step_phase)) goto invalid;
            if (step_view >= 0) scene->step_end[step_view] = scene->step_effect_count;
            step_view = (int32_t)step.view;
            scene->step_phase = step.phase;
            scene->step_first[step_view] = scene->step_effect_count;
            step_camera_first = scene->step_effect_camera_count;
            continue;
        }
        if (step_view >= 0) {
            if (head.type == SCENE_CLASSIC_RUN) {
                if ((head.flags>>11)!=SCENE_CLASSIC_POOL || !scene->views[step_view].view.classic_live ||
                    !read_classic_run(c,&c->step[step_view],head,section+at)) goto invalid;
            } else if (head.type == SCENE_CONTACT) {
                if (head.bytes != sizeof(SceneContact) || !read_contact(r, NULL, step_view, section + at)) goto invalid;
            } else if (head.type == SCENE_EFFECT_CAMERA) {
                SceneEffectCamera camera;
                if (head.bytes != sizeof camera) goto invalid;
                memcpy(&camera, section + at, sizeof camera);
                if (!camera.screen) goto invalid;
                SceneEffectCamera *cameras = reserve(scene->step_effect_cameras, &scene->step_effect_camera_cap,
                                                     scene->step_effect_camera_count + 1, sizeof *cameras);
                if (!cameras) goto invalid;
                scene->step_effect_cameras = cameras;
                cameras[scene->step_effect_camera_count++] = camera;
            } else if (head.type != SCENE_EFFECT || scene->step_effect_camera_count == step_camera_first ||
                       !read_effect(scene, section + at, head.bytes, true)) goto invalid;
            continue;
        }
        scene_started = true;
        if (reset || !rebuild || scene->view_count >= field.views) goto invalid;
        switch (head.type) {
        case SCENE_MESH: {
            SceneMesh mesh;
            if (head.bytes != sizeof mesh) goto invalid;
            memcpy(&mesh, section + at, sizeof mesh);
            if (mesh.id >= SCENE_MESH_LIMIT || mesh.generation != field.generation || !mesh.revision ||
                (scene->meshes[mesh.id].generation == mesh.generation &&
                 scene->meshes[mesh.id].revision >= mesh.revision)) goto invalid;
            if (mesh.id < SCENE_MESH_BATCH) {
                const SceneMesh *previous = &scene->meshes[mesh.id];
                DecodedTrackMotion *motion = &scene->track_motion[mesh.id];
                motion->serial = 0;
                if (scene->previous && previous->generation == mesh.generation && motion->seen == scene->held) {
                    bool fits = true;
                    for (unsigned k = 0; k < 4; k++) {
                        const int64_t delta = (int64_t)previous->xyz[k][1] - mesh.xyz[k][1];
                        if (delta < -32768 || delta > 32767) { fits = false; break; }
                        motion->delta_y[k] = (int32_t)delta;
                    }
                    if (fits) motion->serial = field.serial;
                }
            }
            scene->meshes[mesh.id] = mesh;
            break;
        }
        case SCENE_TRACK_BANK: {
            uint32_t bank;
            const bool classic = head.bytes == sizeof(SceneClassicTrackBank);
            if ((!classic && head.bytes != sizeof(SceneTrackBank)) || view.has_sky) goto invalid;
            memcpy(&bank, section + at + offsetof(SceneTrackBank, bank), sizeof bank);
            if (bank >= SCENE_TRACK_BANKS || scene->bank_present[bank]) goto invalid;
            if (!scene->track_banks) {
                scene->track_banks = malloc(sizeof(*scene->track_banks) * SCENE_TRACK_BANKS);
                if (!scene->track_banks) goto invalid;
            }
            memcpy(scene->track_banks[bank], section + at + offsetof(SceneTrackBank, tile), sizeof *scene->track_banks);
            if (classic) {
                if (!c->track_coarse) {
                    c->track_coarse = malloc(sizeof(*c->track_coarse) * SCENE_TRACK_BANKS);
                    if (!c->track_coarse) goto invalid;
                }
                memcpy(c->track_coarse[bank], section + at + offsetof(SceneClassicTrackBank, coarse),
                       sizeof *c->track_coarse);
            }
            scene->bank_present[bank] = true;
            scene->track_bank_version++;
            break;
        }
        case SCENE_TRACK_REPEAT: {
            const size_t end = scene->draw_count + head.flags;
            if (!scene->resident_world || view.has_sky || head.bytes != sizeof head || !head.flags ||
                end > prior_draws) goto invalid;
            while (scene->draw_count < end) {
                const SceneDraw *draw = &scene->draws[scene->draw_count++];
                if (draw->mesh >= SCENE_MESH_SKY) goto invalid;
                if (draw->mesh < SCENE_MESH_BATCH) scene->track_motion[draw->mesh].seen = field.serial;
                if (draw->flags & SCENE_DRAW_SEMI) r->world_semis++;
            }
            break;
        }
        case SCENE_TRACK: {
            SceneDraw draw;
            if (head.bytes != sizeof draw) goto invalid;
            memcpy(&draw, section + at, sizeof draw);
            if (draw.mesh >= SCENE_MESH_LIMIT || (draw.mesh >= SCENE_MESH_SKY) != view.has_sky
                || scene->meshes[draw.mesh].generation != field.generation
                || draw.corners != (draw.mesh >= SCENE_MESH_BATCH && draw.mesh < SCENE_MESH_SKY ? 3 : 4)
                || (draw.mesh < SCENE_MESH_BATCH &&
                    (draw.strip_selector > 7 ||
                     draw.bank >= SCENE_TRACK_BANKS || !scene->bank_present[draw.bank] ||
                     (draw.flags & ~SCENE_DRAW_FLOOR) != SCENE_DRAW_TEXTURED))
                || (draw.mesh >= SCENE_MESH_BATCH && draw.mesh < SCENE_MESH_SKY && draw.batch_selector > 7)
                || (draw.mesh >= SCENE_MESH_BATCH &&
                    (draw.flags & ~(SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI | SCENE_DRAW_CULL)))) goto invalid;
            if (scene->draw_count == scene->draw_cap) {
                size_t cap = scene->draw_cap ? scene->draw_cap * 2 : 512;
                SceneDraw *draws = realloc(scene->draws, cap * sizeof *draws);
                if (!draws) goto invalid;
                scene->draws = draws;
                scene->draw_cap = cap;
            }
            scene->draws[scene->draw_count++] = draw;
            if (draw.mesh < SCENE_MESH_BATCH) scene->track_motion[draw.mesh].seen = field.serial;
            if (view.has_sky) r->sky_vertices += 6;
            if (draw.flags & SCENE_DRAW_SEMI) r->world_semis++;
            break;
        }
        case SCENE_CLASSIC_RUN:
            if ((ui && !(field.head.flags & SCENE_FIELD_CLASSIC)) ||
                !read_classic_run(c,&c->retained,head,section+at)) goto invalid;
            break;
        case SCENE_CLASSIC_INSTANCE:
            if (view.has_sky || !read_classic_instance(scene,&head,section+at)) goto invalid;
            break;
        case SCENE_CLASSIC_MODEL:
        case SCENE_MODEL:
            if (view.has_sky || !read_model(scene, &head, section + at)) goto invalid;
            break;
        case SCENE_SCENERY_REF: {
            if (!scene->resident_world || view.has_sky || head.bytes != sizeof head ||
                head.flags >= scene->scenery_cap) goto invalid;
            const ResidentScenery *item = &scene->scenery[head.flags];
            if (!item->instance) goto invalid;
            if (item->instance->head.type == SCENE_CLASSIC_INSTANCE) {
                if (!append_classic_instance(c, item->instance)) goto invalid;
                break;
            }
            if (!append_instance(r, item->instance)) goto invalid;
            r->model_semis += item->semis;
            r->screen_faces |= item->screen;
            break;
        }
        case SCENE_INSTANCE:
            if (view.has_sky || !read_instance(scene, &head, section + at)) goto invalid;
            break;
        case SCENE_DIRECTOR_ROAD: {
            RemasteredViewData *data = &view.remastered;
            const unsigned ship = head.flags, size = head.bytes - sizeof head;
            if (view.has_sky || ship >= SCENE_SHIP_COUNT || size > sizeof data->ship_floors[ship] ||
                size % sizeof(SceneWallPlane) || ((data->director_ships | data->supported_wrecks) & (1u << ship)))
                goto invalid;
            data->director_ships |= 1u << ship;
            data->ship_floor_count[ship] = size / sizeof(SceneWallPlane);
            memcpy(data->ship_floors[ship], section + at + sizeof head, size);
            break;
        }
        case SCENE_SHIP_WALL:
        case SCENE_SHIP_FLOOR: {
            SceneShipContact contact;
            if (head.bytes != sizeof contact || view.has_sky) goto invalid;
            memcpy(&contact, section + at, sizeof contact);
            if (contact.ship >= SCENE_SHIP_COUNT) goto invalid;
            RemasteredViewData *data = &view.remastered;
            const unsigned ship = contact.ship;
            if (head.type == SCENE_SHIP_FLOOR) {
                if ((data->director_ships | data->supported_wrecks) & (1u << ship)) goto invalid;
                data->supported_wrecks |= 1u << ship;
                data->ship_floor_count[ship] = 1;
                data->ship_floors[ship][0] = contact.plane;
            } else if (data->ship_wall_count[ship] < R_SHIP_WALLS)
                data->ship_walls[ship][data->ship_wall_count[ship]++] = contact.plane;
            break;
        }
        case SCENE_CONTACT: {
            if (head.bytes != sizeof(SceneContact) || view.has_sky ||
                !read_contact(r, &view.remastered, scene->view_count, section + at)) goto invalid;
            break;
        }
        case SCENE_CLASSIC_GLOW: {
            if (ui || head.bytes != sizeof(SceneClassicGlow) || view.classic.glow_count == SCENE_SHIP_COUNT) goto invalid;
            SceneClassicGlow *glow = &view.classic.glows[view.classic.glow_count++];
            memcpy(glow, section+at, sizeof *glow);
            if (glow->ship >= SCENE_SHIP_COUNT || glow->width < 0 || glow->height < 0 ||
                glow->width * glow->height > 4096) goto invalid;
            break;
        }
        case SCENE_CLASSIC_SHADOW: {
            if (ui || head.bytes != sizeof(SceneClassicShadow) || view.classic.grid_count == SCENE_SHIP_COUNT) goto invalid;
            SceneClassicShadow *grid = &view.classic.grids[view.classic.grid_count++];
            memcpy(grid, section+at, sizeof *grid);
            if (grid->ship >= SCENE_SHIP_COUNT || grid->magnitude <= 0 ||
                !view.shadows[grid->ship].head.type) goto invalid;
            break;
        }
        case SCENE_SHADOW: {
            SceneShadow shadow;
            if (head.bytes != sizeof shadow || view.has_sky) goto invalid;
            memcpy(&shadow, section + at, sizeof shadow);
            if (shadow.ship >= SCENE_SHIP_COUNT || view.shadows[shadow.ship].head.type) goto invalid;
            for (unsigned i = 0; i < SCENE_SHADOW_SECTIONS; i++)
                if ((unsigned)shadow.first[i] + shadow.count[i] > SCENE_MESH_BATCH / 2) goto invalid;
            view.shadows[shadow.ship] = shadow;
            break;
        }
        case SCENE_EFFECT_CAMERA: {
            SceneEffectCamera camera;
            if (head.bytes != sizeof camera) goto invalid;
            memcpy(&camera, section + at, sizeof camera);
            if (!camera.screen) goto invalid;
            SceneEffectCamera *cameras = reserve(scene->effect_cameras, &scene->effect_camera_cap,
                                                 scene->effect_camera_count + 1, sizeof *cameras);
            if (!cameras) goto invalid;
            scene->effect_cameras = cameras;
            cameras[scene->effect_camera_count++] = camera;
            break;
        }
        case SCENE_EFFECT:
            if (scene->effect_camera_count == effect_camera_first ||
                !read_effect(scene, section + at, head.bytes, false)) goto invalid;
            break;
        case SCENE_ANCHORED_OVERLAY:
            if (head.bytes != sizeof(SceneOverlay) || scene->effect_camera_count == effect_camera_first ||
                !read_overlay(r, section + at, scene->effect_camera_count - 1)) goto invalid;
            break;
        case SCENE_OVERLAY: {
            if (head.bytes != sizeof(SceneOverlay) || !read_overlay(r, section + at, UINT32_MAX)) goto invalid;
            const SceneOverlay *draw = &r->overlays[r->overlay_count - 1].draw;
            if ((draw->space & SCENE_OVERLAY_GAUGE) && draw->gauge.index < SCENE_GAUGES && draw->gauge.width) {
                const unsigned i = draw->gauge.index;
                view.remastered.gauges |= 1u << i;
                view.remastered.gauge_fill[i] = (float)draw->gauge.original / draw->gauge.width;
            }
            break;
        }
        case SCENE_HUD_DIGITS:
            if (head.bytes != sizeof(SceneHudDigits) || !read_hud_digits(r, section + at)) goto invalid;
            break;
        case SCENE_CLASSIC_SKY_BANK:
            if (head.bytes!=sizeof *c->sky_bank || c->sky_generation==field.generation || view.has_sky) goto invalid;
            if (!c->sky_bank && !(c->sky_bank=malloc(sizeof *c->sky_bank))) goto invalid;
            memcpy(c->sky_bank,section+at,head.bytes);
            c->sky_generation=field.generation;
            break;
        case SCENE_SKY:
            if (head.bytes != sizeof view.sky || view.has_sky) goto invalid;
            memcpy(&view.sky, section + at, sizeof view.sky);
            if (!view.sky.screen || (unsigned)view.sky.cell >= 64) goto invalid;
            view.has_sky = true;
            view.sky_first = scene->draw_count;
            break;
        case SCENE_CLASSIC_FRUSTUM:
            if (head.bytes != sizeof view.classic.frustum || ui || view.classic.frustum.head.type) goto invalid;
            memcpy(&view.classic.frustum, section + at, sizeof view.classic.frustum);
            break;
        case SCENE_VIEW:
            if (head.bytes != sizeof view.view) goto invalid;
            memcpy(&view.view, section + at, sizeof view.view);
            if (view.view.view != scene->view_count || view.view.screen > UINT16_MAX ||
                (ui ? view.view.screen != 0 : view.view.screen <= 0)) goto invalid;
            view.end = scene->draw_count;
            view.remastered.instances_end = r->instance_bytes;
            view.classic.instances_end = c->instance_bytes;
            view.classic.runs_end=c->retained.run_count;
            view.classic.patches_end=c->patch_count;
            view.effects_end = scene->effect_count;
            view.remastered.overlays_end = r->overlay_count;
            if (!view.has_sky) view.sky_first = view.end;
            scene->views[scene->view_count++] = view;
            view = (DecodedView){
                .first = scene->draw_count, .effects_first = scene->effect_count,
                .classic = { .instances_first = c->instance_bytes, .runs_first = c->retained.run_count,
                             .patches_first = c->patch_count },
                .remastered = { .instances_first = r->instance_bytes, .overlays_first = r->overlay_count },
            };
            effect_camera_first = scene->effect_camera_count;
            break;
        default:
            goto invalid;
        }
    }
    /* A field-only reply can arrive between substeps. Keep the effects
     * paired with the retained motion unless the host cleared that motion. */
    if (step_view >= 0) {
        scene->step_end[step_view] = scene->step_effect_count;
        if (scene->motion.phase != scene->step_phase) goto invalid;
        for (unsigned v=0;v<field.views;++v) link_packets(&c->step[v]);
    } else if (scene->motion.phase != scene->step_phase) {
        clear_step_effects(scene);
    }
    if (reset || !scene->vram || (field.serial && (scene->view_count != field.views ||
        (rebuild ? (view.first != scene->draw_count || view.remastered.instances_first != r->instance_bytes ||
                  view.classic.instances_first != c->instance_bytes ||
                  view.classic.runs_first != c->retained.run_count ||
                  view.effects_first != scene->effect_count || effect_camera_first != scene->effect_camera_count ||
                  view.remastered.overlays_first != r->overlay_count)
               : field.generation != scene->generation)))) goto invalid;
    if (rebuild) {
        scene->draw_version++;
        link_packets(&c->retained);
        for (unsigned v = 0; scene->previous && v < scene->view_count; ++v) {
            if (scene->views[v].view.aspect == scene->previous_views[v].view.aspect) continue;
            /* Don't cross-fade world and effects from two different lenses. */
            scene->previous = false;
            scene->span_ns = 0;
            memset(scene->pose_end, 0, sizeof scene->pose_end);
            memset(scene->effect_pose_end, 0, sizeof scene->effect_pose_end);
        }
        scene->held = field.serial;
        scene->generation = field.generation;
    }
    if (!field.serial || ui) {
        r->road_previous = false;
    } else if (fresh || scene->step_phase != phase_before) {
        const bool adjacent = fresh ?
            scene->previous && steps_before == scene->motion.steps &&
                (steps_before <= 1 || phase_before + 1 == steps_before) :
            scene->step_phase && scene->step_phase == phase_before + 1;
        sample_road_lights(scene, adjacent);
    }
    return true;

invalid:
    snprintf(error, error_size, "invalid scene record type %u (%u bytes) at %zu/%zu", head.type, head.bytes, at, bytes);
    return false;
}

RWallPlane scene_wall_plane(const SceneWallPlane *wall, const SceneView *view, const float rotation[9])
{
    RWallPlane plane = {0};
    if ((!wall->normal[0] && !wall->normal[1] && !wall->normal[2]) || !view->aspect)
        return plane;
    float row[3][3], relative[3];
    for (unsigned a = 0; a < 3; a++) {
        relative[a] = (float)((int64_t)wall->point[a] + view->position[a]) * 0.5f;
        const float scale = a == 1 ? view->aspect * (1.0f / (256 * 4096)) : 1.0f / 4096;
        for (unsigned k = 0; k < 3; k++) row[a][k] = rotation[a * 3 + k] * scale;
    }
    /* Inverse-transpose the normal with the camera's cofactors. Their common
     * determinant cancels from the plane equation (camera is right-handed). */
    float det = 0, d = 0;
    for (unsigned a = 0; a < 3; a++) {
        const float *u = row[(a + 1) % 3], *v = row[(a + 2) % 3];
        const float cross[3] = { u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2],
                                 u[0] * v[1] - u[1] * v[0] };
        for (unsigned k = 0; k < 3; k++) plane.normal[a] += cross[k] * wall->normal[k];
        if (!a)
            for (unsigned k = 0; k < 3; k++) det += cross[k] * row[0][k];
        d += wall->normal[a] * relative[a];
    }
    plane.distance = d * det + plane.normal[2] * (view->distance >> 1);
    return plane;
}

void scene_free(DecodedScene *scene)
{
    free(scene->vram);
    free(scene->meshes);
    free(scene->track_motion);
    free(scene->track_banks);
    free(scene->classic.track_coarse);
    free(scene->draws);
    free(scene->models);
    free(scene->points);
    free(scene->remastered.instances);
    clear_scenery(scene);
    free(scene->classic.instances);
    free(scene->classic.sky_bank);
    free_packets(&scene->classic.retained);
    for (unsigned v=0;v<SCENE_VIEWS_MAX;++v) free_packets(&scene->classic.step[v]);
    free(scene->classic.patches);
    free(scene->previous_poses);
    free(scene->previous_effects);
    free(scene->previous_effect_draws);
    free(scene->effect_cameras);
    free(scene->effects);
    free(scene->step_effect_cameras);
    free(scene->step_effects);
    for (unsigned v = 0; v < SCENE_VIEWS_MAX; ++v) {
        free(scene->remastered.step_contacts[v].planes);
        free(scene->remastered.private_floors[0][v].planes);
        free(scene->remastered.private_floors[1][v].planes);
    }
    free(scene->remastered.overlays);
}
