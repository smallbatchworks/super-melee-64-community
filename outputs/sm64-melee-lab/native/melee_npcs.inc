/* Native Melee CPU seats, sharing the player's live SM64 collision world. */
#include <melee/ft/ftcolanim.h>
#include <melee/ef/eflib.h>
#include <melee/ef/efasync.h>
#include <melee/ft/ftdata.h>
#include <pc/m3d_akaneia.h>
extern SmbRoyaleFrame smb_battle,smb_last_battle;
extern SmbAdventureParty smb_guests;
static unsigned smb_seat_limit(void){return smb_battle.active?SMB_ROYALE_SEATS:4;}
static HSD_GObj* npc_sleeping[SMB_ROYALE_SEATS][2];
extern unsigned smb_embed_costumes(unsigned);
extern void smb_native_clear_npc_items(unsigned);
extern void smb_native_expect_costume(unsigned,unsigned);
static int smb_native_impossible(void) {
    const char* mode=getenv("SMB_DIFFICULTY");return mode&&!strcmp(mode,"impossible");
}
/* Difficulty is an AI parameter, not an AI restart. The retail setter resets
 * Nana's follow history and dereferences Popo even while he is suspended. */
static void smb_native_npc_level(unsigned seat,unsigned level) {
    Player_GetPtrForSlot(seat)->cpu_level=level;
    for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* g=Player_GetEntityAtIndex(seat,sub);
        if(g)((Fighter*)g->user_data)->cpu.level=level;
    }
}
void smb_native_npc_levels(void) {
    /* The authoritative host configures each seat. Never overwrite its
     * chosen 1-9 level from a local adventure-mode setting on a peer. */
}

int smb_embed_npc_wait(unsigned slot) {
    if(slot<1||slot>=smb_seat_limit())return -1;
    for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* entity=Player_GetEntityAtIndex(slot,sub);if(!entity)continue;
        Fighter* fp=entity->user_data;
        if(!fp->is_sleeping){npc_sleeping[slot][sub]=entity;m3d_ExitLocal(fp);ftCo_800BFD04(entity);}
    }
    smb_native_clear_npc_items(slot);
    return 0;
}
int smb_embed_npc(unsigned slot,const float* position,SmbNpc* state) {
    if((!slot&&!smb_battle.active)||slot>=smb_seat_limit()||!state)return -1;
    HSD_GObj* object=Player_GetEntity(slot);if(!object)return -2;
    Fighter* fp=object->user_data;
    if(position)for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* entity=Player_GetEntityAtIndex(slot,sub);if(!entity)continue;
        Fighter* fighter=entity->user_data;
        if(fighter->is_sleeping&&npc_sleeping[slot][sub]!=entity)continue;
        npc_sleeping[slot][sub]=NULL;
        if(!sub&&Player_GetPlayerSlotType(slot)==Gm_PKind_Cpu)fighter->cpu.kind=4;
        if(smb_battle.active){
            fighter->stamina_dead=fighter->x2224_b3=false;
            // The stamina KO tint lives in x408, independent of damage.
            ftCo_800C0074(fighter);
            fighter->invisible=false;fighter->x221E_b5=false;
            fighter->dmg.x1830_percent=0;
            fighter->dmg.x1838_percentTemp=0;
            fighter->dmg.kb_applied=0;
            fighter->xF4_ground_attacker_shield_kb_vel=0;
            fighter->dmg.x1868_source=NULL;
        }
        m3d_ExitLocal(fighter);fighter->cur_pos=(Vec3){position[0]+sub*4,position[1],position[2]};
        fighter->prev_pos=fighter->coll_data.cur_pos=fighter->coll_data.prev_pos=fighter->coll_data.last_pos=fighter->cur_pos;
        fighter->self_vel=(Vec3){0};fighter->xD4_unk_vel=(Vec3){0};fighter->gr_vel=0;
        fighter->x8c_kb_vel=(Vec3){0};fighter->xF0_ground_kb_vel=0;
        Player_SetHPByIndex(slot,sub,fighter->dmg.x1830_percent);mpColl_80043680(&fighter->coll_data,&fighter->cur_pos);
        fighter->coll_data.floor.index=-1;fighter->coll_data.env_flags=0;
        ftCommon_8007D5D4(fighter);ftCo_Fall_Enter(entity);fighter->self_vel.y=-.1f;
        m3d_SetLane(fighter,1,0);HSD_JObjSetTranslate(entity->hsd_obj,&fighter->cur_pos);
        if(smb_battle.active&&getenv("SMB_SMOKE")&&getenv("SMB_R_STOCKS"))
            fprintf(stderr,"SMB STOCK RESET seat=%u sub=%u percent=%.1f kb=%.2f velocity=%.2f tint=%d\n",
                    slot,sub,fighter->dmg.x1830_percent,fighter->dmg.kb_applied,
                    hypotf(fighter->x8c_kb_vel.x,fighter->x8c_kb_vel.y),fighter->x408.x28_colanim.i);
        fprintf(stderr,"SMB NPC SPAWN slot=%u sub=%u kind=%d level=%d x=%.2f y=%.2f z=%.2f\n",slot,sub,fighter->kind,fighter->cpu.level,position[0],position[1],position[2]);
    }
    memset(state,0,sizeof *state);state->kind=fp->kind;state->motion=fp->motion_id;state->level=fp->cpu.level;
    state->target=fp->cpu.x44?fp->cpu.x44->player_idx:99;state->percent=fp->dmg.x1830_percent;
    state->grounded=fp->ground_or_air==GA_Ground;
    state->damage_flight=fp->motion_id>=ftCo_MS_DamageHi1&&fp->motion_id<=ftCo_MS_DamageFlyRoll;
    state->knockback=hypotf(fp->x8c_kb_vel.x,fp->x8c_kb_vel.y);state->costume=Player_GetCostumeId(slot);
    state->suspended=npc_sleeping[slot][0]!=NULL||npc_sleeping[slot][1]!=NULL;
    memcpy(state->position,&fp->cur_pos,12);
    for(unsigned i=0;i<4;i++)if(fp->x914[i].state)state->hitboxes|=1u<<i;
    return 0;
}

/* A seat belongs to the current course, never to the donor match's roster. */
#include <melee/if/ifstatus.h>
#include <melee/lb/lbaudio_ax.h>
#include <melee/gm/gm_1601.h>
static unsigned encounter_visible=15;
int smb_native_npc_visible(unsigned seat) {return seat<smb_seat_limit()&&(encounter_visible&(1u<<seat));}
static void smb_native_create_npc(unsigned seat,unsigned character,unsigned costume) {
        Player_SetPlayerCharacter(seat,character);
        int kind=Player_800325C8(character,false);
        unsigned costumes=kind>=33&&kind<40?m3d_akaneia_costume_count(kind):CostumeListsForeachCharacter[kind].numCostumes;
        Player_SetCostumeId(seat,costumes?costume%costumes:0);
        smb_native_expect_costume(seat,Player_GetCostumeId(seat));
        int local=smb_battle.active?!!(smb_battle.human&(1u<<seat)):seat<=smb_guests.count;
        Player_SetSlottype(seat,local?Gm_PKind_Human:Gm_PKind_Cpu);
        Player_SetTeam(seat,smb_battle.active?(smb_battle.duo_roster?smb_duo_team(smb_battle.duo_roster,seat):seat):(local?0:1));Player_SetPadPort(seat,seat);Player_SetHandicap(seat,9);
        Player_SetStocks(seat,1);Player_SetFacingDirection(seat,-1);
        if(!local){Player_SetPlayerAndEntityCpuLevel(seat,9);Player_SetPlayerAndEntityCpuType(seat,4);}
        Player_SetNametagSlotID(seat,0x78);
        /* Fighter_Create synchronously resolves cached archive/animation data. */
        Player_80031AD0(seat);Player_80031848(seat);ifStatus_802F6508(seat);
        encounter_visible|=1u<<seat;smb_embed_npc_wait(seat);
        fprintf(stderr,"SMB ENCOUNTER ROSTER seat=%u external=%u costume=%u choices=%u kind=%d\n",seat,character,Player_GetCostumeId(seat),costumes,((Fighter*)Player_GetEntity(seat)->user_data)->kind);
}
int smb_embed_npc_add(unsigned seat,unsigned character,unsigned costume,unsigned level,const float* position) {
    if(seat<1||seat>=smb_seat_limit()||!smb_embed_costumes(character)||level<1||level>9||!position)return -1;
    smb_native_clear_npc_items(seat);ifStatus_802F6788(seat);
    if(Player_GetEntity(seat))Player_80031EBC(seat);
    memset(npc_sleeping[seat],0,sizeof npc_sleeping[seat]);Player_InitOrResetPlayer(seat);
    smb_native_create_npc(seat,character,costume);
    smb_native_npc_level(seat,level);
    gm_LoadAnnouncer();lbAudioAx_8002785C();
    SmbNpc state;return smb_embed_npc(seat,position,&state);
}
int smb_embed_encounter(unsigned count,const SmbEncounter* plan) {
    if(count>3||(count&&!plan))return -1;
    /* Use Melee's real remove/create lifecycle, including transformed forms,
     * tether callbacks, HUD objects, costume and animation data. */
    for(unsigned seat=1;seat<smb_seat_limit();seat++) {
        smb_native_clear_npc_items(seat);
        ifStatus_802F6788(seat);
        if(Player_GetEntity(seat))Player_80031EBC(seat);
        memset(npc_sleeping[seat],0,sizeof npc_sleeping[seat]);
        Player_InitOrResetPlayer(seat);
    }
    encounter_visible=1;
    for(unsigned i=0;i<count;i++) {
        unsigned seat=i+1,character=plan->character[i];
        smb_native_create_npc(seat,character,i<smb_guests.count?plan->costume[i]:plan->costume[i]+character*7+1);
    }
    if(smb_battle.active){
        /* Keep both the selection voice and the Ready/Go bank resident. */
        lbAudioAx_80026F2C(0x12);
        lbAudioAx_8002702C(6,0x100000038ULL);
        lbAudioAx_80027168();lbAudioAx_80027648();
    }else gm_LoadAnnouncer();
    lbAudioAx_8002785C(); /* Load voices/effects for the newly assigned roster. */
    return 0;
}
#include <melee/ef/efsync.h>
#include <melee/gm/gm_1601.h>
/* Announcements serialize, so simultaneous KOs do not interrupt one another. */
/* US SEM 53 says Computer Player, SEM 54 selects Bonus Character. */
#define SMB_BONUS_CALL 0x7C866
static const int smb_fighter_calls[27]={0x7C830,0x7C831,0x7C835,0x7C83A,0x7C83F,0x7C840,0x7C842,0x7C844,0x7C845,0x7C846,0x7C848,0x7C84A,0x7C84B,0x7C84D,0x7C83B,0x7C83D,0x7C84E,0x7C84F,0x7C851,0x7C850,0x7C834,0x7C843,0x7C832,0x7C83C,0x7C84C,0x7C836,0x7C849};
static unsigned ko_name[16],ko_head,ko_tail,ko_phase;
static int ko_voice=-1;
void smb_native_ko_audio_tick(void) {
    if(ko_head==ko_tail)return;
    if(ko_phase && ko_voice>=0 && lbAudioAx_80023710(ko_voice))return;
    if(!ko_phase) {
        unsigned name=ko_name[ko_head%16];int sound=name<27?smb_fighter_calls[name]:SMB_BONUS_CALL;
        ko_voice=lbAudioAx_80023870(sound,127,64,0x19);ko_phase=1;
        fprintf(stderr,"SMB KO ANNOUNCER name=%u sound=%x voice=%d generic=%d\n",name,sound,ko_voice,name>=27);
    } else if(ko_phase==1) {
        ko_voice=lbAudioAx_80023870(0x7C852,127,64,0x19);ko_phase=2;
        fprintf(stderr,"SMB KO ANNOUNCER defeated=1 voice=%d\n",ko_voice);
    } else {ko_head++;ko_phase=0;}
}
int smb_embed_npc_configure(unsigned seat,unsigned level,float attack) {
    if(seat<1||seat>=smb_seat_limit()||level<1||level>9)return -1;
    if(smb_native_impossible())attack=1.f;
    smb_native_npc_level(seat,level);Player_SetAttackRatio(seat,attack);
    fprintf(stderr,"SMB NPC CONFIGURE seat=%u level=%u attack=%.2f impossible=%d\n",seat,level,attack,smb_native_impossible());
    return 0;
}
int smb_embed_npc_ko(unsigned seat,const float* presentation,unsigned star) {
    if(seat<1||seat>=smb_seat_limit())return -1;
    HSD_GObj* g=Player_GetEntity(seat);if(!g)return -2;
    Fighter* fp=g->user_data;unsigned name=Player_GetPlayerCharacter(seat);
    if(fp->kind==7)name=19;else if(fp->kind==19)name=18;
    Vec3 pos=presentation?(Vec3){presentation[0],presentation[1],presentation[2]}:fp->cur_pos;
    smb_embed_npc_wait(seat);Player_SetStocks(seat,0);encounter_visible&=~(1u<<seat);
    /* Detached native blast effect survives sleeping/unloading the fighter. */
    float angle=3.14159265f,scale=1.f;
    void* effect=star?efSync_Spawn(0x42D,NULL,&pos):efSync_Spawn(0x42B,NULL,&pos,&angle,&scale,0xFFE8A0,0xFF5020);
    int sound=lbAudioAx_800237A8(star?0x83:0x61,127,64);
    if(ko_tail-ko_head<16)ko_name[ko_tail++%16]=name;
    fprintf(stderr,"SMB KO EFFECT slot=%u native=%x created=%d sound=%d x=%.2f y=%.2f z=%.2f\n",seat,star?0x42d:0x42b,effect!=NULL,sound,pos.x,pos.y,pos.z);
    return 0;
}

/* Deterministic stress fixture: exercise genuine native knockback through a
 * course blast boundary. Unreachable in normal play. */
#include <melee/ft/ftcoll.h>
#include <melee/ft/fighter.h>
#include <melee/ft/kinds/ftCommon/ftCo_Damage.h>
void smb_native_encounter_test(void) {
    if(!getenv("SMB_SMOKE")||!getenv("SMB_TEST_ENCOUNTER_HIT"))return;
    static unsigned done;unsigned serial=atoi(getenv("SMB_TEST_ENCOUNTER_HIT"));
    if(serial==done)return;done=serial;
    HSD_GObj* object=Player_GetEntity(1);if(!object)return;Fighter* fp=object->user_data;
    if(fp->is_sleeping)return;
    /* A high-damage finisher, calculated by the same native hit/weight path
     * as SM64 enemy impacts; no direct position edit or KO flag. */
    HitCapsule hit={0};hit.x24=100;hit.x2C=60;
    fp->dmg.x1830_percent=getenv("SMB_TEST_HIT_PERCENT")?atof(getenv("SMB_TEST_HIT_PERCENT")):500;fp->dmg.x1838_percentTemp=20;
    fp->dmg.kb_applied=ftColl_80079AB0(fp,&hit,20,1,1,1,smb_native_weight(fp));
    Fighter_TakeDamage_8006CC7C(fp,20);fp->dmg.facing_dir_1=-1;fp->dmg.x1848_kb_angle=getenv("SMB_TEST_HIT_ANGLE")?atoi(getenv("SMB_TEST_HIT_ANGLE")):90;
    fp->dmg.x184c_damaged_hurtbox=1;fp->dmg.x1860_element=HitElement_Normal;fp->dmg.x1854_collpos=fp->cur_pos;
    HSD_GObj* old=HSD_GObj_804D7814;HSD_GObj_804D7814=object;
    ftCo_Damage_CalcKnockback(fp);ftCo_8008DCE0(object,-1,0);HSD_GObj_804D7814=old;
    fp->dmg.x1838_percentTemp=0;
    fprintf(stderr,"SMB ENCOUNTER TEST HIT serial=%u percent=%.1f knockback=%.3f velocity=%.3f,%.3f,%.3f\n",serial,fp->dmg.x1830_percent,fp->dmg.kb_applied,fp->x8c_kb_vel.x,fp->x8c_kb_vel.y,fp->x8c_kb_vel.z);
}

#include <melee/if/if_2F6E.h>
#include <sysdolphin/baselib/random.h>
#include <sysdolphin/baselib/controller.h>
/* Roster control is local. Never borrow a network entity or put it to sleep. */
/* Only autonomous travel uses this override. Attacks, hitstun, shield
 * decisions in combat, companions and native recoveries remain Melee's. */
void smb_royale_drive(Fighter* fp){
    unsigned i=fp->player_idx;
    if(!smb_battle.active||smb_battle.freeze||smb_battle.finale||i>=SMB_ROYALE_SEATS||
       (smb_battle.human&(1u<<i))||fp->is_sub_fighter)return;
    SmbInput* cmd=&smb_battle.pad[i];
    /* Rotate nearby challengers while other CPUs keep duelling.
     * Native recovery and committed moves retain priority. */
    if(smb_battle.arena_mode&&!(cmd->flags&SMB_CPU_ESCAPE)&&
       (smb_battle.tick/90+i)%3==0){
        const SmbArenaHand* target=NULL;
        float best=49*49;
        for(int j=0;j<2;j++){
            const SmbArenaHand* h=&smb_battle.hands[j];
            if(h->hp<=0||smb_battle.hand_entry[j]||smb_battle.hand_death[j])continue;
            float x=h->pos[0]-fp->cur_pos.x,z=h->pos[2]-fp->cur_pos.z;
            float dy=h->pos[1]-fp->cur_pos.y,d=x*x+z*z;
            if(d<best&&dy>6&&dy<55){best=d;target=h;}
        }
        Vec3 safe;
        if(target&&!m3d_CpuRecoveryGoal(fp,&safe)){
            Vec3 aim={target->pos[0],target->pos[1],target->pos[2]};
            unsigned phase=(smb_battle.tick+7*i)%31;
            m3d_CpuAim(fp,&aim);
            if(m3d_CpuTravelPad(fp,&aim,phase<3,true)){
                if(best<36*36&&fp->ground_or_air==GA_Air&&
                   ((phase>=5&&phase<8)||(phase>=16&&phase<18))){
                    fp->cpu.lstick.y=110;fp->cpu.buttons=HSD_PAD_A;
                }
                if(phase==0&&getenv("SMB_SMOKE"))
                    fprintf(stderr,"SMB CPU aerial seat=%u tick=%u\n",i,smb_battle.tick);
                return;
            }
        }
    }
    if(!(cmd->flags&1))return;
    Vec3 goal={cmd->x,cmd->y,cmd->z},recovery;
    float surface;
    int swim=!fp->is_metal&&smb_native_actor_water(fp,&surface);
    if(!swim&&!(cmd->flags&SMB_CPU_ESCAPE)&&m3d_CpuRecoveryGoal(fp,&recovery))return;
    m3d_CpuAim(fp,&goal);
    /* The native steering test refuses hitstun, throws and committed
     * moves. Send normal controller presses, never reset jumps or velocity. */
    int jump=!swim&&(cmd->flags&2)!=0;
    /* One host command covers two native frames. A jump can consume the
     * last available jump on frame one. Keep the decision for frame two. */
    static struct {unsigned tick;int special;} press[SMB_ROYALE_SEATS];
    int first=press[i].tick!=smb_battle.tick;
    if(first){
        press[i].tick=smb_battle.tick;
        press[i].special=jump&&(cmd->flags&SMB_CPU_RECOVER)&&fp->ground_or_air==GA_Air&&
            fp->x1968_jumpsUsed>=fp->co_attrs.max_jumps;
    }
    int special=jump&&press[i].special;
    if(!m3d_CpuTravelPad(fp,&goal,jump&&!special,true))return;
    /* TravelPad bases its sign on the current lane. Near a right-angle
     * corner the native combat aim can cross zero every frame, repeatedly
     * dashing past the same waypoint. Align only accepted travel commands. */
    if(!swim&&fp->ground_or_air==GA_Ground&&!jump&&!(cmd->flags&SMB_CPU_COURSE_STRIKE)){
        float dx=goal.x-fp->cur_pos.x,dz=goal.z-fp->cur_pos.z,d=hypotf(dx,dz);
        float lx,lz;
        if(d>1&&m3d_GetLane(fp,&lx,&lz)){
            float sign=dx*lx+dz*lz<0?-1.f:1.f;
            float a=atan2f(sign*(dz*lx-dx*lz),sign*(dx*lx+dz*lz));
            float turn=fminf(.24f,fmaxf(-.24f,a));
            m3d_SetLane(fp,lx*cosf(turn)-lz*sinf(turn),lz*cosf(turn)+lx*sinf(turn));
            float power=fminf(1.f,fmaxf(0,(d-3.f)/13.f));
            if(fabsf(a)>1.f)power*=.42f;
            fp->cpu.lstick.x=(int)(sign*127*power);
        }
    }
    if(swim&&(cmd->flags&SMB_CPU_COURSE_STRIKE)){
        float range=hypotf(goal.x-fp->cur_pos.x,goal.z-fp->cur_pos.z);
        if(range<13)fp->cpu.lstick.x/=3;
    }
    if((cmd->flags&SMB_CPU_COURSE_STRIKE)&&!jump&&(smb_battle.tick+i*5)%(32-2*(fp->cpu.level%10))<2){
        fp->cpu.buttons=HSD_PAD_A;
        if(swim&&first&&getenv("SMB_SMOKE"))fprintf(stderr,"SMB SWIM STRIKE seat=%u tick=%u\n",i,smb_battle.tick);
    }
    if(special){
        fp->cpu.lstick.y=127;
        fp->cpu.lstick.x/=3;
        fp->cpu.buttons=HSD_PAD_B;
    }
    if(getenv("SMB_SMOKE")){
        if(first&&jump&&(cmd->flags&SMB_CPU_ESCAPE))
            fprintf(stderr,"SMB CPU recovery seat=%u special=%d tick=%u\n",i,special,smb_battle.tick);
        static unsigned seen;
        if(!(seen&(1u<<i)))fprintf(stderr,"SMB ROYALE drive seat=%u\n",i);
        seen|=1u<<i;
    }
}
#include <melee/ft/fighter.h>
/* Separate instances keep the fighter's accessory slot free. */
static HSD_JObj* r_platforms[SMB_ROYALE_SEATS];
void smb_royale_platform_draw(unsigned i,int pass){
    if(i<SMB_ROYALE_SEATS&&r_platforms[i])
        HSD_JObjDispAll(r_platforms[i],NULL,HSD_GObj_80390EB8(pass),0);
}
static void smb_royale_platform_update(const SmbRoyaleFrame* f){
    for(unsigned i=0;i<SMB_ROYALE_SEATS;i++){
        HSD_JObj* pad=r_platforms[i];
        if(!f->active||!(f->platforms&f->alive&(1u<<i))){
            if(pad){HSD_JObjRemoveAll(pad);r_platforms[i]=NULL;}
            continue;
        }
        if(!Fighter_804D6534||!Player_GetEntity(i))continue;
        if(!pad){
            pad=HSD_JObjLoadJoint(DP(HSD_Joint,Fighter_804D6534[0].v));
            if(!pad)continue;
            r_platforms[i]=pad;
            HSD_JObjAddAnimAll(pad,DP(HSD_AnimJoint,Fighter_804D6534[1].v),NULL,NULL);
            HSD_JObjReqAnimAll(pad,0);
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB ROYALE rebirth platform slot=%u\n",i);
        }
        Fighter* fp=Player_GetEntity(i)->user_data;
        float scale=fp->x34_scale.y*fp->co_attrs.respawn_platform_scale;
        Vec3 size={scale,scale,scale},pos={f->start[i][0],f->start[i][1],f->start[i][2]};
        HSD_JObjAnimAll(pad);HSD_JObjSetScale(pad,&size);HSD_JObjSetTranslate(pad,&pos);
    }
}
#include <melee/ft/ft_0C8C.h>
#include <melee/it/item.h>
#include <melee/it/types.h>
void smb_royale_item_heal(Fighter* fp,int amount){
    unsigned slot=fp->player_idx;
    if(smb_battle.active&&slot<SMB_ROYALE_SEATS&&!fp->is_sub_fighter&&amount>0)
        smb_battle.healing[slot]+=amount;
}
#include <melee/ft/ft_0C88.h>
#include <melee/ft/ft_081B.h>
#include <melee/ft/ftchangeparam.h>
#include <melee/ft/kinds/ftCommon/ftpickupitem.h>
/* Only touch the acquiring seat. Level caps use 600 SM64 ticks, Melee
 * items use their own timer and armor. Clear temporary effects on KO. */
static void smb_battle_caps(unsigned seat,unsigned metal,unsigned vanish,int clear){
    for(int sub=0;sub<2;sub++){
        HSD_GObj* g=Player_GetEntityAtIndex(seat,sub);
        if(!g||!g->user_data)continue;
        Fighter* fp=g->user_data;
        if(clear){
            if(fp->x2226_b4&&!fp->x2226_b3)ftCo_800C8A64(g);
            if(fp->is_metal&&!fp->is_always_metal){
                ftCo_800C8540(g);smb_native_apply_attributes(fp,1);
            }
            continue;
        }
        if(fp->is_sleeping||fp->stamina_dead)continue;
        if(metal){
            int was=fp->is_metal;
            ftCo_800C8348(g,1200,1000000);
            if(!was){
                ftCo_800D105C(g);ft_80081C88(g,fp->x34_scale.y);
                smb_native_apply_attributes(fp,1);
            }
        }
        if(vanish)ftCo_800C88D4(g,1200,false);
    }
}
/* The donor's VS random item table is disabled. Queue the contents on
 * the actual release frame, then spawn outside the item callback. */
static struct {Vec3 pos;float scatter;unsigned left,expiry,phase;} smb_boxes[16];
int smb_box_enabled(void){return smb_battle.container_mask!=0;}
void smb_box_open(void* object){
    Item* item=((HSD_GObj*)object)->user_data;
    if(!item||smb_battle.results)return;
    for(int i=0;i<16;i++)if(!smb_boxes[i].left){
        smb_boxes[i].pos=item->pos;
        smb_boxes[i].scatter=item->kind==It_Kind_Kusudama?fminf(1,fmaxf(0,item->xC9C*.01f)):1;
        smb_boxes[i].left=item->kind==It_Kind_Capsule?1:item->kind==It_Kind_Kusudama?4:2;
        smb_boxes[i].expiry=smb_battle.tick+90;
        smb_boxes[i].phase=smb_battle.tick%19;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB OPEN kind=%d count=%u pos=%.1f,%.1f,%.1f\n",
            item->kind,smb_boxes[i].left,item->pos.x,item->pos.y,item->pos.z);
        break;
    }
}
static void smb_box_release(const SmbRoyaleFrame* f){
    if(f->freeze||f->results||!f->container_mask||f->tick==smb_battle.tick)return;
    for(int i=0;i<16;i++)if(smb_boxes[i].left){
        if(f->tick>=smb_boxes[i].expiry){smb_boxes[i].left=0;continue;}
        unsigned count=0;int pool[35];
        for(int k=5;k<35;k++)if(f->container_mask&(1ULL<<k))pool[count++]=k;
        if(!count)return;
        int kind=pool[HSD_Randi(count)];
        if(m3d_ItemDropKind(kind)<0)return;
        SpawnItem spawn={0};float a=smb_boxes[i].phase*2.399963f;
        spawn.kind=kind;spawn.facing_dir=cosf(a)<0?-1:1;
        spawn.pos=smb_boxes[i].pos;spawn.pos.y+=3;
        spawn.prev_pos=spawn.pos;
        float strength=smb_boxes[i].scatter;
        spawn.vel=(Vec3){1.25f*strength*cosf(a),1.9f*strength,1.25f*strength*sinf(a)};
        spawn.x44_flag.x0.b0=1;
        HSD_GObj* g=Item_80268B18(&spawn);
        if(!g)continue;
        m3d_ItemDropped(g,kind);
        ((Item*)g->user_data)->x40_vel=spawn.vel;
        efSync_Spawn(0x420,g,&spawn.pos);
        smb_boxes[i].left--;smb_boxes[i].phase++;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BOX LOOT kind=%d left=%u pos=%.1f,%.1f,%.1f\n",
            kind,smb_boxes[i].left,spawn.pos.x,spawn.pos.y,spawn.pos.z);
    }
}
int smb_royale_warp_arena(void){return smb_battle.active;}
static void smb_battle_drop(SmbRoyaleFrame* f){
    int id=f->drop-1;
    f->drop=0;
    if(id<0||id>=35||m3d_ItemDropKind(id)<0)return;
    SpawnItem spawn={0};
    spawn.kind=id;
    spawn.pos=spawn.prev_pos=(Vec3){f->drop_pos[0],f->drop_pos[1]+(f->active?18:12),f->drop_pos[2]};
    spawn.facing_dir=1;
    spawn.x44_flag.x0.b0=1;
    HSD_GObj* g=Item_80268B18(&spawn);
    if(g){
        if(!f->active)((Item*)g->user_data)->x40_vel=(Vec3){0};
        m3d_ItemDropped(g,id);
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_CARRY")&&(id==1||id==4)){
            extern void ftCo_80096D9C(Fighter_GObj*);
            extern void ftDk_MS_341_800DF980(HSD_GObj*);
            HSD_GObj* actor=Player_GetEntity(0);
            if(actor&&!((Fighter*)actor->user_data)->item_gobj){
                ftpickupitem_800948A8(actor,g);
                if(((Fighter*)actor->user_data)->x2222_b0)ftDk_MS_341_800DF980(actor);
                else ftCo_80096D9C(actor);
            }
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_CRATES")){
            extern void it_80286BA0(Item_GObj*);
            extern void it_8028A544(Item_GObj*);
            if(id==1)it_80286BA0(g);
            if(id==4)it_8028A544(g);
        }
        efSync_Spawn(0x420,g,&spawn.pos);
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_WARP")&&id==29){
            HSD_GObj* actor=Player_GetEntity(0);
            if(actor&&!((Fighter*)actor->user_data)->item_gobj){
                ftpickupitem_800948A8(actor,g);
                ftpickupitem_8009447C(actor,g);
            }
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_POWER_TEST")&&(id==32||id==33)){
            HSD_GObj* actor=Player_GetEntity(f->tick%8);
            if(actor&&(f->alive&(1u<<(f->tick%8))))ftpickupitem_8009447C(actor,g);
        }
        const char* held_test=getenv("SMB_SMOKE")?getenv("SMB_R_HELD_TEST"):NULL;
        if(held_test&&(f->active?f->tick==214:1)&&id==atoi(held_test)){
            HSD_GObj* actor=Player_GetEntity(0);
            if(actor&&!f->active&&id==It_Kind_RabbitC){ftpickupitem_800948A8(actor,g);ftCommon_8007FA58(actor,g);}
            else if(actor&&!((Fighter*)actor->user_data)->item_gobj)
                ftpickupitem_800948A8(actor,g);
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_BAT")&&id==11&&f->tick>=215&&f->tick<219)
            ftpickupitem_800948A8(Player_GetEntity(f->tick-215),g);
    }
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB ROYALE loot=%d spawned=%d\n",id,g!=NULL);
}
/* Solid palms slide a fighter sideways, independent of the timed attack
 * capsules. Never carry them along with a fast move or a departing boss. */
static void smb_palm_contact(Fighter* fp,const SmbRoyaleFrame* f){
    if(fp->is_sleeping||fp->stamina_dead||fp->victim_gobj||fp->x1A5C||f->freeze||f->hand_final)return;
    for(int i=0;i<2;i++){
        const SmbArenaHand* h=&f->hands[i];
        if(h->hp<=0||f->hand_entry[i]||f->hand_death[i])continue;
        float dy=fmaxf(0,fabsf(fp->cur_pos.y+7-h->pos[1])-6);
        if(dy>=11)continue;
        float x=fp->cur_pos.x-h->pos[0],z=fp->cur_pos.z-h->pos[2];
        float d=hypotf(x,z),edge=sqrtf(121-dy*dy);
        if(d>=edge)continue;
        if(d<.001f){x=i?1:-1;z=0;d=1;}
        // Slide across the pinch axis when opposing palms would cancel each other.
        const SmbArenaHand* other=&f->hands[1-i];
        if(!i&&other->hp>0&&!f->hand_entry[1]&&!f->hand_death[1]){
            float ox=fp->cur_pos.x-other->pos[0],oz=fp->cur_pos.z-other->pos[2];
            float oy=fmaxf(0,fabsf(fp->cur_pos.y+7-other->pos[1])-6);
            if(ox*ox+oz*oz+oy*oy<121&&ox*x+oz*z<0){
                float nx=z-oz,nz=ox-x,dist=hypotf(nx,nz);
                float slide=(nx*x+nz*z<0?-1.65f:1.65f)/fmaxf(.001f,dist);
                fp->cur_pos.x+=nx*slide;fp->cur_pos.z+=nz*slide;
                return;
            }
        }
        float push=fminf(1.65f,edge-d)/d;
        fp->cur_pos.x+=x*push;fp->cur_pos.z+=z*push;
    }
}
extern float smb_digit[2][4][3],smb_grip_offset[2][3];
extern unsigned smb_digit_tick[2];
// Keep the three native finger-beam voices alive for exactly one firing window.
static void smb_beam_voices(const SmbRoyaleFrame* f){
    static int voices[2][3]={{-1,-1,-1},{-1,-1,-1}};
    static int running[2];
    for(int i=0;i<2;i++){
        int beam=0;
        if(f->active&&!f->results&&!f->freeze&&f->hands[i].hp>0){
            for(unsigned j=0;j<f->hands[i].shot_count;j++)beam|=f->hands[i].shot[j].kind==SMB_BEAM;
        }
        if(beam==running[i])continue;
        running[i]=beam;
        for(int j=0;j<3;j++){
            if(beam)voices[i][j]=lbAudioAx_800237A8(320004+j,91,i?76:52);
            else if(voices[i][j]>=0){lbAudioAx_800236B8(voices[i][j]);voices[i][j]=-1;}
        }
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BEAM hand=%d on=%d voices=%d,%d,%d\n",i,beam,voices[i][0],voices[i][1],voices[i][2]);
    }
}
/* One short palm slap per contact. Keep noise and the decay envelope on
 * the mixer thread. It runs at 32 kHz, independent of the render rate. */
static int smb_clap_request;
void smb_hand_clap_mix(float* out,unsigned frames,float volume){
    static unsigned sample=6400,seed=17;
    static float fast,slow,body,tail,crack,phase,thump;
    int request=__atomic_exchange_n(&smb_clap_request,0,__ATOMIC_RELAXED);
    if(request<0)sample=6400;
    if(request>0){sample=0;fast=slow=body=crack=phase=0;tail=.44f;thump=1.f;}
    for(unsigned j=0;j<frames&&sample<6400;j++,sample++){
        // Three close transients form a single broad clap with a room tail.
        if(!sample||sample==345||sample==736)crack=!sample?.86f:.68f;
        seed=1664525u*seed+1013904223u;
        float noise=(seed>>8)*(1.f/8388608.f)-1;
        // Round off the brittle top end. Layer the palm's low resonance
        // under the wider band of noise, dropping from 155 Hz to 88 Hz.
        fast+=.34f*(noise-fast);slow+=.16f*(fast-slow);
        body+=.025f*(slow-body);
        phase+=.01728f+.01316f*thump;
        float slap=(.44f*(fast-slow)+1.28f*(slow-body))*(crack+tail);
        float v=(slap+thump*(.34f*sinf(phase)+.13f*sinf(phase*1.71f)))*volume;
        out[2*j]+=v;out[2*j+1]+=v;
        crack*=.994f;tail*=.99923f;thump*=.99904f;
    }
}
unsigned smb_arena_hidden;
/* Bowser's red platform rotates while collision is republished at 30 Hz.
 * Sample its gradient once per update, then use bounded floor probes for
 * supported actors only. A missing support stays a real drop at the rim. */
static void smb_red_deck(const SmbRoyaleFrame* f){
    Vec3 origin={0,f->hand_floor+45,0},center,x,z;
    if(!m3d_DelfinoFloor(&origin,&center)||fabsf(center.y-f->hand_floor)>20)return;
    origin.x=40;if(!m3d_DelfinoFloor(&origin,&x))return;
    origin.x=0;origin.z=40;if(!m3d_DelfinoFloor(&origin,&z))return;
    float sx=(center.y-x.y)/40,sz=(center.y-z.y)/40,slope=hypotf(sx,sz);
    if(slope>.9f)return;
    for(int i=0;i<8;i++)if((f->alive&~f->platforms)&(1u<<i))for(int sub=0;sub<2;sub++){
        HSD_GObj* g=Player_GetEntityAtIndex(i,sub);if(!g)continue;
        Fighter* fp=g->user_data;
        if(fp->is_sleeping||fp->x1A5C||fp->victim_gobj)continue;
        /* A fast descent or tether can pass the whole 14-unit probe
         * between updates. Probe from above the tilted plane inside the
         * solid core only. Never extend the deck over an open ledge. */
        Vec3 pos=fp->cur_pos,floor;
        float plane=center.y-sx*pos.x-sz*pos.z;
        int core=pos.x*pos.x+pos.z*pos.z<100.f*100.f;
        pos.y=core?fmaxf(pos.y+14,plane+10):pos.y+14;
        if(!m3d_DelfinoFloor(&pos,&floor))continue;
        if(core&&fabsf(floor.y-plane)>10)continue;
        float dy=floor.y-(fp->cur_pos.y+fp->coll_data.ecb.bottom.y);
        if(dy>14&&!core)continue;
        if(fp->ground_or_air==GA_Air){
            if(dy<=.25f)continue;
            dy+=.5f; /* Enter the next landing sweep above the tilted deck. */
        }
        if(dy>14&&getenv("SMB_SMOKE"))
            fprintf(stderr,"SMB RED DECK catch seat=%d sub=%d dy=%.2f tick=%u\n",i,sub,dy,f->tick);
        if(dy< -9||(dy<=0&&fp->ground_or_air!=GA_Ground)||fabsf(dy)<.02f)continue;
        fp->cur_pos.y+=dy;fp->prev_pos.y+=dy;
        fp->coll_data.cur_pos.y+=dy;fp->coll_data.prev_pos.y+=dy;
        fp->coll_data.last_pos.y+=dy;
        HSD_JObjSetTranslate(g->hsd_obj,&fp->cur_pos);
    }
    if(slope<.012f)return;
    for(HSD_GObj* g=HSD_GObjPLinkHead[HSD_GOBJ_PLINK_ITEM];g;g=g->next){
        Item* item=g->user_data;
        if(!item||item->kind>=35||item->xDC8_word.flags.x13||!item->xCC_item_attr)continue;
        Vec3 pos=item->pos,floor;pos.y+=13;
        if(!m3d_DelfinoFloor(&pos,&floor))continue;
        float gap=item->pos.y-floor.y;
        if(gap>10||(gap>0&&item->ground_or_air!=GA_Ground))continue;
        float drag=item->xCC_item_attr->x0_is_heavy?.54f:1;
        float roll=fminf(1.25f,slope*4.f*drag);
        Vec3 delta={sx*roll/slope,fmaxf(0,-gap),sz*roll/slope};
        Vec3 next=smb_add(item->pos,delta);
        item->pos=next;
        item->x378_itemColl.cur_pos=smb_add(item->x378_itemColl.cur_pos,delta);
        if(gap< -1&&item->x40_vel.y< -1)
            item->x40_vel.y=fminf(1.7f,-item->x40_vel.y*.28f*drag);
        next.y+=6;
        if(!m3d_DelfinoFloor(&next,&floor)||next.y-floor.y>22)item->ground_or_air=GA_Air;
    }
}
int smb_embed_royale(SmbRoyaleFrame* f) {
    static unsigned retire[SMB_ROYALE_SEATS];
    /* Inactive frames with a clock deliver Adventure loot only.
     * Never switch on Royale combat, teams or HUD for these frames. */
    if(f&&!f->active&&f->tick&&!smb_battle.active){
        if(!f->container_mask)memset(smb_boxes,0,sizeof smb_boxes);
        smb_box_release(f);
        smb_battle.tick=f->tick;
        smb_battle.container_mask=f->container_mask;
        if(f->drop)smb_battle_drop(f);
        return 0;
    }
    if(f)smb_royale_platform_update(f);
    if(!f)return -1;
    smb_beam_voices(f);
    if(!f->active||f->results||f->freeze)__atomic_store_n(&smb_clap_request,-1,__ATOMIC_RELAXED);
    int new_tick=f->tick!=smb_battle.tick;
    if(new_tick&&f->active&&f->tick==205&&getenv("SMB_SMOKE")&&getenv("SMB_R_STAR_CHECK")){
        extern void ftColl_8007B7FC(Fighter*,int);
        for(unsigned seat=0;seat<8;seat++)if(f->alive&(1u<<seat)){
            HSD_GObj* g=Player_GetEntityAtIndex(seat,0);
            if(g)ftColl_8007B7FC(g->user_data,200);
        }
    }
    if(new_tick&&f->active&&f->arena_mode==2&&!f->freeze&&!f->results)smb_red_deck(f);
    unsigned prior_hidden=smb_arena_hidden;
    smb_arena_hidden=0;
    f->warp=0;
    unsigned old=smb_battle.alive;
    if(!f->active) {
        if(smb_battle.active){
            /* A result can freeze before GAME finishes its own animation.
             * Release the native status objects before the next countdown. */
            ifStatus_802F7220();
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB ROYALE cleared match graphics\n");
            for(unsigned n=0;n<SMB_ROYALE_SEATS;n++)smb_battle_caps(n,0,0,1);
            /* A live bonus fighter's gun is still owned by the move. Run
             * its normal release callbacks before clearing loose articles,
             * while both the fighter and its native item handles are valid. */
            for(unsigned n=0;n<smb_seat_limit();n++)for(unsigned sub=0;sub<2;sub++){
                HSD_GObj* g=Player_GetEntityAtIndex(n,sub);
                if(!g||!g->user_data)continue;
                Fighter* fp=g->user_data;
                if(fp->kind>=33&&!fp->is_sleeping&&(fp->take_dmg_cb||fp->death1_cb)){
                    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB article release seat=%u kind=%d\n",n,fp->kind);
                    ftCommon_8007DB58(g);
                }
            }
            smb_embed_encounter(0,NULL);
            ko_head=ko_tail=ko_phase=0;
        }
        memset(smb_boxes,0,sizeof smb_boxes);
        memset(retire,0,sizeof retire);
        memset(&smb_battle,0,sizeof smb_battle);
        return 0;
    }
    if(!smb_battle.active) {
        memset(smb_boxes,0,sizeof smb_boxes);
        for(int i=4;i<SMB_ROYALE_SEATS;i++)if(Player_GetEntity(i))return -2;
        smb_embed_encounter(0,NULL);
    }
    if(f->metal_pickup||f->vanish_pickup){
        for(unsigned n=0;n<SMB_ROYALE_SEATS;n++){
            unsigned bit=(1u<<n)&f->alive;
            if(bit&(f->metal_pickup|f->vanish_pickup))
                smb_battle_caps(n,bit&f->metal_pickup,bit&f->vanish_pickup,0);
        }
        f->metal_pickup=f->vanish_pickup=0;
    }
    if(f->results&&!smb_battle.results){
        extern void smb_audio_discard_boot_voices(void);
        smb_audio_discard_boot_voices();
        ko_head=ko_tail=ko_phase=0;
    }
    smb_box_release(f);
    if(f->drop)smb_battle_drop(f);
    for(int i=0;i<SMB_ROYALE_SEATS;i++)f->healing[i]+=smb_battle.healing[i];
    /* Process each death edge just once, even with two native steps per tick. */
    for(int i=0;i<2;i++){
        if(!i&&f->tick==300&&smb_battle.tick!=300&&getenv("SMB_SMOKE")&&getenv("SMB_R_ATTACH_TEST")){
            HSD_GObj* actor=Player_GetEntity(0);
            if(actor&&((Fighter*)actor->user_data)->kind==38){
                EF_QueuedEffect* queued=NULL;
                efAsync_Spawn(actor,&queued,EF_SPAWN_ATTACH,6000,actor->hsd_obj);
                efAsync_QueueFlush(actor,&queued);
                fprintf(stderr,"SMB ARENA attachment passed tick=%u\n",f->tick);
            }
        }
        if(!i&&!f->results&&f->hand_clip[0]==8&&f->hand_clip[1]==8&&
           f->hand_phase[0]>=140&&f->hand_phase[0]<150&&
           (smb_battle.hand_clip[0]!=8||smb_battle.hand_phase[0]<140)){
            const float *a=f->hands[0].pos,*b=f->hands[1].pos;
            float dx=b[0]-a[0],dz=b[2]-a[2],len=hypotf(dx,dz);
            for(unsigned seat=0;seat<8;seat++)if((f->alive&(1u<<seat))&&len>1)
                for(int sub=0;sub<2;sub++){
                    HSD_GObj* actor=Player_GetEntityAtIndex(seat,sub);
                    if(!actor)continue;
                    Fighter* fp=actor->user_data;
                    float x=fp->cur_pos.x-(a[0]+b[0])*.5f,z=fp->cur_pos.z-(a[2]+b[2])*.5f;
                    if(fp->is_sleeping||fp->victim_gobj||fp->x1A5C||fp->ground_or_air!=GA_Ground||
                       fabsf(fp->cur_pos.y-f->hands[0].floor)>20||fabsf(dx*z-dz*x)>len*18||
                       fabsf(dx*x+dz*z)>len*(len*.5f+4))continue;
                    extern void ftCo_800C318C(Fighter_GObj*,bool);
                    ftCo_800C318C(actor,false);
                }
        }
        if(f->tick!=smb_battle.tick&&!f->results){
            const SmbArenaHand* hand=&f->hands[i];
            for(unsigned j=0;j<hand->shot_count;j++){
                const SmbHandShot* s=&hand->shot[j];
                if(s->kind==SMB_BEAM&&((f->tick+3*j+5*i)%12)==0){
                    Vec3 contact={s->to[0],s->to[1],s->to[2]};
                    efSync_Spawn(0x405,NULL,&contact);
                }
                if(s->kind!=SMB_BURST)continue;
                int old=0;
                for(unsigned k=0;k<smb_battle.hands[i].shot_count;k++){
                    const SmbHandShot* prev=&smb_battle.hands[i].shot[k];
                    if(prev->id==s->id&&prev->kind==SMB_BURST)old=1;
                }
                if(!old){
                    Vec3 p={s->to[0],s->to[1]+3,s->to[2]};
                    efSync_Spawn(0x42d,NULL,&p);
                    efSync_Spawn(0x407,NULL,&p);
                    lbAudioAx_800237A8(117,110,64);
                    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BOMB impact id=%u\n",s->id);
                }
            }
            if(hand->hp>0&&hand->hp<smb_battle.hands[i].hp&&!f->hand_entry[i]){
                Vec3 p={hand->pos[0],hand->pos[1]-4,hand->pos[2]};
                efSync_Spawn(0x42d,NULL,&p);
                lbAudioAx_800237A8(118,104,i?80:48);
            }
        }
        /* Host emits one packed event per hand at 30 Hz. The fighter
         * simulation runs twice per host frame. */
        if(f->tick!=smb_battle.tick&&f->hand_fx[i]){
            unsigned sound=f->hand_fx[i]&0xfffff,fx=f->hand_fx[i]>>20;
            int clap=!i&&sound==225&&fx==0x22f;
            int played=sound?lbAudioAx_800237A8(sound,clap?98:110,clap?64:i?82:46):-1;
            if(clap&&!f->freeze&&!f->results){
                __atomic_store_n(&smb_clap_request,1,__ATOMIC_RELAXED);
                if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB CLAP tick=%u voice=%d\n",f->tick,played);
            }
            if(fx){
                const SmbArenaHand* hand=&f->hands[i];
                Vec3 p={hand->pos[0],hand->floor+2,hand->pos[2]};
                if(fx==0x42d||fx==0x233||clap)p.y=hand->pos[1];
                if(fx==0x3f8){
                    float side=((unsigned)f->hand_phase[i]/24)%2?4.f:-4.f;
                    p.x+=side*cosf(hand->yaw);p.z-=side*sinf(hand->yaw);
                }
                if((f->hand_clip[i]==30&&fx==0x40c)||(f->hand_clip[i]==1&&fx==0x219)){
                    float dx=p.x-smb_battle.hands[i].pos[0],dz=p.z-smb_battle.hands[i].pos[2];
                    float len=hypotf(dx,dz);
                    if(len>.1f){p.x-=dx*16/len;p.z-=dz*16/len;}
                }
                if(fx==0x3fc){
                    /* Two overlapping shock rings leave circular seams at the floor. */
                    efSync_Spawn(0x42d,NULL,&p);
                    if(f->hand_clip[i]!=10)efSync_Spawn(0x40f,NULL,&p);
                    else efSync_Spawn(0x407,NULL,&p);
                    for(int j=-1;j<=1;j+=2){
                        Vec3 dust={p.x+j*9,p.y,p.z};
                        efSync_Spawn(0x407,NULL,&dust);
                    }
                }else if(fx!=0x407&&fx!=0x3fb&&fx!=0x3f8)p.y=hand->pos[1];
                if(i&&f->hand_clip[i]==9&&fx==0x3f3){
                    p.x=(p.x+f->hands[0].pos[0])*.5f;
                    p.y=(p.y+f->hands[0].pos[1])*.5f;
                    p.z=(p.z+f->hands[0].pos[2])*.5f;
                    efSync_Spawn(0x40f,NULL,&p);
                    efSync_Spawn(0x42d,NULL,&p);
                    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB FIST IMPACT tick=%u\n",f->tick);
                }
                if(i&&fx==0x219&&f->hand_clip[i]!=1&&f->tick-smb_digit_tick[i]<=2){
                    for(int j=(f->tick/5)%4;j<4;j+=4){
                        Vec3 glint;memcpy(&glint,smb_digit[i][j],sizeof glint);
                        efSync_Spawn(0x42d,NULL,&glint);
                    }
                }
                /* Only dispatch generators whose sole argument is a position.
                 * Fighter attachments read additional arguments and require an owner. */
                switch(fx){
                    case 0x407:case 0x405:case 0x40c:case 0x3f3:case 0x40f:case 0x420:
                        efSync_Spawn(fx,NULL,&p);break;
                    case 0x3f8:case 0x3fb:efSync_Spawn(0x407,NULL,&p);break;
                    case 0x3fc:break;
                    default:efSync_Spawn(0x42d,NULL,&p);break;
                }
            }
            f->hand_fx[i]=0;
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB HAND FX hand=%d sound=%u handle=%d fx=%x tick=%u\n",i,sound,played,fx,f->tick);
        }
        /* Use a dedicated voice per boss. The 30 Hz entry edge is shared
         * by both native substeps and does not advance while paused. */
        if(f->hand_entry[i]==SMB_HAND_LAUGH_TICK&&smb_battle.hand_entry[i]!=SMB_HAND_LAUGH_TICK){
            int voice=lbAudioAx_80023870(320001+i,127,i?77:51,SMB_HAND_VOICE_TRACK+i);
            fprintf(stderr,"SMB ARENA entrance hand=%d laugh=%d tick=%u\n",i,voice,f->tick);
        }
        unsigned age=f->hand_death[i];
        if(!age||age==smb_battle.hand_death[i])continue;
        Vec3 pos={f->hands[i].pos[0],f->hands[i].pos[1],f->hands[i].pos[2]};
        if(!smb_battle.hand_death[i]){
            int voice=lbAudioAx_800237A8(320000,119,i?83:45);
            fprintf(stderr,"SMB ARENA defeat hand=%d scream=%d\n",i,voice);
        }
        if(age<86&&age%(age<48?6:4)==0){
            Vec3 pop={pos.x+10*cosf(age),pos.y+5*sinf(age*.71f),pos.z+8*sinf(age)};
            efSync_Spawn(0x42d,NULL,&pop);
            if(age%12==0||age==80){
                if(age==24||age==60||age==80)efSync_Spawn(0x40f,NULL,&pop);
                efSync_Spawn(0x420,NULL,&pop);
                lbAudioAx_800237A8(117,48,i?78:50);
            }
        }
        if(age==32||age==65){
            float a=i?-1.2f:1.2f;
            efSync_Spawn(0x408,NULL,&pos,&a);
        }
        if(age==90){
            int sound=lbAudioAx_800237A8(i?118:320019,126,64);
            efSync_Spawn(0x42D,NULL,&pos);
            efSync_Spawn(0x40f,NULL,&pos);
            for(int side=-1;side<=1;side+=2){
                Vec3 burst={pos.x+side*9,pos.y+4,pos.z};
                efSync_Spawn(0x40f,NULL,&burst);
            }
            for(int k=0;k<6;k++){
                float a=k*1.0472f;
                Vec3 puff={pos.x+11*cosf(a),pos.y+9*sinf(a),pos.z};
                efSync_Spawn(0x420,NULL,&puff);
            }
            fprintf(stderr,"SMB ARENA burst hand=%d sound=%d\n",i,sound);
        }
    }
    if(f->tick!=smb_battle.tick)smb_last_battle=smb_battle;
    if(f->stock_art){
        extern void smb_stock_tiles(unsigned,unsigned char (*)[24*24*4]);
        smb_stock_tiles(f->alive,f->stock_art);
        f->stock_art=NULL;
    }
    smb_battle=*f;
    memset(smb_battle.healing,0,sizeof smb_battle.healing);
    for(unsigned n=0;n<SMB_ROYALE_SEATS;n++) {
        HSD_GObj* obj=Player_GetEntity(n);
        f->attacker[n]=99;
        if(!obj)continue;
        Fighter* fp=obj->user_data;
        unsigned bit=1u<<n;
        if(f->pad[n].magic==0x5441494cu&&!f->freeze&&!f->results){
            float angle=f->pad[n].platform_yaw;
            m3d_SetLane(fp,sinf(angle)*fp->facing_dir,cosf(angle)*fp->facing_dir);
        }
        if(!n&&getenv("SMB_SMOKE")&&getenv("SMB_R_CARRY")&&f->tick%5==0)
            fprintf(stderr,"SMB CARRY tick=%u held=%d motion=%d x=%.2f z=%.2f\n",
                f->tick,fp->item_gobj?itGetKind(fp->item_gobj):-1,fp->motion_id,fp->cur_pos.x,fp->cur_pos.z);
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_POWER_TEST")&&f->tick%10==0){
            fprintf(stderr,"SMB EFFECT seat=%u tick=%u metal=%d cloak=%d refract=%d weight=%.2f gravity=%.3f timers=%d,%d jump=%.3f hop=%.3f\n",
                n,f->tick,fp->is_metal,fp->x2226_b4,fp->x2226_b5,fp->co_attrs.weight,fp->co_attrs.gravity,(int)fp->metal_timer,(int)fp->x2030,fp->co_attrs.jump_v_initial_velocity,fp->co_attrs.hop_v_initial_velocity);
            if(f->tick==260||f->tick==330){
                if(fp->is_metal)fp->metal_timer=4;
                if(fp->x2226_b4)fp->x2030=4;
            }
        }
        if(!(f->alive&bit)) {
            if(old&bit) {
                Player_SetSlottype(n,Gm_PKind_Human);
                smb_battle_caps(n,0,0,1);
                retire[n]=f->tick+135;
                for(unsigned j=0;j<2;j++){
                    HSD_GObj* g=Player_GetEntityAtIndex(n,j);
                    if(!g)continue;
                    Fighter* down=g->user_data;
                    if(down->is_sleeping)continue;
                    down->stamina_dead=true;
                    down->x2224_b3=true;
                    Fighter_ResetInputData_80068854(g);
                    ftCo_800C8D00(g);
                    down->self_vel=down->x8c_kb_vel=down->xD4_unk_vel=(Vec3){0};
                    down->gr_vel=down->xF0_ground_kb_vel=down->xF4_ground_attacker_shield_kb_vel=0;
                    if(!j){
                        FtSFX* bank=DP(FtSFX,down->ft_data->x4C_sfx);
                        if(bank&&(int)bank->xC>0)fn_800C8E40(down,bank);
                        else {
                            extern void smb_native_damage_voice(Fighter*);
                            smb_native_damage_voice(down);
                        }
                        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB KO voice seat=%u id=%d tick=%u\n",n,bank?(int)bank->xC:-1,f->tick);
                    }
                }
                /* Stamina KO calls the fighter's damage callback, which may
                 * still detach a live article (e.g. Ness's yo-yo). */
                smb_native_clear_npc_items(n);
            }else if(retire[n]&&f->tick>=retire[n]){
                retire[n]=0;
                Vec3 smoke=fp->cur_pos;smoke.y+=5;
                efSync_Spawn(0x420,NULL,&smoke);
                if(n){smb_embed_npc_wait(n);encounter_visible&=~bit;}
                else for(unsigned j=0;j<2;j++){
                    HSD_GObj* g=Player_GetEntityAtIndex(0,j);
                    if(g){npc_sleeping[0][j]=g;m3d_ExitLocal(g->user_data);ftCo_800BFD04(g);}
                }
            }
            continue;
        }
        if(!(old&bit)&&f->tick){
            retire[n]=0;
            Vec3 smoke=fp->cur_pos;smoke.y+=5;
            efSync_Spawn(0x420,NULL,&smoke);
            SmbNpc state;
            if(smb_embed_npc(n,f->start[n],&state))return -3;
            encounter_visible|=bit;
            f->healing[n]=0;
        }
        if(f->active&&(fp->motion_id==ftCo_MS_WarpStarJump||fp->motion_id==ftCo_MS_WarpStarFall)){
            if(f->arena_mode)f->warp|=bit;
            if(getenv("SMB_SMOKE")&&getenv("SMB_R_WARP"))
                fprintf(stderr,"SMB WARP seat=%u tick=%u falling=%d rise=%.2f\n",n,f->tick,fp->motion_id==ftCo_MS_WarpStarFall,fp->cur_pos.y-fp->mv.co.warpstar.cur_pos.y);
        }
        // A hand constraint has no fighter grab owner. Never leave a grounded
        // motion suspended in the air after a squeeze, escape or interruption.
        int constrained=(prior_hidden&bit)!=0;
        if((f->hands[0].hp>0||f->hands[1].hp>0)&&!(f->platforms&bit)&&!f->results){
            int held=0;
            for(int i=0;i<2;i++){
                const SmbArenaHand* h=&f->hands[i];
                if(h->hold!=n+1||h->hp<=0||f->hand_final||f->freeze||fp->victim_gobj||fp->x1A5C)continue;
                /* A short position constraint only. Never put a fighter in
                 * a capture state owned by a nonexistent fighter slot. */
                if(fp->is_sleeping||fp->stamina_dead)continue;
                if(fp->ground_or_air==GA_Ground){ftCommon_8007D5D4(fp);ftCo_Fall_Enter(obj);}
                smb_arena_hidden|=bit;
                // Apply a squeeze through the regular damage queue without
                // starting a fighter-owned throw or interrupting mash input.
                unsigned phase=f->hand_phase[i],clip=f->hand_clip[i];
                if(new_tick&&((clip==36&&phase%26==7)||(clip==41&&phase%32==24))){
                    float amount=clip==41?3.f:i?5.f:4.f;
                    Fighter_TakeDamage_8006CC7C(fp,amount);
                    Vec3 grip={h->pos[0],h->pos[1],h->pos[2]};
                    efSync_Spawn(0x42d,NULL,&grip);
                    lbAudioAx_800237A8(i?10:9,95,i?76:52);
                    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB SQUEEZE hand=%d seat=%u damage=%.0f tick=%u\n",i,n,amount,f->tick);
                }
                fp->cur_pos=(Vec3){h->pos[0],fmaxf(h->floor+.5f,h->pos[1]-7),h->pos[2]};
                if(f->tick-smb_digit_tick[i]<=2){
                    fp->cur_pos.x+=smb_grip_offset[i][0];fp->cur_pos.z+=smb_grip_offset[i][2];
                    fp->cur_pos.y=fmaxf(h->floor+.5f,fp->cur_pos.y+smb_grip_offset[i][1]);
                }
                fp->self_vel=fp->x8c_kb_vel=(Vec3){0};
                held=1;break;
            }
            if(!held)smb_palm_contact(fp,f);
            HSD_GObj* sub=Player_GetEntityAtIndex(n,1);
            if(sub)smb_palm_contact(sub->user_data,f);
        }
        if(constrained&&!(smb_arena_hidden&bit)&&!f->results&&!f->freeze&&!fp->victim_gobj&&!fp->x1A5C&&
           !fp->is_sleeping&&!fp->stamina_dead&&!(f->platforms&bit)){
            fp->input_disabled=false;
            if(!fp->phys_cb||!fp->coll_cb){ftCommon_8007D5D4(fp);ftCo_Fall_Enter(obj);}
        }
        int controller=f->freeze||f->finale||(f->human&bit);
        int type=controller?Gm_PKind_Human:Gm_PKind_Cpu;
        if(Player_GetPlayerSlotType(n)!=type){
            Player_SetSlottype(n,type);
            if(!controller)fp->cpu.kind=4;
        }
        if(fp->dmg.x1868_source)for(unsigned k=0;k<SMB_ROYALE_SEATS;k++)
            if(fp->dmg.x1868_source==Player_GetEntity(k)||fp->dmg.x1868_source==Player_GetEntityAtIndex(k,1))f->attacker[n]=k;
    }
    extern void smb_last_seconds(unsigned,unsigned);
    if(f->cue>=31&&f->cue<=35){
        static const int calls[]={0,0x7C858,0x7C862,0x7C85F,0x7C854,0x7C853};
        unsigned digit=f->cue-30;
        smb_last_seconds(digit,f->tick);
        int voice=lbAudioAx_800237A8(calls[digit],127,64);
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BUZZER %u voice=%d\n",digit,voice);
    }else if(f->cue==3||f->cue==4||f->cue==5||f->cue==30) {
        unsigned index=f->cue==30?0:f->cue;
        smb_last_seconds(0,f->tick);
        Element_803F9628* entry=&ifStatus_803F9628[index];
        if(entry->x14)ifStatus_802F6EA4(index,-1,-1,0,NULL,NULL);
        else lbAudioAx_800237A8(entry->xC,127,64);
        fprintf(stderr,"SMB ROYALE intro cue=%u graphic=%d\n",f->cue,entry->x14!=NULL);
    } else if(f->cue==12){
        /* Use only the single-player voice, without the bonus-stage banner. */
        ifStatus_802F7220();
        int voice=lbAudioAx_80023870(40008,127,64,0x19);
        fprintf(stderr,"SMB ROYALE Failure voice=%d\n",voice);
    } else if(f->cue==11){
        int voice=lbAudioAx_800237A8(0xC355,127,64);
        fprintf(stderr,"SMB ROYALE winner phrase=%d\n",voice);
    } else if(f->cue>=40&&f->cue<44){
        int voice=lbAudioAx_80023870(0x7C859+f->cue-40,117,64,0x19);
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB PLAYER CALL number=%u voice=%d\n",f->cue-39,voice);
    } else if(f->cue>=20&&f->cue<28){
        unsigned name=Player_GetPlayerCharacter(f->cue-20);
        int sound=name<27?smb_fighter_calls[name]:SMB_BONUS_CALL;
        int voice=lbAudioAx_80023870(sound,127,64,0x19);
        fprintf(stderr,"SMB ROYALE winner call=%d name=%u sound=%x\n",voice,name,sound);
    } else if(f->cue==10) {
        lbAudioAx_80026F2C(0x12);
        lbAudioAx_8002702C(6,0x100000038ULL);
        lbAudioAx_80027168();lbAudioAx_80027648();lbAudioAx_8002785C();
        int voice=lbAudioAx_80023870(30005,127,64,0x19);
        fprintf(stderr,"SMB ROYALE Melee voice=%d\n",voice);
    }
    return 0;
}
