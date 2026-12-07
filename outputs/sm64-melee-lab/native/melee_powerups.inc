#include <melee/ft/ftmetal.h>
#include <melee/ft/ft_0C88.h>
static unsigned smb_cap_flags;
int smb_embed_cloak_active(void) {
    for(unsigned seat=0;seat<19;seat++)for(unsigned sub=0;sub<2;sub++){
        HSD_GObj* object=Player_GetEntityAtIndex(seat,sub);
        if(object&&!((Fighter*)object->user_data)->is_sleeping&&((Fighter*)object->user_data)->x2226_b5)return 1;
    }return 0;
}
int smb_embed_powerups(unsigned flags) {
    smb_cap_flags=flags;return 0;
}
void smb_native_powerups(void) {
    for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* object=Player_GetEntityAtIndex(0,sub);if(!object)continue;
        Fighter* fp=object->user_data;
        int metal=(smb_cap_flags&1)!=0,cloak=(smb_cap_flags&2)!=0;
        int was_metal=fp->is_metal,was_cloak=fp->x2226_b4;
        /* SM64's timer is authoritative: native damage and timers cannot
         * prematurely consume a world cap. Native rendering/physics still run. */
        if(metal)ftCo_800C8348(object,4,1000000);
        else if(was_metal)ftCo_800C8540(object);
        if(cloak)ftCo_800C88D4(object,4,false);
        else if(was_cloak)ftCo_800C8A64(object);
        if(was_metal!=metal||was_cloak!=cloak)fprintf(stderr,"SMB POWERUP kind=%d sub=%u metal=%d cloak=%d native_metal=%d native_cloak=%d\n",fp->kind,sub,metal,cloak,fp->is_metal,fp->x2226_b4);
    }
}

/* Keep Melee's authored metal material and cloaking/refraction renderer.
 * Do not substitute a translucent version of the normal costume. */
int smb_native_cap_translucent(HSD_GObj* object) {(void)object;return 0;}
void smb_native_cap_render(HSD_GObj* object,int begin) {(void)object;(void)begin;}
