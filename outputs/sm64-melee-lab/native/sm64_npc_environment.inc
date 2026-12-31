/* Course CPUs have no hidden Mario objects. Resolve only hostile world
 * contacts here; pickups, doors, stars and save progression belong to humans. */
#include "object_fields.h"
#include "object_constants.h"
#include "behavior_data.h"
#include "model_ids.h"
#include "game/object_helpers.h"
static struct {
    unsigned dead,hit_until,lava_until,last_reset,life,kind,initialized;
    float quicksand;
} npc_environment[SMB_ROYALE_SEATS][2];
static unsigned npc_environment_scene=~0u;
static int smb_npc_environment_dead(unsigned slot) {
    return slot>=1&&slot<=3&&npc_environment[slot][0].dead;
}
static void smb_npc_environment_kill(unsigned slot,unsigned sub,const char* reason) {
    if((royale.state?slot>=SMB_ROYALE_SEATS:(slot<1||slot>3))||sub>1||!smb_npc_authoritative()||npc_environment[slot][sub].dead)return;
    if(sub&&embedded_actor_world_ko&&embedded_actor_world_ko(slot,sub)<=0)return;
    npc_environment[slot][sub].dead=1;
    fprintf(stderr,"SMB NPC ENVIRONMENT KO slot=%u sub=%u reason=%s ledger=%u\n",slot,sub,reason?reason:"world",!sub);
}
static SmbHit smb_npc_environment_hit(float damage,unsigned element,unsigned angle,unsigned base) {
    SmbHit hit={0};hit.damage=damage;hit.element=element;hit.kb_angle=angle;
    hit.growth=100;hit.base=base;hit.radius=1;hit.severity=1;hit.sound=1;return hit;
}
/* Some flames deal damage through Mario's burning action and therefore
 * advertise zero damage on the object itself. */
static float smb_world_flame_damage(const struct Object* flame) {
    return fmaxf(1.f,flame->oDamageOrCoinValue)*8.f;
}
/* Anchors belong to Bowser, but his flames and shock waves are separate
 * hazards. Idle body contact is safe in front. The native pass owns the rear. */
static int smb_bowser_attacking(const struct Object* o){
    return (o->oAction==7&&fabsf(o->oForwardVel)>12)||
           ((o->oAction==2||o->oAction==13||o->oAction==17)&&o->oVelY<-8);
}
int smb_host_passive_bowser(struct Object* o){
    if(!embedded_step||!o)return 0;
    if(o->behavior==segmented_to_virtual(bhvBowserBodyAnchor))o=o->parentObj;
    return o&&o->behavior==segmented_to_virtual(bhvBowser)&&(royale.state||!smb_bowser_attacking(o));
}
static unsigned grab_startup[SMB_ROYALE_SEATS];
static unsigned shell_until[SMB_ROYALE_SEATS][2],shell_strike[SMB_ROYALE_SEATS][2];
/* Resolve body touches after both native combat steps. A real attack can
 * therefore win the collision on its first active frame. */
static struct { unsigned object; SmbHit hit; } r_contacts[SMB_ROYALE_SEATS][2];
static void smb_royale_contacts(void){
    for(unsigned i=0;i<SMB_ROYALE_SEATS;i++)for(unsigned sub=0;sub<2;sub++){
        typeof(r_contacts[0][0])* c=&r_contacts[i][sub];
        if(!c->object)continue;
        struct Object* o=&gObjectPool[c->object-1];
        c->object=0;
        if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||o->oHeldState!=HELD_FREE||
           (o->oInteractStatus&INT_STATUS_WAS_ATTACKED)||
           ((o->oInteractType&INTERACT_BULLY)&&(o->oInteractStatus&INT_STATUS_INTERACTED)))continue;
        int hit=embedded_actor_world_hit(i,sub,&c->hit,4);
        if(hit>0)npc_environment[i][sub].hit_until=frames+30;
        if(hit==1)o->oInteractStatus|=INT_STATUS_INTERACTED|INT_STATUS_ATTACKED_MARIO;
    }
}
static void smb_shell_hit(unsigned slot,unsigned sub,struct Object* boss,int strike){
    if(!embedded_actor_world_hit||slot>=SMB_ROYALE_SEATS||sub>=2)return;
    int recent=frames<shell_until[slot][sub];
    if(recent&&(!strike||shell_strike[slot][sub]))return;
    SmbHit tap=smb_npc_environment_hit(strike?(recent?5:7):2,0,55,strike?24:12);
    tap.growth=18;tap.source=0x76000000u|slot;
    tap.start[0]=tap.end[0]=boss->oPosX*.1f;
    tap.start[1]=tap.end[1]=boss->oPosY*.1f+12;
    tap.start[2]=tap.end[2]=boss->oPosZ*.1f;
    if(embedded_actor_world_hit(slot,sub,&tap,1)>0){
        shell_until[slot][sub]=frames+24;shell_strike[slot][sub]=strike;
    }
}
/* A rising fighter can hit the underside before SM64 observes its
 * proxy. Sweep the head through both native updates, even if the second
 * one cancelled vertical speed against a solid box. */
static void smb_box_jump_contacts(void){
    static struct {unsigned seq,scene;float y,vy;} previous[SMB_ROYALE_SEATS][2];
    if(!embedded_actor_state)return;
    for(unsigned n=0;n<(royale.state?SMB_ROYALE_SEATS:1+smb_npc_count());n++){
        if(royale.state&&!(royale.alive&(1u<<n)))continue;
        for(unsigned sub=0;sub<2;sub++){
            SmbFighterState s;
            if(embedded_actor_state(n,sub,&s))continue;
            typeof(previous[0][0])* prev=&previous[n][sub];
            float y=s.position[1]*10,vy=s.velocity[1]*10,from=prev->y;
            int rising=prev->seq+1==sequence&&prev->scene==world_generation&&
                (prev->vy>0||vy>0)&&y>=from-5&&y-from<140&&!s.grounded;
            float reach=fmaxf(y,from+fmaxf(0,prev->vy));
            prev->seq=sequence;prev->scene=world_generation;prev->y=y;prev->vy=vy;
            if(!rising)continue;
            for(unsigned i=0;i<OBJECT_POOL_CAPACITY;i++){
                struct Object* obj=&gObjectPool[i];
                if(!(obj->activeFlags&ACTIVE_FLAG_ACTIVE)||obj->behavior!=segmented_to_virtual(bhvExclamationBox)||
                   obj->oAction!=2||obj->oIntangibleTimer!=0||obj->oTimer==0||
                   (obj->oInteractStatus&INT_STATUS_WAS_ATTACKED))continue;
                float bottom=obj->oPosY-obj->hitboxDownOffset;
                if(bottom<from+80||bottom>reach+165||
                   hypotf(s.position[0]*10-obj->oPosX,s.position[2]*10-obj->oPosZ)>obj->hitboxRadius+32)continue;
                obj->oInteractStatus=INT_STATUS_INTERACTED|INT_STATUS_WAS_ATTACKED|ATTACK_FROM_BELOW;
                if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BOX JUMP seat=%u kind=%d height=%.1f\n",n,obj->oBehParams2ndByte,bottom-y);
                break;
            }
        }
    }
}
static void smb_host_npc_environment(struct MarioState* player) {
    (void)player;
    if(!smb_npc_authoritative()||!embedded_actor_state||!embedded_actor_world_hit)return;
    unsigned scene=((unsigned)gCurrLevelNum<<16)|((unsigned)gCurrAreaIndex<<8)|(unsigned)gCurrActNum;
    if(scene!=npc_environment_scene|| (royale.state&&royale.tick<=2)){memset(grab_startup,0,sizeof grab_startup);memset(shell_until,0,sizeof shell_until);memset(npc_environment,0,sizeof npc_environment);npc_environment_scene=scene;}
    static unsigned last_frame=~0u;if(last_frame==frames)return;last_frame=frames;
    for(unsigned slot=0;slot<(royale.state?SMB_ROYALE_SEATS:4);slot++)for(unsigned sub=0;sub<2;sub++) {
        unsigned i=royale.state||!slot?0:slot-1;
        if(royale.state?!(royale.alive&(1u<<slot)):(slot&&(slot>smb_npc_count()||!npc_ready[i]||(encounter_defeated&(1u<<i)))))continue;
        SmbFighterState state={0};if(embedded_actor_state(slot,sub,&state))continue;
        /* Probe from above the permanent center, even if a capture already
         * displaced the fighter past the ordinary floor search window. */
        if(embedded_actor_deck&&(gCurrLevelNum==LEVEL_BOWSER_1||gCurrLevelNum==LEVEL_BOWSER_2||gCurrLevelNum==LEVEL_BOWSER_3)){
            float px=10*state.position[0],pz=10*state.position[2],py=10*state.position[1];
            int tilted=gCurrLevelNum==LEVEL_BOWSER_2;
            float deck=tilted?1229.f:307.f;
            if(px*px+pz*pz<1000000.f&&py<deck+(tilted?900.f:20.f)){
                struct Surface* surface=NULL;
                float y=find_floor(px,deck+1000.f,pz,&surface);
                if(surface&&surface->type!=SURFACE_DEATH_PLANE&&surface->type!=SURFACE_BURNING&&
                   fabsf(y-deck)<(tilted?900.f:20.f)&&py<y-2.5f&&embedded_actor_deck(slot,sub,y*.1f)){
                    state.position[1]=y*.1f;
                    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB DECK corrected seat=%u y=%.2f floor=%.2f\n",slot,py,y);
                }
            }
        }
        if(gCurrLevelNum==LEVEL_BOWSER_3&&state.grounded){
            static unsigned wave_hit[8][2];
            for(int j=0;j<OBJECT_POOL_CAPACITY;j++){
                struct Object* w=&gObjectPool[j];
                if(!(w->activeFlags&ACTIVE_FLAG_ACTIVE)||w->behavior!=segmented_to_virtual(bhvBowserShockWave)||w->oTimer>=70)continue;
                float r=w->oBowserShockWaveUnkF4;
                float dx=state.position[0]*10-w->oPosX,dz=state.position[2]*10-w->oPosZ;
                float d=hypotf(dx,dz);
                if(!((d>1.9f*r&&d<2.4f*r)||(d>4*r&&d<4.8f*r))||fabsf(state.position[1]*10-w->oPosY)>120)continue;
                if(wave_hit[slot][sub]&&gGlobalTimer-wave_hit[slot][sub]<20)continue;
                SmbHit h=smb_npc_environment_hit(6,0,60,24);h.source=j+1;h.radius=10;
                memcpy(h.start,state.position,12);h.start[0]-=dx/d*3;h.start[2]-=dz/d*3;memcpy(h.end,h.start,12);
                if(embedded_actor_world_hit(slot,sub,&h,4)>0)wave_hit[slot][sub]=gGlobalTimer;
            }
        }
        typeof(npc_environment[0][0])* env=&npc_environment[slot][sub];
        if(!env->initialized||env->last_reset!=npc_last_reset[i]||env->life!=npc_ko_serial[i]||env->kind!=state.kind) {
            memset(env,0,sizeof *env);env->initialized=1;env->last_reset=npc_last_reset[i];env->life=npc_ko_serial[i];env->kind=state.kind;
        }
        if(env->dead)continue;
        float x=state.position[0]*10,y=state.position[1]*10,z=state.position[2]*10;
        /* P1 Adventure already has SM64 collision. Only add passive shell
         * contact there. Avoid another object-pool scan on ordinary stages. */
        int arena=gCurrLevelNum==LEVEL_BOWSER_1||gCurrLevelNum==LEVEL_BOWSER_2||gCurrLevelNum==LEVEL_BOWSER_3;
        if(royale.state&&(battle.pad[slot].buttons&0x10)&&!grab_startup[slot])grab_startup[slot]=frames+10;
        if(!(battle.pad[slot].buttons&0x10)&&frames>=grab_startup[slot])grab_startup[slot]=0;
        int reaching=royale.state&&frames<grab_startup[slot];
        if(!reaching&&arena&&(!royale.state||royale.state==R_BOSS))for(int j=0;j<OBJECT_POOL_CAPACITY;j++){
            struct Object* boss=&gObjectPool[j];
            if(!(boss->activeFlags&ACTIVE_FLAG_ACTIVE)||boss->behavior!=segmented_to_virtual(bhvBowser)||
               boss->oAction==4||boss->oHeldState!=HELD_FREE||boss->oOpacity<100||smb_bowser_attacking(boss))continue;
            float dx=x-boss->oPosX,dz=z-boss->oPosZ,dy=y-boss->oPosY;
            float dot=dx*sins(boss->oFaceAngleYaw)+dz*coss(boss->oFaceAngleYaw);
            if(royale.state==R_BOSS&&dot>=-32&&dy>=-30&&dy<258&&hypotf(dx,dz)<186)
                smb_shell_hit(slot,sub,boss,0);
            else if(dot<-32&&dy>=-68&&dy<325&&hypotf(dx+93*sins(boss->oFaceAngleYaw),dz+93*coss(boss->oFaceAngleYaw))<241)
                smb_shell_hit(slot,sub,boss,0);
            break;
        }
        if(!royale.state&&!slot)continue;
        if(find_poison_gas_level(x,z)>y+80&&frames>=env->hit_until) {
            SmbHit gas=smb_npc_environment_hit(2,0,80,10);memcpy(gas.start,state.position,12);memcpy(gas.end,state.position,12);
            if(embedded_actor_world_hit(slot,sub,&gas,1)>0)env->hit_until=frames+30;
        }
        struct Surface* floor=NULL;float floor_y=find_floor(x,y+100,z,&floor);
        int touching=floor&&y<=floor_y+40&&y>=floor_y-80;
        if(touching&&(floor->type==SURFACE_DEATH_PLANE||floor->type==SURFACE_INSTANT_QUICKSAND||floor->type==SURFACE_INSTANT_MOVING_QUICKSAND)) {
            smb_npc_environment_kill(slot,sub,"fatal_floor");continue;
        }
        if(touching&&(floor->type==SURFACE_DEEP_QUICKSAND||floor->type==SURFACE_DEEP_MOVING_QUICKSAND)&&state.grounded) {
            env->quicksand+=1.f;
            if(env->quicksand>=160){smb_npc_environment_kill(slot,sub,"deep_quicksand");continue;}
        } else env->quicksand=0;
        if(touching&&floor->type==SURFACE_BURNING&&state.velocity[1]<=.1f&&frames>=env->lava_until) {
            SmbHit hit=smb_npc_environment_hit(24,1,80,70);hit.source=0x70000000u|floor->type;
            memcpy(hit.start,state.position,sizeof hit.start);memcpy(hit.end,state.position,sizeof hit.end);
            unsigned flags=3|(smb_snowman_burning_water(floor)?SMB_ACTOR_COLD_WATER_BOUNCE:0);
            if(embedded_actor_world_hit(slot,sub,&hit,flags)>0){env->lava_until=frames+45;env->hit_until=frames+15;}
        }
        if(!royale.state&&frames<env->hit_until)continue;
        for(unsigned object_index=0;object_index<OBJECT_POOL_CAPACITY;object_index++) {
            struct Object* object=&gObjectPool[object_index];
            if(royale.state==R_FIGHT&&gCurrLevelNum==LEVEL_WDW&&(object->activeFlags&ACTIVE_FLAG_ACTIVE)){
                if(object->behavior==segmented_to_virtual(bhvWaterLevelDiamond)){
                    extern s16 gWDWWaterLevelChanging;
                    if(object->oAction==1&&!gWDWWaterLevelChanging&&fabsf(y+65-object->oPosY)<131&&
                       hypotf(x-object->oPosX,z-object->oPosZ)<115){
                        object->oAction=2;gWDWWaterLevelChanging=1;
                    }
                    continue;
                }
                if(object->behavior==segmented_to_virtual(bhvHeaveHoThrowMario)&&frames>=env->hit_until&&
                   state.velocity[1]<=.15f&&fabsf(y-object->oPosY)<104&&hypotf(x-object->oPosX,z-object->oPosZ)<111){
                    SmbHit flip=smb_npc_environment_hit(4,0,88,78);
                    flip.source=object_index+1;flip.growth=20;
                    memcpy(flip.start,state.position,12);memcpy(flip.end,state.position,12);
                    if(embedded_actor_world_hit(slot,sub,&flip,1)>0){
                        env->hit_until=frames+36;
                        play_sound(SOUND_OBJ_HEAVEHO_TOSSED,object->header.gfx.cameraToObject);
                        if(object->parentObj)object->parentObj->oAction=2;
                    }
                    continue;
                }
            }
            if(!(object->activeFlags&ACTIVE_FLAG_ACTIVE)||object->oIntangibleTimer!=0||object->oHeldState!=HELD_FREE||
               (object->oInteractStatus&(INT_STATUS_WAS_ATTACKED|INT_STATUS_ATTACKED_MARIO)))continue;
            if(royale.state&&royale.state!=R_BOSS&&
               (object->behavior==segmented_to_virtual(bhvBowser)||
                object->behavior==segmented_to_virtual(bhvBowserBodyAnchor)||
                object->behavior==segmented_to_virtual(bhvBowserTailAnchor)))continue;
            if(object->behavior==segmented_to_virtual(bhvBowserTailAnchor)||smb_host_passive_bowser(object)){
                if(royale.state!=R_BOSS||!object->parentObj||object->behavior!=segmented_to_virtual(bhvBowserBodyAnchor)||
                   !smb_bowser_attacking(object->parentObj))continue;
            }
            unsigned type=object->oInteractType;
            if(royale.state==R_FIGHT&&(type&(INTERACT_BOUNCE_TOP|INTERACT_BOUNCE_TOP2|INTERACT_KOOPA|INTERACT_MR_BLIZZARD))&&
               !(object->oInteractionSubtype&INT_SUBTYPE_HOLDABLE_NPC)&&object->hitboxHeight>0){
                float top=object->oPosY-object->hitboxDownOffset+object->hitboxHeight;
                float range=object->hitboxRadius+42;
                float dx=x-object->oPosX,dz=z-object->oPosZ;
                int stomp=!state.grounded&&state.velocity[1]<-.12f&&y>=top-45+20*state.velocity[1]&&y<=top+25;
                int dash=state.grounded&&hypotf(state.velocity[0],state.velocity[2])>=1.5f&&
                    dx*state.velocity[0]+dz*state.velocity[2]<0&&y<=top&&y+125>top-object->hitboxHeight;
                if((stomp||dash)&&dx*dx+dz*dz<range*range){
                    object->oInteractStatus=INT_STATUS_INTERACTED|INT_STATUS_WAS_ATTACKED|(stomp?ATTACK_FROM_ABOVE:ATTACK_FAST_ATTACK);
                    if(stomp){
                        SmbHit bounce=smb_npc_environment_hit(0,0,90,0);
                        bounce.source=object_index+1;
                        embedded_actor_world_hit(slot,sub,&bounce,3);
                    }
                    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB ROYALE physical slot=%u stomp=%d object=%u\n",slot,stomp,object_index);
                    continue;
                }
            }
            /* Level caps belong to whoever touches them, even with item
             * drops off. The proxy must not pick them up a second time. */
            if(royale.state==R_FIGHT&&(type&INTERACT_CAP)&&!(object->oInteractStatus&INT_STATUS_INTERACTED)){
                int metal=object->behavior==segmented_to_virtual(bhvMetalCap);
                float bottom=object->oPosY-object->hitboxDownOffset;
                if((metal||object->behavior==segmented_to_virtual(bhvVanishCap))&&
                   y<bottom+object->hitboxHeight&&y+150>bottom&&
                   hypotf(x-object->oPosX,z-object->oPosZ)<=object->hitboxRadius+45){
                    if(metal)battle.metal_pickup|=1u<<slot;
                    else battle.vanish_pickup|=1u<<slot;
                    object->oInteractStatus|=INT_STATUS_INTERACTED;
                    play_sound(SOUND_MENU_STAR_SOUND,object->header.gfx.cameraToObject);
                }
                continue;
            }
            if(royale.state&&(type&INTERACT_COIN)&&!(object->oInteractStatus&INT_STATUS_INTERACTED)){
                float bottom=object->oPosY-object->hitboxDownOffset;
                if(object->oDamageOrCoinValue>0&&y<bottom+object->hitboxHeight&&y+150>bottom&&
                   hypotf(x-object->oPosX,z-object->oPosZ)<=object->hitboxRadius+45){
                    RoyaleFighter* fighter=&royale.p[slot];
                    float old_hp=fighter->hp;
                    fighter->hp=fminf(r_cap_hp,fighter->hp+5.f*object->oDamageOrCoinValue);
                    fighter->healed+=fighter->hp-old_hp;
                    fighter->air[sub].heal+=256.f*object->oDamageOrCoinValue;
                    fighter->flash=royale.tick+18;
                    r_earn(slot,object->oDamageOrCoinValue,object->behavior==segmented_to_virtual(bhvRedCoin),0);
                    object->oInteractStatus|=INT_STATUS_INTERACTED;
                    play_sound(SOUND_GENERAL_COIN,object->header.gfx.cameraToObject);
                }
                continue;
            }
            if(frames<env->hit_until)continue;
            unsigned hostile=INTERACT_DAMAGE|INTERACT_BOUNCE_TOP|INTERACT_BOUNCE_TOP2|INTERACT_HIT_FROM_BELOW|
                INTERACT_MR_BLIZZARD|INTERACT_SNUFIT_BULLET|INTERACT_SHOCK|INTERACT_FLAME|
                INTERACT_KOOPA|INTERACT_CLAM_OR_BUBBA|INTERACT_BULLY|INTERACT_TORNADO|INTERACT_STRONG_WIND|INTERACT_WHIRLPOOL;
            if((reaching&&(type&INTERACT_GRABBABLE))||
               (object->behavior==segmented_to_virtual(bhvChuckya)&&object->oAction==2))continue;
            if(!(type&hostile)&&!((type&INTERACT_GRABBABLE)&&(object->oInteractionSubtype&INT_SUBTYPE_GRABS_MARIO)))continue;
            if(object->oInteractionSubtype&INT_SUBTYPE_HOLDABLE_NPC)continue;
            float radius=object->hitboxRadius,height=object->hitboxHeight,bottom=object->oPosY-object->hitboxDownOffset;
            if(radius<=0||height<=0||hypotf(x-object->oPosX,z-object->oPosZ)>radius+400||y<bottom-400||y>bottom+height+400)continue;
            if((type&INTERACT_FLAME)&&find_water_level(x,z)>y+50)continue;
            if((type&INTERACT_WHIRLPOOL)||((type&INTERACT_CLAM_OR_BUBBA)&&(object->oInteractionSubtype&INT_SUBTYPE_EATS_MARIO))) {
                /* Eating needs a real contact before a fatal world KO. */
                SmbHit touch=smb_npc_environment_hit(0,0,45,0);touch.source=object_index+1;
                touch.start[0]=touch.end[0]=object->oPosX*.1f;touch.start[2]=touch.end[2]=object->oPosZ*.1f;
                touch.start[1]=bottom*.1f;touch.end[1]=(bottom+height)*.1f;touch.radius=radius*.1f;
                if(embedded_actor_world_hit(slot,sub,&touch,12)>0){smb_npc_environment_kill(slot,sub,(type&INTERACT_WHIRLPOOL)?"whirlpool":"eaten");break;}
                continue;
            }
            float damage=(type&INTERACT_FLAME)?smb_world_flame_damage(object):fmaxf(0,object->oDamageOrCoinValue)*8;
            if(damage==0&&!(type&(INTERACT_BULLY|INTERACT_TORNADO|INTERACT_STRONG_WIND|INTERACT_GRABBABLE)))continue;
            SmbHit hit=smb_npc_environment_hit(damage,(type&INTERACT_FLAME)?1:(type&INTERACT_SHOCK)?2:0,(type&INTERACT_TORNADO)?80:45,
                (object->oInteractionSubtype&INT_SUBTYPE_BIG_KNOCKBACK)?90:(type&INTERACT_BULLY)?45:60);
            hit.source=object_index+1;hit.start[0]=hit.end[0]=object->oPosX*.1f;hit.start[2]=hit.end[2]=object->oPosZ*.1f;
            hit.start[1]=bottom*.1f;hit.end[1]=(bottom+height)*.1f;hit.radius=radius*.1f;
            if(royale.state==R_FIGHT&&(type&(INTERACT_BOUNCE_TOP|INTERACT_BOUNCE_TOP2|INTERACT_KOOPA|
               INTERACT_BULLY|INTERACT_MR_BLIZZARD|INTERACT_GRABBABLE|INTERACT_HIT_FROM_BELOW))){
                if(embedded_actor_world_hit(slot,sub,&hit,12)>0){
                    r_contacts[slot][sub].object=object_index+1;
                    r_contacts[slot][sub].hit=hit;
                    break;
                }
                continue;
            }
            int result=embedded_actor_world_hit(slot,sub,&hit,4);
            if(result>0) {
                env->hit_until=frames+30;
                if(result==1)object->oInteractStatus|=INT_STATUS_INTERACTED|INT_STATUS_ATTACKED_MARIO;
                fprintf(stderr,"SMB NPC ENVIRONMENT OBJECT slot=%u sub=%u object=%u type=%08x damage=%.2f result=%d cooldown=30\n",slot,sub,object_index,type,damage,result);break;
            }
        }
    }
}
/* A real SM64 Goomba is held against a live native CPU, proving that contact
 * uses its hurt capsules and cannot repeatedly drain damage every frame. */
static void smb_host_npc_lava_test(struct MarioState* m) {
    static unsigned phase,entered,bounced;static float lava_y;
    if(gCurrLevelNum!=LEVEL_LLL) {
        if(!phase){extern void initiate_warp(s16,s16,s16,s32);initiate_warp(LEVEL_LLL,1,0x0a,0);active=0;phase=1;}
        return;
    }
    if(!entered){entered=frames;return;}
    if(phase<2&&frames-entered>10&&active&&embedded_actor_state) {
        float point[3]={0};int found=0;
        for(unsigned i=0;i<(unsigned)gSurfacesAllocated&&!found;i++) {
#ifdef SMB_COOP_CAMPAIGN
            struct Surface* triangle=smb_coop_surface(i);
#else
            struct Surface* triangle=&sSurfacePool[i];
#endif
            if(!triangle||triangle->type!=SURFACE_BURNING||triangle->normal.y<.7f)continue;
            const float weights[4][3]={{.333333f,.333333f,.333334f},{.6f,.2f,.2f},{.2f,.6f,.2f},{.2f,.2f,.6f}};
            for(unsigned sample=0;sample<4&&!found;sample++) {
                float x=triangle->vertex1[0]*weights[sample][0]+triangle->vertex2[0]*weights[sample][1]+triangle->vertex3[0]*weights[sample][2];
                float y=triangle->vertex1[1]*weights[sample][0]+triangle->vertex2[1]*weights[sample][1]+triangle->vertex3[1]*weights[sample][2];
                float z=triangle->vertex1[2]*weights[sample][0]+triangle->vertex2[2]*weights[sample][1]+triangle->vertex3[2]*weights[sample][2];
                struct Surface* floor=NULL;float fy=find_floor(x,y+100,z,&floor);
                if(!floor||floor->type!=SURFACE_BURNING||fabsf(fy-y)>5)continue;
                struct Surface* ceiling=NULL;float cy=find_ceil(x,fy+20,z,&ceiling);if(ceiling&&cy-fy<800)continue;
                point[0]=x*.1f;point[1]=(fy+15)*.1f;point[2]=z*.1f;lava_y=fy;found=1;
            }
        }
        if(!found)return;
        SmbEncounter roster={0};roster.character[0]=0;
        if(embedded_encounter(1,&roster))return;
        manual_npcs=1;manual_course=gCurrCourseNum;manual_level=gCurrLevelNum;
        encounter_count=1;encounter_defeated=0;encounter_next_wave=0;SDL_setenv("SMB_CPU_COUNT","1",1);
        SmbNpc cpu;embedded_npc_configure(1,1,.1f);if(embedded_npc(1,point,&cpu))return;
        npc_ready[0]=1;npc_pending[0]=0;npc_last_reset[0]=frames;smb_npc_water_reset(1);phase=2;
        fprintf(stderr,"SMB NPC ENV TEST LAVA FLOOR level=%d type=%u x=%.2f y=%.2f z=%.2f\n",gCurrLevelNum,SURFACE_BURNING,point[0]*10,lava_y,point[2]*10);
    }
    if(phase==2||phase==3) {
        SmbFighterState cpu;int live=!embedded_actor_state(1,0,&cpu)&&npc_ready[0]&&!(encounter_defeated&1);
        if(phase==2&&live&&cpu.percent>=24&&cpu.velocity[1]>0) {
            bounced=frames;phase=3;
            fprintf(stderr,"SMB NPC ENV TEST LAVA BOUNCE pass=1 percent=%.2f vy=%.3f live=1\n",cpu.percent,cpu.velocity[1]);
        }
        if(phase==3&&frames-bounced>=12) {
            int pass=live&&cpu.percent>=24&&cpu.position[1]*10>lava_y+80;
            fprintf(stderr,"SMB NPC ENV TEST LAVA SURVIVES pass=%d live=%d percent=%.2f height=%.2f frames=%u\n",pass,live,live?cpu.percent:0,live?cpu.position[1]*10-lava_y:0,frames-bounced);phase=4;
        }
    }
    (void)m;
}
static void smb_host_npc_environment_test(struct MarioState* m) {
    if(!getenv("SMB_SMOKE")||!getenv("SMB_SCENARIO"))return;
    const char* test=getenv("SMB_SCENARIO");if(!strcmp(test,"npc-lava")){smb_host_npc_lava_test(m);return;}
    if(strcmp(test,"npc-environment"))return;
    static unsigned phase,first_frame;static float first_percent;static struct Object* goomba;
    if(!phase&&frames>=20&&active&&embedded_encounter&&embedded_npc&&embedded_actor_state) {
        SmbEncounter roster={0};roster.character[0]=14;
        if(embedded_encounter(1,&roster))return;
        manual_npcs=1;manual_course=gCurrCourseNum;manual_level=gCurrLevelNum;
        encounter_count=1;encounter_defeated=0;encounter_next_wave=0;SDL_setenv("SMB_CPU_COUNT","1",1);
        float point[3]={m->pos[0]*.1f,m->pos[1]*.1f+1,m->pos[2]*.1f-25};SmbNpc cpu;
        embedded_npc_configure(1,1,.1f);if(embedded_npc(1,point,&cpu))return;
        npc_ready[0]=1;npc_last_reset[0]=frames;smb_npc_water_reset(1);
        goomba=spawn_object_abs_with_rot(gMarioObject,0,MODEL_GOOMBA,bhvGoomba,point[0]*10,point[1]*10,point[2]*10,0,0,0);
        if(!goomba)return;goomba->parentObj=goomba;phase=1;
    }
    if(phase==1||phase==2) {
        SmbFighterState cpu;if(embedded_actor_state(1,0,&cpu))return;
        goomba->oPosX=cpu.position[0]*10;goomba->oPosY=cpu.position[1]*10;goomba->oPosZ=cpu.position[2]*10;
        goomba->oIntangibleTimer=0;goomba->oInteractStatus=0;
        if(phase==1&&cpu.percent>0){first_frame=frames;first_percent=cpu.percent;phase=2;}
        if(phase==2&&frames-first_frame>=20) {
            fprintf(stderr,"SMB NPC ENV TEST GOOMBA pass=%d cooldown_pass=%d percent=%.2f after=%.2f frames=%u\n",first_percent>=8,fabsf(cpu.percent-first_percent)<.01f,first_percent,cpu.percent,frames-first_frame);
            goomba->activeFlags=ACTIVE_FLAG_DEACTIVATED;phase=3;
        }
    }
}
