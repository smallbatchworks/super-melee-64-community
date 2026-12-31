/* Host traversal runs inside the native lane-local physics callback. Damage,
 * attacks and specials still use their real Melee state machines. */
#include <melee/ft/fighter.h>
#include <melee/ft/ftanim.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/ftmetal.h>
#include <melee/ft/kinds/ftCommon/ftCo_Jump.h>
#include <melee/ft/kinds/ftCommon/ftCo_AttackAir.h>
#include <melee/ft/kinds/ftCommon/ftCo_Attack100.h>
#include <melee/ft/kinds/ftCommon/ftCo_JumpAerial.h>
#include <melee/ft/kinds/ftKirby/forward.h>
static struct {HSD_GObj* object;unsigned active,ticks;float horizontal,vertical;} cannon_flights[2];
static unsigned hosted_poses[2];
void smb_native_pole_exit(HSD_GObj* object,const SmbInput* command) {
    Fighter* fp=object->user_data;
    fp->facing_dir=1;m3d_SetLane(fp,sinf(command->platform_yaw),cosf(command->platform_yaw));
    fp->x8c_kb_vel=fp->xD4_unk_vel=(Vec3){0};fp->gr_vel=fp->xF0_ground_kb_vel=0;fp->fall_fast=false;
    if(command->flags&SMB_ENV_POLE_DROP){ftCommon_8007D5D4(fp);ftCo_Fall_Enter(object);}
    else {
        fp->input.lstick[0].x=fp->input.lstick[0].y=0;fp->mv.co.jump.x0=true;
        ftCo_Jump_Enter(object);
        if(command->flags&SMB_ENV_POLE_ATTACK){
            /* Dispatch the fighter's real neutral aerial, including Link/G&W. */
            fp->input.pressed_buttons=HSD_PAD_A;fp->input.cstick[0].x=fp->input.cstick[0].y=0;
            ftCo_AttackAir_CheckItemThrowInput(object);
        }
    }
    fp->self_vel=(Vec3){hypotf(command->slope_velocity[0],command->slope_velocity[2]),command->slope_velocity[1],0};
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB POLE NATIVE kind=%d mode=%s motion=%d vx=%.4f vy=%.4f\n",fp->kind,(command->flags&SMB_ENV_POLE_DROP)?"drop":(command->flags&SMB_ENV_POLE_ATTACK)?"attack":"jump",fp->motion_id,fp->self_vel.x,fp->self_vel.y);
}
static struct {HSD_GObj* object;unsigned active,ticks;float vertical;} stomp_flights[2];
void smb_native_stomp_start(HSD_GObj* object,const float* v) {
    Fighter* fp=object->user_data;unsigned sub=fp->is_sub_fighter?1:0;
    ftCommon_8007D5D4(fp);ftCo_Fall_Enter(object);
    fp->self_vel.y=v[1];fp->fall_fast=false;
    float lx,lz;m3d_GetLane(fp,&lx,&lz);fp->self_vel.x=v[0]*lx+v[2]*lz;
    stomp_flights[sub].object=object;stomp_flights[sub].active=1;stomp_flights[sub].ticks=0;stomp_flights[sub].vertical=v[1];
}

#ifndef SMB_ENV_METAL
#define SMB_ENV_METAL 4096u
#endif
#ifndef SMB_ENV_CAP_MANAGED
#define SMB_ENV_CAP_MANAGED 8192u
#endif
#ifndef SMB_SWIM_UP
#define SMB_SWIM_UP 0x10000u
#define SMB_SWIM_DOWN 0x20000u
#endif
extern int smb_native_remote_controlled(Fighter*);
static struct {HSD_GObj* object;unsigned flags;float water_level;} actor_environment[GM_MAX_PLAYERS][2];
static struct {HSD_GObj* object;unsigned wet,escaping,driving,cutter_active,paddle_ticks,paddle_exit;float horizontal,cutter_frame,cutter_elapsed;} swim_state[GM_MAX_PLAYERS][2];
int smb_embed_actor_environment(unsigned seat,unsigned sub,unsigned flags,float water_level) {
    if(seat>=19||sub>1||(flags&~(SMB_ENV_WATER|SMB_ENV_METAL|SMB_ENV_CAP_MANAGED))||!isfinite(water_level)||fabsf(water_level)>10000)return -1;
    HSD_GObj* object=Player_GetEntityAtIndex(seat,sub);
    if(!object){memset(&actor_environment[seat][sub],0,sizeof actor_environment[seat][sub]);return -2;}
    actor_environment[seat][sub].object=object;actor_environment[seat][sub].flags=flags;
    actor_environment[seat][sub].water_level=water_level;return 0;
}
static int smb_native_actor_water(Fighter* fp,float* level) {
    if(fp->player_idx>=19||fp->is_sleeping||smb_native_remote_controlled(fp))return 0;
    unsigned seat=fp->player_idx,sub=fp->is_sub_fighter?1:0;
    if(actor_environment[seat][sub].object==fp->gobj) {
        *level=actor_environment[seat][sub].water_level;
        return (actor_environment[seat][sub].flags&SMB_ENV_WATER)!=0;
    }
    /* The primary's existing command remains valid for older hosts. Nana
     * shares the surface, but her own position decides whether she is wet. */
    if(!seat&&(host_environment.flags&SMB_ENV_WATER)) {
        *level=host_environment.water_level;
        return !sub||fp->cur_pos.y<*level-7;
    }
    return 0;
}
static Vec3 smb_native_swim_intent(void) {
    float yaw=host_environment.camera_yaw,c=cosf(yaw),s=sinf(yaw);
    return (Vec3){host_environment.stick_x*c-host_environment.stick_y*s,0,
                  -host_environment.stick_x*s-host_environment.stick_y*c};
}
static float smb_native_water_stick(Fighter* fp,float* along,int* depth) {
    extern SmbRoyaleFrame smb_battle;
    unsigned buttons=host_environment.buttons;
    if(smb_battle.active&&fp->player_idx<SMB_ROYALE_SEATS&&!fp->is_sub_fighter){
        const SmbInput* pad=&smb_battle.pad[fp->player_idx];
        if(smb_battle.human&(1u<<fp->player_idx)){
            *depth=!!(pad->buttons&SMB_SWIM_UP)-!!(pad->buttons&SMB_SWIM_DOWN);
            float lx,lz;m3d_GetLane(fp,&lx,&lz);
            float forward=(pad->stick_x*lx-pad->stick_y*lz)*fp->facing_dir;
            *along=.8f*fmaxf(0,forward)*fp->facing_dir;
            return fminf(1,hypotf(pad->stick_x,pad->stick_y));
        }
        if(pad->flags&1){
            float dy=pad->y-fp->cur_pos.y;
            *depth=dy>3?1:dy< -3?-1:0;
            *along=fp->input.lstick[0].x*.8f;
            return fabsf(fp->input.lstick[0].x);
        }
    }
    *depth=!fp->player_idx?(!!(buttons&SMB_SWIM_UP)-!!(buttons&SMB_SWIM_DOWN)):
        fp->input.lstick[0].y>.3f?1:fp->input.lstick[0].y<-.3f?-1:0;
    if(!fp->player_idx&&!fp->is_sub_fighter) {
        Vec3 intent=smb_native_swim_intent();
        float lx,lz;m3d_GetLane(fp,&lx,&lz);
        float forward=(intent.x*lx+intent.z*lz)*fp->facing_dir;
        *along=.8f*fmaxf(0,forward)*fp->facing_dir;
        return fminf(1,hypotf(intent.x,intent.z));
    }
    /* CPU and partner controls have already been projected into this
     * fighter's lane by the native 3D input path. */
    *along=fp->input.lstick[0].x*.8f;
    return fminf(1,fabsf(fp->input.lstick[0].x));
}
static void smb_native_swim_resources(Fighter* fp) {
    /* The resource portion of a landing, without grounding against a floor
     * that does not exist at the water surface. */
    fp->x1968_jumpsUsed=1;fp->x1969_walljumpUsed=0;fp->x2227_b0=false;fp->fall_fast=false;
}
static int smb_native_swim_prepare(Fighter* fp,float* level) {
    if(fp->player_idx>=19)return 0;
    unsigned seat=fp->player_idx,sub=fp->is_sub_fighter?1:0;
    __typeof__(swim_state[0][0])* state=&swim_state[seat][sub];
    if(state->object!=fp->gobj){memset(state,0,sizeof *state);state->object=fp->gobj;}
    if(!((fp->input.held_buttons[0]|fp->input.pressed_buttons)&HSD_PAD_XY))state->paddle_exit=0;
    int wet=host_world&&smb_native_actor_water(fp,level)&&!fp->is_metal&&
        (seat||!(host_environment.flags&SMB_ENV_HOSTED));
    if(!wet){state->wet=state->escaping=state->driving=state->cutter_active=state->paddle_ticks=0;return 0;}
    if(!state->wet){smb_native_swim_resources(fp);state->wet=1;}
    return 1;
}
static int smb_native_swim_multijump(Fighter* fp) {
    return fp->x2D0&&(fp->kind==Ft_Kind_Kirby||fp->kind==38);
}
static int smb_native_swim_flutter(Fighter* fp) {
    return smb_native_swim_multijump(fp)&&fp->motion_id>=fp->x18&&
        fp->motion_id<fp->x18+5;
}
static int smb_native_swim_neutral(Fighter* fp) {
    return ((fp->motion_id>=ftCo_MS_Wait&&fp->motion_id<=ftCo_MS_FallSpecialB)||
        smb_native_swim_flutter(fp))&&
        !fp->stamina_dead&&!fp->x221C_b6&&fp->dmg.x195c_hitlag_frames<=0&&
        !fp->input_disabled&&!fp->victim_gobj&&!fp->x1A5C;
}
#include <melee/ft/kinds/ftDonkey/forward.h>
extern SmbRoyaleFrame smb_battle;
int smb_royale_attack_input(Fighter* fp,int flick,int vertical,float* x,float* y){
    if(fp->item_gobj){
        int kind=itGetKind(fp->item_gobj);
        if(kind==It_Kind_Kusudama||kind==It_Kind_Box){
            *x=.56f*fp->facing_dir;*y=0;return 1;
        }
    }
    if(!smb_battle.active||fp->ground_or_air!=GA_Ground||flick||
       !vertical||fabsf(*y)<.35f)return 0;
    *y=copysignf(.56f,*y);
    return 1;
}
int smb_native_heavy_steering(Fighter* fp) {
    if(!smb_battle.active||!fp->item_gobj||fp->ground_or_air!=GA_Ground)return 0;
    int m=fp->motion_id;
    if(m==ftCo_MS_LiftWait||m==ftCo_MS_LiftWalk1||m==ftCo_MS_LiftWalk2)return 1;
    return fp->kind==Ft_Kind_Donkey&&(m==ftDk_MS_HeavyWait||m==ftDk_MS_HeavyWait2||
        (m>=ftDk_MS_HeavyWalkSlow&&m<=ftDk_MS_HeavyWalkFast));
}

int smb_native_swim_steering(Fighter* fp) {
    float level;
    return !fp->player_idx&&!fp->is_sub_fighter&&fp->pad_port<4&&
        smb_native_swim_neutral(fp)&&smb_native_swim_prepare(fp,&level);
}
#include <melee/ft/kinds/ftCommon/ftCo_Wait.h>
#include <melee/ft/kinds/ftCommon/ftCo_Fall.h>
/* One confirm per attacking motion, scoped to the actual fighter (Nana
 * has her own motion). The input hook already runs after native hitlag. */
static struct {
    Fighter* owner;
    unsigned spawn;
    int motion,dir,confirmed;
} turbo_input[SMB_ROYALE_SEATS][2];
static int turbo_direction(Fighter* fp){
    float x=fp->input.lstick[0].x*fp->facing_dir,y=fp->input.lstick[0].y;
    if(fabsf(y)>.3f&&fabsf(y)>=fabsf(x))return y>0?2:-2;
    return x>.3f?1:x<-.3f?-1:0;
}
static struct {
    Fighter* owner;
    unsigned spawn;
    float rate,bonus;
    int frames,held;
} bat_charge[SMB_ROYALE_SEATS][2];
#include <melee/ft/kinds/ftCaptain/forward.h>
/* Falcon can chain into a second bat animation while holding A.
 * Only his family uses this index for a bat. Keep one charge per swing. */
static int smb_bat_smash(Fighter* fp){
    return fp->motion_id==ftCo_MS_BatSwing4||
        ((fp->kind==Ft_Kind_Captain||fp->kind==Ft_Kind_Ganon)&&fp->motion_id==ftCa_MS_BatSwing4);
}
float smb_turbo_contact(Fighter* fp,Fighter* victim,float amount,int shield){
    if(smb_battle.active&&fp&&fp->player_idx<SMB_ROYALE_SEATS&&smb_bat_smash(fp)){
        typeof(bat_charge[0][0])* c=&bat_charge[fp->player_idx][!!fp->is_sub_fighter];
        if(c->owner==fp&&c->spawn==fp->x8_spawnNum)amount*=1.f+c->bonus;
    }
    if(!smb_battle.active||!smb_battle.turbo||!fp||!victim||fp->player_idx>=8||
       victim->player_idx>=8||fp->player_idx==victim->player_idx||
       !(smb_battle.turbo&(1u<<fp->player_idx))||!(smb_battle.alive&(1u<<victim->player_idx)))return amount;
    typeof(turbo_input[0][0])* t=&turbo_input[fp->player_idx][!!fp->is_sub_fighter];
    int m=fp->motion_id;
    if((m>=ftCo_MS_Attack11&&m<=ftCo_MS_AttackAirLw)||
       (m>=ftCo_MS_SwordSwing1&&m<=ftCo_MS_LipstickSwingDash)||m>=ftCo_MS_Count){
        if(t->owner!=fp||t->motion!=m||t->spawn!=fp->x8_spawnNum)t->dir=turbo_direction(fp);
        t->owner=fp;t->spawn=fp->x8_spawnNum;t->motion=m;t->confirmed=1;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_TURBO"))
        fprintf(stderr,"SMB TURBO contact seat=%d victim=%d shield=%d damage=%.2f boosted=%.2f motion=%d\n",
            fp->player_idx,victim->player_idx,shield,amount,amount*1.25f,m);
    return amount*1.25f;
}
static int smb_turbo_input(Fighter* fp){
    unsigned n=fp->player_idx;
    if(!smb_battle.active||n>=8)return 0;
    typeof(turbo_input[0][0])* t=&turbo_input[n][!!fp->is_sub_fighter];
    if(!(smb_battle.turbo&(1u<<n))||smb_battle.freeze||!(smb_battle.alive&(1u<<n))||
       fp->is_sleeping||fp->stamina_dead||fp->x221C_b6||fp->victim_gobj||fp->x1A5C||fp->input_disabled){
        t->confirmed=0;return 0;
    }
    int m=fp->motion_id,dir=turbo_direction(fp);
    if(t->owner!=fp||t->spawn!=fp->x8_spawnNum)t->confirmed=0;
    if(t->confirmed&&t->motion>=ftCo_MS_AttackAirN&&t->motion<=ftCo_MS_AttackAirLw&&
       m==t->motion+ftCo_MS_LandingAirN-ftCo_MS_AttackAirN){
        t->confirmed=0;ft_8008A2BC(fp->gobj);ftCo_Wait_IASA(fp->gobj);return 1;
    }
    if(m!=t->motion||t->owner!=fp||t->spawn!=fp->x8_spawnNum){
        t->owner=fp;t->spawn=fp->x8_spawnNum;t->motion=m;t->dir=dir;t->confirmed=0;return 0;
    }
    if(!t->confirmed||fp->dmg.x195c_hitlag_frames>0)return 0;
    unsigned buttons=fp->input.pressed_buttons;
    int c=fabsf(fp->input.cstick[0].x)>.7f||fabsf(fp->input.cstick[0].y)>.7f;
    if(!(buttons&(HSD_PAD_A|HSD_PAD_B|HSD_PAD_XY|HSD_PAD_LR|HSD_PAD_Z))&&!c&&dir==t->dir)return 0;
    /* Do not reopen the same attack. Leave native jab strings intact. */
    if(m>=ftCo_MS_Count&&(buttons&HSD_PAD_B)&&dir==t->dir)return 0;
    if(m<ftCo_MS_Count&&((buttons&HSD_PAD_A)||c)){
        int aim=dir;
        if(c){
            float x=fp->input.cstick[0].x*fp->facing_dir,y=fp->input.cstick[0].y;
            aim=fabsf(y)>fabsf(x)?(y>0?2:-2):(x>0?1:-1);
        }
        if(m>=ftCo_MS_AttackAirN&&m<=ftCo_MS_AttackAirLw){
            int attack=aim==2?ftCo_MS_AttackAirHi:aim==-2?ftCo_MS_AttackAirLw:
                       aim==1?ftCo_MS_AttackAirF:aim==-1?ftCo_MS_AttackAirB:ftCo_MS_AttackAirN;
            if(attack==m)return 0;
        }else if(aim==t->dir)return 0;
    }
    if(fp->ground_or_air==GA_Air)ftCo_Fall_IASA(fp->gobj);
    else ftCo_Wait_IASA(fp->gobj);
    if(fp->motion_id==m)return 0;
    t->confirmed=0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_TURBO"))fprintf(stderr,"SMB TURBO cancel seat=%u from=%d to=%d\n",n,m,fp->motion_id);
    return 1;
}
#include <melee/ft/ftswing.h>
#include <melee/it/it_26B1.h>
/* In 3D a forward smash may point anywhere in XZ. Route the unprojected
 * attack to the held bat before the ordinary vertical attack checks. */
static int smb_bat_input(Fighter* fp){
    unsigned n=fp->player_idx;
    if(!smb_battle.active||n>=SMB_ROYALE_SEATS)return 0;
    typeof(bat_charge[0][0])* c=&bat_charge[n][!!fp->is_sub_fighter];
    int m=fp->motion_id;
    if(c->owner!=fp||c->spawn!=fp->x8_spawnNum||!smb_bat_smash(fp)){
        c->owner=fp;c->spawn=fp->x8_spawnNum;c->frames=c->held=0;c->bonus=0;
    }
    if(!(smb_battle.human&(1u<<n))||!(smb_battle.alive&(1u<<n))||smb_battle.freeze||
       fp->stamina_dead||fp->is_sleeping||fp->is_sub_fighter||!fp->item_gobj||
       itGetKind(fp->item_gobj)!=It_Kind_Bat)return 0;
    const SmbInput* pad=&smb_battle.pad[n];
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_BAT")&&smb_battle.tick%3==0)
        fprintf(stderr,"SMB BAT t=%u seat=%u motion=%d frame=%.2f speed=%.2f btn=%x charge=%d\n",smb_battle.tick,n,m,fp->cur_anim_frame,fp->frame_speed_mul,pad->buttons,c->frames);
    if(smb_bat_smash(fp)){
        if(fp->cur_anim_frame>=10&&fp->cur_anim_frame<14&&c->frames>=0){
            if((pad->buttons&HSD_PAD_A)&&c->frames<60){
                if(!c->held){
                    c->rate=fp->frame_speed_mul>0?fp->frame_speed_mul:1;
                    /* Zero rate marks the animation as finished in the
                     * native bat callback. Advance <0.1 frame over a full hold. */
                    ftAnim_SetAnimRate(fp->gobj,.001f);c->held=1;
                }
                c->frames++;
                return 1;
            }
            if(c->held){
                c->bonus=.4f*c->frames/60.f;
                if(c->frames==60){
                    fp->mv.co.swing.x0=0; /* no held-A follow-up after auto-release */
                    if(getenv("SMB_SMOKE"))fprintf(stderr,"BAT FULL kind=%d motion=%d bonus=%.2f\n",fp->kind,m,c->bonus);
                }
                ftAnim_SetAnimRate(fp->gobj,c->rate);
            }
            c->frames=-1;c->held=0;
        }
        return 0;
    }
    if(fp->ground_or_air!=GA_Ground||fp->input_disabled||fp->x221C_b6||fp->victim_gobj||fp->x1A5C||
       fp->dmg.x195c_hitlag_frames>0||!((m>=ftCo_MS_Wait&&m<=ftCo_MS_RunBrake)||m==ftCo_MS_SquatWait))return 0;
    if(fp->input.held_buttons[0]&(HSD_PAD_Z|HSD_PAD_LR))return 0;
    int flick=hypotf(pad->look_x,pad->look_y)>.72f&&hypotf(fp->input.cstick[1].x,fp->input.cstick[1].y)<.55f;
    if(!flick&&!(fp->input.pressed_buttons&HSD_PAD_A))return 0;
    float x=flick?pad->look_x:pad->stick_x,z=flick?-pad->look_y:-pad->stick_y;
    float len=hypotf(x,z);
    if(len>.28f)m3d_SetLane(fp,fp->facing_dir*x/len,fp->facing_dir*z/len);
    ftCo_Attack_800CCF58(fp->gobj,flick||len>.72f?2:len>.28f?1:0);
    return 1;
}
int smb_native_water_before_input(Fighter* fp) {
    /* Metal increases launch velocity as well as gravity. Limit the former
     * against this fighter's own data, including partners and form changes.
     * Native item expiry restores the unmodified attributes. */
    if(fp->is_metal&&fp->ft_data&&fp->ft_data->x0){
        const struct ftCo_DatAttrs* base=DP(struct ftCo_DatAttrs,fp->ft_data->x0);
        fp->co_attrs.jump_v_initial_velocity=fminf(fp->co_attrs.jump_v_initial_velocity,1.08f*base->jump_v_initial_velocity);
        fp->co_attrs.hop_v_initial_velocity=fminf(fp->co_attrs.hop_v_initial_velocity,1.08f*base->hop_v_initial_velocity);
    }
    if(fp->motion_id>=ftCo_MS_ItemScopeStart&&fp->motion_id<=ftCo_MS_ItemScopeAirEndEmpty&&
       fp->item_gobj&&!fp->input_disabled&&!fp->dmg.x195c_hitlag_frames){
        Vec3 aim={0};
        if(smb_battle.active&&fp->player_idx<SMB_ROYALE_SEATS){
            const SmbInput* pad=&smb_battle.pad[fp->player_idx];
            aim.x=pad->stick_x;aim.z=-pad->stick_y;
        }else if(!fp->player_idx)aim=smb_native_swim_intent();
        float len=hypotf(aim.x,aim.z);
        if(len>.28f)m3d_SetLane(fp,fp->facing_dir*aim.x/len,fp->facing_dir*aim.z/len);
    }
    if(smb_bat_input(fp))return 1;
    if(smb_turbo_input(fp))return 1;
    float level;if(!smb_native_swim_prepare(fp,&level))return 0;
    /* Final Cutter's downward hold has no animation/IASA exit; retail waits
     * for a real floor. Water instead plays its existing aerial end after
     * the authored downward animation finishes, preserving the full ascent
     * and dive before restoring control through the native end callback. */
    __typeof__(swim_state[0][0])* state=&swim_state[fp->player_idx][fp->is_sub_fighter?1:0];
    if(fp->kind==Ft_Kind_Kirby&&fp->motion_id==ftKb_MS_SpecialAirHi3&&
       fp->ground_or_air==GA_Air&&!fp->stamina_dead&&!fp->x221C_b6&&
       fp->dmg.x195c_hitlag_frames<=0&&!fp->input_disabled&&!fp->victim_gobj&&!fp->x1A5C) {
        float frame=fp->cur_anim_frame,end=ftAnim_8006F484(fp->gobj);
        int remaining=ftAnim_IsFramesRemaining(fp->gobj),complete=!remaining;
        if(!state->cutter_active){state->cutter_active=1;state->cutter_elapsed=0;}
        else {
            state->cutter_elapsed+=fabsf(fp->frame_speed_mul);
            /* The native downward hold can loop a one-frame clip forever.
             * Honor one authored cycle, even if its sampled frame stays1. */
            if(frame+.25f<state->cutter_frame||
               (isfinite(end)&&end>0&&end<=20000&&state->cutter_elapsed>=fmaxf(1,end)))complete=1;
        }
        state->cutter_frame=frame;
        static unsigned traces;
        if(getenv("SMB_SCENARIO")&&traces++<12)fprintf(stderr,"SMB WATER CUTTER frame=%.3f end=%.3f elapsed=%.3f remaining=%d complete=%d\n",frame,end,state->cutter_elapsed,remaining,complete);
        if(complete) {
            Fighter_ChangeMotionState(fp->gobj,ftKb_MS_SpecialAirHi4,Ft_MF_None,0,1,0,NULL);
            fp->self_vel.y=fp->x74_self_accel.y=0;ftPartSetRotX(fp,0,0);state->cutter_active=0;
            if(getenv("SMB_SCENARIO"))fprintf(stderr,"SMB WATER RECOVERY seat=%u sub=%u native_end=kirby_cutter\n",fp->player_idx,fp->is_sub_fighter?1:0);
        }
    } else state->cutter_active=0;
    if(!smb_native_swim_neutral(fp))return 0;
    if(fp->motion_id>=ftCo_MS_FallSpecial&&fp->motion_id<=ftCo_MS_FallSpecialB) {
        /* Helpless fall is the completed recovery, rather than an authored
         * special still in progress. Touching water restores control. */
        ftCo_Fall_Enter(fp->gobj);smb_native_swim_resources(fp);
        if(getenv("SMB_SCENARIO"))fprintf(stderr,"SMB WATER RECOVERY seat=%u sub=%u native_fall=1\n",fp->player_idx,fp->is_sub_fighter?1:0);
    }
    // Keep underwater attacks available without repeated paddle jumps.
    int submerged=smb_battle.active&&fp->cur_pos.y<level-14.f;
    if(submerged){
        fp->input.pressed_buttons&=~HSD_PAD_XY;
        fp->input.held_buttons[0]&=~HSD_PAD_XY;
        state->escaping=0;
    }
    int jump=!!(fp->input.pressed_buttons&HSD_PAD_XY);
    if(smb_native_swim_multijump(fp)&&fp->ground_or_air==GA_Air&&!state->escaping) {
        /* Reset the authored jump index before its IASA can advance it.
         * Holding Jump repeats the first flap near the end of its rise. */
        int attacking=!!(fp->input.pressed_buttons&(HSD_PAD_A|HSD_PAD_B));
        int held=!!((fp->input.held_buttons[0]|fp->input.pressed_buttons)&HSD_PAD_XY);
        if(state->paddle_ticks)state->paddle_ticks--;
        fp->x1968_jumpsUsed=1;
        if(!attacking&&held&&!state->paddle_ticks&&!state->paddle_exit&&
            (jump||fp->self_vel.y<=.8f||fp->cur_pos.y>=level-14.f)) {
            if(fp->cur_pos.y<level-14.f) {
                ftCommon_8007D5D4(fp);
                ftCo_800D74A4(fp->gobj);
                state->paddle_ticks=8;
                if(getenv("SMB_SCENARIO"))fprintf(stderr,"SMB WATER FLUTTER kind=%d motion=%d y=%.3f vy=%.3f\n",fp->kind,fp->motion_id,fp->cur_pos.y,fp->self_vel.y);
                return 1;
            }
            jump=1;
        } else if(held) {
            fp->input.pressed_buttons&=~HSD_PAD_XY;
            jump=0;
        }
    }
    if(jump) {
        smb_native_swim_resources(fp);
        if(fp->cur_pos.y>=level-14) {
            ftCo_Jump_Enter(fp->gobj);fp->self_vel.y=3.1f;
            state->escaping=1;
            state->paddle_exit=smb_native_swim_multijump(fp);
            if(getenv("SMB_SCENARIO"))fprintf(stderr,"SMB WATER JUMP seat=%u sub=%u y=%.3f surface=%.3f vy=%.3f\n",fp->player_idx,fp->is_sub_fighter?1:0,fp->cur_pos.y,level,fp->self_vel.y);
            return 1;
        }
    }
    return 0;
}
static void smb_native_actor_environments(void) {
    for(unsigned seat=0;seat<19;seat++)for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* object=Player_GetEntityAtIndex(seat,sub);if(!object)continue;
        Fighter* fp=object->user_data;
        if(fp->is_sleeping||smb_native_remote_controlled(fp)) {
            /* A later ownership/rejoin starts from the newly authored pose,
             * rather than an old local swim impulse cached before the lease. */
            memset(&swim_state[seat][sub],0,sizeof swim_state[seat][sub]);continue;
        }
        if(!smb_battle.active&&actor_environment[seat][sub].object==object&&(actor_environment[seat][sub].flags&SMB_ENV_CAP_MANAGED)) {
            int metal=(actor_environment[seat][sub].flags&SMB_ENV_METAL)!=0;
            if(metal)ftCo_800C8348(object,4,1000000);
            else if(fp->is_metal&&!fp->is_always_metal&&fp->metal_timer<=4)ftCo_800C8540(object);
        }
        float level,along;int depth;
        if(!smb_native_swim_prepare(fp,&level))continue;
        smb_native_water_stick(fp,&along,&depth);
        if(fp->ground_or_air==GA_Ground&&depth>0&&smb_native_swim_neutral(fp)) {
            ftCommon_8007D5D4(fp);ftCo_Fall_Enter(object);fp->self_vel.y=0;
        }
    }
}
static void smb_native_cannon_start(Fighter* fp,float horizontal,float vertical) {
#define cannon_flight cannon_flights[fp->is_sub_fighter?1:0]
    cannon_flight.object=fp->gobj;cannon_flight.active=1;cannon_flight.ticks=0;
    cannon_flight.horizontal=horizontal;cannon_flight.vertical=vertical;
}
int smb_native_travel_physics(Fighter* fp) {
    if(!host_world||fp->player_idx!=0)return 0;
    if(host_environment.flags&SMB_ENV_HOSTED) {
        fp->self_vel=fp->x8c_kb_vel=fp->xD4_unk_vel=(Vec3){0};fp->gr_vel=0;return 1;
    }
    if(cannon_flight.active&&cannon_flight.object==fp->gobj) {
        if(fp->ground_or_air==GA_Ground || (fp->coll_data.env_flags&(Collide_WallMask|Collide_CeilingHug)) ||
           !(fp->motion_id==ftCo_MS_DamageFall||(fp->motion_id>=ftCo_MS_DamageFlyHi&&fp->motion_id<=ftCo_MS_DamageFlyRoll)||
             (fp->motion_id>=ftCo_MS_Fall&&fp->motion_id<=ftCo_MS_FallB))) {
            cannon_flight.active=0;
        } else {
            /* SM64's shot loses .05 forward units / host frame, with gravity
             * 4 and terminal fall 75. Half-sized 60 Hz velocities preserve
             * that arc; tumble, collision and player interruptions are Melee. */
            unsigned t=cannon_flight.ticks++;
            if(t%2==0)cannon_flight.horizontal=fmaxf(.5f,cannon_flight.horizontal-.0025f);
            fp->self_vel=(Vec3){cannon_flight.horizontal,cannon_flight.vertical,0};
            fp->x8c_kb_vel=(Vec3){0};fp->fall_fast=false;
            if(t%2==1)cannon_flight.vertical=fmaxf(-3.75f,cannon_flight.vertical-.2f);
            if(getenv("SMB_SCENARIO")&&t%30==0)fprintf(stderr,"SMB CANNON ARC tick=%u vx=%.4f vy=%.4f\n",t,fp->self_vel.x,fp->self_vel.y);
            return 1;
        }
    }
    return 0;
}
/* Override only the vertical component after the fighter's normal air
 * physics. Steering, attacks, jumps and damage retain their authored behavior. */
static void smb_native_stomp_physics(Fighter* fp) {
    if(!host_world||fp->player_idx)return;
    unsigned sub=fp->is_sub_fighter?1:0;
    __typeof__(stomp_flights[0])* f=&stomp_flights[sub];
    if(!f->active||f->object!=fp->gobj)return;
    if(fp->ground_or_air==GA_Ground||fp->motion_id<ftCo_MS_Fall||fp->motion_id>ftCo_MS_FallB||
       fp->dmg.x195c_hitlag_frames>0||(fp->coll_data.env_flags&Collide_CeilingHug)){f->active=0;return;}
    fp->self_vel.y=f->vertical;fp->fall_fast=false;
    if(f->ticks++%2==1)f->vertical=fmaxf(-3.75f,f->vertical-.2f);
}
/* Apply buoyancy after the authored callback, before velocity integration.
 * No terminal-speed clamp is applied to specials: their launch stays useful. */
extern float smb_native_vertical_wind(Fighter*);
extern int smb_native_water_blaster(Fighter*);
extern void smb_native_boss_steer(Fighter*);
void smb_native_water_physics(Fighter* fp) {
    smb_native_boss_steer(fp);
    smb_native_stomp_physics(fp);
    float gust=smb_native_vertical_wind(fp);
    if(gust>0&&fp->self_vel.y<gust) {
        /* Translate the original per-frame lift to the native 60 Hz step.
         * Equal lift in the wind column keeps different fighter gravities
         * from turning this route into a character-specific jump check. */
        fp->self_vel.y=fminf(gust,fp->self_vel.y+fp->co_attrs.gravity+gust*.0625f);
        fp->fall_fast=false;
        if(getenv("SMB_SMOKE")&&getenv("SMB_WIND_TRACE"))
            fprintf(stderr,"SMB TTM WIND kind=%d y=%.3f vy=%.3f target=%.3f\n",fp->kind,fp->cur_pos.y,fp->self_vel.y,gust);
    }
    float level;
    if(!host_world||!smb_native_actor_water(fp,&level)||fp->is_metal||
       (!fp->player_idx&&(host_environment.flags&SMB_ENV_HOSTED)))return;
    float along;int depth;float mag=smb_native_water_stick(fp,&along,&depth);
    int neutral=smb_native_swim_neutral(fp);
    unsigned seat=fp->player_idx,sub=fp->is_sub_fighter?1:0;
    if(fp->ground_or_air==GA_Air&&smb_native_water_blaster(fp)) {
        /* Firing a blaster keeps the fighter suspended. Continue to honor
         * deliberate swim-depth input while the shot animation plays. */
        float target=depth*.65f;
        fp->self_vel.y=depth?target+fmaxf(-.24f,fminf(.24f,fp->self_vel.y-target))*.5f:
            fmaxf(-.025f,fminf(.08f,fp->self_vel.y*.4f));
        fp->x74_self_accel.y=0.f;
        fp->fall_fast=false;
        swim_state[seat][sub].driving=0;
        if(getenv("SMB_SMOKE")&&getenv("SMB_BLASTER_WATER_TRACE"))
            fprintf(stderr,"SMB WATER BLASTER kind=%d motion=%d y=%.3f speed=%.3f depth=%d\n",
                fp->kind,fp->motion_id,fp->cur_pos.y,fp->self_vel.y,depth);
        return;
    }
    int jump_motion=(fp->motion_id>=ftCo_MS_JumpF&&fp->motion_id<=ftCo_MS_JumpAerialB)||smb_native_swim_flutter(fp);
    if(swim_state[seat][sub].escaping&&(!jump_motion||fp->self_vel.y<=0))swim_state[seat][sub].escaping=0;
    int rising_jump=jump_motion&&fp->self_vel.y>.8f;
    if(fp->ground_or_air==GA_Air&&neutral&&!rising_jump&&!swim_state[seat][sub].escaping) {
        /* Horizontal travel sinks at half the idle rate. Depth controls and
         * actual native jump impulses remain separate. */
        int depth_held=depth||(!seat&&(host_environment.buttons&(SMB_SWIM_UP|SMB_SWIM_DOWN)));
        float target=depth?depth*.8f:depth_held||smb_battle.active?0:mag>.05f?-.25f:-.5f;
        fp->self_vel.y+=fp->co_attrs.gravity; /* Cancel native gravity before buoyancy. */
        fp->self_vel.y+=(target-fp->self_vel.y)*.12f;
        fp->self_vel.y=fmaxf(-.9f,fminf(.9f,fp->self_vel.y));
        /* Ordinary native air acceleration has already run. Keep water's
         * own momentum so that callback cannot add another character-specific
         * acceleration on top of Mario's baseline swimming speed. */
        if(!swim_state[seat][sub].driving)swim_state[seat][sub].horizontal=fp->self_vel.x;
        swim_state[seat][sub].horizontal+=(along-swim_state[seat][sub].horizontal)*.12f;
        fp->self_vel.x=swim_state[seat][sub].horizontal;swim_state[seat][sub].driving=1;
        fp->x74_self_accel.x=0;
        fp->fall_fast=false;
        if(fp->cur_pos.y>=level-4&&fp->self_vel.y>0)fp->self_vel.y=0;
    } else if(fp->ground_or_air==GA_Air&&!rising_jump&&!swim_state[seat][sub].escaping) {
        swim_state[seat][sub].driving=0;
        if(smb_battle.active&&fp->motion_id>=ftCo_MS_AttackAirN&&fp->motion_id<=ftCo_MS_AttackAirLw&&
           fabsf(fp->self_vel.y)<1.5f){
            // Stay level through ordinary aerial strikes. Preserve spikes and scripted dives.
            fp->self_vel.y+=(depth*.55f-fp->self_vel.y)*.35f+fp->co_attrs.gravity*.65f;
            if(fp->cur_pos.y>=level-4&&fp->self_vel.y>0)fp->self_vel.y=0;
            fp->fall_fast=false;
        }
        /* Specials own their vertical physics. Some hold a constant dive
         * rather than applying gravity, so generic gravity compensation
         * would turn that dive into an unbounded upward acceleration. */
        fp->self_vel.x*=.994f;fp->self_vel.y*=.994f;
    } else if(fp->ground_or_air==GA_Ground&&neutral) {
        if(!swim_state[seat][sub].driving)swim_state[seat][sub].horizontal=fp->gr_vel;
        swim_state[seat][sub].horizontal+=(along-swim_state[seat][sub].horizontal)*.12f;
        fp->gr_vel=swim_state[seat][sub].horizontal;swim_state[seat][sub].driving=1;
        fp->xE4_ground_accel_1=fp->xE8_ground_accel_2=0;fp->x74_self_accel.x=fp->x74_self_accel.y=0;
        fp->self_vel.x=fp->coll_data.floor.normal.y*fp->gr_vel;fp->self_vel.y=-fp->coll_data.floor.normal.x*fp->gr_vel;
    } else swim_state[seat][sub].driving=0;
}
static void smb_native_hosted_pose(Fighter* fp,unsigned flags) {
    unsigned pose=flags&SMB_ENV_HOSTED;
#define hosted_pose hosted_poses[fp->is_sub_fighter?1:0]
    unsigned previous=hosted_pose;
    hosted_pose=pose;
    if(pose) {
        cannon_flight.active=0;
        int motion=pose&SMB_ENV_WING?ftCo_MS_Fall:ftCo_MS_SquatWait;
        if(previous!=pose||fp->motion_id!=motion||!ftAnim_IsFramesRemaining(fp->gobj)) {
            if(pose&SMB_ENV_WING)ftCommon_8007D5D4(fp);
            Fighter_ChangeMotionState(fp->gobj,motion,0,0,1,0,NULL);
            ftAnim_8006EBA4(fp->gobj);
            fprintf(stderr,"SMB HOSTED POSE mode=%s kind=%d motion=%d\n",pose&SMB_ENV_WING?"wing":"shell",fp->kind,fp->motion_id);
        }
        /* Host travel owns input and collision. Keep the chosen retail pose
         * from returning to walk/fall when its own IASA sees SM64 controls. */
        if(pose&SMB_ENV_WING)ftPartSetRotX(fp,ftParts_GetBoneIndex(fp,FtPart_XRotN),0);
        fp->input_cb=NULL;fp->anim_cb=NULL;fp->coll_cb=NULL;
    } else if(previous) {ftCommon_8007D5D4(fp);ftCo_Fall_Enter(fp->gobj);}
}
