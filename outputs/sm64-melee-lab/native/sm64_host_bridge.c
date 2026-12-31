/* SM64 owns the adventure; native Melee owns fighter simulation and rendering. */
#include "bridge_protocol.h"
#include "sm64_royale.h"
Royale royale;
int smb_show_proxy_shadow(void){return royale.state!=R_END;}
unsigned r_start_hp=150,r_cap_hp=300;
SmbAdventureParty adventure_party;
static int (*embedded_guests)(const SmbAdventureParty*);
static void smb_guest_inputs(int frozen);
int royale_adventure_items;
int smb_royale_live(void){return royale.state!=R_OFF;}
int smb_match_pacing(void){return royale.state==R_INTRO||royale.state==R_FIGHT||royale.state==R_BOSS;}
int smb_royale_hold_boss(void){return royale.state&&royale.state!=R_BOSS&&!(royale.state==R_END&&royale.boss_win==4);}
static int (*embedded_royale)(SmbRoyaleFrame*);
struct Camera;struct MarioState;
static int royale_view(struct Camera*);
static int royale_play(struct MarioState*);
static void royale_adventure_drop(struct MarioState*);
#include "sm64.h"
#include "game/mario.h"
#include "audio/external.h"
#include "game/save_file.h"
#include "course_table.h"
#include "level_table.h"
#include "game/game_init.h"
#include "game/camera.h"
#include "game/level_update.h"
#include "game/ingame_menu.h"
#include "sm64_pause.h"
#ifdef SMB_COOP_CAMPAIGN
#include "pc/djui/djui_panel.h"
#include "game/hardcoded.h"
#endif
#include "engine/surface_collision.h"
#include "engine/surface_load.h"
#include "engine/math_util.h"
#include "game/object_list_processor.h"
#include "behavior_data.h"
#include "game/area.h"
#include "surface_terrains.h"
#include "game/interaction.h"
#include "game/platform_displacement.h"
extern struct Object* gMarioPlatform;
#include <SDL2/SDL.h>
#ifdef _WIN32
#define GLEW_STATIC
#endif
#include <GL/glew.h>
#include <sys/stat.h>
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "sm64_platform.h"

void smb_record_toggle(void);
void smb_record_stop(void);
void smb_record_melee_audio(const float*,unsigned);
void smb_host_key(int,int);
static int connection=-1, active, world_carry;
static int smb_vine_live(void);
static int smb_overhead_hanging(unsigned action);
static int recording_scene_ready;
int smb_record_scene_ready(void){return recording_scene_ready;}
static struct Object* native_grab_target;
static unsigned sequence, frames;
static unsigned smb_attack_clock;
static unsigned world_generation;
unsigned smb_host_game_frames(void){return frames;}
int smb_end_record(void){
    static unsigned started,last;
    if(gMarioState&&(gMarioState->action==ACT_JUMBO_STAR_CUTSCENE||gMarioState->action==ACT_CREDITS_CUTSCENE||gMarioState->action==ACT_END_WAVING_CUTSCENE))started=1;
    if(started&&gMarioState&&last!=gMarioState->action){
        last=gMarioState->action;fprintf(stderr,"ENDING action=%x level=%d\n",last,gCurrLevelNum);
    }
    return started;
}
static int respawn_pending, host_dead;
static int cannon_pending;
static int world_damage_resume;
static struct {int pending,level,area,ready;float yaw;} scripted_facing;
static float stomp_pending;
static unsigned pound_air,pound_land;
static int water_active;static int air_remaining=0x880;
static float air_heal_pending,air_hurt_pending;
#include "sm64_air.inc"
static float cannon_position[3],cannon_velocity[3];
static unsigned last_motion=UINT32_MAX,last_hitboxes=UINT32_MAX;
static SmbOutput snapshot;
void smb_host_presentation_transform(float point[3],float* yaw) {
    struct MarioState* m=gMarioState;
    if(!m){memset(point,0,3*sizeof(float));*yaw=0;return;}
    for(int k=0;k<3;k++)point[k]=(m->action==ACT_GRABBED?m->marioObj->header.gfx.pos[k]:m->pos[k])*.1f;
    s16 facing=m->action==ACT_GRABBED?m->marioObj->header.gfx.angle[1]:m->faceAngle[1];
    /* The stock THI credit mark is only 50 units from the rock face. */
    if(m->action==ACT_CREDITS_CUTSCENE&&gCurrLevelNum==LEVEL_THI&&gCurrAreaIndex==1){
        point[0]=-302.f;facing=-0x4000;
    }
    if(m->action==ACT_END_WAVING_CUTSCENE){point[0]-=6.f;facing+=0x8000;}
    if((m->action==ACT_PULLING_DOOR||m->action==ACT_PUSHING_DOOR)&&(m->actionArg&2))facing+=0x8000;
    /* These original SM64 scripts travel backward and apply a graphics-only
     * half turn, including the landing/save screen. Native models need it too. */
    if(m->action==ACT_EXIT_AIRBORNE||m->action==ACT_FALLING_EXIT_AIRBORNE||
       m->action==ACT_SPECIAL_EXIT_AIRBORNE||m->action==ACT_EXIT_LAND_SAVE_DIALOG)facing+=0x8000;
    *yaw=facing*(6.28318530718f/65536.f);
}

static struct {int pending,level,area;unsigned generation;float x,y,z;} dialog_floor;
static int smb_dialog_action(unsigned action) {
    return action==ACT_READING_SIGN||action==ACT_WAITING_FOR_DIALOG||
           action==ACT_READING_NPC_DIALOG||action==ACT_READING_AUTOMATIC_DIALOG;
}
static int smb_dialog_support_floor(const struct Surface* floor) {
    return floor&&floor->normal.y>=.5f&&floor->type!=SURFACE_DEATH_PLANE&&
           floor->type!=SURFACE_WARP&&floor->type!=SURFACE_BURNING;
}
static int smb_cannon_landing_support(struct MarioState* m) {
    if(m->action!=ACT_DIVE_SLIDE||m->prevAction!=ACT_SHOT_FROM_CANNON||m->health<0x100)return 0;
    struct Surface* floor=NULL;
    float y=find_floor(m->pos[0],m->pos[1]+32,m->pos[2],&floor);
    if(getenv("SMB_SMOKE")&&getenv("SMB_CANNON_LANDING_BASELINE"))return 0;
    if(!smb_dialog_support_floor(floor)||!isfinite(y)||fabsf(m->pos[1]-y)>32)return 0;
    fprintf(stderr,"SMB CANNON LANDING SUPPORT x=%.2f old_y=%.2f z=%.2f floor=%.2f\n",m->pos[0],m->pos[1],m->pos[2],y);
    m->pos[1]=y+8;m->floor=floor;m->floorHeight=y;
    m->vel[1]=0;
    return 1;
}
static void smb_dialog_floor_observe(struct MarioState* m) {
    if(dialog_floor.pending||!m->area)return;
    struct Surface* floor=NULL;
    float y=find_floor(m->pos[0],m->pos[1]+48,m->pos[2],&floor);
    if(!smb_dialog_support_floor(floor)||!isfinite(y)||fabsf(y-m->pos[1])>48)return;
    dialog_floor.pending=1;dialog_floor.level=gCurrLevelNum;dialog_floor.area=m->area->index;
    dialog_floor.generation=world_generation;dialog_floor.x=m->pos[0];dialog_floor.y=y;dialog_floor.z=m->pos[2];
}
/* Dialogue scripts may move the actor horizontally independently of the
 * floor. Rebind to a solid floor close to the starting and ending position. */
static int smb_dialog_floor_resume(struct MarioState* m) {
    if(!dialog_floor.pending)return 0;
    dialog_floor.pending=0;
    if(gCurrLevelNum!=dialog_floor.level||!m->area||m->area->index!=dialog_floor.area||world_generation!=dialog_floor.generation||
       m->health<0x100||(m->action!=ACT_IDLE&&m->action!=ACT_WALKING&&m->action!=ACT_FREEFALL)||
       !isfinite(m->pos[0])||!isfinite(m->pos[1])||!isfinite(m->pos[2])||
       hypotf(m->pos[0]-dialog_floor.x,m->pos[2]-dialog_floor.z)>250||fabsf(m->pos[1]-dialog_floor.y)>100)return 0;
    struct Surface* floor=NULL;
    float y=find_floor(m->pos[0],dialog_floor.y+100,m->pos[2],&floor);
    if(!smb_dialog_support_floor(floor)||!isfinite(y)||fabsf(y-dialog_floor.y)>100||fabsf(y-m->pos[1])>100) {
        y=find_floor(dialog_floor.x,dialog_floor.y+20,dialog_floor.z,&floor);
        if(!smb_dialog_support_floor(floor)||!isfinite(y)||fabsf(y-dialog_floor.y)>20)return 0;
        m->pos[0]=dialog_floor.x;m->pos[2]=dialog_floor.z;
    }
    fprintf(stderr,"SMB DIALOG FLOOR old_y=%.3f floor=%.3f resume_y=%.3f\n",m->pos[1],y,y+3);
    m->pos[1]=y+3;m->floor=floor;m->floorHeight=y;
    return 1;
}

/* Grounded host carry/throw can finish exactly on (or fractionally beneath)
 * a sloping floor. Native Fall needs clearance to detect its first crossing. */
static struct {int pending,level,area;unsigned generation;float x,y,z;} carry_floor;
static void smb_carry_floor_observe(struct MarioState* m) {
    int ground=m->action==ACT_HOLD_IDLE||m->action==ACT_HOLD_WALKING||m->action==ACT_HOLD_HEAVY_IDLE||
        m->action==ACT_HOLD_HEAVY_WALKING||m->action==ACT_THROWING||m->action==ACT_HEAVY_THROW||
        m->action==ACT_PICKING_UP||m->action==ACT_PICKING_UP_BOWSER||m->action==ACT_HOLDING_BOWSER||m->action==ACT_RELEASING_BOWSER||(!active&&m->action==ACT_DIVE_SLIDE);
    if(!ground||!m->area||m->health<0x100||!m->floor||!isfinite(m->floorHeight)||
       !isfinite(m->pos[0])||!isfinite(m->pos[1])||!isfinite(m->pos[2])||m->floor->normal.y<.5f||fabsf(m->pos[1]-m->floorHeight)>8)return;
    carry_floor.pending=1;carry_floor.level=gCurrLevelNum;carry_floor.area=m->area->index;carry_floor.generation=world_generation;
    carry_floor.x=m->pos[0];carry_floor.y=m->floorHeight;carry_floor.z=m->pos[2];
}
static void smb_carry_floor_resume(struct MarioState* m) {
    if(!carry_floor.pending)return;
    carry_floor.pending=0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_THROW_FLOOR_BASELINE"))return;
    if(!m->area||m->health<0x100||!isfinite(m->pos[0])||!isfinite(m->pos[1])||!isfinite(m->pos[2])||!isfinite(m->vel[1])||gCurrLevelNum!=carry_floor.level||m->area->index!=carry_floor.area||world_generation!=carry_floor.generation||
       (m->action!=ACT_IDLE&&m->action!=ACT_WALKING&&m->action!=ACT_DIVE_SLIDE)||hypotf(m->pos[0]-carry_floor.x,m->pos[2]-carry_floor.z)>80||
       fabsf(m->pos[1]-carry_floor.y)>80||fabsf(m->vel[1])>2)return;
    struct Surface* floor=NULL;float y=find_floor(m->pos[0],m->pos[1]+100,m->pos[2],&floor);
    if(!floor||!isfinite(y)||floor->normal.y<.5f||floor->type==SURFACE_DEATH_PLANE||floor->type==SURFACE_WARP||
       fabsf(y-carry_floor.y)>64||y<m->pos[1]-25||y>m->pos[1]+64)return;
    fprintf(stderr,"SMB CARRY FLOOR old_y=%.4f floor=%.4f resume_y=%.4f\n",m->pos[1],y,y+3);
    m->floor=floor;m->floorHeight=y;m->pos[1]=y+3;
}

static int (*embedded_step)(const SmbInput*,SmbOutput*);
static int (*embedded_actor_state)(unsigned,unsigned,SmbFighterState*);
static int (*embedded_remote)(unsigned,const SmbRemote*);
static int (*embedded_switch)(unsigned,unsigned);
static unsigned (*embedded_costumes)(unsigned);
static int (*embedded_powerups)(unsigned);
static int (*embedded_slide_profile)(float*,float*);
static int (*embedded_cloak_active)(void);
static int (*embedded_vanish_probe)(void);
int smb_host_refraction_active(void){return embedded_cloak_active&&embedded_cloak_active();}
static int (*embedded_npc_add)(unsigned,unsigned,unsigned,unsigned,const float*);
static int character_menu_requested,character_input_latch;
extern s16 sDelayedWarpOp;
static int round_input_pending;
static int character_menu_open, smb_pause_css;
int smb_host_spawn_round(void);
static unsigned character_changed_at;
static int hard_landing_pending;
/* Host-owned carries still execute SM64 landing callbacks. Replace its long
 * soft-ground bury/fall-damage states with the fighter's native knockdown. */
int smb_host_fall_landing(struct MarioState* m) {
    if(!embedded_step||!m||m!=gMarioState)return 0;
#ifdef SMB_COOP_CAMPAIGN
    if(m->playerIndex)return 0;
#endif
    if(m->health<0x100||!m->floor||m->floor->type==SURFACE_BURNING||m->floor->type==SURFACE_DEATH_PLANE)return 0;
    if(!m->heldObj||m->vel[1]>=-55||m->peakHeight-m->pos[1]<=1150||m->floor->normal.y<.5f)return 1;
    if(m->heldObj)mario_drop_held_object(m);
    world_carry=0;hard_landing_pending=1;active=0;
    m->squishTimer=0;m->peakHeight=m->floorHeight;
    m->pos[1]=m->floorHeight+3;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;
    set_mario_action(m,ACT_IDLE,0);
    fprintf(stderr,"SMB HARD LANDING native_downbound=queued damage=0 object_dropped=1\n");return 2;
}

void smb_host_spawn_menu_request(void){if(embedded_step)character_menu_requested=2;}
int smb_host_castle_available(void);
int smb_host_castle_can_enter(void);
void smb_host_change_menu_request(void){if(!royale.state&&embedded_step&&!character_menu_open&&smb_host_castle_available())character_menu_requested=1;}
int smb_host_castle_owns_menu_button(void) {
    return embedded_step&&(royale.state||character_menu_open==3||character_menu_requested==1||
        (gCurrLevelNum==LEVEL_CASTLE&&sDelayedWarpOp==WARP_OP_UNKNOWN_01)||smb_host_castle_available());
}
void smb_host_cannon_fired(struct MarioState* m) {
    if(!embedded_step)return;
    memcpy(cannon_position,m->pos,sizeof cannon_position);
    cannon_velocity[0]=m->forwardVel*sins(m->faceAngle[1])*.05f;
    cannon_velocity[1]=m->vel[1]*.05f;
    cannon_velocity[2]=m->forwardVel*coss(m->faceAngle[1])*.05f;
    cannon_pending=1;
}

static int (*embedded_camera)(float,SmbCamera*);
static SmbCamera native_camera;
static int camera_ready;
static unsigned char host_keys[512];
static float controller_look[2],controller_cstick[2];
static int controller_camera_modifier,controller_options_button,controller_options_latched;
int r_show_live(void){
    extern SDL_GameController* royale_controller(unsigned);
    if(royale.live_stats||controller_options_button||SDL_GetKeyboardState(NULL)[SDL_SCANCODE_F6])return 1;
    for(unsigned i=0;i<4;i++)if((royale.people&(1u<<i))&&royale_controller(i)&&SDL_GameControllerGetButton(royale_controller(i),SDL_CONTROLLER_BUTTON_BACK))return 1;
    return 0;
}
static int controller_vertical;
static float camera_pitch;
static int controller_active;
static struct Controller adventure_move_pad;
static unsigned controller_buttons, controller_physical, controller_triggers;
static int smb_pause_exit_pending;
static int smb_pause_melee_visible(void);
static void smb_pause_stick(float*);
static int controller_round_button,controller_round_latched;
static int smb_round_controls_ready(void) {
    extern s16 sCurrPlayMode;
    extern s16 gMenuMode;
    if(!embedded_step||!active||character_menu_open||character_input_latch||sCurrPlayMode!=0||gMenuMode!=-1||get_dialog_id()!=-1)return 0;
#ifdef SMB_COOP_CAMPAIGN
    if(djui_panel_is_active())return 0;
#endif
    return 1;
}
unsigned smb_host_keyboard_buttons(void);
/* SDL semantic positions match Melee3D's default modern-controller layout. */
void smb_host_controller_state(unsigned physical,float left,float right,int connected) {
    controller_active=connected;controller_buttons=0;controller_vertical=0;
    adventure_move_pad.rawStickX=adventure_move_pad.rawStickY=0;
    controller_physical=connected?physical:0;
    controller_triggers=connected?((left>.3f?1u:0u)|(right>.3f?2u:0u)):0;
    controller_camera_modifier=connected&&!!(physical&(1u<<SDL_CONTROLLER_BUTTON_LEFTSHOULDER));
    controller_options_button=connected&&!!(physical&(1u<<SDL_CONTROLLER_BUTTON_BACK));
    controller_round_button=connected&&!!(physical&(1u<<SDL_CONTROLLER_BUTTON_LEFTSTICK));
    if(!smb_round_controls_ready()) {
        round_input_pending=0;
        if(connected)controller_round_latched=controller_round_button;
    }
    if(!connected)return;
    if(getenv("SMB_INPUT_TRACE")) {
        static unsigned last=~0u;static int lt=-1,rt=-1;
        int l=left>.3f,r=right>.3f;
        if(last!=physical||lt!=l||rt!=r){fprintf(stderr,"SMB CONTROLLER RAW buttons=%x lt=%d rt=%d\n",physical,l,r);last=physical;lt=l;rt=r;}
    }
    controller_vertical=!!(physical&(1u<<SDL_CONTROLLER_BUTTON_DPAD_UP))-!!(physical&(1u<<SDL_CONTROLLER_BUTTON_DPAD_DOWN));
    if(physical&(1u<<SDL_CONTROLLER_BUTTON_A))controller_buttons|=0x100;
    if(physical&(1u<<SDL_CONTROLLER_BUTTON_B))controller_buttons|=0x200;
    if(physical&((1u<<SDL_CONTROLLER_BUTTON_X)|(1u<<SDL_CONTROLLER_BUTTON_Y)))controller_buttons|=0x400;
    if(physical&(1u<<SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))controller_buttons|=0x10;
    if(left>.3f)controller_buttons|=0x20;
    if(right>.3f)controller_buttons|=0x20;
}

void smb_host_controller_move(int x,int y) {
    adventure_move_pad.rawStickX=x;
    adventure_move_pad.rawStickY=y;
}
/* The menu handles button events, but gameplay polls the physical pad.
 * Wait for release so the confirming press cannot also open Pause. */
static int castle_start_consumed;
void smb_host_castle_consume_start(void){castle_start_consumed=1;}
/* This is also the SDL backend's only host-button mapping while embedded. */
unsigned smb_host_camera_pad(unsigned physical) {
    if(!(physical&(1u<<SDL_CONTROLLER_BUTTON_START)))castle_start_consumed=0;
    if(character_menu_open==3||royale.state)return 0;
    unsigned buttons=0;
    if(royale.state!=R_INTRO&&!castle_start_consumed&&(physical&(1u<<SDL_CONTROLLER_BUTTON_START)))buttons|=START_BUTTON;
    if(physical&((1u<<SDL_CONTROLLER_BUTTON_A)|(1u<<SDL_CONTROLLER_BUTTON_X)|(1u<<SDL_CONTROLLER_BUTTON_Y)))buttons|=A_BUTTON; /* SM64 dialogs/star menus. */
    if(physical&(1u<<SDL_CONTROLLER_BUTTON_B))buttons|=B_BUTTON;
    if(physical&(1u<<SDL_CONTROLLER_BUTTON_DPAD_LEFT))buttons|=L_CBUTTONS;
    if(physical&(1u<<SDL_CONTROLLER_BUTTON_DPAD_RIGHT))buttons|=R_CBUTTONS;
    if(physical&(1u<<SDL_CONTROLLER_BUTTON_DPAD_UP))buttons|=U_CBUTTONS;
    if(physical&(1u<<SDL_CONTROLLER_BUTTON_DPAD_DOWN))buttons|=D_CBUTTONS;
    return buttons;
}
#include "sm64_options.inc"
#include "sm64_launch_coop.inc"
void smb_host_key(int code,int down) {
    if(code<0){memset(host_keys,0,sizeof host_keys);controller_look[0]=controller_look[1]=0;controller_vertical=0;round_input_pending=0;return;}
    if(code==SDL_SCANCODE_F8&&down&&!host_keys[code]&&smb_round_controls_ready())round_input_pending=1;
    if(code==SDL_SCANCODE_F7&&down&&!host_keys[code])character_menu_requested=2;
    if(code==SDL_SCANCODE_F10&&down&&!host_keys[code])smb_host_option(0,1);
    if(code==SDL_SCANCODE_F6&&down&&!host_keys[code])smb_host_change_menu_request();
    if(code==SDL_SCANCODE_F9&&down&&!host_keys[code]) {
        smb_record_toggle();
    }
    if(code<512)host_keys[code]=down!=0;
}
void smb_host_controller_look(float x,float y){
    controller_cstick[0]=fabsf(x)>.22f?x:0;controller_cstick[1]=fabsf(y)>.22f?y:0;
    controller_look[0]=controller_camera_modifier?controller_cstick[0]:0;
    controller_look[1]=controller_camera_modifier?controller_cstick[1]:0;
}
static void smb_combat_camera_update(struct Camera*);
static float combat_zoom,combat_lift;
static int melee_camera_enabled(void){return getenv("SMB_CAMERA")&&!strcmp(getenv("SMB_CAMERA"),"melee");}
float smb_host_camera_distance(float distance) {
    float preferred=embedded_step&&!melee_camera_enabled()?distance*(1.25f+combat_zoom):distance;
    if(getenv("SMB_SCENARIO")&&distance>=350) {
        static unsigned seen;unsigned bit=distance==800?1:distance==350?2:distance==1000?4:8;
        if(!(seen&bit)){seen|=bit;fprintf(stderr,"SMB CAMERA DISTANCE base=%.1f preferred=%.1f\n",distance,preferred);}
    }
    return preferred;
}
int smb_host_camera(struct Camera* c) {
    if(royale_view(c))return 1;
    if(embedded_step&&!melee_camera_enabled()) {
        /* C-up is a persistent Mario action; native combat bypasses its exit
         * handler. Use a bounded, momentary look instead, including D-pad. */
        gPlayer1Controller->buttonDown&=~(U_CBUTTONS|D_CBUTTONS);
        gPlayer1Controller->buttonPressed&=~(U_CBUTTONS|D_CBUTTONS);
        gCameraMovementFlags&=~(CAM_MOVE_C_UP_MODE|CAM_MOVE_STARTED_EXITING_C_UP);
        if(c->mode==CAMERA_MODE_C_UP)set_camera_mode(c,c->defMode,1);
        float look=character_menu_open==3?0:controller_look[1]+controller_vertical+host_keys[SDL_SCANCODE_UP]-host_keys[SDL_SCANCODE_DOWN];
        int hanging=gMarioState&&smb_overhead_hanging(gMarioState->action);
        float target=(active||hanging)&&!c->cutscene?fmaxf(-1,fminf(1,look))*.32f:0;
        camera_pitch+=(target-camera_pitch)*.18f;
        /* Retain the ten-star sunlight entrance with momentary look. */
        static unsigned sunlight;
        struct MarioState* m=gMarioState;
        if(active&&!c->cutscene&&smb_host_castle_can_enter()&&m->forwardVel<1&&look>.65f) {
            if(++sunlight==30){level_trigger_warp(m,WARP_OP_UNKNOWN_01);fprintf(stderr,"SMB CAMERA SUNLIGHT native_warp=1\n");}
        } else sunlight=0;
    }
    smb_combat_camera_update(c);
    if(embedded_step&&!melee_camera_enabled()&&getenv("SMB_SCENARIO")) {
        static unsigned tick;if(++tick%30==0)fprintf(stderr,"SMB CAMERA provider=sm64 follow_scale=1.25 mode=%d cutscene=%d\n",c->mode,c->cutscene);
    }
    if(!embedded_camera||!melee_camera_enabled()||!active||!camera_ready||c->cutscene)return 0;
    for(int k=0;k<3;k++) {
        c->pos[k]=gLakituState.pos[k]=gLakituState.goalPos[k]=native_camera.eye[k]*10;
        c->focus[k]=gLakituState.focus[k]=gLakituState.goalFocus[k]=native_camera.target[k]*10;
    }
    c->yaw=c->nextYaw=(s16)(native_camera.yaw*(65536.f/6.28318530718f));
    gLakituState.roll=0;return 1;
}
float smb_host_camera_fov(void) {
    return melee_camera_enabled()&&active&&camera_ready&&gCamera&&!gCamera->cutscene?native_camera.fov:0;
}
float smb_host_combat_fov(float base) {
    return base>=40&&base<=50?base+combat_zoom*24:base;
}
void smb_host_combat_focus(struct Camera* c,int add) {
    c->focus[1]+=add?combat_lift:-combat_lift;
    if(!add)gLakituState.goalFocus[1]-=combat_lift;
}
/* SM64's ordinary height solver follows floor height, at 20 units/frame.
 * Native aerial motion can rise much faster or remain above that floor. Keep
 * the stock yaw and obstruction handling, but repair an unreadable low/steep
 * follow pose and its persistent history before adding momentary look. */
static int smb_camera_readable_mode(struct Camera* c) {
    return c->mode==CAMERA_MODE_FREE_ROAM||c->mode==CAMERA_MODE_RADIAL||
        c->mode==CAMERA_MODE_OUTWARD_RADIAL||c->mode==CAMERA_MODE_CLOSE||
        c->mode==CAMERA_MODE_8_DIRECTIONS||c->mode==CAMERA_MODE_BEHIND_MARIO||
        c->mode==CAMERA_MODE_WATER_SURFACE||
        (gCurrLevelNum==LEVEL_WF&&c->mode==CAMERA_MODE_BOSS_FIGHT);
}
static void smb_camera_follow_recover(struct Camera* c) {
    if(!active||!gMarioState||gMarioState->health<0x100||!smb_camera_readable_mode(c)||
       gMarioState->action==ACT_FLYING)return;
    float body=gMarioState->pos[1]+125;
    /* Leave stock horizontal panning and combat focus intact. Bound vertical
     * lag to the visible fighter, including while attacking in mid-air. */
    c->focus[1]=fmaxf(body-100,fminf(body+100,c->focus[1]));
    gLakituState.goalFocus[1]=fmaxf(body-100,fminf(body+100,gLakituState.goalFocus[1]));
    body+=combat_lift;
    gLakituState.focus[1]=gLakituState.curFocus[1]=fmaxf(body-100,fminf(body+100,gLakituState.curFocus[1]));
    Vec3f* eye=&gLakituState.pos;Vec3f* focus=&gLakituState.focus;
    float dx=(*eye)[0]-(*focus)[0],dz=(*eye)[2]-(*focus)[2],flat=hypotf(dx,dz);
    /* SM64 defines its own atan2f with game-axis conventions. */
    float pitch=(float)atan2((double)((*eye)[1]-(*focus)[1]),(double)flat);
    if(flat>=250&&pitch>=.16f&&pitch<=.95f)return;
    if(flat<1){dx=sins(c->yaw)*250;dz=coss(c->yaw)*250;flat=250;}
    else if(flat<250){dx*=250/flat;dz*=250/flat;flat=250;}
    pitch=fmaxf(.16f,fminf(.95f,pitch));
    Vec3f delta={dx,flat*tanf(pitch),dz},hit;
    struct Surface* wall=NULL;int checking=gCheckingSurfaceCollisionsForCamera;
    gCheckingSurfaceCollisionsForCamera=TRUE;find_surface_on_ray(*focus,delta,&wall,hit);
    gCheckingSurfaceCollisionsForCamera=checking;
    for(int k=0;k<3;k++) {
        float safe=(*focus)[k]+(wall?(hit[k]-(*focus)[k])*.95f:delta[k]);
        (*eye)[k]=safe; /* Final view only: never feed a clipped corner into stock goals. */
    }
}
/* Keep a full near-plane margin from scenery, including ordinary follow
 * views. Stock camera goals continue independently, so a tight corner cannot
 * alternate between forced minimum zoom and its clipped previous position. */
static void smb_camera_clip_final(Vec3f eye,Vec3f focus) {
    Vec3f ray,hit;for(int k=0;k<3;k++)ray[k]=eye[k]-focus[k];
    float length=sqrtf(ray[0]*ray[0]+ray[1]*ray[1]+ray[2]*ray[2]);
    if(!isfinite(length)||length<.001f)return;
    struct Surface* wall=NULL;int checking=gCheckingSurfaceCollisionsForCamera;
    gCheckingSurfaceCollisionsForCamera=TRUE;find_surface_on_ray(focus,ray,&wall,hit);
    gCheckingSurfaceCollisionsForCamera=checking;
    if(wall) {
        float distance=sqrtf((hit[0]-focus[0])*(hit[0]-focus[0])+(hit[1]-focus[1])*(hit[1]-focus[1])+(hit[2]-focus[2])*(hit[2]-focus[2]));
        float ratio=fmaxf(1.f,distance-100.f)/length;
        ratio=fminf(1,ratio);for(int k=0;k<3;k++)eye[k]=focus[k]+ray[k]*ratio;
    }
}
/* Apply momentary pitch only to the final view, never the stock camera's
 * persistent goal/curPos history. Releasing look cannot leave a tilted goal. */
#include "sm64_camera_safe.inc"
static SmbCameraSafe smb_camera_safe;
static struct {unsigned generation;int level,area,valid;float yaw;} smb_camera_control;
static int smb_camera_solid_ray;
static int smb_ferris_platform(const struct Object* object) {
    return object&&(object->activeFlags&ACTIVE_FLAG_ACTIVE)&&object->behavior==segmented_to_virtual(bhvFerrisWheelPlatform);
}
static int smb_floating_deck(const struct Surface* surface) {
    if(!surface||!surface->object||surface->normal.y<.7f)return 0;
    const BehaviorScript* behavior=surface->object->behavior;
    return behavior==segmented_to_virtual(bhvWdwSquareFloatingPlatform)||
           behavior==segmented_to_virtual(bhvWdwRectangularFloatingPlatform)||
           behavior==segmented_to_virtual(bhvJrbFloatingPlatform);
}
static struct Surface* smb_floating_deck_crossing(const Vec3f position,float from,float* height) {
    if((gCurrLevelNum!=LEVEL_WDW&&gCurrLevelNum!=LEVEL_JRB)||position[1]>from+4.f)return NULL;
    struct Surface* floor=NULL;
    *height=find_floor(position[0],from+36.f,position[2],&floor);
    if(!smb_floating_deck(floor)||*height>from+20.f||position[1]>*height+4.f||position[1]<*height-100.f)return NULL;
    return floor;
}
#ifdef SMB_COOP_CAMPAIGN
static const struct Object* smb_rider_platform(const struct MarioState* m) {
    if((snapshot.motion==252||snapshot.motion==253)&&m->marioObj&&m->marioObj->platform)
        return m->marioObj->platform;
    if(!snapshot.grounded||!m->floor)return NULL;
    const struct Object* platform=m->floor->object;
    return platform&&(platform->activeFlags&ACTIVE_FLAG_ACTIVE)?platform:NULL;
}
#endif
int smb_camera_include_hidden_wall(const struct Surface* wall) {
    if(!smb_camera_solid_ray||fabsf(wall->normal.y)>=.5f||wall->type==SURFACE_VANISH_CAP_WALLS)return 0;
    struct Object* ride=gMarioState&&gMarioState->marioObj?gMarioState->marioObj->platform:NULL;
    /* The wheel deliberately uses no-camera collision. Its own passing
     * platforms and axle must not swing the orbit while riding it. */
    if(gCurrLevelNum==LEVEL_BITS&&wall->object&&smb_ferris_platform(wall->object))return 0;
    return !(active&&snapshot.grounded&&smb_ferris_platform(ride)&&wall->object&&
        (wall->object==ride->parentObj||(smb_ferris_platform(wall->object)&&wall->object->parentObj==ride->parentObj)));
}
static float smb_camera_scenery_ray(const float* from,const float* to) {
    Vec3f origin,ray,hit;for(unsigned k=0;k<3;k++){origin[k]=from[k];ray[k]=to[k]-from[k];}
    float length=smb_cam_distance(from,to);if(length<.001f)return 1;
    struct Surface* wall=NULL;int previous=gCheckingSurfaceCollisionsForCamera;
    int solid=smb_camera_solid_ray;
    smb_camera_solid_ray=1;gCheckingSurfaceCollisionsForCamera=TRUE;
    find_surface_on_ray(origin,ray,&wall,hit);
    gCheckingSurfaceCollisionsForCamera=previous;smb_camera_solid_ray=solid;
    return wall?fmaxf(0,fminf(1,smb_cam_distance(from,hit)/length)):1;
}
static int smb_ttm_stream(const Vec3f p) {
    return gCurrLevelNum==LEVEL_TTM&&gCurrentArea&&gCurrentArea->index==1&&
        p[0]>-2055&&p[0]<1960&&p[2]>2750&&p[2]<5100&&p[1]>-5750&&p[1]<-4240;
}
static float smb_ttm_stream_ray(const float* from,const float* to) {
    /* The rock beside the stream has one-sided camera collision. Check the
     * opposite direction so the camera cannot emerge from inside the bank. */
    float forward=smb_camera_scenery_ray(from,to);
    float reverse=smb_camera_scenery_ray(to,from);
    return reverse<.999f?fminf(forward,1.f-reverse):forward;
}
static struct {
    int active;
    unsigned generation,button_latch,cooldown;
    Vec3f normal;
} smb_vine;
static int smb_vine_live(void) {
    return smb_vine.active&&smb_vine.generation==world_generation;
}
static float smb_manual_yaw_step(void);
static struct {
    int live;
    unsigned generation,timer,release;
    float orbit,target,pitch,radius;
    Vec3f offset,eye;
} smb_vine_camera;
static int smb_host_vine_view(struct Camera* c) {
    struct MarioState* m=gMarioState;
    if(smb_vine_camera.generation!=world_generation||c->cutscene)
        memset(&smb_vine_camera,0,sizeof smb_vine_camera);
    if(!smb_vine_live()||!m||c->cutscene) {
        if(smb_vine_camera.live)smb_vine_camera.release=gGlobalTimer+9;
        smb_vine_camera.live=0;
        return 0;
    }
    const float wall_yaw=(float)atan2((double)smb_vine.normal[0],(double)smb_vine.normal[2]);
    Vec3f aim={m->pos[0],m->pos[1]+110.f,m->pos[2]};
    if(!smb_vine_camera.live) {
        float x=gLakituState.pos[0]-aim[0],z=gLakituState.pos[2]-aim[2];
        float yaw=(float)atan2((double)x,(double)z)-wall_yaw;
        yaw=(float)atan2((double)sinf(yaw),(double)cosf(yaw));
        smb_vine_camera.orbit=fmaxf(-.92f,fminf(.92f,yaw));
        smb_vine_camera.target=copysignf(fmaxf(.30f,fminf(.58f,fabsf(yaw))),yaw);
        smb_vine_camera.pitch=fmaxf(-.3f,fminf(.6f,(float)atan2((double)(gLakituState.pos[1]-aim[1]),(double)hypotf(x,z))));
        smb_vine_camera.radius=fmaxf(560.f,fminf(910.f,hypotf(x,z)));
        smb_vine_camera.live=1;smb_vine_camera.generation=world_generation;
        smb_vine_camera.timer=gGlobalTimer-1;smb_vine_camera.release=0;
        vec3f_set(smb_vine_camera.eye,aim[0]+smb_vine.normal[0]*620.f,
            aim[1]-80.f,aim[2]+smb_vine.normal[2]*620.f);
    }
    if(smb_vine_camera.timer!=gGlobalTimer) {
        smb_vine_camera.timer=gGlobalTimer;
        smb_vine_camera.target=fmaxf(-1.15f,fminf(1.15f,smb_vine_camera.target+smb_manual_yaw_step()));
        smb_vine_camera.orbit+=(smb_vine_camera.target-smb_vine_camera.orbit)*.26f;
        smb_vine_camera.pitch+=(.18f+camera_pitch-smb_vine_camera.pitch)*.22f;
        smb_vine_camera.radius+=(740.f-smb_vine_camera.radius)*.2f;
    }
    float yaw=wall_yaw+smb_vine_camera.orbit,pitch=smb_vine_camera.pitch;
    float radius=smb_vine_camera.radius,flat=radius*cosf(pitch);
    Vec3f eye={aim[0]+sinf(yaw)*flat,aim[1]+sinf(pitch)*radius,aim[2]+cosf(yaw)*flat};
    float clear=smb_cam_probe(aim,eye,smb_ttm_stream_ray);
    if(clear<300.f) {
        /* Probe around shelves while staying on the outside of the ivy. */
        const float alternate[]={smb_vine_camera.orbit,smb_vine_camera.orbit*.6f,0.f};
        for(unsigned i=0;i<3&&clear<340.f;i++)for(int side=-1;side<=1;side+=2) {
            float angle=wall_yaw+alternate[i];
            Vec3f next={aim[0]+sinf(angle)*radius*.94f,aim[1]+side*radius*.30f,aim[2]+cosf(angle)*radius*.94f};
            float open=smb_cam_probe(aim,next,smb_ttm_stream_ray);
            if(open>clear){clear=open;memcpy(eye,next,sizeof eye);}
        }
    }
    if(clear<225.f) {
        /* The headroom fan can start inside a shelf next to the ivy.
         * Hold the preceding view through that brief transition. Aimed at
         * the fighter, it keeps usable separation until the fan clears. */
        memcpy(eye,smb_vine_camera.eye,sizeof eye);
        float open=smb_camera_scenery_ray(aim,eye);
        if(open<.999f&&smb_cam_distance(aim,eye)*open>225.f)
            for(unsigned i=0;i<3;i++)eye[i]=aim[i]+(eye[i]-aim[i])*open*.93f;
    }
    memcpy(smb_vine_camera.eye,eye,sizeof eye);
    for(unsigned i=0;i<3;i++)smb_vine_camera.offset[i]=eye[i]-aim[i];
    memcpy(gLakituState.pos,eye,sizeof eye);memcpy(gLakituState.focus,aim,sizeof aim);
    smb_camera_safe.live=0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_CAMERA_TRACE"))
        fprintf(stderr,"SMB VINE CAMERA frame=%u orbit=%.4f target=%.4f pitch=%.4f radius=%.2f ray=%.3f\n",
            frames,smb_vine_camera.orbit,smb_vine_camera.target,pitch,smb_cam_distance(aim,eye),smb_ttm_stream_ray(aim,eye));
    return 1;
}
static void smb_vine_camera_release(Vec3f eye,Vec3f focus,const Vec3f anchor) {
    if(smb_vine_camera.release<=gGlobalTimer)return;
    float weight=(smb_vine_camera.release-gGlobalTimer)/9.f;
    Vec3f blend,aim;
    for(unsigned i=0;i<3;i++) {
        blend[i]=eye[i]+weight*(anchor[i]+smb_vine_camera.offset[i]-eye[i]);
        aim[i]=focus[i]+weight*(anchor[i]-focus[i]);
    }
    if(smb_cam_probe(aim,blend,smb_ttm_stream_ray)<240.f)return;
    memcpy(eye,blend,sizeof blend);memcpy(focus,aim,sizeof aim);
}
static int smb_overhead_hanging(unsigned action) {
    return action==ACT_START_HANGING||action==ACT_HANGING||action==ACT_HANG_MOVING;
}

static int smb_ttm_overhead_view(struct Camera* c) {
    static SmbCameraSafe safe;
    static unsigned generation,timer;
    static float yaw,target;
    struct MarioState* m=gMarioState;
    if(!m||gCurrLevelNum!=LEVEL_TTM||!m->area||m->area->index!=1||
        !smb_overhead_hanging(m->action)||c->cutscene) {
        safe.live=0;
        return 0;
    }
    int entered=!safe.live||generation!=world_generation;
    if(entered){
        float x=gLakituState.pos[0]-gLakituState.focus[0];
        float z=gLakituState.pos[2]-gLakituState.focus[2];
        yaw=target=(float)atan2((double)x,(double)z);
        generation=world_generation;safe.live=0;
    }
    if(entered||timer!=gGlobalTimer) {
        target+=smb_manual_yaw_step();
        yaw+=(target-yaw)*.24f;
        timer=gGlobalTimer;
    }
    Vec3f anchor={m->pos[0],m->pos[1]+92.f,m->pos[2]},focus;
    memcpy(focus,anchor,sizeof focus);
    float height=fminf(40.f,-38.f+camera_pitch*245.f);
    Vec3f eye={focus[0]+sinf(yaw)*700.f,focus[1]+height,focus[2]+cosf(yaw)*700.f};
    smb_camera_safe_step(&safe,((unsigned)gCurrLevelNum<<8)|m->area->index,gGlobalTimer,
        anchor,eye,focus,fabsf(target-yaw)>.015f,0,smb_ttm_stream_ray);
    memcpy(gLakituState.pos,eye,sizeof eye);memcpy(gLakituState.focus,focus,sizeof focus);
    return 1;
}

static void smb_camera_fit_headroom(struct MarioState* m,float* anchor,float* focus) {
    struct Surface* ceiling=NULL;
    int previous=gCheckingSurfaceCollisionsForCamera;
    gCheckingSurfaceCollisionsForCamera=FALSE;
    float height=find_ceil(m->pos[0],m->pos[1]+10.f,m->pos[2],&ceiling);
    gCheckingSurfaceCollisionsForCamera=previous;
    /* SM64's ceiling query tolerates some penetration. An underside below
     * the fighter can be returned while standing on the top of a thin deck. */
    if(!ceiling||height<=m->pos[1]||height>anchor[1]+85.f)return;
    anchor[1]=fminf(anchor[1],fminf(height-5.f,fmaxf(m->pos[1]+12.f,height-74.f)));
    if(focus[1]>anchor[1]+22.f)memcpy(focus,anchor,sizeof(Vec3f));
}
static unsigned smb_host_surface_flags(const struct Surface*);
/* Stock wall probes resolve the proposed endpoint. A fast carried slide
 * can cross a wall before reaching that endpoint, especially at a corner.
 * Reject crossings between two accepted grounded positions as well. */
struct Surface* smb_host_carry_wall(struct MarioState* m, const float* next) {
    if(!embedded_step||m!=gMarioState||!m->heldObj)return NULL;
#ifdef SMB_COOP_CAMPAIGN
    if(m->playerIndex)return NULL;
#endif
    Vec3f ray={next[0]-m->pos[0],next[1]-m->pos[1],next[2]-m->pos[2]};
    if(hypotf(ray[0],ray[2])<1.f)return NULL;
    int previous=gCheckingSurfaceCollisionsForCamera;
    gCheckingSurfaceCollisionsForCamera=FALSE;
    static const float heights[]={26.f,65.f,105.f};
    for(unsigned i=0;i<sizeof heights/sizeof heights[0];i++) {
        Vec3f from={m->pos[0],m->pos[1]+heights[i],m->pos[2]},hit;
        struct Surface* wall=NULL;
        find_surface_on_ray(from,ray,&wall,hit);
        if(!wall||fabsf(wall->normal.y)>.25f||
           (wall->type==SURFACE_VANISH_CAP_WALLS&&(m->flags&MARIO_VANISH_CAP)))continue;
        if(wall->normal.x*ray[0]+wall->normal.z*ray[2]>=-.01f)continue;
        unsigned flags=smb_host_surface_flags(wall);
        if(flags&3)continue;
        gCheckingSurfaceCollisionsForCamera=previous;
        if(getenv("SMB_SMOKE")&&getenv("SMB_CARRY_WALL_REPLAY"))
            fprintf(stderr,"SMB CARRY WALL STOP pos=%.2f,%.2f,%.2f\n",m->pos[0],m->pos[1],m->pos[2]);
        return wall;
    }
    gCheckingSurfaceCollisionsForCamera=previous;
    return NULL;
}

void smb_host_held_offset(s16* translation) {
    if(snapshot.kind!=14||!gMarioState->heldObj||gMarioState->heldObj->behavior==segmented_to_virtual(bhvKingBobomb))return;
    if(gMarioState->marioBodyState->grabPos==GRAB_POS_BOWSER)translation[1]=80;
    else {translation[1]=120;translation[2]=200;}
}
/* Fortress's height-dependent stock modes can shorten even an unobstructed
 * summit view. Set a readable final-view radius around the fighter at every
 * elevation; the same scenery solver still chooses a collision-safe orbit. */
static void smb_camera_fortress_view(struct Camera* c,float* eye,float* focus,int manual) {
    if(gCurrLevelNum!=LEVEL_WF||!gMarioState||gMarioState->health<0x100||!smb_camera_readable_mode(c)||manual)return;
    if(getenv("SMB_SMOKE")&&getenv("SMB_WF_CAMERA_BASELINE"))return;
    float dx=eye[0]-focus[0],dz=eye[2]-focus[2],flat=hypotf(dx,dz);
    float yaw=flat>1?(float)atan2((double)dx,(double)dz):c->yaw*(6.28318530718f/65536.f);
    float pitch=fmaxf(.23f,fminf(.62f,(float)atan2((double)(eye[1]-focus[1]),(double)fmaxf(flat,1))));
    focus[0]=gMarioState->pos[0];focus[1]=gMarioState->pos[1]+125+combat_lift;focus[2]=gMarioState->pos[2];
    float distance=1100;eye[0]=focus[0]+sinf(yaw)*cosf(pitch)*distance;
    eye[1]=focus[1]+sinf(pitch)*distance;eye[2]=focus[2]+cosf(yaw)*cosf(pitch)*distance;
}
static int smb_camera_cave_platform(const struct MarioState* m) {
    const struct Object* floor=m->floor?m->floor->object:NULL;
    return floor&&gCurrLevelNum==LEVEL_HMC&&
        (floor->behavior==segmented_to_virtual(bhvControllablePlatform)||
         floor->behavior==segmented_to_virtual(bhvHmcElevatorPlatform));
}
static int smb_host_star_door_view(struct Camera* c) {
    static struct {int live,level,area;struct Object* object;float outward[3],side,eye[3],focus[3];} view;
    struct MarioState* m=gMarioState;
    int summon=m&&m->action==ACT_UNLOCKING_STAR_DOOR;
    int dialog=m&&m->action==ACT_READING_AUTOMATIC_DIALOG;
    int relevant=m&&m->usedObj&&m->area&&m->health>=0x100&&(summon||(view.live&&dialog&&m->usedObj==view.object));
    if(!relevant){
        if(view.live&&m&&m->area&&view.level==gCurrLevelNum&&view.area==m->area->index){
            /* Hand the safe view back once, rather than blend through the
             * stale stock goal on the other side of a closed door. */
            memcpy(c->pos,view.eye,12);memcpy(c->focus,view.focus,12);
            memcpy(gLakituState.curPos,view.eye,12);memcpy(gLakituState.curFocus,view.focus,12);
            memcpy(gLakituState.goalPos,view.eye,12);memcpy(gLakituState.goalFocus,view.focus,12);
#ifdef SMB_COOP_CAMPAIGN
            gLakituState.skipCameraInterpolationTimestamp=gGlobalTimer;
#endif
        }
        view.live=0;return 0;
    }
    int start=!view.live||view.object!=m->usedObj||view.level!=gCurrLevelNum||view.area!=m->area->index;
    if(start){
        float dx=m->pos[0]-m->usedObj->oPosX,dz=m->pos[2]-m->usedObj->oPosZ,d=hypotf(dx,dz);
        if(d<10){dx=-sins(m->faceAngle[1]);dz=-coss(m->faceAngle[1]);d=1;}
        view.outward[0]=dx/d;view.outward[1]=0;view.outward[2]=dz/d;
        view.side=(gLakituState.pos[0]-m->pos[0])*view.outward[2]-(gLakituState.pos[2]-m->pos[2])*view.outward[0]>=0?1:-1;
        view.object=m->usedObj;view.level=gCurrLevelNum;view.area=m->area->index;view.live=1;
    }
    smb_camera_door_view(m->pos,view.outward,view.side,gLakituState.pos,gLakituState.focus,smb_camera_scenery_ray);
    memcpy(view.eye,gLakituState.pos,12);memcpy(view.focus,gLakituState.focus,12);
    smb_camera_safe.live=0;
#ifdef SMB_COOP_CAMPAIGN
    if(start)gLakituState.skipCameraInterpolationTimestamp=gGlobalTimer;
#endif
    if(getenv("SMB_SMOKE")&&getenv("SMB_CAMERA_TRACE"))fprintf(stderr,"SMB STAR DOOR CAMERA action=%08x timer=%u start=%d side_dot=%.3f ray=%.5f eye=%.3f,%.3f,%.3f\n",m->action,m->actionTimer,start,(gLakituState.pos[0]-m->usedObj->oPosX)*view.outward[0]+(gLakituState.pos[2]-m->usedObj->oPosZ)*view.outward[2],smb_camera_scenery_ray(gLakituState.focus,gLakituState.pos),gLakituState.pos[0],gLakituState.pos[1],gLakituState.pos[2]);
    return 1;
}
static int smb_host_on_pole(struct MarioState*);
static float smb_manual_yaw_step(void) {
    unsigned buttons=gPlayer1Controller?gPlayer1Controller->buttonPressed:0;
    return .45f*(!!(buttons&R_CBUTTONS)-!!(buttons&L_CBUTTONS))+
           (controller_camera_modifier?controller_look[0]*.045f:0);
}
static float smb_camera_view_yaw(const float* eye,const float* focus,float fallback) {
    float x=eye[0]-focus[0],z=eye[2]-focus[2];
    return hypotf(x,z)>8?(float)atan2((double)x,(double)z):fallback;
}
static int smb_camera_bowser_recovery(struct Camera* c, const float* anchor,float* eye,float* focus) {
    static struct {unsigned generation,timer;int level,live,settled,has_support;float yaw,support_y;} recovery;
    struct MarioState* m=gMarioState;
    int relevant=gCurrLevelNum==LEVEL_BITDW||gCurrLevelNum==LEVEL_BOWSER_1;
    if(recovery.level!=gCurrLevelNum||recovery.generation!=world_generation) {
        recovery.live=recovery.has_support=0;
        recovery.level=gCurrLevelNum;recovery.generation=world_generation;
    }
    if(!relevant||!active||c->cutscene||m->health<0x100) {recovery.live=0;return 0;}
    if(snapshot.grounded){recovery.support_y=m->pos[1];recovery.has_support=1;}
    /* A normal jump's apex can be far above the floor. Recovery begins only
     * when descending below the last support, into a void or under a ledge. */
    int void_below=!m->floor||m->floor->type==SURFACE_DEATH_PLANE;
    int below_support=recovery.has_support?m->pos[1]<recovery.support_y-64:void_below;
    if(!recovery.live&&!snapshot.grounded&&m->action!=ACT_FLYING&&snapshot.vy<0&&below_support) {
        struct Surface* above=NULL;
        float top=find_floor(m->pos[0],m->pos[1]+420,m->pos[2],&above);
        if(void_below||(above&&above->type!=SURFACE_DEATH_PLANE&&top>m->pos[1]+35)) {
            float stock=c->yaw*(6.28318530718f/65536.f);
            recovery.yaw=smb_camera_control.valid?smb_camera_control.yaw:
                smb_camera_view_yaw(eye,focus,stock);
            recovery.live=1;recovery.settled=0;recovery.timer=gGlobalTimer-1;
        }
    }
    if(!recovery.live)return 0;
    if(recovery.timer!=gGlobalTimer) {
        recovery.timer=gGlobalTimer;recovery.yaw+=smb_manual_yaw_step();
        recovery.settled=snapshot.grounded?recovery.settled+1:0;
    }
    if(recovery.settled>=8){recovery.live=0;return 0;}
    memcpy(focus,anchor,12);
    eye[0]=anchor[0]+sinf(recovery.yaw)*820;
    eye[1]=anchor[1]+95+camera_pitch*310;
    eye[2]=anchor[2]+cosf(recovery.yaw)*820;
    return 1;
}
static int smb_host_pole_view(struct Camera* c) {
    static struct Object* pole;
    static unsigned generation,timer;
    static float yaw;
    static SmbCameraSafe safe;
    struct MarioState* m=gMarioState;
    if(!m||!m->area||!m->usedObj||!smb_host_on_pole(m)||c->cutscene) {
        pole=NULL;safe.live=0;
        return 0;
    }
    int entered=pole!=m->usedObj||generation!=world_generation;
    if(entered) {
        float x=gLakituState.pos[0]-gLakituState.focus[0];
        float z=gLakituState.pos[2]-gLakituState.focus[2];
        yaw=hypotf(x,z)>1?(float)atan2((double)x,(double)z):c->yaw*(6.28318530718f/65536.f);
        pole=m->usedObj;generation=world_generation;safe.live=0;
    }
    float turn=0;
    if(entered||timer!=gGlobalTimer) {
        turn=smb_manual_yaw_step();
        yaw+=turn;timer=gGlobalTimer;
    }
    Vec3f anchor={m->pos[0],m->pos[1]+110,m->pos[2]},focus;
    memcpy(focus,anchor,sizeof focus);
    Vec3f eye={focus[0]+sinf(yaw)*740,focus[1]+175,focus[2]+cosf(yaw)*740};
    int snap=smb_camera_safe_step(&safe,((unsigned)gCurrLevelNum<<8)|m->area->index,gGlobalTimer,anchor,eye,focus,turn!=0,0,smb_camera_scenery_ray);
    memcpy(gLakituState.pos,eye,sizeof eye);memcpy(gLakituState.focus,focus,sizeof focus);
#ifdef SMB_COOP_CAMPAIGN
    if(entered||snap)gLakituState.skipCameraInterpolationTimestamp=gGlobalTimer;
#else
    (void)snap;
#endif
    if(getenv("SMB_SMOKE")&&getenv("SMB_POLE_TOP_TEST"))
        fprintf(stderr,"SMB POLE VIEW action=%08x offset=%.3f top=%.3f yaw=%.5f distance=%.3f lift=%.3f\n",
                m->action,m->marioObj->oMarioPolePos,pole->hitboxHeight-100.f,yaw,smb_cam_distance(eye,focus),eye[1]-focus[1]);
    return 1;
}
static struct {unsigned generation,timer;int live;float yaw;} smb_swim_view;
static int smb_snow_exterior(const struct MarioState* m) {
    return !royale.state&&gCurrLevelNum==LEVEL_SL&&m&&m->area&&m->area->index==1;
}
static int smb_host_swim_view(struct Camera* c) {
    struct MarioState* m=gMarioState;
    int caught=m&&m->action==ACT_CAUGHT_IN_WHIRLPOOL;
    int shell=m&&(m->action==ACT_WATER_SHELL_SWIMMING||
        (m->action==ACT_WATER_PUNCH&&m->heldObj&&m->heldObj->behavior==segmented_to_virtual(bhvKoopaShellUnderwater)));
    if(!m||(!caught&&!shell&&(!active||!water_active||m->action!=ACT_WATER_IDLE||c->cutscene))) {
        smb_swim_view.live=0;
        return 0;
    }
    int entered=!smb_swim_view.live||smb_swim_view.generation!=world_generation;
    if(entered) {
        float x=gLakituState.pos[0]-gLakituState.focus[0],z=gLakituState.pos[2]-gLakituState.focus[2];
        smb_swim_view.yaw=hypotf(x,z)>1?(float)atan2((double)x,(double)z):c->yaw*(6.28318530718f/65536.f);
        smb_swim_view.generation=world_generation;smb_swim_view.live=1;
    }
    if(entered||smb_swim_view.timer!=gGlobalTimer) {
        smb_swim_view.yaw+=smb_manual_yaw_step();
        smb_swim_view.timer=gGlobalTimer;
    }
    Vec3f focus={m->pos[0],m->pos[1]+95,m->pos[2]},eye;
    if(caught&&m->usedObj) {
        /* The stock action rotates the player quickly near the center.
         * Follow the whirlpool axis and keep looking from outside it. */
        focus[0]=m->usedObj->oPosX;focus[2]=m->usedObj->oPosZ;
        focus[1]=fmaxf(focus[1],m->usedObj->oPosY+380.f);
    }
    float yaw=smb_swim_view.yaw;
    float pitch=fmaxf(-.45f,fminf(.55f,.14f+camera_pitch));
    float best=-1;
    int stream=smb_ttm_stream(m->pos);
    int wet_dry=gCurrLevelNum==LEVEL_WDW;
    int pond=smb_snow_exterior(m);
    if(pond&&m->pos[1]>m->waterLevel-260.f)
        pitch=fmaxf(pitch,.42f);
    float reach=(wet_dry||pond)?840.f:640.f;
    SmbCameraRay cast=(stream||wet_dry||pond)?smb_ttm_stream_ray:smb_camera_scenery_ray;
    if(stream||wet_dry)smb_camera_fit_headroom(m,focus,focus);
    /* Keep the chosen azimuth in small rooms. A wall can shorten the view
     * or change its height without rotating the stick's reference direction. */
    static const float elevations[]={0,.25f,-.25f};
    for(unsigned i=0;i<3;i++) {
        float y=pitch+elevations[i],r=reach*cosf(y);
        Vec3f candidate={focus[0]+sinf(yaw)*r,focus[1]+reach*sinf(y),focus[2]+cosf(yaw)*r};
        float distance=smb_cam_probe(focus,candidate,cast);
        if(distance>best){best=distance;memcpy(eye,candidate,sizeof eye);}
        if(distance>=300)break;
    }
    if((caught||smb_ttm_stream(m->pos))&&best<300.f) {
        static const float alternate_yaws[]={1.05f,-1.05f,2.09f,-2.09f,3.14159f};
        for(unsigned i=0;i<sizeof alternate_yaws/sizeof alternate_yaws[0];i++) {
            float side=yaw+alternate_yaws[i];
            Vec3f candidate={focus[0]+sinf(side)*570.f,focus[1]+290.f,focus[2]+cosf(side)*570.f};
            float distance=smb_cam_probe(focus,candidate,cast);
            if(distance>best){best=distance;memcpy(eye,candidate,sizeof eye);}
            if(best>=300.f)break;
        }
    }
    int snap=0;
    static SmbCameraSafe stream_view;
    if(stream||wet_dry||pond) {
        Vec3f anchor;
        memcpy(anchor,focus,sizeof anchor);
        snap=smb_camera_safe_step(&stream_view,((unsigned)gCurrLevelNum<<8)|m->area->index,
            gGlobalTimer,anchor,eye,focus,0,pond,cast);
    } else stream_view.live=0;
    memcpy(gLakituState.pos,eye,sizeof eye);memcpy(gLakituState.focus,focus,sizeof focus);
    smb_camera_safe.live=0;
#ifdef SMB_COOP_CAMPAIGN
    if(entered||snap)gLakituState.skipCameraInterpolationTimestamp=gGlobalTimer;
#else
    (void)snap;
#endif
    if(getenv("SMB_SMOKE")&&getenv("SMB_SWIM_VIEW_TRACE"))
        fprintf(stderr,"SMB SWIM VIEW frame=%u yaw=%.6f radius=%.4f clear=%.4f\n",frames,yaw,best,smb_camera_scenery_ray(focus,eye));
    return 1;
}
void smb_host_camera_pose(struct Camera* c) {
    if(royale_view(c))return;
    if(embedded_step&&gMarioState&&gMarioState->action==ACT_CREDITS_CUTSCENE){
        /* Frame the visitor in the world, ahead of the shrinking credit matte. */
        static const void* scene;
        static float heading;
        Vec3f pivot={gMarioState->pos[0],gMarioState->pos[1]+90,gMarioState->pos[2]};
        int island=gCurrLevelNum==LEVEL_THI&&gCurrAreaIndex==1;
        if(island)pivot[0]=-3020;
        if(scene!=gCurrCreditsEntry||gMarioState->actionTimer<2){
            scene=gCurrCreditsEntry;float best=-1;
            float face=island?-1.57079633f:gMarioState->faceAngle[1]*(6.28318530718f/65536.f);
            for(int j=0;j<16;j++){
                float a=face+(j%2?1:-1)*((j+1)/2)*.39269908f;
                Vec3f candidate={pivot[0]+620*sinf(a),pivot[1]+145,pivot[2]+620*cosf(a)};
                float score=smb_cam_probe(pivot,candidate,smb_ttm_stream_ray)-j*10;
                if(score>best){best=score;heading=a;}
            }
        }
        float distance=535+fminf(1,gMarioState->actionTimer/160.f)*85;
        vec3f_copy(gLakituState.focus,pivot);
        vec3f_set(gLakituState.pos,pivot[0]+distance*sinf(heading),pivot[1]+distance*.23f,pivot[2]+distance*cosf(heading));
        smb_cam_probe(pivot,gLakituState.pos,smb_ttm_stream_ray);
        return;
    }
    int previous_valid=smb_camera_control.valid;
    smb_camera_control.valid=0;
    if(!embedded_step||melee_camera_enabled()){smb_camera_safe.live=0;return;}
    if(getenv("SMB_SMOKE")&&getenv("SMB_DOOR_ART_TEST")&&frames>25&&gMarioState->usedObj) {
        if(getenv("SMB_DOOR_ART_BEAM"))gHudDisplay.stars=120;
        struct Object* door=gMarioState->usedObj;
        float x=sins(door->oMoveAngleYaw),z=coss(door->oMoveAngleYaw);
        gLakituState.pos[0]=door->oPosX+300*x+60*z;
        gLakituState.pos[1]=door->oPosY+195;
        gLakituState.pos[2]=door->oPosZ+300*z-60*x;
        gLakituState.focus[0]=door->oPosX;
        gLakituState.focus[1]=door->oPosY+150;
        gLakituState.focus[2]=door->oPosZ;
        if(getenv("SMB_DOOR_ART_FAR")){
            gLakituState.pos[0]=-1360;gLakituState.pos[1]=390;gLakituState.pos[2]=700;
        }
        return;
    }
    if(smb_host_vine_view(c))return;
    if(smb_ttm_overhead_view(c))return;
    if(smb_host_star_door_view(c))return;
    if(smb_host_pole_view(c))return;
    if(smb_host_swim_view(c))return;
    int snow=smb_snow_exterior(gMarioState);
    int snow_sign=snow&&gMarioState->action==ACT_READING_SIGN;
    if(c->cutscene&&!snow_sign){smb_camera_safe.live=0;return;}
    if(getenv("SMB_SMOKE")&&getenv("SMB_MIRROR_SIDE_TEST")&&
       gCurrLevelNum==LEVEL_CASTLE&&gMarioState->area&&gMarioState->area->index==2&&
       gMarioState->pos[0]>3000.f){
        gLakituState.pos[0]=3210.f;gLakituState.pos[1]=1660.f;gLakituState.pos[2]=2820.f;
        gLakituState.focus[0]=4040.f;gLakituState.focus[1]=1500.f;gLakituState.focus[2]=1826.f;
        return;
    }
    /* Quiet, opt-in rig review: show both hands instead of looking through
     * the large boss carried between the normal camera and the fighter. */
    if(getenv("SMB_SMOKE")&&getenv("SMB_CARRY_SIDE_VIEW")&&gMarioState->heldObj) {
        struct MarioState* m=gMarioState;float sx=sins(m->faceAngle[1]),sz=coss(m->faceAngle[1]);
        gLakituState.pos[0]=m->pos[0]+sz*850-sx*300;gLakituState.pos[1]=m->pos[1]+330;gLakituState.pos[2]=m->pos[2]-sx*850-sz*300;
        gLakituState.focus[0]=m->pos[0]+sx*100;gLakituState.focus[1]=m->pos[1]+100;gLakituState.focus[2]=m->pos[2]+sz*100;
        return;
    }
    smb_camera_follow_recover(c);
    Vec3f* eye=&gLakituState.pos;Vec3f* focus=&gLakituState.focus;
    static struct {int live,level,area;unsigned generation,frame;float eye[3],focus[3];} hanging_view;
    int attached=(active&&(snapshot.motion==252||snapshot.motion==253))||
        smb_overhead_hanging(gMarioState->action);
    if(attached&&gMarioState->area) {
        int same=hanging_view.live&&hanging_view.level==gCurrLevelNum&&hanging_view.area==gMarioState->area->index&&hanging_view.generation==world_generation;
        float displacement=same?hypotf((*focus)[0]-hanging_view.focus[0],(*focus)[2]-hanging_view.focus[2]):10000;
        if(same&&displacement<200&&fabsf(camera_pitch)<.01f) {
            for(int k=0;k<3;k++){
                float change=(*eye)[k]-hanging_view.eye[k];(*eye)[k]=hanging_view.eye[k]+fmaxf(-40,fminf(40,change*.2f));
                (*focus)[k]=hanging_view.focus[k]+((*focus)[k]-hanging_view.focus[k])*.25f;
            }
            Vec3f ray,hit;for(int k=0;k<3;k++)ray[k]=(*eye)[k]-(*focus)[k];struct Surface* obstruction=NULL;
            int checking=gCheckingSurfaceCollisionsForCamera;gCheckingSurfaceCollisionsForCamera=TRUE;
            find_surface_on_ray(*focus,ray,&obstruction,hit);gCheckingSurfaceCollisionsForCamera=checking;
            if(obstruction)for(int k=0;k<3;k++)(*eye)[k]=(*focus)[k]+(hit[k]-(*focus)[k])*.95f;
        }
        hanging_view.live=1;hanging_view.level=gCurrLevelNum;hanging_view.area=gMarioState->area->index;hanging_view.generation=world_generation;
        for(int k=0;k<3;k++){hanging_view.eye[k]=(*eye)[k];hanging_view.focus[k]=(*focus)[k];}
    } else hanging_view.live=0;
    if(fabsf(camera_pitch)>.0001f) {
        float dx=(*eye)[0]-(*focus)[0],dy=(*eye)[1]-(*focus)[1],dz=(*eye)[2]-(*focus)[2];
        float flat=hypotf(dx,dz),distance=hypotf(flat,dy);
        float pitch=fmaxf(-1.1f,fminf(1.1f,(float)atan2((double)dy,(double)flat)+camera_pitch));
        float next=distance*cosf(pitch);
        Vec3f delta={flat>1?dx*next/flat:dx,distance*sinf(pitch),flat>1?dz*next/flat:dz},hit;
        struct Surface* wall=NULL;
        find_surface_on_ray(*focus,delta,&wall,hit);
        for(int k=0;k<3;k++)(*eye)[k]=wall?(*focus)[k]+(hit[k]-(*focus)[k])*.95f:(*focus)[k]+delta[k];
    }
    if(gMarioState&&gMarioState->area) {
        float anchor[3]={gMarioState->pos[0],gMarioState->pos[1]+125+combat_lift,gMarioState->pos[2]};
        smb_camera_fit_headroom(gMarioState,anchor,*focus);
        if(attached&&gCurrLevelNum==LEVEL_RR){
            anchor[1]=gMarioState->pos[1]+58;
            vec3f_copy(*focus,anchor);
        }
        int manual=(gPlayer1Controller&&(gPlayer1Controller->buttonDown&(U_CBUTTONS|D_CBUTTONS|L_CBUTTONS|R_CBUTTONS)))||
            (controller_camera_modifier&&hypotf(controller_look[0],controller_look[1])>.1f);
        smb_camera_control.valid=previous_valid&&smb_camera_control.generation==world_generation&&
            smb_camera_control.level==gCurrLevelNum&&smb_camera_control.area==gMarioState->area->index;
        int recovery=smb_camera_bowser_recovery(c,anchor,*eye,*focus);
        /* The stock views in these rooms can place the camera under the
         * fighter's walkway. Start the scenery search above the route. */
        int volcano=gCurrLevelNum==LEVEL_LLL&&gMarioState->area->index==2;
        int cave_walkway=gCurrLevelNum==LEVEL_COTMC||smb_camera_cave_platform(gMarioState);
        const struct Object* floor_object=gMarioState->floor?gMarioState->floor->object:NULL;
        static unsigned wheel_until,wheel_generation;
        if(active&&gCurrLevelNum==LEVEL_BITS&&(smb_ferris_platform(floor_object)||
           smb_ferris_platform(gMarioState->marioObj->platform))){
            wheel_until=gGlobalTimer+36;wheel_generation=world_generation;
        }
        int wheel=wheel_generation==world_generation&&wheel_until>gGlobalTimer&&gCurrLevelNum==LEVEL_BITS;
        int fire_sea_elevator=wheel||(gCurrLevelNum==LEVEL_BITFS&&
            ((floor_object&&floor_object->behavior==segmented_to_virtual(bhvActivatedBackAndForthPlatform))||
             (fabsf(gMarioState->pos[0]-2867.f)<310.f&&fabsf(gMarioState->pos[2]-307.f)<310.f&&
              gMarioState->pos[1]>-1550.f&&gMarioState->pos[1]<4150.f)));
        int elevated=snow_sign||(active&&(snow||volcano||cave_walkway||fire_sea_elevator)&&
            gMarioState->health>=0x100&&c->mode!=CAMERA_MODE_C_UP);
        if(elevated) {
            float stock=c->yaw*(6.28318530718f/65536.f);
            float yaw=smb_camera_view_yaw(*eye,*focus,stock);
            if((snow||fire_sea_elevator)&&smb_camera_control.valid&&!manual) {
                float prior=smb_camera_control.yaw;
                float delta=atan2f(sinf(yaw-prior),cosf(yaw-prior));
                yaw=wheel?prior:prior+fmaxf(-.04f,fminf(.04f,delta*.16f));
            }
            float pitch=fmaxf(.22f,fminf(.90f,(fire_sea_elevator?.60f:volcano?.54f:.42f)+camera_pitch));
            float radius=fire_sea_elevator?940.f:volcano?820.f:740.f;
            if(snow) {
                radius=snow_sign?680.f:960.f;
                pitch=snow_sign?.36f:fmaxf(.28f,fminf(.95f,.46f+camera_pitch));
                if(snow_sign)yaw=gMarioState->faceAngle[1]*(6.28318530718f/65536.f)+3.14159265f;
            }
            if(getenv("SMB_SMOKE")&&getenv("SMB_CAMERA_TRACE"))
                fprintf(stderr,"SMB ELEVATED CAMERA frame=%u level=%d stockHeight=%.2f stockRadius=%.2f\n",
                    frames,gCurrLevelNum,(*eye)[1]-anchor[1],smb_cam_distance(*eye,anchor));
            memcpy(*focus,anchor,sizeof anchor);
            (*eye)[0]=anchor[0]+sinf(yaw)*cosf(pitch)*radius;
            (*eye)[1]=anchor[1]+sinf(pitch)*radius;
            (*eye)[2]=anchor[2]+cosf(yaw)*cosf(pitch)*radius;
            if(fire_sea_elevator) {
                /* Stay above the clear shaft while the cage walls surround
                 * the rider. A normal orbit fits only 200 units inside it. */
                float shaft=fmaxf(0.f,fminf(1.f,(690.f-gMarioState->pos[1])/280.f));
                Vec3f overhead={2867.f+sinf(yaw)*98.f,
                    anchor[1]+fmaxf(530.f,fminf(790.f,690.f+camera_pitch*160.f)),
                    307.f+cosf(yaw)*98.f};
                for(unsigned i=0;i<3;i++)(*eye)[i]+=shaft*(overhead[i]-(*eye)[i]);
            }
        }
        int docks_deck=active&&gCurrLevelNum==LEVEL_DDD&&gMarioState->area->index==2&&
            !water_active&&gMarioState->pos[1]>gMarioState->waterLevel+80.f&&c->mode!=CAMERA_MODE_C_UP;
        if(docks_deck) {
            float stock=c->yaw*(6.28318530718f/65536.f);
            float yaw=smb_camera_view_yaw(*eye,*focus,stock);
            if(smb_camera_control.valid&&!manual) {
                float prior=smb_camera_control.yaw;
                float turn=atan2f(sinf(yaw-prior),cosf(yaw-prior));
                yaw=prior+fmaxf(-.035f,fminf(.035f,turn*.12f));
            }
            float pitch=fmaxf(-.35f,fminf(.55f,.13f+camera_pitch));
            float radius=720.f;
            memcpy(*focus,anchor,sizeof anchor);
            (*eye)[0]=anchor[0]+sinf(yaw)*cosf(pitch)*radius;
            (*eye)[1]=anchor[1]+sinf(pitch)*radius;
            (*eye)[2]=anchor[2]+cosf(yaw)*cosf(pitch)*radius;
        }
        unsigned camera_level=((unsigned)gCurrLevelNum<<8)|(unsigned)gMarioState->area->index;
        static struct {unsigned generation,level,frame,until;int airborne;} landing;
        int gameplay=active&&gMarioState->health>=0x100&&c->mode!=CAMERA_MODE_C_UP&&!attached;
        if(!gameplay||landing.generation!=world_generation||landing.level!=camera_level||
           (landing.frame!=gGlobalTimer&&landing.frame+1!=gGlobalTimer)) {
            landing.generation=world_generation;landing.level=camera_level;
            landing.airborne=0;landing.until=0;
        }
        if(landing.frame!=gGlobalTimer&&gameplay) {
            int grounded=snapshot.grounded;
            if(grounded&&landing.airborne)landing.until=gGlobalTimer+14;
            landing.airborne=!grounded;
        }
        landing.frame=gGlobalTimer;
        int landing_view=gameplay&&(landing.until>gGlobalTimer||
            (!snapshot.grounded&&snapshot.vy<0&&gMarioState->floor&&
             fabsf(gMarioState->pos[1]-gMarioState->floorHeight)<180.f));
        int stream=smb_ttm_stream(gMarioState->pos);
        int wet_dry=gameplay&&gCurrLevelNum==LEVEL_WDW;
        if(wet_dry) {
            float yaw=smb_camera_view_yaw(*eye,*focus,c->yaw*(6.28318530718f/65536.f));
            if(smb_camera_control.valid) {
                float old=smb_camera_control.yaw;
                float difference=yaw-old;
                float turn=(float)atan2((double)sinf(difference),(double)cosf(difference));
                yaw=old+fmaxf(-.11f,fminf(.11f,turn*(manual?.28f:.15f)));
            }
            float pitch=.27f+camera_pitch*.65f;
            float radius=990.f,flat=radius*cosf(pitch);
            memcpy(*focus,anchor,sizeof anchor);
            vec3f_set(*eye,anchor[0]+sinf(yaw)*flat,anchor[1]+sinf(pitch)*radius,anchor[2]+cosf(yaw)*flat);
        }
        int supported=manual||gCurrLevelNum==LEVEL_BITS||gCurrLevelNum==LEVEL_RR||gCurrLevelNum==LEVEL_TTC||stream||wet_dry||landing_view||docks_deck||elevated||recovery||smb_camera_readable_mode(c)||c->mode==CAMERA_MODE_BOSS_FIGHT||
            (active&&(c->mode==CAMERA_MODE_FIXED||c->mode==CAMERA_MODE_PARALLEL_TRACKING));
        if(!supported){smb_camera_control.valid=0;smb_camera_safe.live=0;smb_camera_clip_final(*eye,*focus);return;}
        smb_camera_fortress_view(c,*eye,*focus,manual);
        if(landing_view&&!manual&&!wet_dry&&!snow)
            smb_camera_landing_blend(&smb_camera_safe,camera_level,gGlobalTimer,anchor,*eye,*focus,smb_camera_scenery_ray);
        int snap=smb_camera_safe_step(&smb_camera_safe,camera_level,gGlobalTimer,anchor,*eye,*focus,manual,elevated,(stream||wet_dry||snow||gCurrLevelNum==LEVEL_RR||gCurrLevelNum==LEVEL_TTC)?smb_ttm_stream_ray:smb_camera_scenery_ray);
        smb_vine_camera_release(*eye,*focus,anchor);
        /* Ease abrupt camera changes over six simulation ticks. Retest the
         * blended view so a wall never becomes the interpolation route. */
        static struct {unsigned frame,generation,left;Vec3f eye,focus,from,aim;} ease;
        if(active&&!c->cutscene&&ease.generation==world_generation&&ease.frame+1==gGlobalTimer){
            if(!ease.left&&(snap||smb_cam_distance(ease.eye,*eye)>175)){
                ease.left=6;vec3f_copy(ease.from,ease.eye);vec3f_copy(ease.aim,ease.focus);
            }
            if(ease.left){
                float u=(7-ease.left--)/6.f;u=u*u*(3-2*u);
                Vec3f test;
                for(int k=0;k<3;k++)test[k]=ease.from[k]+u*((*eye)[k]-ease.from[k]);
                if(smb_cam_probe(anchor,test,smb_camera_scenery_ray)>270){
                    vec3f_copy(*eye,test);
                    for(int k=0;k<3;k++)(*focus)[k]=ease.aim[k]+u*((*focus)[k]-ease.aim[k]);
                }
            }
        }else if(ease.frame!=gGlobalTimer)ease.left=0;
        ease.frame=gGlobalTimer;ease.generation=world_generation;vec3f_copy(ease.eye,*eye);vec3f_copy(ease.focus,*focus);
        float stock=c->yaw*(6.28318530718f/65536.f);
        smb_camera_control.yaw=smb_camera_view_yaw(*eye,*focus,stock);
        smb_camera_control.valid=1;smb_camera_control.generation=world_generation;
        smb_camera_control.level=gCurrLevelNum;smb_camera_control.area=gMarioState->area->index;
        if(getenv("SMB_SMOKE")&&getenv("SMB_RECOVERY_VIEW_TEST"))
            fprintf(stderr,"SMB RECOVERY CAMERA frame=%u recovery=%d mode=%d yaw=%.5f stock=%.5f ray=%.4f radius=%.2f y=%.2f floor=%.2f vy=%.3f grounded=%d\n",
                frames,recovery,c->mode,smb_camera_control.yaw,stock,smb_camera_scenery_ray(anchor,*eye),smb_cam_distance(anchor,*eye),
                gMarioState->pos[1],gMarioState->floorHeight,snapshot.vy,snapshot.grounded);
#ifdef SMB_COOP_CAMPAIGN
        if(snap)gLakituState.skipCameraInterpolationTimestamp=gGlobalTimer;
#else
        (void)snap;
#endif
        if(getenv("SMB_SMOKE")&&getenv("SMB_CAMERA_TRACE"))fprintf(stderr,"SMB CAMERA SAFE frame=%u blocked=%d correcting=%d distance=%.3f snap=%d eye=%.3f,%.3f,%.3f focus=%.3f,%.3f,%.3f\n",frames,smb_camera_safe.blocked,smb_camera_safe.correcting,smb_cam_distance(*eye,*focus),snap,(*eye)[0],(*eye)[1],(*eye)[2],(*focus)[0],(*focus)[1],(*focus)[2]);
    } else {smb_camera_safe.live=0;smb_camera_clip_final(*eye,*focus);}
    if(getenv("SMB_SCENARIO")&&!strcmp(getenv("SMB_SCENARIO"),"camera-look")&&(frames%180==15||frames%180==49||frames%180==99||frames%180==165)) {
        float dy=(*eye)[1]-(*focus)[1],flat=hypotf((*eye)[0]-(*focus)[0],(*eye)[2]-(*focus)[2]);
        fprintf(stderr,"SMB CAMERA POSE frame=%u offset=%.6f pitch=%.6f\n",frames,camera_pitch,(float)atan2((double)dy,(double)flat));
    }
    if(getenv("SMB_SCENARIO")&&!strcmp(getenv("SMB_SCENARIO"),"camera-follow")&&frames%5==0) {
        float flat=hypotf((*eye)[0]-(*focus)[0],(*eye)[2]-(*focus)[2]);
        fprintf(stderr,"SMB CAMERA FOLLOW frame=%u pitch=%.6f focus_error=%.2f player_y=%.1f eye_y=%.1f mode=%d\n",frames,(float)atan2((double)((*eye)[1]-(*focus)[1]),(double)flat),(*focus)[1]-(gMarioState->pos[1]+125+combat_lift),gMarioState->pos[1],(*eye)[1],c->mode);
    }
    if(getenv("SMB_SCENARIO")&&!strcmp(getenv("SMB_SCENARIO"),"wing-entrance")&&gCurrLevelNum==LEVEL_TOTWC) {
        static int reported;if(!reported++){fprintf(stderr,"SMB CAMERA WING ENTRY complete=1\n");}
    }
}
static void (*embedded_shutdown)(void);
static void (*embedded_menu_pause)(int);
static void (*embedded_pause_audio)(int);
void smb_host_menu_native_audio(int paused){if(embedded_menu_pause)embedded_menu_pause(paused);}
void smb_host_menu_network_tick(void) {
#ifdef SMB_COOP_CAMPAIGN
    if(!getenv("SMB_OFFLINE")){network_update();smb_coop_update();}
#endif
}

static int (*embedded_render)(const SmbRender*,float*,float*,unsigned char*);
static int (*embedded_mirror_supported)(void);
static int (*embedded_render_f16)(const SmbRender*,void*,float*,unsigned char*);
static int (*embedded_render_mapped)(const SmbRender*,SmbMappedFrame*);
static int (*embedded_render_region)(const SmbRender*,SmbRegionFrame*);
static void (*embedded_release_mapped)(void);
static void (*embedded_decks)(const SmbDeckPose*,unsigned,unsigned);
static int (*embedded_world)(const SmbSurface*,unsigned,unsigned);
static void smb_boss_homing(void);
static void (*embedded_item_hit)(const SmbHit*);
static void (*embedded_homing)(unsigned,const float (*)[3]);
static void smb_star_contacts(void);
static void smb_host_apply_hits(void);
static void smb_host_heavy_box_contact(int);
static void smb_host_inhale_lifecycle(struct MarioState*);
static int smb_host_inhale_protected(const struct Object*);
static void smb_host_inhale_prepare(SmbInput*,int);
static void smb_host_inhale_finish(struct MarioState*);
static void smb_inhale_spit_shell(const float*);
static int (*embedded_contact)(unsigned);
static int (*embedded_impact)(unsigned,unsigned,const float*);
static int (*embedded_scenery_impact)(float*);
static int (*embedded_health)(float,float,float);
static void (*embedded_recovery_heart)(void);
static unsigned (*embedded_podium_positions)(float (*)[3]);
static unsigned (*embedded_actor_stars)(void);
static unsigned smb_stars(void){return embedded_actor_stars?embedded_actor_stars():0;}
static int (*embedded_actor_deck)(unsigned,unsigned,float);
static int (*embedded_actor_wind)(unsigned,unsigned,float,float);
static int (*embedded_actor_environment)(unsigned,unsigned,unsigned,float);
static int (*embedded_actor_world_hit)(unsigned,unsigned,const SmbHit*,unsigned);
static int (*embedded_actor_world_ko)(unsigned,unsigned);
static float (*embedded_actor_damage)(unsigned,unsigned);
/* Air follows NPC encounter authority, independently for Popo and Nana. */
static uint32_t npc_air_valid,npc_air[3][2];
static float npc_air_hurt[3][2];
static int smb_npc_environment_dead(unsigned);
static void smb_npc_environment_kill(unsigned,unsigned,const char*);
static void smb_npc_water_reset(unsigned);
static int (*embedded_celebrate)(int,const float*);
static int (*embedded_presentation_heading)(float);
static int (*embedded_hold)(void);
static int (*embedded_npc)(unsigned,const float*,SmbNpc*);
static int (*embedded_npc_wait)(unsigned);
static int (*embedded_encounter)(unsigned,const SmbEncounter*);
static int (*embedded_npc_ko)(unsigned,const float*,unsigned);
static int (*embedded_npc_configure)(unsigned,unsigned,float);
static int (*embedded_ledge)(unsigned,float*,float*);
static int (*embedded_wall)(unsigned,float*,float*);
static int (*embedded_support)(float*);
static int (*embedded_crush)(float);
static int (*embedded_stair)(unsigned,float*,float*,float*,float*);
void smb_host_recover_floor(struct MarioState*);
static int smb_host_cannon_rim(struct MarioState* m) {
    if(!m||!m->area)return 0;
    for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){
        struct Object* object=&gObjectPool[i];
        if(!(object->activeFlags&ACTIVE_FLAG_ACTIVE)||object->behavior!=segmented_to_virtual(bhvCannon))continue;
        if(hypotf(m->pos[0]-object->oHomeX,m->pos[2]-object->oHomeZ)<160&&
           m->pos[1]>object->oHomeY-120&&m->pos[1]<object->oHomeY+400)return 1;
    }
    return 0;
}
static void smb_hanging_displacement(struct MarioState*);
static int smb_whomp_bounds(struct Object*,float*,float*);
static int smb_whomp_touch(const SmbHit*,struct Object*);
static int smb_host_crush(struct MarioState*);
extern void check_lava_boost(struct MarioState*);
static struct {
    unsigned generation, retry_frame;
    float height;
    int in_contact;
} smb_lava_contact;
static void smb_host_lava_contact(struct MarioState*);
static int smb_host_lava_escape(struct MarioState*,float*);

static void smb_host_move_feedback(struct MarioState*,unsigned);
static int smb_attached(void) {return (snapshot.motion>=252&&snapshot.motion<=260)||snapshot.motion==262;}
static void smb_host_release_session(void) {
    const char* path=getenv("SMB_SESSION_LOCK");const char* token=getenv("SMB_SESSION_INODE");
    if(!path||!token)return;
    FILE* f=fopen(path,"r");if(!f)return;
    long owner=0;struct stat st;int read=fscanf(f,"%ld",&owner)==1;
    int valid=fstat(fileno(f),&st)==0;fclose(f);
    if(read&&valid&&owner==getpid()&&(unsigned long long)st.st_ino==strtoull(token,NULL,10))unlink(path);
}
void smb_host_shutdown(void) {
    smb_record_stop();
    if(embedded_shutdown) {embedded_shutdown();embedded_shutdown=NULL;fprintf(stderr,"SMB HOST SHUTDOWN native=1\n");}
}
static void* smb_native_stack;static size_t smb_native_stack_size;
static void* smb_native_library;
void smb_host_initialize(void* native_stack,size_t native_stack_size) {
    smb_native_stack=native_stack;smb_native_stack_size=native_stack_size;
    if(getenv("SM64_MELEE_LIBRARY")){
        atexit(smb_host_release_session);atexit(smb_record_stop);
#ifdef _WIN32
        /* Normal title/window exits need the same ordered native teardown as
         * gameplay tests, before Windows runs the DLL's static destructors. */
        atexit(smb_host_shutdown);
#endif
    }
#ifdef _WIN32
    /* Reserve the guest address window before SDL/OpenGL and host heaps can
     * occupy it. Keep the same library loaded through boot and shutdown. */
    const char* library=getenv("SM64_MELEE_LIBRARY");
    if(library) {
        smb_native_library=dlopen(library,RTLD_NOW|RTLD_LOCAL);
        if(!smb_native_library){fprintf(stderr,"SMB HOST FAIL early dlopen: %s\n",dlerror());exit(2);}
        void (*guest_init)(void)=dlsym(smb_native_library,"m3d_guest_init");
        if(!guest_init){fprintf(stderr,"SMB HOST FAIL missing guest memory initializer\n");exit(2);}
        guest_init();
        fprintf(stderr,"SMB HOST GUEST MEMORY reserved_before_graphics=1\n");
    }
#endif
}
void smb_host_boot(void) {
    smb_host_options_load();
    if(embedded_step)return;
    const char* library=getenv("SM64_MELEE_LIBRARY");if(!library)return;
    void* handle=smb_native_library?smb_native_library:dlopen(library,RTLD_NOW|RTLD_LOCAL);
    if(!handle){fprintf(stderr,"SMB HOST FAIL dlopen: %s\n",dlerror());exit(2);}
#ifdef _WIN32
    int (*sync_environment)(void)=dlsym(handle,"smb_embed_sync_environment");
    if(sync_environment&&sync_environment()){fprintf(stderr,"SMB HOST FAIL native environment sync\n");exit(2);}
#endif
    int (*init)(uint32_t,const char*,void*,size_t)=dlsym(handle,"smb_embed_init");
    embedded_step=dlsym(handle,"smb_embed_step");
    embedded_switch=dlsym(handle,"smb_embed_switch");
    embedded_costumes=dlsym(handle,"smb_embed_costumes");
    embedded_powerups=dlsym(handle,"smb_embed_powerups");
    embedded_slide_profile=dlsym(handle,"smb_embed_slide_profile");
    embedded_cloak_active=dlsym(handle,"smb_embed_cloak_active");
    embedded_vanish_probe=dlsym(handle,"smb_embed_vanish_probe");
    embedded_camera=dlsym(handle,"smb_embed_camera");
    embedded_menu_pause=dlsym(handle,"smb_audio_menu_pause");
    embedded_pause_audio=dlsym(handle,"smb_embed_pause_audio");
    embedded_shutdown=dlsym(handle,"smb_embed_shutdown");
    embedded_render=dlsym(handle,"smb_embed_render");
    embedded_mirror_supported=dlsym(handle,"smb_embed_mirror_supported");
    embedded_render_f16=dlsym(handle,"smb_embed_render_f16");
    embedded_render_mapped=dlsym(handle,"smb_embed_render_mapped");
    embedded_render_region=dlsym(handle,"smb_embed_render_region");
    embedded_release_mapped=dlsym(handle,"smb_embed_release_mapped");
    embedded_decks=dlsym(handle,"smb_embed_decks");
    embedded_world=dlsym(handle,"smb_embed_world");
    embedded_contact=dlsym(handle,"smb_embed_contact");
    embedded_impact=dlsym(handle,"smb_embed_impact");
    embedded_scenery_impact=dlsym(handle,"smb_embed_scenery_impact");
    embedded_health=dlsym(handle,"smb_embed_health");
    embedded_recovery_heart=dlsym(handle,"smb_embed_recovery_heart");
    embedded_actor_state=dlsym(handle,"smb_embed_actor_state");
    embedded_item_hit=dlsym(handle,"smb_embed_item_hit");
    embedded_homing=dlsym(handle,"smb_embed_homing");
    embedded_podium_positions=dlsym(handle,"smb_embed_podium_positions");
    embedded_actor_stars=dlsym(handle,"smb_embed_actor_stars");
    embedded_actor_deck=dlsym(handle,"smb_embed_actor_deck");
    embedded_actor_wind=dlsym(handle,"smb_embed_actor_wind");
    embedded_actor_environment=dlsym(handle,"smb_embed_actor_environment");
    embedded_actor_world_hit=dlsym(handle,"smb_embed_actor_world_hit");
    embedded_actor_world_ko=dlsym(handle,"smb_embed_actor_world_ko");
    embedded_actor_damage=dlsym(handle,"smb_embed_actor_damage");
    embedded_celebrate=dlsym(handle,"smb_embed_celebrate");
    embedded_presentation_heading=dlsym(handle,"smb_embed_presentation_heading");
    embedded_hold=dlsym(handle,"smb_embed_hold");
    embedded_guests=dlsym(handle,"smb_embed_guests");
    embedded_royale=dlsym(handle,"smb_embed_royale");
    embedded_npc=dlsym(handle,"smb_embed_npc");
    embedded_npc_wait=dlsym(handle,"smb_embed_npc_wait");
    embedded_encounter=dlsym(handle,"smb_embed_encounter");
    embedded_npc_ko=dlsym(handle,"smb_embed_npc_ko");
    embedded_npc_configure=dlsym(handle,"smb_embed_npc_configure");
    embedded_ledge=dlsym(handle,"smb_embed_ledge");
    embedded_wall=dlsym(handle,"smb_embed_wall");
    embedded_support=dlsym(handle,"smb_embed_support");
    embedded_crush=dlsym(handle,"smb_embed_crush");
    embedded_npc_add=dlsym(handle,"smb_embed_npc_add");
    embedded_remote=dlsym(handle,"smb_embed_remote");
    embedded_stair=dlsym(handle,"smb_embed_stair");
    if(!init||!embedded_step||!embedded_shutdown||!embedded_actor_state||!embedded_actor_environment||!embedded_actor_world_hit||!embedded_actor_world_ko||!embedded_actor_damage){fprintf(stderr,"SMB HOST FAIL embedded ABI\n");exit(2);}
    int result=init(SMB_MAGIC,getenv("SM64_MELEE_DISC"),smb_native_stack,smb_native_stack_size);
    if(result){fprintf(stderr,"SMB HOST FAIL embedded init=%d\n",result);exit(2);}
    void (*audio_sink)(void(*)(const float*,unsigned))=dlsym(handle,"smb_embed_audio_sink");
    if(audio_sink)audio_sink(smb_record_melee_audio);
    fprintf(stderr,"SMB HOST EMBEDDED pid=%d transport=direct-call\n",getpid());
    /* Keep the library loaded for process lifetime: its engine owns workers
     * and its registered shutdown must run before C++ static destructors. */
}
/* Normal launches use their own unlocked test profile. Story saves opt out. */
static int smb_unlocked_loaded;
void smb_host_unlock_save(void) {
    if(!embedded_step)return;
    static int inspected;if(!inspected++)fprintf(stderr,"SMB PROGRESSION mode=%s stars=%d flags=%08x cannon_bob=%d\n",getenv("SMB_SAVE_MODE")?:"unlocked",save_file_get_total_star_count(gCurrSaveFileNum-1,COURSE_MIN-1,COURSE_MAX-1),save_file_get_flags(),save_file_get_cannon_flags(gCurrSaveFileNum-1,0)!=0);
    if(!getenv("SMB_ALL_STARS"))return;
    if(smb_unlocked_loaded)return;
    smb_unlocked_loaded=1;
    int file=gCurrSaveFileNum-1;
    int before=save_file_get_total_star_count(file,COURSE_MIN-1,COURSE_MAX-1);
    for(int c=COURSE_BOB;c<=COURSE_RR;c++) {
        save_file_set_star_flags(file,c-1,0x7f);
        save_file_set_star_flags(file,c,0x80); /* Native cannon indexing. */
    }
    for(int c=COURSE_BITDW;c<=COURSE_SA;c++)save_file_set_star_flags(file,c-1,c==COURSE_PSS?3:1);
    save_file_set_star_flags(file,-1,0x1f); /* Three Toads and two MIPS stars. */
    save_file_set_flags(0x10ffff); /* Caps, keys, doors and moat; no lost-cap bits. */
    save_file_do_save(file);
    int cannons=0;for(int c=COURSE_BOB;c<=COURSE_RR;c++)cannons+=save_file_get_cannon_flags(file,c-1)!=0;
    int stars=save_file_get_total_star_count(file,COURSE_MIN-1,COURSE_MAX-1);
    fprintf(stderr,"SMB PLAYTEST SAVE file=%d previous_stars=%d stars=%d cannons=%d flags=%08x\n",file+1,before,stars,cannons,save_file_get_flags());
    if(stars!=120||cannons!=15){fprintf(stderr,"SMB HOST FAIL unlock save\n");exit(2);}
}
/* Cache is generated from the owner's local disc, outside deliverable output. */
typedef struct {uint32_t joint;float weight,x,y,z;} SkinWeight;
typedef struct {uint8_t color[4],count,bone,object,pad;SkinWeight weights[4];} SkinVertex;
static SkinVertex* mesh;
static unsigned mesh_count,mesh_bones,mesh_ids[SMB_BONES];
static Vtx* render_vertices[2];
static Gfx* render_lists[2];
static unsigned render_buffer,render_frames;

static void load_mesh(void) {
    const char* path=getenv("SM64_MELEE_MODEL");if(!path)return;
    FILE* f=fopen(path,"rb");uint32_t header[4];
    if(!f||fread(header,sizeof header,1,f)!=1||memcmp(header,"SMM1",4)||header[1]!=2||
       !header[2]||header[2]>SMB_BONES||!header[3]||header[3]>60000||header[3]%3||sizeof(SkinVertex)!=88) {
        fprintf(stderr,"SMB HOST FAIL mesh header\n");exit(2);
    }
    mesh_bones=header[2];mesh_count=header[3];
    mesh=calloc(mesh_count,sizeof *mesh);
    if(!mesh||fread(mesh_ids,4,mesh_bones,f)!=mesh_bones||fread(mesh,sizeof *mesh,mesh_count,f)!=mesh_count||fgetc(f)!=EOF)exit(2);
    fclose(f);
    for(unsigned i=0;i<mesh_count;i++) {
        SkinVertex* v=&mesh[i];
        if(!v->count||v->count>4||v->bone>=mesh_bones||v->object>=128)exit(2);
        float total=0;
        for(unsigned j=0;j<v->count;j++) {
            SkinWeight* w=&v->weights[j];
            if(w->joint>=mesh_bones||!isfinite(w->weight)||!isfinite(w->x)||!isfinite(w->y)||!isfinite(w->z)||w->weight<0)exit(2);
            total+=w->weight;
        }
        if(fabsf(total-1)>.001f)exit(2);
    }
    for(int i=0;i<2;i++) {
        render_vertices[i]=calloc(mesh_count,sizeof(Vtx));
        render_lists[i]=calloc(mesh_count+32,sizeof(Gfx));
        if(!render_vertices[i]||!render_lists[i])exit(2);
    }
    fprintf(stderr,"SMB HOST MESH vertices=%u joints=%u\n",mesh_count,mesh_bones);
}

int smb_host_fighter_layer(void) {
    return royale.state==R_FIGHT?LAYER_ALPHA:LAYER_OPAQUE;
}
Gfx* smb_host_display_list(void) {
    if(embedded_render && !getenv("SMB_LEGACY_SKIN")) {
        static Gfx native[2];native[0].words.w0=0xC1000000;native[0].words.w1=0;
        gSPEndDisplayList(&native[1]);return native;
    }
    if(!active||!snapshot.bones||!getenv("SM64_MELEE_MODEL"))return NULL;
    if(!mesh)load_mesh();
    int map[SMB_BONES];
    for(unsigned i=0;i<mesh_bones;i++) {
        map[i]=-1;
        for(unsigned j=0;j<snapshot.bones;j++)if(mesh_ids[i]==snapshot.joint_ids[j]){map[i]=j;break;}
        if(map[i]<0){fprintf(stderr,"SMB HOST FAIL unmapped model joint=%u id=%u\n",i,mesh_ids[i]);exit(2);}
    }
    render_buffer^=1;Vtx* output=render_vertices[render_buffer];
    Gfx* result=render_lists[render_buffer];Gfx* dl=result;
    gDPPipeSync(dl++);
    gSPClearGeometryMode(dl++,G_LIGHTING|G_CULL_BACK|G_CULL_FRONT|G_TEXTURE_GEN|G_TEXTURE_GEN_LINEAR|G_FOG);
    gSPSetGeometryMode(dl++,G_ZBUFFER|G_SHADE|G_SHADING_SMOOTH);
    gSPTexture(dl++,0,0,0,0,G_OFF);
    gDPSetCombineMode(dl++,G_CC_SHADE,G_CC_SHADE);
    unsigned count=0;
    for(unsigned i=0;i<mesh_count;i+=3) {
        SkinVertex* first=&mesh[i];
        if(!(snapshot.visible[map[first->bone]][first->object/32]&(1u<<(first->object%32))))continue;
        float points[3][3];
        for(int k=0;k<3;k++) {
            SkinVertex* v=&mesh[i+k];float* p=points[k];p[0]=p[1]=p[2]=0;
            for(unsigned w=0;w<v->count;w++) {
                SkinWeight* weight=&v->weights[w];float* a=snapshot.matrices[map[weight->joint]];
                for(int axis=0;axis<3;axis++)p[axis]+=(a[axis*4]*weight->x+a[axis*4+1]*weight->y+a[axis*4+2]*weight->z+a[axis*4+3])*weight->weight*10.f;
            }
        }
        float ux=points[1][0]-points[0][0],uy=points[1][1]-points[0][1],uz=points[1][2]-points[0][2];
        float vx=points[2][0]-points[0][0],vy=points[2][1]-points[0][1],vz=points[2][2]-points[0][2];
        float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
        float length=sqrtf(nx*nx+ny*ny+nz*nz);
        float light=length>.0001f?.55f+.45f*fabsf((nx*.3f+ny*.8f+nz*.5f)/length):.8f;
        for(int k=0;k<3;k++) {
            Vtx* v=&output[count+k];
            for(int axis=0;axis<3;axis++) {
                float value=points[k][axis];if(!isfinite(value)||fabsf(value)>32760)exit(2);
                v->v.ob[axis]=(short)lrintf(value);
            }
            v->v.flag=0;v->v.tc[0]=v->v.tc[1]=0;
            for(int c=0;c<3;c++)v->v.cn[c]=(uint8_t)(mesh[i+k].color[c]*light);
            v->v.cn[3]=255;
        }
        gSPVertex(dl++,&output[count],3,0);gSP1Triangle(dl++,0,1,2,0);count+=3;
    }
    gDPPipeSync(dl++);gSPSetGeometryMode(dl++,G_LIGHTING|G_CULL_BACK);gSPEndDisplayList(dl++);
    if(render_frames++%90==0)fprintf(stderr,"SMB HOST RENDER frame=%u triangles=%u mapped_joints=%u\n",render_frames,count/3,mesh_bones);
    return result;
}
#ifndef _WIN32
static void io_full(void* data,size_t n,int writing) {
    char* p=data;
    while(n) {
        ssize_t size=writing?send(connection,p,n,0):recv(connection,p,n,0);
        if(size<0&&errno==EINTR)continue;
        if(size<=0){fprintf(stderr,"SMB HOST FAIL worker disconnected\n");exit(2);}
        p+=size;n-=size;
    }
}
static void connect_worker(const char* path) {
    if(strlen(path)>=sizeof(((struct sockaddr_un*)0)->sun_path))exit(2);
    struct sockaddr_un addr={0};addr.sun_family=AF_UNIX;strcpy(addr.sun_path,path);
    for(int attempt=0;attempt<800;attempt++) {
        connection=socket(AF_UNIX,SOCK_STREAM,0);
        if(connection>=0&&!connect(connection,(struct sockaddr*)&addr,sizeof addr))break;
        if(connection>=0)close(connection);
        connection=-1;usleep(10000);
    }
    if(connection<0){fprintf(stderr,"SMB HOST FAIL no worker\n");exit(2);}
    struct timeval timeout={10,0};setsockopt(connection,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout);
    int yes=1;setsockopt(connection,SOL_SOCKET,SO_NOSIGPIPE,&yes,sizeof yes);
}
#else
static void io_full(void* data,size_t size,int writing){(void)data;(void)size;(void)writing;fprintf(stderr,"SMB HOST FAIL legacy worker mode unavailable on Windows\n");exit(2);}
static void connect_worker(const char* path){(void)path;fprintf(stderr,"SMB HOST FAIL use embedded library on Windows\n");exit(2);}
#endif
static int smb_castle_stage_hatch(const struct Surface* surface) {
    if(gCurrLevelNum!=LEVEL_CASTLE||!gCurrentArea||gCurrentArea->index!=3||
       surface->object||surface->normal.y<-.01f)return 0;
    /* The basement stage hatch has a square inner rim and a beveled outer
     * frame. Both are solid, but the hatch must permit an uninterrupted drop. */
    const s16* vertices[]={surface->vertex1,surface->vertex2,surface->vertex3};
    for(unsigned i=0;i<3;i++) {
        const s16* p=vertices[i];
        if(p[0]<3942||p[0]>4352||p[2]<1792||p[2]>2202||p[1]<-1279||p[1]>-972)return 0;
    }
    return 1;
}

static unsigned smb_host_surface_flags(const struct Surface* surface) {
    unsigned flags=surface->type==SURFACE_DEATH_PLANE?2:surface->type==SURFACE_CAMERA_BOUNDARY?1:0;
    /* A normal door opens for any seat. Stale dynamic triangles must not
     * seal the passage while the native model swings out of the way. */
    if(royale.state&&royale.mode==R_COURSE&&gCurrLevelNum!=LEVEL_CASTLE_GROUNDS&&
       surface->object&&surface->object->behavior==segmented_to_virtual(bhvDoor))return 1;
    if(surface->type==SURFACE_VANISH_CAP_WALLS)flags|=SMB_SURFACE_VANISH;
    if(surface->type==SURFACE_INTANGIBLE)flags|=SMB_SURFACE_NO_WALL_JUMP;
    if(gCurrLevelNum==LEVEL_BITS&&surface->upperY>6400&&
       fabsf(surface->vertex1[0]-351)<850&&fabsf(surface->vertex1[2]+6030)<850)flags|=SMB_SURFACE_NO_LEDGE;
    if(smb_castle_stage_hatch(surface))flags|=SMB_SURFACE_NO_LEDGE;
    /* Painting sensors retain their existing collision/warp policy. */
    if(fabsf(surface->normal.y)<.01f&&surface->type>=SURFACE_PAINTING_WOBBLE_A6&&surface->type<=SURFACE_PAINTING_WARP_FC)flags=1;
    /* Reading resumes very close to a sign's board. A fresh native Fall can
     * catch that board before landing. Keep its floor/walls; exclude only
     * cliff eligibility, independently of fighter, costume or player role. */
    if(surface->object&&(surface->object->oInteractionSubtype&INT_SUBTYPE_SIGN))
        flags|=SMB_SURFACE_NO_LEDGE|SMB_SURFACE_NO_WALL_JUMP;
    if(surface->object&&surface->object->behavior==segmented_to_virtual(bhvEyerokHand)&&
       surface->object->oAction!=EYEROK_HAND_ACT_SLEEP) {
        flags|=SMB_SURFACE_NO_LEDGE;
        /* The sleeping blocks are part of the room. The active hands are
         * enemies, not rotating platforms that can carry or trap riders. */
        if(surface->normal.y>.01f)flags|=1;
    }
    return flags;
}
static int smb_surface_equal(const struct Surface* a,const struct Surface* b) {
    if(a->object!=b->object||a->type!=b->type||a->normal.x!=b->normal.x||a->normal.y!=b->normal.y||a->normal.z!=b->normal.z)return 0;
    for(int k=0;k<3;k++)if(a->vertex1[k]!=b->vertex1[k]||a->vertex2[k]!=b->vertex2[k]||a->vertex3[k]!=b->vertex3[k])return 0;
    return 1;
}

static int smb_castle_basement_tread(const struct Surface* s) {
    if(gCurrLevelNum!=LEVEL_CASTLE||gCurrentArea->index!=1||s->object||
       s->type!=SURFACE_DEFAULT||s->normal.y<-.01f||fabsf(s->normal.x)>.001f||
       (s->vertex1[0]==s->vertex2[0]&&s->vertex1[0]==s->vertex3[0]))return 0;
    const s16* vertices[]={s->vertex1,s->vertex2,s->vertex3};
    for(unsigned i=0;i<3;i++) {
        const s16* p=vertices[i];
        if((p[0]!=-1330&&p[0]!=-716)||p[2]<-677||p[2]>358||
           fabsf(p[1]-(-1074.f+(358-p[2])*(691.f/1035.f)))>27.f)return 0;
    }
    return 1;
}

static void smb_castle_basement_ramp(SmbSurface* a,SmbSurface* b) {
    static const float triangles[2][9]={
        {-133.f,-107.4f,35.8f,-71.6f,-107.4f,35.8f,-71.6f,-38.3f,-67.7f},
        {-133.f,-107.4f,35.8f,-71.6f,-38.3f,-67.7f,-133.f,-38.3f,-67.7f}
    };
    SmbSurface* sides[]={a,b};
    for(unsigned i=0;i<2;i++){
        SmbSurface* s=sides[i];memcpy(s->vertices,triangles[i],sizeof s->vertices);
        float length=hypotf(103.5f,69.1f);
        s->normal[0]=0;s->normal[1]=103.5f/length;s->normal[2]=69.1f/length;
        s->type=SURFACE_DEFAULT;s->flags=SMB_SURFACE_NO_LEDGE;
    }
}
typedef struct {
    s16 area, axis, left, right, first, top, bottom, height, step_depth, count;
    s16 top_left,top_right; /* Optional tapered flight. */
} SmbCastleFlight;

/* Publish the castle's closely spaced risers as walkable slopes for fighters.
 * The host keeps the original geometry, including the endless stair warp. */
static void smb_castle_tiled_stairs(SmbSurface* surfaces,unsigned count) {
    if(gCurrLevelNum!=LEVEL_CASTLE)return;
    static const SmbCastleFlight flights[]={
        {1,0,-613,-306,-4069,-4146,205,307,26,4},
        {1,0,-511,51,1894,1971,205,307,26,4},
        {1,2,-2431,-2175,-2226,-2047,-204,0,26,8},
        {1,2,-25,538,-1919,-1842,-101,0,26,4},
        {2,0,1520,2135,-3566,-3822,1203,1357,51,6},
        {2,0,1648,2007,2258,2438,1203,1408,26,8,1674,1981},
        {2,2,-460,51,1741,3789,1203,2253,51,41},
        {2,2,-409,0,2544,-1091,3174,5018,51,72},
        {3,0,-2841,-2482,3200,3277,-1381,-1279,26,4},
        {3,2,3328,3635,-2047,-1868,-1279,-1074,26,8},
        {3,2,3328,3635,-3276,-3455,-1279,-1074,26,8},
        {3,2,-1535,-1228,1766,1587,-1279,-1074,26,8},
    };
    for(unsigned flight=0;flight<sizeof flights/sizeof flights[0];flight++) {
        const SmbCastleFlight* f=&flights[flight];
        if(f->area!=gCurrentArea->index)continue;
        int axis=f->axis, across=2-axis;
        const float left=f->left*.1f,right=f->right*.1f;
        const float first=f->first*.1f,top=f->top*.1f;
        const float bottom=f->bottom*.1f,height=f->height*.1f;
        const float direction=top>first?1.f:-1.f;
        const float base=first-f->step_depth*.1f*direction;
        const float left_slope=f->top_left?(f->top_left*.1f-left)/(top-first):0.f;
        const float right_slope=f->top_right?(f->top_right*.1f-right)/(top-first):0.f;
        const float edge_tolerance=(f->top_left||f->top_right)?.12f:.01f;
        unsigned risers[144],found=0,expected=f->count*2;
        for(unsigned i=0;i<count;i++) {
            SmbSurface* s=&surfaces[i];
            if((s->type!=SURFACE_DEFAULT&&s->type!=SURFACE_INSTANT_WARP_1B)||
               s->flags||fabsf(s->normal[across])>.001f||fabsf(s->normal[1])>.001f||
               s->normal[axis]*direction>-.999f)continue;
            float low=s->vertices[1],high=low;
            int matches=1;
            for(unsigned j=0;j<9;j+=3) {
                const float* p=s->vertices+j;
                float offset=p[axis]-first;
                if((fabsf(p[across]-left-offset*left_slope)>edge_tolerance&&
                    fabsf(p[across]-right-offset*right_slope)>edge_tolerance)||
                   (p[axis]-first)*direction<-.01f||(top-p[axis])*direction<-.01f)matches=0;
                low=fminf(low,p[1]);high=fmaxf(high,p[1]);
            }
            if(!matches||low<bottom-.01f||high>height+.01f||high-low<2.49f||high-low>2.61f)continue;
            if(found==expected){found=0;break;}
            risers[found++]=i;
        }
        if(found!=expected)continue;
        for(unsigned i=0;i<found;i++)surfaces[risers[i]].flags=1;
        const float corners[4][3]={
            {left+(base-first)*left_slope,bottom,base},
            {right+(base-first)*right_slope,bottom,base},
            {right+(top-first)*right_slope,height,top},
            {left+(top-first)*left_slope,height,top}
        };
        const unsigned triangles[2][3]={{0,1,2},{0,2,3}};
        int reverse=axis==2?direction>0.f:direction<0.f;
        float run=fabsf(top-base),rise=height-bottom,length=hypotf(run,rise);
        for(unsigned i=0;i<2;i++) {
            SmbSurface* s=&surfaces[risers[i]];
            for(unsigned j=0;j<3;j++) {
                const float* corner=corners[triangles[i][reverse&&j?3-j:j]];
                s->vertices[3*j+across]=corner[0];
                s->vertices[3*j+1]=corner[1];
                s->vertices[3*j+axis]=corner[2];
            }
            s->normal[across]=0.f;s->normal[1]=run/length;s->normal[axis]=-direction*rise/length;
            s->type=SURFACE_DEFAULT;s->flags=SMB_SURFACE_NO_LEDGE;
        }
    }
}

/* The key-door spiral uses wedge treads. A straight bevel on each riser
 * breaks contact at its ends and makes walking alternate with short falls. */
static void smb_castle_spiral_triangle(SmbSurface* surface,const float* a,const float* b,const float* c) {
    Vec3f ab,ac,normal;
    for(unsigned k=0;k<3;k++){ab[k]=b[k]-a[k];ac[k]=c[k]-a[k];}
    vec3f_set(normal,ab[1]*ac[2]-ab[2]*ac[1],ab[2]*ac[0]-ab[0]*ac[2],ab[0]*ac[1]-ab[1]*ac[0]);
    if(normal[1]<0) {
        const float* swap=b;b=c;c=swap;
        for(unsigned k=0;k<3;k++)normal[k]=-normal[k];
    }
    float length=sqrtf(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]);
    memcpy(surface->vertices,a,sizeof(Vec3f));
    memcpy(surface->vertices+3,b,sizeof(Vec3f));
    memcpy(surface->vertices+6,c,sizeof(Vec3f));
    for(unsigned k=0;k<3;k++)surface->normal[k]=normal[k]/length;
    surface->type=SURFACE_DEFAULT;
    surface->flags=SMB_SURFACE_NO_LEDGE;
}
static int smb_castle_spiral_center(const float* point) {
    return fabsf(point[0]+127.9f)<.01f&&fabsf(point[2]-174.1f)<.01f;
}
static void smb_castle_key_spiral(SmbSurface* surfaces,unsigned count,SmbSurface* extra) {
    enum { riser_count=23 };
    Vec3f edge[riser_count+2]={{-76.7f,61.4f,174.1f}};
    unsigned risers[riser_count][2], tread[riser_count+1];
    unsigned matches[riser_count]={0};
    float tread_height[riser_count+1]={61.4f};
    for(unsigned i=0;i<count;i++) {
        const SmbSurface* s=&surfaces[i];
        if(s->type!=SURFACE_DEFAULT||s->flags||fabsf(s->normal[1])>.001f)continue;
        const float* outside=NULL;
        unsigned center=0;
        float low=121,high=61;
        for(unsigned v=0;v<9;v+=3) {
            const float* p=s->vertices+v;
            low=fminf(low,p[1]);high=fmaxf(high,p[1]);
            if(smb_castle_spiral_center(p))center++;else outside=p;
        }
        if(!center||!outside||low<61.39f||high>120.31f||high-low<2.49f||high-low>2.61f||
           fabsf(hypotf(outside[0]+127.9f,outside[2]-174.1f)-51.2f)>.35f)continue;
        int step=(int)lroundf((low-61.4f)/2.56f);
        if(step<0||step>=riser_count||matches[step]>=2)return;
        risers[step][matches[step]++]=i;
        vec3f_set(edge[step+1],outside[0],(low+high)*.5f,outside[2]);
        tread_height[step+1]=high;
    }
    for(unsigned i=0;i<riser_count;i++)if(matches[i]!=2)return;
    vec3f_set(edge[riser_count+1],edge[0][0],120.3f,edge[0][2]);
    /* Verify the whole flight before changing any original surface. */
    for(unsigned step=0;step<=riser_count;step++) {
        float height=tread_height[step];
        tread[step]=count;
        for(unsigned i=0;i<count;i++) {
            const SmbSurface* s=&surfaces[i];
            if(s->type!=SURFACE_DEFAULT||s->flags||s->normal[1]<.999f)continue;
            unsigned covered=0;
            for(unsigned v=0;v<9;v+=3) {
                const float* p=s->vertices+v;
                if(fabsf(p[1]-height)>.01f)break;
                if(smb_castle_spiral_center(p))covered|=1;
                if(hypotf(p[0]-edge[step][0],p[2]-edge[step][2])<.01f)covered|=2;
                if(hypotf(p[0]-edge[step+1][0],p[2]-edge[step+1][2])<.01f)covered|=4;
            }
            if(covered==7){tread[step]=i;break;}
        }
        if(tread[step]==count)return;
    }
    for(unsigned step=0;step<=riser_count;step++) {
        const float* a=edge[step];const float* b=edge[step+1];
        /* At the hub the tread narrows to a point. Keep full coverage there
         * while spreading the rise over the entire step in the walking lane. */
        Vec3f inner_a={-127.9f+(a[0]+127.9f)*.27f,a[1],174.1f+(a[2]-174.1f)*.27f};
        Vec3f inner_b={-127.9f+(b[0]+127.9f)*.27f,b[1],174.1f+(b[2]-174.1f)*.27f};
        Vec3f hub={-127.9f,tread_height[step],174.1f};
        SmbSurface* strip_a=step<riser_count?&surfaces[risers[step][0]]:&extra[0];
        SmbSurface* strip_b=step<riser_count?&surfaces[risers[step][1]]:&extra[1];
        smb_castle_spiral_triangle(strip_a,inner_a,a,b);
        smb_castle_spiral_triangle(strip_b,inner_a,b,inner_b);
        smb_castle_spiral_triangle(&surfaces[tread[step]],hub,inner_a,inner_b);
    }
    if(getenv("SMB_SMOKE")) {
        static int logged;
        if(!logged++)fprintf(stderr,"SMB CASTLE KEY SPIRAL joined=%u\n",riser_count+1);
    }
}

/* The front wall of the starting block extends through the walkable
 * ramp connecting it to the lower platform. Keep both outer shoulders. */
static void smb_bitfs_entry_seam(SmbSurface* surfaces,unsigned count,SmbSurface* extra) {
    unsigned wall[2],found=0;
    for(unsigned i=0;i<count;i++) {
        SmbSurface* s=&surfaces[i];
        if(s->flags||s->type!=SURFACE_DEFAULT||s->normal[0]<.999f)continue;
        unsigned j=0;
        for(;j<9;j+=3) {
            const float* p=&s->vertices[j];
            if(fabsf(p[0]+706.5f)>.01f||
               (fabsf(p[1]+276.4f)>.01f&&fabsf(p[1]+307.1f)>.01f)||
               (fabsf(p[2]+51.1f)>.01f&&fabsf(p[2]-51.2f)>.01f))break;
        }
        if(j!=9)continue;
        if(found==2)return;
        wall[found++]=i;
    }
    if(found!=2)return;
    static const float spans[2][2]={{-51.1f,-30.6f},{30.7f,51.2f}};
    for(unsigned i=0;i<2;i++) {
        float left=spans[i][0],right=spans[i][1];
        SmbSurface* original=&surfaces[wall[i]];
        const float a[9]={-706.5f,-276.4f,right,-706.5f,-307.1f,right,-706.5f,-307.1f,left};
        const float b[9]={-706.5f,-276.4f,right,-706.5f,-307.1f,left,-706.5f,-276.4f,left};
        extra[i]=*original;
        memcpy(original->vertices,a,sizeof a);
        memcpy(extra[i].vertices,b,sizeof b);
    }
}

/* The orange deck runs below two adjacent stone edges. Connect only the
 * part of each edge covered by the deck, and keep the slope over the deck. */
static void smb_bitfs_sliding_board(const struct Object* deck,SmbSurface* surfaces,unsigned count,
                                  SmbSurface* docking) {
    const float near_z=deck->oPosZ-188.f,far_z=deck->oPosZ+179.f;
    const float min_x=deck->oPosX-361.f,max_x=deck->oPosX+355.f;
    const float deck_height=deck->oPosY+109.f;
    const float stone_edges[2]={922.f,1741.f};
    const unsigned indices[2][3]={{0,1,2},{0,2,3}};
    for(unsigned edge=0;edge<2;edge++) {
        float lip=stone_edges[edge],direction=edge==0?1.f:-1.f;
        float landing=edge==0?fminf(lip+128.f,max_x):fmaxf(lip-128.f,min_x);
        if((edge==0?min_x>lip+2.f:max_x<lip-2.f)||(landing-lip)*direction<104.f)continue;
        SmbSurface* walls[2];
        unsigned found=0;
        for(unsigned j=0;j<count;j++) {
            SmbSurface* wall=&surfaces[j];
            if(wall->type!=SURFACE_DEFAULT||wall->flags||wall->normal[0]*direction<.999f)continue;
            unsigned k=0;
            for(;k<9;k+=3) {
                const float* p=wall->vertices+k;
                if(fabsf(p[0]-lip*.1f)>.01f||
                   (fabsf(p[1]-30.7f)>.01f&&fabsf(p[1]-41.f)>.01f)||
                   (fabsf(p[2]-10.2f)>.01f&&fabsf(p[2]-51.2f)>.01f))break;
            }
            if(k!=9)continue;
            if(found==2){found=0;break;}
            walls[found++]=wall;
        }
        if(found!=2)continue;
        const float corners[4][3]={
            {lip-direction,410.f,near_z},{lip-direction,410.f,far_z},
            {landing,deck_height,far_z},{landing,deck_height,near_z}
        };
        for(unsigned j=0;j<2;j++) {
            SmbSurface* ramp=&docking[edge*4+j];
            for(unsigned k=0;k<3;k++) {
                const float* p=corners[indices[j][edge==1&&k?3-k:k]];
                for(unsigned d=0;d<3;d++)ramp->vertices[3*k+d]=p[d]*.1f;
            }
            Vec3f a,b;
            for(unsigned k=0;k<3;k++){a[k]=ramp->vertices[3+k]-ramp->vertices[k];b[k]=ramp->vertices[6+k]-ramp->vertices[k];}
            vec3f_cross(ramp->normal,a,b);
            vec3f_normalize(ramp->normal);
            ramp->type=SURFACE_DEFAULT;
            ramp->flags=SMB_SURFACE_NO_LEDGE;
        }
        /* The upright face would catch an ECB as soon as its feet move down
         * the ramp. Keep its two shoulders outside the docked deck's width. */
        const float shoulders[2][2]={{10.2f,near_z*.1f},{far_z*.1f,51.2f}};
        for(unsigned side=0;side<2;side++) {
            float start=shoulders[side][0],end=shoulders[side][1];
            const float corners[4][3]={
                {lip*.1f,30.7f,start},{lip*.1f,41.f,start},
                {lip*.1f,41.f,end},{lip*.1f,30.7f,end}
            };
            for(unsigned j=0;j<2;j++) {
                SmbSurface* wall=side?&docking[edge*4+2+j]:walls[j];
                wall->type=SURFACE_DEFAULT;
                wall->flags=0;
                vec3f_set(wall->normal,direction,0.f,0.f);
                for(unsigned k=0;k<3;k++)memcpy(wall->vertices+3*k,corners[indices[j][edge==1&&k?3-k:k]],sizeof(Vec3f));
            }
        }
    }
}

/* These decks are scaled vertically by their behavior, so rigid platform
 * displacement does not move a rider with their collision surface. */
static void smb_bitfs_scaling_deck(struct MarioState* m,SmbInput* cmd) {
    if(gCurrLevelNum!=LEVEL_BITFS||!active||smb_attached()||
       (cmd->flags&(1|SMB_ENV_LAVA_BOUNCE|SMB_ENV_BULLY_SHOVE)))return;
    float x=snapshot.x*10.f,y=snapshot.y*10.f,z=snapshot.z*10.f;
    struct Surface* floor=NULL;
    float top=find_floor(x,y+36.f,z,&floor);
    struct Object* o=floor?floor->object:NULL;
    if(!o||o->behavior!=segmented_to_virtual(bhvSquishablePlatform)||floor->normal.y<.60f)return;
    float scale=o->header.gfx.scale[1];
    float prev_scale=.7f+.3f*sins(o->oPlatformTimer-0x100);
    if(scale<=0.f)return;
    float previous_top=o->oPosY+(top-o->oPosY)*prev_scale/scale;
    float lift=top-previous_top;
    float correction=0.f;
    if(snapshot.grounded&&m->marioObj->platform==o&&fabsf(y-previous_top)<6.f) {
        correction=top+.05f-y;
    } else if(!snapshot.grounded&&snapshot.vy<.2f&&lift>0.f&&
              y>=previous_top-.5f&&y<=top+.05f) {
        /* The deck crossed the feet while it rose between native ticks. Put
         * the feet just above the new plane so the usual landing can run. */
        correction=top+.08f-y;
    }
    if(fabsf(correction)<.01f||fabsf(correction)>fabsf(lift)+6.f)return;
    cmd->flags|=2;
    cmd->y=correction*.1f;
    if(getenv("SMB_SMOKE")&&getenv("SMB_PLATFORM_TRACE"))
        fprintf(stderr,"SMB SCALING DECK motion=%u grounded=%u top=%.3f old=%.3f correction=%.3f\n",
                snapshot.motion,snapshot.grounded,top,previous_top,correction);
}

/* The two halves of the mine use different layers. Keep the cutout on
 * the billboard and scope fog to each display list, including the spikes. */
static void smb_mine_fog(struct GraphNode* first,int arena){
    static Gfx list[3][2][24];
    if(!first)return;
    struct GraphNode* p=first;
    do{
        if(p->type==GRAPH_NODE_TYPE_DISPLAY_LIST){
            struct GraphNodeDisplayList* node=(struct GraphNodeDisplayList*)p;
            int alpha=(p->flags>>8)==LAYER_ALPHA;
            Gfx* head=list[arena][alpha];
            if(node->displayList!=head&&node->displayList){
                Gfx* dl=head;
                gDPPipeSync(dl++);
                gDPSetCycleType(dl++,G_CYC_2CYCLE);
                if(alpha){gDPSetRenderMode(dl++,G_RM_FOG_SHADE_A,G_RM_AA_ZB_TEX_EDGE2);}
                else {gDPSetRenderMode(dl++,G_RM_FOG_SHADE_A,G_RM_AA_ZB_OPA_SURF2);}
                if(arena==0){
                    gDPSetFogColor(dl++,10,30,20,255);
                    gSPFogFactor(dl++,0x10AA,0xF056);
                }else if(arena==1){
                    gDPSetFogColor(dl++,200,50,0,255);
                    gSPFogPosition(dl++,960,1000);
                }else{
                    /* Sky has an unfogged platform and cool green horizon. */
                    gDPSetFogColor(dl++,14,48,55,255);
                    gSPFogPosition(dl++,976,1000);
                }
                gSPSetGeometryMode(dl++,G_FOG);
                gSPDisplayList(dl++,node->displayList);
                gDPPipeSync(dl++);
                gSPClearGeometryMode(dl++,G_FOG);
                gDPSetCycleType(dl++,G_CYC_1CYCLE);
                if(alpha){gDPSetRenderMode(dl++,G_RM_AA_ZB_TEX_EDGE,G_RM_NOOP2);}
                else {gDPSetRenderMode(dl++,G_RM_AA_ZB_OPA_SURF,G_RM_NOOP2);}
                gSPEndDisplayList(dl++);
                node->displayList=head;
                if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB MINE FOG arena=%d alpha=%d\n",arena,alpha);
            }
        }
        if(p->children)smb_mine_fog(p->children,arena);
        p=p->next;
    }while(p&&p!=first);
}
static int publish_world(void) {
    int arena=gCurrLevelNum==LEVEL_BOWSER_1?0:gCurrLevelNum==LEVEL_BOWSER_2?1:gCurrLevelNum==LEVEL_BOWSER_3?2:-1;
    if(arena>=0)for(int i=0;i<OBJECT_POOL_CAPACITY;i++){
        struct Object* mine=&gObjectPool[i];
        if((mine->activeFlags&ACTIVE_FLAG_ACTIVE)&&mine->behavior==segmented_to_virtual(bhvBowserBomb)){
            smb_mine_fog(mine->header.gfx.sharedChild,arena);
            break;
        }
    }
    if(!embedded_world||!gCurrentArea||gSurfacesAllocated<=0)return 0;
    enum {CAPACITY=4095};
    unsigned revision=(world_generation<<16)|((unsigned)gCurrLevelNum<<8)|(unsigned)gCurrentArea->index;
    static unsigned previous_revision=UINT32_MAX;
    static SmbSurface surfaces[CAPACITY];
    static struct Object* owner[CAPACITY];static unsigned ordinal[CAPACITY];
    extern s32 gNumStaticSurfaces;
    if(previous_revision!=revision){memset(owner,0,sizeof owner);previous_revision=revision;}
    int bitfs=gCurrLevelNum==LEVEL_BITFS&&gCurrentArea->index==1;
    int key_spiral=gCurrLevelNum==LEVEL_CASTLE&&gCurrentArea->index==2;
    unsigned available=CAPACITY-(bitfs?10u:key_spiral?2u:0u);
    /* Keep dynamic surface IDs stable as each fighter leaves their pad. */
    if(royale.state && !bitfs && !key_spiral)available-=2*SMB_ROYALE_SEATS;
    if((unsigned)gNumStaticSurfaces>available){fprintf(stderr,"SMB HOST FAIL static surface budget\n");exit(2);}
    for(unsigned i=0;i<CAPACITY;i++){memset(&surfaces[i],0,sizeof surfaces[i]);surfaces[i].flags=1;}
    /* Frozen host objects can publish their same collision model repeatedly.
     * Keep one identical triangle per owner, retaining stable unique ordinals. */
    struct Surface* seen[8192]={0};unsigned owner_count[OBJECT_POOL_CAPACITY+1]={0},duplicates=0;
    unsigned stairs[128],stair_count=0;
    struct Object* sliding_deck=NULL;
    for(unsigned i=0;i<(unsigned)gSurfacesAllocated;i++) {
        struct Surface* a=&sSurfacePool[i];unsigned slot=i;
        if(i>=(unsigned)gNumStaticSurfaces) {
            unsigned hash=(unsigned)((uintptr_t)a->object>>4)^a->type;
            for(int k=0;k<3;k++){hash=(hash^(unsigned)a->vertex1[k])*16777619u;hash=(hash^(unsigned)a->vertex2[k])*16777619u;hash=(hash^(unsigned)a->vertex3[k])*16777619u;}
            unsigned bucket=hash&8191,probe=0;
            while(seen[bucket]&&!smb_surface_equal(seen[bucket],a)&&++probe<8192)bucket=(bucket+1)&8191;
            if(probe==8192){fprintf(stderr,"SMB HOST FAIL unique dynamic surface budget\n");exit(2);}
            if(seen[bucket]){duplicates++;continue;}seen[bucket]=a;
            unsigned object_index=a->object>=gObjectPool&&a->object<gObjectPool+OBJECT_POOL_CAPACITY?(unsigned)(a->object-gObjectPool)+1:0;
            unsigned n=owner_count[object_index]++;
            for(slot=gNumStaticSurfaces;slot<available;slot++)if(owner[slot]==a->object&&ordinal[slot]==n)break;
            if(slot==available)for(slot=gNumStaticSurfaces;slot<available;slot++)if(!owner[slot]||!(owner[slot]->activeFlags&ACTIVE_FLAG_ACTIVE))break;
            if(slot==available){fprintf(stderr,"SMB HOST FAIL dynamic surface budget static=%d total=%d ordinal=%u object=%p\n",gNumStaticSurfaces,gSurfacesAllocated,n,(void*)a->object);exit(2);}
            owner[slot]=a->object;ordinal[slot]=n;
            if(bitfs&&a->object&&a->object->behavior==segmented_to_virtual(bhvSlidingPlatform2)&&
               ((a->object->oBehParams>>16)&0x380)==0x180)sliding_deck=a->object;
        }
        SmbSurface* b=&surfaces[slot];
        for(int j=0;j<3;j++){b->vertices[j]=a->vertex1[j]*.1f;b->vertices[3+j]=a->vertex2[j]*.1f;b->vertices[6+j]=a->vertex3[j]*.1f;b->normal[j]=j==0?a->normal.x:j==1?a->normal.y:a->normal.z;}
        b->type=(unsigned short)a->type;b->flags=smb_host_surface_flags(a);
        if(a->object&&a->object>=gObjectPool&&a->object<gObjectPool+OBJECT_POOL_CAPACITY)
            b->flags|=((unsigned)(a->object-gObjectPool)+1u)<<8;
        if(gCurrLevelNum==LEVEL_BITS&&a->type==SURFACE_NOT_SLIPPERY&&a->normal.y>.20f&&a->normal.y<.64f)
            b->flags|=64u|SMB_SURFACE_NO_LEDGE;
        if(stair_count<128&&smb_castle_basement_tread(a))stairs[stair_count++]=slot;
    }
    if(stair_count>=90&&stair_count<128){
        for(unsigned i=0;i<stair_count;i++)surfaces[stairs[i]].flags|=1;
        smb_castle_basement_ramp(&surfaces[stairs[0]],&surfaces[stairs[1]]);
    }
    smb_castle_tiled_stairs(surfaces,gNumStaticSurfaces);
    if(key_spiral)smb_castle_key_spiral(surfaces,gNumStaticSurfaces,surfaces+available);
    if(bitfs)smb_bitfs_entry_seam(surfaces,gNumStaticSurfaces,surfaces+available);
    if(sliding_deck)smb_bitfs_sliding_board(sliding_deck,surfaces,gNumStaticSurfaces,surfaces+available+2);
    if(duplicates&&getenv("SMB_SMOKE")){static unsigned logged;if(logged++<3)fprintf(stderr,"SMB WORLD DUPLICATES removed=%u geometry=identical owners=preserved\n",duplicates);}
    if(royale.state==R_INTRO||royale.state==R_FIGHT||royale.state==R_BOSS){
        for(unsigned i=0;i<SMB_ROYALE_SEATS;i++)if(royale.platforms&(1u<<i)){
            const float* p=royale.start[i];
            float x=p[0],y=p[1],z=p[2],r=R_PAD_HALF;
            float a[]={x-r,y,z-r},b[]={x+r,y,z-r},c[]={x+r,y,z+r},d[]={x-r,y,z+r};
            smb_castle_spiral_triangle(&surfaces[available+i*2],a,b,c);
            smb_castle_spiral_triangle(&surfaces[available+i*2+1],a,c,d);
        }
    }
    if(embedded_decks){
        static SmbDeckPose poses[OBJECT_POOL_CAPACITY+1];
        for(unsigned k=1;k<=OBJECT_POOL_CAPACITY;k++){
            struct Object* o=&gObjectPool[k-1];
            poses[k].valid=0;
            if(owner_count[k]&&!o->oFaceAnglePitch&&!o->oFaceAngleRoll)
                poses[k]=(SmbDeckPose){o->oPosX*.1f,o->oPosY*.1f,o->oPosZ*.1f,(s16)o->oFaceAngleYaw,1};
        }
        embedded_decks(poses,OBJECT_POOL_CAPACITY+1,revision);
    }
    int result=embedded_world(surfaces,CAPACITY,revision);
    if(result<0){fprintf(stderr,"SMB HOST FAIL world update=%d\n",result);exit(2);}
    return result;
}
static int smb_castle_hub_level(int level) {
    return level==LEVEL_CASTLE||level==LEVEL_CASTLE_GROUNDS||level==LEVEL_CASTLE_COURTYARD;
}

static void smb_reset_castle_return_damage(void) {
    static int previous_level;
    int level=gCurrLevelNum;
    if(level<=0||!gCurrentArea||level==previous_level)return;
    if(previous_level>0&&!smb_castle_hub_level(previous_level)&&smb_castle_hub_level(level)&&
       embedded_health&&!embedded_health(-1000.f,0,0)) {
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB CASTLE DAMAGE RESET from=%d to=%d before=%.2f\n",
            previous_level,level,snapshot.percent);
        snapshot.percent=0.f;
    }
    previous_level=level;
}
#include "sm64_npcs.inc"
static void r_earn(unsigned seat,int value,int red,int mushroom);
static SmbRoyaleFrame battle;
static int smb_snowman_burning_water(const struct Surface* floor) {
    return gCurrLevelNum==LEVEL_SL&&floor&&floor->type==SURFACE_BURNING&&
           floor->normal.y>.99f&&floor->vertex1[1]==952&&
           floor->vertex2[1]==952&&floor->vertex3[1]==952;
}
#include "sm64_npc_environment.inc"
static int smb_gust_overlap(struct Object* wind,float x0,float y0,float z0,float radius,float height) {
    float dx=wind->oForwardVel*sins(wind->oMoveAngleYaw);
    float dz=wind->oForwardVel*coss(wind->oMoveAngleYaw);
    float x=x0-wind->oPosX,z=z0-wind->oPosZ;
    float length=dx*dx+dz*dz;
    float t=length>0.f?fmaxf(0.f,fminf(1.f,-(x*dx+z*dz)/length)):0.f;
    float bottom=wind->oPosY-t*wind->oVelY-wind->hitboxDownOffset;
    if(hypotf(x+t*dx,z+t*dz)>wind->hitboxRadius+radius||
       bottom>y0+height||
       bottom+wind->hitboxHeight<y0)return 0;
    return 1;
}

/* One sample per world tick. Use each fighter's own floor, even when
 * the fighter is a CPU or the secondary Ice Climber. */
static void smb_course_wind(unsigned seat,unsigned sub,const SmbFighterState* actor,int eligible) {
    static struct {unsigned generation,tick;float speed;} history[SMB_ROYALE_SEATS][2];
    typeof(history[0][0])* h=&history[seat][sub];
    if(!eligible||!embedded_actor_wind){h->speed=0;return;}
    float x=actor->position[0]*10,y=actor->position[1]*10,z=actor->position[2]*10;
    struct Surface* floor=NULL;
    find_floor(x,y+20.f,z,&floor);
    float dx=0,dz=0;
    if(floor&&floor->type==SURFACE_HORIZONTAL_WIND){
        s16 angle=(s16)((unsigned)floor->force*256u);
        if(h->generation!=world_generation||h->tick+1!=gGlobalTimer)h->speed=0;
        h->generation=world_generation;h->tick=gGlobalTimer;
        h->speed=actor->grounded?3.2f+(gGlobalTimer%4):fminf(20.f,h->speed+1.2f);
        dx=h->speed*sins(angle);dz=h->speed*coss(angle);
    }else h->speed=0;
    /* Adventure's lead already receives the stock blown-away action. */
    if((royale.state||seat||sub)&&(gCurrLevelNum==LEVEL_SL||gCurrLevelNum==LEVEL_TTM)){
        for(unsigned j=0;j<OBJECT_POOL_CAPACITY;j++){
            struct Object* w=&gObjectPool[j];
            if(!(w->activeFlags&ACTIVE_FLAG_ACTIVE)||w->behavior!=segmented_to_virtual(bhvStrongWindParticle)||
               w->oIntangibleTimer||w->oInteractType!=INTERACT_STRONG_WIND||w->oTimer<1||w->oTimer>15||
               !smb_gust_overlap(w,x,y,z,40,150))continue;
            dx+=32.f*sins(w->oMoveAngleYaw);dz+=32.f*coss(w->oMoveAngleYaw);
            break;
        }
    }
    float reach=hypotf(dx,dz);
    if(reach<.01f)return;
    struct WallCollisionData wall={0};
    wall.x=x+dx;wall.y=y;wall.z=z+dz;wall.offsetY=50.f;wall.radius=30.f;
    if(find_wall_collisions(&wall)){
        dx=fmaxf(-reach,fminf(reach,wall.x-x));dz=fmaxf(-reach,fminf(reach,wall.z-z));
    }
    if(embedded_actor_wind(seat,sub,dx*.1f,dz*.1f)&&getenv("SMB_SMOKE")&&getenv("SMB_R_WIND_TEST"))
        fprintf(stderr,"SMB COURSE WIND seat=%u cpu=%d dx=%.2f dz=%.2f\n",seat,
                !!(royale.state&&!(royale.people&(1u<<seat))),dx,dz);
}
#include "sm64_npc_water.inc"
#include "sm64_stage_starts.inc"
int smb_host_recommended_course(void) {
    const char* stage=getenv("SMB_START_STAGE");
    return embedded_step&&stage&&atoi(stage)>=0&&atoi(stage)<27&&
        gCurrCourseNum>=COURSE_BOB&&gCurrCourseNum<=COURSE_STAGES_MAX;
}
int smb_host_star_exit_destination(s16* level,s16* area,s16* node) {
    if(smb_pause_exit_pending){smb_pause_exit_pending=0;return 0;}
    if(!smb_host_recommended_course())return 0;
    const SmbStageStart* start=&stage_starts[gCurrCourseNum+2];
    *level=start->level;*area=start->area;*node=start->node;
    /* The castle's landing/save dialog is skipped. Commit the real collected
     * star before unloading, and end the fighter's victory state explicitly. */
    save_file_do_save(gCurrSaveFileNum-1);
    if(embedded_celebrate){float p[3]={snapshot.x,snapshot.y,snapshot.z};embedded_celebrate(0,p);}
    active=0;world_carry=0;native_grab_target=NULL;world_generation++;
    fprintf(stderr,"SMB STAGE STAR EXIT course=%d flags=%02x saved=1 selector=1\n",gCurrCourseNum,save_file_get_star_flags(gCurrSaveFileNum-1,gCurrCourseNum-1));
    return 1;
}
/* Called only between complete SM64 frames; both engines pause in the picker.
 * Cutscenes/carrying/death finish before a queued request is serviced. */
unsigned smb_host_castle_ticks(void){return frames;}
int smb_host_castle_hint(void){return character_menu_open!=3&&smb_host_castle_available();}
int smb_host_castle_available(void) {
    struct MarioState* m=gMarioState;
    return m&&m->area&&gCurrLevelNum==LEVEL_CASTLE&&m->area->index==1&&active&&snapshot.grounded&&
        sDelayedWarpOp==WARP_OP_NONE&&!gWarpTransition.isActive&&
        m->health>=0x100&&!world_carry&&!m->heldObj&&!cannon_pending&&get_dialog_id()==-1&&
        m->floor&&m->floor->type==SURFACE_LOOK_UP_WARP&&fabsf(m->pos[1]-m->floorHeight)<15;
}
int smb_host_castle_requirement(void) {
#ifdef SMB_COOP_CAMPAIGN
    return gLevelValues.wingCapLookUpReq;
#else
    return 10;
#endif
}
int smb_host_castle_enter(void) {
    if(!smb_host_castle_available())return -1;
    int stars=save_file_get_total_star_count(gCurrSaveFileNum-1,COURSE_MIN-1,COURSE_MAX-1);
    if(!smb_host_castle_can_enter())return -2;
    /* Use the area's original F2 route, including any prepared custom level. */
    if(level_trigger_warp(gMarioState,WARP_OP_UNKNOWN_01)<=0||sDelayedWarpOp!=WARP_OP_UNKNOWN_01)return -3;
    character_menu_requested=0;
    fprintf(stderr,"SMB CASTLE LIGHT original_warp=F2 stars=%d\n",stars);return 0;
}
int smb_host_castle_can_enter(void) {
    /* Original entrance condition: earned stars in the active save. The wing
     * switch is a reward inside, so requiring that flag would lock first entry. */
    return smb_host_castle_available()&&save_file_get_total_star_count(gCurrSaveFileNum-1,COURSE_MIN-1,COURSE_MAX-1)>=smb_host_castle_requirement();
}
int smb_host_change_menu_ready(void) {
    if(smb_pause_css){
        character_menu_open=smb_pause_css;smb_pause_css=0;
        character_menu_requested=round_input_pending=0;
        return character_menu_open;
    }
    if(royale.state){
        character_menu_requested=0;
        if(royale.menu){royale.menu=0;character_menu_open=4;return 4;}
        return 0;
    }
    struct MarioState* m=gMarioState;
    if(gCurrLevelNum==LEVEL_CASTLE&&sDelayedWarpOp==WARP_OP_UNKNOWN_01) {
        if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_REOPEN_TEST")) {
            smb_host_change_menu_request();
            fprintf(stderr,"SMB CASTLE WARP GATE requested=%d\n",character_menu_requested);
        }
        character_menu_requested=0;
        return 0;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_SCENARIO")&&!strcmp(getenv("SMB_SCENARIO"),"character-switch")) {
        static unsigned test;
        static const char* names[]={"sonic","bowser","sheik","iceclimbers","gamewatch","link","link","fox"};
        static const char* outfits[]={"6","3","4","2","3","4","0","2"};
        if(test<8&&frames>=80+test*100) {
            setenv("SMB_SWITCH_TEST_NAME",names[test],1);setenv("SMB_SWITCH_TEST_COSTUME",outfits[test],1);
            setenv("SMB_SWITCH_TEST_CANCEL",test==7?"1":"0",1);
            if(test%2){SDL_Event event={0};event.type=SDL_CONTROLLERBUTTONDOWN;event.cbutton.button=SDL_CONTROLLER_BUTTON_BACK;SDL_PushEvent(&event);}
            else smb_host_key(SDL_SCANCODE_F6,1);
            test++;
        }
    }
    if(!character_menu_requested||!embedded_switch||!m||!m->marioObj||!active||m->health<0x100||world_carry||m->heldObj||cannon_pending||
       (m->action&ACT_GROUP_MASK)==ACT_GROUP_CUTSCENE||(m->action&ACT_GROUP_MASK)==ACT_GROUP_AUTOMATIC||
       !m->floor||m->floor->type==SURFACE_DEATH_PLANE||m->floor->normal.y<.05f)return 0;
    int result=character_menu_requested;character_menu_requested=0;
    if(result==1){if(!smb_host_castle_available())return 0;result=3;}
    character_menu_open=result;round_input_pending=0;return result;
}
void smb_host_change_menu_closed(void) {
    character_menu_open=0;round_input_pending=0;
    memset(host_keys,0,sizeof host_keys);controller_buttons=0;controller_look[0]=controller_look[1]=0;character_input_latch=1;
    host_keys[SDL_SCANCODE_F8]=SDL_GetKeyboardState(NULL)[SDL_SCANCODE_F8]!=0;
    if(gPlayer1Controller){gPlayer1Controller->buttonDown=0;gPlayer1Controller->buttonPressed=0;}
    if(gPlayer3Controller){gPlayer3Controller->buttonDown=0;gPlayer3Controller->buttonPressed=0;}
}
int smb_host_change_character(unsigned character,unsigned costume,const char* name) {
    struct MarioState* m=gMarioState;
    if(character_menu_open!=5&&(character_menu_open!=3||!smb_host_castle_available()))return -1;
    if(!m||!m->area||!m->floor)return -1;
    if(!embedded_switch||!embedded_costumes||costume>=embedded_costumes(character)||embedded_switch(character,costume))return -1;
    /* Native replacement is queued until its coroutine resumes. Place the
     * new fighter just above this floor, without a respawn waiting platform. */
    m->pos[1]=m->floorHeight+3;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;
    set_mario_action(m,ACT_FREEFALL,0);m->invincTimer=60;
    active=0;respawn_pending=0;host_dead=0;cannon_pending=0;world_carry=0;native_grab_target=NULL;
    character_changed_at=frames;
    camera_ready=0;last_motion=last_hitboxes=UINT32_MAX;
    char value[16];snprintf(value,sizeof value,"%u",costume);setenv("SMB_PLAYER_COSTUME",value,1);
    setenv("MELEE3D_NATIVE_CHARACTER",name,1);
    fprintf(stderr,"SMB SWITCH CONFIRM character=%s external=%u costume=%u level=%d coins=%d stars=%d lives=%d wave=%u defeated=%u free_respawn=1\n",name,character,costume,gCurrLevelNum,m->numCoins,m->numStars,m->numLives,encounter_wave,encounter_defeated);
    return 0;
}
int smb_host_pole_entry(struct MarioState*,struct Object*);
#include "sm64_scenarios.inc"
#include "sm64_interaction_scenarios.inc"
#include "sm64_finish_scenarios.inc"
#include "sm64_swim_control_scenarios.inc"
#include "sm64_air_scenarios.inc"
#include "sm64_round_scenarios.inc"
static int smb_slide_course(void) {
    int area=gMarioState&&gMarioState->area?gMarioState->area->index:0;
    return (gCurrLevelNum==LEVEL_CCM&&area==2)||(gCurrLevelNum==LEVEL_PSS&&area==1)||(gCurrLevelNum==LEVEL_TTM&&area>=2&&area<=4);
}
static float smb_slide_factor(float weight,float width) {
    if(!isfinite(weight)||weight<20||weight>300)weight=100;
    if(!isfinite(width)||width<2||width>100)width=12;
    /* Small mass/momentum advantage, offset by a little width drag. */
    return fmaxf(.94f,fminf(1.06f,1+.0015f*(weight-100)-.0015f*(width-12)));
}
float smb_host_wing_steer(struct MarioState* m,float speed) {
    (void)m;return speed;
}
static float smb_slide_speed_limit(float normal_y,float entry_speed) {
    float y=fmaxf(0,fminf(1,normal_y)),steepness=sqrtf(fmaxf(0,1-y*y));
    return fminf(64,fmaxf(12,fminf(48,entry_speed))+28*steepness);
}
void smb_host_bounce(struct MarioState* m,float velocity) {
    if(!embedded_step||!active||world_carry||m!=gMarioState||m->heldObj||m->health<0x100||!isfinite(velocity)||velocity<=0)return;
    stomp_pending=velocity*.05f;
    fprintf(stderr,"SMB WORLD STOMP kind=%u velocity=%.3f top=%.3f\n",snapshot.kind,velocity,m->pos[1]);
}
/* The original held-bomb branch defers its explosion until a later free
 * update. Native running can escape in those five intervening ticks. Detonate
 * through the original effect/coin/respawner now and resolve the holder's hit
 * at the same instant, with the normal Melee world-damage reaction. */
int smb_host_held_bomb(struct Object* bomb) {
    struct MarioState* m=gMarioState;
    if(!embedded_step||!embedded_health||!m||!bomb||m->heldObj!=bomb||bomb->oBobombFuseTimer<151)return 0;
    extern void bobomb_act_explode(void);
    mario_drop_held_object(m);bomb->oHeldState=HELD_FREE;bomb->oAction=BOBOMB_ACT_EXPLODE;bomb->oTimer=5;
    bomb->oPosX=m->pos[0];bomb->oPosY=m->pos[1]+50;bomb->oPosZ=m->pos[2];
    struct Object* saved=gCurrentObject;gCurrentObject=bomb;bobomb_act_explode();gCurrentObject=saved;
    world_carry=0;native_grab_target=NULL;carry_floor.pending=0;dialog_floor.pending=0;
    if(embedded_celebrate)embedded_celebrate(0,NULL);
    set_mario_action(m,ACT_FREEFALL,0);
    if(m->floor&&fabsf(m->pos[1]-m->floorHeight)<8)m->pos[1]=m->floorHeight+3;
    int immune=(m->flags&(MARIO_METAL_CAP|MARIO_VANISH_CAP))!=0;
    if(!immune&&m->health>=0x100){embedded_health(16,-sins(m->faceAngle[1]),-coss(m->faceAngle[1]));m->invincTimer=30;world_damage_resume=1;}
    m->hurtCounter=0;active=0;
    fprintf(stderr,"SMB HELD BOMB detonation=immediate damage=%d original_effect=1\n",immune?0:16);
    return 1;
}
static int smb_host_intro_pose(unsigned stage,unsigned timer) {
    /* Stage 3 waits 118 ticks before the original script actually jumps. */
    if(stage==3&&timer>=118)return 13;
    if(stage==4)return 14;
    return 2;
}
/* Star-spawn cameras can freeze the Mario object itself. Its normal host
 * callback is then deliberately skipped by SM64: present a live idle without
 * advancing native locomotion, combat, AI, or the original cutscene clock. */
void smb_host_frozen_presentation(void) {
    struct MarioState* m=gMarioState;
    if(!embedded_step||!embedded_celebrate||!m||!m->marioObj||!m->area||m->health<0x100)return;
    unsigned stop=gTimeStopState;
    if(!(stop&TIME_STOP_ENABLED)||!(stop&(TIME_STOP_MARIO_AND_DOORS|TIME_STOP_ALL_OBJECTS))||
       (m->marioObj->activeFlags&ACTIVE_FLAG_INITIATED_TIME_STOP)||
       (m->action&ACT_GROUP_MASK)==ACT_GROUP_CUTSCENE||m->heldObj||world_carry)return;
    float p[4],yaw;smb_host_presentation_transform(p,&yaw);p[3]=0;
    embedded_celebrate(2,p);active=0;round_input_pending=0;
    smb_dialog_floor_observe(m);
    if(getenv("SMB_SMOKE")&&getenv("SMB_POSE_TRACE"))fprintf(stderr,"SMB FROZEN PRESENTATION mode=2 stop=%x action=%08x native_ticks=%u\n",stop,m->action,sequence);
}
static unsigned smb_intro_presented_pose;
unsigned smb_host_intro_capture(void) {
    struct MarioState* m=gMarioState;
    if(!m||m->action!=ACT_INTRO_CUTSCENE)return 0;
    if(m->actionArg==3&&m->actionTimer>=126&&smb_intro_presented_pose==13)return 1;
    if(m->actionArg==4&&smb_intro_presented_pose==14)return 2;
    if(m->actionArg==5&&smb_intro_presented_pose==2)return 3;
    return 0;
}
static struct {struct Object* object;unsigned generation,released;int separated;} pole_release;
static struct {unsigned kind;float yaw,velocity[3];} pole_exit;
static unsigned pole_buttons,pole_button_latch;
static int smb_host_on_pole(struct MarioState* m) {
    return m->action==ACT_HOLDING_POLE||m->action==ACT_CLIMBING_POLE||m->action==ACT_GRAB_POLE_SLOW||m->action==ACT_GRAB_POLE_FAST||m->action==ACT_TOP_OF_POLE_TRANSITION||m->action==ACT_TOP_OF_POLE;
}
int smb_host_pole_motion_owned(struct MarioState* m) {
#ifdef SMB_COOP_CAMPAIGN
    if(m->playerIndex)return 0;
#endif
    return embedded_step&&m==gMarioState;
}
/* 0: stock player, 1: just detached from this object, 2: native re-grab.
 * The old host prevAction can stay ON_POLE forever during native locomotion. */
int smb_host_pole_entry(struct MarioState* m,struct Object* object) {
    if(!embedded_step||!m||m!=gMarioState)return 0;
#ifdef SMB_COOP_CAMPAIGN
    if(m->playerIndex!=0)return 0; /* Coop temporarily points gMarioState at each remote player too. */
#endif
    if(pole_release.object==object&&pole_release.generation==world_generation&&
       ((unsigned)(smb_attack_clock-pole_release.released)<10||!pole_release.separated))return 1;
    return 2;
}
static void smb_host_pole_controls(struct MarioState* m) {
    unsigned held=controller_active?controller_buttons:0;
    unsigned keyboard=smb_host_keyboard_buttons();
    if(keyboard&A_BUTTON)held|=0x400;if(keyboard&B_BUTTON)held|=0x100;if(keyboard&Z_TRIG)held|=0x200;
    held&=0x700;unsigned pressed=held&~pole_buttons;pole_buttons=held;pole_button_latch&=held;
    if(pole_release.object){
        struct Object* o=pole_release.object;
        if(pole_release.generation!=world_generation||!(o->activeFlags&ACTIVE_FLAG_ACTIVE))pole_release.object=NULL;
        else if(hypotf(m->pos[0]-o->oPosX,m->pos[2]-o->oPosZ)>fmaxf(160,o->hitboxRadius+60)||
                m->pos[1]<o->oPosY-o->hitboxDownOffset-80||m->pos[1]>o->oPosY+o->hitboxHeight+100||
                (active&&snapshot.grounded&&!smb_host_on_pole(m)))pole_release.separated=1;
    }
    if(!embedded_step||!smb_host_on_pole(m)||!pressed||m->health<0x100)return;
    extern s16 sCurrPlayMode;if(sCurrPlayMode!=0||get_dialog_id()!=-1)return;
    unsigned mode=(pressed&0x200)?3:(pressed&0x100)?2:1;
    pole_release.object=m->usedObj;pole_release.generation=world_generation;pole_release.released=smb_attack_clock;pole_release.separated=0;
    pole_exit.kind=mode;pole_exit.yaw=m->faceAngle[1]*(6.28318530718f/65536.f);
    float speed=mode==3?0:mode==2?.5f:.8f;
    pole_exit.velocity[0]=sinf(pole_exit.yaw)*speed;pole_exit.velocity[1]=mode==3?-.1f:mode==2?1.4f:1.6f;pole_exit.velocity[2]=cosf(pole_exit.yaw)*speed;
    pole_button_latch|=held;scripted_facing.pending=scripted_facing.ready=0;
    m->usedObj=NULL;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;
    m->input&=~(INPUT_A_PRESSED|INPUT_B_PRESSED|INPUT_Z_PRESSED);set_mario_action(m,ACT_FREEFALL,0);active=0;
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB POLE EXIT mode=%u yaw=%.6f\n",mode,pole_exit.yaw);
}

/* TTM's vertical ivy is on the cliff's ordinary wall triangles. Match
 * the visible panel from its two rendered edges, not the nearby vine bridge. */
static int smb_vine_contact(const Vec3f feet,Vec3f contact,Vec3f normal) {
    const float x=-1947.f,z=-1672.f,dx=1161.f,dz=-1949.f;
    const float length=hypotf(dx,dz);
    float along=((feet[0]-x)*dx+(feet[2]-z)*dz)/(length*length);
    if(along<.015f||along>.985f)return 0;
    vec3f_set(normal,dz/length,0,-dx/length);
    float distance=(feet[0]-x)*normal[0]+(feet[2]-z)*normal[2];
    float top=512.f-307.f*along;
    if(distance< -35.f||distance>98.f||feet[1]+72.f< -2559.f||feet[1]+72.f>top)return 0;
    vec3f_set(contact,feet[0]+(56.f-distance)*normal[0],feet[1],feet[2]+(56.f-distance)*normal[2]);
    return 1;
}
static int smb_host_vines(struct MarioState* m) {
    if(!m->area||gCurrLevelNum!=LEVEL_TTM||m->area->index!=1||m->health<0x100||
       m->heldObj||water_active||get_dialog_id()!=-1||(m->action&ACT_FLAG_INTANGIBLE)||
       (m->action&ACT_FLAG_INVULNERABLE)) {
        smb_vine.active=0;
        return 0;
    }
    int climbing=smb_vine_live();
    if(!climbing&&(!active||snapshot.hitboxes||snapshot.grab_active||snapshot.shielding))return 0;
    unsigned held=controller_active?controller_buttons:0;
    if(m->controller->buttonDown&A_BUTTON)held|=0x400;
    if(m->controller->buttonDown&Z_TRIG)held|=0x200;
    unsigned pressed=held&~smb_vine.button_latch;
    smb_vine.button_latch=held;
    float x=m->controller->stickX/64.f, y=m->controller->stickY/64.f;
    if(!climbing) {
        Vec3f contact,normal;
        if(frames<smb_vine.cooldown||y<.35f||(!snapshot.grounded&&(pressed&0x400))||
           !smb_vine_contact(m->pos,contact,normal))return 0;
        float yaw=smb_camera_control.valid&&smb_camera_control.generation==world_generation?
            smb_camera_control.yaw:m->area->camera->yaw*(6.28318530718f/65536.f);
        float toward=normal[0]*(x*cosf(yaw)-y*sinf(yaw))+normal[2]*(-x*sinf(yaw)-y*cosf(yaw));
        if(toward>-.2f)return 0;
        memcpy(m->pos,contact,sizeof contact);
        memcpy(smb_vine.normal,normal,sizeof normal);
        smb_vine.active=1;smb_vine.generation=world_generation;
    } else if(pressed&0x600) {
        const float* normal=smb_vine.normal;
        int jump=(pressed&0x400)!=0;
        pole_exit.kind=jump?1:3;
        pole_exit.yaw=(float)atan2((double)normal[0],(double)normal[2]);
        vec3f_set(pole_exit.velocity,normal[0]*(jump?1.2f:.55f),jump?1.55f:-.12f,normal[2]*(jump?1.2f:.55f));
        pole_button_latch|=held&0x600;
        m->pos[0]+=normal[0]*22;m->pos[2]+=normal[2]*22;
        smb_vine.active=0;smb_vine.cooldown=frames+14;active=0;
        scripted_facing.pending=scripted_facing.ready=0;
        set_mario_action(m,ACT_FREEFALL,0);
        return 0;
    }
    const float* normal=smb_vine.normal;
    Vec3f next={m->pos[0]+normal[2]*x*18,m->pos[1]+y*24,m->pos[2]-normal[0]*x*18},contact,wall;
    int moving=hypotf(x,y)>.14f&&smb_vine_contact(next,contact,wall);
    struct Surface* floor=NULL;
    float bottom=find_floor(next[0],m->pos[1]+12,next[2],&floor);
    if(y<-.2f&&floor&&bottom<=m->pos[1]+10&&next[1]<=bottom+4) {
        m->pos[1]=bottom+3;
        smb_vine.active=0;smb_vine.cooldown=frames+10;active=0;
        set_mario_action(m,ACT_IDLE,0);
        return 0;
    }
    if(!moving&&y>.3f) {
        float top_x=m->pos[0]-normal[0]*94,top_z=m->pos[2]-normal[2]*94;
        float top=find_floor(top_x,m->pos[1]+130,top_z,&floor);
        if(floor&&top>m->pos[1]&&top<m->pos[1]+120&&floor->normal.y>.65f) {
            vec3f_set(m->pos,top_x,top+4,top_z);
            smb_vine.active=0;smb_vine.cooldown=frames+10;active=0;
            set_mario_action(m,ACT_IDLE,0);
            return 0;
        }
    }
    if(moving)memcpy(m->pos,contact,sizeof contact);
    m->faceAngle[1]=atan2s(-normal[2],-normal[0]);
    memcpy(m->marioObj->header.gfx.pos,m->pos,sizeof(Vec3f));
    memset(m->vel,0,sizeof m->vel);m->forwardVel=0;
    float pose[4],yaw;
    smb_host_presentation_transform(pose,&yaw);pose[3]=moving?hypotf(x,y):0;
    if(embedded_presentation_heading)embedded_presentation_heading(yaw);
    embedded_celebrate(25,pose);
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB TTM VINE frame=%u moving=%d pos=%.2f,%.2f,%.2f\n",frames,moving,m->pos[0],m->pos[1],m->pos[2]);
    frames++;
    return 1;
}

static void smb_try_overhead_grab(struct MarioState* m,unsigned buttons,float rising) {
    int ttm=gCurrLevelNum==LEVEL_TTM&&m->area&&m->area->index==1;
    if(!(buttons&0x400)||(!ttm&&rising<=0.f)||snapshot.grounded||water_active||m->heldObj||
       m->action!=ACT_FREEFALL)return;
    struct Surface* ceiling=NULL;
    float height=find_ceil(m->pos[0],m->pos[1]+10.f,m->pos[2],&ceiling);
    if(!ceiling||ceiling->type!=SURFACE_HANGABLE||height-m->pos[1]>(ttm?200.f:168.f)||
       height-m->pos[1]<15.f)return;
    struct Surface* floor=NULL;
    float support=find_floor(m->pos[0],height-160.f,m->pos[2],&floor);
    if(floor&&support>height-168.f)return;
    m->ceil=ceiling;m->ceilHeight=height;m->pos[1]=height-160.f;
    m->floor=floor;m->floorHeight=support;
    m->marioObj->platform=NULL;gMarioPlatform=NULL;
    m->forwardVel=0;memset(m->vel,0,sizeof m->vel);
    m->input|=INPUT_A_DOWN;
    set_mario_action(m,ACT_START_HANGING,0);
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB OVERHEAD GRAB frame=%u height=%.2f kind=%u\n",frames,height,snapshot.kind);
}
static int smb_door_approach(struct MarioState* m,const SmbInput* cmd) {
    static struct Object* previous_door;
    static unsigned previous_generation;
    if(hypotf(cmd->stick_x,cmd->stick_y)<.2f||previous_generation!=world_generation)
        previous_door=NULL;
    if(!embedded_step||!snapshot.grounded||snapshot.shielding||snapshot.grab_active||
       !smb_slide_locomotion(snapshot.motion)||get_dialog_id()!=-1||m->heldObj||
       (m->action!=ACT_IDLE&&m->action!=ACT_WALKING)||
       hypotf(cmd->stick_x,cmd->stick_y)<.45f)return 0;
    s16 yaw=atan2s(-cmd->stick_y,cmd->stick_x)+(s16)(cmd->camera_yaw*(65536.f/6.28318530718f));
    float input_x=sins(yaw),input_z=coss(yaw);
    /* SL's 103-unit crawl tunnel stops standing fighters before warp 0C.
     * Project onto the entrance edge (371,1310) to (405,1450). Require
     * intentional inward movement, clear of the return spawn (257,1399). */
    if(smb_snow_exterior(m)&&sDelayedWarpOp==WARP_OP_NONE&&!gWarpTransition.isActive&&
       fabsf(m->pos[1]-2150.f)<32.f) {
        float x=m->pos[0]-388.f,z=m->pos[2]-1380.f;
        float inward=.972f*x-.236f*z;
        if(inward>=-98.f&&inward<=95.f&&fabsf(.236f*x+.972f*z)<72.f&&
           .972f*input_x-.236f*input_z>.55f) {
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
                struct Object* warp=&gObjectPool[i];
                if(!(warp->activeFlags&ACTIVE_FLAG_ACTIVE)||warp->behavior!=segmented_to_virtual(bhvWarp)||
                   ((warp->oBehParams>>16)&255)!=0x0C)continue;
                extern u32 interact_warp(struct MarioState*,u32,struct Object*);
                return interact_warp(m,INTERACT_WARP,warp)!=0;
            }
        }
    }
    struct Object* door=NULL;
    float nearest=135.f*135.f;
    for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
        struct Object* o=&gObjectPool[i];
        if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||o->oIntangibleTimer!=0||
           !(o->oInteractType&(INTERACT_DOOR|INTERACT_WARP_DOOR))||
           fabsf(m->pos[1]-o->oPosY)>55.f)continue;
        float x=o->oPosX-m->pos[0],z=o->oPosZ-m->pos[2],distance=x*x+z*z;
        if(distance>=nearest)continue;
        float nx=sins(o->oMoveAngleYaw),nz=coss(o->oMoveAngleYaw);
        float side=x*nx+z*nz,tangent=x*nz-z*nx;
        if(fabsf(side)<12||fabsf(tangent)>64||
           (input_x*nx+input_z*nz)*copysignf(1,side)<.65f)continue;
        door=o;nearest=distance;
    }
    if(!door||door==previous_door)return 0;
    /* Large ECBs can stop at the panel before Mario's overlap starts. Give
     * the original handler the walking intent it expects at that point. */
    extern u32 interact_door(struct MarioState*,u32,struct Object*);
    extern u32 interact_warp_door(struct MarioState*,u32,struct Object*);
    u32 action=m->action;
    m->action=ACT_WALKING;
    if(door->oInteractType&INTERACT_WARP_DOOR)interact_warp_door(m,INTERACT_WARP_DOOR,door);
    else interact_door(m,INTERACT_DOOR,door);
    if(m->action==ACT_WALKING){m->action=action;return 0;}
    previous_door=door;previous_generation=world_generation;
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB DOOR APPROACH kind=%u result=%08x distance=%.3f\n",snapshot.kind,m->action,sqrtf(nearest));
    return 1;
}
int smb_fighter_has_fixed_cap(void){return embedded_step!=NULL;}
static void smb_host_update_caps(struct MarioState* m) {
    if(embedded_powerups)embedded_powerups(((m->flags&MARIO_METAL_CAP)?1:0)|((m->flags&MARIO_VANISH_CAP)?2:0));
}

int smb_host_pickup_cap(struct MarioState* m,unsigned cap) {
    if(!embedded_step||m!=gMarioState||!cap)return 0;
#ifdef SMB_COOP_CAMPAIGN
    if(m->playerIndex)return 0;
#endif
    smb_host_update_caps(m);
    return 1;
}

static void smb_pause_return_test(struct MarioState* m) {
    static int stage_started,landing;
    static s16 stars,lives;
    extern s16 gMenuMode;
    if(gCurrLevelNum==LEVEL_WDW&&!stage_started&&frames>=100&&m->action==ACT_IDLE) {
        gLastCompletedCourseNum=COURSE_WDW;
        gLastCompletedStarNum=1;
        gCurrActNum=2;
        stars=m->numStars;lives=m->numLives;
        gPlayer1Controller->buttonPressed|=START_BUTTON;
        stage_started=1;
    } else if(stage_started&&gCurrLevelNum==LEVEL_CASTLE) {
        if(gMenuMode==RENDER_COURSE_DONE_SCREEN||m->numStars!=stars||m->numLives!=lives) {
            fprintf(stderr,"SMB HOST FAIL voluntary course return\n");
            exit(2);
        }
        if(m->action==ACT_EXIT_LAND_SAVE_DIALOG&&m->actionArg==SMB_PAUSE_RETURN_ARG)landing=1;
        if(landing==1&&m->action==ACT_IDLE) {
            fprintf(stderr,"SMB PAUSE RETURN landing=1 results=0 area=%d pos=%.0f,%.0f,%.0f stars=%d lives=%d\n",
                    m->area->index,m->pos[0],m->pos[1],m->pos[2],stars,lives);
            landing=2;
        }
    }
}

static void smb_host_fire_effect(struct MarioState* m);
static void smb_host_fire_test(struct MarioState* m);

static void smb_snowman_wind_contact(struct MarioState* m) {
    if((gCurrLevelNum!=LEVEL_SL&&gCurrLevelNum!=LEVEL_TTM)||!active||m->health<0x100||m->action==ACT_GETTING_BLOWN||
       (m->action&(ACT_FLAG_INTANGIBLE|ACT_FLAG_SWIMMING))||
       (m->action&ACT_GROUP_MASK)==ACT_GROUP_CUTSCENE)return;
    for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
        struct Object* wind=&gObjectPool[i];
        if(!(wind->activeFlags&ACTIVE_FLAG_ACTIVE)||wind->oIntangibleTimer||
           (wind->oInteractStatus&INT_STATUS_INTERACTED)||
           wind->behavior!=segmented_to_virtual(bhvStrongWindParticle)||
           wind->oInteractType!=INTERACT_STRONG_WIND||wind->oTimer<1||wind->oTimer>15)continue;

        /* A gust advances roughly 100 units per tick, farther than a static
         * overlap can catch. Sweep its last movement against the fighter. */
        if(!smb_gust_overlap(wind,m->pos[0],m->pos[1],m->pos[2],
                             m->marioObj->hitboxRadius,m->marioObj->hitboxHeight))continue;
        extern u32 interact_strong_wind(struct MarioState*,u32,struct Object*);
        if(interact_strong_wind(m,INTERACT_STRONG_WIND,wind)) {
            fprintf(stderr,"SMB SNOWMAN GUST frame=%u swept=1 angle=%d\n",frames,wind->oMoveAngleYaw);
            return;
        }
    }
}

/* Adventure tracks events earned by the lead fighter, independent of
 * the SM64 save's global unlock flags and costume changes. */
typedef struct {
    Uint32 magic;
    struct {char name[24];AdventureRecord stats;Uint32 stars[32];} fighter[64];
    Uint32 checksum;
} AdventureBook;
static AdventureBook career;
static char career_path[2048];
static int career_status;
static Uint32 career_hash(void){
    Uint32 h=2166136261u;
    for(size_t j=0;j<offsetof(AdventureBook,checksum);j++)h=(h^((unsigned char*)&career)[j])*16777619u;
    return h;
}
static int career_load(void){
    if(career_status)return career_status>0;
    career_status=-1;
    int test=getenv("SMB_SMOKE")!=NULL;
    char* dir=test?NULL:SDL_GetPrefPath("Super Melee 64","Adventure");
    const char* path=test?getenv("SMB_R_PATH"):dir;
    if(!path||!*path){SDL_free(dir);return 0;}
    int len=snprintf(career_path,sizeof career_path,"%s/career-v1.dat",path);
    SDL_free(dir);
    if(len<1||len>=(int)sizeof career_path)return 0;
    SDL_RWops* in=SDL_RWFromFile(career_path,"rb");
    if(in){
        int ok=SDL_RWsize(in)==sizeof career&&SDL_RWread(in,&career,sizeof career,1)==1;
        SDL_RWclose(in);
        if(!ok||career.magic!=0x41445631||career.checksum!=career_hash())return 0;
    }
    career.magic=0x41445631;career_status=1;return 1;
}
static int career_write(void){
    char tmp[2056];snprintf(tmp,sizeof tmp,"%s.tmp",career_path);
    career.checksum=career_hash();
    SDL_RWops* out=SDL_RWFromFile(tmp,"wb");
    if(!out)return 0;
    int ok=SDL_RWwrite(out,&career,sizeof career,1)==1;
    if(SDL_RWclose(out)||!ok)return 0;
#ifdef _WIN32
    WCHAR from[2056],to[2048];
    return MultiByteToWideChar(CP_UTF8,0,tmp,-1,from,2056)&&
        MultiByteToWideChar(CP_UTF8,0,career_path,-1,to,2048)&&
        MoveFileExW(from,to,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
#else
    return rename(tmp,career_path)==0;
#endif
}
static int career_index(const char* name,int create){
    if(!name||!*name||strlen(name)>=24||!career_load())return -1;
    for(int i=0;i<64;i++){
        if(!strcmp(name,career.fighter[i].name))return i;
        if(!career.fighter[i].name[0]){
            if(!create)return -1;
            strcpy(career.fighter[i].name,name);return i;
        }
    }
    return -1;
}
int smb_adventure_record(const char* name,AdventureRecord* out){
    int i=career_index(name,0);
    *out=i<0?(AdventureRecord){0}:career.fighter[i].stats;
    return career_status>0;
}
int smb_host_bowser_health(void);
static struct {
    int level,seat,pose,dead,boss;
    unsigned score,coins;
} visit={.level=-1,.seat=-1};
static void career_update(struct MarioState* m,int coin){
    if(!embedded_step||royale.state||!m||m!=gMarioState||!m->area||gCurrLevelNum<=0)return;
    int i=career_index(getenv("MELEE3D_NATIVE_CHARACTER"),1);
    if(i<0)return;
    AdventureRecord* a=&career.fighter[i].stats;
    int dead=m->health<0x100,pose=m->action==ACT_STAR_DANCE_EXIT||
        m->action==ACT_STAR_DANCE_NO_EXIT||m->action==ACT_STAR_DANCE_WATER;
    if(visit.level!=gCurrLevelNum||visit.seat!=i||(visit.dead&&!dead)){
        visit=(typeof(visit)){.level=gCurrLevelNum,.seat=i};
    }
    unsigned pts=0;int changed=0;
    if(dead&&!visit.dead){a->falls++;changed=1;}
    visit.dead=dead;
    if(coin>0){
        a->coins+=coin;visit.coins+=coin;pts+=coin*10;
        if(visit.coins>a->max_coins)a->max_coins=visit.coins;
    }
    int arena=gCurrLevelNum==LEVEL_BOWSER_1||gCurrLevelNum==LEVEL_BOWSER_2||gCurrLevelNum==LEVEL_BOWSER_3;
    if(arena){
        int hp=smb_host_bowser_health();
        if(!visit.boss&&hp>0&&!dead){visit.boss=1;a->fights++;changed=1;}
        if(visit.boss==1&&hp==0){visit.boss=2;a->wins++;pts+=10000;}
    }
    if(pose&&!visit.pose&&!arena&&gLastCompletedCourseNum>0&&gLastCompletedCourseNum<32&&
       gLastCompletedStarNum>0&&gLastCompletedStarNum<=8){
        unsigned* mask=&career.fighter[i].stars[gLastCompletedCourseNum];
        unsigned bit=1u<<(gLastCompletedStarNum-1);
        if(!*mask)a->courses++;
        if(!(*mask&bit)){*mask|=bit;a->unique++;pts+=2500;}
        a->stars++;pts+=1000;
    }
    visit.pose=pose;
    if(!pts&&!changed)return;
    a->points+=pts;visit.score+=pts;
    if(visit.score>a->best)a->best=visit.score;
    if(!career_write()){career_status=-1;fprintf(stderr,"SMB career save unavailable\n");}
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB CAREER fighter=%s points=%u stars=%u unique=%u coins=%u fights=%u wins=%u\n",
        career.fighter[i].name,a->points,a->stars,a->unique,a->coins,a->fights,a->wins);
}

#if (defined(_WIN32) || defined(__APPLE__)) && !defined(SMB_COOP_CAMPAIGN)
void smb_preview_run(int id){
    extern int smb_preview_wait(void);
    extern void smb_meter_feed(const short*,int,int,unsigned);
    extern void create_next_audio_buffer(s16*,u32);
    if(!smb_preview_wait()||SDL_InitSubSystem(SDL_INIT_AUDIO))return;
    SDL_AudioSpec spec={0};spec.freq=32000;spec.format=AUDIO_S16SYS;spec.channels=2;spec.samples=1024;
    SDL_AudioDeviceID dev=SDL_OpenAudioDevice(NULL,0,&spec,NULL,0);if(!dev)return;
    static const unsigned sounds[]={SOUND_GENERAL_COIN,SOUND_GENERAL_COIN_WATER,SOUND_MENU_COLLECT_RED_COIN,SOUND_GENERAL_COLLECT_1UP,SOUND_GENERAL2_1UP_APPEAR,SOUND_GENERAL_SHORT_STAR,SOUND_GENERAL2_STAR_APPEARS,SOUND_GENERAL_ACTIVATE_CAP_SWITCH,SOUND_ACTION_KEY_SWISH,SOUND_MOVING_TERRAIN_RIDING_SHELL};
    sound_reset(0); /* Start the native sound effects player before queuing a cue. */
    if(id>=1&&id<=34)play_music(0,id,0);
    else if(id>=100&&id<110)play_sound(sounds[id-100],gDefaultSoundArgs);
    else return;
    SDL_PauseAudioDevice(dev,0);
    Uint32 start=SDL_GetTicks();
    while((id<100||SDL_GetTicks()-start<5000u)&&smb_preview_wait()){
        if(SDL_GetQueuedAudioSize(dev)>12800)continue;
        audio_signal_game_loop_tick();
        short buffer[1088];create_next_audio_buffer(buffer,544);
        static int detected;
        if(!detected&&getenv("SMB_SMOKE"))for(int i=0;i<1088;i++)if(abs(buffer[i])>100){
            fprintf(stderr,"SMB PREVIEW PCM %d active\n",id);detected=1;break;
        }
        for(int i=0;i<1088;i++)buffer[i]/=2;
        unsigned delay=SDL_GetQueuedAudioSize(dev)/128;
        if(!SDL_QueueAudio(dev,buffer,sizeof buffer))smb_meter_feed(buffer,544,1,delay);
    }
    SDL_CloseAudioDevice(dev);
}
#endif
static void sound_stage_tick(void);
int smb_host_frame(struct MarioState* m) {
    sound_stage_tick();
    if(embedded_step&&m&&!(m->flags&(MARIO_METAL_CAP|MARIO_VANISH_CAP|MARIO_WING_CAP))){
        m->flags=(m->flags&~MARIO_CAP_IN_HAND)|MARIO_NORMAL_CAP|MARIO_CAP_ON_HEAD;
    }
    smb_attack_clock++;
    if(getenv("SMB_SMOKE")&&getenv("SMB_SAVE_TEST")&&smb_attack_clock%12==0){
        m->input|=INPUT_A_PRESSED;if(gPlayer1Controller)gPlayer1Controller->buttonPressed|=A_BUTTON;if(gPlayer3Controller)gPlayer3Controller->buttonPressed|=A_BUTTON;
    }
    static int route_checked;
    if(royale.state&&embedded_step){
        visit.level=-1;route_checked=1;recording_scene_ready=1;
        return royale_play(m);
    }
    if(!route_checked&&embedded_step) {
        route_checked=1;int stage=getenv("SMB_START_STAGE")?atoi(getenv("SMB_START_STAGE")):-1;
        if(stage>=0&&stage<27) {
            const SmbStageStart* start=&stage_starts[stage];
            extern void initiate_warp(s16,s16,s16,s32);
            gCurrActNum=gDialogCourseActNum=1;
            if(gCurrLevelNum!=(int)start->level){initiate_warp(start->level,start->area,start->node,0);active=0;return 0;}
        }
    }
    recording_scene_ready=1;
    if(getenv("SMB_SMOKE")&&getenv("SMB_CSS_RETURN_TEST")&&!royale.state&&frames>=45){
        static int triggered;
        if(!triggered){triggered=1;gPlayer1Controller->buttonPressed|=START_BUTTON;}
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_PAUSE_RETURN_TEST"))smb_pause_return_test(m);
    if(embedded_slide_profile){float weight,width;embedded_slide_profile(&weight,&width);}
    smb_host_update_caps(m);
    const char* path=getenv("SM64_MELEE_SOCKET");
    if(!path&&!embedded_step)return 0;
    smb_reset_castle_return_damage();
    smb_host_fire_effect(m);
    if(getenv("SMB_SMOKE")&&getenv("SMB_WORLD_FIRE_TEST"))smb_host_fire_test(m);
    if(getenv("SMB_SMOKE")&&getenv("SMB_SCENARIO")) {
        static unsigned dialog_tick;if(++dialog_tick%24==0){gPlayer3Controller->buttonPressed|=A_BUTTON;gPlayer1Controller->buttonPressed|=A_BUTTON;}
    }
    static int previous_lives=-100;
    if(m->health<0x100&&!host_dead) {
        cannon_pending=0;air_remaining=0x880;air_heal_pending=air_hurt_pending=0;water_active=0;host_dead=1;respawn_pending=1;world_carry=0;
        if(embedded_health)embedded_health(-1000,0,0);
        fprintf(stderr,"SMB WORLD DEATH action=%08x lives=%d native_reset=1\n",m->action,m->numLives);
    }
    if(previous_lives!=-100&&m->numLives<previous_lives&&embedded_health){if(!host_dead)embedded_health(-1000,0,0);respawn_pending=1;}
    previous_lives=m->numLives;
    if(getenv("SMB_SMOKE")&&getenv("SMB_END_REPLAY")){
        static int phase;
        if(!phase&&frames>6){
            extern void initiate_warp(s16,s16,s16,s32);
            if(getenv("SMB_ISLAND_REPLAY")){
                extern struct CreditsEntry sCreditsSequence[];
                gCurrCreditsEntry=&sCreditsSequence[14];
                gCurrActNum=gCurrCreditsEntry->unk02&7;
                initiate_warp(gCurrCreditsEntry->levelNum,gCurrCreditsEntry->areaIndex,0xf9,0);phase=2;
            }else if(getenv("SMB_WAVE_REPLAY")){
                extern struct CreditsEntry sCreditsSequence[];
                gCurrCreditsEntry=sCreditsSequence;
                while((gCurrCreditsEntry+1)->levelNum!=LEVEL_NONE)gCurrCreditsEntry++;
                initiate_warp(gCurrCreditsEntry->levelNum,gCurrCreditsEntry->areaIndex,0xfa,0);phase=2;
            }else{initiate_warp(LEVEL_BOWSER_3,1,10,0);phase=1;}
        }else if(phase==1&&gCurrLevelNum==LEVEL_BOWSER_3){
            static unsigned wait;
            wait++;
            if(get_dialog_id()!=-1&&wait%6==0)gPlayer1Controller->buttonPressed|=A_BUTTON;
            if(wait>185&&getenv("SMB_SHOCK_TEST")&&!m->area->camera->cutscene&&snapshot.grounded&&active){
                struct Object* shock=spawn_object(gMarioObject,MODEL_BOWSER_WAVE,bhvBowserShockWave);
                shock->oPosX+=480;
                fprintf(stderr,"ENDING shock test y=%.1f\n",shock->oPosY);
                phase=3;
            }else if(wait>185&&!m->area->camera->cutscene&&get_dialog_id()==-1&&snapshot.grounded&&active){
            for(int i=0;i<OBJECT_POOL_CAPACITY;i++){
                struct Object* b=&gObjectPool[i];
                if((b->activeFlags&ACTIVE_FLAG_ACTIVE)&&b->behavior==segmented_to_virtual(bhvBowser)){
                    b->activeFlags=0;
                    gSecondCameraFocus=spawn_object_abs_with_rot(gMarioObject,0,MODEL_STAR,bhvGrandStar,0,380,0,0,0,0);
                }
            }
            if(!gSecondCameraFocus)return 0;
            gSecondCameraFocus->oInteractStatus|=INT_STATUS_INTERACTED;
            gSecondCameraFocus->activeFlags=0;gSecondCameraFocus=NULL;
            m->pos[1]+=250;m->vel[1]=0;set_mario_action(m,ACT_JUMBO_STAR_CUTSCENE,0);
            phase=2;active=0;}
        }
    }
    smb_finish_prepare(m);
    smb_swim_control_prepare(m);
    smb_air_test_prepare(m);
    smb_round_test_prepare(m);
    int world_changed=publish_world();
    career_update(m,0);
    royale_adventure_drop(m);
    if((m->action==ACT_SPAWN_SPIN_AIRBORNE||m->action==ACT_SPAWN_NO_SPIN_AIRBORNE)&&m->vel[1]<=0.f) {
        float height;
        struct Surface* deck=smb_floating_deck_crossing(m->pos,m->pos[1]-m->vel[1],&height);
        if(deck) {
            m->pos[1]=m->floorHeight=height;m->floor=deck;m->vel[1]=0.f;
            m->marioObj->platform=gMarioPlatform=deck->object;
            set_mario_action(m,m->action==ACT_SPAWN_SPIN_AIRBORNE?ACT_SPAWN_SPIN_LANDING:ACT_SPAWN_NO_SPIN_LANDING,0);
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB FLOAT DECK SPAWN frame=%u height=%.2f\n",frames,height);
        }
    }
    smb_host_inhale_lifecycle(m);
    if(adventure_party.count){
        if(!embedded_guests||!royale_local_available()){
            adventure_party.count=0;encounter_course=-1;
            if(embedded_guests)embedded_guests(&adventure_party);
        }else smb_guest_inputs(1);
    }
    smb_host_npc_observe(m,world_changed);
    smb_world_interaction_test(m);
    smb_snowman_wind_contact(m);
    smb_host_pole_controls(m);
    if(embedded_celebrate&&smb_host_vines(m))return 1;
    if(smb_overhead_hanging(m->action)) {
        int holding=(m->controller->buttonDown&A_BUTTON)||(smb_host_keyboard_buttons()&A_BUTTON)||
            (controller_active&&(controller_buttons&0x400));
        if(holding)m->input|=INPUT_A_DOWN;
        else m->input&=~INPUT_A_DOWN;
    }
    smb_host_lava_contact(m);
    int crushed=smb_host_crush(m);
    smb_carry_floor_observe(m);
    if(world_carry&&!m->heldObj&&(m->action&ACT_GROUP_MASK)!=ACT_GROUP_OBJECT)world_carry=0;
    if(embedded_celebrate) {
        static int holding_king;
        int throwing=m->action==ACT_THROWING||m->action==ACT_HEAVY_THROW||m->action==ACT_WATER_THROW;
        if(m->heldObj)holding_king=m->heldObj->behavior==segmented_to_virtual(bhvKingBobomb);
        else if(!throwing)holding_king=0;
        int pose=m->action==ACT_STAR_DANCE_EXIT||m->action==ACT_STAR_DANCE_NO_EXIT||m->action==ACT_STAR_DANCE_WATER;
        static unsigned cast[33],used,original,costume,credit_age,last_action;
        static const void* entry;
        if(m->action==ACT_JUMBO_STAR_CUTSCENE||m->action==ACT_END_PEACH_CUTSCENE){
            original=snapshot.character;costume=snapshot.costume;used=0;entry=NULL;
        }
        if(m->action==ACT_CREDITS_CUTSCENE&&entry!=gCurrCreditsEntry&&used<33){
            if(!used){
                unsigned n=0;
                for(unsigned id=0;id<=40&&n<33;id++)if(embedded_costumes(id)){
                    unsigned j=(unsigned)SDL_GetPerformanceCounter()%(n+1);
                    cast[n++]=cast[j];cast[j]=id;
                }
            }
            entry=gCurrCreditsEntry;credit_age=0;
            unsigned id=cast[used++];
            if(getenv("SMB_SMOKE")&&getenv("SMB_ISLAND_REPLAY")&&used==1)id=16;
            if(!embedded_switch(id,0)){
                SmbInput change={0};change.magic=SMB_MAGIC;change.sequence=++sequence;change.flags=5;
                change.x=m->pos[0]*.1f;change.y=m->pos[1]*.1f;change.z=m->pos[2]*.1f;
                embedded_step(&change,&snapshot);
            }
            fprintf(stderr,"ENDING credit=%u fighter=%u level=%d\n",used,id,gCurrLevelNum);
        }else if(used&&m->action==ACT_END_WAVING_CUTSCENE&&last_action!=m->action){
            if(!embedded_switch(original,costume)){
                SmbInput change={0};change.magic=SMB_MAGIC;change.sequence=++sequence;change.flags=5;
                change.x=m->pos[0]*.1f;change.y=m->pos[1]*.1f;change.z=m->pos[2]*.1f;
                embedded_step(&change,&snapshot);
            }
        }
        last_action=m->action;
        if(m->action==ACT_JUMBO_STAR_CUTSCENE)pose=m->actionArg==0?(m->actionState?14:24):m->actionArg==1?(m->actionState?13:27):29;
        else if(m->action==ACT_END_PEACH_CUTSCENE){
            static const int story[]={24,14,27,2,2,28,2,2,2,27,2,28,2};
            pose=m->actionArg<13?story[m->actionArg]:2;
        }else if(m->action==ACT_CREDITS_CUTSCENE)pose=credit_age++<80?27:2;
        else if(m->action==ACT_END_WAVING_CUTSCENE)pose=m->actionTimer<60?27:2;
        else if(m->action==ACT_DROWNING)pose=19;
        else if(m->action==ACT_CAUGHT_IN_WHIRLPOOL)pose=24;
        else if(m->action==ACT_GETTING_BLOWN)pose=26;
        else if(m->action==ACT_INTRO_CUTSCENE)pose=smb_host_intro_pose(m->actionArg,m->actionTimer);
        else if(get_dialog_id()!=-1||m->action==ACT_READING_SIGN||m->action==ACT_WAITING_FOR_DIALOG||m->action==ACT_READING_NPC_DIALOG||m->action==ACT_READING_AUTOMATIC_DIALOG)pose=2;
        else if(m->action==ACT_UNLOCKING_STAR_DOOR)pose=18;
        else if(m->action==ACT_ENTERING_STAR_DOOR)pose=m->actionTimer<15?2:3;
        else if(m->action==ACT_WARP_DOOR_SPAWN||m->action==ACT_PULLING_DOOR||m->action==ACT_PUSHING_DOOR||m->action==ACT_UNLOCKING_KEY_DOOR)pose=3;
        else if(m->action==ACT_HOLDING_POLE||m->action==ACT_CLIMBING_POLE||m->action==ACT_GRAB_POLE_SLOW||m->action==ACT_GRAB_POLE_FAST||m->action==ACT_TOP_OF_POLE_TRANSITION||m->action==ACT_TOP_OF_POLE)pose=4;
        else if(smb_overhead_hanging(m->action))pose=m->action==ACT_HANG_MOVING?21:20;
        else if(crushed)pose=crushed==1?22:23;
        else if(m->action==ACT_SHOT_FROM_CANNON)pose=11;
        else if(m->action==ACT_GRABBED)pose=12;
        else if(m->action==ACT_FALL_AFTER_STAR_GRAB) {
            if(active&&m->vel[1]>8.f) {
                if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB STAR GRAB RISE old=%.2f new=8.00\n",m->vel[1]);
                m->vel[1]=8.f;
            }
            pose=24;
        }
        else if(m->action==ACT_EXIT_AIRBORNE||m->action==ACT_FALLING_EXIT_AIRBORNE||m->action==ACT_SPAWN_SPIN_AIRBORNE||m->action==ACT_SPAWN_NO_SPIN_AIRBORNE||m->action==ACT_EMERGE_FROM_PIPE||m->action==ACT_SPECIAL_EXIT_AIRBORNE)pose=13;
        else if(m->action==ACT_SPAWN_SPIN_LANDING||m->action==ACT_SPAWN_NO_SPIN_LANDING)
            pose=(gCurrLevelNum==LEVEL_BOWSER_1||gCurrLevelNum==LEVEL_BOWSER_2||gCurrLevelNum==LEVEL_BOWSER_3)?14:2;
        else if(m->action==ACT_EXIT_LAND_SAVE_DIALOG)pose=2;
        else if(m->action==ACT_RELEASING_BOWSER)pose=6;
        else if(throwing&&holding_king)pose=9;
        else if(m->action==ACT_THROWING||m->action==ACT_WATER_THROW)pose=7;
        else if(m->action==ACT_HEAVY_THROW)pose=8;
        else if(m->heldObj||world_carry||m->action==ACT_PICKING_UP_BOWSER||m->action==ACT_HOLDING_BOWSER) {
            pose=(m->action==ACT_HOLD_WALKING||m->action==ACT_HOLD_HEAVY_WALKING)&&m->forwardVel>.1f?10:5;
        }
        /* The world's real carried object selects Yoshi's presentation.
         * His ordinary Melee fighter grabs never pass through this adapter. */
        if(snapshot.kind==14&&(pose==5||pose==10)) {
            if(holding_king)pose=pose==10?16:15;
            else if(m->action==ACT_PICKING_UP_BOWSER||m->action==ACT_HOLDING_BOWSER||(m->heldObj&&m->heldObj->behavior==segmented_to_virtual(bhvBowser)))pose=17;
        }
        if(pose==0&&scripted_facing.pending){
            int same=m->area&&scripted_facing.level==gCurrLevelNum&&scripted_facing.area==m->area->index;
            if(same&&m->health>=0x100&&!world_damage_resume&&(m->action==ACT_IDLE||m->action==ACT_WALKING)){
                m->faceAngle[1]=(s16)lrintf(scripted_facing.yaw*(65536.f/6.28318530718f));scripted_facing.ready=1;
            }
            scripted_facing.pending=0;
        }
        smb_intro_presented_pose=m->action==ACT_INTRO_CUTSCENE?(unsigned)pose:0;
        float p[4],yaw;smb_host_presentation_transform(p,&yaw);p[3]=(pose==10||pose==16)?fabsf(m->forwardVel)*.05f:(float)atan2((double)m->vel[1],m->action==ACT_SHOT_FROM_CANNON?(double)fabsf(m->forwardVel):(double)hypotf(m->vel[0],m->vel[2]));if(embedded_presentation_heading)embedded_presentation_heading(yaw);embedded_celebrate(pose,p);
        if(m->area&&(pose==1||pose==2||pose==3||pose==4||pose==11||pose==12||pose==13||pose==14||pose==18)){
            scripted_facing.pending=1;scripted_facing.ready=0;scripted_facing.yaw=yaw;scripted_facing.level=gCurrLevelNum;scripted_facing.area=m->area->index;
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_POSE_TRACE")&&m->action==ACT_INTRO_CUTSCENE)fprintf(stderr,"SMB INTRO POSE stage=%u timer=%u mode=%d\n",m->actionArg,m->actionTimer,pose);
        if(getenv("SMB_SMOKE")&&getenv("SMB_POSE_TRACE")&&pose>=2)fprintf(stderr,"SMB PRESENTATION mode=%d action=%08x arg=%u root=%.3f,%.3f,%.3f gfx=%.3f,%.3f,%.3f render=%.3f,%.3f,%.3f yaw=%.5f face=%d pitch=%.5f\n",pose,m->action,m->actionArg,m->pos[0],m->pos[1],m->pos[2],m->marioObj->header.gfx.pos[0],m->marioObj->header.gfx.pos[1],m->marioObj->header.gfx.pos[2],p[0]*10,p[1]*10,p[2]*10,yaw,m->faceAngle[1],p[3]);
#ifdef SMB_COOP_CAMPAIGN
        if(!active&&pose>=2&&snapshot.magic==SMB_MAGIC&&m->health>=0x100&&getenv("SMB_SMOKE")&&getenv("SMB_COOP_POSE_CHECK")) {
            SmbRemote sent;SmbFighterState current;smb_coop_send(&sent);
            int holding=pose==5||pose==10||pose==15||pose==16||pose==17;
            int good=!embedded_actor_state(0,0,&current)&&sent.motion==current.motion&&fabsf(sent.frame-current.frame)<.001f&&
                (sent.caps&48)==(holding?((pose==10||pose==16)?48:16):0)&&
                fabsf(sent.facing[0]-sinf(yaw))<.001f&&fabsf(sent.facing[2]-cosf(yaw))<.001f;
            if(sent.partner_active){SmbFighterState partner;good=good&&!embedded_actor_state(0,1,&partner)&&sent.partner.motion==partner.motion&&fabsf(sent.partner.frame-partner.frame)<.001f&&(sent.partner.caps&48)==(holding?((pose==10||pose==16)?48:16):0);}
            fprintf(stderr,"SMB COOP HOST POSE mode=%d motion=%u frame=%.3f carry=%u valid=%d\n",pose,sent.motion,sent.frame,sent.caps&48,good);
            if(!good){fprintf(stderr,"SMB HOST FAIL interaction packet pose\n");exit(2);}
        }
#endif
    }
    if(crushed) {
        active=0;
        m->forwardVel=0;memset(m->vel,0,sizeof m->vel);
        memcpy(m->marioObj->header.gfx.pos,m->pos,sizeof m->pos);
        return 1;
    }
    if(world_carry||m->heldObj) {
        /* Native grab is also a natural release button during host carrying. */
        static int held_grab=1;int down=host_keys[SDL_SCANCODE_LSHIFT]||(controller_buttons&0x10);
        if(down&&!held_grab)m->input|=INPUT_B_PRESSED;
        held_grab=down;
    }
    if(m->action==ACT_IN_CANNON) {
        static unsigned fire_down;unsigned fire=host_keys[SDL_SCANCODE_L]||host_keys[SDL_SCANCODE_COMMA]||(controller_buttons&0x500);
        if(m->actionState==2&&fire&&!fire_down)m->input|=INPUT_A_PRESSED;
        fire_down=fire;
    }
    /* Cannon travel stays in SM64; enemy throws retain native recovery. */
    if(cannon_pending&&m->action==ACT_SHOT_FROM_CANNON){cannon_pending=0;fprintf(stderr,"SMB CANNON HOST FLIGHT original_physics=1 velocity=%.5f,%.5f,%.5f\n",m->vel[0],m->vel[1],m->vel[2]);}
    int cannon=0;
    int lava_bounce=embedded_step&&m->health>=0x100&&m->action==ACT_LAVA_BOOST;
    int cold_water_bounce=lava_bounce&&m->actionArg==0&&smb_snowman_burning_water(m->floor);
    float lava_push[3]={0};
    if(lava_bounce) {
        lava_push[0]=snapshot.vx;lava_push[2]=snapshot.vz;
        if(m->actionArg==1||hypotf(lava_push[0],lava_push[2])<.2f) {
            lava_push[0]=sins(m->faceAngle[1]);lava_push[2]=coss(m->faceAngle[1]);
        }
        int floor_contact=m->actionArg==0;
        float length=hypotf(lava_push[0],lava_push[2]);
        if(length>.001f){lava_push[0]/=length;lava_push[2]/=length;}
        smb_host_lava_escape(m,lava_push);
        lava_push[1]=m->hurtCounter*2.f;
        m->hurtCounter=0;m->health=air_remaining;
        if(floor_contact) {
            if(smb_lava_contact.in_contact)lava_push[1]=0.f;
            smb_lava_contact.in_contact=1;
            smb_lava_contact.height=m->floorHeight;
            if(frames<smb_lava_contact.retry_frame)lava_bounce=0;
            else smb_lava_contact.retry_frame=frames+8;
        }
        if(lava_bounce&&getenv("SMB_SMOKE")&&getenv("SMB_LAVA_TRACE"))
            fprintf(stderr,"SMB LAVA REACTION frame=%u damage=%.1f heading=%.3f,%.3f\n",
                frames,lava_push[1],lava_push[0],lava_push[2]);
        if(lava_push[1]>0.f) {
            play_sound(SOUND_MOVING_LAVA_BURN,m->marioObj->header.gfx.cameraToObject);
            m->particleFlags|=PARTICLE_FIRE;
        }
        set_mario_action(m,ACT_FREEFALL,0);
    }
    struct Object* bully=m->interactObj;
    int bully_shove=embedded_step&&m->invincTimer>0&&m->invincTimer<=2&&bully&&
        (bully->oInteractType&INTERACT_BULLY)&&
        (bully->oInteractStatus&INT_STATUS_INTERACTED)&&
        (m->action==ACT_SOFT_BACKWARD_GROUND_KB||m->action==ACT_SOFT_FORWARD_GROUND_KB||
         m->action==ACT_BACKWARD_AIR_KB||m->action==ACT_FORWARD_AIR_KB);
    if(bully_shove)m->invincTimer=12;
    int launch=m->health>=0x100&&(cannon||m->action==ACT_THROWN_FORWARD||m->action==ACT_THROWN_BACKWARD);
    float release_velocity[3]={0};
    if(launch) {
        release_velocity[0]=m->forwardVel*sins(m->faceAngle[1])*.05f;
        release_velocity[1]=m->vel[1]*.05f;
        release_velocity[2]=m->forwardVel*coss(m->faceAngle[1])*.05f;
        if(cannon_pending){memcpy(m->pos,cannon_position,sizeof cannon_position);memcpy(release_velocity,cannon_velocity,sizeof release_velocity);cannon_pending=0;}
        fprintf(stderr,"SMB WORLD RELEASE source=%s x=%.2f y=%.2f z=%.2f velocity=%.4f,%.4f,%.4f\n",cannon?"cannon":"enemy",m->pos[0],m->pos[1],m->pos[2],release_velocity[0],release_velocity[1],release_velocity[2]);
        set_mario_action(m,ACT_FREEFALL,0);m->invincTimer=30;
        m->faceAngle[0]=m->marioObj->header.gfx.angle[0]=0;
        if(cannon)set_camera_mode(m->area->camera,m->area->camera->defMode,1);
        active=0;
    }
    if(getenv("SMB_SAVE_MODE")&&strcmp(getenv("SMB_SAVE_MODE"),"unlocked")&&m->action==ACT_INTRO_CUTSCENE) {
        static unsigned opening_ticks;
        if(++opening_ticks%120==1)fprintf(stderr,"SMB PLAYTHROUGH OPENING state=%u timer=%u cutscene=%d\n",m->actionState,m->actionTimer,m->area->camera->cutscene);
    }
    int round_press=controller_round_button&&!controller_round_latched;
    controller_round_latched=controller_round_button;
    const char* round_test=getenv("SMB_SCENARIO");
    if(round_press&&smb_round_controls_ready()&&(!getenv("SMB_SMOKE")||(round_test&&!strcmp(round_test,"thematic-rounds"))))round_input_pending=1;
    if(!smb_round_controls_ready())round_input_pending=0;
    /* Coop NPC actions can finish their pose before the textbox closes.
     * The textbox remains authoritative: freeze both combat and host actions,
     * while the normal menu controller continues advancing dialog pages. */
    if(get_dialog_id()!=-1&&(m->action&ACT_GROUP_MASK)!=ACT_GROUP_CUTSCENE&&
       (m->action&ACT_GROUP_MASK)!=ACT_GROUP_AUTOMATIC&&m->health>=0x100) {
        if(active)smb_dialog_floor_observe(m);
        active=0;round_input_pending=0;memset(m->vel,0,sizeof m->vel);m->forwardVel=0;
        return 1;
    }
    if(world_carry||m->heldObj||m->action==ACT_SHOT_FROM_CANNON||m->action==ACT_THROWING||m->action==ACT_HEAVY_THROW||m->action==ACT_WATER_THROW||m->action==ACT_CAUGHT_IN_WHIRLPOOL||m->action==ACT_GETTING_BLOWN||m->health<0x100||(m->action&ACT_GROUP_MASK)==ACT_GROUP_CUTSCENE ||
       (m->action&ACT_GROUP_MASK)==ACT_GROUP_AUTOMATIC) {
        round_input_pending=0;
        if(active) {
            if(smb_dialog_action(m->action))smb_dialog_floor_observe(m);
            fprintf(stderr,"SMB WORLD HANDOFF action=%08x x=%.2f y=%.2f z=%.2f\n",m->action,m->pos[0],m->pos[1],m->pos[2]);
        }
        active=0;return 0;}
    int options_press=controller_options_button&&!controller_options_latched;controller_options_latched=controller_options_button;
    if(options_press)smb_host_change_menu_request();
    if(round_input_pending) {
        round_input_pending=0;
        int result=smb_host_spawn_round();
        fprintf(stderr,"SMB ROUND INPUT frame=%u result=%d source=%s\n",frames,result,round_press?"L3":"F8");
        if(result<0)play_sound(SOUND_MENU_CAMERA_BUZZ,gDefaultSoundArgs);
    }
    smb_host_npcs(m);
    if(!frames&&embedded_health)embedded_health(-1000,0,0);
    if(!embedded_step&&connection<0)connect_worker(path);
    /* The control regression drives the same event-backed keys and SM64
     * button mapping used by live play, rather than injecting native bits. */
    int pad_test=getenv("SMB_SCENARIO")&&!strcmp(getenv("SMB_SCENARIO"),"controller");
    int controls_test=pad_test||(getenv("SMB_SCENARIO")&&!strcmp(getenv("SMB_SCENARIO"),"controls"));
    unsigned controls_phase=frames/120,controls_tick=frames%120;
    if(controls_test) {
        if(!controls_tick){m->pos[0]=-1328;m->pos[1]=270;m->pos[2]=4664;active=0;}
        smb_host_key(SDL_SCANCODE_Q,!pad_test&&controls_phase==1&&controls_tick>=34&&controls_tick<80);
        smb_host_key(SDL_SCANCODE_E,!pad_test&&controls_phase==2&&controls_tick>=34&&controls_tick<80);
        smb_host_key(SDL_SCANCODE_RIGHT,!pad_test&&controls_phase==0&&controls_tick>=85&&controls_tick<101);
        smb_host_key(SDL_SCANCODE_UP,!pad_test&&controls_phase==0&&controls_tick>=105&&controls_tick<115);
        if(pad_test) {
            unsigned buttons=0;
            if(controls_tick>=30&&controls_tick<32)buttons|=1u<<SDL_CONTROLLER_BUTTON_X;
            if(controls_tick>=40&&controls_tick<44)buttons|=1u<<SDL_CONTROLLER_BUTTON_B;
            if(controls_phase==0&&controls_tick>=75&&controls_tick<78)buttons|=1u<<SDL_CONTROLLER_BUTTON_A;
            if(controls_phase==1&&controls_tick>=34&&controls_tick<80)buttons|=1u<<SDL_CONTROLLER_BUTTON_LEFTSHOULDER;
            if(controls_phase==3&&controls_tick>=34&&controls_tick<44)buttons|=1u<<SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
            if(controls_phase==5&&controls_tick>=34&&controls_tick<44)buttons|=1u<<SDL_CONTROLLER_BUTTON_DPAD_UP;
            smb_host_controller_state(buttons,controls_phase==2&&controls_tick>=34&&controls_tick<80?1:0,controls_phase==4&&controls_tick>=34&&controls_tick<44?1:0,1);
            smb_host_controller_look(controls_phase==0&&controls_tick>=85&&controls_tick<101?1:0,
                controls_phase==0&&controls_tick>=105&&controls_tick<115?1:0);
            if(controls_tick==36) {
                unsigned host=smb_host_camera_pad(buttons);
                fprintf(stderr,"SMB CONTROL SEPARATION phase=%u physical=%x combat=%x host_camera=%x host=%x\n",controls_phase,buttons,controller_buttons,host&(R_TRIG|L_TRIG|U_CBUTTONS|D_CBUTTONS|L_CBUTTONS|R_CBUTTONS),host);
            }
        }
    }
    /* Every fighter can take off with a second jump press while airborne.
     * The old chord required a bit no Xbox button emitted. SM64 still owns
     * flight steering, speed, gravity, cap duration and landing/cannon entry. */
    unsigned wing_keys=smb_host_keyboard_buttons();
    unsigned wing_input=controller_active?controller_buttons:(((wing_keys&A_BUTTON)?0x400:0)|((wing_keys&Z_TRIG)?0x200:0));
    if(getenv("SMB_SMOKE")&&getenv("SMB_FLIGHT_REPLAY"))
        wing_input=frames==40?0x200:frames==53?0x400:0;
    static unsigned wing_b,wing_rearm,wing_generation,wing_consume;
    if(!(m->flags&MARIO_WING_CAP)||!m->capTimer||wing_generation!=world_generation||
       (m->action!=ACT_FLYING&&active&&snapshot.grounded))wing_rearm=0;
    wing_generation=world_generation;
    if(!(wing_input&0x200))wing_consume=0;
    if(m->action==ACT_FLYING&&(wing_input&0x200)&&!wing_b){
        wing_consume=wing_rearm=1;
        memset(m->angleVel,0,sizeof m->angleVel);
        m->faceAngle[0]=m->faceAngle[2]=0;
        set_mario_action(m,ACT_FREEFALL,0);
    }
    wing_b=wing_input&0x200;
    static unsigned wing_jump_held;unsigned wing_jump=wing_input&0x400;
    int wing_press=wing_jump&&!wing_jump_held;wing_jump_held=wing_jump;
    static unsigned wing_shield_held;unsigned wing_shield=controller_active?(controller_buttons&0x20):0;
    if(m->action==ACT_FLYING&&wing_shield&&!wing_shield_held)m->input|=INPUT_Z_PRESSED;
    wing_shield_held=wing_shield;
    if((m->flags&MARIO_WING_CAP)&&m->capTimer&&active&&!snapshot.grounded&&wing_press&&
       !wing_consume&&((snapshot.abilities&SMB_JUMPS_SPENT)||
       (wing_rearm&&snapshot.motion>=29&&snapshot.motion<=37&&snapshot.vy<=0))&&m->action!=ACT_FLYING) {
        wing_rearm=0;
        float speed=hypotf(m->vel[0],m->vel[2]);
        if(speed>10)m->faceAngle[1]=atan2s(m->vel[2],m->vel[0]);
        mario_set_forward_vel(m,fmaxf(32,speed));
        float entry_pitch=(float)atan2((double)m->vel[1],(double)m->forwardVel);
        /* Like Mario's triple-jump entry, give a falling fighter a level
         * start. Carry a little upward pitch from a rising jump. */
        m->faceAngle[0]=(s16)lrintf(fmaxf(0,fminf(.14f,entry_pitch*.35f))*(65536.f/6.28318530718f));
        memset(m->angleVel,0,sizeof m->angleVel);m->faceAngle[2]=0;
        set_mario_action(m,ACT_FLYING,1);
        fprintf(stderr,"SMB WING TAKEOFF kind=%u timer=%u original_flight=1 speed=%.3f pitch=%d yaw=%d\n",snapshot.kind,m->capTimer,m->forwardVel,m->faceAngle[0],m->faceAngle[1]);
    }
    unsigned hosted_action=m->action;
    unsigned hosted=m->action==ACT_FLYING?SMB_ENV_WING:(m->action&ACT_FLAG_RIDING_SHELL)?SMB_ENV_SHELL:0;
    static unsigned previous_hosted,hosted_generation;
    int wing_exit=previous_hosted==SMB_ENV_WING&&hosted_generation==world_generation&&!hosted&&
        (m->action==ACT_FREEFALL||m->action==ACT_GROUND_POUND)&&m->health>=0x100;
    if(previous_hosted&&!hosted){active=0;smb_carry_floor_observe(m);}
    previous_hosted=hosted;hosted_generation=world_generation;
    /* Enter below the normal SM64 swim line; keep an existing swimmer wet
     * through the surface so a water jump can carry its full launch velocity. */
    int was_swimming=water_active&&active&&world_changed!=2;
    int floating_support=smb_floating_deck(m->floor)&&fabsf(m->pos[1]-m->floorHeight)<14.f;
    water_active=!hosted&&!floating_support&&m->waterLevel>-10000&&m->pos[1]<m->waterLevel+(was_swimming?20:-70);
    SmbInput cmd={0};cmd.magic=SMB_MAGIC;
    if(hard_landing_pending){cmd.flags|=SMB_ENV_HARD_LANDING;hard_landing_pending=0;}
    if(m->waterLevel>-10000)cmd.water_level=m->waterLevel*.1f;
    if(water_active)cmd.flags|=SMB_ENV_WATER;
    if(hosted){cmd.flags|=hosted|1;cmd.x=m->pos[0]*.1f;cmd.y=m->pos[1]*.1f;cmd.z=m->pos[2]*.1f;}

    /* SM64 already applies its deadzone and caps this vector at radius 64.
     * Normalize that processed range to Melee's full [-1,1] stick. */
    cmd.stick_x=m->controller->stickX/64.f;cmd.stick_y=m->controller->stickY/64.f;
    if(controller_active&&(adventure_move_pad.rawStickX||adventure_move_pad.rawStickY)) {
        /* Use both axes from the same physical sample. The world controller
         * can be reassigned or cleared by the stage transition. */
        extern void adjust_analog_stick(struct Controller*);
        adjust_analog_stick(&adventure_move_pad);
        if(adventure_move_pad.stickMag>0) {
            cmd.stick_x=adventure_move_pad.stickX/64.f;
            cmd.stick_y=adventure_move_pad.stickY/64.f;
        }
    }
    cmd.camera_yaw=m->area->camera->yaw*(6.28318530718f/65536.f);
    if(smb_camera_control.valid&&smb_camera_control.generation==world_generation&&
       smb_camera_control.level==gCurrLevelNum&&smb_camera_control.area==m->area->index)
        cmd.camera_yaw=smb_camera_control.yaw;
    if(water_active&&smb_swim_view.live&&smb_swim_view.generation==world_generation)
        cmd.camera_yaw=smb_swim_view.yaw;
    /* SM64 A=jump, B=normal attack, Z=special, R=shield, L=grab.
     * Melee button bits are explicit protocol values, not SM64's N64 bits. */
    unsigned held=m->controller->buttonDown;
    if(!getenv("SMB_SMOKE"))held=smb_host_keyboard_buttons(); /* Never reinterpret a joystick through SM64 keyboard binds. */
    if(controls_test)held=pad_test?0:(controls_tick>=30&&controls_tick<32?A_BUTTON:0)|
        (controls_tick>=40&&controls_tick<44?Z_TRIG:0)|
        (controls_phase==0&&controls_tick>=75&&controls_tick<78?B_BUTTON:0);
    if(held&A_BUTTON)cmd.buttons|=0x400;
    if(held&B_BUTTON)cmd.buttons|=0x100;
    if(held&Z_TRIG)cmd.buttons|=0x200;
    if(held&R_TRIG)cmd.buttons|=0x20;
    if(held&L_TRIG)cmd.buttons|=0x10;
    const unsigned char* keys=host_keys;
    /* Arrow/right-stick look is camera input, independent of Q/E attacks. */
    if(keys[SDL_SCANCODE_Q])cmd.buttons|=0x8;
    if(keys[SDL_SCANCODE_E])cmd.buttons|=0x40;
    if(controller_active&&(!getenv("SMB_SMOKE")||pad_test))cmd.buttons|=controller_buttons;
    cmd.look_x=controller_look[0]+keys[SDL_SCANCODE_RIGHT]-keys[SDL_SCANCODE_LEFT];
    cmd.look_y=controller_look[1]+keys[SDL_SCANCODE_UP]-keys[SDL_SCANCODE_DOWN];
    cmd.look_x=fmaxf(-1,fminf(1,cmd.look_x));cmd.look_y=fmaxf(-1,fminf(1,cmd.look_y));
    if(getenv("SMB_INPUT_TRACE")&&(cmd.buttons||cmd.look_x||cmd.look_y))fprintf(stderr,"SMB HOST INPUT seq=%u buttons=%x look=%.2f,%.2f q=%u e=%u\n",sequence+1,cmd.buttons,cmd.look_x,cmd.look_y,keys[SDL_SCANCODE_Q],keys[SDL_SCANCODE_E]);
    if(getenv("SMB_SMOKE")&&!controls_test) {
        cmd.stick_x=0;cmd.buttons=0;
        cmd.stick_y=frames<120?.75f:0;
        if(frames>=30&&frames<35)cmd.buttons|=0x400;
        if(frames>=70&&frames<74)cmd.buttons|=0x100;
        if(getenv("SMB_ROSTER_TEST")) {
            if(frames>=100&&frames<104)cmd.buttons|=0x100; /* After slow-fall landing lag. */
            if(frames>=145&&frames<155)cmd.buttons|=0x200;
        }
    }
    smb_scenario(m,&cmd);smb_interaction_input(m,&cmd);smb_finish_input(m,&cmd);smb_swim_control_input(m,&cmd);
    smb_air_test_input(&cmd);
    smb_round_test_input(&cmd);
    if(controller_active&&!getenv("SMB_SMOKE")) {
        /* The left stick remains free 3D movement. On an attack/special,
         * translate its vertical intent to the native spatial selectors. */
        int attack=(cmd.buttons&0x300)!=0;
        if(attack&&fabsf(cmd.stick_y)>.5f&&fabsf(cmd.stick_y)>=fabsf(cmd.stick_x))cmd.buttons|=cmd.stick_y>0?0x8:0x40;
        static int cstick_armed=1;
        float cx=controller_cstick[0],cy=controller_cstick[1],mag=fmaxf(fabsf(cx),fabsf(cy));
        if(mag<.25f)cstick_armed=1;
        int thunder=(snapshot.kind==8||snapshot.kind==36)&&snapshot.motion>=341&&
            snapshot.motion<=366;
        if(thunder) {
            if(!controller_camera_modifier)cmd.look_y=cy;
            if(controller_vertical)cmd.buttons|=controller_vertical>0?0x8:0x40;
        }
        if(!thunder&&!controller_camera_modifier&&cstick_armed&&mag>.65f) {
            cstick_armed=0;cmd.buttons|=0x100;
            if(fabsf(cy)>fabsf(cx)){cmd.buttons|=cy>0?0x8:0x40;cmd.stick_x=cmd.stick_y=0;}
            else {cmd.stick_x=cx>0?1:-1;cmd.stick_y=0;}
        }
    }
    if(water_active) {
        /* L1/L2 (Q/E) retain attack modifiers and independently choose swim
         * depth. These private bits are never injected into the native pad. */
        if(cmd.buttons&0x8)cmd.buttons|=SMB_SWIM_UP;
        if(cmd.buttons&0x40)cmd.buttons|=SMB_SWIM_DOWN;
    }
    if(wing_consume)cmd.buttons&=~0x200u;
    if(hosted)cmd.buttons=cmd.stick_x=cmd.stick_y=0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_WORLD_FIRE_TEST")) {
        cmd.buttons=0;
        cmd.stick_x=cmd.stick_y=0;
    }
    if(character_menu_open==3){cmd.buttons=0;cmd.stick_x=cmd.stick_y=cmd.look_x=cmd.look_y=0;}
    if(character_input_latch) {
        if(!cmd.buttons&&fabsf(cmd.stick_x)<.15f&&fabsf(cmd.stick_y)<.15f)character_input_latch=0;
        cmd.buttons=0;cmd.stick_x=cmd.stick_y=cmd.look_x=cmd.look_y=0;
    }
    /* Pair the sampled input with the fighter's motion in the normal session
     * log. Keep a sparse heartbeat so a missing axis can be distinguished
     * from an idle or disconnected controller. */
    if(frames%60==0&&(cmd.stick_x||cmd.stick_y||frames%300==0||getenv("SMB_INPUT_TRACE")))
        fprintf(stderr,"SMB MOVE INPUT frame=%u level=%d pad=%d stick=%d,%d world=%.2f,%.2f move=%.2f,%.2f yaw=%.3f velocity=%.2f,%.2f action=%08x\n",
                frames,gCurrLevelNum,controller_active,adventure_move_pad.rawStickX,adventure_move_pad.rawStickY,
                m->controller->stickX,m->controller->stickY,cmd.stick_x,cmd.stick_y,cmd.camera_yaw,
                snapshot.vx,snapshot.vz,m->action);
    /* Reuse SM64's surface-specific downhill acceleration, steering and drag. */
    static int sliding;static float slide_x,slide_z,slide_entry_speed,slide_boost;
    if(!active||world_changed==2){sliding=0;slide_x=slide_z=slide_boost=0;}
    int grounded=active&&world_changed!=2&&snapshot.grounded&&m->floor&&fabsf(m->pos[1]-m->floorHeight)<120;
    int slide_pose=(snapshot.motion>=14&&snapshot.motion<24)||(sliding&&(smb_slide_locomotion(snapshot.motion)||snapshot.motion==24)); /* Keep the lock through grounded jump startup. */
    int combat_input=(cmd.buttons&(0x100|0x200|0x20|0x10))!=0;
    int slide_course=smb_slide_course();
    if(!hosted&&!water_active&&grounded&&slide_pose&&!snapshot.shielding&&!snapshot.grab_active&&(!combat_input||sliding)&&(sliding||mario_floor_is_slippery(m))) {
        extern s32 update_sliding(struct MarioState*,f32);
        if(!sliding){sliding=1;slide_x=m->vel[0];slide_z=m->vel[2];slide_entry_speed=hypotf(slide_x,slide_z);fprintf(stderr,"SMB SLIDE BEGIN frame=%u normal_y=%.5f type=%x\n",frames,m->floor->normal.y,m->floor->type);}
        m->slideVelX=slide_x;m->slideVelZ=slide_z;
        m->slideYaw=hypotf(slide_x,slide_z)>1?atan2s(slide_z,slide_x):atan2s(m->floor->normal.z,m->floor->normal.x);
        m->forwardVel=hypotf(slide_x,slide_z);
        float steer=hypotf(cmd.stick_x,cmd.stick_y);
        m->intendedMag=fminf(1,steer)*32;
        if(steer>.1f)m->intendedYaw=atan2s(-cmd.stick_y,cmd.stick_x)+(s16)(cmd.camera_yaw*(65536.f/6.28318530718f));
        float forward=steer>.1f?fminf(1,steer)*coss(m->intendedYaw-m->slideYaw):0;
        float boost_target=fmaxf(0,(forward-.55f)/.45f);
        slide_boost+=fmaxf(-.12f,fminf(.12f,boost_target-slide_boost));
        cmd.buttons&=0x400;cmd.look_x=cmd.look_y=0; /* Only jump while grounded sliding. */
        float weight=100,width=12,factor=1;
        if(slide_course&&embedded_slide_profile&&!embedded_slide_profile(&weight,&width))factor=smb_slide_factor(weight,width);
        float falcon=snapshot.kind==2?1.f:0.f; /* Ft_Kind_Captain */
        float pace=1+.03f*falcon+.15f*slide_boost;
        float scale=factor*pace;
        if(slide_course){m->slideVelX/=scale;m->slideVelZ/=scale;m->forwardVel/=scale;}
        int stopped=update_sliding(m,4.f);slide_x=m->slideVelX;slide_z=m->slideVelZ;
        if(slide_course){slide_x*=scale;slide_z*=scale;}
        float speed=hypotf(slide_x,slide_z),limit=slide_course?100.f*scale:smb_slide_speed_limit(m->floor->normal.y,slide_entry_speed)*pace;
        if(!stopped&&speed>.01f) {
            float target=fminf(limit,speed+1.6f*slide_boost+.2f*falcon);
            slide_x*=target/speed;slide_z*=target/speed;
            m->slideVelX=slide_x;m->slideVelZ=slide_z;m->forwardVel=target;
            speed=target;
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_SLIDE_TRACE"))fprintf(stderr,"SMB SLIDE COURSE level=%d area=%d weight=%.3f width=%.3f factor=%.5f speed=%.5f limit=%.3f buttons=%x boost=%.4f\n",gCurrLevelNum,m->area->index,weight,width,factor,speed,limit,cmd.buttons,slide_boost);

        if(!stopped){
            if(hypotf(slide_x,slide_z)>10){play_sound(SOUND_MOVING_TERRAIN_SLIDE+m->terrainSoundAddend,m->marioObj->header.gfx.cameraToObject);m->particleFlags|=PARTICLE_DUST;}
            cmd.flags|=32;cmd.slope_velocity[0]=slide_x*.05f;cmd.slope_velocity[2]=slide_z*.05f;}
        else {sliding=0;slide_boost=0;}
        if(getenv("SMB_SCENARIO")&&frames%10==0)fprintf(stderr,"SMB SLIDE VELOCITY frame=%u x=%.4f z=%.4f normal_y=%.5f\n",frames,slide_x,slide_z,m->floor->normal.y);
    } else {sliding=0;slide_x=slide_z=slide_boost=0;}
    if(smb_host_cannon_rim(m)||
       (gCurrLevelNum==LEVEL_CASTLE&&m->area&&m->area->index==3&&
        m->pos[0]>4010.f&&m->pos[0]<4285.f&&m->pos[2]>1859.f&&m->pos[2]<2134.f&&
        m->pos[1]>=-1280.f&&m->pos[1]<-972.f))cmd.flags|=SMB_ENV_NO_LEDGE;
    cmd.buttons&=~pole_button_latch;
    if(pole_exit.kind){
        cmd.flags|=SMB_ENV_POLE_EXIT|SMB_ENV_RESUME_FACING;
        if(pole_exit.kind==2)cmd.flags|=SMB_ENV_POLE_ATTACK;
        if(pole_exit.kind==3)cmd.flags|=SMB_ENV_POLE_DROP;
        cmd.platform_yaw=pole_exit.yaw;memcpy(cmd.slope_velocity,pole_exit.velocity,sizeof pole_exit.velocity);
        cmd.buttons=0;cmd.stick_x=cmd.stick_y=cmd.look_x=cmd.look_y=0;pole_exit.kind=0;
    }
    if(launch){cmd.flags&=~32u;cmd.flags|=128|(cannon?256:0);memcpy(cmd.slope_velocity,release_velocity,sizeof release_velocity);}
    if(lava_bounce){cmd.flags&=~32u;cmd.flags|=SMB_ENV_LAVA_BOUNCE;if(cold_water_bounce)cmd.flags|=SMB_ENV_COLD_WATER_BOUNCE;memcpy(cmd.slope_velocity,lava_push,sizeof lava_push);}
    if(bully_shove){
        float dx=m->pos[0]-bully->oPosX,dz=m->pos[2]-bully->oPosZ;
        if(hypotf(dx,dz)<1.f){dx=-sins(m->faceAngle[1]);dz=-coss(m->faceAngle[1]);}
        cmd.flags&=~32u;cmd.flags|=SMB_ENV_BULLY_SHOVE;
        cmd.slope_velocity[0]=dx;cmd.slope_velocity[2]=dz;
        int big=bully->oBehParams2ndByte==BULLY_BP_SIZE_BIG;
        cmd.slope_velocity[1]=fminf(big?56.f:40.f,(big?44.f:29.f)+.35f*fabsf(m->forwardVel));
    }
    if(respawn_pending){cmd.flags|=64;cmd.spawn_headroom=m->ceil?fmaxf(0,(m->ceilHeight-m->pos[1])*.1f):80.f;respawn_pending=0;host_dead=0;fprintf(stderr,"SMB WORLD REBIRTH lives=%d\n",m->numLives);}

    static int stream_floor_correction;
    if(!active||world_changed==2) {
        stream_floor_correction=0;
        pound_air=pound_land=0;
        if(smb_dialog_floor_resume(m))cmd.flags|=SMB_ENV_DIALOG_SUPPORT;
        if(floating_support)cmd.flags|=SMB_ENV_DIALOG_SUPPORT;
        if(smb_cannon_landing_support(m)) {
            cmd.flags|=SMB_ENV_DIALOG_SUPPORT|SMB_ENV_RESUME_FACING;
            cmd.platform_yaw=m->faceAngle[1]*(6.28318530718f/65536.f);
        }
        if(m->prevAction==ACT_EXIT_LAND_SAVE_DIALOG&&(m->action==ACT_IDLE||m->action==ACT_WALKING)) {
            struct Surface* floor=NULL;
            float y=find_floor(m->pos[0],m->pos[1]+30,m->pos[2],&floor);
            if(smb_dialog_support_floor(floor)&&isfinite(y)&&fabsf(m->pos[1]-y)<24) {
                m->floor=floor;m->floorHeight=y;m->pos[1]=y+3;
                cmd.flags|=SMB_ENV_DIALOG_SUPPORT;
                if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB PAINTING SAVE SUPPORT floor=%.3f\n",y);
            }
        }
        smb_carry_floor_resume(m);
        fprintf(stderr,"SMB WORLD RESUME action=%08x x=%.2f y=%.2f z=%.2f\n",m->action,m->pos[0],m->pos[1],m->pos[2]);
        cmd.flags|=1|(world_damage_resume?0:4);world_damage_resume=0;cmd.x=m->pos[0]*.1f;cmd.y=m->pos[1]*.1f;cmd.z=m->pos[2]*.1f;
        if(scripted_facing.ready&&(cmd.flags&4)){cmd.flags|=SMB_ENV_RESUME_FACING;cmd.platform_yaw=scripted_facing.yaw;scripted_facing.ready=0;
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB SCRIPT FACING RESUME yaw=%.6f action=%08x\n",cmd.platform_yaw,m->action);}
        active=1;
    } else if(snapshot.grounded||smb_attached()||stream_floor_correction) {
        if(smb_attached())smb_hanging_displacement(m);
        float delta[3]={m->pos[0]-snapshot.x*10,m->pos[1]-snapshot.y*10,m->pos[2]-snapshot.z*10};
        /* The native damage step supplies the displacement for this shove.
         * Skip the horizontal separation stock Mario applied in the contact frame. */
        if(bully_shove)delta[0]=delta[2]=0.f;
        if(fabsf(delta[0])+fabsf(delta[1])+fabsf(delta[2])>.01f) {
            cmd.flags|=2;cmd.x=delta[0]*.1f;cmd.y=delta[1]*.1f;cmd.z=delta[2]*.1f;
        }
        struct Object* platform=m->marioObj->platform;
        if(platform&&platform->oAngleVelYaw) {cmd.flags|=16;cmd.platform_yaw=platform->oAngleVelYaw*(6.28318530718f/65536.f);}
    }
    if(wing_exit&&!water_active&&world_changed!=2) {
        cmd.flags|=SMB_ENV_WING_EXIT|SMB_ENV_RESUME_FACING;
        cmd.platform_yaw=m->faceAngle[1]*(6.28318530718f/65536.f);
        for(unsigned i=0;i<3;i++)cmd.slope_velocity[i]=m->vel[i]*.05f;
        fprintf(stderr,"SMB WING EXIT yaw=%.5f velocity=%.3f,%.3f,%.3f\n",cmd.platform_yaw,cmd.slope_velocity[0],cmd.slope_velocity[1],cmd.slope_velocity[2]);
    }
    if(stomp_pending) {
        cmd.flags|=1|SMB_ENV_BOUNCE;cmd.flags&=~(4u|128u|256u);
        cmd.x=m->pos[0]*.1f;cmd.y=m->pos[1]*.1f;cmd.z=m->pos[2]*.1f;
        cmd.slope_velocity[0]=snapshot.vx;cmd.slope_velocity[1]=stomp_pending;cmd.slope_velocity[2]=snapshot.vz;stomp_pending=0;
    }
    smb_bitfs_scaling_deck(m,&cmd);
    if(adventure_party.count)smb_guest_inputs(character_menu_open||hosted);
    smb_host_npc_environment(m);
    smb_host_actor_water(m,&cmd);
    if(water_active&&m->floor&&!(m->flags&MARIO_METAL_CAP)&&!(cmd.flags&(1|128|SMB_ENV_BOUNCE|SMB_ENV_BULLY_SHOVE|SMB_ENV_LAVA_BOUNCE))) {
        extern void apply_water_current(struct MarioState*,Vec3f);
        extern u32 perform_water_full_step(struct MarioState*,Vec3f);
        Vec3f current={0};
        apply_water_current(m,current);
        if(current[0]||current[1]||current[2]) {
            /* The native collision slice only sees motion along the facing
             * axis. Sweep the full current through SM64 water collision,
             * then send just the accepted displacement to the fighter. */
            Vec3f next={m->pos[0]+current[0],m->pos[1]+current[1],m->pos[2]+current[2]};
            next[1]=fminf(next[1],fmaxf(m->pos[1],m->waterLevel-80.f));
            perform_water_full_step(m,next);
            cmd.flags|=2;
            cmd.x=m->pos[0]*.1f-snapshot.x;
            cmd.y=m->pos[1]*.1f-snapshot.y;
            cmd.z=m->pos[2]*.1f-snapshot.z;
        }
    }
    smb_host_inhale_prepare(&cmd,active&&!hosted&&!water_active);
    /* Native fighter movement bypasses Mario's pushing action. Match the
     * metal box's cardinal motion and floor test once per host frame. */
    if(gCurrLevelNum==LEVEL_BITS&&snapshot.grounded&&!hosted&&!(cmd.flags&1)&&
       snapshot.motion>=14&&snapshot.motion<=23&&hypotf(cmd.stick_x,cmd.stick_y)>.35f){
        float c=cosf(cmd.camera_yaw),s=sinf(cmd.camera_yaw);
        float x=cmd.stick_x*c-cmd.stick_y*s,z=-cmd.stick_x*s-cmd.stick_y*c;
        int dx=fabsf(x)>fabsf(z)?(x>0?1:-1):0,dz=dx?0:(z>0?1:-1);
        for(int i=0;i<OBJECT_POOL_CAPACITY;i++){
            struct Object* box=&gObjectPool[i];
            if(!(box->activeFlags&ACTIVE_FLAG_ACTIVE)||box->behavior!=segmented_to_virtual(bhvPushableMetalBox))continue;
            float bx=box->oPosX-m->pos[0],bz=box->oPosZ-m->pos[2],ahead=bx*dx+bz*dz;
            if(ahead<90||ahead>202||fabsf(bx*dz-bz*dx)>150||fabsf(box->oPosY-m->pos[1])>60)continue;
            struct Surface* floor=NULL;
            float y=find_floor(box->oPosX+150*dx,box->oPosY,box->oPosZ+150*dz,&floor);
            if(floor&&fabsf(y-box->oPosY)<8&&box->oForwardVel==0){
                box->oMoveAngleYaw=atan2s(dz,dx);
                box->oPosX+=4*dx;box->oPosZ+=4*dz;
                play_sound(SOUND_ENV_METAL_BOX_PUSH,box->header.gfx.cameraToObject);
            }
            break;
        }
    }
    int repositioning=(cmd.flags&1)!=0;
    int was_grounded=active&&snapshot.grounded;float fall_speed=snapshot.vy;
    native_grab_target=NULL;
    for(int step=0;step<2;step++) {
        int plunging=(snapshot.abilities&SMB_HEAVY_BOX_IMPACT)&&!snapshot.grounded&&snapshot.vy<0;
        unsigned feedback_before=snapshot.abilities;
        cmd.sequence=++sequence;
        if(embedded_step) {
            smb_boss_homing();
            if(embedded_step(&cmd,&snapshot)){fprintf(stderr,"SMB HOST FAIL embedded step\n");exit(2);}
        } else {io_full(&cmd,sizeof cmd,1);io_full(&snapshot,sizeof snapshot,0);}
        if(snapshot.magic!=SMB_MAGIC||snapshot.sequence!=sequence||snapshot.bones>SMB_BONES)exit(2);
        if(embedded_step&&snapshot.reserved!=sequence) {
            fprintf(stderr,"SMB HOST FAIL tick count expected=%u actual=%u\n",sequence,snapshot.reserved);exit(2);
        }
        {unsigned prior=snapshot.hit_count;smb_star_contacts();smb_host_apply_hits();snapshot.hit_count=prior;}
        smb_host_move_feedback(m,feedback_before);
        smb_host_heavy_box_contact(plunging);
        smb_host_inhale_finish(m);
        cmd.flags&=32|SMB_ENV_WATER|SMB_ENV_HOSTED|SMB_ENV_NO_LEDGE;
        if(hosted)cmd.flags|=1;
    }
    if(hosted) {
        m->action=hosted_action;frames++;
        if(embedded_step&&getenv("SMB_EMBED_TEST_PAUSE")&&frames==90){
            fprintf(stderr,"SMB HOST PAUSE begin native_ticks=%u\n",snapshot.reserved);usleep(1000000);
            fprintf(stderr,"SMB HOST PAUSE end native_ticks=%u\n",snapshot.reserved);
        }
        if(getenv("SMB_SMOKE")&&character_menu_open!=3&&frames>= (unsigned)atoi(getenv("SMB_SMOKE_FRAMES")?:"180")) {
            fprintf(stderr,"SMB HOST SMOKE COMPLETE frames=%u\nSMB HOST EMBED COMPLETE pid=%d host_frames=%u native_ticks=%u\n",frames,getpid(),frames,snapshot.reserved);
#ifdef _WIN32
            smb_host_shutdown();
#endif
            exit(0);
        }
        return 0; /* SM64 executes flight/shell movement and its world objects. */
    }
    Vec3f previous_position;memcpy(previous_position,m->pos,sizeof previous_position);
    float* p=m->pos;
    p[0]=snapshot.x*10;p[1]=snapshot.y*10;p[2]=snapshot.z*10;
    for(int k=0;k<3;k++)if(!isfinite(p[k]))exit(2);
    m->vel[0]=snapshot.vx*20;m->vel[1]=snapshot.vy*20;m->vel[2]=snapshot.vz*20;
    m->forwardVel=hypotf(m->vel[0],m->vel[2]);
    stream_floor_correction=0;
    /* Catch thin clock walls between native collision slices. Keep the
     * tangent component so players can still run along the wall. */
    if((gCurrLevelNum==LEVEL_TTC||gCurrLevelNum==LEVEL_RR)&&!smb_attached()&&!royale.state&&!repositioning&&!(m->flags&MARIO_VANISH_CAP)){
        float dx=p[0]-previous_position[0],dz=p[2]-previous_position[2];
        float len=hypotf(dx,dz);
        if(len>1&&len<400)for(int k=0;k<2;k++){
            Vec3f from={previous_position[0],previous_position[1]+40+80*k,previous_position[2]},at;
            Vec3f ray={dx*(1+30/len),p[1]-previous_position[1],dz*(1+30/len)};
            struct Surface* side=NULL;find_surface_on_ray(from,ray,&side,at);
            if(!side||fabsf(side->normal.y)>.25f||side->object)continue;
            float nx=side->normal.x,nz=side->normal.z;
            if(nx*dx+nz*dz>=0)continue;
            float push=30-(p[0]-at[0])*nx-(p[2]-at[2])*nz;
            if(push>0){p[0]+=nx*push;p[2]+=nz*push;stream_floor_correction=1;}
        }
    }
    if(!snapshot.grounded&&m->vel[1]<=0.f) {
        float height;
        struct Surface* deck=smb_floating_deck_crossing(p,previous_position[1],&height);
        if(deck) {
            p[1]=height+1.f;m->vel[1]=0.f;stream_floor_correction=1;
            m->marioObj->platform=gMarioPlatform=deck->object;
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB FLOAT DECK CATCH frame=%u height=%.2f\n",frames,height);
        }
    }
    if(smb_ttm_stream(p)&&m->waterLevel>-10000&&p[1]<m->waterLevel+40) {
        struct Surface* bed=NULL;
        float height=find_floor(p[0],previous_position[1]+24,p[2],&bed);
        /* A narrow lane can miss a submerged triangle as movement crosses
         * into a new slice. Use the original 3D bed to seal that crossing. */
        if(bed&&!bed->object&&bed->normal.y>.55f&&height<=previous_position[1]+24&&
           height>p[1]+.25f&&previous_position[1]-p[1]<90&&
           (bed->type==SURFACE_FLOWING_WATER||bed->type==SURFACE_NOT_SLIPPERY||bed->type==SURFACE_DEFAULT)) {
            p[1]=height+1.f;m->vel[1]=fmaxf(0,m->vel[1]);stream_floor_correction=1;
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB TTM STREAM SUPPORT frame=%u height=%.2f\n",frames,height);
        }
    }
    if(!was_grounded&&snapshot.grounded&&fall_speed<-.5f&&!(snapshot.abilities&SMB_DEDEDE_JUMP_LAND)) {
        /* Falco's fast fall crosses the heavy terrain threshold on routine
         * landings. Use the same light footfall as Fox and Wolf. */
        int heavy=fall_speed< -3.f&&snapshot.kind!=22; /* Ft_Kind_Falco */
        play_mario_landing_sound(m,heavy?SOUND_ACTION_TERRAIN_HEAVY_LANDING:SOUND_ACTION_TERRAIN_LANDING);
        if(getenv("SMB_SMOKE")&&getenv("SMB_SOUND_TRACE"))
            fprintf(stderr,"SMB TERRAIN LAND kind=%u speed=%.3f heavy=%d\n",snapshot.kind,fall_speed,heavy);
    }
    m->floorHeight=find_floor(p[0],p[1]+100,p[2],&m->floor);
    smb_host_recover_floor(m);
    if(snapshot.grounded){m->marioObj->platform=m->floor?m->floor->object:NULL;gMarioPlatform=m->marioObj->platform;}
    m->action=(snapshot.hitboxes||snapshot.grab_active)?ACT_PUNCHING:snapshot.grounded?(sliding?ACT_BUTT_SLIDE:m->forwardVel>1?ACT_WALKING:ACT_IDLE):ACT_FREEFALL;
    if(water_active)m->action=ACT_WATER_IDLE;
    smb_swim_control_after(m);
    if(!was_grounded&&(snapshot.abilities&SMB_DOWN_ATTACK))pound_air=1;
    /* Only a real downward landing or an active grounded down hit may pound
     * a floor. Preserve Melee's animation, velocity and attack hitboxes. */
    int down_hit=0;for(unsigned h=0;h<snapshot.hit_count;h++)if((snapshot.hit[h].flags&32)&&snapshot.hit[h].damage>0)down_hit=1;
    if(snapshot.grounded&&((!was_grounded&&pound_air)||down_hit)) {
        pound_land=3;pound_air=0;
        fprintf(stderr,"SMB GROUND POUND frame=%u kind=%u platform=%d native_motion=%u\n",frames,snapshot.kind,m->marioObj->platform!=NULL,snapshot.motion);
    }
    if(snapshot.grounded&&pound_land){m->action=ACT_GROUND_POUND_LAND;m->actionState=0;m->vel[1]=fminf(-1,m->vel[1]);pound_land--;}
    else if(pound_air&&snapshot.vy<0)m->action=ACT_GROUND_POUND;
    if(!snapshot.grounded&&!(snapshot.abilities&SMB_DOWN_ATTACK)&&!(snapshot.motion>=29&&snapshot.motion<=40))pound_air=0;
    if(getenv("SMB_SCENARIO")&&!strcmp(getenv("SMB_SCENARIO"),"no-fast-fall"))fprintf(stderr,"SMB NO FASTFALL phase=%u tick=%u y=%.6f vy=%.6f fast=%u\n",frames/100,frames%100,snapshot.y,snapshot.vy,!!(snapshot.abilities&4));
    m->faceAngle[1]=atan2s(snapshot.facing[2],snapshot.facing[0]);
    m->marioObj->header.gfx.angle[1]=m->faceAngle[1];
    if(snapshot.grab_active)m->actionArg=0;
    m->flags&=~(MARIO_PUNCHING|MARIO_KICKING);
    smb_try_overhead_grab(m,cmd.buttons,fmaxf(fall_speed,snapshot.vy));
    /* Native capsule intersections already apply world attack messages. */
    m->marioObj->header.gfx.pos[0]=p[0];m->marioObj->header.gfx.pos[1]=p[1];m->marioObj->header.gfx.pos[2]=p[2];
    int door_transition=smb_door_approach(m,&cmd);
    if(frames++%30==0||(getenv("SMB_SCENARIO")&&(!strcmp(getenv("SMB_SCENARIO"),"ledges")||!strcmp(getenv("SMB_SCENARIO"),"walls")))||last_motion!=snapshot.motion||last_hitboxes!=snapshot.hitboxes) {
        fprintf(stderr,"SMB HOST FRAME frame=%u kind=%u motion=%u bones=%u x=%.2f y=%.2f z=%.2f hitboxes=%u grounded=%u coins=%d stars=%d level=%d\n",
                frames,snapshot.kind,snapshot.motion,snapshot.bones,p[0],p[1],p[2],snapshot.hitboxes,snapshot.grounded,m->numCoins,m->numStars,gCurrLevelNum);
        fflush(stderr);
    }
    last_motion=snapshot.motion;last_hitboxes=snapshot.hitboxes;
    if(embedded_camera&&melee_camera_enabled()) {
        if(!embedded_camera(4.f/3,&native_camera))camera_ready=1;
        if(camera_ready&&frames%30==1)fprintf(stderr,"SMB CAMERA provider=melee eye=%.2f,%.2f,%.2f target=%.2f,%.2f,%.2f fov=%.2f yaw=%.5f\n",native_camera.eye[0],native_camera.eye[1],native_camera.eye[2],native_camera.target[0],native_camera.target[1],native_camera.target[2],native_camera.fov,native_camera.yaw);
    }
    if(embedded_step&&getenv("SMB_EMBED_TEST_PAUSE")&&frames==90) {
        fprintf(stderr,"SMB HOST PAUSE begin native_ticks=%u\n",snapshot.reserved);
        usleep(1000000);
        fprintf(stderr,"SMB HOST PAUSE end native_ticks=%u\n",snapshot.reserved);
    }
    const char* smoke_frames=getenv("SMB_SMOKE_FRAMES");
    unsigned smoke_limit=smoke_frames?(unsigned)atoi(smoke_frames):180;
    if(getenv("SMB_SMOKE")&&character_menu_open!=3&&frames>=smoke_limit) {fprintf(stderr,"SMB HOST SMOKE COMPLETE frames=%u\n",frames);
        if(embedded_step)fprintf(stderr,"SMB HOST EMBED COMPLETE pid=%d host_frames=%u native_ticks=%u\n",getpid(),frames,snapshot.reserved);
#ifdef _WIN32
        smb_host_shutdown();
#endif
        exit(0);}
    return !door_transition;
}

extern void smb_gl_stage_marks(const SmbRender*,const float (*)[6],int);
extern void smb_gl_composite(const float*,const float*,const unsigned char*,unsigned,unsigned,int);
extern void smb_gl_composite_f16(const void*,const float*,const unsigned char*,unsigned,unsigned,int);
extern void smb_gl_composite_mapped(const SmbMappedFrame*,int);
extern void smb_gl_composite_region(const SmbRegionFrame*);
extern void smb_gl_composite_region_overlay(const SmbRegionFrame*,int);
static unsigned smb_title_frames,smb_title_transfer_pixels;
extern void smb_gl_composite_cached(unsigned,unsigned,int);
static int smb_half_transfer(void) {
    return embedded_render_f16&&(GLEW_VERSION_3_0||GLEW_ARB_half_float_pixel)&&
        !getenv("SMB_GPU_FLOAT_TRANSFER")&&!getenv("SMB_LIGHTING_PROBE")&&
        !getenv("SMB_EFFECT_PROBE")&&!getenv("SMB_RENDER_DIAGNOSTIC")&&!getenv("SMB_HUD_OCCLUSION_PROBE");
}
static int smb_render_mapped(const SmbRender* request,int overlay) {
    /* Mode 2 is a title overlay with regions, mode 1 retains the HUD path. */
    int title=overlay==2;overlay=overlay!=0;
    if(!smb_half_transfer()||!embedded_render_mapped||!embedded_release_mapped||getenv("SMB_GPU_COPY_TRANSFER"))return 0;
    // Pause freezes the simulation. Reuse the last uploaded stage layer
    // while its camera is stationary. HUD uploads use a separate bank.
    static SmbRender still;
    static unsigned still_sequence;
    static SmbRegionFrame saved;
    static SmbTransferTile* tiles;
    static size_t capacity;
    int paused=!overlay&&smb_pause_melee_visible()&&royale.views<=1;
    if(!overlay){
        if(paused&&saved.width&&still_sequence==snapshot.sequence&&!memcmp(&still,request,sizeof still)){
            extern void smb_gl_replay_region(const SmbRegionFrame*);
            smb_gl_replay_region(&saved);
            return 1;
        }
        saved.width=0;
    }
    if((!overlay||title)&&embedded_render_region) {
        Uint64 region_begin=SDL_GetPerformanceCounter();
        SmbRegionFrame region={0};region.size=sizeof region;
        if(!embedded_render_region(request,&region)) {
            if(region.magic!=SMB_MAGIC||region.size!=sizeof region||region.surface_width!=request->width||region.surface_height!=request->height||
               !region.width||!region.height||(!region.tile_count&&(region.x>region.surface_width||region.y>region.surface_height||
               region.width>region.surface_width-region.x||region.height>region.surface_height-region.y))||
               !region.color||!region.depth||!region.transmission||region.color_pitch<region.width*8||region.plane_pitch<region.width*4) {
                embedded_release_mapped();fprintf(stderr,"SMB HOST FAIL region frame\n");exit(2);
            }
            if(region.tile_count) {
                unsigned cell=region.tile_size+2*((request->flags&SMB_RENDER_ROYALE_RIM)?SMB_ROYALE_GUTTER:1);
                int valid=region.tiles&&(region.tile_size==16||region.tile_size==32||region.tile_size==64)&&region.tile_count<=65535;
                if(valid)for(unsigned i=0;i<region.tile_count;i++) {
                    const SmbTransferTile* tile=&region.tiles[i];unsigned extent=tile->uniform?1:cell;
                    if(tile->x>=region.surface_width||tile->y>=region.surface_height||tile->x%region.tile_size||tile->y%region.tile_size||!tile->width||!tile->height||
                       tile->width>region.surface_width-tile->x||tile->height>region.surface_height-tile->y||tile->uniform>1||
                       tile->atlas_x>=region.width||tile->atlas_y>=region.height||extent>region.width-tile->atlas_x||extent>region.height-tile->atlas_y||
                       (!tile->uniform&&(tile->width>region.tile_size||tile->height>region.tile_size))){valid=0;break;}
                }
                if(!valid){embedded_release_mapped();fprintf(stderr,"SMB HOST FAIL tile frame\n");exit(2);}
            }
            Uint64 region_ready=SDL_GetPerformanceCounter();
            if(title&&getenv("SMB_TITLE_PREVIEW")&&smb_title_frames==21) {
                unsigned pixels=0;
                if(region.tile_count)for(unsigned i=0;i<region.tile_count;i++) {
                    const SmbTransferTile* t=&region.tiles[i];
                    for(unsigned y=0;y<(t->uniform?1:t->height);y++)for(unsigned x=0;x<(t->uniform?1:t->width);x++) {
                        const uint16_t* c=(const uint16_t*)((const unsigned char*)region.color+(size_t)(t->atlas_y+y+(t->uniform?0:1))*region.color_pitch)+(t->atlas_x+x+(t->uniform?0:1))*4;
                        if((c[0]&0x7fff)>0x2a66||(c[1]&0x7fff)>0x2a66||(c[2]&0x7fff)>0x2a66)pixels+=t->uniform?t->width*t->height:1;
                    }
                }
                else for(unsigned y=0;y<region.height;y++)for(unsigned x=0;x<region.width;x++) {
                    const uint16_t* c=(const uint16_t*)((const unsigned char*)region.color+(size_t)y*region.color_pitch)+x*4;
                    pixels+=(c[0]&0x7fff)>0x2a66||(c[1]&0x7fff)>0x2a66||(c[2]&0x7fff)>0x2a66;
                }
                smb_title_transfer_pixels=pixels;
            }
            smb_gl_composite_region_overlay(&region,overlay);
            if(paused&&region.tile_count){
                if(region.tile_count>capacity){
                    SmbTransferTile* more=realloc(tiles,region.tile_count*sizeof *tiles);
                    if(more){capacity=region.tile_count;tiles=more;}
                }
                if(capacity>=region.tile_count){
                    memcpy(tiles,region.tiles,region.tile_count*sizeof *tiles);
                    saved=region;saved.tiles=tiles;
                    saved.color=NULL;saved.depth=NULL;saved.transmission=NULL;
                    still=*request;still_sequence=snapshot.sequence;
                }
            }
            embedded_release_mapped();
            if(getenv("SMB_GPU_TIMING")) {
                double scale=1000.0/SDL_GetPerformanceFrequency();double gpu_ms=(region_ready-region_begin)*scale,gl_ms=(SDL_GetPerformanceCounter()-region_ready)*scale;
                if(gpu_ms+gl_ms>20)fprintf(stderr,"SMB TRANSFER STALL sequence=%u gpu_ms=%.3f gl_ms=%.3f atlas=%ux%u quads=%u\n",snapshot.sequence,gpu_ms,gl_ms,region.width,region.height,region.tile_count);
            }
            return 1;
        }
    }
    SmbMappedFrame frame={0};frame.size=sizeof frame;
    int status=embedded_render_mapped(request,&frame);
    if(status||frame.magic!=SMB_MAGIC||frame.size!=sizeof frame||frame.width!=request->width||frame.height!=request->height||
       !frame.color||!frame.depth||!frame.transmission||frame.color_pitch<frame.width*8||frame.plane_pitch<frame.width*4) {
        embedded_release_mapped();fprintf(stderr,"SMB HOST FAIL mapped frame=%d\n",status);exit(2);
    }
    smb_gl_composite_mapped(&frame,overlay);
    /* Client pixel uploads consume their input before returning. Do not keep
     * a Dawn mapping alive across the next render or library shutdown. */
    embedded_release_mapped();return 1;
}
/* Menu camera is independent of the adventure camera and physics. */
Gfx* smb_host_title_display_list(void) {
    if(!embedded_render)return NULL;
    static Gfx list[2];list[0].words.w0=0xC2000000;list[0].words.w1=0;gSPEndDisplayList(&list[1]);return list;
}
int smb_host_intro_finished(void) {
    if(getenv("SMB_TITLE_PREVIEW"))return 0;
    if(getenv("SMB_SMOKE")||getenv("SMB_TITLE_STARTED"))return 1;
    return getenv("SMB_QUICK_START")&&smb_title_frames>=90;
}
unsigned smb_host_title_frames(void){return smb_title_frames;}
void smb_host_render_title(unsigned w,unsigned h) {
    if(!smb_title_frames)fprintf(stderr,"SMB TITLE OPEN fighter=%s native_3d=1 original_sm64_scene=1 stock_mario_head=0\n",getenv("MELEE3D_NATIVE_CHARACTER"));
    smb_title_frames++;
    float yaw=.4f+sinf(smb_title_frames*.018f)*.35f;
    extern void smb_host_title_frame(unsigned,unsigned,float);
    smb_host_title_frame(w,h,yaw);
}
static void smb_title_timing(Uint64 begin,int fast,unsigned w,unsigned h) {
    if(!getenv("SMB_GPU_TIMING"))return;
    static unsigned count;static Uint64 last;static double render[60],period[60];
    Uint64 end=SDL_GetPerformanceCounter();double hz=SDL_GetPerformanceFrequency();unsigned i=count++%60;
    render[i]=(end-begin)*1000/hz;period[i]=last?(end-last)*1000/hz:0;last=end;
    if(count%60==0) {
        double r[60],p[60];memcpy(r,render,sizeof r);memcpy(p,period,sizeof p);
        for(int j=1;j<60;j++)for(int k=j;k>0&&r[k]<r[k-1];k--){double t=r[k];r[k]=r[k-1];r[k-1]=t;}
        for(int j=1;j<60;j++)for(int k=j;k>0&&p[k]<p[k-1];k--){double t=p[k];p[k]=p[k-1];p[k-1]=t;}
        fprintf(stderr,"SMB TITLE PERFORMANCE path=%s frames=60 render_median_ms=%.3f render_p95_ms=%.3f period_median_ms=%.3f size=%ux%u\n",fast?"mapped":"legacy-float",r[30],r[56],p[30],w,h);
    }
}
void smb_host_title_frame(unsigned w,unsigned h,float yaw) {
    if(!embedded_render||!w||!h)return;
    Uint64 title_begin=SDL_GetPerformanceCounter();
    SmbRender request={0};request.width=w;request.height=h;request.flags=5;request.yaw=yaw;
    request.view[0]=request.view[5]=request.view[10]=1;request.view[7]=-14;request.view[11]=-80;
    float f=1.f/tanf(32.f*.00872664626f),clipNear=1,clipFar=2000;
    request.projection[0]=f*h/w;request.projection[5]=f;
    /* GX eye-space depth spans -1..0; Aurora performs its device conversion. */
    request.projection[10]=-clipNear/(clipFar-clipNear);request.projection[11]=-clipFar*clipNear/(clipFar-clipNear);request.projection[14]=-1;
    if(smb_render_mapped(&request,2)) {
        if(getenv("SMB_TITLE_PREVIEW")&&smb_title_frames==21)fprintf(stderr,"SMB TITLE FIGHTER pixels=%u transfer=mapped\n",smb_title_transfer_pixels);
        smb_title_timing(title_begin,1,w,h);return;
    }
    /* Retain the original float transfer as a compatibility/diagnostic fallback. */
    static unsigned capacity;static float *color,*depth;static unsigned char* transmission;
    if(w*h>capacity){capacity=w*h;color=realloc(color,capacity*16);depth=realloc(depth,capacity*4);transmission=realloc(transmission,capacity*4);if(!color||!depth||!transmission)exit(2);}
    if(embedded_render(&request,color,depth,transmission)){fprintf(stderr,"SMB HOST FAIL title render\n");exit(2);}
    if(smb_title_frames==21){unsigned pixels=0;for(unsigned i=0;i<w*h;i++)if(fabsf(color[i*4])+fabsf(color[i*4+1])+fabsf(color[i*4+2])>.05f)pixels++;fprintf(stderr,"SMB TITLE FIGHTER pixels=%u\n",pixels);}
    smb_gl_composite(color,depth,transmission,w,h,1);smb_title_timing(title_begin,0,w,h);
}
static SmbRender smb_hud_request;
static int smb_hud_pending;
static float smb_hud_alpha=1;
static void smb_host_render_root(SmbRender* request) {
#ifdef SMB_COOP_CAMPAIGN
    extern float gRenderingDelta;
    static struct {unsigned timer;int live,level,area,continuous;float current[3],previous[3],yaw,previous_yaw;} root;
    int area=gMarioState->area?gMarioState->area->index:-1;
    if(!root.live||root.timer!=(unsigned)gGlobalTimer) {
        float distance=0;for(unsigned k=0;k<3;k++){float d=request->position[k]-root.current[k];distance+=d*d;}
        const struct Object* ride=(request->flags&SMB_RENDER_PLATFORM_ROOT)?smb_rider_platform(gMarioState):NULL;
        root.continuous=root.live&&root.timer+1==(unsigned)gGlobalTimer&&root.level==gCurrLevelNum&&root.area==area&&distance<10000&&
            gMarioState->marioObj->header.gfx.skipInterpolationTimestamp!=gGlobalTimer&&
            (ride?ride->header.gfx.skipInterpolationTimestamp!=gGlobalTimer:gLakituState.skipCameraInterpolationTimestamp!=gGlobalTimer);
        memcpy(root.previous,root.current,sizeof root.current);memcpy(root.current,request->position,sizeof root.current);
        root.previous_yaw=root.yaw;root.yaw=request->yaw;root.timer=gGlobalTimer;root.level=gCurrLevelNum;root.area=area;root.live=1;
    }
    extern s16 sCurrPlayMode;
    if(sCurrPlayMode!=0){root.continuous=0;memcpy(root.previous,root.current,sizeof root.current);root.previous_yaw=root.yaw;return;}
    if((request->flags&(1|SMB_RENDER_PLATFORM_ROOT))&&root.continuous&&getenv("SMB_PRESENT_FPS")&&atoi(getenv("SMB_PRESENT_FPS"))>30) {
        float alpha=fmaxf(0,fminf(1,gRenderingDelta));
        for(unsigned k=0;k<3;k++)request->position[k]=root.previous[k]+alpha*(root.current[k]-root.previous[k]);
        float turn=(float)atan2((double)sinf(root.yaw-root.previous_yaw),(double)cosf(root.yaw-root.previous_yaw));
        request->yaw=root.previous_yaw+alpha*turn;
        if(getenv("SMB_SMOKE")&&getenv("SMB_ROOT_TRACE"))fprintf(stderr,"SMB HOST ROOT timer=%u alpha=%.3f physical=%.4f,%.4f,%.4f previous=%.4f,%.4f,%.4f render=%.4f,%.4f,%.4f\n",root.timer,alpha,root.current[0],root.current[1],root.current[2],root.previous[0],root.previous[1],root.previous[2],request->position[0],request->position[1],request->position[2]);
    }
#else
    (void)request;
#endif
}
int smb_host_castle_mirror(void) {
    struct MarioState* m=gMarioState;
    return embedded_render&&embedded_mirror_supported&&embedded_mirror_supported()&&
        active&&!host_dead&&m&&m->area&&gCurrLevelNum==LEVEL_CASTLE&&m->area->index==2&&
        m->pos[0]>1700.f&&m->pos[0]<SMB_CASTLE_MIRROR_X;
}

/* Apply the same relative camera rotation to SM64 scenery and the native
 * fighter renderer. Model-view is column-major in the display-list replay. */
void smb_local_rotate(float* mv,const float* src){
    for(int col=0;col<4;col++){
        const float* v=src+4*col;
        for(int row=0;row<3;row++){
            const float* a=royale.eye_rotation[row];
            mv[col*4+row]=a[0]*v[0]+a[1]*v[1]+a[2]*v[2];
        }
        mv[col*4+3]=v[3];
    }
}
int smb_local_view(int view,int w,int h,int* rect,float* delta){
    if(!view){
        royale.views=0;
        if(royale.state>=R_INTRO&&royale.state<=R_BOSS&&!smb_host_pause_overlay())
            for(int i=0;i<4;i++)if(royale.people&(1u<<i))royale.seat[royale.views++]=i;
    }
    if(royale.views<2)return 1;
    int wide=royale.views==2||(royale.views==3&&view==2);
    int right=!wide&&(view&1),top=view<(royale.views==2?1:2);
    rect[0]=right?w/2:0;rect[1]=top?h/2:0;
    rect[2]=wide?w:right?w-w/2:w/2;rect[3]=top?h-h/2:h/2;
    royale.current_view=view;
    memcpy(royale.rect[view],rect,4*sizeof(int));
    unsigned seat=royale.seat[view];
    const float* p=(royale.alive&(1u<<seat))?royale.p[seat].xyz:royale.watch[seat].focus;
    const typeof(royale.orbit[0])* o=&royale.orbit[royale.seat[view]];
    float c=cosf(royale.pitch),s=sinf(royale.pitch);
    float cy=cosf(o->yaw),sy=sinf(o->yaw),cp=cosf(o->pitch),sp=sinf(o->pitch);
    float basis[3][3]={{cy,0,-sy},{-sp*sy,cp,-sp*cy},{cp*sy,sp,cp*cy}};
    for(int row=0;row<3;row++){
        const float* b=basis[row];
        float* rot=royale.eye_rotation[row];
        rot[0]=b[0];rot[1]=b[1]*c-b[2]*s;rot[2]=b[1]*s+b[2]*c;
        float d=rot[2]*royale.zoom-(row==2?o->distance:0);
        for(int k=0;k<3;k++){
            float v=k==1&&(battle.warp&(1u<<seat))?fminf(p[k],royale.arena[1]+18):p[k];
            d+=b[k]*(royale.camera[k]-v-o->ko_focus[k]);
        }
        delta[row]=10*d;
    }
    memcpy(royale.eye_delta,delta,3*sizeof(float));
    return royale.views;
}
void smb_host_render_native(const float* view,const float* projection,unsigned width,unsigned height,float aspect) {
    if(!embedded_render||!gMarioState||(host_dead&&gMarioState->action!=ACT_DROWNING))return;
    /* Match the actual SM64 framebuffer, including Retina pixels. */
    unsigned w=width,h=height;
    if(royale.views>1){
        int* rect=royale.rect[royale.current_view];
        w=rect[2];h=rect[3];if(w==width)aspect*=.5f;
    }
    static unsigned capacity;static float* rgba;static float* depth;static unsigned char* transmission;
    SmbRender request={0};request.width=w;request.height=h;
    request.flags=active?((smb_vine_live()||gMarioState->action==ACT_FLYING||(gMarioState->action&ACT_FLAG_RIDING_SHELL))?1:0):5;smb_host_presentation_transform(request.position,&request.yaw);
    if(!active&&gMarioState){
        u32 door=gMarioState->action;
        if(door==ACT_PULLING_DOOR||door==ACT_PUSHING_DOOR||door==ACT_WARP_DOOR_SPAWN||
           door==ACT_UNLOCKING_KEY_DOOR||door==ACT_UNLOCKING_STAR_DOOR||door==ACT_ENTERING_STAR_DOOR)
            request.flags|=SMB_RENDER_DOOR;
        if((request.flags&SMB_RENDER_DOOR)&&getenv("SMB_SMOKE")&&getenv("SMB_R_HELD_TEST"))
            fprintf(stderr,"DOOR POSE items=%u action=%u\n",snapshot.item_count,door);
    }
    /* Smooth mode replays the display list between simulation ticks.
     * Query the room on each draw instead of consuming a traversal event. */
    if(smb_host_castle_mirror()) {
        request.flags|=SMB_RENDER_CASTLE_MIRROR;
        if(getenv("SMB_SMOKE")&&frames%30==0)
            fprintf(stderr,"SMB CASTLE MIRROR render frame=%u kind=%u\n",frames,snapshot.kind);
    }
#ifdef SMB_COOP_CAMPAIGN
    extern float gRenderingDelta;
    extern s16 sCurrPlayMode;
    if(sCurrPlayMode==0&&active&&!(request.flags&1)&&getenv("SMB_PRESENT_FPS")&&atoi(getenv("SMB_PRESENT_FPS"))>30) {
        request.flags|=8;
        if(smb_rider_platform(gMarioState))request.flags|=SMB_RENDER_PLATFORM_ROOT;
    }
#endif
    if(royale.state==R_INTRO&&!royale.mode){
        unsigned seat=royale.views>1?royale.seat[royale.current_view]:0;
        request.flags|=SMB_RENDER_INTRO_SEAT|(seat<<9);
    }
    if(royale.state==R_END&&royale.winner<8&&royale.showcase){
        request.flags=5;request.yaw=.25f;
        memcpy(request.position,royale.p[royale.winner].xyz,3*sizeof(float));
    }
    smb_host_render_root(&request);
#ifdef SMB_COOP_CAMPAIGN
    if(request.flags&8)request.yaw=gRenderingDelta;
#endif
    if(getenv("SMB_SMOKE")&&getenv("SMB_PAUSE_SLIDE_TEST")){
        extern s16 sCurrPlayMode;static unsigned paused_frames,paused_sequence;
        if(sCurrPlayMode==2){
            if(!paused_frames)paused_sequence=snapshot.sequence;
            paused_frames++;
            fprintf(stderr,"SMB PAUSE RENDER count=%u sequence=%u flags=%u x=%.5f y=%.5f z=%.5f\n",paused_frames,snapshot.sequence,request.flags,snapshot.x,snapshot.y,snapshot.z);
            if(snapshot.sequence!=paused_sequence||(request.flags&8)){fprintf(stderr,"SMB HOST FAIL paused simulation/interpolation\n");exit(2);}
            if(paused_frames==90)gPauseScreenMode=1; /* Same result as choosing Continue in the real pause menu. */
        }else if(paused_frames>=90&&snapshot.sequence>paused_sequence){fprintf(stderr,"SMB PAUSE RESUMED native_ticks=%u\n",snapshot.sequence);paused_frames=0;}
    }
    for(int row=0;row<3;row++)for(int col=0;col<4;col++)request.view[row*4+col]=view[col*4+row]*(col==3?.1f:1);
    for(int row=0;row<4;row++)for(int col=0;col<4;col++)request.projection[row*4+col]=projection[col*4+row];
    for(int col=0;col<4;col++) {
        request.projection[col]*=aspect;
        request.projection[8+col]=.5f*projection[col*4+2]-.5f*projection[col*4+3];
    }
    request.projection[11]*=.1f;
    if(royale.views>1){
        float mv[16];smb_local_rotate(mv,view);
        for(int row=0;row<3;row++){
            for(int col=0;col<3;col++)request.view[row*4+col]=mv[col*4+row];
            request.view[row*4+3]=(mv[12+row]+royale.eye_delta[row])*.1f;
        }
        memcpy(royale.local_view[royale.current_view],request.view,sizeof royale.view);
        memcpy(royale.local_proj[royale.current_view],request.projection,sizeof royale.projection);
    }
    if(royale.state||royale_adventure_items){
        memcpy(royale.view,request.view,sizeof royale.view);
        memcpy(royale.projection,request.projection,sizeof royale.projection);
    }
    static int first=1;
    if(first) {first=0;float eye[4]={0},clip[4]={0};float point[4]={snapshot.x,snapshot.y+10,snapshot.z,1};
        for(int row=0;row<3;row++)for(int col=0;col<4;col++)eye[row]+=request.view[row*4+col]*point[col];
        eye[3]=1;
        for(int row=0;row<4;row++)for(int col=0;col<4;col++)clip[row]+=request.projection[row*4+col]*eye[col];
        fprintf(stderr,"SMB RENDER CAMERA eye=%.3f,%.3f,%.3f ndc=%.5f,%.5f,%.5f p=%.5f,%.5f\n",eye[0],eye[1],eye[2],clip[0]/clip[3],clip[1]/clip[3],clip[2]/clip[3],request.projection[10],request.projection[11]);
    }
    float shadow[16][6];int count=0;
    if(royale.state==R_END&&embedded_podium_positions){
        float points[16][3];unsigned total=embedded_podium_positions(points);
        for(unsigned i=0;i<total&&i<16;i++){
            float* p=points[i];struct Surface* floor=NULL;
            float ground=find_floor(p[0]*10,p[1]*10+150,p[2]*10,&floor)*.1f;
            if(!floor||floor->normal.y<.5f||floor->type==SURFACE_DEATH_PLANE||fabsf(p[1]-ground)>85)continue;
            float* s=shadow[count++];s[0]=p[0];s[1]=ground+.28f;s[2]=p[2];
            s[3]=-floor->normal.x/floor->normal.y;s[4]=-floor->normal.z/floor->normal.y;s[5]=.69f;
        }
        if(total&&getenv("SMB_SMOKE")&&royale.tick%30==0)fprintf(stderr,"PODIUM actors=%u shadows=%d\n",total,count);
    }
    // The native shadow pass draws all nonzero seats. Seat zero uses
    // the SM64 player proxy, which has no second shadow for the partner.
    SmbFighterState nana;
    if(royale.state!=R_END&&(!royale.state||(royale.alive&1u))&&!embedded_actor_state(0,1,&nana)&&nana.kind==11){
        struct Surface* floor=NULL;
        float ground=find_floor(10*nana.position[0],10*nana.position[1]+24,10*nana.position[2],&floor)*.1f;
        float gap=nana.position[1]-ground;
        if(floor&&floor->normal.y>=.5f&&floor->type!=SURFACE_DEATH_PLANE&&gap<=85&&gap>=-3){
            float* s=shadow[count++];
            s[0]=nana.position[0];s[1]=ground+.24f;s[2]=nana.position[2];
            s[3]=-floor->normal.x/floor->normal.y;s[4]=-floor->normal.z/floor->normal.y;s[5]=.53f*(1-fmaxf(gap,0)/85);
        }
    }
    if(count||royale.state==R_FIGHT)smb_gl_stage_marks(&request,shadow,count);
    if(royale.state)request.flags|=SMB_RENDER_ROYALE_RIM;
    /* Submit the stage before preparing the native fighter pass. */
    if(royale.state==R_FIGHT && w>=3200)glFlush();
    int mapped=smb_render_mapped(&request,0),half=smb_half_transfer();
    if(!mapped) {
        if(w*h>capacity){capacity=w*h;rgba=realloc(rgba,capacity*16);depth=realloc(depth,capacity*4);transmission=realloc(transmission,capacity*4);if(!rgba||!depth||!transmission)exit(2);}
        int status=half?embedded_render_f16(&request,rgba,depth,transmission):embedded_render(&request,rgba,depth,transmission);
        if(status){fprintf(stderr,"SMB HOST FAIL native render\n");exit(2);}
        if(half)smb_gl_composite_f16(rgba,depth,transmission,w,h,0);else smb_gl_composite(rgba,depth,transmission,w,h,0);
    }
    static unsigned portrait_frames;
    if(0&&++portrait_frames==90) {
        unsigned count=0;
        for(unsigned y=h*30/480;y<h*62/480;y++)for(unsigned x=h*44/480;x<h*76/480;x++)if(x<w&&rgba[(y*w+x)*4+3]>.01f)count++;
        fprintf(stderr,"SMB LIVES PIXELS count=%u\n",count);
    }
    static unsigned frames;
    if(getenv("SMB_LIGHTING_PROBE")&&frames%30==0) {
        double luma=0;unsigned count=0;
        for(unsigned y=h/4;y<h*3/4;y++)for(unsigned x=w/3;x<w*2/3;x++) {
            unsigned i=y*w+x;
            if(rgba[i*4+3]>.5f&&depth[i]>.01f&&depth[i]<.9999f) {
                luma+=255*(.2126*rgba[i*4]+.7152*rgba[i*4+1]+.0722*rgba[i*4+2]);count++;
            }
        }
        fprintf(stderr,"SMB LIGHTING LUMA frame=%u pixels=%u mean=%.4f\n",frames,count,count?luma/count:0);
        if(frames==90) {
            FILE* capture=fopen(getenv("SMB_LIGHTING_PROBE"),"wb");
            if(capture){fwrite(&w,4,1,capture);fwrite(&h,4,1,capture);for(unsigned i=0;i<w*h*4;i++){unsigned char c=(unsigned char)(fmaxf(0,fminf(1,rgba[i]))*255);fwrite(&c,1,1,capture);}fclose(capture);}
        }
    }
    if(frames++%90==0&&!half) {
        unsigned pixels=0,rgb_pixels=0,fractional=0,additive=0;float minimum=1,maximum=0;
        for(unsigned i=0;i<w*h;i++){if(rgba[i*4]||rgba[i*4+1]||rgba[i*4+2])rgb_pixels++;}
        for(unsigned i=0;i<w*h;i++)if(rgba[i*4+3]>.001f||rgba[i*4]||rgba[i*4+1]||rgba[i*4+2]){pixels++;if(rgba[i*4+3]>.001f&&rgba[i*4+3]<.999f)fractional++;if(rgba[i*4+3]<.001f&&(rgba[i*4]||rgba[i*4+1]||rgba[i*4+2]))additive++;minimum=fminf(minimum,depth[i]);maximum=fmaxf(maximum,depth[i]);}
        fprintf(stderr,"SMB HOST NATIVE RENDER frame=%u pixels=%u width=%u height=%u depth_min=%.6f depth_max=%.6f rgb_pixels=%u translucent=%u additive=%u framebuffer=%ux%u\n",frames,pixels,w,h,minimum,maximum,rgb_pixels,fractional,additive,width,height);
    }
}

/* Called after every SM64 world/HUD display list, including translucent scenery. */
int smb_host_bowser_health(void);
unsigned smb_host_bowser_max_health(void);
int smb_host_bowser_hud_row(void);
void smb_host_render_hud(void);
void smb_host_render_hud_at(unsigned width,unsigned height) {
    if(!embedded_render||!gMarioState||!gCurrentArea||host_dead||!width||!height)return;
    /* Issued by the host lives HUD, independently of the player model.
     * Hidden painting-entry models must not hide the stock icon. Drawing in
     * the HUD list also places it below the same transition wipe as the count. */
    memset(&smb_hud_request,0,sizeof smb_hud_request);
    smb_hud_request.width=width;smb_hud_request.height=height;smb_hud_request.flags=2;
    if(smb_half_transfer()&&height>480){smb_hud_request.width=(unsigned)((uint64_t)width*480/height);smb_hud_request.height=480;}
    unsigned char *before=NULL,*after=NULL;GLint viewport[4];int x=0,y=0,size=0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_HUD_TRACE")) {
        glGetIntegerv(GL_VIEWPORT,viewport);size=(int)(height*32/480);if(size<1)size=1;
        x=viewport[0]+height*44/480;y=viewport[1]+height-height*62/480;
        before=malloc((size_t)size*size*4);after=malloc((size_t)size*size*4);
        if(!before||!after)exit(2);glReadPixels(x,y,size,size,GL_RGBA,GL_UNSIGNED_BYTE,before);
    }
    smb_hud_alpha=1;smb_hud_pending=1;smb_host_render_hud();
    if(before){unsigned changed=0;glReadPixels(x,y,size,size,GL_RGBA,GL_UNSIGNED_BYTE,after);for(int p=0;p<size*size;p++)if(abs((int)before[p*4]-after[p*4])+abs((int)before[p*4+1]-after[p*4+1])+abs((int)before[p*4+2]-after[p*4+2])>6)changed++;
        fprintf(stderr,"SMB HUD STOCK TRACE level=%d action=%08x model_visible=%d invinc=%d changed_pixels=%u\n",gCurrLevelNum,gMarioState->action,!!(gMarioState->marioObj->header.gfx.node.flags&GRAPH_RENDER_ACTIVE)&&!(gMarioState->marioObj->header.gfx.node.flags&GRAPH_RENDER_INVISIBLE),gMarioState->invincTimer,changed);free(before);free(after);}
}
void smb_host_render_hud(void) {
    if(!smb_hud_pending||!embedded_render)return;smb_hud_pending=0;
    int boss_health=smb_host_bowser_health();
    int boss_row=boss_health>=0?smb_host_bowser_hud_row():0;
    if(boss_health>=0) {
        smb_hud_request.flags|=SMB_RENDER_BOWSER_HUD;
        smb_hud_request.position[0]=(float)boss_health;
        smb_hud_request.position[1]=(float)boss_row;
        smb_hud_request.position[2]=(float)smb_host_bowser_max_health();
    }
    int pause_visible=smb_pause_melee_visible();
    if(pause_visible) {
        smb_hud_request.flags|=SMB_RENDER_MELEE_PAUSE;
        smb_pause_stick(smb_hud_request.position);
        extern int smb_pause_family(void);
        smb_hud_request.position[2]=smb_pause_family()==1?0:-1;
    }
    unsigned w=smb_hud_request.width,h=smb_hud_request.height;
    static unsigned cached_sequence=UINT32_MAX,cached_w,cached_h;
    static int cached_boss_health=-1,cached_boss_row,cached_pause_visible;
    static float cached_pause_stick[3];
    int same_stick=!pause_visible||
        (cached_pause_stick[0]==smb_hud_request.position[0]&&cached_pause_stick[1]==smb_hud_request.position[1]&&cached_pause_stick[2]==smb_hud_request.position[2]);
    int same_sequence=cached_sequence==snapshot.sequence;
    int defer=smb_hud_alpha<.999f&&(uint32_t)(snapshot.sequence-cached_sequence)<=2;
    if(smb_half_transfer()&&!getenv("SMB_GPU_NO_HUD_CACHE")&&(same_sequence||defer)&&cached_boss_health==boss_health&&cached_boss_row==boss_row&&cached_pause_visible==pause_visible&&same_stick&&cached_w==w&&cached_h==h) {
        smb_gl_composite_cached(w,h,1);return;
    }
    static unsigned capacity;static float *color,*depth;static unsigned char* transmission;
    int half=smb_half_transfer(),mapped=smb_render_mapped(&smb_hud_request,1);
    if(!mapped) {
        if(w*h>capacity){capacity=w*h;color=realloc(color,capacity*16);depth=realloc(depth,capacity*4);transmission=realloc(transmission,capacity*4);if(!color||!depth||!transmission)exit(2);}
        int status=half?embedded_render_f16(&smb_hud_request,color,depth,transmission):embedded_render(&smb_hud_request,color,depth,transmission);
        if(status){fprintf(stderr,"SMB HOST FAIL HUD render\n");exit(2);}
    }
    int probe=getenv("SMB_HUD_OCCLUSION_PROBE")&&frames==90;
    float* background=NULL;float depth_before=0,depth_after=0;
    if(probe) {
        glPushAttrib(GL_ALL_ATTRIB_BITS);GLint program;glGetIntegerv(GL_CURRENT_PROGRAM,&program);glUseProgram(0);
        glDisable(GL_TEXTURE_2D);glDisable(GL_BLEND);glDisable(GL_CULL_FACE);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_ALWAYS);glDepthMask(GL_TRUE);
        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
        glColor4f(.28f,.32f,.36f,1);glBegin(GL_QUADS);glVertex3f(-1,-1,-1);glVertex3f(1,-1,-1);glVertex3f(1,-.3f,-1);glVertex3f(-1,-.3f,-1);glEnd();
        glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);glUseProgram(program);glPopAttrib();
        background=malloc((size_t)w*h*12);glReadPixels(0,0,w,h,GL_RGB,GL_FLOAT,background);
        glReadPixels(w/2,h/10,1,1,GL_DEPTH_COMPONENT,GL_FLOAT,&depth_before);
    }
    if(!mapped){if(half)smb_gl_composite_f16(color,depth,transmission,w,h,1);else smb_gl_composite(color,depth,transmission,w,h,1);}
    cached_sequence=snapshot.sequence;cached_w=w;cached_h=h;cached_boss_health=boss_health;cached_boss_row=boss_row;cached_pause_visible=pause_visible;
    if(pause_visible)memcpy(cached_pause_stick,smb_hud_request.position,sizeof cached_pause_stick);
    if(probe) {
        float* result=malloc((size_t)w*h*12);glReadPixels(0,0,w,h,GL_RGB,GL_FLOAT,result);
        glReadPixels(w/2,h/10,1,1,GL_DEPTH_COMPONENT,GL_FLOAT,&depth_after);
        float error=0;unsigned samples=0;
        for(unsigned y=h*3/4;y<h;y++)for(unsigned x=0;x<w;x++) {
            unsigned at=y*w+x,out=(h-1-y)*w+x;
            if(transmission[at*4]<240||transmission[at*4+1]<240||transmission[at*4+2]<240) {
                for(unsigned k=0;k<3;k++)error=fmaxf(error,fabsf(result[out*3+k]-fmaxf(0,fminf(1,color[at*4+k]+background[out*3+k]*transmission[at*4+k]/255.f))));
                samples++;
            }
        }
        fprintf(stderr,"SMB HUD OCCLUSION samples=%u error=%.6f depth_delta=%.6f pass=%d\n",samples,error,fabsf(depth_before-depth_after),samples>100&&error<.02f&&depth_before==depth_after);
        free(background);free(result);
    }
    static unsigned portrait_frames;
    if(++portrait_frames==90&&!half) {
        unsigned count=0;
        for(unsigned y=h*30/480;y<h*62/480;y++)for(unsigned x=h*44/480;x<h*76/480;x++)if(x<w&&color[(y*w+x)*4+3]>.01f)count++;
        fprintf(stderr,"SMB LIVES PIXELS count=%u\n",count);
    }
    static unsigned ticks;if(++ticks%90==0)fprintf(stderr,"SMB HUD OVERLAY frame=%u final_pass=1 depth_test=0\n",frames);
}

#include "sm64_combat.inc"
#include "sm64_royale.inc"
#include "sm64_pause.inc"
#include "sm64_inhale.inc"

static void smb_host_smoke_at(struct MarioState* m,const float* position,float scale) {
    struct Object* smoke=spawn_object_with_scale(m->marioObj,MODEL_SMOKE,bhvWhitePuffSmoke2,scale);
    if(smoke){
        smoke->oPosX=position[0];smoke->oPosY=position[1];smoke->oPosZ=position[2];
    }
}

static void smb_host_dedede_flame(struct MarioState* m,const float* p,float scale,s16 yaw,float speed) {
    /* Reuse the volcano's decorative flame sprite and short ballistic motion. */
    struct Object* flame=spawn_object_with_scale(m->marioObj,MODEL_RED_FLAME,bhvVolcanoFlames,scale);
    if(!flame)return;
    flame->oPosX=p[0];flame->oPosY=p[1];flame->oPosZ=p[2];
    flame->oMoveAngleYaw=yaw;flame->oForwardVel=speed;flame->oVelY=6.f;
}

static void smb_host_dedede_feedback(struct MarioState* m,unsigned previous) {
    static unsigned charge,ticks_since_charge;
    static int released;
    if(snapshot.kind!=38){charge=ticks_since_charge=0;released=0;return;}
    unsigned effects=snapshot.abilities&~previous;
    const int landing=(effects&SMB_DEDEDE_JUMP_LAND)!=0;
    const int dash=(effects&SMB_DEDEDE_DASH_IMPACT)!=0;
    const float x=snapshot.facing[0],z=snapshot.facing[2];
    float p[3]={snapshot.x*10,snapshot.y*10+9.f,snapshot.z*10};
    if(landing||dash) {
        float forward=dash?78.f:0.f,width=landing?82.f:59.f;
        p[0]+=forward*x;p[2]+=forward*z;
        smb_host_smoke_at(m,p,landing?1.22f:.95f);
        float edge[3]={p[0]+z*width,p[1],p[2]-x*width};
        smb_host_smoke_at(m,edge,landing?.91f:.72f);
        edge[0]=p[0]-z*width;edge[2]=p[2]+x*width;
        smb_host_smoke_at(m,edge,landing?.91f:.72f);
        play_sound(SOUND_GENERAL_QUIET_POUND1,m->marioObj->header.gfx.cameraToObject);
        if(landing)set_camera_shake_from_point(SHAKE_POS_SMALL,p[0],p[1],p[2]);
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB DEDEDE IMPACT move=%s frame=%u\n",landing?"super-jump":"dash-attack",frames);
    }
    if(snapshot.abilities&SMB_DEDEDE_HAMMER_CHARGE) {
        ticks_since_charge=0;released=0;
        if(charge<480)charge++;
        if(charge==1||charge%(charge>=150?8:14)==0) {
            /* Keep the charge trail close to the hammer's raised position. */
            const float side=((int)(charge%3)-1)*18.f;
            float ember[3]={p[0]-38.f*x+z*side,p[1]+142.f,p[2]-38.f*z-x*side};
            s16 yaw=atan2s(z,x)+0x8000;
            smb_host_dedede_flame(m,ember,charge>=150?.67f:.49f,yaw,2.5f);
            if(getenv("SMB_SMOKE")&&charge==1)fprintf(stderr,"SMB DEDEDE JET HAMMER charge start frame=%u\n",frames);
        }
    } else if(snapshot.abilities&SMB_DEDEDE_HAMMER_RELEASE) {
        if(released||!snapshot.hitboxes)return;
        released=1;
        for(unsigned i=0;i<snapshot.hit_count;i++) {
            const SmbHit* hit=&snapshot.hit[i];
            if(hit->kind!=38||hit->owner!=0||hit->damage<=0)continue;
            float origin[3]={hit->end[0]*10,hit->end[1]*10,hit->end[2]*10};
            const int strong=charge>=150;
            const unsigned count=strong?5:2;
            s16 yaw=atan2s(z,x);
            for(unsigned j=0;j<count;j++) {
                float side=((float)j-(count-1)*.5f)*27.f;
                float flame[3]={origin[0]+z*side,origin[1]+12.f,origin[2]-x*side};
                smb_host_dedede_flame(m,flame,strong?1.15f:.8f,yaw+(s16)(side*75.f),strong?9.f:5.f);
            }
            smb_host_smoke_at(m,origin,strong?1.22f:.75f);
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB DEDEDE JET HAMMER release charge=%u strong=%d frame=%u\n",charge,strong,frames);
            break;
        }
        charge=0;
    } else {
        released=0;
        if(charge&&++ticks_since_charge>12)charge=0;
    }
}

static void smb_host_move_feedback(struct MarioState* m,unsigned previous) {
    smb_host_dedede_feedback(m,previous);
    if(embedded_scenery_impact) {
        float point[3];int kind;
        while((kind=embedded_scenery_impact(point))) {
            for(unsigned k=0;k<3;k++)point[k]*=10;
            smb_host_smoke_at(m,point,kind==94?.85f:.55f);
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB PROJECTILE SMOKE kind=%d xyz=%.2f,%.2f,%.2f\n",kind,point[0],point[1],point[2]);
        }
    }
    static unsigned previous_yoshi_motion;
    if(snapshot.kind==14) {
        if(snapshot.motion!=previous_yoshi_motion&&(snapshot.motion==359||snapshot.motion==363)&&
           previous_yoshi_motion>=356&&previous_yoshi_motion<=362){
            float pos[3]={snapshot.x*10,snapshot.y*10+38.f,snapshot.z*10};
            smb_host_smoke_at(m,pos,.75f);
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB YOSHI EGG BREAK motion=%u\n",snapshot.motion);
        }
        previous_yoshi_motion=snapshot.motion;
    } else previous_yoshi_motion=0;
    static unsigned hand_slap;
    if(snapshot.kind==3&&snapshot.grounded)for(unsigned h=0;h<snapshot.hit_count;h++) {
        const SmbHit* hit=&snapshot.hit[h];
        if(hit->flags&1||hit->kind!=3||hit->damage<=0||hit->source==hand_slap||
           snapshot.motion!=384)continue;
        hand_slap=hit->source;
        float pos[3]={hit->end[0]*10,snapshot.y*10+9.f,hit->end[2]*10};
        smb_host_smoke_at(m,pos,1.15f);
        set_camera_shake_from_point(SHAKE_POS_SMALL,pos[0],pos[1],pos[2]);
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB HAND SLAP contact=%u\n",hand_slap);
        break;
    }
}
static struct {
    unsigned generation,last_contact;
    int axis;
    float position[3];
} smb_crush;

static int smb_crushing_surface(const struct Surface* surface) {
    struct Object* o=surface?surface->object:NULL;
    if(!o||!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||!o->collisionData)return 0;
    if(smb_whomp(o))return o->oAction>=4&&o->oAction<=6&&o->oFaceAnglePitch>=0x3000;
    if(o->behavior==segmented_to_virtual(bhvGrindel)||o->behavior==segmented_to_virtual(bhvThwomp))
        return o->oAction==2||o->oAction==3||o->oAction==4;
    if(o->behavior==segmented_to_virtual(bhvEyerokHand))
        return o->oAction>=EYEROK_HAND_ACT_SMASH&&o->oAction<=EYEROK_HAND_ACT_DOUBLE_POUND;
    return fabsf(o->oVelX)+fabsf(o->oVelY)+fabsf(o->oVelZ)+fabsf(o->oForwardVel)>.1f||
        o->oAngleVelPitch||o->oAngleVelYaw||o->oAngleVelRoll;
}

static int smb_crush_solid(const struct Surface* s) {
    return s&&s->type!=SURFACE_BURNING&&!(smb_host_surface_flags(s)&(1u|2u|SMB_SURFACE_VANISH));
}

static void smb_host_lava_contact(struct MarioState* m) {
    if(smb_lava_contact.generation!=world_generation||!active||m->health<0x100||
       (smb_lava_contact.in_contact&&m->pos[1]>smb_lava_contact.height+22.f)) {
        memset(&smb_lava_contact,0,sizeof smb_lava_contact);
        smb_lava_contact.generation=world_generation;
    }
    if(!embedded_step||(!active&&!smb_crush.axis)||m->health<0x100||
       (m->action&(ACT_FLAG_RIDING_SHELL|ACT_FLAG_SWIMMING))||
       (m->action&ACT_GROUP_MASK)==ACT_GROUP_CUTSCENE||m->action==ACT_LAVA_BOOST)return;
    if(!smb_crush.axis&&snapshot.vy>.05f)return;
    if(smb_lava_contact.in_contact&&frames<smb_lava_contact.retry_frame)return;
    struct Surface* floor=NULL;
    float height=find_floor(m->pos[0],m->pos[1]-70.f,m->pos[2],&floor);
    if(!floor||floor->type!=SURFACE_BURNING||m->pos[1]>=height+10.f||m->pos[1]<height-35.f)return;
    /* The host action can still be airborne or punching when the native
     * fighter's feet contact lava. Route that contact through the same boost. */
    m->floor=floor;m->floorHeight=height;
    check_lava_boost(m);
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB LAVA CONTACT frame=%u crushed=%d invincibility=%d height=%.2f\n",
        frames,smb_crush.axis,m->invincTimer,height);
}

static int smb_host_lava_escape(struct MarioState* m,float* push) {
    if(!m->floor||m->floor->type!=SURFACE_BURNING)return 0;
    struct Surface* roof=NULL;
    float top=find_ceil(m->pos[0],m->pos[1]+5.f,m->pos[2],&roof);
    const float x=m->pos[0],y=m->pos[1],z=m->pos[2];
    int low_roof=roof&&top>y&&top-y<150.f;
    static const float directions[8][2]={
        {1,0},{.7071f,.7071f},{0,1},{-.7071f,.7071f},
        {-1,0},{-.7071f,-.7071f},{0,-1},{.7071f,-.7071f}
    };
    if(!low_roof) {
        /* A vertical wall can consume the bounce's horizontal momentum while
         * the fighter is still within contact range of the lava. */
        float nx=0.f,nz=0.f;
        for(unsigned i=0;i<8;i++) {
            const float dx=directions[i][0]*76.f,dz=directions[i][1]*76.f;
            Vec3f from={x,y+42.f,z},ray={dx,0.f,dz},hit;
            struct Surface* wall=NULL;
            find_surface_on_ray(from,ray,&wall,hit);
            if(wall&&fabsf(wall->normal.y)<.5f&&wall->normal.x*dx+wall->normal.z*dz<0.f&&
               (wall->type!=SURFACE_VANISH_CAP_WALLS||!(m->flags&MARIO_VANISH_CAP))) {
                nx+=wall->normal.x;nz+=wall->normal.z;
            }
        }
        float length=hypotf(nx,nz);
        if(length<.01f||push[0]*nx+push[2]*nz>.25f*length)return 0;
        push[0]=2.f*nx/length;push[2]=2.f*nz/length;
        return 1;
    }
    for(unsigned reach=64;reach<=384;reach+=64)for(unsigned i=0;i<8;i++) {
        float dx=directions[i][0]*reach,dz=directions[i][1]*reach;
        Vec3f origin={x,y+20.f,z},ray={dx,0,dz},hit;
        struct Surface* wall=NULL;
        find_surface_on_ray(origin,ray,&wall,hit);
        if(wall&&fabsf(wall->normal.y)<.5f&&wall->normal.x*dx+wall->normal.z*dz<0.f)continue;
        struct Surface* ceiling=NULL;
        float clearance=find_ceil(x+dx,y+10.f,z+dz,&ceiling);
        if(!ceiling||clearance>y+165.f) {
            push[0]=2.f*directions[i][0];push[2]=2.f*directions[i][1];
            return 1;
        }
    }
    return 0;
}

static int smb_host_crush(struct MarioState* m) {
    if(active&&(smb_stars()&1)){smb_crush.axis=0;return 0;}
    if(smb_crush.generation!=world_generation||m->health<0x100||
       (m->action&ACT_GROUP_MASK)==ACT_GROUP_CUTSCENE) {
        memset(&smb_crush,0,sizeof smb_crush);smb_crush.generation=world_generation;
    }
    if(!embedded_crush||(!active&&!smb_crush.axis)||m->health<0x100||
       m->flags&(MARIO_METAL_CAP|MARIO_VANISH_CAP))return 0;
    float height=snapshot.kind==5?170.f:150.f;
    struct Surface *floor=NULL,*ceiling=NULL;
    float bottom=find_floor(m->pos[0],m->pos[1]+45.f,m->pos[2],&floor);
    if(m->action==ACT_LAVA_BOOST||(floor&&floor->type==SURFACE_BURNING&&fabsf(bottom-m->pos[1])<65.f)) {
        smb_crush.axis=0;
        return 0;
    }
    float top=find_ceil(m->pos[0],m->pos[1]+4.f,m->pos[2],&ceiling);
    int axis=0;float gap=0.f;Vec3f center={0};
    if(smb_crush_solid(floor)&&smb_crush_solid(ceiling)&&
       (!floor->object||floor->object!=ceiling->object)&&
       (smb_crushing_surface(floor)||smb_crushing_surface(ceiling))&&
       fabsf(bottom-m->pos[1])<65.f&&top>=bottom-6.f&&top-bottom<height) {
        axis=1;gap=top-bottom;
    }
    if(!axis) {
        int nearby=0;
        for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){
            struct Object* o=&gObjectPool[i];
            if(o->collisionData&&(o->activeFlags&ACTIVE_FLAG_ACTIVE)&&
               hypotf(o->oPosX-m->pos[0],o->oPosZ-m->pos[2])<540.f&&
               fabsf(o->oPosY-m->pos[1])<650.f){nearby=1;break;}
        }
        static const float directions[4][2]={{1,0},{0,1},{.7071f,.7071f},{.7071f,-.7071f}};
        for(unsigned i=0;nearby&&i<4;i++) {
            Vec3f origin={m->pos[0],m->pos[1]+height*.5f,m->pos[2]},points[2];
            struct Surface* walls[2]={0};
            for(unsigned k=0;k<2;k++){
                float sign=k?-1.f:1.f;
                Vec3f ray={directions[i][0]*sign*80,0,directions[i][1]*sign*80};
                find_surface_on_ray(origin,ray,&walls[k],points[k]);
            }
            if(!smb_crush_solid(walls[0])||!smb_crush_solid(walls[1])||
               (walls[0]->object&&walls[0]->object==walls[1]->object)||
               fabsf(walls[0]->normal.y)>.25f||fabsf(walls[1]->normal.y)>.25f||
               walls[0]->normal.x*walls[1]->normal.x+walls[0]->normal.z*walls[1]->normal.z>-.7f||
               !(smb_crushing_surface(walls[0])||smb_crushing_surface(walls[1])))continue;
            gap=smb_cam_distance(points[0],points[1]);
            if(gap<(snapshot.kind==5?128.f:100.f)){
                axis=2;
                for(unsigned k=0;k<3;k++)center[k]=(points[0][k]+points[1][k])*.5f;
                break;
            }
        }
    }
    if(axis) {
        if(!smb_crush.axis) {
            if(m->heldObj)mario_drop_held_object(m);
            if(!embedded_crush(12.f))m->invincTimer=30;
            memcpy(smb_crush.position,m->pos,sizeof m->pos);
            fprintf(stderr,"SMB CRUSH START axis=%d clearance=%.2f kind=%u damage=12\n",axis,gap,snapshot.kind);
        }
        smb_crush.axis=axis;smb_crush.last_contact=gGlobalTimer;
        if(axis==1)smb_crush.position[1]=bottom;
        else {smb_crush.position[0]=center[0];smb_crush.position[2]=center[2];}
    }
    if(!smb_crush.axis)return 0;
    unsigned release_delay=smb_crush.axis==1?8u:12u;
    if((unsigned)(gGlobalTimer-smb_crush.last_contact)>=release_delay) {
        smb_crush.axis=0;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB CRUSH RECOVERED frame=%u\n",frames);
        return 0;
    }
    memcpy(m->pos,smb_crush.position,sizeof m->pos);
    return smb_crush.axis;
}

static void smb_eyerok_attack_player(struct MarioState* m) {
    if(gCurrLevelNum!=LEVEL_SSL||!m->area||m->area->index!=3||!active||
       !embedded_health||m->invincTimer||m->flags&(MARIO_METAL_CAP|MARIO_VANISH_CAP))return;
    for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
        struct Object* hand=&gObjectPool[i];
        if(!(hand->activeFlags&ACTIVE_FLAG_ACTIVE)||hand->behavior!=segmented_to_virtual(bhvEyerokHand))continue;
        int slam=hand->oAction==EYEROK_HAND_ACT_SMASH||hand->oAction==EYEROK_HAND_ACT_DOUBLE_POUND;
        int sweep=hand->oAction==EYEROK_HAND_ACT_FIST_PUSH||hand->oAction==EYEROK_HAND_ACT_FIST_SWEEP;
        if((!slam&&!sweep)||(slam&&hand->oVelY>0))continue;
        float low[3],high[3];if(!smb_whomp_bounds(hand,low,high))continue;
        if(m->pos[0]<low[0]-35||m->pos[0]>high[0]+35||m->pos[2]<low[2]-35||m->pos[2]>high[2]+35||
           m->pos[1]+95<low[1]||m->pos[1]>=high[1]-8)continue;
        int rc=embedded_health(slam?14:10,m->pos[0]-hand->oPosX,m->pos[2]-hand->oPosZ);
        if(!rc){m->invincTimer=30;m->hurtCounter=0;fprintf(stderr,"SMB EYEROK ATTACK hand=%u slam=%d kind=%u\n",i,slam,snapshot.kind);}
        break;
    }
}


static struct {
    unsigned generation,start,end;
} smb_fire_reaction;

static void smb_host_fire_effect(struct MarioState* m) {
    if(smb_fire_reaction.generation!=world_generation||!active||m->health<0x100||
       m->waterLevel-m->pos[1]>50.f||(m->action&(ACT_FLAG_SWIMMING|ACT_FLAG_METAL_WATER))) {
        smb_fire_reaction.end=0;
    }
    if(!smb_fire_reaction.end||frames>=smb_fire_reaction.end)return;
    unsigned elapsed=frames-smb_fire_reaction.start;
    if(elapsed%4)return;
    /* Use a harmless, short-lived flame and follow the fighter during hitstun. */
    for(int side=-1;side<=1;side+=2) {
        struct Object* ember=spawn_object_with_scale(m->marioObj,MODEL_RED_FLAME,bhvFlyguyFlame,1.8f);
        if(!ember)continue;
        float angle=(float)elapsed*.5f+side*1.57f;
        ember->oPosX=m->pos[0]+sinf(angle)*28.f;
        ember->oPosY=m->pos[1]+(side<0?40.f:65.f);
        ember->oPosZ=m->pos[2]+cosf(angle)*28.f;
        ember->oVelY=5.f;
    }
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB FIRE EFFECT frame=%u elapsed=%u\n",frames,elapsed);
}

int smb_host_fire_contact(struct MarioState* m,struct Object* flame) {
#ifdef SMB_COOP_CAMPAIGN
    if(m->playerIndex)return 0;
#endif
    if(m!=gMarioState||!active||!embedded_actor_world_hit)return 0;
    /* SM64 flame contact normally starts a burning action that drains health
     * directly. Convert that contact into a fire hit owned by the fighter. */
    SmbHit hit=smb_npc_environment_hit(smb_world_flame_damage(flame),1,45,60);
    hit.source=(unsigned)(flame-gObjectPool)+1;
    hit.start[0]=hit.end[0]=flame->oPosX*.1f;
    hit.start[1]=hit.end[1]=flame->oPosY*.1f;
    hit.start[2]=hit.end[2]=flame->oPosZ*.1f;
    int result=embedded_actor_world_hit(0,0,&hit,1);
    if(result>0) {
        /* Stock fire can overlap for several updates during the hit. Use the
         * same world-contact recovery interval as the other fighter hits. */
        m->invincTimer=30;
        if(result==1) {
            smb_fire_reaction.generation=world_generation;
            smb_fire_reaction.start=frames;
            smb_fire_reaction.end=frames+12;
            play_sound(SOUND_MOVING_LAVA_BURN,m->marioObj->header.gfx.cameraToObject);
        }
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB WORLD FIRE HIT level=%d frame=%u damage=%.2f result=%d\n",
                                      gCurrLevelNum,frames,hit.damage,result);
    }
    return 1;
}

static void smb_host_fire_test(struct MarioState* m) {
    static unsigned fired;
    static int prepared;
    static float before;
    if(gCurrLevelNum!=LEVEL_WDW||!active||frames<70)return;
    if(!prepared) {
        struct Surface* floor=NULL;
        float x=-2280.f,z=-2280.f,y=find_floor(x,4000.f,z,&floor);
        if(!floor||y<=find_water_level(x,z)+100.f) {
            fprintf(stderr,"SMB HOST FAIL no dry platform for fire test\n");
            exit(2);
        }
        m->pos[0]=x;m->pos[1]=y;m->pos[2]=z;
        memset(m->vel,0,sizeof m->vel);
        m->floor=floor;m->floorHeight=y;
        set_mario_action(m,ACT_IDLE,0);
        active=0;
        prepared=1;
        return;
    }
    if(frames<85)return;
    if(!fired&&m->waterLevel-m->pos[1]<0.f) {
        /* This is the projectile spawned by Wet-Dry World's Fire Spitter.
         * Its own update installs INTERACT_FLAME and its stock hitbox. */
        struct Object* shot=spawn_object_relative_with_scale(1,0,48,25,5.f,m->marioObj,
                                                             MODEL_RED_FLAME_SHADOW,bhvSmallPiranhaFlame);
        if(!shot)return;
        shot->oMoveAngleYaw=m->faceAngle[1]+0x8000;
#ifdef SMB_COOP_CAMPAIGN
        shot->oSmallPiranhaFlameStartSpeed=20.f;
        shot->oSmallPiranhaFlameEndSpeed=15.f;
        shot->oSmallPiranhaFlameModel=MODEL_RED_FLAME_SHADOW;
#else
        shot->oSmallPiranhaFlameUnkF4=20.f;
        shot->oSmallPiranhaFlameUnkF8=15.f;
        shot->oSmallPiranhaFlameUnkFC=MODEL_RED_FLAME_SHADOW;
#endif
        before=snapshot.percent;
        fired=frames;
    } else if(!fired&&frames>=110) {
        fprintf(stderr,"SMB HOST FAIL fire test did not create a projectile\n");
        exit(2);
    } else if(fired&&frames==fired+18) {
        if(snapshot.percent<before+8.f) {
            fprintf(stderr,"SMB HOST FAIL Fire Spitter damage before=%.2f after=%.2f\n",before,snapshot.percent);
            exit(2);
        }
        fprintf(stderr,"SMB FIRE TEST PASS kind=%u before=%.2f after=%.2f\n",snapshot.kind,before,snapshot.percent);
    }
}

void smb_host_post_interactions(struct MarioState* m) {
    if(royale.state)return;
    smb_eyerok_attack_player(m);
    if(embedded_step&&embedded_health&&m->health>=0x100) {
        if(m->healCounter){if(water_active)air_heal_pending+=m->healCounter*64.f;embedded_health(-m->healCounter*1.25f,0,0);m->healCounter=0;}
        if(m->hurtCounter&&m->action!=ACT_LAVA_BOOST) {
            float x=0,z=-1;if(m->interactObj){x=m->pos[0]-m->interactObj->oPosX;z=m->pos[2]-m->interactObj->oPosZ;}
            embedded_health(m->hurtCounter*2.f,x,z);m->hurtCounter=0;m->health=air_remaining;m->invincTimer=30;
            /* Amp contact has already delivered the native launch. Letting
             * land shock run on the host would resume just inside the floor
             * with a fresh Fall pose and discard that launch and its ECB. */
            if(active&&m->action==ACT_SHOCKED) {
                set_mario_action(m,snapshot.grounded?ACT_IDLE:ACT_FREEFALL,0);
                if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB AMP NATIVE HIT frame=%u floor=%.2f\n",frames,m->floorHeight);
            }
        }
        if(active)m->health=air_remaining;
    }
    if(active&&native_grab_target) {
        m->interactObj=native_grab_target;m->input|=INPUT_INTERACT_OBJ_GRABBABLE;
    }
    if(active&&!(snapshot.abilities&(SMB_INHALE_ACTIVE|SMB_INHALE_OCCUPIED))&&
       (snapshot.grab_active||native_grab_target)&&mario_check_object_grab(m)) {
        if(m->action==ACT_PICKING_UP) {
            /* Native grabs have no preceding Mario punch animation. */
            mario_grab_used_object(m);m->actionState=1;
            m->marioBodyState->grabPos=(m->heldObj->oInteractionSubtype&INT_SUBTYPE_GRABS_MARIO)?GRAB_POS_HEAVY_OBJ:GRAB_POS_LIGHT_OBJ;
            if(water_active&&m->heldObj->behavior==segmented_to_virtual(bhvKoopaShellUnderwater)) {
                /* The native grab already selected and held the shell. Enter
                 * the stock underwater pickup phase at the current depth. */
                set_mario_action(m,ACT_WATER_PUNCH,0);
                m->actionState=2;
                set_mario_animation(m,MARIO_ANIM_WATER_PICK_UP_OBJ);
            } else {
                set_mario_animation(m,m->marioBodyState->grabPos==GRAB_POS_HEAVY_OBJ?MARIO_ANIM_GRAB_HEAVY_OBJECT:MARIO_ANIM_PICK_UP_LIGHT_OBJ);
            }
        }
        if(embedded_hold)embedded_hold();
        world_carry=1;active=0;fprintf(stderr,"SMB WORLD GRAB action=%08x\n",m->action);
    }
}

/* Held jumps use host collision/gravity, but the stock "without turn" path
 * fixes facing and limits side movement. Steer a bounded horizontal velocity
 * toward the actual analog direction, with no change to flight time. */
int smb_host_carry_air(struct MarioState* m) {
    if(!embedded_step||m!=gMarioState||!m->heldObj||(m->action!=ACT_HOLD_JUMP&&m->action!=ACT_HOLD_FREEFALL))return 0;
    float mag=(m->input&INPUT_NONZERO_ANALOG)?fminf(1,m->intendedMag/32.f):0;
    float tx=32*mag*sins(m->intendedYaw),tz=32*mag*coss(m->intendedYaw);
    float dx=tx-m->vel[0],dz=tz-m->vel[2],length=hypotf(dx,dz),accel=mag>0?1.5f:.35f;
    if(length>accel){dx*=accel/length;dz*=accel/length;}
    m->vel[0]+=dx;m->vel[2]+=dz;m->slideVelX=m->vel[0];m->slideVelZ=m->vel[2];m->forwardVel=hypotf(m->vel[0],m->vel[2]);
    if(mag>.1f){s16 turn=m->intendedYaw-m->faceAngle[1];m->faceAngle[1]+=(s16)fmaxf(-4096,fminf(4096,turn));}
    return 1;
}
int smb_host_shell_mount(void){return embedded_step&&active&&snapshot.grounded;}

int smb_host_shielded(void) {return embedded_step&&active&&snapshot.shielding;}

int smb_host_update_health(struct MarioState* m) {
    if(embedded_step&&m->action==ACT_FLYING&&(m->particleFlags&PARTICLE_DUST)){
        m->particleFlags=(m->particleFlags&~PARTICLE_DUST)|PARTICLE_SPARKLES;
    }
    if(royale.state){m->health=0x880;m->hurtCounter=m->healCounter=0;return 1;}
    if(!embedded_step||!active||m->health<0x100)return 0;
    smb_air_test_before_health(m);
    /* Capture SM64 healing once before its counters are consumed. Damage
     * comes from native applied-hit events, including world hits, so blocked
     * hits cost no air and world damage cannot be counted twice. */
    smb_host_post_interactions(m);
    float damage=embedded_actor_damage(0,0);
    if(water_active&&damage>0)air_hurt_pending+=damage*32.f;
    int cold=(m->area->terrainType&TERRAIN_MASK)==TERRAIN_SNOW;
    extern s8 gDebugLevelSelect;
    if(!(smb_stars()&1))air_remaining=smb_air_step(air_remaining,&air_heal_pending,&air_hurt_pending,
        water_active,!!(m->flags&MARIO_METAL_CAP),cold,m->pos[1]>=m->waterLevel-140,
        !!(m->action&ACT_FLAG_INTANGIBLE),gDebugLevelSelect);
    if(air_remaining<0x100){air_remaining=0xff;m->health=0xff;set_mario_action(m,ACT_DROWNING,0);fprintf(stderr,"SMB WATER DROWN native_action=1\n");}
    else m->health=air_remaining;
    if(water_active&&air_remaining<0x300)play_sound(SOUND_MOVING_ALMOST_DROWNING,gDefaultSoundArgs);
    if(getenv("SMB_SCENARIO")&&water_active&&frames%30==0)fprintf(stderr,"SMB WATER AIR remaining=%d y=%.2f surface=%d metal=%d\n",air_remaining,m->pos[1],m->waterLevel,!!(m->flags&MARIO_METAL_CAP));
    smb_air_test_after_health(m);
    return 1;
}

int smb_host_air_meter(void){return embedded_step&&water_active;}

int smb_host_damage_percent(void) {
    return embedded_step?(int)fmaxf(0,fminf(999,snapshot.percent)):-1;
}

float smb_host_death_clearance(void) {
    /* Native ledge hangs and recoveries extend below the walkable floor.
     * Trigger SM64's normal death warp near its death plane, after recovery. */
    return embedded_step&&active?100.f:2048.f;
}

void smb_host_recover_floor(struct MarioState* m) {
    /* This floor is for SM64 bookkeeping only. Never move a fighter
     * or invent a platform under a launched player. */
    if(embedded_step&&royale.state>=R_INTRO&&royale.state<=R_END&&!m->floor){
        for(int i=-1;i<SMB_ROYALE_SEATS;i++){
            const float* a=i<0?royale.arena:royale.start[i];
            float y=find_floor(10*a[0],10*a[1]+250,10*a[2],&m->floor);
            if(m->floor){m->floorHeight=y;return;}
        }
        return;
    }
    if(embedded_step&&active&&!m->floor) {
        struct Surface* overhead=NULL;
        float height=find_floor(m->pos[0],m->pos[1]+400,m->pos[2],&overhead);
        if(!overhead&&embedded_support) {
            float point[3];if(!embedded_support(point))height=find_floor(point[0]*10,point[1]*10,point[2]*10,&overhead);
        }
        /* Above a nearby real edge, a native jump can safely have no floor
         * directly beneath its capsule. This is bookkeeping, never a snap. */
        if(overhead&&height-m->pos[1]<400) {
            m->floor=overhead;m->floorHeight=height;
        }
    }
}

void smb_host_warp_requested(struct MarioState* m,int op) {
    if(embedded_step&&(getenv("SMB_SCENARIO")||getenv("SMB_SMOKE"))) {
        static unsigned logged;if(logged++<30)fprintf(stderr,"SMB WORLD WARP op=%d action=%08x active=%d motion=%u x=%.2f y=%.2f z=%.2f floor=%.2f type=%x ticks=%u\n",op,m->action,active,snapshot.motion,m->pos[0],m->pos[1],m->pos[2],m->floorHeight,m->floor?m->floor->type:0xffff,sequence);
    }
}

int smb_host_owns_collision(void) { return embedded_step&&active; }
static struct {struct Object* owner;unsigned generation,frame;float position[3];s16 angles[3];} smb_hang_anchor;
static void smb_hanging_displacement(struct MarioState* m) {
    struct Object* o=smb_hang_anchor.owner;
    if(!o||!smb_attached()||smb_hang_anchor.generation!=world_generation||!(o->activeFlags&ACTIVE_FLAG_ACTIVE)){smb_hang_anchor.owner=NULL;return;}
    Vec3f relative={snapshot.x*10-smb_hang_anchor.position[0],snapshot.y*10-smb_hang_anchor.position[1],snapshot.z*10-smb_hang_anchor.position[2]},local,next;
    Mat4 before,after;Vec3f zero={0};Vec3s angles={(s16)o->oFaceAnglePitch,(s16)o->oFaceAngleYaw,(s16)o->oFaceAngleRoll};
    mtxf_rotate_zxy_and_translate(before,zero,smb_hang_anchor.angles);linear_mtxf_transpose_mul_vec3f(before,local,relative);
    mtxf_rotate_zxy_and_translate(after,zero,angles);linear_mtxf_mul_vec3f(after,next,local);
    for(unsigned k=0;k<3;k++)m->pos[k]=next[k]+(&o->oPosX)[k];
    if(getenv("SMB_SMOKE")&&getenv("SMB_PLATFORM_TRACE"))fprintf(stderr,"SMB HANG FOLLOW frame=%u object=%u delta=%.3f,%.3f,%.3f\n",frames,(unsigned)(o-gObjectPool),m->pos[0]-snapshot.x*10,m->pos[1]-snapshot.y*10,m->pos[2]-snapshot.z*10);
}
struct Object* smb_host_hanging_platform(void) {
    if(!embedded_step||!active||!smb_attached()||!embedded_support){smb_hang_anchor.owner=NULL;return NULL;}
    struct Object* owner=smb_hang_anchor.generation==world_generation?smb_hang_anchor.owner:NULL;
    if(owner&&(!(owner->activeFlags&ACTIVE_FLAG_ACTIVE)||gGlobalTimer-smb_hang_anchor.frame>1))owner=NULL;
    if(!owner){
        float point[3];struct Surface* floor=NULL;
        if(!embedded_support(point)){
            float y=find_floor(point[0]*10,point[1]*10-65,point[2]*10,&floor);
            if(floor&&fabsf(y-point[1]*10)<70)owner=floor->object;
        }
        smb_hang_anchor.owner=NULL;
    }
    if(owner){smb_hang_anchor.owner=owner;smb_hang_anchor.generation=world_generation;smb_hang_anchor.frame=gGlobalTimer;
        for(unsigned k=0;k<3;k++)smb_hang_anchor.position[k]=(&owner->oPosX)[k];
        smb_hang_anchor.angles[0]=owner->oFaceAnglePitch;smb_hang_anchor.angles[1]=owner->oFaceAngleYaw;smb_hang_anchor.angles[2]=owner->oFaceAngleRoll;}
    return owner;
}

int smb_host_sound(unsigned sound) {
    /* Peach's opening letter shares bank 2 with Mario. Match only her sample
     * identity, allowing its normal priority/flag variants through. */
    if((sound&0xf0ff0000u)==(SOUND_PEACH_DEAR_MARIO&0xf0ff0000u)){
        if(getenv("SMB_SOUND_TRACE"))fprintf(stderr,"SMB WORLD SOUND allowed=peach_intro sound=%08x\n",sound);
        return 0;
    }
    /* Star-entry vocals live in the menu bank, outside Mario's voice bank. */
    unsigned id=sound&0xffff0000u;
    if(getenv("SM64_MELEE_LIBRARY")&&((sound>>28)==2||
       id==(SOUND_MENU_STAR_SOUND_LETS_A_GO&0xffff0000u)||
       id==(SOUND_MENU_STAR_SOUND_OKEY_DOKEY&0xffff0000u)||
       id==(SOUND_MENU_COIN_ITS_A_ME_MARIO&0xffff0000u))){
        if(getenv("SMB_SOUND_TRACE"))fprintf(stderr,"SMB WORLD SOUND suppressed=host_player_voice sound=%08x\n",sound);
        return 1;
    }
    if(!embedded_step)return 0;
    /* Native fighters own their voices, including world damage. Keep the
     * host's terrain, enemy, UI and adventure sounds, without Mario vocals. */
    if((sound>>28)==2) {
        if(getenv("SMB_SOUND_TRACE"))fprintf(stderr,"SMB WORLD SOUND suppressed=mario_voice sound=%08x\n",sound);
        return 1;
    }
    if(!getenv("SMB_SOUND_TRACE"))return 0;
    const char* event=NULL;
    if(sound==SOUND_MARIO_ATTACKED)event="damage";
    if(sound==SOUND_MARIO_HRMM)event="grab";
    if(sound==SOUND_MARIO_SO_LONGA_BOWSER||sound==SOUND_MARIO_HERE_WE_GO)event="throw_or_star";
    if((sound&0xffff0000u)==(SOUND_ACTION_TERRAIN_LANDING&0xffff0000u)||
       (sound&0xffff0000u)==(SOUND_ACTION_TERRAIN_HEAVY_LANDING&0xffff0000u))event="landing";
    if(event)fprintf(stderr,"SMB WORLD SOUND event=%s sound=%08x engine=sm64\n",event,sound);
    return 0;
}

void smb_host_thrown(struct MarioState* m) {
    if(!embedded_step||!m->heldObj)return;
    fprintf(stderr,"SMB WORLD THROW state=%d x=%.2f y=%.2f z=%.2f holp=%.2f,%.2f,%.2f\n",m->heldObj->oHeldState,m->heldObj->oPosX,m->heldObj->oPosY,m->heldObj->oPosZ,m->marioBodyState->heldObjLastPosition[0],m->marioBodyState->heldObjLastPosition[1],m->marioBodyState->heldObjLastPosition[2]);
}

int smb_host_recovery_heart(struct MarioState* m,int picked_up) {
    if(!embedded_recovery_heart||m!=gMarioState)return 0;
    if(picked_up&&m->health>=0x100)embedded_recovery_heart();
    return 1;
}

void smb_host_coin(struct MarioState* m,int value) {
    if(royale.state){
        /* The host follows the first survivor, including after a P1 KO. */
        if((royale.state==R_FIGHT||royale.state==R_BOSS)&&value>0){
            for(int i=0;i<8;i++)if(royale.alive&(1u<<i)){
                royale.p[i].healed+=fminf(r_cap_hp-royale.p[i].hp,5.f*value);
                r_earn(i,value,0,0);
                royale.p[i].hp=fminf(r_cap_hp,royale.p[i].hp+5.f*value);
                royale.p[i].air[0].heal+=256.f*value;
                royale.p[i].flash=royale.tick+18;break;
            }
        }
        m->healCounter=0;return;
    }
    if(!embedded_health||value<=0)return;
    career_update(m,value);
    if(water_active)air_heal_pending+=value*256.f;
    embedded_health(-10.f*value,0,0);m->healCounter=0;
    fprintf(stderr,"SMB COIN HEAL value=%d removed=%.1f\n",value,10.f*value);
}

int smb_host_camera_feedback_allowed(void) {
    if(!embedded_step)return 1;
    int intentional=fabsf(controller_look[0])>.3f||fabsf(controller_look[1])>.3f||controller_vertical||
        host_keys[SDL_SCANCODE_LEFT]||host_keys[SDL_SCANCODE_RIGHT]||host_keys[SDL_SCANCODE_UP]||host_keys[SDL_SCANCODE_DOWN];
    static Uint32 last;static int played;Uint32 now=SDL_GetTicks();
    if(!intentional||(played&&(Uint32)(now-last)<300))return 0;
    played=1;last=now;return 1;
}
void smb_host_camera_buttons(struct Camera* camera) {
    (void)camera;

}

int smb_host_camera_r(unsigned buttons){return embedded_step?0:(buttons&R_TRIG);}
