#include <stdio.h>
#include <stdlib.h>

extern int smb_embed_active(void);
extern int smb_native_wall_jump_surface(Fighter*);

int smb_native_wall_flight(Fighter* fp) {
    return fp->motion_id==ftCo_MS_PassiveWallJump;
}

void smb_native_wall_reset(Fighter* fp) {
    fp->wall_jump_input_timer=254;
}

int smb_native_can_walljump(Fighter* fp) {
    if(!smb_embed_active()||fp->player_idx!=0)return fp->can_walljump;
    const char* universal=getenv("SMB_UNIVERSAL_WALL_JUMP");
    return (fp->can_walljump||!universal||atoi(universal))&&smb_native_wall_jump_surface(fp);
}

/* Reuse the retail input window, contact-relative approach speed and
 * PassiveWallJump state. Convert the travel to the contact's collision axis. */
bool ftWallJump_8008169C(Fighter_GObj* object) {
    Fighter* fp=GET_FIGHTER(object);
    if(!smb_native_can_walljump(fp)) {
        smb_native_wall_reset(fp);
        return false;
    }
    Vec3 delta=fp->pos_delta;
    float lx,lz;
    bool native=m3d_GetLane(fp,&lx,&lz);
    bool began=native&&m3d_LocalBegin(fp);
    if(native) {
        fp->pos_delta.x=delta.x*lx+delta.z*lz;
        fp->pos_delta.z=0;
    }
    bool original=fp->can_walljump;
    fp->can_walljump=true;
    bool result=ftWallJump_8008169C_2D(object);
    fp->can_walljump=original;
    if(native)fp->pos_delta=delta;
    m3d_LocalEnd(fp,began);
    if(result&&getenv("SMB_SMOKE"))
        fprintf(stderr,"SMB WALL KICK kind=%d animation=%d repeat=%u\n",
            fp->kind,fp->motion_id,fp->x1969_walljumpUsed);
    return result;
}
