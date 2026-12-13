#include "classic_models.h"
#include "classic_camera.h"
#include "../r/scene_pose.h"
#include "classic_ot.h"

void classic_models_submit(const RScene *scene, unsigned v, double blend, bool trackside, ShipRenderer *r)
{
    const RView *view = &scene->views[v];
    size_t run=trackside ? view->runs_end : view->runs_first;
    if (view->classic_first == view->classic_end && run==view->runs_end) return;
    const SceneView *camera;
    SceneView scratch;
    double t=scene_camera_blend(scene,blend);
    const float *live_eye = classic_sample_camera(scene,v,&t,&scratch,&camera);
    if (t==1) blend=1;
    RResolvedView delta[2];
    if (live_eye && !trackside) {
        resolved_camera_delta(delta,&view->view,camera,live_eye);
        if (scene->previous) resolved_camera_delta(delta+1,&scene->previous_views[v].view,camera,live_eye);
    }
    classic_set_camera(r,camera,live_eye);
    bool world_matrix=true;
    int16_t morph[SCENE_MODEL_VERTICES/2][6];
    ShipModelVertex xy[SCENE_MODEL_VERTICES];
    for (size_t at=view->classic_first;;) {
        while (run<view->runs_end && scene->classic_runs[run].model_at<=at) {
            const RClassicRun *layer=&scene->classic_runs[run++];
            if (layer->stage==SCENE_CLASSIC_MIDDLE) classic_link_run(scene,layer,r->ot);
        }
        if (at==view->classic_end) break;
        const SceneClassicInstance *inst = (const void *)(scene->classic_instances+at);
        const SceneInstance *obj = &inst->pose;
        at += obj->head.bytes;
        if ((obj->mode == SCENE_MODEL_WORLD) != trackside) continue;
        const SceneClassicBasis *basis = (const void *)(inst+1);
        const uint8_t *p = (const void *)(basis+inst->has_world);
        ShipModel model = {.vertex_count=inst->inline_vertices,.primitive_count=inst->primitives};
        if (inst->inline_vertices) {
            model.vertices=(int16_t (*)[6])(void *)p;
            p+=(inst->inline_vertices+1)/2*sizeof *model.vertices;
        } else {
            const RModel *mesh=&scene->models[obj->mesh];
            model.vertices=(int16_t (*)[6])(void *)(scene->points+mesh->first);
            model.vertex_count=mesh->count;
        }
        model.primitives=p;
        ShipModelSettings settings = {.depth_bias=inst->depth_bias,.color=inst->tint,.override_color=inst->tinted};
        if (obj->mode == SCENE_MODEL_WORLD) {
            if (!world_matrix) classic_set_camera(r,camera,live_eye);
            world_matrix=true;
            settings.track_space=true;
            for (unsigned a=0; a<3; ++a) settings.translation[a]=(uint32_t)camera->position[a]+(uint32_t)obj->translation[a];
            ship_renderer_model(r,&model,xy,&settings);
            continue;
        }
        const unsigned slot = obj->owner-SCENE_OWNER_SHIP;
        const bool ship = slot < SCENE_SHIP_COUNT*4;
        const unsigned shell = obj->owner-SCENE_OWNER_SHIP_EFFECT;
        const unsigned trail = obj->owner-SCENE_OWNER_TRAIL;
        const SceneRacePose *live = ship ? r_scene_live_pose(&scene->motion,slot/4) :
            shell < SCENE_SHIP_COUNT*2 ? r_scene_live_pose(&scene->motion,shell/2) :
            trail < SCENE_SHIP_COUNT ? r_scene_live_pose(&scene->motion,trail) : NULL;
        SceneInstance oriented;
        if (inst->has_world && scene->motion.steps > 1 && (live || (obj->owner>>16)==(SCENE_OWNER_WEAPON>>16))) {
            oriented=*obj;
            oriented.mode=SCENE_MODEL_ORIENTED;
            memcpy(oriented.rotation,basis->rotation,sizeof oriented.rotation);
            memcpy(oriented.translation,basis->position,sizeof oriented.translation);
            obj=&oriented;
        }
        ShipModelMatrix matrix;
        MATRIX m;
        if (obj->mode == SCENE_MODEL_RESOLVED && !live_eye && (!scene->previous || blend >= 1)) {
            memcpy(m.m,obj->rotation,sizeof obj->rotation);
            memcpy(matrix.translation,obj->translation,sizeof matrix.translation);
        } else {
            ModelPose pose;
            pose_model(&pose,scene,camera,obj,live,live_eye ? delta : NULL,blend,ship);
            if (pose.previous != UINT32_MAX) {
                /* Only the bird morphs between two resident meshes. Keep its
                 * scratch packed so Classic clipping sees the very same points. */
                const int16_t *prev = scene->points[pose.previous];
                const int16_t *now = scene->points[pose.first];
                for (unsigned i=0; i<(model.vertex_count+1)/2*6; ++i)
                    morph[i/6][i%6]=(int16_t)SDL_roundf(prev[i]+(now[i]-prev[i])*pose.blend);
                model.vertices=morph;
            }
            for (unsigned a=0; a<3; ++a) {
                for (unsigned k=0; k<4; ++k) {
                    double x=0;
                    if (pose.flags & POSE_RESOLVED) x=pose.row[a][k]*2;
                    else {
                        for (unsigned j=0;j<3;++j) x+=(live_eye ? live_eye[3*a+j] : camera->rotation[3*a+j])*pose.row[j][k];
                        x*= (a==1 ? camera->aspect/256.0 : 1)*(2.0/4096);
                        if (a==2 && k==3) x+=camera->distance;
                    }
                    if (k==3) matrix.translation[a]=(int32_t)SDL_round(x);
                    else m.m[a][k]=(int16_t)SDL_round(x*4096);
                }
            }
        }
        for (unsigned i=0;i<5;++i) matrix.rotation[i]=ship_matrix_rotation_word(&m,i);
        model.matrix=&matrix;
        world_matrix=false;
        ship_renderer_model(r,&model,xy,&settings);
    }
}
