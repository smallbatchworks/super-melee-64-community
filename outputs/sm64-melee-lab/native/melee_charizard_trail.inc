#include <melee/ft/types.h>
#include <pc/world/m3d.h>
#include <sysdolphin/baselib/gobj.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* Convert Bowser and Charizard smoke from the detached trail's authored origin to Charizard's rear centerline.
 * Keep its height, which comes from the animation or the contact surface. */
static bool smb_charizard_trail(HSD_GObj* object, Vec3* origin, float* yaw)
{
    if (!object || object->classifier != HSD_GOBJ_CLASS_FIGHTER) return false;
    Fighter* fighter = object->user_data;
    float x, z;
    if (!fighter || (fighter->kind != 35 && fighter->kind != Ft_Kind_Koopa) || !m3d_GetLane(fighter, &x, &z)) return false;

    *yaw = atan2f(-z, x);
    x *= fighter->facing_dir;
    z *= fighter->facing_dir;
    float rear = (fighter->cur_pos.x - origin->x)*x + (fighter->cur_pos.z - origin->z)*z;
    // Bowser's wide shell needs a fixed rear anchor. Projecting a
    // world-X offset alone makes the trail collapse on depth-axis runs.
    rear = fighter->kind==Ft_Kind_Koopa ? 9.f*fighter->x34_scale.y : fmaxf(6.f, rear);
    origin->x = fighter->cur_pos.x - x*rear;
    origin->z = fighter->cur_pos.z - z*rear;
    if (getenv("SMB_SMOKE") && getenv("SMB_ARTICLE_RENDER_TRACE")) {
        float dx = origin->x - fighter->cur_pos.x, dz = origin->z - fighter->cur_pos.z;
        fprintf(stderr,"SMB CHARIZARD TRAIL forward=%.4f lateral=%.4f facing=%.3f,%.3f\n",
                dx*x + dz*z, dx*z - dz*x, x, z);
    }
    return true;
}
