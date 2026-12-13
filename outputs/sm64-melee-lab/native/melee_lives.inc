/* The same native stock artwork used by Melee's HUD, in SM64's lives slot. */
#include <sysdolphin/baselib/mobj.h>
#include <sysdolphin/baselib/gobjplink.h>
#include <sysdolphin/baselib/aobj.h>
#include <melee/lb/lbspdisplay.h>
#include <sysdolphin/baselib/tobj.h>
#include "sm64_bowser_portrait.inc"
#include "melee_bowser_emblem.inc"

static void smb_render_stock_icon(HSD_GObj* icon,HSD_JObj* face,
                                  float left,float top,float aspect) {
    static HSD_CObj* camera;
    if(!camera) {
        camera=HSD_CObjAlloc();
        Vec3 eye={0,0,100},target={0,0,0};
        HSD_CObjSetEyePosition(camera,&eye);HSD_CObjSetInterest(camera,&target);
        HSD_CObjSetNear(camera,1);HSD_CObjSetFar(camera,200);
        HSD_CObjSetOrtho(camera,1.2f,-1.2f,-1.2f,1.2f);
    }
    Vec3 origin={0,0,0};
    HSD_JObjSetTranslate(icon->hsd_obj,&origin);HSD_JObjSetTranslate(face,&origin);
    HSD_JObjClearFlags(face,JOBJ_HIDDEN);
    float width=32.f*((4.f/3.f)/aspect);
    unsigned x=(unsigned)floorf(left),y=(unsigned)floorf(top);
    unsigned right=(unsigned)ceilf(left+width),bottom=y+32;
    HSD_CObjSetViewportfx4(camera,x,right,y,bottom);
    camera->scissor=(Scissor){x,right,y,bottom};
    if(HSD_CObjSetCurrent(camera)) {
        smb_native_hud_rendering=1;HSD_StateInvalidate(-1);HSD_StateInitTev();
        GXSetViewport(left,top,width,32,0,0);GXSetScissor(x,y,right-x,bottom-y);
        for(int pass=0;pass<3;pass++){HSD_GObj_804D7814=icon;icon->render_cb(icon,pass);}
        smb_native_hud_rendering=0;HSD_CObjEndCurrent();
    }
}

static void smb_set_bowser_emblem(HSD_GObj* object) {
    static HSD_ImageDesc image;
    HSD_MObj* material=((HSD_JObj*)object->hsd_obj)->child->u.dobj->mobj;
    HSD_TObj* texture=material->tobj;
    if(texture->imagedesc==&image)return;
    HSD_TObjRemoveAnim(texture);
    image.width=80;image.height=64;
    image.format=GX_TF_RGBA8;
    DP_SET(image.image_ptr,smb_bowser_emblem_pixels);
    texture->imagedesc=&image;
    texture->tlut=NULL;
    material->mat->diffuse=(GXColor){226,112,84,255};
    material->mat->alpha=.43f;
}

static void smb_draw_bowser_stock_icon(float aspect,unsigned row) {
    static HSD_GObj* icon;
    static HSD_JObj* face;
    static HSD_ImageDesc image;
    if(!icon) {
        icon=ifStock_802F96D0(CKind_Koopa,0,0,0);
        m3d_HudStock(icon->hsd_obj);
        lb_80011E24(icon->hsd_obj,&face,1,-1);
        HSD_TObj* texture=face->u.dobj->mobj->tobj;
        HSD_TObjRemoveAnim(texture);
        image.width=image.height=32;
        image.format=GX_TF_RGBA8;
        DP_SET(image.image_ptr,smb_bowser_stock_pixels);
        texture->imagedesc=&image;
        texture->tlut=NULL;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB BOWSER STOCK ICON native_stock=1\n");
    }
    float sx=(4.f/3.f)/aspect;
    float bottom=53.f;
    if(row)bottom+=49.f+25.f*(row-1);
    smb_render_stock_icon(icon,face,320.f+(640.f*.845f-320.f-16.f)*sx,
                          480.f-2.f*bottom-16.f,aspect);
}

static void smb_draw_lives_icon(float aspect) {
    static HSD_GObj* icon;static HSD_JObj* face;
    static int character=-1,costume=-1;static float previous=-1;
    if(character!=Player_GetPlayerCharacter(0)||costume!=Player_GetCostumeId(0)) {
        if(icon)HSD_GObjFree(icon);icon=NULL;face=NULL;previous=-1;
        character=Player_GetPlayerCharacter(0);costume=Player_GetCostumeId(0);
    }
    if(!icon) {
        icon=ifStock_802F96D0(Player_GetPlayerCharacter(0),Player_GetCostumeId(0),0,0);
        m3d_HudStock(icon->hsd_obj);lb_80011E24(icon->hsd_obj,&face,1,-1);
    }
    float frame=m3d_HudStockFrame(0);
    if(previous!=frame) {
        HSD_TObjReqAnimAll(face->u.dobj->mobj->tobj,frame);
        HSD_AObjSetRate(face->u.dobj->mobj->tobj->aobj,0);HSD_JObjAnimAll(icon->hsd_obj);
        previous=frame;fprintf(stderr,"SMB LIVES ICON character=%d frame=%.0f native_stock=1\n",Player_GetPlayerCharacter(0),frame);
    }
    smb_render_stock_icon(icon,face,44.f*((4.f/3.f)/aspect),30.f,aspect);
}
