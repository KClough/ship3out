static void test_wake(void)
{
    static DecodedScene scene;
    Gte gte;
    gte_reset(&gte);
    ShipOrderingTag ot[1074] = {0};
    ShipRenderer r = {.gte = &gte, .ot = ot};
    ClassicGlowView glow = {0};
    SceneView *base = &scene.views[0].view;
    *base = (SceneView){.classic_live = 1, .aspect = 256, .screen = 256, .geometry = {160,120},
                        .position = {16,0,0}, .rotation = {4096,0,0,0,4096,0,0,0,4096}};
    scene.motion.steps = 8;
    SceneRacePlayer *live = &scene.motion.player[0];
    live->view = 1;
    live->camera[0] = 8;
    for (unsigned a = 0; a < 9; ++a) live->camera_rotation[a] = base->rotation[a];

    /* The grid gets only a fan. A later motion sample adds three native
     * glints: two opposite jitters at the same depth, one at the size floor. */
    DecodedEffect pal[8] = {0}, step[4] = {0};
    scene.effects = pal;
    scene.step_effects = step;
    scene.views[0].effects_end = 1;
    scene.step_end[0] = 4;
    pal[0].draw = (SceneEffect){.kind = SCENE_EFFECT_ROAD_GLOW, .space = SCENE_EFFECT_STEPPED,
        .road = {.center = {0,0,2048}, .across = {4096,0,0}, .along = {0,4096,0}, .rgb = {37,21,14}}};
    step[0] = pal[0];
    step[0].draw.space = 0;
    step[0].draw.road.center[0] = 32;
    for (unsigned i = 0; i < 3; ++i)
        step[1+i].draw = (SceneEffect){.kind = SCENE_EFFECT_ROAD_GLINT, .corners = 4,
            .motion_key = SCENE_EFFECT_KEY_GLINT | i, .flags = SCENE_DRAW_TEXTURED | SCENE_DRAW_SEMI,
            .glint = {.center = {0,0,i == 2 ? 4096 : 512}, .size_jitter = i ? -1 : 1},
            .uv = {0x1234,0x5678,0x9abc,0xdef0}, .tpage = 35, .clut = 42, .color = {{43,26,13}}};
    struct { POLY_G3 fan[4]; POLY_FT4 dots[3]; } road;
    r.packets = (void *)&road;
    classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, &glow, &r);
    assert(r.packets == (void *)road.dots && nextPrim(ot + 30) == road.fan + 3);
    assert(road.fan[0].x0 == 161 && road.fan[0].x1 == 1 && road.fan[0].y2 == -40);
    assert(road.fan[0].code == 0x32 && road.fan[0].r0 == 37 && !road.fan[0].r1 && !road.fan[0].r2);
    scene.step_phase = scene.motion.phase = 1;
    for (unsigned redraw = 0; redraw < 2; ++redraw) {
        memset(ot, 0, sizeof ot);
        r.packets = (void *)&road;
        classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, &glow, &r);
        assert(r.packets == (void *)(&road + 1) && road.fan[0].x0 == 165);
        assert(nextPrim(ot + 6) == road.dots + 1 && nextPrim(road.dots + 1) == road.dots);
        assert(nextPrim(ot + 62) == road.dots + 2 && road.dots[2].x1 - road.dots[2].x0 == 4);
        assert(road.dots[0].x0 == 159 && road.dots[0].x1 == 169 && road.dots[1].x0 == 161);
        assert(road.dots[0].code == 0x2e && road.dots[0].r0 == 43 && road.dots[0].b0 == 13);
        assert(road.dots[0].u0 == 0x34 && road.dots[0].v3 == 0xde && road.dots[0].clut == 42 && road.dots[0].tpage == 35);
    }

    /* An empty road step must still draw the PAL wing strip. Turn the ship
     * by a quarter turn and move it; neither change may drag the next ring. */
    scene.step_end[0] = 0;
    scene.views[0].effects_end = 8;
    live->pose = (SceneRacePose){.ship = 1, .origin = {0,0,512}, .position = {32,0,512},
                                 .rotation = {0,-4096,0,4096,0,0,0,0,4096}};
    const int offset[4][2] = {{0,-16},{16,0},{0,16},{-16,0}};
    for (unsigned i = 0; i < 8; ++i) {
        SceneEffect *face = &pal[i].draw;
        *face = (SceneEffect){.kind = SCENE_EFFECT_POLY, .corners = 4, .flags = SCENE_DRAW_SEMI,
            .motion_key = SCENE_EFFECT_KEY_EXHAUST | (SCENE_EXHAUST_TIP1 << 20) | i,
            .color = {{1,2,3},{75,76,77},{4,5,6},{35,36,37}}};
        for (unsigned k = 0; k < 4; ++k) {
            const unsigned point = (i + 1 - (k & 1)) & 3, ring = i / 4 + k / 2;
            face->xyz[k][0] = 16 + offset[point][0] - 32 * (int)ring;
            face->xyz[k][1] = offset[point][1];
            face->xyz[k][2] = ring == 1 && point == 2 ? 768 : 512;
        }
    }
    POLY_G4 wing[8];
    memset(ot, 0, sizeof ot);
    r.packets = (void *)wing;
    classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, &glow, &r);
    assert(r.packets == (void *)(wing + 8) && nextPrim(ot + 17) == wing + 3 && nextPrim(ot + 13) == wing + 7);
    assert(wing[0].code == 0x3a && wing[0].r1 == 75 && wing[0].b3 == 37);
    assert(wing[0].x0 == 180 && wing[0].y0 == 128 && wing[0].x2 == 156 && wing[0].y2 == 120);
    assert(wing[4].x0 == wing[0].x2 && wing[4].x2 == 140);
}
