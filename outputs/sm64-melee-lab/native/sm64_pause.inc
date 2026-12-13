/* Pausing stops the simulations. These controls only move the render camera. */
#include "sm64_pause.h"
#include "game/sound_init.h"
enum { SMB_PAUSE_Z=1, SMB_PAUSE_X=2, SMB_PAUSE_Y=4, SMB_PAUSE_CHORD=8,
       SMB_PAUSE_L=16, SMB_PAUSE_R=32 };
static struct {
    int mode, focus, audio;
    unsigned held;
    Vec3f eye, aim, previous_eye, previous_aim, pivot, aim_offset;
    float yaw, pitch, distance, stick[2], orbit[2], pan[2];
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
    smb_pause.focus=target;
    if(target) {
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
    vec3f_copy(smb_pause.pivot,gMarioState->pos);
    smb_pause.pivot[1]+=85.f;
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
    for(unsigned i=0;i<2;i++) {
        smb_pause.orbit[i]=smb_pause_ease(smb_pause.orbit[i],smb_pause.stick[i],.65f);
        smb_pause.pan[i]=smb_pause_ease(smb_pause.pan[i],smb_pause_axis(pan_input[i]),.45f);
    }
    float sideways=28.f*smb_pause.pan[0],vertical=28.f*smb_pause.pan[1];
    int zoom=!!(held&SMB_PAUSE_Y)-!!(held&SMB_PAUSE_X)+host_keys[SDL_SCANCODE_E]-host_keys[SDL_SCANCODE_Q];
    if(!smb_pause.orbit[0]&&!smb_pause.orbit[1]&&!sideways&&!vertical&&!zoom)return;

    smb_pause.yaw=remainderf(smb_pause.yaw+.055f*smb_pause.orbit[0],6.28318530718f);
    if(smb_pause.orbit[1])
        smb_pause.pitch=fmaxf(-1.54f,fminf(1.54f,smb_pause.pitch-.055f*smb_pause.orbit[1]));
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
        smb_pause_focus(0,NULL);
        lower_background_noise(2);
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
    smb_pause.mode=0;
    if(smb_pause.audio) {
        raise_background_noise(2);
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
    if(!smb_pause.mode) {
        smb_pause.mode=SMB_PAUSE_MELEE;
        smb_pause.held=held;
        smb_pause_focus(0,NULL);
        return smb_pause.mode;
    }

    unsigned pressed=held&~smb_pause.held;
    smb_pause.held=held;
    if(pad->buttonPressed&START_BUTTON) {
        smb_host_pause_end();
        gMenuMode=-1;gDialogBoxState=0;
        /* The course defines its own successful-exit node, including the
         * matching castle entrance and the painting-exit spawn action. */
        if((held&SMB_PAUSE_CHORD)&&gCurrLevelNum!=LEVEL_CASTLE&&
           gCurrLevelNum!=LEVEL_CASTLE_GROUNDS&&gCurrLevelNum!=LEVEL_CASTLE_COURTYARD&&area_get_warp_node(0xF0)) {
#ifndef SMB_COOP_CAMPAIGN
            smb_pause_exit_pending=1;
#endif
            return SMB_PAUSE_QUIT;
        }
        return SMB_PAUSE_RESUME;
    }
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
        if(direction)for(int offset=1;offset<=5;offset++) {
            int target=(smb_pause.focus+direction*offset+5)%5;
            Vec3f point;
            if(smb_pause_target(target,point)){smb_pause_focus(target,point);break;}
        }
        smb_pause_move(pad,held);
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

int smb_host_pause_overlay(void) {
    return smb_pause_melee_visible();
}
