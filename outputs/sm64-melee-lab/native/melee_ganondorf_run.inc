#include <sysdolphin/baselib/quatlib.h>

/* Limit the steepest rear-heel rotation in Ganondorf's run. This is a
 * presentation pose, restored before advancing the next simulation tick. */
typedef struct {
    HSD_JObj* joint;
    Quaternion shown, authored;
    bool edited;
} SmbGanonFoot;

static SmbGanonFoot smb_ganondorf_feet[GM_MAX_PLAYERS][2][2];

static void smb_ganondorf_smooth_foot(SmbGanonFoot* state,HSD_JObj* joint,bool frozen) {
    Quaternion rotation=joint->rotate;
    bool quaternion=(joint->flags&JOBJ_USE_QUATERNION)!=0;
    if(!quaternion) {
        Vec3 angles={rotation.x,rotation.y,rotation.z};
        EulerToQuat(&angles,&rotation);
    }
    state->authored=joint->rotate;
    state->edited=false;
    if(state->joint==joint) {
        Quaternion previous=state->shown;
        float dot=previous.x*rotation.x+previous.y*rotation.y+previous.z*rotation.z+previous.w*rotation.w;
        if(dot<0.f)rotation=(Quaternion){-rotation.x,-rotation.y,-rotation.z,-rotation.w};
        float half_angle=acosf(fminf(1.f,fabsf(dot)));
        if(frozen||half_angle>.18f) {
            if(frozen)rotation=previous;
            else {
                Quaternion target=rotation;
                HSD_QuatLib_8037EF28(&previous,&target,&rotation,.18f/half_angle);
            }
            Quaternion shown=rotation;
            if(!quaternion) {
                Mtx matrix;
                Vec3 angles;
                PSMTXQuat(matrix,&rotation);
                HSD_QuatLib_8037EB28(matrix,&angles);
                shown=(Quaternion){angles.x,angles.y,angles.z,state->authored.w};
            }
            HSD_JObjSetRotation(joint,&shown);
            state->edited=true;
        }
    }
    state->joint=joint;
    state->shown=rotation;
}

static void smb_ganondorf_run_pose(void) {
    static const Fighter_Part parts[]={FtPart_LFootJ,FtPart_RFootJ};
    for(unsigned seat=0;seat<GM_MAX_PLAYERS;seat++)for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* object=Player_GetEntityAtIndex(seat,sub);
        Fighter* fp=object?object->user_data:NULL;
        bool running=fp&&fp->kind==Ft_Kind_Ganon&&!fp->is_sleeping&&
                     !smb_native_remote_controlled(fp)&&fp->ground_or_air==0&&
                     (fp->motion_id==ftCo_MS_Run||fp->motion_id==ftCo_MS_RunDirect);
        for(unsigned foot=0;foot<2;foot++) {
            SmbGanonFoot* state=&smb_ganondorf_feet[seat][sub][foot];
            int index=running?ftParts_GetBoneIndex(fp,parts[foot]):FTPART_INVALID;
            HSD_JObj* joint=index==FTPART_INVALID?NULL:fp->parts[index].joint;
            if(joint)smb_ganondorf_smooth_foot(state,joint,fp->frame_speed_mul==0.f);
            else state->joint=NULL;
        }
    }
}

static void smb_ganondorf_run_restore(void) {
    for(unsigned seat=0;seat<GM_MAX_PLAYERS;seat++)for(unsigned sub=0;sub<2;sub++)for(unsigned foot=0;foot<2;foot++) {
        SmbGanonFoot* state=&smb_ganondorf_feet[seat][sub][foot];
        if(state->edited)HSD_JObjSetRotation(state->joint,&state->authored);
        state->edited=false;
    }
}
