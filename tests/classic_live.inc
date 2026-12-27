/* Decode real run boundaries, relink twice, then replace the entire pool
 * with an empty step. The retained overlays must not move cumulatively. */
static void test_live_packets(void)
{
    static DecodedScene scene;
    scene.vram=calloc(SCENE_VRAM_W*SCENE_VRAM_H,sizeof *scene.vram);
    assert(scene.vram);
    char error[160];
    const SceneField field={.head={SCENE_FIELD,0,sizeof field},.serial=1,.generation=1,.views=1,
                            .display={0,0,320,240}};
    const SceneRaceMotion motion={.head={SCENE_RACE_MOTION,0,sizeof motion},.steps=8,
        .player={{.view=1,.camera_rotation={4096,0,0,0,4096,0,0,0,4096}}},
        .opponent={[1]={.ship=2,.origin={0,0,1024},.position={0,0,1024},
                        .rotation={4096,0,0,0,4096,0,0,0,4096}}}};
    struct Pool { SceneHeader head; uint32_t tile[4]; };
    struct {
        SceneField field;
        SceneEffectCamera lens;
        SceneOverlay marker, arrow;
        struct { SceneHeader head; uint32_t marker[10], arrow[5]; } overlay;
        struct Pool pool;
        SceneView view;
        SceneRaceMotion motion;
    } base={.field=field,
        .lens={.head={SCENE_EFFECT_CAMERA,0,sizeof(SceneEffectCamera)},.screen=256},
        .marker={.head={SCENE_ANCHORED_OVERLAY,0,sizeof(SceneOverlay)},.corners=4,.target_ship=2,
                 .flags=SCENE_DRAW_TEXTURED,.anchor={0,0,1024},.xy={{-4,0},{4,0},{-4,8},{4,8}}},
        .arrow={.head={SCENE_ANCHORED_OVERLAY,0,sizeof(SceneOverlay)},.corners=3,.target_ship=2,
                .anchor={0,-256,1024},.xy={{-16,-9},{16,-9},{0,8}}},
        .overlay={.head={SCENE_CLASSIC_RUN,SCENE_CLASSIC_MIDDLE<<11,sizeof base.overlay},
            .marker={9|(SCENE_PATCH_ANCHOR<<8),0x2e112233,0,0x32107654,0,0x98761234},
            .arrow={4|(SCENE_PATCH_INDICATOR<<8)|(1u<<16),0x2000a5ff}},
        .pool={.head={SCENE_CLASSIC_RUN,(SCENE_CLASSIC_POOL<<11)|7,sizeof(struct Pool)},
               .tile={3,0x62403020,0x00500040,0x00030002}},
        .view={.head={SCENE_VIEW,0,sizeof(SceneView)},.screen=256,.aspect=256,.geometry={160,120},
               .classic_live=1,.rotation={4096,0,0,0,4096,0,0,0,4096}},.motion=motion};
    assert(scene_read(&scene,(void *)&base,sizeof base,0,error,sizeof error));
    Gte gte;
    gte_reset(&gte);
    ShipOrderingTag ot[SCENE_CLASSIC_BUCKETS]={0};
    ClassicGlow glow={0};
    ShipRenderer r={.gte=&gte,.ot=ot};
    ClassicDrawPackets packets={0};
    size_t retained_cap=0,step_cap=0;
    assert(classic_bind_packets(&packets.retained,&retained_cap,&scene.classic.retained));
    classic_models_submit(&scene,0,1,false,packets,glow.view,&r);
    const TILE *tile=nextPrim(ot+7);
    assert(tile && tile->x0==64 && tile->y0==80 && tile->code==0x62);
    struct { SceneField field; SceneStepView step; struct Pool pool; SceneRaceMotion motion; } step={
        field,{{SCENE_STEP_VIEW,0,sizeof(SceneStepView)},0,1},base.pool,motion};
    step.pool.tile[2]+=5;
    step.motion.phase=1;
    step.motion.player[0].camera[0]=8;
    step.motion.opponent[1].position[0]=24;
    assert(scene_read(&scene,(void *)&step,sizeof step,0,error,sizeof error));
    assert(classic_bind_packets(&packets.step,&step_cap,&scene.classic.step[0]));
    for (unsigned repeat=0;repeat<2;++repeat) {
        memset(ot,0,sizeof ot);
        classic_models_submit(&scene,0,1,false,packets,glow.view,&r);
        tile=nextPrim(ot+7);
        assert(tile && tile->x0==69 && tile->w==2 && tile->h==3 && !nextPrim(tile));
        const POLY_FT4 *marker=nextPrim(ot);
        assert(marker && marker->x0==164 && marker->x3==172 && marker->y3==128);
        assert(marker->clut==0x3210 && marker->tpage==0x9876 && marker->code==0x2e);
        const POLY_F3 *arrow=nextPrim(marker);
        assert(arrow && arrow->x0==136 && arrow->x1==200 && arrow->y2==72 && !nextPrim(arrow));
    }
    struct { SceneField field; SceneStepView step; SceneRaceMotion motion; } empty={field,step.step,step.motion};
    empty.step.phase=empty.motion.phase=2;
    empty.motion.opponent[1].position[2]=512;
    assert(scene_read(&scene,(void *)&empty,sizeof empty,0,error,sizeof error));
    memset(ot,0,sizeof ot);
    classic_models_submit(&scene,0,1,false,packets,glow.view,&r);
    assert(!nextPrim(ot+7));
    const POLY_FT4 *marker=nextPrim(ot);
    const POLY_F3 *arrow=nextPrim(marker);
    assert(marker->x0==172 && arrow->x0==arrow->x1 && arrow->y0==arrow->y2);
    free(packets.retained);
    free(packets.step);
    scene_free(&scene);
}
