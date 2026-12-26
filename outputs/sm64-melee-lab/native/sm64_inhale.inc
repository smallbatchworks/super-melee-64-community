/* Hold real world objects apart from Mario's hands and behavior scripts. */
#include "engine/behavior_script.h"

enum SmbMealKind { SMB_MEAL_NONE, SMB_MEAL_ENEMY, SMB_MEAL_BOMB, SMB_MEAL_KOOPA, SMB_MEAL_BOX, SMB_MEAL_PENGUIN };
enum { SMB_INHALE_PULL_FRAMES=5 };
static struct {
    struct Object* object;
    const BehaviorScript* behavior;
    unsigned generation,ticks;
    enum SmbMealKind kind;
    int captured,intangible;
    Vec3f start,scale;
} smb_meal;
typedef struct {
    unsigned generation,ticks;
    enum SmbMealKind kind;
    Vec3f velocity,start;
} SmbSpitFlight;
static SmbSpitFlight smb_spit_flight[OBJECT_POOL_CAPACITY];
static unsigned smb_shell_serial;

static enum SmbMealKind smb_inhale_prey(const struct Object* object) {
    if(!(object->activeFlags&ACTIVE_FLAG_ACTIVE)||object->oHeldState!=HELD_FREE||
        object->oIntangibleTimer!=0||object->oInteractStatus&INT_STATUS_WAS_ATTACKED)return 0;
    const BehaviorScript* behavior=object->behavior;
    if(behavior==segmented_to_virtual(bhvBreakableBoxSmall)&&!object->oAction)return SMB_MEAL_BOX;
    if(behavior==segmented_to_virtual(bhvSmallPenguin)||behavior==segmented_to_virtual(bhvPenguinBaby))return SMB_MEAL_PENGUIN;
    if(behavior==segmented_to_virtual(bhvBobomb))return SMB_MEAL_BOMB;
    if(behavior==segmented_to_virtual(bhvKoopa)) {
        int type=object->oBehParams2ndByte;
        return type==KOOPA_BP_NORMAL||type==KOOPA_BP_TINY?SMB_MEAL_KOOPA:0;
    }
    if(behavior==segmented_to_virtual(bhvGoomba)&&(object->oBehParams2ndByte&GOOMBA_BP_SIZE_MASK)!=GOOMBA_SIZE_HUGE)return SMB_MEAL_ENEMY;
    return behavior==segmented_to_virtual(bhvFlyGuy)||behavior==segmented_to_virtual(bhvSnufit)?SMB_MEAL_ENEMY:0;
}
static float smb_inhale_cast(const float*,const float*,struct Surface**);
static void smb_host_inhale_mouth(float* point) {
    float offset=snapshot.kind==4?34:58;
    Vec3f center={snapshot.x*10,snapshot.y*10+(snapshot.kind==4?45:115),snapshot.z*10};
    vec3f_set(point,center[0]+offset*snapshot.facing[0],center[1],center[2]+offset*snapshot.facing[2]);
    float clear=smb_inhale_cast(center,point,NULL);
    if(clear<1) {
        clear=fmaxf(0,clear-.08f);
        point[0]=center[0]+offset*clear*snapshot.facing[0];
        point[2]=center[2]+offset*clear*snapshot.facing[2];
    }
}
static float smb_inhale_cast(const float* from,const float* to,struct Surface** surface) {
    Vec3f origin,delta,hit;
    for(int i=0;i<3;i++){origin[i]=from[i];delta[i]=to[i]-from[i];}
    struct Surface* contact=NULL;
    int camera=gCheckingSurfaceCollisionsForCamera;
    gCheckingSurfaceCollisionsForCamera=FALSE;
    find_surface_on_ray(origin,delta,&contact,hit);
    gCheckingSurfaceCollisionsForCamera=camera;
    if(surface)*surface=contact;
    return contact?smb_cam_distance(origin,hit)/fmaxf(1,smb_cam_distance(from,to)):1;
}
static float smb_host_inhale_ray(const float* from,const float* to) {
    return smb_inhale_cast(from,to,NULL);
}
static void smb_meal_position(struct Object* object,const float* point) {
    object->oPosX=object->header.gfx.pos[0]=point[0];
    object->oPosY=object->header.gfx.pos[1]=point[1];
    object->oPosZ=object->header.gfx.pos[2]=point[2];
}
static int smb_meal_live(void) {
    return smb_meal.object&&smb_meal.generation==world_generation&&
        (smb_meal.object->activeFlags&ACTIVE_FLAG_ACTIVE)&&smb_meal.object->behavior==smb_meal.behavior;
}
static int smb_host_inhale_protected(const struct Object* object) {
    if(smb_meal_live()&&object==smb_meal.object)return 1;
    const SmbSpitFlight* flight=&smb_spit_flight[object-gObjectPool];
    return flight->kind&&flight->generation==world_generation&&object->oIntangibleTimer<0;
}
static void smb_meal_restore(void) {
    if(smb_meal_live()) {
        struct Object* object=smb_meal.object;
        smb_meal_position(object,smb_meal.start);
        vec3f_copy(object->header.gfx.scale,smb_meal.scale);
        object->header.gfx.node.flags&=~GRAPH_RENDER_INVISIBLE;
        object->oIntangibleTimer=smb_meal.intangible;
    }
    smb_meal.object=NULL;
}
static void smb_host_inhale_lifecycle(struct MarioState* m) {
    if(smb_meal.object&&(!smb_meal_live()||!active||m->health<0x100||m->heldObj||
        (m->action&ACT_GROUP_MASK)==ACT_GROUP_CUTSCENE))smb_meal_restore();
}
static void smb_host_inhale_prepare(SmbInput* cmd,int eligible) {
    if(!eligible){smb_meal_restore();return;}
    if(!(snapshot.abilities&SMB_INHALE_ACTIVE)||(smb_meal.object&&smb_meal.captured))return;
    float mouth[3];smb_host_inhale_mouth(mouth);
    if(smb_meal_live()) {
        struct Object* object=smb_meal.object;
        unsigned tick=++smb_meal.ticks;
        float t=fminf(1,tick/(float)SMB_INHALE_PULL_FRAMES),blend=t*t*(3-2*t);
        Vec3f point;
        for(unsigned i=0;i<3;i++)point[i]=smb_meal.start[i]+blend*(mouth[i]-smb_meal.start[i]);
        smb_meal_position(object,point);
        for(unsigned i=0;i<3;i++)object->header.gfx.scale[i]=smb_meal.scale[i]*(1-.8f*blend);
        cmd->buttons|=0x200;
        if(tick>=SMB_INHALE_PULL_FRAMES) {
            if(smb_meal.kind==SMB_MEAL_BOX||smb_meal.kind==SMB_MEAL_PENGUIN)cmd->flags|=SMB_ENV_INHALE_SPIT_ONLY;
            else cmd->flags|=smb_meal.kind==SMB_MEAL_KOOPA?SMB_ENV_INHALE_KOOPA:SMB_ENV_INHALE_SMALL;
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_INHALE_TRACE"))
            fprintf(stderr,"SMB INHALE PULL frame=%u tick=%u prey=%d gap=%.2f\n",frames,tick,smb_meal.kind,smb_cam_distance(point,mouth));
        return;
    }
    float best_distance=snapshot.kind==4?270:315;
    struct Object* best=NULL;enum SmbMealKind capture=SMB_MEAL_NONE;
    for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
        struct Object* object=&gObjectPool[i];
        enum SmbMealKind prey=smb_inhale_prey(object);
        if(!prey)continue;
        float x=object->oPosX-snapshot.x*10,z=object->oPosZ-snapshot.z*10,distance=hypotf(x,z);
        float front=x*snapshot.facing[0]+z*snapshot.facing[2];
        if(distance>=best_distance||front<fmaxf(12,distance*.68f))continue;
        float middle=object->oPosY-object->hitboxDownOffset+object->hitboxHeight*.5f;
        if(fabsf(middle-mouth[1])>105)continue;
        float center[3]={object->oPosX,middle,object->oPosZ};
        if(smb_host_inhale_ray(mouth,center)<.999f)continue;
        best=object;capture=prey;best_distance=distance;
    }
    if(!best)return;
    smb_meal.object=best;smb_meal.behavior=best->behavior;smb_meal.kind=capture;
    smb_meal.generation=world_generation;smb_meal.ticks=smb_meal.captured=0;
    smb_meal.intangible=best->oIntangibleTimer;
    vec3f_set(smb_meal.start,best->oPosX,best->oPosY,best->oPosZ);
    vec3f_copy(smb_meal.scale,best->header.gfx.scale);
    best->oIntangibleTimer=-1;best->oInteractStatus=0;
    cmd->buttons|=0x200;
    if(getenv("SMB_SMOKE"))
        fprintf(stderr,"SMB INHALE RESERVE frame=%u kind=%u prey=%d range=%.2f\n",frames,snapshot.kind,capture,best_distance);
}

enum { SMB_SPIT_MISS, SMB_SPIT_SMALL_HIT, SMB_SPIT_SOLID_HIT };
static int smb_inhale_projectile_hit(const float* from,const float* to,struct Object* projectile,int box) {
    SmbHit hit={0};
    for(unsigned i=0;i<3;i++){hit.start[i]=from[i]*.1f;hit.end[i]=to[i]*.1f;}
    hit.radius=box?6:4;hit.damage=10;hit.flags=1;hit.kb_angle=45;hit.base=50;hit.growth=100;
    hit.source=0x60000000u|(box?(unsigned)(projectile-gObjectPool):projectile->oBehParams);
    int result=SMB_SPIT_MISS;
    for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++) {
        struct Object* victim=&gObjectPool[i];
        unsigned targets=INTERACT_BOUNCE_TOP|INTERACT_BOUNCE_TOP2|INTERACT_KOOPA|INTERACT_BREAKABLE|INTERACT_BULLY|INTERACT_MR_BLIZZARD;
        int whomp=smb_whomp(victim);
        int bully=(victim->oInteractType&INTERACT_BULLY)!=0;
        if(victim==projectile||!(victim->activeFlags&ACTIVE_FLAG_ACTIVE)||(!whomp&&victim->oIntangibleTimer)||victim->oHeldState!=HELD_FREE||
            victim->oInteractionSubtype&INT_SUBTYPE_HOLDABLE_NPC||victim->oInteractStatus&INT_STATUS_WAS_ATTACKED)continue;
        if(bully&&!smb_bully_accepts_hit(victim))continue;
        enum SmbMealKind prey=smb_inhale_prey(victim);
        if(prey==SMB_MEAL_PENGUIN||(victim->behavior==segmented_to_virtual(bhvKoopa)&&prey!=SMB_MEAL_KOOPA))continue;
        if(!whomp&&!(victim->oInteractType&targets)&&prey!=SMB_MEAL_BOMB&&prey!=SMB_MEAL_BOX)continue;
        int already=0;
        if(!box)for(unsigned seen=0;seen<8;seen++)if(smb_victims[i][seen]==hit.source)already=1;
        if(already)continue;
        if(!(whomp?smb_whomp_touch(&hit,victim):smb_touch(&hit,victim)))continue;
        if(!box)smb_victims[i][smb_victim_cursor[i]++%8]=hit.source;
        if(whomp) {
            smb_pound_reset();
            smb_pound_until[i]=smb_attack_clock+3;
        } else if(prey==SMB_MEAL_BOX) {
            smb_box_mark_broken(victim);
        } else if(prey==SMB_MEAL_BOMB) {
            victim->oAction=BOBOMB_ACT_EXPLODE;
            victim->oInteractStatus=INT_STATUS_INTERACTED|INT_STATUS_WAS_ATTACKED;
        } else if(bully) {
            smb_bully_attack_push(victim,&hit);
        } else {
            victim->oInteractStatus=INT_STATUS_INTERACTED|INT_STATUS_WAS_ATTACKED|ATTACK_FAST_ATTACK;
        }
        if(!bully)victim->oMoveAngleYaw=projectile->oMoveAngleYaw;
        int small=prey==SMB_MEAL_ENEMY||prey==SMB_MEAL_BOMB||prey==SMB_MEAL_KOOPA;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB INHALE PROJECTILE target=%u mode=%s stops=%d\n",i,
            prey==SMB_MEAL_BOX?"box":whomp?"whomp":small?"small":"large",box||!small);
        if(box||!small)return SMB_SPIT_SOLID_HIT;
        result=SMB_SPIT_SMALL_HIT;
    }
    if(embedded_actor_world_hit&&smb_npc_authoritative())for(unsigned slot=1;slot<=smb_npc_count();slot++)
        for(unsigned sub=0;sub<2;sub++)if(npc_ready[slot-1]&&embedded_actor_world_hit(slot,sub,&hit,4)>0)return SMB_SPIT_SOLID_HIT;
    return result;
}
static void smb_inhale_shell_tick(void) {
    struct Object* shell=gCurrentObject;
    float start[3]={shell->oPosX,shell->oPosY,shell->oPosZ};
    float end[3]={start[0]+shell->oVelX,start[1]+shell->oVelY,start[2]+shell->oVelZ};
    struct Surface* floor=NULL;
    float height=find_floor(end[0],start[1]+45,end[2],&floor);
    if(floor&&end[1]<=height+12&&shell->oVelY<=0){end[1]=height+12;shell->oVelY=0;}
    else shell->oVelY-=1.8f;
    struct Surface* contact=NULL;
    float clear=smb_inhale_cast(start,end,&contact);
    if(contact&&contact->normal.y>.55f&&floor&&height<=start[1]+45)clear=1;
    if(clear<1)for(unsigned i=0;i<3;i++)end[i]=start[i]+(end[i]-start[i])*fmaxf(0,clear-.02f);
    smb_meal_position(shell,end);
    shell->oFaceAngleYaw+=0x1500;
    shell->header.gfx.angle[1]=shell->oFaceAngleYaw;
    int hit=smb_inhale_projectile_hit(start,end,shell,0);
    if(clear<1||hit==SMB_SPIT_SOLID_HIT||end[1]<-11000.f) {
        spawn_mist_particles_variable(0,0,38.f);
        obj_mark_for_deletion(shell);
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB INHALE SHELL IMPACT hit=%d terrain=%d smoke=sm64\n",hit,clear<1);
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_INHALE_TRACE")&&shell->oTimer%4==0)
        fprintf(stderr,"SMB INHALE SHELL SPIN tick=%d yaw=%d xyz=%.2f,%.2f,%.2f\n",shell->oTimer,
            shell->oFaceAngleYaw,end[0],end[1],end[2]);
}
static const BehaviorScript smb_inhale_shell_behavior[]={
    ((uintptr_t)OBJ_LIST_GENACTOR<<16),
    0x08000000,0x0c000000,(uintptr_t)smb_inhale_shell_tick,0x09000000
};
static void smb_inhale_spit_shell(const float* mouth) {
    struct Object* shell=spawn_object_abs_with_rot(gMarioObject,0,MODEL_KOOPA_SHELL,smb_inhale_shell_behavior,
        mouth[0],mouth[1],mouth[2],0,atan2s(snapshot.facing[2],snapshot.facing[0]),0);
    if(!shell)return;
    shell->oBehParams=++smb_shell_serial&0x0fffffffu;
    shell->oFlags|=OBJ_FLAG_UPDATE_GFX_POS_AND_ANGLE;
    shell->oVelX=78*snapshot.facing[0];shell->oVelY=1.5f;shell->oVelZ=78*snapshot.facing[2];
    shell->oIntangibleTimer=-1;
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB INHALE SHELL kind=%u velocity=%.2f,%.2f,%.2f\n",snapshot.kind,shell->oVelX,shell->oVelY,shell->oVelZ);
}
static void smb_inhale_spit_object(struct Object* object,const float* mouth) {
    int box=smb_meal.kind==SMB_MEAL_BOX;
    SmbSpitFlight* flight=&smb_spit_flight[object-gObjectPool];
    *flight=(SmbSpitFlight){.generation=world_generation,.kind=smb_meal.kind};
    vec3f_copy(flight->start,smb_meal.start);
    smb_meal_position(object,mouth);
    vec3f_copy(object->header.gfx.scale,smb_meal.scale);
    object->header.gfx.node.flags&=~GRAPH_RENDER_INVISIBLE;
    object->oMoveAngleYaw=object->oFaceAngleYaw=atan2s(snapshot.facing[2],snapshot.facing[0]);
    object->header.gfx.angle[1]=object->oFaceAngleYaw;
    float speed=box?70:14;
    vec3f_set(flight->velocity,speed*snapshot.facing[0],box?7:2,speed*snapshot.facing[2]);
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB INHALE SPIT prey=%d object=%u speed=%.1f\n",smb_meal.kind,
        (unsigned)(object-gObjectPool),speed);
}

/* Called from the regular SM64 object update while we own its position.
 * Keep the original object, animation, behavior and quest parameters. */
int smb_host_inhale_update_object(struct Object* object) {
    if(r_block_star(object)||r_grip_frozen(object))return 1;
    if(royale.state==R_FIGHT&&!royale.mode){
        r_course_wake(object);
        if(!(object->activeFlags&ACTIVE_FLAG_ACTIVE))return 1;
    }
    if(smb_meal_live()&&object==smb_meal.object)return 1;
    SmbSpitFlight* flight=&smb_spit_flight[object-gObjectPool];
    if(!flight->kind||flight->generation!=world_generation)return 0;
    int box=flight->kind==SMB_MEAL_BOX;
    if(!(object->activeFlags&ACTIVE_FLAG_ACTIVE)||object->oIntangibleTimer>=0){flight->kind=SMB_MEAL_NONE;return 0;}
    if(box?object->behavior!=segmented_to_virtual(bhvBreakableBoxSmall):
        object->behavior!=segmented_to_virtual(bhvSmallPenguin)&&object->behavior!=segmented_to_virtual(bhvPenguinBaby)){
        flight->kind=SMB_MEAL_NONE;return 0;
    }
    Vec3f from={object->oPosX,object->oPosY,object->oPosZ},to;
    for(int i=0;i<3;i++)to[i]=from[i]+flight->velocity[i];
    float clear=smb_host_inhale_ray(from,to);
    struct Surface* floor=NULL;
    float height=find_floor(to[0],from[1]+80,to[2],&floor);
    if(box) {
        if(clear<1)for(int i=0;i<3;i++)to[i]=from[i]+(to[i]-from[i])*fmaxf(0,clear-.04f);
        smb_meal_position(object,to);
        int hit=smb_inhale_projectile_hit(from,to,object,1);
        if(hit||clear<1||(floor&&to[1]<=height)||++flight->ticks>=40) {
            /* The stock breakable box path spawns fragments, coins and sound. */
            extern void small_breakable_box_act_move(void);
            object->oForwardVel=object->oVelY=0;
            smb_box_mark_broken(object);
            flight->kind=SMB_MEAL_NONE;
            small_breakable_box_act_move();
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB INHALE BOX IMPACT hit=%d broken=%d\n",hit,
                !(object->activeFlags&ACTIVE_FLAG_ACTIVE));
        } else flight->velocity[1]-=3;
        return 1;
    }
    /* The baby gets a short, harmless hop. If the landing is a drop or a
     * wall, stop at the nearest safe floor or use its original ground spot. */
    unsigned ticks=++flight->ticks;
    if(clear<1||ticks>=7){flight->velocity[0]=flight->velocity[2]=0;to[0]=from[0];to[2]=from[2];}
    height=find_floor(to[0],from[1]+80,to[2],&floor);
    if((floor&&to[1]<=height)||ticks>=12) {
        if(floor&&fabsf(from[1]-height)<90)to[1]=height+3;
        else vec3f_copy(to,flight->start);
        smb_meal_position(object,to);
        object->oForwardVel=object->oVelX=object->oVelY=object->oVelZ=0;
        object->oIntangibleTimer=0;
        flight->kind=SMB_MEAL_NONE;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB INHALE PENGUIN LAND object=%u harmless=1 params=%08x ticks=%u\n",
            (unsigned)(object-gObjectPool),object->oBehParams,ticks);
        return 0;
    }
    smb_meal_position(object,to);
    flight->velocity[1]-=2.4f;
    return 1;
}
static void smb_inhale_bomb(struct Object* bomb,struct MarioState* m,const float* mouth) {
    extern void bobomb_act_explode(void);
    Vec3f effect={mouth[0],mouth[1]-45,mouth[2]};
    smb_meal_position(bomb,effect);
    bomb->oAction=BOBOMB_ACT_EXPLODE;bomb->oTimer=5;
    struct Object* saved=gCurrentObject;gCurrentObject=bomb;bobomb_act_explode();gCurrentObject=saved;
    /* The ordinary blast renders and plays its usual sound. Invincibility
     * keeps it from hitting the same fighter a second time. */
    if(embedded_health&&m->health>=0x100) {
        embedded_health(16,-snapshot.facing[0],-snapshot.facing[2]);
        m->invincTimer=30;
    }
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB INHALE BOMB object=%u damage=16\n",(unsigned)(bomb-gObjectPool));
}
static void smb_host_inhale_finish(struct MarioState* m) {
    if(!smb_meal_live())return;
    struct Object* object=smb_meal.object;
    if(snapshot.abilities&SMB_INHALE_CAUGHT) {
        smb_meal.captured=1;
        object->header.gfx.node.flags|=GRAPH_RENDER_INVISIBLE;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB INHALE CAUGHT kind=%u koopa=%d motion=%u prey=%d object=%u hands=%d\n",
            snapshot.kind,smb_meal.kind==SMB_MEAL_KOOPA,snapshot.motion,smb_meal.kind,
            (unsigned)(object-gObjectPool),m->heldObj==object);
    }
    if(!smb_meal.captured) {
        if(!(snapshot.abilities&SMB_INHALE_ACTIVE))smb_meal_restore();
        return;
    }
    if(snapshot.abilities&(SMB_INHALE_RELEASE|SMB_INHALE_SWALLOWED)) {
        float mouth[3];smb_host_inhale_mouth(mouth);
        if(snapshot.abilities&SMB_INHALE_RELEASE) {
            if(smb_meal.kind==SMB_MEAL_KOOPA) {
                obj_mark_for_deletion(object);smb_inhale_spit_shell(mouth);
            } else smb_inhale_spit_object(object,mouth);
        } else if(smb_meal.kind==SMB_MEAL_BOMB)smb_inhale_bomb(object,m,mouth);
        else obj_mark_for_deletion(object);
        smb_meal.object=NULL;
    } else if(!(snapshot.abilities&SMB_INHALE_OCCUPIED))smb_meal_restore();
}
