#include <melee/ft/ftmetal.h>
#include <melee/ft/ft_0C88.h>
#include <melee/ft/ft_081B.h>
#include <melee/ft/ftchangeparam.h>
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
/* Each Royale item uses its owner's Melee timer. Adventure's Mario
 * proxy is never authoritative for the fighter in seat zero here. */
void smb_native_powerups(void) {
    static unsigned managed[2],spawn[2];
    if(smb_battle.active){managed[0]=managed[1]=0;return;}
    for(unsigned sub=0;sub<2;sub++) {
        HSD_GObj* object=Player_GetEntityAtIndex(0,sub);if(!object)continue;
        Fighter* fp=object->user_data;
        if(spawn[sub]!=fp->x8_spawnNum){managed[sub]=0;spawn[sub]=fp->x8_spawnNum;}
        /* A native pickup owns its timer independently of the world cap. */
        unsigned previous=managed[sub];managed[sub]=smb_cap_flags;
        int metal=(smb_cap_flags&1)!=0,cloak=(smb_cap_flags&2)!=0;
        int was_metal=fp->is_metal,was_cloak=fp->x2226_b4;
        /* SM64's timer is authoritative: native damage and timers cannot
         * prematurely consume a world cap. Native rendering/physics still run. */
        if(metal) {
            ftCo_800C8348(object,4,1000000);
            if(!was_metal) {
                /* Metal Box pickup rebuilds the fighter's attributes after
                 * setting the metal state. Refreshing the timer alone
                 * leaves the original gravity, jump height and weight. */
                ftCo_800D105C(object);
                ft_80081C88(object,fp->x34_scale.y);
                smb_native_apply_attributes(fp,1);
            }
        } else if((previous&1)&&was_metal&&fp->metal_timer<=4&&!fp->is_always_metal) {
            ftCo_800C8540(object);
            smb_native_apply_attributes(fp,1);
        }
        if(cloak)ftCo_800C88D4(object,4,false);
        else if((previous&2)&&was_cloak&&fp->x2030<=4)ftCo_800C8A64(object);
        if(was_metal!=fp->is_metal||was_cloak!=fp->x2226_b4)fprintf(stderr,"SMB POWERUP kind=%d sub=%u metal=%d cloak=%d native_metal=%d native_cloak=%d\n",fp->kind,sub,metal,cloak,fp->is_metal,fp->x2226_b4);
    }
}

/* Keep Melee's authored metal material and cloaking/refraction renderer.
 * Do not substitute a translucent version of the normal costume. */
int smb_native_cap_translucent(HSD_GObj* object) {(void)object;return 0;}
void smb_native_cap_render(HSD_GObj* object,int begin) {(void)object;(void)begin;}
