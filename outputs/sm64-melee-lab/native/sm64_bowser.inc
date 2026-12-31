/* The original behavior still owns throws, mines, falling and the defeat
 * cutscene. The unused Bowser raw field carries stamina in quarter-HP units
 * so the existing full-object Co-op sync carries the same boss state. */
#ifdef SMB_COOP_CAMPAIGN
#include "pc/network/sync_object.h"
#endif
#define oSmbBowserStamina OBJECT_FIELD_U32(0x30)
enum { SMB_BOSS_READY=0x10000,SMB_BOSS_MELEE_PHASE=0x20000,SMB_BOSS_MELEE_KO=0x40000 };
enum { SMB_BOSS_DEFAULT=0,SMB_BOSS_RETURN=2,SMB_BOSS_DEAD=4,SMB_BOSS_SHELL=12 };
typedef struct {unsigned hp,breaks;float weight;} SmbBowserTuning;
static const SmbBowserTuning smb_bowser_tuning[]={
    {110,1,.975f}, {180,1,1.092f}, {285,2,1.219f}
};
static struct {
    struct Object* object;
    unsigned generation,next_hit;
    uint32_t source[16][8],contact[16][8],next_source[16];
    float push,up;
    s16 yaw;
    int mine;
} smb_bowser;

static int smb_bowser_tier(void) {
    if(gCurrLevelNum==LEVEL_BOWSER_1)return 0;
    if(gCurrLevelNum==LEVEL_BOWSER_2)return 1;
    if(gCurrLevelNum==LEVEL_BOWSER_3)return 2;
    return -1;
}
static int smb_bowser_authority(const struct Object* boss) {
#ifdef SMB_COOP_CAMPAIGN
    if(gNetworkType!=NT_NONE)return boss->oSyncID&&sync_object_is_owned_locally(boss->oSyncID);
#else
    (void)boss;
#endif
    return 1;
}
static void smb_bowser_sync(struct Object* boss) {
#ifdef SMB_COOP_CAMPAIGN
    if(gNetworkType!=NT_NONE&&smb_bowser_authority(boss))network_send_object(boss);
#else
    (void)boss;
#endif
}
static unsigned smb_bowser_max(void) {
    return smb_bowser_tuning[smb_bowser_tier()].hp*4u;
}
static unsigned smb_bowser_remaining(const struct Object* boss) {
    return boss->oSmbBowserStamina&0xffffu;
}
static void smb_bowser_set_remaining(struct Object* boss,unsigned remaining) {
    boss->oSmbBowserStamina=(boss->oSmbBowserStamina&~0xffffu)|SMB_BOSS_READY|remaining;
}
static void smb_bowser_observe(struct Object* boss) {
    if(smb_bowser.generation!=world_generation||smb_bowser.object!=boss) {
        memset(&smb_bowser,0,sizeof smb_bowser);
        smb_bowser.object=boss;smb_bowser.generation=world_generation;
    }
    if(!(boss->oSmbBowserStamina&SMB_BOSS_READY)&&smb_bowser_authority(boss))
        smb_bowser_set_remaining(boss,boss->oAction==SMB_BOSS_DEAD?0:smb_bowser_max());
}
void smb_host_bowser_mine_damage(struct Object* boss) {
    if(!embedded_step||smb_bowser_tier()<0)return;
    smb_bowser_observe(boss);
    unsigned maximum=smb_bowser_max();
    unsigned cap=boss->oHealth>0?maximum*(unsigned)boss->oHealth/3u:0;
    unsigned current=smb_bowser_remaining(boss);
    boss->oSmbBowserStamina&=~SMB_BOSS_MELEE_PHASE;
    smb_bowser_set_remaining(boss,current<cap?current:cap);
    smb_bowser.push=0;smb_bowser.mine=0;
    smb_bowser_sync(boss);
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BOWSER MINE remaining=%u state=%d\n",smb_bowser_remaining(boss),boss->oHealth);
}
int smb_host_bowser_melee_phase(const struct Object* boss) {
    return embedded_step&&smb_bowser_tier()>=0&&(boss->oSmbBowserStamina&SMB_BOSS_MELEE_PHASE);
}
int smb_host_bowser_melee_ko(const struct Object* boss) {
    return embedded_step&&smb_bowser_tier()>=0&&(boss->oSmbBowserStamina&SMB_BOSS_MELEE_KO);
}
int smb_host_bowser_push(struct Object* boss) {
    if(!embedded_step||smb_bowser_tier()<0||boss!=smb_bowser.object||
       !smb_bowser_authority(boss)||boss->oHeldState!=HELD_FREE)return 0;
    if(boss->oAction==SMB_BOSS_RETURN) {
        if(gCurrLevelNum==LEVEL_BOWSER_3&&boss->oSubAction==2){
            float dist=hypotf(boss->oPosX,boss->oPosZ);
            boss->oMoveAngleYaw=atan2s(-boss->oPosZ,-boss->oPosX);
            boss->oForwardVel=fminf(155,dist*.18f);
            if(dist<8){boss->oPosX=boss->oPosZ=boss->oForwardVel=0;}
        }
        smb_bowser.push=0.f;smb_bowser.up=0.f;smb_bowser.mine=0;
        return 0;
    }
    if(boss->oAction==SMB_BOSS_DEAD) {
        /* A finish can start at center court. Slow its flight before Bowser
         * overshoots the arena and the stock reward scene loses him. */
        if(smb_host_bowser_melee_ko(boss))boss->oForwardVel*=.83f;
        return 0;
    }
    if(boss->oAction!=SMB_BOSS_SHELL)boss->oSmbBowserStamina&=~SMB_BOSS_MELEE_PHASE;
    if(smb_bowser.mine) {
        smb_bowser.mine=0;
        return 2;
    }
    if(smb_bowser.push<5.f||boss->oAction==SMB_BOSS_SHELL)return 0;
    /* Overlay momentum after the brain chooses movement. Bowser can leave
     * an edge and then uses his regular recovery jump. */
    boss->oMoveAngleYaw=smb_bowser.yaw;
    boss->oForwardVel=smb_bowser.push;
    if(smb_bowser.up>0.f) {
        boss->oVelY=fmaxf(boss->oVelY,smb_bowser.up);
        smb_bowser.up=0.f;
    }
    smb_bowser.push*=.76f;
    return 1;
}
void smb_host_bowser_cross_edge(struct Object* boss) {
    if(!(boss->oMoveFlags&OBJ_MOVE_HIT_EDGE))return;
    /* The standard object step refuses a position with no floor even when
     * its ledge guard is disabled. Preserve attack momentum out over air. */
    float x=boss->oPosX+boss->oVelX,z=boss->oPosZ+boss->oVelZ;
    struct Surface* floor=NULL;
    float y=find_floor(x,boss->oPosY+100.f,z,&floor);
    if(floor&&y>boss->oHomeY-300.f)return;
    struct WallCollisionData walls={.x=x,.y=boss->oPosY,.z=z,.offsetY=95.f,.radius=62.f};
    find_wall_collisions(&walls);
    if(hypotf(walls.x-x,walls.z-z)>1.f)return;
    boss->oPosX=x;boss->oPosZ=z;
}

static int smb_bowser_vulnerable(const struct Object* boss) {
    if(boss->oHeldState!=HELD_FREE||boss->oOpacity<180||boss->oHealth<=0||
       boss->oPosY<boss->oHomeY-90.f)return 0;
    switch(boss->oAction) {
        case 0: case 7: case 8: case 9: case 10: case 11:
        case 13: case 14: case 15: case 17: case 18: case 19:
            return 1;
    }
    return 0;
}
static int smb_bowser_hit_region(const SmbHit* hit,const struct Object* boss) {
    const float x=sins(boss->oFaceAngleYaw),z=coss(boss->oFaceAngleYaw);
    float scale=fmaxf(.86f,fminf(1.2f,boss->header.gfx.scale[0]));
    struct Object volume={0};
    /* Snout/arms sit ahead of the broad shell. Resolve the region using
     * the hit point along Bowser's facing, including a projectile's sweep. */
    volume.oPosX=boss->oPosX+95.f*x*scale;volume.oPosZ=boss->oPosZ+95.f*z*scale;
    volume.oPosY=boss->oPosY+64.f*scale;
    volume.hitboxRadius=212.f*scale;volume.hitboxHeight=294.f*scale;
    if(smb_touch(hit,&volume)) {
        float front=(hit->end[0]*10.f-boss->oPosX)*x+(hit->end[2]*10.f-boss->oPosZ)*z;
        if(front>=-32.f*scale)return 1;
    }
    volume.oPosX=boss->oPosX-93.f*x*scale;volume.oPosZ=boss->oPosZ-93.f*z*scale;
    volume.oPosY=boss->oPosY+82.f*scale;
    volume.hitboxRadius=219.f*scale;volume.hitboxHeight=248.f*scale;
    if(smb_touch(hit,&volume))return 2;
    volume.oPosX=boss->oPosX-249.f*x*scale;volume.oPosZ=boss->oPosZ-249.f*z*scale;
    volume.oPosY=boss->oPosY+10.f*scale;
    volume.hitboxRadius=95.f*scale;volume.hitboxHeight=130.f*scale;
    return smb_touch(hit,&volume)?1:0;
}
static int smb_bowser_apply_hit(struct Object* boss,const SmbHit* hit,unsigned peer) {
    if((hit->flags&16)||!isfinite(hit->radius)||hit->radius<=0.f||
       !isfinite(hit->damage)||hit->damage<=0.f||hit->damage>100.f)return 0;
    unsigned now=smb_attack_clock;
    for(unsigned i=0;i<8;i++)if(smb_bowser.contact[peer][i]&&smb_bowser.source[peer][i]==hit->source) {
        if(!hit->rehit||now-smb_bowser.contact[peer][i]<hit->rehit)return 0;
    }
    int region=smb_bowser_hit_region(hit,boss);
    if(!region)return 0;
    unsigned entry=smb_bowser.next_source[peer]++%8;
    smb_bowser.source[peer][entry]=hit->source;smb_bowser.contact[peer][entry]=now;
    int projectile=(hit->flags&1)!=0;
    int light_projectile=projectile&&((hit->flags&SMB_HIT_LIGHT_PROJECTILE)||
        (!(hit->flags&2)&&hit->damage<11.f&&hit->base<30));
    if(region==2&&!projectile&&peer<SMB_ROYALE_SEATS&&
       (royale.state==R_BOSS||peer<=adventure_party.count))smb_shell_hit(peer,hit->owner_sub,boss,1);
    int guarded=region==2&&light_projectile;
    float resistance=region==2?(guarded?.20f:projectile?.62f:.76f):1.f;
    unsigned health=smb_bowser_remaining(boss);
    unsigned damage=(unsigned)ceilf(4.f*hit->damage*resistance);
    unsigned remaining=damage<health?health-damage:0;
    if(!peer||royale.state==R_BOSS) {
        if(embedded_impact){float point[3]={hit->end[0],hit->end[1],hit->end[2]};embedded_impact(hit->source,hit->index,point);}
        if(projectile&&embedded_contact)embedded_contact(hit->source);
    }

    const SmbBowserTuning* tuning=&smb_bowser_tuning[smb_bowser_tier()];
    unsigned maximum=tuning->hp*4u;
    unsigned stage=(unsigned)smb_bowser_tier();
    int phase=0;
    for(unsigned i=1;i<=tuning->breaks;i++) {
        unsigned threshold=maximum*(tuning->breaks+1-i)/(tuning->breaks+1);
        if(health>threshold&&remaining<=threshold) {
            phase=i;
            remaining=threshold;
            break;
        }
    }
    damage=health-remaining;
    if(royale.state==R_BOSS&&(unsigned)peer<8)royale.p[peer].boss_damage+=damage*.25f;
    smb_bowser_set_remaining(boss,remaining);
    if(!remaining) {
        boss->oHealth=0;boss->oAction=SMB_BOSS_DEAD;
        boss->oSmbBowserStamina|=SMB_BOSS_MELEE_KO;
        smb_bowser.push=0.f;
    } else if(phase) {
        if(stage==2)boss->oHealth=3-phase;
        boss->oSmbBowserStamina|=SMB_BOSS_MELEE_PHASE;
        boss->oAction=SMB_BOSS_SHELL;smb_bowser.push=0.f;
    } else if(!light_projectile&&boss->oAction!=19) {
        float x=boss->oPosX-hit->start[0]*10.f,z=boss->oPosZ-hit->start[2]*10.f;
        if(projectile&&hypotf(hit->end[0]-hit->start[0],hit->end[2]-hit->start[2])>.01f) {
            x=hit->end[0]-hit->start[0];z=hit->end[2]-hit->start[2];
        }
        if(hypotf(x,z)<.01f){x=-sins(boss->oFaceAngleYaw);z=-coss(boss->oFaceAngleYaw);}
        float force=damage*.25f*2.8f+fminf(26.f,hit->base*.24f)+fminf(20.f,hit->growth*.12f);
        smb_bowser.push=fmaxf(smb_bowser.push,fminf(122.f,force/tuning->weight));
        smb_bowser.up=force>62.f?fminf(40.f,force*.32f):0.f;
        smb_bowser.yaw=atan2s(z,x);
    }
    smb_bowser.next_hit=now+(guarded?4u:3u);
    smb_bowser_sync(boss);
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BOWSER STAMINA tier=%u hp=%.2f max=%u damage=%.2f zone=%d shell_guard=%d phase=%d action=%d push=%.2f peer=%u\n",
        stage,remaining*.25f,tuning->hp,damage*.25f,region,guarded,phase,boss->oAction,smb_bowser.push,peer);
    return 1;
}
static void smb_bowser_combat(struct Object* boss) {
    if(smb_bowser_tier()<0||boss->oBehParams2ndByte<0||boss->oBehParams2ndByte>=3)return;
    smb_bowser_observe(boss);
    if(!smb_bowser_authority(boss)||!smb_bowser_vulnerable(boss)||
       !(boss->oSmbBowserStamina&SMB_BOSS_READY)||!smb_bowser_remaining(boss)||
       smb_attack_clock<smb_bowser.next_hit)return;
    for(unsigned i=0;i<snapshot.hit_count;i++)if((snapshot.hit[i].owner<=adventure_party.count||(royale.state==R_BOSS&&snapshot.hit[i].owner<8))&&smb_bowser_apply_hit(boss,&snapshot.hit[i],snapshot.hit[i].owner))return;
#ifdef SMB_COOP_CAMPAIGN
    for(unsigned peer=1;peer<16;peer++) {
        if(!smb_coop_scene_peer(peer)||frames-coop_native_frames[peer].hit_at>5)continue;
        for(unsigned i=0;i<coop_native_frames[peer].hit_total;i++)
            if(smb_bowser_apply_hit(boss,&coop_native_frames[peer].hits[i],peer))return;
    }
#endif
}
static int smb_bowser_mine_contact(struct Object* mine,const SmbHit* hit,unsigned peer) {
    if(!isfinite(hit->damage)||hit->damage<8.f||hit->damage>100.f||
       !isfinite(hit->radius)||hit->radius<=0.f||(hit->flags&16))return 0;
    struct Object volume={0};
    volume.oPosX=mine->oPosX;volume.oPosY=mine->oPosY;volume.oPosZ=mine->oPosZ;
    volume.hitboxRadius=140;volume.hitboxHeight=320;volume.hitboxDownOffset=80;
    if(!smb_touch(hit,&volume))return 0;
    struct Object* boss=smb_bowser.object;
    float horizontal=hypotf(boss->oPosX-mine->oPosX,boss->oPosZ-mine->oPosZ);
    float distance=hypotf(horizontal,boss->oPosY-mine->oPosY);
    if(distance<800.f) {
        if(!smb_bowser_vulnerable(boss))return 0;
        /* Leave the mine armed for Bowser's native overlap check. */
        smb_bowser.mine=1;
    } else mine->oInteractStatus|=INT_STATUS_HIT_MINE;
    if((!peer||royale.state==R_BOSS)&&(hit->flags&1)&&embedded_contact)embedded_contact(hit->source);
    return 1;
}
static void smb_bowser_attack_mine(struct Object* mine) {
    if(smb_bowser_tier()<0||(mine->oInteractStatus&INT_STATUS_HIT_MINE))return;
    struct Object* boss=smb_bowser.object;
    if(!boss||smb_bowser.generation!=world_generation||!(boss->activeFlags&ACTIVE_FLAG_ACTIVE)||
       !smb_bowser_authority(boss)||boss->oAction==SMB_BOSS_DEAD)return;
    for(unsigned i=0;i<snapshot.hit_count;i++)
        if((snapshot.hit[i].owner<=adventure_party.count||(royale.state==R_BOSS&&snapshot.hit[i].owner<8))&&smb_bowser_mine_contact(mine,&snapshot.hit[i],snapshot.hit[i].owner))return;
#ifdef SMB_COOP_CAMPAIGN
    for(unsigned peer=1;peer<16;peer++) {
        if(!smb_coop_scene_peer(peer)||frames-coop_native_frames[peer].hit_at>5)continue;
        for(unsigned i=0;i<coop_native_frames[peer].hit_total;i++)
            if(smb_bowser_mine_contact(mine,&coop_native_frames[peer].hits[i],peer))return;
    }
#endif
}

int smb_host_bowser_health(void) {
    if(!embedded_step||smb_bowser_tier()<0)return -1;
    const struct Object* boss=smb_bowser.object;
    if(!boss||smb_bowser.generation!=world_generation||!(boss->activeFlags&ACTIVE_FLAG_ACTIVE)||
       !(boss->oSmbBowserStamina&SMB_BOSS_READY))return -1;
    return (smb_bowser_remaining(boss)+3u)/4u;
}

unsigned smb_host_bowser_max_health(void) {
    return smb_bowser_tuning[smb_bowser_tier()].hp;
}

int smb_host_bowser_hud_row(void) {
    unsigned players=1;
    for(unsigned i=0;i<smb_npc_count();i++)
        if(npc_ready[i]&&!(encounter_defeated&(1u<<i)))players++;
#ifdef SMB_COOP_CAMPAIGN
    for(unsigned i=1;i<16;i++)if(smb_coop_scene_peer(i))players++;
#endif
    return players>8?2:players>=4?1:0;
}
