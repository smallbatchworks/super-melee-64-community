/* Embedded native Melee: cooperative calls on the host's main thread.
 * Private build only; original fighter logic and installed apps are untouched.
 */
#define _XOPEN_SOURCE 700
#include "bridge_protocol.h"
SmbRoyaleFrame smb_battle,smb_last_battle;
SmbAdventureParty smb_guests;
int smb_embed_guests(const SmbAdventureParty* guests) {
    if(!guests||guests->count>3)return -1;
    smb_guests=*guests;
    return 0;
}
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#undef near
#undef far
#define getpid _getpid
#else
#include <ucontext.h>
#include <unistd.h>
#endif
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <melee/ft/types.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/ftlib.h>
#include <melee/pl/player.h>
#include <sysdolphin/baselib/gobj.h>
#include <sysdolphin/baselib/jobj.h>
#include <melee/lb/lbarchive.h>
#include <sysdolphin/baselib/archive.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/controller.h>
#include <pc/world/m3d.h>
#include <dolphin/os.h>
#include <melee/ft/ftcommon.h>
#include <melee/ft/ftdevice.h>
#include <melee/ft/kinds/ftCommon/ftCo_Fall.h>
#include <melee/ft/kinds/ftFox/forward.h>
#include <melee/mp/mpcoll.h>
#include <melee/ef/eflib.h>
#include <melee/lb/lbaudio_ax.h>
#include <math.h>
#include "melee_inhale.inc"

static int smb_wolf_motion(Fighter* fp) {
    if(fp->kind!=33||fp->motion_id<fp->x18)return 0;
    uint32_t table=m3d_vm_slot(0,3),end=m3d_vm_symbol_end(0,table);
    uint32_t row=table+(fp->motion_id-fp->x18)*32;
    if(!table||row+32>end)return 0;
    static uint32_t charge[2],launch[2],blaster[2];
    if(!charge[0]) {
        charge[0]=m3d_vm_symbol(0,"SpecialHi_Anim");
        charge[1]=m3d_vm_symbol(0,"SpecialAirHi_Anim");
        launch[0]=m3d_vm_symbol(0,"SpecialHiLaunch_Anim");
        launch[1]=m3d_vm_symbol(0,"SpecialAirHiLaunch_Anim");
        blaster[0]=m3d_vm_symbol(0,"SpecialNStart_Anim");
        blaster[1]=m3d_vm_symbol(0,"SpecialAirNStart_Anim");
    }
    uint32_t animation=m3d_vm_read32(row+12);
    if(!animation)return 0;
    if(animation==charge[0]||animation==charge[1])return 1;
    if(animation==launch[0]||animation==launch[1])return 2;
    return animation==blaster[0]||animation==blaster[1]?3:0;
}
int smb_native_rising_recovery_aim(Fighter* fp) {
    if(fp->kind!=Ft_Kind_Fox&&fp->kind!=Ft_Kind_Falco&&smb_wolf_motion(fp)!=1)return 0;
    if((fp->player_idx>smb_guests.count&&(!smb_battle.active||!(smb_battle.human&(1u<<fp->player_idx))))||fp->pad_port>=4||!m3d_FighterIs3D(fp))return 0;
    Vec2 world,cstick;bool throttle;
    if(!m3d_GetMoveInput(fp,&world,&cstick,&throttle))return 0;
    float magnitude=hypotf(world.x,world.y);
    float horizontal=magnitude>=p_ftCommonData->x218?fminf(1.f,magnitude):0.f;
    float vertical=m3d_GetVerticalInput(fp)<0.f?-1.f:1.f;
    if(horizontal>0.f)m3d_SetLane(fp,fp->facing_dir*world.x/magnitude,fp->facing_dir*world.y/magnitude);
    fp->input.lstick[0].x=horizontal*fp->facing_dir;
    fp->input.lstick[0].y=vertical;
    return 1;
}
void smb_native_wolf_recovery_aim(Fighter* fp) {
    if(smb_wolf_motion(fp)==1)smb_native_rising_recovery_aim(fp);
}
void smb_native_fire_launch_pose(Fighter* fp) {
    int fox_or_falco=fp->kind==Ft_Kind_Fox||fp->kind==Ft_Kind_Falco;
    if(fox_or_falco?(fp->motion_id!=ftFx_MS_SpecialHi&&fp->motion_id!=ftFx_MS_SpecialAirHi):smb_wolf_motion(fp)!=2)return;
    if(fp->ground_or_air!=GA_Air)return;
    float lx,lz;
    if(!m3d_GetLane(fp,&lx,&lz))return;
    float vx=fp->self_vel.x*lx,vz=fp->self_vel.x*lz;
    float flat=hypotf(vx,vz);
    if(flat>.025f)ftPartSetRotY_Raw(fp,0,atan2f(vx,vz));
    if(flat>.025f||fabsf(fp->self_vel.y)>.025f)
        ftPartSetRotX(fp,ftParts_GetBoneIndex(fp,FtPart_XRotN),-atan2f(fp->self_vel.y,flat));
    if(getenv("SMB_SMOKE")&&getenv("SMB_FIRE_LAUNCH_TRACE"))
        fprintf(stderr,"SMB FIRE LAUNCH kind=%d motion=%d vector=%.3f,%.3f,%.3f facing=%.3f pitch=%.3f\n",
            fp->kind,fp->motion_id,vx,fp->self_vel.y,vz,atan2f(vx,vz),atan2f(fp->self_vel.y,flat));
}
int smb_native_water_blaster(Fighter* fp) {
    if(fp->kind==Ft_Kind_Fox||fp->kind==Ft_Kind_Falco)
        return fp->motion_id>=ftFx_MS_SpecialAirNStart&&fp->motion_id<=ftFx_MS_SpecialAirNEnd;
    return smb_wolf_motion(fp)==3;
}

typedef struct {
    uint32_t startup,turn,jump,dive,landing,swing,air_swing;
} SmbDededeCallbacks;

static uint32_t smb_dedede_animation_callback(Fighter* fp) {
    if(fp->kind!=38||fp->motion_id<fp->x18)return 0;
    uint32_t table=m3d_vm_slot(5,3),end=m3d_vm_symbol_end(5,table);
    uint32_t row=table+(fp->motion_id-fp->x18)*32;
    return table&&row+32<=end?m3d_vm_read32(row+12):0;
}

static const SmbDededeCallbacks* smb_dedede_callbacks(void) {
    static SmbDededeCallbacks motion;
    if(!motion.startup) {
        motion.startup=m3d_vm_symbol(5,"SpecialHi_Start_Anim");
        motion.turn=m3d_vm_symbol(5,"SpecialHiTurn_Anim");
        motion.jump=m3d_vm_symbol(5,"SpecialHiJump_Anim");
        motion.dive=m3d_vm_symbol(5,"SpecialHiLoop_Anim");
        motion.landing=m3d_vm_symbol(5,"SpecialHiLanding_Anim");
        motion.swing=m3d_vm_symbol(5,"SpecialLw_Anim");
        motion.air_swing=m3d_vm_symbol(5,"SpecialAirLw_Anim");
    }
    return &motion;
}

int smb_native_dedede_air_phase(Fighter* fp) {
    uint32_t callback=smb_dedede_animation_callback(fp);
    if(!callback)return 0;
    const SmbDededeCallbacks* motion=smb_dedede_callbacks();
    if(callback==motion->jump||callback==motion->dive)return 2;
    return callback==motion->startup||callback==motion->turn;
}

int smb_native_dedede_hammer_steering(Fighter* fp) {
    if(fp->kind!=38)return 0;
    int index=fp->motion_id-fp->x18;
    /* Jet Hammer startup, hold, walk, turn and jump. The swing keeps the
     * heading selected during charge. */
    return index==41||(index>=44&&index<=52);
}

static unsigned smb_dedede_feedback_flags(Fighter* fp,unsigned hitboxes) {
    if(fp->kind!=38)return 0;
    if(fp->motion_id==ftCo_MS_AttackDash&&hitboxes&&fp->ground_or_air==GA_Ground)
        return SMB_DEDEDE_DASH_IMPACT;
    uint32_t callback=smb_dedede_animation_callback(fp);
    if(!callback)return 0;
    const SmbDededeCallbacks* motion=smb_dedede_callbacks();
    if(callback==motion->landing&&fp->ground_or_air==GA_Ground)return SMB_DEDEDE_JUMP_LAND;
    if(callback==motion->swing||callback==motion->air_swing)return SMB_DEDEDE_HAMMER_RELEASE;
    /* The original table places all grounded and airborne charge poses
     * between Jet Hammer's ground startup and aerial swing. */
    int index=fp->motion_id-fp->x18;
    if(index>=41&&index<=52)return SMB_DEDEDE_HAMMER_CHARGE;
    return 0;
}


/* The DLL is loaded early to reserve guest memory, before the picker changes
 * launch settings. Its static CRT must then refresh its own environment. */
int smb_embed_sync_environment(void) {
#ifdef _WIN32
    LPCH block=GetEnvironmentStringsA();if(!block)return -1;
    static const char* prefixes[]={"SMB_","SM64_MELEE_","MELEE_","MELEE3D_"};
    char** previous=_environ;size_t count=0;
    for(char** row=previous;row&&*row;row++)count++;
    char** names=calloc(count,sizeof(char*));if(count&&!names){FreeEnvironmentStringsA(block);return -1;}
    size_t used=0;int result=0;
    for(char** row=previous;row&&*row;row++) {
        int relevant=0;for(unsigned i=0;i<4;i++)if(!strncmp(*row,prefixes[i],strlen(prefixes[i])))relevant=1;
        const char* equals=strchr(*row,'=');if(!relevant||!equals)continue;
        size_t length=equals-*row;names[used]=malloc(length+1);
        if(!names[used]){result=-1;break;}
        memcpy(names[used],*row,length);names[used++][length]=0;
    }
    /* Remove stale picker flags too; copying only present values leaves old
     * stage/save choices active after the host has explicitly unset them. */
    for(size_t i=0;i<used;i++){if(_putenv_s(names[i],""))result=-1;free(names[i]);}free(names);
    for(char* row=block;*row;row+=strlen(row)+1) {
        int relevant=0;for(unsigned i=0;i<4;i++)if(!strncmp(row,prefixes[i],strlen(prefixes[i])))relevant=1;
        char* equals=strchr(row,'=');if(!relevant||!equals)continue;
        *equals=0;if(_putenv_s(row,equals+1))result=-1;*equals='=';
    }
    FreeEnvironmentStringsA(block);return result;
#else
    return 0;
#endif
}

#ifdef _WIN32
static void *host_context,*melee_context;
static int smb_switch_context(void** from,void** to){(void)from;SwitchToFiber(*to);return 0;}
#define swapcontext smb_switch_context
#else
static ucontext_t host_context,melee_context;
#endif
static SmbInput input;
static SmbOutput output;
extern int smb_native_crush_pose(void);
static int initialized, ready, failed;
static int audio_live;
int smb_embed_audio_live(void){return __atomic_load_n(&audio_live,__ATOMIC_ACQUIRE);}
extern void smb_audio_discard_boot_voices(void);
extern void smb_native_stomp_start(HSD_GObj*,const float*);
extern void smb_native_pole_exit(HSD_GObj*,const SmbInput*);
static unsigned ticks, previous_buttons,cannon_grace,cannon_held;
static unsigned hard_landing_ticks;
extern int smb_native_hard_landing(Fighter*);
static HSD_PadStatus command_pad;
static unsigned switch_character,switch_costume;static int switch_pending;
extern unsigned smb_embed_costumes(unsigned);
extern int smb_native_replace_player(unsigned,unsigned);
extern void smb_native_switch_support(Fighter*);
int smb_embed_switch(unsigned character,unsigned costume) {
    if(!ready||!smb_embed_costumes(character)||costume>=smb_embed_costumes(character))return -1;
    switch_character=character;switch_costume=costume;switch_pending=1;return 0;
}
/* Query standing collision width once per spawn, before slide poses alter it. */
int smb_embed_slide_profile(float* weight,float* width) {
    HSD_GObj* g=Player_GetEntity(0);if(!g||!weight||!width)return -1;
    Fighter* fp=g->user_data;
    static HSD_GObj* cached;static unsigned spawn;static int kind=-1;static float span;
    if(cached!=g||spawn!=fp->x8_spawnNum||kind!=fp->kind){
        span=fabsf(fp->coll_data.ecb.right.x-fp->coll_data.ecb.left.x);
        if(!isfinite(span)||span<2||span>100)span=12;
        cached=g;spawn=fp->x8_spawnNum;kind=fp->kind;
    }
    *weight=fp->co_attrs.weight;*width=span;return 0;
}
static OSTime virtual_time;
static const char* disc_path;
static Vec3 tick_origin,partner_origin;
static HSD_GObj* tick_partner;
static Vec3 npc_origin[SMB_ROYALE_SEATS-1][2];
static HSD_GObj* tick_npc[SMB_ROYALE_SEATS-1][2];
/* Transforming forms sleep; Ice Climbers' second fighter stays awake. */
static HSD_GObj* smb_partner(void) {
    HSD_GObj* p=Player_GetEntityAtIndex(0,1);
    return p&&p!=Player_GetEntity(0)&&!((Fighter*)p->user_data)->is_sleeping?p:NULL;
}
static void smb_translate(HSD_GObj* object,Vec3 delta,int reset) {
    Fighter* p=object->user_data;
    p->cur_pos.x+=delta.x;p->cur_pos.y+=delta.y;p->cur_pos.z+=delta.z;
    p->prev_pos=p->coll_data.cur_pos=p->coll_data.prev_pos=p->coll_data.last_pos=p->cur_pos;
    if(reset){p->self_vel=(Vec3){0};p->gr_vel=0;p->x8c_kb_vel=(Vec3){0};p->xF0_ground_kb_vel=0;}
    HSD_JObjSetTranslate(object->hsd_obj,&p->cur_pos);
}
extern void smb_native_attributes(Fighter*);
extern void smb_native_audio_tick(void);
extern void smb_embed_audio_enabled(unsigned);
extern void smb_native_grab_raw_input(const SmbInput*);
extern void smb_native_grab_before_tick(void);
extern void smb_native_grab_after_tick(void);
extern int smb_native_grab_borrowed(unsigned,unsigned);
extern void smb_native_remote_test(const SmbOutput*);
extern void smb_native_water_test(void);
static void smb_native_actor_world_test(void);
static void smb_native_copy_test(Fighter*);
extern void smb_native_remote_state(Fighter*,SmbFighterState*);
extern void smb_native_remote_model(Fighter*,SmbFighterModel*);
extern int smb_native_remote_controlled(Fighter*);
extern void smb_native_powerups(void);
extern void smb_native_cap_render(HSD_GObj*,int);
extern int smb_native_cap_translucent(HSD_GObj*);
extern void smb_native_refraction_set(const float*);
extern int smb_native_wall_flight(Fighter*);
extern void smb_native_encounter_test(void);
extern void smb_native_ko_audio_tick(void);
extern void smb_native_npc_levels(void);
extern void smb_native_environment(const SmbInput*,Fighter*);
static void smb_native_lava_bounce(Fighter*,const float*,int);
static float smb_native_lava_steer(Fighter*,const SmbInput*);
static void smb_native_bully_shove(Fighter*,const float*);
extern void smb_native_trails(void);
extern void smb_native_begin_respawn(HSD_GObj*,float);
extern void smb_native_begin_launch(HSD_GObj*,const float*,int);
extern int smb_native_constrain(Fighter*,const Vec3*);
extern int smb_melee_main(int, char**);
extern OSTime smb_real_OSGetTime(void);
extern void smb_embed_stop_presentation(void);
extern void m3d_lab_tick_original(void);
extern void m3d_lab_pad_original(void);

int smb_embed_active(void) { return ready; }
#ifdef _WIN32
/* The Windows Adventure host owns controller polling and supplies the
 * native pad each tick. Its second SDL instance needs no gamepad worker. */
extern void __real_pc_input_poll_init(void);
void __wrap_pc_input_poll_init(void) {
    if(!getenv("SM64_MELEE_LIBRARY"))__real_pc_input_poll_init();
}
#endif

int smb_embed_royale_stocks(void){return smb_battle.active;}
int smb_embed_hud_all(void) { return getenv("SM64_MELEE_LIBRARY")!=NULL; }
OSTime OSGetTime(void) { return ready ? virtual_time : smb_real_OSGetTime(); }
void smb_embed_alarm_progress(void) { virtual_time+=OSMillisecondsToTicks(1); }
void m3d_lab_tick(void) { m3d_lab_tick_original();ticks++; }

#include "melee_items.inc"
#include <melee/ft/kinds/ftMario/forward.h>
#include <melee/ft/kinds/ftGameWatch/forward.h>
#include <melee/lb/lb_00B0.h>

static void bones(HSD_JObj* joint,SmbOutput* out,uintptr_t root_id,int hidden) {
    for(;joint;joint=joint->next) {
        if(out->bones>=SMB_BONES)abort();
        unsigned index=out->bones;
        HSD_JObjSetupMatrix(joint);
        memcpy(out->matrices[out->bones++],joint->mtx,sizeof(float)*12);
        uintptr_t id=joint->id;
        out->joint_ids[index]=id>=root_id&&id-root_id<0x1000000?(uint32_t)(id-root_id):UINT32_MAX;
        int invisible=hidden||(joint->flags&JOBJ_HIDDEN);
        unsigned ordinal=0;
        for(HSD_DObj* d=HSD_JObjGetDObj(joint);d;d=d->next,ordinal++) {
            if(ordinal>=128)abort();
            if(!invisible&&!(d->flags&DOBJ_HIDDEN))out->visible[index][ordinal/32]|=1u<<(ordinal%32);
        }
        if(joint->child)bones(joint->child,out,root_id,invisible);
    }
}

#include "melee_ganondorf_run.inc"
#include "melee_pose_interp.inc"
#include "melee_effect_interp.inc"
/* Runs after GObj physics, animation, and collision have all completed. */
void smb_embed_after_tick(void) {
    if(ticks<180)return;
    HSD_GObj* object=Player_GetEntity(0);if(!object)return;
    Fighter* fp=object->user_data;
    static int previous_kind=-1;
    if(previous_kind!=fp->kind){previous_kind=fp->kind;smb_native_attributes(fp);}
    if(!ready) {
        smb_embed_stop_presentation();
        virtual_time=smb_real_OSGetTime();ready=1;
        HSD_PadFlushQueue(HSD_PAD_FLUSH_QUEUE_LEAVE1);
        fprintf(stderr,"SMB EMBED READY pid=%d kind=%d ticks=%u\n",getpid(),fp->kind,ticks);
        fprintf(stderr,"SMB FIGHTER ABILITY wall_jump=%u\n",fp->can_walljump);
    } else {
        smb_native_audio_tick();
        smb_native_ko_audio_tick();
        smb_native_trails();
        smb_native_encounter_test();
        smb_native_grab_after_tick();
        if(hard_landing_ticks){if(smb_native_hard_landing(fp))hard_landing_ticks=0;else if(!--hard_landing_ticks)fprintf(stderr,"SMB HOST FAIL hard landing missing floor\n");}
        if(!fp->is_sleeping&&!smb_native_remote_controlled(fp)&&!smb_native_grab_borrowed(0,0))smb_native_constrain(fp,&tick_origin);
        HSD_GObj* partner=smb_partner();
        if(partner&&partner==tick_partner&&!smb_native_remote_controlled(partner->user_data)&&!smb_native_grab_borrowed(0,1))smb_native_constrain(partner->user_data,&partner_origin);
        for(unsigned seat=0;seat<(smb_battle.active?SMB_ROYALE_SEATS-1:3);seat++)for(unsigned sub=0;sub<2;sub++) {
            HSD_GObj* npc=Player_GetEntityAtIndex(seat+1,sub);
            if(npc&&npc==tick_npc[seat][sub]&&!((Fighter*)npc->user_data)->is_sleeping&&!smb_native_remote_controlled(npc->user_data)&&!smb_native_grab_borrowed(seat+1,sub))smb_native_constrain(npc->user_data,&npc_origin[seat][sub]);
        }
        for(unsigned seat=0;seat<4;seat++)smb_dedede_inhale_effect(seat);
        if(getenv("SMB_EFFECT_PROBE")&&ticks%20==0) {
            Vec3 point=fp->cur_pos;point.x+=20;point.y+=10;
            efLib_CreateGenerator(0x3f,&point);
        }
        smb_native_water_test();
        smb_native_actor_world_test();
        smb_native_copy_test(fp);
        memset(&output,0,sizeof output);SmbOutput* destination=&output;
        SmbOutput out={0};out.magic=SMB_MAGIC;out.sequence=input.sequence;
        out.reserved=ticks-180;
        out.kind=fp->kind;out.motion=fp->motion_id;out.grounded=fp->ground_or_air==0;
        out.character=Player_GetPlayerCharacter(0);out.costume=Player_GetCostumeId(0);
        out.x=fp->cur_pos.x;out.y=fp->cur_pos.y;out.z=fp->cur_pos.z;
        out.vx=fp->cur_pos.x-tick_origin.x;out.vy=fp->cur_pos.y-tick_origin.y;out.vz=fp->cur_pos.z-tick_origin.z;
        if(getenv("SMB_SCENARIO")&&!strcmp(getenv("SMB_SCENARIO"),"slope"))fprintf(stderr,"SMB NATIVE FOOT seq=%u root=%.4f bottom=%.4f foot=%.4f\n",input.sequence,fp->cur_pos.y,fp->coll_data.ecb.bottom.y,fp->cur_pos.y+fp->coll_data.ecb.bottom.y);
        if(smb_native_wall_flight(fp))out.abilities|=SMB_WALL_KICK;
        out.abilities|=smb_native_inhale_events(object);
        if(fp->fall_fast)out.abilities|=4;
        out.shielding=ftLib_IsShielding(object)||fp->motion_id==ftCo_MS_GuardReflect;
        float lx=1,lz=0;m3d_GetLane(fp,&lx,&lz);
        out.facing[0]=lx*fp->facing_dir;out.facing[2]=lz*fp->facing_dir;
        smb_ganondorf_run_pose();
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_HELD_TEST")&&
           (fp->motion_id==ftCo_MS_ItemScopeStart||fp->motion_id==ftCo_MS_ItemScopeAirStart))
            fprintf(stderr,"SMB SCOPE CHARGE seq=%u timer=%.1f released=%d held=%d\n",
                    input.sequence,fp->mv.co.itemscope.timer,fp->mv.co.itemscope.flag,
                    !!(fp->input.held_buttons[0]&HSD_PAD_A));
        out.percent=fp->dmg.x1830_percent;out.animation=fp->cur_anim_frame;
        if(getenv("SMB_INPUT_TRACE"))fprintf(stderr,"SMB NATIVE INPUT seq=%u buttons=%x trigger=%x local_y=%.3f move=%d motion=%d y=%.3f\n",input.sequence,input.buttons,command_pad.trigger,fp->input.lstick[0].y,fp->x2068_attackID,fp->motion_id,fp->cur_pos.y);
        for(int i=0;i<4;i++)if(fp->x914[i].state)out.hitboxes|=1u<<i;
        out.abilities|=smb_dedede_feedback_flags(fp,out.hitboxes);
        HSD_GObj* synced_partner=smb_partner();
        if(synced_partner&&!((Fighter*)synced_partner->user_data)->is_sleeping){out.partner_active=1;smb_native_remote_state(synced_partner->user_data,&out.partner);}
        smb_collect_items(&out,fp);
        smb_native_remote_test(&out);
        HSD_JObj* root=object->hsd_obj;
        if(getenv("SMB_SMOKE")&&getenv("SMB_ROOT_DIAGNOSTIC"))fprintf(stderr,"SMB ROOT DIAG tick=%u motion=%d physical=%.5f translate=%.5f matrix=%.5f\n",ticks,fp->motion_id,fp->cur_pos.y,root->translate.y,root->mtx[1][3]);
        /* Part masks are normally applied immediately before native drawing,
         * after this simulation callback. Apply that same normal render group
         * before taking the snapshot, so unused weapons/alternate hands stay
         * hidden in the SM64 renderer as they do in Melee. */
        ftParts_800750C8(fp,1,0);ftParts_800750C8(fp,2,0);
        ftParts_800750C8(fp,4,0);ftParts_800750C8(fp,0,1);
        smb_native_remote_model(fp,&out.model);
        bones(root,&out,root->id,0);
        *destination=out;
        smb_pose_capture();
        smb_effect_capture();
    }
    if(swapcontext(&melee_context,&host_context))abort();
    smb_ganondorf_run_restore();
    if(input.magic!=SMB_MAGIC)abort();
    int replaced=switch_pending;
    if(switch_pending) {
        /* Locals across swapcontext refer to the previous fighter. Reacquire
         * them before processing this tick or any native callbacks. */
        if(smb_native_replace_player(switch_character,switch_costume))abort();
        switch_pending=0;object=Player_GetEntity(0);fp=object->user_data;
        previous_kind=fp->kind;previous_buttons=0;tick_partner=NULL;
        cannon_grace=0;cannon_held=0;
    }
    smb_native_grab_raw_input(&input);
    smb_native_powerups();
    smb_native_npc_levels();
    virtual_time+=OSMillisecondsToTicks(1000)/60;
    if(input.flags&1){m3d_CameraSetMode(2);m3d_CameraSetYaw(input.camera_yaw);m3d_CameraSetPitch(.663225116f);}
    if((getenv("SMB_CAMERA")&&!strcmp(getenv("SMB_CAMERA"),"sm64"))||
       (getenv("SMB_SMOKE")&&getenv("SMB_SCENARIO")&&strcmp(getenv("SMB_SCENARIO"),"controls")&&strcmp(getenv("SMB_SCENARIO"),"controller")))
        m3d_CameraSetYaw(input.camera_yaw); /* Test fixtures supply an explicit world heading. */
    if(input.flags&32) {
        input.stick_x=input.stick_y=0;
        input.buttons&=0x400; /* Jump can leave a slide; walking cannot. */
        if(!input.buttons)input.buttons|=0x40; /* Hold the real crouch pose. */
    }
    if(input.flags&1){cannon_grace=0;cannon_held=0;}
    if(input.flags&256){cannon_grace=18;cannon_held=input.buttons&0x700;}
    cannon_held&=input.buttons;input.buttons&=~cannon_held;
    if(cannon_grace){cannon_grace--;input.buttons=0;input.stick_x=input.stick_y=0;}
    /* Every consumer within this native tick sees the same button edge.
     * Camera and companion input sampling must not consume it first. */
    memset(&command_pad,0,sizeof command_pad);
    unsigned pad_buttons=input.buttons&SMB_PAD_BUTTONS;
    command_pad.button=pad_buttons;command_pad.last_button=previous_buttons;
    command_pad.trigger=pad_buttons&~previous_buttons;
    command_pad.release=previous_buttons&~pad_buttons;
    command_pad.repeat=command_pad.trigger;
    float steering=smb_native_lava_steer(fp,&input);
    command_pad.nml_stickX=input.stick_x*steering;command_pad.nml_stickY=input.stick_y*steering;
    command_pad.stickX=(int8_t)(command_pad.nml_stickX*80);command_pad.stickY=(int8_t)(command_pad.nml_stickY*80);
    command_pad.nml_subStickX=input.look_x;command_pad.nml_subStickY=input.look_y;
    command_pad.subStickX=(int8_t)(input.look_x*80);command_pad.subStickY=(int8_t)(input.look_y*80);
    previous_buttons=pad_buttons;
    HSD_GObj* partner=smb_partner();
    Vec3 old_position=fp->cur_pos;
    if(input.flags&1) {
        m3d_ExitLocal(fp);
        fp->input_disabled=false;fp->is_sleeping=false;
        fp->xD4_unk_vel=(Vec3){0};
        fp->cur_pos=(Vec3){input.x,input.y,input.z};
        fp->prev_pos=fp->coll_data.cur_pos=fp->coll_data.prev_pos=fp->coll_data.last_pos=fp->cur_pos;
        fp->self_vel=(Vec3){0};fp->gr_vel=0;
        HSD_JObjSetTranslate(object->hsd_obj,&fp->cur_pos);
        if(input.flags&4) {
            /* A host-owned entry/interaction has just returned control.
             * Do not interpolate through its reset-to-Fall collision probe. */
            for(unsigned sub=0;sub<2;sub++)smb_pose_history[sub].valid=0;
            fp->facing_dir=1;fp->x2064_ledgeCooldown=0;fp->x213C=-1;
            fp->x8c_kb_vel=(Vec3){0};fp->xF0_ground_kb_vel=0;
            mpColl_80043680(&fp->coll_data,&fp->cur_pos);
            fp->coll_data.floor.index=-1;fp->coll_data.env_flags=0;
            ftCommon_8007D5D4(fp);ftCo_Fall_Enter(object);fp->self_vel.y=-.1f;
            if(input.flags&SMB_ENV_RESUME_FACING)m3d_SetLane(fp,sinf(input.platform_yaw),cosf(input.platform_yaw));
            else m3d_SetLane(fp,-sinf(input.camera_yaw),-cosf(input.camera_yaw));
            if(replaced||(input.flags&SMB_ENV_DIALOG_SUPPORT))smb_native_switch_support(fp);
            if(input.flags&8)fp->self_vel.x=2.5f;
        }
    } else if(input.flags&2) {
        Vec3 delta={input.x,input.y,input.z};
        fp->cur_pos.x+=delta.x;fp->cur_pos.y+=delta.y;fp->cur_pos.z+=delta.z;
        fp->prev_pos=fp->coll_data.cur_pos=fp->coll_data.prev_pos=fp->coll_data.last_pos=fp->cur_pos;
        HSD_JObjSetTranslate(object->hsd_obj,&fp->cur_pos);
    }
    if(input.flags&16) {
        float lx,lz;if(m3d_GetLane(fp,&lx,&lz)) {
            float c=cosf(input.platform_yaw),s=sinf(input.platform_yaw);
            m3d_SetLane(fp,lx*c+lz*s,-lx*s+lz*c);
        }
    }
    if(partner&&(input.flags&3)) {
        Vec3 delta={fp->cur_pos.x-old_position.x,fp->cur_pos.y-old_position.y,fp->cur_pos.z-old_position.z};
        smb_translate(partner,delta,(input.flags&1)!=0);
        if((input.flags&(4|SMB_ENV_RESUME_FACING))==(4|SMB_ENV_RESUME_FACING)){
            Fighter* p=partner->user_data;p->facing_dir=1;m3d_SetLane(p,sinf(input.platform_yaw),cosf(input.platform_yaw));
        }
        if(input.flags&16){float lx,lz;if(m3d_GetLane(partner->user_data,&lx,&lz)){float c=cosf(input.platform_yaw),s=sinf(input.platform_yaw);m3d_SetLane(partner->user_data,lx*c+lz*s,-lx*s+lz*c);}}
    }
    if(input.flags&64) {
        smb_native_begin_respawn(object,input.spawn_headroom);
        if(partner)smb_native_begin_respawn(partner,input.spawn_headroom);
    }
    if(input.flags&128) {
        smb_native_begin_launch(object,input.slope_velocity,(input.flags&256)!=0);
        if(partner)smb_native_begin_launch(partner,input.slope_velocity,(input.flags&256)!=0);
    }
    if(input.flags&SMB_ENV_POLE_EXIT) {
        smb_native_pole_exit(object,&input);
        if(partner)smb_native_pole_exit(partner,&input);
    }
    if(input.flags&SMB_ENV_BOUNCE) {
        smb_native_stomp_start(object,input.slope_velocity);
        /* Nana bounces only after her own collision, not her partner's. */
    }
    if(input.flags&SMB_ENV_LAVA_BOUNCE)
        smb_native_lava_bounce(fp,input.slope_velocity,(input.flags&SMB_ENV_COLD_WATER_BOUNCE)!=0);
    if(input.flags&SMB_ENV_BULLY_SHOVE)
        smb_native_bully_shove(fp,input.slope_velocity);
    smb_native_environment(&input,fp);
    smb_native_inhale_start(object,input.flags);
    if(input.flags&SMB_ENV_WING_EXIT) {
        /* A cap timeout returns to ordinary Melee falling with the last
         * SM64 flight velocity instead of restarting from rest. */
        for(unsigned sub=0;sub<2;sub++) {
            HSD_GObj* actor=sub?partner:object;
            if(!actor)continue;
            Fighter* rider=actor->user_data;
            float x=sinf(input.platform_yaw),z=cosf(input.platform_yaw);
            rider->self_vel=(Vec3){input.slope_velocity[0]*x+input.slope_velocity[2]*z,input.slope_velocity[1],0};
            rider->x8c_kb_vel=(Vec3){0};
        }
    }
    tick_partner=partner;if(partner)partner_origin=((Fighter*)partner->user_data)->cur_pos;
    smb_native_grab_before_tick();
    if(input.flags&SMB_ENV_HARD_LANDING){hard_landing_ticks=12;for(unsigned sub=0;sub<2;sub++)smb_pose_history[sub].valid=0;}
    tick_origin=fp->cur_pos;
    for(unsigned seat=0;seat<(smb_battle.active?SMB_ROYALE_SEATS-1:3);seat++)for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* npc=Player_GetEntityAtIndex(seat+1,sub);tick_npc[seat][sub]=npc;
        if(npc)npc_origin[seat][sub]=((Fighter*)npc->user_data)->cur_pos;
    }
}
void m3d_lab_pad(void) {
    if(!smb_embed_active()){m3d_lab_pad_original();return;}
    HSD_PadGameStatus[0]=command_pad;
    for(unsigned n=1;n<(smb_battle.active?SMB_ROYALE_SEATS:1+smb_guests.count);n++) {
        HSD_PadStatus* p=&HSD_PadGameStatus[n];
        unsigned prev=p->button;
        const SmbInput* c=smb_battle.active?&smb_battle.pad[n]:&smb_guests.pad[n-1];
        memset(p,0,sizeof *p);
        p->button=c->buttons&SMB_PAD_BUTTONS;p->last_button=prev;
        p->repeat=p->trigger=p->button&~prev;p->release=prev&~p->button;
        p->nml_stickX=c->stick_x;p->nml_stickY=c->stick_y;
        p->stickX=(int8_t)(c->stick_x*80);p->stickY=(int8_t)(c->stick_y*80);
        p->nml_subStickX=c->look_x;p->nml_subStickY=c->look_y;
        p->subStickX=(int8_t)(c->look_x*80);p->subStickY=(int8_t)(c->look_y*80);
    }
}

static void game_entry(void) {
    char* args[]={"embedded-melee","--no-card",(char*)disc_path,NULL};
    int rc=smb_melee_main(3,args);
    fprintf(stderr,"SMB EMBED FAIL native entry returned=%d\n",rc);
    failed=1;
    if(swapcontext(&melee_context,&host_context))abort();
    abort();
}
#ifdef _WIN32
static void WINAPI smb_fiber_entry(void* unused){(void)unused;game_entry();}
#endif
int smb_embed_init(uint32_t abi,const char* disc,void* stack,size_t size) {
    if(abi!=SMB_MAGIC||initialized||!disc)return -1;
    initialized=1;disc_path=disc;
    /* Metal's diagnostic backtraces require the main thread's real stack
     * bounds. The host reserves this live region in main(), keeping both
     * cooperative contexts inside those bounds. */
#ifdef _WIN32
    (void)stack;(void)size;
    extern void m3d_guest_init(void);m3d_guest_init();
    host_context=IsThreadAFiber()?GetCurrentFiber():ConvertThreadToFiberEx(NULL,FIBER_FLAG_FLOAT_SWITCH);
    if(!host_context)return -2;
    melee_context=CreateFiberEx(1024*1024,4*1024*1024,FIBER_FLAG_FLOAT_SWITCH,smb_fiber_entry,NULL);
    if(!melee_context)return -3;
#else
    if(!stack||size<1024*1024)return -2;
    if(getcontext(&melee_context))return -3;
    melee_context.uc_stack.ss_sp=stack;
    melee_context.uc_stack.ss_size=size;
    melee_context.uc_link=&host_context;
    makecontext(&melee_context,game_entry,0);
#endif
    if(swapcontext(&host_context,&melee_context))return -4;
    return ready&&!failed?0:-5;
}
int smb_embed_step(const SmbInput* command,SmbOutput* result) {
    if(!ready||failed||!command||!result||command->magic!=SMB_MAGIC)return -1;
    if(!smb_embed_audio_live()) {
        smb_audio_discard_boot_voices();
        __atomic_store_n(&audio_live,1,__ATOMIC_RELEASE);
    }
    input=*command;
    if(swapcontext(&host_context,&melee_context)||failed)return -2;
    *result=output;
    return output.sequence==command->sequence?0:-3;
}

/* The host calls this before its SDL/audio teardown. atexit then sees the
 * platform shutdown's existing once flag and does no second destruction. */
extern void pc_shutdown_once(void);
void smb_embed_shutdown(void) {
    __atomic_store_n(&audio_live,0,__ATOMIC_RELEASE);
    smb_embed_audio_enabled(0);
    if(initialized)pc_shutdown_once();
}

#include <aurora/gfx.h>
#include <melee/ft/ftdrawcommon.h>
#include <melee/cm/camera.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/lobj.h>
#include <sysdolphin/baselib/tev.h>
#include <sysdolphin/baselib/state.h>
#include <sysdolphin/baselib/initialize.h>
#include <sysdolphin/baselib/gobjgxlink.h>
#include <melee/if/ifall.h>
#include <melee/if/ifstatus.h>
#include <melee/if/ifstock.h>
#include <melee/if/types.h>
int smb_embed_camera(float aspect,SmbCamera* result) {
    if(!ready||!result)return -1;
    static HSD_CObj* cobj;if(!cobj)cobj=HSD_CObjAlloc();
    HSD_CObjSetPerspective(cobj,65,fmaxf(.5f,aspect));
    if(!m3d_CameraApply(cobj))return -2;
    Vec3 eye,target;HSD_CObjGetEyePosition(cobj,&eye);HSD_CObjGetInterest(cobj,&target);
    memcpy(result->eye,&eye,sizeof eye);memcpy(result->target,&target,sizeof target);
    result->fov=HSD_CObjGetFov(cobj);result->yaw=m3d_CameraGetYaw();
    return 0;
}
extern HSD_GObj* smb_native_celebrant(unsigned);
extern void smb_tail_render_pose(Fighter*,int);
/* Steer only the launched spin. Keep the move's own speed and recovery. */
/* Deliver damage through the item's normal damage process on the next tick.
 * Do not destroy actors while traversing the host's contact list. */
void smb_embed_item_hit(const SmbHit* h){
    static unsigned seen[128],last[128];
    if(!ready||!h||h->damage<=0)return;
    float dx=h->end[0]-h->start[0],dy=h->end[1]-h->start[1],dz=h->end[2]-h->start[2];
    for(int i=0;i<128;i++){
        Item* it=smb_items[i].item;
        if(!it||it->kind>=35||it->xDC8_word.flags.x13||!it->xB8_itemLogicTable||!it->xB8_itemLogicTable->dmg_received)continue;
        if(seen[i]==smb_items[i].id&&ticks-last[i]<18)continue;
        float x=it->pos.x-h->start[0],y=it->pos.y-h->start[1],z=it->pos.z-h->start[2];
        float u=fminf(1,fmaxf(0,(x*dx+y*dy+z*dz)/fmaxf(.001f,dx*dx+dy*dy+dz*dz)));
        x-=dx*u;y-=dy*u;z-=dz*u;
        float reach=h->radius+(it->kind==It_Kind_Kusudama?8:4);
        if(x*x+y*y+z*z>reach*reach)continue;
        seen[i]=smb_items[i].id;last[i]=ticks;
        it->xCA0=(int)fmaxf(it->xCA0,h->damage);
        it->xCCC_incDamageDirection=x<0?-1:1;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"BOSS ITEM kind=%u damage=%d\n",it->kind,it->xCA0);
    }
}
static unsigned homing_mask,homing_lock[8];
static float homing_points[2][3];
static Vec3 homing_origin[8];
static unsigned summon_id[128];
static Vec3 summon_goal[128];
int smb_summon_target(Item* item,Vec3* goal){
    for(int i=0;i<128;i++)if(summon_id[i]&&smb_items[i].item==item&&smb_items[i].id==summon_id[i]){
        *goal=summon_goal[i];return 1;
    }
    return 0;
}
void smb_embed_homing(unsigned mask,const float points[2][3]){
    memset(summon_id,0,sizeof summon_id);
    homing_mask=mask;
    if(mask&&smb_battle.active&&!smb_battle.freeze&&!smb_battle.results){
        for(int j=0;j<128;j++){
            Item* it=smb_items[j].item;
            if(!it||it->kind<It_PKind_Start||it->kind>=It_PKind_Related_End||it->kind==It_Kind_Lucky_Egg)continue;
            int owner=(int)smb_items[j].last_owner-1;
            for(int i=0;i<8;i++)if(it->owner&&it->owner==Player_GetEntityAtIndex(i,0))owner=i;
            if(owner<0&&it->owner)for(int k=0;k<128;k++)
                if(it->owner==smb_items[k].object){owner=(int)smb_items[k].last_owner-1;break;}
            if(owner<0&&smb_battle.alive&&!(smb_battle.alive&(smb_battle.alive-1)))owner=__builtin_ctz(smb_battle.alive);
            if(owner<0||owner>=8)continue;
            unsigned foes=smb_battle.alive&~(1u<<owner);
            if(smb_battle.duo_roster)for(int i=0;i<8;i++)if(smb_duo_team(smb_battle.duo_roster,i)==smb_duo_team(smb_battle.duo_roster,owner))foes&=~(1u<<i);
            if(foes)continue;
            smb_items[j].last_owner=owner+1;
            float best=1e9f,x=0,y=0,z=0;
            for(int i=0;i<2;i++)if(mask&(1u<<i)){
                float a=points[i][0]-it->pos.x,b=points[i][1]-it->pos.y,c=points[i][2]-it->pos.z;
                float d=a*a+b*b+c*c;if(d<best){best=d;x=a;y=b;z=c;}
            }
            summon_id[j]=smb_items[j].id;
            summon_goal[j]=(Vec3){it->pos.x+x,it->pos.y+y,it->pos.z+z};
            float flat=hypotf(x,z),d=sqrtf(best);
            if(d<2)continue;
            it->facing_dir=x<0?-1:1;
            if(it->kind==It_PKind_Hitodeman&&it->msid<=1){
                float step=fmaxf(-2,fminf(2,(flat-24)*.15f))/fmaxf(1,flat);
                it->x40_vel=(Vec3){x*step,fmaxf(-2,fminf(2,y*.2f)),z*step};
            }else if(it->kind>=It_PKind_Related_Start){
                float speed=sqrtf(it->x40_vel.x*it->x40_vel.x+it->x40_vel.y*it->x40_vel.y+it->x40_vel.z*it->x40_vel.z);
                if(speed>.1f)it->x40_vel=(Vec3){speed*x/d,speed*y/d,speed*z/d};
            }else if(flat>1&&fabsf(it->x40_vel.x)>.1f){
                float speed=hypotf(it->x40_vel.x,it->x40_vel.z);
                it->x40_vel.x=speed*x/flat;it->x40_vel.z=speed*z/flat;
            }
        }
    }
    if(mask){
        memcpy(homing_points,points,sizeof homing_points);
        /* Physics may run in a rotated lane. Sample before projection. */
        for(unsigned i=0;i<8;i++){
            HSD_GObj* actor=Player_GetEntityAtIndex(i,0);
            if(actor&&actor->user_data)homing_origin[i]=((Fighter*)actor->user_data)->cur_pos;
        }
    }
    else memset(homing_lock,0,sizeof homing_lock);
}
/* Sonic's physics callback writes a fresh velocity each tick. */
void smb_native_boss_steer(Fighter* fp){
    unsigned i=fp->player_idx;
    if(i>=8||!homing_mask)return;
    if(fp->kind!=37||fp->motion_id!=345){homing_lock[i]=0;return;}
    float best=115.f;
    unsigned target=2;
    for(unsigned j=0;j<2;j++)if((homing_mask&(1u<<j))&&(!homing_lock[i]||homing_lock[i]==j+1)){
        float x=homing_points[j][0]-homing_origin[i].x,y=homing_points[j][1]-homing_origin[i].y,z=homing_points[j][2]-homing_origin[i].z;
        float d=sqrtf(x*x+y*y+z*z);
        if(d<best){best=d;target=j;}
    }
    if(target==2||best<6.f)return;
    homing_lock[i]=target+1;
    float dx=homing_points[target][0]-homing_origin[i].x,dz=homing_points[target][2]-homing_origin[i].z;
    float flat=sqrtf(dx*dx+dz*dz);
    float speed=sqrtf(fp->self_vel.x*fp->self_vel.x+fp->self_vel.y*fp->self_vel.y);
    if(flat>.01f)m3d_SetLane(fp,fp->facing_dir*dx/flat,fp->facing_dir*dz/flat);
    fp->self_vel.x=fp->facing_dir*speed*flat/best;
    fp->self_vel.y=speed*(homing_points[target][1]-homing_origin[i].y)/best;
    if(getenv("SMB_R_SONIC_TRACE"))fprintf(stderr,"HOMING seat=%u target=%u range=%.2f speed=%.2f from %.1f %.1f to %.1f %.1f\n",i,target,best,speed,homing_origin[i].x,homing_origin[i].z,homing_points[target][0],homing_points[target][2]);
}
unsigned smb_embed_podium_positions(float (*points)[3]){
    unsigned count=0;
    if(ready&&points&&smb_battle.results&&!smb_battle.hand_final)for(unsigned i=0;i<16;i++){
        HSD_GObj* actor=smb_native_celebrant(i);
        if(actor&&actor->user_data){
            Fighter* fp=actor->user_data;
            memcpy(points[count++],&fp->cur_pos,12);
        }
    }
    return count;
}
extern int smb_native_victory_item_hidden(HSD_GObj*);
int smb_native_rendering,smb_native_hud_rendering,smb_native_effect_depth;
int smb_native_mirror_rendering,smb_native_mirror_scene,smb_native_mirror_shield;
int smb_embed_mirror_supported(void) { return 1; }
extern int smb_gpu_begin(unsigned,unsigned);
extern int smb_gpu_end(float*,float*,unsigned char*);
#include "melee_lives.inc"
#include "melee_composite_probe.inc"
extern int smb_native_npc_visible(unsigned);
extern void smb_native_ground_markers(void);
extern void smb_native_reflected_shadows(HSD_GObj*,HSD_GObj*);
#include "melee_hud_layout.inc"
extern IfDamageState* smb_native_bowser_panel(int hp,int maximum);
extern HSD_GObj* smb_native_pause_overlay(int);
extern void smb_native_pause_stick(float,float);
extern int smb_native_pause_camera_begin(void);
void smb_embed_pause_audio(int paused) {
    if(!ready)return;
    lbAudioAx_80024E84(paused!=0);
    if(paused)lbAudioAx_80024030(5);
}
static void smb_render_bowser_hud(const SmbRender* request) {
    if(!(request->flags&SMB_RENDER_BOWSER_HUD))return;
    int health=(int)request->position[0];
    IfDamageState* panel=smb_native_bowser_panel(health,(int)request->position[2]);
    if(!panel)return;
    HSD_GObj* objects[]={panel->next,panel->HUD_parent_entity};
    smb_set_bowser_emblem(panel->next);
    Vec3 anchor=*ifAll_GetPlayerHUDPosition(3);
    int boss_row=(int)request->position[1];
    float row=boss_row?9.5f+5.f*(boss_row-1):0.f;
    for(unsigned i=0;i<2;i++) {
        Vec3 position={anchor.x+(i==0?.25f:0.f),anchor.y+row,anchor.z};
        HSD_JObjSetTranslate(objects[i]->hsd_obj,&position);
    }
    for(int pass=0;pass<3;pass++)for(unsigned i=0;i<2;i++) {
        HSD_GObj_804D7814=objects[i];
        objects[i]->render_cb(objects[i],pass);
    }
    static int previous=-1,previous_count=-1;
    if(getenv("SMB_SMOKE")&&(previous!=health||previous_count!=(int)hud_count)) {
        fprintf(stderr,"SMB BOWSER HUD hp=%d players=%u x=%.2f y=%.2f\n",health,hud_count,anchor.x,anchor.y+row);
        previous=health;previous_count=hud_count;
    }
}
#include <melee/if/if_2F6E.h>
#include <melee/sc/types.h>
#include <melee/lb/lbarchive.h>
static HSD_JObj* smb_final_digit;
static unsigned smb_digit_start;
void smb_last_seconds(unsigned seconds,unsigned tick){
    if(smb_final_digit){HSD_JObjRemoveAll(smb_final_digit);smb_final_digit=NULL;}
    if(!seconds||seconds>5)return;
    DiscU32* models=NULL;
    lbArchive_LoadSections(*ifAll_GetArchive(),(void*)&models,"tdsce",0);
    DynamicModelDesc* model=models?DP(DynamicModelDesc,models[0].v):NULL;
    if(!model)return;
    smb_final_digit=HSD_JObjLoadJoint(DP(HSD_Joint,model->joint));
    if(!smb_final_digit)return;
    lb_8000C0E8(smb_final_digit,5-seconds,model);
    HSD_JObjSetTranslate(smb_final_digit,ifAll_GetTimerPosition());
    smb_digit_start=tick;
}
static void smb_render_hud(const SmbRender* request) {
    smb_hud_layout_begin(request);
    /* Draw only the real damage digits and character emblem using Melee's
     * authored HUD camera. Pin their depth to the front of the host buffer. */
    HSD_GObj* previous=HSD_GObj_804D7814;
    HSD_GObj* hud_camera=ifAll_GetHUDGObj();
    IfDamageState* hud=&ifStatus_GetHUDInfo()->players[0];
    if(hud_camera&&HSD_CObjSetCurrent(hud_camera->hsd_obj)) {
        smb_native_hud_rendering=1;
        GXSetViewport(0,0,640,480,0,0);
        GXSetScissor(0,0,640,480);
        HSD_StateInvalidate(-1);HSD_StateInitTev();
        if(smb_battle.active) {
            if(smb_final_digit&&smb_battle.tick-smb_digit_start<30&&!smb_battle.results){
                HSD_JObjReqAnimAll(smb_final_digit,2.f*(smb_battle.tick-smb_digit_start));
                HSD_JObjAnimAll(smb_final_digit);
                for(int pass=0;pass<3;pass++)HSD_JObjDispAll(smb_final_digit,NULL,HSD_GObj_80390EB8(pass),0);
            }
            for(unsigned i=0;i<=5;i++){
                if(i==1||i==2)continue;
                HSD_GObj* cue=ifStatus_803F9628[i].x0;
                if(cue&&cue->render_cb)for(int pass=0;pass<3;pass++){
                    HSD_GObj_804D7814=cue;cue->render_cb(cue,pass);
                }
            }
        } else {
        for(unsigned seat=0;seat<GM_MAX_PLAYERS;seat++)if(smb_hud_visible(seat,request)) {
            IfDamageState* panel=&ifStatus_GetHUDInfo()->players[seat];
            HSD_GObj* objects[]={panel->next,panel->HUD_parent_entity};
            for(unsigned i=0;i<2;i++)smb_hud_place(objects[i],seat);
            for(int pass=0;pass<3;pass++)for(unsigned i=0;i<2;i++)if(objects[i]&&objects[i]->render_cb) {
                HSD_GObj_804D7814=objects[i];objects[i]->render_cb(objects[i],pass);
            }
            static unsigned logged;
            if(!(logged&(1u<<seat))) {
                logged|=1u<<seat;
                fprintf(stderr,"SMB HUD SLOT slot=%u character=%d damage_digits=%d emblem=%d x=%.3f\n",seat,Player_GetPlayerCharacter(seat),panel->HUD_parent_entity!=NULL,panel->next!=NULL,panel->HUD_parent_entity?HSD_JObjGetTranslationX(panel->HUD_parent_entity->hsd_obj):0);
            }
        }
        for(int pass=0;pass<3;pass++)for(HSD_GObj* object=HSD_GObjPLinkHead[15];object;object=object->next)if(object->render_cb==fn_802F94E0) {
            struct IfStockUserData* data=object->user_data;
            if(data&&!smb_hud_visible(data->player,request))continue;
            if(data&&pass==0)smb_hud_place(object,data->player);
            HSD_GObj_804D7814=object;object->render_cb(object,pass);static unsigned logged_icons;
            if(data&&data->player<32&&!(logged_icons&(1u<<data->player))) {
                logged_icons|=1u<<data->player;fprintf(stderr,"SMB HUD ICON slot=%u character=%d native_stock=1\n",data->player,Player_GetPlayerCharacter(data->player));
            }
        }
        smb_render_bowser_hud(request);
        }
        smb_hud_layout_end();
        smb_native_hud_rendering=0;
        HSD_CObjEndCurrent();HSD_GObj_804D7814=previous;
        static int logged;if(!logged++){fprintf(stderr,"SMB NATIVE HUD damage_digits=%d emblem=%d\n",hud->HUD_parent_entity!=NULL,hud->next!=NULL);}
    }
    float aspect=(float)request->width/request->height;
    if(request->flags&SMB_RENDER_BOWSER_HUD)
        smb_draw_bowser_stock_icon(aspect,(unsigned)request->position[1]);
    if(!smb_battle.active)smb_draw_lives_icon(aspect);
    HSD_GObj_804D7814=previous;
}
static void smb_render_pause_hud(const SmbRender* request) {
    if(!smb_native_pause_camera_begin())return;
    HSD_GObj* previous=HSD_GObj_804D7814;
    smb_native_hud_rendering=1;
    GXSetViewport(0,0,640,480,0,1);
    GXSetScissor(0,0,640,480);
    HSD_StateInvalidate(-1);HSD_StateInitTev();
    HSD_GObj* pause=smb_native_pause_overlay(1);
    static int checked;
    if(!checked&&getenv("SMB_SMOKE")) {
        checked=1;
        fprintf(stderr,"SMB PAUSE PANEL native=%d\n",pause!=NULL);
    }
    extern void smb_native_pause_labels(int);
    smb_native_pause_labels(request->position[2]<0);
    smb_native_pause_stick(request->position[0],request->position[1]);
    if(pause)for(int pass=0;pass<3;pass++) {
        HSD_GObj_804D7814=pause;
        pause->render_cb(pause,pass);
    }
    HSD_CObjEndCurrent();
    smb_native_hud_rendering=0;
    HSD_GObj_804D7814=previous;
}

extern void GXInsertDebugMarker(const char*);
static void smb_outline_tag(unsigned id){
    static const char* tags[]={"SMB:0","SMB:1","SMB:2","SMB:3","SMB:4","SMB:5","SMB:6","SMB:7","SMB:8"};
    /* Preserve seat tags. The compositor applies team colors once. */
    if(smb_battle.active)GXInsertDebugMarker(tags[id<=8?id:0]);
}
static unsigned smb_held_item_tag(HSD_GObj* object){
    if(!smb_battle.active||object->p_link!=9)return 0;
    Item* it=object->user_data;
    if(!it||it->kind==It_Kind_Kinoko||it->kind==It_Kind_DKinoko)return 0;
    /* Throw ownership can persist well after release. Only a current
     * hand attachment qualifies, including the second Ice Climber. */
    for(unsigned i=0;i<SMB_ROYALE_SEATS;i++)if(smb_battle.alive&(1u<<i))
        for(int j=0;j<2;j++){
            HSD_GObj* g=Player_GetEntityAtIndex(i,j);
            if(g&&((Fighter*)g->user_data)->item_gobj==object&&!((Fighter*)g->user_data)->x2226_b5)return i+1;
        }
    return 0;
}
static void smb_render_world_article(HSD_GObj* object,int pass,int native_pass) {
    int flat=0;
    if(object->p_link==9) {
        Item* item=object->user_data;
        if(smb_native_victory_item_hidden(item->owner))return;
        if(smb_native_mirror_rendering&&item->pos.x>=SMB_CASTLE_MIRROR_X*.1f)return;
        /* Retail draws Game & Watch articles in the same separate
         * outline/material camera pass as the flat fighter. */
        flat=item->xDCF_flag.x0.b3;
    }
    HSD_GObj_804D7814=object;
    if(flat)Camera_80031074(1);
    unsigned owner=smb_held_item_tag(object);
    if(owner)smb_outline_tag(owner);
    if(smb_native_mirror_scene&&object->classifier==HSD_GOBJ_CLASS_EFFECT&&object->user_data){
        const EF_Effect* effect=object->user_data;
        // These four live attachments are the native camera-facing shield models.
        smb_native_mirror_shield=effect->stored_alpha_variant>=0&&effect->stored_alpha_variant<=3&&
                                 effect->update==efLib_Cb_ApplyStoredAlpha;
    }
    HSD_JObj* star=NULL;Vec3 saved_star={0};
    if(object->p_link==9&&object->hsd_obj){
        Item* item=object->user_data;
        if((item->kind==It_Kind_Star||item->kind==It_Kind_WStar)&&item->ground_or_air==GA_Ground&&!item->xDC8_word.flags.x13){
            star=object->hsd_obj;saved_star=star->translate;
            Vec3 raised=saved_star;raised.y+=3.5f;HSD_JObjSetTranslate(star,&raised);
        }
    }
    object->render_cb(object,pass);
    if(star)HSD_JObjSetTranslate(star,&saved_star);
    smb_native_mirror_shield=0;
    /* Tails' wind projectile is a sparse helix seen nearly end-on by
     * Royale's high camera. Interleave a narrower winding of its animated
     * material. Never run the simulation pass twice or scale collision. */
    if(pass>0&&smb_battle.active&&object->p_link==9&&((Item*)object->user_data)->kind==284){
        HSD_JObj* root=object->hsd_obj;
        if(root&&!(root->flags&JOBJ_USE_QUATERNION)){
            float yaw=HSD_JObjGetRotationY(root);
            Vec3 scale=root->scale,inner={scale.x*.84f,scale.y*.94f,scale.z*.84f};
            HSD_JObjSetScale(root,&inner);
            HSD_JObjSetRotationY(root,yaw+2.61f);
            object->render_cb(object,pass);
            HSD_JObjSetRotationY(root,yaw);
            HSD_JObjSetScale(root,&scale);
        }
    }
    if(owner)smb_outline_tag(0);
    if(object->p_link==9&&pass==1&&!smb_native_effect_depth&&getenv("SMB_SMOKE")&&getenv("SMB_ARTICLE_RENDER_TRACE")) {
        Item* item=object->user_data;
        HSD_JObj* root=object->hsd_obj;
        fprintf(stderr,"SMB ARTICLE DRAW tick=%u kind=%d age=%.2f vis=%u flat=%d mirror=%d pos=%.3f,%.3f,%.3f root=%x scale=%.3f\n",
                ticks,item->kind,item->xD44_lifeTimer,item->xDAA.xDAA_flag.x0.b7,flat,smb_native_mirror_rendering,item->pos.x,item->pos.y,item->pos.z,
                root?root->flags:0,root?root->scale.x:0.f);
    }
    if(flat)Camera_80031074(native_pass);
}

/* The pill flash uses the fighter's regular textured draw with a warm RGB
 * tint. Keep its material stage active at zero strength between flashes so
 * the first shot can reuse the pipelines already drawn for this costume. */
GXColor smb_native_dr_mario_pill_glow;

static void smb_draw_fighter_model(HSD_GObj* object,int pass) {
    enum { dr_mario_pill_colanim = 44 };
    HSD_GObj_804D7814=object;
    Fighter* fp=object->user_data;
    if(fp->kind==Ft_Kind_DrMario&&!fp->x2226_b4&&fp->x61D==255&&
       (fp->motion_id==ftMr_MS_SpecialN||fp->motion_id==ftMr_MS_SpecialAirN)) {
        ColorOverlay* overlay=ftCo_800C0658(fp);
        GXColor light=overlay->x50_light_color;
        if(overlay->x28_colanim.i==dr_mario_pill_colanim&&
           overlay->x7C_flag2&&overlay->x7C_light_enable&&light.a) {
            light.a=(unsigned)light.a*3/4;
            smb_native_dr_mario_pill_glow=light;
            overlay->x7C_flag2=false;
            ftDrawCommon_80080E18(object,pass);
            overlay->x7C_flag2=true;
            smb_native_dr_mario_pill_glow=(GXColor){0};
            return;
        }
    }
    ftDrawCommon_80080E18(object,pass);
}

static void smb_draw_fighter_pass(HSD_GObj* object,int pass){
    unsigned seat=((Fighter*)object->user_data)->player_idx;
    int mark=smb_battle.active&&seat<8&&(smb_battle.alive&(1u<<seat))&&!((Fighter*)object->user_data)->x2226_b5;
    if(mark)smb_outline_tag(seat+1);
    smb_draw_fighter_model(object,pass);
    if(mark)smb_outline_tag(0);
}
static void smb_draw_world_articles(int first_pass,int native_pass) {
    const int links[]={6,7,8};
    for(int pass=first_pass;pass<3;pass++)for(unsigned i=0;i<3;i++)
        for(HSD_GObj* object=HSD_GObjGXLinkHead[links[i]];object;object=object->next_gx)
            if(object->render_cb)smb_render_world_article(object,pass,native_pass);
}

/* The results demo runs animation events, but gameplay item physics is
 * frozen. Render the popguns at the current grips in place of the two
 * stationary articles created on the first frame of Win1. */
static void smb_diddy_result_guns(HSD_GObj* winner,int pass){
    Fighter* fp=winner?winner->user_data:NULL;
    if(!fp||fp->kind!=34||fp->motion_id!=0)return;
    static HSD_JObj* gun[2];
    DiscU32* items=DP(DiscU32,fp->ft_data->x48_items);
    Article* article=items?DP(Article,items[0].v):NULL;
    ItemModelDesc* desc=article?DP(ItemModelDesc,article->x10_modelDesc):NULL;
    if(!desc||!desc->x0_joint)return;
    for(int side=0;side<2;side++){
        int bone=ftParts_GetBoneIndex(fp,side?FtPart_RThumbNb:FtPart_LThumbNb);
        if(bone<0||!fp->parts[bone].joint)continue;
        HSD_JObj* grip=fp->parts[bone].joint;
        if(!gun[side]){
            gun[side]=HSD_JObjLoadJoint(DP(HSD_Joint,desc->x0_joint));
            // The grip is shared by the three barrel variants.
            HSD_JObj* model=gun[side];
            for(int n=0;n<3&&model;n++)model=model->child;
            for(int j=0;model;j++,model=model->next)
                if(j==2||j==3)HSD_JObjSetFlags(model,JOBJ_HIDDEN);
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB VICTORY POPGUN side=%d bone=%d\n",side,bone);
        }
        HSD_JObj* obj=gun[side];
        if(!obj)continue;
        // Borrow the animated grip for this draw only. The presentation
        // model must never become an owned child of the live fighter.
        HSD_JObjSetupMatrix(grip);
        obj->parent=grip;
        obj->flags&=~JOBJ_MTX_INDEP_PARENT;
        HSD_JObjSetRotationX(obj,0);
        HSD_JObjSetMtxDirtySub(obj);
        HSD_JObjDispAll(obj,NULL,HSD_GObj_80390EB8(pass),0);
        obj->parent=NULL;
    }
}

/* The match is frozen. Restrict rendering to native particles and the
 * winning demo's own props, excluding dropped items and the other fighters. */
static void smb_result_articles(int first,int native_pass){
    HSD_GObj* winner=smb_native_celebrant(0),*partner=smb_native_celebrant(1);
    if(winner&&((Fighter*)winner->user_data)->kind==34){
        if(!first)for(int pass=0;pass<3;pass++)smb_diddy_result_guns(winner,pass);
        return;
    }
    for(int pass=first;pass<3;pass++)for(int link=6;link<=8;link++)
        for(HSD_GObj* obj=HSD_GObjGXLinkHead[link];obj;obj=obj->next_gx){
            if(!obj->render_cb)continue;
            if(obj->p_link==9){
                Item* item=obj->user_data;
                if(!item||!item->owner||(item->owner!=winner&&item->owner!=partner))continue;
            }else continue;
            smb_render_world_article(obj,pass,native_pass);
        }
}
static void smb_effect_depth_pass(int active) {
    smb_native_effect_depth=active;
    HSD_StateInvalidate(-1);
    GXSetColorUpdate(active?GX_DISABLE:GX_ENABLE);
    GXSetAlphaUpdate(active?GX_DISABLE:GX_ENABLE);
}

static void smb_draw_castle_reflection(HSD_CObj* camera,HSD_GObj* fighter,HSD_GObj* partner,int native_pass) {
    /* Draw the same evaluated joints and effects from a reflected view.
     * Pass zero advances native particle bookkeeping and runs only once. */
    Mtx view;
    memcpy(view,camera->view_mtx,sizeof view);
    for(unsigned row=0;row<3;row++) {
        camera->view_mtx[row][0]=-view[row][0];
        camera->view_mtx[row][3]=view[row][3]+view[row][0]*(SMB_CASTLE_MIRROR_X*.2f);
    }
    camera->flags|=0x80000000u;
    smb_native_mirror_rendering=1;
    HSD_LObjSetupInit(camera);
    smb_native_reflected_shadows(fighter,partner);
    smb_effect_depth_pass(0);
    HSD_GObj* local[]={fighter,partner};
    for(int pass=0;pass<3;pass++)for(unsigned i=0;i<2;i++)if(local[i]) {
        if(((Fighter*)local[i]->user_data)->x5AC.xC[4]) {
            Camera_80031074(1);
            smb_draw_fighter_pass(local[i],pass);
            Camera_80031074(native_pass);
        }
        smb_draw_fighter_pass(local[i],pass);
    }
    /* Vitamins split their shell across opaque and translucent meshes.
     * Replay the opaque item draw only. Particle callbacks advance state
     * on pass zero and must still run just once in the real view. */
    for(int link=6;link<=8;link++)
        for(HSD_GObj* obj=HSD_GObjGXLinkHead[link];obj;obj=obj->next_gx){
            if(obj->p_link!=9||!obj->render_cb||!obj->user_data)continue;
            Item* item=obj->user_data;
            if(item->kind<It_Kind_Common_End||item->kind==It_Kind_DrMario_Vitamin||item->kind==It_Kind_Kirby_DrMarioVitamin)
                smb_render_world_article(obj,0,native_pass);
        }
    smb_draw_world_articles(1,native_pass);
    smb_effect_depth_pass(1);
    for(int pass=1;pass<3;pass++)for(unsigned i=0;i<2;i++)
        if(smb_native_cap_translucent(local[i]))smb_draw_fighter_pass(local[i],pass);
    if(!getenv("SMB_EFFECT_DEPTH_OFF"))smb_draw_world_articles(1,native_pass);
    smb_effect_depth_pass(0);
    smb_native_mirror_rendering=0;
    memcpy(camera->view_mtx,view,sizeof view);
    camera->flags|=0x80000000u;
    HSD_LObjSetupInit(camera);
}

/* Keep simulation, projectiles and item effects running even when a
 * remote body lies outside this camera's expanded view frustum. */
/* Use standalone joints so arena hazards never displace a fighter slot. */
/* Both supplied skeletons have mirrored digit chains below the wrist.
 * Bend the three finger joints independently, preserving the authored
 * fingertip transforms and the thumb's separate orientation. */
#include <melee/lb/lbfile.h>
#include <melee/lb/lbanim.h>
typedef struct { HSD_JObj* bone[31];float rest[31];Quaternion bind[31];int count; } SmbHandRig;
static void smb_hand_bind(SmbHandRig* rig,HSD_JObj* node){
    for(;node&&rig->count<31;node=HSD_JObjGetNext(node)){
        int j=rig->count++;
        rig->bone[j]=node;rig->rest[j]=node->rotate.x;rig->bind[j]=node->rotate;
        smb_hand_bind(rig,HSD_JObjGetChild(node));
    }
}
static void smb_hand_pose(SmbHandRig* rig,float curl,float flex){
    static const int finger[]={8,13,18,23};
    if(rig->count<30)return;
    for(int i=0;i<4;i++){
        int joint=finger[i];
        float bend=fminf(1.48f,fmaxf(-.15f,curl+flex*(i-1.5f)));
        for(int j=0;j<3;j++){
            int k=joint+j;
            HSD_JObjSetRotationX(rig->bone[k],rig->rest[k]+bend*(j==1?1.18f:j==2?.74f:1.f));
        }
    }
    HSD_JObjSetRotationX(rig->bone[28],rig->rest[28]+.46f*curl);
    HSD_JObjSetRotationX(rig->bone[29],rig->rest[29]+.63f*curl);
}
/* Animation archives are concatenated, 32-byte aligned DATs. Read the
 * supplied motions into a separate tree. The arena controls the trajectory
 * and heading, the motion owns the entire wrist and fingers. */
static SmbHandRig entry_rig[2];
/* Slot zero is the entrance. Attack slots follow RH_PUNCH..RH_CRUSH.
 * Keep only one animated skeleton per hand, even in four viewports. */
enum { HAND_CLIPS=48 };
static FigaTree* hand_trees[2][HAND_CLIPS];
static int bound_clip[2]={-1,-1};
static void smb_entry_load(int i,HSD_Joint* joint){
    const char* clips[]={"Entry","Okupunch","Harauloop","Drill","Paatsubusu","Tsutsuku1",
        i?"Kumo":"Walkloop",i?"Notautsu":"Hippataku","Taghakusyu","Taggoopaa","Tagtsubusu",
        "Tsutsuku2","Waitharau","Harauwait",i?"Kumostart":"Walk2",i?"Kumoend":"Walkwait","Wait1",
        "Yubibeamstart","Yubibeamloop","Yubibeamend","Yubibomb",
        "Yubideppou1","Yubideppou2","Yubideppou3","Gootsubusuup","Gootsubusuwait",
        "Gootsubusudown","Okukie","Okutsubushi","Okuhikouki1","Okuhikouki2","Okuhikouki3",
        "Hippataku","Walkshoot","Tsukamu","Nigiri","Nigiru","Nageru","Tatakituke","Shippai",
        "Tagtsukamu","Tagnigiru","Tagshippai","Tagcancel","Cancel","Wait2","Yarare","Yarare2"};
    void* data=NULL;size_t size=0;
    lbFile_80016760(i?"PlChAJ.dat":"PlMhAJ.dat",&data,&size);
    smb_hand_bind(&entry_rig[i],HSD_JObjLoadJoint(joint));
    unsigned found=0;
    for(size_t off=0;data&&off+32<=size;){
        u8* start=(u8*)data+off;
        HSD_ArchiveHeader* hdr=(HSD_ArchiveHeader*)start;
        size_t len=hdr->file_size;
        if(len<32||len>size-off)break;
        size_t name=32+(size_t)hdr->data_size+4*(size_t)hdr->nb_reloc+8;
        if(hdr->nb_public==1&&!hdr->nb_extern)for(int n=0;n<HAND_CLIPS;n++){
            char symbol[100];
            snprintf(symbol,sizeof symbol,"Ply%s_Share_ACTION_%s_figatree",i?"Crazyhand":"Masterhand",clips[n]);
            if(name+strlen(symbol)>=len||memcmp(start+name,symbol,strlen(symbol)+1))continue;
            HSD_Archive arc;
            if(HSD_ArchiveParse(&arc,start,len)<0)break;
            FigaTree* tree=HSD_ArchiveGetPublicAddress(&arc,symbol);
            if(tree&&tree->frames>0){hand_trees[i][n]=tree;found++;}
            break;
        }
        off+=(len+31)&~(size_t)31;
    }
    fprintf(stderr,"SMB ARENA animation bank hand=%d clips=%u\n",i,found);
}
static void smb_hand_clip(int i,SmbHandRig* rig,unsigned clip,float u,float mix){
    SmbHandRig* src=&entry_rig[i];
    if(clip>=HAND_CLIPS||!hand_trees[i][clip]||!src->count||mix<=0)return;
    FigaTree* tree=hand_trees[i][clip];
    if(bound_clip[i]!=(int)clip){
        HSD_JObjRemoveAnimAll(src->bone[0]);
        s8* nodes=DP(s8,tree->nodes);
        FigaTrack* tracks=DP(FigaTrack,tree->tracks);
        for(int k=0;k<src->count;k++)HSD_JObjSetRotation(src->bone[k],&src->bind[k]);
        for(int k=0;k<src->count&&nodes[k]>=0;k++){
            if(k>=4&&nodes[k])lbAnim_8001E6D8(src->bone[k],tree,tracks,nodes[k]);
            tracks+=nodes[k];
        }
        bound_clip[i]=clip;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB HAND CLIP hand=%d move=%u frames=%.0f\n",i,clip,tree->frames);
    }
    /* Phase for an attack is an absolute frame in its own archive.
     * Interpolate monotonically through a loop boundary before wrapping. */
    float frame=clip?u:u*(tree->frames-1);
    if(clip==6||clip==16||clip==22||clip==25||clip==36||clip==41)frame=fmodf(frame,tree->frames);
    HSD_JObjReqAnimAll(src->bone[0],fminf(tree->frames-1,fmaxf(0,frame)));
    HSD_JObjAnimAll(src->bone[0]);
    for(int k=clip?4:6;k<rig->count&&k<src->count;k++){
        Quaternion q=rig->bone[k]->rotate,pose=src->bone[k]->rotate;
        // Preserve the arena's upright defeat silhouette. The native collapse
        // still drives the fingers fully, with a reduced wrist excursion.
        float blend=clip>=46&&k<=6?.12f*mix:mix;
        if(blend>=1){HSD_JObjSetRotation(rig->bone[k],&pose);continue;}
        q.x+=blend*remainderf(pose.x-q.x,6.2831853f);
        q.y+=blend*remainderf(pose.y-q.y,6.2831853f);
        q.z+=blend*remainderf(pose.z-q.z,6.2831853f);
        HSD_JObjSetRotation(rig->bone[k],&q);
    }
}
/* The two gloves share a 16-point opening on joint 5, mirrored in local Z.
 * A recessed opaque lining shades down from the lip without exposing the
 * arena through the back of the palm. Use the current interpolated pose. */
static void smb_hand_lining(SmbHandRig* rig,int left){
    if(rig->count!=31||!HSD_CObjGetCurrent())return;
    static const float rim[16][3]={
        {11.36f,11.94f,.64f},{9.61f,11.98f,3.95f},{7.05f,11.98f,6.33f},{3.03f,12.11f,8.09f},
        {-1.94f,12.11f,8.03f},{-7.14f,12.12f,6.39f},{-10,12.06f,3.73f},{-11.95f,11.98f,.36f},
        {-11.81f,11.94f,-2.84f},{-9.97f,11.88f,-6},{-7.02f,11.88f,-7.98f},{-1.97f,11.88f,-9.28f},
        {3.5f,11.88f,-9.28f},{6.98f,11.86f,-8.17f},{9.62f,11.92f,-6.62f},{11.56f,11.88f,-2.66f}
    };
    /* Both original sleeve materials are translucent. Continue the solid
     * wrist up the entire flare and fade the color, keeping coverage at
     * every viewing angle. Roll the lip inward into a shaded recess. */
    static const struct {float scale,depth;unsigned char r,g,b;} shade[]={
        {.72f,19.7f,230,228,238},{.84f,17.7f,246,244,252},
        {.90f,13.1f,255,254,255},{.96f,7.3f,249,248,255},
        {.998f,2.1f,224,223,240},{1.01f,.46f,204,205,229},
        {1,.02f,221,222,241},{.948f,.14f,184,185,209},
        {.89f,.72f,122,123,152},{.76f,1.65f,73,72,99},
        {.54f,2.8f,39,38,60},{0,3.6f,19,18,33}
    };
    enum { bands=sizeof shade/sizeof shade[0] };
    HSD_JObj* cuff=rig->bone[5];
    HSD_JObjSetupMatrix(cuff);
    float v[bands][16][3],light[16];
    for(int m=0;m<16;m++){
        float nx=rim[m][0],nz=(rim[m][2]+.6f)*(left?-1:1);
        float normal[3];
        for(int k=0;k<3;k++)normal[k]=cuff->mtx[k][0]*nx+cuff->mtx[k][2]*nz;
        float l=(-.4f*normal[0]+.85f*normal[1]+.34f*normal[2])/fmaxf(.001f,
            sqrtf(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]));
        light[m]=fminf(1,.945f+.145f*l);
        for(int j=0;j<bands;j++){
            float s=shade[j].scale;
            float y=12+(rim[m][1]-12)*s-shade[j].depth;
            float z=nz*s+(left?.6f:-.6f);
            for(int k=0;k<3;k++)v[j][m][k]=cuff->mtx[k][0]*nx*s+cuff->mtx[k][1]*y+cuff->mtx[k][2]*z+cuff->mtx[k][3];
        }
    }
    HSD_StateInvalidate(-1);HSD_StateInitTev();
    GXSetColorUpdate(GX_ENABLE);GXSetAlphaUpdate(GX_ENABLE);
    GXSetBlendMode(GX_BM_NONE,GX_BL_ONE,GX_BL_ZERO,GX_LO_NOOP);
    GXSetZMode(GX_ENABLE,GX_LEQUAL,GX_ENABLE);GXSetZCompLoc(GX_ENABLE);GXSetCullMode(GX_CULL_NONE);
    GXSetAlphaCompare(GX_ALWAYS,0,GX_AOP_AND,GX_ALWAYS,0);
    GXSetNumTexGens(0);GXSetNumTevStages(1);GXSetNumChans(1);
    GXSetChanCtrl(GX_COLOR0A0,GX_DISABLE,GX_SRC_REG,GX_SRC_VTX,0,GX_DF_NONE,GX_AF_NONE);
    GXSetTevOrder(GX_TEVSTAGE0,GX_TEXCOORD_NULL,GX_TEXMAP_NULL,GX_COLOR0A0);
    GXSetTevOp(GX_TEVSTAGE0,GX_PASSCLR);
    GXClearVtxDesc();GXSetVtxDesc(GX_VA_POS,GX_DIRECT);GXSetVtxDesc(GX_VA_CLR0,GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0,GX_VA_POS,GX_POS_XYZ,GX_F32,0);
    GXSetVtxAttrFmt(GX_VTXFMT0,GX_VA_CLR0,GX_CLR_RGBA,GX_RGBA8,0);
    GXLoadPosMtxImm(HSD_CObjGetViewingMtxPtrDirect(HSD_CObjGetCurrent()),0);GXSetCurrentMtx(0);
    GXBegin(GX_TRIANGLES,GX_VTXFMT0,16*(6*(bands-2)+3));
    for(int j=0;j<bands-1;j++)for(int m=0;m<16;m++)for(int t=0;t<(j==bands-2?3:6);t++){
        int band=j+(t==2||t==3||t==5),index=(m+(t==1||t>=4))%16;
        float* p=v[band][index];
        float f=band<7?light[index]:1;
        GXPosition3f32(p[0],p[1],p[2]);
        GXColor4u8(shade[band].r*f,shade[band].g*f,shade[band].b*f,255);
    }
    GXEnd();
    HSD_StateInvalidate(-1);
}
/* Draw in the same depth pass as the glove. A laser begins on its
 * animated finger, and ends at the arena collision point. */
/* Draw the article from the fighter's own item table. Its lifetime and
 * damage are owned by the arena, not a second independent item simulation. */
static HSD_JObj* smb_hand_article(int i,int bomb){
    static HSD_JObj* model[3];static unsigned tried[3];
    int n=bomb?2:i;
    if(!tried[n]){
        tried[n]=1;
        HSD_Archive* arc=lbArchive_LoadArchive(i?"PlCh.dat":"PlMh.dat");
        ftData* data=arc?HSD_ArchiveGetPublicAddress(arc,i?"ftDataCrazyhand":"ftDataMasterhand"):NULL;
        DiscU32* items=data?DP(DiscU32,data->x48_items):NULL;
        Article* article=items?DP(Article,items[bomb?2:1].v):NULL;
        ItemModelDesc* desc=article?DP(ItemModelDesc,article->x10_modelDesc):NULL;
        if(desc&&desc->x0_joint)model[n]=HSD_JObjLoadJoint(DP(HSD_Joint,desc->x0_joint));
        fprintf(stderr,"SMB HAND article=%d loaded=%d\n",n,model[n]!=NULL);
    }
    return model[n];
}
float smb_digit[2][4][3],smb_grip_offset[2][3];
unsigned smb_digit_tick[2];
// The host reads GX depth to composite light against the stage. Keep depth
// for visible samples only, with additive falloff all the way to black.
static void smb_light_pass(int enabled){
    GXSetZCompLoc(enabled?GX_DISABLE:GX_ENABLE);
    GXSetAlphaCompare(enabled?GX_GREATER:GX_ALWAYS,0,GX_AOP_AND,GX_ALWAYS,0);
    GXSetBlendMode(enabled?GX_BM_BLEND:GX_BM_NONE,enabled?GX_BL_SRCALPHA:GX_BL_ONE,
                   enabled?GX_BL_ONE:GX_BL_ZERO,GX_LO_NOOP);
}
static void smb_glove_light(const float* p,float radius,int pink){
    float (*view)[4]=HSD_CObjGetViewingMtxPtrDirect(HSD_CObjGetCurrent());
    smb_light_pass(1);
    for(int pass=pink==2;pass<2;pass++){
        GXBegin(GX_TRIANGLES,GX_VTXFMT0,48);
        for(int n=0;n<16;n++)for(int v=0;v<3;v++){
            int j=n+(v==2);
            float a=j*.39269908f;
            float d=v?radius*(pass?(j%4?.105f:1.12f):1.f):0;
            float x=cosf(a)*d,y=sinf(a)*d;
            GXPosition3f32(p[0]+x*view[0][0]+y*view[1][0],p[1]+x*view[0][1]+y*view[1][1],p[2]+x*view[0][2]+y*view[1][2]);
            // Fade both color and coverage. No ring of bright edge vertices.
            if(v)GXColor4u8(0,0,0,0);
            else GXColor4u8(pass||pink?255:66,pass?255:pink==2?120:pink?64:152,pink==2?(pass?144:24):255,pass?250:165);
        }
        GXEnd();
    }
    smb_light_pass(0);
}
static void smb_finger_beam(const SmbHandShot* s,int pink){
    // A single ribbon perpendicular to the projected ray stays equally
    // thin as the camera orbits. A white filament fades into colored light.
    float (*view)[4]=HSD_CObjGetViewingMtxPtrDirect(HSD_CObjGetCurrent());
    float x=0,y=0,side[3];
    for(int k=0;k<3;k++){
        float d=s->to[k]-s->from[k];
        x+=d*view[0][k];y+=d*view[1][k];
    }
    float length=hypotf(x,y);
    if(length<.001f)return;
    for(int k=0;k<3;k++)side[k]=(x*view[1][k]-y*view[0][k])*s->size/length;
    static const float width[]={0,.105f,.28f,.6f,1.35f};
    static const unsigned char alpha[]={255,242,172,57,0};
    static const unsigned char white[]={255,205,78,18,0};
    smb_light_pass(1);
    GXBegin(GX_TRIANGLES,GX_VTXFMT0,48);
    for(int sign=-1;sign<=1;sign+=2)for(int band=0;band<4;band++)for(int n=0;n<6;n++){
        int j=band+(n==1||n==2||n==4),end=n==2||n==4||n==5;
        const float* p=end?s->to:s->from;
        float r=sign*width[j]*(end?.88f:1.f);
        GXPosition3f32(p[0]+side[0]*r,p[1]+side[1]*r,p[2]+side[2]*r);
        int w=white[j];
        GXColor4u8(pink?255:w,pink?w:92+w*163/255,255,alpha[j]);
    }
    GXEnd();
    smb_light_pass(0);
}
// Queue both gloves for the same view. A translucent ribbon must never
// write depth before the other rays have added their light at a crossing.
typedef struct { SmbHandShot shot; int hand; } SmbBeamDraw;
static SmbBeamDraw smb_beams[16]; // two hands, eight shot slots each
static unsigned smb_beam_count;
static void smb_shot_state(void){
    HSD_StateInvalidate(-1);HSD_StateInitTev();
    GXSetColorUpdate(GX_ENABLE);GXSetAlphaUpdate(GX_ENABLE);
    GXSetBlendMode(GX_BM_NONE,GX_BL_ONE,GX_BL_ZERO,GX_LO_NOOP);
    GXSetZMode(GX_ENABLE,GX_LEQUAL,GX_ENABLE);GXSetZCompLoc(GX_ENABLE);GXSetCullMode(GX_CULL_NONE);
    GXSetAlphaCompare(GX_ALWAYS,0,GX_AOP_AND,GX_ALWAYS,0);
    GXSetNumTexGens(0);GXSetNumTevStages(1);GXSetNumChans(1);
    GXSetChanCtrl(GX_COLOR0A0,GX_DISABLE,GX_SRC_REG,GX_SRC_VTX,0,GX_DF_NONE,GX_AF_NONE);
    GXSetTevOrder(GX_TEVSTAGE0,GX_TEXCOORD_NULL,GX_TEXMAP_NULL,GX_COLOR0A0);
    GXSetTevOp(GX_TEVSTAGE0,GX_PASSCLR);
    GXClearVtxDesc();GXSetVtxDesc(GX_VA_POS,GX_DIRECT);GXSetVtxDesc(GX_VA_CLR0,GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0,GX_VA_POS,GX_POS_XYZ,GX_F32,0);
    GXSetVtxAttrFmt(GX_VTXFMT0,GX_VA_CLR0,GX_CLR_RGBA,GX_RGBA8,0);
    GXLoadPosMtxImm(HSD_CObjGetViewingMtxPtrDirect(HSD_CObjGetCurrent()),0);GXSetCurrentMtx(0);
}

/* Use the same percentage / weight inputs as knockback, independent of HP.
 * Short rising sparks travel in camera space so they read from any heading. */
static void smb_draw_danger(HSD_GObj** actors,unsigned count){
    if(smb_battle.results||smb_battle.freeze||smb_native_celebrant(0))return;
    int started=0;
    float (*view)[4]=HSD_CObjGetViewingMtxPtrDirect(HSD_CObjGetCurrent());
    for(unsigned i=0;i<count;i++)if(actors[i]){
        Fighter* fp=actors[i]->user_data;
        if(fp->is_sleeping||fp->x2226_b5||fp->kind==Ft_Kind_MasterH||fp->kind==Ft_Kind_CrezyH||
           fp->kind==Ft_Kind_GKoops||fp->dmg.x1830_percent<35)continue;
        extern float smb_native_weight(Fighter*);
        float risk=fminf(1,(fp->dmg.x1830_percent*200/(100+smb_native_weight(fp))-40)/105.f);
        if(risk<=0)continue;
        if(!started){smb_shot_state();smb_light_pass(1);started=1;}
        int amount=2+(int)(risk*4);
        for(int n=0;n<amount;n++){
            float age=((ticks+19*n+13*fp->player_idx)%56)/56.f;
            float width=(.75f+1.3f*risk)*sinf(age*3.14159f);
            float center=(n&1?-1:1)*(5.8f+1.8f*sinf(6*age+n));
            float y=1+18*age;
            GXBegin(GX_TRIANGLES,GX_VTXFMT0,18);
            for(int a=0;a<6;a++)for(int j=0;j<3;j++){
                float angle=(a+(j==2))*1.04719755f;
                float dx=center+(j?width*cosf(angle):0),dy=y+(j?1.6f*width*sinf(angle):0);
                GXPosition3f32(fp->cur_pos.x+dx*view[0][0]+dy*view[1][0],
                               fp->cur_pos.y+dx*view[0][1]+dy*view[1][1],
                               fp->cur_pos.z+dx*view[0][2]+dy*view[1][2]);
                if(j)GXColor4u8(0,0,0,0);
                else GXColor4u8(255,118-76*risk,25,(65+142*risk)*sinf(age*3.14159f));
            }
            GXEnd();
        }
    }
    if(started){smb_light_pass(0);HSD_StateInvalidate(-1);}
}
/* Give fire projectiles a camera-facing ember even when the native
 * particle generator is culled. Keep normal scene depth and hit position. */
static void smb_fire_embers(void){
    int started=0;
    for(int link=6;link<=8;link++)for(HSD_GObj* obj=HSD_GObjGXLinkHead[link];obj;obj=obj->next_gx){
        if(obj->p_link!=9||!obj->render_cb)continue;
        Item* it=obj->user_data;
        if(!it||!it->xDAA.xDAA_flag.x0.b7)continue;
        int green=it->kind==It_Kind_Luigi_Fire||it->kind==It_Kind_Kirby_LuigiFire;
        /* Mario and his copy already have a native flame core and trail. */
        if(!green)continue;
        if(!started){smb_shot_state();started=1;}
        float* view=HSD_CObjGetViewingMtxPtrDirect(HSD_CObjGetCurrent())[0];
        float* up=HSD_CObjGetViewingMtxPtrDirect(HSD_CObjGetCurrent())[1];
        for(int layer=0;layer<2;layer++){
            smb_light_pass(!layer);
            GXBegin(GX_TRIANGLES,GX_VTXFMT0,60);
            for(int j=0;j<20;j++)for(int v=0;v<3;v++){
                float a=(j+(v==2))*.31415927f;
                float r=v?(layer?3.6f:7.f+.8f*sinf(5*a+ticks*.32f)):0;
                float x=cosf(a)*r,y=sinf(a)*r;
                GXPosition3f32(it->pos.x+x*view[0]+y*up[0],it->pos.y+x*view[1]+y*up[1],it->pos.z+x*view[2]+y*up[2]);
                if(v)GXColor4u8(green?8:255,green?240:60,10,layer?255:0);
                else GXColor4u8(layer?255:green?32:255,layer||green?255:130,layer?176:22,255);
            }
            GXEnd();
        }
        smb_light_pass(0);
    }
    if(started)HSD_StateInvalidate(-1);
}
static void smb_draw_beams(float alpha){
    if(!smb_beam_count)return;
    smb_shot_state();
    // Test against the opaque scene in both passes. Publish the nearest
    // light depth for terrain compositing only after accumulating color.
    for(int depth=0;depth<2;depth++){
        GXSetColorUpdate(depth?GX_DISABLE:GX_ENABLE);
        GXSetAlphaUpdate(depth?GX_DISABLE:GX_ENABLE);
        GXSetZMode(GX_ENABLE,GX_LEQUAL,depth?GX_ENABLE:GX_DISABLE);
        for(unsigned j=0;j<smb_beam_count;j++){
            SmbHandShot s=smb_beams[j].shot;
            int i=smb_beams[j].hand;
            smb_finger_beam(&s,i);
            // Keep both emitters outside the finger skin and the stage surface.
            const float* source=s.from;
            smb_glove_light(source,3.65f*s.size,i);
            smb_glove_light(s.to,3.5f*s.size,i);
            for(int n=0;n<4;n++){
                float t=fmodf((smb_battle.hand_phase[i]+alpha)*.078f+n*.25f+s.id*.13f,1.f);
                float a=n*2.4f+s.id*1.7f+t*.65f;
                float x=cosf(a)*t,z=sinf(a)*t;
                float spark[3]={source[0]+5*x,source[1]-4*t,source[2]+5*z};
                smb_glove_light(spark,1.28f*(1-t)+.28f,i);
                float grit[3]={s.to[0]+7*x,s.to[1]+8*t*(1-t),s.to[2]+7*z};
                smb_glove_light(grit,1.95f*(1-t)+.32f,i);
            }
        }
    }
    GXSetColorUpdate(GX_ENABLE);GXSetAlphaUpdate(GX_ENABLE);
    HSD_StateInvalidate(-1);
}
static void smb_hand_shots(SmbHandRig* rig,const SmbArenaHand* h,const SmbArenaHand* last,float alpha,int i){
    int tunnel=smb_battle.hand_clip[i]==1&&smb_battle.hand_phase[i]<60&&smb_battle.hand_mix[i]>.99f;
    if((!h->shot_count&&!tunnel)||!HSD_CObjGetCurrent()||smb_battle.hand_final||h->hp<=0)return;
    smb_shot_state();
    if(tunnel){
        // Follow the actual cuff, including its vertical travel and subframes.
        if(rig->count==31){
            HSD_JObj* cuff=rig->bone[5],*fist=rig->bone[13];
            HSD_JObjSetupMatrix(cuff);HSD_JObjSetupMatrix(fist);
            for(int n=0;n<4;n++){
                float trail[3];
                for(int k=0;k<3;k++)trail[k]=cuff->mtx[k][3]+(.08f+.28f*n)*(cuff->mtx[k][3]-fist->mtx[k][3]);
                smb_glove_light(trail,10.5f-1.8f*n,0);
            }
        }
    }
    // Native article display changes vertex descriptors, so finish billboards first.
    for(unsigned j=0;j<h->shot_count;j++){
        const SmbHandShot* s=&h->shot[j];
        if(s->kind==SMB_BURST){
            /* Short, expanding fire lobes with a bright central flash.
             * Derive progress from the existing twelve-frame damage effect. */
            float t=fminf(1,fmaxf(0,1-s->size/7.f));
            float flash[]={s->to[0],s->to[1]+3.f,s->to[2]};
            smb_glove_light(flash,s->size*1.1f,2);
            for(int k=0;k<5;k++){
                float a=1.256637f*k+s->id%7,reach=2.3f+t*5;
                float p[]={s->to[0]+reach*cosf(a),s->to[1]+1+t*(4+k%3),s->to[2]+reach*sinf(a)};
                smb_glove_light(p,s->size*(.84f-.065f*k),2);
            }
        }
        if(s->kind==SMB_BULLET){
            float trail[3];
            for(int k=0;k<3;k++)trail[k]=s->to[k]+.06f*(s->from[k]-s->to[k]);
            for(int k=1;k<=4;k++){
                float spark[3];
                for(int a=0;a<3;a++)spark[a]=s->to[a]+k*.22f*(trail[a]-s->to[a]);
                smb_glove_light(spark,2.3f-.39f*k,2);
            }
        }
    }
    for(unsigned j=0;j<h->shot_count;j++){
        SmbHandShot s=h->shot[j];
        if(s.kind==SMB_BURST)continue;
        for(unsigned n=0;n<last->shot_count&&alpha<1;n++){
            const SmbHandShot* p=&last->shot[n];
            if(p->id==s.id&&p->kind==s.kind){
                for(int k=0;k<3;k++)s.to[k]+=(1-alpha)*(p->to[k]-s.to[k]);
                break;
            }
        }
        if((s.kind==SMB_BOMB||s.kind==SMB_BULLET)&&rig->count==31){
            int bomb=s.kind==SMB_BOMB;
            HSD_JObj* obj=smb_hand_article(i,bomb);
            if(bomb||obj){
                unsigned id=s.id%16;
                static const int times[]={70,80,90,105,114,127,157,184,195,201,208,225};
                float age=bomb?smb_battle.hand_phase[i]-times[id%12]:34*(s.size-2.4f);
                float v=bomb?fminf(1,fmaxf(0,age/30.f)):fminf(1,fmaxf(0,s.size-2.4f));
                HSD_JObj* tip=rig->bone[bomb?11+5*(id%4):11];
                HSD_JObjSetupMatrix(tip);
                static struct {unsigned id,tick;float origin[3];} launches[2][16];
                __typeof__(launches[0][0])* launch=&launches[i][id];
                if(launch->id!=s.id||launch->tick>smb_battle.tick||smb_battle.tick-launch->tick>28||!launch->tick){
                    if(bomb)for(int b=11;b<=26;b+=5){
                        HSD_JObj* finger=rig->bone[b];HSD_JObjSetupMatrix(finger);
                        if(finger->mtx[1][3]<tip->mtx[1][3])tip=finger;
                    }
                    if(!bomb){
                        // Match the two lanes to the fingers in world space so
                        // mirrored poses never swap the shots as they leave.
                        HSD_JObj* middle=rig->bone[16];
                        HSD_JObjSetupMatrix(middle);
                        float side=(middle->mtx[0][3]-tip->mtx[0][3])*(s.to[2]-s.from[2])
                                  -(middle->mtx[2][3]-tip->mtx[2][3])*(s.to[0]-s.from[0]);
                        if((side>=0)==(id&1))tip=middle;
                    }
                    launch->id=s.id;launch->tick=smb_battle.tick;
                    for(int k=0;k<3;k++)launch->origin[k]=tip->mtx[k][3]-s.to[k];
                }
                if(!bomb)v=1-(1-v)*(1-v)*(1-v);
                Vec3 p={s.to[0]+launch->origin[0]*(1-v),s.to[1]+launch->origin[1]*(1-v),s.to[2]+launch->origin[2]*(1-v)};
                if(bomb&&!obj){
                    // The article contains loose fragments. Draw a single sealed,
                    // opaque shell in world depth until the burst replaces it.
                    GXBegin(GX_TRIANGLES,GX_VTXFMT0,16*10*6);
                    for(int row=0;row<10;row++)for(int col=0;col<16;col++)for(int j=0;j<6;j++){
                        float a=(col+(j==1||j==2||j==4))*.39269908f;
                        float b=(row-5+(j==2||j>=4))*.31415927f;
                        float y=sinf(b),x=cosf(b)*cosf(a),z=cosf(b)*sinf(a);
                        float dot=fmaxf(0,.8f*y-.36f*x+.48f*z);
                        float spec=dot*dot;spec*=spec;spec*=spec;spec*=spec;
                        int l=10+22*dot+172*spec+14*fmaxf(0,-y);
                        GXPosition3f32(p.x+2.45f*x,p.y+2.45f*y,p.z+2.45f*z);
                        GXColor4u8(l,l+3,l+14,255);
                    }
                    GXEnd();
                    continue;
                }
                Vec3 size=bomb?(Vec3){1,1,1}:(Vec3){.58f,.58f,.58f};
                HSD_JObjSetTranslate(obj,&p);HSD_JObjSetScale(obj,&size);
                HSD_JObjSetRotationY(obj,atan2f(s.to[0]-s.from[0],s.to[2]-s.from[2]));
                HSD_JObjSetMtxDirtySub(obj);
                for(int pass=0;pass<3;pass++)HSD_JObjDispAll(obj,NULL,HSD_GObj_80390EB8(pass),0);
                continue;
            }
        }
        if(s.kind==SMB_BEAM&&rig->count==31){
            s.size*=1+.14f*sinf(.55f*smb_battle.hand_phase[i]+s.id);
            HSD_JObj* tip=rig->bone[11+5*(s.id%4)];
            HSD_JObjSetupMatrix(tip);
            HSD_JObj* distal=rig->bone[10+5*(s.id%4)];
            HSD_JObjSetupMatrix(distal);
            for(int k=0;k<3;k++)s.from[k]=tip->mtx[k][3]+.14f*(tip->mtx[k][3]-distal->mtx[k][3]);
            if(smb_beam_count<sizeof smb_beams/sizeof *smb_beams)
                smb_beams[smb_beam_count++]=(SmbBeamDraw){s,i};
        }
        if(s.kind==SMB_BEAM)continue;
        float r=s.size;
        GXBegin(GX_TRIANGLES,GX_VTXFMT0,8*4*6);
        for(int lat=0;lat<4;lat++)for(int lon=0;lon<8;lon++)for(int v=0;v<6;v++){
            float a=(lon+(v==1||v==2||v==4))*.78539816f;
            float b=(lat-2+(v==2||v>=4))*.78539816f;
            float y=sinf(b),x=cosf(b)*cosf(a),z=cosf(b)*sinf(a);
            GXPosition3f32(s.to[0]+r*x,s.to[1]+r*y,s.to[2]+r*z);
            int l=(int)(66+50*y-22*x);
            if(s.kind==SMB_BOMB&&lat<3){GXColor4u8(l/2,l/3,l,255);}
            else{GXColor4u8(255,90+l,l/2,255);}
        }
        GXEnd();
    }
    HSD_StateInvalidate(-1);
}
// HSD stores XYZ Euler angles even though the field is called Quaternion.
// Interpolate the orientation itself. Independent angle wraps at the vertical
// pose can otherwise send the wrist through a complete roll.
typedef struct {float x,y,z,w;} SmbHandRotation;
static SmbHandRotation smb_hand_rotation(Quaternion q){
    float x=sinf(q.x*.5f),y=sinf(q.y*.5f),z=sinf(q.z*.5f);
    float a=cosf(q.x*.5f),b=cosf(q.y*.5f),c=cosf(q.z*.5f);
    return (SmbHandRotation){x*b*c-a*y*z,a*y*c+x*b*z,a*b*z-x*y*c,a*b*c+x*y*z};
}
static Quaternion smb_hand_turn(Quaternion from,Quaternion to,float t,float limit){
    SmbHandRotation a=smb_hand_rotation(from),b=smb_hand_rotation(to);
    float dot=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;
    float angle=acosf(fminf(1,fabsf(dot)));
    if(angle<.0001f)return to;
    t=fminf(t,limit/(2*angle));
    if(t>=1)return to;
    float inv=1/sinf(angle);
    float l=sinf((1-t)*angle)*inv,r=copysignf(sinf(t*angle)*inv,dot);
    float x=l*a.x+r*b.x,y=l*a.y+r*b.y,z=l*a.z+r*b.z,w=l*a.w+r*b.w;
    float sy=2*(w*y-z*x);
    if(fabsf(sy)>.999999f){
        to.x=2*atan2f(x,w);to.y=copysignf(1.57079633f,sy);to.z=0;
    }else{
        to.x=atan2f(2*(w*x+y*z),1-2*(x*x+y*y));
        to.y=asinf(sy);
        to.z=atan2f(2*(w*z+x*y),1-2*(y*y+z*z));
    }
    return to;
}
/* Advance once per displayed time, not once per split-screen viewport.
 * The end pose goes straight to idle, never through a neutral bind pose. */
static void smb_blend_hand(int i,SmbHandRig* rig,float alpha,unsigned clip){
    static struct {unsigned clip,tick;float start,span,time,progress;Quaternion last[31];} poses[2];
    __typeof__(poses[0])* state=&poses[i];
    float now=smb_battle.tick+alpha,dt=now-state->time;
    int reset=!state->tick||dt<0||smb_battle.tick-state->tick>2||!clip;
    if(reset)state->span=0;
    else if(state->clip!=clip){
        state->start=now;state->progress=0;
        state->span=clip==16||state->clip==16?9.f:3.f;
    }
    float t=state->span?fminf(1,(now-state->start)/state->span):1;
    t=t*t*(3-2*t);
    float step=t>=1?1:(t-state->progress)/fmaxf(.00001f,1-state->progress);
    for(int k=4;k<rig->count;k++){
        Quaternion q=rig->bone[k]->rotate;
        // Limit only the wrist during anticipation, recovery and the
        // airplane's non-damaging return. Preserve active spins and slams.
        int settling=k<=6&&(clip==16||clip==31||(clip==1&&smb_battle.hand_phase[i]>=60)||smb_battle.hand_mix[i]<.999f);
        if(!reset&&(step<1||settling||dt==0)){
            q=dt==0?state->last[k]:smb_hand_turn(state->last[k],q,step,settling?.40f*dt:3.15f);
            HSD_JObjSetRotation(rig->bone[k],&q);
        }
        state->last[k]=q;
    }
    state->time=now;state->progress=t;state->clip=clip;state->tick=smb_battle.tick;
}
static void smb_draw_arena_hands(float alpha){
    static HSD_JObj* model[2];
    static SmbHandRig rig[2];
    for(int i=0;i<2;i++){
        SmbArenaHand pose=smb_battle.hands[i],*h=&pose;
        float roll=smb_battle.hand_roll[i],flex=smb_battle.hand_flex[i];
        const SmbArenaHand* last=&smb_last_battle.hands[i];
        if(alpha<1&&smb_last_battle.tick+1==smb_battle.tick&&(last->hp>0||smb_last_battle.hand_death[i])){
            float t=1-fmaxf(0,alpha);
            for(int k=0;k<3;k++)h->pos[k]+=t*(last->pos[k]-h->pos[k]);
            h->yaw+=t*remainderf(last->yaw-h->yaw,6.2831853f);
            h->tilt+=t*(last->tilt-h->tilt);
            h->curl+=t*(last->curl-h->curl);
            h->plant+=t*(last->plant-h->plant);
            h->floor+=t*(last->floor-h->floor);
            roll+=t*(smb_last_battle.hand_roll[i]-roll);
            flex+=t*(smb_last_battle.hand_flex[i]-flex);
        }
        if(i&&smb_battle.hand_entry[0]&&!smb_battle.hand_entry[1]&&!smb_battle.hand_final&&h->hp>0)continue;
        if(h->hp<=0&&(!smb_battle.hand_death[i]||smb_battle.hand_death[i]>=90))continue;
        if(!model[i]){
            HSD_Archive* archive=lbArchive_LoadArchive(i?"PlChNr.dat":"PlMhNr.dat");
            HSD_Joint* joint=archive?HSD_ArchiveGetPublicAddress(archive,i?"PlyCrazyhand_Share_joint":"PlyMasterhand_Share_joint"):NULL;
            if(!joint)continue;
            model[i]=HSD_JObjLoadJoint(joint);
            if(!model[i])continue;
            smb_hand_bind(&rig[i],model[i]);
            smb_entry_load(i,joint);
        }
        HSD_JObj* root=model[i];
        /* Transform the wrist relative to a fixed origin. No previous
         * frame or camera can feed its translation back into this pose. */
        unsigned entry=smb_battle.hand_entry[i];
        float size=.69f;
        if(entry){
            float reveal=fminf(1,(entry-1+alpha)/24.f);
            size*=.01f+.99f*reveal*reveal*(3-2*reveal);
        }
        for(int k=4;k<rig[i].count;k++)
            HSD_JObjSetRotation(rig[i].bone[k],&rig[i].bind[k]);
        Vec3 pos={0,0,0},scale={size,size,size};
        HSD_JObjSetTranslate(root,&pos);HSD_JObjSetScale(root,&scale);
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_CARD")){
            h->tilt=0;roll=0;h->curl=.26f;flex=0;
            h->yaw=(i?1:-1)*(.38f+.004f*(smb_battle.tick-260));
            if(getenv("SMB_R_ACTION_CARD")){
                float side=i?-1:1;
                h->pos[0]=side*(smb_battle.hands[1].hp>0?30:17);
                h->pos[1]=smb_battle.hand_floor+48+4*i;
                h->pos[2]=-17+5*i;
                h->yaw=-side*(.52f+.009f*(smb_battle.tick-350.f));
            }
        }
        HSD_JObjSetRotationY(root,h->yaw);HSD_JObjSetRotationX(root,h->tilt);
        HSD_JObjSetRotationZ(root,roll);
        smb_hand_pose(&rig[i],h->curl,flex);
        if(entry&&hand_trees[i][0]){
            float u=fminf(1,2.f*(entry-1+alpha)/fmaxf(1,hand_trees[i][0]->frames-1));
            smb_hand_clip(i,&rig[i],0,u,fminf(1,7*(1-u)));
        }else if(smb_battle.hand_death[i]&&h->hp<=0){
            float t=2.f*(smb_battle.hand_death[i]-1+alpha);
            float first=hand_trees[i][46]?hand_trees[i][46]->frames:10;
            if(t<first)smb_hand_clip(i,&rig[i],46,t,1);
            else if(hand_trees[i][47])smb_hand_clip(i,&rig[i],47,fmodf(t-first,hand_trees[i][47]->frames),1);
        }else if(smb_battle.hand_clip[i]){
            unsigned clip=smb_battle.hand_clip[i];
            float phase=smb_battle.hand_phase[i];
            if(clip==smb_last_battle.hand_clip[i]&&smb_last_battle.tick+1==smb_battle.tick){
                phase+=(1-alpha)*(smb_last_battle.hand_phase[i]-phase);
            }
            smb_hand_clip(i,&rig[i],clip,phase,1);
        }
        smb_blend_hand(i,&rig[i],alpha,entry?0:smb_battle.hand_death[i]?46:smb_battle.hand_clip[i]);
        /* Lock the palm to the simulation origin as the wrist turns. */
        if(rig[i].count>=30){
            HSD_JObj* wrist=rig[i].bone[6],*knuckle=rig[i].bone[13];
            HSD_JObjSetMtxDirtySub(root);
            HSD_JObjSetupMatrix(root);HSD_JObjSetupMatrix(wrist);HSD_JObjSetupMatrix(knuckle);
            float offset[3];
            for(int k=0;k<3;k++)offset[k]=h->pos[k]-(.28f*wrist->mtx[k][3]+.72f*knuckle->mtx[k][3]);
            pos.x=offset[0];pos.y=offset[1];pos.z=offset[2];
            /* The original collision plane is flat. In the arena, measure
             * the lowest animated joint over the local deck on every pose.
             * Settle the knuckles on impact, without shifting the aim in XZ. */
            if(!entry&&!smb_battle.hand_final&&h->hp>0){
                float bottom=1e6f;
                for(int k=5;k<rig[i].count;k++){
                    HSD_JObj* bone=rig[i].bone[k];
                    HSD_JObjSetupMatrix(bone);
                    float skin=k==5?5.f:k==6?4.f:1.65f;
                    bottom=fminf(bottom,pos.y+bone->mtx[1][3]-skin);
                }
                unsigned motion=smb_battle.hand_clip[i];
                if(h->plant>0&&(motion==4||motion==28||motion==10)){
                    // The cuff and attachment joints can extend below the palm.
                    // Settle the pad itself on the deck for open-hand impacts.
                    float pad=pos.y+.35f*wrist->mtx[1][3]+.65f*knuckle->mtx[1][3]-4.2f;
                    bottom+=h->plant*(pad-bottom);
                }
                float correction=h->floor-bottom;
                pos.y+=fmaxf(0,correction)+fminf(0,correction)*h->plant;
            }
        }else memcpy(&pos,h->pos,12);
        if(smb_battle.hand_death[i]&&h->hp<=0&&!smb_battle.hand_final){
            // Shake the mesh only. The orbit and burst follow a smooth ascent.
            float age=smb_battle.hand_death[i]-1+alpha;
            float a=fminf(1,age/7.f)*fminf(1,fmaxf(0,(90-age)/5.f));
            float phase=age*1.48f+i*2.15f;
            pos.x+=a*.68f*sinf(phase);
            pos.z+=a*.53f*cosf(phase*1.13f);
            pos.y+=a*.28f*sinf(phase*1.36f);
        }
        HSD_JObjSetTranslate(root,&pos);
        HSD_JObjSetMtxDirtySub(root);
        for(int pass=0;pass<3;pass++)HSD_JObjDispAll(root,NULL,HSD_GObj_80390EB8(pass),0);
        if(rig[i].count==31){
            for(int j=0;j<4;j++){
                HSD_JObj* tip=rig[i].bone[11+5*j];
                HSD_JObjSetupMatrix(tip);
                for(int k=0;k<3;k++)smb_digit[i][j][k]=tip->mtx[k][3];
            }
            for(int k=0;k<3;k++){
                float center=.25f*(smb_digit[i][0][k]+smb_digit[i][1][k]+smb_digit[i][2][k]+smb_digit[i][3][k]);
                smb_grip_offset[i][k]=fminf(9,fmaxf(-9,.55f*(center-h->pos[k])));
            }
            smb_digit_tick[i]=smb_battle.tick;
        }
        smb_hand_lining(&rig[i],i);
        smb_hand_shots(&rig[i],h,last,alpha,i);
    }
}
static int smb_visible_fighter(const SmbRender* r,Fighter* fp){
    if(!smb_battle.active)return 1;
    const float* m=r->view;
    Vec3 p=fp->cur_pos;p.y+=10;
    float depth=-(m[8]*p.x+m[9]*p.y+m[10]*p.z+m[11]);
    float radius=52.f;
    if(depth < -radius)return 0;
    float x=m[0]*p.x+m[1]*p.y+m[2]*p.z+m[3];
    float y=m[4]*p.x+m[5]*p.y+m[6]*p.z+m[7];
    return fabsf(x)<=radius+(depth+radius)/fabsf(r->projection[0])&&
           fabsf(y)<=radius+(depth+radius)/fabsf(r->projection[5]);
}
int smb_embed_render(const SmbRender* request,float* color,float* depth,unsigned char* transmission) {
    if(!ready||!request||!color||!depth)return -1;
    smb_native_powerups();
    extern void smb_gpu_target_bank(unsigned);smb_gpu_target_bank((request->flags&2)?1:0);
    if(smb_gpu_begin(request->width,request->height))return -2;
    smb_native_rendering=1;
    smb_native_mirror_scene=(request->flags&SMB_RENDER_CASTLE_MIRROR)!=0;
    if(request->flags&2) {
        HSD_StartRender(HSD_RP_SCREEN);
        if(request->flags&SMB_RENDER_MELEE_PAUSE)smb_render_pause_hud(request);
        else {
            smb_native_pause_overlay(0);
            smb_render_hud(request);
        }
        int result=smb_gpu_end(color,depth,transmission);smb_native_rendering=0;smb_native_mirror_scene=0;return result;
    }
    static HSD_CObj* camera;
    if(!camera)camera=HSD_CObjAlloc();
    camera->flags|=2; /* Explicit host viewing matrix. */
    camera->projection_type=PROJ_PERSPECTIVE;camera->near=10;camera->far=2000;
    camera->projection_param.perspective.fov=45;camera->projection_param.perspective.aspect=(float)request->width/request->height;
    HSD_CObjSetViewportfx4(camera,0,640,0,480);
    camera->scissor=(Scissor){0,640,0,480};
    memcpy(camera->view_mtx,request->view,sizeof camera->view_mtx);
    camera->flags|=0x80000000u;
    HSD_StartRender(HSD_RP_SCREEN);HSD_CObjSetCurrent(camera);
    GXSetViewport(0,0,640,480,0,1);GXSetScissor(0,0,640,480);
    Mtx44 projection;memcpy(projection,request->projection,sizeof projection);
    GXSetProjection(projection,GX_PERSPECTIVE);smb_native_refraction_set(request->projection);
    HSD_StateInvalidate(-1);HSD_StateInitTev();
    GXSetPixelFmt(GX_PF_RGBA6_Z24,GX_ZC_LINEAR);
    GXSetColorUpdate(GX_ENABLE);GXSetAlphaUpdate(GX_ENABLE);
    static HSD_LObj* ambient;static HSD_LObj* sun;
    if(!ambient) {
        ambient=HSD_LObjAlloc();sun=HSD_LObjAlloc();ambient->next=sun;
        HSD_LObjSetFlags(ambient,LOBJ_AMBIENT|LOBJ_DIFFUSE);HSD_LObjSetColor(ambient,(GXColor){220,220,220,255});
        HSD_LObjSetFlags(sun,LOBJ_INFINITE|LOBJ_DIFFUSE|LOBJ_SPECULAR);
        HSD_LObjSetColor(sun,(GXColor){230,230,230,255});
        Vec3 position={500,1000,500},interest={0,0,0};
        HSD_LObjSetPosition(sun,&position);HSD_LObjSetInterest(sun,&interest);
    }
    /* Despite its name, SetCurrentAll registers only the supplied light.
     * Linking sun through ambient->next does not enable diffuse lighting. */
    HSD_LObjSetCurrentAll(ambient);
    if(!getenv("SMB_LIGHTING_LEGACY"))HSD_LObjAddCurrent(sun);
    HSD_LObjSetupInit(camera);
    static int logged_lights;if(!logged_lights++)fprintf(stderr,"SMB LIGHTS diffuse_mask=%x specular_mask=%x directional=%d\n",HSD_LObjGetLightMaskDiffuse(),HSD_LObjGetLightMaskSpecular(),HSD_LObjGetNbActive());
    HSD_GObj* fighter=smb_native_celebrant(0);
    HSD_GObj* partner=fighter?smb_native_celebrant(1):smb_partner();
    if(!fighter)fighter=Player_GetEntity(0);
    struct {Fighter* fp;HSD_JObj* root;Vec3 position,translation,scale;} render_roots[2]={0};
    for(unsigned i=0;i<2;i++){
        HSD_GObj* object=i?partner:fighter;if(!object)continue;
        Fighter* fp=object->user_data;HSD_JObj* root=object->hsd_obj;
        render_roots[i].fp=fp;render_roots[i].root=root;render_roots[i].position=fp->cur_pos;render_roots[i].translation=root->translate;render_roots[i].scale=root->scale;
        int crush=smb_native_crush_pose();
        if(crush){
            Vec3 scale=root->scale;
            if(crush==22)scale.y*=.38f;
            else {scale.x*=.56f;scale.z*=.56f;}
            HSD_JObjSetScale(root,&scale);
        }
    }
    /* The host proxy follows a survivor when P1 goes down. Keep the
     * eliminated fighter and partner in their own simulation coordinates. */
    if(fighter&&!smb_native_celebrant(0)&&!(smb_battle.active&&!(smb_battle.alive&1))) {
        Fighter* fp=fighter->user_data;
        Vec3 delta={request->position[0]-fp->cur_pos.x,request->position[1]-fp->cur_pos.y,request->position[2]-fp->cur_pos.z};
        fp->cur_pos=(Vec3){request->position[0],request->position[1],request->position[2]};
        HSD_JObjSetTranslate(fighter->hsd_obj,&fp->cur_pos);
        if(partner){Fighter* p=partner->user_data;p->cur_pos.x+=delta.x;p->cur_pos.y+=delta.y;p->cur_pos.z+=delta.z;HSD_JObjSetTranslate(partner->hsd_obj,&p->cur_pos);}
    }
    for(unsigned i=0;i<2;i++) {
        Fighter* fp=render_roots[i].fp;
        if(!fp||fp->kind!=38||fp->ground_or_air!=GA_Ground||
           (fp->motion_id!=ftCo_MS_TurnRun&&fp->motion_id!=ftCo_MS_Turn))continue;
        int left_index=ftParts_GetBoneIndex(fp,FtPart_LFootJ);
        int right_index=ftParts_GetBoneIndex(fp,FtPart_RFootJ);
        if(left_index==FTPART_INVALID||right_index==FTPART_INVALID)continue;
        HSD_JObj* left=fp->parts[left_index].joint;
        HSD_JObj* right=fp->parts[right_index].joint;
        if(!left||!right)continue;
        Vec3 a,b;
        lb_8000B1CC(left,NULL,&a);lb_8000B1CC(right,NULL,&b);
        HSD_JObj* root=render_roots[i].root;
        Vec3 translation=root->translate;
        /* Grounded turn clips lift both shoes during the pivot. Keep the
         * lower shoe close to the floor without changing collision or timing. */
        float height=fminf(a.y,b.y)-translation.y;
        float correction=fminf(5.f,fmaxf(0.f,height-1.6f))*.8f;
        translation.y-=correction;
        HSD_JObjSetTranslate(root,&translation);
        if(getenv("SMB_SMOKE")&&getenv("SMB_DEDEDE_TURN_TRACE"))
            fprintf(stderr,"SMB DEDEDE TURN motion=%d shoe=%.3f correction=%.3f\n",fp->motion_id,height,correction);
    }
    HSD_GObj* previous=HSD_GObj_804D7814;
    HSD_GObj* fighters[GM_MAX_PLAYERS*2]={fighter,partner};unsigned fighter_count=2;
    for(unsigned seat=1;seat<GM_MAX_PLAYERS;seat++)for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* npc=Player_GetEntityAtIndex(seat,sub);
        if(!(request->flags&4)&&npc&&!((Fighter*)npc->user_data)->is_sleeping&&smb_visible_fighter(request,npc->user_data))fighters[fighter_count++]=npc;
    }
    if(smb_battle.active&&(request->flags&SMB_RENDER_INTRO_SEAT)){
        unsigned seat=(request->flags>>9)&3;
        fighter_count=0;
        for(int sub=0;sub<2;sub++){
            HSD_GObj* actor=Player_GetEntityAtIndex(seat,sub);
            if(actor)fighters[fighter_count++]=actor;
        }
    }
    if(smb_battle.results&&smb_native_celebrant(0)){
        fighter_count=0;
        for(int i=0;i<16;i++){
            HSD_GObj* actor=smb_native_celebrant(i);
            if(actor)fighters[fighter_count++]=actor;
        }
    }
    if(smb_battle.hand_final)fighter_count=0;
    extern unsigned smb_arena_hidden;
    if(smb_battle.active&&smb_arena_hidden&&!smb_battle.results){
        unsigned visible=0;
        for(unsigned j=0;j<fighter_count;j++)if(fighters[j]){
            Fighter* fp=fighters[j]->user_data;
            if(fp->player_idx<8&&(smb_arena_hidden&(1u<<fp->player_idx))&&!fp->is_sub_fighter)continue;
            fighters[visible++]=fighters[j];
        }
        for(unsigned j=visible;j<fighter_count;j++)fighters[j]=NULL;
        fighter_count=visible;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_CLOTH_TRACE")){
        static unsigned long long seen;
        for(unsigned i=0;i<fighter_count;i++)if(fighters[i]){
            Fighter* f=fighters[i]->user_data;
            if((unsigned)f->kind>=64||seen&(1ull<<f->kind))continue;
            seen|=1ull<<f->kind;
            fprintf(stderr,"SMB CLOTH MODEL kind=%d sets=%d\n",f->kind,f->dynamics_num);
        }
    }
    float posed_yaw[GM_MAX_PLAYERS*2]={0};
    for(unsigned i=0;i<2;i++)if(fighters[i]&&(request->flags&1)) {
        Fighter* fp=fighters[i]->user_data;HSD_JObj* root=fp->parts[0].joint;
        posed_yaw[i]=HSD_JObjGetRotationY(root);
        ftPartSetRotY_Raw(fp,0,request->yaw);
        extern void smb_native_render_scripted_tails(Fighter*);
        smb_native_render_scripted_tails(fp);
        extern void smb_native_render_vine_clearance(Fighter*,float);
        smb_native_render_vine_clearance(fp,request->yaw);
    }
    /* Melee's camera normally runs a separate outline/material pass before
     * its normal fighter pass. Game & Watch's authored visibility group lives
     * there; replacing the camera must retain that pass without changing view. */
    HSD_JObj* flat_models[GM_MAX_PLAYERS*2]={0};float flat_yaws[GM_MAX_PLAYERS*2]={0};
    for(unsigned seat=0;seat<fighter_count;seat++)if(fighters[seat]&&((Fighter*)fighters[seat]->user_data)->kind==24) {
        Fighter* fp=fighters[seat]->user_data;HSD_JObj* model=fp->parts[0].joint;
        if(model&&(HSD_JObjGetFlags(model)&JOBJ_USE_QUATERNION))model=fp->parts[0].x4_jobj2;
        if(model) {
            flat_models[seat]=model;flat_yaws[seat]=HSD_JObjGetRotationY(model);
            float lx=1,lz=0;m3d_GetLane(fp,&lx,&lz);
            float side=fp->facing_dir*(lx*request->view[0]+lz*request->view[2]);
            float yaw=atan2f(-request->view[10],request->view[8])+(side<-.05f?3.14159265f:0);
            HSD_JObjSetRotationY(model,yaw);
            if((fp->motion_id==ftGw_MS_SpecialN||fp->motion_id==ftGw_MS_SpecialAirN)&&fabsf(side)>.04f) {
                HSD_JObj* thumb=fp->parts[ftParts_GetBoneIndex(fp,FtPart_LThumbNb)].joint;
                if(thumb){
                    Vec3 pan,offset={2.5f,6.5f,0};
                    lb_8000B1CC(thumb,&offset,&pan);
                    float projected=(pan.x-fp->cur_pos.x)*request->view[0]+(pan.z-fp->cur_pos.z)*request->view[2];
                    if(projected*side<0){
                        yaw+=3.14159265f;HSD_JObjSetRotationY(model,yaw);
                    }
                }
            }
            static uint64_t logged;if(!(logged&(UINT64_C(1)<<seat))){logged|=UINT64_C(1)<<seat;fprintf(stderr,"SMB FLAT FIGHTER seat=%u original_yaw=%.4f render_yaw=%.4f view_right=%.4f,%.4f view_back=%.4f,%.4f\n",seat,flat_yaws[seat],yaw,request->view[0],request->view[2],request->view[8],request->view[10]);}
        }
    }
    /* Retail refreshes these visibility caches around its shadow render.
     * We use SM64 shadows, so invalidate the groups here before native drawing
     * reapplies the current model selections (shell, ball, body, equipment). */
    if(!getenv("SMB_MODEL_CACHE_LEGACY"))for(unsigned i=0;i<fighter_count;i++)if(fighters[i]) {
        Fighter* fp=fighters[i]->user_data;
        ftParts_800750C8(fp,0,0);ftParts_800750C8(fp,1,0);
        ftParts_800750C8(fp,2,0);ftParts_800750C8(fp,4,0);
    }
    unsigned tail_mask=0;
    if(smb_battle.active&&!smb_battle.results)for(unsigned i=0;i<fighter_count&&i<16;i++)if(fighters[i]){
        Fighter* fp=fighters[i]->user_data;
        if(fp->player_idx<8&&smb_battle.pad[fp->player_idx].magic==0x5441494cu&&
           fp->is_sub_fighter==(smb_battle.pad[fp->player_idx].y==1.f)){
            if(getenv("SMB_SMOKE")&&getenv("SMB_R_THROW_TEST"))fprintf(stderr,"TAIL POSE kind=%d\n",fp->kind);
            tail_mask|=1u<<i;smb_tail_render_pose(fp,1);
        }
    }
    for(unsigned i=0;i<fighter_count;i++)smb_native_cap_render(fighters[i],1);
    if(request->flags&8)for(unsigned i=0;i<fighter_count;i++)
        smb_pose_apply(fighters[i],request->yaw,i==0&&(request->flags&SMB_RENDER_PLATFORM_ROOT));
    int native_pass=Camera_80031060();
    for(int i=0;i<fighter_count;i++)if(fighters[i]&&((Fighter*)fighters[i]->user_data)->x5AC.xC[4]) {
        Camera_80031074(1);
        for(int pass=0;pass<3;pass++)smb_draw_fighter_pass(fighters[i],pass);
    }
    Camera_80031074(native_pass);
    for(int pass=0;pass<3;pass++)for(int i=0;i<fighter_count;i++)if(fighters[i]) {
        smb_draw_fighter_pass(fighters[i],pass);
    }
    smb_beam_count=0;
    if(smb_battle.active)smb_draw_arena_hands((request->flags&8)?request->yaw:1.f);
    if(smb_battle.active&&smb_battle.platforms){
        extern void smb_royale_platform_draw(unsigned,int);
        for(int pass=0;pass<3;pass++)for(unsigned i=0;i<fighter_count;i++)if(fighters[i]){
            Fighter* fp=fighters[i]->user_data;
            if(!fp->is_sub_fighter)smb_royale_platform_draw(fp->player_idx,pass);
        }
    }
    /* Cloaks can disable depth writes. Publish their geometry's coverage
     * so SM64 can occlude them against real terrain. */
    smb_effect_depth_pass(1);
    for(int pass=0;pass<3;pass++)for(unsigned i=0;i<fighter_count;i++)
        if(smb_native_cap_translucent(fighters[i]))smb_draw_fighter_pass(fighters[i],pass);
    smb_effect_depth_pass(0);
    for(unsigned i=0;i<16;i++)if(tail_mask&(1u<<i))smb_tail_render_pose(fighters[i]->user_data,0);
    for(unsigned i=0;i<fighter_count;i++)smb_native_cap_render(fighters[i],0);
    extern void smb_native_model_probe(HSD_GObj*);
    if(getenv("SMB_MODEL_TRACE"))for(unsigned i=0;i<fighter_count;i++)smb_native_model_probe(fighters[i]);
    for(unsigned seat=0;seat<fighter_count;seat++)if(flat_models[seat])HSD_JObjSetRotationY(flat_models[seat],flat_yaws[seat]);
    for(unsigned i=0;i<2;i++)if(fighters[i]&&(request->flags&1))ftPartSetRotY_Raw(fighters[i]->user_data,0,posed_yaw[i]);
    static int had_platform;
    int has_platform=fighter&&((Fighter*)fighter->user_data)->x20A0_accessory&&(((Fighter*)fighter->user_data)->motion_id==12||((Fighter*)fighter->user_data)->motion_id==13);
    if(has_platform!=had_platform){had_platform=has_platform;fprintf(stderr,"SMB RESPAWN RENDER platform=%d\n",has_platform);}
    static int previous_count=-1;int visible_count=(fighter!=NULL)+(partner!=NULL)+fighter_count-2;
    if(previous_count!=visible_count){previous_count=visible_count;fprintf(stderr,"SMB NATIVE FIGHTERS count=%d primary=%d partner=%d\n",visible_count,fighter?((Fighter*)fighter->user_data)->kind:-1,partner?((Fighter*)partner->user_data)->kind:-1);}
    static unsigned previous_items=UINT32_MAX;unsigned items_drawn=0;
    for(HSD_GObj* object=HSD_GObjPLinkHead[9];object;object=object->next)if(object->render_cb)items_drawn++;
    if(items_drawn!=previous_items){previous_items=items_drawn;fprintf(stderr,"SMB ITEM RENDER count=%u\n",items_drawn);}
    int interpolate_effects=(request->flags&8)&&!(request->flags&4);
    if(interpolate_effects)smb_effect_apply(request->yaw);
    /* Lay down the reflected scene before drawing foreground smoke and shields. */
    if(smb_native_mirror_scene&&fighter)
        smb_draw_castle_reflection(camera,fighter,partner,native_pass);
    int podium=smb_battle.results&&smb_native_celebrant(0)&&!smb_battle.hand_final;
    /* Door poses advance outside the item simulation. Move only equipped
     * roots for this draw and restore them before advancing gameplay. */
    if(request->flags&SMB_RENDER_DOOR){
        for(int i=0;i<2;i++){
            Fighter* fp=render_roots[i].fp;if(!fp)continue;
            Vec3 origin=render_roots[i].position;
            float angle=request->yaw-posed_yaw[i],c=cosf(angle),s=sinf(angle);
            for(int link=6;link<=8;link++)for(HSD_GObj* o=HSD_GObjGXLinkHead[link];o;o=o->next_gx){
                if(o->p_link!=9||!o->render_cb||!o->hsd_obj||!smb_attached(fp,o))continue;
                HSD_JObj* root=o->hsd_obj;
                Vec3 old=root->translate;
                float x=old.x-origin.x,z=old.z-origin.z;
                Vec3 pos={fp->cur_pos.x+c*x+s*z,fp->cur_pos.y+old.y-origin.y,fp->cur_pos.z+c*z-s*x};
                HSD_JObjSetTranslate(root,&pos);
                for(int pass=0;pass<3;pass++)smb_render_world_article(o,pass,native_pass);
                HSD_JObjSetTranslate(root,&old);
            }
        }
    }
    if(podium)smb_result_articles(0,native_pass);
    else if(!smb_battle.hand_final&&!(request->flags&4))smb_draw_world_articles(0,native_pass);
    if(!(request->flags&4))smb_draw_danger(fighters,fighter_count);
    if(!podium&&!(request->flags&4))smb_fire_embers();
    smb_draw_beams((request->flags&8)?request->yaw:1.f);
    /* Transparent GX particles often disable depth writes. Retain their
     * colour pass, then record coverage depth without changing that colour.
     * Otherwise GL receives the untouched background depth and hides them
     * behind SM64 terrain. Skip pass 0: it advances native particle bookkeeping. */
    smb_effect_depth_pass(1);
    if(podium)smb_result_articles(1,native_pass);
    else if(!smb_battle.hand_final&&!(request->flags&4)&&!getenv("SMB_EFFECT_DEPTH_OFF"))smb_draw_world_articles(1,native_pass);
    if(interpolate_effects)smb_effect_finish();
    for(int pass=1;pass<3;pass++)for(int i=0;i<fighter_count;i++)if(fighters[i]) {
        Fighter* p=fighters[i]->user_data;
        if(p->x20A0_accessory){HSD_GObj_804D7814=fighters[i];HSD_JObjDispAll(p->x20A0_accessory,NULL,HSD_GObj_80390EB8(pass),0);}
    }
    smb_effect_depth_pass(0);
    if(!smb_battle.hand_final&&!(request->flags&4))smb_native_ground_markers();
    HSD_CObjEndCurrent();HSD_GObj_804D7814=previous;
    if(getenv("SMB_RENDER_DIAGNOSTIC"))smb_draw_composite_probe();
    int status=smb_gpu_end(color,depth,transmission);smb_native_rendering=0;smb_native_mirror_scene=0;
    smb_pose_finish();
    /* A render request may interpolate a hosted shell/carry position. It
     * must never rewind gameplay coordinates or accumulate a partner offset. */
    for(unsigned i=0;i<2;i++)if(render_roots[i].fp){
        render_roots[i].fp->cur_pos=render_roots[i].position;
        HSD_JObjSetTranslate(render_roots[i].root,&render_roots[i].translation);HSD_JObjSetScale(render_roots[i].root,&render_roots[i].scale);
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_ROOT_TRACE"))fprintf(stderr,"SMB RENDER ROOT restored=1 flags=%u x=%.4f y=%.4f z=%.4f\n",request->flags,request->position[0],request->position[1],request->position[2]);
    static unsigned frames;
    if(getenv("SMB_RENDER_DIAGNOSTIC")&&frames==90)smb_check_composite_probe(request,color,transmission);
    if(getenv("SMB_EFFECT_PROBE")&&frames%15==0&&fighter) {
        Fighter* fp=fighter->user_data;float point[4]={fp->cur_pos.x+20,fp->cur_pos.y+10,fp->cur_pos.z,1},eye[4]={0,0,0,1},clip[4]={0};
        for(int r=0;r<3;r++)for(int c=0;c<4;c++)eye[r]+=request->view[r*4+c]*point[c];
        for(int r=0;r<4;r++)for(int c=0;c<4;c++)clip[r]+=request->projection[r*4+c]*eye[c];
        int x=(clip[0]/clip[3]*.5f+.5f)*request->width,y=(.5f-clip[1]/clip[3]*.5f)*request->height;
        unsigned visible=0,without_depth=0;
        for(int v=y-35;v<=y+35;v++)for(int u=x-35;u<=x+35;u++)if(u>=0&&v>=0&&u<(int)request->width&&v<(int)request->height) {
            unsigned i=v*request->width+u;
            if(color[i*4+3]&&(color[i*4]||color[i*4+1]||color[i*4+2])) {
                if(depth[i]>0.000001f&&depth[i]<.99999f)visible++;else without_depth++;
            }
        }
        fprintf(stderr,"SMB EFFECT DEPTH frame=%u visible=%u background_depth=%u x=%d y=%d\n",frames,visible,without_depth,x,y);
    }
    if(frames++%90==0||(items_drawn&&frames%15==0))fprintf(stderr,"SMB NATIVE RENDER frame=%u draws=%u status=%d items=%u\n",frames,aurora_get_stats()->drawCallCount,status,items_drawn);
    return status;
}

extern int smb_native_world(const SmbSurface*,unsigned,unsigned);
/* Optional lossless transfer API. RGB remains signed RGBA16F; destination
 * transmittance carries coverage. The original float API stays unchanged. */
extern void smb_gpu_half_output(int);
extern int smb_gpu_mapped_frame(SmbMappedFrame*);
extern void smb_gpu_release_mapped(void);
int smb_embed_render_mapped(const SmbRender* request,SmbMappedFrame* frame) {
    if(!frame||frame->size!=sizeof(*frame)||getenv("SMB_RENDER_DIAGNOSTIC")||getenv("SMB_EFFECT_PROBE"))return -1;
    float unused_color=0,unused_depth=0;unsigned char unused_transmission=0;
    smb_gpu_half_output(2);
    int result=smb_embed_render(request,&unused_color,&unused_depth,&unused_transmission);
    smb_gpu_half_output(0);
    if(!result)result=smb_gpu_mapped_frame(frame);
    if(result)smb_gpu_release_mapped();
    return result;
}
int smb_embed_render_region(const SmbRender* request,SmbRegionFrame* frame) {
#ifndef _WIN32
    return -1;
#else
    if(!frame||frame->size!=sizeof(*frame)||!request||(request->flags&2)||request->width>8192||request->height>8192||request->width*request->height<1920u*1080u||getenv("SMB_GPU_FULL_FRAME")||getenv("SMB_RENDER_DIAGNOSTIC")||getenv("SMB_EFFECT_PROBE"))return -1;
    extern int smb_gpu_region_frame(SmbRegionFrame*);
    float unused_color=0,unused_depth=0;unsigned char unused_transmission=0;
    extern void smb_gpu_begin_region_output(int);
    smb_gpu_begin_region_output((request->flags&SMB_RENDER_ROYALE_RIM)!=0);
    int result=smb_embed_render(request,&unused_color,&unused_depth,&unused_transmission);
    smb_gpu_half_output(0);
    if(!result)result=smb_gpu_region_frame(frame);
    if(result)smb_gpu_release_mapped();
    return result;
#endif
}
void smb_embed_release_mapped(void){smb_gpu_release_mapped();}
int smb_embed_render_f16(const SmbRender* request,void* color,float* depth,unsigned char* transmission) {
    smb_gpu_half_output(1);
    int result=smb_embed_render(request,(float*)color,depth,transmission);
    smb_gpu_half_output(0);
    return result;
}
int smb_embed_world(const SmbSurface* surfaces,unsigned count,unsigned revision) {
    if(!ready)return -1;
    return smb_native_world(surfaces,count,revision);
}

#include "melee_health.inc"

int smb_embed_ledge(unsigned ordinal,float* edge,float* inward) {
    Vec3 e,n;if(!ready||!m3d_DelfinoLedgeProbe(ordinal,&e,&n))return -1;
    memcpy(edge,&e,12);memcpy(inward,&n,12);return 0;
}

int smb_embed_wall(unsigned ordinal,float* start,float* normal) {
    Vec3 s,n,face;float top;
    if(!ready||!m3d_DelfinoWallProbe(ordinal,&s,&n,&face,&top))return -1;
    memcpy(start,&s,12);memcpy(normal,&n,12);return 0;
}

int smb_embed_support(float* point) {
    HSD_GObj* object=Player_GetEntity(0);if(!ready||!object)return -1;
    Fighter* fp=object->user_data;Vec3 edge;float nx,nz;
    if(!m3d_DelfinoLedge(&fp->cur_pos,&edge,&nx,&nz))return -1;
    float dx=edge.x-fp->cur_pos.x,dz=edge.z-fp->cur_pos.z;
    if(dx*dx+dz*dz>20*20||edge.y-fp->cur_pos.y>35)return -1;
    Vec3 support={edge.x+nx*2,edge.y+4,edge.z+nz*2};memcpy(point,&support,12);return 0;
}

extern int smb_native_stair_probe(unsigned,Vec3*,Vec3*,float*,float*);
int smb_embed_stair(unsigned ordinal,float* point,float* normal,float* rise,float* run) {
    Vec3 p,n;if(!ready||!point||!normal||!rise||!run)return -1;
    int result=smb_native_stair_probe(ordinal,&p,&n,rise,run);
    if(!result){memcpy(point,&p,12);memcpy(normal,&n,12);}return result;
}

#include "melee_network_combat.inc"
#include "melee_actor_environment.inc"

/* World-space drift before the next fighter step, independent of CPU input.
 * Shift collision history equally so the gust never becomes attack velocity. */
/* Native Star timer, separate from respawn invulnerability and metal. */
unsigned smb_embed_actor_stars(void) {
    unsigned mask=0;
    if(!ready)return 0;
    for(unsigned seat=0;seat<(smb_battle.active?SMB_ROYALE_SEATS:4);seat++)for(unsigned sub=0;sub<2;sub++){
        HSD_GObj* obj=Player_GetEntityAtIndex(seat,sub);
        if(!obj)continue;
        Fighter* fp=obj->user_data;
        if(!fp->is_sleeping&&!fp->stamina_dead&&fp->x221D_b6)mask|=1u<<(seat+8*sub);
    }
    return mask;
}
int smb_embed_actor_deck(unsigned seat,unsigned sub,float height) {
    if(!ready||seat>=(smb_battle.active?SMB_ROYALE_SEATS:4)||sub>1||
       (smb_battle.active&&(smb_battle.freeze||smb_battle.finale||(smb_battle.platforms&(1u<<seat)))))return 0;
    HSD_GObj* obj=Player_GetEntityAtIndex(seat,sub);
    if(!obj)return 0;
    Fighter* fp=obj->user_data;
    if(fp->is_sleeping||fp->stamina_dead||fp->victim_gobj||fp->x1A5C||smb_native_remote_controlled(fp))return 0;
    /* Aerial attacks can put the animation root below the contact point.
     * A falling ECB must cross the plane from above on the next native
     * step. Snapping it exactly onto the plane can miss that crossing. */
    float dy=height-(fp->cur_pos.y+fp->coll_data.ecb.bottom.y);
    if(!(dy>.25f&&dy<=45.f))return 0;
    if(fp->ground_or_air==GA_Air)dy+=.5f;
    fp->cur_pos.y+=dy;fp->prev_pos.y+=dy;
    fp->coll_data.cur_pos.y+=dy;fp->coll_data.prev_pos.y+=dy;fp->coll_data.last_pos.y+=dy;
    HSD_JObjSetTranslate(obj->hsd_obj,&fp->cur_pos);
    return 1;
}
int smb_embed_actor_wind(unsigned seat,unsigned sub,float dx,float dz) {
    if(!ready||seat>=(smb_battle.active?SMB_ROYALE_SEATS:4)||sub>1||
       (smb_battle.active&&(smb_battle.freeze||smb_battle.finale)))return 0;
    HSD_GObj* obj=Player_GetEntityAtIndex(seat,sub);
    if(!obj)return 0;
    Fighter* actor=obj->user_data;
    if(actor->is_sleeping)return 0;
    Vec3* points[]={&actor->cur_pos,&actor->prev_pos,&actor->coll_data.cur_pos,
                    &actor->coll_data.prev_pos,&actor->coll_data.last_pos};
    for(unsigned k=0;k<sizeof points/sizeof points[0];k++){
        points[k]->x+=dx;points[k]->z+=dz;
    }
    HSD_JObjSetTranslate(obj->hsd_obj,&actor->cur_pos);
    return 1;
}
#include "melee_copy_test.inc"
