/* Pausing stops the simulations. These controls only move the render camera. */
#include "sm64_pause.h"
#include "game/sound_init.h"
enum { SMB_PAUSE_Z=1, SMB_PAUSE_X=2, SMB_PAUSE_Y=4, SMB_PAUSE_CHORD=8,
       SMB_PAUSE_L=16, SMB_PAUSE_R=32 };
static struct {
    int mode, focus, audio, duck;
    Vec3f from_eye,from_aim;
    unsigned blend,stats_keys;
    int mouse_x,mouse_y;
    unsigned held;
    Vec3f eye, aim, previous_eye, previous_aim, pivot, aim_offset;
    float yaw, pitch, distance, stick[2], orbit[2], pan[2];
    int stats_horizontal;
} smb_pause;
static struct {
    Vec3f eye, aim;
    unsigned generation;
    int level, area, valid;
} smb_pause_gameplay_view;

static unsigned smb_pause_buttons(void) {
    unsigned buttons=0;
    if(controller_physical&(1u<<SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)||host_keys[SDL_SCANCODE_Z])buttons|=SMB_PAUSE_Z;
    if(controller_physical&(1u<<SDL_CONTROLLER_BUTTON_X)||host_keys[SDL_SCANCODE_X])buttons|=SMB_PAUSE_X;
    if(controller_physical&(1u<<SDL_CONTROLLER_BUTTON_Y)||host_keys[SDL_SCANCODE_Y])buttons|=SMB_PAUSE_Y;
    if((controller_triggers&1)||host_keys[SDL_SCANCODE_LSHIFT])buttons|=SMB_PAUSE_L;
    if((controller_triggers&2)||host_keys[SDL_SCANCODE_RSHIFT])buttons|=SMB_PAUSE_R;
    if((controller_triggers==3&&(controller_physical&(1u<<SDL_CONTROLLER_BUTTON_A)))||
       (host_keys[SDL_SCANCODE_LSHIFT]&&host_keys[SDL_SCANCODE_RSHIFT]&&host_keys[SDL_SCANCODE_J]))buttons|=SMB_PAUSE_CHORD;
    return buttons;
}

static void smb_pause_orbit_axes(Vec3f forward,Vec3f right,Vec3f up) {
    float sy=sinf(smb_pause.yaw),cy=cosf(smb_pause.yaw);
    float sp=sinf(smb_pause.pitch),cp=cosf(smb_pause.pitch);
    vec3f_set(forward,sy*cp,sp,cy*cp);
    vec3f_set(right,-cy,0.f,sy);
    vec3f_set(up,-sy*sp,cp,-cy*sp);
}

static void smb_pause_update_view(void) {
    Vec3f forward,right,up;
    smb_pause_orbit_axes(forward,right,up);
    for(unsigned i=0;i<3;i++) {
        smb_pause.eye[i]=smb_pause.pivot[i]-forward[i]*smb_pause.distance;
        smb_pause.aim[i]=smb_pause.pivot[i]+smb_pause.distance*(
            right[i]*smb_pause.aim_offset[0]+up[i]*smb_pause.aim_offset[1]+
            forward[i]*smb_pause.aim_offset[2]);
    }
}

static void smb_pause_save_previous(void) {
    vec3f_copy(smb_pause.previous_eye,smb_pause.eye);
    vec3f_copy(smb_pause.previous_aim,smb_pause.aim);
}

static void smb_pause_clear_motion(void) {
    memset(smb_pause.stick,0,sizeof smb_pause.stick);
    memset(smb_pause.orbit,0,sizeof smb_pause.orbit);
    memset(smb_pause.pan,0,sizeof smb_pause.pan);
    smb_pause_save_previous();
}

static void smb_pause_focus(int target,const Vec3f point) {
    smb_pause.focus=target;royale.pause_target=target;
    if(target) {
        if(royale.state)smb_pause.distance=target<=8?700:1200;
        memcpy(smb_pause.pivot,point,sizeof(Vec3f));
        vec3f_set(smb_pause.aim_offset,0.f,0.f,0.f);
        smb_pause_update_view();
        smb_pause_clear_motion();
        return;
    }

    /* Keep the exact rendered framing at rest. The fighter supplies the
     * orbit pivot, while the view retains its original offset from that pivot. */
    int same_area=smb_pause_gameplay_view.valid&&smb_pause_gameplay_view.level==gCurrLevelNum&&
        smb_pause_gameplay_view.area==gCurrAreaIndex&&smb_pause_gameplay_view.generation==world_generation;
    vec3f_copy(smb_pause.eye,same_area?smb_pause_gameplay_view.eye:gLakituState.pos);
    vec3f_copy(smb_pause.aim,same_area?smb_pause_gameplay_view.aim:gLakituState.focus);
    if(royale.state){
        // The stage overview orbits the rendered focus, never the SM64 proxy.
        vec3f_copy(smb_pause.pivot,smb_pause.aim);
    }else{
        vec3f_copy(smb_pause.pivot,gMarioState->pos);
        smb_pause.pivot[1]+=85.f;
    }
    float x=smb_pause.pivot[0]-smb_pause.eye[0];
    float y=smb_pause.pivot[1]-smb_pause.eye[1];
    float z=smb_pause.pivot[2]-smb_pause.eye[2];
    float horizontal=hypotf(x,z);
    /* SM64's atan2f measures from the other axis. Use the C library here. */
    smb_pause.yaw=(float)atan2(x,z);
    smb_pause.pitch=(float)atan2(y,horizontal);
    smb_pause.distance=hypotf(horizontal,y);
    Vec3f forward,right,up,offset;
    smb_pause_orbit_axes(forward,right,up);
    for(unsigned i=0;i<3;i++)offset[i]=(smb_pause.aim[i]-smb_pause.pivot[i])/fmaxf(1.f,smb_pause.distance);
    smb_pause.aim_offset[0]=right[0]*offset[0]+right[2]*offset[2];
    smb_pause.aim_offset[1]=up[0]*offset[0]+up[1]*offset[1]+up[2]*offset[2];
    smb_pause.aim_offset[2]=forward[0]*offset[0]+forward[1]*offset[1]+forward[2]*offset[2];
    smb_pause_clear_motion();
}

static int smb_pause_target(int target,Vec3f point) {
    if(target==0)return 1;
    if(royale.state){
        const float* pos;
        if(target<=8){
            if(!(royale.alive&(1u<<(target-1))))return 0;
            pos=royale.p[target-1].xyz;
        }else if(target<=10){
            if(royale.hand_tick<=SMB_HAND_STAGGER*(target-9)||battle.hands[target-9].hp<=0)return 0;
            pos=battle.hands[target-9].pos;
        }else{
            if(royale.state!=R_BOSS||royale.reward||smb_host_bowser_health()<0)return 0;
            pos=royale.boss;
        }
        for(int k=0;k<3;k++)point[k]=10*pos[k];
        point[1]+=target<=8?75:target==11?160:0;
        return 1;
    }
    if(target==4) {
        if(smb_host_bowser_health()<0)return 0;
        const struct Object* boss=smb_bowser.object;
        point[0]=boss->oPosX;point[1]=boss->oPosY+160.f;point[2]=boss->oPosZ;
        return 1;
    }
    SmbNpc npc={0};
    if(!embedded_npc||!npc_ready[target-1]||(encounter_defeated&(1u<<(target-1)))||
       embedded_npc(target,NULL,&npc)||npc.suspended)return 0;
    for(unsigned i=0;i<3;i++)point[i]=npc.position[i]*10.f;
    point[1]+=65.f;
    return 1;
}

enum { SMB_PAUSE_TRAVEL=6 };
static void smb_pause_transition(int target,const Vec3f point){
    vec3f_copy(smb_pause.from_eye,smb_pause.eye);
    vec3f_copy(smb_pause.from_aim,smb_pause.aim);
    smb_pause_focus(target,point);
    if(!royale.state)return;
    // Keep the destination orbit, but display the current pose until
    // the first eased update. Retargeting mid-flight starts here too.
    vec3f_copy(smb_pause.eye,smb_pause.from_eye);
    vec3f_copy(smb_pause.aim,smb_pause.from_aim);
    smb_pause_save_previous();
    smb_pause.blend=SMB_PAUSE_TRAVEL;
}

static void smb_pause_initial_view(void){
    smb_pause.blend=0;
    smb_pause_focus(0,NULL);
    if(!royale.state)return;
    // Preserve the gameplay viewing angle. Prefer the pausing local player.
    unsigned locals=royale.people&royale.alive;
    unsigned pool=locals?locals:royale.alive;
    for(int i=0;i<4;i++)if((locals&(1u<<i))&&r_button(i,SDL_CONTROLLER_BUTTON_START)){
        pool=1u<<i;break;
    }
    Vec3f point;
    for(int i=0;i<8;i++)if((pool&(1u<<i))&&smb_pause_target(i+1,point)){
        smb_pause_transition(i+1,point);break;
    }
}

static float smb_pause_axis(float value) {
    const float dead_zone=.125f;
    return copysignf(fmaxf(0.f,fminf(1.f,(fabsf(value)-dead_zone)/(1.f-dead_zone))),value);
}

static float smb_pause_ease(float current,float target,float rate) {
    float result=current+(target-current)*rate;
    return fabsf(target-result)<.003f?target:result;
}

static void smb_pause_move(struct Controller* pad,unsigned held) {
    /* Match the original main-stick orbit. The C-stick pans the pivot and
     * X/Y zoom out and in without a stage limit. */
    smb_pause.stick[0]=smb_pause_axis(pad->stickX/64.f);
    smb_pause.stick[1]=smb_pause_axis(pad->stickY/64.f);
    const float pan_input[2]={
        controller_cstick[0]+host_keys[SDL_SCANCODE_RIGHT]-host_keys[SDL_SCANCODE_LEFT],
        controller_cstick[1]+host_keys[SDL_SCANCODE_UP]-host_keys[SDL_SCANCODE_DOWN]
    };
    float rate=.055f;
    if(royale.state){
        float magnitude=hypotf(smb_pause.stick[0],smb_pause.stick[1]);
        rate=.048f*(.66f+.34f*fminf(1,magnitude))/fmaxf(1,magnitude);
    }
    for(unsigned i=0;i<2;i++) {
        smb_pause.orbit[i]=smb_pause_ease(smb_pause.orbit[i],smb_pause.stick[i],.65f);
        smb_pause.pan[i]=smb_pause_ease(smb_pause.pan[i],smb_pause_axis(pan_input[i]),.45f);
    }
    float sideways=28.f*smb_pause.pan[0],vertical=28.f*smb_pause.pan[1];
    int zoom=!!(held&SMB_PAUSE_Y)-!!(held&SMB_PAUSE_X)+host_keys[SDL_SCANCODE_E]-host_keys[SDL_SCANCODE_Q];
    if(!smb_pause.orbit[0]&&!smb_pause.orbit[1]&&!sideways&&!vertical&&!zoom)return;

    smb_pause.yaw=remainderf(smb_pause.yaw+rate*smb_pause.orbit[0],6.28318530718f);
    if(smb_pause.orbit[1])
        smb_pause.pitch=fmaxf(-1.54f,fminf(1.54f,smb_pause.pitch-rate*smb_pause.orbit[1]));
    float distance=smb_pause.distance-25.f*zoom;
    float minimum=fmaxf(1.f,fminf(30.f,smb_pause.distance));
    float travel=fmaxf(0.f,minimum-distance);
    smb_pause.distance=fmaxf(minimum,distance);
    Vec3f forward,right,up;
    smb_pause_orbit_axes(forward,right,up);
    for(unsigned i=0;i<3;i++)smb_pause.pivot[i]+=right[i]*sideways+up[i]*vertical+forward[i]*travel;
    smb_pause_update_view();
}

static void smb_pause_stick(float* values) {
    values[0]=smb_pause.stick[0];
    values[1]=smb_pause.stick[1];
}

int smb_host_pause_begin(void) {
    if(!embedded_step||!gMarioState->area)return 0;
    if(!smb_pause.audio) {
        smb_pause.mode=SMB_PAUSE_MELEE;
        smb_pause.held=smb_pause_buttons();
        smb_pause_initial_view();
        smb_pause.duck=!royale.state||royale.mode!=R_DUOS;
        if(smb_pause.duck)lower_background_noise(2);
        if(embedded_pause_audio)embedded_pause_audio(1);
        smb_pause.audio=1;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB PAUSE AUDIO duck=1 native=%d\n",embedded_pause_audio!=NULL);
    }
    return 1;
}

void smb_host_pause_end(void) {
#ifdef SMB_COOP_CAMPAIGN
    if(smb_pause.mode==SMB_PAUSE_MELEE)gLakituState.skipCameraInterpolationTimestamp=gGlobalTimer;
#endif
    smb_pause.mode=0;royale.live_stats=0;
    if(smb_pause.audio) {
        if(smb_pause.duck)raise_background_noise(2);
        if(embedded_pause_audio)embedded_pause_audio(0);
        smb_pause.audio=0;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB PAUSE AUDIO duck=0 native=%d\n",embedded_pause_audio!=NULL);
    }
}

int smb_host_pause_input(void) {
    extern s16 gMenuMode;
    extern s8 gDialogBoxState;
    if(!embedded_step||!gMarioState->area)return 0;
    struct Controller* pad=gPlayer1Controller;
    unsigned held=smb_pause_buttons();
    if(royale.state==R_INTRO){smb_host_pause_end();gMenuMode=-1;gDialogBoxState=0;return SMB_PAUSE_RESUME;}
    if(!smb_pause.mode) {
        smb_pause.mode=SMB_PAUSE_MELEE;
        smb_pause.held=held;
        smb_pause_initial_view();
        return smb_pause.mode;
    }

    unsigned pressed=held&~smb_pause.held;
    smb_pause.held=held;
    int start=pad->buttonPressed&START_BUTTON;
    if(royale.state){
        start|=r_start_pressed();
        for(unsigned i=0;i<4;i++)if((royale.people&(1u<<i))&&
            r_button(i,SDL_CONTROLLER_BUTTON_START)&&r_button(i,SDL_CONTROLLER_BUTTON_A)&&
            SDL_GameControllerGetAxis(rpad[i],SDL_CONTROLLER_AXIS_TRIGGERLEFT)>6000&&
            SDL_GameControllerGetAxis(rpad[i],SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>6000)
            held|=SMB_PAUSE_CHORD;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_CSS_RETURN_TEST")){
        static unsigned pause_age;
        if(++pause_age==12){start=1;held|=SMB_PAUSE_CHORD;}
    }
    if(royale.state&&getenv("SMB_SMOKE")&&getenv("SMB_R_PAUSE")){
        static unsigned paused;
        if(getenv("SMB_R_TRACK_TEST")){
            ++paused;
            if(paused==10||paused==20)pressed|=SMB_PAUSE_R;
            if(paused==30)start=1;
        }else{
        if(++paused==4)pressed|=SMB_PAUSE_Z;
        if(paused==8)pad->buttonPressed|=A_BUTTON;
        if(paused==14){fprintf(stderr,"SMB ROYALE pause resumed tick=%u\n",royale.tick);start=1;}
    }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_PAUSE_RETURN_TEST")&&gCurrLevelNum==LEVEL_WDW) {
        static unsigned paused_ticks;
        if(++paused_ticks==12){start=1;held|=SMB_PAUSE_CHORD;}
    }
    if(start) {
        smb_host_pause_end();
        gMenuMode=-1;gDialogBoxState=0;
        /* Open the live selector only after the game iteration has finished. */
        if((held&SMB_PAUSE_CHORD)&&(royale.state||gCurrLevelNum==LEVEL_CASTLE||
            gCurrLevelNum==LEVEL_CASTLE_GROUNDS||gCurrLevelNum==LEVEL_CASTLE_COURTYARD)){
            smb_pause_css=royale.state?6:5;
            fprintf(stderr,"SMB PAUSE CSS level=%d royale=%d\n",gCurrLevelNum,!!royale.state);
            return SMB_PAUSE_RESUME;
        }
        /* The course defines its own successful-exit node, including the
         * matching castle entrance and the painting-exit spawn action. */
        if(!royale.state&&(held&SMB_PAUSE_CHORD)&&gCurrLevelNum!=LEVEL_CASTLE&&
           gCurrLevelNum!=LEVEL_CASTLE_GROUNDS&&gCurrLevelNum!=LEVEL_CASTLE_COURTYARD&&area_get_warp_node(0xF0)) {
            fprintf(stderr,"SMB PAUSE EXIT level=%d area=%d act=%d\n",gCurrLevelNum,gMarioState->area->index,gCurrActNum);
#ifndef SMB_COOP_CAMPAIGN
            smb_pause_exit_pending=1;
#endif
            return SMB_PAUSE_QUIT;
        }
        return SMB_PAUSE_RESUME;
    }
    if(royale.state&&royale.live_stats){
        smb_pause_save_previous();
        int mx,my;
        unsigned mouse=SDL_GetMouseState(&mx,&my);
        unsigned keys=(pad->stickY>28||host_keys[SDL_SCANCODE_UP]||r_button(0,SDL_CONTROLLER_BUTTON_DPAD_UP))|
            ((pad->stickY< -28||host_keys[SDL_SCANCODE_DOWN]||r_button(0,SDL_CONTROLLER_BUTTON_DPAD_DOWN))<<1)|
            ((host_keys[SDL_SCANCODE_RETURN]||r_button(0,SDL_CONTROLLER_BUTTON_A))<<2)|
            ((host_keys[SDL_SCANCODE_ESCAPE]||host_keys[SDL_SCANCODE_B]||r_button(0,SDL_CONTROLLER_BUTTON_B))<<3)|
            ((mouse&SDL_BUTTON_LMASK)?16:0);
        unsigned edge=keys&~smb_pause.stats_keys;smb_pause.stats_keys=keys;
        unsigned count=r_roster_size();
        if(keys||pressed||mx!=smb_pause.mouse_x||my!=smb_pause.mouse_y)
            royale.stats_keyboard=host_keys[SDL_SCANCODE_UP]||host_keys[SDL_SCANCODE_DOWN]||
                host_keys[SDL_SCANCODE_RETURN]||host_keys[SDL_SCANCODE_ESCAPE]||host_keys[SDL_SCANCODE_Z]||
                host_keys[SDL_SCANCODE_B]||(keys&16)||mx!=smb_pause.mouse_x||my!=smb_pause.mouse_y;
        if(count&&(edge&3)){
            if(royale.stats_detail)royale.stats_field=(royale.stats_field+((edge&1)?7:1))%8;
            else royale.stats_row=(royale.stats_row+((edge&1)?count-1:1))%count;
        }
        if(royale.stats_detail&&count){
            int dx=!!(pad->stickX>28||host_keys[SDL_SCANCODE_RIGHT]||r_button(0,SDL_CONTROLLER_BUTTON_DPAD_RIGHT))-
                   !!(pad->stickX< -28||host_keys[SDL_SCANCODE_LEFT]||r_button(0,SDL_CONTROLLER_BUTTON_DPAD_LEFT));
            if(dx&&!smb_pause.stats_horizontal){
                royale.stats_keyboard=host_keys[SDL_SCANCODE_RIGHT]||host_keys[SDL_SCANCODE_LEFT];
                royale.stats_row=((int)royale.stats_row+(int)count+dx)%count;
            }
            smb_pause.stats_horizontal=dx;
        }
        if((mx!=smb_pause.mouse_x||my!=smb_pause.mouse_y||(edge&16))){
            SDL_Window* win=SDL_GetMouseFocus();int w=0,h=0;
            if(win)SDL_GetWindowSize(win,&w,&h);
            if(h){
                float x=(mx-w*.5f)*720/h,y=my*720.f/h-150;
                if(royale.stats_detail){
                    float width=fminf(w*720.f/h-64,1130);
                    if(x>=-.09f*width&&x<=.46f*width&&y>=44&&y<428)
                        royale.stats_field=(unsigned)((y-44)/48);
                }else if(fabsf(x)<fminf(w*360.f/h-32,565)-18&&y>=0&&y<58*count){
                    royale.stats_row=(unsigned)(y/58);
                    if(edge&16)edge|=4;
                }
            }
        }
        smb_pause.mouse_x=mx;smb_pause.mouse_y=my;
        if((edge&8)||(pad->buttonPressed&B_BUTTON)){
            if(royale.stats_detail)royale.stats_detail=0;else royale.live_stats=0;
        }else if(pressed&SMB_PAUSE_Z)royale.live_stats=0;
        else if(!royale.stats_detail&&((edge&4)||(pad->buttonPressed&A_BUTTON))){
            royale.stats_detail=1;royale.stats_field=0;smb_pause.stats_horizontal=0;
        }
        return smb_pause.mode;
    }
    if(royale.state&&(pressed&SMB_PAUSE_Z)){
        smb_pause_save_previous();
        SDL_GetMouseState(&smb_pause.mouse_x,&smb_pause.mouse_y);
        royale.stats_keyboard=host_keys[SDL_SCANCODE_Z];smb_pause.stats_keys=0;royale.stats_row=royale.stats_detail=0;
        royale.live_stats^=1;
        return smb_pause.mode;
    }
    if(royale.live_stats)return smb_pause.mode;
    if((pressed&SMB_PAUSE_Z)&&held==SMB_PAUSE_Z&&!controller_triggers&&!(pad->buttonDown&(A_BUTTON|B_BUTTON))) {
        if(smb_pause.mode==SMB_PAUSE_WORLD) {
            level_set_transition(0,NULL);
#ifdef SMB_COOP_CAMPAIGN
            play_sound(SOUND_MENU_PAUSE_2,gGlobalSoundSource);
#else
            play_sound(SOUND_MENU_PAUSE_2,gDefaultSoundArgs);
#endif
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB PAUSE WORLD CLOSE sound=1\n");
        }
#ifdef SMB_COOP_CAMPAIGN
        if(smb_pause.mode==SMB_PAUSE_MELEE)gLakituState.skipCameraInterpolationTimestamp=gGlobalTimer;
#endif
        smb_pause.mode=smb_pause.mode==SMB_PAUSE_MELEE?SMB_PAUSE_WORLD:SMB_PAUSE_MELEE;
        smb_pause_clear_motion();
        gMenuMode=-1;gDialogBoxState=0;
        return smb_pause.mode;
    }
    if(smb_pause.mode==SMB_PAUSE_MELEE) {
        smb_pause_save_previous();
        unsigned triggers=SMB_PAUSE_L|SMB_PAUSE_R;
        int direction=0;
        if((held&triggers)!=triggers)
            direction=!!(pressed&SMB_PAUSE_R)-!!(pressed&SMB_PAUSE_L);
        int targets=royale.state?12:5;
        if(direction)for(int offset=1;offset<=targets;offset++) {
            int target=(smb_pause.focus+direction*offset+targets)%targets;
            Vec3f point;
            if(smb_pause_target(target,point)){
                smb_pause_transition(target,point);
                break;
            }
        }
        smb_pause_move(pad,held);
        if(smb_pause.blend){
            smb_pause_update_view();
            float u=1-(--smb_pause.blend)/(float)SMB_PAUSE_TRAVEL;
            u=u*u*(3-2*u);
            for(int k=0;k<3;k++){
                smb_pause.eye[k]=smb_pause.from_eye[k]*(1-u)+smb_pause.eye[k]*u;
                smb_pause.aim[k]=smb_pause.from_aim[k]*(1-u)+smb_pause.aim[k]*u;
            }
            if(getenv("SMB_SMOKE")&&getenv("SMB_R_PAUSE"))
                fprintf(stderr,"SMB PAUSE TRACK target=%d progress=%.3f\n",smb_pause.focus,u);
        }
    }
    return smb_pause.mode;
}

void smb_host_pause_capture(const Vec3f eye,const Vec3f focus) {
    if(!embedded_step||smb_pause.mode||!gMarioState->area)return;
    memcpy(smb_pause_gameplay_view.eye,eye,sizeof(Vec3f));
    memcpy(smb_pause_gameplay_view.aim,focus,sizeof(Vec3f));
    smb_pause_gameplay_view.generation=world_generation;
    smb_pause_gameplay_view.level=gCurrLevelNum;
    smb_pause_gameplay_view.area=gCurrAreaIndex;
    smb_pause_gameplay_view.valid=1;
}

int smb_host_pause_view(Vec3f eye,Vec3f focus) {
    if(smb_pause.mode==SMB_PAUSE_MELEE) {
        vec3f_copy(eye,smb_pause.eye);
        if(gCurrLevelNum==LEVEL_RR&&!royale.state&&smb_pause.focus==0){
            Vec3f origin={gMarioState->pos[0],gMarioState->pos[1]+(smb_attached()?58:100),gMarioState->pos[2]};
            smb_cam_probe(origin,eye,smb_ttm_stream_ray);
        }
        vec3f_copy(focus,smb_pause.aim);
        return 1;
    }
    smb_host_pause_capture(eye,focus);
    return 0;
}

void smb_host_pause_previous(Vec3f eye,Vec3f focus) {
    vec3f_copy(eye,smb_pause.previous_eye);
    vec3f_copy(focus,smb_pause.previous_aim);
}

static int smb_pause_melee_visible(void) {return smb_pause.mode==SMB_PAUSE_MELEE;}

int smb_host_pause_active(void) {return smb_pause.mode!=0;}

int smb_host_pause_overlay(void) {
    return smb_pause_melee_visible();
}
