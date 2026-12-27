static void test_instruments(void)
{
    static DecodedScene scene;
    scene.vram=calloc(SCENE_VRAM_W*SCENE_VRAM_H,sizeof *scene.vram);
    assert(scene.vram);
    struct {
        SceneField field;
        SceneOverlay bar, cap;
        SceneHudDigits lap, check, speed;
        struct { SceneHeader head; uint32_t packet[5][10]; } run;
        SceneView view;
        SceneRaceMotion motion;
    } base={
        .field={.head={SCENE_FIELD,0,sizeof(SceneField)},.serial=1,.generation=1,.views=1,.display={0,0,320,240}},
        .bar={.head={SCENE_OVERLAY,0,sizeof(SceneOverlay)},.corners=4,.space=SCENE_OVERLAY_GAUGE,
              .flags=SCENE_DRAW_TEXTURED,.gauge={SCENE_GAUGE_ENERGY,80,20}},
        .lap={.head={SCENE_HUD_DIGITS,0,sizeof(SceneHudDigits)},.flags=SCENE_DRAW_TEXTURED,.height=8,
              .source=SCENE_HUD_RACE_CLOCK,.format=SCENE_HUD_LAP,.value=5999,.x=11,
              .glyph={[0]={2,8,3},[1]={10,9,2},[2]={16,8,3},[11]={32,8,1}}},
        .run={.head={SCENE_CLASSIC_RUN,SCENE_CLASSIC_MIDDLE<<11,sizeof base.run},.packet={
            {9|(SCENE_PATCH_GAUGE<<8),0x2e808080,10,0,30,0,10,0,30},
            {9|(SCENE_PATCH_GAUGE<<8)|(1u<<16),0x2e808080,30,0,46,0,30,0,46},
            {9|(SCENE_PATCH_DIGIT<<8)|(16u<<16),0x2c808080,0,0x12340000,0,0x43210000},
            {9|(SCENE_PATCH_DIGIT<<8)|(25u<<16),0x2c808080},
            {9|(SCENE_PATCH_DIGIT<<8)|(2u<<14)|(32u<<16),0x2c808080}}},
        .view={.head={SCENE_VIEW,0,sizeof(SceneView)},.screen=256,.aspect=256,.geometry={160,120},
               .classic_live=1,.rotation={4096,0,0,0,4096,0,0,0,4096}},
        .motion={.head={SCENE_RACE_MOTION,0,sizeof(SceneRaceMotion)},.steps=8}
    };
    base.cap=base.bar;
    base.cap.gauge.index+=SCENE_GAUGES;
    base.check=base.lap;
    base.check.source=SCENE_HUD_CHECK_CLOCK;
    base.check.format=SCENE_HUD_FRACTION;
    base.check.value=1;
    base.speed=base.lap;
    base.speed.source=SCENE_HUD_SPEED;
    base.speed.format=SCENE_HUD_DECIMAL;
    base.speed.value=99999;
    char error[160];
    assert(scene_read(&scene,(void *)&base,sizeof base,0,error,sizeof error));
    Gte gte;
    gte_reset(&gte);
    ShipOrderingTag ot[SCENE_CLASSIC_BUCKETS]={0};
    ClassicGlow glow={0};
    ShipRenderer r={.gte=&gte,.ot=ot};
    /* HUD ownership is independent of the active camera. */
    SceneRacePlayer *owner=&scene.motion.player[1];
    owner->hud_view=1;
    owner->gauges[SCENE_GAUGE_ENERGY]=0.75f;
    owner->clock_advance=2;
    owner->speed_hundredths=100002;
    ClassicDrawPackets packets={0};
    size_t capacity=0;
    assert(classic_bind_packets(&packets.retained,&capacity,&scene.classic.retained));
    classic_models_submit(&scene,0,1,false,packets,glow.view,&r);
    const POLY_FT4 *bar=nextPrim(ot), *cap=nextPrim(bar), *lap=nextPrim(cap);
    const POLY_FT4 *check=nextPrim(lap), *leading=nextPrim(check), *speed=nextPrim(leading);
    assert(leading->x0==10 && leading->u0==10);
    assert(bar->x0==10 && bar->x3==70 && cap->x0==70 && cap->x3==86);
    assert(lap->u0==10 && lap->v0==9 && lap->u3==13 && lap->v3==17);
    assert(lap->clut==0x1234 && lap->tpage==0x4321 && check->u0==2);
    /* 1000.02: slot six follows the narrow 1, four zeros and a period. */
    assert(speed->u0==16 && speed->x0==52 && speed->x3==59);
    const POLY_FT4 *last=nextPrim(speed);
    assert(last->x0==last->x3);
    owner->speed_hundredths=1000002;
    memset(ot,0,sizeof ot);
    classic_models_submit(&scene,0,1,false,packets,glow.view,&r);
    assert(last->u0==16 && last->x0==60 && last->x3==67);
    owner->hud_view=0;
    memset(ot,0,sizeof ot);
    classic_models_submit(&scene,0,1,false,packets,glow.view,&r);
    assert(bar->x3==30 && cap->x0==30 && check->u0==10);
    assert(speed->x0==speed->x3 && speed->y0==speed->y3);
    assert(!memcmp(scene.classic.retained.packets+scene.classic.patches[0].offset,
                   scene.classic.patches[0].original,9*sizeof(uint32_t)));
    free(packets.retained);
    scene_free(&scene);
}
