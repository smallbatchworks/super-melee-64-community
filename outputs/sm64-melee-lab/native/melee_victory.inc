/* Real result/demo fighters use their native result archives and command
 * scripts. They animate only during SM64's star dance; gameplay fighters and
 * the SM64 cutscene/save/exit timing are preserved. GCC owns DAT access. */
#include <melee/ft/ftdemo.h>
#include <melee/ef/eflib.h>
#include <melee/ef/efasync.h>
#include <melee/ft/fighter.h>
#include <melee/ft/ftanim.h>
#include <melee/ft/ftparts.h>
#include <melee/ft/ftdata.h>
#include <melee/ft/ftaction.h>
#include <melee/ft/ftwaitanim.h>
#include <melee/gm/gm_1601.h>
#include <melee/lb/lbarchive.h>
#include <melee/lb/types.h>
#include <melee/pl/player.h>
#include <melee/pl/types.h>
#include <sysdolphin/baselib/gobjproc.h>
#include <sysdolphin/baselib/gobjplink.h>
static HSD_GObj* smb_victory[16];
/* Demo costumes have persistent native archive references. Keep completed
 * demos dormant and reuse them instead of recreating their animation tree. */
static HSD_GObj* smb_result_costumes[40][8][8][2];
static int smb_victory_active,smb_victory_kind=-1,smb_victory_costume=-1;
static unsigned smb_victory_ticks;
/* Host-owned interaction presentation: animate the real selected models,
 * without running input, locomotion, collision or other fighters' AI. */
static int smb_interaction_pose,smb_interaction_kind=-1;
int smb_native_crush_pose(void){
    return smb_interaction_pose==22||smb_interaction_pose==23?smb_interaction_pose:0;
}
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
static void smb_dirty_tail_branch(HSD_JObj* joint) {
    joint->flags |= JOBJ_MTX_DIRTY;
    for(HSD_JObj* child=joint->child;child;child=child->next)
        smb_dirty_tail_branch(child);
}
static void smb_dirty_tails(Fighter* fp) {
    HSD_JObj* tail=fp->parts[47].joint;
    if(!tail)return;
    /* The gameplay spin can leave the tail anchor in world-matrix mode.
     * Scripted poses need its animated local transform and pelvis parent. */
    tail->flags &= ~(JOBJ_USER_DEF_MTX | JOBJ_MTX_INDEP_PARENT | JOBJ_MTX_INDEP_SRT);
    /* The skin and dynamics can evaluate different branches between root
     * updates. Invalidate the entire tail path even if an ancestor is dirty. */
    for(HSD_JObj* joint=tail->parent;joint;joint=joint->parent)
        joint->flags |= JOBJ_MTX_DIRTY;
    smb_dirty_tail_branch(tail);
}
void smb_native_render_scripted_tails(Fighter* fp) {
    if(fp->kind==39&&smb_interaction_pose)smb_dirty_tails(fp);
}
void smb_native_render_vine_clearance(Fighter* fp,float yaw) {
    if(smb_interaction_pose!=25||fp->player_idx!=0)return;
    HSD_JObj* root=fp->gobj->hsd_obj;
    Vec3 at;HSD_JObjGetTranslation(root,&at);
    float inward_x=sinf(yaw),inward_z=cosf(yaw);
    float near_wall=0.f;
    const Fighter_Part points[]={FtPart_HipN,FtPart_BustN,FtPart_HeadN};
    for(unsigned i=0;i<sizeof points/sizeof *points;i++) {
        unsigned index=ftParts_GetBoneIndex(fp,points[i]);
        HSD_JObj* joint=fp->parts[index].joint;
        if(!joint)continue;
        HSD_JObjSetupMatrix(joint);
        float forward=(joint->mtx[0][3]-at.x)*inward_x+(joint->mtx[2][3]-at.z)*inward_z;
        near_wall=fmaxf(near_wall,forward);
    }
    /* This pose comes from a ledge get-up, whose torso can travel into
     * the cliff. Move the whole render rig outward without changing scale. */
    float stand_off=3.2f*ftCommon_GetModelScale(fp);
    float correction=fmaxf(1.6f*ftCommon_GetModelScale(fp),near_wall+stand_off-5.6f);
    at.x-=correction*inward_x;at.z-=correction*inward_z;
    HSD_JObjSetTranslate(root,&at);
    if(fp->kind==39)smb_dirty_tails(fp);
    if(getenv("SMB_SMOKE")&&getenv("SMB_VINE_POSE_TRACE"))
        fprintf(stderr,"SMB VINE POSE kind=%d frame=%.2f torso_depth=%.2f correction=%.2f scale=%.2f\n",
            fp->kind,fp->cur_anim_frame,near_wall,correction,ftCommon_GetModelScale(fp));
}
/* Scripted movement is a change of pose origin, not a simulated force.
 * Carry the tail solver's world-space history along with the body. */
static void smb_present_root(Fighter* fp,const float* position,unsigned sub) {
    Vec3 next={position[0]+(sub?5:0),position[1],position[2]};
    if(fp->kind==39) {
        Vec3 delta={next.x-fp->cur_pos.x,next.y-fp->cur_pos.y,next.z-fp->cur_pos.z};
        for(int i=0;i<fp->dynamics_num;i++) {
            for(struct DynamicsData* bone=DP(struct DynamicsData,fp->dynamic_bone_sets[i].dyn_desc.data);bone;bone=bone->next) {
                Vec3* point=&bone->desc.lb_unk0.unk_2C;
                point->x+=delta.x;point->y+=delta.y;point->z+=delta.z;
            }
        }
    }
    fp->cur_pos=fp->prev_pos=next;
    HSD_JObjSetTranslate(fp->gobj->hsd_obj,&next);
    if(fp->kind==39)smb_dirty_tails(fp);
}
static void smb_present_dynamics(HSD_GObj* object) {
    /* Use the pose's world heading for the body and its secondary bones. */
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
        if(mode==24)motion=ftCo_MS_Fall;
        if(mode==26)motion=ftCo_MS_DamageFlyHi;
        if(mode==27)motion=ftCo_MS_AppealSR;
        if(mode==28)motion=ftCo_MS_Run;
        if(mode==29)motion=ftCo_MS_JumpAerialF;
        if(mode==25)motion=position[3]>.1f?ftCo_MS_CliffClimbSlow:ftCo_MS_CliffWait;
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
        if(mode==25)ftAnim_SetAnimRate(object,position[3]>.1f?fmaxf(.35f,position[3]):0);
        fp->self_vel=fp->x8c_kb_vel=fp->xD4_unk_vel=(Vec3){0};
        smb_present_root(fp,position,sub);HSD_GObj_804D7814=object;
        /* Pose only: do not run throw commands against a nonexistent native
         * victim/item, gameplay timers, input, locomotion or collisions. */
        /* The existing presentation scope permits visual script commands
         * only: model/texture visibility and part animation. Keep those in
         * step with the skeleton without invoking attacks, sound or items. */
        for(unsigned tick=0;tick<2;tick++){
            ftAnim_8006EBA4(object);
            smb_present_root(fp,position,sub);
            smb_present_dynamics(object);

        }
        if(fp->kind==39&&(mode==2||mode==4||mode==13||mode==14||mode==24)&&fp->x5AC.model_num>2) {
            /* The scripted jump uses a special tail display group. Use the
             * costume's regular twins on the pelvis-bound dynamic chains
             * while SM64 owns the flight out of a painting or up a tree. */
            ftParts_80074B0C(object,2,fp->x5F4_arr[2].prev);
            if(getenv("SMB_SMOKE")&&getenv("SMB_TAIL_ENTRY_TRACE")&&fp->parts[47].joint) {
                HSD_JObj* joint=fp->parts[47].joint;
                HSD_JObjSetupMatrix(joint);
                fprintf(stderr,"SMB SCRIPTED TAILS mode=%d body=%d tails=%d root=%.3f tail=%.3f\n",
                        mode,fp->x5F4_arr[0].idx,fp->x5F4_arr[2].idx,fp->cur_pos.y,joint->mtx[1][3]);
            }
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
    if(!owner||owner->classifier!=HSD_GOBJ_CLASS_FIGHTER)return 0;
    Fighter* fp=owner->user_data;
    if(!fp||fp->kind>=40||fp->costume_id>=8)return 0;
    HSD_GObj** demos=smb_result_costumes[fp->kind][fp->costume_id][0];
    return (owner==demos[0]||owner==demos[1])&&
        (!smb_victory_active||(owner!=smb_victory[0]&&owner!=smb_victory[1]));
}
HSD_GObj* smb_native_celebrant(unsigned n) {return smb_victory_active&&n<16?smb_victory[n]:NULL;}
void smb_tail_render_pose(Fighter* fp,int apply){
    if(!apply)smb_yoshi_arm_restore(fp);
    else smb_yoshi_arm_apply(fp,fp->kind==Ft_Kind_Yoshi?2:3);
}
static int smb_result_pair(unsigned seat,unsigned copy,HSD_GObj** pair){
        HSD_GObj* live=Player_GetEntity(seat);if(!live)return -2;
        Fighter* game=live->user_data;
        StaticPlayer savedSlot=*Player_GetPtrForSlot(0);
        if(game->kind>=40||game->costume_id>=8)return -2;
        HSD_GObj** demos=smb_result_costumes[game->kind][game->costume_id][copy];
        int reused=demos[0]!=NULL;
        for(unsigned i=0;i<2;i++)pair[i]=demos[i];
        if(!reused) {
            /* Presentation actors use the temporary slot zero. Fighter init
             * reads its costume there, so lend it this entrant's settings
             * only for creation, then restore the live player below. */
            StaticPlayer* player=Player_GetPtrForSlot(0);
            StaticPlayer saved=*Player_GetPtrForSlot(seat);
            fprintf(stderr,"SMB VICTORY GAMEPLAY PRESERVED kind=%d entity=%d\n",game->kind,Player_GetEntity(seat)==live);
            CharacterKind kind=Player_GetPlayerCharacter(seat);
            /* Zelda/Sheik can transform without changing the select-screen ID. */
            if(game->kind==7)kind=CKind_Seak;else if(game->kind==19)kind=CKind_Zelda;
            const char* archive=gm_80160438(kind);
            if(!archive)return -2;
            Player_80036E20(kind,lbArchive_LoadArchive(archive),0);
            for(unsigned i=0;i<2;i++) {
                HSD_GObj* source=i?Player_GetEntityAtIndex(seat,1):live;
                if(!source||(i&&game->kind!=Ft_Kind_Popo))continue;
                Fighter* fp=source->user_data;
                plAllocInfo2 info={0};info.internal_id=fp->kind;info.slot=0;info.unk8=0;
                info.xC.has_transformation=i!=0;
                *player=saved;
                pair[i]=ftDemo_CreateFighter(&info);
                HSD_GObjProc_RemoveAllProcs(pair[i]);
                demos[i]=pair[i];
                Fighter* demo=pair[i]->user_data;
                fprintf(stderr,"SMB VICTORY LOAD kind=%d sub=%u archive=%s animation=%d tree=%d\n",demo->kind,i,archive,demo->anim_id,demo->x590!=NULL);
            }
        }
        *Player_GetPtrForSlot(0)=savedSlot;
        return reused;
}
static unsigned smb_cast_count,smb_front_count;
static void smb_result_lineup(unsigned winner,int match){
    unsigned mask=match?((smb_battle.results>>8)&255):0;
    unsigned duos=match?smb_battle.duo_roster:0;
    smb_cast_count=smb_front_count=0;
    memset(smb_victory+2,0,14*sizeof *smb_victory);
    for(int pass=0;pass<2;pass++)for(unsigned n=0;n<8;n++){
        if(n==winner||!(mask&(1u<<n)))continue;
        int front=(match&&(smb_battle.results&(1u<<(16+n))))||(duos&&smb_duo_team(duos,winner)==smb_duo_team(duos,n));
        if(front!=(pass==0))continue;
        unsigned copy=0;
        HSD_GObj* live=Player_GetEntity(n);
        if(!live)continue;
        Fighter* fp=live->user_data;
        unsigned first=2+2*smb_cast_count;
        for(unsigned j=0;j<first;j+=2)if(smb_victory[j]){
            Fighter* used=smb_victory[j]->user_data;
            if(used->kind==fp->kind&&used->costume_id==fp->costume_id)copy++;
        }
        if(copy>=8||smb_result_pair(n,copy,smb_victory+first)<0)continue;
        for(int k=0;k<2;k++){
            HSD_GObj* obj=smb_victory[first+k];if(!obj)continue;
            Fighter* demo=obj->user_data;
            demo->is_sleeping=false;
            int motion=front?0:4;
            if(!front)for(int id=0;id<10;id++){
                const char* name=DP(char,demo->x24[id].x0);
                if(name&&strstr(name,"Lose")){motion=id;break;}
            }
            if(!demo->x24[motion].x8)motion=0;
            Fighter_ChangeMotionState(obj,motion,Ft_MF_None,0,1,0,NULL);
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB CAST seat=%u front=%d motion=%d kind=%d\n",n,front,motion,demo->kind);
        }
        smb_cast_count++;smb_front_count+=front;
    }
}
int smb_embed_celebrate(int enabled,const float* position) {
    unsigned seat=enabled>=100&&enabled<100+SMB_ROYALE_SEATS?enabled-100:0;
    HSD_GObj* live=Player_GetEntity(seat);if(!live)return -1;
    Fighter* game=live->user_data;
    if(enabled>=2&&enabled<=29&&position) {
        if(enabled>14&&enabled<18&&game->kind!=Ft_Kind_Yoshi)return -1;
        if(smb_victory_active)smb_embed_celebrate(0,NULL);
        static int taunt_finished;
        if(enabled!=27||smb_interaction_kind!=game->kind||!smb_interaction_pose)taunt_finished=0;
        if(enabled==27){
            if(smb_interaction_pose==27&&!ftAnim_IsFramesRemaining(live))taunt_finished=1;
            if(taunt_finished)enabled=2;
        }
        smb_native_interaction_pose(enabled,position);return 0;
    }
    for(unsigned sub=0;sub<2;sub++){HSD_GObj* actor=Player_GetEntityAtIndex(0,sub);if(actor){smb_carry_restore(actor->user_data);smb_yoshi_hand_pose(actor->user_data,0);}}
    if(smb_interaction_pose==11)for(unsigned sub=0;sub<2;sub++){HSD_GObj* actor=Player_GetEntityAtIndex(0,sub);if(actor){Fighter* fp=actor->user_data;ftPartSetRotX(fp,ftParts_GetBoneIndex(fp,FtPart_XRotN),0);}}
    smb_carry_finish();
    smb_interaction_pose=0;smb_interaction_ticks=0;
    if(!enabled) {
        if(smb_victory_active) {
            fprintf(stderr,"SMB VICTORY END kind=%d ticks=%u\n",smb_victory_kind,smb_victory_ticks);
            for(unsigned i=0;i<16;i++)if(smb_victory[i]) {
                Fighter* demo=smb_victory[i]->user_data;
                demo->is_sleeping=true;
            }
        }
        smb_victory_active=0;
        return 0;
    }
    if(!smb_victory_active) {
        int reused=smb_result_pair(seat,0,smb_victory);
        if(reused<0)return reused;
        smb_result_lineup(seat,enabled>=100);
        smb_victory_kind=game->kind;smb_victory_costume=game->costume_id;
        smb_victory_ticks=0;smb_victory_active=1;
        for(unsigned i=0;i<2;i++)if(smb_victory[i]) {
            Fighter* fp=smb_victory[i]->user_data;fp->is_sleeping=false;
            Fighter_ChangeMotionState(smb_victory[i],0,Ft_MF_None,0,1,0,NULL);
        }
        fprintf(stderr,"SMB VICTORY BEGIN kind=%d native_result=1 costume=%d reused=%d\n",game->kind,smb_victory_costume,reused);
    }
    HSD_GObj* previous=HSD_GObj_804D7814;
    for(unsigned t=0;t<2;t++){
      for(unsigned i=0;i<16;i++)if(smb_victory[i]) {
        HSD_GObj* object=smb_victory[i];Fighter* fp=object->user_data;
        float pos[]={position[0],position[1],position[2]};
        if(i/2<=smb_front_count)pos[0]+=18.f*((int)(i/2)-.5f*smb_front_count);
        else{
            int slot=i/2-1-smb_front_count,count=smb_cast_count-smb_front_count;
            /* A compact cheering section, entirely behind the winners.
             * Follow the podium camera's off-axis center at each depth
             * so the back row stays centered as the camera pushes in. */
            int near=count<=3?count:(count+1)/2;
            int back=slot>=near,cols=back?count-near:near;
            float column=(back?slot-near:slot)-(cols-1)*.5f;
            if(near==count-near)column+=back?.23f:-.23f;
            float depth=back?57.f:38.f;
            pos[0]+=.355f*depth+column*15.f;
            pos[1]+=back?2.f:0.f;
            pos[2]-=depth;
        }
        smb_present_root(fp,pos,i&1);
        HSD_GObj_804D7814=object;Fighter_procAnim(object);
        smb_present_root(fp,pos,i&1);
        /* Demo fighters have no collision process to drain timed effects. */
        if(enabled>=100&&fp->x60C)efAsync_QueueFlush(object,&fp->x60C);
        smb_present_dynamics(object);
        if(fp->kind==39&&i/2>smb_front_count&&fp->parts[47].joint){
            HSD_JObj* tail=fp->parts[47].joint;
            float t=smb_battle.tick*.13f;
            HSD_JObjSetRotationY(tail,.32f*sinf(t));
            HSD_JObjSetRotationZ(tail,.15f+.18f*sinf(t*1.6f));
            smb_dirty_tails(fp);
        }
      }
      if(enabled>=100){
          /* Fighter_procAnim executes the demo's sound and effect script.
           * Results do not step gameplay, so advance its emitters here. */
          HSD_GObj_804D7814=previous;
          efLib_particles_proc_main(NULL);
          efLib_particles_proc_aux(NULL);
      }
    }
    HSD_GObj_804D7814=previous;smb_victory_ticks+=2;
    if(smb_victory_ticks%30==0) {
        Fighter* fp=smb_victory[0]->user_data;
        fprintf(stderr,"SMB VICTORY ANIMATE kind=%d ticks=%u frame=%.3f tree=%d\n",fp->kind,smb_victory_ticks,fp->cur_anim_frame,fp->x590!=NULL);
    }
    return 0;
}
