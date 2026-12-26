/* Native attack capsules -> SM64 behavior attack messages. */
#include "game/interaction.h"
#include "object_fields.h"
#include "object_constants.h"
#include "game/object_helpers.h"
#include "game/behavior_actions.h"
#include "model_ids.h"
static int smb_small_breakable_box(const struct Object* object) {
    return object->behavior==segmented_to_virtual(bhvBreakableBoxSmall);
}
static int smb_bully_accepts_hit(const struct Object* bully) {
    return bully->oIntangibleTimer>=0&&bully->oAction!=BULLY_ACT_INACTIVE&&
        bully->oAction<BULLY_ACT_LAVA_DEATH&&!(bully->oInteractStatus&INT_STATUS_INTERACTED);
}
static void smb_bully_attack_push(struct Object* bully,const SmbHit* hit) {
    /* A capsule can be stationary on contact. For a melee strike, push away
     * from the attacker. A moving projectile supplies its own direction. */
    float x=bully->oPosX-snapshot.x*10.f,z=bully->oPosZ-snapshot.z*10.f;
    SmbFighterState actor;
    if(!(hit->flags&1)&&hit->owner<SMB_ROYALE_SEATS&&embedded_actor_state&&
       !embedded_actor_state(hit->owner,hit->owner_sub,&actor)){
        x=bully->oPosX-actor.position[0]*10;z=bully->oPosZ-actor.position[2]*10;
        if(hypotf(x,z)<.001f){x=actor.facing[0];z=actor.facing[2];}
    }
    if(hit->flags&1) {
        x=hit->end[0]-hit->start[0];z=hit->end[2]-hit->start[2];
        if(hypotf(x,z)<.001f){x=bully->oPosX-hit->end[0]*10.f;z=bully->oPosZ-hit->end[2]*10.f;}
    }
    if(hypotf(x,z)<.001f){x=snapshot.facing[0];z=snapshot.facing[2];}
    bully->oMoveAngleYaw=atan2s(z,x);
    /* The behavior consumes INTERACTED to play the stumble. Its knockback
     * loop does not clear WAS_ATTACKED, so use the native victim ledger to
     * suppress duplicate hits and let the next move connect. */
    bully->oInteractStatus=INT_STATUS_INTERACTED;
    int big=bully->oBehParams2ndByte==BULLY_BP_SIZE_BIG;
    bully->oForwardVel=fminf(big?64.f:76.f,(big?12.f:16.f)+hit->damage*(big?2.2f:2.6f));
    bully->oBullyKBTimerAndMinionKOCounter=0;
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BULLY ATTACK big=%d damage=%.2f speed=%.2f yaw=%d\n",
        big,hit->damage,bully->oForwardVel,bully->oMoveAngleYaw);
}
static void smb_box_mark_broken(struct Object* object) {
    object->oInteractStatus=INT_STATUS_INTERACTED|INT_STATUS_WAS_ATTACKED|
        (smb_small_breakable_box(object)?(ATTACK_KICK_OR_TRIP|INT_STATUS_STOP_RIDING):ATTACK_GROUND_POUND_OR_TWIRL);
}
static void smb_host_heavy_box_contact(int previously_plunging) {
    if(!snapshot.grounded||(!previously_plunging&&!(snapshot.abilities&SMB_HEAVY_BOX_IMPACT)))return;
    static const float sample[9][2]={{0,0},{1,0},{-1,0},{0,1},{0,-1},
        {.707f,.707f},{-.707f,.707f},{.707f,-.707f},{-.707f,-.707f}};
    float radius=snapshot.kind==5?75:50,y=snapshot.y*10;
    for(unsigned i=0;i<sizeof sample/sizeof *sample;i++) {
        struct Surface* floor=NULL;
        float height=find_floor(snapshot.x*10+sample[i][0]*radius,y+30,snapshot.z*10+sample[i][1]*radius,&floor);
        struct Object* box=floor?floor->object:NULL;
        if(!box||fabsf(y-height)>18||box->behavior!=segmented_to_virtual(bhvBreakableBox)||
           box->oInteractStatus&INT_STATUS_WAS_ATTACKED)continue;
        smb_box_mark_broken(box);
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB HEAVY BOX kind=%u motion=%u object=%u\n",snapshot.kind,snapshot.motion,
            (unsigned)(box-gObjectPool));
    }
}
static unsigned smb_victims[OBJECT_POOL_CAPACITY][8],smb_victim_cursor[OBJECT_POOL_CAPACITY];
static unsigned char smb_was_active[OBJECT_POOL_CAPACITY];
static float smb_bobomb_damage[OBJECT_POOL_CAPACITY];
static int smb_touch(const SmbHit* hit,const struct Object* object) {
    float a[3],b[3];for(int k=0;k<3;k++){a[k]=hit->start[k]*10;b[k]=hit->end[k]*10;}
    float dx=b[0]-a[0],dy=b[1]-a[1],dz=b[2]-a[2];
    if(dx*dx+dy*dy+dz*dz>800*800){memcpy(a,b,sizeof a);dx=dy=dz=0;}
    float height=object->hurtboxHeight>0?object->hurtboxHeight:object->hitboxHeight;
    float radius=object->hurtboxRadius>0?object->hurtboxRadius:object->hitboxRadius;
    float cx=object->oPosX,cy=object->oPosY-object->hitboxDownOffset+height*.5f,cz=object->oPosZ;
    float length=dx*dx+dy*dy+dz*dz;
    float t=length>1e-6f?((cx-a[0])*dx+(cy-a[1])*dy+(cz-a[2])*dz)/length:1;
    t=fmaxf(0,fminf(t,1));float x=a[0]+t*dx-cx,z=a[2]+t*dz-cz,y=a[1]+t*dy-cy;
    float r=hit->radius*10+radius;
    return x*x+z*z<=r*r&&fabsf(y)<=height*.5f+hit->radius*10;
}
static int smb_whomp(struct Object* o){return o->behavior==segmented_to_virtual(bhvSmallWhomp)||o->behavior==segmented_to_virtual(bhvWhompKingBoss);}
/* Use the actual rotated collision slab rather than an upright cylinder at
 * the feet. Ordinary strikes/projectiles can reach its exposed back/edges. */
static int smb_whomp_bounds(struct Object* o,float* low,float* high) {
    for(unsigned k=0;k<3;k++){low[k]=1e20f;high[k]=-1e20f;}int count=0;
    for(int i=0;i<gSurfacesAllocated;i++){
#ifdef SMB_COOP_CAMPAIGN
        struct Surface* s=smb_coop_surface(i);if(!s)continue;
#else
        struct Surface* s=&sSurfacePool[i];
#endif
        if(s->object!=o)continue;count++;
        for(unsigned k=0;k<3;k++){low[k]=fminf(low[k],fminf(s->vertex1[k],fminf(s->vertex2[k],s->vertex3[k])));high[k]=fmaxf(high[k],fmaxf(s->vertex1[k],fmaxf(s->vertex2[k],s->vertex3[k])));}
    }
    return count>0;
}
static int smb_whomp_touch(const SmbHit* hit,struct Object* o) {
    int king=o->behavior==segmented_to_virtual(bhvWhompKingBoss);
    if(o->oAction>=8||(o->oAction==6&&o->oSubAction!=0)||
       (king&&(o->oHealth<=0||o->oAction==0)))return 0;
    float low[3],high[3],a0[3],a1[3];
    float enter=0,leave=1,r=hit->radius*10,scale=king?2.f:1.f;
    for(unsigned k=0;k<3;k++){a0[k]=hit->start[k]*10;a1[k]=hit->end[k]*10;}
    /* Upright slabs can be outside P1's streamed collision set. Work in
     * Whomp-local coordinates and allow for the hands, feet and face. */
    if(!o->oFaceAnglePitch){
        float sn=sins(o->oFaceAngleYaw),cs=coss(o->oFaceAngleYaw);
        for(int p=0;p<2;p++){
            float* v=p?a1:a0;float dx=v[0]-o->oPosX,dz=v[2]-o->oPosZ;
            v[0]=cs*dx-sn*dz;v[1]-=o->oPosY;v[2]=sn*dx+cs*dz;
        }
        low[0]=-165*scale;high[0]=165*scale;
        low[1]=0;high[1]=445*scale;low[2]=-110*scale;high[2]=45*scale;
    }else{
        float reach=scale*540+r+95;
        if(fminf(a0[0],a1[0])>o->oPosX+reach||fmaxf(a0[0],a1[0])<o->oPosX-reach||
           fminf(a0[2],a1[2])>o->oPosZ+reach||fmaxf(a0[2],a1[2])<o->oPosZ-reach||
           !smb_whomp_bounds(o,low,high))return 0;
    }
    for(unsigned k=0;k<3;k++){
        float margin=r+(k==1?90:62),a=a0[k],d=a1[k]-a0[k];
        float lo=low[k]-margin,hi=high[k]+margin;
        if(fabsf(d)<.001f){if(a<lo||a>hi)return 0;continue;}
        float t0=(lo-a)/d,t1=(hi-a)/d;if(t0>t1){float tmp=t0;t0=t1;t1=tmp;}
        enter=fmaxf(enter,t0);leave=fminf(leave,t1);if(enter>leave)return 0;
    }
    return 1;
}
/* Short-lived per-object attack messages preserve native puzzle state machines. */
static unsigned smb_whomp_until[OBJECT_POOL_CAPACITY];
static unsigned smb_pound_until[OBJECT_POOL_CAPACITY],smb_post_finished[OBJECT_POOL_CAPACITY];
static unsigned smb_eye_hit_until[OBJECT_POOL_CAPACITY];
static const BehaviorScript* smb_target_behavior[OBJECT_POOL_CAPACITY];
static unsigned smb_combat_generation=~0u;
static void smb_pound_reset(void){if(smb_combat_generation!=world_generation){smb_combat_generation=world_generation;memset(smb_whomp_until,0,sizeof smb_whomp_until);memset(smb_pound_until,0,sizeof smb_pound_until);memset(smb_eye_hit_until,0,sizeof smb_eye_hit_until);memset(smb_post_finished,0,sizeof smb_post_finished);memset(smb_was_active,0,sizeof smb_was_active);}}

int smb_host_eyerok_active(void) {
    return embedded_step!=NULL;
}

int smb_host_eyerok_eye_hit(struct Object* hand) {
    smb_pound_reset();
    unsigned i=(unsigned)(hand-gObjectPool);
    if(i>=OBJECT_POOL_CAPACITY)return 0;
    unsigned until=smb_eye_hit_until[i];
    smb_eye_hit_until[i]=0;
    return until&&(int)(until-smb_attack_clock)>=0;
}

static void smb_eyerok_receive_hits(struct Object* hand,unsigned i) {
    if(hand->oAction!=EYEROK_HAND_ACT_SHOW_EYE||hand->oAnimState>=3)return;
    if(smb_eye_hit_until[i]&&(int)(smb_eye_hit_until[i]-smb_attack_clock)>=0)return;
    float sx=sins(hand->oFaceAngleYaw),sz=coss(hand->oFaceAngleYaw);
    struct Object eye={0};
    eye.oPosX=hand->oPosX+145*sx;eye.oPosZ=hand->oPosZ+145*sz;
    eye.oPosY=hand->oPosY+25;eye.hitboxHeight=275;eye.hitboxRadius=155;
    for(unsigned h=0;h<snapshot.hit_count;h++) {
        const SmbHit* hit=&snapshot.hit[h];
        if(hit->flags&16||hit->damage<=0||!isfinite(hit->radius)||hit->radius<=0)continue;
        int used=0;
        for(unsigned v=0;v<8;v++)if(smb_victims[i][v]==hit->source)used=1;
        float front=(hit->end[0]*10-hand->oPosX)*sx+(hit->end[2]*10-hand->oPosZ)*sz;
        int contact=smb_touch(hit,&eye);
        if(getenv("SMB_SMOKE")&&getenv("SMB_EYEROK_TRACE"))fprintf(stderr,
            "SMB EYEROK AIM root=%.1f,%.1f,%.1f eye=%.1f,%.1f,%.1f hit=%.1f,%.1f,%.1f front=%.1f contact=%d used=%d\n",
            snapshot.x*10,snapshot.y*10,snapshot.z*10,eye.oPosX,eye.oPosY,eye.oPosZ,
            hit->end[0]*10,hit->end[1]*10,hit->end[2]*10,front,contact,used);
        if(used||front<18||!contact)continue;
        smb_victims[i][smb_victim_cursor[i]++%8]=hit->source;
        smb_eye_hit_until[i]=smb_attack_clock+3;
        float point[3]={eye.oPosX*.1f,(eye.oPosY+125)*.1f,eye.oPosZ*.1f};
        if(embedded_impact)embedded_impact(hit->source,hit->index,point);
        if((hit->flags&1)&&embedded_contact)embedded_contact(hit->source);
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB EYEROK EYE hand=%u health=%d source=%u\n",i,hand->oHealth,hit->source);
        break;
    }
}

static int smb_pound_target(struct Object* o) {
    const BehaviorScript* b=o->behavior;
    return b==segmented_to_virtual(bhvWoodenPost)||b==segmented_to_virtual(bhvBlueCoinSwitch)||
        b==segmented_to_virtual(bhvWaterLevelPillar)||b==segmented_to_virtual(bhvThiTinyIslandTop)||
        b==segmented_to_virtual(bhvDorrie)||b==segmented_to_virtual(bhvSmallWhomp)||b==segmented_to_virtual(bhvWhompKingBoss);
}
int smb_host_pound_pending(struct Object* object) {
    smb_pound_reset();
    if(!embedded_step||!object||object<&gObjectPool[0]||object>=&gObjectPool[OBJECT_POOL_CAPACITY])return 0;
    unsigned i=(unsigned)(object-gObjectPool);return smb_pound_until[i]&&(int)(smb_pound_until[i]-smb_attack_clock)>=0;
}
int smb_host_pound_object(struct Object* object) {
    smb_pound_reset();
    if(!embedded_step||!object||object<&gObjectPool[0]||object>=&gObjectPool[OBJECT_POOL_CAPACITY])return 0;
    unsigned i=(unsigned)(object-gObjectPool);
    if(smb_pound_until[i]&&(int)(smb_pound_until[i]-smb_attack_clock)>=0){smb_pound_until[i]=0;return 1;}
    smb_pound_until[i]=0;return 0;
}
int smb_host_metal_switch(struct Object* object) {
    struct MarioState* m=gMarioState;
    return embedded_step&&active&&m&&m->health>=0x100&&(m->flags&MARIO_METAL_CAP)&&
        snapshot.grounded&&m->floor&&m->floor->object==object&&fabsf(m->pos[1]-m->floorHeight)<6.f;
}
static void smb_post_completion(struct Object* object,unsigned i) {
    if(object->behavior!=segmented_to_virtual(bhvWoodenPost)||object->oWoodenPostOffsetY> -190.f)return;
    if(!smb_post_finished[i]) {
        struct Object* saved=gCurrentObject;float y=object->oPosY;gCurrentObject=object;object->oPosY=object->oHomeY+70;
        spawn_triangle_break_particles(18,MODEL_DIRT_ANIMATION,.5f,0);spawn_mist_particles_variable(0,0,46.f);
        object->oPosY=y;gCurrentObject=saved;smb_post_finished[i]=1;
        fprintf(stderr,"SMB POUND POST broken=1 native_release=%d offset=%.1f\n",object->parentObj==object,object->oWoodenPostOffsetY);
    }
    /* Keep the invisible anchor allocated for the original Chomp cutscene. */
    object->header.gfx.node.flags|=GRAPH_RENDER_INVISIBLE;object->oCollisionDistance=0;
}
void smb_host_wooden_feedback(struct Object* object) {
    smb_pound_reset();
    if(embedded_step&&object>=&gObjectPool[0]&&object<&gObjectPool[OBJECT_POOL_CAPACITY])smb_post_completion(object,(unsigned)(object-gObjectPool));
}
static void smb_native_grabs(void) {
    if(native_grab_target||(snapshot.abilities&(SMB_INHALE_ACTIVE|SMB_INHALE_OCCUPIED)))return;
    for(unsigned h=0;h<snapshot.hit_count;h++) {
        const SmbHit* grab=&snapshot.hit[h];if(!(grab->flags&16))continue;
        for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
            struct Object* object=&gObjectPool[i];
            if(!(object->activeFlags&ACTIVE_FLAG_ACTIVE)||object==gMarioObject)continue;
            int tail=object->behavior==segmented_to_virtual(bhvBowserTailAnchor);
            struct Object* target=tail?object->parentObj:object;
            if(!tail&&(!(object->oInteractType&INTERACT_GRABBABLE)||object->oIntangibleTimer<0))continue;
            if(!tail&&object->behavior==segmented_to_virtual(bhvBowser))continue;
            if(target->oHeldState!=HELD_FREE||target->oInteractionSubtype&INT_SUBTYPE_NOT_GRABBABLE)continue;
            if(!smb_touch(grab,object))continue;
            if(tail) {
                s16 angle=(s16)(gMarioState->faceAngle[1]-target->oMoveAngleYaw);
                if(angle< -0x5555||angle>0x5555||target->oAction==19)continue;
                target->oIntangibleTimer=0;
            }
            native_grab_target=target;
            fprintf(stderr,"SMB NATIVE GRAB object=%u tail=%d capsule=%u\n",i,tail,h);
            return;
        }
    }
}
#include "sm64_bowser.inc"
/* Royale seats have independent bodies but SM64 has a single Mario carry
 * slot. Bind a caught world object to the actual fighter, not the camera
 * proxy. Let the object's own behavior take over again on release. */
typedef struct {
    struct Object* obj;
    const BehaviorScript* behavior;
    unsigned generation,start,source,sub,buttons;
    float yaw,spin,percent;
    int tail;
} SmbWorldGrip;

/* Course encounters use the stage's own objects, with independent combat
 * credit. A fighter on another floor cannot wake or attract a boss. */
typedef struct {
    struct Object* actor;
    const BehaviorScript* behavior;
    unsigned kind,last,cooldown,source,thrower;
    float hp;
} RCourseBoss;
static RCourseBoss r_course_boss[8];
static void r_notice(const char*);
static int r_boss_type(struct Object* obj){
    const void* b=obj->behavior;
    if(b==segmented_to_virtual(bhvKingBobomb))return 1;
    if(b==segmented_to_virtual(bhvWhompKingBoss))return 2;
    if(b==segmented_to_virtual(bhvBigBully)||b==segmented_to_virtual(bhvBigChillBully)||
       b==segmented_to_virtual(bhvBigBullyWithMinions))return 3;
    if(b==segmented_to_virtual(bhvBalconyBigBoo)||b==segmented_to_virtual(bhvGhostHuntBigBoo)||
       b==segmented_to_virtual(bhvMerryGoRoundBigBoo))return 4;
    if(b==segmented_to_virtual(bhvWigglerHead))return 5;
    if(b==segmented_to_virtual(bhvEyerokBoss))return 6;
    return 0;
}
static int r_boss_live(RCourseBoss* b){
    return b->actor&&(b->actor->activeFlags&ACTIVE_FLAG_ACTIVE)&&b->actor->behavior==b->behavior;
}
static void r_boss_point(struct Object* o,float p[3]){
    p[0]=.1f*o->oPosX;p[1]=.1f*o->oPosY;p[2]=.1f*o->oPosZ;
}
static void r_course_reward(RCourseBoss* b,unsigned seat){
    struct Object* obj=b->actor;
    if(seat<8&&(royale.alive&(1u<<seat))){
        RoyaleFighter* p=&royale.p[seat];
        p->turbo_until=(p->turbo_until>royale.tick?p->turbo_until:royale.tick)+5400;
        float amount=fminf(100,fmaxf(0,300-p->hp));
        p->hp+=amount;p->healed+=amount;p->flash=royale.tick+36;
        char text[96];snprintf(text,sizeof text,"%s   /   BOSS KO    +%.0f HP    TURBO +3:00",p->name,amount);
        r_notice(text);
        play_sound(SOUND_MENU_STAR_SOUND,gDefaultSoundArgs);
        fprintf(stderr,"SMB COURSE BOSS defeated=%u seat=%u hp=%.1f turbo=%u\n",b->kind,seat,p->hp,p->turbo_until-royale.tick);
    }
    for(int i=0;i<OBJECT_POOL_CAPACITY;i++){
        struct Object* child=&gObjectPool[i];
        if(child->parentObj==obj&&child!=obj)child->activeFlags=ACTIVE_FLAG_DEACTIVATED;
    }
    obj->activeFlags=ACTIVE_FLAG_DEACTIVATED;
    memset(b,0,sizeof *b);
}
static void r_course_wake(struct Object* obj){
    if(royale.mode!=R_COURSE||royale.state!=R_FIGHT)return;
    unsigned kind=r_boss_type(obj);
    if(!kind||!obj->oTimer||!(obj->activeFlags&ACTIVE_FLAG_ACTIVE))return;
    RCourseBoss* free_slot=NULL,*b=NULL;
    for(int j=0;j<8;j++){
        RCourseBoss* a=&r_course_boss[j];
        if(!r_boss_live(a)){free_slot=a;continue;}
        if(a->actor==obj)b=a;
    }
    float q[3];r_boss_point(obj,q);
    int in_range=0;
    for(int i=0;i<8;i++)if(royale.alive&(1u<<i)){
        float* p=royale.p[i].xyz;
        if(fabsf(p[1]-q[1])<36&&hypotf(p[0]-q[0],p[2]-q[2])<105){in_range=1;break;}
    }
    if(!b){
        if(!in_range||!free_slot)return;
        b=free_slot;
        *b=(RCourseBoss){.actor=obj,.behavior=obj->behavior,.kind=kind,.hp=kind==6?95:kind==3?48:65,.thrower=99};
        r_notice("COURSE BOSS    /    +100 HP    TURBO +3:00");
        fprintf(stderr,"SMB COURSE BOSS active=%u tick=%u\n",kind,royale.tick);
    }
    if(obj->oHeldState!=HELD_FREE)return;
    if(kind==1){
        if(obj->oAction==7||(obj->oAction==6&&b->thrower<8)){
            if(b->thrower<8){b->hp-=24;b->last=b->thrower+1;b->thrower=99;}
            if(b->hp<=0||obj->oAction==7){r_course_reward(b,b->last-1);return;}
        }
        if(!obj->oAction){b->thrower=99;obj->oAction=2;obj->oHealth=3;obj->oFlags|=OBJ_FLAG_HOLDABLE;}
    }else if(kind==2&&!obj->oAction){
        obj->oHealth=3;obj->oAction=2;
    }else if(kind==3){
        if(obj->oAction==BULLY_ACT_LAVA_DEATH||obj->oAction==BULLY_ACT_DEATH_PLANE_DEATH){
            if(b->last&&royale.tick<b->cooldown+120)r_course_reward(b,b->last-1);
            return;
        }
        if(in_range&&obj->oAction==BULLY_ACT_PATROL)obj->oAction=BULLY_ACT_CHASE_MARIO;
    }else if(kind==4&&in_range&&!obj->oAction&&obj->oOpacity>0)obj->oAction=1;
    else if(kind==5)obj->oWigglerTextStatus=WIGGLER_TEXT_STATUS_COMPLETED_DIALOG;
    else if(kind==6){
        if(obj->oAction==EYEROK_BOSS_ACT_SLEEP)obj->oAction=EYEROK_BOSS_ACT_WAKE_UP;
        if(obj->oAction==EYEROK_BOSS_ACT_SHOW_INTRO_TEXT)obj->oAction=EYEROK_BOSS_ACT_FIGHT;
    }
}
static int r_course_strike(struct Object* obj){
    if(royale.state!=R_FIGHT||royale.mode!=R_COURSE)return 0;
    int eye=obj->behavior==segmented_to_virtual(bhvEyerokHand);
    if(!eye&&!r_boss_type(obj))return 0;
    for(int k=0;k<8;k++){
        RCourseBoss* b=&r_course_boss[k];
        if(b->actor!=(eye?obj->parentObj:obj)||!r_boss_live(b))continue;
        if((b->kind==6&&!eye)||royale.tick<b->cooldown||obj->oHeldState!=HELD_FREE)return 1;
        for(unsigned j=0;j<snapshot.hit_count;j++){
            SmbHit* h=&snapshot.hit[j];unsigned n=h->owner;
            if(n>=8||!(royale.alive&(1u<<n))||(h->flags&16)||!(h->damage>0)||!(h->radius>0))continue;
            if(h->source&&b->source==h->source&&b->last==n+1&&royale.tick<b->cooldown+10)continue;
            struct Object volume=*obj;
            volume.hurtboxRadius=fminf(200,fmaxf(100,obj->hitboxRadius));
            volume.hurtboxHeight=fminf(360,fmaxf(180,obj->hitboxHeight));
            if(!smb_touch(h,&volume))continue;
            float damage=fminf(b->hp,fminf(24,h->damage));
            royale.p[n].boss_damage+=damage;b->hp-=damage;b->last=n+1;
            b->source=h->source;b->cooldown=royale.tick+9;
            if(embedded_impact)embedded_impact(h->source,h->index,h->end);
            if(b->hp<=0){r_course_reward(b,n);return 1;}
            if(b->kind==3)obj->oInteractStatus|=INT_STATUS_INTERACTED|INT_STATUS_WAS_ATTACKED|ATTACK_PUNCH;
            return 1;
        }
        return 1;
    }
    return 0;
}

static SmbWorldGrip r_grip[SMB_ROYALE_SEATS];
static int r_grip_valid(const SmbWorldGrip* g){
    return g->obj&&g->generation==world_generation&&
        (g->obj->activeFlags&ACTIVE_FLAG_ACTIVE)&&g->behavior==g->obj->behavior&&g->obj->oHeldState==HELD_HELD;
}
static int r_grip_frozen(struct Object* obj){
    if(!royale.state||obj->oHeldState!=HELD_HELD)return 0;
    for(int n=0;n<SMB_ROYALE_SEATS;n++)
        if(r_grip[n].obj==obj&&r_grip_valid(&r_grip[n]))return 1;
    return 0;
}
static void r_grip_end(unsigned n,int toss){
    SmbWorldGrip* g=&r_grip[n];
    if(r_grip_valid(g)){
        struct Object* obj=g->obj;
        obj->oMoveAngleYaw=obj->oFaceAngleYaw=atan2s(cosf(g->yaw),sinf(g->yaw));
        obj->oInteractStatus=0;obj->oIntangibleTimer=0;obj->oMoveFlags=0;
        if(toss)for(int j=0;j<8;j++)if(r_course_boss[j].actor==obj)r_course_boss[j].thrower=n;
        obj->oHeldState=toss?HELD_THROWN:HELD_DROPPED;
        if(!g->tail){
            obj->header.gfx.node.flags&=~GRAPH_RENDER_INVISIBLE;
            obj->oVelX=obj->oVelY=obj->oVelZ=0;
            obj->oIntangibleTimer=4;
        }
        if(g->tail){
            /* The stock launch helper first teleports Bowser to Mario.
             * Enter the same airborne action at the real thrower's tail. */
            float force=toss?fminf(112,52+fabsf(g->spin)*215):12;
            obj->oHeldState=HELD_FREE;obj->oIntangibleTimer=-1;
            obj->oBowserUnk10E=0;obj->oAction=1;obj->oSubAction=obj->oTimer=0;
            obj->oForwardVel=force*.94f;obj->oVelY=force*.342f;
            if(obj->prevObj){obj->prevObj->oAction=1;obj->prevObj->oTimer=obj->prevObj->oSubAction=0;}
        }
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB WORLD RELEASE seat=%u throw=%d bowser=%d speed=%.1f\n",n,toss,g->tail,obj->oForwardVel);
    }
    memset(g,0,sizeof *g);
}
static void r_grip_pose(SmbWorldGrip* g,const SmbFighterState* s){
    struct Object* obj=g->obj;
    float dist=g->tail?322:fminf(155,fmaxf(72,45+obj->hitboxRadius*.62f));
    obj->oPosX=s->position[0]*10+sinf(g->yaw)*dist;
    obj->oPosZ=s->position[2]*10+cosf(g->yaw)*dist;
    obj->oPosY=s->position[1]*10+(g->tail?86:fmaxf(28,105-obj->hitboxHeight*.35f));
    obj->oVelX=obj->oVelY=obj->oVelZ=obj->oForwardVel=0;
    obj->header.gfx.node.flags&=~GRAPH_RENDER_INVISIBLE;
    obj->oFaceAngleYaw=obj->oMoveAngleYaw=atan2s(cosf(g->yaw),sinf(g->yaw));
    obj->header.gfx.pos[0]=obj->oPosX;obj->header.gfx.pos[1]=obj->oPosY+obj->oGraphYOffset;obj->header.gfx.pos[2]=obj->oPosZ;
    obj->header.gfx.angle[1]=obj->oFaceAngleYaw;
}
static void r_grips_tick(void){
    for(unsigned n=0;n<SMB_ROYALE_SEATS;n++){
        SmbWorldGrip* g=&r_grip[n];if(!g->obj)continue;
        SmbFighterState s;
        if(!r_grip_valid(g)||!(royale.alive&(1u<<n))||royale.p[n].hp<=0||
           embedded_actor_state(n,g->sub,&s)||s.percent>g->percent+.01f){
            r_grip_end(n,0);continue;
        }
        unsigned age=royale.tick-g->start;
        SmbInput* pad=&battle.pad[n];
        unsigned press=pad->buttons&~g->buttons;g->buttons=pad->buttons;
        int human=(royale.people&(1u<<n))!=0;
        float dx=pad->stick_x,dz=-pad->stick_y;
        if(g->tail&&!human){dx=sinf(g->yaw+.34f);dz=cosf(g->yaw+.34f);}
        if(hypotf(dx,dz)>.38f){
            float turn=atan2f(dx,dz)-g->yaw;
            turn=atan2f(sinf(turn),cosf(turn));
            g->yaw+=fminf(.36f,fmaxf(-.36f,turn));
            g->spin=fminf(.30f,g->spin*.92f+.12f*fminf(.36f,fabsf(turn)));
        }else g->spin*=.93f;
        r_grip_pose(g,&s);
        if(g->behavior==segmented_to_virtual(bhvBobomb)){
            g->obj->oBobombFuseLit=1;
            if(++g->obj->oBobombFuseTimer>=150){r_grip_end(n,0);continue;}
        }
        pad->flags=0;pad->magic=g->tail?0x5441494cu:0;
        if(g->tail)pad->platform_yaw=g->yaw;
        pad->buttons=0;pad->look_x=pad->look_y=0;
        pad->stick_x=g->tail?0:dx*.45f;
        pad->stick_y=g->tail?0:-dz*.45f;
        if((age>2&&(press&0x310))||(!human&&age>=(g->tail?27:14))||age>=(g->tail?160:90))r_grip_end(n,1);
        else if(press&0x20)r_grip_end(n,0);
    }
}
static void r_world_grabs(void){
    for(unsigned h=0;h<snapshot.hit_count;h++){
        const SmbHit* hit=&snapshot.hit[h];unsigned n=hit->owner;
        if(!(hit->flags&16)||n>=SMB_ROYALE_SEATS||!(royale.alive&(1u<<n))||
           r_grip[n].obj||!(hit->radius>0))continue;
        SmbFighterState s;
        if(embedded_actor_state(n,hit->owner_sub,&s))continue;
        struct Object* best=NULL;float nearest=1e9f;int boss=0;
        for(int i=0;i<OBJECT_POOL_CAPACITY;i++){
            struct Object* o=&gObjectPool[i];
            if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||o==gMarioObject)continue;
            int tail=o->behavior==segmented_to_virtual(bhvBowserTailAnchor);
            struct Object* t=tail?o->parentObj:o;
            if(!t||!(t->activeFlags&ACTIVE_FLAG_ACTIVE)||t->oHeldState!=HELD_FREE||
                (t->oInteractionSubtype&(INT_SUBTYPE_NOT_GRABBABLE|INT_SUBTYPE_HOLDABLE_NPC)))continue;
            if(tail){
                if(royale.state!=R_BOSS||t->behavior!=segmented_to_virtual(bhvBowser)||
                   !smb_bowser_vulnerable(t)||t->oAction==19||o->oAction==1)continue;
                float dot=(s.position[0]*10-t->oPosX)*sins(t->oMoveAngleYaw)+(s.position[2]*10-t->oPosZ)*coss(t->oMoveAngleYaw);
                if(dot>=-35)continue;
            }else if(!(t->oInteractType&INTERACT_GRABBABLE)||!(t->oFlags&OBJ_FLAG_HOLDABLE)||
                     t->oIntangibleTimer!=0||t->behavior==segmented_to_virtual(bhvBowser)||
                     (t->behavior==segmented_to_virtual(bhvChuckya)&&t->oAction==2)||
                     (t->behavior==segmented_to_virtual(bhvBobomb)&&t->oAction==BOBOMB_ACT_EXPLODE))continue;
            if(smb_host_inhale_protected(t))continue;
            if(!tail){
                float dx=t->oPosX-s.position[0]*10,dz=t->oPosZ-s.position[2]*10;
                if(dx*s.facing[0]+dz*s.facing[2]<-20||hypotf(dx,dz)>180+t->hitboxRadius)continue;
            }
            SmbHit grab=*hit;
            grab.radius+=tail?5.f:2.4f;
            if(!smb_touch(&grab,o)){
                if(!tail)continue;
                /* The animated tail node can lag the boss by one geometry pass. */
                struct Object rear={0};
                rear.oPosX=t->oPosX-234*sins(t->oMoveAngleYaw);
                rear.oPosZ=t->oPosZ-234*coss(t->oMoveAngleYaw);
                rear.oPosY=t->oPosY;
                rear.hitboxRadius=126;rear.hitboxHeight=192;
                if(!smb_touch(&grab,&rear))continue;
            }
            float d=hypotf(o->oPosX-s.position[0]*10,o->oPosZ-s.position[2]*10);
            if(d<nearest){nearest=d;best=t;boss=tail;}
        }
        if(!best)continue;
        SmbWorldGrip* g=&r_grip[n];
        *g=(SmbWorldGrip){.obj=best,.behavior=best->behavior,.generation=world_generation,.start=royale.tick,
            .sub=hit->owner_sub,.source=hit->source,.buttons=battle.pad[n].buttons,.percent=s.percent,.tail=boss,
            .yaw=atan2f(s.facing[0],s.facing[2])};
        best->oHeldState=HELD_HELD;best->oInteractStatus=0;best->oIntangibleTimer=-1;
        best->oForwardVel=best->oVelY=0;
        if(boss){
            g->yaw=atan2f(best->oPosX-10*s.position[0],best->oPosZ-10*s.position[2]);
            smb_bowser.push=smb_bowser.up=0;smb_bowser.mine=0;
            best->oBowserUnkF4&=~0x20000;
            play_sound(SOUND_OBJ_BOWSER_TAIL_PICKUP,best->header.gfx.cameraToObject);
        }
        r_grip_pose(g,&s);
        battle.pad[n]=(SmbInput){0};
        fprintf(stderr,"SMB ROYALE GRAB seat=%u tail=%d chuckya=%d tick=%u\n",n,boss,best->behavior==segmented_to_virtual(bhvChuckya),royale.tick);
    }
}

static void smb_host_apply_hits(void) {
    smb_pound_reset();
    if(!royale.state||royale.state==R_FIGHT)smb_box_jump_contacts();
    if(!royale.state)smb_native_grabs();
    else if(royale.state==R_FIGHT||royale.state==R_BOSS)r_world_grabs();
    for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
        struct Object* object=&gObjectPool[i];
        if(!(object->activeFlags&ACTIVE_FLAG_ACTIVE)) {smb_was_active[i]=0;smb_pound_until[i]=smb_post_finished[i]=0;continue;}
        if(!smb_was_active[i]||smb_target_behavior[i]!=object->behavior){smb_target_behavior[i]=object->behavior;smb_whomp_until[i]=0;smb_pound_until[i]=smb_post_finished[i]=smb_eye_hit_until[i]=0;smb_bobomb_damage[i]=0;memset(smb_victims[i],0,sizeof smb_victims[i]);smb_victim_cursor[i]=0;smb_was_active[i]=1;}
        /* The cap has already spawned when the box enters its hidden wait.
         * Hold it there for this match, without touching the course save. */
        if(royale.state==R_FIGHT&&object->behavior==segmented_to_virtual(bhvExclamationBox)&&
           (unsigned)object->oBehParams2ndByte<3&&object->oAction==5){object->oTimer=0;continue;}
        if(object==gMarioObject||smb_host_inhale_protected(object)||r_grip_frozen(object))continue;
        if(r_course_strike(object))continue;
        if(object->behavior==segmented_to_virtual(bhvEyerokHand)){smb_eyerok_receive_hits(object,i);continue;}
        if(object->behavior==segmented_to_virtual(bhvBowser)){if(!royale.state||royale.state==R_BOSS)smb_bowser_combat(object);continue;}
        if(object->behavior==segmented_to_virtual(bhvBowserBomb)){if(!royale.state||royale.state==R_BOSS)smb_bowser_attack_mine(object);continue;}
        if(object->oInteractStatus&INT_STATUS_WAS_ATTACKED)continue;
        int bobomb=object->behavior==segmented_to_virtual(bhvBobomb);
        if(bobomb&&(object->oHeldState!=HELD_FREE||object->oAction==BOBOMB_ACT_EXPLODE||
            object->oAction==BOBOMB_ACT_LAVA_DEATH||object->oAction==BOBOMB_ACT_DEATH_PLANE_DEATH))continue;
        smb_post_completion(object,i);
        int pound=smb_pound_target(object);if(smb_post_finished[i])continue;
        int slab=smb_whomp(object);
        if(slab&&smb_attack_clock<smb_whomp_until[i])continue;
        unsigned type=object->oInteractType;
        int bully=(type&INTERACT_BULLY)!=0;
        if(bully&&!smb_bully_accepts_hit(object))continue;
        unsigned target=INTERACT_BOUNCE_TOP|INTERACT_BOUNCE_TOP2|INTERACT_HIT_FROM_BELOW|INTERACT_BREAKABLE|INTERACT_BULLY|INTERACT_KOOPA|INTERACT_MR_BLIZZARD|INTERACT_GRABBABLE;
        if(!pound&&!(type&(target|INTERACT_DOOR|INTERACT_WARP_DOOR)))continue;
        if(object->oInteractionSubtype&INT_SUBTYPE_HOLDABLE_NPC)continue;
        for(unsigned h=0;h<snapshot.hit_count;h++) {
            const SmbHit* hit=&snapshot.hit[h];if((hit->flags&16)||hit->damage<=0||hit->radius<=0||!isfinite(hit->radius))continue;
            if(!pound&&!(type&target)&&!(hit->flags&1))continue;
            int already=0;for(int v=0;v<8;v++)if(smb_victims[i][v]==hit->source)already=1;
            struct Object bounds;
            const struct Object* volume=object;
            if(pound&&(object->behavior==segmented_to_virtual(bhvWoodenPost)||object->hitboxRadius<=0||object->hitboxHeight<=0)) {
                bounds=*object;bounds.hurtboxRadius=0;bounds.hurtboxHeight=0;
                bounds.hitboxRadius=100;
                bounds.hitboxHeight=object->behavior==segmented_to_virtual(bhvWoodenPost)?250:100;volume=&bounds;
                if(object->behavior==segmented_to_virtual(bhvWoodenPost)) {
                    /* The model sinks but standing attacks remain reachable.
                     * Keep its original horizontal footprint and above-ground
                     * strike height; never extend the target underground. */
                    float bottom=fmaxf(object->oPosY,object->oHomeY);
                    bounds.oPosY=bottom;bounds.hitboxDownOffset=0;
                    bounds.hitboxHeight=250;
                }
            }
            if(pound&&object->behavior==segmented_to_virtual(bhvWoodenPost)&&getenv("SMB_SMOKE")&&getenv("SMB_POST_TRACE"))fprintf(stderr,"SMB POST CAPSULE source=%u offset=%.1f start=%.1f,%.1f,%.1f end=%.1f,%.1f,%.1f radius=%.1f bounds=%.1f,%.1f touch=%d used=%d\n",hit->source,object->oWoodenPostOffsetY,hit->start[0]*10,hit->start[1]*10,hit->start[2]*10,hit->end[0]*10,hit->end[1]*10,hit->end[2]*10,hit->radius*10,volume->oPosY,volume->hitboxHeight,smb_touch(hit,volume),already);
            if(already||!(slab?smb_whomp_touch(hit,object):smb_touch(hit,volume)))continue;
            smb_victims[i][smb_victim_cursor[i]++%8]=hit->source;
            if(pound){smb_pound_until[i]=smb_attack_clock+3;fprintf(stderr,"SMB POUND HIT source=%u object=%u projectile=%d\n",hit->source,i,!!(hit->flags&1));}
            if(slab){
                /* Feed a single hit through the native shake, coins, dialogue
                 * and death handler, including when struck during a charge. */
                smb_whomp_until[i]=smb_attack_clock+20;
                object->oAction=6;object->oSubAction=object->oTimer=0;
                object->oVelY=object->oForwardVel=0;
                break;
            }
            if(type&target) {
                unsigned attack=(hit->flags&(2|32))?ATTACK_GROUND_POUND_OR_TWIRL:(hit->flags&1)?ATTACK_FAST_ATTACK:ATTACK_PUNCH;
                if(bobomb) {
                    /* Lasers can reach the fuse through repeated hits. A
                     * stronger hit reaches the same threshold immediately. */
                    const float detonation_damage=12.f;
                    smb_bobomb_damage[i]+=hit->damage;
                    if(smb_bobomb_damage[i]>=detonation_damage) {
                        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BOBOMB explode source=%x damage=%.1f\n",hit->source,smb_bobomb_damage[i]);
                        object->oBobombFuseLit=1;
                        object->oAction=BOBOMB_ACT_EXPLODE;
                        object->oTimer=0;
                        object->oInteractStatus=0;
                    } else if(!(hit->flags&1)) {
                        object->oInteractStatus=INT_STATUS_INTERACTED|INT_STATUS_WAS_ATTACKED|attack;
                    }
                    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BOBOMB DAMAGE object=%u damage=%.2f total=%.2f explode=%d\n",
                        i,hit->damage,smb_bobomb_damage[i],object->oAction==BOBOMB_ACT_EXPLODE);
                } else object->oInteractStatus=INT_STATUS_INTERACTED|INT_STATUS_WAS_ATTACKED|attack;
                if(smb_small_breakable_box(object)&&((hit->flags&(2|32))||((hit->flags&1)&&hit->damage>=12)||(snapshot.abilities&SMB_HEAVY_BOX_IMPACT)))
                    smb_box_mark_broken(object);
                if(bully)smb_bully_attack_push(object,hit);
                else if(object->behavior==segmented_to_virtual(bhvChuckya)&&object->oAction==0){
                    /* Chuckya ignores the generic attack status. Keep the
                     * five-coin defeat exclusive to the native thrown state. */
                    float dx=hit->end[0]-hit->start[0],dz=hit->end[2]-hit->start[2];
                    SmbFighterState a;
                    if(!(hit->flags&1)&&embedded_actor_state&&hit->owner<SMB_ROYALE_SEATS&&
                       !embedded_actor_state(hit->owner,hit->owner_sub,&a)){
                        dx=object->oPosX*.1f-a.position[0];dz=object->oPosZ*.1f-a.position[2];
                    }
                    object->oMoveAngleYaw=atan2s(dz,dx);
                    object->oForwardVel=fminf(40,12+1.4f*hit->damage);
                    object->oVelY=fminf(18,4+.6f*hit->damage);
                }
                else object->oMoveAngleYaw=atan2s(hit->end[2]-hit->start[2],hit->end[0]-hit->start[0]);
                if(embedded_impact) {
                    float point[3]={object->oPosX*.1f,(object->oPosY+object->hitboxHeight*.5f)*.1f,object->oPosZ*.1f};
                    embedded_impact(hit->source,hit->index,point);
                }
                fprintf(stderr,"SMB WORLD HIT tick=%u source=%u flags=%u kind=%u damage=%.2f object=%u type=%08x\n",sequence,hit->source,hit->flags,hit->kind,hit->damage,i,type);
            }
            if((hit->flags&1)&&embedded_contact)embedded_contact(hit->source);
            break;
        }
    }
}
