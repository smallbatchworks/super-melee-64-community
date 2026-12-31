#ifndef SM64_ROYALE_H
#define SM64_ROYALE_H
#include "bridge_protocol.h"
#define R_TERRAIN_SIZE 224
typedef struct {
    float anchor[3],extent,pin[128][3];
    unsigned version;
    int count;
    unsigned char rgba[R_TERRAIN_SIZE*R_TERRAIN_SIZE][4];
} RoyaleTerrain;
const RoyaleTerrain* smb_royale_terrain(void);
enum { R_OFF, R_TRAVEL, R_INTRO, R_FIGHT, R_BOSS, R_END, R_RETURN };
enum { R_COURSE, R_ARENA, R_DUOS };
enum { R_FREQ_NONE, R_FREQ_VERY_LOW, R_FREQ_LOW, R_FREQ_MEDIUM, R_FREQ_HIGH, R_FREQ_VERY_HIGH, R_FREQ_COUNT };
typedef struct {
    unsigned points,best,coins,max_coins,unique,stars,courses,fights,wins,falls;
} AdventureRecord;
int smb_adventure_record(const char*,AdventureRecord*);
typedef struct {
    unsigned score,kos,healed,dealt,boss,falls,coins,seconds,rank,flags;
} RoyaleRecord;
int smb_royale_best(unsigned mode,unsigned seat,unsigned fighter,RoyaleRecord* out);
static const int r_awards[]={50000,2500,10000,7000,80000,1500,1000};
enum { RS_CLEAR=1,RS_FAST=2,RS_CLEAN=4,RS_PERFECT=8,RS_CRAZY=16,RS_KO=32,RS_DAMAGE=64 };
typedef struct {
    RoyaleRecord run,best;
    float healed,dealt,boss_damage;
    unsigned falls,hurt,crazy_ko,new_best;
    struct {
        int remaining,wet,metal,surface,present;
        float heal,hurt;
    } air[2];
    unsigned stocks,respawn,pad_until,place;
    unsigned launched_until,coins,reds,turbo_until;
    float launch[3];
    unsigned character,costume,cell,form,kos,credit,last_hit,flash,storm_flash;
    float hp,damage,xyz[3];
    char name[32];
} RoyaleFighter;
typedef struct { float xyz[3];unsigned type,expiry,touching,denied_until,collected_until; } RoyaleDrop;
typedef struct {
    unsigned stats_row,stats_detail,stats_field,stats_keyboard,pause_target;
    unsigned shared,live_stats,timer_option,stocks,hand_tick,sky_break,record_seat,record_error,prompt_port;
    unsigned state,mode,map,level,items,people,alive,tick,time,rng,menu,winner;
    int boss_hp,boss_max,failed;
    unsigned platforms,visible,listener,preset,showcase,reward;
    unsigned frequency,next_drop;
    unsigned long long item_mask;
    int views,seat[4],rect[4][4],current_view;
    struct {
        float yaw,pan,tilt,elevation,pitch,distance,ko_focus[3],ko_zoom;
        int returning;
    } orbit[4];
    struct {
        int target,next,held,fade;
        unsigned hold;
        float focus[3];
    } watch[4];
    float eye_rotation[3][3];
    float eye_delta[3],local_view[4][12],local_proj[4][16];
    float opening,low,boss[3],hand_hp[2];
    float arena[3],route[3][2];
    unsigned hand_windup,hand_impact[2],boss_win,leaderboard,exit_tick,exit_action;
    float start[SMB_ROYALE_SEATS][3];
    float center[3],radius,camera[3],zoom,pitch,view[12],projection[16];
    unsigned char stock_art[SMB_ROYALE_SEATS][24*24*4];
    int stock_dirty;
    RoyaleFighter p[SMB_ROYALE_SEATS];
    RoyaleDrop drops[5];
    char notice[96];
    unsigned notice_until,disabled;
} Royale;
#define R_ITEM(n) (1ULL<<(n))
#define R_ALL (R_ITEM(38)-1)
#define R_HEALS (R_ITEM(8)|R_ITEM(9)|R_ITEM(18)|R_ITEM(35)|R_ITEM(36)|R_ITEM(37))
static inline unsigned long long r_specials(unsigned map){
    static const unsigned char slots[]={6,28,14,17,7,19,25,30,2,20,16,5,15,21,13,23,12,11,22};
    return R_ITEM(slots[map%19])|(map==15?R_ITEM(24):map==18?(R_ITEM(29)|R_ITEM(34)):0);
}
#define R_PAD_HALF 10.f
#define R_GO_TICK 186
extern Royale royale;
extern unsigned r_start_hp,r_cap_hp;
void r_tally(unsigned);
int r_show_live(void);

static inline unsigned r_limit_ticks(void){
    return royale.timer_option<8?(3+royale.timer_option)*1800u:0;
}
static inline unsigned r_elapsed_ticks(void){
    return royale.tick>R_GO_TICK?royale.tick-R_GO_TICK:0;
}
static inline int r_time_up(void){
    return r_limit_ticks()&&r_elapsed_ticks()>=r_limit_ticks();
}
static inline int r_counting(void){
    return (royale.state==R_FIGHT||royale.state==R_BOSS)&&!royale.reward&&r_limit_ticks()&&r_elapsed_ticks()+150>=r_limit_ticks();
}
static inline unsigned r_roster(void){return 0xffu&~(royale.disabled&0xf0u);}
static inline unsigned r_roster_size(void){return smb_seat_count(r_roster());}
static inline unsigned r_boss_threshold(void){return (r_roster_size()+1)/2;}
static inline unsigned r_team(unsigned seat){
    return royale.mode==R_DUOS?smb_duo_team(r_roster(),seat):seat;
}
static inline int r_partner(unsigned seat){
    for(unsigned i=0;i<SMB_ROYALE_SEATS;i++)
        if(i!=seat&&(r_roster()&(1u<<i))&&r_team(i)==r_team(seat))return (int)i;
    return -1;
}
#include <math.h>
#include <string.h>
/* Use the same ordering for the live board, time-up and podium.
 * Compare visible values, never let seat order break a competitive tie. */
typedef struct {unsigned lives,hp,kos,damage;} RStanding;
static inline void r_standings_values(RStanding values[8]){
    memset(values,0,8*sizeof *values);
    for(unsigned i=0;i<8;i++)if(r_roster()&(1u<<i)){
        const RoyaleFighter* p=&royale.p[i];
        RStanding* t=&values[r_team(i)];
        t->lives+=p->stocks;
        if(p->stocks)t->hp+=p->respawn?r_start_hp:(unsigned)ceilf(fmaxf(0,p->hp));
        t->kos+=p->kos;
        t->damage+=(unsigned)(p->dealt+.5f)+(unsigned)(p->boss_damage+.5f);
    }
}
static inline int r_compare(RStanding a,RStanding b){
    if(a.lives!=b.lives)return a.lives>b.lives?1:-1;
    if(!a.lives)return 0;
    if(a.hp!=b.hp)return a.hp>b.hp?1:-1;
    if(a.kos!=b.kos)return a.kos>b.kos?1:-1;
    return (a.damage>b.damage)-(a.damage<b.damage);
}
extern SmbAdventureParty adventure_party;
int royale_local_available(void);
extern int royale_adventure_items;
typedef struct {unsigned preset,frequency;unsigned long long item_mask;} AdventureItems;
extern AdventureItems adventure_items;
static inline unsigned royale_random(void) {
    unsigned x=royale.rng?royale.rng:1;
    x^=x<<13;x^=x>>17;x^=x<<5;
    return royale.rng=x;
}
#endif
