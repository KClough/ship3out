static void test_billboards(void)
{
    static DecodedScene scene;
    scene.previous = true;
    scene.motion.steps = 8;
    scene.motion.phase = 4;
    DecodedView *view = scene.views;
    view->view = (SceneView){.aspect=256, .screen=256, .geometry={160,120}, .position={20,0,0},
        .rotation={4096,0,0,0,4096,0,0,0,4096}, .classic_live=1};
    scene.previous_views[0].view = view->view;
    scene.previous_views[0].view.position[0] = 100;
    SceneRacePlayer *eye = scene.motion.player;
    eye->view = 1;
    eye->camera[0] = 12;
    eye->camera_rotation[0] = eye->camera_rotation[4] = eye->camera_rotation[8] = 4096;
    Gte gte;
    gte_reset(&gte);
    ShipOrderingTag ot[1074] = {0};
    ClassicGlow glow = {0};
    struct { POLY_G3 fan[4]; POLY_FT4 boards[49]; } packets;
    POLY_FT4 *out = packets.boards;
    ShipRenderer r = {.gte=&gte, .ot=ot, .width=319, .height=239, .packets=(void *)out};
    DecodedEffect draws[49] = {0};
    scene.effects = draws;
    draws[0].draw = (SceneEffect){.kind=SCENE_EFFECT_BILLBOARD, .corners=4, .flags=SCENE_DRAW_TEXTURED,
        .space=SCENE_EFFECT_HALF, .billboard={.anchor={20,0,512}, .width=32, .height=16, .captured_aspect=256},
        .color={{100,80,60}}, .uv={0x1203,0x1208,0x1903,0x1908}, .tpage=37, .clut=42};
    /* One sweeping light is halfway between two world anchors. The other
     * just wrapped and must not blend from the previous sweep. */
    draws[1] = draws[0];
    draws[1].draw.flags |= SCENE_DRAW_SEMI;
    draws[1].draw.motion_key = SCENE_EFFECT_KEY_MARKER | 7u;
    draws[1].draw.billboard.anchor[0] = 52;
    draws[2] = draws[1];
    draws[2].draw.motion_key++;
    DecodedEffect old = draws[1];
    old.draw.billboard.anchor[0] = 100;
    EffectPose pose = {old.draw.motion_key, 0};
    scene.previous_effects = &pose;
    scene.previous_effect_draws = &old;
    scene.effect_pose_end[1] = 1;
    view->effects_end = 3;
    classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, glow.view, &r);
    assert(r.packets == (void *)(out+3) && nextPrim(ot+8) == out+2 && nextPrim(out+2) == out+1);
    assert(out[0].x0 == 158 && out[1].x0 == 166 && out[2].x0 == 174);
    assert(out[0].code == 0x2c && out[1].code == 0x2e && out[1].g0 == 80 && out[1].tpage == 37 &&
           out[1].clut == 42 && out[1].u3 == 8 && out[1].v3 == 25);

    /* The anchor stays centered while the native rectangular shape turns. */
    eye->camera[0] = 0;
    eye->camera_rotation[0] = eye->camera_rotation[4] = 0;
    eye->camera_rotation[1] = 4096;
    eye->camera_rotation[3] = -4096;
    view->effects_end = 1;
    r.packets = (void *)out;
    classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, glow.view, &r);
    assert(out[0].x0 == 164 && out[0].y0 == 128 && out[0].x1 == 164 && out[0].y1 == 112);
    eye->camera_rotation[0] = eye->camera_rotation[4] = 4096;
    eye->camera_rotation[1] = eye->camera_rotation[3] = 0;
    for (unsigned i = 1; i < 49; ++i) draws[i] = draws[0];
    view->effects_end = 49;
    draws[48].draw.billboard.anchor[0] = 400;
    r.packets = (void *)out;
    classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, glow.view, &r);
    assert(r.packets == (void *)(out+48));
    /* The 49th becomes visible only in the live eye. Retail drops the batch. */
    eye->camera[0] = -100;
    r.packets = (void *)out;
    classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, glow.view, &r);
    assert(r.packets == (void *)out);
    /* Full can expose more than 48 static lights. A second batch must not
     * erase the first or reuse its material. */
    view->view.classic_full = 1;
    draws[48].draw.tpage = 23;
    classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, glow.view, &r);
    assert(r.packets == (void *)(out+49) && nextPrim(ot+8) == out+48 && nextPrim(out+48) == out+47);
    assert(out[48].tpage == 23 && out[47].tpage == 37 && out[48].x0 > out[47].x0);
    view->view.classic_full = 0;
    r.packets = (void *)out;
    eye->camera[0] = 0;

    /* A truncated burst still follows its owner without collapsing into
     * the core. A different lifetime in the same slot cannot pull it along. */
    const uint32_t owner = SCENE_OWNER_WEAPON | 0x8243u;
    const uint32_t key = (owner & 0xffffu) << 6;
    SceneRaceWeapon *shot = &scene.motion.weapon[3];
    *shot = (SceneRaceWeapon){owner, {64,0,512}};
    view->effects_end = 1;
    draws[0].draw.motion_key = SCENE_EFFECT_KEY_WEAPON | key | 5u;
    draws[0].draw.billboard.anchor[0] = 60;
    draws[0].draw.billboard.origin[0] = 32;
    draws[0].draw.billboard.origin[2] = 512;
    classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, glow.view, &r);
    assert(out[0].x0 == 188);
    shot->owner += 32;
    r.packets = (void *)out;
    classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, glow.view, &r);
    assert(out[0].x0 == 172);

    /* Flight reports the shot above the road. Both native fan and core
     * are drawn on its captured floor, in their respective OT buckets. */
    *shot = (SceneRaceWeapon){owner, {32,100,512}};
    view->effects_end = 5;
    const int32_t rim[4][3] = {{4,16,512},{20,16,496},{36,16,512},{20,16,528}};
    for (unsigned i = 0; i < 4; ++i) {
        SceneEffect *f = &draws[i].draw;
        *f = (SceneEffect){.kind=SCENE_EFFECT_POLY, .corners=3, .space=SCENE_EFFECT_DECAL,
            .motion_key=SCENE_EFFECT_KEY_WEAPON | key | (36u+i), .xyz={{20,16,512}}, .color={{15,45,60}}};
        memcpy(f->xyz[1], rim[i], sizeof rim[i]);
        memcpy(f->xyz[2], rim[(i+1)&3], sizeof rim[i]);
    }
    draws[0].draw.xyz[3][1] = 16;
    draws[1].draw.xyz[3][1] = 4096;
    draws[4].draw.motion_key = SCENE_EFFECT_KEY_PLASMA | key | 32u;
    draws[4].draw.billboard.anchor[1] = 16;
    r.packets = (void *)&packets;
    classic_models_submit(&scene, 0, 1, false, (ClassicDrawPackets){0}, glow.view, &r);
    assert(r.packets == (void *)(out+1) && nextPrim(ot+6) == packets.fan+3 && nextPrim(ot+8) == out);
    assert(packets.fan[0].code == 0x32 && packets.fan[0].g0 == 45 && packets.fan[0].x0 == 176 &&
           packets.fan[0].y0 == 128 && packets.fan[0].x1 == 168 && packets.fan[3].x2 == 168);
    assert(out[0].x0 == 168 && out[0].y0 == 132);
}
