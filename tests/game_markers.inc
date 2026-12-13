
/* Native MATRIX has two alignment bytes after m, and TrackPoint has three
 * components. Serialize the fields, not the host object and its neighbours. */
static void marker_matrix(FILE *out,const MATRIX *matrix)
{
    for(unsigned row=0;row<3;++row)assert(fwrite(matrix->m[row],2,3,out)==3);
    for(unsigned i=0;i<3;++i)word(out,(u32)matrix->t[i]);
}
static void marker_point(FILE *out,const TrackPoint *point)
{
    word(out,(u32)point->vx);word(out,(u32)point->vy);word(out,(u32)point->vz);
}
static void marker_dump(FILE *out,const RouteMarker *marker,const TrackFace *faces,const Section *section)
{
    marker_matrix(out,&marker->transform);
    word(out,(u32)((const TrackFace *)host(marker->face)-faces));word(out,host(marker->section)==section);
    marker_point(out,&marker->edge_midpoint);
    marker_point(out,&marker->next_midpoint);
    word(out,(u16)marker->state);word(out,(u16)marker->width);
}
static void marker_model_dump(FILE *out,const ObjectHeader *node,const TransformObject *root)
{
    assert(fwrite(node->list.name,16,1,out)==1);
    word(out,node->list.vertex_count);word(out,node->list.unknown_11);
    word(out,(u16)node->list.count);word(out,(u32)node->list.xz_radius);
    assert(fwrite(host(node->list.table),252,1,out)==1);
    assert(fwrite(host(node->list.records),1080,1,out)==1);
    const TransformObject *transform=host(node->transform);
    assert(fwrite(transform,68,1,out)==1);
    word(out,host(transform->parent)==root);word(out,transform->unknown_48);
    word(out,transform->unknown_4c);word(out,node->next==NULL);
}
static unsigned marker_build_cases(FILE *out)
{
    static const s32 modes[]={0,1,7,8,12};
    static const s16 angles[]={-32768,-4097,-1,0,1,1365,4095,32767};
    static const s16 scales[]={-32768,-61,-1,0,1,60,32767};
    unsigned calls=0;
    for(unsigned scenario=0;scenario<256;++scenario){
        arenas();memset(geometry,0xa5,0x6000);bird_dirty(0x3000);
        TrackPoint *points=(TrackPoint *)(geometry+0x100);
        TrackFace *faces=(TrackFace *)(geometry+0x300);
        Circuit *circuit=(Circuit *)(geometry+0x500);memset(circuit,0,sizeof *circuit);
        Section *section=(Section *)(geometry+0x600);memset(section,0,sizeof *section);
        ObjectHeader *node=(ObjectHeader *)(geometry+0x800);memset(node,0xb6,sizeof *node);
        TransformObject *root=(TransformObject *)(geometry+0x900);
        ShipSectionMarker *bonus=(ShipSectionMarker *)(geometry+0xa00);memset(bonus,0x97,8*sizeof *bonus);
        u16 *counter=(u16 *)(geometry+0xb00);*counter=scenario&1?65535:17;
        s16 (*routes)[3]=(s16 (*)[3])(geometry+0xb20);
        const RosterEntry options={.weapons_enabled=(scenario&4)!=0};
        memset(setup,0,sizeof *setup);setup->checkpoints_enabled=(scenario&8)!=0;
        s32 mode=modes[scenario%5];
        for(unsigned f=0;f<2;++f)for(unsigned v=0;v<4;++v){
            s32 x=(s32)f*800+((v==2||v==3)?800:0)+(s32)scenario*19;
            s32 z=(v==1||v==2)?600:0;
            points[f*4+v]=(TrackPoint){x,(x/32)*(s32)(scenario%3)+(z/32)*(s32)(scenario%2),z};
        }
        for(unsigned f=0;f<4;++f){
            memset(&faces[f],0x5b,sizeof faces[f]);
            for(unsigned v=0;v<4;++v)faces[f].point[v]=(f<2?0:4)+v;
            faces[f].flags=0;
        }
        faces[1].flags=1|(scenario&16?2:0)|(scenario&32?8:0)|(scenario&64?0x20:0)|(scenario&128?0x40:0);
        faces[2].flags=(scenario&1?2:0)|(scenario&4?8:0)|(scenario&8?0x20:0)|(scenario&32?0x40:0);
        section->face=0;section->face_count=4;section->route=10+(s16)(scenario%13);
        for(unsigned i=0;i<3;++i){routes[i][0]=(scenario&(16u<<i))?section->route:-1;routes[i][1]=123;routes[i][2]=-456;}
        s16 levels[7];u8 palette[7][4];char name[16];
        static RouteMarker markers[3];static TrackFace *glow[128];
        s32 glow_count=2;
        memset(markers,0xa7,sizeof markers);memset(glow,0,sizeof glow);
        glow[0]=&faces[3];glow[1]=&faces[0];
        circuit->points=points;circuit->faces=faces;circuit->sections=section;
        section->next=section->prev=section;
        asset_bytes(0x8016e190,levels,sizeof levels);asset_bytes(0x80175ec8,palette,sizeof palette);
        asset_bytes(0x8016e1a0,name,sizeof name);
        Gte *live=&gte;
        circuit->point_count=8;circuit->face_count=4;circuit->section_count=1;
        QuadTextureResource *texture=texture_records;memset(texture,0,sizeof *texture);
        texture->header.component_0_or_depth=scenario%3;texture->header.component_2_or_clut=0x250+scenario;
        texture->pixel_x=(s16)(scenario*64);texture->pixel_y=(scenario&1)?256:0;
        s16 uv[8]={17,23,81,23,17,87,81,87};
        if(scenario&4){uv[0]=-17;uv[2]=111;uv[1]=-23;uv[5]=105;}
        memcpy(texture->u_top_left,uv,sizeof uv);
        for(unsigned i=0;i<3;++i){
            markers[i].face=&faces[1];markers[i].section=section;
        }
        for(unsigned i=0;i<8;++i){
            bonus[i].section=section;
        }
        gte_reset(live);
        ShipRouteMarkerMaterial material={texture,31+(u16)scenario,levels,(const u8 (*)[4])palette,name};
        ShipSectionMarkers state={.gte=live,.circuit=circuit,.markers=markers,.glow_faces=glow,.glow_count=&glow_count,
            .game_mode=mode,.strip_glow=(scenario&1)!=0,.white_pads=(scenario&2)!=0,
            .challenge_kind=scenario%3,.bonus_options=&options,.setup=setup};
        ship_route_marker_initialize(live,&markers[0],circuit,&faces[1],section);
        ++calls;marker_dump(out,&markers[0],faces,section);
        s32 count=2;
        count=ship_section_markers_build(&state,section,bonus,count,counter,routes);
        ++calls;word(out,count);word(out,*counter);word(out,glow_count);
        assert(count>=2&&count<=4&&glow_count>=2&&glow_count<=4);
        for(s32 i=0;i<count;++i){word(out,host(bonus[i].section)==section);
            word(out,(u16)bonus[i].kind);assert(fwrite(bonus[i].unused,2,1,out)==1);word(out,bonus[i].value);word(out,bonus[i].timer);}
        for(s32 i=0;i<glow_count;++i)word(out,(u32)((TrackFace *)host(glow[i])-faces));
        for(unsigned i=0;i<3;++i)marker_dump(out,&markers[i],faces,section);
        assert(fwrite(faces,4*sizeof *faces,1,out)==1);
        ship_route_marker_model(&markers[0],node,ship_temp_heap,root,&material);
        ++calls;marker_model_dump(out,node,root);
        for(unsigned i=0;i<4;++i){
            ship_route_marker_vertices(&markers[0],&node->list,angles[(scenario+i)%8],scales[(scenario+i)%7]);
            ++calls;assert(fwrite(host(node->list.table),252,1,out)==1);
        }
        markers[0].state=(s16)(scenario&1?65534:0);
        for(unsigned i=0;i<4;++i){
            ship_route_marker_animate(&markers[0],&node->list,&material);
            ++calls;word(out,(u16)markers[0].state);
            assert(fwrite(host(node->list.records),1080,1,out)==1);assert(fwrite(faces,4*sizeof *faces,1,out)==1);
        }
        for(unsigned i=0;i<32;++i){word(out,gte_read_data(live,i));word(out,gte_read_ctrl(live,i));}
    }
    printf("route marker construction: %u original/native calls, complete faces, gates, mesh records and GTE\n",calls);
    return calls;
}
