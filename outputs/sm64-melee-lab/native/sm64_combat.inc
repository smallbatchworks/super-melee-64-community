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
    if(o->oAction!=6||o->oSubAction!=0)return 0;
    float low[3],high[3];if(!smb_whomp_bounds(o,low,high))return 0;
    float enter=0,leave=1,r=hit->radius*10;
    for(unsigned k=0;k<3;k++){
        float margin=r+(k==1?90:45),a=hit->start[k]*10,d=(hit->end[k]-hit->start[k])*10;
        float lo=low[k]-margin,hi=high[k]+margin;
        if(fabsf(d)<.001f){if(a<lo||a>hi)return 0;continue;}
        float t0=(lo-a)/d,t1=(hi-a)/d;if(t0>t1){float tmp=t0;t0=t1;t1=tmp;}
        enter=fmaxf(enter,t0);leave=fminf(leave,t1);if(enter>leave)return 0;
    }
    return 1;
}
/* Short-lived per-object attack messages preserve native puzzle state machines. */
static unsigned smb_pound_until[OBJECT_POOL_CAPACITY],smb_post_finished[OBJECT_POOL_CAPACITY];
static unsigned smb_eye_hit_until[OBJECT_POOL_CAPACITY];
static const BehaviorScript* smb_target_behavior[OBJECT_POOL_CAPACITY];
static unsigned smb_combat_generation=~0u;
static void smb_pound_reset(void){if(smb_combat_generation!=world_generation){smb_combat_generation=world_generation;memset(smb_pound_until,0,sizeof smb_pound_until);memset(smb_eye_hit_until,0,sizeof smb_eye_hit_until);memset(smb_post_finished,0,sizeof smb_post_finished);memset(smb_was_active,0,sizeof smb_was_active);}}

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
static void smb_host_apply_hits(void) {
    smb_pound_reset();
    smb_native_grabs();
    for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
        struct Object* object=&gObjectPool[i];
        if(!(object->activeFlags&ACTIVE_FLAG_ACTIVE)) {smb_was_active[i]=0;smb_pound_until[i]=smb_post_finished[i]=0;continue;}
        if(!smb_was_active[i]||smb_target_behavior[i]!=object->behavior){smb_target_behavior[i]=object->behavior;smb_pound_until[i]=smb_post_finished[i]=smb_eye_hit_until[i]=0;smb_bobomb_damage[i]=0;memset(smb_victims[i],0,sizeof smb_victims[i]);smb_victim_cursor[i]=0;smb_was_active[i]=1;}
        if(object==gMarioObject||smb_host_inhale_protected(object))continue;
        if(object->behavior==segmented_to_virtual(bhvEyerokHand)){smb_eyerok_receive_hits(object,i);continue;}
        if(object->behavior==segmented_to_virtual(bhvBowser)){smb_bowser_combat(object);continue;}
        if(object->behavior==segmented_to_virtual(bhvBowserBomb)){smb_bowser_attack_mine(object);continue;}
        if(object->oInteractStatus&INT_STATUS_WAS_ATTACKED)continue;
        int bobomb=object->behavior==segmented_to_virtual(bhvBobomb);
        if(bobomb&&(object->oHeldState!=HELD_FREE||object->oAction==BOBOMB_ACT_EXPLODE||
            object->oAction==BOBOMB_ACT_LAVA_DEATH||object->oAction==BOBOMB_ACT_DEATH_PLANE_DEATH))continue;
        smb_post_completion(object,i);
        int pound=smb_pound_target(object);if(smb_post_finished[i])continue;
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
            if(already||!(smb_whomp(object)?smb_whomp_touch(hit,object):smb_touch(hit,volume)))continue;
            smb_victims[i][smb_victim_cursor[i]++%8]=hit->source;
            if(pound){smb_pound_until[i]=smb_attack_clock+3;fprintf(stderr,"SMB POUND HIT source=%u object=%u projectile=%d\n",hit->source,i,!!(hit->flags&1));}
            if(type&target) {
                unsigned attack=(hit->flags&(2|32))?ATTACK_GROUND_POUND_OR_TWIRL:(hit->flags&1)?ATTACK_FAST_ATTACK:ATTACK_PUNCH;
                if(bobomb) {
                    /* Lasers can reach the fuse through repeated hits. A
                     * stronger hit reaches the same threshold immediately. */
                    const float detonation_damage=12.f;
                    smb_bobomb_damage[i]+=hit->damage;
                    if(smb_bobomb_damage[i]>=detonation_damage) {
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
                if(smb_small_breakable_box(object)&&((hit->flags&(2|32))||(snapshot.abilities&SMB_HEAVY_BOX_IMPACT)))
                    smb_box_mark_broken(object);
                if(bully)smb_bully_attack_push(object,hit);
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
