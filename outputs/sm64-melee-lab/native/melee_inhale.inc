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
#include <melee/ef/efasync.h>
#include <melee/ef/efsync.h>
#include <sysdolphin/baselib/generator.h>
#include <sysdolphin/baselib/psappsrt.h>
#include <sysdolphin/baselib/psstructs.h>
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

extern HSD_Particle* hsd_804D0908[16];

static void smb_dedede_inhale_effect(unsigned seat) {
    enum { KirbyEffectBank=5, KirbyInhaleEffect=0x49A };
    static unsigned ids[4];
    HSD_GObj* object=Player_GetEntity(seat);
    Fighter* fp=object?object->user_data:NULL;
    int inhaling=fp&&fp->kind==38&&!fp->is_sleeping&&smb_native_inhaling(fp);
    if(!ids[seat]&&!inhaling)return;

    /* Kirby's startup generator lasts one tick. Its script hands the same
     * allocation ID and transform to the wind generators and particles. */
    HSD_psAppSRT* srt=NULL;
    if(ids[seat]) {
        for(HSD_Generator* gen=hsd_804D78FC;gen;gen=gen->next) {
            if(gen->idnum!=ids[seat]||gen->bank!=KirbyEffectBank)continue;
            if(inhaling) {
                if(gen->appsrt)srt=gen->appsrt;
            } else {
                gen->random=0;
                gen->count=0;
                gen->genLife=1;
            }
        }
        for(HSD_Particle* particle=hsd_804D0908[0];particle;particle=particle->next) {
            if(particle->idnum!=ids[seat]||particle->bank!=KirbyEffectBank)continue;
            if(inhaling) {
                if(!srt&&particle->appsrt)srt=particle->appsrt;
                if(particle->size>0) {
                    /* Keep the wind pale where Kirby's texture uses its
                     * dark color, and preserve its soft alpha edge. */
                    particle->envCol=(GXColor){215,231,240,0};
                    particle->envColTarget=particle->envCol;
                }
            } else {
                particle->cmdList=NULL;
                particle->life=1;
            }
        }
    }
    if(!inhaling) {
        ids[seat]=0;
        return;
    }

    float lx,lz;
    if(!m3d_GetLane(fp,&lx,&lz))return;
    if(!srt) {
        /* Kirby normally loads EfKbData with his fighter assets. */
        efAsync_LoadSync(KirbyEffectBank);
        HSD_Generator* gen=efSync_Spawn(KirbyInhaleEffect,object,
            fp->parts[FtPart_YRotN].joint,&fp->facing_dir);
        if(!gen||!gen->appsrt)return;
        gen->type&=~PSAPPSRT_UNK_B11;
        ids[seat]=gen->idnum;
        srt=gen->appsrt;
        if(getenv("SMB_SMOKE")&&getenv("SMB_INHALE_TRACE"))
            fprintf(stderr,"SMB DEDEDE INHALE EFFECT seat=%u motion=%d id=%u\n",seat,fp->motion_id,gen->idnum);
    }
    /* The wind converges at the local origin. Put it at Dedede's beak
     * and stretch the cone forward without lowering it into the floor. */
    float scale=fp->x34_scale.y;
    float forward=6.4f*scale*fp->facing_dir;
    srt->translate=(Vec3){fp->cur_pos.x+forward*lx,
        fp->cur_pos.y+8.5f*scale,fp->cur_pos.z+forward*lz};
    srt->scale=(Vec3){1.35f*scale,1.18f*scale,1.55f*scale};
    srt->rot.y=atan2f(-lz,lx)+fp->facing_dir*1.57079632679f;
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
