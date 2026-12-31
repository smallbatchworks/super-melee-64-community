static unsigned smb_hard_land_test_tick;
static unsigned smb_slide_jump_fixture,smb_ship_fixture;
/* Opt-in fixtures still use real native input, SM64 objects and boss actions. */
static unsigned interaction_tick,carry_tick;
static struct Object* interaction_object;
static int interaction_placed;
static unsigned launch_test_frame;
static unsigned smb_carry_capture_tag;
unsigned smb_host_carry_capture(void){
    if(getenv("SMB_SMOKE")&&getenv("SMB_ENTRY_CAPTURE")){
        static unsigned last=~0u,count;if(last!=(unsigned)gGlobalTimer){last=gGlobalTimer;count++;}return count<=100?700+count:0;
    }
    return smb_carry_capture_tag;
}
static int smb_entry_roster_test(struct MarioState* m,const char* test){
    if(strcmp(test,"entry-roster"))return 0;
    static const unsigned roster[]={8,2,0,1,4,5,6,19,11,12,14,13,16,17,15,10,7,9,18,21,22,20,24,3,25,23,34,35,36,37,38,39,40};
    static unsigned phase,tick,landed;
    int alts=getenv("SMB_ENTRY_TAIL_ALTS")!=NULL;unsigned count=alts?7:33;
    if(frames<25)return 1;
    if(phase==count){fprintf(stderr,"SMB ENTRY SUITE COMPLETE forms=%u alts=%d\nSMB HOST SMOKE COMPLETE frames=%u\nSMB HOST EMBED COMPLETE native_ticks=%u\n",count,alts,frames,snapshot.reserved);smb_host_shutdown();exit(0);}
    tick++;
    if(tick==1){
        embedded_celebrate(0,NULL);if(embedded_switch(alts?40:roster[phase],alts?phase:0)){fprintf(stderr,"SMB HOST FAIL entry switch\n");exit(2);}
        m->pos[0]=-1328;m->pos[2]=4664;m->pos[1]=find_floor(m->pos[0],1000,m->pos[2],&m->floor)+3;m->floorHeight=m->pos[1]-3;
        memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);active=0;landed=0;
    }
    if(tick==8){m->pos[1]=m->floorHeight+200;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;m->faceAngle[1]=0x4000;set_mario_action(m,ACT_SPAWN_NO_SPIN_AIRBORNE,0);active=0;fprintf(stderr,"SMB ENTRY BEGIN phase=%u external=%u costume=%u\n",phase,alts?40:roster[phase],alts?phase:0);}
    if(tick>12&&m->action==ACT_IDLE&&active&&snapshot.grounded){
        if(!landed){fprintf(stderr,"SMB ENTRY LANDED phase=%u tick=%u motion=%u ground=%u\n",phase,tick,snapshot.motion,snapshot.grounded);landed=1;}
        if(snapshot.motion>=29&&snapshot.motion<=31){fprintf(stderr,"SMB HOST FAIL entry settled fall\n");exit(2);}
    }
    if(tick==65){if(!landed){fprintf(stderr,"SMB HOST FAIL entry did not settle phase=%u action=%08x\n",phase,m->action);exit(2);}phase++;tick=0;}
    return 1;
}
static int smb_repair3_test(struct MarioState* m,const char* test) {
    if(strncmp(test,"repair3-",8))return 0;
    static unsigned tick;static struct Object* prop;
    if(frames<30)return 1;tick++;
    if(tick==1){
        m->pos[0]=-1328;m->pos[2]=4664;m->pos[1]=find_floor(m->pos[0],1000,m->pos[2],&m->floor)+3;m->floorHeight=m->pos[1]-3;
        memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);active=0;
    }
    if(!strcmp(test,"repair3-carry-jump")) {
        if(tick==8){prop=spawn_object_abs_with_rot(gMarioObject,0,MODEL_BREAKABLE_BOX_SMALL,bhvBreakableBoxSmall,-1328,260,4584,0,0,0);prop->parentObj=prop;prop->oInteractType=INTERACT_GRABBABLE;prop->oFlags|=OBJ_FLAG_HOLDABLE;
            m->usedObj=m->interactObj=prop;mario_grab_used_object(m);set_mario_action(m,ACT_HOLD_IDLE,0);active=0;world_carry=1;}
        if(tick>=15&&tick<85){m->input=INPUT_NONZERO_ANALOG;m->intendedMag=24;m->intendedYaw=0x4000;}
        if(tick==30||tick==65)m->input|=INPUT_A_PRESSED;
        if(tick==105)m->input|=INPUT_B_PRESSED;
        if(tick==29||tick==34||tick==39||tick==44||tick==69||tick==115)smb_carry_capture_tag=400+tick;
        if(tick%2==0)fprintf(stderr,"SMB REPAIR3 CARRY tick=%u held=%d action=%08x pos=%.3f,%.3f,%.3f vy=%.3f\n",tick,m->heldObj!=NULL,m->action,m->pos[0],m->pos[1],m->pos[2],m->vel[1]);
    } else if(!strcmp(test,"repair3-shell")) {
        if(tick==8){prop=spawn_object_abs_with_rot(gMarioObject,0,MODEL_KOOPA_SHELL,bhvKoopaShell,-1328,260,4664,0,0,0);m->usedObj=m->interactObj=prop;m->riddenObj=prop;prop->oInteractStatus=INT_STATUS_INTERACTED;
            set_mario_action(m,ACT_RIDING_SHELL_GROUND,0);m->forwardVel=35;active=0;}
        if(tick>=10&&tick<80){m->input=INPUT_NONZERO_ANALOG;m->intendedMag=32;m->intendedYaw=0x4000;}
        if(tick==30)m->input|=INPUT_A_PRESSED;
        if(tick==90)m->input|=INPUT_Z_PRESSED;
        if(tick==25||tick==35||tick==45||tick==65)smb_carry_capture_tag=600+tick;
        if(tick%2==0)fprintf(stderr,"SMB REPAIR3 SHELL tick=%u riding=%d action=%08x pos=%.3f,%.3f,%.3f\n",tick,m->riddenObj!=NULL,m->action,m->pos[0],m->pos[1],m->pos[2]);
    }
    return 1;
}
static int smb_repair2_test(struct MarioState* m,const char* test) {
    if(strncmp(test,"repair2-",8))return 0;
    static unsigned tick,phase;static struct Object* prop;
    if(frames<30)return 1;
    tick++;
    if(!phase) {
        m->pos[0]=-1328;m->pos[1]=263;m->pos[2]=4664;m->floorHeight=find_floor(m->pos[0],400,m->pos[2],&m->floor);
        memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);active=0;phase=1;
    }
    if(!strcmp(test,"repair2-post-real")) {
        if(!prop)for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){struct Object* post=&gObjectPool[i];if((post->activeFlags&ACTIVE_FLAG_ACTIVE)&&post->behavior==segmented_to_virtual(bhvWoodenPost)&&post->parentObj!=post){prop=post;break;}}
        if(prop&&tick==1){m->pos[0]=prop->oPosX-135;m->pos[2]=prop->oPosZ;m->pos[1]=find_floor(m->pos[0],prop->oHomeY+300,m->pos[2],&m->floor)+3;m->floorHeight=m->pos[1]-3;active=0;}
        m->invincTimer=1000;
        if(tick%10==0&&prop)fprintf(stderr,"SMB REPAIR POST tick=%u offset=%.1f hidden=%d fighter=%.1f,%.1f,%.1f post=%.1f,%.1f,%.1f\n",tick,prop->oWoodenPostOffsetY,!!(prop->header.gfx.node.flags&GRAPH_RENDER_INVISIBLE),m->pos[0],m->pos[1],m->pos[2],prop->oPosX,prop->oHomeY,prop->oPosZ);
        return 1;
    }
    if(!strcmp(test,"repair2-star-freeze")) {
        if(tick==10) {
            extern struct Object* spawn_default_star(f32,f32,f32);
            struct Object* saved=gCurrentObject;
            prop=spawn_object(gMarioObject,MODEL_GOOMBA,bhvGoomba);gCurrentObject=prop;
            spawn_default_star(m->pos[0]+250,m->pos[1]+200,m->pos[2]);gCurrentObject=saved;
            fprintf(stderr,"SMB REPAIR STAR initiated=1\n");
        }
    } else if(!strcmp(test,"repair2-stomp")) {
        if(tick==10){prop=spawn_object_abs_with_rot(gMarioObject,0,MODEL_GOOMBA,bhvGoomba,-1328,260,4664,0,0,0);prop->parentObj=prop;}

        if(tick%2==0)fprintf(stderr,"SMB REPAIR STOMP tick=%u y=%.3f vy=%.3f motion=%u ground=%u\n",tick,m->pos[1],m->vel[1],snapshot.motion,snapshot.grounded);
    } else if(!strcmp(test,"repair2-bomb")) {
        if(tick==10){prop=spawn_object_abs_with_rot(gMarioObject,0,MODEL_BLACK_BOBOMB,bhvBobomb,-1328,260,4584,0,0,0);prop->parentObj=prop;}
        if(tick==15){m->usedObj=m->interactObj=prop;mario_grab_used_object(m);set_mario_action(m,ACT_HOLD_IDLE,0);active=0;world_carry=1;}
        if(tick==25)prop->oBobombFuseTimer=148;
        if(m->heldObj){m->input=INPUT_NONZERO_ANALOG;m->intendedMag=24;m->intendedYaw=0x4000;}
        if(tick%2==0)fprintf(stderr,"SMB REPAIR BOMB tick=%u held=%d fuse=%d percent=%.2f action=%08x ground=%u y=%.3f\n",tick,m->heldObj!=NULL,prop?prop->oBobombFuseTimer:0,snapshot.percent,m->action,snapshot.grounded,m->pos[1]);
    }
    return 1;
}
static int smb_repair4_test(struct MarioState* m,const char* test) {
    if(strncmp(test,"repair4-",8))return 0;
    if(frames<30)return 1;static unsigned t;t++;
    static struct Object* o;static int old_health;
    if(!strcmp(test,"repair4-camera")) {
        unsigned phase=(t-1)/100;if(phase>=3)return 1;
        m->invincTimer=1000;
        if(t==1)for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++)if(gObjectPool[i].behavior==segmented_to_virtual(bhvWhompKingBoss))gObjectPool[i].activeFlags=0;
        if(t%100==50)smb_carry_capture_tag=900+phase;
        if(t%100==1){float area=-1,point[3]={0};int found=0;
            for(int i=0;i<gSurfacesAllocated;i++){
#ifdef SMB_COOP_CAMPAIGN
                struct Surface* f=smb_coop_surface(i);if(!f)continue;
#else
                struct Surface* f=&sSurfacePool[i];
#endif
                if(f->normal.y<.95f||f->object)continue;
                float y=(f->vertex1[1]+f->vertex2[1]+f->vertex3[1])/3.f;
                if(y<(phase==0?-1000:phase==1?1500:3000)||y>(phase==0?1500:phase==1?3000:20000))continue;
                float cross=fabsf((f->vertex2[0]-f->vertex1[0])*(float)(f->vertex3[2]-f->vertex1[2])-(f->vertex2[2]-f->vertex1[2])*(float)(f->vertex3[0]-f->vertex1[0]));
                if(cross>area){area=cross;found=1;point[0]=(f->vertex1[0]+f->vertex2[0]+f->vertex3[0])/3.f;point[1]=y+3;point[2]=(f->vertex1[2]+f->vertex2[2]+f->vertex3[2])/3.f;}
            }
            if(!found){fprintf(stderr,"SMB HOST FAIL fortress tier fixture phase=%u\n",phase);exit(2);}
            memcpy(m->pos,point,sizeof point);memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);active=0;
            fprintf(stderr,"SMB WF TIER phase=%u position=%.1f,%.1f,%.1f\n",phase,point[0],point[1],point[2]);
        }
        return 1;
    }
    if(strstr(test,"whomp")) {
        if(t==1){
            const BehaviorScript* behavior=segmented_to_virtual(!strcmp(test,"repair4-whomp-small")?bhvSmallWhomp:bhvWhompKingBoss);
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++)if((gObjectPool[i].activeFlags&ACTIVE_FLAG_ACTIVE)&&gObjectPool[i].behavior==behavior){o=&gObjectPool[i];break;}
            if(!o){fprintf(stderr,"SMB HOST FAIL real Whomp fixture missing\n");exit(2);}
            o->oCollisionDistance=4000;
            m->pos[0]=o->oPosX+600;m->pos[2]=o->oPosZ;m->pos[1]=o->oPosY+3;active=0;}
        if(t==10){o->oAction=6;o->oSubAction=0;o->oFaceAnglePitch=0x4000;o->oHealth=3;old_health=3;}
        if(strstr(test,"crush")){
            if(t==15){float lo[3],hi[3];if(!smb_whomp_bounds(o,lo,hi)){fprintf(stderr,"SMB HOST FAIL crush slab missing\n");exit(2);}
                m->pos[0]=(lo[0]+hi[0])*.5f;m->pos[2]=(lo[2]+hi[2])*.5f;m->pos[1]=o->oPosY+3;memset(m->vel,0,sizeof m->vel);m->invincTimer=0;set_mario_action(m,ACT_IDLE,0);active=0;}
            if(t>=15&&t<35){struct Surface* c=NULL;float h=find_ceil(m->pos[0],m->pos[1]+10,m->pos[2],&c);fprintf(stderr,"SMB CRUSH TEST tick=%u percent=%.1f active=%d pos=%.1f,%.1f,%.1f ceiling=%.1f owner=%d\n",t,snapshot.percent,active,m->pos[0],m->pos[1],m->pos[2],h,c&&c->object==o);}
            return 1;
        }
        unsigned cycle=t>=15?(t-15)/30:0,part=t>=15?(t-15)%30:99;
        if(cycle<3&&part==0){float lo[3],hi[3];if(!smb_whomp_bounds(o,lo,hi)){fprintf(stderr,"SMB HOST FAIL prone Whomp slab missing\n");exit(2);}
            o->oAction=6;o->oSubAction=0;o->oTimer=10;o->oFaceAnglePitch=0x4000;
            SmbOutput saved=snapshot;SmbHit hit={0};hit.source=0x77f000+cycle;hit.damage=8;hit.radius=4;hit.flags=cycle&1;
            for(unsigned k=0;k<3;k++)hit.start[k]=hit.end[k]=(lo[k]+hi[k])*.05f;
            hit.start[1]=hit.end[1]=(hi[1]+30)*.1f;
            if(!smb_whomp_touch(&hit,o)){fprintf(stderr,"SMB HOST FAIL Whomp exposed slab not reachable\n");exit(2);}
            if(cycle!=1){
                o->oAction=o->oBehParams2ndByte?2:1;o->oFaceAnglePitch=0;
                hit.start[0]=hit.end[0]=o->oPosX*.1f;
                hit.start[1]=hit.end[1]=(o->oPosY+95)*.1f;
                hit.start[2]=hit.end[2]=o->oPosZ*.1f;
                if(!smb_whomp_touch(&hit,o)){fprintf(stderr,"SMB HOST FAIL upright Whomp unreachable\n");exit(2);}
            }
            snapshot.hit_count=1;snapshot.hit[0]=hit;smb_host_apply_hits();snapshot=saved;
            fprintf(stderr,"SMB WHOMP STRIKE cycle=%u projectile=%d health=%d\n",cycle,!!(hit.flags&1),o->oHealth);
        }
        if(cycle<3&&part==3){int small=!strcmp(test,"repair4-whomp-small");if(small?o->oAction!=8:o->oHealth!=old_health-1){fprintf(stderr,"SMB HOST FAIL Whomp original damage health=%d previous=%d action=%d\n",o->oHealth,old_health,o->oAction);exit(2);}old_health=o->oHealth;fprintf(stderr,"SMB WHOMP DAMAGE cycle=%u health=%d action=%d original_handler=1\n",cycle,o->oHealth,o->oAction);
            if(small||cycle==2){fprintf(stderr,"SMB HOST SMOKE COMPLETE frames=%u\nSMB HOST EMBED COMPLETE native_ticks=%u\n",frames,snapshot.reserved);smb_host_shutdown();exit(0);}}
        return 1;
    }
    return 1;
}
static int smb_climb_slide_test(struct MarioState* m,const char* test) {
    if(!strcmp(test,"climb-input")) {
        static const unsigned roster[]={8,2,0,1,4,5,6,19,11,12,14,13,16,17,15,10,7,9,18,21,22,20,24,3,25,23,34,35,36,37,38,39,40};
        static unsigned tick,phase;static struct Object* pole;
        if(frames<25)return 1;
        if(!pole)for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){struct Object* o=&gObjectPool[i];if((o->activeFlags&ACTIVE_FLAG_ACTIVE)&&(o->oInteractType&INTERACT_POLE)){pole=o;break;}}
        if(!pole){fprintf(stderr,"SMB HOST FAIL no climb object\n");exit(2);}
        unsigned count=getenv("SMB_POLE_ROSTER")?132:4;
        if(phase==count){fprintf(stderr,"SMB POLE SUITE COMPLETE phases=%u\nSMB HOST SMOKE COMPLETE frames=%u\nSMB HOST EMBED COMPLETE native_ticks=%u\n",count,frames,snapshot.reserved);smb_host_shutdown();exit(0);}
        tick++;unsigned button=phase%4;
        if(tick==1){
            embedded_celebrate(0,NULL);if(getenv("SMB_POLE_ROSTER")&&embedded_switch(roster[phase/4],0)){fprintf(stderr,"SMB HOST FAIL pole roster switch\n");exit(2);}
            m->pos[0]=pole->oPosX+600;m->pos[2]=pole->oPosZ;m->pos[1]=pole->oPosY+400;m->usedObj=NULL;set_mario_action(m,ACT_FREEFALL,0);active=0;
        }
        if(tick==3||tick==32){
            m->pos[0]=pole->oPosX;m->pos[1]=pole->oPosY+400;m->pos[2]=pole->oPosZ;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;
            m->usedObj=pole;m->action=ACT_HOLDING_POLE;set_mario_action(m,ACT_FREEFALL,0); /* Reproduce stale prevAction + same usedObj. */
            extern u32 interact_pole(struct MarioState*,u32,struct Object*);int grabbed=interact_pole(m,INTERACT_POLE,pole);active=0;
            fprintf(stderr,"SMB POLE GRAB phase=%u tick=%u previous_on_pole=1 same_object=1 grabbed=%d\n",phase,tick,grabbed);
            if(!grabbed){fprintf(stderr,"SMB HOST FAIL cannot re-grab pole\n");exit(2);}
        }
        unsigned physical=tick>=10&&tick<=12?1u<<(button==0?SDL_CONTROLLER_BUTTON_X:button==1?SDL_CONTROLLER_BUTTON_Y:button==2?SDL_CONTROLLER_BUTTON_A:SDL_CONTROLLER_BUTTON_B):0;
        smb_host_controller_state(physical,0,0,1);m->controller->stickX=m->controller->stickY=0;
        if(tick==10)m->faceAngle[1]=(s16)(button*0x4000);
        if(tick==11){
            fprintf(stderr,"SMB POLE RESULT phase=%u button=%u motion=%u vx=%.4f vy=%.4f vz=%.4f ground=%u action=%08x\n",phase,button,snapshot.motion,snapshot.vx,snapshot.vy,snapshot.vz,snapshot.grounded,m->action);
            if(m->action&ACT_FLAG_ON_POLE){fprintf(stderr,"SMB HOST FAIL pole exit still attached\n");exit(2);}
        }
        if(tick==14&&smb_host_pole_entry(m,pole)!=1){fprintf(stderr,"SMB HOST FAIL immediate pole regrab not blocked\n");exit(2);}
        if(tick==30){m->pos[0]=pole->oPosX+600;m->pos[1]=pole->oPosY+400;m->pos[2]=pole->oPosZ;m->usedObj=NULL;set_mario_action(m,ACT_FREEFALL,0);active=0;}
        if(tick==40){m->pos[0]=pole->oPosX+600;m->usedObj=NULL;set_mario_action(m,ACT_FREEFALL,0);active=0;}
        if(tick>=55){phase++;tick=0;}
        return 1;
    }
    if(!strcmp(test,"slide-course")) {
        static unsigned tick,warped;static float origin[3];static struct Surface* slope;
        if(frames<25)return 1;
        int desired=getenv("SMB_SLIDE_AREA")?atoi(getenv("SMB_SLIDE_AREA")):m->area->index;
        if(m->area->index!=desired){if(!warped){extern void initiate_warp(s16,s16,s16,s32);initiate_warp(gCurrLevelNum,desired,10,0);warped=1;active=0;}return 1;}
        if(!slope){
            float highest=-30000;
            for(int x=-10000;x<=10000;x+=160)for(int z=-10000;z<=10000;z+=160){
                struct Surface* f=NULL;float y=find_floor(x,20000,z,&f);if(!f||f->normal.y<.55f||f->normal.y>.97f||y<highest)continue;
                m->floor=f;if(!mario_floor_is_slippery(m))continue;slope=f;highest=y;origin[0]=x;origin[1]=y+3;origin[2]=z;
            }
            if(!slope){fprintf(stderr,"SMB HOST FAIL no dedicated slide floor\n");exit(2);}
            fprintf(stderr,"SMB SLIDE COURSE FIXTURE level=%d area=%d position=%.2f,%.2f,%.2f normal_y=%.4f\n",gCurrLevelNum,m->area->index,origin[0],origin[1],origin[2],slope->normal.y);
            memcpy(m->pos,origin,sizeof origin);memset(m->vel,0,sizeof m->vel);m->floor=slope;m->floorHeight=origin[1]-3;m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);active=0;
        }
        tick++;
        if(getenv("SMB_SLIDE_MOMENTUM_TEST")&&!smb_slide_jump_fixture&&snapshot.grounded&&
           snapshot.motion>=39&&snapshot.motion<=43&&hypotf(snapshot.vx,snapshot.vz)>2.5f)
            smb_slide_jump_fixture=frames;
        if(getenv("SMB_PAUSE_SLIDE_TEST")&&tick==60){gPlayer1Controller->buttonPressed|=START_BUTTON;if(gPlayer3Controller)gPlayer3Controller->buttonPressed|=START_BUTTON;fprintf(stderr,"SMB SLIDE PAUSE REQUEST sequence=%u\n",snapshot.sequence);}
        if(tick%5==0)fprintf(stderr,"SMB SLIDE COURSE STATE tick=%u ground=%u motion=%u x=%.3f y=%.3f z=%.3f speed=%.4f hits=%u\n",tick,snapshot.grounded,snapshot.motion,m->pos[0],m->pos[1],m->pos[2],hypotf(snapshot.vx,snapshot.vz)*20,snapshot.hitboxes);
        return 1;
    }
    return 0;
}
static int smb_followup_test(struct MarioState* m,const char* test) {
    if(!strcmp(test,"wall-floor-replay")){
        static const unsigned roster[]={8,2,0,1,4,5,6,19,11,12,14,13,16,17,15,10,7,9,18,21,22,20,24,3,25,23,34,35,36,37,38,39,40};
        static unsigned last_phase=~0u;unsigned phase=frames<25?0:(frames-25)/100;
        if(getenv("SMB_WALL_ROSTER")&&phase>=33)return 1;
        if(getenv("SMB_WALL_ROSTER")&&phase!=last_phase&&frames>=25){last_phase=phase;interaction_placed=0;if(embedded_switch(roster[phase],0)){fprintf(stderr,"SMB HOST FAIL wall roster switch\n");exit(2);}}
        if(!interaction_placed&&frames>=25){
            m->pos[0]=-2303;m->pos[2]=-1375;m->floorHeight=find_floor(-2303,100,-1375,&m->floor);
            m->pos[1]=m->floorHeight+(getenv("SMB_WALL_ROSTER")?12.f:.5f);
            memset(m->vel,0,sizeof m->vel);m->forwardVel=0;m->usedObj=NULL;set_mario_action(m,ACT_IDLE,0);active=0;interaction_placed=1;
            fprintf(stderr,"SMB WALL REPLAY BEGIN phase=%u floor=%.4f\n",phase,m->floorHeight);
        }
        if(getenv("SMB_WALL_REBIRTH")&&frames==50){m->numLives--;active=0;fprintf(stderr,"SMB FORCED REBIRTH at_actual_supported_spawn=1\n");}
        if(interaction_placed){struct Surface* f=NULL;float floor=find_floor(m->pos[0],300,m->pos[2],&f);fprintf(stderr,"SMB WALL REPLAY frame=%u action=%08x native=%u ground=%u pos=%.5f,%.5f,%.5f floor=%.5f supported=%d\n",frames,m->action,snapshot.motion,snapshot.grounded,m->pos[0],m->pos[1],m->pos[2],floor,f!=NULL);
            if(!getenv("SMB_WALL_REBIRTH")&&(gCurrLevelNum!=LEVEL_CASTLE||m->pos[1]<-.1f)){fprintf(stderr,"SMB HOST FAIL floor penetration\n");exit(2);}}
        return 1;
    }
    if(!strcmp(test,"carry-wall-replay")){
        static unsigned tick;
        if(frames<25)return 1;
        tick++;
        if(tick==1){
            m->pos[0]=-2410;m->pos[2]=-1494;
            m->floorHeight=find_floor(m->pos[0],100,m->pos[2],&m->floor);
            m->pos[1]=m->floorHeight;
            struct Object* prop=spawn_object_abs_with_rot(gMarioObject,0,MODEL_BREAKABLE_BOX_SMALL,bhvBreakableBoxSmall,-2410,0,-1494,0,0,0);
            prop->parentObj=prop;prop->oInteractType=INTERACT_GRABBABLE;prop->oFlags|=OBJ_FLAG_HOLDABLE;
            m->usedObj=m->interactObj=prop;mario_grab_used_object(m);
            set_mario_action(m,ACT_HOLD_BUTT_SLIDE,0);m->faceAngle[1]=m->slideYaw=-0x4000;
            m->slideVelX=-110;m->slideVelZ=0;mario_set_forward_vel(m,110);
            active=0;world_carry=1;
            /* A deliberately large proposed quarter-step exercises wall sweep
             * against the real castle collision triangles. */
            const float beyond[]={-2800,0,-1494};
            if(!smb_host_carry_wall(m,beyond)){fprintf(stderr,"SMB HOST FAIL held slide sweep missed castle wall\n");exit(2);}
        }
        if(tick<=25){
            fprintf(stderr,"SMB CARRY WALL REPLAY tick=%u held=%d pos=%.3f,%.3f,%.3f action=%08x\n",tick,m->heldObj!=NULL,m->pos[0],m->pos[1],m->pos[2],m->action);
            if(m->pos[0]<-2585||m->pos[1]<-.1f){fprintf(stderr,"SMB HOST FAIL carried slide penetration\n");exit(2);}
        }
        if(tick==25){if(m->heldObj)mario_drop_held_object(m);world_carry=0;set_mario_action(m,ACT_IDLE,0);active=0;}
        return 1;
    }
    if(!strcmp(test,"carry-hard-landing")){
        static unsigned tick;static struct Object* prop;static int regrabbed,recovered;
        if(frames<25)return 1;tick++;smb_hard_land_test_tick=tick;
        if(tick==1){m->pos[0]=-1328;m->pos[2]=4664;m->floorHeight=find_floor(m->pos[0],1000,m->pos[2],&m->floor);m->pos[1]=m->floorHeight+1600;m->peakHeight=m->pos[1];m->vel[0]=m->vel[2]=0;m->vel[1]=-60;m->forwardVel=0;
            prop=spawn_object_abs_with_rot(gMarioObject,0,MODEL_BREAKABLE_BOX_SMALL,bhvBreakableBoxSmall,-1328,(s32)m->pos[1],4664,0,0,0);prop->parentObj=prop;prop->oInteractType=INTERACT_GRABBABLE;prop->oFlags|=OBJ_FLAG_HOLDABLE;
            m->usedObj=m->interactObj=prop;mario_grab_used_object(m);set_mario_action(m,ACT_HOLD_FREEFALL,0);active=0;world_carry=1;}
        if(tick>=93&&tick<145&&snapshot.motion==14)recovered=1;
        if(tick==145&&prop&&(prop->activeFlags&ACTIVE_FLAG_ACTIVE)){m->usedObj=m->interactObj=prop;mario_grab_used_object(m);set_mario_action(m,ACT_HOLD_IDLE,0);active=0;world_carry=1;regrabbed=m->heldObj==prop;}
        if(tick%5==0)fprintf(stderr,"SMB HARD LAND TEST tick=%u native=%u held=%d action=%08x y=%.3f percent=%.3f regrabbed=%d\n",tick,snapshot.motion,m->heldObj!=NULL,m->action,m->pos[1],snapshot.percent,regrabbed);
        if(tick==155){mario_drop_held_object(m);world_carry=0;set_mario_action(m,ACT_IDLE,0);active=0;if(!recovered||!regrabbed||snapshot.percent!=0){fprintf(stderr,"SMB HOST FAIL hard landing recovery/regrab\n");exit(2);}fprintf(stderr,"SMB HARD LAND TEST COMPLETE no_damage=1 recovered=1 regrabbed=1\n");}
        return 1;
    }

    if(smb_climb_slide_test(m,test))return 1;
    if(!strcmp(test,"sonic-roll")){
        if(frames>=25&&(frames-25)%160==0){m->pos[0]=-1328;m->pos[2]=4664;m->pos[1]=find_floor(m->pos[0],1000,m->pos[2],&m->floor)+(getenv("SMB_SONIC_AIR_START")?800:3);memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);active=0;}
        if(frames>=30){SmbFighterState state;if(!embedded_actor_state(0,0,&state))fprintf(stderr,"SMB SONIC MOVE frame=%u motion=%u x=%.4f y=%.4f z=%.4f fx=%.5f fz=%.5f vx=%.4f vy=%.4f vz=%.4f\n",frames,state.motion,state.position[0],state.position[1],state.position[2],state.facing[0],state.facing[2],state.velocity[0],state.velocity[1],state.velocity[2]);}
        return 1;
    }

    if(smb_repair4_test(m,test))return 1;
    if(!strcmp(test,"tails-flight")||!strcmp(test,"tails-speed")||!strcmp(test,"tails-cstick")){
        if(frames==25){m->pos[0]=-1328;m->pos[2]=4664;m->pos[1]=find_floor(m->pos[0],1000,m->pos[2],&m->floor)+(!strcmp(test,"tails-flight")?600:3);memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);active=0;}
        if(frames>=30){SmbFighterState state;if(!embedded_actor_state(0,0,&state))fprintf(stderr,"SMB TAIL MOVE frame=%u motion=%u x=%.4f y=%.4f z=%.4f fx=%.5f fz=%.5f vx=%.4f vy=%.4f vz=%.4f\n",frames,state.motion,state.position[0],state.position[1],state.position[2],state.facing[0],state.facing[2],state.velocity[0],state.velocity[1],state.velocity[2]);}
        return 1;
    }
    if(!strcmp(test,"entry-star")){
        static unsigned t;if(frames<30)return 1;t++;
        if(t==1){m->pos[0]=-1328;m->pos[2]=4664;m->pos[1]=find_floor(m->pos[0],1000,m->pos[2],&m->floor)+3;m->floorHeight=m->pos[1]-3;memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);active=0;}
        if(t==8){struct Object* star=spawn_object_abs_with_rot(gMarioObject,0,MODEL_STAR,bhvStar,m->pos[0],m->pos[1]+180,m->pos[2],0,0,0);star->parentObj=star;star->oInteractionSubtype|=INT_SUBTYPE_NO_EXIT;}
        if(getenv("SMB_STAR_MOVE_TEST")) {
            static int danced;
            if(m->action==ACT_STAR_DANCE_NO_EXIT)danced=1;
            if(danced&&!interaction_placed&&m->action==ACT_IDLE) {
                float cpu[3]={m->pos[0]*.1f-100,m->pos[1]*.1f+2,m->pos[2]*.1f};
                if(!embedded_npc_add||embedded_npc_add(1,2,0,1,cpu)) {
                    fprintf(stderr,"SMB HOST FAIL post-star CPU fixture\n");exit(2);
                }
                interaction_placed=frames;
            }
        }
        if(t%4==0)fprintf(stderr,"SMB ENTRY STAR tick=%u action=%08x y=%.3f vy=%.3f\n",t,m->action,m->pos[1],m->vel[1]);
        return 1;
    }
    if(smb_entry_roster_test(m,test))return 1;
    if(smb_repair3_test(m,test))return 1;
    if(smb_repair2_test(m,test))return 1;
    if(!strcmp(test,"vanish-wall")){
        if(!interaction_placed&&frames>=35){int result=embedded_vanish_probe?embedded_vanish_probe():-1;fprintf(stderr,"SMB VANISH PROBE result=%d\n",result);if(result!=1){fprintf(stderr,"SMB HOST FAIL vanish wall\n");exit(2);}interaction_placed=1;}return 1;
    }
    if(!strcmp(test,"powerups")){
        unsigned phase=getenv("SMB_CAP_HOLD")?(unsigned)atoi(getenv("SMB_CAP_HOLD")):frames/40,flags=phase==1?MARIO_METAL_CAP:phase==2?MARIO_VANISH_CAP:phase==3?MARIO_METAL_CAP|MARIO_VANISH_CAP:0;
        m->flags=(m->flags&~(MARIO_METAL_CAP|MARIO_VANISH_CAP))|flags;m->capTimer=1000;
        if(embedded_powerups)embedded_powerups(((flags&MARIO_METAL_CAP)?1:0)|((flags&MARIO_VANISH_CAP)?2:0));return 1;
    }
    if(!strcmp(test,"painting-exit")){
        if(!interaction_placed&&frames>=35){extern void initiate_warp(s16,s16,s16,s32);gLastCompletedCourseNum=COURSE_BOB;gLastCompletedStarNum=1;initiate_warp(LEVEL_CASTLE,1,0x32,0);interaction_placed=1;active=0;}
        return 1;
    }
    if(!strcmp(test,"cap-boxes")) {
        static unsigned tick,phase=~0u;static struct Object* box;
        if(frames<25)return 1;tick++;unsigned part=(tick-1)/180,t=(tick-1)%180;
        if(part>=3){host_keys[SDL_SCANCODE_L]=0;return 1;}
        if(part!=phase){if(box)box->activeFlags=ACTIVE_FLAG_DEACTIVATED;phase=part;m->flags&=~(MARIO_WING_CAP|MARIO_METAL_CAP|MARIO_VANISH_CAP);m->capTimer=0;
            m->pos[0]=-1328;m->pos[1]=263;m->pos[2]=4664;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);active=0;
            box=spawn_object_abs_with_rot(gMarioObject,0,MODEL_EXCLAMATION_BOX,bhvExclamationBox,-1328,340,4664,0,0,0);box->oBehParams2ndByte=part;box->oBehParams=part<<16;
            fprintf(stderr,"SMB CAP BOX BEGIN color=%u flags=%08x\n",part,save_file_get_flags());
        }
        if(t==12&&box){SmbOutput saved=snapshot;memset(snapshot.hit,0,sizeof snapshot.hit);snapshot.hit_count=1;SmbHit* h=&snapshot.hit[0];h->source=700000+part;h->damage=8;h->radius=10;
            h->start[0]=h->end[0]=box->oPosX*.1f;h->start[1]=h->end[1]=box->oPosY*.1f;h->start[2]=h->end[2]=box->oPosZ*.1f;smb_host_apply_hits();snapshot=saved;
        }
        if(t>=35&&t<65)for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){
            struct Object* cap=&gObjectPool[i];if(!(cap->activeFlags&ACTIVE_FLAG_ACTIVE)||(cap->oInteractType&INTERACT_CAP)==0)continue;
            m->pos[0]=cap->oPosX;m->pos[1]=cap->oPosY;m->pos[2]=cap->oPosZ;active=0;break;
        }
        host_keys[SDL_SCANCODE_L]=part==0&&(t==85||t==95);
        if(t==150)m->capTimer=2;
        if(t%15==0)fprintf(stderr,"SMB CAP BOX TRACE color=%u tick=%u box_action=%d flags=%08x timer=%u action=%08x\n",part,t,box?box->oAction:-1,m->flags,m->capTimer,m->action);
        return 1;
    }
    if(!strcmp(test,"castle-room")) {
        if(getenv("SMB_CPU_OFF_AT")&&frames>=(unsigned)atoi(getenv("SMB_CPU_OFF_AT"))){
            static int off;if(!off){int result=smb_host_cpu_settings(0,1);unsigned alive=0;
                for(unsigned i=1;i<=3;i++){SmbNpc npc;if(!embedded_npc(i,NULL,&npc))alive++;}
                fprintf(stderr,"SMB CPU OFF CHECK result=%d native_seats=%u\n",result,alive);off=1;}
        }
        if(gCurrLevelNum!=LEVEL_CASTLE){static unsigned request;
            /* A network join can discard the fixture's first pre-sync warp. */
            if(!request||frames>=request+120){extern void initiate_warp(s16,s16,s16,s32);initiate_warp(LEVEL_CASTLE,1,0,0);request=frames+1;active=0;}
            return 1;}
        if(!interaction_placed&&frames>=35){
            for(unsigned i=0;i<(unsigned)gSurfacesAllocated;i++){
#ifdef SMB_COOP_CAMPAIGN
                struct Surface* f=smb_coop_surface(i);if(!f)continue;
#else
                struct Surface* f=&sSurfacePool[i];
#endif
                if(f->type!=SURFACE_LOOK_UP_WARP)continue;
                m->pos[0]=(f->vertex1[0]+f->vertex2[0]+f->vertex3[0])/3.f;m->pos[2]=(f->vertex1[2]+f->vertex2[2]+f->vertex3[2])/3.f;
                m->pos[1]=find_floor(m->pos[0],1000,m->pos[2],&m->floor)+3;m->floorHeight=m->pos[1]-3;
                memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);active=0;interaction_placed=1;break;
            }
        }
        if(interaction_placed==1&&frames>=75&&smb_host_castle_available()){
            interaction_placed=2;
#ifdef SMB_COOP_CAMPAIGN
            if(getenv("SMB_CASTLE_PLAYERLIST_TEST")){extern int smb_djui_playerlist_probe(int);int result=smb_djui_playerlist_probe(1);fprintf(stderr,"SMB PLAYERLIST tile=%d requested=%d\n",result,character_menu_requested);if(result||!character_menu_requested){fprintf(stderr,"SMB HOST FAIL playerlist tile\n");exit(2);}}
            else
#endif
            smb_host_change_menu_request();
        }
#ifdef SMB_COOP_CAMPAIGN
        if(getenv("SMB_CASTLE_PLAYERLIST_TEST")){
            extern int smb_djui_playerlist_probe(int);static int checked;
            if(character_menu_open==3){int result=smb_djui_playerlist_probe(2);if(result){fprintf(stderr,"SMB HOST FAIL playerlist overlay\n");exit(2);}if(!checked){checked=1;fprintf(stderr,"SMB PLAYERLIST open=0 forced_overlay_cleared=1\n");}}
            if(checked==1&&!character_menu_open&&frames>110){
                m->pos[0]=-500;m->pos[2]=-700;m->pos[1]=find_floor(m->pos[0],1000,m->pos[2],&m->floor)+3;set_mario_action(m,ACT_IDLE,0);active=0;checked=2;
            }else if(checked==2&&!smb_host_castle_owns_menu_button()){
                smb_djui_playerlist_probe(0);int down=smb_djui_playerlist_probe(1),up=smb_djui_playerlist_probe(0);
                fprintf(stderr,"SMB PLAYERLIST outside_down=%d outside_up=%d\n",down,up);if(down!=3||up){fprintf(stderr,"SMB HOST FAIL ordinary playerlist\n");exit(2);}checked=3;
            }
        }
#endif
        return 1;
    }
    if(!strcmp(test,"pound-post")) {
        if(!interaction_placed&&frames>=30){
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){struct Object* o=&gObjectPool[i];if((o->activeFlags&ACTIVE_FLAG_ACTIVE)&&o->behavior==segmented_to_virtual(bhvWoodenPost)&&o->parentObj!=o){interaction_object=o;break;}}
            if(!interaction_object)return 1;
            m->pos[0]=interaction_object->oPosX-300;m->pos[2]=interaction_object->oPosZ;m->pos[1]=interaction_object->oHomeY+3;active=0;interaction_placed=1;
        }
        if(!interaction_placed)return 1;
        interaction_tick++;
        if(interaction_tick==25||interaction_tick==55||interaction_tick==85){
            SmbOutput saved=snapshot;memset(&snapshot.hit,0,sizeof snapshot.hit);snapshot.hit_count=1;SmbHit* h=&snapshot.hit[0];
            h->start[0]=h->end[0]=interaction_object->oPosX*.1f;h->start[1]=h->end[1]=(interaction_object->oPosY+70)*.1f;h->start[2]=h->end[2]=interaction_object->oPosZ*.1f;
            h->radius=10;h->damage=5;h->source=100000+interaction_tick;h->flags=interaction_tick==55?1:0;
            smb_host_apply_hits();smb_host_apply_hits();snapshot=saved;
        }
        if(interaction_tick%10==0)fprintf(stderr,"SMB POST TEST tick=%u offset=%.2f hidden=%d\n",interaction_tick,interaction_object->oWoodenPostOffsetY,!!(interaction_object->header.gfx.node.flags&GRAPH_RENDER_INVISIBLE));
        return 1;
    }
    return 0;
}
static int smb_interaction_test(void) {
    const char* s=getenv("SMB_SCENARIO");
    if(s&&getenv("SMB_SMOKE")&&(!strcmp(s,"mirror-room-stairs")||!strcmp(s,"castle-reflection")||!strcmp(s,"snowman-gust")||!strcmp(s,"island-wind")||!strcmp(s,"snowman-igloo")||!strcmp(s,"snowman-pond")))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strcmp(s,"snowman-movement"))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strcmp(s,"pichu-audio"))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strcmp(s,"haunt-elevator"))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strcmp(s,"world-inhale"))return 1;
    if(s&&getenv("SMB_SMOKE")&&(!strcmp(s,"basement-stairs")||!strcmp(s,"pyramid-grate")||!strcmp(s,"eyerok-fight")))return 1;
    if(s&&getenv("SMB_SMOKE")&&(!strcmp(s,"heavy-box")||!strcmp(s,"cannon-land")||!strcmp(s,"shell-whomp")))return 1;
    if(s&&getenv("SMB_SMOKE")&&(!strcmp(s,"bowser-recovery")||!strcmp(s,"dark-world-jump")||!strcmp(s,"dark-world-amp")||!strcmp(s,"dark-world-wheel")||!strcmp(s,"wing-control")))return 1;
    if(s&&getenv("SMB_SMOKE")&&(!strcmp(s,"penguin-dialog")||!strcmp(s,"door-approach")||!strcmp(s,"projectile-motion")||!strcmp(s,"pole-top")||!strcmp(s,"ship-swim")))return 1;
    if(s&&getenv("SMB_SMOKE")&&(!strcmp(s,"carry-wall-replay")||!strcmp(s,"carry-hard-landing")||!strcmp(s,"wall-floor-replay")||!strcmp(s,"sonic-roll")||!strcmp(s,"climb-input")||!strcmp(s,"slide-course")))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strncmp(s,"repair4-",8))return 1;
    if(s&&getenv("SMB_SMOKE")&&(!strcmp(s,"tails-flight")||!strcmp(s,"tails-speed")||!strcmp(s,"tails-cstick")))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strcmp(s,"entry-star"))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strcmp(s,"entry-roster"))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strncmp(s,"repair3-",8))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strncmp(s,"repair2-",8))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strcmp(s,"vanish-wall"))return 1;
    if(s&&getenv("SMB_SMOKE")&&(!strcmp(s,"powerups")||!strcmp(s,"painting-exit")))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strcmp(s,"cap-boxes"))return 1;
    if(s&&getenv("SMB_SMOKE")&&!strcmp(s,"pose-roster"))return 1;
    if(s&&getenv("SMB_SMOKE")&&(!strcmp(s,"castle-room")||!strcmp(s,"pound-post")))return 1;
    if(s&&getenv("SMB_SMOKE")&&(!strcmp(s,"bobomb-floor")||!strcmp(s,"carry-walk")||!strcmp(s,"king-carry")||!strcmp(s,"door-pose")||!strcmp(s,"enemy-damage")||!strcmp(s,"tree-pose")||!strcmp(s,"painting-hud")||!strcmp(s,"castle-stairs")||!strcmp(s,"castle-probe")||!strcmp(s,"toad-dialog")))return 1;
    return s&&getenv("SMB_SMOKE")&&(!strcmp(s,"sign-ordinary-ledge")||!strcmp(s,"slide-check")||!strcmp(s,"speed-check")||!strcmp(s,"sign-suite")||!strcmp(s,"sign-read")||!strcmp(s,"grab")||!strcmp(s,"bowser")||!strcmp(s,"shield")||!strcmp(s,"heave-ho")||!strcmp(s,"king-bobomb")||!strncmp(s,"cannon",6));
}
static void smb_world_interaction_test(struct MarioState* m) {
    if(!smb_interaction_test())return;
    const char* test=getenv("SMB_SCENARIO");int bowser=!strcmp(test,"bowser");
    if(!strcmp(test,"island-wind")){
        if(gCurrLevelNum!=LEVEL_THI||frames<25)return;
        static const float zones[][4]={{7300,-1535,-4000,1},{7480,-2559,1100,-1},{5200,-1643,-5480,1}};
        unsigned phase=(frames-25)/26,tick=(frames-25)%26;
        if(phase>=3)return;
        const float* zone=zones[phase];
        if(!tick){
            struct Surface* floor=NULL;
            float y=find_floor(zone[0],zone[1]+120,zone[2],&floor);
            if(!floor||floor->type!=SURFACE_HORIZONTAL_WIND){fprintf(stderr,"SMB HOST FAIL wind zone %u floor %.1f\n",phase,y);exit(2);}
            vec3f_set(m->pos,zone[0],y+2,zone[2]);memset(m->vel,0,sizeof m->vel);
            set_mario_action(m,ACT_FREEFALL,0);active=0;
        }else if(tick==20){
            float dx=m->pos[0]-zone[0],dz=m->pos[2]-zone[2];
            fprintf(stderr,"SMB ISLAND WIND zone=%u dx=%.1f dz=%.1f\n",phase,dx,dz);
            if(dz*zone[3]<30||(phase==2&&dx>-30)){fprintf(stderr,"SMB HOST FAIL wind displacement\n");exit(2);}
        }
        return;
    }
    if(!strcmp(test,"snowman-igloo")){
        if(gCurrLevelNum!=LEVEL_SL||frames<25||!m->area)return;
        if(m->area->index==2){
            if(interaction_placed)fprintf(stderr,"SMB IGLOO entered kind=%u frame=%u\n",snapshot.kind,frames);
            interaction_placed=0;
        }else if(!interaction_placed){
            vec3f_set(m->pos,257,2152,1399);
            memset(m->vel,0,sizeof m->vel);
            set_mario_action(m,ACT_FREEFALL,0);
            active=0;interaction_placed=frames;
        }
        return;
    }
    if(!strcmp(test,"snowman-pond")){
        if(gCurrLevelNum!=LEVEL_SL||frames<25)return;
        if(!interaction_placed){
            struct Surface* floor=NULL;
            float water=find_water_level(0,-4900);
            float bed=find_floor(0,water,-4900,&floor);
            if(!smb_snowman_burning_water(floor)||water<=bed){
                fprintf(stderr,"SMB HOST FAIL snowman pond water=%.1f floor=%.1f type=%d\n",
                        water,bed,floor?floor->type:-1);
                exit(2);
            }
            vec3f_set(m->pos,0,bed+24,-4900);
            memset(m->vel,0,sizeof m->vel);
            m->waterLevel=water;
            set_mario_action(m,ACT_FREEFALL,0);
            active=0;interaction_placed=frames;
        }else if(frames==interaction_placed+14){
            if(snapshot.percent<12||snapshot.percent>18.1f){
                fprintf(stderr,"SMB HOST FAIL snowman pond damage=%.2f\n",snapshot.percent);
                exit(2);
            }
            fprintf(stderr,"SMB SNOWMAN POND moderated damage=%.2f\n",snapshot.percent);
        }
        return;
    }
    if(!strcmp(test,"snowman-movement")) {
        if(gCurrLevelNum!=LEVEL_SL||frames<25)return;
        if((frames-25)%60==0) {
            vec3f_set(m->pos,5422.09f,1024.f,-64.34f);
            memset(m->vel,0,sizeof m->vel);
            m->faceAngle[1]=0;
            set_mario_action(m,ACT_IDLE,0);
            active=0;interaction_placed=frames;
        }
        return;
    }
    if(!strcmp(test,"snowman-gust")) {
        static unsigned placed,fired;
        static float start_x;
        if(gCurrLevelNum!=LEVEL_SL||frames<25)return;
        if(!placed) {
            struct Surface* floor=NULL;
            float y=find_floor(1100.f,3500.f,1164.f,&floor);
            if(!floor){fprintf(stderr,"SMB HOST FAIL snowman bridge fixture\n");exit(2);}
            vec3f_set(m->pos,1100.f,y,1164.f);m->floor=floor;m->floorHeight=y;
            set_mario_action(m,ACT_IDLE,0);active=0;placed=frames;
            return;
        }
        if(!fired&&frames>=placed+12&&active) {
            struct Object* gust=spawn_object_with_scale(m->marioObj,MODEL_MIST,bhvStrongWindParticle,1.f);
            if(!gust){fprintf(stderr,"SMB HOST FAIL snowman gust allocation\n");exit(2);}
            gust->oPosX=m->pos[0]-80.f;gust->oPosY=m->pos[1]+24.f;gust->oPosZ=m->pos[2];
            gust->oMoveAngleYaw=0x4000;gust->oForwardVel=160.f;
            gust->oTimer=1;gust->oOpacity=100;
            start_x=m->pos[0];fired=1;
        }
        if(fired==1&&m->action==ACT_GETTING_BLOWN&&m->pos[0]>start_x+90.f) {
            fprintf(stderr,"SMB SNOWMAN GUST TEST launch=1 displacement=%.1f\n",m->pos[0]-start_x);
            fired=2;
        }
        return;
    }
    if(!strcmp(test,"basement-stairs")){
        if(!interaction_placed&&frames>=25&&gCurrLevelNum==LEVEL_CASTLE&&m->area->index==1){
            vec3f_set(m->pos,-1072.f,-844.f,43.f);
            set_mario_action(m,ACT_IDLE,0);active=0;interaction_placed=1;
        }
        return;
    }
    if(!strcmp(test,"mirror-room-stairs")||!strcmp(test,"castle-reflection")) {
        static int warped;
        if(gCurrLevelNum!=LEVEL_CASTLE)return;
        if(m->area->index!=2) {
            if(!warped) {
                extern void initiate_warp(s16,s16,s16,s32);
                initiate_warp(LEVEL_CASTLE,2,0,0);active=0;warped=1;
            }
            return;
        }
        if(!interaction_placed&&frames>=25) {
            int reflection=!strcmp(test,"castle-reflection");
            float x=reflection?3560.f:2150.f,y=reflection?1408.f:1203.f;
            vec3f_set(m->pos,x,y,1826.f);
            m->faceAngle[1]=0x4000;
            memset(m->vel,0,sizeof m->vel);
            set_mario_action(m,ACT_IDLE,0);active=0;interaction_placed=frames;
        }
        return;
    }
    if(!strcmp(test,"pyramid-grate")||!strcmp(test,"eyerok-fight")){
        static int warped,setup_boss,started_boss,printed_action=-1;
        int boss=!strcmp(test,"eyerok-fight");
        if(!warped&&frames>=25&&gCurrLevelNum==LEVEL_SSL&&m->area->index==1){
            extern void initiate_warp(s16,s16,s16,s32);
            initiate_warp(LEVEL_SSL,2,10,0);warped=1;active=0;return;
        }
        if(boss&&m->area->index==2&&!setup_boss&&frames>=30){
            vec3f_set(m->pos,0,244,-1300);set_mario_action(m,ACT_IDLE,0);
            active=0;setup_boss=1;return;
        }
        if(boss&&m->area->index==3&&!started_boss){
            vec3f_set(m->pos,0,-1534,-3350);set_mario_action(m,ACT_IDLE,0);
            active=0;started_boss=frames;return;
        }
        if(boss&&started_boss&&m->area->index==3){
            struct Object* controller=NULL,*eye=NULL;
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){
                struct Object* o=&gObjectPool[i];if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE))continue;
                if(o->behavior==segmented_to_virtual(bhvEyerokBoss))controller=o;
                if(o->behavior==segmented_to_virtual(bhvEyerokHand)&&o->oAction==EYEROK_HAND_ACT_SHOW_EYE&&o->oAnimState<3)eye=o;
            }
            if(controller&&(int)controller->oAction!=printed_action){
                printed_action=controller->oAction;
                fprintf(stderr,"SMB EYEROK REPLAY boss=%d hands=%d\n",printed_action,controller->oEyerokBossNumHands);
            }
            if(eye&&(frames%31==0||frames%31==1)){
                float x=sins(eye->oFaceAngleYaw),z=coss(eye->oFaceAngleYaw);
                vec3f_set(m->pos,eye->oPosX+x*190,-1534,eye->oPosZ+z*190);
                m->faceAngle[1]=eye->oFaceAngleYaw+0x8000;
                set_mario_action(m,ACT_IDLE,0);active=0;
                scripted_facing.ready=1;
                scripted_facing.yaw=m->faceAngle[1]*(6.28318530718f/65536.f);
                if(getenv("SMB_EYEROK_TRACE"))fprintf(stderr,"SMB EYEROK REPLAY SETUP frame=%u yaw=%d eye=%d\n",
                    frames,m->faceAngle[1],eye->oAnimState);
            } else if(!eye&&frames%120==0&&controller&&printed_action==EYEROK_BOSS_ACT_FIGHT){
                vec3f_set(m->pos,0,-1534,-3000);set_mario_action(m,ACT_IDLE,0);active=0;
            }
        }
        if(!boss&&m->area->index==2&&frames>=32&&!interaction_placed){
            vec3f_set(m->pos,0,1410,2860);
            set_mario_action(m,ACT_IDLE,0);active=0;interaction_placed=gGlobalTimer;return;
        }
        if(!boss&&interaction_placed&&m->area->index==2&&smb_overhead_hanging(m->action)){
            unsigned elapsed=gGlobalTimer-interaction_placed;
            if(elapsed<105)m->input|=INPUT_A_DOWN;
            else m->input&=~INPUT_A_DOWN;
            if(elapsed>=62&&elapsed<105){m->input|=INPUT_NONZERO_ANALOG;m->intendedMag=25;m->intendedYaw=0x4000;}
            if(elapsed%4==0)fprintf(stderr,"SMB GRATE REPLAY tick=%u action=%08x x=%.2f y=%.2f z=%.2f\n",elapsed,m->action,m->pos[0],m->pos[1],m->pos[2]);
        }
        return;
    }
    if(!strcmp(test,"cannon-land")) {
        if(gCurrLevelNum==LEVEL_BOB&&frames==45&&!interaction_placed) {
            vec3f_set(m->pos,3519.65f,714.37f,1098.04f);
            m->floorHeight=find_floor(m->pos[0],m->pos[1]+48,m->pos[2],&m->floor);
            m->action=ACT_SHOT_FROM_CANNON;
            m->vel[1]=-63;
            set_mario_action(m,ACT_DIVE_SLIDE,0);active=0;interaction_placed=1;
            fprintf(stderr,"SMB CANNON REPLAY y=%.2f floor=%.2f type=%04x normal=%.3f vy=%.2f\n",
                m->pos[1],m->floorHeight,m->floor?m->floor->type:0xffff,m->floor?m->floor->normal.y:0,m->vel[1]);
        }
        if(interaction_placed&&frames>=45&&frames<105)
            fprintf(stderr,"SMB CANNON REPLAY TICK frame=%u y=%.2f floor=%.2f grounded=%d level=%d\n",
                frames,m->pos[1],m->floorHeight,snapshot.grounded,gCurrLevelNum);
        return;
    }
    if(!strcmp(test,"heavy-box")) {
        if(gCurrLevelNum==LEVEL_BOB&&frames==25&&!interaction_placed) {
            vec3f_set(m->pos,-3931.60f,207.f,6747.66f);
            m->floorHeight=find_floor(m->pos[0],m->pos[1]+35,m->pos[2],&m->floor);
            memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);active=0;interaction_placed=1;
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
                struct Object* object=&gObjectPool[i];
                if((object->activeFlags&ACTIVE_FLAG_ACTIVE)&&object->behavior==segmented_to_virtual(bhvBreakableBox)&&
                   hypotf(object->oPosX-m->pos[0],object->oPosZ-m->pos[2])<160){interaction_object=object;break;}
            }
            fprintf(stderr,"SMB HEAVY BOX FIXTURE floor=%.2f box=%d\n",m->floorHeight,interaction_object!=NULL);
        }
        if(interaction_object&&frames==100)
            fprintf(stderr,"SMB HEAVY BOX RESULT broken=%d\n",!(interaction_object->activeFlags&ACTIVE_FLAG_ACTIVE)||
                interaction_object->behavior!=segmented_to_virtual(bhvBreakableBox));
        return;
    }
    if(!strcmp(test,"shell-whomp")) {
        if(gCurrLevelNum!=LEVEL_WF)return;
        if(!interaction_object&&frames>=25)for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
            struct Object* object=&gObjectPool[i];
            if((object->activeFlags&ACTIVE_FLAG_ACTIVE)&&object->behavior==segmented_to_virtual(bhvWhompKingBoss)) {
                interaction_object=object;object->oCollisionDistance=4000;
                vec3f_set(m->pos,object->oPosX+600,object->oPosY+3,object->oPosZ);
                memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);active=0;
                object->oAction=6;object->oSubAction=0;object->oFaceAnglePitch=0x4000;object->oHealth=3;
                break;
            }
        }
        if(!interaction_object)return;
        if(frames>30&&frames<55&&interaction_object->oHealth==3)interaction_object->oTimer=10;
        if(frames==38) {
            float low[3],high[3];
            if(!smb_whomp_bounds(interaction_object,low,high))return;
            float point[3]={low[0]-180,high[1]+25,(low[2]+high[2])*.5f};
            float old_x=snapshot.facing[0],old_z=snapshot.facing[2];
            snapshot.facing[0]=1;snapshot.facing[2]=0;smb_inhale_spit_shell(point);
            snapshot.facing[0]=old_x;snapshot.facing[2]=old_z;
        }
        if(frames==75)fprintf(stderr,"SMB INHALE WHOMP RESULT health=%d\n",interaction_object->oHealth);
        return;
    }
    if(!strcmp(test,"haunt-elevator")) {
        if(gCurrLevelNum!=LEVEL_BBH)return;
        if(!interaction_object&&frames>=35) {
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){
                struct Object* object=&gObjectPool[i];
                if((object->activeFlags&ACTIVE_FLAG_ACTIVE)&&object->behavior==segmented_to_virtual(bhvMeshElevator)){
                    interaction_object=object;break;
                }
            }
            if(!interaction_object)return;
            m->pos[0]=-2869.47f;m->pos[2]=5447.22f;
            m->pos[1]=interaction_object->oPosY+30;
            m->floorHeight=find_floor(m->pos[0],m->pos[1]+60,m->pos[2],&m->floor);
            memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_FREEFALL,0);active=0;
        }
        if(interaction_object) {
            struct Object* lift=interaction_object;
            /* Exercise the return journey with the same rider and real lift. */
            if(frames==280&&lift->oAction==3&&lift->oPosY==lift->oElevatorUnkF4) {
                lift->oAction=1;lift->oTimer=0;
            }
            fprintf(stderr,"SMB ELEVATOR TEST frame=%u action=%d attached=%d grounded=%d rider=%.3f platform=%.3f\n",
                frames,lift->oAction,m->marioObj->platform==lift,snapshot.grounded,m->pos[1],lift->oPosY);
        }
        return;
    }
    if(!strcmp(test,"pichu-audio")) {
        if(frames==25&&!interaction_placed) {
            float x=-6400,z=6200,height=300;
            if(gCurrLevelNum==LEVEL_CASTLE_COURTYARD) {x=-329.8f;z=-2373.68f;}
            if(gCurrLevelNum==LEVEL_BBH) {x=2625.75f;z=4806.08f;height=0;}
            if(gCurrLevelNum==LEVEL_CASTLE) {x=-1100;z=1902;height=450;}
            struct Surface* floor=NULL;
            float y=find_floor(x,height,z,&floor);
            if(!floor)return;
            if(getenv("SMB_PICHU_WALL")) {
                Vec3f from={x,y+55,z},ray={-1500,0,0},hit;struct Surface* wall=NULL;
                find_surface_on_ray(from,ray,&wall,hit);
                if(wall&&fabsf(wall->normal.y)<.25f) {
                    x=hit[0]+77;y=find_floor(x,y+150,z,&floor);
                    fprintf(stderr,"SMB PICHU WALL distance=77 x=%.2f y=%.2f z=%.2f\n",x,y,z);
                }
            }
            m->pos[0]=x;m->pos[1]=y+3;m->pos[2]=z;m->floor=floor;m->floorHeight=y;
            memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);active=0;interaction_placed=1;
            fprintf(stderr,"SMB JOLT FIXTURE level=%d xyz=%.2f,%.2f,%.2f\n",gCurrLevelNum,x,y,z);
        }
        return;
    }
    if(!strcmp(test,"world-inhale")) {
        const char* prey=getenv("SMB_INHALE_PREY");
        if(gCurrLevelNum==LEVEL_BOB&&frames==25&&!interaction_placed) {
            m->pos[0]=-6400;m->pos[2]=6200;
            m->floorHeight=find_floor(m->pos[0],300,m->pos[2],&m->floor);m->pos[1]=m->floorHeight+3;
            memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);active=0;interaction_placed=1;
        }
        if(gCurrLevelNum!=LEVEL_BOB||!active||!(snapshot.abilities&SMB_INHALE_ACTIVE))return;
        static unsigned spawned;
        unsigned round=!prey&&frames>=100?2:1;
        if(spawned==round)return;
        float distance=prey&&(!strcmp(prey,"reach")||!strcmp(prey,"outside"))?
            (!strcmp(prey,"outside")?355:snapshot.kind==4?256:302):165;
        float x=m->pos[0]+snapshot.facing[0]*distance,z=m->pos[2]+snapshot.facing[2]*distance;
        struct Surface* floor=NULL;float y=find_floor(x,m->pos[1]+180,z,&floor);
        if(!floor)return;
        const BehaviorScript* behavior=round==1?bhvGoomba:bhvKoopa;
        int model=round==1?MODEL_GOOMBA:MODEL_KOOPA_WITH_SHELL;
        if(prey&&!strcmp(prey,"box")) {behavior=bhvBreakableBoxSmall;model=MODEL_BREAKABLE_BOX_SMALL;}
        if(prey&&!strcmp(prey,"penguin")) {behavior=bhvSmallPenguin;model=MODEL_PENGUIN;}
        if(prey&&!strcmp(prey,"bomb")) {behavior=bhvBobomb;model=MODEL_BLACK_BOBOMB;}
        interaction_object=spawn_object_abs_with_rot(gMarioObject,0,model,behavior,x,y,z,0,0,0);
        if(!interaction_object)return;
        interaction_object->parentObj=interaction_object;
        if(prey&&!strcmp(prey,"penguin")) {
            interaction_object->oBehParams=0x00010000;
            interaction_object->oBehParams2ndByte=1;
        }
        spawned=round;
        if(round==2) {
            interaction_object->oBehParams2ndByte=KOOPA_BP_NORMAL;interaction_object->oBehParams=KOOPA_BP_NORMAL<<16;
            for(int i=0;i<3;i++) {
                float placement=350+225*i;
                x=m->pos[0]+snapshot.facing[0]*placement;z=m->pos[2]+snapshot.facing[2]*placement;
                y=find_floor(x,m->pos[1]+180,z,&floor);
                if(floor) {
                    struct Object* target=spawn_object_abs_with_rot(gMarioObject,0,
                        i==2?MODEL_BREAKABLE_BOX_SMALL:MODEL_GOOMBA,i==2?bhvBreakableBoxSmall:bhvGoomba,
                        x,y,z,0,0,0);
                    if(target)target->parentObj=target;
                }
            }
        }
        fprintf(stderr,"SMB INHALE FIXTURE round=%u frame=%u range=%.2f prey=%s\n",round,frames,distance,prey?prey:"enemy/koopa");
        return;
    }
    if(!strcmp(test,"dark-world-wheel")) {
        if(gCurrLevelNum!=LEVEL_BITDW||frames<40)return;
        if(frames==40) {
            m->pos[0]=-310;m->pos[1]=-1470;m->pos[2]=3526;
            memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_FREEFALL,0);active=0;
        }
        if(!interaction_placed) {
            struct Object* wheel=cur_obj_nearest_object_with_behavior(bhvFerrisWheelPlatform);
            if(!wheel)return;
            float x=wheel->oPosX-36,z=wheel->oPosZ+145;
            struct Surface* floor=NULL;float y=find_floor(x,wheel->oPosY+125,z,&floor);
            if(!floor||floor->object!=wheel)return;
            m->pos[0]=x;m->pos[1]=y+3;m->pos[2]=z;m->floor=floor;m->floorHeight=y;
            memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);
            active=0;interaction_placed=1;interaction_object=wheel;
        }
        fprintf(stderr,"SMB WHEEL RIDE frame=%u attached=%d grounded=%d offset=%.3f,%.3f,%.3f platform=%.3f,%.3f,%.3f\n",
            frames,m->floor&&m->floor->object==interaction_object,snapshot.grounded,m->pos[0]-interaction_object->oPosX,
            m->pos[1]-interaction_object->oPosY,m->pos[2]-interaction_object->oPosZ,
            interaction_object->oPosX,interaction_object->oPosY,interaction_object->oPosZ);
        return;
    }
    if(!strcmp(test,"dark-world-amp")) {
        if(gCurrLevelNum!=LEVEL_BITDW||frames<40)return;
        if(!interaction_placed) {
            m->pos[0]=-6665.32f;m->pos[2]=864.09f;
            m->floorHeight=find_floor(m->pos[0],225,m->pos[2],&m->floor);
            m->pos[1]=m->floorHeight+3;
            memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);
            active=0;interaction_placed=1;
        }
        if(frames==55&&!interaction_object) {
            interaction_object=spawn_object_abs_with_rot(gMarioObject,0,MODEL_AMP,bhvCirclingAmp,
                m->pos[0]-25,m->pos[1]+15,m->pos[2]+25,0,0,0);
            interaction_object->oBehParams2ndByte=AMP_BP_ROT_RADIUS_0;
            interaction_object->oBehParams=AMP_BP_ROT_RADIUS_0<<16;
            fprintf(stderr,"SMB AMP FIXTURE x=%.2f y=%.2f z=%.2f floor=%.2f\n",m->pos[0],m->pos[1],m->pos[2],m->floorHeight);
        }
        if(interaction_object&&snapshot.percent>0)interaction_object->activeFlags=ACTIVE_FLAG_DEACTIVATED;
        return;
    }
    if(!strcmp(test,"dark-world-jump")) {
        if(gCurrLevelNum==LEVEL_BITDW&&frames>=40&&!interaction_placed) {
            m->pos[0]=-5195.52f;m->pos[2]=-2067.11f;
            m->floorHeight=find_floor(m->pos[0],1329,m->pos[2],&m->floor);
            m->pos[1]=m->floorHeight+3;
            memset(m->vel,0,sizeof m->vel);set_mario_action(m,ACT_IDLE,0);
            active=0;interaction_placed=1;
        }
        return;
    }
    if(!strcmp(test,"bowser-recovery")) {
        if(gCurrLevelNum==LEVEL_BITDW&&frames>=40&&!interaction_placed) {
            m->pos[0]=-3157.7f;m->pos[1]=-3320.09f;m->pos[2]=4477.07f;
            memset(m->vel,0,sizeof m->vel);m->floorHeight=find_floor(m->pos[0],m->pos[1]+100,m->pos[2],&m->floor);
            set_mario_action(m,ACT_FREEFALL,0);
            active=0;interaction_placed=1;
        }
        return;
    }
    if(!strcmp(test,"wing-control")) {
        if(gCurrLevelNum==LEVEL_BOB&&frames>=35&&!interaction_placed) {
            m->pos[0]=-6400;m->pos[1]=2800;m->pos[2]=6200;
            m->faceAngle[0]=m->faceAngle[1]=m->faceAngle[2]=0;
            memset(m->angleVel,0,sizeof m->angleVel);mario_set_forward_vel(m,20);
            m->flags|=MARIO_WING_CAP|MARIO_CAP_ON_HEAD;m->capTimer=900;
            set_mario_action(m,ACT_FLYING,1);active=0;interaction_placed=1;
        }
        if(interaction_placed&&frames<105) {
            m->controller->stickX=frames<65?44:frames<90?-44:0;
            m->controller->stickY=frames<65?27:frames<90?-27:0;
            fprintf(stderr,"SMB WING SAMPLE frame=%u action=%08x x=%.3f y=%.3f z=%.3f speed=%.3f yaw=%d pitch=%d rate=%d,%d\n",
                frames,m->action,m->pos[0],m->pos[1],m->pos[2],m->forwardVel,m->faceAngle[1],m->faceAngle[0],m->angleVel[1],m->angleVel[0]);
        }
        if(interaction_placed&&frames==103)m->flags&=~MARIO_WING_CAP;
        return;
    }
    if(!strcmp(test,"pose-roster"))return;
    if(smb_followup_test(m,test))return;

    if(!strcmp(test,"projectile-motion")){
        if(!interaction_placed&&frames>=24&&gCurrLevelNum==LEVEL_BOB) {
            m->pos[0]=-6400;m->pos[2]=6200;
            m->floorHeight=find_floor(m->pos[0],300,m->pos[2],&m->floor);
            const char* wall_test=getenv("SMB_PROJECTILE_WALL");
            if(wall_test&&*wall_test){
                Vec3f from={m->pos[0],m->floorHeight+95,m->pos[2]},ray={-1500,0,0},hit;
                struct Surface* wall=NULL;
                find_surface_on_ray(from,ray,&wall,hit);
                if(wall&&fabsf(wall->normal.y)<.25f){
                    m->pos[0]=hit[0]+260.f;
                    m->floorHeight=find_floor(m->pos[0],300,m->pos[2],&m->floor);
                }
            }
            m->pos[1]=m->floorHeight+3;
            memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);
            active=0;interaction_placed=1;
        }
        if(getenv("SMB_SHADOW_BALL_TEST")){
            static unsigned released;
            for(unsigned i=0;i<snapshot.item_count;i++) {
                const SmbItem* projectile=&snapshot.item[i];
                if(projectile->flags&8||!hypotf(projectile->velocity[0],projectile->velocity[2]))continue;
                if(released==projectile->id)continue;
                released=projectile->id;
                fprintf(stderr,"SMB SHADOW BALL RELEASE id=%u kind=%u origin=%.5f,%.5f,%.5f actor=%.5f,%.5f,%.5f face=%.5f,%.5f velocity=%.5f,%.5f\n",
                        projectile->id,projectile->kind,projectile->position[0],projectile->position[1],projectile->position[2],
                        snapshot.x,snapshot.y,snapshot.z,snapshot.facing[0],snapshot.facing[2],projectile->velocity[0],projectile->velocity[2]);
            }
        }
        return;
    }
    if(!strcmp(test,"ship-swim")){
        static int warped,drowning;
        if(gCurrLevelNum!=LEVEL_JRB||m->area->index!=2) {
            if(!warped&&frames>=25){extern void initiate_warp(s16,s16,s16,s32);initiate_warp(LEVEL_JRB,2,10,0);warped=1;active=0;}
            return;
        }
        if(!smb_ship_fixture){
            m->pos[0]=928;m->pos[1]=1150;m->pos[2]=-1248;
            m->waterLevel=find_water_level(m->pos[0],m->pos[2]);
            memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_WATER_IDLE,0);
            smb_ship_fixture=frames;active=0;
        }
        unsigned elapsed=frames-smb_ship_fixture;
        if(elapsed%5==0&&m->action==ACT_WATER_IDLE)
            fprintf(stderr,"SMB SHIP SWIM t=%u x=%.4f y=%.4f z=%.4f dir=%.5f,%.5f\n",elapsed,m->pos[0],m->pos[1],m->pos[2],snapshot.facing[0],snapshot.facing[2]);
        if(!drowning&&getenv("SMB_SHIP_DROWN_TEST")&&elapsed>=65){
            air_remaining=0x105;drowning=1;
        }
        return;
    }
    if(!strcmp(test,"pole-top")){
        static unsigned tick;
        if(!interaction_placed&&frames>=25)for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){
            struct Object* pole=&gObjectPool[i];
            if(!(pole->activeFlags&ACTIVE_FLAG_ACTIVE)||!(pole->oInteractType&INTERACT_POLE))continue;
            if(gCurrLevelNum==LEVEL_WF&&pole->behavior!=segmented_to_virtual(bhvGiantPole))continue;
            m->pos[0]=pole->oPosX;m->pos[1]=pole->oPosY+pole->hitboxHeight-300;m->pos[2]=pole->oPosZ;
            memset(m->vel,0,sizeof m->vel);m->forwardVel=0;
            m->usedObj=NULL;set_mario_action(m,ACT_FREEFALL,0);
            extern u32 interact_pole(struct MarioState*,u32,struct Object*);
            if(!interact_pole(m,INTERACT_POLE,pole)){fprintf(stderr,"SMB HOST FAIL cannot grab top fixture pole\n");exit(2);}
            active=0;interaction_placed=1;
            break;
        }
        if(interaction_placed){
            tick++;
            m->controller->stickX=3;
            m->controller->stickY=tick<90?64:0;
            smb_host_controller_state(tick==90?1u<<SDL_CONTROLLER_BUTTON_X:0,0,0,1);
        }
        return;
    }

    if(!strcmp(test,"penguin-dialog")){
        static unsigned started,ended,reported;
        if(!interaction_placed&&frames>=25) {
            m->pos[0]=3533.08f;m->pos[2]=4354.63f;
            m->floorHeight=find_floor(m->pos[0],-4500,m->pos[2],&m->floor);
            m->pos[1]=m->floorHeight+3;
            memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);
            active=0;interaction_placed=1;
        }
        if(m->action==ACT_READING_NPC_DIALOG&&!started){started=1;fprintf(stderr,"SMB PENGUIN DIALOG BEGIN\n");}
        if(started&&get_dialog_id()!=-1&&gGlobalTimer%12==0) {
            gPlayer1Controller->buttonPressed|=A_BUTTON;
            if(gPlayer3Controller)gPlayer3Controller->buttonPressed|=A_BUTTON;
        }
        if(started&&!ended&&get_dialog_id()==-1&&!smb_dialog_action(m->action))ended=frames;
        if(ended&&!reported&&frames>=ended+12) {
            reported=1;
            fprintf(stderr,"SMB PENGUIN DIALOG END floor=%.4f y=%.4f ground=%u lives=%d\n",m->floorHeight,m->pos[1],snapshot.grounded,m->numLives);
        }
        return;
    }
    if(!strcmp(test,"door-approach")){
        if(!interaction_placed&&frames>=25)for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){
            struct Object* o=&gObjectPool[i];
            if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||!(o->oInteractType&INTERACT_DOOR)||(o->oBehParams>>24)!=3)continue;
            float x=sins(o->oMoveAngleYaw),z=coss(o->oMoveAngleYaw);
            m->pos[0]=o->oPosX+170*x+38*z;m->pos[2]=o->oPosZ+170*z-38*x;
            m->floorHeight=find_floor(m->pos[0],o->oPosY+100,m->pos[2],&m->floor);m->pos[1]=m->floorHeight+3;
            memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);
            interaction_object=o;interaction_placed=1;active=0;
            fprintf(stderr,"SMB DOOR APPROACH FIXTURE object=%u floor=%.3f\n",i,m->floorHeight);
            break;
        }
        return;
    }

    if(!strcmp(test,"bobomb-floor")) {
        static unsigned tick;static int phase;
        if(!phase&&frames>=25) {
            m->pos[0]=6960.08f;m->pos[2]=-6133.85f;m->pos[1]=find_floor(m->pos[0],2200,m->pos[2],&m->floor)+3;
            m->floorHeight=m->pos[1]-3;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);active=0;phase=1;tick=0;
        }
        if(!phase)return;
        tick++;
        if(tick==20) {
            interaction_object=spawn_object_abs_with_rot(gMarioObject,0,MODEL_BLACK_BOBOMB,bhvBobomb,(s16)m->pos[0],(s16)m->pos[1],(s16)m->pos[2]-80,0,0,0);
            interaction_object->parentObj=interaction_object;
        }
        if(tick==25) {
            m->usedObj=m->interactObj=interaction_object;mario_grab_used_object(m);set_mario_action(m,ACT_HOLD_IDLE,0);active=0;world_carry=1;
            fprintf(stderr,"SMB BOBOMB BEGIN held=%d x=%.4f y=%.4f z=%.4f\n",m->heldObj!=NULL,m->pos[0],m->pos[1],m->pos[2]);
        }
        if(tick==55)m->input|=INPUT_B_PRESSED;
        struct Surface* floor=NULL;float y=find_floor(m->pos[0],2200,m->pos[2],&floor);
        fprintf(stderr,"SMB BOBOMB FLOOR tick=%u action=%08x held=%d active=%d x=%.4f y=%.4f z=%.4f floor=%.4f grounded=%u lives=%d\n",tick,m->action,m->heldObj!=NULL,active,m->pos[0],m->pos[1],m->pos[2],y,snapshot.grounded,m->numLives);
        return;
    }

    if(!strcmp(test,"carry-walk")&&getenv("SMB_CARRY_ROSTER")) {
        static const unsigned roster[]={8,2,0,1,4,5,6,19,11,12,14,13,16,17,15,10,7,9,18,21,22,20,24,3,25,23,34,35,36,37,38,39,40};
        static unsigned phase,tick,switched_at;static int initialized,focused;
        unsigned focus=getenv("SMB_CARRY_FOCUS")?(unsigned)atoi(getenv("SMB_CARRY_FOCUS")):99;
        if(!focused&&focus<33){phase=focus;focused=1;}
        if(frames<25)return;
        if(phase>=33||(focused&&phase>focus)){if(initialized!=2){if(focused)fprintf(stderr,"SMB CARRY FOCUS COMPLETE phase=%u forms=1\n",focus);else fprintf(stderr,"SMB CARRY SUITE COMPLETE forms=33\n");initialized=2;}return;}
        if(!initialized) {
            if(embedded_celebrate)embedded_celebrate(0,NULL);
            if(embedded_switch(roster[phase],0)){fprintf(stderr,"SMB HOST FAIL carry roster switch\n");exit(2);}
            m->heldObj=NULL;world_carry=0;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;
            m->pos[0]=-1328;m->pos[1]=260;m->pos[2]=4664;m->faceAngle[1]=0x4000;
            set_mario_action(m,ACT_IDLE,0);active=0;switched_at=frames;initialized=3;return;
        }
        /* Character replacement is committed by the next native step. Do not
         * suspend that step by entering host carrying in the same tick. */
        if(initialized==3) {
            if(frames-switched_at<6)return;
            interaction_object=spawn_object_abs_with_rot(gMarioObject,0,MODEL_BREAKABLE_BOX_SMALL,bhvBreakableBoxSmall,-1328,260,4580,0,0,0);
            if(getenv("SMB_CARRY_SHELL")){interaction_object->activeFlags=ACTIVE_FLAG_DEACTIVATED;interaction_object=spawn_object_abs_with_rot(gMarioObject,0,MODEL_KOOPA_SHELL,bhvKoopaShellUnderwater,-1328,260,4580,0,0,0);interaction_object->oFlags|=OBJ_FLAG_HOLDABLE;}
            interaction_object->parentObj=interaction_object;interaction_object->oInteractType=INTERACT_GRABBABLE;
            m->usedObj=m->interactObj=interaction_object;mario_grab_used_object(m);
            set_mario_action(m,(phase%2&&!getenv("SMB_CARRY_SHELL")&&!getenv("SMB_CARRY_JUMP"))?ACT_HOLD_HEAVY_IDLE:ACT_HOLD_IDLE,0);world_carry=1;active=0;tick=0;initialized=1;
            fprintf(stderr,"SMB CARRY SUITE BEGIN phase=%u external=%u heavy=%u staged_carry=1\n",phase,roster[phase],phase%2);
        }
        /* Keep the test prop out of the visual rig review. Its real carried
         * state and throw/release behavior remain exercised. */
        if(interaction_object&&!getenv("SMB_CARRY_SHOW_PROP"))interaction_object->header.gfx.sharedChild=NULL;
        tick++;
        if(tick<95&&!m->heldObj){fprintf(stderr,"SMB HOST FAIL carry lost object phase=%u tick=%u\n",phase,tick);exit(2);}
        int moving=tick>=15&&tick<75;
        m->input=moving?INPUT_NONZERO_ANALOG:0;m->intendedMag=moving?24:0;m->intendedYaw=tick<45?0x4000:0x6000;
        if(getenv("SMB_CARRY_JUMP")){
            if(tick==28)m->input|=INPUT_A_PRESSED;
            if(tick>=29&&tick<=53){m->input|=INPUT_NONZERO_ANALOG;m->intendedMag=32;m->intendedYaw=(s16)(0x4000+(tick-29)*0xccc);}
            if(tick>=28&&tick<=58)fprintf(stderr,"SMB CARRY AIR phase=%u tick=%u action=%08x yaw=%d intended=%d y=%.3f vx=%.3f vz=%.3f\n",phase,tick,m->action,m->faceAngle[1],m->intendedYaw,m->pos[1],m->vel[0],m->vel[2]);
        }
        if(tick==95)m->input|=INPUT_B_PRESSED;
        unsigned shot=tick==10?1:tick==35?2:tick==65?3:tick==90?4:tick==98?5:tick==103?6:0;
        if(shot)smb_carry_capture_tag=shot<=4?phase*4+shot:500+shot;
        if(tick==135) {
            int released=!m->heldObj;
            fprintf(stderr,"SMB CARRY SUITE RESULT phase=%u external=%u released=%d\n",phase,roster[phase],released);
            if(!released){fprintf(stderr,"SMB HOST FAIL carry release\n");exit(2);}
            if(interaction_object)interaction_object->activeFlags=ACTIVE_FLAG_DEACTIVATED;
            interaction_object=NULL;initialized=0;phase++;
        }
        return;
    }
    if(!strcmp(test,"king-carry")) {
        /* Stage the map's real King Bob-omb into SM64's real carried state.
         * This isolates hold/throw presentation; it is not grab-input proof. */
        if(!interaction_placed&&frames>=25)for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
            struct Object* o=&gObjectPool[i];if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||o->behavior!=segmented_to_virtual(bhvKingBobomb))continue;
            interaction_object=o;m->pos[0]=o->oPosX-100*sins(o->oMoveAngleYaw);m->pos[2]=o->oPosZ-100*coss(o->oMoveAngleYaw);
            m->pos[1]=find_floor(m->pos[0],o->oPosY+300,m->pos[2],&m->floor);m->floorHeight=m->pos[1];m->faceAngle[1]=o->oMoveAngleYaw;
            if(getenv("SMB_KING_CARRY_WALK")){m->pos[0]=-1328;m->pos[2]=4664;m->pos[1]=find_floor(m->pos[0],2000,m->pos[2],&m->floor);m->floorHeight=m->pos[1];m->faceAngle[1]=0x4000;}
            m->usedObj=m->interactObj=o;mario_grab_used_object(m);set_mario_action(m,ACT_HOLD_HEAVY_IDLE,0);world_carry=1;active=0;interaction_placed=1;
            fprintf(stderr,"SMB KING CARRY BEGIN held=%d map_object=1 staged_carry=1\n",m->heldObj==o);break;
        }
        if(interaction_placed){interaction_tick++;if(getenv("SMB_KING_CARRY_WALK")&&m->heldObj){int moving=interaction_tick>=15&&interaction_tick<40;m->input=moving?INPUT_NONZERO_ANALOG:0;m->intendedMag=moving?20:0;m->intendedYaw=0x4000;}
            if(interaction_tick==50)m->input|=INPUT_B_PRESSED;
            if(getenv("SMB_KING_CARRY_WALK")){unsigned shot=interaction_tick==10?1:interaction_tick==30?2:interaction_tick==45?3:0;if(shot)smb_carry_capture_tag=200+shot;}
        }
        return;
    }
    if(!strcmp(test,"door-pose")) {
        if(!interaction_placed&&frames>=25)for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
            struct Object* o=&gObjectPool[i];if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||!(o->oInteractType&INTERACT_DOOR)||o->oPosY<0||gCurrLevelNum!=LEVEL_CASTLE)continue;
            if(getenv("SMB_STAR_UNLOCK_TEST")&&((o->oBehParams>>24)==0||(o->oBehParams>>24)>50))continue;
            if(getenv("SMB_DOOR_ART_TEST")&&(o->oBehParams>>24)!=(unsigned)atoi(getenv("SMB_DOOR_ART_KIND")?:"3"))continue;
            if(getenv("SMB_DOOR_ART_TEST")){
                if(getenv("SMB_DOOR_ART_BEAM"))save_file_clear_flags(SAVE_FLAG_HAVE_WING_CAP);
                m->pos[0]=o->oPosX+sins(o->oMoveAngleYaw)*350;
                m->pos[2]=o->oPosZ+coss(o->oMoveAngleYaw)*350;
                m->floorHeight=find_floor(m->pos[0],o->oPosY+100,m->pos[2],&m->floor);
                m->pos[1]=m->floorHeight+6;
                m->faceAngle[1]=o->oMoveAngleYaw;
                memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);
                m->usedObj=o;interaction_placed=1;active=0;
                fprintf(stderr,"SMB 3-STAR EMBLEM pos=%.0f,%.0f,%.0f angle=%d\n",o->oPosX,o->oPosY,o->oPosZ,o->oMoveAngleYaw);
                break;
            }
            int side=getenv("SMB_DOOR_REVERSE")?-1:1;
            m->pos[0]=o->oPosX+side*sins(o->oMoveAngleYaw)*90;m->pos[1]=o->oPosY;m->pos[2]=o->oPosZ+side*coss(o->oMoveAngleYaw)*90;
            m->faceAngle[1]=o->oMoveAngleYaw+(side>0?0x8000:0);m->forwardVel=10;set_mario_action(m,ACT_WALKING,0);
            extern u32 interact_door(struct MarioState*,u32,struct Object*);int opened=interact_door(m,INTERACT_DOOR,o);
            if(getenv("SMB_STAR_UNLOCK_TEST")){m->usedObj=m->interactObj=interaction_object=o;set_mario_action(m,ACT_UNLOCKING_STAR_DOOR,side>0?0:2);opened=1;}
            interaction_placed=1;active=0;fprintf(stderr,"SMB DOOR BEGIN opened=%d action=%08x\n",opened,m->action);break;
        }
        return;
    }
    if(!strcmp(test,"tree-pose")) {
        if(!interaction_placed&&frames>=25) {
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){struct Object* o=&gObjectPool[i];if((o->activeFlags&ACTIVE_FLAG_ACTIVE)&&(o->oInteractType&INTERACT_POLE)){interaction_object=o;break;}}
            if(!interaction_object){fprintf(stderr,"SMB HOST FAIL no real tree/pole\n");exit(2);}
            m->pos[0]=interaction_object->oPosX;m->pos[1]=interaction_object->oPosY+200;m->pos[2]=interaction_object->oPosZ;
            m->forwardVel=20;set_mario_action(m,ACT_FREEFALL,0);extern u32 interact_pole(struct MarioState*,u32,struct Object*);
            int grabbed=interact_pole(m,INTERACT_POLE,interaction_object);interaction_placed=1;active=0;fprintf(stderr,"SMB TREE BEGIN grabbed=%d\n",grabbed);
        }
        if(getenv("SMB_CLIMB_TEST")&&interaction_placed==1&&m->controller)m->controller->stickY=interaction_tick<80?64:0;
        if(interaction_placed==1&&++interaction_tick>=100){m->pos[0]+=300;set_mario_action(m,ACT_FREEFALL,0);m->usedObj=NULL;active=0;interaction_placed=2;fprintf(stderr,"SMB TREE END held_ticks=%u fixture_moved_clear=1\n",interaction_tick);}
        return;
    }
    if(!strcmp(test,"enemy-damage")) {
        if(!interaction_placed&&frames>=25){m->pos[0]=-1328;m->pos[1]=270;m->pos[2]=4664;set_mario_action(m,ACT_IDLE,0);active=0;interaction_placed=1;}
        if(interaction_placed){interaction_tick++;if(interaction_tick==15){interaction_object=spawn_object_abs_with_rot(gMarioObject,0,MODEL_GOOMBA,bhvGoomba,(s16)m->pos[0]+15,(s16)m->pos[1],(s16)m->pos[2],0,0,0);interaction_object->parentObj=interaction_object;}
            if(interaction_tick>15&&interaction_tick<25&&interaction_object){interaction_object->oPosX=m->pos[0]+10;interaction_object->oPosZ=m->pos[2];interaction_object->oPosY=m->pos[1];}
        }
        return;
    }
    if(!strcmp(test,"painting-hud")) {
        if(!interaction_placed&&frames>=25&&gCurrentArea->paintingWarpNodes)for(int i=0;i<gSurfacesAllocated;i++) {
#ifdef SMB_COOP_CAMPAIGN
            struct Surface* f=smb_coop_surface(i);if(!f)continue;
#else
            struct Surface* f=&sSurfacePool[i];
#endif
            int n=f->type-SURFACE_PAINTING_WARP_D3;
            if(n<0||n>=45||(gCurrentArea->paintingWarpNodes[n].destLevel&0x7f)!=LEVEL_BOB)continue;
            m->pos[0]=(f->vertex1[0]+f->vertex2[0]+f->vertex3[0])/3.f;
            m->pos[1]=(f->vertex1[1]+f->vertex2[1]+f->vertex3[1])/3.f+1;
            m->pos[2]=(f->vertex1[2]+f->vertex2[2]+f->vertex3[2])/3.f;
            set_mario_action(m,ACT_FREEFALL,0);active=0;interaction_placed=1;fprintf(stderr,"SMB PAINTING BEGIN type=%x\n",f->type);break;
        }
        return;
    }
    if(!strcmp(test,"castle-probe")) {
        if(!interaction_placed&&frames>=25) {
            interaction_placed=1;
            for(unsigned i=0;i<(unsigned)gSurfacesAllocated;i++) {
#ifdef SMB_COOP_CAMPAIGN
                struct Surface* f=smb_coop_surface(i);if(!f)continue;
#else
                struct Surface* f=&sSurfacePool[i];
#endif
                if(fabsf(f->normal.y)>.001f)continue;
                int low=fminf(f->vertex1[1],fminf(f->vertex2[1],f->vertex3[1])),high=fmaxf(f->vertex1[1],fmaxf(f->vertex2[1],f->vertex3[1]));
                if(high-low>100||high-low<5)continue;
                fprintf(stderr,"SMB RAW RISER i=%u type=%x p=%d,%d,%d;%d,%d,%d;%d,%d,%d normal=%.4f,%.4f\n",i,f->type,f->vertex1[0],f->vertex1[1],f->vertex1[2],f->vertex2[0],f->vertex2[1],f->vertex2[2],f->vertex3[0],f->vertex3[1],f->vertex3[2],f->normal.x,f->normal.z);
            }
            for(int z=-2200;z<=1600;z+=25){struct Surface* f=NULL;float y=find_floor(0,2500,z,&f);fprintf(stderr,"SMB CASTLE FLOOR x=0 z=%d y=%.2f\n",z,y);}
        }
        return;
    }
    if(!strcmp(test,"toad-dialog")) {
        if(!interaction_placed&&frames>=25) {
            float best=1e9f;
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
                struct Object* o=&gObjectPool[i];if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||o->behavior!=segmented_to_virtual(bhvToadMessage))continue;
                float d=hypotf(o->oPosX+1625,o->oPosZ-1208);if(d<best){best=d;interaction_object=o;}
            }
            if(!interaction_object){fprintf(stderr,"SMB HOST FAIL no map Toad\n");exit(2);}
            m->pos[0]=interaction_object->oPosX+100;m->pos[2]=interaction_object->oPosZ;
            m->pos[1]=find_floor(m->pos[0],interaction_object->oPosY+300,m->pos[2],&m->floor);m->floorHeight=m->pos[1];
            m->faceAngle[1]=mario_obj_angle_to_object(m,interaction_object);memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);active=0;interaction_placed=1;
        }
        if(interaction_placed) {
            interaction_tick++;
            if(interaction_tick==45){extern u32 check_npc_talk(struct MarioState*,struct Object*);m->input=INPUT_A_PRESSED;int talked=check_npc_talk(m,interaction_object);fprintf(stderr,"SMB TOAD BEGIN talked=%d state=%d\n",talked,interaction_object->oToadMessageState);}
            fprintf(stderr,"SMB TOAD TRACE tick=%u seq=%u action=%08x active=%d dialog=%d npcstate=%d objdialog=%d x=%.2f y=%.2f z=%.2f motion=%u hits=%u\n",interaction_tick,sequence,m->action,active,get_dialog_id(),interaction_object->oToadMessageState,interaction_object->oDialogState,m->pos[0],m->pos[1],m->pos[2],snapshot.motion,snapshot.hitboxes);
        }
        return;
    }
    if(!strcmp(test,"speed-check")||!strcmp(test,"castle-stairs")||!strcmp(test,"sign-ordinary-ledge"))return;
    if(!strcmp(test,"sign-suite")) {
        static const unsigned roster[]={8,2,0,1,4,5,6,19,11,12,14,13,16,17,15,10,7,9,18,21,22,20,24,3,25,23,34,35,36,37,38,39,40};
        static unsigned phase,state,began,hung;static float top_y;static struct Object* sign;
        if(frames<25)return;
        if(phase>=33){if(state!=9){fprintf(stderr,"SMB SIGN SUITE COMPLETE forms=33 read=33 stand=33\n");state=9;}return;}
        if(state==0) {
            float best=1e9f;sign=NULL;
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
                struct Object* o=&gObjectPool[i];if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||!(o->oInteractionSubtype&INT_SUBTYPE_SIGN))continue;
                float d=hypotf(o->oPosX+1566,o->oPosZ-3515);if(d<best){best=d;sign=o;}
            }
            if(!sign)return;
            if(embedded_switch(roster[phase],0)){fprintf(stderr,"SMB HOST FAIL sign roster switch\n");exit(2);}
            m->pos[0]=sign->oPosX+115*sins(sign->oMoveAngleYaw);m->pos[2]=sign->oPosZ+115*coss(sign->oMoveAngleYaw);
            m->pos[1]=find_floor(m->pos[0],sign->oPosY+300,m->pos[2],&m->floor);m->floorHeight=m->pos[1];
            m->faceAngle[1]=sign->oMoveAngleYaw+0x8000;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;
            set_mario_action(m,ACT_IDLE,0);active=0;state=1;began=frames;hung=0;return;
        }
        if(state==1&&frames-began>=6) {
            m->input=INPUT_A_PRESSED;
            extern u32 check_read_sign(struct MarioState*,struct Object*);
            int read=check_read_sign(m,sign);if(!read){fprintf(stderr,"SMB HOST FAIL sign read phase=%u\n",phase);exit(2);}
            fprintf(stderr,"SMB SIGN SUITE BEGIN phase=%u external=%u sign=%.2f,%.2f,%.2f\n",phase,roster[phase],sign->oPosX,sign->oPosY,sign->oPosZ);
            state=2;return;
        }
        if(state==2&&active&&m->action!=ACT_READING_SIGN&&m->action!=ACT_WAITING_FOR_DIALOG){state=3;began=frames;}
        if(state==3) {
            if(snapshot.motion>=252&&snapshot.motion<=262)hung++;
            if(frames-began>=30) {
                struct Surface* floor=NULL;float y=find_floor(m->pos[0],m->pos[1]+100,m->pos[2],&floor);
                fprintf(stderr,"SMB SIGN SUITE READ phase=%u external=%u hung=%u grounded=%u dy=%.3f\n",phase,roster[phase],hung,snapshot.grounded,m->pos[1]-y);
                if(hung||!snapshot.grounded||fabsf(m->pos[1]-y)>2){fprintf(stderr,"SMB HOST FAIL sign exit phase=%u\n",phase);exit(2);}
                float highest=-1e9f,px=0,pz=0,nearest=1e9f;
                for(int x=-36;x<=36;x+=12)for(int z=-36;z<=36;z+=12){
                    struct Surface* f=NULL;float h=find_floor(sign->oPosX+x,sign->oPosY+400,sign->oPosZ+z,&f),d=x*x+z*z;
                    if(f&&f->object==sign&&f->normal.y>.5f&&(h>highest+.01f||(fabsf(h-highest)<.01f&&d<nearest))){highest=h;px=sign->oPosX+x;pz=sign->oPosZ+z;nearest=d;}
                }
                if(highest<sign->oPosY+20){fprintf(stderr,"SMB HOST FAIL no sign top\n");exit(2);}
                top_y=highest;m->pos[0]=px;m->pos[1]=highest+3;m->pos[2]=pz;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;
                set_mario_action(m,ACT_IDLE,0);active=0;state=4;began=frames;hung=0;return;
            }
        }
        if(state==4) {
            if(snapshot.motion>=252&&snapshot.motion<=262)hung++;
            if(frames-began>=30){
                struct Surface* floor=NULL;float y=find_floor(m->pos[0],m->pos[1]+30,m->pos[2],&floor);
                int supported=floor&&floor->object==sign&&fabsf(y-top_y)<2;
                fprintf(stderr,"SMB SIGN SUITE STAND phase=%u external=%u hung=%u grounded=%u supported=%d dy=%.3f\n",phase,roster[phase],hung,snapshot.grounded,supported,m->pos[1]-top_y);
                if(hung||!snapshot.grounded||!supported||fabsf(m->pos[1]-top_y)>2){fprintf(stderr,"SMB HOST FAIL sign standing phase=%u\n",phase);exit(2);}
                phase++;state=0;
            }
        }
        return;
    }
    if(!strcmp(test,"slide-check")) {
        if(embedded_npc_wait)for(unsigned i=1;i<=3;i++)embedded_npc_wait(i);
        if(!interaction_placed&&frames>24) {
            struct Surface* best=NULL;float bx=0,by=0,bz=0,ny=0;
            for(int x=-6000;x<=6000;x+=200)for(int z=-6000;z<=6000;z+=200) {
                struct Surface* f=NULL;float y=find_floor(x,2000,z,&f);
                if(!f||f->normal.y<.80f||f->normal.y>.99f||f->normal.y<=ny)continue;
                m->floor=f;
                if(!mario_floor_is_slippery(m))continue;
                best=f;bx=x;by=y;bz=z;ny=f->normal.y;
            }
            if(!best){fprintf(stderr,"SMB HOST FAIL no real slippery slope fixture\n");exit(2);}
            m->floor=best;m->floorHeight=by;m->pos[0]=bx;m->pos[1]=by;m->pos[2]=bz;
            memset(m->vel,0,sizeof m->vel);m->forwardVel=0;active=0;set_mario_action(m,ACT_IDLE,0);
            interaction_placed=1;fprintf(stderr,"SMB SLIDE FIXTURE x=%.2f y=%.2f z=%.2f normal_y=%.5f type=%x real_map=1\n",bx,by,bz,ny,best->type);
        }
        return;
    }

    if(!strcmp(test,"sign-read")) {
        if(embedded_npc_wait)for(unsigned i=1;i<=3;i++)embedded_npc_wait(i);
        if(!interaction_placed&&frames>24) {
            float closest=1e9f;
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
                struct Object* o=&gObjectPool[i];
                if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||!(o->oInteractionSubtype&INT_SUBTYPE_SIGN))continue;
                float tx=getenv("SMB_SIGN_TEST_X")?atof(getenv("SMB_SIGN_TEST_X")):-4600;
                float tz=getenv("SMB_SIGN_TEST_Z")?atof(getenv("SMB_SIGN_TEST_Z")):1000;
                float d=hypotf(o->oPosX-tx,o->oPosZ-tz);
                if(d<closest){closest=d;interaction_object=o;}
            }
            if(!interaction_object)return;
            struct Object* o=interaction_object;
            m->pos[0]=o->oPosX+45*sins(o->oMoveAngleYaw);
            m->pos[2]=o->oPosZ+45*coss(o->oMoveAngleYaw);
            m->pos[1]=find_floor(m->pos[0],o->oPosY+300,m->pos[2],&m->floor);
            m->floorHeight=m->pos[1];m->faceAngle[1]=o->oMoveAngleYaw+0x8000;
            vec3f_copy(m->marioObj->header.gfx.pos,m->pos);
            memset(m->vel,0,sizeof m->vel);m->forwardVel=0;set_mario_action(m,ACT_IDLE,0);
            m->input=INPUT_A_PRESSED;
            extern u32 check_read_sign(struct MarioState*,struct Object*);
            int read=check_read_sign(m,o);interaction_placed=read!=0;
            fprintf(stderr,"SMB SIGN BEGIN read=%d x=%.2f y=%.2f z=%.2f sign=%.2f,%.2f,%.2f\n",read,m->pos[0],m->pos[1],m->pos[2],o->oPosX,o->oPosY,o->oPosZ);
        }
        if(interaction_placed) {
            struct Surface* floor=NULL;float y=find_floor(m->pos[0],m->pos[1]+200,m->pos[2],&floor);
            if(++interaction_tick%5==0)fprintf(stderr,"SMB SIGN TRACE tick=%u frames=%u action=%08x active=%d x=%.2f y=%.2f z=%.2f floor=%.2f grounded=%u motion=%u\n",interaction_tick,frames,m->action,active,m->pos[0],m->pos[1],m->pos[2],y,snapshot.grounded,snapshot.motion);
        }
        return;
    }
    if(!strncmp(test,"cannon",6)) {
        if(gCurrLevelNum!=LEVEL_BOB) {
            static int requested;if(!requested){extern void initiate_warp(s16,s16,s16,s32);initiate_warp(LEVEL_BOB,1,0x0a,0);requested=1;active=0;}return;
        }
        save_file_set_cannon_unlocked();
        if(!interaction_placed&&frames>12) {
            /* Exercise a map-placed BOB cannon rather than a raised fixture
             * on empty ground. The jump key follows the live firing path. */
            float closest=1e9f;
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
                struct Object* o=&gObjectPool[i];
                if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||o->behavior!=segmented_to_virtual(bhvCannon))continue;
                float d=hypotf(o->oPosX+4950,o->oPosZ+3600);if(d<closest){closest=d;interaction_object=o;}
            }
            if(!interaction_object)return;
            m->pos[0]=interaction_object->oPosX;m->pos[1]=interaction_object->oPosY+80;m->pos[2]=interaction_object->oPosZ;
            interaction_placed=1;active=0;
            fprintf(stderr,"SMB INTERACTION FIXTURE name=cannon level=%d map_placed=1 x=%.1f y=%.1f z=%.1f\n",gCurrLevelNum,m->pos[0],m->pos[1],m->pos[2]);
        }
        if(interaction_placed) {
            interaction_tick++;
            if(m->action==ACT_IN_CANNON&&m->actionState==2){m->faceAngle[0]=0x2000;smb_host_key(SDL_SCANCODE_L,1);}
            else smb_host_key(SDL_SCANCODE_L,0);
            if((snapshot.motion==38||snapshot.motion==91)&&!launch_test_frame)launch_test_frame=frames;
            if(interaction_tick%10==0)fprintf(stderr,"SMB CANNON TRACE tick=%u native_frames=%u active=%d action=%08x state=%u object_action=%d y=%.2f motion=%u\n",interaction_tick,frames,active,m->action,m->actionState,interaction_object->oAction,m->pos[1],snapshot.motion);
        }
        return;
    }
    if(!strcmp(test,"heave-ho")||!strcmp(test,"king-bobomb")) {
        int king=!strcmp(test,"king-bobomb"),level=king?LEVEL_BOB:LEVEL_WDW;
        if(gCurrLevelNum!=level) {
            static int requested;if(!requested){extern void initiate_warp(s16,s16,s16,s32);initiate_warp(level,1,0x0a,0);requested=1;active=0;}return;
        }
        /* Keep this real Wet-Dry World enemy above its fixture waterline. */
        if(!king&&gEnvironmentRegions){gEnvironmentRegions[6]=0;gEnvironmentLevels[0]=0;}
        if(!interaction_placed&&frames>12)for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
            struct Object* enemy=&gObjectPool[i];
            if(!(enemy->activeFlags&ACTIVE_FLAG_ACTIVE)||enemy->behavior!=segmented_to_virtual(king?bhvKingBobomb:bhvHeaveHo))continue;
            if(!king&&(enemy->oPosY<1000||enemy->oPosY>1500))continue;
            interaction_object=enemy;
            if(king){enemy->oAction=2;enemy->oIntangibleTimer=0;enemy->oKingBobombUnk100=2;enemy->oMoveAngleYaw=0;}
            m->pos[0]=enemy->oPosX+sins(enemy->oMoveAngleYaw)*90;
            m->pos[2]=enemy->oPosZ+coss(enemy->oMoveAngleYaw)*90;
            m->pos[1]=find_floor(m->pos[0],enemy->oPosY+300,m->pos[2],&m->floor)+2;
            interaction_placed=1;active=0;
            fprintf(stderr,"SMB INTERACTION FIXTURE name=%s level=%d x=%.2f y=%.2f z=%.2f\n",test,gCurrLevelNum,m->pos[0],m->pos[1],m->pos[2]);break;
        }
        if(interaction_placed) {
            interaction_tick++;
            if(snapshot.motion==38&&!launch_test_frame)launch_test_frame=frames;
            if(interaction_tick%5==0)fprintf(stderr,"SMB ENEMY THROW name=%s tick=%u native_frames=%u active=%d action=%08x y=%.2f vy=%.2f lives=%d health=%d\n",test,interaction_tick,frames,active,m->action,m->pos[1],m->vel[1],m->numLives,m->health);
        }
        return;
    }
    if(bowser&&gCurrLevelNum!=LEVEL_BOWSER_1) {
        static int requested;if(!requested){extern void initiate_warp(s16,s16,s16,s32);initiate_warp(LEVEL_BOWSER_1,1,0x0a,0);requested=1;active=0;}return;
    }
    if(!interaction_placed&&frames>12) {
        if(bowser) {
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
                struct Object* tail=&gObjectPool[i];
                if(!(tail->activeFlags&ACTIVE_FLAG_ACTIVE)||tail->behavior!=segmented_to_virtual(bhvBowserTailAnchor))continue;
                struct Object* boss=tail->parentObj;
                if(boss->oAction==4)continue;
                interaction_object=boss;
                m->pos[0]=tail->oPosX-sins(boss->oMoveAngleYaw)*90;
                m->pos[2]=tail->oPosZ-coss(boss->oMoveAngleYaw)*90;
                m->pos[1]=find_floor(m->pos[0],boss->oPosY+300,m->pos[2],&m->floor)+2;
                m->faceAngle[1]=boss->oMoveAngleYaw;
                interaction_placed=1;active=0;break;
            }
        } else {
            m->pos[0]=-1328;m->pos[1]=270;m->pos[2]=4664;active=0;
            int shield=!strcmp(test,"shield");
            interaction_object=spawn_object_abs_with_rot(gMarioObject,0,shield?MODEL_GOOMBA:MODEL_BREAKABLE_BOX_SMALL,
                shield?bhvGoomba:bhvBreakableBoxSmall,-1328,270,shield?4500:4580,0,0,0);
            interaction_object->parentObj=interaction_object;interaction_placed=1;
        }
        if(interaction_placed)fprintf(stderr,"SMB INTERACTION FIXTURE name=%s x=%.2f y=%.2f z=%.2f\n",test,m->pos[0],m->pos[1],m->pos[2]);
    }
    if(!interaction_placed)return;
    if(bowser&&getenv("SMB_CARRY_HIDE_PROP")&&interaction_object)interaction_object->header.gfx.sharedChild=NULL;
    interaction_tick++;
    if(!strcmp(test,"shield")&&(interaction_tick==45||interaction_tick==115)) {
        interaction_object->oPosX=m->pos[0]+20;interaction_object->oPosY=m->pos[1];interaction_object->oPosZ=m->pos[2];
        interaction_object->oIntangibleTimer=0;
    }
    if(m->heldObj) {
        carry_tick++;
        if(!strcmp(test,"carry-walk")) {
            int moving=carry_tick>=15&&carry_tick<85;
            m->input=moving?INPUT_NONZERO_ANALOG:0;m->intendedMag=moving?24:0;
            m->intendedYaw=carry_tick<55?0x4000:0x6000;
        }
        if(bowser&&m->action==ACT_HOLDING_BOWSER){if(carry_tick==15||carry_tick==50||carry_tick==85)smb_carry_capture_tag=300+carry_tick;m->intendedMag=64;m->intendedYaw=(s16)(carry_tick*0x3000);}
        if(carry_tick==((bowser||!strcmp(test,"carry-walk"))?110:40))m->input|=INPUT_B_PRESSED;
    }
    if(interaction_tick%10==0)fprintf(stderr,"SMB INTERACTION TRACE name=%s tick=%u native_frames=%u held=%d carry=%u action=%08x spin=%d object_state=%d shield=%u percent=%.2f\n",test,interaction_tick,frames,m->heldObj!=NULL,carry_tick,m->action,m->angleVel[1],interaction_object?interaction_object->oHeldState:-1,snapshot.shielding,snapshot.percent);
}
static int smb_interaction_input(struct MarioState* m,SmbInput* cmd) {
    if(!smb_interaction_test())return 0;
    const char* test=getenv("SMB_SCENARIO");
    if(!strcmp(test,"island-wind")){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strcmp(test,"snowman-igloo")){
        cmd->buttons=0;cmd->camera_yaw=0;
        cmd->stick_x=m->area&&m->area->index==1&&frames>=36?.8f:0;
        cmd->stick_y=cmd->stick_x*.17f;
        return 1;
    }
    if(!strcmp(test,"cannon-land")||!strcmp(test,"shell-whomp")) {
        cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;
        return 1;
    }
    if(!strcmp(test,"heavy-box")) {
        cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;
        if(getenv("SMB_HEAVY_BOX_JUMP")&&frames==41)cmd->buttons=0x400;
        if(frames==49)cmd->buttons=0x240;
        return 1;
    }
    if(!strcmp(test,"haunt-elevator")) {
        cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;
        return 1;
    }
    if(!strcmp(test,"pichu-audio")) {
        int wall=getenv("SMB_PICHU_WALL")!=NULL;
        const char* yaw=getenv("SMB_JOLT_TEST_YAW");
        cmd->camera_yaw=yaw?strtof(yaw,NULL):wall?1.5707963268f:-1.5707963268f;
        cmd->stick_x=0;cmd->stick_y=!wall&&frames>=82&&frames<128?1:0;
        cmd->buttons=frames==44?0x200:0;
        return 1;
    }
    if(!strcmp(test,"world-inhale")) {
        cmd->stick_x=cmd->stick_y=0;cmd->camera_yaw=-1.5707963268f;
        cmd->buttons=((frames>=35&&frames<73)||(frames>=105&&frames<142))?0x200:frames==155?0x100:0;
        const char* prey=getenv("SMB_INHALE_PREY");
        if(prey) {
            cmd->buttons=(frames>=35&&frames<66)?0x200:0;
            if(!strcmp(prey,"box")||!strcmp(prey,"penguin")) {
                if(frames>=85&&frames<96)cmd->stick_y=1;
                if(frames>=96&&frames<108)cmd->stick_x=1;
                if(frames==77)cmd->buttons=0x200; /* Protected contents cannot be swallowed. */
                if(frames==114)cmd->buttons=0x100;
            }
        }
        return 1;
    }
    if(!strcmp(test,"ship-swim")){
        unsigned elapsed=smb_ship_fixture?frames-smb_ship_fixture:0;
        cmd->buttons=0;cmd->stick_x=0;cmd->stick_y=elapsed<25?1:elapsed<50?-1:0;
        return 1;
    }
    if(!strcmp(test,"pole-top")){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strcmp(test,"dark-world-amp")||!strcmp(test,"dark-world-wheel")){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strcmp(test,"dark-world-jump")) {
        cmd->stick_x=cmd->stick_y=0;
        cmd->buttons=frames==54||frames==90||frames==106?0x400:0;
        return 1;
    }
    if(!strcmp(test,"bowser-recovery")) {
        cmd->stick_x=0;
        cmd->stick_y=frames>=43&&frames<86?1:0;
        cmd->buttons=(frames>=47&&frames<50)?0x400:(frames>=58&&frames<63)?0x208:0;
        if(interaction_placed)fprintf(stderr,"SMB RECOVERY INPUT frame=%u yaw=%.5f stick=%.2f,%.2f\n",frames,cmd->camera_yaw,cmd->stick_x,cmd->stick_y);
        return 1;
    }
    if(!strcmp(test,"wing-control")){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strcmp(test,"basement-stairs")){
        cmd->buttons=interaction_placed&&frames>=65&&frames<69?0x400:0;
        cmd->camera_yaw=0;cmd->stick_x=0;cmd->stick_y=interaction_placed&&frames<59?.7f:0;
        if(interaction_placed)fprintf(stderr,"SMB BASEMENT STAIR tick=%u x=%.2f y=%.2f z=%.2f vy=%.2f motion=%u\n",frames,m->pos[0],m->pos[1],m->pos[2],snapshot.vy,snapshot.motion);
        return 1;
    }
    if(!strcmp(test,"pyramid-grate")||!strcmp(test,"eyerok-fight")){
        int boss=!strcmp(test,"eyerok-fight");
        cmd->camera_yaw=0;cmd->stick_x=cmd->stick_y=0;
        cmd->buttons=boss?(m->area->index==3&&frames%31==2?0x100:0):
            (interaction_placed&&gGlobalTimer-interaction_placed<105?0x400:0);
        if(!boss&&getenv("SMB_PYRAMID_UP_B"))
            cmd->buttons=interaction_placed&&gGlobalTimer-interaction_placed==2?0x208:0;
        return 1;
    }
    if(!strcmp(test,"projectile-motion")){
        unsigned phase=frames%95;
        cmd->buttons=phase>=30&&phase<76&&(!getenv("SMB_LASER_BURST")||(phase-30)%6<2)?0x200:0;
        cmd->camera_yaw=-1.5707963268f;
        if(getenv("SMB_ACTION_YAW"))cmd->camera_yaw=strtof(getenv("SMB_ACTION_YAW"),NULL);
        if(getenv("SMB_SHADOW_BALL_TEST")) {
            cmd->buttons=(frames>=30&&frames<40)||(frames>=70&&frames<74)?0x200:0;
            cmd->camera_yaw=getenv("SMB_SHADOW_BALL_YAW")?strtof(getenv("SMB_SHADOW_BALL_YAW"),NULL):-1.5707963268f;
        }
        cmd->stick_x=cmd->stick_y=cmd->look_x=cmd->look_y=0;
        const char* move=getenv("SMB_ACTION_FIXTURE");
        if(move){
            cmd->buttons=0;
            if(!strcmp(move,"side")&&frames>=35&&frames<82){
                cmd->buttons=0x200;cmd->stick_x=1;
                if(getenv("SMB_CHAIN_TRACE"))cmd->camera_yaw=.42f;
            }
            if(!strcmp(move,"down")&&frames>=35&&frames<73)cmd->buttons=0x240;
            if(!strcmp(move,"neutral")&&frames>=35&&frames<73)cmd->buttons=0x200;
            if(!strcmp(move,"up")){
                if(frames==35)cmd->buttons=0x208;
                if(frames>=51&&frames<103){cmd->stick_x=frames<78?1:-1;cmd->stick_y=.6f;cmd->look_y=frames<67?1:-1;}
            }
            if(!strcmp(move,"charge")&&((frames>=35&&frames<38)||(frames>=70&&frames<73)))cmd->buttons=0x200;
            const char* wall_test=getenv("SMB_PROJECTILE_WALL");
            if(wall_test&&*wall_test)cmd->camera_yaw=1.5707963268f;
            if(!strcmp(move,"jab")&&frames>=34&&frames<93&&frames%4<2)cmd->buttons=0x100;
            if(!strcmp(move,"dash-a")) {
                const char* yaw=getenv("SMB_DASH_YAW");
                cmd->camera_yaw=yaw?strtof(yaw,NULL):0;
                if(frames>=28&&frames<52)cmd->stick_y=1;
                if(frames==44)cmd->buttons=0x100;
            }
            if(!strcmp(move,"zigzag")){
                if(frames>=20&&frames<100)cmd->stick_x=frames%16<8?1:-1;
                if(frames>=48&&frames<52)cmd->buttons=0x400;
            }
        }
        return 1;
    }
    if(!strcmp(test,"door-approach")||!strcmp(test,"penguin-dialog")){
        cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;
        if(!strcmp(test,"door-approach")&&interaction_object&&frames<70){
            cmd->camera_yaw=(interaction_object->oMoveAngleYaw+0x4000)*(6.28318530718f/65536.f);
            cmd->stick_x=getenv("SMB_DOOR_APPROACH_SIDEWAYS")?0:1;
            cmd->stick_y=getenv("SMB_DOOR_APPROACH_SIDEWAYS")?1:0;
        }
        return 1;
    }
    if(!strcmp(test,"wall-floor-replay")){
        float speed=getenv("SMB_WALL_WALK")?.35f:1;
        cmd->buttons=0;cmd->look_x=cmd->look_y=0;cmd->camera_yaw=0;
        cmd->stick_x=frames>=30?-.8914f*speed:0;cmd->stick_y=frames>=30?.4533f*speed:0;
        if(getenv("SMB_WALL_REBIRTH")){cmd->stick_x=cmd->stick_y=0;if(frames>=150&&frames<152)cmd->buttons=0x400;}
        if(getenv("SMB_WALL_STOP")&&frames>=100)cmd->stick_x=cmd->stick_y=0;
        if(getenv("SMB_WALL_AIR_TEST")){
            if(frames>=65&&frames<69)cmd->buttons=0x400;
            if(frames>=74){cmd->stick_x=.4533f;cmd->stick_y=.8914f;}
        }
        return 1;
    }
    if(!strcmp(test,"carry-hard-landing")){cmd->buttons=smb_hard_land_test_tick>=90&&smb_hard_land_test_tick<93?0x100:0;cmd->stick_x=cmd->stick_y=cmd->look_x=cmd->look_y=0;return 1;}
    if(!strcmp(test,"climb-input")){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strcmp(test,"slide-course")){
        cmd->buttons=getenv("SMB_SLIDE_BUTTON_TEST")&&snapshot.grounded&&snapshot.motion>=39&&snapshot.motion<=43?0x373:0;cmd->stick_x=cmd->stick_y=0;cmd->look_x=cmd->look_y=0;
        if(getenv("SMB_SLIDE_JUMP_TEST")&&frames>=100&&frames<103)cmd->buttons=0x400;
        if(getenv("SMB_SLIDE_JUMP_TEST")&&frames>=105&&frames<110)cmd->buttons=0x100;
        if(getenv("SMB_SLIDE_MOMENTUM_TEST")&&smb_slide_jump_fixture&&frames<smb_slide_jump_fixture+4)cmd->buttons=0x400;
        if(getenv("SMB_SLIDE_FORWARD_TEST")&&snapshot.grounded&&snapshot.motion>=39&&snapshot.motion<=43){
            cmd->stick_x=1;cmd->camera_yaw=atan2f(snapshot.facing[0],snapshot.facing[2]);
        }
        return 1;
    }
    if(!strcmp(test,"sonic-roll")){
        unsigned tick=frames>=30?(frames-30)%160:999;cmd->buttons=tick==0||tick==65?0x200:0;
        cmd->camera_yaw=0;cmd->stick_x=cmd->stick_y=0;
        if(tick<150){float angle=tick*6.28318530718f/20.f;cmd->stick_x=.9f*cosf(angle);cmd->stick_y=.9f*sinf(angle);}
        return 1;
    }
    if(!strncmp(test,"repair4-",8)){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strcmp(test,"tails-cstick")){
        /* Exact bridge command produced by a horizontal C-stick edge:
         * one attack press plus directional intent, not camera look. */
        int pulse=frames==43||frames==85;
        cmd->buttons=pulse?0x100:0;cmd->camera_yaw=0;cmd->stick_x=pulse?1:frames>=30&&frames<80?.8f:0;cmd->stick_y=0;cmd->look_x=cmd->look_y=0;return 1;
    }
    if(!strcmp(test,"tails-flight")){
        cmd->buttons=frames==30?0x208:0;cmd->camera_yaw=0;cmd->stick_x=cmd->stick_y=0;
        if(frames>=50&&frames<125){float angle=(frames-50)*6.28318530718f/45.f;cmd->stick_x=.85f*sinf(angle);cmd->stick_y=.85f*cosf(angle);}return 1;
    }
    if(!strcmp(test,"tails-speed")){cmd->buttons=0;cmd->camera_yaw=0;cmd->stick_x=frames>=30&&frames<55?.6f:0;cmd->stick_y=0;return 1;}
    if(!strcmp(test,"entry-star")){
        cmd->buttons=(frames==40||frames==41)?0x400:0;cmd->stick_x=cmd->stick_y=0;
        if(getenv("SMB_STAR_MOVE_TEST")&&interaction_placed) {
            unsigned elapsed=frames-interaction_placed;
            cmd->camera_yaw=0;
            if(elapsed>=6&&elapsed<24)cmd->stick_x=1;
            if(elapsed>=35&&elapsed<53)cmd->stick_x=-1;
            if(elapsed==6||elapsed==24||elapsed==35||elapsed==53)
                fprintf(stderr,"SMB POST STAR MOVE kind=%u tick=%u x=%.2f z=%.2f grounded=%u\n",
                    snapshot.kind,elapsed,m->pos[0],m->pos[2],snapshot.grounded);
        }
        return 1;
    }
    if(!strcmp(test,"entry-roster")){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strncmp(test,"repair3-",8)){
        cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;
        if(!strcmp(test,"repair3-camera")&&frames>=35){
            static float start[3],normal[3];static unsigned phase=~0u;
            unsigned next=(frames-35)/180;
            if(next!=phase){phase=next;if(!embedded_wall||embedded_wall(phase%3,start,normal)){if(embedded_wall(0,start,normal)){fprintf(stderr,"SMB HOST FAIL camera wall fixture\n");exit(2);}}
                for(unsigned k=0;k<3;k++)m->pos[k]=start[k]*10;m->pos[1]+=10;active=0;cmd->flags|=4;
                fprintf(stderr,"SMB REPAIR3 WALL phase=%u start=%.2f,%.2f,%.2f normal=%.3f,%.3f\n",phase,start[0],start[1],start[2],normal[0],normal[2]);}
            cmd->camera_yaw=(float)atan2((double)normal[0],(double)normal[2])+((frames-35)%180>=90?.55f:0);
            cmd->stick_y=.95f;
        }
        return 1;
    }
    if(!strncmp(test,"repair2-",8)) {
        cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;
        if(!strcmp(test,"repair2-post-real")) {unsigned tick=frames<30?0:frames-30;cmd->camera_yaw=0;
            if(tick<5||(tick>=65&&tick<75)||(tick>=125&&tick<135))cmd->stick_x=.55f;
            if(tick==15||tick==75||tick==135)cmd->buttons=0x100;
        }
        return 1;
    }
    if(!strcmp(test,"vanish-wall")){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strcmp(test,"powerups")||!strcmp(test,"painting-exit")){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strcmp(test,"cap-boxes")){cmd->buttons=host_keys[SDL_SCANCODE_L]?0x400:0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strcmp(test,"pose-roster")) {
        static const unsigned roster[]={8,2,0,1,4,5,6,19,11,12,14,13,16,17,15,10,7,9,18,21,22,20,24,3,25,23,34,35,36,37,38,39,40};
        unsigned phase=getenv("SMB_FIDGET_ONLY")?30:frames/24,t=frames%24;cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;
        if(phase>=33)return 1;
        unsigned caps=t>=3&&t<6?1:t>=6&&t<9?2:t>=9&&t<12?3:0;
        m->flags=(m->flags&~(MARIO_METAL_CAP|MARIO_VANISH_CAP))|((caps&1)?MARIO_METAL_CAP:0)|((caps&2)?MARIO_VANISH_CAP:0);m->capTimer=1000;
        if(embedded_powerups)embedded_powerups(caps);
        if(!t){embedded_celebrate(0,NULL);if(embedded_switch(roster[phase],0)){fprintf(stderr,"SMB HOST FAIL pose roster switch\n");exit(2);}m->pos[0]=-1328;m->pos[1]=270;m->pos[2]=4664;active=0;cmd->flags|=4;}
        if(t==10){
            const int modes[]={2,3,11,12,13,14};float p[4]={m->pos[0]*.1f,m->pos[1]*.1f,m->pos[2]*.1f,.785398f};
            for(unsigned k=0;k<6;k++){
                if(embedded_celebrate(modes[k],p)){fprintf(stderr,"SMB HOST FAIL pose suite apply\n");exit(2);}
                for(unsigned sub=0;sub<(roster[phase]==14?2:1);sub++){
                    SmbFighterState state;if(embedded_actor_state(0,sub,&state)||!isfinite(state.frame)){fprintf(stderr,"SMB HOST FAIL pose suite state\n");exit(2);}
                    fprintf(stderr,"SMB POSE SUITE phase=%u external=%u mode=%d sub=%u motion=%u frame=%.3f\n",phase,roster[phase],modes[k],sub,state.motion,state.frame);
                }
            }
            if(getenv("SMB_FIDGET_CHECK")){
                embedded_celebrate(0,NULL);embedded_celebrate(18,p);
                SmbFighterState initial;if(embedded_actor_state(0,0,&initial)){fprintf(stderr,"SMB HOST FAIL first idle state\n");exit(2);}
                if(initial.caps&128){
                    SmbRemote remote={0};remote.version=SMB_MAGIC;remote.character=roster[phase];remote.kind=initial.kind;remote.motion=initial.motion;remote.frame=initial.frame;remote.caps=initial.caps;remote.model=initial.model;
                    memcpy(remote.position,initial.position,sizeof remote.position);memcpy(remote.facing,initial.facing,sizeof remote.facing);
                    int rc=embedded_remote(1,&remote);if(rc){fprintf(stderr,"SMB HOST FAIL first idle remote rc=%d external=%u kind=%u motion=%u caps=%u models=%u\n",rc,roster[phase],initial.kind,initial.motion,initial.caps,initial.model.model_count);exit(2);}
                }
                for(unsigned n=0;n<350;n++)embedded_celebrate(18,p);
                SmbFighterState end;if(embedded_actor_state(0,0,&end)||end.motion!=14||(end.caps&128)){fprintf(stderr,"SMB HOST FAIL first idle completion\n");exit(2);}
                fprintf(stderr,"SMB FIDGET SUITE phase=%u external=%u started=%d finished_idle=1\n",phase,roster[phase],!!(initial.caps&128));
                embedded_remote(1,NULL);
            }
            embedded_celebrate(0,NULL);cmd->flags|=1|4;cmd->x=m->pos[0]*.1f;cmd->y=m->pos[1]*.1f;cmd->z=m->pos[2]*.1f;
        }
        return 1;
    }
    if(!strcmp(test,"castle-room")||!strcmp(test,"pound-post")){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    if(!strcmp(test,"slide-check")){cmd->buttons=0;cmd->stick_x=cmd->stick_y=0;return 1;}
    cmd->stick_x=cmd->stick_y=0;cmd->buttons=0;
    if(!strcmp(test,"bobomb-floor"))return 1;
    if(!strcmp(test,"carry-walk")&&getenv("SMB_CARRY_ROSTER"))return 1;
    if(!strcmp(test,"king-carry")||!strcmp(test,"door-pose")||!strcmp(test,"tree-pose")||!strcmp(test,"enemy-damage"))return 1;
    if(!strcmp(test,"mirror-room-stairs")||!strcmp(test,"castle-reflection")) {
        static unsigned top;
        cmd->stick_x=cmd->stick_y=0;cmd->buttons=0;
        if(!interaction_placed)return 1;
        unsigned elapsed=frames-interaction_placed;
        if(!strcmp(test,"castle-reflection")) {
            if(!elapsed) {
                cmd->flags|=SMB_ENV_RESUME_FACING;
                cmd->platform_yaw=1.5707963268f;
            }
            if(getenv("SMB_MIRROR_SHIELD_TEST")){
                if(elapsed>=32&&elapsed<120)cmd->buttons=0x20;
            }else if(getenv("SMB_MIRROR_DK_TEST")){
                if(elapsed==28)cmd->buttons=0x200;
            }else if(getenv("SMB_MIRROR_ATTACK_TEST")) {
                if(elapsed==27||elapsed==75)cmd->buttons=0x200;
                if(elapsed>=55&&elapsed<61)cmd->stick_x=-.7f;
                if(elapsed>=99&&elapsed<106)cmd->stick_x=.7f;
            } else if(elapsed>=28&&elapsed<32)cmd->buttons=0x400;
            return 1;
        }
        cmd->camera_yaw=-1.5707963268f;
        if(!top&&m->pos[0]>2490.f&&m->pos[1]>=1407.f){top=frames;fprintf(stderr,"SMB MIRROR STAIRS UP frame=%u grounded=%u\n",frames,snapshot.grounded);}
        if(!top)cmd->stick_y=.75f;
        else if(m->pos[0]>2140.f)cmd->stick_y=-.75f;
        if(top&&m->pos[0]<=2140.f&&m->pos[1]<=1204.f&&snapshot.grounded&&elapsed%8==0)
            fprintf(stderr,"SMB MIRROR STAIRS DOWN frame=%u grounded=1\n",frames);
        if(elapsed==125&&(!top||m->pos[0]>2140.f||m->pos[1]>1204.f)) {
            fprintf(stderr,"SMB HOST FAIL mirror stairs x=%.1f y=%.1f z=%.1f top=%u\n",m->pos[0],m->pos[1],m->pos[2],top);
            exit(2);
        }
        return 1;
    }
    if(!strcmp(test,"snowman-gust")){
        cmd->stick_x=cmd->stick_y=0;cmd->buttons=0;
        return 1;
    }
    if(!strcmp(test,"snowman-movement")){
        cmd->stick_x=cmd->stick_y=0;cmd->buttons=0;cmd->camera_yaw=0;
        if(!interaction_placed)return 1;
        unsigned elapsed=frames-interaction_placed,phase=(interaction_placed-25)/60;
        if(elapsed<42&&elapsed>=10)cmd->stick_x=phase%2?-1.f:1.f;
        if(phase>=2&&elapsed>=10&&elapsed<13)cmd->buttons=0x400;
        if(elapsed>=9&&elapsed<=42)
            fprintf(stderr,"SMB SNOWMAN MOVE phase=%u tick=%u x=%.2f y=%.2f z=%.2f grounded=%u\n",
                phase,elapsed,m->pos[0],m->pos[1],m->pos[2],snapshot.grounded);
        return 1;
    }
    if(!strcmp(test,"castle-stairs")) {
        static unsigned began,state,last_phase=~0u;float nx=1,nz=0,px=-4069,pz=-459.5f;
        static const unsigned roster[]={8,2,0,1,4,5,6,19,11,12,14,13,16,17,15,10,7,9,18,21,22,20,24,3,25,23,34,35,36,37,38,39,40};
        int all=getenv("SMB_STAIR_ROSTER")!=NULL;unsigned phase=frames<25?0:(frames-25)/140;
        if(all&&phase>=33){if(last_phase!=33){fprintf(stderr,"SMB STAIR SUITE COMPLETE forms=33 ascent=33 descent=33\n");last_phase=33;}return 1;}
        if(all&&phase!=last_phase&&frames>=25){last_phase=phase;interaction_placed=0;state=0;if(embedded_switch(roster[phase],0)){fprintf(stderr,"SMB HOST FAIL stair roster switch\n");exit(2);}}
        if(getenv("SMB_STAIR_TEST_DIAGONAL")){nx=.7083f;nz=.7060f;px=-2356.5f;pz=407;}
        if(!interaction_placed&&frames>=25) {
            m->pos[0]=px+nx*110;m->pos[2]=pz+nz*110;m->pos[1]=getenv("SMB_STAIR_TEST_DIAGONAL")?2:207;set_mario_action(m,ACT_IDLE,0);active=0;cmd->flags=4;interaction_placed=1;began=frames;
        }
        if(interaction_placed){
            float progress=-((m->pos[0]-px)*nx+(m->pos[2]-pz)*nz);
            if(progress>=100&&m->pos[1]>=306)state=1;
            if(state==1&&progress<=-75&&snapshot.grounded)state=2;
            cmd->camera_yaw=atan2f(nz,nx);cmd->stick_y=state==2?0:state==1?-.7f:.7f;
            fprintf(stderr,"SMB CASTLE STAIR phase=%u tick=%u state=%u x=%.3f y=%.3f z=%.3f progress=%.3f grounded=%u motion=%u\n",phase,frames-began,state,m->pos[0],m->pos[1],m->pos[2],progress,snapshot.grounded,snapshot.motion);
            if(all&&frames-began==139){int pass=state==2&&snapshot.grounded&&fabsf(m->pos[1]-205)<2;fprintf(stderr,"SMB STAIR SUITE RESULT phase=%u external=%u pass=%d\n",phase,roster[phase],pass);if(!pass){fprintf(stderr,"SMB HOST FAIL stair traversal\n");exit(2);}}
        }
        return 1;
    }
    if(!strcmp(test,"painting-hud"))return 1;
    if(!strcmp(test,"castle-probe"))return 1;
    if(!strcmp(test,"toad-dialog")){if(interaction_tick>45&&interaction_tick%18<3)cmd->buttons=0x100;return 1;}
    if(!strcmp(test,"sign-ordinary-ledge")) {
        static float edge[3],inward[3];
        if(!interaction_placed&&frames>=25) {
            if(!embedded_ledge||embedded_ledge(0,edge,inward)){fprintf(stderr,"SMB HOST FAIL no live ledge\n");exit(2);}
            for(int k=0;k<3;k++)m->pos[k]=(edge[k]-inward[k]*5)*10;
            m->pos[1]=(edge[1]-7)*10;active=0;cmd->flags=4;interaction_placed=1;
            fprintf(stderr,"SMB SCENARIO LEDGE edge=%.2f,%.2f,%.2f inward=%.2f,%.2f shared_fixture=1\n",edge[0],edge[1],edge[2],inward[0],inward[2]);
        }
        cmd->camera_yaw=atan2f(-inward[2],-inward[0]);
        return 1;
    }
    if(!strcmp(test,"sign-suite"))return 1;
    if(!strcmp(test,"speed-check")&&getenv("SMB_SMOKE")) {
        static const unsigned roster[]={8,2,0,1,4,5,6,19,11,12,14,13,16,17,15,10,7,9,18,21,22,20,24,3,25,23,34,35,36,37,38,39,40};
        unsigned period=getenv("SMB_SPEED_FOCUS")?48:24;
        unsigned phase=frames/period,t=frames%period,limit=getenv("SMB_SPEED_FOCUS")?2:33;
        unsigned selected=phase<limit?(getenv("SMB_SPEED_FOCUS")?(phase?7:8):roster[phase]):999;
        if(embedded_npc_wait)for(unsigned i=1;i<=3;i++)embedded_npc_wait(i);
        if(!t&&phase<limit) {
            if(embedded_switch(selected,0)){fprintf(stderr,"SMB HOST FAIL speed roster switch\n");exit(2);}
            m->pos[0]=-1328;m->pos[1]=270;m->pos[2]=4664;active=0;cmd->flags=4;
        }
        unsigned start=getenv("SMB_SPEED_FOCUS")?24:8;
        cmd->camera_yaw=0;cmd->stick_x=t>=start&&t<start+16?1:0;
        if(t==start||t==start+15)fprintf(stderr,"SMB SPEED SAMPLE phase=%u external=%u tick=%u sequence=%u x=%.5f y=%.5f z=%.5f\n",phase,selected,t,sequence,m->pos[0],m->pos[1],m->pos[2]);
        return 1;
    }
    if(!interaction_placed)return 1;
    if(!strcmp(test,"sign-read"))return 1;
    if(!strcmp(test,"heave-ho")||!strcmp(test,"king-bobomb")||!strncmp(test,"cannon",6)) {
        if(strcmp(test,"cannon-range")&&launch_test_frame&&frames>=launch_test_frame+20&&frames<launch_test_frame+24)cmd->buttons=0x208;
        return 1;
    }
    cmd->camera_yaw=!strcmp(test,"bowser")?interaction_object->oMoveAngleYaw*(6.28318530718f/65536.f)+3.14159265f:0;
    if(!strcmp(test,"shield"))cmd->buttons=interaction_tick>=20&&interaction_tick<90?0x20:0;
    else if(interaction_tick>=20&&interaction_tick<25)cmd->buttons=0x10;
    return 1;
}
