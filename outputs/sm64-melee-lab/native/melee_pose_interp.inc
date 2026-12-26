/* Render-only native pose interpolation. Never advance physics or animation
 * events while presenting an extra frame; restore every overridden matrix. */
typedef struct {
    unsigned count,tick;
    Vec3 position;
    HSD_JObj* nodes[SMB_BONES];
    Mtx matrices[SMB_BONES];
} SmbPoseFrame;
typedef struct {
    HSD_GObj* object;unsigned kind,next,valid,rebirth;
    SmbPoseFrame frames[3];
} SmbPoseHistory;
static SmbPoseHistory smb_pose_history[GM_MAX_PLAYERS*2];
typedef struct {HSD_JObj* node;unsigned flags;Mtx matrix;} SmbPoseRestore;
enum { SMB_POSE_RESTORE_MAX = GM_MAX_PLAYERS * 4 * SMB_BONES };
static SmbPoseRestore smb_pose_restore[SMB_POSE_RESTORE_MAX];
static unsigned smb_pose_restore_count;
static int smb_pose_enabled(void) {
    const char* fps=getenv("SMB_PRESENT_FPS");
    const char* setting=getenv("SMB_POSE_INTERPOLATION");
    return fps&&atoi(fps)>30&&(!setting||atoi(setting)!=0);
}
static int smb_pose_collect(HSD_JObj* node,SmbPoseFrame* frame) {
    for(;node;node=node->next) {
        if(frame->count==SMB_BONES)return 0;
        unsigned i=frame->count++;
        HSD_JObjSetupMatrix(node);frame->nodes[i]=node;
        memcpy(frame->matrices[i],node->mtx,sizeof(Mtx));
        if(node->child&&!smb_pose_collect(node->child,frame))return 0;
    }
    return 1;
}
static void smb_pose_capture(void) {
    if(!smb_pose_enabled())return;
    for(unsigned seat=0;seat<GM_MAX_PLAYERS;seat++)for(unsigned sub=0;sub<2;sub++) {
        SmbPoseHistory* h=&smb_pose_history[seat*2+sub];
        HSD_GObj* object=Player_GetEntityAtIndex(seat,sub);
        if(!object||!object->hsd_obj||((Fighter*)object->user_data)->is_sleeping){h->valid=0;continue;}
        Fighter* fighter=object->user_data;
        unsigned kind=fighter->kind;
        unsigned rebirth=fighter->motion_id==12||fighter->motion_id==13;
        if(object!=h->object||kind!=h->kind||rebirth!=h->rebirth||
           (h->valid&&h->frames[(h->next+2)%3].tick+1!=ticks))h->valid=0;
        h->object=object;h->kind=kind;h->rebirth=rebirth;
        SmbPoseFrame* frame=&h->frames[h->next];frame->count=0;frame->tick=ticks;frame->position=fighter->cur_pos;
        if(!smb_pose_collect(object->hsd_obj,frame)){h->valid=0;continue;}
        h->next=(h->next+1)%3;if(h->valid<3)h->valid++;
    }
}
static void smb_pose_apply(HSD_GObj* object,float alpha,int host_controls_root) {
    if(!object||!smb_pose_enabled()||alpha>=.999999f)return;
    int flat=((Fighter*)object->user_data)->kind==24;
    for(unsigned slot=0;slot<GM_MAX_PLAYERS*2;slot++) {
        SmbPoseHistory* h=&smb_pose_history[slot];
        if(h->object!=object||h->valid<3||h->kind!=((Fighter*)object->user_data)->kind)continue;
        const SmbPoseFrame* p=&h->frames[h->next];
        const SmbPoseFrame* q=&h->frames[(h->next+1)%3];
        const SmbPoseFrame* current=&h->frames[(h->next+2)%3];
        if(current->tick!=ticks||p->count!=q->count||q->count!=current->count)return;
        for(unsigned i=0;i<current->count;i++)if(p->nodes[i]!=q->nodes[i]||q->nodes[i]!=current->nodes[i])return;
        SmbPoseFrame live={0};
        if(!smb_pose_collect(object->hsd_obj,&live)||live.count!=current->count)return;
        for(unsigned i=0;i<live.count;i++)if(live.nodes[i]!=current->nodes[i])return;
        if(smb_pose_restore_count+live.count>SMB_POSE_RESTORE_MAX)return;
        /* Respawn/warp/character rebuilds must snap rather than leave a trail. */
        float distance=0;for(unsigned k=0;k<3;k++){float d=current->matrices[0][k][3]-p->matrices[0][k][3];distance+=d*d;}
        if(distance>10000.f)return;
        float t=fmaxf(0,fminf(1,alpha))*2;
        if(t>1){p=q;q=current;t-=1;}
        /* Drawing already puts the rider at the interpolated host position.
         * Remove the native history's world displacement from the pose blend
         * so only motion relative to that root is added to the live joints. */
        float position_correction[3]={0};
        if(host_controls_root) {
            position_correction[0]=current->position.x-(p->position.x+t*(q->position.x-p->position.x));
            position_correction[1]=current->position.y-(p->position.y+t*(q->position.y-p->position.y));
            position_correction[2]=current->position.z-(p->position.z+t*(q->position.z-p->position.z));
        }
        Fighter* fighter=object->user_data;
        SmbPoseFrame held_pose={0};
        HSD_JObj* grip=NULL;
        unsigned grip_index=live.count;
        HSD_GObj* held=fighter->item_gobj;
        if(held&&held->hsd_obj&&held->obj_kind==HSD_GObj_JObjKind) {
            Item* item=held->user_data;
            if(item&&item->xDC8_word.flags.x13&&item->owner==object) {
                grip=ftLib_GetPartJObj(object,item->xDC4);
                for(unsigned i=0;grip&&i<live.count;i++)
                    if(live.nodes[i]==grip){grip_index=i;break;}
                if(grip_index<live.count&&!smb_pose_collect(held->hsd_obj,&held_pose))
                    held_pose.count=0;
            }
        }
        for(unsigned i=0;i<current->count;i++) {
            HSD_JObj* node=live.nodes[i];
            HSD_JObjSetupMatrix(node);
            SmbPoseRestore* saved=&smb_pose_restore[smb_pose_restore_count++];
            saved->node=node;saved->flags=node->flags;memcpy(saved->matrix,node->mtx,sizeof(Mtx));
            if(flat) {
                /* Game & Watch keeps his authored pose changes and
                 * camera-facing silhouette. Translate that pose as a whole. */
                for(unsigned r=0;r<3;r++)
                    node->mtx[r][3]+=p->matrices[0][r][3]+t*(q->matrices[0][r][3]-p->matrices[0][r][3])-current->matrices[0][r][3];
            } else for(unsigned r=0;r<3;r++)for(unsigned c=0;c<4;c++)
                node->mtx[r][c]+=p->matrices[i][r][c]+t*(q->matrices[i][r][c]-p->matrices[i][r][c])-current->matrices[i][r][c];
            for(unsigned r=0;r<3;r++)node->mtx[r][3]+=position_correction[r];
            node->flags=(node->flags|JOBJ_USER_DEF_MTX)&~JOBJ_MTX_DIRTY;
        }
        /* The item has its own joint tree. Move its live pose rigidly by
         * the same world-space change as the fighter's attachment joint. */
        Mtx inverse_grip,delta;
        if(held_pose.count&&smb_pose_restore_count+held_pose.count<=SMB_POSE_RESTORE_MAX&&
           PSMTXInverse(live.matrices[grip_index],inverse_grip)) {
            PSMTXConcat(grip->mtx,inverse_grip,delta);
            if(getenv("SMB_SMOKE")&&getenv("SMB_R_HELD_TEST")&&fighter->player_idx==0)
                fprintf(stderr,"SMB HELD DRAW tick=%u fighter=%d motion=%d item=%d alpha=%.3f\n",
                        ticks,fighter->kind,fighter->motion_id,((Item*)held->user_data)->kind,alpha);
            for(unsigned i=0;i<held_pose.count;i++) {
                HSD_JObj* node=held_pose.nodes[i];
                SmbPoseRestore* saved=&smb_pose_restore[smb_pose_restore_count++];
                saved->node=node;saved->flags=node->flags;
                memcpy(saved->matrix,held_pose.matrices[i],sizeof(Mtx));
                PSMTXConcat(delta,held_pose.matrices[i],node->mtx);
                node->flags=(node->flags|JOBJ_USER_DEF_MTX)&~JOBJ_MTX_DIRTY;
            }
        }
        if(flat&&getenv("SMB_SMOKE")&&getenv("SMB_FLAT_MOTION_TRACE"))
            fprintf(stderr,"SMB FLAT MOTION tick=%u motion=%d alpha=%.4f delta=%.5f,%.5f,%.5f\n",ticks,
                    ((Fighter*)object->user_data)->motion_id,alpha,
                    live.nodes[0]->mtx[0][3]-live.matrices[0][0][3],
                    live.nodes[0]->mtx[1][3]-live.matrices[0][1][3],
                    live.nodes[0]->mtx[2][3]-live.matrices[0][2][3]);
        if(getenv("SMB_SMOKE")&&getenv("SMB_ROOT_DIAGNOSTIC"))fprintf(stderr,"SMB POSE ROOT tick=%u motion=%d alpha=%.4f live_y=%.5f old_y=%.5f middle_y=%.5f current_y=%.5f rendered_y=%.5f\n",ticks,((Fighter*)object->user_data)->motion_id,alpha,live.matrices[0][1][3],h->frames[h->next].matrices[0][1][3],h->frames[(h->next+1)%3].matrices[0][1][3],current->matrices[0][1][3],live.nodes[0]->mtx[1][3]);
        if(host_controls_root&&getenv("SMB_SMOKE")&&getenv("SMB_ROOT_DIAGNOSTIC"))
            fprintf(stderr,"SMB WHEEL RENDER tick=%u alpha=%.4f correction=%.5f,%.5f,%.5f\n",ticks,alpha,
                    position_correction[0],position_correction[1],position_correction[2]);
        /* The platform is a separate joint tree. Its root must receive the
         * same render-time translation as the rider during descent. */
        HSD_JObj* platform=h->rebirth?fighter->x20A0_accessory:NULL;
        if(platform) {
            SmbPoseFrame platform_pose={0};
            if(smb_pose_collect(platform,&platform_pose)&&
               smb_pose_restore_count+platform_pose.count<=SMB_POSE_RESTORE_MAX) {
                for(unsigned j=0;j<platform_pose.count;j++) {
                    HSD_JObj* node=platform_pose.nodes[j];
                    SmbPoseRestore* saved=&smb_pose_restore[smb_pose_restore_count++];
                    saved->node=node;saved->flags=node->flags;
                    memcpy(saved->matrix,node->mtx,sizeof(Mtx));
                    for(unsigned r=0;r<3;r++)
                        node->mtx[r][3]+=live.nodes[0]->mtx[r][3]-live.matrices[0][r][3];
                    node->flags=(node->flags|JOBJ_USER_DEF_MTX)&~JOBJ_MTX_DIRTY;
                }
                if(getenv("SMB_SMOKE")&&getenv("SMB_ROOT_DIAGNOSTIC"))
                    fprintf(stderr,"SMB REBIRTH INTERPOLATION tick=%u rider_delta=%.5f platform_delta=%.5f\n",
                            ticks,live.nodes[0]->mtx[1][3]-live.matrices[0][1][3],
                            platform->mtx[1][3]-platform_pose.matrices[0][1][3]);
            }
        }
        static unsigned logs;
        if(getenv("SMB_GPU_TIMING")&&logs++<4)fprintf(stderr,"SMB POSE INTERPOLATE alpha=%.3f joints=%u source_hz=60 render_only=1\n",alpha,current->count);
        return;
    }
}
static void smb_pose_finish(void) {
    for(unsigned i=0;i<smb_pose_restore_count;i++) {
        SmbPoseRestore* saved=&smb_pose_restore[i];
        memcpy(saved->node->mtx,saved->matrix,sizeof(Mtx));
        unsigned mask=JOBJ_USER_DEF_MTX|JOBJ_MTX_DIRTY;
        saved->node->flags=(saved->node->flags&~mask)|(saved->flags&mask);
    }
    smb_pose_restore_count=0;
}
