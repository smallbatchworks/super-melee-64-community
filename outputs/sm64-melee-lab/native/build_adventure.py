#!/usr/bin/env python3
"""Rebuild the adventure against this experiment's frozen native ABI and objects.

The owner's concurrently edited Melee checkout is never compiled or modified.
Requires the pinned bootstrap and local-disc asset caches under work/.
"""
from pathlib import Path
from build_paths import project_root
import os,sys,shutil
import hashlib, json, subprocess
HERE=Path(__file__).resolve().parent
ROOT=project_root(__file__)
OUT=Path(os.environ.get('SMB_RUNTIME_DIR',str(ROOT/'work/melee-embedded')))

def embedded_slide_air_source(source):
    declaration='void smb_native_slide_air(Fighter*);'
    if declaration in source:return source
    boundary='            smb_native_water_physics(fp);'
    if source.count(boundary)!=1:raise ValueError('Native airborne slide physics boundary')
    return '#include <melee/ft/types.h>\n'+declaration+'\n'+source.replace(boundary,boundary+'\n            smb_native_slide_air(fp);',1)

def embedded_ledge_spark_source(source):
    spawn='        efAsync_Spawn(gobj, &fp->x60C, 2, 1052, 0, &vec);'
    if source.count(spawn)!=1:raise ValueError('Native ledge sparkle placement boundary')
    return source.replace(spawn,'''        /* The queued sparkle has a world-space position and no joint. */
        if (m3d_MapIsActive(fp)) {
            m3d_MapToWorld(&vec);
        }
'''+spawn,1)

def embedded_shadow_source(source):
    # Retain one backing image per simultaneous shadow. The embedded host
    # keeps the same heap across CSS re-entry and renders its own shadows.
    start=source.index('void HSD_ShadowRemove(')
    return source[:start]+"""
static struct { void* pixels; int busy; } smb_shadow_pool[32];
static void* smb_shadow_image(u32 size){
    if(size==32768)for(int i=0;i<32;i++)if(!smb_shadow_pool[i].busy){
        if(!smb_shadow_pool[i].pixels)smb_shadow_pool[i].pixels=HSD_MemAlloc(size);
        smb_shadow_pool[i].busy=1;
        return smb_shadow_pool[i].pixels;
    }
    return HSD_MemAlloc(size);
}
static void smb_release_shadow(void* pixels){
    for(int i=0;i<32;i++)if(pixels==smb_shadow_pool[i].pixels){
        smb_shadow_pool[i].busy=0;
        return;
    }
    HSD_Free(pixels);
}
"""+source[start:].replace('HSD_Free(DP(void,','smb_release_shadow(DP(void,').replace('HSD_MemAlloc(size)','smb_shadow_image(size)')

def embedded_shadow_ball_source(source):
    start=source.index('void it_802C53F0(')
    end=source.index('\nvoid it_2725_Logic101_Destroyed',start)
    release=source[start:end]
    if 'm3d_ItemReleasePoint' in release:return source
    boundary='        ip->pos = *pos;'
    if release.count(boundary)!=1:raise ValueError('Shadow Ball release position boundary')
    release=release.replace(boundary,'''        /* Reconstruct the world-space hand point and capture the current
         * lane, just as the native 3D arrow and charge shot releases do. */
        m3d_ItemReleasePoint(ip, pos);
'''+boundary)
    return '#include <pc/world/m3d.h>\n'+source[:start]+release+source[end:]

def embedded_sheik_chain_source(source):
    """Integrate Chain's horizontal velocities in the fighter's movement plane."""
    if 'smb_sheik_chain_step' in source:
        return source
    helpers = {
        'it_802BBB0C': 'smb_sheik_chain_extend',
        'it_802BBC38': 'smb_sheik_chain_retract_links',
        'it_802BBD64': 'smb_sheik_chain_launch',
        'it_802BBED0': 'smb_sheik_chain_bounce',
        'it_802BC94C': 'smb_sheik_chain_retract',
    }
    for native, local in helpers.items():
        if source.count(native + '(') != (3 if native == 'it_802BBB0C' else 2):
            raise ValueError('Sheik Chain call boundary: ' + native)
        source = source.replace(native + '(ItemLink*', local + '(Item* ip, ItemLink*')
        source = source.replace(native + '(', local + '(' + ('temp_r30' if native == 'it_802BBD64' else 'ip') + ', ')
    for local in helpers.values():
        for result in ('void', 'bool', 'enum_t'):
            source = source.replace('\n' + result + ' ' + local, '\nstatic ' + result + ' ' + local)
    if source.count('it_802A4420(') != 7:
        raise ValueError('Sheik Chain integration boundary')
    source = source.replace('it_802A4420(', 'smb_sheik_chain_step(ip, ')
    boundary = 'const Vec3 it_803B8680 = { 0 };'
    if source.count(boundary) != 1:
        raise ValueError('Sheik Chain local declarations boundary')
    source = source.replace(boundary, '''static enum_t smb_sheik_chain_launch(Item*, ItemLink*, Vec3*, itSeakChain_Attrs*);
static enum_t smb_sheik_chain_bounce(Item*, ItemLink*, Vec3*, itSeakChain_Attrs*);
static bool smb_sheik_chain_retract(Item*, ItemLink*, Vec3*, itSeakChain_Attrs*, float);

static void smb_sheik_chain_step(Item* item, ItemLink* link)
{
    Fighter_GObj* owner = item->xDD4_itemVar.seakchain.parent_gobj;
    float lane_x = 1.0f, lane_z = 0.0f;
    if (owner != NULL && m3d_FighterIs3D(GET_FIGHTER(owner))) {
        m3d_GetLane(GET_FIGHTER(owner), &lane_x, &lane_z);
    }
    /* Stick input, braking and bounce calculations use lane-local speeds.
     * The links, collision tests and hitboxes share world positions. */
    link->pos.x += link->vel.x * lane_x - link->vel.z * lane_z;
    link->pos.y += link->vel.y;
    link->pos.z += link->vel.x * lane_z + link->vel.z * lane_x;
}

''' + boundary)
    boundary = '    link->pos.z += link->vel.x * lane_z + link->vel.z * lane_x;'
    source = source.replace(boundary, boundary + '''
    if (link == item->xDD4_itemVar.seakchain.x0 && getenv("SMB_SMOKE") && getenv("SMB_CHAIN_TRACE")) {
        fprintf(stderr, "SMB SHEIK CHAIN tip=%.4f,%.4f,%.4f lane=%.4f,%.4f local_velocity=%.4f,%.4f,%.4f\\n",
                link->pos.x, link->pos.y, link->pos.z, lane_x, lane_z,
                link->vel.x, link->vel.y, link->vel.z);
    }''', 1)
    return '#include <pc/world/m3d.h>\n#include <stdio.h>\n#include <stdlib.h>\n' + source

def embedded_charizard_articles_source(source):
    if 'smb_charizard_article_effect' in source:
        return source
    boundary = '    bool thunder_tuned;'
    if source.count(boundary) != 1:raise ValueError('Charizard article lifetime boundary')
    source = source.replace(boundary,boundary+'\n    bool charizard_effect_started;',1)
    boundary = 'static bool animated(HSD_GObj* o) { tune_thunder(o);return state_event(o,1)!=0; }'
    if source.count(boundary) != 1:raise ValueError('Charizard article animation boundary')
    return '#include <melee/ef/efsync.h>\n' + source.replace(boundary, r'''/* Charizard's flame inherits retail Bowser article routines that never
 * select an emitter for a custom item kind. Attach the effects from his
 * own loaded particle bank to the existing gameplay articles. */
static void smb_charizard_article_effect(HSD_GObj* object)
{
    Item* item = object->user_data;
    struct CustomItem* article = definition(item->kind);
    if (article->owner != 2 || article->article == 1 || !m3d_StageIs3D()) return;
    for (unsigned i = 0; i < live_count; ++i) {
        if (live[i].object != object) continue;
        if (live[i].charizard_effect_started) return;
        live[i].charizard_effect_started = true;
        break;
    }
    if (article->article == 0) {
        int variant = (unsigned) item->x8 % 6;
        void* flame = efSync_Spawn(6005 + variant, object, GET_JOBJ(object));
        if (getenv("SMB_SMOKE") && getenv("SMB_ARTICLE_RENDER_TRACE"))
            fprintf(stderr, "SMB CHARIZARD FLAME variant=%d visible=%d\n", variant, flame != NULL);
    } else if (article->article == 2) {
        Vec3 position = item->pos;
        efSync_Spawn(0x3E9, NULL, &position);
        if (getenv("SMB_SMOKE") && getenv("SMB_ARTICLE_RENDER_TRACE"))
            fprintf(stderr, "SMB CHARIZARD ROCK DUST position=%.3f,%.3f,%.3f\n", position.x, position.y, position.z);
    }
}
static bool animated(HSD_GObj* object)
{
    tune_thunder(object);
    smb_charizard_article_effect(object);
    return state_event(object, 1) != 0;
}''', 1)

def embedded_charizard_particle_bank_source(source):
    if 'smb_particle_range' in source:
        return source
    boundary = '    if (idx >= psCmdListArray[bank]) {'
    if source.count(boundary) != 1:
        raise ValueError('Custom particle bank lookup boundary')
    return source.replace(boundary, '''    /* PC effect IDs use bank*1000. The archive command table is biased
     * by its authored first ID, so an upper bound alone allows reads
     * BEFORE the allocation (notably Diddy projectiles, 23000 vs 49000).
     * Counts from Ef{Wf,Dd,Lz,Lc,Sn,De,Ts}Data, in m3d_effect_data order. */
    if (bank >= 22 && bank <= 28) {
        static const int smb_particle_range[7][2] = {
            {22000,14},{49000,3},{12000,22},{22000,30},
            {22000,9},{5000,10},{22000,11}
        };
        int first = smb_particle_range[bank-22][0];
        int count = smb_particle_range[bank-22][1];
        int slot = idx - bank*1000;
        if (slot < 0 || slot >= count || psCmdListArray[bank] != first + count)
            return NULL;
        idx = first + slot;
    }

''' + boundary, 1)

def embedded_kirby_jab_trace(source):
    boundary='    return ret_obj;'
    if source.count(boundary)!=1:raise ValueError('Native effect return boundary')
    return source.replace(boundary, r'''    if(gobj&&ftLib_IsFighter(gobj)&&getenv("SMB_SMOKE")&&getenv("SMB_JAB_TRACE")) {
        Fighter* fighter=gobj->user_data;
        if(fighter->kind==4)fprintf(stderr,"SMB KIRBY EFFECT motion=%d id=%x created=%d\n",fighter->motion_id,gfx_id,ret_obj!=NULL);
    }
''' + boundary,1)


def embedded_charizard_smoke_source(source):
    if 'smb_charizard_smoke' in source:
        return source
    boundary = 'void* efAsync_Dispatch(s32 gfx_id, HSD_GObj* gobj, va_list vlist)'
    if source.count(boundary) != 1:
        raise ValueError('Directional particle entry')
    source = source.replace(boundary, r'''static void smb_charizard_smoke(HSD_GObj* gobj, HSD_Generator* generator, int effect)
{
    if (!generator || !generator->appsrt || !gobj || !ftLib_IsFighter(gobj)) return;
    Fighter* fighter = GET_FIGHTER(gobj);
    float lane_x, lane_z;
    if ((fighter->kind != 35 && fighter->kind != Ft_Kind_Koopa) || !m3d_FighterIs3D(fighter) ||
        !m3d_GetLane(fighter, &lane_x, &lane_z)) return;
    Vec3 origin = generator->appsrt->translate;
    float yaw;
    if (effect != 0x42E && effect != 0x430 && smb_charizard_trail(gobj, &origin, &yaw)) {
        generator->appsrt->translate = origin;
        generator->appsrt->rot.y = yaw + (fighter->facing_dir < 0.f ? -M_PI_2_F : M_PI_2_F);
    } else {
        generator->appsrt->rot.y += atan2f(-lane_z, lane_x);
    }
    if (getenv("SMB_SMOKE") && getenv("SMB_ARTICLE_RENDER_TRACE"))
        fprintf(stderr, "SMB CHARIZARD SMOKE effect=%x motion=%d lane=%.3f,%.3f yaw=%.3f\n",
                effect, fighter->motion_id, lane_x, lane_z, generator->appsrt->rot.y);
}

''' + boundary, 1)
    boundary = '        ret_obj = efLib_CreateGenerator(0x50, &translate);'
    if source.count(boundary) != 1:
        raise ValueError('Charizard motion dust origin boundary')
    source = source.replace(boundary, '''        float trail_yaw;
        bool trail = smb_charizard_trail(gobj, &translate, &trail_yaw);
''' + boundary, 1)
    boundary = '                psAppSRT->rot.y = rot_y;'
    if source.count(boundary) != 1:
        raise ValueError('Charizard motion dust orientation boundary')
    source = source.replace(boundary, boundary + '''
                if (trail) psAppSRT->rot.y += trail_yaw;''', 1)
    # The declaration belongs to the case block, local to the compound effect.
    source = source.replace('    case 0x3ED:\n', '    case 0x3ED: {\n', 1)
    source = source.replace('    case 0x3EE:\n', '    }\n    case 0x3EE:\n', 1)
    start=source.index('    case 0x3FF:')
    end=source.index('    case 0x400:',start)
    source=source[:start]+r'''    case 0x3FF: {
        Vec3 position = *va_arg(vlist, Vec3*);
        f32 facing = *va_arg(vlist, f32*);
        f32 tilt = *va_arg(vlist, f32*);
        float x=1.f,z=0.f;
        Fighter* fighter=gobj&&ftLib_IsFighter(gobj)?GET_FIGHTER(gobj):NULL;
        bool inhale=fighter&&m3d_FighterIs3D(fighter)&&
            ((fighter->kind==4&&(fighter->motion_id==354||fighter->motion_id==357))||
             (fighter->kind==38&&fighter->motion_id>=345&&fighter->motion_id<=352))&&
            m3d_GetLane(fighter,&x,&z);
        float trail_yaw;
        bool trail=smb_charizard_trail(gobj,&position,&trail_yaw);
        if(trail)facing=fighter->facing_dir;
        if(inhale){
            position.x=fighter->cur_pos.x-x*fighter->facing_dir*5;
            position.z=fighter->cur_pos.z-z*fighter->facing_dir*5;
            facing=fighter->facing_dir;
        }
        ret_obj=efLib_Create_Attach_Pos(5,gobj,&position);
        if(ret_obj){
            effect=ret_obj;
            effect->state_flags|=EF_STATE_ASYNC;
            Effect_SetFacingDir(effect,facing);
            Effect_SetRotationZ(effect,tilt);
            if(trail||inhale){
                HSD_JObj* root=GET_JOBJ(effect->gobj);
                HSD_JObjSetRotationY(root,HSD_JObjGetRotationY(root)+(trail?trail_yaw:atan2f(-z,x)));
                if(inhale&&getenv("SMB_SMOKE")&&getenv("SMB_INHALE_TRACE"))fprintf(stderr,
                    "SMB INHALE REAR SMOKE kind=%d xyz=%.3f,%.3f,%.3f lane=%.3f,%.3f\n",
                    fighter->kind,position.x,position.y,position.z,x,z);
            }
        }
        break;
    }
'''+source[end:]
    boundary = '    return ret_obj;'
    if source.count(boundary) != 1:
        raise ValueError('Charizard directional particle exit')
    source = source.replace(boundary, '''    switch (gfx_id) {
    case 0x3EF: case 0x3F0: case 0x3F1: case 0x3F2:
    case 0x3FE: case 0x400: case 0x401: case 0x42E: case 0x430:
        smb_charizard_smoke(gobj, ret_obj, gfx_id);
        break;
    }
''' + boundary, 1)
    return '#include "melee_charizard_trail.inc"\n#include <melee/ft/ftlib.h>\n#include <melee/ft/inlines.h>\n#include <stdio.h>\n#include <stdlib.h>\n' + embedded_kirby_jab_trace(source)

def embedded_kirby_inhale_effect_source(source):
    dash_start=source.index('    case 0x495:')
    dash_end=source.index('    case 0x496:',dash_start)
    dash=source[dash_start:dash_end]
    facing='            Effect_SetFacingDir(effect, *va_arg(vlist, f32*));'
    if dash.count(facing)!=1:raise ValueError('Kirby running fire effect boundary')
    dash=dash.replace(facing,facing+r'''
            Fighter* fighter=gobj->user_data;
            float x,z;
            if(fighter&&m3d_FighterIs3D(fighter)&&m3d_GetLane(fighter,&x,&z)) {
                HSD_JObj* fire=GET_JOBJ(effect->gobj);
                float yaw=HSD_JObjGetRotationY(fire)+atan2f(-z,x);
                HSD_JObjSetRotationY(fire,yaw);
                if(getenv("SMB_SMOKE")&&getenv("SMB_DASH_EFFECT_TRACE"))
                    fprintf(stderr,"SMB KIRBY DASH FIRE lane=%.5f,%.5f facing=%.1f yaw=%.5f\n",
                        x,z,fighter->facing_dir,yaw);
            }''',1)
    source=source[:dash_start]+dash+source[dash_end:]
    boundary='        ret_obj = efLib_CreateGenerator_AppSRT_SetFacingDir(0x138B, vlist);'
    if source.count(boundary)!=1:raise ValueError('Kirby inhale generator boundary')
    source=source.replace(boundary,boundary+r'''
        if (ret_obj && gobj && ftLib_IsFighter(gobj)) {
            HSD_Generator* generator = ret_obj;
            Fighter* fighter = gobj->user_data;
            float x,z;
            if(generator->appsrt && fighter->kind==4 && m3d_FighterIs3D(fighter) && m3d_GetLane(fighter,&x,&z)) {
                generator->appsrt->rot.y += atan2f(-z,x);
                if(getenv("SMB_SMOKE")&&getenv("SMB_INHALE_TRACE"))
                    fprintf(stderr,"SMB INHALE EFFECT lane=%.3f,%.3f facing=%.1f yaw=%.3f\n",x,z,fighter->facing_dir,generator->appsrt->rot.y);
            }
        }''',1)
    boundary='''            HSD_JObjSetTranslateZ(HSD_JObjGetChild(jobj),
                                  HSD_JObjGetTranslationZ(jobj) - 6.0f);'''
    if source.count(boundary)!=1:raise ValueError('Kirby jab local offset boundary')
    source=source.replace(boundary,'''            Fighter* fighter=gobj->user_data;
            int spatial=fighter->kind==4&&m3d_FighterIs3D(fighter);
            HSD_JObjSetTranslateZ(HSD_JObjGetChild(jobj),
                                  spatial?-6.f:HSD_JObjGetTranslationZ(jobj)-6.f);''',1)
    boundary='            effect->update = efLib_Cb_SetJObjOffsetZ;'
    if source.count(boundary)!=1:raise ValueError('Kirby jab swipe orientation boundary')
    source=source.replace(boundary, r'''            if(spatial) {
                float x,z;
                if(m3d_GetLane(fighter,&x,&z))
                    HSD_JObjSetRotationY(jobj,HSD_JObjGetRotationY(jobj)+atan2f(-z,x));
                if(getenv("SMB_SMOKE")&&getenv("SMB_JAB_TRACE"))fprintf(stderr,
                    "SMB KIRBY JAB SWIPE root=%.2f,%.2f,%.2f child_z=%.2f yaw=%.3f\n",
                    HSD_JObjGetTranslationX(jobj),HSD_JObjGetTranslationY(jobj),HSD_JObjGetTranslationZ(jobj),
                    HSD_JObjGetTranslationZ(HSD_JObjGetChild(jobj)),HSD_JObjGetRotationY(jobj));
            }
''' + boundary,1)
    return '#include <pc/world/m3d.h>\n#include <melee/ft/ftlib.h>\n#include <math.h>\n#include <stdio.h>\n#include <stdlib.h>\n'+embedded_kirby_jab_trace(source)


def embedded_thunder_jolt_source(source):
    boundary = '''        lb_8000B1CC(ip->xBBC_dynamicBoneTable->bones[6], NULL, v);
        v->z = 0.0f;'''
    contact = '        ip->pos = *pos;\n        ip->x378_itemColl = *coll;'
    spawn = '    Item_InitSpawnCommonFields(&spawn, owner, facing_dir, true);'
    if any(source.count(anchor) != 1 for anchor in (boundary, contact, spawn)):
        raise ValueError('Thunder Jolt tracking bone boundary')
    source = source.replace(boundary, r'''        /* The linked collider must follow the animated tip in world space. */
        lb_8000B1CC(ip->xBBC_dynamicBoneTable->bones[6], NULL, v);
        if (!m3d_StageIs3D()) {
            v->z = 0.0f;
        } else if (getenv("SMB_SMOKE") && getenv("SMB_PICHU_TRACE")) {
            fprintf(stderr, "SMB JOLT TIP source=%u age=%d origin=%.2f,%.2f,%.2f tip=%.2f,%.2f,%.2f\n",
                    (unsigned)ip->x1C, ip->xDD4_itemVar.pikachujoltair.xDF4,
                    ip->pos.x, ip->pos.y, ip->pos.z, v->x, v->y, v->z);
        }''', 1)
    source = source.replace(contact, '''        ip->pos = *pos;
        /* Begin the next arc just off the hit plane. Starting exactly on the
         * plane can re-hit the same wall at zero distance on every tick. */
        if (m3d_StageIs3D()) {
            Vec3 separation = {vel->x * 0.125f, vel->y * 0.125f, 0.0f};
            m3d_ItemAddVel(ip, &separation);
        }
        ip->x378_itemColl = *coll;''', 1)
    source = source.replace(spawn, spawn + '''
    /* Inherit the bolt's launch lane even if the owner has since turned. */
    if (m3d_EntityIs3D(gobj)) {
        spawn.x4_parent_gobj2 = gobj;
    }''', 1)
    return '#include <pc/world/m3d.h>\n#include <stdio.h>\n#include <stdlib.h>\n' + source


def embedded_thunder_jolt_collision_source(source):
    angle_boundary = '''            if (flag == true) {
                return true;
            }'''
    start = '    if (ip->xDD4_itemVar.pikachujoltground.xDE4 >= 0) {'
    before_turn = '            bool flag;'
    if any(source.count(anchor) != 1 for anchor in (angle_boundary, start, before_turn)):
        raise ValueError('Thunder Jolt turn limit boundary')
    source = source.replace(start, start + '\n        Vec3 tip = ip->pos;', 1)
    source = source.replace(before_turn, before_turn + r'''

            /* A ray starting on a wall can report the last contact as a new
             * hit. Keep the travelling tip so its next arc can leave. */
            if (m3d_StageIs3D()) {
                Vec3 from = ip->xDD4_itemVar.pikachujoltground.xDE8;
                Vec3 previous = ip->xDD4_itemVar.pikachujoltground.xE00;
                Vec3 normal = ip->xDD4_itemVar.pikachujoltground.xDF4;
                float distance = fabsf(ip->pos.x - from.x) + fabsf(ip->pos.y - from.y) +
                                 fabsf(ip->pos.z - from.z);
                if (distance > 12.f || (distance < 0.25f && fabsf(normal.y) < 0.25f &&
                    normal.x * previous.x + normal.y * previous.y > 0.995f)) {
                    if(distance>12.f&&getenv("SMB_SMOKE")&&getenv("SMB_PICHU_TRACE"))
                        fprintf(stderr,"SMB JOLT REJECT DISTANT CONTACT distance=%.2f\n",distance);
                    ip->pos = tip;
                    ip->xDD4_itemVar.pikachujoltground.xDF4 = previous;
                    ip->xDD4_itemVar.pikachujoltground.xDE4++;
                    return false;
                }
            }
''', 1)
    source = source.replace(angle_boundary, r'''            if (getenv("SMB_SMOKE") && getenv("SMB_PICHU_TRACE")) {
                Vec3 normal = ip->xDD4_itemVar.pikachujoltground.xDF4;
                fprintf(stderr, "SMB JOLT CONTACT stop=%d xyz=%.2f,%.2f,%.2f normal=%.3f,%.3f,%.3f\n",
                        flag, ip->pos.x, ip->pos.y, ip->pos.z, normal.x, normal.y, normal.z);
            }
''' + angle_boundary, 1)
    original='''        efSync_Spawn(0x4BD, gobj, jobj);
        ip->xDD4_itemVar.pikachujoltground.xDE0 = 1;'''
    if source.count(original)!=1:raise ValueError('Thunder Jolt attached effect boundary')
    source=source.replace(original,'''        /* The world-space bolt is already rendered from the item skeleton.
         * Its old attached flash remained at the departure/contact point. */
        if (!m3d_StageIs3D()) {
            efSync_Spawn(0x4BD, gobj, jobj);
            ip->xDD4_itemVar.pikachujoltground.xDE0 = 1;
        }''',1)
    return '#include <pc/world/m3d.h>\n#include <stdio.h>\n#include <stdlib.h>\n' + source


def embedded_world_item_source(source):
    at='static M3dItem* m3d_ItemGet(Item* ip);'
    source=source.replace(at,at+'''

static bool smb_thunder_jolt_ground(const Item* item)
{
    return item->kind==It_Kind_Pikachu_TJolt_Ground||item->kind==It_Kind_Pichu_TJolt_Ground||
        item->kind==It_Kind_Kirby_PikachuTJolt_Ground||item->kind==It_Kind_Kirby_PichuTJolt_Ground;
}''',1)
    old='''    if (began && m3d_MapIsActive(coll)) {
        m3d_MapCollToWorld(coll);
        m3d_MapEnd(coll);
    }
}'''
    at=source.index('void m3d_ItemCollEnd(')
    replacement=old[:-1]+'''    if (began && coll->x0_gobj && coll->x0_gobj->classifier == HSD_GOBJ_CLASS_ITEM) {
        unsigned contact=coll->env_flags&(Collide_WallMask|Collide_FloorMask|Collide_CeilingMask);
        smb_native_item_scenery(coll->x0_gobj->user_data,&coll->cur_pos,contact);
    }
}'''
    if source[at:].count(old)!=1:raise ValueError('World projectile contact boundary')
    source=source[:at]+source[at:].replace(old,replacement,1)
    advance='''    projectile_assist(m,v);
    ip->pos.x += v->x * m->lx - v->z * m->lz;'''
    if source.count(advance)!=1:raise ValueError('Wolf laser travel boundary')
    source=source.replace(advance,'''    projectile_assist(m,v);
    if (ip->kind==253 && !ip->xDC8_word.flags.x13) {
        /* Wolf's guest article has no scenery collision callback. Sweep its
         * real movement in the same world slice used by the other blasters. */
        Vec3 start=ip->pos;
        Vec3 end={start.x+v->x*m->lx-v->z*m->lz,start.y+v->y,
                  start.z+v->x*m->lz+v->z*m->lx};
        if(m3d_ItemRayCast(ip->entity,&start,&end,NULL,NULL,NULL,-1)){
            ip->pos=end;
            ip->x40_vel=(Vec3){0};
            ip->xD44_lifeTimer=1.f;
            return true;
        }
    }
    ip->pos.x += v->x * m->lx - v->z * m->lz;''',1)
    locate='''    if (m != NULL) {
        began = m3d_MapBegin(&hit, to, m->lx, m->lz);'''
    if source.count(locate)!=1:raise ValueError('Thunder Jolt world ray boundary')
    source=source.replace(locate,'''    if (m != NULL && line==NULL && flags==NULL && joint_only==-1) {
        Item* item=gobj->user_data;
        if(smb_thunder_jolt_ground(item)) {
            Vec3 face;
            int exact=smb_native_projectile_surface(from,to,&face);
            if(exact>=0){
                if(exact&&normal){
                    float along=face.x*m->lx+face.z*m->lz;
                    float length=hypotf(along,face.y);
                    if(length>.0001f)*normal=(Vec3){along/length,face.y/length,0};
                    else *normal=(Vec3){0,face.y,0};
                }
                return exact!=0;
            }
        }
    }
''' + locate,1)
    old='''    if (result) {
        *to = hit;
    }
    return result;'''
    if source.count(old)!=1:raise ValueError('World laser contact boundary')
    source=source.replace(old,'''    if (result) {
        *to = hit;
    }
    if (began && gobj && gobj->classifier==HSD_GOBJ_CLASS_ITEM) {
        Item* item=gobj->user_data;
        if(item->kind==It_Kind_Fox_Laser||item->kind==It_Kind_Falco_Laser||item->kind==253)
            smb_native_item_scenery(item,&hit,result?Collide_WallMask:0);
    }
    return result;''',1)
    source=source.replace('ip->x40_vel=(Vec3){speed,0,0};ip->facing_dir=1;return true;',
        'ip->x40_vel=(Vec3){speed*.45f,speed*.89302855f,0};ip->facing_dir=1;return true;',1)
    source=source.replace('Vec3 desired={world.x,m3d_GetVerticalInput(fp),world.y};',
        '''float vertical=m3d_GetVerticalInput(fp);
    if(fabsf(vertical)<.1f)vertical=cstick.y;
    Vec3 desired={world.x,vertical,world.y};''',1)
    source=source.replace('    bool held_logged;', '    bool held_logged,world_position_written;',1)
    source=source.replace('    m->query_origin=ip->pos;',
        '    m->query_origin=ip->pos;m->world_position_written=false;',1)
    source=source.replace('    ip->facing_dir=1;m->controlled=true;\n    *pitch=',
        '    ip->facing_dir=1;m->controlled=true;m->world_position_written=true;\n    *pitch=',1)
    source=source.replace('''        if (ip->pos.x!=ip->x378_itemColl.cur_pos.x ||
            ip->pos.z!=ip->x378_itemColl.cur_pos.z) {''',
        '''        /* A linked Jolt writes its animated bolt tip in world
         * coordinates, just like the PK Thunder trail. */
        if (!m->world_position_written && !(smb_thunder_jolt_ground(ip)&&ip->msid==1) &&
            (ip->pos.x!=ip->x378_itemColl.cur_pos.x ||
            ip->pos.z!=ip->x378_itemColl.cur_pos.z)) {''',1)
    return ('#include <melee/it/types.h>\nextern void smb_native_item_scenery(Item*,const Vec3*,unsigned);\n'
            'extern int smb_native_projectile_surface(const Vec3*,Vec3*,Vec3*);\n')+source


def embedded_egg_effect_source(source):
    start=source.index('    case 0x4CF:')
    end=source.index('    case 0x4EE:',start)
    section=source[start:end]
    anchor='        for (i = 0; i < 12; i++) {'
    section=section.replace(anchor,r'''        if(gfx_id==0x4CF&&gobj&&ftLib_IsFighter(gobj)&&m3d_FighterIs3D(GET_FIGHTER(gobj))){
            Fighter* fighter=GET_FIGHTER(gobj);
            Vec3 root=fighter->cur_pos;
            if(m3d_MapIsActive(fighter))m3d_MapToWorld(&root);
            if(!isfinite(translate.x+translate.y+translate.z)||
               hypotf(translate.x-root.x,translate.z-root.z)>18.f)
                translate=(Vec3){root.x,root.y+5,root.z};
        }
''' + anchor)
    section=section.replace('        break;\n    }',r'''        if(gfx_id==0x4CF&&getenv("SMB_SMOKE")&&getenv("SMB_ARTICLE_RENDER_TRACE"))
            fprintf(stderr,"SMB EGG SHARDS count=%d xyz=%.3f,%.3f,%.3f\n",i,translate.x,translate.y,translate.z);
        break;
    }''',1)
    return ('#include <pc/world/m3d.h>\n#include <melee/ft/ftlib.h>\n#include <melee/ft/inlines.h>\n'
            '#include <math.h>\n#include <stdio.h>\n#include <stdlib.h>\n')+source[:start]+section+source[end:]


def embedded_chef_source(source):
    old='''    Item_InitSpawnPositionFromParent(&spawn, parent, pos);'''
    if source.count(old)!=1:raise ValueError('Chef release position boundary')
    return '#include <pc/world/m3d.h>\n#include <melee/ft/ftlib.h>\n#include <melee/ft/inlines.h>\n#include <math.h>\n#include <stdio.h>\n#include <stdlib.h>\n'+source.replace(old,r'''    Vec3 pan=*pos;
    if (kind==It_Kind_GameWatch_Chef && ftLib_IsFighter(parent)) {
        Fighter* fighter=GET_FIGHTER(parent);
        float x,z;
        if(m3d_GetLane(fighter,&x,&z)){
            Vec3 root=fighter->cur_pos;
            if(m3d_MapIsActive(fighter))m3d_MapToWorld(&root);
            float dx=pan.x-root.x,dz=pan.z-root.z;
            float along=dx*x+dz*z;
            float reach=fmaxf(fabsf(along),9.f*fighter->x34_scale.y);
            pan.x=root.x+x*facing_dir*reach;
            pan.z=root.z+z*facing_dir*reach;
            if(getenv("SMB_SMOKE")&&getenv("SMB_ARTICLE_RENDER_TRACE"))fprintf(stderr,
                "SMB CHEF RELEASE reach=%.3f xyz=%.3f,%.3f,%.3f\n",reach,pan.x,pan.y,pan.z);
        }
    }
    Item_InitSpawnPositionFromParent(&spawn, parent, &pan);''',1)


def embedded_peach_steering_source(source):
    original='if (fp->phys_cb == ftCo_JumpAerialF1_Phys || m3d_akaneia_air_drift(fp)) {'
    if source.count(original)!=1:raise ValueError('Parasol steering boundary')
    return '#include <melee/ft/kinds/ftPeach/forward.h>\n'+source.replace(original,'''if (fp->phys_cb == ftCo_JumpAerialF1_Phys || m3d_akaneia_air_drift(fp) ||
        (fp->kind==Ft_Kind_Peach&&(fp->motion_id==ftPe_MS_SpecialHiEnd||
            fp->motion_id==ftPe_MS_SpecialAirHiEnd||fp->motion_id==ftPe_MS_ItemParasolOpen||
            fp->motion_id==ftPe_MS_ItemParasolFall))) {''',1)

def embedded_heavy_steering_source(source):
    # Enable the normal ground lane projection for walking with a container.
    # Keep attack selection, throws, native U-turns and their timing intact.
    marker="if (m3d_CanSteerGround(fp)) {"
    decl="extern int smb_native_swim_steering(Fighter*);"
    if source.count(marker)!=1 or decl not in source:
        raise ValueError("Royale heavy carry steering boundary")
    return source.replace(decl,decl+"\nextern int smb_native_heavy_steering(Fighter*);",1).replace(
        marker,"if (m3d_CanSteerGround(fp) || smb_native_heavy_steering(fp)) {",1)

def embedded_course_air_source(source):
    boundary='        if (fp->ground_or_air==GA_Air && smb_charizard_wing_jump(fp)) {'
    if source.count(boundary)!=1:raise ValueError('Course jump steering boundary')
    source=source.replace(boundary,'''        float course_drive=0;
        if (smb_embed_active() && fp->player_idx==0 && fp->ground_or_air==GA_Air &&
            ((fp->motion_id>=ftCo_MS_JumpF && fp->motion_id<=ftCo_MS_FallAerialB) ||
             fp->motion_id==ftCo_MS_PassiveWallJump ||
             fp->phys_cb==ftLk_SpecialAirHi_Phys || fp->phys_cb==ftCo_CliffJump2_Phys)) {
            /* Rotate the direction of travel through the full circle. A
             * back jump still moves backward relative to its animation. */
            float direction=fabsf(fp->self_vel.x)>.05f?copysignf(1.f,fp->self_vel.x):fp->facing_dir;
            m3d_TurnToward(m,direction*ux,direction*uz,m3d_air_turn*mag);
            course_drive=direction*mag;
        } else if (fp->ground_or_air==GA_Air && smb_charizard_wing_jump(fp)) {''',1)
    source=source.replace('        local_x = (ux * m->lx + uz * m->lz) * mag;',
                          '        local_x = course_drive ? course_drive : (ux * m->lx + uz * m->lz) * mag;',1)
    source=source.replace('fp->ground_or_air==GA_Air && fp->can_walljump &&',
                          'fp->ground_or_air==GA_Air && fp->phys_cb!=ftCo_CliffJump2_Phys &&\n'
                          '               fp->phys_cb!=ftLk_SpecialAirHi_Phys && smb_native_can_walljump(fp) &&\n'
                          '               fp->motion_id!=ftCo_MS_PassiveWallJump &&\n'
                          '               (fabsf(dx*m->lx+dz*m->lz) >= .44f || mag <= m3d_stick_deadzone) &&',1)
    return ('#include <melee/ft/types.h>\n#include <melee/ft/kinds/ftLink/ftlinkspecialhi.h>\n'
            '#include <melee/ft/kinds/ftCommon/ftCo_CliffJump.h>\n'
            'extern int smb_native_can_walljump(Fighter*);\n'+source)


def embedded_bowser_hud_source(source):
    def replace(text, boundary, updated):
        if text.count(boundary) != 1:
            raise ValueError(f'Bowser HUD boundary missing or ambiguous: {boundary}')
        return text.replace(boundary, updated, 1)

    source = replace(source, 'HudIndex* ifStatus_GetHUDInfo(void)',
        'static IfDamageState smb_bowser_panel;\nstatic int smb_bowser_max_hp;\n\nHudIndex* ifStatus_GetHUDInfo(void)')
    source = replace(source, '        if (Player_GetMoreFlagsBit2((s8) state->player_slot)) {\n            if ((clamped_damage = state->damage_percent) > 100) {',
        '        if (state == &smb_bowser_panel || Player_GetMoreFlagsBit2((s8) state->player_slot)) {\n            if ((clamped_damage = state->damage_percent) > 100) {')
    source = replace(source, '        if (Player_GetMoreFlagsBit2((s8) state->player_slot)) {\n            HSD_TObjReqAnimAll(tobj, 1.0F);',
        '        if (state == &smb_bowser_panel || Player_GetMoreFlagsBit2((s8) state->player_slot)) {\n            HSD_TObjReqAnimAll(tobj, 1.0F);')
    source = replace(source, '            if ((clamped_damage = state->damage_percent) > 100) {',
        '            if ((clamped_damage = state->damage_percent) > maximum) {')
    source = replace(source, '                clamped_damage = 100;',
        '                clamped_damage = maximum;')
    source = replace(source, '        if (state == &smb_bowser_panel || Player_GetMoreFlagsBit2((s8) state->player_slot)) {\n            if ((clamped_damage = state->damage_percent) > maximum) {',
        '        if (state == &smb_bowser_panel || Player_GetMoreFlagsBit2((s8) state->player_slot)) {\n            int maximum = state == &smb_bowser_panel ? smb_bowser_max_hp : 100;\n            if ((clamped_damage = state->damage_percent) > maximum) {')
    source = replace(source, '            factor = 1.0F - ((f32) clamped_damage / 100.0F);',
        '            factor = 1.0F - ((f32) clamped_damage / (f32) maximum);')
    source = replace(source, '    jobj = gobj->hsd_obj;\n    for (i = 0, ptr = hud->players;',
        '''    jobj = gobj->hsd_obj;
    if (gobj == smb_bowser_panel.HUD_parent_entity) {
        i = 3;
        ptr = state = &smb_bowser_panel;
        goto found_player;
    }
    for (i = 0, ptr = hud->players;''')
    source = replace(source, '    s32 var_ctr;\n    for (var_ctr = 0;',
        '    s32 var_ctr;\n    if (parent == smb_bowser_panel.HUD_parent_entity) return &smb_bowser_panel;\n    for (var_ctr = 0;')
    source = replace(source, 'static inline IfDamageState* getPlayerByNext(HSD_GObj* gobj)\n{\n    s32 i;',
        '''static inline IfDamageState* getPlayerByNext(HSD_GObj* gobj)
{
    s32 i;
    if (gobj == smb_bowser_panel.next) return &smb_bowser_panel;''')
    source = replace(source, '''        HSD_GObj_SetupProc(gobj, ifStatus_802F5B48, 0x11);
        HSD_GObj_SetupProc(gobj, ifStatus_802F4EDC, 0x11);''',
        '''        if (state != &smb_bowser_panel) {
            HSD_GObj_SetupProc(gobj, ifStatus_802F5B48, 0x11);
            HSD_GObj_SetupProc(gobj, ifStatus_802F4EDC, 0x11);
        }''')
    source = replace(source, '    ifStatus_802F5B48(state->HUD_parent_entity);',
        '    if (state != &smb_bowser_panel) ifStatus_802F5B48(state->HUD_parent_entity);')
    source = replace(source, '    ifStatus_GetPlayerCharacter(player_idx, &chara);',
        '    if (state == &smb_bowser_panel) chara = CKind_Koopa;\n    else ifStatus_GetPlayerCharacter(player_idx, &chara);')
    source = replace(source, '    HSD_TObjReqAnimAll(tobj, 0.5f + m3d_HudEmblemFrame(player_idx,gm_80168B34(chara, 0, 0)));',
        '''    int emblem = gm_80168B34(chara, 0, 0);
    HSD_TObjReqAnimAll(tobj, 0.5f + (state == &smb_bowser_panel ? emblem : m3d_HudEmblemFrame(player_idx, emblem)));''')
    source = replace(source, '    mobj->mat->diffuse.r = color.r;\n    mobj->mat->diffuse.g = color.g;\n    mobj->mat->diffuse.b = color.b;\n    return state->next;',
        '''    if (state == &smb_bowser_panel) color = (GXColor){ 110, 78, 47, 255 };
    mobj->mat->diffuse.r = color.r;
    mobj->mat->diffuse.g = color.g;
    mobj->mat->diffuse.b = color.b;
    return state->next;''')
    source = replace(source, '            memzero(ifStatus_GetHUDInfo()->players, sizeof(hud->players));',
        '''            memzero(ifStatus_GetHUDInfo()->players, sizeof(hud->players));
            memzero(&smb_bowser_panel, sizeof(smb_bowser_panel));''')
    return source + '''
/* The boss panel uses the fighter HUD assets without allocating a player slot. */
IfDamageState* smb_native_bowser_panel(int hp, int maximum)
{
    IfDamageState* state = &smb_bowser_panel;
    if (!ifStatus_GetHUDInfo()->damage_num_joint) return NULL;
    int scale_changed = maximum != smb_bowser_max_hp;
    smb_bowser_max_hp = maximum;
    if (!state->HUD_parent_entity) {
        state->player_slot = 3;
        state->damage_percent = hp;
        ifStatus_802F61FC(state, 3);
        ifStatus_802F5EC0(state, 3);
    } else if (state->damage_percent != hp || scale_changed) {
        state->old_damage = scale_changed ? !hp : state->damage_percent;
        state->damage_percent = hp;
        ifStatus_802F4EDC(state->HUD_parent_entity);
    }
    HSD_JObjAnimAll(state->HUD_parent_entity->hsd_obj);
    return state;
}
'''

def embedded_dedede_turn_source(source):
    at='    if(m3d_akaneia_roll_steering(fp)) {'
    if source.count(at)!=1:raise ValueError('Dedede jump steering boundary')
    swim_at='    } else if (mag > m3d_stick_deadzone) {\n        ux = dx / mag;'
    if source.count(swim_at)!=1:raise ValueError('Adventure swim steering boundary')
    source=source.replace(swim_at,'''    } else if (smb_native_swim_steering(fp)) {
        /* Water owns the heading throughout neutral swimming, including
         * when native drift would steer backward relative to the animation. */
        if (mag > .1f) {
            m3d_TurnToward(m,fp->facing_dir*dx/mag,fp->facing_dir*dz/mag,.22f);
            local_x=fp->facing_dir*mag;
        }
'''+swim_at,1)
    return ('extern int smb_native_dedede_air_phase(struct Fighter*);\n'+source.replace(at,r"""
    int dedede_jump=smb_embed_active()?smb_native_dedede_air_phase(fp):0;
    if(dedede_jump) {
        /* Keep the chosen heading during takeoff. Once airborne, use the
         * full world-space stick and keep the native horizontal input forward. */
        if(dedede_jump==2&&mag>m3d_stick_deadzone) {
            m3d_TurnToward(m,fp->facing_dir*dx/mag,fp->facing_dir*dz/mag,m3d_air_turn*mag);
            local_x=fp->facing_dir*mag;
        }
    } else if(m3d_akaneia_roll_steering(fp)) {""",1)).replace(
        'extern int smb_native_dedede_air_phase(struct Fighter*);\n',
        '#include <melee/ft/forward.h>\nextern int smb_native_dedede_air_phase(Fighter*);\nextern int smb_native_swim_steering(Fighter*);\n',1)


def embedded_dedede_recovery_source(source):
    at='static void move_phys(HSD_GObj* object) { move_callback(object,2); }'
    if source.count(at)!=1:raise ValueError('Dedede jump travel boundary')
    return source.replace(at,r"""extern int smb_native_dedede_air_phase(Fighter*);
extern int smb_embed_active(void);
static void move_phys(HSD_GObj* object)
{
    move_callback(object,2);
    Fighter* fp=object->user_data;
    if(smb_embed_active()&&fp->ground_or_air==GA_Air&&smb_native_dedede_air_phase(fp)==2) {
        float target=1.25f*fp->input.lstick[0].x;
        float acceleration=.14f;
        fp->self_vel.x+=fmaxf(-acceleration,fminf(acceleration,target-fp->self_vel.x));
        fp->x74_self_accel.x=0;
    }
}""",1)


def embedded_recovery_source(relative, source):
    patches = {
        'src/pc/world/m3d_recovery.c': (
            '    Vec2 world,cstick;bool throttle;',
            '    if(smb_embed_active()&&smb_native_rising_recovery_aim(fp))return true;\n',
            'extern int smb_native_rising_recovery_aim(Fighter*);',
        ),
        'src/pc/world/m3d_move.c': (
            '                      m->vanilla_rot + atan2f(m->lx, m->lz) - M3D_PI / 2);',
            '\n    if(smb_embed_active())smb_native_fire_launch_pose(fp);',
            'extern void smb_native_fire_launch_pose(Fighter*);',
        ),
        'src/pc/m3d_akaneia.c': (
            'static void move_anim(HSD_GObj* object) { move_callback(object,0); }',
            'static void move_anim(HSD_GObj* object) {\n'
            '    if(smb_embed_active())smb_native_wolf_recovery_aim(object->user_data);\n'
            '    move_callback(object,0);\n}',
            'extern void smb_native_wolf_recovery_aim(Fighter*);',
        ),
    }
    anchor, addition, declaration = patches[relative]
    if declaration in source:
        return source
    if source.count(anchor)!=1:
        raise ValueError(f'Cannot locate the recovery hook in {relative}')
    if relative.endswith('m3d_recovery.c'):
        updated=source.replace(anchor,addition+anchor)
    elif relative.endswith('m3d_move.c'):
        updated=source.replace(anchor,anchor+addition)
    else:
        updated=source.replace(anchor,addition)
    return '#include <melee/ft/forward.h>\nextern int smb_embed_active(void);\n'+declaration+'\n'+updated


def embedded_dedede_hammer_source(source):
    at='    } else if(m3d_akaneia_roll_steering(fp)) {'
    if source.count(at)!=1:raise ValueError('Dedede Jet Hammer steering boundary')
    return '#include <melee/ft/forward.h>\nextern int smb_native_dedede_hammer_steering(Fighter*);\n'+source.replace(at,r'''
    } else if(smb_embed_active()&&smb_native_dedede_hammer_steering(fp)) {
        if(mag>m3d_stick_deadzone) {
            /* Keep the native reverse walk/turn input when crossing behind
             * Dedede, while letting perpendicular inputs steer the lane. */
            float along=dx*m->lx+dz*m->lz;
            bool grounded=fp->ground_or_air==GA_Ground;
            float sign=grounded&&along*fp->facing_dir<m3d_back_cos*mag?-fp->facing_dir:fp->facing_dir;
            m3d_TurnToward(m,sign*dx/mag,sign*dz/mag,grounded?.23f:.16f);
            local_x=grounded?dx*m->lx+dz*m->lz:sign*mag;
        }
'''.lstrip('\n')+at,1)


def embedded_dedede_brake_source(source):
    boundary='    getAccelAndTarget(fp, &accel, &target_vel);'
    if source.count(boundary)!=1:raise ValueError('Dedede turnaround braking boundary')
    return 'extern int smb_embed_active(void);\n'+source.replace(boundary,boundary+'''
    if(smb_embed_active()&&fp->kind==38&&accel*fp->gr_vel<0.f)accel*=1.20f;''',1)


def embedded_dedede_idle_source(source):
    at='    if (!ftAnim_IsFramesRemaining(gobj)) {'
    if source.count(at)!=1:raise ValueError('Dedede idle timing boundary')
    return ('#include <melee/gm/gmvs.h>\n#include <melee/ft/kinds/ftCommon/forward.h>\n'
            'extern int smb_embed_active(void);\n'+source.replace(at,r"""
    if (smb_embed_active()&&fp->kind==38&&fp->motion_id==ftCo_MS_Wait&&
        !fp->item_gobj&&arg1&&fp->player_idx<19) {
        static struct {HSD_GObj* object;u32 frame,rest;} idle[19];
        __typeof__(idle[0])* clock=&idle[fp->player_idx];
        u32 frame=gm_GetFrameCount();
        if(clock->object!=gobj||frame-clock->frame>1) {
            clock->object=gobj;
            clock->rest=0;
        } else if(clock->frame!=frame&&fp->anim_id==2&&clock->rest<420) {
            clock->rest++;
        }
        clock->frame=frame;
        if (!ftAnim_IsFramesRemaining(gobj)&&(fp->anim_id!=2||clock->rest<420)) {
            if(fp->anim_id!=2)clock->rest=0;
            ftCo_8008A6D8(gobj,2);
            return;
        }
    }
    if (!ftAnim_IsFramesRemaining(gobj)) {""",1))


def embedded_charizard_air_source(source):
    boundary='static bool m3d_CanSteerAir(Fighter* fp)\n{'
    if source.count(boundary)!=1:raise ValueError('Charizard aerial jump eligibility boundary')
    source=source.replace(boundary,'''static bool smb_charizard_wing_jump(const Fighter* fp)
{
    /* Charizard's first two added motion slots are his two wing jumps. */
    return fp->kind==35 && (fp->motion_id==fp->x18 || fp->motion_id==fp->x18+1);
}

'''+boundary+'\n    if(smb_charizard_wing_jump(fp))return true;',1)
    boundary='''        if (dot > m3d_back_cos) {
            if (fp->ground_or_air == GA_Ground) {'''
    if source.count(boundary)!=1:raise ValueError('Charizard aerial steering boundary')
    return source.replace(boundary,'''        if (fp->ground_or_air==GA_Air && smb_charizard_wing_jump(fp)) {
            m3d_TurnToward(m, fp->facing_dir * ux, fp->facing_dir * uz,
                           m3d_air_turn);
        } else if (dot > m3d_back_cos) {
            if (fp->ground_or_air == GA_Ground) {''',1)


def embedded_attachment_facing_source(source):
    """Supply facing for custom directional particles queued with just a joint."""
    boundary='        efSync_Spawn(gfx_id, gobj, jobj);'
    if source.count(boundary)!=1:
        raise ValueError('Deferred attachment dispatch boundary')
    return source.replace(boundary, """        /* Dedede's attached smoke uses placement 6, which consumes a
         * float pointer after the joint even for EF_SPAWN_ATTACH. Leave
         * explicit parameters alone and default only the missing one. */
        if (gfx_id >= 6000 && gfx_id < 7000 && gobj && ftLib_IsFighter(gobj)) {
            float facing = ((Fighter*)gobj->user_data)->facing_dir;
            efSync_Spawn(gfx_id, gobj, jobj, &facing);
        } else {
            efSync_Spawn(gfx_id, gobj, jobj);
        }""")

def embedded_warp_star_source(source):
    # The stock camera blast ceiling spans a whole world in the 3D host.
    # Use one local apex for the jump and fall, including takeoffs in midair.
    marker='void ftCo_WarpStarJump_Anim(Fighter_GObj* gobj)'
    if source.count('Stage_GetBlastZoneTopOffset()')!=2 or marker not in source:
        raise RuntimeError('Warp Star motion changed')
    source=source.replace('Stage_GetBlastZoneTopOffset()', 'smb_warp_top(fp)')
    source=source.replace(marker, """extern int smb_royale_warp_arena(void);
static float smb_warp_top(Fighter* fp){
    return smb_royale_warp_arena()?fp->mv.co.warpstar.cur_pos.y+135.f:Stage_GetBlastZoneTopOffset();
}
"""+marker)
    source=source.replace('fp->mv.co.warpstar.x1C == 0','fp->mv.co.warpstar.x1C == 0 || (smb_royale_warp_arena() && (fp->cur_pos.y>=smb_warp_top(fp)-.01f || fp->mv.co.warpstar.x1C<=67))')
    source=source.replace('    fp->mv.co.warpstar.self_vel = self_vel;',"""    if(smb_royale_warp_arena()){
        /* Character root tracks differ. Give every rider the same bounded
         * takeoff, relative to the pickup rather than the world origin. */
        float t=fminf(1.f,fmaxf(0.f,(120.f-fp->mv.co.warpstar.x1C)/39.f));
        float goal=fp->mv.co.warpstar.cur_pos.y+135.f*t*t*(3.f-2.f*t);
        fp->self_vel.y=fminf(6.f,fmaxf(0.f,goal-fp->cur_pos.y));
    }
    fp->mv.co.warpstar.self_vel = self_vel;""")
    return source.replace('    fp->cur_pos.y = smb_warp_top(fp);',"""    if(smb_royale_warp_arena()){
        fp->cur_pos.y=fminf(fp->cur_pos.y,smb_warp_top(fp));
        fp->self_vel=(Vec3){0,-1,0};
    }else fp->cur_pos.y = smb_warp_top(fp);""")

def embedded_item_throw_source(source):
    helper = '''#include <pc/m3d_room.h>
#include <sysdolphin/baselib/controller.h>
#include <melee/it/types.h>
extern int smb_royale_warp_arena(void);
/* Read the world stick before the 2D throw selector can turn camera-forward
 * into vertical. Keep explicit vertical modifiers and C-stick throws. */
static int smb_forward_throw(Fighter* fp,int motion){
    if(!fp->item_gobj || !m3d_FighterIs3D(fp))return motion;
    if(!smb_royale_warp_arena() && ((Item*)fp->item_gobj->user_data)->kind!=It_Kind_Capsule)return motion;
    HSD_PadStatus* pad=&HSD_PadGameStatus[fp->pad_port];
    float x=pad->nml_stickX,y=pad->nml_stickY;
    if(y<.25f || y<fabsf(x) || (pad->button&(HSD_PAD_DPADUP|HSD_PAD_L)) ||
       pad->nml_analogL>.3f || fabsf(fp->input.cstick[0].y)>.5f ||
       fabsf(fp->input.cstick[0].x)>.5f)return motion;
    int forward;
    switch(motion){
    case ftCo_MS_LightThrowHi:case ftCo_MS_LightThrowF:forward=ftCo_MS_LightThrowF;break;
    case ftCo_MS_LightThrowHi4:case ftCo_MS_LightThrowF4:forward=ftCo_MS_LightThrowF4;break;
    case ftCo_MS_LightThrowAirHi:case ftCo_MS_LightThrowAirF:forward=ftCo_MS_LightThrowAirF;break;
    case ftCo_MS_LightThrowAirHi4:case ftCo_MS_LightThrowAirF4:forward=ftCo_MS_LightThrowAirF4;break;
    case ftCo_MS_HeavyThrowHi:case ftCo_MS_HeavyThrowF:forward=ftCo_MS_HeavyThrowF;break;
    case ftCo_MS_HeavyThrowHi4:case ftCo_MS_HeavyThrowF4:forward=ftCo_MS_HeavyThrowF4;break;
    default:return motion;
    }
    float yaw=m3d_RoomInputYaw(fp->player_idx,m3d_CameraGetYaw());
    float dx=x*cosf(yaw)-y*sinf(yaw),dz=-x*sinf(yaw)-y*cosf(yaw);
    m3d_SetLane(fp,fp->facing_dir*dx,fp->facing_dir*dz);
    return forward;
}
'''
    anchor='void ftCo_800957F4(Fighter_GObj* gobj, int msid)\n{'
    source=source.replace(anchor,helper+anchor,1)
    for signature in (anchor,'void ftCo_800958FC(HSD_GObj* gobj, FtMotionId msid)\n{'):
        at=source.index('    fp->cmd_vars[0] = 0;', source.index(signature))
        source=source[:at]+'    msid=smb_forward_throw(fp,msid);\n'+source[at:]
    return source

def embedded_container_source(source,kind):
    if kind=='itcapsule':
        anchor='    sp18.x = sp18.y = sp18.z = 0.0F;'
        assert anchor in source
        return 'extern int smb_box_enabled(void);\nextern void smb_box_open(void*);\n'+source.replace(anchor,'''    if(smb_box_enabled()){
        if(!it->xDD4_itemVar.capsule.x0)smb_box_open(gobj);
        it->xDD4_itemVar.capsule.x0=true;
        return;
    }
'''+anchor,1)
    """Use Royale's loot pool in the existing open animation callbacks."""
    roll,release={'itbox':('it_80286340','it_80286248'),
                  'itkusudama':('it_8028A114','it_80289BE8')}[kind]
    for func,body in ((roll,'if(smb_box_enabled())return true;'),
                      (release,'if(smb_box_enabled()){smb_box_open(gobj);return;}')):
        at=source.index('\n{',source.index(' '+func+'(Item_GObj* gobj,'))+2
        source=source[:at]+'\n    '+body+source[at:]
    return 'extern int smb_box_enabled(void);\nextern void smb_box_open(void*);\n'+source

def embedded_particle_source(source):
    """Retire an expired effect with no command stream through normal cleanup."""
    cursor = '        pc = pp->cmdList + pp->cmdPtr;'
    if source.count(cursor) != 1:
        raise ValueError('particle cursor boundary')
    return source.replace(cursor, '        if (!pp->cmdList) goto delete_particle;\n' + cursor)


def embedded_hand_audio_source(source):
    """Time the arena laughs from the game clock, retaining the bank's mix."""
    marker='v->cmd_stream = DP(DiscU32, AXDriver_804D77BC[sample_idx].v);'
    priority='v->pri = v->cmd_stream->v;'
    if source.count(marker)!=1 or source.count(priority)!=1:
        raise ValueError('Unexpected arena voice command boundary')
    # The US bank goes directly from wait to sample. The other bank
    # includes a matching marker. Keep unknown command sequences intact.
    source=source.replace(marker,marker+"""
    if ((sound_id == 320001 || sound_id == 320002) &&
        track == SMB_HAND_VOICE_TRACK + (sound_id - 320001)) {
        unsigned delay = sound_id == 320001 ? 300u : 400u;
        if (v->cmd_stream[0].v == delay) {
            unsigned skip = v->cmd_stream[1].v == (0xfd000000u | delay) ? 2 : 1;
            if ((v->cmd_stream[skip].v >> 24) == 1)
                v->cmd_stream += skip;
        }
    }""")
    return '#include "bridge_protocol.h"\n'+source.replace(priority,priority+"""
            if (v->track == SMB_HAND_VOICE_TRACK || v->track == SMB_HAND_VOICE_TRACK+1)
                v->pri = 22;""")

def embedded_particle_owner_source(source):
    """Keep Tails' spin-dash particle context in the guest address space."""
    if 'SMB TAILS PARTICLE' in source:
        return source
    # SpecialLw_SpawnParticle stores a guest fighter-relative context at
    # generator + 0x58. It is not a native HSD_PSUserFunc pointer. The
    # particle's own guest view retains this word until it is retired.
    field='else m3d_guest_field(handles[i].handle+0x4c,4);'
    check='if(offset!=0x4c || size!=4)m3d_vm_fail("Unbound original generator field");'
    if source.count(field)!=1 or source.count(check)!=1:
        raise ValueError('Guest particle context boundary')
    source=source.replace(field,'''else {
        m3d_guest_field(handles[i].handle+0x4c,4);
        if(object&&object->classifier==HSD_GOBJ_CLASS_FIGHTER&&((Fighter*)object->user_data)->kind==39)
            m3d_guest_field(handles[i].handle+0x58,4);
    }''')
    return source.replace(check,r'''if(offset==0x58&&size==4){
            if(writing&&getenv("SMB_SMOKE"))fprintf(stderr,"SMB TAILS PARTICLE context stored\n");
            return 1;
        }
        '''+check)

def embedded_charizard_custom_smoke_source(source):
    boundary = 'return efLib_CreateGenerator_Translate_FacingDir(final_id,&pos,facing);'
    marker = 'SMB CHARIZARD AUTHORED SMOKE'
    if marker in source:return source
    if source.count(boundary) != 1:
        raise ValueError('Charizard particle facing boundary')
    return '#include "melee_charizard_trail.inc"\n#include <stdlib.h>\n' + source.replace(boundary, r'''{
            float yaw;
            bool trail=final_id==24013&&smb_charizard_trail(object,&pos,&yaw);
            if(trail){
                Fighter* fighter=object->user_data;
                facing=fighter->facing_dir;
            }
            generator=efLib_CreateGenerator_Translate_FacingDir(final_id,&pos,facing);
            if(trail&&generator&&generator->appsrt){
                generator->appsrt->rot.y+=yaw;
                if(getenv("SMB_SMOKE")&&getenv("SMB_ARTICLE_RENDER_TRACE"))
                    fprintf(stderr,"SMB CHARIZARD AUTHORED SMOKE xyz=%.4f,%.4f,%.4f yaw=%.4f\n",
                        pos.x,pos.y,pos.z,generator->appsrt->rot.y);
            }
            return generator;
        }''',1)

def embedded_vanish_geometry_source(source):
    """Keep vanish-only surfaces in the map, filtering per fighter scope."""
    if 'static int smb_vanish_current;' in source:return source
    source='static int smb_vanish_current;\n'+source
    source=source.replace('DlTriangle* t=&tris[index];if(t->flags&3)return;',
        'DlTriangle* t=&tris[index];if((t->flags&3)||(smb_vanish_current&&(t->flags&16)))return;')
    source=source.replace('float key[5]','float key[6]')
    source=source.replace('float key[6]={pos->x,pos->z,lx,lz,x0};','float key[6]={pos->x,pos->z,lx,lz,x0,(float)smb_vanish_current};')
    source=source.replace('for(int i=0;i<5;i++){unsigned bits;', 'for(int i=0;i<6;i++){unsigned bits;')
    return source

def embedded_stair_coverage_source(source):
    """Host floors retain their exact coverage beneath overlapping ramp faces."""
    if 'SMB_STAIR_FLOOR_COVERAGE' in source:return source
    at='        DlTriangle* t=&tris[i];if(!selected[i]&&(t->flags&3||t->n.y<=.05f))continue;'
    after="        /* SMB_STAIR_FLOOR_COVERAGE: a stair corner can share a floor vertex\n         * with the corridor on the far side of a wall. Moving that floor\n         * vertex shrinks its polygon and opens a real hole. Bevel the riser\n         * only; the unchanged lower floor also supports the ramp's seam. */\n        DlTriangle* t=&tris[i];if(host_world?!selected[i]:(!selected[i]&&(t->flags&3||t->n.y<=.05f)))continue;"
    if source.count(at)!=1:raise ValueError('Native stair floor coverage boundary')
    return source.replace(at,after,1)

def embedded_cloth_frame_source(source):
    cape_boundary='bool m3d_DynamicsActive(void) {return dynamics_owner!=NULL;}'
    if 'smb_dynamics_swordfighter_cape' not in source:
        if source.count(cape_boundary)!=1:raise ValueError('Swordfighter cloth scope boundary')
        source=source.replace(cape_boundary,cape_boundary+'''
bool smb_dynamics_swordfighter_cape(void)
{
    return dynamics_owner && (dynamics_owner->kind == Ft_Kind_Mars ||
        dynamics_owner->kind == Ft_Kind_Emblem || dynamics_owner->kind == Ft_Kind_Ganon ||
        dynamics_owner->kind == Ft_Kind_Peach || dynamics_owner->kind == Ft_Kind_Zelda ||
        dynamics_owner->kind == Ft_Kind_Donkey || dynamics_owner->kind == Ft_Kind_Link ||
        dynamics_owner->kind == Ft_Kind_CLink);
}''',1)
    else:
        source=source.replace('dynamics_owner->kind == Ft_Kind_Emblem);',
            '''dynamics_owner->kind == Ft_Kind_Emblem || dynamics_owner->kind == Ft_Kind_Ganon ||
        dynamics_owner->kind == Ft_Kind_Peach || dynamics_owner->kind == Ft_Kind_Zelda ||
        dynamics_owner->kind == Ft_Kind_Donkey || dynamics_owner->kind == Ft_Kind_Link ||
        dynamics_owner->kind == Ft_Kind_CLink);''',1)
    if 'SMB_CLOTH_FRAME' in source:
        if 'SMB_CLOTH_YAW_AXIS' in source:return source
        before='        float x=root->mtx[0][0],z=root->mtx[2][0],length=hypotf(x,z);'
        after='''        /* SMB_CLOTH_YAW_AXIS: a somersault rolls the projected X axis
         * through zero and reverses it. That is not a 180-degree heading
         * change. Use the authored yaw (or its quaternion twist) instead. */
        float x=lx,z=lz;
        if(!(root->flags&JOBJ_USE_QUATERNION)){
            float yaw=root->rotate.y;if(isfinite(yaw)){x=cosf(yaw);z=-sinf(yaw);}
        }else{
            float y=root->rotate.y,w=root->rotate.w,n=y*y+w*w;
            if(isfinite(n)&&n>1e-8f){x=(w*w-y*y)/n;z=-2*w*y/n;}
            else if(m->dyn_ready){x=m->dyn_lx;z=m->dyn_lz;}
        }
        float length=hypotf(x,z);'''
        if source.count(before)!=1:raise ValueError('Cloth yaw-only frame boundary')
        return source.replace(before,after)
    before='    float dyn_lx,dyn_lz;'
    if source.count(before)!=1:raise ValueError('Native cloth state boundary')
    source=source.replace(before,before+'\n    Vec3 dyn_position;')
    before='    float lx=m->lx*fp->facing_dir,lz=m->lz*fp->facing_dir;'
    after=r'''    float lx=m->lx*fp->facing_dir,lz=m->lz*fp->facing_dir;
    /* SMB_CLOTH_FRAME: the native turn animation can rotate the root over
     * several ticks after facing_dir already changed. Cloth must follow the
     * displayed skeleton, not that instantaneous logical facing change. */
    HSD_JObj* root=fp->parts[0].joint;
    if(root&&!getenv("SMB_CLOTH_LEGACY")) {
        HSD_JObjSetupMatrix(root);
        float x=root->mtx[0][0],z=root->mtx[2][0],length=hypotf(x,z);
        if(isfinite(length)&&length>.001f){lx=x/length;lz=z/length;}
        float dx=fp->cur_pos.x-m->dyn_position.x,dy=fp->cur_pos.y-m->dyn_position.y,dz=fp->cur_pos.z-m->dyn_position.z;
        if(!isfinite(dx+dy+dz)||dx*dx+dy*dy+dz*dz>1600)m->dyn_ready=false;
    }
    m->dyn_position=fp->cur_pos;
    if(getenv("SMB_CLOTH_TRACE")&&fp->dynamics_num) {
        static unsigned trace;if(++trace%10==0)fprintf(stderr,"SMB CLOTH FRAME kind=%d motion=%d root=%.4f,%.4f logical=%.4f,%.4f ready=%d\n",fp->kind,fp->motion_id,lx,lz,m->lx*fp->facing_dir,m->lz*fp->facing_dir,m->dyn_ready);
    }'''
    if source.count(before)!=1:raise ValueError('Native cloth heading boundary')
    return embedded_cloth_frame_source(source.replace(before,after))

def embedded_damped_outerwear_source(source):
    if 'smb_dynamics_damped_outerwear' in source or 'Dr. Mario coat anchor' in source:
        return source
    anchor='Vec3 pivot=fp->kind==Ft_Kind_Ganon?previous_position:fp->cur_pos;'
    if anchor in source:
        source=source.replace(anchor,'''/* Dr. Mario coat anchor follows the same loose-cloth turn. */
                Vec3 pivot=(fp->kind==Ft_Kind_Ganon||fp->kind==Ft_Kind_DrMario)
                    ?previous_position:fp->cur_pos;''',1)
        source=source.replace('return dynamics_owner && dynamics_owner->kind == Ft_Kind_Ganon;',
            '''return dynamics_owner && (dynamics_owner->kind == Ft_Kind_Ganon ||
        dynamics_owner->kind == Ft_Kind_DrMario);''',1)
        source=source.replace('dynamics_owner->kind == Ft_Kind_CLink);',
            'dynamics_owner->kind == Ft_Kind_CLink || dynamics_owner->kind == Ft_Kind_DrMario);',1)
    return source.replace('smb_dynamics_ganondorf_cape','smb_dynamics_damped_outerwear').replace(
        'ganondorf_cape ?', 'damped_outerwear ?').replace(
        'bool ganondorf_cape =','bool damped_outerwear =').replace(
        'if (ganondorf_cape)', 'if (damped_outerwear)')

def embedded_live_fighter_lane(source):
    if 'smb_loose_outerwear' not in source:
        source=source.replace('static Fighter* dynamics_owner;', '''static int smb_loose_outerwear(const Fighter* fp){
    /* Match the costume's animated root on turns and damp the same chain
     * in the solver. The Akaneia slot at +5 is King Dedede. */
    switch(fp->kind){
        case Ft_Kind_Ganon:case Ft_Kind_Mars:case Ft_Kind_Emblem:
        case Ft_Kind_Peach:case Ft_Kind_Zelda:case Ft_Kind_Seak:
        case Ft_Kind_DrMario:case Ft_Kind_Akaneia0+5:return 1;
        default:return 0;
    }
}
static Fighter* dynamics_owner;''',1)
        source=source.replace('(fp->kind==Ft_Kind_Ganon||fp->kind==Ft_Kind_DrMario)','smb_loose_outerwear(fp)')
        source=source.replace('''(dynamics_owner->kind == Ft_Kind_Ganon ||
        dynamics_owner->kind == Ft_Kind_DrMario)''','smb_loose_outerwear(dynamics_owner)')
        source=source.replace('return dynamics_owner && (dynamics_owner->kind == Ft_Kind_Mars','return dynamics_owner && (smb_loose_outerwear(dynamics_owner) || dynamics_owner->kind == Ft_Kind_Mars')
    if 'smb_royale_attack_input' not in source:
        source=source.replace('    m->stick_hist[1] = m->stick_hist[0];','''    extern int smb_royale_attack_input(Fighter*,int,int,float*,float*);
    if((pad->trigger&HSD_PAD_A)&&!(pad->trigger&HSD_PAD_B)&&
       smb_royale_attack_input(fp,mag>.93f&&m->stick_hist[0]<.22f,up||down,&local_x,&local_y)){
        fp->input.lstick[1].y=local_y;
    }
    m->stick_hist[1] = m->stick_hist[0];''',1)
    boundary='    m = &m3d_ft[fp->player_idx][fp->is_sub_fighter ? 1 : 0];'
    assert source.count(boundary)==1
    return source.replace(boundary,'''    /* A cached victory model shares the player's slot number. Dormant
     * models may still be enumerated by native effects and must never take
     * ownership of the live fighter's lane, drift or cloth history. */
    if (smb_embed_active() && fp->is_sleeping &&
        Player_GetEntityAtIndex(fp->player_idx, fp->is_sub_fighter) != fp->gobj)
        return NULL;
'''+boundary,1)

def embedded_royale_navigation(source):
    source=source.replace('''    dx=pos->x-origin.x-fp->facing_dir*offset->x*lx;
    dz=pos->z-origin.z-fp->facing_dir*offset->x*lz;''','''    /* Allow a glancing hand overlap while retaining the height test. */
    radius+=fminf(2.6f,radius*.18f);
    yr+=.65f;
    dx=pos->x-origin.x-fp->facing_dir*offset->x*.89f*lx;
    dz=pos->z-origin.z-fp->facing_dir*offset->x*.89f*lz;''',1)
    # Apply steering after the native CPU's temporary 2D view has been restored.
    anchor='    m3d_MapEnd(&view);\n    view.fp = NULL;'
    assert source.count(anchor)==1
    return source.replace(anchor,
        '    m3d_MapEnd(&view);\n    view.fp = NULL;\n'
        '    extern void smb_royale_drive(Fighter*);\n'
        '    if(smb_embed_active())smb_royale_drive(fp);',1)

def embedded_cpu_live_fighters(source):
    boundary='''        float dx, dy, dz, dist;
        if (view.nf == M3D_CPU_FIGHTERS) return false;'''
    assert source.count(boundary)==1
    return source.replace(boundary,'''        float dx, dy, dz, dist;
        if (smb_embed_active() && other->is_sleeping) continue;
        if (view.nf == M3D_CPU_FIGHTERS) return false;''',1)

def embedded_ganondorf_cape_frame(source):
    if 'smb_dynamics_damped_outerwear' in source:
        return source
    if 'smb_dynamics_ganondorf_cape' in source:
        return source
    at='    m->dyn_position=fp->cur_pos;'
    assert source.count(at)==1
    source=source.replace(at,'''    Vec3 previous_position=m->dyn_position;
    m->dyn_position=fp->cur_pos;''')
    at='                float x=p->x-fp->cur_pos.x,z=p->z-fp->cur_pos.z,ax=a->x,az=a->z;\n                p->x=fp->cur_pos.x+c*x-s*z;p->z=fp->cur_pos.z+s*x+c*z;'
    assert source.count(at)==1
    source=source.replace(at,'''                /* Ganondorf's wide cape turns around its previous anchor.
                 * Translational lag remains separate from changing direction. */
                Vec3 pivot=fp->kind==Ft_Kind_Ganon?previous_position:fp->cur_pos;
                float x=p->x-pivot.x,z=p->z-pivot.z,ax=a->x,az=a->z;
                p->x=pivot.x+c*x-s*z;p->z=pivot.z+s*x+c*z;''')
    at='bool m3d_DynamicsActive(void) {return dynamics_owner!=NULL;}'
    assert source.count(at)==1
    return source.replace(at,at+'''
bool smb_dynamics_ganondorf_cape(void)
{
    return dynamics_owner && dynamics_owner->kind == Ft_Kind_Ganon;
}''')


def embedded_ganondorf_cape_solver(source):
    if 'smb_dynamics_damped_outerwear' in source:
        return source
    if 'smb_dynamics_ganondorf_cape' in source:
        return source
    at='        lbVector_Normalize(&link_dir);\n\n        /* Save link direction */'
    assert source.count(at)==1
    source=source.replace(at,'''        lbVector_Normalize(&link_dir);

        bool ganondorf_cape = smb_dynamics_ganondorf_cape();
        if (ganondorf_cape) {
            /* Follow the animated cloth anchor promptly through large
             * windups while retaining lag, gravity and floor contact. */
            f32 lag = loop_index == 0 ? .54f : .68f;
            link_dir.x = current_dir.x + lag * (link_dir.x - current_dir.x);
            link_dir.y = current_dir.y + lag * (link_dir.y - current_dir.y);
            link_dir.z = current_dir.z + lag * (link_dir.z - current_dir.z);
            lbVector_Normalize(&link_dir);
        }

        /* Save link direction */''')
    at='                f32 angle = lbVector_Angle(&natural_dir, &link_dir);\n                const f32 cape_limit = loop_index == 0 ? .33f : .27f;'
    assert source.count(at)==1
    source=source.replace(at,'''                Vec3 rest = ganondorf_cape ? current_dir : natural_dir;
                f32 angle = lbVector_Angle(&rest, &link_dir);
                const f32 cape_limit = loop_index == 0 ? .33f : .27f;''')
    at='                    PSVECCrossProduct(&natural_dir, &link_dir, &deviation_axis);\n                    link_dir = natural_dir;'
    assert source.count(at)==1
    source=source.replace(at,'''                    PSVECCrossProduct(&rest, &link_dir, &deviation_axis);
                    link_dir = rest;''')
    at='                if (smb_dynamics_swordfighter_cape() && ang_vel2 > .045f) ang_vel2 = .045f;'
    assert source.count(at)==1
    source=source.replace(at,'''                const f32 cloth_speed = ganondorf_cape ? .026f : .045f;
                if (smb_dynamics_swordfighter_cape() && ang_vel2 > cloth_speed) ang_vel2 = cloth_speed;''')
    return 'extern _Bool smb_dynamics_ganondorf_cape(void);\n'+source


def embedded_pause_overlay_source(source):
    if 'smb_native_pause_overlay' in source:
        return source
    source = '''#include <string.h>
#include <sysdolphin/baselib/cobj.h>
#include <sysdolphin/baselib/lobj.h>
#include <sysdolphin/baselib/dobj.h>
#include <sysdolphin/baselib/pobj.h>
#include <sysdolphin/baselib/tobj.h>
#include <melee/lb/lb_00B0.h>
static HSD_CObj* smb_pause_camera;
static HSD_LObj* smb_pause_light;
''' + source
    at = '        lbArchive_80016DBC("GmPause", &scene, "ScGamPause_scene_data", 0);'
    assert source.count(at) == 1
    source = source.replace(at, at + '''
    smb_pause_camera = HSD_CObjLoadDesc(DP(HSD_CObjDesc, GM_SCENE_CAMERA(scene)[0].desc));
    smb_pause_light = lb_80011AC4(GM_SCENE_LIGHTS(scene));''')
    return source + r'''
/* Use the scene shipped with the local pause assets. */
int smb_native_pause_camera_begin(void)
{
    if (!smb_pause_camera || !HSD_CObjSetCurrent(smb_pause_camera)) return 0;
    if (smb_pause_light) {
        HSD_LObj_803668EC(smb_pause_light);
        HSD_LObjSetupInit(smb_pause_camera);
    }
    return 1;
}

static void smb_native_pause_two_sided(HSD_JObj* joint)
{
    for (; joint; joint=joint->next) {
        for (HSD_DObj* draw=joint->u.dobj; draw; draw=draw->next) {
            if (!(joint->flags & JOBJ_HIDDEN)) draw->flags &= ~DOBJ_HIDDEN;
            for (HSD_PObj* mesh=draw->pobj; mesh; mesh=mesh->next)
                mesh->flags &= ~(POBJ_CULLFRONT | POBJ_CULLBACK);
        }
        smb_native_pause_two_sided(joint->child);
    }
}

static int smb_pause_texel_index(int index, int last)
{
    return index < 0 ? 0 : index > last ? last : index;
}

static void smb_native_pause_menu_guide(void)
{
    static HSD_ImageDesc guide;
    static u16 pixels[160 * 72] __attribute__((aligned(32)));
    /* Match the native label's heavy strokes and ten-pixel cap height. */
    static const char menu[][67] = {
        "000003ccccc400000bccccccccccccccccc000005ccc50000bcc00002cccc20000",
        "0000004ccc5000000bccccccccccccccccc0000007cc50000bcc00002cccc20000",
        "00000006c70000000bccccccccccccccccc00000009c50000bcc00002cccc20000",
        "00000000500000000bccccccccccccccccc00000001a50000bcc00002cccc20000",
        "00000000000000000bccccccccccccccccc00000000240000bcc00002cccc20000",
        "00002600000520000bccccccccccccccccc00003300000000bcc00002cccc20000",
        "00002c40003c20000bccccccccccccccccc00004b20000000bcc00002cccc20000",
        "00002cc302bc20000bccccccccccccccccc00004ca1000000bcc000019cca10000",
        "00002cccbccc20000bccccccccccccccccc00004cc9000000bcc50000000000004",
        "00002ccccccc20000bccccccccccccccccc00004ccc800000bccc720000000027c",
    };
    HSD_JObj* z = lbl_80479B10.z;
    HSD_TObj* texture = z->u.dobj->mobj->tobj;
    if (texture->imagedesc != &guide) {
        HSD_ImageDesc* source = texture->imagedesc;
        if (!source || source->width != 80 || source->height != 36 ||
            source->format != GX_TF_IA4) return;
        /* Change only the lettering. The original material supplies the
         * GameCube Z-button color and the texture supplies its highlights. */
        const u8* original = DP(HSD_ImageData, source->image_ptr);
        u8 lettering[10][80];
        memset(lettering, 12, sizeof lettering);
        for (unsigned y = 0; y < 10; y++) {
            for (unsigned x = 8; x < 74; x++) {
                if (x >= 27 && x < 39) {
                    /* Use the E from the original RETRY lettering. */
                    unsigned source_x = x - 27 + 20;
                    unsigned source_y = y + 25;
                    unsigned source_pixel = 32 * ((source_y / 4) * 10 + source_x / 8) +
                                            (source_y % 4) * 8 + source_x % 8;
                    lettering[y][x] = original[source_pixel] & 0xf;
                } else {
                    char shade = menu[y][x - 8];
                    lettering[y][x] = shade <= '9' ? shade - '0' : shade - 'a' + 10;
                }
            }
        }
        /* Sample at double resolution with 8-bit edge coverage. The 1.5 texel
         * centering shift no longer requires a blur at the original resolution. */
        for (int y = 0; y < 72; y++) {
            int y0 = (y + 1) / 2 - 1, wy = (y & 1) ? 1 : 3;
            for (int x = 0; x < 160; x++) {
                int x0 = (x + 1) / 2 - 1, wx = (x & 1) ? 1 : 3;
                unsigned light = 0, alpha = 0, text_light = 0;
                for (int j = 0; j < 2; j++) {
                    int sy = smb_pause_texel_index(y0 + j, 35);
                    for (int i = 0; i < 2; i++) {
                        int sx = smb_pause_texel_index(x0 + i, 79);
                        unsigned texel = original[32 * ((sy / 4) * 10 + sx / 8) +
                                                  (sy % 4) * 8 + sx % 8];
                        unsigned weight = (j ? wy : 4 - wy) * (i ? wx : 4 - wx);
                        light += weight * (texel & 0xf);
                        alpha += weight * (texel >> 4);
                        if (y >= 50 && y < 70 && x >= 6 && x < 154) {
                            int glyph_y = smb_pause_texel_index(y0 + j - 25, 9);
                            /* At the shifted position the horizontal weights swap. */
                            int glyph_x = smb_pause_texel_index(x / 2 + 1 + i, 79);
                            text_light += (j ? wy : 4 - wy) * (i ? 4 - wx : wx) *
                                          lettering[glyph_y][glyph_x];
                        }
                    }
                }
                if (y >= 50 && y < 70 && x >= 6 && x < 154) light = text_light;
                unsigned pixel = 16 * ((y / 4) * 40 + x / 4) + (y % 4) * 4 + x % 4;
                pixels[pixel] = (((light * 17 + 8) / 16) << 8) | ((alpha * 17 + 8) / 16);
            }
        }
        guide = *source;
        guide.width = 160;
        guide.height = 72;
        guide.format = GX_TF_IA8;
        DP_SET(guide.image_ptr, pixels);
        HSD_TObjRemoveAnim(texture);
        texture->imagedesc = &guide;
    }
    HSD_JObjClearFlagsAll(z, JOBJ_HIDDEN);
}

/* Render the pause panel without entering the donor match pause state. */
HSD_GObj* smb_native_pause_overlay(int show)
{
    static int shown;
    if (lbl_804D6704 && show != shown) {
        if (show) {
            gm_801A0FEC(0, 0x80);
            big_pause_hints(0);
            HSD_JObjClearFlagsAll(lbl_80479B10.lras, JOBJ_HIDDEN);
            HSD_JObjClearFlagsAll(lbl_80479B10.analog_stick, JOBJ_HIDDEN);
            HSD_JObjClearFlagsAll(lbl_80479B10.analog_stick_outline, JOBJ_HIDDEN);
            smb_native_pause_menu_guide();
            smb_native_pause_two_sided(lbl_80479B10.background);
            lbl_80479B10.slot = 99;
        } else {
            gm_801A10FC(0);
        }
        shown = show;
    }
    return show ? lbl_804D6704 : NULL;
}

void smb_native_pause_labels(int custom){
    if(!lbl_804D6704)return;
    if(custom){
        HSD_JObjSetFlagsAll(lbl_80479B10.lras,JOBJ_HIDDEN);
        HSD_JObjSetFlagsAll(lbl_80479B10.z,JOBJ_HIDDEN);
    }else{
        HSD_JObjClearFlagsAll(lbl_80479B10.lras,JOBJ_HIDDEN);
        HSD_JObjClearFlagsAll(lbl_80479B10.z,JOBJ_HIDDEN);
    }
}

void smb_native_pause_stick(float x, float y)
{
    if (lbl_804D6704) {
        HSD_JObjSetRotationX(lbl_80479B10.analog_stick, -MTXDegToRad(10.f * y));
        HSD_JObjSetRotationY(lbl_80479B10.analog_stick, MTXDegToRad(10.f * x));
    }
}

'''


def embedded_mirror_particles(source):
    source = source.replace('pp->appsrt->frameNum != psFrameNum',
                            'smb_native_effect_depth || smb_native_mirror_scene || pp->appsrt->frameNum != psFrameNum')
    source = source.replace('GXSetCullMode(GX_CULL_BACK);',
                            'GXSetCullMode(GX_CULL_NONE);')
    source = source.replace('                    psSetupTev(pp);',
        '                    if (smb_native_effect_depth)\n'
        '                        GXSetAlphaCompare(GX_GREATER, smb_native_mirror_scene ? 12 : 2, GX_AOP_AND, GX_ALWAYS, 0);\n\n'
        '                    psSetupTev(pp);')
    return 'extern int smb_native_mirror_rendering, smb_native_mirror_scene;\n'+source


def embedded_mirror_shield_state(source):
    source = source.replace("void HSD_StateSetCullMode(int mode)\n{",
        "void HSD_StateSetCullMode(int mode)\n{\n    if(smb_native_mirror_shield)mode=GX_CULL_NONE;")
    source = source.replace("void HSD_StateSetZCompLoc(int arg0)\n{",
        "void HSD_StateSetZCompLoc(int arg0)\n{\n    if(smb_native_mirror_shield)arg0=GX_FALSE;")
    source = source.replace(
        "void HSD_StateSetAlphaCompare(int arg0, u8 arg1, int arg2, int arg3, u8 arg4)\n{",
        "void HSD_StateSetAlphaCompare(int arg0, u8 arg1, int arg2, int arg3, u8 arg4)\n{\n"
        "    if(smb_native_mirror_shield&&smb_native_effect_depth){\n"
        "        arg0=GX_GREATER;arg1=12;arg2=GX_AOP_AND;arg3=GX_ALWAYS;arg4=0;\n"
        "    }")
    return 'extern int smb_native_mirror_shield;\n'+source


def embedded_wall_jump_drift_source(source):
    return 'extern int smb_embed_active(void);\n'+source.replace(
        '        ftCommon_CalcSelfAccel_AccelToVelClamped(fp, 0.0F, 0.0F,',
        '        if (smb_embed_active() && fp->motion_id == ftCo_MS_PassiveWallJump &&\n'
        '            fp->cur_anim_frame > 4 && fabsf(fp->input.lstick[0].x) > .18f) {\n'
        '            ftCommon_CalcSelfAccel_Drift(fp);\n'
        '            return;\n'
        '        }\n'
        '        ftCommon_CalcSelfAccel_AccelToVelClamped(fp, 0.0F, 0.0F,', 1)

def embedded_ganondorf_tint_source(source):
    if 'smb_full_model_light' in source:
        return source
    at='        if (!(rendermode & RENDER_XLU) && !fp->x2223_b2) {'
    assert source.count(at)==1
    source=source.replace(at,'''        /* Warlock Punch uses the light color during its windup. A
         * per-vertex light mask leaves parts of the armor uncolored. */
        GXColor light = overlay->x50_light_color;
        bool smb_full_model_light = smb_native_rendering && fp->kind == Ft_Kind_Ganon &&
            (fp->motion_id == ftCa_MS_SpecialN || fp->motion_id == ftCa_MS_SpecialAirN) &&
            !fp->is_metal && fp->x61D == 255 && light.b > light.r && light.b > light.g;
        if ((smb_full_model_light || !(rendermode & RENDER_XLU)) && !fp->x2223_b2) {''')
    at='            sp_tevdesc.u.tevconf.clr_c = GX_CC_RASA;'
    assert source.count(at)==1
    return '#include <melee/ft/kinds/ftCaptain/forward.h>\n'+source.replace(at,
        '            sp_tevdesc.u.tevconf.clr_c = smb_full_model_light ? GX_CC_HALF : GX_CC_RASA;')


def embedded_doctor_glow_source(source):
    # Reuse the existing texture-to-tint blend without enabling the special
    # overlay pass, which changes depth writes. The RGB blend keeps material alpha.
    boundary = '        if (chk1 != 0) {'
    assert source.count(boundary) == 1
    source = source.replace('HSD_MObjInfo ftMObj',
                            'extern GXColor smb_native_dr_mario_pill_glow;\n\nHSD_MObjInfo ftMObj', 1)
    return source.replace(boundary, '''        if (smb_native_rendering && fp->kind == Ft_Kind_DrMario &&
            !fp->x2226_b4 && !fp->x2223_b2 && fp->x61D == 255 &&
            (smb_native_dr_mario_pill_glow.a || !chk1))
        {
            sp168 = smb_native_dr_mario_pill_glow;
            chk1 = 1;
        }
''' + boundary, 1)


def embedded_cape_solver_source(source):
    if 'smb_dynamics_swordfighter_cape' in source:
        return embedded_damped_outerwear_source(embedded_ganondorf_cape_solver(source))
    boundary = '            /* Compute angular difference and rotation axis */'
    if source.count(boundary) != 1:
        raise ValueError('Swordfighter cloth solver boundary')
    source = source.replace(boundary, '''            /* Limit accumulated swing around the authored rest direction.
             * A turn in the host world can otherwise pitch flexible hair,
             * hats and clothing sharply upward for several frames. */
            if (smb_dynamics_swordfighter_cape()) {
                f32 flex = cur->desc.lb_unk0.unk_68;
                f32 angle = lbVector_Angle(&natural_dir, &link_dir);
                const f32 cape_limit = loop_index == 0 ? .33f : .27f;
                if (flex > cape_limit) flex = cape_limit;
                if (angle > flex) {
                    PSVECCrossProduct(&natural_dir, &link_dir, &deviation_axis);
                    link_dir = natural_dir;
                    if (!approximatelyZeroVec3(deviation_axis)) {
                        lbVector_Normalize(&deviation_axis);
                        lbVector_RotateAboutUnitAxis(&link_dir, &deviation_axis, flex);
                    }
                }
            }

''' + boundary, 1)
    boundary = '                f32 ang_vel2 = cur->desc.lb_unk0.unk_44;'
    if source.count(boundary) != 1:
        raise ValueError('Swordfighter cloth damping boundary')
    source = source.replace(boundary, boundary + '''
                if (smb_dynamics_swordfighter_cape() && ang_vel2 > .045f) ang_vel2 = .045f;''', 1)
    return embedded_damped_outerwear_source(
        embedded_ganondorf_cape_solver('extern _Bool smb_dynamics_swordfighter_cape(void);\n' + source))

def embedded_tails_flight_source(source):
    """Tails' authored flight loop accepts the engine's normal 3D air steering."""
    if 'SMB_TAIL_FLIGHT_STEERING' in source:return source
    before='{"SpecialHi_Exhaust_Phys","SpecialHi_Cancel_Phys","SpecialAirS_End_Phys","SpecialAirLwEnd_Phys"}'
    if source.count(before)!=1 and 'SpecialHi_Loop_Phys","SpecialHi_Exhaust_Phys' not in source:raise ValueError('Tails flight steering boundary')
    if 'SpecialHi_Loop_Phys","SpecialHi_Exhaust_Phys' not in source:
        source=source.replace(before,'{"SpecialHi_Loop_Phys","SpecialHi_Exhaust_Phys","SpecialHi_Cancel_Phys","SpecialAirS_End_Phys","SpecialAirLwEnd_Phys"}')
    anchor='    if(!target)return 0;\n    for(unsigned i=0;i<8;i++)if(drift_physics[index][i]==target)return 1;'
    if source.count(anchor)!=1:raise ValueError('Tails flight predicate boundary')
    return source.replace(anchor,'''    if(!target)return 0;
    /* SMB_TAIL_FLIGHT_STEERING: retain an opt-in negative control in smoke tests. */
    if(fp->kind==39&&getenv("SMB_SMOKE")&&getenv("SMB_TAIL_FLIGHT_BASELINE")&&target==drift_physics[6][0])return 0;
    for(unsigned i=0;i<8;i++)if(drift_physics[index][i]==target)return 1;''')

def embedded_borrowed_team(source):
    """Diddy's Trip_Check reads the opposing fighter's one-byte team."""
    fields='{0x5e8,4},{0x620,0x50}'
    slot='    if(offset==12 && size==1) {'
    if '{0x61b,1}' in source:return source
    if source.count(fields)!=1 or source.count(slot)!=1:raise ValueError('Borrowed fighter layout changed')
    return source.replace(fields,'{0x5e8,4},{0x61b,1},{0x620,0x50}').replace(slot,r"""    if(offset==0x61b && size==1) {
        if(writing)m3d_vm_fail("Changed borrowed target team");
        else m3d_vm_copy_in(address,&fp->team,1);
        return 1;
    }
"""+slot)

def embedded_inhale_walk_source(source):
    if 'smb_inhale_walk' in source:return source
    at='void m3d_akaneia_init(void)'
    bind='        m3d_native_register(&floor_query);'
    if source.count(at)!=1 or source.count(bind)!=1:raise ValueError('Inhale walk registration boundary')
    return source.replace(at,r"""#include <melee/ft/ftwalkcommon.h>
/* The module passes a guest function address, never a host function pointer.
 * Re-enter the current eating walk at the native helper's matched frame. */
static void smb_inhale_walk(HSD_GObj* object,float frame)
{
    Fighter* fp=object->user_data;
    ftWalkCommon_800DFCA4(object,fp->mv.co.walk.msid,Ft_MF_SkipModel,frame,
        fp->mv.co.walk.slow_anim_frame,fp->mv.co.walk.middle_anim_frame,
        fp->mv.co.walk.fast_anim_frame,fp->mv.co.walk.slow_anim_rate,
        fp->mv.co.walk.middle_anim_rate,fp->mv.co.walk.fast_anim_rate,
        fp->mv.co.walk.accel_mul);
}
static void smb_walk_change(HSD_GObj* object,uint32_t target)
{
    Fighter* fp=object->user_data;
    if(fp->kind!=38||!target){m3d_vm_fail("Unexpected walk callback");return;}
    ftWalkCommon_800DFEC8(object,smb_inhale_walk);
}
"""+at).replace(bind,bind+r"""
        const struct M3dNativeCall walk_change={0x800dfec8,(void(*)(void))smb_walk_change,M3D_VOID,2,
            {M3D_OBJECT,M3D_U32},{-1,-1},{1,0}};
        m3d_native_register(&walk_change);""")

def embedded_staryu_source(source):
    # Preserve the bridge's 3D approach velocity when the fighter target is absent.
    start=source.index('if (--ip->xDD4_itemVar.hitodeman.x84')
    physics=source.index('void it_802D472C(Item_GObj* gobj)\n{',start)
    test='if (ip->xDD4_itemVar.hitodeman.x90 != NULL) {'
    prefix='extern int smb_summon_target(Item*, Vec3*); Vec3 boss_goal;\n'
    aim=source[start:physics].replace(test,prefix+'        int boss=smb_summon_target(ip,&boss_goal);\n        if (boss || ip->xDD4_itemVar.hitodeman.x90 != NULL) {',1)
    aim=aim.replace('ftLib_GetPos(', 'if (boss) target_pos=boss_goal; else ftLib_GetPos(',1)
    move=source[physics:].replace(test,prefix+'    if (smb_summon_target(ip,&boss_goal)) return;\n    '+test,1)
    return source[:start]+aim+move

def embedded_floor_shadow_source(source):
    call='HSD_ShadowSetSize(shadow, 0x100, 0x100);'
    if source.count(call)!=1:raise RuntimeError('fighter shadow allocation changed')
    return source.replace(call,'/* Host supplies shadows. Keep camera and object references intact. */')

def embedded_sonic_roll_source(source):
    if 'SMB_SONIC_ROLL_STEERING' in source:return source
    source=source.replace('static uint32_t drift_physics[7][8];','static uint32_t drift_physics[7][8];\nstatic uint32_t sonic_roll_physics[5];')
    at='void m3d_akaneia_init(void)'
    if source.count(at)!=1:raise ValueError('Sonic steering registration boundary')
    source=source.replace(at,r"""/* SMB_SONIC_ROLL_STEERING: only Sonic's authored charge/launch callbacks. */
int m3d_akaneia_roll_steering(Fighter* fp) {
    if(fp->kind!=37||!initialized)return 0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_SONIC_ROLL_BASELINE"))return 0;
    uint32_t target=0;
    if(fp->phys_cb==move_phys){int state=fp->motion_id-fp->x18;if(state<0||(unsigned)state>=move_counts[4])return 0;target=m3d_vm_read32(m3d_vm_slot(4,3)+state*32+20);}
    else if(fp->phys_cb==callback_phys_cb)target=actor(fp->gobj)->callback[4];
    if(!target)return 0;
    for(unsigned i=0;i<5;i++)if(target==sonic_roll_physics[i])return i+1;
    return 0;
}
"""+at,1)
    at='    m3d_roster_tables();'
    if source.count(at)!=1:raise ValueError('Sonic callback symbol registration boundary')
    source=source.replace(at,r"""    const char* sonic_roll_names[5]={"SpecialSStart_Phys","SpecialSHold_Phys","SpecialS_Phys","SpecialAirSStart_Phys","SpecialAirS_Phys"};
    for(unsigned i=0;i<5;i++){sonic_roll_physics[i]=m3d_vm_symbol(4,sonic_roll_names[i]);if(!sonic_roll_physics[i])m3d_vm_fail("Missing original Sonic charge/launch callback");}
"""+at,1)
    return source

def embedded_sonic_turn_source(source):
    if 'SMB_SONIC_ROLL_TURN' in source:return source.replace('dz/mag,.13962634016f','dz/mag,.17453292520f')
    at='    if(spatial && (pad->trigger&(HSD_PAD_A|HSD_PAD_B)) && mag>m3d_stick_deadzone &&'
    if source.count(at)!=1:raise ValueError('Sonic spatial input boundary')
    source='#include <melee/ft/forward.h>\nextern int m3d_akaneia_roll_steering(Fighter*);\n'+source
    return source.replace(at,r"""    /* SMB_SONIC_ROLL_TURN: redirect the native lane, preserving authored
     * charge timers, launch speed, collision, damage and button transitions. */
    if(m3d_akaneia_roll_steering(fp)) {
        if(mag>m3d_stick_deadzone)m3d_TurnToward(m,fp->facing_dir*dx/mag,fp->facing_dir*dz/mag,.17453292520f);
        local_x=fp->facing_dir*mag;
        if(getenv("SMB_SMOKE")&&getenv("SMB_SONIC_TRACE"))fprintf(stderr,"SMB SONIC STEER motion=%d phase=%d lane=%.5f,%.5f speed=%.4f\n",fp->motion_id,m3d_akaneia_roll_steering(fp),m->lx*fp->facing_dir,m->lz*fp->facing_dir,fp->self_vel.x);
    } else if(spatial && (pad->trigger&(HSD_PAD_A|HSD_PAD_B)) && mag>m3d_stick_deadzone &&""",1)

def embedded_super_scope_charge_source(source):
    """Initialize the native charge state through the PC Fighter layout."""
    import re
    source, count = re.subn(
        r"typedef struct \{\n    u8 pad_1A4C.*?\} ItemScopeVars;\n\n",
        "", source, count=1, flags=re.S)
    assert count == 1
    source = source.replace("        ItemScopeVars* vars = (ItemScopeVars*) fp;\n\n", "")
    source = source.replace("vars->timer", "fp->mv.co.itemscope.timer")
    source = source.replace("vars->flag", "fp->mv.co.itemscope.flag")
    source = source.replace("    // Define an overlay struct to force direct offset access (prevents address\n"
                            "    // caching in r26/r27)\n"
                            "    ItemScopeVars* fp_ovl = (ItemScopeVars*) fp;\n\n"
                            "    // Use this specific cast to generate the correct 'lfs' instruction for the\n"
                            "    // global int\n\n", "")
    return source.replace("            cb_air(gobj, item_val);\n        }",
                          "            cb_air(gobj, item_val);\n            return;\n        }", 1)


def embedded_vanish_scope_source(source):
    source=embedded_sonic_turn_source(embedded_damped_outerwear_source(
        embedded_ganondorf_cape_frame(embedded_cloth_frame_source(source))))
    if 'smb_native_vanish_scope(owner)' in source:return source
    return 'void smb_native_vanish_scope(void*);\n'+source.replace('        m3d_DelfinoSlice(pos,lx,lz,m3d_loc.x0);',
        '        smb_native_vanish_scope(owner);\n        m3d_DelfinoSlice(pos,lx,lz,m3d_loc.x0);')

def embedded_refraction_view_source(source):
    if 'smb_native_refraction_matrix' in source:return source
    marker='    GXLoadTexMtxImm(lbl_804336D0.texture_mtx, GX_PTTEXMTX1, GX_MTX3x4);'
    assert source.count(marker)==1
    return 'int smb_native_refraction_matrix(float[3][4]);\n'+source.replace(marker,
        '    Mtx smb_texture_projection;\n    if(smb_native_refraction_matrix(smb_texture_projection))GXLoadTexMtxImm(smb_texture_projection,GX_PTTEXMTX1,GX_MTX3x4);\n    else '+marker.strip())

def embedded_guest_span_gate(source):
    """Validate a complete native Windows span across copy-on-write pages."""
    if 'smb_checked_host_span' in source:return source
    marker='void* m3d_guest_address(const void* pointer, size_t size)'
    helper=r'''#ifdef _WIN32
static int smb_checked_host_span(const void* pointer,size_t size) {
    uintptr_t at=(uintptr_t)pointer,end;void* allocation=NULL;DWORD type=0;
    if(at<0x10000u||size>UINTPTR_MAX-at)return 0;
    end=at+size;
    do {
        MEMORY_BASIC_INFORMATION region;
        if(VirtualQuery((void*)at,&region,sizeof region)!=sizeof region||
           region.State!=MEM_COMMIT||(region.Protect&(PAGE_NOACCESS|PAGE_GUARD)))return 0;
        if(!allocation){allocation=region.AllocationBase;type=region.Type;}
        else if(region.AllocationBase!=allocation||region.Type!=type)return 0;
        uintptr_t base=(uintptr_t)region.BaseAddress;
        if(region.RegionSize>UINTPTR_MAX-base)return 0;
        uintptr_t next=base+region.RegionSize;
        if(base>at||next<=at)return 0;
        at=next<end?next:end;
    }while(at<end);
    return 1;
}
#endif
'''
    before='''        MEMORY_BASIC_INFORMATION region;
        if(value>=0x10000u && VirtualQuery(pointer,&region,sizeof region)==sizeof region &&
           region.State==MEM_COMMIT && !(region.Protect&(PAGE_NOACCESS|PAGE_GUARD)) &&
           size<=UINTPTR_MAX-value && value+size<=(uintptr_t)region.BaseAddress+region.RegionSize)
            return (void*)pointer;'''
    if source.count(marker)!=1 or source.count(before)!=1:raise RuntimeError('Unexpected native Windows span boundary')
    return source.replace(marker,helper+marker).replace(before,'        if(smb_checked_host_span(pointer,size))return (void*)pointer;')

def embedded_guest_span_build(plan,runtime,build_env=None,log=None):
    if plan.get('target')!='windows':return
    runtime=Path(runtime);generated=runtime/'checked-guest';generated.mkdir(exist_ok=True)
    source=generated/'m3d_guest_memory.c'
    source.write_text(embedded_guest_span_gate((runtime/'abi/mac-runtime/m3d_guest_memory.c').read_text()))
    obj=generated/'m3d_guest_memory.c.obj';archive=runtime/'libm3d_vm_checked.a'
    options=dict(check=True,env=build_env)
    if log is not None:options.update(stdout=log,stderr=log)
    subprocess.run(plan['compiler']+['-I',str(runtime/'abi/mac-runtime'),'-c',str(source),'-o',str(obj)],**options)
    shutil.copyfile(runtime/'pinned-link-inputs/libm3d_vm.a',archive)
    subprocess.run([plan.get('archiver','ar'),'r',str(archive),str(obj)],**options)
    matches=[i for i,item in enumerate(plan['link']) if Path(item).name in ('libm3d_vm.a','libm3d_vm_checked.a')]
    if len(matches)!=1:raise RuntimeError('Expected one native VM linker input')
    plan['link'][matches[0]]=str(archive)

def embedded_audio_link_inputs(inputs,audio_obj):
    # Cached compiler plans on Windows use backslashes. Verify the replacement
    # is actually linked rather than silently falling back to the donor mixer.
    target=str(audio_obj)
    result=[target if p.replace('\\','/').endswith(('/CMakeFiles/melee.dir/src/pc/audio.c.o','/CMakeFiles/melee.dir/src/pc/audio.c.obj')) else p for p in inputs]
    if result.count(target)!=1:raise RuntimeError('Expected exactly one embedded audio object in the linker plan')
    return result

def embedded_audio_startup_gate(source):
    if 'smb_hand_clap_mix(' not in source:
        marker='    /* AX sums into a 16-bit accumulator'
        if source.count(marker)!=1:raise RuntimeError('Native clap mix boundary')
        source=source.replace(marker, """    extern void smb_hand_clap_mix(float*,unsigned,float);
    smb_hand_clap_mix(out,AX_FRAME,s_sfx_volume);
"""+marker)
    if 'smb_audio_menu_pause' not in source:
        marker='void pc_audio_set_volume(float volume) {'
        if source.count(marker)!=1:raise RuntimeError('Native menu audio boundary')
        source=source.replace(marker,r"""void smb_audio_menu_pause(int paused) {
    if(!s_stream)return;
    if(paused)SDL_PauseAudioStreamDevice(s_stream);else SDL_ResumeAudioStreamDevice(s_stream);
}

"""+marker)
    if 'smb_audio_discard_boot_voices' in source:return source
    marker='static float s_sfx_volume = 1.0f;'
    if source.count(marker)!=1:raise RuntimeError('Unexpected native audio volume boundary')
    source=source.replace(marker,marker+'''
/* The donor warms up a private VS match before the adventure starts. Its
 * countdown and initial fighter voices must never reach the player's mix. */
extern int smb_embed_audio_live(void);
void smb_audio_discard_boot_voices(void) {
    unsigned stopped=0;
    audio_lock();
    for(unsigned i=0;i<AX_VOICES;i++)if(s_voices[i].used&&s_voices[i].vpb.pb.state) {
        AXSetVoiceState(&s_voices[i].vpb,0);stopped++;
    }
    audio_unlock();
    /* Never hold the audio mutex while acquiring SDL's stream lock. */
    if(s_stream)SDL_ClearAudioStream(s_stream);
    fprintf(stderr,"SMB AUDIO startup_voices_cleared=%u\\n",stopped);
}
''')
    marker='    if(getenv("SMB_AUDIO_TRACE")&&smb_embed_active()) {'
    if source.count(marker)!=1:raise RuntimeError('Unexpected embedded audio output boundary')
    return source.replace(marker,'    if(!smb_embed_audio_live())memset(out,0,sizeof(float)*AX_FRAME*2);\n'+marker)

def royale_turbo_source(source):
    """Award cancels only at accepted fighter contacts, never world damage."""
    if 'smb_turbo_contact' in source:return source
    source='#include <melee/ft/types.h>\nextern float smb_turbo_contact(Fighter*,Fighter*,float,int);\n'+source
    edits=[
        ('ftColl_80076808(fp0, hit0, 1, fp1, false);',
         'ftColl_80076808(fp0, hit0, 1, fp1, false);\n    smb_turbo_contact(fp0,fp1,0,1);'),
        ('if (inlineB2(fp1, dmg, dmg_count.v)) {',
         'if (!fp1->x221C_b4 && dmg > 0) {\n'
         '                    Fighter* owner = fp0->x1064_thrownHitbox.x134.owner ? GET_FIGHTER(fp0->x1064_thrownHitbox.x134.owner) : fp0;\n'
         '                    dmg = smb_turbo_contact(owner,fp1,dmg,0);\n'
         '                }\n                if (inlineB2(fp1, dmg, dmg_count.v)) {'),
        ('fp->dmg.x1838_percentTemp += scaled_dmg;',
         'if (scaled_dmg>0 && ftLib_IsFighter(item->owner)) scaled_dmg=smb_turbo_contact(item->owner->user_data,fp,scaled_dmg,0);\n'
         '                    fp->dmg.x1838_percentTemp += scaled_dmg;'),
        ('fp->x19BC_shieldDamageTaken3 = owner_fp->player_idx;',
         'smb_turbo_contact(owner_fp,fp,0,1);\n        fp->x19BC_shieldDamageTaken3 = owner_fp->player_idx;')]
    for a,b in edits:
        if source.count(a)!=1:raise ValueError('Royale fighter contact boundary '+a)
        source=source.replace(a,b)
    return source

def royale_stock_source(source):
    # Keep the native damage panel lifecycle. The eight seat overlay draws
    # stocks itself, so no extra palette-owning stock objects are necessary.
    marker='        mode = rules->match_kind;'
    if source.count(marker)!=1:
        raise RuntimeError('Missing stock icon setup boundary')
    return source.replace(marker,'        extern int smb_embed_royale_stocks(void);\n        if(smb_embed_royale_stocks())return;\n'+marker)

def build():
    plan=json.loads((OUT/'cached-build-plan.json').read_text())
    embedded_guest_span_build(plan,OUT)
    if 'game_compiler' not in plan or 'gpu_compiler' not in plan:
        raise RuntimeError('Missing frozen GCC/Aurora compiler plan for this local experiment')
    def compile_game(relative,source,extra=()):
        path=OUT/relative;path.parent.mkdir(parents=True,exist_ok=True);path.write_text(source)
        obj=Path(str(path)+('.obj' if plan.get('target')=='windows' else '.o'))
        subprocess.run(plan['game_compiler']+['-I',str(OUT/'abi'/Path(relative).parent),'-I',str(HERE),*extra,'-c',str(path),'-o',str(obj)],check=True)
        subprocess.run([plan.get('archiver','ar'),'r',str(OUT/'libmelee_game.a'),str(obj)],check=True)
    relative='src/melee/ft/kinds/ftCommon/ftCo_WarpStar.c'
    # The host draws floor marks. Never allocate unused retail shadow
    # framebuffers with disc-format pointers for these fighters.
    shadow='src/melee/lb/lbshadow.c'
    compile_game(shadow,embedded_floor_shadow_source((OUT/'abi'/shadow).read_text()))
    compile_game(relative,embedded_warp_star_source((OUT/'abi'/relative).read_text()))
    relative='src/melee/ft/kinds/ftCommon/ftCo_ItemThrow.c'
    compile_game(relative,embedded_item_throw_source((OUT/'abi'/relative).read_text()))
    star='src/melee/it/kinds/ithitodeman.c'
    compile_game(star,embedded_staryu_source((OUT/'abi'/star).read_text()))
    for name in ('itbox','itkusudama','itcapsule'):
        relative='src/melee/it/kinds/'+name+'.c'
        compile_game(relative,embedded_container_source((OUT/'abi'/relative).read_text(),name))
    relative='src/sysdolphin/baselib/particle.c'
    compile_game(relative,embedded_particle_source((OUT/'abi'/relative).read_text()))
    relative='src/sysdolphin/baselib/axdriver.c'
    compile_game(relative,embedded_hand_audio_source((OUT/'abi'/relative).read_text()))
    source=(OUT/'src/pc/m3d_lab.c').read_text()
    source=source.replace('enabled=getenv("MELEE3D_NATIVE_AUDIO_CHECK")!=NULL;',
        'enabled=getenv("MELEE3D_NATIVE_AUDIO_CHECK")!=NULL||getenv("SMB_SOUND_TRACE")!=NULL;')
    source=source.replace('if(!getenv("MELEE3D_NATIVE_CAPTURE_CHECK")&&(panels!=',
        'if(!getenv("SM64_MELEE_LIBRARY")&&!getenv("MELEE3D_NATIVE_CAPTURE_CHECK")&&(panels!=')
    boundary='        HSD_GObj* entity=human>=0?Player_GetEntity(human):NULL;'
    if 'SMB HUD SETUP CHECK' not in source:
        source=source.replace(boundary,'''        if(getenv("SM64_MELEE_LIBRARY")) {
            int expected=0;for(int slot=0;slot<GM_MAX_PLAYERS;slot++)if(Player_GetPlayerSlotType(slot)!=Gm_PKind_NA)expected++;
            if(panels!=expected){fprintf(stderr,"SMB HUD SETUP FAIL panels=%d expected=%d\\n",panels,expected);abort();}
            fprintf(stderr,"SMB HUD SETUP CHECK panels=%d expected=%d\\n",panels,expected);
        }
'''+boundary)
    source=source.replace('for(int slot=0;slot<4;slot++)if(Player_GetPlayerSlotType(slot)', 'for(int slot=0;slot<GM_MAX_PLAYERS;slot++)if(Player_GetPlayerSlotType(slot)')
    if 'SMB ENEMY SETUP' not in source:
        boundary='    fprintf(stderr, "M3D LAB SETUP slots=%d capacity=%d ports=4\\n", count, GM_MAX_PLAYERS);'
        if boundary not in source:raise RuntimeError('Unexpected native CPU setup boundary')
        source=source.replace(boundary,'''    if(getenv("SM64_MELEE_LIBRARY")) {
        start->rules.is_teams=1;start->rules.friendly_fire=0;
        for(int seat=0;seat<count;seat++) {
            start->players[seat].team=seat?1:0;
            if(seat){start->players[seat].cpu_kind=0;start->players[seat].cpu_level=9;}
        }
        fprintf(stderr,"SMB ENEMY SETUP count=%d level=9 hostile_to=player friendly_fire=0\\n",count-1);
    }
'''+boundary)
    source=source.replace('start->rules.is_teams=count>1;','start->rules.is_teams=1;')
    if 'SMB_PLAYER_COSTUME' not in source:
        source=source.replace('        player->color=color;player->sub_color=0;expected_costumes[i]=color;',
            '        if(i==0&&getenv("SMB_PLAYER_COSTUME"))color=strtoul(getenv("SMB_PLAYER_COSTUME"),NULL,10)%variants;\n        player->color=color;player->sub_color=0;expected_costumes[i]=color;')
    if 'void smb_native_expect_costume(' not in source:source+='\nvoid smb_native_expect_costume(unsigned seat,unsigned costume){if(seat<GM_MAX_PLAYERS)expected_costumes[seat]=costume;}\n'
    compile_game('src/pc/m3d_lab.c',source,('-Dm3d_lab_tick=m3d_lab_tick_original','-Dm3d_lab_pad=m3d_lab_pad_original'))
    # Circular ground shadows use the live SM64 floor provider; no height lines.
    marker=(HERE/'smash_royale_ground_markers.c').read_text()
    compile_game('src/pc/world/m3d_arena_visual.c',marker)
    # Campaign opponents and player swaps can appear after Melee's match-start
    # preload. Load a swallowed retail fighter's copy archive and Kirby costume
    # before its hat/article callbacks dereference that archive (notably Peach).
    source='#include <stdlib.h>\nextern int smb_embed_active(void);\n'+(OUT/'abi/src/melee/ft/kinds/ftKirby/ftkirby.c').read_text()
    boundary='''    Fighter* fp = gobj->user_data;
    HSD_GObjEvent cb;

    if (fp->u.kb.hat.kind != kind) {'''
    if source.count(boundary)!=1:raise RuntimeError('Unexpected Kirby copy boundary')
    source=source.replace(boundary,'''    Fighter* fp = gobj->user_data;
    HSD_GObjEvent cb;

    if (smb_embed_active()) {
        if (kind < 0 || kind >= Ft_Kind_Akaneia0) kind = Ft_Kind_Kirby;
        if (kind != Ft_Kind_Kirby) {
            if (!ftKb_Init_803CA9D0[kind].filename) kind = Ft_Kind_Kirby;
            else ftKb_SpecialN_800EED50(kind, fp->costume_id);
        }
        if (getenv("SMB_SCENARIO")) fprintf(stderr,"SMB KIRBY COPY kind=%d costume=%u ready=%d\\n",kind,fp->costume_id,kind==Ft_Kind_Kirby||ft_80459B88.copies[kind]!=NULL);
    }
    if (fp->u.kb.hat.kind != kind) {''')
    compile_game('src/melee/ft/kinds/ftKirby/ftkirby.c',source)
    source='extern int smb_embed_active(void);\n#include <melee/ft/types.h>\nextern Fighter* smb_native_campaign_target(Fighter*);\n'+(OUT/'abi/src/pc/world/m3d_cpu.c').read_text()
    boundary='    if (fp->cpu.kind == CpuKind_Nana) {'
    source=source.replace(boundary,'''    if(smb_embed_active() && fp->player_idx>0 && fp->cpu.kind!=CpuKind_Nana) {
        target=smb_native_campaign_target(fp);fp->cpu.x44=fp->cpu.x48=target;
    }
'''+boundary,1)
    # The donor navigation graph and target filter refer to its original map.
    # They must never decide recovery or steering in a live SM64 course.
    for call in ('m3d_DelfinoNavRoute(fp,target,&goal)', 'm3d_DelfinoNavTarget(fp,target)',
                 'm3d_DelfinoNavDrive(fp)', 'm3d_PartyHold(fp)'):
        if call=='m3d_DelfinoNavRoute(fp,target,&goal)':
            source=source.replace(call, '(!smb_embed_active()&&'+call+')')
        elif call=='m3d_DelfinoNavTarget(fp,target)':
            source=source.replace(call, '(smb_embed_active()?target:'+call+')')
        else:source=source.replace(call+';', 'if(!smb_embed_active())'+call+';')
    compile_game('src/pc/world/m3d_cpu.c',embedded_royale_navigation(embedded_cpu_live_fighters(source)))
    source='extern int smb_embed_active(void);\n#include <melee/ft/types.h>\nextern Fighter* smb_native_campaign_target(Fighter*);\n'+(OUT/'abi/src/pc/world/m3d_move.c').read_text()
    # Human directional attacks keep their requested heading. Native CPU
    # aiming remains enabled; it cannot steer the player's dash attack.
    source=source.replace('        if(fp->is_sleeping||fp->motion_id<14',
        '        if((smb_embed_active()&&fp->player_idx==0)||fp->is_sleeping||fp->motion_id<14')
    source=embedded_dedede_turn_source(embedded_course_air_source(embedded_charizard_air_source(embedded_peach_steering_source(embedded_vanish_scope_source(source)))))
    source=embedded_heavy_steering_source(source)
    relative='src/pc/world/m3d_move.c'
    compile_game(relative,embedded_live_fighter_lane(embedded_recovery_source(
        relative,embedded_dedede_hammer_source(source))))
    relative='src/pc/world/m3d_recovery.c'
    compile_game(relative,embedded_recovery_source(relative,(OUT/'abi'/relative).read_text()))

    # The donor plaza normally exposes only the local viewer's HUD. This
    # adventure has up to four visible combatants, using Melee's four anchors.
    for filename in ('ifstatus.c','ifstock.c'):
        source='extern int smb_embed_hud_all(void);\n'+(OUT/'abi/src/melee/if'/filename).read_text()
        # Current upstream also uses ReferenceOverlayActive in these guards.
        # Gate the shared predicates so visibility, anchors and sizing all
        # return to native four-player layout in the embedded adventure.
        for predicate in ('m3d_DelfinoActive','m3d_ReferenceOverlayActive'):
            source=source.replace(predicate+'()', '('+predicate+'()&&!smb_embed_hud_all())')
        if filename=='ifstatus.c':source=royale_stock_source(embedded_bowser_hud_source(source))
        if filename=='ifstatus.c':source=source.replace('(m3d_room_enabled() || (s32) ifStatus_804D6D60 > arg0)', '(smb_embed_hud_all() || m3d_room_enabled() || (s32) ifStatus_804D6D60 > arg0)')
        compile_game('src/melee/if/'+filename,source)
    source=(OUT/'abi/src/pc/paths.c').read_text()
    source=source.replace('char* pc_get_pref_path(void) {',
        'char* pc_get_pref_path(void) {\n    if(SDL_getenv("SM64_MELEE_PROFILE"))return SDL_strdup(SDL_getenv("SM64_MELEE_PROFILE"));')
    path=OUT/'src/pc/paths.c';path.write_text(source);obj=Path(str(path)+('.obj' if plan.get('target')=='windows' else '.o'))
    subprocess.run(plan['compiler']+['-c',str(path),'-o',str(obj)],check=True)
    plan['link']=[str(obj) if p.endswith(('/CMakeFiles/melee.dir/src/pc/paths.c.o','/CMakeFiles/melee.dir/src/pc/paths.c.obj')) else p for p in plan['link']]
    source=(OUT/'abi/src/pc/world/m3d_delfino.c').read_text()
    source='#include <sysdolphin/baselib/memory.h>\n#include <melee/ft/types.h>\nstatic int host_world;\nstatic void smb_native_rebirth_position(Fighter*);\n'+source
    source=source.replace('    if(!active)return 0;\n    if(pos->y<spawn_center.y-DL_KILL_DEPTH)return 2;',
        '    if(host_world)return 0;\n    if(!active)return 0;\n    if(pos->y<spawn_center.y-DL_KILL_DEPTH)return 2;')
    source=source.replace('return m3d_surface_kind(t->n.y);',
        'return host_world?(t->n.y>=.01f?0:t->n.y<-.01f?1:2):m3d_surface_kind(t->n.y);')
    source=source.replace('static int floor_parts(unsigned i) {',
        'static int floor_parts(unsigned i) {\n    if(host_world)return 1;')
    source=source.replace('return t->n.y>=DL_WALKABLE?0:t->n.y<-.05f?1:2;',
        'return t->n.y>=(host_world?.01f:DL_WALKABLE)?0:t->n.y<-(host_world?.01f:.05f)?1:2;')
    source=source.replace('k==0 && !(t->flags&4)?LINE_FLAG_LEDGE:0;',
        'k==0 && !(t->flags&4) && (!host_world||t->n.y>=DL_WALKABLE)?LINE_FLAG_LEDGE:0;')
    source=source.replace('void m3d_DelfinoRebirth(Fighter* fp) {', 'void m3d_DelfinoRebirth(Fighter* fp) {\n    if(host_world){smb_native_rebirth_position(fp);return;}')
    source=source.replace('bool m3d_DelfinoCameraFade(void) {',
        'bool m3d_DelfinoCameraFade(void) {\n    if(host_world)return false;')
    # SM64's castle stairs use 25/26-unit risers, with some 51-unit steps.
    # Reuse Melee3D's supported-riser bevel, capped at 60 SM64 units.
    source=source.replace('rise<.5f||rise>3)continue;',
        'rise<.5f||rise>(host_world?6.f:3.f))continue;')
    # A 26-unit tread with a 26-unit riser cannot fit the original 1:1
    # bevel plus its support margin. One extra host-only 0.9:1 attempt keeps
    # a small flat tread and stays above the native .64 walkable normal.
    source=source.replace('for(float ratio=2;ratio>=1;ratio-=.5f) {',
        'for(int attempt=0;attempt<(host_world?4:3);attempt++) {\n            float ratio=attempt<3?2-.5f*attempt:.9f;')
    source=source.replace('fprintf(stderr,"M3D DELFINO STAIRS risers=',
        'if(!host_world)fprintf(stderr,"M3D DELFINO STAIRS risers=')
    # Four permanent native line slots per host triangle. Opening/unloading a
    # dynamic object must never renumber a static ledge held by the fighter.
    source=source.replace('    for(int k=0;k<4;k++)total+=counts[k];',
        '    if(host_world)for(int k=0;k<4;k++)counts[k]=triangle_count;\n    for(int k=0;k<4;k++)total+=counts[k];')
    source=source.replace('if(t->flags&3 || (kind(t)!=k && !(k==3&&kind(t)==2)))continue;',
        'if(!host_world && (t->flags&3 || (kind(t)!=k && !(k==3&&kind(t)==2))))continue;')
    source=source.replace('lines_for_triangle[i][k==0?part:k==3?1:0]=start;triangle_for_line[start++]=i;',
        'if(!host_world||k==kind(t)||(k==3&&kind(t)==2))lines_for_triangle[i][k==0?part:k==3?1:0]=start;triangle_for_line[start++]=i;')
    source=source.replace('lines_for_triangle[i][k==3?1:0]=start;triangle_for_line[start++]=i;',
        'if(!host_world||k==kind(t)||(k==3&&kind(t)==2))lines_for_triangle[i][k==3?1:0]=start;triangle_for_line[start++]=i;')
    compile_game('src/pc/world/m3d_delfino.c',embedded_stair_coverage_source(embedded_vanish_geometry_source(source))+'\n#include "melee_world.inc"\n')
    compile_game('src/melee/lb/lbrefract.c',embedded_refraction_view_source((OUT/'abi/src/melee/lb/lbrefract.c').read_text()))
    source='extern int smb_embed_active(void);\n#include <melee/ft/types.h>\nextern Fighter* smb_native_campaign_target(Fighter*);\n'+(OUT/'abi/src/melee/mp/mplib.c').read_text()
    source=source.replace('    groundCollVtx = HSD_MemAlloc(', '    if(!groundCollVtx)groundCollVtx = HSD_MemAlloc(')
    source=source.replace('    groundCollLine =\n        HSD_MemAlloc(', '    if(!groundCollLine)groundCollLine =\n        HSD_MemAlloc(')
    source=source.replace('    groundCollJoint =\n        HSD_MemAlloc(', '    if(!groundCollJoint)groundCollJoint =\n        HSD_MemAlloc(')
    source=source.replace('    if (coll_data != NULL) {\n        mpIsland_8005A728();','    if (coll_data != NULL && !smb_embed_active()) {\n        mpIsland_8005A728();')
    compile_game('src/melee/mp/mplib.c',source)
    compile_game('src/pc/world/m3d_item.c',embedded_world_item_source((OUT/'abi/src/pc/world/m3d_item.c').read_text()),
        ('-Dm3d_ItemInit=m3d_ItemInit_original','-Dm3d_ItemForget=m3d_ItemForget_original'))
    # Clear fighter references at retirement, before deferred GObj destruction.
    # Waiting for Item_OnUserDataRemove is too late for same-tick hitstun cleanup.
    source='extern void smb_native_item_retiring(void*);\n'+(OUT/'abi/src/melee/it/item.c').read_text()
    boundary='void Item_8026A8EC(Item_GObj* gobj)\n{'
    assert source.count(boundary)==1
    source=source.replace(boundary,boundary+'\n    smb_native_item_retiring(gobj);')
    compile_game('src/melee/it/item.c',source)
    source='extern int smb_native_rendering,smb_native_hud_rendering,smb_native_effect_depth;\n'+(OUT/'abi/src/sysdolphin/baselib/state.c').read_text()
    boundary='void HSD_StateSetAlphaUpdate(int arg0)\n{'
    if boundary not in source:raise RuntimeError('Unexpected native alpha-state boundary')
    source=source.replace(boundary,boundary+'\n    if(smb_native_effect_depth)arg0=0;else if(smb_native_rendering)arg0=1;')
    source=source.replace('void HSD_StateSetZMode(int arg0, int arg1, int arg2)\n{',
        'void HSD_StateSetZMode(int arg0, int arg1, int arg2)\n{\n    if(smb_native_hud_rendering){arg0=1;arg1=GX_ALWAYS;arg2=1;}')
    source=source.replace('void HSD_StateSetColorUpdate(int arg0)\n{',
        'void HSD_StateSetColorUpdate(int arg0)\n{\n    if(smb_native_effect_depth)arg0=0;')
    source=source.replace('    if(smb_native_hud_rendering){arg0=1;arg1=GX_ALWAYS;arg2=1;}',
        '    if(smb_native_effect_depth){arg0=1;arg2=1;}\n    if(smb_native_hud_rendering){arg0=1;arg1=GX_ALWAYS;arg2=1;}')
    boundary='void HSD_StateSetCullMode(int mode)\n{'
    assert source.count(boundary)==1
    source='extern int smb_native_mirror_rendering;\n'+source.replace(boundary,boundary+'''
    if(smb_native_mirror_rendering) {
        if(mode==GX_CULL_FRONT)mode=GX_CULL_BACK;
        else if(mode==GX_CULL_BACK)mode=GX_CULL_FRONT;
    }''',1)
    compile_game('src/sysdolphin/baselib/state.c',embedded_mirror_shield_state(source))
    # Retail drawing resets its overlay flags before each pass. Apply the
    # zero-colour-ratio native opacity stage after metal material selection.
    source='extern int smb_native_rendering;\n'+(OUT/'abi/src/melee/ft/ftmaterial.c').read_text()
    source=source.replace('    fp = GET_FIGHTER(HSD_GObj_804D7814);',
        '    fp = GET_FIGHTER(HSD_GObj_804D7814);\n    int smb_cap_overlay=fp->x2223_b2;')
    boundary='    HSD_StateInitTev();'
    assert source.count(boundary)==1
    source=source.replace(boundary,"""    if(smb_native_rendering && fp->x2226_b4) {
        fp->x2223_b2=true;fp->x610_color_rgba[1]=(GXColor){0,0,0,0};
    }
"""+boundary)
    boundary='\n}\n\nHSD_TExp* ftMaterial_800BF534'
    assert source.count(boundary)==1
    source=source.replace(boundary,'\n    if(smb_native_rendering && fp->x2226_b4)fp->x2223_b2=smb_cap_overlay;'+boundary)
    compile_game('src/melee/ft/ftmaterial.c',
                 embedded_doctor_glow_source(embedded_ganondorf_tint_source(source)))
    pause=(OUT/'abi/src/melee/gm/gmpause.c').read_text()
    compile_game('src/melee/gm/gmpause.c',embedded_pause_overlay_source(pause))
    source='extern int smb_native_effect_depth;\n'+(OUT/'abi/src/sysdolphin/baselib/psdisp.c').read_text()
    source=source.replace('GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);',
        'GXSetZMode(GX_TRUE, GX_LEQUAL, smb_native_effect_depth?GX_TRUE:GX_FALSE);')
    compile_game('src/sysdolphin/baselib/psdisp.c',embedded_mirror_particles(source))
    # The embedded donor has no soundtrack. Keep its AX character/SFX voices;
    # mute both HPS music voices and the optional replacement stream mixer.
    source=(OUT/'abi/src/pc/audio.c').read_text()
    source=source.replace('float voice_gain = is_music_stream(v) ? pc_get_music_volume() : pc_get_sfx_volume();',
        '''/* Stream transport is also used by looping/moving SFX. Only HPS's
     * dedicated music priority is a music mute target. */
    int music=v->vpb.priority==0x1D;
    float voice_gain = music ? 0.0f : pc_get_sfx_volume();
    static int logged_music,logged_sfx;
    if(music&&!logged_music++){fprintf(stderr,"SMB AUDIO music_gain=0 replacement_music=disabled\\n");}
    static int logged_stream;
    if(!music&&v->is_stream&&voice_gain>0&&!logged_stream++){fprintf(stderr,"SMB AUDIO streamed_sfx=enabled priority=%d\\n",v->vpb.priority);}
    if(!music&&voice_gain>0&&!logged_sfx++){fprintf(stderr,"SMB AUDIO sfx_gain=%.2f voices=enabled\\n",voice_gain);}''')
    source=source.replace('if (pc_music_stream_mix) {','if (0 && pc_music_stream_mix) {')
    source=source.replace('bool is_stream; /* true for HPS music stream voices */','bool is_stream; /* Stream transport, including SFX. */\n    bool smb_music; /* HPS provenance survives a priority change. */')
    source=source.replace('pick->is_stream = true;', 'pick->is_stream = true;pick->smb_music = true;')
    source=source.replace('if (priority == 0x1D) {\n        v->is_stream = true;', 'if (priority == 0x1D) {\n        v->smb_music=true;v->is_stream = true;')
    source=source.replace('int music=v->vpb.priority==0x1D;', 'int music=v->smb_music;')
    source=source.replace('static void render_frame(float* out) {', 'extern int smb_embed_active(void);\nstatic void render_frame(float* out) {')
    marker='\n}\n\n/* MELEE_AUDIO_DUMP='
    trace="""
    if(getenv("SMB_AUDIO_TRACE")&&smb_embed_active()) {
        static unsigned frames;double energy=0;float peak=0;
        for(int i=0;i<AX_FRAME*2;i++){energy+=out[i]*out[i];float a=fabsf(out[i]);if(a>peak)peak=a;}
        if(++frames%40==0)fprintf(stderr,"SMB AUDIO OUTPUT frame=%u rms=%.6f peak=%.6f voices=%d\\n",frames,sqrt(energy/(AX_FRAME*2)),peak,n_running);
    }
"""
    source=source.replace(marker,trace+marker)
    source=source.replace('static FILE* s_dump;', 'static FILE* s_dump;\nstatic void (*smb_audio_sink)(const float*,unsigned);\nvoid smb_embed_audio_sink(void (*sink)(const float*,unsigned)){__atomic_store_n(&smb_audio_sink,sink,__ATOMIC_RELEASE);}')
    source=source.replace('        SDL_PutAudioStreamData(stream, frame, sizeof(frame));','        void (*sink)(const float*,unsigned)=__atomic_load_n(&smb_audio_sink,__ATOMIC_ACQUIRE);\n        if(sink)sink(frame,AX_FRAME);\n        SDL_PutAudioStreamData(stream, frame, sizeof(frame));')
    source=embedded_audio_startup_gate(source)
    audio=OUT/'src/pc/audio.c';audio.write_text(source)
    audio_obj=Path(str(audio)+'.o')
    subprocess.run(plan['compiler']+['-c',str(audio),'-o',str(audio_obj)],check=True)
    plan['link']=embedded_audio_link_inputs(plan['link'],audio_obj)
    (OUT/'cached-build-plan.json').write_text(json.dumps(plan,indent=2)+'\n')
    # SM64 owns fatal hazards. Melee's stage blast planes are unrelated to
    # the height/depth of adventure courses (notably VCUTM below the castle).
    source=(OUT/'abi/src/melee/ft/ft_0D31.c').read_text()
    source='extern int smb_embed_active(void);\n#include <melee/ft/types.h>\nextern Fighter* smb_native_campaign_target(Fighter*);\n'+source
    source=source.replace('bool ftCo_800D3158(Fighter_GObj* gobj)\n{',
        'bool ftCo_800D3158(Fighter_GObj* gobj)\n{\n    if(smb_embed_active())return false;')
    compile_game('src/melee/ft/ft_0D31.c',source)
    source=(OUT/'abi/src/melee/ft/ftwalljump.c').read_text()
    # Upstream now projects approach speed too. Our wrapper already enters
    # the lane-local frame and projects pos_delta for the retail predicate.
    # Keep that projection in one place rather than projecting it twice.
    source=source.replace("                    float lx,lz;\n                    if(m3d_GetLane(fp0,&lx,&lz))\n                        wall_relative_velocity=fp0->pos_delta.x*lx+fp0->pos_delta.z*lz-wall_pos.x;\n","")
    source='#include <pc/world/m3d.h>\n'+source.replace('bool ftWallJump_8008169C(HSD_GObj* gobj)', 'bool ftWallJump_8008169C_2D(HSD_GObj* gobj)').replace('bool ftWallJump_8008169C(Fighter_GObj* gobj)', 'bool ftWallJump_8008169C_2D(Fighter_GObj* gobj)')
    source+='\n#include "melee_walljump.inc"\n'
    compile_game('src/melee/ft/ftwalljump.c',source)
    relative='src/melee/ft/ftcliffcommon.c'
    passive="src/melee/ft/kinds/ftCommon/ftCo_PassiveWall.c"
    compile_game(passive,embedded_wall_jump_drift_source((OUT/"abi"/passive).read_text()))
    compile_game(relative,embedded_ledge_spark_source((OUT/'abi'/relative).read_text()))
    source=(OUT/'abi/src/melee/ft/kinds/ftCommon/ftCo_Ottotto.c').read_text()
    source=source.replace('/* 09A410 */ static void',
        'extern int smb_native_step_down(Fighter*);\n\n/* 09A410 */ static void')
    source=source.replace('    if (fp->coll_data.env_flags & Collide_Edge && !fp->is_sandbag) {',
        '    if (fp->coll_data.env_flags & Collide_Edge && !fp->is_sandbag) {\n        if(smb_native_step_down(fp))return true;')
    compile_game('src/melee/ft/kinds/ftCommon/ftCo_Ottotto.c',source)
    relative='src/melee/ft/kinds/ftCommon/ftCo_ItemScopeStart.c'
    compile_game(relative,embedded_super_scope_charge_source((OUT/'abi'/relative).read_text()))
    # Motion bounds come from the actual pinned state tables, including mods.
    import re
    source=(OUT/'abi/src/melee/ef/eflib.c').read_text()
    for name in ('efLib_Cb_SetRotY_FromFighterDir','efLib_Cb_SetRotYZ_FromFighter'):
        source=source.replace('void '+name+'(', 'void '+name+'_2D(',1)
    source+='\n#include "melee_effect_directions.inc"\n'
    compile_game('src/melee/ef/eflib.c',source)
    source=(OUT/'abi/src/melee/ft/ftdata.c').read_text()
    table=re.search(r'MotionState\* ftData_CharacterStateTables\[Ft_Kind_Max\] = \{(.*?)\};',source,re.S)[1]
    entries=[x.strip() for x in table.split(',') if x.strip()]
    counts=','.join('0' if x=='NULL' else 'sizeof('+x+')/sizeof(MotionState)' for x in entries)
    source+='\nextern unsigned smb_native_added_motion_count(unsigned);\nunsigned smb_native_motion_count(unsigned kind){static const unsigned count[]={'+counts+'};return kind>=33&&kind<40?341+smb_native_added_motion_count(kind):kind<sizeof(count)/sizeof(count[0])?341+count[kind]:0;}\n'
    compile_game('src/melee/ft/ftdata.c',source)
    source=embedded_sonic_roll_source(embedded_tails_flight_source((OUT/'abi/src/pc/m3d_akaneia.c').read_text()))+'\nunsigned smb_native_added_motion_count(unsigned kind){return kind>=33&&kind<40?move_counts[kind-33]:0;}\n'
    compile_game('src/pc/m3d_targets.c',embedded_borrowed_team((OUT/'abi/src/pc/m3d_targets.c').read_text()))
    relative='src/pc/m3d_akaneia.c'
    compile_game(relative,embedded_inhale_walk_source(embedded_recovery_source(relative,embedded_dedede_recovery_source(source))))
    relative='src/melee/ft/ftwaitanim.c'
    compile_game(relative,embedded_dedede_idle_source((OUT/'abi'/relative).read_text()))
    relative='src/melee/ft/kinds/ftCommon/ftCo_TurnRun.c'
    compile_game(relative,embedded_dedede_brake_source((OUT/'abi'/relative).read_text()))
    # Remote actors import presentation; authored gameplay commands still run
    # only on their owner (or on a temporary native grab borrower).
    source=(OUT/'abi/src/melee/ft/ftaction.c').read_text()
    source='#include <melee/ft/types.h>\nextern int smb_native_presentation_only(Fighter*);\nextern int smb_native_presentation_command(unsigned);\n'+source
    for pointer,actor,table in [('ftCommand','fighter_gobj','ftAction_803C06E8'),('cmd','gobj','ftAction_803C07AC')]:
        prefix='if (Command_Execute('+pointer+', eventCode) == false) {'
        replacement='if(smb_native_presentation_only(fp)&&eventCode==9){'+pointer+'->x8.u++;} else '+prefix
        source=source.replace(prefix,replacement,1)
        call=table+'[eventCode]('+actor+', '+pointer+');'
        guarded='if(eventCode>=ARRAY_SIZE('+table+')){'+pointer+'->x8.u=NULL;} else if(smb_native_presentation_only(fp)&&!smb_native_presentation_command(eventCode)){'+pointer+'->x8.u+=ftAction_803C0870[eventCode];}else '+call
        source=source.replace(call,guarded,1)
    source=source.replace('if (!Command_Execute(cmd, id)) {','if(smb_native_presentation_only(fp)&&id==9){cmd->x8.u++;} else if (!Command_Execute(cmd, id)) {',1)
    compile_game('src/melee/ft/ftaction.c',source)
    source=(OUT/'abi/src/melee/ft/ftanim.c').read_text()
    source='#include <melee/ft/types.h>\nextern int smb_native_presentation_only(Fighter*);\n'+source
    source=source.replace('    ftCo_800DB500(gobj);','    if(!smb_native_presentation_only(fp))ftCo_800DB500(gobj);')
    compile_game('src/melee/ft/ftanim.c',source)
    source=(OUT/'abi/src/melee/ft/ftlib.c').read_text()
    source='#include <melee/ft/types.h>\nextern int smb_native_remote_controlled(Fighter*);\n'+source
    source=source.replace('bool ftLib_IsSamePlayer(HSD_GObj* gobj0, HSD_GObj* gobj1)\n{','bool ftLib_IsSamePlayer(HSD_GObj* gobj0, HSD_GObj* gobj1)\n{\n    if((gobj0&&smb_native_remote_controlled(GET_FIGHTER(gobj0)))||(gobj1&&smb_native_remote_controlled(GET_FIGHTER(gobj1))))return true;')
    compile_game('src/melee/ft/ftlib.c',source)
    # Rename audio definitions, keeping their nested call sites routed through
    # the capture wrappers so local native channel/stop ordering is preserved.
    audio_sources={
        'src/melee/ft/ft_0877.c':['ft_PlaySFX'],
        'src/melee/ft/ft_0881.c':['ft_800881D8','ft_80088328','ft_80088478','ft_80088510','ft_800885A8','ft_80088640','ftCo_800886D8','ft_80088770','ft_800887CC','ft_80088828','ft_80088884','ft_800888E0','ft_8008893C','ft_80088998','ft_80088A50','ft_80088C5C'],
        'src/melee/it/item.c':['Item_8026AE84','Item_8026AF0C','Item_8026AFA0','Item_8026B034','Item_8026B074'],
        'src/melee/lb/lbaudio_ax.c':['lbAudioAx_800263E8'],
    }
    for relative,names in audio_sources.items():
        source=(OUT/'abi'/relative).read_text()
        for name in names:
            pattern=r'(?m)^([A-Za-z_][A-Za-z0-9_ \t*]*\s)'+name+r'(\s*\()'
            source,count=re.subn(pattern,lambda m:m[1]+'smb_audio_orig_'+name+m[2],source)
            if not count:raise RuntimeError('Missing native audio definition '+name)
        if relative.endswith('/item.c'):
            source='#include <melee/it/types.h>\nextern void smb_native_audio_item_retire(Item*);\n'+source
            needle='    HSD_ObjFree(&item_alloc_data, item_data);'
            if needle not in source:raise RuntimeError('Missing item audio retirement boundary')
            source=source.replace(needle,'    smb_native_audio_item_retire(item_data);\n'+needle)
        compile_game(relative,source)
    compile_game('src/melee/ft/ftcoll.c',royale_turbo_source((OUT/'abi/src/melee/ft/ftcoll.c').read_text()))
    source=(OUT/'abi/src/melee/ft/fighter.c').read_text()
    source='#include <melee/ft/types.h>\nextern void smb_native_damage_applied(Fighter*,float);\nextern void smb_native_damage_reset(Fighter*);\n'+source
    boundary='    fp->x8_spawnNum = Fighter_NewSpawn_80068E40();'
    if source.count(boundary)!=1:raise RuntimeError('Missing native damage reset boundary')
    source=source.replace(boundary,boundary+'\n    smb_native_damage_reset(fp);')
    boundary='        fp->dmg.x1830_percent += damage_amount;'
    if source.count(boundary)!=1:raise RuntimeError('Missing actual native damage boundary')
    source=source.replace(boundary,'        if(fp->x221D_b6 && damage_amount>0)return;\n        smb_native_damage_applied(fp,damage_amount);\n'+boundary)
    source='#include <melee/ft/types.h>\nextern void smb_native_slide_velocity(Fighter*);\nextern int smb_native_travel_physics(Fighter*);\nextern void smb_native_water_physics(Fighter*);\nextern int smb_native_remote_controlled(Fighter*);\n'+source
    source=source.replace('        if (fp->phys_cb) {','        if (!smb_native_travel_physics(fp) && fp->phys_cb) {')
    source='#include <melee/ft/types.h>\nextern int smb_native_water_before_input(Fighter*);\n'+source
    source=source.replace('            if (fp->input_cb) {','            if (!smb_native_water_before_input(fp) && fp->input_cb) {')
    source=source.replace('    ftCo_800D3158(gobj);','    smb_native_slide_velocity(fp);\n    ftCo_800D3158(gobj);')
    source=embedded_slide_air_source(source.replace('            fp->phys_cb(gobj);','            fp->phys_cb(gobj);\n            smb_native_water_physics(fp);'))
    source=source.replace('    m3d_EnterLocal(fp);\n    Fighter_procUpdate2D(gobj);','    if(smb_native_remote_controlled(fp))return;\n    m3d_EnterLocal(fp);\n    Fighter_procUpdate2D(gobj);')
    source=source.replace('    m3d_EnterLocal(fp);\n    Fighter_procMap2D(gobj);','    if(smb_native_remote_controlled(fp))return;\n    m3d_EnterLocal(fp);\n    Fighter_procMap2D(gobj);')
    for name in ('Fighter_procGrabColl','Fighter_procAttackColl','Fighter_procCpu','Fighter_procCamera','Fighter_procHitlag','Fighter_procInput','Fighter_procCollResolve'):
        source=source.replace('void '+name+'(Fighter_GObj* gobj)\n{','void '+name+'(Fighter_GObj* gobj)\n{\n    if(smb_native_remote_controlled(GET_FIGHTER(gobj)))return;')
    source='#include <melee/ft/types.h>\nextern void smb_native_remote_anim(HSD_GObj*);\n'+source
    boundary='void Fighter_procAnim(Fighter_GObj* gobj)\n{'
    if boundary not in source:raise RuntimeError('Missing proxy animation boundary')
    source=source.replace(boundary,boundary+'\n    if(smb_native_remote_controlled(GET_FIGHTER(gobj))){smb_native_remote_anim(gobj);return;}')
    boundary='        fp->dmg.x18F0 += arg1;'
    if source.count(boundary)!=1:raise RuntimeError('Missing native item healing boundary')
    source=source.replace(boundary,"        extern void smb_royale_item_heal(Fighter*,int);\n        smb_royale_item_heal(fp,arg1);\n"+boundary)
    compile_game('src/melee/ft/fighter.c',source)
    # Sleeping result actors may precede the live partner on rematch.
    relative='src/melee/ft/kinds/ftCommon/ftCo_0A01.c'
    source=(OUT/'abi'/relative).read_text()
    compile_game(relative,source.replace('if (cur_fp->is_sleeping) {\n                        return NULL;\n                    }','if (cur_fp->is_sleeping || (fp->kind == Ft_Kind_Nana && cur_fp->kind != Ft_Kind_Popo)) continue;').replace('temp_r3_2 = ftCo_800A589C(arg0);','temp_r3_2 = ftCo_800A589C(arg0);\n        if (!temp_r3_2) temp_r3_2 = arg0;'))
    # Keep the leading edge of native object slabs away from arena list links.
    relative='src/sysdolphin/baselib/objalloc.c'
    source=(OUT/'abi'/relative).read_text()
    compile_game(relative,source.replace('pool_start = HSD_MemAlloc(pool_size);','pool_start = HSD_MemAlloc(pool_size+256); if(pool_start)pool_start+=256;'))
    relative='src/sysdolphin/baselib/shadow.c'
    compile_game(relative,embedded_shadow_source((OUT/'abi'/relative).read_text()))
    relative='src/melee/it/kinds/itmewtwoshadowball.c'
    compile_game(relative,embedded_shadow_ball_source((OUT/'abi'/relative).read_text()))
    relative='src/melee/it/kinds/itgamewatchchef.c'
    compile_game(relative,embedded_chef_source((OUT/'abi'/relative).read_text()))
    relative='src/melee/it/kinds/itseakchain.c'
    compile_game(relative,embedded_sheik_chain_source((OUT/'abi'/relative).read_text()))
    relative='src/pc/m3d_items.c'
    compile_game(relative,embedded_charizard_articles_source((OUT/'abi'/relative).read_text()))
    relative='src/melee/ef/efasync.c'
    compile_game(relative,embedded_attachment_facing_source(embedded_charizard_smoke_source((OUT/'abi'/relative).read_text())))
    relative='src/melee/ef/efalt.c'
    compile_game(relative,embedded_kirby_inhale_effect_source((OUT/'abi'/relative).read_text()))
    relative='src/melee/ef/efsync.c'
    compile_game(relative,embedded_egg_effect_source((OUT/'abi'/relative).read_text()))
    relative='src/melee/it/kinds/itpikachutjoltair.c'
    compile_game(relative,embedded_thunder_jolt_source((OUT/'abi'/relative).read_text()))
    relative='src/melee/it/kinds/itpikachutjoltground.c'
    compile_game(relative,embedded_thunder_jolt_collision_source((OUT/'abi'/relative).read_text()))
    relative='src/sysdolphin/baselib/generator.c'
    compile_game(relative,embedded_charizard_particle_bank_source((OUT/'abi'/relative).read_text()))
    relative='src/pc/m3d_effects.c'
    compile_game(relative,embedded_particle_owner_source(embedded_charizard_custom_smoke_source((OUT/'abi'/relative).read_text())))
    relative='src/melee/lb/lb_00F9.c'
    compile_game(relative,embedded_cape_solver_source((OUT/'abi'/relative).read_text()))
    if not os.environ.get('SMB_SKIP_GPU_BUILD'):subprocess.run([sys.executable,str(HERE/'build_compositor.py')],check=True)
    exports=['init','step','shutdown','render','world','contact','impact','health','actor_state','actor_environment','actor_wind','actor_deck','actor_stars','podium_positions','homing','item_hit','actor_world_hit','actor_world_ko','actor_damage','ledge','wall','support','stair','camera','celebrate','hold','npc','npc_wait','encounter','npc_ko','npc_configure','npc_add','remote','remote_articles','campaign_snapshot','campaign_remote','campaign_release','net_snapshot','net_hits','net_event','sounds','remote_sounds','audio_enabled','grab_begin','grab_present','grab_snapshot','grab_mash','grab_input','grab_end','grab_cancel_all','audio_sink','switch','costumes','powerups']
    exports+=['presentation_heading','crush','slide_profile','scenery_impact','recovery_heart','pause_audio','mirror_supported']
    (OUT/'exports.txt').write_text(''.join('_smb_embed_'+name+'\n' for name in exports))
    subprocess.run([sys.executable,str(HERE/'relink_embedded.py')],check=True)
    subprocess.run([sys.executable,str(HERE/'prepare_sm64_host.py')],check=True)
    from build_host import build as build_host
    build_host()
    pin_path=OUT/'source-pin.json';pin=json.loads(pin_path.read_text())
    pin.update(scope='Single-process native rendering, live SM64 collision and adventure bridge',protocol=14,
        host_sha256=hashlib.sha256((ROOT/('work/sm64ex-source/build/us_melee_bridge_windows/sm64.us.f3dex2e.exe' if plan.get('target')=='windows' else 'work/sm64ex-source/build/us_melee_bridge/sm64.us.f3dex2e')).read_bytes()).hexdigest(),
        adapter_sources={p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in HERE.iterdir() if p.suffix in ('.c','.cpp','.h','.inc','.m')})
    pin['gpu_patched_sources']=['window.cpp','gfx/recording.cpp','gx/shader.cpp','gx/pipeline.cpp','gx/gx.cpp','gx/command_processor.cpp']
    pin['private_gpu_libraries']={name:hashlib.sha256((OUT/'pinned-link-inputs/extern/aurora'/name).read_bytes()).hexdigest()
        for name in ('libaurora_gx.a','libaurora_core.a')}
    pin['integration_build_scripts']={name:hashlib.sha256((HERE/name).read_bytes()).hexdigest()
        for name in ('build_adventure.py','build_compositor.py','relink_embedded.py','prepare_sm64_host.py','build_selection_art.py')}
    pin['launch_scripts']={name:hashlib.sha256((HERE/name).read_bytes()).hexdigest()
        for name in ('play_embedded.py','choose_character.py')}
    pin_path.write_text(json.dumps(pin,indent=2)+'\n')

if __name__=='__main__':build()
