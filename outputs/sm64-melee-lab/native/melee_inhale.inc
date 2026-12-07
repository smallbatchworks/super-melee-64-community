/* Play the native mouth motions for SM64 prey. The host owns the enemy
 * and shell, so the native callbacks must never expect a Melee victim. */
#include <melee/ft/fighter.h>
#include <melee/ft/ftanim.h>
#include <melee/ft/ft_081B.h>
#include <melee/ft/ft_084E.h>
#include <melee/ft/ft_0877.h>
#include <melee/ft/ft_0892.h>
#include <melee/ft/ftcommon.h>
#include <melee/ft/kinds/ftKirby/forward.h>
#include <m3d_vm.h>

enum { SMB_MOUTH_SWALLOW, SMB_MOUTH_HOLD, SMB_MOUTH_SPIT };
typedef struct {int inhale[2],mouth[3][2],walk;} SmbMouthMotions;
static struct {
    HSD_GObj* object;
    int motion,phase,spit_only,acted,launch,caught,swallowed;
} smb_mouth;

static int smb_dedede_motion(const char* name) {
    const unsigned dedede=5;
    uint32_t row=m3d_vm_slot(dedede,3),end=m3d_vm_symbol_end(dedede,row),target=m3d_vm_symbol(dedede,name);
    if(!target||!row)return -1;
    for(int motion=341;row<end;row+=32,motion++)if(m3d_vm_read32(row+12)==target)return motion;
    return -1;
}

static const SmbMouthMotions* smb_mouth_motions(int kind) {
    static const SmbMouthMotions kirby={
        {ftKb_MS_SpecialNLoop,ftKb_MS_SpecialAirNLoop},
        {{ftKb_MS_SpecialNDrink0,ftKb_MS_SpecialAirNDrink0},
         {ftKb_MS_EatWait,ftKb_MS_EatFall},{ftKb_MS_SpecialNSpit0,ftKb_MS_SpecialAirNSpit0}},ftKb_MS_EatWalkSlow};
    static SmbMouthMotions dedede;
    if(kind==4)return &kirby;
    if(kind!=38)return NULL;
    if(!dedede.inhale[0]) {
        dedede.inhale[0]=smb_dedede_motion("SpecialNLoop_Anim");
        dedede.inhale[1]=smb_dedede_motion("SpecialAirNLoop_Anim");
        dedede.mouth[SMB_MOUTH_SWALLOW][0]=smb_dedede_motion("SpecialNEat_Anim");
        dedede.mouth[SMB_MOUTH_SWALLOW][1]=smb_dedede_motion("SpecialAirNEat_Anim");
        dedede.mouth[SMB_MOUTH_HOLD][0]=smb_dedede_motion("SpecialNEatWait_Anim");
        dedede.mouth[SMB_MOUTH_HOLD][1]=smb_dedede_motion("SpecialAirNEatWait_Anim");
        dedede.mouth[SMB_MOUTH_SPIT][0]=smb_dedede_motion("SpecialNSpitItem_Anim");
        dedede.mouth[SMB_MOUTH_SPIT][1]=smb_dedede_motion("SpecialAirNSpitItem_Anim");
        dedede.walk=smb_dedede_motion("SpecialNEatWalk_Anim");
    }
    return &dedede;
}

static int smb_mouth_enter(HSD_GObj*,int,float);
static float smb_mouth_stick(Fighter* fp,Vec2* direction) {
    Vec2 cstick;
    bool throttle;
    if(!m3d_GetMoveInput(fp,direction,&cstick,&throttle))return 0;
    float length=hypotf(direction->x,direction->y);
    return length>.16f?fminf(1,length):0;
}
static void smb_mouth_phys(HSD_GObj* object) {
    Fighter* fp=object->user_data;
    if(smb_mouth.phase!=SMB_MOUTH_HOLD) {
        if(fp->ground_or_air)ft_80084DB0(object);else ft_80084F3C(object);
        return;
    }
    Vec2 direction;
    float pace=smb_mouth_stick(fp,&direction);
    if(pace>0)m3d_SetLane(fp,direction.x*fp->facing_dir,direction.y*fp->facing_dir);
    float target=pace*fp->co_attrs.walk_max_vel*.8f*fp->facing_dir;
    if(fp->ground_or_air) {
        ft_80084DB0(object);
        if(pace>0)fp->self_vel.x+=fmaxf(-.14f,fminf(.14f,target-fp->self_vel.x));
    } else {
        fp->gr_vel+=fmaxf(-.24f,fminf(.24f,target-fp->gr_vel));
        ftCommon_SetSelfMovementFromGroundedMovement_NoFriction(object);
    }
}
static void smb_mouth_anim(HSD_GObj* object) {
    Fighter* fp=object->user_data;
    int done=!ftAnim_IsFramesRemaining(object);
    if(!smb_mouth.acted&&(fp->cmd_vars[0]||fp->cur_anim_frame>=9||done)) {
        if(smb_mouth.phase==SMB_MOUTH_SPIT)smb_mouth.acted=smb_mouth.launch=1;
        if(smb_mouth.phase==SMB_MOUTH_SWALLOW) {
            smb_mouth.acted=smb_mouth.swallowed=1;
            ft_PlaySFX(fp,0x222F6,127,64); /* Original swallow cue. */
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB INHALE GULP kind=%d frame=%.2f\n",fp->kind,fp->cur_anim_frame);
        }
    }
    if(!done)return;
    if(smb_mouth.phase==SMB_MOUTH_HOLD){smb_mouth_enter(object,SMB_MOUTH_HOLD,0);return;}
    smb_mouth.object=NULL;
    if(fp->ground_or_air)ftCo_Fall_Enter(object);else ft_8008A2BC(object);
}
static void smb_mouth_input(HSD_GObj* object) {
    Fighter* fp=object->user_data;
    if(smb_mouth.phase!=SMB_MOUTH_HOLD)return;
    if(fp->input.pressed_buttons&0x100)smb_mouth_enter(object,SMB_MOUTH_SPIT,0);
    else if(!smb_mouth.spit_only&&(fp->input.pressed_buttons&0x200))smb_mouth_enter(object,SMB_MOUTH_SWALLOW,0);
    else if(!fp->ground_or_air) {
        const SmbMouthMotions* motions=smb_mouth_motions(fp->kind);
        Vec2 direction;
        int walking=smb_mouth_stick(fp,&direction)>0;
        if(motions&&motions->walk>=341&&walking!=(fp->motion_id==motions->walk))smb_mouth_enter(object,SMB_MOUTH_HOLD,0);
    }
}
static void smb_mouth_transition(HSD_GObj* object) {
    Fighter* fp=object->user_data;
    smb_mouth_enter(object,smb_mouth.phase,fp->cur_anim_frame);
}
static void smb_mouth_coll(HSD_GObj* object) {
    Fighter* fp=object->user_data;
    if(fp->ground_or_air)ft_80082C74(object,smb_mouth_transition);
    else ft_8008403C(object,smb_mouth_transition);
}
static int smb_mouth_enter(HSD_GObj* object,int phase,float frame) {
    Fighter* fp=object->user_data;
    const SmbMouthMotions* motions=smb_mouth_motions(fp->kind);
    if(!motions)return 0;
    int motion=motions->mouth[phase][fp->ground_or_air!=0];
    Vec2 direction;
    if(phase==SMB_MOUTH_HOLD&&!fp->ground_or_air&&motions->walk>=341&&smb_mouth_stick(fp,&direction)>0)
        motion=motions->walk;
    if(motion<341)return 0;
    if(smb_mouth.object!=object||smb_mouth.phase!=phase)smb_mouth.acted=0;
    Fighter_ChangeMotionState(object,motion,0,frame,1,0,NULL);
    smb_mouth.object=object;smb_mouth.motion=motion;smb_mouth.phase=phase;
    fp->anim_cb=smb_mouth_anim;fp->input_cb=smb_mouth_input;
    fp->phys_cb=smb_mouth_phys;fp->coll_cb=smb_mouth_coll;
    return 1;
}
static int smb_native_inhaling(const Fighter* fp) {
    const SmbMouthMotions* motions=smb_mouth_motions(fp->kind);
    return motions&&(fp->motion_id==motions->inhale[0]||fp->motion_id==motions->inhale[1]);
}
static void smb_native_inhale_start(HSD_GObj* object,unsigned flags) {
    Fighter* fp=object->user_data;
    unsigned prey=flags&SMB_ENV_INHALE_MASK;
    if(!prey||!smb_native_inhaling(fp)||fp->victim_gobj||fp->target_item_gobj)return;
    smb_mouth.spit_only=prey==SMB_ENV_INHALE_SPIT_ONLY;
    if(smb_mouth_enter(object,prey==SMB_ENV_INHALE_SMALL?SMB_MOUTH_SWALLOW:SMB_MOUTH_HOLD,0)) {
        smb_mouth.caught=1;
        efLib_DestroyAll(object);
    }
}
static unsigned smb_native_inhale_events(HSD_GObj* object) {
    Fighter* fp=object->user_data;
    if(smb_mouth.object==object&&fp->motion_id!=smb_mouth.motion)smb_mouth.object=NULL;
    unsigned event=(smb_mouth.launch?SMB_INHALE_RELEASE:0)|(smb_mouth.caught?SMB_INHALE_CAUGHT:0)|
        (smb_mouth.swallowed?SMB_INHALE_SWALLOWED:0)|(smb_mouth.object==object?SMB_INHALE_OCCUPIED:0);
    smb_mouth.launch=smb_mouth.caught=smb_mouth.swallowed=0;
    return event|(smb_native_inhaling(fp)?SMB_INHALE_ACTIVE:0);
}
