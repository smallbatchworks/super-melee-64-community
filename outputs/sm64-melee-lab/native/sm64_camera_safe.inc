/* Final-view collision only. Original SM64 camera goals and cutscenes remain
 * authoritative. The caller supplies its real static/dynamic scenery raycast. */
typedef float (*SmbCameraRay)(const float*,const float*);
typedef struct {
    int live,correcting,blocked,clear_frames;
    unsigned frame,level;
    float anchor[3],eye[3],focus[3];
} SmbCameraSafe;
static float smb_cam_distance(const float* a,const float* b) {
    float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];return sqrtf(x*x+y*y+z*z);
}
static int smb_cam_finite(const float* p){return isfinite(p[0])&&isfinite(p[1])&&isfinite(p[2]);}
static float smb_cam_probe(const float* anchor,float* eye,SmbCameraRay cast) {
    /* Fan out from the player, rather than starting offset rays inside a
     * nearby wall. Probe the camera's sides/top/bottom as well as its center. */
    static const float offsets[7][3]={{0,0,0},{72,0,0},{-72,0,0},{0,64,0},{0,-64,0},{0,0,72},{0,0,-72}};
    for(unsigned pass=0;pass<4;pass++) {
        float ratio=1;
        for(unsigned i=0;i<7;i++) {
            float end[3];for(unsigned k=0;k<3;k++)end[k]=eye[k]+offsets[i][k];
            float hit=cast(anchor,end);
            if(isfinite(hit)&&hit>=0&&hit<1){float length=smb_cam_distance(anchor,end);float safe=fmaxf(0,hit-34.f/fmaxf(length,1));if(safe<ratio)ratio=safe;}
        }
        if(ratio>=.999f)break;
        for(unsigned k=0;k<3;k++)eye[k]=anchor[k]+(eye[k]-anchor[k])*ratio;
    }
    return smb_cam_distance(anchor,eye);
}
/* Carry the approach view across touchdown. A stock mode may change on
 * the same tick as the platform becomes support, even on a stationary deck. */
static void smb_camera_landing_blend(const SmbCameraSafe* state,unsigned level,unsigned frame,
                                    const float* player,float* eye,float* focus,SmbCameraRay cast) {
    if(!state->live||state->level!=level||state->frame+1!=frame||
       !smb_cam_finite(eye)||!smb_cam_finite(focus)||smb_cam_distance(player,state->anchor)>120.f)return;
    float prior[3],look[3];
    for(unsigned k=0;k<3;k++) {
        prior[k]=player[k]+state->eye[k]-state->anchor[k];
        look[k]=player[k]+state->focus[k]-state->anchor[k];
    }
    float distance=smb_cam_distance(prior,eye);
    float blend=fminf(.24f,64.f/fmaxf(distance,1.f));
    float candidate[3];
    for(unsigned k=0;k<3;k++)candidate[k]=prior[k]+(eye[k]-prior[k])*blend;
    if(cast(player,candidate)>=.999f) {
        memcpy(eye,candidate,sizeof candidate);
        for(unsigned k=0;k<3;k++)focus[k]=look[k]+(focus[k]-look[k])*blend;
    } else if(cast(player,prior)>=.999f) {
        memcpy(eye,prior,sizeof prior);
        memcpy(focus,look,sizeof look);
    }
}
static int smb_camera_safe_step(SmbCameraSafe* state,unsigned level,unsigned frame,const float* player,float* eye,float* focus,int manual,int elevated,SmbCameraRay cast) {
    if(!smb_cam_finite(player))return 0;
    int same=state->live&&state->level==level&&state->frame+1==frame&&smb_cam_distance(state->anchor,player)<800;
    if(state->live&&state->level==level&&state->frame==frame){memcpy(eye,state->eye,12);memcpy(focus,state->focus,12);return 0;}
    if(!same){state->correcting=state->blocked=state->clear_frames=0;}
    int usable_history=same&&(!elevated||state->eye[1]>=state->anchor[1]);
    float original_eye[3],original_focus[3];memcpy(original_eye,eye,12);memcpy(original_focus,focus,12);
    if(!smb_cam_finite(eye)||!smb_cam_finite(focus)||smb_cam_distance(eye,focus)<1) {
        for(unsigned k=0;k<3;k++)focus[k]=player[k];
        eye[0]=player[0];eye[1]=player[1]+220;eye[2]=player[2]+600;
    }
    float tested[3];memcpy(tested,eye,12);float wanted=smb_cam_distance(focus,eye);
    float clear=smb_cam_probe(focus,tested,cast);
    float player_clear=smb_cam_probe(player,tested,cast);
    int blocked=clear<380||player_clear<380||smb_cam_distance(tested,eye)>2;
    state->clear_frames=blocked?0:state->clear_frames<5?state->clear_frames+1:5;
    int retain=usable_history&&!manual&&(blocked||(state->blocked&&state->clear_frames<5));
    if(blocked||retain) {
        float direction[3];for(unsigned k=0;k<3;k++)direction[k]=eye[k]-focus[k];
        float radius=fmaxf(660,fminf(1400,wanted));
        float flat=hypotf(direction[0],direction[2]);
        float yaw=flat>.01f?(float)atan2((double)direction[0],(double)direction[2]):0;
        float pitch=fmaxf(-.35f,fminf(.95f,(float)atan2((double)direction[1],(double)fmaxf(flat,.01f))));
        float best[3]={player[0],player[1]+100,player[2]},best_score=-1e9f,best_distance=0;
        if(retain) {
            for(unsigned k=0;k<3;k++)best[k]=player[k]+state->eye[k]-state->anchor[k];
            best_distance=smb_cam_probe(player,best,cast);
            if(best_distance>=420){best_score=1e6f;}
        }
        if(best_score<0) {
            static const float turns[]={0,.392699f,-.392699f,.785398f,-.785398f,1.570796f,-1.570796f,2.356194f,-2.356194f,3.141593f};
            const float elevations[]={pitch,.22f,.65f,0.f,-.18f,-.36f};
            for(unsigned p=0;p<sizeof elevations/sizeof *elevations;p++)for(unsigned t=0;t<10;t++) {
                if((p>=4&&elevated)||(p>=3&&best_distance>=420.f))break;
                float elevation=elevations[p],angle=yaw+turns[t];
                float candidate[3]={player[0]+sinf(angle)*cosf(elevation)*radius,player[1]+sinf(elevation)*radius,player[2]+cosf(angle)*cosf(elevation)*radius};
                float distance=smb_cam_probe(player,candidate,cast);
                float score=distance/radius-.16f*fabsf(turns[t])-.04f*p;
                if(distance>=420)score+=10;
                else if(distance>=280)score+=3;
                if(score>best_score){best_score=score;best_distance=distance;memcpy(best,candidate,12);}
            }
        }
        if(best_distance<20&&usable_history&&(!elevated||state->eye[1]>=player[1])) {
            float prior[3];memcpy(prior,state->eye,sizeof prior);
            if(smb_cam_probe(player,prior,cast)>best_distance)memcpy(best,prior,sizeof prior);
        }
        memcpy(eye,best,12);memcpy(focus,player,12);state->correcting=1;
    } else if(usable_history&&state->correcting&&!manual) {
        float blended[3],target[3];
        for(unsigned k=0;k<3;k++){float moved=state->eye[k]+player[k]-state->anchor[k];blended[k]=moved+(eye[k]-moved)*.25f;target[k]=state->focus[k]+player[k]-state->anchor[k];}
        float before=smb_cam_distance(player,blended),after=smb_cam_probe(player,blended,cast);
        if(after>=220&&fabsf(before-after)<2){memcpy(eye,blended,12);for(unsigned k=0;k<3;k++)focus[k]=target[k]+(focus[k]-target[k])*.25f;}
        if(smb_cam_distance(eye,original_eye)<3)state->correcting=0;
    } else state->correcting=0;
    /* If an orbit correction crosses a wall, the host must discard that
     * frame's camera interpolation instead of blending through the scenery. */
    int snap=(!same&&blocked)||(same&&!usable_history)||
        !smb_cam_finite(original_eye)||!smb_cam_finite(original_focus);
    if(same&&smb_cam_distance(state->eye,eye)>2) {
        float anchor[3],mid[3],sample[3];
        for(unsigned k=0;k<3;k++) {
            anchor[k]=(state->anchor[k]+player[k])*.5f;
            sample[k]=mid[k]=(state->eye[k]+eye[k])*.5f;
        }
        smb_cam_probe(anchor,sample,cast);
        if(cast(state->eye,eye)<.999f||smb_cam_distance(sample,mid)>2)snap=1;
    }
    state->live=1;state->level=level;state->frame=frame;state->blocked=blocked;
    memcpy(state->anchor,player,12);memcpy(state->eye,eye,12);memcpy(state->focus,focus,12);
    return snap;
}

/* Star presentation stays on the approach side of the closed door. All
 * candidate rays originate at the fighter and retain a positive outward
 * component, so the solver cannot choose a room beyond the door plane. */
static void smb_camera_door_view(const float* player,const float* outward,float side,float* eye,float* focus,SmbCameraRay cast) {
    float anchor[3]={player[0],player[1]+110,player[2]},best[3];float score=-1e9f;
    static const float lateral[]={180,0,-180,320,-320};
    for(unsigned i=0;i<5;i++){
        float q=lateral[i]*side;
        float candidate[3]={anchor[0]+outward[0]*650+outward[2]*q,anchor[1]+180,anchor[2]+outward[2]*650-outward[0]*q};
        float distance=smb_cam_probe(anchor,candidate,cast),value=distance-.08f*fabsf(q-180*side);
        if(value>score){score=value;memcpy(best,candidate,12);}
    }
    memcpy(eye,best,12);memcpy(focus,anchor,12);
}
