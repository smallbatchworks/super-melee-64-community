/* GCC-compiled world/attribute boundary for host slopes and native respawns. */
#include <melee/ft/ft_0D4D.h>
#include <melee/ft/ftcommon.h>
#include <melee/ft/ftanim.h>
#include <melee/ft/fighter.h>
#include <melee/ft/kinds/ftCommon/ftCo_Fall.h>
#include <melee/ft/kinds/ftCommon/ftCo_SquatWait.h>
#include <melee/ft/ftlib.h>
#include <melee/ft/ft_0881.h>
#include <melee/ft/kinds/ftCommon/ftCo_DamageFall.h>
#include <melee/ef/efsync.h>
void smb_native_trails(void) {
    static unsigned tick;
    if(++tick%4)return;
    for(unsigned seat=0;seat<GM_MAX_PLAYERS;seat++)for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* g=Player_GetEntityAtIndex(seat,sub);if(!g)continue;
        Fighter* fp=g->user_data;
        if(fp->is_sleeping||fp->ground_or_air==GA_Ground)continue;
        float kb=hypotf(fp->x8c_kb_vel.x,fp->x8c_kb_vel.y);
        int tumble=fp->motion_id==ftCo_MS_DamageFall||(fp->motion_id>=ftCo_MS_DamageFlyHi&&fp->motion_id<=ftCo_MS_DamageFlyRoll);
        if(!tumble||fmaxf(kb,hypotf(fp->self_vel.x,fp->self_vel.y))<1.5f)continue;
        Vec3 point=fp->cur_pos;point.y+=8;
        float angle=atan2f(-(fp->self_vel.x+fp->x8c_kb_vel.x),fp->self_vel.y+fp->x8c_kb_vel.y);
        /* Retail DamageFly's smoke generator, detached in world space so
         * the smoke stays behind when the fighter changes lane. */
        void* effect=efSync_Spawn(0x408,NULL,&point,&angle);
        if(getenv("SMB_SCENARIO")&&effect)fprintf(stderr,"SMB FLIGHT TRAIL seat=%u native=408\n",seat);
    }
}
void smb_native_damage_voice(Fighter* fp) {
    /* Disc tables must be read in this GCC scalar-byte-order boundary. */
    FtSFX* sounds=DP(FtSFX,fp->ft_data->x4C_sfx);
    FtSFXArr* voice=fp->dmg.x190C;
    if(!voice&&sounds)voice=DP(FtSFXArr,sounds->x1C);
    int count=voice?voice->num:0;
    if(count>0&&DP(DiscS32,voice->sfx_ids))ft_800889F4(fp,voice);
    fp->dmg.x190C=NULL;
    fprintf(stderr,"SMB DAMAGE VOICE kind=%d samples=%d channel=%d\n",fp->kind,count,fp->x2144);
}
static void smb_native_cannon_start(Fighter*,float,float);
static void smb_native_cannon_roll(HSD_GObj*);
static void smb_native_cannon_roll_anim(HSD_GObj* object) {
    if(!ftAnim_IsFramesRemaining(object))smb_native_cannon_roll(object);
}
static void smb_native_cannon_roll(HSD_GObj* object) {
    Fighter* fp=object->user_data;
    Fighter_ChangeMotionState(object,ftCo_MS_DamageFlyRoll,Ft_MF_None,0,1,0,NULL);
    /* Use the real high-knockback roll artwork without inventing damage or
     * hitstun. The existing cannon flight keeps its recovery and collisions. */
    fp->anim_cb=smb_native_cannon_roll_anim;fp->input_cb=ftCo_DamageFall_IASA;
    fp->phys_cb=ftCo_DamageFall_Phys;fp->coll_cb=ftCo_DamageFall_Coll;
}
void smb_native_begin_launch(HSD_GObj* object,const float velocity[3],int cannon) {
    Fighter* fp=object->user_data;
    float speed=hypotf(velocity[0],velocity[2]);
    if(speed>.001f)m3d_SetLane(fp,velocity[0]/speed,velocity[2]/speed);
    if(fp->ground_or_air==GA_Ground)ftCommon_8007D5D4(fp);
    ftCo_80090780(object); /* Actual Melee tumble, with aerial recovery inputs. */
    if(cannon)smb_native_cannon_roll(object);
    fp->self_vel=(Vec3){0};fp->xD4_unk_vel=(Vec3){0};fp->gr_vel=0;
    /* A cannon supplies travel velocity rather than damage knockback. Native
     * gravity/air friction and real collisions still apply, without decaying
     * the shot as though it were a weak attack. */
    if(cannon){smb_native_cannon_start(fp,speed,velocity[1]);fp->self_vel=(Vec3){speed,velocity[1],0};fp->x8c_kb_vel=(Vec3){0};}
    else fp->x8c_kb_vel=(Vec3){speed,velocity[1],0};
    fp->xF0_ground_kb_vel=0;
    fp->dmg.x1908=-1;fp->dmg.x190C=NULL;
    if(!cannon)smb_native_damage_voice(fp);
    fprintf(stderr,"SMB NATIVE LAUNCH source=%s motion=%d speed=%.4f vy=%.4f percent=%.2f\n",cannon?"cannon":"enemy",fp->motion_id,speed,velocity[1],fp->dmg.x1830_percent);
}
static SmbInput host_environment;
static Vec3 host_tick_start,host_respawn_landing;
static float host_respawn_headroom;
extern void smb_native_wall_reset(Fighter*);
extern int smb_native_wall_physics(Fighter*);
#include "melee_traversal.inc"
void smb_native_environment(const SmbInput* command,Fighter* fp) {
    static int arrow_interrupted;
    if(!arrow_interrupted&&(fp->kind==Ft_Kind_Link||fp->kind==Ft_Kind_CLink)&&fp->u.lk.arrow_gobj&&getenv("SMB_SMOKE")&&getenv("SMB_SCENARIO")&&!strcmp(getenv("SMB_SCENARIO"),"projectiles")) {
        arrow_interrupted=1;
        extern void smb_native_reset_world_items(void);smb_native_reset_world_items();
        fprintf(stderr,"SMB PROJECTILE WORLD RESET held_bow_interruption=1\n");
    }
    if(command->flags&1){smb_native_wall_reset(fp);if(!(command->flags&SMB_ENV_BOUNCE)&&!fp->player_idx)stomp_flights[fp->is_sub_fighter?1:0].active=0;}
    host_environment=*command;host_tick_start=fp->cur_pos;
    if(command->flags&SMB_ENV_NO_LEDGE)for(unsigned sub=0;sub<2;sub++){
        HSD_GObj* actor=Player_GetEntityAtIndex(0,sub);if(!actor)continue;Fighter* member=actor->user_data;
        member->x2064_ledgeCooldown=2;
        if(member->motion_id==ftCo_MS_CliffCatch||member->motion_id==ftCo_MS_CliffWait){ftCommon_8007D5D4(member);ftCo_Fall_Enter(actor);}
    }

    smb_native_hosted_pose(fp,command->flags);
    HSD_GObj* partner=Player_GetEntityAtIndex(0,1);
    if(partner)smb_native_hosted_pose(partner->user_data,command->flags);
    smb_native_actor_environments();
    if((command->flags&32)&&fp->ground_or_air==GA_Ground) {
        float speed=hypotf(command->slope_velocity[0],command->slope_velocity[2]);
        if(speed>.01f){m3d_SetLane(fp,command->slope_velocity[0]/speed,command->slope_velocity[2]/speed);fp->facing_dir=1;}
    }
    /* The host supplies downhill travel; neutral locomotion contributes no
     * extra walking. Use the fighter's real crouch, never a draining guard. */
    if((command->flags&32)&&!(command->buttons&0x400)&&fp->ground_or_air==GA_Ground&&
       ((fp->motion_id>=14&&fp->motion_id<24)||(fp->motion_id>=39&&fp->motion_id<=43))) {
        if(fp->motion_id!=ftCo_MS_SquatWait)ftCo_800D638C(fp->gobj);
        fp->self_vel.x=fp->self_vel.z=fp->gr_vel=0;
        if(getenv("SMB_SCENARIO"))fprintf(stderr,"SMB SLIDE POSE seq=%u motion=%d shield=%d\n",command->sequence,fp->motion_id,ftLib_IsShielding(fp->gobj));
    }
}
void smb_native_slide_velocity(Fighter* fp) {
    if(!host_world||!(host_environment.flags&32)||fp->gobj!=Player_GetEntity(0)||fp->ground_or_air!=GA_Ground)return;
    int edge=fp->motion_id==245||fp->motion_id==246;
    if(!edge&&!smb_slide_locomotion(fp->motion_id)&&fp->motion_id!=ftCo_MS_KneeBend)return;
    /* The normal physics callback borrows a lane-local collision frame.
     * Convert the replacement travel back into that same frame. */
    Vec3 target=fp->cur_pos;int local=m3d_MapIsActive(fp);
    if(local)m3d_MapToWorld(&target);
    target.x=host_tick_start.x+host_environment.slope_velocity[0];
    target.z=host_tick_start.z+host_environment.slope_velocity[2];
    if(local)m3d_MapToLocal(&target);
    fp->cur_pos=target;
    if(edge) {
        float lx,lz;m3d_GetLane(fp,&lx,&lz);
        float along=host_environment.slope_velocity[0]*lx+host_environment.slope_velocity[2]*lz;
        ftCommon_8007D5D4(fp);ftCo_Fall_Enter(fp->gobj);
        fp->self_vel.x=along;fp->self_vel.y=0;
        fprintf(stderr,"SMB SLIDE EDGE speed=%.4f native_fall=1\n",along);
    }
}
/* Melee's ground jump inherits self_vel, but a hosted slide moves through
 * the position delta instead. Transfer that delta at the actual takeoff. */
void smb_native_slide_air(Fighter* fp) {
    static unsigned slide_spawn, slide_sequence;
    static int slide_motion;
    static float slide_velocity;
    if(!host_world||fp->gobj!=Player_GetEntity(0))return;
    int jumping=fp->motion_id==ftCo_MS_JumpF||fp->motion_id==ftCo_MS_JumpB;
    int falling=fp->motion_id>=ftCo_MS_Fall&&fp->motion_id<=ftCo_MS_FallB;
    unsigned sequence=host_environment.sequence;
    int continuing=slide_sequence&&slide_sequence+1==sequence&&slide_spawn==fp->x8_spawnNum;
    if(fp->ground_or_air!=GA_Air||(!jumping&&!falling)||
       (host_environment.flags&(1|128|SMB_ENV_HOSTED|SMB_ENV_WATER))||
       (fp->coll_data.env_flags&(Collide_WallMask|Collide_CeilingHug))){
        if(continuing&&getenv("SMB_SMOKE")&&getenv("SMB_SLIDE_TRACE"))
            fprintf(stderr,"SMB SLIDE AIR END seq=%u motion=%d air=%d flags=%x contact=%x\n",
                    sequence,fp->motion_id,fp->ground_or_air,host_environment.flags,fp->coll_data.env_flags);
        slide_sequence=0;
        return;
    }
    if(!continuing) {
        if(!jumping||!(host_environment.flags&32))return;
        float lx,lz;
        m3d_GetLane(fp,&lx,&lz);
        float along=host_environment.slope_velocity[0]*lx+host_environment.slope_velocity[2]*lz;
        if(fabsf(along)<.01f)return;
        fp->self_vel.x=along*.98f;
        fp->x74_self_accel.x=0;
        slide_spawn=fp->x8_spawnNum;
        if(getenv("SMB_SMOKE")&&getenv("SMB_SLIDE_TRACE"))
            fprintf(stderr,"SMB SLIDE TAKEOFF seq=%u kind=%d slide=%.5f jump=%.5f vy=%.5f\n",
                    sequence,fp->kind,along,fp->self_vel.x,fp->self_vel.y);
    } else {
        if(falling&&slide_motion!=fp->motion_id) {
            /* The regular Jump-to-Fall transition clamps to air-drift speed. */
            fp->self_vel.x=slide_velocity;
            fp->x74_self_accel.x=-slide_velocity*.006f;
            if(getenv("SMB_SMOKE")&&getenv("SMB_SLIDE_TRACE"))
                fprintf(stderr,"SMB SLIDE FALL CONTINUITY seq=%u speed=%.5f\n",sequence,slide_velocity);
        }
        float speed=fabsf(fp->self_vel.x);
        if(speed<=fp->co_attrs.air_max_horizontal_velocity){slide_sequence=0;return;}
        /* Limit only abrupt braking above the fighter's ordinary air speed.
         * Native steering, vertical physics, attacks and collision still run. */
        float brake=copysignf(1.f,fp->self_vel.x);
        float limit=speed*(fabsf(fp->input.lstick[0].x)>.5f&&fp->input.lstick[0].x*brake<0?.025f:.006f);
        if(fp->x74_self_accel.x*brake<-limit)fp->x74_self_accel.x=-brake*limit;
    }
    slide_velocity=fp->self_vel.x+fp->x74_self_accel.x;
    slide_motion=fp->motion_id;
    slide_sequence=sequence;
}
static void smb_native_rebirth_position(Fighter* fp) {
    m3d_ExitLocal(fp);
    float room=fmaxf(0,fminf(80,host_respawn_headroom-30));
    Vec3 target=host_respawn_landing;target.y+=fminf(12,room*.3f);
    m3d_SetLane(fp,1,0);
    Player_SetSpawnPlatformPos(fp->player_idx,&target);
    Player_80032FA4(fp->player_idx,-1);fp->smash_attrs.x2135=-1;
    fp->mv.co.common.x4=target;fp->cur_pos=target;
    fp->cur_pos.y+=fminf(40,room*.7f);fp->prev_pos=fp->cur_pos;
    fp->self_vel=(Vec3){0};fp->xD4_unk_vel=(Vec3){0};
    mpColl_80043680(&fp->coll_data,&fp->cur_pos);
    HSD_JObjSetTranslate(fp->gobj->hsd_obj,&fp->cur_pos);
    fprintf(stderr,"SMB RESPAWN PLATFORM slot=%u sub=%u landing_y=%.3f target_y=%.3f start_y=%.3f accessory=%d\n",fp->player_idx,fp->is_sub_fighter,host_respawn_landing.y,target.y,fp->cur_pos.y,fp->x20A0_accessory!=NULL);
}
void smb_native_begin_respawn(HSD_GObj* object,float headroom) {
    Fighter* fp=object->user_data;host_respawn_landing=fp->cur_pos;
    host_respawn_headroom=headroom;
    ftCo_800D4FF4(object);
}

/* Standard native down-bound callbacks own the animation, prone state and
 * player-controlled recovery. No scripted pose lock or damage is applied. */
int smb_native_hard_landing(Fighter* fp) {
    if(fp->ground_or_air!=GA_Ground||fp->coll_data.floor.index<0)return 0;
    extern void ftCo_8009794C(HSD_GObj*);
    ftCo_8009794C(fp->gobj);
    fprintf(stderr,"SMB HARD LANDING kind=%d motion=%d native_recovery=1 percent=%.3f\n",fp->kind,fp->motion_id,fp->dmg.x1830_percent);
    return 1;
}
