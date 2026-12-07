/* Real result/demo fighters use their native result archives and command
 * scripts. They animate only during SM64's star dance; gameplay fighters and
 * the SM64 cutscene/save/exit timing are preserved. GCC owns DAT access. */
#include <melee/ft/ftdemo.h>
#include <melee/ft/fighter.h>
#include <melee/ft/ftanim.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/ftdata.h>
#include <melee/ft/ftaction.h>
#include <melee/ft/ftwaitanim.h>
#include <melee/gm/gm_1601.h>
#include <melee/lb/lbarchive.h>
#include <melee/pl/player.h>
#include <melee/pl/types.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/gobjplink.h>
static HSD_GObj* smb_victory[2];
static int smb_victory_active,smb_victory_kind=-1;
static unsigned smb_victory_ticks;
/* Host-owned interaction presentation: animate the real selected models,
 * without running input, locomotion, collision or other fighters' AI. */
static int smb_interaction_pose,smb_interaction_kind=-1;
int smb_native_crush_pose(void){return smb_interaction_pose>=22?smb_interaction_pose:0;}
static unsigned smb_interaction_ticks;
static struct {HSD_GObj* object;unsigned spawn;int started,done,animation;} smb_idle_fidget[2];
int smb_native_first_idle(Fighter* fp){
    WaitStruct* list=DP(WaitStruct,fp->ft_data->x24);
    int normal=fp->x1C_actionStateList[ftCo_MS_Wait].anim_id;
    if(!list)return -1;
    for(unsigned i=0;i<32&&list[i].u.i.x!=-1;i++){
        int animation=list[i].u.i.x;
        if(animation>=0&&animation<fp->x58C&&animation!=normal){
            struct Fighter_WaitAnimData* row=(struct Fighter_WaitAnimData*)ftData_80085FD4(fp,animation);if(row&&row->x8>0)return animation;
        }
    }
    return -1;
}
static float smb_present_heading;
static int smb_present_heading_valid;
int smb_embed_presentation_heading(float yaw){if(!isfinite(yaw))return -1;smb_present_heading=yaw;smb_present_heading_valid=1;return 0;}
static void smb_present_dynamics(HSD_GObj* object){
    /* Simulate secondary bones in the same world heading used for drawing.
     * A render-only yaw otherwise leaves tail/cloth particles in the old
     * frame while the scripted body turns and travels through the world. */
    if(smb_present_heading_valid)ftPartSetRotY_Raw(object->user_data,0,smb_present_heading);
    Fighter_procDynamics(object);
}
extern void smb_native_presentation_begin(void);
extern void smb_native_presentation_end(void);
extern void smb_native_damage_voice(Fighter*);
#include "melee_carry_walk.inc"
static void smb_native_interaction_pose(int mode,const float* position) {
    HSD_GObj* saved=HSD_GObj_804D7814;
    smb_native_presentation_begin();
    for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* object=Player_GetEntityAtIndex(0,sub);if(!object)continue;
        Fighter* fp=object->user_data;if(fp->is_sleeping)continue;
        int spin_climb=mode==4&&(fp->kind==37||fp->kind==39);
        int holding=mode==5||mode==10||mode==15||mode==16||mode==17;
        smb_carry_restore(fp);smb_yoshi_arm_restore(fp);
        int motion=mode==14?ftCo_MS_Landing:mode==11?ftCo_MS_DamageFlyRoll:mode==12?ftCo_MS_CaptureWaitHi:mode==13?ftCo_MS_JumpF:(mode==2||mode==18)?ftCo_MS_Wait:mode==3?ftCo_MS_WalkSlow:mode==4?ftCo_MS_JumpF:holding?ftCo_MS_CatchWait:mode==6?ftCo_MS_CatchCut:mode==7?ftCo_MS_LightThrowF:mode==8?ftCo_MS_HeavyThrowF:ftCo_MS_ThrowF;
        if(mode==19)motion=ftCo_MS_Furafura;
        if(mode==20||mode==21)motion=ftCo_MS_CliffWait;
        if(mode==22||mode==23)motion=ftCo_MS_DownWaitU;
        int yoshi_hold=holding&&fp->kind==Ft_Kind_Yoshi;
        int yoshi_heavy=yoshi_hold&&(mode==15||mode==16);
        int yoshi_tail=yoshi_hold&&mode==17;
        if(yoshi_heavy) {
            if(mode==15)motion=ftCo_MS_HeavyGet;
            else if(fp->motion_id==ftCo_MS_LiftWalk1||fp->motion_id==ftCo_MS_LiftWalk2)motion=ftAnim_IsFramesRemaining(object)?fp->motion_id:fp->motion_id==ftCo_MS_LiftWalk1?ftCo_MS_LiftWalk2:ftCo_MS_LiftWalk1;
            else motion=ftCo_MS_LiftWalk1;
        } else if(yoshi_hold)motion=mode==10?ftCo_MS_WalkMiddle:ftCo_MS_Wait;
        if(fp->kind==Ft_Kind_Yoshi&&!yoshi_hold)smb_yoshi_hand_pose(fp,0);
        if(fp->kind==Ft_Kind_Yoshi&&mode==6)motion=ftCo_MS_Wait;
        if(fp->kind==Ft_Kind_Yoshi&&mode==9)motion=ftCo_MS_HeavyThrowF;
        int same_hold=holding&&(smb_interaction_pose==5||smb_interaction_pose==10||smb_interaction_pose==15||smb_interaction_pose==16||smb_interaction_pose==17);
        HSD_GObj_804D7814=object;
        if((smb_interaction_pose!=mode&&!same_hold)||smb_interaction_kind!=((Fighter*)Player_GetEntity(0)->user_data)->kind||
           fp->motion_id!=motion||(spin_climb&&fp->cur_anim_frame>=24)||((mode<6||holding||mode==11||mode==12||mode>=19)&&!ftAnim_IsFramesRemaining(object)))
            Fighter_ChangeMotionState(object,motion,Ft_MF_None,spin_climb?4:0,1,(fp->kind==Ft_Kind_Yoshi&&mode==6)?6:0,NULL);
        if(mode==19&&!sub&&smb_interaction_pose!=19) {
            smb_native_damage_voice(fp);
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB DROWNING POSE kind=%d motion=%d voice=damage\n",fp->kind,motion);
        }
        __typeof__(smb_idle_fidget[0])* fidget=&smb_idle_fidget[sub];
        if(mode!=18||smb_interaction_pose!=18||fidget->object!=object||fidget->spawn!=fp->x8_spawnNum){memset(fidget,0,sizeof *fidget);fidget->object=object;fidget->spawn=fp->x8_spawnNum;}
        if(mode==18){
            if(!fidget->started){fidget->started=1;fidget->animation=smb_native_first_idle(fp);if(fidget->animation>=0)ftCo_8008A6D8(object,fidget->animation);else fidget->done=1;
                if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB IDLE FIDGET kind=%d sub=%u animation=%d start=1\n",fp->kind,sub,fidget->animation);}
            else if(!ftAnim_IsFramesRemaining(object)){
                Fighter_ChangeMotionState(object,ftCo_MS_Wait,Ft_MF_None,0,1,0,NULL);
                if(!fidget->done&&getenv("SMB_SMOKE"))fprintf(stderr,"SMB IDLE FIDGET kind=%d sub=%u finished=1 idle=1\n",fp->kind,sub);fidget->done=1;
            }
        }
        if(smb_interaction_pose==11&&mode!=11)ftPartSetRotX(fp,ftParts_GetBoneIndex(fp,FtPart_XRotN),0);
        if(yoshi_hold) {
            if(yoshi_heavy)smb_yoshi_hand_pose(fp,0);else smb_yoshi_hand_pose(fp,yoshi_tail?2:1);
            if(mode==15){float end=ftAnim_8006F484(object);if(isfinite(end)&&end>1)ftAnim_8006EBE8(object,end-1,0,0);ftAnim_SetAnimRate(object,0);}
            else {float rate=(mode==5||mode==17)?1:fmaxf(.1f,fminf(2,position[3]/fmaxf(.1f,(fp->co_attrs.slow_walk_max+fp->co_attrs.fast_walk_min)*.5f)));ftAnim_SetAnimRate(object,rate);}
        }
        fp->anim_cb=NULL; /* Loop the authored clip without changing action. */
        if(mode==21)ftAnim_SetAnimRate(object,1.7f);
        fp->self_vel=fp->x8c_kb_vel=fp->xD4_unk_vel=(Vec3){0};
        fp->cur_pos=(Vec3){position[0]+(sub?5:0),position[1],position[2]};fp->prev_pos=fp->cur_pos;
        HSD_JObjSetTranslate(object->hsd_obj,&fp->cur_pos);HSD_GObj_804D7814=object;
        /* Pose only: do not run throw commands against a nonexistent native
         * victim/item, gameplay timers, input, locomotion or collisions. */
        /* The existing presentation scope permits visual script commands
         * only: model/texture visibility and part animation. Keep those in
         * step with the skeleton without invoking attacks, sound or items. */
        for(unsigned tick=0;tick<2;tick++){ftAnim_8006EBA4(object);smb_present_dynamics(object);}
        if(fp->kind==39&&(mode==4||mode==13)&&fp->x5AC.model_num>2) {
            /* The scripted jump uses a special tail display group. Use the
             * costume's regular twins on the pelvis-bound dynamic chains
             * while SM64 owns the flight out of a painting or up a tree. */
            ftParts_80074B0C(object,2,fp->x5F4_arr[2].prev);
            if(getenv("SMB_SMOKE")&&getenv("SMB_TAIL_ENTRY_TRACE"))
                fprintf(stderr,"SMB SCRIPTED TAILS mode=%d body=%d tails=%d\n",mode,fp->x5F4_arr[0].idx,fp->x5F4_arr[2].idx);
        }
        /* A camera-held idle must not inherit a frozen damage blink or an
         * interrupted special's hide command. Native cloak remains a separate
         * material effect and is applied normally at render time. */
        if(spin_climb&&getenv("SMB_SMOKE")&&getenv("SMB_SPIN_CLIMB_TRACE"))fprintf(stderr,"SMB SPIN CLIMB kind=%d frame=%.3f body=%d\n",fp->kind,fp->cur_anim_frame,fp->x5F4_arr[0].idx);
        if(mode==2||mode>=19){fp->invisible=false;fp->x221E_b5=false;}
        if(yoshi_hold&&!yoshi_heavy)smb_yoshi_arm_apply(fp,yoshi_tail?2:1);
        if(holding&&!yoshi_hold)smb_native_carry_walk(fp,position,mode==10);
        if(yoshi_hold&&getenv("SMB_SMOKE")&&getenv("SMB_POSE_TRACE"))fprintf(stderr,"SMB YOSHI HAND CARRY moving=%d motion=%d frame=%.3f rate=%.3f swallowed_pose=0\n",mode==10||mode==16,fp->motion_id,fp->cur_anim_frame,fp->frame_speed_mul);
        if(mode==11)ftPartSetRotX(fp,ftParts_GetBoneIndex(fp,FtPart_XRotN),1.57079632679f-position[3]);
        if(getenv("SMB_SMOKE")&&getenv("SMB_POSE_TRACE"))fprintf(stderr,"SMB INTERACTION POSE mode=%d sub=%u kind=%d motion=%d frame=%.3f x=%.3f y=%.3f z=%.3f\n",mode,sub,fp->kind,fp->motion_id,fp->cur_anim_frame,fp->cur_pos.x,fp->cur_pos.y,fp->cur_pos.z);
    }
    smb_native_presentation_end();
    HSD_GObj_804D7814=saved;smb_interaction_pose=mode;smb_interaction_kind=((Fighter*)Player_GetEntity(0)->user_data)->kind;smb_interaction_ticks+=2;
}
int smb_native_victory_item_hidden(HSD_GObj* owner) {
    return !smb_victory_active&&owner&&(owner==smb_victory[0]||owner==smb_victory[1]);
}
HSD_GObj* smb_native_celebrant(unsigned n) {return smb_victory_active&&n<2?smb_victory[n]:NULL;}
int smb_embed_celebrate(int enabled,const float* position) {
    HSD_GObj* live=Player_GetEntity(0);if(!live)return -1;
    Fighter* game=live->user_data;
    if(enabled>=2&&enabled<=23&&position) {
        if(enabled>14&&enabled<18&&game->kind!=Ft_Kind_Yoshi)return -1;
        if(smb_victory_active)smb_embed_celebrate(0,NULL);
        smb_native_interaction_pose(enabled,position);return 0;
    }
    for(unsigned sub=0;sub<2;sub++){HSD_GObj* actor=Player_GetEntityAtIndex(0,sub);if(actor){smb_carry_restore(actor->user_data);smb_yoshi_hand_pose(actor->user_data,0);}}
    if(smb_interaction_pose==11)for(unsigned sub=0;sub<2;sub++){HSD_GObj* actor=Player_GetEntityAtIndex(0,sub);if(actor){Fighter* fp=actor->user_data;ftPartSetRotX(fp,ftParts_GetBoneIndex(fp,FtPart_XRotN),0);}}
    smb_carry_finish();
    smb_interaction_pose=0;smb_interaction_ticks=0;
    if(!enabled) {
        if(smb_victory_active)fprintf(stderr,"SMB VICTORY END kind=%d ticks=%u\n",smb_victory_kind,smb_victory_ticks);
        smb_victory_active=0;
        if(smb_victory[0]||smb_victory[1]) {
            StaticPlayer* player=Player_GetPtrForSlot(0);StaticPlayer saved=*player;
            for(unsigned i=0;i<2;i++)if(smb_victory[i]){HSD_GObjFree(smb_victory[i]);smb_victory[i]=NULL;}
            *player=saved;smb_victory_kind=-1;
            fprintf(stderr,"SMB VICTORY CLEANUP gameplay_preserved=%d demos_remaining=0\n",Player_GetEntity(0)==live);
        }
        return 0;
    }
    if(!smb_victory_active) {
        if(smb_victory_kind!=game->kind) {
            /* Demo unload also unregisters a player's entity. These presentation
             * fighters share slot 0, so preserve the real gameplay slot. */
            StaticPlayer* player=Player_GetPtrForSlot(0);StaticPlayer saved=*player;
            for(unsigned i=0;i<2;i++)if(smb_victory[i]){HSD_GObjFree(smb_victory[i]);smb_victory[i]=NULL;}
            *player=saved;
            fprintf(stderr,"SMB VICTORY GAMEPLAY PRESERVED kind=%d entity=%d\n",game->kind,Player_GetEntity(0)==live);
            CharacterKind kind=Player_GetPlayerCharacter(0);
            /* Zelda/Sheik can transform without changing the select-screen ID. */
            if(game->kind==7)kind=CKind_Seak;else if(game->kind==19)kind=CKind_Zelda;
            const char* archive=gm_80160438(kind);
            if(!archive)return -2;
            Player_80036E20(kind,lbArchive_LoadArchive(archive),0);
            for(unsigned i=0;i<2;i++) {
                HSD_GObj* source=i?Player_GetEntityAtIndex(0,1):live;
                if(!source||(i&&((Fighter*)source->user_data)->is_sleeping))continue;
                Fighter* fp=source->user_data;
                plAllocInfo2 info={0};info.internal_id=fp->kind;info.slot=0;info.unk8=0;
                info.xC.has_transformation=i!=0;
                smb_victory[i]=ftDemo_CreateFighter(&info);
                HSD_GObjProc_RemoveAllProcs(smb_victory[i]);
                Fighter* demo=smb_victory[i]->user_data;
                fprintf(stderr,"SMB VICTORY LOAD kind=%d sub=%u archive=%s animation=%d tree=%d\n",demo->kind,i,archive,demo->anim_id,demo->x590!=NULL);
            }
            smb_victory_kind=game->kind;
        }
        smb_victory_ticks=0;smb_victory_active=1;
        for(unsigned i=0;i<2;i++)if(smb_victory[i]) {
            Fighter* fp=smb_victory[i]->user_data;fp->is_sleeping=false;
            Fighter_ChangeMotionState(smb_victory[i],0,Ft_MF_None,0,1,0,NULL);
        }
        fprintf(stderr,"SMB VICTORY BEGIN kind=%d native_result=1\n",game->kind);
    }
    HSD_GObj* previous=HSD_GObj_804D7814;
    for(unsigned t=0;t<2;t++)for(unsigned i=0;i<2;i++)if(smb_victory[i]) {
        HSD_GObj* object=smb_victory[i];Fighter* fp=object->user_data;
        fp->cur_pos=(Vec3){position[0]+(i?5:0),position[1],position[2]};fp->prev_pos=fp->cur_pos;
        HSD_JObjSetTranslate(object->hsd_obj,&fp->cur_pos);
        HSD_GObj_804D7814=object;Fighter_procAnim(object);smb_present_dynamics(object);
    }
    HSD_GObj_804D7814=previous;smb_victory_ticks+=2;
    if(smb_victory_ticks%30==0) {
        Fighter* fp=smb_victory[0]->user_data;
        fprintf(stderr,"SMB VICTORY ANIMATE kind=%d ticks=%u frame=%.3f tree=%d\n",fp->kind,smb_victory_ticks,fp->cur_anim_frame,fp->x590!=NULL);
    }
    return 0;
}
