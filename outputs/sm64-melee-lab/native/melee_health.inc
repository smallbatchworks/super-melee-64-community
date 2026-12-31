/* World enemies have SM64 damage values; Melee owns the resulting reaction. */
#include <melee/ft/fighter.h>
#include <melee/ft/ftcoll.h>
#include <melee/ft/ftcolanim.h>
#include <melee/ft/ftdevice.h>
#include <melee/ft/kinds/ftCommon/ftCo_Damage.h>
#include <melee/ft/kinds/ftCommon/ftCo_DamageFall.h>
#include <melee/ft/kinds/ftCommon/ftCo_Fall.h>
#include <math.h>
extern float smb_native_weight(Fighter*);
extern void smb_native_damage_voice(Fighter*);
extern void smb_native_damage_reset(Fighter*);
extern void smb_native_grab_interrupt(Fighter*);

static float smb_lava_damage_scale(Fighter* fp)
{
    return fminf(fp->dmg.x1830_percent / 150.f, 1.f);
}
static unsigned smb_lava_age;

static void smb_native_lava_input(HSD_GObj* object)
{
    Fighter* fp = object->user_data;
    /* High-percent lava launches retain directional drift, with aerial moves
     * restored by the next landing, tech, or ledge catch. */
    if (!fp->x221C_b6 && smb_lava_damage_scale(fp) < 1.f)
        ftCo_DamageFall_IASA(object);
}

static void smb_native_lava_anim(HSD_GObj* object)
{
    Fighter* fp = object->user_data;
    ftCo_DamageFly_Anim(object);
    if (fp->motion_id == ftCo_MS_DamageFall) fp->input_cb = smb_native_lava_input;
}

static float smb_native_lava_steer(Fighter* fp,const SmbInput* command)
{
    if (command->flags & SMB_ENV_LAVA_BOUNCE) return 0.f;
    if (fp->input_cb != smb_native_lava_input) return 1.f;
    if (fp->dmg.x195c_hitlag_frames > 0.f) return 0.f;
    float severity = smb_lava_damage_scale(fp);
    float age = ++smb_lava_age;
    float blend = fminf(1.f, fmaxf(0.f, (age - 5.f - 12.f*severity) / 8.f));
    float lx, lz, magnitude = hypotf(command->stick_x,command->stick_y);
    if (blend > 0.f && magnitude > .18f && m3d_GetLane(fp,&lx,&lz)) {
        float s = sinf(command->camera_yaw), c = cosf(command->camera_yaw);
        float x = command->stick_x*c - command->stick_y*s;
        float z = -command->stick_x*s - command->stick_y*c;
        float turn = atan2f(x*lz - z*lx, x*lx + z*lz);
        float limit = (.115f - .089f*severity)*blend*fminf(1.f,magnitude);
        turn = fmaxf(-limit, fminf(limit, turn));
        m3d_SetLane(fp, lx*cosf(turn) + lz*sinf(turn), lz*cosf(turn) - lx*sinf(turn));
        if (getenv("SMB_SMOKE") && getenv("SMB_LAVA_TRACE") && (int)age%8==0)
            fprintf(stderr,"SMB LAVA STEER percent=%.2f age=%.0f turn=%.4f limit=%.4f\n",
                fp->dmg.x1830_percent,age,turn,limit);
    }
    return blend*(1.f - .73f*severity);
}

static void smb_native_lava_bounce(Fighter* fp,const float* push,int cold_water)
{
    HSD_GObj* object = fp->gobj;
    if(fp->x221D_b6)return;
    float damage = push[1]*(cold_water?.5f:1.f);
    // Bounce height scales with launch speed squared at a fixed gravity.
    float ascent = cold_water?.70710678f:1.f;
    smb_native_grab_interrupt(fp);
    fp->x8c_kb_vel = fp->xD4_unk_vel = fp->x98_atk_shield_kb = (Vec3){0};
    fp->xF0_ground_kb_vel = fp->xF4_ground_attacker_shield_kb_vel = fp->gr_vel = 0.f;
    fp->fall_fast = false;
    bool escape = hypotf(push[0],push[2]) > 1.5f;
    if (damage <= 0.f || fp->is_metal) {
        ftCo_Fall_Enter(object);
        if (escape) {
            m3d_SetLane(fp,push[0],push[2]);
            fp->facing_dir = 1;
        }
        fp->self_vel = (Vec3){escape?3.2f:0.f,4.2f*ascent,0};
        return;
    }

    float x = push[0], z = push[2];
    if (hypotf(x,z) < .001f && m3d_GetLane(fp,&x,&z)) {
        x *= fp->facing_dir;
        z *= fp->facing_dir;
    }
    m3d_SetLane(fp,x,z);
    if (fp->ground_or_air == GA_Ground) ftCommon_8007D5D4(fp);
    Fighter_TakeDamage_8006CC7C(fp,damage);
    float severity = smb_lava_damage_scale(fp);
    fp->dmg.x1838_percentTemp = damage;
    fp->dmg.kb_applied = 76.f + 57.f*severity;
    fp->dmg.facing_dir_1 = -1;
    fp->dmg.x1848_kb_angle = 72;
    fp->dmg.x184c_damaged_hurtbox = 1;
    fp->dmg.x1860_element = HitElement_Normal;
    fp->dmg.x1854_collpos = fp->cur_pos;
    HSD_GObj* previous = HSD_GObj_804D7814;
    HSD_GObj_804D7814 = object;
    ftCo_Damage_CalcKnockback(fp);
    ftCo_8008DCE0(object,ftCo_MS_DamageFlyHi,0);
    /* Keep the arc mostly vertical at low damage. At high damage, the
     * sideways launch outruns the reduced steering for the early bounce. */
    fp->x8c_kb_vel = (Vec3){escape?3.2f:1.12f + 2.08f*severity,(3.65f + 1.15f*severity)*ascent,0};
    fp->mv.co.damage.x0 = (int)(9.f + 20.f*severity);
    fp->input_cb = smb_native_lava_input;
    fp->anim_cb = smb_native_lava_anim;
    if(!fp->player_idx&&!fp->is_sub_fighter)smb_lava_age=0;
    smb_native_damage_voice(fp);
    ftCo_80090718(fp);
    fp->dmg.x1838_percentTemp = 0.f;
    fp->dmg.x195c_hitlag_frames = (int)(2.f + 3.f*severity);
    if(!fp->x2219_b5)Fighter_UnkRecursiveFunc_8006D044(object);
    HSD_GObj_804D7814 = previous;
    if (getenv("SMB_SMOKE")) fprintf(stderr,
        "SMB LAVA LAUNCH seat=%u kind=%d percent=%.2f damage=%.2f motion=%d vx=%.3f vy=%.3f stun=%d\n",
        fp->player_idx,fp->kind,fp->dmg.x1830_percent,damage,fp->motion_id,
        fp->x8c_kb_vel.x,fp->x8c_kb_vel.y,(int)fp->mv.co.damage.x0);
}

static void smb_native_bully_shove(Fighter* fp,const float* shove)
{
    smb_native_grab_interrupt(fp);
    m3d_SetLane(fp,shove[0],shove[2]);
    fp->self_vel=(Vec3){0};
    fp->gr_vel=0.f;
    fp->dmg.x1838_percentTemp=0.f; /* Bully contact pushes without damage. */
    fp->dmg.kb_applied=shove[1];
    fp->dmg.facing_dir_1=-1;
    fp->dmg.x1848_kb_angle=0;
    fp->dmg.x184c_damaged_hurtbox=1;
    fp->dmg.x1860_element=HitElement_Normal;
    fp->dmg.x1854_collpos=fp->cur_pos;
    HSD_GObj* previous=HSD_GObj_804D7814;
    HSD_GObj_804D7814=fp->gobj;
    ftCo_Damage_CalcKnockback(fp);
    ftCo_8008DCE0(fp->gobj,-1,0);
    HSD_GObj_804D7814=previous;
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BULLY SHOVE kind=%d motion=%d kb=%.2f vx=%.3f percent=%.2f\n",
        fp->kind,fp->motion_id,shove[1],fp->x8c_kb_vel.x,fp->dmg.x1830_percent);
}

int smb_embed_crush(float damage) {
    HSD_GObj* actor=Player_GetEntity(0);
    if(!ready||!actor||!isfinite(damage)||damage<=0.f)return -1;
    Fighter* fighter=actor->user_data;
    if(fighter->x221D_b6)return 1;
    Fighter_TakeDamage_8006CC7C(fighter,damage);
    smb_native_damage_voice(fighter);
    fprintf(stderr,"SMB CRUSH DAMAGE kind=%d percent=%.2f\n",fighter->kind,fighter->dmg.x1830_percent);
    return 0;
}
void smb_embed_recovery_heart(void) {
    HSD_GObj* object=Player_GetEntity(0);
    if(!ready||!object)return;
    Fighter* fp=object->user_data;
    int remaining=(int)ceilf(fp->dmg.x1830_percent)-fp->dmg.x18F0;
    if(remaining>0)Fighter_8006CF5C(fp,remaining);
}

static void smb_native_finish_healing(Fighter* fp) {
    if(!fp->dmg.x18F0)return;
    fp->dmg.x18F0=0;
    if(ftCo_800C0694(fp)==8)ftCo_800C0200(fp,8);
    ftCommon_8007ECD4(fp,2);
}

int smb_embed_health(float change,float away_x,float away_z) {
    HSD_GObj* object=Player_GetEntity(0);if(!ready||!object||!isfinite(change))return -1;
    Fighter* fp=object->user_data;
    if(change>0&&fp->x221D_b6)return 1;
    if(change>0&&ftLib_IsShielding(object)){fprintf(stderr,"SMB WORLD SHIELD blocked=%.2f\n",change);return 1;}
    if(change<=-1000) {
        smb_native_reset_world_items();smb_native_damage_reset(fp);
        smb_native_finish_healing(fp);
        HSD_GObj* partner=Player_GetEntityAtIndex(0,1);
        if(partner&&partner!=object) {
            Fighter* member=partner->user_data;
            member->dmg.x1830_percent=0.f;
            smb_native_finish_healing(member);
            Player_SetHPByIndex(member->player_idx,member->is_sub_fighter,0.f);
            smb_native_damage_reset(member);
        }
    }
    if(change<=0) {
        fp->dmg.x1830_percent=fmaxf(0,fp->dmg.x1830_percent+change);
        Player_SetHPByIndex(fp->player_idx,fp->is_sub_fighter,fp->dmg.x1830_percent);
    } else {
        float distance=hypotf(away_x,away_z);
        if(distance>.001f)m3d_SetLane(fp,away_x/distance,away_z/distance);
        /* World enemies map to a solid Melee hit. Native weight, percentage,
         * launch angle, hitstun and damage-flight states own the response. */
        HitCapsule hit={0};hit.x24=100;hit.x2C=60;
        fp->dmg.x1838_percentTemp=change;
        float weight=smb_native_weight(fp);
        fp->dmg.kb_applied=ftColl_80079AB0(fp,&hit,(unsigned)change,1,1,1,weight);
        Fighter_TakeDamage_8006CC7C(fp,change);
        fp->dmg.facing_dir_1=-1;fp->dmg.x1848_kb_angle=45;
        fp->dmg.x184c_damaged_hurtbox=1;fp->dmg.x1860_element=HitElement_Normal;
        fp->dmg.x1854_collpos=fp->cur_pos;
        HSD_GObj* previous=HSD_GObj_804D7814;HSD_GObj_804D7814=object;
        ftCo_Damage_CalcKnockback(fp);float knockback=fp->dmg.kb_applied;ftCo_8008DCE0(object,-1,0);
        /* The adapter bypasses the retail hit dispatch. Resolve its pending
         * damage voice now, with the character's small-hit table as fallback.
         * Missing/empty tables stay silent. Never substitute Mario's voice. */
        smb_native_damage_voice(fp);
        HSD_GObj_804D7814=previous;
        fp->dmg.x1838_percentTemp=0; /* Already applied at the host boundary. */
        fprintf(stderr,"SMB WORLD LAUNCH percent=%.2f knockback=%.3f vx=%.3f vy=%.3f weight=%.1f\n",fp->dmg.x1830_percent,knockback,fp->x8c_kb_vel.x,fp->x8c_kb_vel.y,weight);
    }
    fprintf(stderr,"SMB WORLD HEALTH change=%.2f percent=%.2f motion=%d\n",change,fp->dmg.x1830_percent,fp->motion_id);
    return 0;
}
