#include <sysdolphin/baselib/psstructs.h>

/* Use the same two native ticks per presentation interval as fighter poses.
 * Keep hitboxes, particle scripts, texture frames and lifetimes at native Hz. */
extern HSD_Particle* hsd_804D0908[16];
extern unsigned smb_native_world_revision(void);
enum { SMB_DRAW_PARTICLES = 2048 };
typedef struct {
    unsigned id;
    Vec3 position,scale;
    Quaternion rotation;
    unsigned quaternion;
} SmbItemDrawPose;
typedef struct {
    HSD_Particle* particle;
    unsigned id,life,texture;
    Vec3 position;
    float size;
} SmbParticleDrawPose;
static struct {
    unsigned tick,revision;
    SmbItemDrawPose items[128];
    SmbParticleDrawPose particles[SMB_DRAW_PARTICLES];
} smb_effect_history[3];
static SmbItemDrawPose smb_effect_item_restore[128];
static SmbParticleDrawPose smb_effect_particle_restore[SMB_DRAW_PARTICLES];
static unsigned smb_effect_particle_count;

static SmbParticleDrawPose* smb_particle_pose(unsigned frame,HSD_Particle* p) {
    unsigned slot=((uintptr_t)p>>4)%SMB_DRAW_PARTICLES;
    for(unsigned i=0;i<SMB_DRAW_PARTICLES;i++,slot=(slot+1)%SMB_DRAW_PARTICLES) {
        SmbParticleDrawPose* pose=&smb_effect_history[frame].particles[slot];
        if(!pose->particle||pose->particle==p)return pose;
    }
    return NULL;
}
static HSD_JObj* smb_effect_item_root(unsigned slot) {
    Item* item=smb_items[slot].item;
    HSD_GObj* object=smb_items[slot].object;
    if(!item||!object->render_cb||!object->hsd_obj||object->obj_kind!=HSD_GObj_JObjKind)return NULL;
    /* Rock Smash's intact rock has an animated local pose on the hand. */
    if(item->xDC8_word.flags.x13&&item->kind!=263)return NULL;
    HSD_JObj* root=object->hsd_obj;
    return root->flags&JOBJ_USER_DEF_MTX?NULL:root;
}
static SmbItemDrawPose smb_item_draw_pose(unsigned id,HSD_JObj* root) {
    return (SmbItemDrawPose){id,root->translate,root->scale,root->rotate,root->flags&JOBJ_USE_QUATERNION};
}
static void smb_effect_capture(void) {
    if(!smb_pose_enabled())return;
    unsigned frame=ticks%3;
    smb_effect_history[frame].tick=ticks;
    smb_effect_history[frame].revision=smb_native_world_revision();
    for(unsigned i=0;i<128;i++) {
        HSD_JObj* root=smb_effect_item_root(i);
        smb_effect_history[frame].items[i]=root?smb_item_draw_pose(smb_items[i].id,root):(SmbItemDrawPose){0};
    }
    memset(smb_effect_history[frame].particles,0,sizeof smb_effect_history[frame].particles);
    for(unsigned i=0;i<16;i++)for(HSD_Particle* p=hsd_804D0908[i];p;p=p->next) {
        SmbParticleDrawPose* pose=smb_particle_pose(frame,p);
        if(pose)*pose=(SmbParticleDrawPose){p,p->idnum,p->life,((unsigned)p->bank<<8)|p->texGroup,p->pos,p->size};
    }
}
static Vec3 smb_effect_lerp(Vec3 a,Vec3 b,float t) {
    return (Vec3){a.x+t*(b.x-a.x),a.y+t*(b.y-a.y),a.z+t*(b.z-a.z)};
}
static Quaternion smb_item_draw_rotation(const SmbItemDrawPose* a,const SmbItemDrawPose* b,float t) {
    Quaternion from=a->rotation,to=b->rotation;
    const float tau=6.28318530718f;
    if(!a->quaternion)return (Quaternion){
        from.x+t*remainderf(to.x-from.x,tau),from.y+t*remainderf(to.y-from.y,tau),
        from.z+t*remainderf(to.z-from.z,tau),from.w};
    float dot=from.x*to.x+from.y*to.y+from.z*to.z+from.w*to.w;
    float adjust=dot<0?-t:t,keep=1-t;
    Quaternion mixed={keep*from.x+adjust*to.x,keep*from.y+adjust*to.y,
                      keep*from.z+adjust*to.z,keep*from.w+adjust*to.w};
    float length=sqrtf(mixed.x*mixed.x+mixed.y*mixed.y+mixed.z*mixed.z+mixed.w*mixed.w);
    if(length<.0001f)return to;
    return (Quaternion){mixed.x/length,mixed.y/length,mixed.z/length,mixed.w/length};
}
static int smb_effect_near(Vec3 a,Vec3 b) {
    float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return x*x+y*y+z*z<10000.f;
}
static int smb_particle_continuous(const SmbParticleDrawPose* a,const SmbParticleDrawPose* b) {
    return a&&b&&a->particle&&a->particle==b->particle&&a->id==b->id&&a->texture==b->texture&&
           a->life>=b->life&&a->life-b->life<=1&&smb_effect_near(a->position,b->position);
}
static void smb_effect_apply(float alpha) {
    if(!smb_pose_enabled()||alpha>=.999999f)return;
    unsigned current=ticks%3,older=(ticks-2)%3,middle=(ticks-1)%3;
    unsigned revision=smb_native_world_revision();
    if(smb_effect_history[current].tick!=ticks||smb_effect_history[middle].tick!=ticks-1||
       smb_effect_history[older].tick!=ticks-2||
       smb_effect_history[current].revision!=revision||smb_effect_history[middle].revision!=revision||
       smb_effect_history[older].revision!=revision)return;
    float t=fmaxf(0,alpha)*2;
    unsigned from=t<=1?older:middle,to=t<=1?middle:current;
    if(t>1)t-=1;
    int trace=getenv("SMB_SMOKE")&&getenv("SMB_EFFECT_MOTION_TRACE");
    for(unsigned i=0;i<128;i++) {
        HSD_JObj* root=smb_effect_item_root(i);
        if(!root)continue;
        const SmbItemDrawPose* a=&smb_effect_history[from].items[i];
        const SmbItemDrawPose* b=&smb_effect_history[to].items[i];
        const SmbItemDrawPose* live=&smb_effect_history[current].items[i];
        if(a->id!=smb_items[i].id||a->id!=b->id||b->id!=live->id||
           smb_effect_history[older].items[i].id!=live->id||
           a->quaternion!=b->quaternion||b->quaternion!=live->quaternion||
           !smb_effect_near(a->position,live->position))continue;
        Vec3 pos=smb_effect_lerp(a->position,b->position,t),scale=smb_effect_lerp(a->scale,b->scale,t);
        Quaternion rotation=smb_item_draw_rotation(a,b,t);
        if(!memcmp(&pos,&root->translate,sizeof pos)&&!memcmp(&scale,&root->scale,sizeof scale)&&
           !memcmp(&rotation,&root->rotate,sizeof rotation))continue;
        smb_effect_item_restore[i]=smb_item_draw_pose(live->id,root);
        HSD_JObjSetTranslate(root,&pos);
        HSD_JObjSetScale(root,&scale);
        HSD_JObjSetRotation(root,&rotation);
        if(trace)fprintf(stderr,"SMB EFFECT ITEM tick=%u id=%u kind=%d alpha=%.4f delta=%.4f\n",
                         ticks,live->id,smb_items[i].item->kind,alpha,hypotf(pos.x-live->position.x,pos.z-live->position.z));
    }
    for(unsigned i=0;i<16;i++)for(HSD_Particle* p=hsd_804D0908[i];p;p=p->next) {
        if(smb_effect_particle_count==SMB_DRAW_PARTICLES)break;
        SmbParticleDrawPose* first=smb_particle_pose(older,p);
        SmbParticleDrawPose* second=smb_particle_pose(middle,p);
        SmbParticleDrawPose* live=smb_particle_pose(current,p);
        if(!smb_particle_continuous(first,second)||!smb_particle_continuous(second,live)||live->life!=p->life||
           live->id!=p->idnum)continue;
        SmbParticleDrawPose* a=from==older?first:second;
        SmbParticleDrawPose* b=to==middle?second:live;
        Vec3 pos=smb_effect_lerp(a->position,b->position,t);
        float size=a->size+t*(b->size-a->size);
        if(!memcmp(&pos,&p->pos,sizeof pos)&&size==p->size)continue;
        smb_effect_particle_restore[smb_effect_particle_count++]=(SmbParticleDrawPose){.particle=p,.position=p->pos,.size=p->size};
        p->pos=pos;
        p->size=size;
    }
    if(trace&&smb_effect_particle_count)
        fprintf(stderr,"SMB EFFECT PARTICLES tick=%u alpha=%.4f count=%u\n",ticks,alpha,smb_effect_particle_count);
}
static void smb_effect_finish(void) {
    for(unsigned i=0;i<128;i++)if(smb_effect_item_restore[i].id) {
        SmbItemDrawPose* saved=&smb_effect_item_restore[i];
        HSD_JObj* root=smb_effect_item_root(i);
        if(root&&saved->id==smb_items[i].id) {
            HSD_JObjSetTranslate(root,&saved->position);
            HSD_JObjSetScale(root,&saved->scale);
            HSD_JObjSetRotation(root,&saved->rotation);
        }
        saved->id=0;
    }
    for(unsigned i=0;i<smb_effect_particle_count;i++) {
        SmbParticleDrawPose* saved=&smb_effect_particle_restore[i];
        saved->particle->pos=saved->position;
        saved->particle->size=saved->size;
    }
    smb_effect_particle_count=0;
}
