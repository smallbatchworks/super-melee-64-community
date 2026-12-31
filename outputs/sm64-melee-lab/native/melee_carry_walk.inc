/* Carry presentation borrows only the selected fighter's authored walk legs.
 * The sampler owns its animation chunk and detached joints. It never swaps
 * the live fighter's clip, command stream, skeleton, scales or physics. */
#include <melee/ft/ftparts.h>
#include <melee/lb/lbanim.h>
#include <sysdolphin/baselib/aobj.h>
#include <sysdolphin/baselib/quatlib.h>

/* SM64 hand-carry is a presentation layer, separate from Yoshi's tongue
 * grabs in Melee combat. Preserve any real item arm state while it is active. */
static void smb_yoshi_arm_restore(Fighter* fp);
static void smb_yoshi_arm_clear(Fighter* fp);
static struct {HSD_GObj* object;unsigned spawn;HSD_GObj* item;int active,desired[2],shown[2];} smb_yoshi_hands[19][2];
static void smb_yoshi_hand_pose(Fighter* fp,int enabled) {
    if(fp->kind!=Ft_Kind_Yoshi||fp->player_idx>=19)return;
    __typeof__(smb_yoshi_hands[0][0])* state=&smb_yoshi_hands[fp->player_idx][fp->is_sub_fighter?1:0];
    if(state->object!=fp->gobj||state->spawn!=fp->x8_spawnNum){memset(state,0,sizeof *state);state->object=fp->gobj;state->spawn=fp->x8_spawnNum;}
    if(enabled) {
        if(!state->active){state->item=fp->item_gobj;for(int i=0;i<2;i++){state->desired[i]=fp->x8B0[i].x10;state->shown[i]=fp->x8B0[i].x11;}state->active=1;}
        for(int i=0;i<2;i++){
            if(i==1||enabled==2){ftAnim_80070FB4(fp->gobj,i,0);ftAnim_80070C48(fp->gobj,i);}
            else if(state->active==2){ftAnim_80070CC4(fp->gobj,i);ftAnim_80070FB4(fp->gobj,i,state->desired[i]);if(state->shown[i]>=0)ftAnim_ApplyPartAnim(fp->gobj,i,state->shown[i],0);}
        }
        state->active=enabled;
    } else if(state->active) {
        smb_yoshi_arm_restore(fp);smb_yoshi_arm_clear(fp);
        for(int i=0;i<2;i++){ftAnim_80070CC4(fp->gobj,i);int valid=state->item==fp->item_gobj;
            ftAnim_80070FB4(fp->gobj,i,valid?state->desired[i]:-1);
            if(valid&&state->shown[i]>=0)ftAnim_ApplyPartAnim(fp->gobj,i,state->shown[i],0);
        }
        state->active=0;
    }
}
#define SMB_CARRY_PARTS 140
typedef struct {
    HSD_GObj* object;unsigned spawn;int kind,costume,ready;
    void* chunk;unsigned chunk_size;FigaTree* tree;
    HSD_JObj* sample[SMB_CARRY_PARTS];
    unsigned char wanted[SMB_CARRY_PARTS];
    int hip,waist,tail,feet[2];unsigned joints;
    Quaternion base_rotation[SMB_CARRY_PARTS];Vec3 base_translation[SMB_CARRY_PARTS];int applied;
    float phase,weight;Vec3 previous;int positioned;
} SmbCarryWalk;
static SmbCarryWalk smb_carry_walk[19][2];

static void smb_carry_clear(SmbCarryWalk* c) {
    for(unsigned i=0;i<SMB_CARRY_PARTS;i++)if(c->sample[i])HSD_JObjRemove(c->sample[i]);
    if(c->chunk)HSD_Free(c->chunk);
    memset(c,0,sizeof *c);
}
static void smb_carry_finish(void) {
    for(unsigned sub=0;sub<2;sub++)if(smb_carry_walk[0][sub].object)smb_carry_clear(&smb_carry_walk[0][sub]);
}
static void smb_carry_restore(Fighter* fp);
static void smb_carry_retire(unsigned seat) {
    if(seat<19)for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* actor=Player_GetEntityAtIndex(seat,sub);if(actor){smb_carry_restore(actor->user_data);smb_yoshi_hand_pose(actor->user_data,0);}
        smb_carry_clear(&smb_carry_walk[seat][sub]);
    }
}
static int smb_carry_contains(SmbCarryWalk* c,const void* p,size_t size) {
    uintptr_t start=(uintptr_t)c->chunk,at=(uintptr_t)p;
    return at>=start&&size<=c->chunk_size&&at-start<=c->chunk_size-size;
}
static int smb_carry_part(Fighter* fp,Fighter_Part part) {
    int i=(int)ftParts_GetBoneIndex(fp,part);
    return i>=0&&i<SMB_CARRY_PARTS&&fp->parts[i].joint?i:-1;
}
static int smb_carry_clip_load(SmbCarryWalk* c,Fighter* fp,int motion) {
    int animation=fp->x1C_actionStateList[motion].anim_id;
    if(getenv("SMB_SMOKE")&&getenv("SMB_POSE_TRACE"))fprintf(stderr,"SMB CARRY SOURCE kind=%d anim=%d count=%d hip=%d feet=%d,%d\n",fp->kind,animation,fp->x58C,c->hip,c->feet[0],c->feet[1]);
    if(animation<0||animation>=fp->x58C)return 0;
    /* Native lookup retains Nana's authored fallback to Popo motion data. */
    struct Fighter_WaitAnimData* row=(struct Fighter_WaitAnimData*)ftData_80085FD4(fp,animation);
    if(getenv("SMB_SMOKE")&&getenv("SMB_POSE_TRACE"))fprintf(stderr,"SMB CARRY SOURCE kind=%d bytes=%d flags=%x\n",fp->kind,row->x8,row->x10_animCurrFlags);
    if(row->x8<=0||row->x8>0xb000)return 0;
    c->chunk_size=(unsigned)row->x8;c->chunk=HSD_MemAlloc((c->chunk_size+31u)&~31u);if(!c->chunk)return 0;
    Fighter* scratch=malloc(sizeof *scratch);if(!scratch)return 0;
    *scratch=*fp;scratch->x59C=c->chunk;scratch->x5A4=0;scratch->x590=NULL;
    ftData_80085CD8(scratch,fp,animation);c->tree=scratch->x590;
    scratch->x594.x594_s32=row->x10_animCurrFlags;
    unsigned mask=scratch->x594.x0_1.x594_bits;free(scratch);
    if(!smb_carry_contains(c,c->tree,sizeof *c->tree)||!isfinite(c->tree->frames)||c->tree->frames<1||c->tree->frames>3000)return 0;
    s8* nodes=DP(s8,c->tree->nodes);FigaTrack* tracks=DP(FigaTrack,c->tree->tracks);
    unsigned part=0;
    for(unsigned n=0;n<SMB_CARRY_PARTS;n++) {
        if(!smb_carry_contains(c,nodes,1))return 0;
        int count=*nodes++;if(count==-1)break;
        if(count<0||count>32||!smb_carry_contains(c,tracks,(size_t)count*sizeof *tracks))return 0;
        while(part<SMB_CARRY_PARTS&&!fp->parts[part].x8.x0.flags_b1)part++;
        while(part<SMB_CARRY_PARTS&&fp->parts[part].x8.x0.flags_b2) {
            unsigned flags=ftParts_8007506C(fp->kind,part);if(!flags||(flags&mask))break;part++;
        }
        if(part>=SMB_CARRY_PARTS)return 0;
        if(c->wanted[part]&&count&&!fp->parts[part].x8.x0.flags_b0&&!fp->parts[part].x8.x0.flags_b5) {
            HSD_JObj* source=fp->parts[part].joint;if(!source)return 0;
            HSD_JObj* sample=HSD_JObjAlloc();c->sample[part]=sample;
            HSD_JObjSetFlags(sample,source->flags&((motion==ftCo_MS_WalkMiddle?JOBJ_USE_QUATERNION:0)|JOBJ_CLASSICAL_SCALE));
            sample->rotate=source->rotate;sample->translate=source->translate;sample->scale=source->scale;
            if(motion!=ftCo_MS_WalkMiddle&&(source->flags&JOBJ_USE_QUATERNION)){Mtx local;PSMTXQuat(local,&source->rotate);HSD_QuatLib_8037EB28(local,(Vec3*)&sample->rotate);}
            lbAnim_8001E6D8(sample,c->tree,tracks,(s8)count);c->joints++;
        }
        part++;tracks+=count;
    }
    c->ready=c->joints>0;
    fprintf(stderr,"SMB CARRY CLIP LOAD kind=%d joints=%u frames=%.1f hip=%d feet=%d,%d\n",fp->kind,c->joints,c->tree->frames,c->hip,c->feet[0],c->feet[1]);
    return c->ready;
}
static int smb_carry_load(SmbCarryWalk* c,Fighter* fp) {
    c->object=fp->gobj;c->spawn=fp->x8_spawnNum;c->kind=fp->kind;c->costume=fp->costume_id;
    c->hip=smb_carry_part(fp,FtPart_HipN);c->waist=smb_carry_part(fp,FtPart_WaistN);
    c->tail=-1;
    /* Tails' two authored tail chains share joint 47 under the pelvis. Guard
     * the known costume rig before compensating its independent branch. */
    if(fp->kind==39&&c->hip>=0&&fp->parts[47].joint&&fp->parts[48].joint&&fp->parts[52].joint&&
       fp->parts[47].joint->parent==fp->parts[c->hip].joint&&fp->parts[48].joint->parent==fp->parts[47].joint&&fp->parts[52].joint->parent==fp->parts[47].joint)c->tail=47;
    c->feet[0]=smb_carry_part(fp,FtPart_LFootJ);c->feet[1]=smb_carry_part(fp,FtPart_RFootJ);
    if(fp->kind==39&&getenv("SMB_SMOKE")&&getenv("SMB_TAIL_TRACE"))for(int i=0;i<SMB_CARRY_PARTS;i++)if(fp->parts[i].joint){
        HSD_JObj* j=fp->parts[i].joint;int parent=-1;for(int k=0;k<SMB_CARRY_PARTS;k++)if(fp->parts[k].joint==j->parent){parent=k;break;}
        fprintf(stderr,"SMB TAIL JOINT id=%d parent=%d drawable=%d t=%.3f,%.3f,%.3f hip=%d waist=%d\n",i,parent,j->u.dobj!=NULL,j->translate.x,j->translate.y,j->translate.z,c->hip,c->waist);
    }
    static const Fighter_Part legs[]={FtPart_HipN,FtPart_LLegJA,FtPart_LLegJ,FtPart_LKneeJ,FtPart_LFootJA,FtPart_LFootJ,FtPart_RLegJA,FtPart_RLegJ,FtPart_RKneeJ,FtPart_RFootJA,FtPart_RFootJ};
    /* Walking hips are essential for crouched holders such as Ganondorf.
     * A counter-rotation at the waist preserves the authored holding arms. */
    for(unsigned i=0;i<sizeof legs/sizeof legs[0];i++){int part=smb_carry_part(fp,legs[i]);if(part>=0)c->wanted[part]=1;}
    /* Include toes/extra leg joints, but never the torso, arms or head. */
    for(int i=0;i<SMB_CARRY_PARTS;i++) {
        if(!fp->parts[i].joint)continue;
        HSD_JObj* node=fp->parts[i].joint;
        for(HSD_JObj* p=node;p;p=p->parent) {
            int under=0;
            for(unsigned k=1;k<sizeof legs/sizeof legs[0];k++){int part=smb_carry_part(fp,legs[k]);if(part>=0&&p==fp->parts[part].joint){under=1;break;}}
            if(under){c->wanted[i]=1;break;}
        }
    }
    return smb_carry_clip_load(c,fp,ftCo_MS_WalkMiddle);
}
static float smb_carry_angle(float a,float b,float weight) {
    return a+atan2f(sinf(b-a),cosf(b-a))*weight;
}
static Quaternion smb_carry_quat(Quaternion a,Quaternion b,float weight) {
    float dot=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w;if(dot<0){b.x=-b.x;b.y=-b.y;b.z=-b.z;b.w=-b.w;}
    Quaternion q={a.x+(b.x-a.x)*weight,a.y+(b.y-a.y)*weight,a.z+(b.z-a.z)*weight,a.w+(b.w-a.w)*weight};
    float length=sqrtf(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
    if(length>1e-8f){q.x/=length;q.y/=length;q.z/=length;q.w/=length;}else q=a;
    return q;
}
static float smb_carry_foot_y(SmbCarryWalk* c,Fighter* fp) {
    float y=1e20f;
    for(unsigned i=0;i<2;i++)if(c->feet[i]>=0){HSD_JObj* foot=fp->parts[c->feet[i]].joint;HSD_JObjSetupMatrix(foot);y=fminf(y,foot->mtx[1][3]);}
    return y;
}
static void smb_carry_restore(Fighter* fp) {
    if(fp->player_idx>=19)return;
    SmbCarryWalk* c=&smb_carry_walk[fp->player_idx][fp->is_sub_fighter?1:0];
    if(!c->applied||c->object!=fp->gobj||c->spawn!=fp->x8_spawnNum||c->kind!=fp->kind||c->costume!=fp->costume_id)return;
    for(unsigned i=0;i<SMB_CARRY_PARTS;i++)if(c->sample[i]&&fp->parts[i].joint)HSD_JObjSetRotation(fp->parts[i].joint,&c->base_rotation[i]);
    if(c->waist>=0&&fp->parts[c->waist].joint)HSD_JObjSetRotation(fp->parts[c->waist].joint,&c->base_rotation[c->waist]);
    if(c->tail>=0&&fp->parts[c->tail].joint)HSD_JObjSetRotation(fp->parts[c->tail].joint,&c->base_rotation[c->tail]);
    if(c->hip>=0&&fp->parts[c->hip].joint)HSD_JObjSetTranslate(fp->parts[c->hip].joint,&c->base_translation[c->hip]);
    c->applied=0;
}
static void smb_native_carry_walk(Fighter* fp,const float* position,int moving) {
    if(fp->player_idx>=19)return;
    unsigned sub=fp->is_sub_fighter?1:0;SmbCarryWalk* c=&smb_carry_walk[fp->player_idx][sub];
    if(c->object&&(c->object!=fp->gobj||c->spawn!=fp->x8_spawnNum||c->kind!=fp->kind||c->costume!=fp->costume_id))smb_carry_clear(c);
    if(!c->object&&!smb_carry_load(c,fp)){fprintf(stderr,"SMB CARRY WALK UNAVAILABLE kind=%d\n",fp->kind);smb_carry_clear(c);c->object=fp->gobj;c->spawn=fp->x8_spawnNum;c->kind=fp->kind;c->costume=fp->costume_id;c->ready=-1;return;}
    if(c->ready<1)return;
    Vec3 now={position[0],position[1],position[2]};
    float distance=c->positioned?hypotf(now.x-c->previous.x,now.z-c->previous.z):0;
    c->previous=now;c->positioned=1;
    if(distance>12){c->weight=0;distance=0;}
    float target=moving&&distance>.015f?1:0;
    c->weight+=fmaxf(-.18f,fminf(.18f,target-c->weight));
    if(distance>.001f&&moving) {
        float nominal=fmaxf(.05f,(fabsf(fp->co_attrs.slow_walk_max)+fabsf(fp->co_attrs.fast_walk_min))*.5f);
        c->phase=fmodf(c->phase+fminf(4,distance/nominal),c->tree->frames);
    }
    if(c->weight<=0)return;
    float before=smb_carry_foot_y(c,fp);unsigned changed=0;int intact=1;
    Quaternion rotations[SMB_CARRY_PARTS];Vec3 translations[SMB_CARRY_PARTS],scales[SMB_CARRY_PARTS];
    for(unsigned i=0;i<SMB_CARRY_PARTS;i++)if(fp->parts[i].joint){HSD_JObj* j=fp->parts[i].joint;rotations[i]=c->base_rotation[i]=j->rotate;translations[i]=c->base_translation[i]=j->translate;scales[i]=j->scale;}
    c->applied=1;
    float stride=c->weight,after=before,lift=0,scale=1;
    Mtx waist_world;HSD_JObj* waist=c->waist>=0?fp->parts[c->waist].joint:NULL;
    if(waist){HSD_JObjSetupMatrix(waist);PSMTXCopy(waist->mtx,waist_world);}
    Mtx tail_world;HSD_JObj* tail=c->tail>=0?fp->parts[c->tail].joint:NULL;
    if(tail){HSD_JObjSetupMatrix(tail);PSMTXCopy(tail->mtx,tail_world);}
    if(c->hip>=0&&fp->parts[c->hip].joint->parent){HSD_JObj* parent=fp->parts[c->hip].joint->parent;HSD_JObjSetupMatrix(parent);scale=parent->mtx[1][1];}
    /* Sample first so the pelvis track is available to both leg branches. */
    for(unsigned i=0;i<SMB_CARRY_PARTS;i++)if(c->sample[i]){HSD_JObjReqAnim(c->sample[i],c->phase);HSD_JObjAnim(c->sample[i]);}
    for(unsigned i=0;i<SMB_CARRY_PARTS;i++)if(c->sample[i]) {
        HSD_JObj* j=fp->parts[i].joint;HSD_JObj* sample=c->sample[i];
        Quaternion walking=sample->rotate;
        Quaternion q=rotations[i];
        if((j->flags&JOBJ_USE_QUATERNION)==(sample->flags&JOBJ_USE_QUATERNION)) {
            if(j->flags&JOBJ_USE_QUATERNION)q=smb_carry_quat(q,walking,stride);
            else {q.x=smb_carry_angle(q.x,walking.x,stride);q.y=smb_carry_angle(q.y,walking.y,stride);q.z=smb_carry_angle(q.z,walking.z,stride);}
            if(isfinite(q.x)&&isfinite(q.y)&&isfinite(q.z)&&(!(j->flags&JOBJ_USE_QUATERNION)||isfinite(q.w))){HSD_JObjSetRotation(j,&q);changed++;}else intact=0;
        }
    }
    after=smb_carry_foot_y(c,fp);
    /* Align the unchanged rig with its original support plane. Unlike the old
     * 3-unit limiter, this never erases a heavy fighter's walking stride. */
    if(c->hip>=0&&before<1e19f&&after<1e19f&&fabsf(scale)>.01f) {
        lift=(before-after)/scale;
        if(!isfinite(lift)||fabsf(lift)>100){smb_carry_restore(fp);return;}
        HSD_JObj* hip=fp->parts[c->hip].joint;Vec3 t=hip->translate;t.y+=lift;HSD_JObjSetTranslate(hip,&t);
    }
    if(waist&&waist->parent&&!(waist->flags&JOBJ_USE_QUATERNION)) {
        Mtx inverse,local;HSD_JObjSetupMatrix(waist->parent);
        if(PSMTXInverse(waist->parent->mtx,inverse)) {
            PSMTXConcat(inverse,waist_world,local);
            /* Remove authored scale before extracting a rotation. */
            for(unsigned col=0;col<3;col++){float length=sqrtf(local[0][col]*local[0][col]+local[1][col]*local[1][col]+local[2][col]*local[2][col]);if(length>1e-6f)for(unsigned row=0;row<3;row++)local[row][col]/=length;}
            Quaternion q=waist->rotate;HSD_QuatLib_8037EB28(local,(Vec3*)&q);
            if(isfinite(q.x)&&isfinite(q.y)&&isfinite(q.z))HSD_JObjSetRotation(waist,&q);else intact=0;
        }
    }
    if(tail&&tail->parent) {
        /* Keep the holding pose's tail attitude instead of inheriting the
         * walking hip pitch, then lift gently around the character's right
         * axis. Rotate the branch; retain every attachment and bone length. */
        float lx=1,lz=0;m3d_GetLane(fp,&lx,&lz);Vec3 axis={lz*fp->facing_dir,0,-lx*fp->facing_dir};
        float half=.10f*c->weight;Quaternion turn={axis.x*sinf(half),0,axis.z*sinf(half),cosf(half)};
        Mtx rotation,raised,inverse,local;PSMTXQuat(rotation,&turn);PSMTXConcat(rotation,tail_world,raised);
        HSD_JObjSetupMatrix(tail->parent);
        if(PSMTXInverse(tail->parent->mtx,inverse)) {
            PSMTXConcat(inverse,raised,local);
            for(unsigned col=0;col<3;col++){float len=sqrtf(local[0][col]*local[0][col]+local[1][col]*local[1][col]+local[2][col]*local[2][col]);if(len>1e-6f)for(unsigned row=0;row<3;row++)local[row][col]/=len;}
            Quaternion q=tail->rotate;if(tail->flags&JOBJ_USE_QUATERNION)MatToQuat(local,&q);else HSD_QuatLib_8037EB28(local,(Vec3*)&q);
            if(isfinite(q.x)&&isfinite(q.y)&&isfinite(q.z)&&(!(tail->flags&JOBJ_USE_QUATERNION)||isfinite(q.w)))HSD_JObjSetRotation(tail,&q);else intact=0;
            if(getenv("SMB_SMOKE")&&getenv("SMB_TAIL_TRACE"))fprintf(stderr,"SMB TAIL CARRY root=%d lift_degrees=%.3f phase=%.3f\n",c->tail,half*2*57.29578f,c->phase);
        }else intact=0;
    }
    for(unsigned i=0;i<SMB_CARRY_PARTS;i++)if(fp->parts[i].joint) {
        HSD_JObj* j=fp->parts[i].joint;
        if(memcmp(&scales[i],&j->scale,sizeof(Vec3))||(!c->sample[i]&&(int)i!=c->waist&&(int)i!=c->tail&&memcmp(&rotations[i],&j->rotate,sizeof(Quaternion))))intact=0;
        Vec3 expected=translations[i];if((int)i==c->hip)expected.y+=lift;
        if(memcmp(&expected,&j->translate,sizeof(Vec3)))intact=0;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_POSE_TRACE"))fprintf(stderr,"SMB CARRY WALK kind=%d sub=%u moving=%d weight=%.3f phase=%.3f joints=%u intact=%d lift=%.4f foot_error=%.4f\n",fp->kind,sub,moving,c->weight,c->phase,changed,intact,lift,smb_carry_foot_y(c,fp)-before);
    if(!intact){fprintf(stderr,"SMB CARRY WALK FAIL rig invariant\n");if(getenv("SMB_SMOKE"))exit(2);}
}

/* Yoshi's item part animations close fingers only (DAT groups start at
 * L1stNa/R1stNa). Borrow the actual shoulder/elbow/wrist rotations from his
 * authored pickup clips; never import their hips, torso, neck or mouth. */
static SmbCarryWalk smb_yoshi_arms[19][2];
static void smb_yoshi_arm_restore(Fighter* fp) {
    if(fp->player_idx>=19)return;
    SmbCarryWalk* c=&smb_yoshi_arms[fp->player_idx][fp->is_sub_fighter?1:0];
    if(c->applied&&c->object==fp->gobj&&c->spawn==fp->x8_spawnNum)
        for(unsigned i=0;i<SMB_CARRY_PARTS;i++)if(c->sample[i]&&fp->parts[i].joint)HSD_JObjSetRotation(fp->parts[i].joint,&c->base_rotation[i]);
    c->applied=0;
}
static void smb_yoshi_arm_clear(Fighter* fp) {
    if(fp->player_idx<19)smb_carry_clear(&smb_yoshi_arms[fp->player_idx][fp->is_sub_fighter?1:0]);
}
static void smb_yoshi_arm_apply(Fighter* fp,int style) {
    if((style!=3&&fp->kind!=Ft_Kind_Yoshi)||fp->player_idx>=19||!style)return;
    SmbCarryWalk* c=&smb_yoshi_arms[fp->player_idx][fp->is_sub_fighter?1:0];
    if(c->object&&(c->object!=fp->gobj||c->spawn!=fp->x8_spawnNum||c->costume!=fp->costume_id||c->phase!=style))smb_carry_clear(c);
    if(!c->object) {
        c->object=fp->gobj;c->spawn=fp->x8_spawnNum;c->kind=fp->kind;c->costume=fp->costume_id;c->phase=style;c->hip=c->waist=-1;
        static const Fighter_Part arms[]={FtPart_LShoulderJA,FtPart_LShoulderJ,FtPart_LArmJ,FtPart_LHandN,FtPart_RShoulderJA,FtPart_RShoulderJ,FtPart_RArmJ,FtPart_RHandN};
        for(unsigned k=style==1?4:0;k<8;k++){int i=smb_carry_part(fp,arms[k]);if(i>=0)c->wanted[i]=1;}
        if(!smb_carry_clip_load(c,fp,style==3?ftCo_MS_CatchWait:style==2?ftCo_MS_HeavyGet:ftCo_MS_LightGet)){fprintf(stderr,"SMB YOSHI ARMS FAIL source\n");if(style!=3&&getenv("SMB_SMOKE"))exit(2);smb_carry_clear(c);return;}
        if(style==2)for(unsigned side=0;side<2;side++) {
            int i=smb_carry_part(fp,side?FtPart_RShoulderJ:FtPart_LShoulderJ);
            if(i>=0&&!c->sample[i]){HSD_JObj* source=fp->parts[i].joint;HSD_JObj* sample=c->sample[i]=HSD_JObjAlloc();
                HSD_JObjSetFlags(sample,source->flags&JOBJ_CLASSICAL_SCALE);sample->rotate=source->rotate;sample->translate=source->translate;sample->scale=source->scale;
                if(source->flags&JOBJ_USE_QUATERNION){Mtx local;PSMTXQuat(local,&source->rotate);HSD_QuatLib_8037EB28(local,(Vec3*)&sample->rotate);}c->joints++;
            }
        }
    }
    Quaternion rotations[SMB_CARRY_PARTS];Vec3 translations[SMB_CARRY_PARTS],scales[SMB_CARRY_PARTS];
    for(unsigned i=0;i<SMB_CARRY_PARTS;i++)if(fp->parts[i].joint){HSD_JObj* j=fp->parts[i].joint;rotations[i]=c->base_rotation[i]=j->rotate;translations[i]=j->translate;scales[i]=j->scale;}
    unsigned changed=0;int intact=1;
    for(unsigned i=0;i<SMB_CARRY_PARTS;i++)if(c->sample[i]) {
        HSD_JObj* j=fp->parts[i].joint;HSD_JObj* sample=c->sample[i];HSD_JObjReqAnim(sample,style==3?fmodf(smb_battle.tick*2.f,c->tree->frames):c->tree->frames-1);HSD_JObjAnim(sample);
        Quaternion q=sample->rotate;
        if(j->flags&JOBJ_USE_QUATERNION){Quaternion converted;EulerToQuat((Vec3*)&q,&converted);q=converted;}
        if(!isfinite(q.x)||!isfinite(q.y)||!isfinite(q.z)||((j->flags&JOBJ_USE_QUATERNION)&&!isfinite(q.w))){intact=0;continue;}
        HSD_JObjSetRotation(j,&q);changed++;
    }
    c->applied=1;
    if(style==2) {
        /* Bring the authored heavy-grip arms forward to the tail. Keep the
         * original elbow bend and every bone length; do not lift the hands
         * beside Yoshi's head as the overhead heavy-item clip normally does. */
        float lx=1,lz=0;m3d_GetLane(fp,&lx,&lz);lx*=fp->facing_dir;lz*=fp->facing_dir;
        Vec3 target={fp->cur_pos.x+lx*3.5f,fp->cur_pos.y+7,fp->cur_pos.z+lz*3.5f};
        for(unsigned side=0;side<2;side++) {
            int shoulder=smb_carry_part(fp,side?FtPart_RShoulderJA:FtPart_LShoulderJA),hand=smb_carry_part(fp,side?FtPart_RHandN:FtPart_LHandN);
            if(shoulder<0||!c->sample[shoulder])shoulder=smb_carry_part(fp,side?FtPart_RShoulderJ:FtPart_LShoulderJ);
            if(shoulder<0||hand<0||!c->sample[shoulder]){fprintf(stderr,"SMB YOSHI AIM unavailable side=%u shoulder=%d hand=%d\n",side,shoulder,hand);intact=0;continue;}
            HSD_JObj* j=fp->parts[shoulder].joint;HSD_JObj* palm=fp->parts[hand].joint;
            HSD_JObjSetupMatrix(j);HSD_JObjSetupMatrix(palm);HSD_JObjSetupMatrix(j->parent);
            Vec3 a={palm->mtx[0][3]-j->mtx[0][3],palm->mtx[1][3]-j->mtx[1][3],palm->mtx[2][3]-j->mtx[2][3]};
            Vec3 b={target.x-j->mtx[0][3],target.y-j->mtx[1][3],target.z-j->mtx[2][3]};
            float al=sqrtf(a.x*a.x+a.y*a.y+a.z*a.z),bl=sqrtf(b.x*b.x+b.y*b.y+b.z*b.z);
            if(al<.01f||bl<.01f){intact=0;continue;}
            a.x/=al;a.y/=al;a.z/=al;b.x/=bl;b.y/=bl;b.z/=bl;
            Quaternion turn={a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x,1+a.x*b.x+a.y*b.y+a.z*b.z};
            float len=sqrtf(turn.x*turn.x+turn.y*turn.y+turn.z*turn.z+turn.w*turn.w);
            if(len<.001f){intact=0;continue;}turn.x/=len;turn.y/=len;turn.z/=len;turn.w/=len;
            Mtx rotation,world,inverse,local;PSMTXQuat(rotation,&turn);PSMTXConcat(rotation,j->mtx,world);
            for(unsigned axis=0;axis<3;axis++)world[axis][3]=j->mtx[axis][3];
            if(!PSMTXInverse(j->parent->mtx,inverse)){intact=0;continue;}PSMTXConcat(inverse,world,local);
            for(unsigned col=0;col<3;col++){float scale=sqrtf(local[0][col]*local[0][col]+local[1][col]*local[1][col]+local[2][col]*local[2][col]);if(scale>.0001f)for(unsigned row=0;row<3;row++)local[row][col]/=scale;}
            Quaternion q=j->rotate;if(j->flags&JOBJ_USE_QUATERNION)MatToQuat(local,&q);else HSD_QuatLib_8037EB28(local,(Vec3*)&q);
            if(!isfinite(q.x)||!isfinite(q.y)||!isfinite(q.z)||((j->flags&JOBJ_USE_QUATERNION)&&!isfinite(q.w))){intact=0;continue;}
            HSD_JObjSetRotation(j,&q);
        }
    }
    for(unsigned i=0;i<SMB_CARRY_PARTS;i++)if(fp->parts[i].joint){HSD_JObj* j=fp->parts[i].joint;
        if(memcmp(&translations[i],&j->translate,sizeof(Vec3))||memcmp(&scales[i],&j->scale,sizeof(Vec3))||(!c->sample[i]&&memcmp(&rotations[i],&j->rotate,sizeof(Quaternion))))intact=0;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_POSE_TRACE"))fprintf(stderr,"SMB YOSHI ARMS style=%d joints=%u intact=%d head_body_unchanged=1\n",style,changed,intact);
    if(!intact){fprintf(stderr,"SMB YOSHI ARMS FAIL invariant\n");if(getenv("SMB_SMOKE"))exit(2);}
}
