#include <melee/it/types.h>
#include <melee/it/item.h>
#include <melee/it/kinds/itlinkarrow.h>
#include <melee/it/kinds/itlinkbomb.h>
#include <melee/it/kinds/itlinkhookshot.h>
#include <melee/it/kinds/itsamusgrapple.h>
#include <melee/ft/kinds/ftLink/ftlinkspecialn.h>
#include <melee/ft/kinds/ftKirby/forward.h>
#include <melee/ft/kinds/ftKoopa/forward.h>
#include <melee/ft/kinds/ftYoshi/forward.h>
static struct {Item* item;HSD_GObj* object;unsigned id,terrain,striking,attack_id,last_owner,deck;Vec3 anchor;} smb_items[128];
static struct {float position[3];unsigned kind;} smb_scenery_impacts[16];
static unsigned smb_scenery_impact_count;

void smb_native_item_scenery(Item* item,const Vec3* point,unsigned contact) {
    if(item->kind!=It_Kind_Fox_Laser&&item->kind!=It_Kind_Falco_Laser&&
       item->kind!=It_Kind_Samus_Charge&&item->kind!=253&&item->kind!=258)return;
    if(item->xDC8_word.flags.x13)return;
    for(unsigned i=0;i<128;i++)if(smb_items[i].item==item) {
        if(contact&&!smb_items[i].terrain&&smb_scenery_impact_count<16) {
            unsigned event=smb_scenery_impact_count++;
            memcpy(smb_scenery_impacts[event].position,point,12);
            smb_scenery_impacts[event].kind=item->kind;
        }
        smb_items[i].terrain=contact;
        return;
    }
}

int smb_embed_scenery_impact(float* point) {
    if(!smb_scenery_impact_count)return 0;
    unsigned i=--smb_scenery_impact_count;
    memcpy(point,smb_scenery_impacts[i].position,12);
    return smb_scenery_impacts[i].kind;
}
static unsigned smb_next_item=1,smb_attack[16]={1,1},smb_previous_hits[16],smb_previous_motion[16];
extern void m3d_ItemInit_original(Item*,HSD_GObj*);
extern void m3d_ItemForget_original(Item*);
void m3d_ItemInit(Item* item,HSD_GObj* parent) {
    /* Landing articles are authored on a 2D axis. Place each star on
     * the actual fighter lane before the item engine records its origin. */
    if(parent&&parent->classifier==HSD_GOBJ_CLASS_FIGHTER&&parent->user_data){
        Fighter* owner=parent->user_data;
        float lx,lz;
        if(owner->kind==38&&(smb_dedede_feedback_flags(owner,0)&SMB_DEDEDE_JUMP_LAND)&&
           m3d_GetLane(owner,&lx,&lz)){
            float side=item->facing_dir<0?-1.f:1.f;
            float reach=fminf(16.f,fmaxf(9.f,hypotf(item->pos.x-owner->cur_pos.x,item->pos.z-owner->cur_pos.z)));
            item->pos.x=owner->cur_pos.x+side*lx*reach;
            item->pos.z=owner->cur_pos.z+side*lz*reach;
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB SLAM article=%d side=%g reach=%g\n",item->kind,side,reach);
        }
    }
    m3d_ItemInit_original(item,parent);
    for(unsigned i=0;i<128;i++)if(!smb_items[i].item){smb_items[i].item=item;smb_items[i].object=item->entity;smb_items[i].id=smb_next_item++;return;}
    /* A crowded fight can exhaust the export registry. Native items still
     * simulate normally; do not terminate a game over an optional snapshot. */
    fprintf(stderr,"SMB ITEM REGISTRY full=128 snapshot_omitted=1\n");
}
void smb_native_item_retiring(void* raw) {
    HSD_GObj* retiring=raw;if(!retiring)return;
    /* A world refresh can retire a held arrow without retail's owner callback.
     * Clear exact owner references before the GObj slot can be reused. Otherwise
     * Link's next hitstun/landing cleanup attempts to destroy a freed arrow. */
    for(unsigned seat=0;seat<GM_MAX_PLAYERS;seat++)for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* object=Player_GetEntityAtIndex(seat,sub);if(!object)continue;
        Fighter* fp=object->user_data;if(!fp||(fp->kind!=Ft_Kind_Link&&fp->kind!=Ft_Kind_CLink))continue;
        if(fp->u.lk.arrow_gobj==retiring) {
            ftLk_SpecialN_UnsetArrow(object);
            fprintf(stderr,"SMB ITEM OWNER RELEASE seat=%u kind=%d arrow=1\n",seat,fp->kind);
        }
        if(fp->u.lk.x14==retiring) {
            ftLk_SpecialN_UnsetFv14(object);
            fprintf(stderr,"SMB ITEM OWNER RELEASE seat=%u kind=%d bow=1\n",seat,fp->kind);
        }
    }
}
void m3d_ItemForget(Item* item) {
    smb_native_item_retiring(item->entity);
    for(unsigned i=0;i<128;i++)if(smb_items[i].item==item)memset(&smb_items[i],0,sizeof smb_items[i]);
    m3d_ItemForget_original(item);
}
static unsigned smb_item_flags(Item* item) {
    unsigned flags=1;
    if(item->kind==It_Kind_Link_Bomb||item->kind==It_Kind_CLink_Bomb)flags|=2;
    if(item->kind==It_Kind_Link_Arrow||item->kind==It_Kind_CLink_Arrow)flags|=4;
    if(item->xDC8_word.flags.x13)flags|=8;
    switch(item->kind) {
        case It_Kind_Mario_Fire:
        case It_Kind_Luigi_Fire:
        case It_Kind_DrMario_Vitamin:
        case It_Kind_Link_Boomerang:
        case It_Kind_CLink_Boomerang:
        case It_Kind_Link_Arrow:
        case It_Kind_CLink_Arrow:
        case It_Kind_L_Gun_Beam:
        case It_Kind_StarRod_Star:
        case It_Kind_Fox_Laser:
        case It_Kind_Falco_Laser:
        case It_Kind_Seak_NeedleThrow:
        case It_Kind_F_Flower_Flame:
        case It_Kind_Koopa_Flame:
        case It_Kind_Lizardon_Flame1:
        case It_Kind_Lizardon_Flame2:
        case It_Kind_Lizardon_Flame3:
        case It_Kind_Lizardon_Flame4:
        case It_Kind_Kirby_MarioFire:
        case It_Kind_Kirby_LuigiFire:
        case It_Kind_Kirby_DrMarioVitamin:
        case It_Kind_Kirby_LinkArrow:
        case It_Kind_Kirby_CLinkArrow:
        case It_Kind_Kirby_FoxLaser:
        case It_Kind_Kirby_FalcoLaser:
        case It_Kind_Kirby_SeakNeedleThrow:
        case It_Kind_Kirby_KoopaFlame:
            flags|=SMB_HIT_LIGHT_PROJECTILE;
            break;
    }
    return flags;
}
static void smb_hit(SmbOutput* out,HitCapsule* hit,unsigned source,unsigned kind,unsigned flags,float scale,unsigned index,unsigned owner,unsigned owner_sub) {
    if(!hit->state)return;
    if(out->hit_count>=SMB_HITS)return;
    SmbHit* target=&out->hit[out->hit_count++];
    target->source=source;target->kind=kind;target->flags=flags;target->index=index;
    target->radius=hit->scale*(hit->x43_b1?1:scale);target->damage=hit->damage;
    target->kb_angle=hit->kb_angle;target->growth=hit->x24;target->fixed=hit->x28;target->base=hit->x2C;
    target->element=hit->element;target->severity=hit->sfx_severity;target->sound=hit->sfx_kind;
    target->owner=owner;target->owner_sub=owner_sub;target->rehit=hit->x40_b4;
    memcpy(target->start,&hit->x58,12);memcpy(target->end,&hit->x4C,12);
}
static void smb_collect_items(SmbOutput* out,Fighter* fighter) {
    HSD_GObj* partner=smb_partner();
    /* Multi-jump fighters have additional aerial states beyond Fall. */
    int m=fighter->motion_id;
    int extra=fighter->co_attrs.max_jumps>2&&m>=ftCo_MS_Count&&
        m<ftCo_MS_Count+(fighter->kind==Ft_Kind_Kirby?10:fighter->co_attrs.max_jumps-1);
    if(fighter->x1968_jumpsUsed>=fighter->co_attrs.max_jumps&&
       ((m>=ftCo_MS_JumpF&&m<=ftCo_MS_FallAerialB)||extra))out->abilities|=SMB_JUMPS_SPENT;
    Fighter* fighters[16]={fighter,partner?partner->user_data:NULL};
    unsigned actors=smb_battle.active?16:2*(1+smb_guests.count);
    if(actors>2)for(unsigned n=0;n<actors;n++) {
        HSD_GObj* obj=Player_GetEntityAtIndex(n/2,n%2);
        fighters[n]=obj&&(!smb_battle.active||(smb_battle.alive&(1u<<(n/2))))?obj->user_data:NULL;
    }
    for(unsigned n=0;n<actors;n++)if(fighters[n]&&!fighters[n]->is_sleeping) {
        Fighter* fp=fighters[n];unsigned hits=0;
        for(unsigned i=0;i<4;i++)if(fp->x914[i].state)hits|=1u<<i;
        if(hits&&(hits!=smb_previous_hits[n]||fp->motion_id!=smb_previous_motion[n]))smb_attack[n]++;
        unsigned move=fp->x2068_attackID;
        int down=move==FtMoveId_AttackLw3||move==FtMoveId_AttackLw4||move==FtMoveId_AttackAirLw;
        if(!n&&down&&fp->motion_id>=ftCo_MS_Attack11&&fp->motion_id<=ftCo_MS_AttackAirLw)out->abilities|=SMB_DOWN_ATTACK;
        int motion=fp->motion_id;
        if(!n&&((fp->kind==Ft_Kind_Kirby&&(motion==ftKb_MS_SpecialLw||motion==ftKb_MS_SpecialAirLw))||
           (fp->kind==Ft_Kind_Koopa&&(motion==ftKp_MS_SpecialAirLw||motion==ftKp_MS_SpecialLwLanding))||
           (fp->kind==Ft_Kind_Yoshi&&(motion==ftYs_MS_SpecialAirLw||motion==ftYs_MS_SpecialLwLanding))))
            out->abilities|=SMB_HEAVY_BOX_IMPACT;
        smb_previous_hits[n]=hits;smb_previous_motion[n]=fp->motion_id;
        for(unsigned i=0;i<4;i++) {
            HitCapsule* hit=&fp->x914[i];unsigned flags=(hit->element==HitElement_Catch?16:0)|(down?32:0);
            if(n<2&&(flags&16)&&hit->state)out->grab_active=1;
            smb_hit(out,hit,0x80000000u|(n<<(actors>2?26:30))|smb_attack[n],fp->kind,flags,fp->x34_scale.y,i,fp->player_idx,fp->is_sub_fighter?1:0);
        }
    }
    for(unsigned i=0;i<128;i++)if(smb_items[i].item) {
        Item* item=smb_items[i].item;unsigned flags=smb_item_flags(item);
        if(out->item_count>=SMB_ITEMS)break;
        SmbItem* dest=&out->item[out->item_count++];dest->id=smb_items[i].id;dest->kind=item->kind;dest->motion=item->msid;dest->flags=flags;
        memcpy(dest->position,&item->pos,12);memcpy(dest->velocity,&item->x40_vel,12);
        dest->owner=UINT32_MAX;dest->owner_sub=0;
        for(unsigned seat=0;seat<GM_MAX_PLAYERS;seat++)for(unsigned sub=0;sub<2;sub++)
            if(item->owner&&item->owner==Player_GetEntityAtIndex(seat,sub)){dest->owner=seat;dest->owner_sub=sub;}
        extern void smb_native_item_animation(Item*,SmbItem*);
        smb_native_item_animation(item,dest);
        HSD_JObj* root=smb_items[i].object->hsd_obj;
        if(root) {
            memcpy(dest->rotation,&root->rotate,sizeof dest->rotation);memcpy(dest->scale,&root->scale,sizeof dest->scale);
            dest->model_flags|=((root->flags&JOBJ_HIDDEN)?1:0)|((root->flags&JOBJ_USE_QUATERNION)?2:0);
        }
        /* Keep the render identity stable. A new swing can strike the same
         * world target again, but its four capsules share one contact. */
        unsigned source=dest->id,owner=dest->owner;
        if(owner<SMB_ROYALE_SEATS)smb_items[i].last_owner=owner+1;
        else if(smb_battle.active&&smb_items[i].last_owner)owner=smb_items[i].last_owner-1;
        if(item->kind<35){
            unsigned active=0;
            for(unsigned h=0;h<4;h++)active|=!!item->x5D4_hitboxes[h].hit.state;
            if(active&&!smb_items[i].striking)smb_items[i].attack_id=smb_next_item++;
            smb_items[i].striking=active;
            if(active)source=smb_items[i].attack_id;
        }
        for(unsigned h=0;h<4;h++)smb_hit(out,&item->x5D4_hitboxes[h].hit,source,item->kind,flags|(item->x5D4_hitboxes[h].hit.element==HitElement_Catch?16:0),item->scl,h,owner,dest->owner_sub);
    }
    if(getenv("SMB_SCENARIO")&&out->hit_count) {
        static unsigned traces;
        if(traces++<20)for(unsigned i=0;i<out->hit_count;i++){SmbHit* h=&out->hit[i];fprintf(stderr,"SMB CAPSULE source=%u flags=%u damage=%.2f radius=%.2f a=%.2f,%.2f,%.2f b=%.2f,%.2f,%.2f\n",h->source,h->flags,h->damage,h->radius,h->start[0],h->start[1],h->start[2],h->end[0],h->end[1],h->end[2]);}
    }
    static unsigned last=UINT32_MAX;
    if(out->item_count!=last){last=out->item_count;fprintf(stderr,"SMB ITEMS tick=%u count=%u hits=%u\n",ticks,out->item_count,out->hit_count);
        for(unsigned i=0;i<out->item_count;i++)fprintf(stderr,"SMB ITEM id=%u kind=%u flags=%u motion=%u x=%.3f y=%.3f z=%.3f\n",out->item[i].id,out->item[i].kind,out->item[i].flags,out->item[i].motion,out->item[i].position[0],out->item[i].position[1],out->item[i].position[2]);
    }
}
int smb_embed_contact(unsigned id) {
    for(unsigned i=0;i<128;i++)if(smb_items[i].item&&(smb_items[i].id==id||(id&&smb_items[i].attack_id==id))) {
        Item* item=smb_items[i].item;HSD_GObj* object=smb_items[i].object;
        unsigned flags=smb_item_flags(item);
        if(flags&4){itLinkArrow_Logic98_DmgDealt(object);Item_8026A8EC(object);}
        else if(flags&2){if(item->msid!=5)it_8029F69C(object);}
        else {extern int smb_native_item_contact(HSD_GObj*);return smb_native_item_contact(object);}
        return 0;
    }
    return -1;
}
#include <melee/ft/ftcommon.h>
static int smb_attached(Fighter* fp,HSD_GObj* o){
    return fp&&o&&(fp->item_gobj==o||fp->x1978==o||fp->x197C==o||fp->x1980==o);
}
static void smb_destroy_world_item(HSD_GObj* object) {
    Item* item=object->user_data;
    /* Area teardown bypasses the usual timeout/drop callbacks. */
    if(item->kind<It_Kind_Common_End)for(unsigned seat=0;seat<GM_MAX_PLAYERS;seat++)for(int sub=0;sub<2;sub++){
        HSD_GObj* actor=Player_GetEntityAtIndex(seat,sub);
        Fighter* fp=actor?actor->user_data:NULL;
        if(!smb_attached(fp,object))continue;
        if(fp->x197C==object){ftCommon_8007F8E8(actor);ftCommon_8007F9B4(actor);}
        if(fp->x1980==object)ftCommon_8007FF74(actor);
        if(fp->x1978==object||fp->item_gobj==object)ftCommon_8007E6DC(actor,object,0);
    }
    /* Tethers own chain GObjs and a fighter-side reference. Their native
     * teardown clears both; generic item deletion leaves a dangling callback. */
    if(item->kind==It_Kind_Samus_GBeam) {
        fprintf(stderr,"SMB WORLD ITEM REMOVE kind=%d native_tether=1\n",item->kind);
        it_802B7B84(object);
    } else if(item->kind==It_Kind_Link_HShot||item->kind==It_Kind_CLink_HShot) {
        fprintf(stderr,"SMB WORLD ITEM REMOVE kind=%d native_tether=1\n",item->kind);
        it_802A2B10(object);
    } else Item_8026A8EC(object);
}
void smb_native_reset_world_items(void) {
    extern void smb_native_reset_remote_articles(void);smb_native_reset_remote_articles();
    for(unsigned i=0;i<128;i++)if(smb_items[i].object)smb_destroy_world_item(smb_items[i].object);
}
/* World revisions pack generation, SM64 level and area. The three
 * castle maps are joined by doors even though their level numbers differ. */
static int smb_castle_map(unsigned id){return id==6||id==16||id==26;}
/* Project the support point onto the previous triangle, then reuse its
 * barycentric coordinates on the new pose. Keep gravity world vertical. */
/* Integer collision vertices wobble as a deck turns. Use the platform
 * origin and angle for rigid horizontal motion, retaining triangle support
 * for tilting decks and surfaces animated separately from their owner. */
static SmbDeckPose deck_previous[1024],deck_current[1024];
static unsigned deck_revision,deck_count;
void smb_embed_decks(const SmbDeckPose* poses,unsigned n,unsigned revision){
    if(n>1024)n=1024;
    if(deck_revision==revision&&deck_count==n)memcpy(deck_previous,deck_current,n*sizeof(*poses));
    else memset(deck_previous,0,sizeof deck_previous);
    memcpy(deck_current,poses,n*sizeof(*poses));deck_count=n;deck_revision=revision;
}
static int smb_deck_delta(const SmbSurface* old,const SmbSurface* now,unsigned count,
                          const int* lines,unsigned size,int line,Vec3 p,int hanging,Vec3* move,float* yaw){
    if(!lines)return 0;
    int found=line>=0&&(unsigned)line<size?lines[line]:-1;
    if(hanging){
        Vec3 edge;float nx,nz;
        if(!m3d_DelfinoLedge(&p,&edge,&nx,&nz)||hypotf(edge.x-p.x,edge.z-p.z)>22)return 0;
        p=edge;p.x+=2*nx;p.z+=2*nz;
    }
    for(unsigned i=hanging?0:(unsigned)found;i<count;i++){
        if(!hanging&&i!=(unsigned)found)break;
        if(!(old[i].flags>>8)||(old[i].flags>>8)!=(now[i].flags>>8)||
           ((old[i].flags|now[i].flags)&3)||old[i].normal[1]<.25f||now[i].normal[1]<.25f)continue;
        const float *a=old[i].vertices,*b=now[i].vertices;
        float x=a[3]-a[0],z=a[5]-a[2],u=a[6]-a[0],v=a[8]-a[2],d=x*v-z*u;
        if(fabsf(d)<.01f)continue;
        float s=((p.x-a[0])*v-(p.z-a[2])*u)/d,t=(x*(p.z-a[2])-z*(p.x-a[0]))/d;
        if(s<-.04f||t<-.04f||s+t>1.04f)continue;
        float q=1-s-t;
        if(fabsf(p.y-(a[1]*q+a[4]*s+a[7]*t))>(hanging?2:25))continue;
        float delta[3];
        for(int j=0;j<3;j++)delta[j]=(b[j]-a[j])*q+(b[3+j]-a[3+j])*s+(b[6+j]-a[6+j])*t;
        if(hypotf(delta[0],delta[2])>65||fabsf(delta[1])>65)return 0;
        unsigned id=old[i].flags>>8;
        if(id<deck_count&&deck_previous[id].valid&&deck_current[id].valid){
            SmbDeckPose a0=deck_previous[id],a1=deck_current[id];
            float turn=(int16_t)(a1.yaw-a0.yaw)*(6.28318530718f/65536.f);
            float c=cosf(turn),sn=sinf(turn),rx=p.x-a0.x,rz=p.z-a0.z;
            Vec3 shift={(a1.x-a0.x)+(c-1)*rx+sn*rz,a1.y-a0.y,(a1.z-a0.z)+(c-1)*rz-sn*rx};
            if(hypotf(shift.x-delta[0],shift.z-delta[2])<.35f&&fabsf(shift.y-delta[1])<.25f){
                *move=shift;*yaw=turn;return 1;
            }
        }
        *move=(Vec3){delta[0],delta[1],delta[2]};
        float X=b[3]-b[0],Z=b[5]-b[2];
        *yaw=atan2f(z*X-x*Z,x*X+z*Z);
        return 1;
    }
    return 0;
}
void smb_move_riders(const SmbSurface* old,const SmbSurface* now,unsigned count,const int* lines,unsigned size){
    Vec3 d;float yaw;
    for(unsigned i=0;i<128;i++){
        Item* it=smb_items[i].item;
        unsigned prior=smb_items[i].deck;smb_items[i].deck=0;
        if(!it||it->ground_or_air!=GA_Ground||it->xDC8_word.flags.x13)continue;
        CollData* c=&it->x378_itemColl;
        if(!smb_deck_delta(old,now,count,lines,size,c->floor.index,it->pos,0,&d,&yaw))continue;
        unsigned deck=now[lines[c->floor.index]].flags>>8;
        if(deck<deck_count&&deck_current[deck].valid&&deck_previous[deck].valid&&
           hypotf(it->x40_vel.x,it->x40_vel.z)<.01f){
            SmbDeckPose pose=deck_current[deck];
            float a=pose.yaw*(6.28318530718f/65536.f),co=cosf(a),si=sinf(a);
            float x=it->pos.x+d.x-pose.x,z=it->pos.z+d.z-pose.z;
            Vec3 local={x*co-z*si,0,z*co+x*si},fixed=smb_items[i].anchor;
            if(prior!=deck||hypotf(local.x-fixed.x,local.z-fixed.z)>.035f)
                smb_items[i].anchor=fixed=local;
            smb_items[i].deck=deck;
            d.x=pose.x+fixed.x*co+fixed.z*si-it->pos.x;
            d.z=pose.z+fixed.z*co-fixed.x*si-it->pos.z;
        }
        it->pos.x+=d.x;it->pos.y+=d.y;it->pos.z+=d.z;
        c->cur_pos=c->prev_pos=c->last_pos=it->pos;
        float x=it->x40_vel.x,z=it->x40_vel.z;
        it->x40_vel.x=x*cosf(yaw)+z*sinf(yaw);it->x40_vel.z=z*cosf(yaw)-x*sinf(yaw);
        if(it->entity->hsd_obj)HSD_JObjSetTranslate(it->entity->hsd_obj,&it->pos);
    }
    /* The Adventure lead already moves through SM64 platform displacement. */
    for(unsigned seat=smb_battle.active?0:1;seat<(smb_battle.active?SMB_ROYALE_SEATS:1+smb_guests.count);seat++)
    for(int sub=0;sub<2;sub++){
        HSD_GObj* o=Player_GetEntityAtIndex(seat,sub);if(!o)continue;
        Fighter* fp=o->user_data;if(!fp||fp->is_sleeping)continue;
        int hang=fp->motion_id==ftCo_MS_CliffCatch||fp->motion_id==ftCo_MS_CliffWait;
        if(!hang&&fp->ground_or_air!=GA_Ground)continue;
        if(!smb_deck_delta(old,now,count,lines,size,fp->coll_data.floor.index,fp->cur_pos,hang,&d,&yaw))continue;
        smb_translate(o,d,0);
        float x,z;if(m3d_GetLane(fp,&x,&z))m3d_SetLane(fp,x*cosf(yaw)+z*sinf(yaw),z*cosf(yaw)-x*sinf(yaw));
    }
}
void smb_native_change_room(unsigned before,unsigned after){
    unsigned a=(before>>8)&255,b=(after>>8)&255;
    if(smb_battle.active||(a!=b&&!(smb_castle_map(a)&&smb_castle_map(b)))){
        smb_native_reset_world_items();return;
    }
    extern void smb_native_reset_remote_articles(void);smb_native_reset_remote_articles();
    for(unsigned i=0;i<128;i++){
        HSD_GObj* obj=smb_items[i].object;
        if(!obj)continue;
        int held=0;
        if(smb_items[i].item&&smb_items[i].item->kind<It_Kind_Common_End){
            for(unsigned seat=0;seat<=smb_guests.count&&!held;seat++)for(int sub=0;sub<2;sub++){
                HSD_GObj* actor=Player_GetEntityAtIndex(seat,sub);
                if(actor&&smb_attached(actor->user_data,obj)){held=1;break;}
            }
        }
        if(!held)smb_destroy_world_item(obj);
        else if(getenv("SMB_SMOKE"))fprintf(stderr,"ROOM KEEP id=%u kind=%d from=%u to=%u\n",smb_items[i].id,smb_items[i].item->kind,before,after);
    }
}
void smb_native_clear_npc_items(unsigned slot) {
    for(unsigned i=0;i<128;i++)if(smb_items[i].item) {
        HSD_GObj* owner=smb_items[i].item->owner;
        if(owner&&(owner==Player_GetEntityAtIndex(slot,0)||owner==Player_GetEntityAtIndex(slot,1)))smb_destroy_world_item(smb_items[i].object);
    }
}

/* World enemies are not Melee fighters, so their hits cannot enter Melee's
 * normal fighter-vs-fighter presentation callback. Reuse the source capsule's
 * real hit-sound data and the common native hit-spark routine at world contact. */
#include <melee/ft/ftcoll.h>
#include <melee/lb/lbcollision.h>
int smb_embed_impact(unsigned source,unsigned index,const float* position) {
    if(!ready||index>=4||!position)return -1;
    HSD_GObj* owner=Player_GetEntity(0);HitCapsule* hit=NULL;
    if(source&0x80000000u) {
        owner=Player_GetEntityAtIndex(0,(source>>30)&1);
        if(owner&&!((Fighter*)owner->user_data)->is_sleeping)hit=&((Fighter*)owner->user_data)->x914[index];
    } else for(unsigned i=0;i<128;i++)if(smb_items[i].item&&(smb_items[i].id==source||(source&&smb_items[i].attack_id==source))) {
        hit=&smb_items[i].item->x5D4_hitboxes[index].hit;break;
    }
    if(!hit||!owner)return -1;
    Vec3 point={position[0],position[1],position[2]};
    HSD_GObj* previous=HSD_GObj_804D7814;HSD_GObj_804D7814=owner;
    ftColl_80078538(owner,&point,(unsigned)hit->sfx_severity,hit->damage,50.f);
    int sound=lbColl_80005BB0(hit,0x72);
    HSD_GObj_804D7814=previous;
    fprintf(stderr,"SMB WORLD IMPACT source=%u index=%u severity=%d sound_kind=%d audio_handle=%d native_spark=1\n",source,index,hit->sfx_severity,hit->sfx_kind,sound);
    return 0;
}

/* Once SM64 takes ownership of a carried object, close a tether and retain
 * the fighter's native holding pose. Simulation resets normally on return. */
#include <melee/ft/fighter.h>
#include <melee/ft/ftanim.h>
#include <melee/it/kinds/itlinkhookshot.h>
#include <melee/it/kinds/itsamusgrapple.h>
int smb_embed_hold(void) {
    HSD_GObj* object=Player_GetEntity(0);if(!object)return -1;
    Fighter* fp=object->user_data;
    /* Native teardown retires chain links, owner references and accessory
     * callbacks together. Deleting only the item leaves a dangling tether. */
    if(fp->kind==Ft_Kind_Link||fp->kind==Ft_Kind_CLink)it_802A7AAC(object);
    else if(fp->kind==Ft_Kind_Samus)it_802BAC3C(object);
    Fighter_ChangeMotionState(object,fp->kind==Ft_Kind_Yoshi?ftCo_MS_Wait:ftCo_MS_CatchWait,Ft_MF_None,0,1,0,NULL);
    fprintf(stderr,"SMB HOLD POSE native_catch_wait=%d hand_item=%d\n",fp->kind!=Ft_Kind_Yoshi,fp->kind==Ft_Kind_Yoshi);return 0;
}
