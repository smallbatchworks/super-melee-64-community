/* Included inside the isolated Delfino adapter: live SM64 geometry. */
#include "bridge_protocol.h"
#include <melee/ft/ft_0892.h>
#include <melee/ft/ftcommon.h>
#include <time.h>
static unsigned host_revision;
unsigned smb_native_world_revision(void) { return host_revision; }
static unsigned long long host_geometry_hash;
static float smb_refraction_projection[3][4];
void smb_native_refraction_set(const float* p) {
    for(int k=0;k<4;k++){
        smb_refraction_projection[0][k]=.5f*(p[k]+p[12+k]);
        smb_refraction_projection[1][k]=.5f*(-p[4+k]+p[12+k]);
        smb_refraction_projection[2][k]=p[12+k];
    }
}
int smb_native_refraction_matrix(float out[3][4]) {
    if(!host_world)return 0;memcpy(out,smb_refraction_projection,sizeof smb_refraction_projection);return 1;
}
#include "melee_terrain.inc"
void smb_native_vanish_scope(void* owner) {
    smb_vanish_current=0;if(!host_world)return;
    for(unsigned seat=0;seat<19;seat++)for(unsigned sub=0;sub<2;sub++){
        HSD_GObj* object=Player_GetEntityAtIndex(seat,sub);
        if(object&&object->user_data==owner){smb_vanish_current=((Fighter*)owner)->x2226_b4!=0;return;}
    }
}
#include "melee_damage_events.inc"
int smb_native_wall_jump_surface(Fighter* fp) {
    if(!host_world||!(fp->coll_data.env_flags&(Collide_RightWallHug|Collide_LeftWallHug)))return 0;
    int line=(fp->coll_data.env_flags&Collide_RightWallHug)?
        fp->coll_data.right_facing_wall.index:fp->coll_data.left_facing_wall.index;
    if(line<0||line>=collision_data.line_count)return 0;
    unsigned triangle=triangle_for_line[line];
    if(triangle>=triangle_count)return 0;
    const DlTriangle* wall=&tris[triangle];
    if(fabsf(wall->n.y)>.10f||(wall->flags&(3u|SMB_SURFACE_VANISH|SMB_SURFACE_NO_WALL_JUMP)))return 0;

    Vec3 feet=fp->cur_pos,floor;
    if(m3d_MapIsActive(fp))m3d_MapToWorld(&feet);
    feet.y+=fp->coll_data.ecb.bottom.y;
    float clearance=fmaxf(2.75f,-fp->self_vel.y-fp->x8c_kb_vel.y+.5f);
    return !m3d_DelfinoFloor(&feet,&floor)||feet.y-floor.y>clearance;
}
/* Fighter attributes retain the disc's scalar byte order. Read these in the
 * GCC-compiled adapter rather than the Clang coroutine boundary. */
float smb_native_weight(Fighter* fp) {return fp->co_attrs.weight;}
static void smb_native_apply_attributes(Fighter* fp,int rebuilt) {
    static struct {HSD_GObj* object;unsigned spawn;} tails_tuned[19][2];
    if(fp->kind==39&&fp->player_idx<19&&!(getenv("SMB_SMOKE")&&getenv("SMB_TAIL_SPEED_BASELINE"))){
        __typeof__(tails_tuned[0][0])* state=&tails_tuned[fp->player_idx][fp->is_sub_fighter?1:0];
        if(rebuilt||state->object!=fp->gobj||state->spawn!=fp->x8_spawnNum){
            state->object=fp->gobj;state->spawn=fp->x8_spawnNum;
            fp->co_attrs.walk_max_vel*=1.1f;
            fp->co_attrs.slow_walk_max*=1.1f;fp->co_attrs.mid_walk_point*=1.1f;fp->co_attrs.fast_walk_min*=1.1f;
            fp->co_attrs.walk_accel_mul*=1.1f;fp->co_attrs.walk_accel_base*=1.1f;
            fp->co_attrs.dash_initial_velocity*=1.1f;fp->co_attrs.dash_max_velocity*=1.1f;
            fp->co_attrs.dash_accel_mul*=1.1f;fp->co_attrs.dash_accel_base*=1.1f;
            fp->co_attrs.jump_h_initial_velocity*=1.1f;fp->co_attrs.jump_h_max_velocity*=1.1f;
            fp->co_attrs.air_drift_stick_mul*=1.1f;fp->co_attrs.aerial_drift_base*=1.1f;fp->co_attrs.air_drift_max*=1.1f;
        }
    }
    /* Adventure Luigi: a small ground-speed lead over Mario, while retaining
     * Luigi's authored jump, air drift, gravity, traction, weight and attacks. */
    static struct {HSD_GObj* object;unsigned spawn;} tuned[19][2];
    unsigned seat=fp->player_idx,sub=fp->is_sub_fighter?1:0;
    if(fp->kind==Ft_Kind_Luigi&&seat<19&&!(getenv("SMB_SMOKE")&&getenv("SMB_LUIGI_BASELINE"))&&
       (rebuilt||tuned[seat][sub].object!=fp->gobj||tuned[seat][sub].spawn!=fp->x8_spawnNum)) {
        tuned[seat][sub].object=fp->gobj;tuned[seat][sub].spawn=fp->x8_spawnNum;
        fp->co_attrs.walk_max_vel=1.155f;
        fp->co_attrs.slow_walk_max*=1.05f;fp->co_attrs.mid_walk_point*=1.05f;fp->co_attrs.fast_walk_min*=1.05f;
        fp->co_attrs.walk_accel_mul*=1.05f;fp->co_attrs.walk_accel_base*=1.05f;
        fp->co_attrs.dash_initial_velocity=1.5f;fp->co_attrs.dash_max_velocity=1.575f;
        fp->co_attrs.dash_accel_mul*=1.1753731f;fp->co_attrs.dash_accel_base*=1.1753731f;
    }
    /* Dedede's native run rate follows ground speed divided by the authored
     * animation scale. Lower both travel and stride cadence for Adventure. */
    static struct {HSD_GObj* object;unsigned spawn;} dedede_tuned[19][2];
    if(fp->kind==38&&seat<19&&(rebuilt||dedede_tuned[seat][sub].object!=fp->gobj||
       dedede_tuned[seat][sub].spawn!=fp->x8_spawnNum)) {
        dedede_tuned[seat][sub].object=fp->gobj;
        dedede_tuned[seat][sub].spawn=fp->x8_spawnNum;
        fp->co_attrs.walk_max_vel*=.92f;
        fp->co_attrs.slow_walk_max*=1.06f;fp->co_attrs.mid_walk_point*=1.06f;fp->co_attrs.fast_walk_min*=1.06f;
        fp->co_attrs.walk_accel_mul*=.92f;fp->co_attrs.walk_accel_base*=.92f;
        fp->co_attrs.dash_initial_velocity*=.90f;fp->co_attrs.dash_max_velocity*=.90f;
        fp->co_attrs.dash_accel_mul*=.90f;fp->co_attrs.dash_accel_base*=.90f;
        fp->co_attrs.run_animation_scaling*=1.07f;
    }
    fprintf(stderr,"SMB ATTR kind=%d walk=%.6f dash_initial=%.6f run=%.6f jump_squat=%.6f jump_h=%.6f jump_v=%.6f hop_v=%.6f air_h=%.6f gravity=%.6f terminal=%.6f jumps=%d weight=%.3f walljump=%u\n",fp->kind,fp->co_attrs.walk_max_vel,fp->co_attrs.dash_initial_velocity,fp->co_attrs.dash_max_velocity,fp->co_attrs.jump_startup_time,fp->co_attrs.jump_h_max_velocity,fp->co_attrs.jump_v_initial_velocity,fp->co_attrs.hop_v_initial_velocity,fp->co_attrs.air_drift_max,fp->co_attrs.gravity,fp->co_attrs.terminal_velocity,fp->co_attrs.max_jumps,fp->co_attrs.weight,fp->can_walljump);
}
void smb_native_attributes(Fighter* fp) { smb_native_apply_attributes(fp,0); }
/* Some SM64 tread triangles overlap at their endpoints. Native 2D line
 * walkers can classify that seam as a ledge even after the supported-riser
 * bevel. Reattach a walking fighter to a nearby lower tread; never apply
 * this to a jump, attack, launch, wall contact or a genuine unsupported drop. */
int smb_native_step_down(Fighter* fp) {
    if(!host_world||!m3d_MapIsActive(fp)||fp->ground_or_air!=GA_Ground||fp->motion_id<14||fp->motion_id>23||
       (fp->coll_data.env_flags&Collide_WallMask)||fabsf(fp->input.lstick[0].x)<.3f)return 0;
    float direction=fp->input.lstick[0].x>0?1:-1;
    float x=fp->cur_pos.x+direction*1.5f;
    float foot=fp->cur_pos.y+fp->coll_data.ecb.bottom.y;
    Vec3 hit,normal;int line;u32 flags;
    if(!mpCheckAll(&hit,&line,&flags,&normal,-1,-1,x,foot+.05f,x,foot-6.f)||normal.y<DL_WALKABLE)return 0;
    float drop=foot-hit.y;if(drop<.02f||drop>6.f)return 0;
    fp->cur_pos.x=x;fp->cur_pos.y=hit.y-fp->coll_data.ecb.bottom.y;
    fp->coll_data.cur_pos=fp->coll_data.prev_pos=fp->coll_data.last_pos=fp->cur_pos;
    fp->coll_data.contact=hit;
    fp->coll_data.floor=(SurfaceData){line,flags,normal};
    fp->coll_data.env_flags=(fp->coll_data.env_flags&~(Collide_Edge|Collide_LeftEdge|Collide_RightEdge))|Collide_FloorMask;
    static unsigned logged;if(logged++<20)fprintf(stderr,"SMB STAIR STEP DOWN drop=%.3f line=%d\n",drop,line);
    return 1;
}
/* A replacement actor starts with a fresh ECB and no valid ground line.
 * Bind it to a nearby real floor for the grounded character-menu handoff. */
void smb_native_switch_support(Fighter* fp) {
    if(!host_world||!m3d_LocalBegin(fp)){
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB SWITCH SUPPORT no_active_slice\n");
        return;
    }
    CollData* coll=&fp->coll_data;
    /* The first ECB still describes the fighter's staging pose. Its
     * bottom is stale until the ground pose is evaluated at this root. */
    float x=fp->cur_pos.x;
    float y=fp->cur_pos.y;
    Vec3 hit={x,y-2.5f,0},normal;
    int line=-1;
    CollVtx* vertices=mpGetGroundCollVtx();
    for(int i=0;i<live_count;i++) {
        int index=live_lines[i];
        MapLine* floor=&map_lines[index];
        if(floor->hi_flags!=1||tris[triangle_for_line[index]].n.y<DL_WALKABLE)continue;
        Vec2 a=vertices[floor->v0_idx].pos,b=vertices[floor->v1_idx].pos;
        if(x<a.x||x>b.x||b.x-a.x<.001f)continue;
        float height=a.y+(b.y-a.y)*(x-a.x)/(b.x-a.x);
        if(height>y+.5f||height<hit.y)continue;
        hit.y=height;line=index;
    }
    if(line>=0) {
        u32 flags=mpLineGetFlags(line);
        mpLineGetNormal(line,&normal);
        fp->cur_pos.y=hit.y+.0001f;
        coll->ecb.bottom=coll->prev_ecb.bottom=(Vec2){0};
        fp->self_vel.y=0;
        coll->cur_pos=coll->prev_pos=coll->last_pos=fp->cur_pos;
        coll->floor=(SurfaceData){line,flags,normal};
        coll->contact=hit;
        coll->env_flags=Collide_FloorMask;
        ftCommon_8007D7FC(fp);
        ft_8008A2BC(fp->gobj);
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB SWITCH SUPPORT floor=%d y=%.4f\n",line,hit.y);
    } else if(getenv("SMB_SMOKE")) {
        fprintf(stderr,"SMB SWITCH SUPPORT no_nearby_floor position=%.3f,%.3f lines=%d\n",x,y,live_count);
    }
    m3d_LocalEnd(fp,true);
    fp->prev_pos=fp->cur_pos;
    HSD_JObjSetTranslate(fp->gobj->hsd_obj,&fp->cur_pos);
}
/* SURFACE_VERTICAL_WIND is a stock SM64 volume defined by its floor. */
static unsigned wind_floor_triangles[64],wind_floor_count;
float smb_native_vertical_wind(Fighter* fp) {
    if(!host_world||!wind_floor_count||fp->ground_or_air!=GA_Air)return 0;
    Vec3 world=fp->cur_pos;
    if(m3d_MapIsActive(fp))m3d_MapToWorld(&world);
    if(world.y<=-450.f||world.y>=50.f)return 0;
    float wind=-1e20f;
    for(unsigned i=0;i<wind_floor_count;i++) {
        DlTriangle* t=&tris[wind_floor_triangles[i]];
        float height;
        if(triangle_height(t,&world,&height)&&height<=world.y)wind=fmaxf(wind,height);
    }
    if(wind<-1e19f||height_node(0,&world,2,world.y,wind)>wind+.1f)return 0;
    float offset=world.y*10.f+1500.f;
    return .05f*(offset<0.f?50.f:10000.f/(offset+200.f));
}
static void host_bounds(void) {
    wind_floor_count=0;
    for(unsigned i=0;i<triangle_count;i++)if(tris[i].surface==0x0038&&tris[i].n.y>.01f&&
        !(tris[i].flags&3)&&wind_floor_count<sizeof wind_floor_triangles/sizeof wind_floor_triangles[0])
        wind_floor_triangles[wind_floor_count++]=i;
    map_min=(Vec3){1e20f,1e20f,1e20f};map_max=(Vec3){-1e20f,-1e20f,-1e20f};
    for(unsigned i=0;i<triangle_count;i++) {
        tri_lo[i]=tri_hi[i]=tris[i].p[0];order[i]=i;
        for(int j=0;j<3;j++) {
            Vec3 p=tris[i].p[j];
            tri_lo[i].x=fminf(tri_lo[i].x,p.x);tri_lo[i].y=fminf(tri_lo[i].y,p.y);tri_lo[i].z=fminf(tri_lo[i].z,p.z);
            tri_hi[i].x=fmaxf(tri_hi[i].x,p.x);tri_hi[i].y=fmaxf(tri_hi[i].y,p.y);tri_hi[i].z=fmaxf(tri_hi[i].z,p.z);
            map_min.x=fminf(map_min.x,p.x);map_min.y=fminf(map_min.y,p.y);map_min.z=fminf(map_min.z,p.z);
            map_max.x=fmaxf(map_max.x,p.x);map_max.y=fmaxf(map_max.y,p.y);map_max.z=fmaxf(map_max.z,p.z);
        }
    }
    node_count=0;build_node(0,triangle_count);
    step_count=0;
    struct timespec before,after;clock_gettime(CLOCK_MONOTONIC,&before);
    smooth_steps();
    clock_gettime(CLOCK_MONOTONIC,&after);
    static unsigned logged_revision=~0u,logged_count=~0u;
    if(host_revision!=logged_revision||step_count!=logged_count) {
        logged_revision=host_revision;logged_count=step_count;
        fprintf(stderr,"SMB WORLD STAIRS revision=%u risers=%u milliseconds=%.3f\n",host_revision,step_count,(after.tv_sec-before.tv_sec)*1000+(after.tv_nsec-before.tv_nsec)*.000001);
    }
    free(ledges);ledges=alloc(triangle_count*3*sizeof(*ledges));ledge_count=0;
    for(unsigned i=0;i<triangle_count;i++) {
        DlTriangle* t=&tris[i];if(t->n.y<DL_WALKABLE||(t->flags&7))continue;
        Vec3 center={(t->p[0].x+t->p[1].x+t->p[2].x)/3,(t->p[0].y+t->p[1].y+t->p[2].y)/3,(t->p[0].z+t->p[1].z+t->p[2].z)/3};
        for(int e=0;e<3;e++) {
            Vec3 a=t->p[e],b=t->p[(e+1)%3];
            float x=center.x-(a.x+b.x)/2,z=center.z-(a.z+b.z)/2,length=hypotf(x,z);
            if(length<.0001f||fabsf(a.y-b.y)>1)continue;
            ledges[ledge_count++]=(DlLedge){a,b,{x/length,0,z/length}};
        }
    }
    if(map_lines)for(unsigned i=0;i<triangle_count;i++) {
        int k=kind(&tris[i]);lines_for_triangle[i][0]=k*triangle_count+i;
        lines_for_triangle[i][1]=k==2?3*triangle_count+i:-1;
        original_lines[i].lo_flags=map_lines[i].lo_flags=((tris[i].flags&4)||tris[i].n.y<DL_WALKABLE)?0:LINE_FLAG_LEDGE;
    }
    memset(ray_cache,0,sizeof ray_cache);
    for(unsigned i=0;i<DL_SLICE_CACHE;i++)slice_cache[i].valid=0;
    current_slice=NULL;
}
int smb_native_stair_probe(unsigned ordinal,Vec3* point,Vec3* normal,float* rise,float* run) {
    unsigned valid=0;
    for(unsigned i=0;i<step_count;i++) {
        DlStep* step=&steps[i];Vec3 low={step->point.x+step->normal.x*(step->run+7),step->point.y+10,step->point.z+step->normal.z*(step->run+7)};
        Vec3 high={step->point.x-step->normal.x*3,step->point.y+step->rise+10,step->point.z-step->normal.z*3},a,b;
        if(!m3d_DelfinoFloor(&low,&a)||!m3d_DelfinoFloor(&high,&b)||fabsf(a.y-step->point.y)>.2f||fabsf(b.y-step->point.y-step->rise)>.2f)continue;
        if(valid++!=ordinal)continue;
        *point=step->point;*normal=step->normal;*rise=step->rise;*run=step->run;return 0;
    }
    return -1;
}
int smb_native_world(const SmbSurface* surfaces,unsigned count,unsigned revision) {
    if(!surfaces||!count||count>8000||sizeof(SmbSurface)!=sizeof(DlTriangle)||slicing)return -1;
    unsigned long long hash=1469598103934665603ull;
    const unsigned char* data=(const unsigned char*)surfaces;
    for(size_t i=0;i<count*sizeof(*surfaces);i++)hash=(hash^data[i])*1099511628211ull;
    if(host_world&&hash==host_geometry_hash&&revision==host_revision)return 0;

    int rebuild=!host_world||count!=triangle_count||revision!=host_revision;

    if(host_world&&revision!=host_revision){
        extern void smb_native_change_room(unsigned,unsigned);
        smb_native_change_room(host_revision,revision);
    }
    host_world=1;host_revision=revision;host_geometry_hash=hash;
    if(rebuild) {
        free(tris);free(nodes);free(order);free(tri_lo);free(tri_hi);
        tris=alloc(count*sizeof(*tris));nodes=alloc(count*2*sizeof(*nodes));order=alloc(count*sizeof(*order));
        tri_lo=alloc(count*sizeof(*tri_lo));tri_hi=alloc(count*sizeof(*tri_hi));triangle_count=count;
        free(map_lines);free(original_lines);free(map_points);free(saved);free(previous);free(saved_flags);free(triangle_for_line);free(lines_for_triangle);
        map_lines=original_lines=NULL;map_points=NULL;saved=previous=NULL;saved_flags=NULL;triangle_for_line=NULL;lines_for_triangle=NULL;
        for(unsigned i=0;i<DL_SLICE_CACHE;i++){free(slice_cache[i].segments);free(slice_cache[i].next_line);memset(&slice_cache[i],0,sizeof slice_cache[i]);}
    }
    if(!rebuild){
        extern void smb_move_riders(const SmbSurface*,const SmbSurface*,unsigned,const int*,unsigned);
        smb_move_riders((const SmbSurface*)tris,surfaces,count,triangle_for_line,collision_data.line_count);
    }
    memcpy(tris,surfaces,count*sizeof(*tris));host_bounds();active=true;
    /* Deep courses extend below the original item removal plane. */
    if(rebuild)stage_info.blast_zone.bottom=fminf(-900.f,map_min.y-300.f)-stage_info.cam_info.cam_y_offset;
    if(getenv("SMB_SMOKE")&&getenv("SMB_FLOOR_COVERAGE_CHECK")){
        unsigned checked=0;for(unsigned i=0;i<count;i++)if(!(surfaces[i].flags&3)&&surfaces[i].normal[1]>.05f){checked++;if(memcmp(tris[i].p,surfaces[i].vertices,9*sizeof(float))){fprintf(stderr,"SMB HOST FAIL altered host floor polygon id=%u\n",i);abort();}}
        static unsigned logged;if(logged++<3)fprintf(stderr,"SMB FLOOR COVERAGE original_polygons=%u exact=1\n",checked);
    }

    if(rebuild) {
        /* Native scoped slices supply the islands; discard the original
         * static island lists and reuse the fixed native collision arrays. */
        mpIsland* groups[2]={mpIsland_80458E88.floors,mpIsland_80458E88.ceilings};
        for(int g=0;g<2;g++)for(mpIsland* p=groups[g];p;){mpIsland* next=p->next;HSD_Free(p);p=next;}
        mpIsland_8005A6F8();mpLibLoad(m3d_DelfinoCollision(NULL));
        fprintf(stderr,"SMB WORLD REBUILD revision=%u surfaces=%u lines=%d ledges=%u\n",revision,count,collision_data.line_count,ledge_count);
    }
    return rebuild?2:1;
}

#include "melee_environment.inc"
#include "melee_npcs.inc"
#include "melee_model_visibility.inc"

#include "melee_victory.inc"
#include "melee_player_select.inc"
#include "melee_powerups.inc"
/* Read-only collision probes in an explicitly isolated smoke process. */
int smb_embed_vanish_probe(void) {
    if(!host_world||!getenv("SMB_SMOKE"))return -1;
    HSD_GObj* object=Player_GetEntity(0);if(!object)return -1;Fighter* fp=object->user_data;
    int saved=fp->x2226_b4;
    for(unsigned i=0;i<triangle_count;i++){
        DlTriangle* t=&tris[i];if(!(t->flags&SMB_SURFACE_VANISH)||fabsf(t->n.y)>.01f)continue;
        Vec3 center={(t->p[0].x+t->p[1].x+t->p[2].x)/3,(t->p[0].y+t->p[1].y+t->p[2].y)/3,(t->p[0].z+t->p[1].z+t->p[2].z)/3};
        int result[3]={0};
        for(int test=0;test<3;test++){
            fp->x2226_b4=test==1;
            Vec3 from={center.x+t->n.x*2,center.y,center.z+t->n.z*2},to={center.x-t->n.x*2,center.y,center.z-t->n.z*2},hit;int line;u32 flags;
            if(!m3d_MapBegin(fp,&center,t->n.x,t->n.z)){fp->x2226_b4=saved;return -2;}
            m3d_MapToLocal(&from);m3d_MapToLocal(&to);
            result[test]=mpCheckAll(&hit,&line,&flags,NULL,-1,-1,from.x,from.y,to.x,to.y);
            m3d_MapEnd(fp);
        }
        if(result[0]&&!result[1]&&result[2]){fp->x2226_b4=saved;fprintf(stderr,"SMB VANISH WALL native_slice=1 blocked=1 cloaked_clear=1 restored_blocked=1 triangle=%u\n",i);return 1;}
    }
    fp->x2226_b4=saved;return 0;
}

#include "melee_remote.inc"
#include "melee_network_grab.inc"

#include "melee_campaign_remote.inc"

#include "melee_network_audio.inc"
