#ifndef SM64_MELEE_BRIDGE_PROTOCOL_H
#define SM64_MELEE_BRIDGE_PROTOCOL_H
#include <stdint.h>
#define SMB_MAGIC 0x534d423eu
#define SMB_BONES 128
#define SMB_ITEMS 64
#define SMB_HITS 268
#define SMB_HIT_LIGHT_PROJECTILE 64u
#define SMB_SOUNDS 128
typedef struct {uint32_t sequence,source,sound;uint8_t owner,owner_sub,type,volume,pan,flags;uint16_t duration;float position[3];} SmbSound;
typedef struct {uint32_t id,kind,motion,flags;float position[3],velocity[3],frame,rotation[4],scale[3];uint32_t animation_index,model_flags,owner,owner_sub,joint_hidden[4],dobj_hidden[4];} SmbItem;
typedef struct {uint32_t source,kind,flags,index;float start[3],end[3],radius,damage;int32_t kb_angle;uint32_t growth,fixed,base,element,severity,sound,owner,owner_sub,rehit;} SmbHit;
/* Private same-host little-endian boundary, versioned and fixed-width.
 * Version 14 adds an encounter-round serial for repeatable authored rounds.
 * Version 13 adds actual-damage events, cumulative grab damage and pending
 * CPU air damage during encounter-authority handoff.
 * Version 12 adds independent swim-depth controls and resource-aware water
 * transitions. Version 11 adds per-actor environment sampling and transfers CPU air
 * reserves with encounter authority. Version 10 introduced independent partners,
 * article presentation, authored combat, model selection and sound data. Network packets serialize bounded
 * chunks of these fields. */
/* Only actual locomotion/crouching may receive host-supplied slide travel. */
static inline int smb_slide_locomotion(unsigned motion) {
    return (motion>=14&&motion<24)||(motion>=39&&motion<=43);
}
#define SMB_SWIM_UP 0x10000u
#define SMB_SWIM_DOWN 0x20000u
#define SMB_PAD_BUTTONS 0xffffu
#define SMB_JUMPS_SPENT 4u
#define SMB_RENDER_DOOR (1u<<14)
#define SMB_DOWN_ATTACK 1u
#define SMB_WALL_KICK 2u
#define SMB_INHALE_ACTIVE 16u
#define SMB_INHALE_RELEASE 32u
#define SMB_INHALE_CAUGHT 64u
#define SMB_INHALE_SWALLOWED 128u
#define SMB_INHALE_OCCUPIED 256u
#define SMB_HEAVY_BOX_IMPACT 512u
#define SMB_DEDEDE_JUMP_LAND 1024u
#define SMB_DEDEDE_DASH_IMPACT 2048u
#define SMB_DEDEDE_HAMMER_CHARGE 4096u
#define SMB_DEDEDE_HAMMER_RELEASE 8192u
#define SMB_ENV_INHALE_SMALL 0x4000u
#define SMB_ENV_INHALE_KOOPA 0x8000u
#define SMB_ENV_INHALE_MASK (SMB_ENV_INHALE_SMALL|SMB_ENV_INHALE_KOOPA)
#define SMB_ENV_INHALE_SPIT_ONLY SMB_ENV_INHALE_MASK
#define SMB_ENV_POLE_EXIT 0x08000000u
#define SMB_ENV_POLE_ATTACK 0x04000000u
#define SMB_ENV_POLE_DROP 0x02000000u
#define SMB_ENV_HARD_LANDING 0x01000000u
#define SMB_ENV_DIALOG_SUPPORT 0x00800000u
#define SMB_ENV_WING_EXIT 0x00400000u
#define SMB_ENV_BULLY_SHOVE 0x00200000u /* slope_velocity carries away direction and knockback. */
#define SMB_ENV_BOUNCE 0x20000000u
#define SMB_ENV_RESUME_FACING 0x10000000u /* platform_yaw holds one-shot world yaw on flag-4 resume. */
#define SMB_ENV_NO_LEDGE 0x40000000u
#define SMB_ENV_COLD_WATER_BOUNCE 0x00100000u
#define SMB_ACTOR_COLD_WATER_BOUNCE 16u
#define SMB_ENV_LAVA_BOUNCE 0x80000000u /* slope_velocity holds horizontal launch heading and damage, with heading length 2 for wall or ceiling escape. */
#define SMB_ENV_WATER 512u
#define SMB_ENV_SHELL 1024u
#define SMB_ENV_WING 2048u
#define SMB_ENV_METAL 4096u
#define SMB_ENV_CAP_MANAGED 8192u
#define SMB_ENV_HOSTED (SMB_ENV_SHELL|SMB_ENV_WING)
/* Existing triangle flag: solid/standable, but never a native cliff target. */
#define SMB_SURFACE_NO_LEDGE 4u
#define SMB_SURFACE_VANISH 16u
#define SMB_SURFACE_NO_WALL_JUMP 32u
typedef struct {
    uint32_t magic, sequence, buttons, flags;
    float stick_x, stick_y, camera_yaw, x, y, z, platform_yaw;
    /* Host units -> Melee units per 60 Hz tick. Flag 32: slide travel;
     * flag 128: one-shot launch velocity; flag 256: cannon launch source. */
    float slope_velocity[3],spawn_headroom;
    float look_x,look_y;
    float water_level;
} SmbInput;
/* Optional local battle interface. Adventure and network packets are unchanged. */
#define SMB_ROYALE_SEATS 8
/* Low bits 1 and 2 already request CPU travel and a jump. */
#define SMB_CPU_ESCAPE 4u
#define SMB_CPU_RECOVER 8u
#define SMB_CPU_COURSE_STRIKE 0x40000000u
/* Keep controller/CPU numbers stable across holes in the roster. Pair
 * adjacent enabled seats once, never re-pair survivors after a KO. */
static inline unsigned smb_seat_count(unsigned mask){
    unsigned count=0;
    for(;mask;mask&=mask-1)count++;
    return count;
}
static inline unsigned smb_duo_team(unsigned roster,unsigned seat){
    return smb_seat_count(roster&((1u<<seat)-1))/2;
}
/* Both supplied Entry clips have 475 frames at 60 Hz. The host advances
 * two animation frames per update. Entry counters are one-based. */
#define SMB_HAND_ENTRY_TICKS ((475+1)/2)
#define SMB_HAND_STAGGER 66
#define SMB_HAND_LAUGH_TICK 13
#define SMB_HAND_VOICE_TRACK 1000
#define SMB_HAND_READY(i) (SMB_HAND_ENTRY_TICKS+SMB_HAND_STAGGER*(i))
enum { SMB_BEAM=1, SMB_BULLET, SMB_BOMB, SMB_BURST };
typedef struct { float from[3],to[3],size; unsigned kind,id; } SmbHandShot;
typedef struct {
    float pos[3],yaw,tilt,curl,hp;
    float floor,plant;
    unsigned hold,shot_count;
    SmbHandShot shot[8];
} SmbArenaHand;
typedef struct {
    unsigned active, duo_roster, human, alive, freeze, finale, cue;
    SmbInput pad[SMB_ROYALE_SEATS];
    unsigned attacker[SMB_ROYALE_SEATS];
    unsigned platforms;
    float start[SMB_ROYALE_SEATS][3];
    unsigned tick, drop, healing[SMB_ROYALE_SEATS];
    unsigned results;
    unsigned long long container_mask;
    float drop_pos[3];
    SmbArenaHand hands[2];
    float hand_roll[2],hand_flex[2];
    unsigned hand_clip[2];
    float hand_phase[2],hand_mix[2];
    unsigned hand_death[2],hand_final,drowned,turbo,hand_entry[2];
    unsigned metal_pickup,vanish_pickup,hand_fx[2];
    float hand_floor;
    unsigned arena_mode,warp;
    /* Optional synchronous output, one 24x24 RGBA tile per fighter. */
    unsigned char (*stock_art)[24*24*4];
} SmbRoyaleFrame;
/* Local Adventure companions use the first seats after P1. The remainder
 * stay available for the current course's opponents. Never sent on the wire. */
typedef struct {
    unsigned count,character[3],costume[3],port[3];
    SmbInput pad[3];
} SmbAdventureParty;
typedef struct {float eye[3],target[3],fov,yaw;} SmbCamera;
typedef struct {uint32_t kind,motion,level,target,hitboxes;float position[3],percent;uint32_t suspended,grounded,damage_flight,costume;float knockback;} SmbNpc;
typedef struct {uint32_t character[3],costume[3];} SmbEncounter;
/* Coop Deluxe transports this beside its normal authoritative player state.
 * Peers send authored motion/frame, never native pointers or disc structures. */
typedef struct {uint32_t model_count;int32_t part[12];uint32_t dobj_hidden[8];} SmbFighterModel;
typedef struct {
    uint32_t kind,motion,grounded,caps;
    float frame,percent,position[3],facing[3],velocity[3];
    SmbFighterModel model;
} SmbFighterState;
typedef struct {
    uint32_t version,character,costume,kind,motion,grounded,caps;
    float frame,percent,position[3],facing[3],velocity[3];
    SmbFighterModel model;
    uint32_t partner_active;SmbFighterState partner;
} SmbRemote;
typedef struct {
    uint32_t version,sequence,authority,level,area,act,course,key,wave,waves,count,active_mask,defeated_mask;
    uint32_t ko_serial[3],ko_star_mask;float ko_position[3][3];
    uint32_t cpu_level[3],mode,next_wave_delay;SmbRemote fighter[3];
    uint32_t npc_air_valid,npc_air[3][2];float npc_air_hurt[3][2];
    uint32_t round_serial;
} SmbCampaign;
typedef struct {
    uint32_t version,sequence,item_count,hit_count;
    SmbItem item[SMB_ITEMS];SmbHit hit[SMB_HITS];
} SmbNetFrame;
typedef struct {
    uint32_t version,id,phase,catcher,catcher_sub,victim,victim_sub;
    SmbFighterState catcher_state,victim_state;
    float self_velocity[3],knockback_velocity[3],hitstun,grab_timer;
    uint32_t damage_motion;float kb_applied,hitlag;int32_t kb_angle;uint32_t element;
    float damage_total;
} SmbGrabState;
typedef struct {
    uint32_t magic, sequence, kind, motion, grounded, hitboxes, bones, reserved;
    float x, y, z, vx, vy, vz, percent, animation;
    float matrices[SMB_BONES][12];
    uint32_t joint_ids[SMB_BONES], visible[SMB_BONES][4];
    uint32_t item_count,hit_count,grab_active,shielding,abilities,character,costume;float facing[3];SmbItem item[SMB_ITEMS];SmbHit hit[SMB_HITS];
    SmbFighterModel model;uint32_t partner_active;SmbFighterState partner;
} SmbOutput;
typedef struct {
    float vertices[9],normal[3];uint32_t type,flags;
} SmbSurface;
typedef struct {float x,y,z;int16_t yaw;uint16_t valid;} SmbDeckPose;
/* Royale's outline samples up to five pixels beyond each tile. */
#define SMB_RENDER_ROYALE_RIM (1u<<13)
#define SMB_ROYALE_GUTTER 6u
#define SMB_TILE_NO_RIM 512u
#define SMB_RENDER_PLATFORM_ROOT (1u<<4)
#define SMB_RENDER_BOWSER_HUD (1u<<5)
#define SMB_RENDER_MELEE_PAUSE (1u<<6) /* position[0..1] holds the main stick for the HUD. */
/* Nonzero selector during the private course countdown. */
#define SMB_RENDER_INTRO_SEAT (1u<<8)
#define SMB_RENDER_CASTLE_MIRROR (1u<<7)
#define SMB_CASTLE_MIRROR_X 4331.53f
typedef struct {
    uint32_t width,height;
    float view[12],projection[16],position[3],yaw;uint32_t flags;
} SmbRender;
/* Optional mapped-frame API; the caller releases it after uploading pixels.
 * Existing render requests and the float API retain their original layout. */
typedef struct {
    uint32_t size,magic,width,height,color_pitch,plane_pitch;
    const void* color;
    const float* depth;
    const unsigned char* transmission;
} SmbMappedFrame;
/* Optional region API. Coordinates are pixels in the full native render target. */
typedef struct {uint32_t x,y,width,height,atlas_x,atlas_y,uniform,padding;} SmbTransferTile;
typedef struct {
    uint32_t size,magic,width,height,color_pitch,plane_pitch;
    const void* color;const float* depth;const unsigned char* transmission;
    uint32_t surface_width,surface_height,x,y;
    uint32_t tile_size,tile_count,tiles_per_row;const SmbTransferTile* tiles;
} SmbRegionFrame;
#endif
