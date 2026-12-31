/* Local battle director. Positions stored in Melee units (ten world units).
 * Simulation runs at 60 Hz. Storm, spawns and stamina use the host's 30 Hz. */
#define R_COUNT SMB_ROYALE_SEATS
static SDL_GameController* rpad[4];
static int royale_route_sent;
static float r_route_phase;

static unsigned royale_scene;
static int r_playing(void){return royale.state>=R_INTRO&&royale.state<=R_END;}
int smb_royale_no_course_stars(void){
    return royale.state!=R_OFF&&royale.mode==R_COURSE;
}
/* Catch both authored objects and rewards created halfway through a match
 * before their first behavior tick can take camera or time-stop control. */
static int r_block_star(struct Object* oStar){
    if(!smb_royale_no_course_stars())return 0;
    const void* b=oStar->behavior;
    if(b!=segmented_to_virtual(bhvStar)&&b!=segmented_to_virtual(bhvSpawnedStar)&&
       b!=segmented_to_virtual(bhvStarSpawnCoordinates)&&b!=segmented_to_virtual(bhvGrandStar)&&
       b!=segmented_to_virtual(bhvUkikiCageStar)&&b!=segmented_to_virtual(bhvRedCoinStarMarker)&&
       !(oStar->oInteractType&INTERACT_STAR_OR_KEY))return 0;
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB COURSE suppressed star tick=%u\n",royale.tick);
    oStar->oInteractType=0;oStar->oIntangibleTimer=-1;
    oStar->header.gfx.node.flags&=~GRAPH_RENDER_ACTIVE;
    oStar->activeFlags=ACTIVE_FLAG_DEACTIVATED;
    return 1;
}
static unsigned r_level(void) {
    static const unsigned arena[]={LEVEL_BOWSER_1,LEVEL_BOWSER_2,LEVEL_BOWSER_3};
    return royale.mode?arena[royale.map%3]:(royale.map==15?LEVEL_CASTLE_GROUNDS:stage_starts[3+royale.map%15].level);
}
int royale_local_available(void) {
#ifdef SMB_COOP_CAMPAIGN
    for(int i=1;i<16;i++)if(gNetworkPlayers[i].connected)return 0;
#endif
    return 1;
}
int smb_local_pad_owner(SDL_JoystickID id){
    if(!(royale.people&14)&&!adventure_party.count)return -1;
    for(int i=0;i<4;i++)if(rpad[i]&&SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(rpad[i]))==id)return i;
    return -1;
}
int royale_port(SDL_JoystickID id,int join) {
    int free_port=-1;
    for(int i=0;i<4;i++){
        if(rpad[i]&&!SDL_GameControllerGetAttached(rpad[i])){
            SDL_GameControllerClose(rpad[i]);rpad[i]=NULL;
            if(i&&!royale.state)royale.people&=~(1u<<i);
        }
        if(rpad[i]&&SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(rpad[i]))==id)return i;
        if(!rpad[i]&&free_port<0)free_port=i;
    }
    if(join&&free_port>=0)for(int i=0;i<SDL_NumJoysticks();i++)
        if(SDL_IsGameController(i)&&SDL_JoystickGetDeviceInstanceID(i)==id){
            if(!(rpad[free_port]=SDL_GameControllerOpen(i)))return -1;
            royale.people|=1u<<free_port;return free_port;
        }
    return -1;
}
void royale_release_ports(void){
    for(int i=0;i<4;i++)if(rpad[i]){SDL_GameControllerClose(rpad[i]);rpad[i]=NULL;}
    royale.people=1;
}
SDL_GameController* royale_controller(unsigned port){
    return port<4?rpad[port]:NULL;
}
static float r_axis(int a){return abs(a)<5800?0:fminf(1,fmaxf(-1,a/32767.f));}
static int r_button(unsigned i,int b){return i<4&&rpad[i]&&SDL_GameControllerGetButton(rpad[i],b);}
static void r_input(unsigned i,SmbInput* c) {
    SDL_GameController* pad=rpad[i];
    if(pad) {
        c->stick_x=r_axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX));
        c->stick_y=-r_axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY));
        c->look_x=r_axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_RIGHTX));
        c->look_y=-r_axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_RIGHTY));
        if(r_button(i,SDL_CONTROLLER_BUTTON_A))c->buttons|=0x100;
        if(r_button(i,SDL_CONTROLLER_BUTTON_B))c->buttons|=0x200;
        if(r_button(i,SDL_CONTROLLER_BUTTON_X)||r_button(i,SDL_CONTROLLER_BUTTON_Y))c->buttons|=0x400;
        if(r_button(i,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))c->buttons|=0x10;
        if(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>9500||
           SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>9500)c->buttons|=0x20;
    }
    if(i==0) {
        const Uint8* k=SDL_GetKeyboardState(NULL);unsigned held=smb_host_keyboard_buttons();
        int dx=k[SDL_SCANCODE_D]-k[SDL_SCANCODE_A],dy=k[SDL_SCANCODE_W]-k[SDL_SCANCODE_S];
        if(dx||dy){c->stick_x=dx;c->stick_y=dy;}
        if(held&A_BUTTON)c->buttons|=0x400;
        if(held&B_BUTTON)c->buttons|=0x100;
        if(held&Z_TRIG)c->buttons|=0x200;
        if(held&R_TRIG)c->buttons|=0x20;
        if(held&L_TRIG)c->buttons|=0x10;
        if(k[SDL_SCANCODE_Q])c->buttons|=8;
        if(k[SDL_SCANCODE_E])c->buttons|=64;
    }
}
/* Match Adventure's vertical attack selectors without consuming the
 * stick's depth component during ordinary movement. */
static void r_attack_direction(unsigned i,SmbInput* c){
    if(!(c->buttons&0x300)||(c->buttons&0x48))return;
    int dir=r_button(i,SDL_CONTROLLER_BUTTON_DPAD_UP)-r_button(i,SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    if(!dir&&fabsf(c->stick_y)>.5f&&fabsf(c->stick_y)>=fabsf(c->stick_x))dir=c->stick_y>0?1:-1;
    if(dir)c->buttons|=dir>0?8:64;
}
static unsigned r_start_held;
static int r_start_pressed(void){
    royale_port(-1,0);
    for(int slot=0;slot<4;slot++)if((royale.people&(1u<<slot))&&!rpad[slot]){
        for(int j=0;j<SDL_NumJoysticks();j++){
            SDL_JoystickID id=SDL_JoystickGetDeviceInstanceID(j);
            if(id<0||!SDL_IsGameController(j)||royale_port(id,0)>=0)continue;
            if((rpad[slot]=SDL_GameControllerOpen(j)))break;
        }
    }
    unsigned held=SDL_GetKeyboardState(NULL)[SDL_SCANCODE_RETURN]?16:0;
    for(unsigned i=0;i<4;i++)if((royale.people&(1u<<i))&&r_button(i,SDL_CONTROLLER_BUTTON_START)&&
        !r_button(i,SDL_CONTROLLER_BUTTON_BACK))held|=1u<<i;
    unsigned edge=held&~r_start_held;r_start_held=held;
    return edge&&royale_local_available();
}
static void smb_guest_inputs(int frozen){
    if(!embedded_guests)return;
    royale_port(-1,0);
    /* Restore a disconnected guest to the same fighter on Start. */
    if(!frozen&&frames%15==0){
        for(unsigned i=0;i<adventure_party.count;i++){
            unsigned slot=adventure_party.port[i];
            if(slot==0||slot>=4||rpad[slot])continue;
            int primary=smb_controller_choose(0);
            for(int j=0;j<SDL_NumJoysticks();j++){
                if(j==primary||!SDL_IsGameController(j)||royale_port(SDL_JoystickGetDeviceInstanceID(j),0)>=0)continue;
                SDL_GameController* next=SDL_GameControllerOpen(j);
                if(!next)continue;
                if(SDL_GameControllerGetButton(next,SDL_CONTROLLER_BUTTON_START)){
                    rpad[slot]=next;royale.people|=1u<<slot;break;
                }
                SDL_GameControllerClose(next);
            }
        }
    }
    memset(adventure_party.pad,0,sizeof adventure_party.pad);
    for(unsigned i=0;i<adventure_party.count;i++){
        unsigned port=adventure_party.port[i];
        if(frozen||!port||port>=4)continue;
#if SDL_VERSION_ATLEAST(2,0,14)
        int test=getenv("SMB_SMOKE")&&getenv("SMB_LOCAL_TEST");
        if(test&&rpad[port]){
            SDL_Joystick* stick=SDL_GameControllerGetJoystick(rpad[port]);
            SDL_JoystickSetVirtualAxis(stick,port==2?1:0,frames>=60&&frames<85?(port==3?-31000:31000):0);
            SDL_JoystickSetVirtualButton(stick,SDL_CONTROLLER_BUTTON_X,frames==100);
            SDL_GameControllerUpdate();
        }
#endif
        r_input(port,&adventure_party.pad[i]);
        if(getenv("SMB_SMOKE")&&(frames==70||frames==100))
            fprintf(stderr,"SMB LOCAL INPUT frame=%u port=%u pad=%d x=%.1f y=%.1f buttons=%x\n",
                frames,port,!!rpad[port],adventure_party.pad[i].stick_x,adventure_party.pad[i].stick_y,adventure_party.pad[i].buttons);
    }
    embedded_guests(&adventure_party);
}
static int r_floor(float x,float z,float y,float tolerance,float* out) {
    struct Surface* floor=NULL;
    float h=find_floor(x,y+240,z,&floor);
    if(!floor||floor->type==SURFACE_BURNING||floor->type==SURFACE_INSTANT_QUICKSAND||
        floor->type==SURFACE_INSTANT_MOVING_QUICKSAND||floor->type==SURFACE_DEEP_QUICKSAND||
        floor->type==SURFACE_VERTICAL_WIND||floor->type==SURFACE_WARP||floor->normal.y<.77f||
        floor->type==SURFACE_DEATH_PLANE||fabsf(h-y)>tolerance)return 0;
    int room=0;
    return smb_npc_safe_floor(x,z,h,0,20,out,&room);
}
/* Course waypoints are sampled from the loaded area's own collision.
 * Link clear, walkable sections and short jumps, retaining height indoors. */
#define R_NODES 3000
typedef struct {float p[3];int group,edges,next[20],land,wet,room;} RNode;
static RNode r_nodes[R_NODES];
static int r_size,r_group,r_queue[R_NODES],r_parent[R_NODES];
static float r_dist(const float* a,const float* b){float x=a[0]-b[0],z=a[2]-b[2];return sqrtf(x*x+z*z);}
static int r_clear(const float* a,const float* b){
    float u[]={10*a[0],10*a[1]+90,10*a[2]},v[]={10*b[0],10*b[1]+90,10*b[2]};
    return smb_ttm_stream_ray(u,v)>.98f;
}
static void r_sample(float x,float z,float y,float tolerance){
    float v[3],q[3];
    if(r_size>=R_NODES||!r_floor(x,z,y,tolerance,v)||fabsf(v[1])>790||
       find_poison_gas_level(x,z)>10*v[1])return;
    for(int i=0;i<r_size;i++){
        float* p=r_nodes[i].p;
        if(fabsf(v[0]-p[0])<10&&fabsf(v[2]-p[2])<10&&fabsf(v[1]-p[1])<12)return;
    }
    RNode* n=&r_nodes[r_size++];memcpy(n->p,v,sizeof v);
    n->group=n->edges=0;
    struct Surface* ground=NULL;find_floor(x,v[1]*10+60,z,&ground);
    n->room=ground?ground->room:0;
    float water=find_water_level(x,z);
    n->wet=water>10*v[1]+100;
    struct Surface* roof=NULL;float h=find_ceil(x,v[1]*10+10,z,&roof);
    n->land=!roof||h-v[1]*10>340;
    for(int k=0;k<4&&n->land;k++)
        n->land=r_floor(x+(k<2?k?100:-100:0),z+(k>=2?k==2?100:-100:0),v[1]*10,60,q);
    if(!n->wet)return;
    /* Real water columns, including passages with a low roof. Keep a
     * submerged start clear of both the surface and the pad above it. */
    n->land=0;
    float top=fminf(water,roof?h:water)-500;
    if(top<10*v[1]+30)return;
    int room=0;
    if(smb_npc_safe_water(x,z,top,0,q,&room)){
        /* Tunnels remain navigable, but keep countdown cameras out of
         * submerged ceilings. Prefer open water with room to dive. */
        n->land=top>=water-501&&top-v[1]*10>=110;
        memcpy(n->p,q,sizeof q);n->room=room;
    }
}
static int r_nearest(const float* p){
    int best=-1;float score=1e8f;
    for(int i=0;i<r_size;i++)if(r_nodes[i].group==r_group){
        float* v=r_nodes[i].p;
        float dy=fabsf(p[1]-v[1])*1.7f,dx=p[0]-v[0],dz=p[2]-v[2];
        if(dy>=score||dx*dx+dz*dz>=(score-dy)*(score-dy))continue;
        float d=sqrtf(dx*dx+dz*dz)+dy;
        if(d<score){best=i;score=d;}
    }
    return best;
}
static float r_door_test[2];
static int r_course_positions(void){
    extern s32 gNumStaticSurfaces;
    for(int x=-7800;x<7900;x+=300)for(int z=-7800;z<7900;z+=300)r_sample(x,z,7800,15800);
    /* Centroids recover smaller shelves and paths beneath overhangs. */
    for(int i=0;i<gNumStaticSurfaces;i++){
#ifdef SMB_COOP_CAMPAIGN
        struct Surface* s=smb_coop_surface(i);
#else
        struct Surface* s=&sSurfacePool[i];
#endif
        if(!s||s->normal.y<.77f)continue;
        /* The lowest real floor can be far below the largest connected
         * path or a submerged spawn. Count the whole loaded course. */
        if(s->type!=SURFACE_DEATH_PLANE&&s->type!=SURFACE_VERTICAL_WIND&&s->type!=SURFACE_CAMERA_BOUNDARY)
            royale.low=fminf(royale.low,.1f*fminf(s->vertex1[1],fminf(s->vertex2[1],s->vertex3[1]))-130);
        float v[3];for(int k=0;k<3;k++)v[k]=(s->vertex1[k]+s->vertex2[k]+s->vertex3[k])/3.f;
        r_sample(v[0],v[2],v[1],30);
    }
    /* Put a waypoint on each side of ordinary in-area doors. Never
     * follow a warp door into a different area or into Peach's Castle. */
    int portals[64][2],portal_count=0;
    if(gCurrLevelNum!=LEVEL_CASTLE_GROUNDS)for(int j=0;j<OBJECT_POOL_CAPACITY&&portal_count<64;j++){
        struct Object* door=&gObjectPool[j];
        if(!(door->activeFlags&ACTIVE_FLAG_ACTIVE)||door->behavior!=segmented_to_virtual(bhvDoor))continue;
        int nodes[2]={-1,-1};
        for(int side=0;side<2;side++){
            float d=side?185:-185;
            float x=door->oPosX+d*sins(door->oMoveAngleYaw),z=door->oPosZ+d*coss(door->oMoveAngleYaw);
            r_sample(x,z,door->oPosY,65);
            float error=16;
            for(int k=0;k<r_size;k++){
                float* v=r_nodes[k].p;
                float dist=hypotf(v[0]-x*.1f,v[2]-z*.1f)+fabsf(v[1]-door->oPosY*.1f);
                if(dist<error){nodes[side]=k;error=dist;}
            }
        }
        if(nodes[0]>=0&&nodes[1]>=0&&nodes[0]!=nodes[1]){
            memcpy(portals[portal_count++],nodes,sizeof nodes);
        }
    }
    for(int j=0;j<portal_count;j++){
        int a=portals[j][0],b=portals[j][1];
        if(r_nodes[a].edges>=19||r_nodes[b].edges>=19)continue;
        r_nodes[a].next[r_nodes[a].edges++]=b;r_nodes[b].next[r_nodes[b].edges++]=a;
    }
    int towers=gCurrLevelNum==LEVEL_TTC||gCurrLevelNum==LEVEL_RR||gCurrLevelNum==LEVEL_LLL;
    for(int i=0;i<r_size;i++)for(int j=0;j<i;j++){
        RNode *a=&r_nodes[i],*b=&r_nodes[j];
        int swim=a->wet||b->wet;
        if(a->edges>=20||b->edges>=20||fabsf(a->p[0]-b->p[0])>(towers?82:55)||
           fabsf(a->p[1]-b->p[1])>(swim?72:towers?52:32)||r_dist(a->p,b->p)>(towers?82:55)||!r_clear(a->p,b->p))continue;
        float mid[3];
        if(!swim&&!r_floor(5*(a->p[0]+b->p[0]),5*(a->p[2]+b->p[2]),5*(a->p[1]+b->p[1]),175,mid)
           &&r_dist(a->p,b->p)>(towers?82:32))continue;
        a->next[a->edges++]=j;b->next[b->edges++]=i;
    }
    int best=0;
    for(int i=0;i<r_size;i++)if(!r_nodes[i].group){
        int count=1,land=0;r_queue[0]=i;r_nodes[i].group=i+1;
        for(int j=0;j<count;j++){
            RNode* n=&r_nodes[r_queue[j]];land+=n->land;
            for(int k=0;k<n->edges;k++){
                int id=n->next[k];if(r_nodes[id].group)continue;
                r_nodes[id].group=i+1;r_queue[count++]=id;
            }
        }
        if(land>best){best=land;r_group=i+1;}
    }
    if(best<(int)r_roster_size()){r_size=0;return 0;}
    /* Random first site, then maximize distance to the nearest chosen site.
     * Mild jitter avoids repeating a fixed set of corners every round. */
    float nearest=1e6f,span=0,mean[3]={0};
    int sections[8],wet_count=0;
    /* Avoid letting the room with the most floor triangles dominate P1. */
    int preferred=0,rooms=0;unsigned long long available=0;
    for(int j=0;j<r_size;j++){
        RNode* n=&r_nodes[j];
        if(n->group!=r_group||!n->land||n->room<1||n->room>63)continue;
        unsigned long long mask=1ULL<<(n->room-1);
        if(available&mask)continue;
        available|=mask;
        rooms++;
        if(royale_random()%rooms==0)preferred=n->room;
    }
    for(int seat=0;seat<R_COUNT;seat++)if(r_roster()&(1u<<seat)){
        int id=-1;float high=-1;
        for(int i=0;i<r_size;i++){
            RNode* n=&r_nodes[i];if(n->group!=r_group||!n->land)continue;
            float d=1e6f,flat=1e6f;
            int fresh=1;
            for(int k=0;k<seat;k++)if(r_roster()&(1u<<k)){
                float h=r_dist(royale.start[k],n->p);
                flat=fminf(flat,h);
                d=fminf(d,hypotf(h,.62f*(royale.start[k][1]-12-n->p[1])));
                if(sections[k]==n->room)fresh=0;
            }
            if(flat<25)continue;
            float score=d*(.74f+.00026f*(royale_random()%1000));
            if(!seat&&preferred==n->room)score*=1.55f;
            if(seat&&fresh&&n->room>0&&flat>=120)score+=540;
            if(seat&&n->wet&&!wet_count&&flat>=145)score+=245;
            if(seat&&flat<120)score*=.4f;
            if((!seat||getenv("SMB_SWIM_GROUP"))&&getenv("SMB_SMOKE")&&getenv("SMB_R_SWIM")&&n->wet)score*=10;
            if((royale.people&(1u<<seat))&&score>high){
                float eye[]={n->p[0],n->p[1]+88,n->p[2]+59};
                if(!r_clear(n->p,eye))score*=.72f;
            }
            if(score>high){id=i;high=score;}
        }
        if(id<0){r_size=0;return 0;}
        sections[seat]=r_nodes[id].room;wet_count+=r_nodes[id].wet;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB SECTION seat=%d room=%d water=%d doors=%d\n",seat,sections[seat],r_nodes[id].wet,portal_count);
        float* p=royale.start[seat];memcpy(p,r_nodes[id].p,12);
        for(int k=0;k<seat;k++)if(r_roster()&(1u<<k)){float d=r_dist(p,royale.start[k]);nearest=fminf(nearest,d);span=fmaxf(span,d);}
        for(int k=0;k<3;k++)mean[k]+=p[k]/r_roster_size();
        p[1]+=12;
    }
    if(nearest<24){r_size=0;return 0;}
    if(getenv("SMB_SMOKE")&&getenv("SMB_SWIM_GROUP")){
        for(int k=1;k<4;k++){
            memcpy(royale.start[k],royale.start[0],12);
            royale.start[k][0]+=18*(k&1);royale.start[k][2]+=18*(k>>1);
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_DOOR")){
        for(int j=0;j<portal_count;j++){
            RNode *a=&r_nodes[portals[j][0]],*b=&r_nodes[portals[j][1]];
            if(a->room==b->room||!a->room||!b->room)continue;
            memcpy(royale.start[0],a->p,12);royale.start[0][1]+=12;
            float d=r_dist(a->p,b->p);
            r_door_test[0]=(b->p[0]-a->p[0])/d;r_door_test[1]=(a->p[2]-b->p[2])/d;
            fprintf(stderr,"SMB CROSS goal=%d to=%d\n",a->room,b->room);
            break;
        }
    }
    memcpy(royale.center,r_nodes[r_nearest(mean)].p,12);
    for(int i=0;i<r_size;i++)if(r_nodes[i].group==r_group){
        royale.low=fminf(royale.low,r_nodes[i].p[1]-130);
        royale.opening=fmaxf(royale.opening,r_dist(royale.center,r_nodes[i].p)+65);
    }
    royale.platforms=r_roster();royale.radius=royale.opening;royale.pitch=.94f;
    fprintf(stderr,"SMB ROYALE course nodes=%d sites=%d minimum=%.1f span=%.1f radius=%.1f\n",r_size,best,nearest,span,royale.radius);
    return 1;
}
/* Replan on staggered frames. Route via a short chain of connected
 * floors instead of pointing the stick through a wall toward the target. */
static float* r_waypoint(const float* p,float* dest,int avoid){
    if(!r_size)return dest;
    int start=r_nearest(p),end=r_nearest(dest);
    if(start<0||end<0)return NULL;
    if(start==end)return r_clear(p,dest)?dest:NULL;
    memset(r_parent,-1,r_size*sizeof(int));r_parent[start]=start;
    r_queue[0]=start;int tail=1;
    for(int i=0;i<tail&&r_parent[end]<0;i++){
        int at=r_queue[i];RNode* node=&r_nodes[at];
        for(int k=0;k<node->edges;k++){
            int next=node->next[k];if(r_parent[next]!=-1)continue;
            if(at==start&&next==avoid&&next!=end)continue;
            r_parent[next]=at;r_queue[tail++]=next;
        }
    }
    if(r_parent[end]<0)return avoid>=0?r_waypoint(p,dest,-1):NULL;
    int next=end;
    while(r_parent[next]!=start)next=r_parent[next];
    if(!r_clear(p,r_nodes[next].p)&&r_dist(p,r_nodes[start].p)>8)return r_nodes[start].p;
    return r_nodes[next].p;
}
/* The Sky's five concave corners are at least 124 fighter units from
 * (0,0). Keep a full dash of margin on permanent, connected ground. */
static void r_sky_limit(float* p,float radius){
    if(!royale.sky_break)return;
    float d=hypotf(p[0],p[2]);
    if(d>radius){p[0]*=radius/d;p[2]*=radius/d;}
}
/* Short term memory per CPU. Use the actual course height and fighter
 * motion, not the donor game's rectangular stage bounds. */
typedef struct {
    float safe[3],escape[3],sample[3],heading[2];
    unsigned avoid_until;
    int avoid;
    unsigned safe_at,until,next_press,next_plan,stalled,reversals,side,air,attempts,seen;
} RCpuPath;
static RCpuPath r_paths[R_COUNT];

static int r_walkable(float x,float y,float z,float down,float up,float* out){
    struct Surface* f=NULL;
    float h=find_floor(x*10,(y+up)*10,z*10,&f)*.1f;
    if(!f||h<y-down||h>y+up||f->normal.y<.57f||
       f->type==SURFACE_DEATH_PLANE||f->type==SURFACE_BURNING||f->type==SURFACE_WARP||
       f->type==SURFACE_INSTANT_QUICKSAND||f->type==SURFACE_DEEP_QUICKSAND||
       f->type==SURFACE_DEEP_MOVING_QUICKSAND||f->type==SURFACE_INSTANT_MOVING_QUICKSAND||
       (royale.sky_break&&f->object&&hypotf(x,z)>98))return 0;
    out[0]=x;out[1]=h+.5f;out[2]=z;
    return 1;
}
static int r_exit_route(int seat,RCpuPath* a,float* p,const float* goal,int danger){
    float best=-1e6f,q[3],mid[3];
    float angle=(float)atan2(goal[2]-p[2],goal[0]-p[0]);
    int side=(a->side+seat)&1?1:-1;
    /* Try a lateral step, then a retreat. Each candidate needs clear
     * headroom, a walkable landing and a path out of the corner. */
    for(int n=0;n<12;n++){
        float t=angle+side*((n+1)/2)*(n&1?1:-1)*.523599f;
        float dx=cosf(t),dz=sinf(t);
        float span=danger?23:20;
        if(!r_floor((p[0]+dx*span)*10,(p[2]+dz*span)*10,p[1]*10,180,q))continue;
        if(!r_clear(p,q)||!r_walkable(p[0]+9*dx,p[1],p[2]+9*dz,12,10,mid))continue;
        if(royale.sky_break&&hypotf(q[0],q[2])>99)continue;
        float score=-(float)n*.25f-.2f*fabsf(q[1]-p[1])-.4f*fmaxf(0,r_dist(q,royale.center)-royale.radius);
        if(!danger){
            score+=7*fabsf(sinf(t-angle))+2*cosf(t-angle);
            if(r_clear(q,goal))score+=4;
        }
        else score+=8*cosf(t-angle);
        if(score>best){best=score;memcpy(a->escape,q,12);}
    }
    if(best< -1e5f)return 0;
    if(!danger&&r_size&&r_dist(goal,p)>6){
        a->avoid=r_nearest(goal);a->avoid_until=royale.tick+68;
    }
    a->side++;a->stalled=a->reversals=0;
    a->until=royale.tick+17;a->next_plan=royale.tick+(danger?19:36);
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB CPU detour seat=%d ledge=%d tick=%u\n",seat,danger,royale.tick);
    return 1;
}
static void r_cpu_safety(int seat,SmbInput* cmd){
    RCpuPath* a=&r_paths[seat];
    unsigned t=royale.tick;
    SmbFighterState s;
    if((royale.platforms&(1u<<seat))||royale.p[seat].air[0].wet||!embedded_actor_state||
       embedded_actor_state(seat,0,&s)){memset(a,0,sizeof *a);return;}
    float* p=s.position,vx=s.velocity[0],vz=s.velocity[2],speed=hypotf(vx,vz);
    float q[3],aim[]={cmd->x,cmd->y,cmd->z};
    int jump=0,urgent=0;
    if(battle.finale||!(cmd->flags&1)){
        aim[0]=p[0]+10*vx;aim[1]=p[1];aim[2]=p[2]+10*vz;
    }
    if(s.grounded){
        a->air=a->attempts=0;
        if((t+seat)%3==0){
            if(r_walkable(p[0],p[1],p[2],5,4,q)){
                memcpy(a->safe,q,12);a->safe_at=t;
            }
            int moving=speed>.65f;
            int directed=(cmd->flags&1)&&r_dist(p,aim)>9;
            if(a->seen){
                float d=r_dist(a->sample,p);
                if((directed||moving)&&d<1.35f)a->stalled++;else a->stalled=0;
                if(moving&&vx*a->heading[0]+vz*a->heading[1]<-.72f*speed)a->reversals+=6;
                else if(a->reversals)a->reversals--;
            }
            if(moving){a->heading[0]=vx/speed;a->heading[1]=vz/speed;}
            a->seen=1;memcpy(a->sample,p,12);
            if(t>=a->until){
                int wall=directed&&!r_clear(p,aim);
                int edge=moving&&!r_walkable(p[0]+vx*5,p[1],p[2]+vz*5,19,14,q);
                if(edge){
                    float dx=vx/speed,dz=vz/speed;
                    /* Short reachable gaps are jumps, not dead ends. */
                    if(directed&&r_walkable(p[0]+dx*26,p[1],p[2]+dz*26,16,13,q)&&r_clear(p,q)){
                        memcpy(a->escape,q,12);a->until=t+11;jump=1;
                    }else if(find_water_level((p[0]+vx*5)*10,(p[2]+vz*5)*10)<p[1]*10-210){
                        float back[]={p[0]-dx*18,p[1],p[2]-dz*18};
                        r_exit_route(seat,a,p,back,1);
                    }
                }else if(t>=a->next_plan&&(a->stalled>=5||a->reversals>=9||(wall&&a->stalled>=2))){
                    if(!r_exit_route(seat,a,p,aim,0))a->next_plan=t+9;
                }
            }
        }
        if(t<a->until&&r_dist(p,a->escape)<fmaxf(4,3*speed))a->until=0;
        if(t>=a->until)return;
    }else{
        a->seen=0;
        if(s.velocity[1]>0||r_walkable(p[0],p[1],p[2],45,3,q)||
           (!royale.mode&&find_water_level(p[0]*10,p[2]*10)>p[1]*10-400)){
            a->air=0;
            if(t>=a->until)return;
        }else{
            if(++a->air<3)return;
            urgent=1;
            if(a->air==3||a->air%7==0){
                float best=1e6f;
                if(a->safe_at&&t-a->safe_at<105&&r_dist(p,a->safe)<93&&a->safe[1]-p[1]<62){
                    memcpy(a->escape,a->safe,12);best=r_dist(p,a->safe);
                }
                for(int n=0;n<16;n++){
                    float angle=(n%8)*.785398f,d=n<8?16:33;
                    if(!r_walkable(p[0]+cosf(angle)*d,p[1],p[2]+sinf(angle)*d,38,38,q))continue;
                    float cost=d+.42f*fabsf(q[1]-p[1])+.16f*r_dist(q,royale.center);
                    if(cost<best){best=cost;memcpy(a->escape,q,12);}
                }
                if(best>=1e6f){a->air=0;return;}
            }
            if(t>=a->next_press&&s.velocity[1]<-.25f&&p[1]<a->escape[1]+9){
                jump=1;a->next_press=t+12;a->attempts++;
            }
        }
    }
    if(battle.finale){
        float d=fmaxf(1,r_dist(a->escape,p));
        cmd->stick_x=(a->escape[0]-p[0])/d;cmd->stick_y=(p[2]-a->escape[2])/d;
        cmd->buttons=jump?(urgent&&a->attempts>1?0x208:0x400):0;
    }else{
        cmd->flags=1|SMB_CPU_ESCAPE|(jump?2:0)|(urgent?SMB_CPU_RECOVER:0);
        cmd->x=a->escape[0];cmd->y=a->escape[1];cmd->z=a->escape[2];
    }
}
static void r_cpu_plan(int seat,SmbInput* cmd){
    static struct {float goal[3],last[3];unsigned plan,stuck,commit,enemy,locked,retreat;} ai[R_COUNT];
    typeof(ai[0])* a=&ai[seat];
    float* p=royale.p[seat].xyz;
    if(royale.time==0||royale.p[seat].respawn||royale.tick==R_GO_TICK)memset(a,0,sizeof *a);
    /* Retreat radially along a star arm before pursuing another fighter.
     * Never chase an item or a far opponent across a disappearing wedge. */
    if(royale.sky_break&&hypotf(p[0],p[2])>98){
        a->plan=0;
        cmd->x=cmd->z=0;cmd->y=royale.arena[1];cmd->flags=1;
        return;
    }
    /* Change planning latency, never the fighter's move speed or damage.
     * The ledge recovery path still runs every tick on all levels. */
    unsigned cadence=8-(royale.level-1)/2;
    if(!royale.mode&&r_dist(p,royale.center)<royale.radius-12){
        float best=86,goal[3];
        for(int j=0;j<8;j++){
            RCourseBoss* b=&r_course_boss[j];if(!r_boss_live(b)||b->actor->oHeldState!=HELD_FREE)continue;
            float q[3];r_boss_point(b->actor,q);
            float d=r_dist(p,q);
            if(d>=best||fabsf(p[1]-q[1])>22||!r_clear(p,q))continue;
            best=d;memcpy(goal,q,12);
        }
        if(best<86){
            cmd->x=goal[0];cmd->y=goal[1];cmd->z=goal[2];cmd->flags=1;
            if(best<34){
                cmd->flags|=SMB_CPU_COURSE_STRIKE;
                if(royale.tick%15==0&&getenv("SMB_SMOKE"))fprintf(stderr,"SMB COURSE BOSS engage seat=%d distance=%.1f\n",seat,best);
            }
            return;
        }
    }
    if(!royale.time||(royale.time+seat)%cadence==0){
        float nearest=1e6f;float* enemy=NULL;
        unsigned selected=0;
        for(int i=0;i<R_COUNT;i++)if(i!=seat&&(royale.alive&(1u<<i))&&
              (r_team(i)!=r_team(seat))){
            float* q=royale.p[i].xyz;float d=r_dist(p,q)+fabsf(q[1]-p[1]);
            if(a->enemy==i+1&&a->locked>royale.tick&&d>22)d=fmaxf(22,d-12);
            if(d<nearest){nearest=d;enemy=q;selected=i+1;}
        }
        if(enemy){
            if(a->enemy!=selected||a->locked<=royale.tick)a->locked=royale.tick+24;
            a->enemy=selected;
            nearest=r_dist(p,enemy)+fabsf(enemy[1]-p[1]);
        }
        unsigned plan=0;float* goal=NULL;
        float radius=r_dist(p,royale.center);
        int danger=radius>royale.radius-(a->retreat?23:12)&&radius>12;
        a->retreat=danger;
        if(danger&&(nearest>22||radius>royale.radius+8)){
            plan=1;goal=royale.center;
        }else if(royale.items&&royale.p[seat].hp<275&&nearest>32){
            float best=royale.p[seat].hp<95?180:fminf(85,.75f*nearest);
            for(int k=0;k<5;k++){
                RoyaleDrop* d=&royale.drops[k];
                if(d->expiry<=royale.tick||r_dist(d->xyz,royale.center)>royale.radius-8)continue;
                float cost=r_dist(d->xyz,p)+fabsf(d->xyz[1]-p[1])-5*d->type;
                int partner=royale.mode==R_DUOS?r_partner(seat):-1;
                if(partner>=0&&(royale.alive&(1u<<partner))&&royale.p[partner].hp+25<royale.p[seat].hp&&
                   r_dist(d->xyz,royale.p[partner].xyz)<cost+30)continue;
                if(cost<best){best=cost;goal=d->xyz;plan=2;}
            }
        }
        if(!goal&&enemy&&nearest>(a->plan==3?32:44)){
            /* Search along the course toward the ring until an opponent
             * comes into range. Never track a distant player through terrain. */
            if(nearest<(r_size?185+12*royale.level:170)&&r_clear(p,enemy)){goal=enemy;plan=3;}
            else if(radius>30){goal=royale.center;plan=4;}
        }
        /* Finish a short segment before chasing a newly nearest node.
         * Let imminent danger and close combat interrupt immediately. */
        if(a->plan&&royale.tick<a->commit&&!danger&&nearest>36&&a->plan!=1&&
           (a->plan!=2||plan==2)&&r_dist(p,a->goal)>6){
            goal=a->goal;plan=a->plan;
        }
        else if(goal){
            RCpuPath* path=&r_paths[seat];
            goal=r_waypoint(p,goal,royale.tick<path->avoid_until?path->avoid:-1);
        }
        if(goal&&r_dist(p,goal)<5)goal=NULL;
        if(!goal)plan=0;
        if(plan){
            if(goal!=a->goal){
                if(!a->plan||r_dist(a->goal,goal)>8)a->commit=royale.tick+31-royale.level+seat%5;
                memcpy(a->goal,goal,12);
            }
            a->stuck=a->plan&&r_dist(a->last,p)<2?a->stuck+1:0;
            memcpy(a->last,p,12);
        }
        if(getenv("SMB_SMOKE")&&plan&&plan!=a->plan)
            fprintf(stderr,"SMB ROYALE route seat=%d goal=%u pos=%.1f,%.1f,%.1f\n",seat,plan,p[0],p[1],p[2]);
        a->plan=plan;
    }
    if(a->plan&&r_dist(p,a->goal)<=5){a->plan=0;a->commit=0;}
    if(a->plan){
        r_sky_limit(a->goal,86);
        cmd->x=a->goal[0];cmd->y=a->goal[1];cmd->z=a->goal[2];
        cmd->flags=1;
        if((cmd->y>p[1]+5||a->stuck>=3||((gCurrLevelNum==LEVEL_TTC||gCurrLevelNum==LEVEL_RR||gCurrLevelNum==LEVEL_LLL)&&r_dist(p,a->goal)>35))&&(royale.time+seat)%18==0)cmd->flags|=2;
    }
}
/* One loaded course, one simulation. Publish every actor's own water line
 * instead of routing all eight fighters through Mario's surface sample. */
static void r_air_reset(RoyaleFighter* p){
    memset(p->air,0,sizeof p->air);
    p->air[0].remaining=p->air[1].remaining=0x880;
}
/* The 30 Hz host owns air. Native damage has already been consumed once
 * for stamina. Never let the proxy's Adventure death warp end the match. */
static void r_breathe(unsigned i,float hit,unsigned stars){
    RoyaleFighter* p=&royale.p[i];
    int cold=gCurrentArea&&(gCurrentArea->terrainType&TERRAIN_MASK)==TERRAIN_SNOW;
    for(unsigned sub=0;sub<2;sub++){
        typeof(p->air[0])* a=&p->air[sub];
        if(!a->present||npc_environment[i][sub].dead)continue;
        float amount=sub?embedded_actor_damage(i,sub):hit;
        if(stars&(1u<<(i+8*sub)))continue;
        if(a->wet&&amount>0&&isfinite(amount))a->hurt=fminf(1e7f,a->hurt+amount*32.f);
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_DROWN")&&!sub&&a->wet&&royale.tick==295&&i%2==0){
            a->remaining=0x105;
            fprintf(stderr,"SMB AIR low seat=%u human=%d\n",i,!!(royale.people&(1u<<i)));
        }
        a->remaining=smb_air_step(a->remaining,&a->heal,&a->hurt,a->wet,a->metal,cold,a->surface,0,0);
        if(a->remaining<0x100){
            smb_npc_environment_kill(i,sub,"drowning");
            if(!sub){battle.drowned|=1u<<i;p->hp=0;}
        }
        if(getenv("SMB_SMOKE")&&a->wet&&royale.tick%30==0)
            fprintf(stderr,"SMB AIR seat=%u sub=%u tick=%u remaining=%d surface=%d metal=%d\n",i,sub,royale.tick,a->remaining,a->surface,a->metal);
    }
}
static unsigned long long r_rooms;
unsigned long long smb_royale_room_mask(void){
    return r_playing()&&!royale.mode?r_rooms:0;
}
static void r_course_environment(void){
    if(royale.mode)return;
    r_rooms=0;
    for(unsigned i=0;i<8;i++)if(royale.alive&(1u<<i)){
        SmbInput* pad=&battle.pad[i];
        for(int sub=0;sub<2;sub++){
            SmbFighterState actor={0};
            typeof(royale.p[i].air[0])* air=&royale.p[i].air[sub];
            air->present=!embedded_actor_state(i,sub,&actor);
            if(!air->present)continue;
            float x=actor.position[0]*10,y=actor.position[1]*10,z=actor.position[2]*10;
            if(!sub&&(royale.people&(1u<<i))){
                struct Surface* floor=NULL;
                find_floor(x,y+65,z,&floor);
                if(floor&&floor->room>0&&floor->room<=63)r_rooms|=1ULL<<(floor->room-1);
                if(getenv("SMB_SMOKE")&&getenv("SMB_R_DOOR")&&!i&&royale.tick%10==0)
                    fprintf(stderr,"SMB CROSS tick=%u room=%d x=%.1f z=%.1f\n",royale.tick,floor?floor->room:-1,x,z);
            }
            float line=find_water_level(x,z);
            unsigned bit=1u<<i,flags=(actor.caps&1)?SMB_ENV_METAL:0;
            int was=air->wet;
            int wet=!(royale.platforms&bit)&&line> -10000&&y<line+(was?20:-70);
            air->wet=wet;air->surface=y>=line-140;air->metal=!!(flags&SMB_ENV_METAL);
            if(wet)flags|=SMB_ENV_WATER;
            smb_course_wind(i,sub,&actor,royale.state==R_FIGHT&&!wet&&!(royale.platforms&bit)&&!battle.freeze);
            embedded_actor_environment(i,sub,flags,line> -10000?line*.1f:0);
            if(sub||!wet)continue;
            if(getenv("SMB_SMOKE")&&(!was||royale.tick%40==0))
                fprintf(stderr,"SMB SWIM tick=%u seat=%u depth=%.1f\n",royale.tick,i,(line-y)*.1f);
            if(!(royale.people&bit)){
                // Swim in three dimensions instead of jumping between navigation nodes.
                if(!air->metal){
                    static unsigned lock[8],until[8];
                    float best=110;
                    int foe=-1;
                    for(unsigned j=0;j<8;j++)if(i!=j&&(royale.alive&(1u<<j))&&
                       !(royale.platforms&(1u<<j))&&royale.p[j].air[0].wet){
                        float* q=royale.p[j].xyz;
                        float cost=hypotf(q[0]-x*.1f,q[2]-z*.1f)+1.4f*fabsf(q[1]-y*.1f);
                        if(lock[i]==j&&until[i]>royale.tick&&until[i]-royale.tick<=45)cost*=.60f;
                        if(cost<best){best=cost;foe=j;}
                    }
                    pad->flags&=~(2u|SMB_CPU_RECOVER);
                    if(foe>=0&&air->remaining>=0x400&&!(pad->flags&SMB_CPU_ESCAPE)&&
                       r_dist(royale.p[foe].xyz,royale.center)<royale.radius){
                        if(lock[i]!=foe||until[i]<=royale.tick){lock[i]=foe;until[i]=royale.tick+45;}
                        float* q=royale.p[foe].xyz;
                        pad->flags|=1;pad->x=q[0];pad->z=q[2];pad->y=fminf(q[1],line*.1f-6);
                        if(hypotf(q[0]-x*.1f,q[2]-z*.1f)<23&&fabsf(q[1]-y*.1f)<11)
                            {
                            pad->flags|=SMB_CPU_COURSE_STRIKE;
                            if(getenv("SMB_SMOKE")&&royale.tick%10==0)fprintf(stderr,"SMB WATER attack %u -> %d tick=%u\n",i,foe,royale.tick);
                        }
                    }
                }
                /* Seek air before the last two wedges. Cold water requires
                 * leaving the water, as in Adventure. */
                if(air->remaining<0x400&&!air->metal){
                    if(!(pad->flags&1)){pad->x=x*.1f;pad->z=z*.1f;}
                    pad->flags|=1;pad->y=line*.1f;
                }
                continue;
            }
            if(i==0){pad->flags|=SMB_ENV_WATER;pad->water_level=line*.1f;}
            if(r_button(i,SDL_CONTROLLER_BUTTON_Y)){
                pad->buttons|=SMB_SWIM_UP;
                if(!r_button(i,SDL_CONTROLLER_BUTTON_X))pad->buttons&=~0x400;
            }
            if(r_button(i,SDL_CONTROLLER_BUTTON_LEFTSHOULDER))pad->buttons|=SMB_SWIM_DOWN;
            if(pad->buttons&8)pad->buttons|=SMB_SWIM_UP;
            if(pad->buttons&64)pad->buttons|=SMB_SWIM_DOWN;
            if(getenv("SMB_SMOKE")&&getenv("SMB_R_SWIM")&&i==0)
                pad->buttons|=royale.tick<330?SMB_SWIM_DOWN:SMB_SWIM_UP;
        }
    }
    if(gCurrLevelNum==LEVEL_CASTLE_GROUNDS)return;
    for(int j=0;j<OBJECT_POOL_CAPACITY;j++){
        struct Object* door=&gObjectPool[j];
        if(!(door->activeFlags&ACTIVE_FLAG_ACTIVE)||door->behavior!=segmented_to_virtual(bhvDoor)||door->oAction)continue;
        for(int i=0;i<8;i++)if(royale.alive&(1u<<i)){
            float* p=royale.p[i].xyz;
            float dx=p[0]*10-door->oPosX,dz=p[2]*10-door->oPosZ;
            if(fabsf(p[1]*10-door->oPosY)>220||dx*dx+dz*dz>300*300)continue;
            /* The two short door animations skip both Mario's cutscene
             * and time-stop. No warp node, keys or save flags are touched. */
            door->oAction=dx*sins(door->oMoveAngleYaw)+dz*coss(door->oMoveAngleYaw)>0?3:4;
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB ROOM open door seat=%d\n",i);
            break;
        }
    }
}
static void r_positions(struct MarioState* m) {
    r_rooms=0;
    r_size=r_group=0;royale.low=800;royale.opening=135;
    if(!royale.mode&&r_course_positions())return;
    float x=royale.mode?0:m->pos[0],z=royale.mode?0:m->pos[2];
    struct Surface* f=NULL;
    float y=find_floor(x,royale.mode?7500:m->pos[1]+150,z,&f);
    if(!f||y<-9500||f->type==SURFACE_DEATH_PLANE)y=m->pos[1];
    /* Score a spread of landing sites. Prefer open ground and check the
     * camera from three positions, including from behind one-sided scenery. */
    float* center=royale.center;int best=-1;
    for(int j=0;j<(royale.mode?1:340);j++) {
        float p[3],q[3],r=j?royale_random()%2800:0,t=(royale_random()%6283)*.001f;
        float px=x+cosf(t)*r,pz=z+sinf(t)*r;
        int wide=j>80&&gCurrLevelNum!=LEVEL_HMC&&gCurrLevelNum!=LEVEL_BBH;
        if(wide){
            px=(int)(royale_random()%14600)-7300;
            pz=(int)(royale_random()%14600)-7300;
        }
        if(!r_floor(px,pz,wide?7800:y,wide?15800:2300,p))continue;
        if(gCurrLevelNum==LEVEL_DDD&&hypotf(px+3000,pz)<1200)continue;
        int score=0;
        for(int i=0;i<12;i++){
            float a=i*.523599f;
            if(r_floor(px+470*cosf(a),pz+470*sinf(a),p[1]*10,170,q))score+=4;
        }
        if(score<20&&best>=42)continue;
        if(find_water_level(px,pz)>p[1]*10+200)score-=15;
        if(gCurrLevelNum==LEVEL_DDD&&hypotf(px+3000,pz)>1700)score+=16;
        if(gCurrLevelNum==LEVEL_TTM&&p[1]>-150)score+=9;
        float pitch=.75f;int visible=0;
        for(int j2=0;j2<4;j2++){
            float a=.75f+.21f*j2;
            float eye[]={px,p[1]*10+70+2100*sinf(a),pz+2100*cosf(a)};
            int clear=0;
            for(int i=-1;i<2;i++){
                float focus[]={px+i*360,p[1]*10+105,pz};
                if(smb_ttm_stream_ray(focus,eye)>.98f)clear++;
            }
            if(clear>visible){visible=clear;pitch=a;}
            if(visible==3)break;
        }
        score+=visible*13;
        if(pitch>.99f)score-=3;
        if(score>best||(score==best&&!(royale_random()%4))){
            best=score;memcpy(center,p,12);royale.pitch=pitch;
        }
    }
    if(best<0){royale.pitch=.9f;center[0]=x*.1f;center[1]=y*.1f+1;center[2]=z*.1f;}
    royale.low=royale.mode?center[1]-185:fminf(royale.low,center[1]-185);
    float angle=(royale_random()%6283)*.001f;
    float nearest=1000,span=0;
    royale.platforms=0;
    for(int i=0,rank=0;i<R_COUNT;i++)if(r_roster()&(1u<<i)) {
        float direction=angle+rank++*(6.2831853f/r_roster_size());
        float* pos=royale.start[i];float separation=-1;
        float origin[]={center[0]*10,center[1]*10,center[2]*10};
        for(int j=0;j<240;j++){
            float a=direction+(j?(int)(royale_random()%300)-150:0)*.01f;
            /* Spread the field within the opening storm. Keep sampling
             * closer alternatives on narrow paths and indoor courses. */
            float r=j<120?820+royale_random()%420:160+royale_random()%760;
            if(j>=120)a=angle+(royale_random()%6283)*.001f;
            float v[3],mid[3];
            if(!r_floor(center[0]*10+r*cosf(a),center[2]*10+r*sinf(a),center[1]*10,200,v)||
               !r_floor(center[0]*10+.5f*r*cosf(a),center[2]*10+.5f*r*sinf(a),center[1]*10,170,mid))continue;
            /* The water corridor check needs at least 20 world units of
             * clearance below the feet, even on a perfectly flat seabed. */
            float target[3]={v[0],v[1],v[2]};
            if(find_water_level(v[0]*10,v[2]*10)>v[1]*10+350)target[1]+=3;
            if(!smb_npc_spawn_path(origin,target)){
                /* Sloping seabeds can also intersect the straight line at
                 * ankle height. Still require a clear route at chest height. */
                if(j<120)continue;
                float chest[]={origin[0],origin[1]+120,origin[2]};
                float end[]={v[0]*10,v[1]*10+120,v[2]*10};
                if(smb_ttm_stream_ray(chest,end)<.99f)continue;
            }
            struct Surface* roof=NULL;
            float ceiling=find_ceil(v[0]*10,v[1]*10+10,v[2]*10,&roof);
            if(roof&&ceiling-v[1]*10<320)continue;
            float space=1000;
            for(int k=0;k<i;k++)if(r_roster()&(1u<<k))space=fminf(space,hypotf(v[0]-royale.start[k][0],v[2]-royale.start[k][2]));
            if(space>separation){memcpy(pos,v,12);separation=space;}
            if(space>83)break;
        }
        if(separation<0)memcpy(pos,center,sizeof royale.start[i]);
        if(getenv("SMB_SMOKE")&&separation<12)
            fprintf(stderr,"SMB ROYALE tight spawn slot=%d separation=%.2f\n",i,separation);
        for(int k=0;k<i;k++)if(r_roster()&(1u<<k)){
            float d=hypotf(pos[0]-royale.start[k][0],pos[2]-royale.start[k][2]);
            nearest=fminf(nearest,d);span=fmaxf(span,d);
        }
        pos[1]+=12;
        royale.platforms|=1u<<i;
    }
    fprintf(stderr,"SMB ROYALE spread minimum=%.1f span=%.1f pads=%02x\n",nearest,span,royale.platforms);
    fprintf(stderr,"SMB ROYALE floor level=%d score=%d center=%.2f,%.2f,%.2f\n",gCurrLevelNum,best,center[0],center[1],center[2]);
}
static int r_loot_kind(unsigned long long mask,unsigned preset,unsigned map){
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_LOOT"))return atoi(getenv("SMB_R_LOOT"))%38;
    if(preset==0){
        unsigned long long featured=r_specials(map);
        for(int i=0;i<19;i++)mask&=~r_specials(i);
        if(royale_random()%4==0)mask=featured;
    }
    unsigned count=0;int pick=-1;
    for(int k=0;k<38;k++)if((mask&R_ITEM(k))&&royale_random()%++count==0)pick=k;
    return pick;
}
static void r_drop(float* from,unsigned now,float range) {
    int n=0;
    for(int i=1;i<5;i++)if(royale.drops[i].expiry<royale.drops[n].expiry)n=i;
    RoyaleDrop* d=&royale.drops[n];
    for(int j=0;j<24;j++){
        float a=(royale_random()%6283)*.001f,r=range*(.18f+(royale_random()%800)*.001f);
        float pos[3];
        if(!r_floor(from[0]*10+r*cosf(a),from[2]*10+r*sinf(a),from[1]*10,260,pos))continue;
        if(r_playing()&&(r_dist(pos,royale.center)>royale.radius||(royale.sky_break&&hypotf(pos[0],pos[2])>91)))continue;
        int kind=r_loot_kind(royale.item_mask,royale.preset,royale.mode?16+royale.map:royale.map);
        if(kind<0)return;
        if(kind<35){
            battle.drop=kind+1;
            memcpy(battle.drop_pos,pos,sizeof pos);
            return;
        }
        memcpy(d->xyz,pos,sizeof pos);
        d->type=kind-34;d->expiry=now+540;d->touching=d->denied_until=d->collected_until=0;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB ROYALE extra=%d tick=%u\n",kind,now);
        return;
    }
}
static int r_collect(const float* p,unsigned now,unsigned seat_bit,int full) {
    int heal=0;
    if(!seat_bit)seat_bit=1;
    for(int j=0;j<5;j++){
        RoyaleDrop* d=&royale.drops[j];
        if(!d->expiry)continue;
        if(d->expiry<=now){d->expiry=0;continue;}
        if(fabsf(d->xyz[1]-p[1])>=16||hypotf(d->xyz[0]-p[0],d->xyz[2]-p[2])>=12){
            d->touching&=~seat_bit;
            continue;
        }
        /* Only the entry edge gives feedback. Healing remains possible if
         * HP drops during contact, even while the badge is still fading. */
        if(full&&!(d->touching&seat_bit)){
            d->denied_until=SDL_GetTicks()+520;
            play_sound(SOUND_MENU_CHANGE_SELECT,gDefaultSoundArgs);
        }
        d->touching|=seat_bit;
        if(!full&&!heal){
            d->expiry=0;heal=d->type==1?25:d->type==2?50:80;
            d->collected_until=SDL_GetTicks()+410;d->denied_until=0;
            play_sound(SOUND_GENERAL_QUIET_BUBBLE,gDefaultSoundArgs);
        }
    }
    return heal;
}
static unsigned r_drop_delay(unsigned rate){
    static const unsigned bounds[R_FREQ_COUNT][2]={
        {0,0},{1600,2000},{900,1200},{500,800},{350,600},{200,240}
    };
    const unsigned* range=bounds[rate];
    return (range[0]+royale_random()%(range[1]-range[0]+1)+1)/2;
}
AdventureItems adventure_items={3,R_FREQ_MEDIUM,0};
/* Walk the actual approach, not just the endpoint. Coordinates here are
 * SM64 units. Keep both the pickup and its initial fall clear of ledges. */
static int adventure_item_path(const float* p,float x,float z,float* pos){
    float dx=x-p[0]*10,dz=z-p[2]*10;
    float y=p[1]*10;
    int steps=1+(int)(hypotf(dx,dz)/42);
    if(water_active&&!snapshot.grounded){
        struct Surface* bottom=NULL;
        float bed=find_floor(x,y+45,z,&bottom);
        if(!bottom||bed>y+45||y-bed>850||find_water_level(x,z)<bed+150)return 0;
        for(int i=1;i<steps;i++){
            float u=(float)i/steps,px=p[0]*10+dx*u,pz=p[2]*10+dz*u;
            float h=y+(bed-y)*u;
            if(find_water_level(px,pz)<h+60||find_floor(px,h+45,pz,&bottom)>h+45)return 0;
        }
        y=bed;steps=1;
    }
    for(int i=1;i<=steps;i++){
        float u=(float)i/steps,px=p[0]*10+dx*u,pz=p[2]*10+dz*u;
        struct Surface* floor=NULL;
        float h=find_floor(px,y+48,pz,&floor);
        if(!floor||fabsf(h-y)>52||floor->normal.y<.8f||
           (floor->type>=SURFACE_SHALLOW_QUICKSAND&&floor->type<=SURFACE_MOVING_QUICKSAND)||
           (floor->type>=SURFACE_INSTANT_WARP_1B&&floor->type<=SURFACE_INSTANT_WARP_1E)||
           !r_floor(px,pz,h,20,pos))return 0;
        if(!water_active&&find_water_level(px,pz)>h+40)return 0;
        y=h;
    }
    float start[]={p[0]*10,p[1]*10+85,p[2]*10},end[]={x,y+85,z};
    if(smb_ttm_stream_ray(start,end)<.999f)return 0;
    struct Surface* ceiling=NULL;
    float roof=find_ceil(x,y+5,z,&ceiling);
    if(ceiling&&roof-y<300)return 0;
    for(int i=0;i<8;i++){
        float a=i*.78539816f,edge[3];
        if(!r_floor(x+70*cosf(a),z+70*sinf(a),y,38,edge))return 0;
    }
    for(int i=0;i<3;i++){
        struct WallCollisionData walls={0};
        walls.x=x;walls.y=y;walls.z=z;walls.offsetY=35+95*i;walls.radius=85;
        if(find_wall_collisions(&walls))return 0;
    }
    return 1;
}
static void royale_adventure_drop(struct MarioState* m) {
    static unsigned scene,age,next,enabled,area;
    static int level=-1;
    if(r_playing()||!embedded_royale)return;
    int map=-1;
    if(gCurrLevelNum==LEVEL_CASTLE_GROUNDS||gCurrLevelNum==LEVEL_CASTLE_COURTYARD)map=15;
    else if(gCurrLevelNum!=LEVEL_CASTLE){
        for(int i=3;i<27;i++)if(stage_starts[i].level==gCurrLevelNum){map=i<18?i-3:i<21?16+i-18:15;break;}
        if(map<0&&gCurrCourseNum>=1&&gCurrCourseNum<=15)map=gCurrCourseNum-1;
    }
    unsigned allow=map>=0&&royale_adventure_items;
    SmbRoyaleFrame loot={0};
    loot.tick=frames+1;
    if(scene!=world_generation||level!=gCurrLevelNum||area!=gCurrAreaIndex||enabled!=allow){
        level=gCurrLevelNum;
        memset(royale.drops,0,sizeof royale.drops);
        embedded_royale(&loot);
        scene=world_generation;area=gCurrAreaIndex;enabled=allow;age=0;
        if(!royale.rng)royale.rng=(unsigned)SDL_GetPerformanceCounter()|1u;
        next=allow?r_drop_delay(adventure_items.frequency):0;
        if(next>60)next=60;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"ADVENTURE ITEMS level=%d map=%d enabled=%u\n",gCurrLevelNum,map,allow);
    }
    if(!allow||!active||host_dead||!m->floor||!embedded_health)return;
    unsigned long long pool=adventure_items.item_mask;
    if(!adventure_items.preset){
        for(int i=0;i<19;i++)pool&=~r_specials(i);
        pool|=r_specials(map);
    }
    loot.container_mask=pool&(R_ITEM(35)-R_ITEM(5));
    float p[]={snapshot.x,snapshot.y,snapshot.z};
    if(++age>=next&&(snapshot.grounded||water_active)){
        next=age+30;
        for(int j=0;j<24;j++){
            float a=(royale_random()%6283)*.001f,r=155+royale_random()%(j<12?475:140);
            float x=p[0]*10+r*cosf(a),z=p[2]*10+r*sinf(a),pos[3];
            if(!adventure_item_path(p,x,z,pos))continue;
            int kind=r_loot_kind(adventure_items.item_mask,adventure_items.preset,map);
            if(kind<0)break;
            if(kind<35){loot.drop=kind+1;memcpy(loot.drop_pos,pos,sizeof pos);}
            else{
                RoyaleDrop* d=royale.drops;
                for(int k=1;k<5;k++)if(royale.drops[k].expiry<d->expiry)d=&royale.drops[k];
                memcpy(d->xyz,pos,sizeof pos);d->type=kind-34;d->expiry=frames+540;
            }
            if(getenv("SMB_SMOKE"))fprintf(stderr,"ADVENTURE DROP kind=%d age=%u floor=%.1f,%.1f,%.1f\n",kind,age,pos[0],pos[1],pos[2]);
            next=age+r_drop_delay(adventure_items.frequency);break;
        }
    }
    embedded_royale(&loot);
    int heal=r_collect(p,frames,0,snapshot.percent<=0);
    if(heal&&snapshot.percent>0)embedded_health(-fminf(heal,snapshot.percent),0,0);
}
/* Camera input is sampled once per 30 Hz world tick. All native substeps
 * and viewports consume the same heading, including during hit lag. */
static void r_orbit_input(int seat){
    typeof(royale.orbit[0])* o=&royale.orbit[seat];
    const Uint8* keys=SDL_GetKeyboardState(NULL);
    int x=r_button(seat,SDL_CONTROLLER_BUTTON_DPAD_RIGHT)-r_button(seat,SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    int y=r_button(seat,SDL_CONTROLLER_BUTTON_DPAD_UP)-r_button(seat,SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    int reset=r_button(seat,SDL_CONTROLLER_BUTTON_RIGHTSTICK);
    if(!seat){
        x+=keys[SDL_SCANCODE_RIGHT]-keys[SDL_SCANCODE_LEFT];
        y+=keys[SDL_SCANCODE_UP]-keys[SDL_SCANCODE_DOWN];
        reset|=keys[SDL_SCANCODE_HOME];
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_ORBIT")){
        if(royale.tick>=200&&royale.tick<254){
            x=seat==0?1:seat==1?-1:0;
            y=seat==2?1:seat==3?-1:0;
        }
        if(royale.tick==300)reset=1;
    }
    /* Reserve the horizontal edges for target selection while out. */
    if(!(royale.alive&(1u<<seat)))x=0;
    if(x||y)o->returning=0;
    if(reset)o->returning=1;
    float dx=fminf(1,fmaxf(-1,x))*.064f,dy=fminf(1,fmaxf(-1,y))*.031f;
    if(o->returning){
        dx=fminf(.09f,fmaxf(-.09f,-o->yaw*.11f));
        dy=-o->elevation*.11f;
    }
    o->pan+=(dx-o->pan)*.36f;o->tilt+=(dy-o->tilt)*.36f;
    o->yaw=remainderf(o->yaw+o->pan,6.2831853f);
    o->elevation=fminf(1.29f-royale.pitch,fmaxf(.29f-royale.pitch,o->elevation+o->tilt));
    if(o->returning&&fabsf(o->yaw)+fabsf(o->elevation)+fabsf(o->pan)+fabsf(o->tilt)<.003f){
        o->returning=0;o->yaw=o->pan=o->elevation=o->tilt=0;
    }
}
static void r_orient_pad(unsigned seat,SmbInput* in){
    float c=cosf(royale.orbit[seat].yaw),s=sinf(royale.orbit[seat].yaw);
    float x=in->stick_x,y=in->stick_y;
    in->stick_x=c*x-s*y;in->stick_y=s*x+c*y;
    x=in->look_x;y=in->look_y;
    in->look_x=c*x-s*y;in->look_y=s*x+c*y;
}
static int r_split(void){return (royale.people&(royale.people-1))!=0;}
static void r_orbit_eye(unsigned seat){
    typeof(royale.orbit[0])* o=&royale.orbit[seat];
    int split=r_split();
    const float* p=split?((royale.alive&(1u<<seat))?royale.p[seat].xyz:royale.watch[seat].focus):royale.camera;
    float distance=split?(royale.state==R_INTRO?110:155):royale.zoom;
    float target=royale.pitch+o->elevation;
    /* Ease out ahead of the first falling segment, then return control
     * without resetting the orbit the player was using. */
    if(royale.sky_break&&royale.state==R_FIGHT){
        float t=(float)royale.tick-royale.sky_break;
        float u=fminf(1,fmaxf(0,fminf((t+42)/42,(260-t)/65)));
        u=u*u*(3-2*u);
        distance+=u*fmaxf(0,366-distance);
        target+=u*fmaxf(0,1.09f-target);
    }
    // Bias the current orbit rather than taking control from the player.
    // Budget space for the fighter, the rising glove and its live partner.
    float offset[3]={0},extra=0;
    if(royale.state==R_FIGHT&&royale.hand_tick&&
       ((battle.hand_death[0]&&battle.hand_death[0]<90)||
        (battle.hand_death[1]&&battle.hand_death[1]<90))){
        float lo[3]={0},hi[3]={0},extent=0;
        for(int j=0;j<2;j++){
            const SmbArenaHand* hand=&battle.hands[j];
            if(battle.hand_death[j]>=90||(!battle.hand_death[j]&&hand->hp<=0))continue;
            for(int k=0;k<3;k++){
                float v=hand->pos[k]-p[k]-(k==1?7:0);
                lo[k]=fminf(lo[k],v);hi[k]=fmaxf(hi[k],v);
            }
        }
        for(int k=0;k<3;k++){
            offset[k]=fmaxf(-35,fminf(35,(lo[k]+hi[k])*.36f));
            extent+=powf(fmaxf(hi[k]-offset[k],offset[k]-lo[k]),2);
        }
        extra=fmaxf(0,fminf(410,2.65f*(sqrtf(extent)+22))-distance);
    }
    for(int k=0;k<3;k++)o->ko_focus[k]+=(offset[k]-o->ko_focus[k])*.13f;
    o->ko_zoom+=(extra-o->ko_zoom)*(extra>o->ko_zoom?.34f:.08f);
    distance+=o->ko_zoom;
    float pitch=target;
    if(!royale.mode&&gCurrLevelNum==LEVEL_HMC){
        /* Low ceilings need flatter alternatives. Preserve stick yaw and
         * penalize pitch changes so adjacent triangles cannot swap views. */
        float from[]={p[0]*10,p[1]*10+70,p[2]*10};
        float preferred=fminf(1.18f,fmaxf(.16f,target-.16f));
        float best=-1e6f;
        distance=fminf(distance,172);
        for(int j=0;j<11;j++){
            float a=j==0?preferred:j==1&&o->distance?o->pitch:.105f+.142f*(j-1);
            float back=distance*10*cosf(a);
            float eye[]={from[0]+back*sinf(o->yaw),from[1]+distance*10*sinf(a),from[2]+back*cosf(o->yaw)};
            float clear=smb_ttm_stream_ray(from,eye);
            float score=distance*clear-33*fabsf(a-preferred)-(o->distance?25*fabsf(a-o->pitch):0);
            if(score>best){best=score;pitch=a;}
        }
        if(o->distance)pitch=o->pitch+fmaxf(-.08f,fminf(.065f,(pitch-o->pitch)*.34f));
        float back=distance*10*cosf(pitch);
        float eye[]={from[0]+back*sinf(o->yaw),from[1]+distance*10*sinf(pitch),from[2]+back*cosf(o->yaw)};
        float safe=fmaxf(16,distance*smb_ttm_stream_ray(from,eye)-5);
        o->distance=o->distance?fminf(safe,o->distance+fminf(5,(safe-o->distance)*.16f)):safe;
        o->pitch=pitch;
        if(getenv("SMB_SMOKE")&&royale.tick%15==0)fprintf(stderr,"SMB CAVE t=%u seat=%u distance=%.1f pitch=%.2f\n",royale.tick,seat,o->distance,pitch);
        return;
    }else if(!royale.mode){
        /* Check the actual orbit direction. Raise the eye over a wall or
         * shorten the boom under a ceiling, then ease back out in open air. */
        float from[]={p[0]*10,p[1]*10+70,p[2]*10};
        float best=-1;
        for(int j=0;j<5;j++){
            float a=fminf(1.34f,target+.16f*j);
            float d=distance*10*cosf(a);
            float eye[]={from[0]+d*sinf(o->yaw),from[1]+distance*10*sinf(a),from[2]+d*cosf(o->yaw)};
            float clear=smb_ttm_stream_ray(from,eye);
            if(clear>best){best=clear;pitch=a;}
            if(best>.985f||a>=1.34f)break;
        }
        if(best<.985f)distance=fminf(distance,fmaxf(24,distance*best-4));
    }
    if(!o->distance){o->distance=distance;o->pitch=pitch;}
    o->pitch+=fminf(.095f,fmaxf(-.038f,(pitch-o->pitch)*.45f));
    o->distance+=(distance-o->distance)*(distance<o->distance?.56f:.14f);
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_ORBIT")&&(royale.tick==260||royale.tick==370))
        fprintf(stderr,"SMB ORBIT tick=%u seat=%u yaw=%.3f pitch=%.3f distance=%.1f\n",royale.tick,seat,o->yaw,o->pitch,o->distance);
}
/* Slots 0..7 are fighters, 8..9 live Hands, 10 Bowser. Never put a
 * boss index in the fighter array, the controller map or the audio listener. */
static unsigned r_watch_targets(void){
    unsigned choices=royale.alive;
    if(royale.state==R_FIGHT&&royale.hand_tick&&!royale.reward)
        for(int j=0;j<2;j++)if(royale.hand_tick>SMB_HAND_STAGGER*j&&battle.hands[j].hp>0&&!battle.hand_death[j])choices|=1u<<(8+j);
    if(royale.state==R_BOSS&&royale.boss_hp>0&&!royale.reward&&smb_bowser.object&&
       smb_bowser.generation==world_generation)choices|=1u<<10;
    return choices;
}
static int r_next_watch(int from,int step,unsigned choices){
    for(int k=0;k<11;k++){
        from=(from+step+11)%11;
        if(choices&(1u<<from))break;
    }
    return from;
}
static void r_watch(int seat,unsigned choices){
    typeof(royale.watch[0])* w=&royale.watch[seat];
    int x=r_button(seat,SDL_CONTROLLER_BUTTON_DPAD_RIGHT)-r_button(seat,SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    if(!seat){
        const Uint8* keys=SDL_GetKeyboardState(NULL);
        x+=keys[SDL_SCANCODE_RIGHT]-keys[SDL_SCANCODE_LEFT];
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_WATCH")&&!getenv("SMB_R_PADS"))
        x=royale.tick==366||royale.tick==395?-1:royale.tick==425?1:0;
    x=(x>0)-(x<0);
    int tap=x&&x!=w->held;
    w->held=x;
    int previous=w->target,cut=0;
    if(w->fade)w->fade--;
    if(royale.alive&(1u<<seat)){
        if(w->target!=seat){w->fade=4;royale.orbit[seat].distance=0;}
        w->target=w->next=seat;w->hold=0;
        return;
    }
    if(w->hold>royale.tick){
        SmbNpc body={0};
        if(!embedded_npc(seat,NULL,&body)&&body.position[1]>royale.p[seat].xyz[1]-90)
            for(int k=0;k<3;k++)w->focus[k]+=.45f*(body.position[k]-w->focus[k]);
        if(w->hold-royale.tick<=3)w->fade=5+w->hold-royale.tick;
        return;
    }
    if(!choices)return; /* simultaneous KOs awaiting fresh stocks */
    if(!(choices&(1u<<w->target))){
        w->target=w->next=r_next_watch(w->target,1,choices);
        w->fade=5;cut=1;
    }else{
        if(w->fade==5&&w->target!=w->next){
            if(choices&(1u<<w->next)){w->target=w->next;cut=1;}
            else w->next=w->target;
        }
        if(tap){
            w->next=r_next_watch(w->next,x,choices);
            w->fade=w->next!=w->target?8:0;
        }
    }
    const float* pos=w->target<8?royale.p[w->target].xyz:
        w->target==10?royale.boss:battle.hands[w->target-8].pos;
    for(int k=0;k<3;k++){
        float v=k==1&&(battle.warp&(1u<<w->target))?fminf(pos[k],royale.arena[1]+18):pos[k];
        w->focus[k]+=(v-w->focus[k])*(cut?1.f:.39f);
    }
    if(cut){
        royale.orbit[seat].distance=0;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB WATCH seat=%d tick=%u from=%d target=%d choices=%x\n",seat,royale.tick,previous,w->target,choices);
    }
}
static void r_focus(void){
    float lo[3],hi[3];int count=0;
    unsigned track=royale.people&royale.alive;
    if(!track)track=royale.alive;
    unsigned lead=0;while(lead<7&&!(track&(1u<<lead)))lead++;
    royale.listener=lead;royale.visible=0;
    if(royale.state==R_BOSS&&!royale.reward&&smb_bowser.object&&smb_bowser.generation==world_generation){
        royale.boss[0]=smb_bowser.object->oPosX*.1f;
        royale.boss[1]=smb_bowser.object->oPosY*.1f;
        royale.boss[2]=smb_bowser.object->oPosZ*.1f;
    }
    unsigned choices=r_watch_targets();
    track=royale.people&royale.alive;
    for(int s=0;s<4;s++)if(royale.people&(1u<<s)){
        r_watch(s,choices);
        if(royale.alive&(1u<<s))continue;
        int id=royale.watch[s].target;
        if(id<8&&(royale.alive&(1u<<id))){
            track|=1u<<id;
            if(!r_split())royale.listener=id;
            if(!royale.mode){
                struct Surface* floor=NULL;float* pos=royale.p[id].xyz;
                find_floor(pos[0]*10,pos[1]*10+65,pos[2]*10,&floor);
                if(floor&&floor->room>0&&floor->room<=63)r_rooms|=1ULL<<(floor->room-1);
            }
        }
    }
    if(royale.state==R_INTRO||!track)track=1u<<lead;
    for(int n=0;n<=8;n++){
        if(n==8&&royale.state!=R_BOSS)break;
        if(n<8&&!(royale.alive&(1u<<n)))continue;
        if(!royale.mode&&!(track&(1u<<n))){
            if(royale.state==R_INTRO)continue;
            int close=0;
            for(int k=0;k<8;k++)if((track&(1u<<k))&&r_dist(royale.p[k].xyz,royale.p[n].xyz)<78&&
                fabsf(royale.p[k].xyz[1]-royale.p[n].xyz[1])<45&&r_clear(royale.p[k].xyz,royale.p[n].xyz))close=1;
            if(!close)continue;
        }
        royale.visible|=1u<<n;
        /* Never pull the cave camera anchor through a partition to frame a CPU. */
        if(!royale.mode&&gCurrLevelNum==LEVEL_HMC&&track&&!(track&(1u<<n)))continue;
        for(int k=0;k<3;k++){
            float v=n==8?royale.boss[k]:royale.p[n].xyz[k];
            if(k==1&&(battle.warp&(1u<<n)))v=fminf(v,royale.arena[1]+18);
            if(!count)lo[k]=hi[k]=v;else {lo[k]=fminf(lo[k],v);hi[k]=fmaxf(hi[k],v);}
        }
        count++;
    }
    if(!count)return;
    /* Compute pitch once per host frame so interpolation does not change
     * the simulation or flip the left/right controls in narrow courses. */
    float rate=royale.zoom?(!royale.mode&&gCurrLevelNum==LEVEL_HMC?.34f:.14f):1.f;
    for(int k=0;k<3;k++)royale.camera[k]+=(.5f*(lo[k]+hi[k])-royale.camera[k])*rate;
    float span=fmaxf((hi[0]-lo[0])*1.3f,(hi[2]-lo[2])*1.28f+(hi[1]-lo[1]));
    royale.zoom+=((royale.mode?134:royale.state==R_INTRO?112:161)+span-royale.zoom)*rate;
    if(!r_split()&&!(royale.alive&1)&&choices){
        memcpy(royale.camera,royale.watch[0].focus,12);
        royale.zoom=royale.watch[0].target>=8?171:152;
    }
    if(royale.sky_break&&royale.state==R_FIGHT&&!r_split()){
        float t=(float)royale.tick-royale.sky_break;
        float u=fminf(1,fmaxf(0,fminf((t+42)/42,(260-t)/65)));
        for(int k=0;k<3;k+=2)royale.camera[k]*=1-.42f*u*u;
    }
    for(unsigned i=0;i<4;i++)if(royale.people&(1u<<i))r_orbit_eye(i);
}
static int royale_view(struct Camera* c) {
    if(!r_playing()||!c||!royale.zoom)return 0;
    int orbit=!r_split()&&royale.state!=R_END&&royale.orbit[0].distance>0;
    float pitch=orbit?royale.orbit[0].pitch:royale.pitch;
    float yaw=orbit?royale.orbit[0].yaw:0;
    float distance=orbit?royale.orbit[0].distance:royale.zoom;
    float lift=distance*sinf(pitch),back=distance*cosf(pitch);
    int preview=!royale.mode&&royale.map==15&&getenv("SMB_SMOKE")&&getenv("SMB_R_TOUR")&&royale.tick<=37;
    if(preview){lift=35;back=600;}
    int card=royale.mode&&getenv("SMB_SMOKE")&&getenv("SMB_R_CARD");
    if(card){lift=royale.mode==R_DUOS?80:81;back=royale.mode==R_DUOS?136:135;yaw=0;}
    for(int k=0;k<3;k++){
        float target=preview?(k==1?1470:k==2?-2100:0):(royale.camera[k]+(orbit?royale.orbit[0].ko_focus[k]:0)+(k==1?7:0))*10;
        if(card)target=10*(royale.arena[k]+(k==1?(royale.mode==R_DUOS?14:royale.map?22:8):0));
        c->focus[k]=gLakituState.focus[k]=gLakituState.curFocus[k]=gLakituState.goalFocus[k]=target;
        c->pos[k]=gLakituState.pos[k]=gLakituState.curPos[k]=gLakituState.goalPos[k]=target+(k==1?lift:k==2?back*cosf(yaw):back*sinf(yaw))*10;
    }
    c->yaw=c->nextYaw=0;gLakituState.roll=0;return 1;
}

static void r_notice(const char* text){
    snprintf(royale.notice,sizeof royale.notice,"%s",text);royale.notice_until=royale.tick+72;
}
/* Native coin pickup on the proxy would otherwise credit the first
 * survivor. Let the per-actor collision pass consume each coin once. */
int smb_royale_owns_caps(void){return royale.state!=R_OFF;}
int smb_royale_coin_owner(void){return royale.state!=R_OFF;}
static void r_earn(unsigned seat,int value,int red,int mushroom){
    if(royale.mode!=R_COURSE||royale.state!=R_FIGHT||seat>=8||!(royale.alive&(1u<<seat)))return;
    RoyaleFighter* p=&royale.p[seat];
    unsigned old=p->coins;
    p->coins+=value;
    if(red)p->reds++;
    if(!mushroom&&p->coins/50==old/50&&!(red&&p->reds%8==0))return;
    if(p->turbo_until<royale.tick+120*30)p->turbo_until=royale.tick+120*30;
    char text[92];snprintf(text,sizeof text,"%s   /   TURBO   1.25x   /   2:00",p->name);
    r_notice(text);
    fprintf(stderr,"SMB TURBO award seat=%u coins=%u reds=%u mushroom=%d tick=%u until=%u\n",
        seat,p->coins,p->reds,mushroom,royale.tick,p->turbo_until);
}
int smb_royale_mushroom(struct Object* item){
    if(!smb_royale_no_course_stars())return 0;
    if(royale.state!=R_FIGHT||!item||!(item->activeFlags&ACTIVE_FLAG_ACTIVE)||
       (item->header.gfx.node.flags&GRAPH_RENDER_INVISIBLE))return 1;
    int nearest=-1;float best=0;
    for(int i=0;i<8;i++)if((royale.alive&~royale.platforms)&(1u<<i)){
        float* p=royale.p[i].xyz;
        float dy=item->oPosY-p[1]*10;
        float dist=hypotf(item->oPosX-p[0]*10,item->oPosZ-p[2]*10);
        if(dy>=-50&&dy<=175&&dist<=fmaxf(80,45+item->hitboxRadius)&&(nearest<0||dist<best)){
            nearest=i;best=dist;
        }
    }
    if(nearest>=0){
        r_earn(nearest,0,0,1);
        item->activeFlags=ACTIVE_FLAG_DEACTIVATED;
        play_sound(SOUND_GENERAL_COLLECT_1UP,gDefaultSoundArgs);
    }
    return 1;
}
static struct Object* r_reward_star;
static void r_remove_reward(void){
    if(r_reward_star&&royale_scene==world_generation&&r_reward_star->behavior==segmented_to_virtual(bhvStaticObject))
        r_reward_star->activeFlags=ACTIVE_FLAG_DEACTIVATED;
    r_reward_star=NULL;
}
/* A team is eliminated only when its final stock is gone. A star
 * collector outranks every surviving team regardless of remaining HP. */
static unsigned r_clock_winner(void){
    RStanding values[8];r_standings_values(values);
    unsigned best=99;int tied=0;
    for(unsigned i=0;i<8;i++)if(royale.alive&(1u<<i)){
        if(best<8&&r_team(i)==r_team(best))continue;
        int order=best==99?1:r_compare(values[r_team(i)],values[r_team(best)]);
        if(order>0){best=i;tied=0;}
        else if(!order)tied=1;
    }
    return tied?99:best;
}
static void r_places(unsigned winner,int finished){
    RStanding values[8];r_standings_values(values);
    unsigned winning_team=winner<8?r_team(winner):99;
    for(unsigned i=0;i<8;i++)if(r_roster()&(1u<<i)){
        RoyaleFighter* p=&royale.p[i];
        unsigned team=r_team(i);
        if(finished&&(royale.shared&(1u<<i))){p->place=1;continue;}
        if(p->place||(!finished&&values[team].lives))continue;
        unsigned rank=1;
        if(team!=winning_team)for(unsigned j=0;j<8;j++)
            if(j==winning_team||r_compare(values[j],values[team])>0)rank++;
        p->place=rank;
    }
}
/* One-shot result fanfares use the player's own HALPST files. Stop at
 * the first backwards link, even on tracks with a looping tail. */
static SDL_SpinLock result_lock;
static SDL_atomic_t result_quiet;
static short* stage_pcm;
static unsigned stage_size,stage_cursor,stage_loop;
static int stage_seq;
extern const char* sound_pick(int,int*);
static void sound_stage_stop(void){
    SDL_AtomicLock(&result_lock);
    short* old=stage_pcm;stage_pcm=NULL;stage_cursor=stage_size=0;
    SDL_AtomicUnlock(&result_lock);free(old);
    if(stage_seq)stop_background_music(stage_seq);
    stage_seq=0;
}
static short* result_pcm;
static unsigned result_samples,result_at;
static Sint16 select_pcm[64000];
static unsigned select_samples,select_at;
void smb_result_select_load(const Sint16* pcm,unsigned frames){
    SDL_AtomicLock(&result_lock);
    select_samples=select_at=frames>32000?64000:frames*2;
    memcpy(select_pcm,pcm,select_samples*sizeof *pcm);
    SDL_AtomicUnlock(&result_lock);
}
static void r_stop_fanfare(void){
    SDL_AtomicLock(&result_lock);
    short* old=result_pcm;
    result_pcm=NULL;result_at=result_samples=0;
    SDL_AtomicUnlock(&result_lock);
    free(old);
}
/* SM64 can feed SDL from a worker thread. Do no I/O or allocation here. */
int smb_host_mix_results(const void* input,void* output,unsigned bytes){
    SDL_AtomicLock(&result_lock);
    unsigned left=result_samples-result_at;
    int quiet=SDL_AtomicGet(&result_quiet);
    if(quiet)memset(output,0,bytes);
    if(left){
        if(!quiet)memcpy(output,input,bytes);
        unsigned n=left<bytes/2?left:bytes/2;
        SDL_MixAudioFormat(output,(const Uint8*)(result_pcm+result_at),AUDIO_S16SYS,n*2,SDL_MIX_MAXVOLUME);
        result_at+=n;
    }
    if(!quiet&&!left&&stage_cursor<stage_size){
        memcpy(output,input,bytes);
        for(unsigned k=0;k<bytes/2;k++){
            int v=((short*)output)[k]+stage_pcm[stage_cursor++]*.42f;
            ((short*)output)[k]=v>32767?32767:v< -32768?-32768:v;
            if(stage_cursor==stage_size){if(stage_loop>=stage_size)break;stage_cursor=stage_loop;}
        }
        left=1;
    }
    unsigned select_left=select_samples-select_at;
    if(select_left){
        if(!quiet&&!left)memcpy(output,input,bytes);
        unsigned n=select_left<bytes/2?select_left:bytes/2;
        SDL_MixAudioFormat(output,(const Uint8*)(select_pcm+select_at),AUDIO_S16SYS,n*2,44);
        select_at+=n;
    }
    SDL_AtomicUnlock(&result_lock);
    return quiet||left!=0||select_left!=0;
}
static unsigned r_be32(const unsigned char* b){
    return ((unsigned)b[0]<<24)|(b[1]<<16)|(b[2]<<8)|b[3];
}
static unsigned r_samples(unsigned n){return n/16*14+(n%16>2?n%16-2:0);}
/* Duos presents both teammates even when only one grabbed the star.
 * Keep the announcement separate from ranking and the shared-win layout. */
static unsigned r_presented(unsigned winner){
    if(winner>=8||royale.failed||royale.boss_win)return 0;
    if(royale.shared)return royale.shared;
    int mate=royale.mode==R_DUOS?r_partner(winner):-1;
    return (1u<<winner)|(mate>=0?1u<<mate:0);
}
/* Bank entries are indexed by fighter, independent of controller or podium slot.
 * The added roster uses stereo records and a different ordering. */
int r_name_clip(unsigned fighter){
    static const unsigned char stock[]={0,1,5,10,15,16,18,20,21,22,24,26,27,29,11,13,30,31,33,32,4,19,2,12,28,6};
    static const unsigned char extra[]={53,55,54,57,58,56,59};
    if(fighter<sizeof stock)return stock[fighter];
    if(fighter>=34&&fighter<34+sizeof extra)return extra[fighter-34];
    return -1;
}
/* The duo banner leads with the winner, even when their partner has
 * a lower port. Shared standings list every tied seat in port order. */
static unsigned r_next_announced(unsigned* remaining){
    unsigned i=royale.winner;
    if(royale.shared||i>=8||!(*remaining&(1u<<i))){
        i=0;
        while(!(*remaining&(1u<<i)))i++;
    }
    *remaining&=~(1u<<i);
    return i;
}

static FILE* sound_file(const char* name,const char* ext){
    char path[2048];const char* root=getenv("MELEE_FILES_DIR");
    if(!root||!name||strstr(name,"..")||strlen(root)>1800)return NULL;
    snprintf(path,sizeof path,"%s/audio/%s.%s",root,name,ext);return fopen(path,"rb");
}
short* smb_track_loop(const char* name,unsigned* length,unsigned* loop){
    if(loop)*loop=~0u;
    unsigned offsets[2048],starts[2048],blocks=0;
    FILE* file=sound_file(name,"hps");if(!file)return NULL;
    unsigned char header[128],block[32];short* pcm=NULL;unsigned char* data=NULL;
    if(fread(header,1,128,file)!=128||memcmp(header," HALPST\0",8)||r_be32(header+12)!=2)goto done;
    unsigned rate=r_be32(header+8),total=r_samples(r_be32(header+24))+1,frames=0,pos=128;
    if(rate<16000||rate>48000||total>rate*900||!total)goto done;
    pcm=malloc(total*4);data=malloc(65536);
    if(!pcm||!data)goto done;
    int hist[2][2]={{0}},coef[2][16];
    for(int c=0;c<2;c++)for(int k=0;k<16;k++){
        unsigned char* q=header+32+c*56+2*k;coef[c][k]=(short)(q[0]*256+q[1]);
    }
    while(frames<total){
        if(pos>67108864||fseek(file,pos,SEEK_SET)||fread(block,1,32,file)!=32)goto done;
        unsigned bytes=r_be32(block),last=r_be32(block+4),next=r_be32(block+8);
        if(!bytes||bytes>65536||bytes%2||last>=bytes||fread(data,1,bytes,file)!=bytes)goto done;
        unsigned count=r_samples(last+1);
        if(count>total-frames)count=total-frames;
        for(int c=0;c<2;c++){
            unsigned char* b=data+c*bytes/2;
            for(unsigned j=0;j<count;j++){
                unsigned base=j/14*8,ps=b[base],p=(ps>>4)*2;
                if(base+7>=bytes/2||p>=16)goto done;
                int v=b[base+1+j%14/2];v=j&1?v&15:v>>4;if(v>=8)v-=16;
                int s=(v*(1LL<<(ps&15))*2048+coef[c][p]*hist[c][0]+coef[c][p+1]*hist[c][1]+1024)>>11;
                s=s>32767?32767:s< -32768?-32768:s;
                hist[c][1]=hist[c][0];hist[c][0]=s;
                pcm[2*(frames+j)+c]=(short)(s*.50f);
            }
        }
        if(loop&&blocks<2048){offsets[blocks]=pos;starts[blocks++]=frames;}
        frames+=count;
        if(loop&&next<=pos)for(unsigned j=0;j<blocks;j++)if(offsets[j]==next){
            *loop=(unsigned)((unsigned long long)starts[j]*32000/rate);break;
        }
        if(next<=pos||next==0xffffffffu)break;
        pos=next;
    }
    if(!frames)goto done;
    if(rate!=32000){
        SDL_AudioCVT cvt;
        if(SDL_BuildAudioCVT(&cvt,AUDIO_S16SYS,2,rate,AUDIO_S16SYS,2,32000)<0)goto done;
        cvt.len=frames*4;cvt.buf=malloc(cvt.len*cvt.len_mult);
        if(!cvt.buf)goto done;
        memcpy(cvt.buf,pcm,cvt.len);
        if(SDL_ConvertAudio(&cvt)<0){free(cvt.buf);goto done;}
        free(pcm);pcm=(short*)cvt.buf;frames=cvt.len_cvt/4;
    }

    if(loop&&*loop>=frames)*loop=~0u;
    *length=frames;free(data);fclose(file);return pcm;
done:
    free(data);free(pcm);fclose(file);return NULL;
}
int smb_bank(const char* name,int index,short** out,unsigned* length){
    FILE* fp=sound_file(name,"ssm");if(!fp)return 0;
    unsigned char header[16],v[136],*raw=NULL;int result=0;
    if(fread(header,1,16,fp)!=16)goto done;
    unsigned count=r_be32(header+8),bytes=r_be32(header+4);
    if(count>4096||!count)goto done;
    if(index<0){result=count;goto done;}
    if(index>=count)goto done;
    for(int n=0;n<=index;n++){
        if(fread(v,1,8,fp)!=8)goto done;
        unsigned ch=r_be32(v);if(ch<1||ch>2||fread(v+8,64,ch,fp)!=ch)goto done;
    }
    unsigned rate=r_be32(v+4),start=r_be32(v+20),end=r_be32(v+16);
    /* A bank can end at a DSP frame boundary with its final marker
       pointing just past the last complete frame. Never read padding. */
    if(bytes&&bytes<0x80000000u&&end/2>=bytes&&end/2-bytes<=1)end=bytes*2-1;
    if(rate<4000||rate>48000||start>=end||end/2>=bytes||(start&15)!=2||end-start>4000000)goto done;
    unsigned len=end/2-start/2+2;
    raw=malloc(len);if(!raw||fseek(fp,(long)(start/2)-1-(long)bytes,SEEK_END)||fread(raw,1,len,fp)!=len)goto done;
    unsigned samples=r_samples(end-start+3);
    short* dst=calloc(2+(unsigned)(samples*32000ULL/rate),4);if(!dst)goto done;
    int a=0,b=0;unsigned pos=0;
    for(unsigned j=0;j<samples;j++){
        unsigned ix=j/14*8;
        if(ix+1+j%14/2>=len)break;
        int ps=raw[ix],k=(ps>>4)*4+24;if(k>52)break;
        int q=raw[ix+1+j%14/2];q=j&1?q&15:q>>4;if(q>=8)q-=16;
        int value=(q*(1LL<<(ps&15))*2048+(short)(v[k]*256+v[k+1])*(long long)a+(short)(v[k+2]*256+v[k+3])*(long long)b+1024)>>11;
        b=a;a=value>32767?32767:value< -32768?-32768:value;
        while(pos<(j+1)*32000ULL/rate){dst[2*pos]=dst[2*pos+1]=a;pos++;}
    }
    if(!pos){free(dst);goto done;}
    *out=dst;*length=pos;result=1;
done: free(raw);fclose(fp);return result;
}
static void sound_stage_tick(void){
    static int previous=-1;
    int index=-1;
    if(royale.state>=R_INTRO&&royale.state<=R_BOSS)
        index=royale.mode?16+3*(royale.mode-1)+royale.map:royale.map;
    else if(!royale.state&&gCurrCourseNum>=1&&gCurrCourseNum<=15)index=22+gCurrCourseNum-1;
    else if(!royale.state&&gCurrLevelNum==LEVEL_CASTLE_GROUNDS)index=37;
    if(index==previous)return;
    previous=index;sound_stage_stop();
    if(index<0)return;
    int seq=0;
    const char* name=sound_pick(index,&seq);
    if(name){
        unsigned len=0,loop;short* pcm=smb_track_loop(name,&len,&loop);
        if(!pcm)return;
        SDL_AtomicLock(&result_lock);stage_pcm=pcm;stage_size=len*2;stage_loop=loop<len?loop*2:stage_size;SDL_AtomicUnlock(&result_lock);
    }else if(!seq)return;
    unsigned old=get_current_background_music();
    if(old!=0xffff)stop_background_music(old);
    if(seq){stage_seq=seq;play_music(0,seq,0);}
}
static int r_shared_spoken;
static int r_shared_names(short* pcm,unsigned frames,unsigned char* scratch,unsigned mask){
    const char* root=getenv("MELEE_FILES_DIR");char path[2048];
    if(!root||strlen(root)>1900)return 0;
    snprintf(path,sizeof path,"%s/audio/us/nr_name.ssm",root);
    FILE* f=fopen(path,"rb");if(!f)return 0;
    int ok=0;
    /* Classic mode uses bank nr_1p, entry 4 (40004) for the full AND. */
    unsigned char classic[808],*conjunction=NULL;
    snprintf(path,sizeof path,"%s/audio/us/nr_1p.ssm",root);
    FILE* solo=fopen(path,"rb");
    if(!solo)goto done;
    if(fread(classic,1,sizeof classic,solo)!=sizeof classic||r_be32(classic+8)<5)goto done;
    unsigned cursor=16;
    for(unsigned i=0;i<=4;i++){
        if(cursor+72>sizeof classic)goto done;
        unsigned channels=r_be32(classic+cursor);
        if(channels!=1&&channels!=2)goto done;
        conjunction=classic+cursor;cursor+=8+64*channels;
    }
    unsigned char header[4720],*entry[60];
    if(fread(header,1,sizeof header,f)!=sizeof header||r_be32(header+8)!=60)goto done;
    unsigned bytes=r_be32(header+4),off=16;
    if(bytes>2000000)goto done;
    for(unsigned i=0;i<60;i++){
        if(off+72>sizeof header)goto done;
        entry[i]=header+off;
        unsigned channels=r_be32(entry[i]);
        if(channels!=1&&channels!=2)goto done;
        off+=8+64*channels;
    }
    /* Schedule in the same samples as the fanfare, with one AND before
     * the last name. Read channel one for a centered voice. */
    unsigned at=(56-(royale.reward?16:0))*32000/30;
    unsigned left=smb_seat_count(mask);
    short* speech=calloc(frames,sizeof(short));if(!speech)goto done;
    while(mask){
        unsigned i=r_next_announced(&mask);
        int name=r_name_clip(royale.p[i].character);
        if(name<0)goto fail;
        for(int join=left==1;join>=0;join--){
            int clip=join?4:name;
            FILE* bank=join?solo:f;
            unsigned bank_size=join?r_be32(classic+4):bytes;
            unsigned char* v=(join?conjunction:entry[clip])+8;
            unsigned rate=r_be32(v-4),start=r_be32(v+12),end=r_be32(v+8);
            if(rate<8000||rate>48000||end/2>=bank_size||start>=end||
               end-start>=65536||(start&15)!=2)goto fail;
            unsigned len=end/2-start/2+2;
            if(fseek(bank,(long)(start/2)-1-(long)bank_size,SEEK_END)||fread(scratch,1,len,bank)!=len)goto fail;
            unsigned first=0,last=len/8*14;
            if(last>len/8*14||at+((last-first)*32000/rate)>frames)goto fail;
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB SHARED %s seat=%u fighter=%u clip=%d sample=%u\n",
                join?"AND":"NAME",i,royale.p[i].character,clip,at);
            int a=0,b=0,coef[16];
            for(int k=0;k<16;k++)coef[k]=(short)(v[16+k*2]*256+v[17+k*2]);
            for(unsigned j=0;j<last;j++){
                unsigned ix=j/14*8,ps=scratch[ix],k=(ps>>4)*2;if(k>14)goto fail;
                int q=scratch[ix+1+j%14/2];q=j&1?q&15:q>>4;if(q>=8)q-=16;
                int value=(q*(1LL<<(ps&15))*2048+coef[k]*(long long)a+coef[k+1]*(long long)b+1024)>>11;
                b=a;a=value>32767?32767:value< -32768?-32768:value;
                if(j<first)continue;
                float gain=(join?.62f:.82f)*fminf(1,fminf(j-first,last-j)/(join?150.f:32.f));
                unsigned from=(j-first)*32000/rate,to=(j-first+1)*32000/rate;
                for(unsigned n=from;n<to;n++)
                    speech[at+n]=(short)(gain*(b+(a-b)*(float)(n-from+1)/(to-from)));
            }
            /* Keep the original rate and consonants. Trim only quiet padding
             * beyond a 35 ms tail, then leave a short breath between calls. */
            unsigned span=(last-first)*32000/rate,tail=span;
            while(tail&&abs(speech[at+tail-1])<96)tail--;
            if(tail+1120<span){
                memset(speech+at+tail+1120,0,(span-tail-1120)*sizeof(short));
                span=tail+1120;
            }
            at+=span+(join?4480:6400);
            if(at>frames)goto fail;
        }
        left--;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_CALL_TEST")&&getenv("SMB_R_PATH")){
        snprintf(path,sizeof path,"%s/call.pcm",getenv("SMB_R_PATH"));
        FILE* trace=fopen(path,"wb");if(trace){fwrite(speech,sizeof(short),at,trace);fclose(trace);}
    }
    for(unsigned n=0;n<at;n++)for(int ch=0;ch<2;ch++){
        short* sample=pcm+2*n+ch;
        float duck=1-.35f*fminf(1,fminf(n,at-n)/1600.f);
        *sample=(short)fmaxf(-32768,fminf(32767,*sample*duck+speech[n]));
    }
    ok=1;
fail:
    free(speech);
done:
    if(solo)fclose(solo);
    fclose(f);
    return ok;
}
static void r_fanfare(unsigned winner){
    static const char* series[]={"fzero","dk","fox","flat","kirby","mario","link","mario",
        "mario","emb","poke","nes","mario","poke","ice","poke","samus","yoshi","link",
        "link","fox","link","mario","emb","poke","link"};
    static const char* extra[]={"fox","dk","poke","nes","sonic","kirby","sonic"};
    unsigned id=winner<8?royale.p[winner].character:99;
    const char* track=id<26?series[id]:id>=34&&id<=40?extra[id-34]:"good";
    char path[2048]={0};FILE* file=NULL;
    for(int i=0;i<3&&!file;i++){
        const char* root=getenv(i==0?"SM64_MELEE_LIBRARY":i==1?"SMB_SELECTION_ART":"SMB_R_AUDIO_DIR");
        if(!root||strlen(root)>1800||(i==2&&!getenv("SMB_SMOKE")))continue;
        int n=(int)strlen(root);
        if(i<2)while(n&&root[n-1]!='/'&&root[n-1]!='\\')n--;
        snprintf(path,sizeof path,"%.*s%s%s%s.hps",n,root,i<2?"../melee-embedded/assets/audio/":"/",
            winner<8?"ff_":"",winner<8?track:"gameover");
        file=fopen(path,"rb");
    }
    unsigned mask=r_presented(winner),count=smb_seat_count(mask);
    if(!file){
        fprintf(stderr,"SMB RESULTS music missing %s\n",path);
        if(count>1){
            /* Keep shared name calls available without a fanfare. */
            unsigned frames=(4+3*count)*32000;
            short* speech=calloc(frames,4);
            unsigned char* scratch=malloc(65536);
            if(speech&&scratch){
                r_shared_spoken=r_shared_names(speech,frames,scratch,mask);
                r_stop_fanfare();
                SDL_AtomicLock(&result_lock);
                result_pcm=speech;result_samples=frames*2;speech=NULL;
                SDL_AtomicUnlock(&result_lock);
            }
            free(speech);free(scratch);
        }
        return;
    }
    unsigned char header[128],block[32];short* pcm=NULL;unsigned char* data=NULL;
    if(fread(header,1,128,file)!=128||memcmp(header," HALPST\0",8)||r_be32(header+12)!=2)goto done;
    unsigned rate=r_be32(header+8),total=r_samples(r_be32(header+24))+1,frames=0,pos=128;
    if(rate<16000||rate>48000||total>rate*30||!total)goto done;
    pcm=malloc(total*4);data=malloc(65536);
    if(!pcm||!data)goto done;
    int hist[2][2]={{0}},coef[2][16];
    for(int c=0;c<2;c++)for(int k=0;k<16;k++){
        unsigned char* q=header+32+c*56+2*k;coef[c][k]=(short)(q[0]*256+q[1]);
    }
    while(frames<total){
        if(pos>8388608||fseek(file,pos,SEEK_SET)||fread(block,1,32,file)!=32)goto done;
        unsigned bytes=r_be32(block),last=r_be32(block+4),next=r_be32(block+8);
        if(!bytes||bytes>65536||bytes%2||last>=bytes||fread(data,1,bytes,file)!=bytes)goto done;
        unsigned count=r_samples(last+1);
        if(count>total-frames)count=total-frames;
        for(int c=0;c<2;c++){
            unsigned char* b=data+c*bytes/2;
            for(unsigned j=0;j<count;j++){
                unsigned base=j/14*8,ps=b[base],p=(ps>>4)*2;
                if(p>=16)goto done;
                int v=b[base+1+j%14/2];v=j&1?v&15:v>>4;if(v>=8)v-=16;
                int s=(v*(1<<(ps&15))*2048+coef[c][p]*hist[c][0]+coef[c][p+1]*hist[c][1]+1024)>>11;
                s=s>32767?32767:s< -32768?-32768:s;
                hist[c][1]=hist[c][0];hist[c][0]=s;
                pcm[2*(frames+j)+c]=(short)(s*.50f);
            }
        }
        frames+=count;
        if(next<=pos||next==0xffffffffu)break;
        pos=next;
    }
    if(!frames)goto done;
    if(rate!=32000){
        SDL_AudioCVT cvt;
        if(SDL_BuildAudioCVT(&cvt,AUDIO_S16SYS,2,rate,AUDIO_S16SYS,2,32000)<0)goto done;
        cvt.len=frames*4;cvt.buf=malloc(cvt.len*cvt.len_mult);
        if(!cvt.buf)goto done;
        memcpy(cvt.buf,pcm,cvt.len);
        if(SDL_ConvertAudio(&cvt)<0){free(cvt.buf);goto done;}
        free(pcm);pcm=(short*)cvt.buf;frames=cvt.len_cvt/4;
    }
    if(count>1){
        unsigned required=(4+3*count)*32000;
        if(frames<required){
            short* extended=realloc(pcm,required*4);
            if(extended){pcm=extended;memset(pcm+2*frames,0,(required-frames)*4);frames=required;}
        }
        r_shared_spoken=r_shared_names(pcm,frames,data,mask);
    }
    r_stop_fanfare();
    SDL_AtomicLock(&result_lock);
    result_pcm=pcm;result_samples=frames*2;pcm=NULL;
    SDL_AtomicUnlock(&result_lock);
    fprintf(stderr,"SMB RESULTS music=%s frames=%u rate=%u\n",winner<8?track:"gameover",frames,rate);
done:
    free(data);free(pcm);fclose(file);
}
/* One snapshot per mode, port and fighter. CPUs participate in scoring only.
 * Explicit little-endian words keep the two Windows editions interoperable. */
typedef struct {
    Uint32 magic,version;
    RoyaleRecord rows[3][4][64];
    Uint32 checksum;
} RBook;
static Uint32 r_checksum(const RBook* b){
    const unsigned char* bytes=(const unsigned char*)b;
    Uint32 hash=2166136261u;
    for(size_t j=0;j<offsetof(RBook,checksum);j++)hash=(hash^bytes[j])*16777619u;
    return hash;
}
static RBook r_book;
static int r_load_book(char file[2048]){
    int test=getenv("SMB_SMOKE")!=NULL;
    char* dir=test?NULL:SDL_GetPrefPath("Super Melee 64","Royale");
    if(!test&&!dir)return 0;
    const char* path=test?getenv("SMB_R_PATH"):dir;
    int len=snprintf(file,2048,"%s/records-v1.dat",path?path:"");
    SDL_free(dir);
    if(len<1||len>=2048||(test&&(!path||!*path)))return 0;
    memset(&r_book,0,sizeof r_book);
    r_book.magic=0x524f5931;r_book.version=1;
    SDL_RWops* in=SDL_RWFromFile(file,"rb");
    if(in){
        int ok=SDL_RWsize(in)==sizeof r_book&&SDL_RWread(in,&r_book,sizeof r_book,1)==1;
        SDL_RWclose(in);
        if(!ok||r_book.magic!=0x524f5931||r_book.version!=1||r_book.checksum!=r_checksum(&r_book))return 0;
    }
    return 1;
}
int smb_royale_best(unsigned mode,unsigned seat,unsigned fighter,RoyaleRecord* out){
    char file[2048];
    *out=(RoyaleRecord){0};
    if(mode>=3||seat>=4||fighter>=64||!r_load_book(file))return 0;
    *out=r_book.rows[mode][seat][fighter];
    return 1;
}
static int r_persist(void){
    char file[2048],tmp[2056];
    if(!r_load_book(file))return 0;
    unsigned changed=0;
    for(unsigned i=0;i<8;i++)if(r_roster()&(1u<<i)){
        RoyaleFighter* p=&royale.p[i];
        if(i>=4||!(royale.people&(1u<<i)))continue;
        unsigned profile=i;
        if(p->character>=64||royale.mode>=3)return 0;
        RoyaleRecord* row=&r_book.rows[royale.mode][profile][p->character];
        if(p->run.score>row->score){
            *row=p->run;changed|=1u<<i;
        }
        p->best=*row;
    }
    if(!changed)return 1;
    r_book.checksum=r_checksum(&r_book);
    snprintf(tmp,sizeof tmp,"%s.tmp",file);
    SDL_RWops* out=SDL_RWFromFile(tmp,"wb");
    if(!out)return 0;
    int ok=SDL_RWwrite(out,&r_book,sizeof r_book,1)==1;
    if(SDL_RWclose(out)||!ok)return 0;
#ifdef _WIN32
    WCHAR from[2056],to[2048];
    if(!MultiByteToWideChar(CP_UTF8,0,tmp,-1,from,2056)||
       !MultiByteToWideChar(CP_UTF8,0,file,-1,to,2048)||
       !MoveFileExW(from,to,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return 0;
#else
    if(rename(tmp,file))return 0;
#endif
    for(unsigned i=0;i<8;i++)royale.p[i].new_best=royale.p[i].run.score&&!!(changed&(1u<<i));
    return 1;
}
void r_tally(unsigned winner){
    unsigned frames=royale.tick>R_GO_TICK?royale.tick-R_GO_TICK:0;
    for(unsigned i=0;i<8;i++)if(r_roster()&(1u<<i)){
        RoyaleFighter* p=&royale.p[i];
        RoyaleRecord* r=&p->run;
        r->kos=p->kos;r->falls=p->falls;r->coins=p->coins;r->seconds=frames/30;
        r->rank=p->place?p->place:9;
        r->dealt=(unsigned)(p->dealt+.5f);r->boss=(unsigned)(p->boss_damage+.5f);
        r->healed=(unsigned)(p->healed+.5f);
        int topKO=r->kos>0,topDMG=r->dealt+r->boss>0;
        for(unsigned j=0;j<8;j++)if(i!=j&&(r_roster()&(1u<<j))){
            RoyaleFighter* q=&royale.p[j];
            if(q->kos>=p->kos)topKO=0;
            if(q->dealt+q->boss_damage>=p->dealt+p->boss_damage)topDMG=0;
        }
        unsigned flags=(topKO?RS_KO:0)|(topDMG?RS_DAMAGE:0)|(p->crazy_ko?RS_CRAZY:0);
        if(winner<8&&(r_team(i)==r_team(winner)||(royale.shared&(1u<<i)))){
            flags|=RS_CLEAR;
            if(frames<=900)flags|=RS_FAST;
            if(!p->falls)flags|=RS_CLEAN;
            if(!p->hurt&&!p->falls)flags|=RS_PERFECT;
        }
        r->flags=flags;
        int points=10*(r->dealt+r->boss)+500*(int)r->kos-500*(int)r->falls;
        for(int j=0;j<7;j++)if(flags&(1u<<j))points+=r_awards[j];
        r->score=points>0?points:0;
    }
}
static void r_scores(unsigned winner){
    r_tally(winner);
    royale.record_seat=royale.prompt_port=0;
    royale.record_error=!r_persist();
    fprintf(stderr,"SMB SCORE mode=%u winner=%u saved=%u points=%u best=%u new=%u\n",
        royale.mode,winner,!royale.record_error,royale.p[0].run.score,royale.p[0].best.score,royale.p[0].new_best);
}
#include "audio/load.h"
/* A faded level sequence can still be first in the music queue on rematch. */
static void r_duo_music(unsigned tick){
    if(stage_size||stage_seq||royale.mode!=R_DUOS||royale.reward||!gCurrentArea||
       (royale.state!=R_INTRO&&royale.state!=R_FIGHT&&royale.state!=R_BOSS)||
       (royale.state==R_BOSS&&royale.boss_hp==0)||(tick>1&&tick%15))return;
    struct SequencePlayer* bg=&gSequencePlayers[SEQ_PLAYER_LEVEL];
    unsigned track=gCurrentArea->musicParam2;
    if(getenv("SMB_SMOKE"))fprintf(stderr,"DUO AUDIO tick=%u track=%u queued=%u enabled=%u muted=%u fade=%.3f\n",
        tick,track,get_current_background_music(),bg->enabled,bg->muted,bg->fadeVolume);
    if(!bg->enabled&&track!=0xffff)play_music(SEQ_PLAYER_LEVEL,track,0);
}
static void r_stop_stage_music(void){
    sound_stage_stop();
    /* The two SM64 music buses are independent of the announcer. */
    for(unsigned bus=0;bus<2;bus++){
#ifdef SMB_COOP_CAMPAIGN
        seq_player_fade_out(bus,1);
#else
        sequence_player_fade_out(bus,1);
#endif
    }
}
static void r_end(unsigned winner,int error) {
    for(unsigned n=0;n<SMB_ROYALE_SEATS;n++)r_grip_end(n,0);
    royale.leaderboard=0;royale.exit_tick=royale.exit_action=0;
    if(error||winner>=8)royale.shared=0;
    if(royale.shared)royale.shared|=1u<<winner;
    battle.results=1|(r_roster()<<8)|(royale.shared<<16);
    SDL_AtomicSet(&result_quiet,1);
    extern void smb_host_clear_stage_audio(void);
    smb_host_clear_stage_audio();
    r_places(winner,1);
    if(!error)r_scores(winner);
    if(royale.shared)fprintf(stderr,"SMB ARENA shared=%02x ranks=%u,%u,%u,%u\n",royale.shared,royale.p[0].place,royale.p[1].place,royale.p[2].place,royale.p[3].place);
    r_stop_stage_music();
    if(royale.reward&&winner<8&&!error){
        SDL_AtomicSet(&result_quiet,0);
        play_sound(SOUND_MENU_STAR_SOUND,gDefaultSoundArgs);
    }
    if(royale.boss_win)fprintf(stderr,"SMB ROYALE boss win=%u\n",royale.boss_win);
    r_shared_spoken=0;royale.winner=winner;royale.failed=error;royale.state=R_END;royale.time=0;
    fprintf(stderr,"SMB ROYALE result winner=%u alive=%02x error=%d\n",winner,royale.alive,error);
}
static void r_cleanup(void){
    for(unsigned n=0;n<SMB_ROYALE_SEATS;n++)r_grip_end(n,0);
    r_stop_fanfare();royale.leaderboard=0;royale.exit_tick=royale.exit_action=0;
    battle.results=0;SDL_AtomicSet(&result_quiet,0);
    r_remove_reward();
    royale.boss_win=0;
    if(royale.showcase&&embedded_celebrate)embedded_celebrate(0,NULL);
    royale.showcase=royale.reward=0;
    memset(&battle,0,sizeof battle);
    if(embedded_royale)embedded_royale(&battle);
    memset(npc_environment,0,sizeof npc_environment);
    memset(royale.drops,0,sizeof royale.drops);
    memset(npc_ready,0,sizeof npc_ready);
    encounter_count=0;active=0;camera_ready=0;host_dead=respawn_pending=0;
    royale_route_sent=0;royale.zoom=0;royale.platforms=0;
}
static int r_adventure_route;
void royale_adventure_start(unsigned character,unsigned costume,int route,int reload){
    if(royale.state)r_cleanup();
    if(!adventure_party.count)royale_release_ports();
    if(reload){
#ifdef SMB_COOP_CAMPAIGN
        save_file_load_all(1);
#else
        save_file_load_all();
#endif
        smb_unlocked_loaded=0;
        smb_host_unlock_save();
        if(gMarioState)gMarioState->numStars=save_file_get_total_star_count(gCurrSaveFileNum-1,COURSE_MIN-1,COURSE_MAX-1);
    }
    r_adventure_route=route>=0&&route<27?route:0;
    royale.p[0].character=character;royale.p[0].costume=costume;
    royale.state=R_RETURN;royale.menu=0;royale_route_sent=0;
    fprintf(stderr,"SMB ADVENTURE confirmed route=%d fighter=%u reload=%d\n",r_adventure_route,character,reload);
}
#if SDL_VERSION_ATLEAST(2,0,14)
/* Exercise the same SDL controller paths with four distinct devices in unattended tests. */
static SDL_Joystick* r_virtual[4];
static void r_pad_check(unsigned t){
    if(t==0&&!r_virtual[0]){
        royale_release_ports();
        for(int i=0;i<4;i++){
            int device=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,SDL_CONTROLLER_AXIS_MAX,SDL_CONTROLLER_BUTTON_MAX,0);
            if(device<0||!(r_virtual[i]=SDL_JoystickOpen(device))||royale_port(SDL_JoystickInstanceID(r_virtual[i]),1)!=i){
                fprintf(stderr,"SMB HOST FAIL virtual pad %d %s\n",i,SDL_GetError());exit(2);
            }
        }
    }
    for(int i=0;i<4;i++){
        if(getenv("SMB_R_BAT")){
            int hold=t>=320&&t<(getenv("SMB_R_BAT_FULL")?430:i==1?360:345);
            SDL_JoystickSetVirtualAxis(r_virtual[i],i<2?0:1,hold?(i%2?31000:-31000):0);
            SDL_JoystickSetVirtualButton(r_virtual[i],SDL_CONTROLLER_BUTTON_A,t==229||hold);
            SDL_JoystickSetVirtualAxis(r_virtual[i],SDL_CONTROLLER_AXIS_RIGHTX,t==410?31500:0);
            continue;
        }
        SDL_JoystickSetVirtualAxis(r_virtual[i],i<2?0:1,t>=186&&t<198?(i%2?30000:-30000):0);
        SDL_JoystickSetVirtualButton(r_virtual[i],SDL_CONTROLLER_BUTTON_X,t==200);
        SDL_JoystickSetVirtualButton(r_virtual[i],SDL_CONTROLLER_BUTTON_A,t==233);
        if(getenv("SMB_R_WATCH")){
            SDL_JoystickSetVirtualButton(r_virtual[i],SDL_CONTROLLER_BUTTON_DPAD_LEFT,i==0&&(t==366||t==395));
            SDL_JoystickSetVirtualButton(r_virtual[i],SDL_CONTROLLER_BUTTON_DPAD_RIGHT,i==1&&(t==366||t==395));
        }
        if(getenv("SMB_R_RECOVERY")){
            SDL_JoystickSetVirtualAxis(r_virtual[i],1,t>=204&&t<211?-32000:0);
            SDL_JoystickSetVirtualButton(r_virtual[i],SDL_CONTROLLER_BUTTON_B,t==205);
        }
        if(getenv("SMB_R_PAUSE")&&i==3)SDL_JoystickSetVirtualButton(r_virtual[i],SDL_CONTROLLER_BUTTON_START,t==(getenv("SMB_R_HANDS")?327:242));
    }
    SDL_GameControllerUpdate();
}
#endif
static void r_blast_setup(void);
static int r_begin(struct MarioState* m){
    r_cleanup();
    if(!embedded_royale||!royale_local_available())return 0;
    if(embedded_guests)embedded_guests(&(SmbAdventureParty){0});
    royale.tick=royale.time=royale.notice_until=0;
    r_start_pressed();
    royale_scene=world_generation;royale.boss_hp=-1;royale.failed=0;
    royale.boss_win=0;royale.hand_tick=royale.sky_break=0;memset(royale.hand_hp,0,sizeof royale.hand_hp);
    if(!royale.stocks||royale.stocks>5)royale.stocks=1;
    royale.shared=0;royale.alive=r_roster();memset(royale.start,0,sizeof royale.start);royale.radius=135;
    r_route_phase=1;memset(royale.route,0,sizeof royale.route);royale.winner=99;
    royale.state=R_INTRO;royale.menu=0;
#if SDL_VERSION_ATLEAST(2,0,14)
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_PADS"))r_pad_check(0);
#endif
    battle.active=1;battle.arena_mode=royale.mode==R_DUOS&&royale.map==1?2:royale.mode!=R_COURSE;battle.duo_roster=royale.mode==R_DUOS?r_roster():0;battle.alive=royale.alive;
    battle.freeze=1;battle.human=royale.people;
    unsigned long long contents=royale.item_mask;
    if(!royale.preset){
        for(int i=0;i<19;i++)contents&=~r_specials(i);
        contents|=r_specials(royale.mode?16+royale.map:royale.map);
    }
    /* Exclude recursive containers and virtual bonus drops. */
    battle.container_mask=royale.items&&royale.frequency?contents&(R_ITEM(35)-R_ITEM(5)):0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_CRATES"))battle.container_mask=R_ITEM(9)|R_ITEM(18);
    if(embedded_royale(&battle))return 0;
    memset(r_course_boss,0,sizeof r_course_boss);
    memset(r_paths,0,sizeof r_paths);
    memset(royale.orbit,0,sizeof royale.orbit);
    memset(royale.watch,0,sizeof royale.watch);
    for(int i=0;i<4;i++)royale.watch[i].next=royale.watch[i].target=i;
    r_positions(m);
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_WIND_TEST")&&gCurrLevelNum==LEVEL_THI){
        for(int i=0;i<2;i++){
            float* pos=royale.start[i];
            pos[0]=730;pos[1]=-141.5f;pos[2]=-410+i*50;
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_TURBO")&&getenv("SMB_R_SPARRING")){
        for(int i=0;i<8;i++){
            memcpy(royale.start[i],royale.start[0],12);
            royale.start[i][0]+=i%4*12;royale.start[i][2]+=i/4*14;
        }
    }
    if(!royale.mode)royale.pitch=.84f;
    memcpy(royale.arena,royale.center,12);
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_CARD")){
        const float spots[][2]={{-32,12},{32,10},{-14,32},{16,32},{-20,-22},{21,-21},{0,-36},{0,0}};
        for(int i=0;i<8;i++){
            float* v=royale.start[i];
            memcpy(v,royale.arena,12);v[0]+=spots[i][0];v[2]+=spots[i][1];v[1]+=1;
            if(i==2&&getenv("SMB_R_GRAB_CHECK")){v[0]=-32;v[2]=5;}
            if(royale.mode==R_DUOS&&i>=4){v[0]+=i&1?28:-28;v[2]+=34;}
            if(royale.mode==R_ARENA&&royale.map&&i>=4)v[2]+=23;
        }
    }
    r_blast_setup();
    memset(royale.route,0,sizeof royale.route);
    memset(royale.hand_impact,0,sizeof royale.hand_impact);
    royale.hand_windup=0;
    memcpy(battle.start,royale.start,sizeof battle.start);
    publish_world();
    for(int i=0;i<8;i++){
        RoyaleFighter* p=&royale.p[i];
        if(!(royale.alive&(1u<<i))){
            p->stocks=p->place=p->respawn=p->pad_until=0;p->hp=0;
            continue;
        }
        p->launched_until=p->storm_flash=0;p->stocks=royale.stocks;p->respawn=p->place=0;p->pad_until=R_GO_TICK+90;
        p->coins=p->reds=p->turbo_until=0;
        p->healed=p->dealt=p->boss_damage=0;
        p->falls=p->hurt=p->crazy_ko=p->new_best=0;
        p->run=p->best=(RoyaleRecord){0};
        p->damage=0;p->hp=r_start_hp;r_air_reset(p);p->kos=p->flash=p->last_hit=0;p->credit=99;
        memcpy(p->xyz,royale.start[i],12);
        if(i==1&&getenv("SMB_SMOKE")&&getenv("SMB_R_EXIT_GUN")){
            p->character=34;p->costume=0;
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_CLONES")){p->character=atoi(getenv("SMB_R_CLONES"));p->costume=i%4;}
        if(i<2&&getenv("SMB_SMOKE")&&getenv("SMB_R_CALL_TEST")&&getenv("SMB_R_SECOND_WIN")){
            p->character=i?24:2;p->costume=0;
        }
        if(i==2&&getenv("SMB_SMOKE")&&getenv("SMB_R_GRAB_CHECK")){p->character=22;p->costume=0;}
        if(i==1&&getenv("SMB_SMOKE")&&getenv("SMB_R_FALCON")){p->character=0;p->costume=0;}
        if(i&&embedded_npc_add(i,p->character,p->costume,royale.level,p->xyz))return 0;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_TORNADO")){royale.p[0].character=40;royale.p[0].costume=0;}
    if(embedded_switch(royale.p[0].character,royale.p[0].costume))return 0;
    r_focus();native_grab_target=NULL;world_carry=0;
    fprintf(stderr,"SMB ROYALE ready mode=%u stage=%u level=%d roster=%u humans=%02x items=%u cpu=%u\n",
        royale.mode,royale.map,gCurrLevelNum,r_roster_size(),royale.people,royale.items,royale.level);
    return 1;
}
/* A lone CPU needs a target outside the fighter roster. */
static void r_hand_pad(int n,SmbInput* input){
    float* p=royale.p[n].xyz;
    float* q=royale.reward?royale.boss:royale.center;
    if(royale.sky_break&&hypotf(p[0],p[2])>100){
        float d=hypotf(p[0],p[2]);
        input->stick_x=-p[0]/d;input->stick_y=p[2]/d;
        if(p[1]<royale.arena[1]-4&&royale.tick%14==0)input->buttons|=0x400;
        return;
    }
    float best=1e6f;
    if(!royale.reward)for(int i=0;i<2;i++){
        SmbArenaHand* h=&battle.hands[i];
        if(h->hp<=0||royale.hand_tick<=SMB_HAND_READY(i))continue;
        float cost=r_dist(p,h->pos)+.65f*fabsf(h->pos[1]-p[1]);
        if(cost<best){best=cost;q=h->pos;}
    }
    float d=r_dist(p,q);
    if(d>1){
        float speed=d>19||royale.reward?1:.48f;
        input->stick_x=speed*(q[0]-p[0])/d;
        input->stick_y=-speed*(q[2]-p[2])/d;
    }
    if(!royale.reward&&best<1e6f){
        unsigned t=royale.tick+7*n;
        int above=q[1]>p[1]+15;
        unsigned phase=t%(41-2*royale.level);
        if(above&&d<49&&phase<3)input->buttons|=0x400;
        else if(d<39&&(!above?t%(16-royale.level)<2:(phase>=5&&phase<8)||(phase>=16&&phase<18)))input->buttons|=0x100;
        if(above&&d<26&&phase>=4&&phase<10)input->stick_y=.93f;
        if(d>44&&t%(66-3*royale.level)<2)input->buttons|=0x200;
    }
}
static void r_boss_pad(int n,SmbInput* input){
    struct Object* o=smb_bowser.object;
    if(!o||smb_bowser.generation!=world_generation)return;
    float* xyz=royale.p[n].xyz;
    float x=o->oPosX*.1f-xyz[0],z=o->oPosZ*.1f-xyz[2],d=hypotf(x,z);
    if(royale.reward){
        x=royale.boss[0]-xyz[0];z=royale.boss[2]-xyz[2];d=hypotf(x,z);
        if(d>1){input->stick_x=x/d;input->stick_y=-z/d;}
        return;
    }
    /* Do not follow a falling Bowser into lava. Intercept his return
     * from the safe part of the deck, including during a platform tilt. */
    float floor_point[3];
    if(r_dist(xyz,royale.arena)>215||
       (d>40&&!r_walkable(xyz[0]+x*20/d,xyz[1],xyz[2]+z*20/d,20,15,floor_point))){
        float back=r_dist(xyz,royale.arena);
        if(back>38){
            input->stick_x=(royale.arena[0]-xyz[0])/back;
            input->stick_y=(xyz[2]-royale.arena[2])/back;
        }
        return;
    }
    /* Commit to a role for a short window. Split partners between
     * the tail and nearby rivals. Never chase the center of a held boss. */
    int mate=r_partner(n),foe=-1,held=r_grip_frozen(o);
    float range=150;
    for(int j=0;j<8;j++)if((royale.alive&(1u<<j))&&r_team(j)!=r_team(n)&&!(royale.platforms&(1u<<j))){
        float gap=r_dist(xyz,royale.p[j].xyz);
        if(gap<range){foe=j;range=gap;}
    }
    unsigned phase=royale.time/(102-5*royale.level);
    int cover=mate>=0&&(royale.alive&(1u<<mate))&&((n>mate)==((phase+r_team(n))&1));
    if(foe>=0&&(held||range<16+royale.level||cover||!smb_bowser_vulnerable(o))){
        r_cpu_plan(n,input);return;
    }
    float sx=sins(o->oMoveAngleYaw),sz=coss(o->oMoveAngleYaw);
    if(d<16||held){
        float side=(n&1)?1.f:-1.f;
        float outX=d>1?-x/d:sz*side,outZ=d>1?-z/d:-sx*side;
        input->stick_x=outX;input->stick_y=-outZ;
        if(!held&&(royale.time+n)%18<2)input->buttons|=0x100;
        return;
    }
    int grab=smb_bowser_vulnerable(o)&&o->oAction!=19&&
        ((phase*7+n*3)%10)<(unsigned)(3+royale.level*2/3);
    if(grab&&d<80&&x*sx+z*sz<.63f*d){
        float side=(x*sz-z*sx>0)?-1.f:1.f;
        float tx=x-28*sx+side*28*sz,tz=z-28*sz-side*28*sx;
        float len=fmaxf(1,hypotf(tx,tz));
        input->stick_x=tx/len;input->stick_y=-tz/len;return;
    }
    unsigned cycle=53-3*royale.level;
    unsigned t=royale.time+n*17,beat=t%cycle;
    int resting=beat>=8&&beat<cycle-5;
    if(d>1){
        float pace=d>47?1:resting?(d<28?-.46f:0):d>23?.9f:.32f;
        if(pace<0&&r_dist(xyz,royale.arena)>92)pace=0;
        input->stick_x=x*pace/d;input->stick_y=-z*pace/d;
    }
    if(resting||royale.time<38-2*royale.level||royale.boss_hp==0)return;
    if(grab&&d<49&&d>12&&x*sins(o->oMoveAngleYaw)+z*coss(o->oMoveAngleYaw)>.63f*d&&beat<5){
        if(beat<2)input->buttons|=0x10;
        return;
    }
    if(d<40&&beat<2)input->buttons|=0x100;
    if(d>=40&&d<90&&beat<2)input->buttons|=0x200;
    if((o->oPosY*.1f-xyz[1]>12||d<30)&&t%53<2)input->buttons|=0x400;
}
/* Complete the normal knockback and bounce. The adventure dialogue,
 * save flags, key and level warp must never run in a local match. */
static void r_boss_reward(void){
    struct Object* o=smb_bowser.object;
    if(!royale.reward){
        int valid=o&&smb_bowser.generation==world_generation;
        int safe=valid&&o->oPosY>royale.arena[1]*10-300&&
            hypotf(o->oPosX*.1f-royale.arena[0],o->oPosZ*.1f-royale.arena[2])<121;
        if(safe&&o->oSubAction<2)return;
        if(valid){
            o->oSubAction=4;
            if(royale.map==1){
                /* Keep the retail bounce and twirl. Only the reward is
                 * replaced, so no Adventure dialogue or key can fire. */
                o->oForwardVel=o->oVelY=o->oGravity=0;
                o->oAngleVelYaw=0;
                o->activeFlags|=ACTIVE_FLAG_DITHERED_ALPHA;
                o->header.gfx.node.flags&=~GRAPH_RENDER_INVISIBLE;
            }
        }
        if(!safe||!r_floor(o->oPosX,o->oPosZ,o->oPosY,300,royale.boss))
            memcpy(royale.boss,royale.arena,sizeof royale.boss);
        royale.reward=1;
    }
    if(royale.mode==R_DUOS&&royale.map==1&&royale.reward==1&&o&&smb_bowser.generation==world_generation){
        o->oIntangibleTimer=-1;
        if(o->header.gfx.scale[0]<.8f)o->oAngleVelYaw+=0x80;
        if(o->header.gfx.scale[0]>.2f){
            o->header.gfx.scale[0]-=.02f;o->header.gfx.scale[2]-=.02f;
        }else{o->header.gfx.scale[1]-=.01f;o->oVelY=20;}
        o->oFaceAngleYaw=o->oMoveAngleYaw+=o->oAngleVelYaw;
        if(o->oOpacity>=3)o->oOpacity-=2;
        if(o->header.gfx.scale[1]>=.5f)return;
        o->oVelY=0;royale.reward=48;
    }
    if(royale.reward<=48){
        float t=royale.reward++/48.f;
        if(royale.state==R_BOSS&&o&&smb_bowser.generation==world_generation){
            o->oFaceAngleYaw+=(int)(0x2000*t);
            o->oPosY+=t*5;
            o->oIntangibleTimer=-1;
            for(int k=0;k<3;k++)o->header.gfx.scale[k]=1-t*t;
        }
        if(t<1)return;
        r_reward_star=spawn_object_abs_with_rot(gMarioObject,0,MODEL_STAR,bhvStaticObject,
            royale.boss[0]*10,royale.boss[1]*10+85,royale.boss[2]*10,0,0,0);
        r_notice("POWER STAR    /    COLLECT TO WIN");
        fprintf(stderr,"SMB ROYALE star spawned=%d\n",r_reward_star!=NULL);
    }
    if(r_reward_star){
        r_reward_star->oFaceAngleYaw+=0x800;
        r_reward_star->oPosY=royale.boss[1]*10+85+12*sinf(royale.tick*.2f);
    }
    /* Let the star descend through the burst before enabling collection. */
    if(royale.hand_tick&&royale.reward<79){
        float remaining=(79-royale.reward++)/30.f;
        if(r_reward_star)r_reward_star->oPosY+=300*remaining*remaining;
        return;
    }
    for(unsigned i=0;i<8;i++)if(royale.alive&(1u<<i)){
        float* p=royale.p[i].xyz;
        if(hypotf(p[0]-royale.boss[0],p[2]-royale.boss[2])>14||fabsf(p[1]-royale.boss[1])>20)continue;
        SmbFighterState state={0};
        if(embedded_actor_state(i,0,&state)||!state.grounded)continue;
        r_remove_reward();r_end(i,0);break;
    }
}
/* Score separation from active fighters and bosses. Earlier returns in
 * the same tick are already alive and reserve their own landing spots. */
static float r_return_gap(const float* at){
    float gap=100;
    for(unsigned k=0;k<8;k++)if(royale.alive&(1u<<k))
        gap=fminf(gap,r_dist(at,royale.p[k].xyz));
    if(royale.hand_tick){
        for(int i=0;i<2;i++)if(battle.hands[i].hp>0)
            gap=fminf(gap,fmaxf(0,r_dist(at,battle.hands[i].pos)-18));
    }else if(royale.state==R_BOSS&&smb_bowser.object&&smb_bowser.generation==world_generation){
        struct Object* o=smb_bowser.object;
        gap=fminf(gap,fmaxf(0,hypotf(at[0]-o->oPosX*.1f,at[2]-o->oPosZ*.1f)-15));
    }
    return gap;
}
/* Stocks belong only to roster seats. The boss state survives every return. */
static void r_returns(void){
    for(unsigned i=0;i<8;i++){
        RoyaleFighter* p=&royale.p[i];
        if(!p->respawn||royale.tick+1<p->respawn)continue;
        float* pad=royale.start[i];
        float floor[3];
        if(r_dist(pad,royale.center)>royale.radius*.85f||r_return_gap(pad)<26||
           (royale.mode&&!r_walkable(pad[0],royale.arena[1],pad[2],35,35,floor))){
            float candidate[3];
            const float* landing=royale.center;float best=-1;
            if(!r_size)for(unsigned j=0;j<16;j++){
                float angle=(j+i)*.78539816f,dist=fminf(royale.radius*.69f,86)*(j<8?1:.55f);
                float x=royale.center[0]+dist*cosf(angle),z=royale.center[2]+dist*sinf(angle);
                if(royale.sky_break&&hypotf(x,z)>82)continue;
                if(!r_walkable(x,royale.center[1],z,35,35,floor))continue;
                float gap=r_return_gap(floor);
                if(gap>best){memcpy(candidate,floor,12);best=gap;landing=candidate;}
            }
            for(int j=0;j<r_size;j++){
                RNode* node=&r_nodes[j];
                if(!node->land||node->group!=r_group||r_dist(node->p,royale.center)>royale.radius*.8f)continue;
                float gap=r_return_gap(node->p);
                if(gap>best){best=gap;landing=node->p;}
                if(best>=95)break;
            }
            memcpy(pad,landing,12);pad[1]+=12;
        }
        r_sky_limit(pad,82);
        memcpy(p->xyz,pad,12);memcpy(battle.start[i],pad,12);
        memset(npc_environment[i],0,sizeof npc_environment[i]);
        p->hp=r_start_hp;r_air_reset(p);p->launched_until=p->last_hit=p->respawn=0;p->credit=99;
        p->storm_flash=0;p->pad_until=royale.tick+60;p->flash=royale.tick+24;
        battle.healing[i]=0;embedded_actor_damage(i,0);
        royale.platforms|=1u<<i;royale.alive|=1u<<i;
        fprintf(stderr,"SMB ROYALE return slot=%u stocks=%u hp=%u boss=%d\n",i,p->stocks,r_start_hp,royale.boss_hp);
    }
}
static unsigned r_contenders(void);
static void r_phase(void){
    /* Settle pending stocks at the buzzer. Waiting for the respawn
     * countdown here would allow several seconds of combat at 0:00. */
    if(r_time_up()&&!royale.reward&&!royale.hand_tick&&royale.state!=R_BOSS){
        for(unsigned i=0;i<8;i++)if(royale.p[i].respawn)royale.p[i].respawn=royale.tick;
        r_returns();
    }
    /* A temporarily empty field is not a draw or the end of a team. */
    int waiting=0;
    for(unsigned i=0;i<8;i++)if(royale.p[i].respawn)waiting=1;
    unsigned groups=0,best=99;float highest=0;
    for(unsigned i=0;i<8;i++)if(royale.p[i].stocks){
        groups|=1u<<r_team(i);
        if(!(royale.alive&(1u<<i)))continue;
        float score=royale.p[i].hp+301*royale.p[i].stocks;
        if(score>highest){highest=score;best=i;}
    }
    if(waiting&&!r_time_up()&&royale.state!=R_BOSS&&(!royale.alive||royale.mode!=R_DUOS))return;
    if(!groups&&!waiting){
        if(royale.state==R_BOSS&&!royale.reward&&smb_host_bowser_health()>0)royale.boss_win=4;
        else if(royale.hand_tick)royale.boss_win=(battle.hands[0].hp>0)|((battle.hands[1].hp>0)<<1);
        r_end(99,0);return;
    }
    if(r_time_up()&&!royale.reward){
        if(royale.hand_tick){
            royale.boss_win=(battle.hands[0].hp>0)|((battle.hands[1].hp>0)<<1);
            if(royale.boss_win){r_end(99,0);return;}
        }else if(royale.state==R_BOSS){
            if(smb_host_bowser_health()>0){royale.boss_win=4;r_end(99,0);return;}
        }else{
            best=r_clock_winner();
            r_end(best,0);return;
        }
    }
    if(royale.hand_tick){
        /* Last survivor is still in combat. Only the final burst releases the star. */
        if(royale.reward)r_boss_reward();
        return;
    }
    if(royale.state==R_BOSS){
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_REWARD")&&royale.time==85&&smb_bowser.object){
            struct Object* o=smb_bowser.object;
            smb_bowser_set_remaining(o,0);o->oHealth=0;o->oAction=SMB_BOSS_DEAD;o->oSubAction=0;
            o->oSmbBowserStamina|=SMB_BOSS_MELEE_KO;smb_bowser.push=0;
        }
        if(getenv("SMB_SMOKE")&&royale.time%30==1)fprintf(stderr,"SMB ROYALE boss health=%d action=%d\n",smb_host_bowser_health(),smb_bowser.object?smb_bowser.object->oAction:-1);
        int prior_hp=royale.boss_hp;
        royale.boss_hp=smb_host_bowser_health();
        if(!royale.boss_hp&&prior_hp!=0)r_stop_stage_music();
        royale.boss_max=smb_host_bowser_max_health();
        if(royale.boss_hp==0||prior_hp==0||royale.reward)r_boss_reward();
        return;
    }
    /* Even a simultaneous KO down to one fighter must start the boss phase. */
    if(royale.mode==R_ARENA&&royale.map&&!royale.hand_tick&&groups&&!(groups&(groups-1)))return;
    if(royale.mode!=R_DUOS){
        if(groups&(groups-1))return;
        r_end(best,0);return;
    }
    /* At eight seats wait for two surviving teams, even if both have
     * lost a partner. Smaller fields count individual contenders. */
    unsigned remaining=r_contenders();
    if((r_roster_size()==8?smb_seat_count(groups)>2:remaining>r_boss_threshold())&&
       !(getenv("SMB_SMOKE")&&getenv("SMB_R_CARD")&&royale.tick>=260))return;
    /* Preserve all rivals and any active respawn protection. */
    memcpy(royale.center,royale.arena,12);
    royale.state=R_BOSS;royale.time=0;royale.radius=205;
    for(int k=0;k<OBJECT_POOL_CAPACITY;k++){
        struct Object* o=&gObjectPool[k];
        if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||o->behavior!=segmented_to_virtual(bhvBowser))continue;
        o->oAction=0;o->oSubAction=o->oTimer=0;o->oIntangibleTimer=0;
        o->header.gfx.node.flags&=~GRAPH_RENDER_INVISIBLE;
        smb_bowser_observe(o);break;
    }
    royale.notice_until=0;
    fprintf(stderr,"SMB ROYALE Bowser fighters=%u teams=%u\n",remaining,smb_seat_count(groups));
    fprintf(stderr,"SMB ROYALE finale survivors=%02x level=%d\n",royale.alive,gCurrLevelNum);
}

/* Boss health is independent of the eight stock counters. A temporarily
 * downed fighter still counts toward the boss threshold. */
enum { RH_PUNCH, RH_SWEEP, RH_DRILL, RH_PALM, RH_POKE, RH_CRAWL, RH_FLAIL,
       RH_BEAM, RH_BOMBS, RH_GUN, RH_FIST, RH_DROP, RH_AIRPLANE, RH_SLAP, RH_WALK, RH_GRAB,
       RH_CLAP, RH_ROCK_PAPER, RH_CRUSH, RH_TEAM_GRAB };
static const char* r_hand_name[]={"PUNCH","SWEEP","DRILL","PALM SLAM","POKE","CRAWL","FLAIL",
                                  "FINGER BEAMS","BOMBS","FINGER GUN","FIST SLAM","DIVE SLAM","AIRPLANE","SLAP","WALK AND KICK","GRAB",
                                  "APPLAUSE","ROCK AND PAPER","DOUBLE CRUSH","TAG GRAB"};
typedef struct {
    float aim[3],heading,velocity[3],death_y,start_yaw,turn,gun_lane[3];
    unsigned gun_hits;
    int excursion;
    unsigned expiry[16],cooldown[8],remaining,caught,escape,buttons;int axis;
    unsigned walk_contact,target,hit,source[16],cursor,move,age,pulse,serial,done;
} RHandAI;
static RHandAI r_hand_ai[2];
static unsigned r_pair_next,r_pair_count;
// Match the scoreboard. Unlimited holds its final pressure after ten minutes.
static float r_ring_progress(void){
    unsigned limit=r_limit_ticks();
    return fminf(1,r_elapsed_ticks()/(float)(limit?limit:18000u));
}
static float r_storm_damage(void){
    float p=r_ring_progress();
    return 3+(5+.25f*((int)royale.level-5))*p*p;
}
static unsigned r_contenders(void){
    unsigned remaining=0;
    for(int i=0;i<8;i++)remaining+=royale.p[i].stocks>0;
    return remaining;
}
static void r_ring(void){
    if(royale.state!=R_FIGHT||royale.reward)return;
    float p=r_ring_progress();
    int skill=(int)royale.level-5,sky=royale.map==2;
    // A short grace period, then accelerating closure. Skill shifts
    // midgame pressure without advancing the deadline.
    float t=fmaxf(0,(p-.05f)/.95f);
    float contraction=t*(1-(.35f-.025f*skill)*(1-t));
    float minimum=royale.mode==R_COURSE?22-skill:38-1.5f*skill;
    royale.radius=minimum+(royale.opening-minimum)*(1-contraction);
    if(royale.mode==R_COURSE)return;
    if(royale.mode==R_ARENA){
        float spawn=fminf(1,royale.hand_tick/360.f);
        royale.radius+=18*(1-spawn*spawn*(3-2*spawn));
    }
    if(royale.time<90)return;
    // Integrate spline phase so changing speed cannot skip a waypoint.
    if(r_route_phase>=1){
        r_route_phase-=1;
        memcpy(royale.route[0],royale.route[1],sizeof royale.route[0]);
        memcpy(royale.route[1],royale.route[2],sizeof royale.route[1]);
        float angle=(float)atan2(royale.route[1][1],royale.route[1][0])+1.6f+(royale_random()%2900)*.001f;
        float r=fmaxf(0,fminf(54+3*skill+10*sky,151+7*sky-royale.radius))*(.7f+.0003f*(royale_random()%1001));
        royale.route[2][0]=cosf(angle)*r;royale.route[2][1]=sinf(angle)*r;
    }
    t=r_route_phase;
    r_route_phase+=(.76f+.46f*p*p)/(225-7*skill-28*sky);
    float s=1-t;
    for(int k=0;k<2;k++){
        float a=royale.route[0][k],b=royale.route[1][k],c=royale.route[2][k];
        royale.center[2*k]=royale.arena[2*k]+.5f*(s*s*a+(1+2*s*t)*b+t*t*c);
    }
}
static void r_bound_attack(float* p){
    /* Constrain the target first and let the damped wrist follow. Tighten
     * the outer stop gradually during the warning, even mid-sweep. */
    float warning=royale.sky_break&&royale.sky_break>royale.tick?(royale.sky_break-royale.tick)/51.f:0;
    r_sky_limit(p,87+100*warning*warning);
    float d=r_dist(p,royale.center),limit=royale.radius-15;
    if(d>limit)for(int k=0;k<3;k+=2)
        p[k]=royale.center[k]+(p[k]-royale.center[k])*limit/d;
}
static float r_ease(float u){
    u=fmaxf(0,fminf(1,u));return u*u*(3-2*u);
}
/* Boss decisions use the same 1..9 setting as the fighters. Keep the
 * move clock, hit windows and health fixed. Level 5 is the original AI. */
static int r_hand_skill(void){
    return royale.level>=1&&royale.level<=9?(int)royale.level-5:0;
}
static unsigned r_hand_target(int i){
    unsigned best=0;float score=-1e6f;
    for(unsigned n=0;n<8;n++)if(royale.alive&(1u<<n)){
        float d=r_dist(royale.p[n].xyz,royale.center);
        float rank=(float)(royale_random()%70)-d*.2f;
        if(d>royale.radius||royale.platforms&(1u<<n))rank-=300;
        if(n==r_hand_ai[i].target)rank-=25;
        if(battle.hands[1-i].hp>0&&n==r_hand_ai[1-i].target)rank-=120;
        if(rank>score){score=rank;best=n;}
    }
    return best;
}
static void r_hand_pick(int i,int duo){
    /* Shuffle without replacement. Prefer a ranged opener, then vary
     * proximity and style. A team attack never consumes a solo draw. */
    static const unsigned deck[2][14]={
        {RH_BEAM,RH_GUN,RH_FIST,RH_PUNCH,RH_PALM,RH_SWEEP,RH_DRILL,RH_POKE,RH_SLAP,RH_WALK,RH_AIRPLANE,RH_DROP,RH_GRAB},
        {RH_BOMBS,RH_BEAM,RH_FIST,RH_CRAWL,RH_FLAIL,RH_DRILL,RH_POKE,RH_SWEEP,RH_SLAP,RH_AIRPLANE,RH_DROP,RH_GRAB,RH_PUNCH,RH_PALM}
    };
    RHandAI* ai=&r_hand_ai[i];
    unsigned prev=ai->move;
    if(duo)ai->move=RH_CLAP+r_pair_count%4;
    else{
        int moves=i?14:13;
        if(!ai->remaining)ai->remaining=(1u<<moves)-1;
        unsigned choices=ai->remaining;
        if(!ai->serial)choices&=3;
        if(choices&(choices-1))for(int j=0;j<moves;j++)if(deck[i][j]==prev)choices&=~(1u<<j);
        unsigned pick=royale_random()%smb_seat_count(choices);
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_MOVES"))pick=0;
        while(pick--)choices&=choices-1;
        int j=0;while(!(choices&(1u<<j)))j++;
        ai->remaining&=~(1u<<j);
        ai->move=deck[i][j];
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_PAIR_TEST")){
        ai->move=ai->serial?RH_CLAP+((ai->serial-1)%4):i?RH_BOMBS:RH_GUN;
        if(getenv("SMB_R_CONTACT")&&ai->serial)ai->move=RH_ROCK_PAPER;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_RIG")){
        const unsigned sequence[][2]={{RH_PUNCH,RH_PUNCH},{RH_PALM,RH_DROP},{RH_SLAP,RH_FIST}};
        if(!duo&&ai->serial<3)ai->move=sequence[ai->serial][i];
    }
    ai->caught=0;ai->excursion=0;memset(ai->gun_lane,0,sizeof ai->gun_lane);
    ai->done=ai->age=ai->hit=ai->pulse=0;ai->serial++;
    ai->target=duo&&i?r_hand_ai[0].target:r_hand_target(i);
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_REHEARSE")&&!duo){
        int test=atoi(getenv("SMB_R_REHEARSE"));
        if(test>=0&&test<RH_CLAP){ai->move=test;ai->target=0;}
    }
    /* Resolve facing on the first playable frame, after the fly-in. */
    memset(ai->velocity,0,sizeof ai->velocity);
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB ARENA move hand=%d move=%s target=%u tick=%u\n",i,r_hand_name[ai->move],ai->target,royale.tick);
}
static void r_hand_strike(int i,unsigned pulse,int damage,int angle,int base,float radius){
    RHandAI* ai=&r_hand_ai[i];
    if(ai->pulse!=pulse){ai->pulse=pulse;ai->hit=0;}
    float* p=battle.hands[i].pos;
    SmbHit h=smb_npc_environment_hit(damage,0,angle,base);
    /* Damage belongs to a short-lived strike volume, never to the model.
     * Limit scaling even when a survivor has healed through multiple fights. */
    h.growth=damage<=9?10:30;
    h.base=base*55/100;
    h.radius=radius*.60f;h.source=0x65000000u|(i<<20)|((ai->serial&65535)<<4)|pulse;
    memcpy(h.start,p,12);memcpy(h.end,p,12);
    int throwing=ai->move==RH_GRAB||ai->move==RH_TEAM_GRAB;
    if(ai->move==RH_FLAIL){
        // Cover the rolling palm from the cuff to the curled fingers.
        h.radius=12.5f;
        h.start[1]-=6;h.end[1]+=3;
        for(int k=0;k<3;k+=2){
            float along=k?cosf(ai->heading):sinf(ai->heading);
            h.start[k]-=11*along;h.end[k]+=13*along;
        }
    }else if(ai->move==RH_DRILL||ai->move==RH_CRAWL||ai->move==RH_WALK){
        h.start[1]-=15;h.end[1]-=7;
    }else{
        float tip=ai->move==RH_POKE?12:5;
        h.start[1]-=3;
        h.end[0]+=tip*sinf(ai->heading);
        h.end[2]+=tip*cosf(ai->heading);
    }
    if(embedded_item_hit)embedded_item_hit(&h);
    for(int n=0;n<8;n++){
        unsigned bit=1u<<n;
        if(!(royale.alive&bit)||(royale.platforms&bit)||(ai->hit&bit))continue;
        if(throwing){
            if(ai->caught!=n+1)continue;
        }else{
            if(battle.hands[1-i].hold==n+1)continue;
            if(r_dist(royale.p[n].xyz,royale.center)>royale.radius||ai->cooldown[n]>royale.tick)continue;
            if(r_dist(royale.p[n].xyz,p)>h.radius+21)continue;
        }
        if(embedded_actor_world_hit(n,0,&h,throwing?1:0)>0){
            ai->hit|=bit;
            ai->cooldown[n]=royale.tick+(damage<=9?(ai->move==RH_FLAIL?6:9):22);
            r_hand_ai[1-i].cooldown[n]=royale.tick+9;
            if(ai->move>=RH_CLAP&&!throwing){
                RHandAI* partner=&r_hand_ai[1-i];
                if(partner->pulse!=pulse){partner->pulse=pulse;partner->hit=0;}
                partner->hit|=bit;
            }
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB ARENA strike hand=%d seat=%d pulse=%u\n",i,n,pulse);
        }
    }
}
/* Timings use the supplied action scripts' 60 Hz frame numbers. One world
 * step spans [f,f+2), including contacts on odd-numbered frames. The root
 * follows a bounded 3D path. Wrist rotation belongs exclusively to the clip. */
static float r_hand_ramp(int f,int a,int b){return r_ease((f-a)/(float)(b-a));}
static float r_hand_beat(int f,int a,int b,int c,int d){
    return r_hand_ramp(f,a,b)-r_hand_ramp(f,c,d);
}
/* Only trust deck samples close to the arena plane. In particular, never
 * snap an attack to a falling star segment or the lava beneath the stage. */
static float r_hand_ground(const float* p){
    struct Surface* s=NULL;
    float base=royale.arena[1];
    float y=find_floor(p[0]*10,(base+20)*10,p[2]*10,&s)*.1f;
    return s&&fabsf(y-base)<12?y:base;
}
static void r_hand_fire(int i,int f){
    RHandAI* ai=&r_hand_ai[i];
    SmbArenaHand* h=&battle.hands[i];
    float dx=sinf(ai->heading),dz=cosf(ai->heading);
    static const int release[]={70,80,90,105,114,127,157,184,195,201,208,225};
    int beam=ai->move==RH_BEAM,bomb=ai->move==RH_BOMBS;
    int gun=ai->move==RH_GUN;
    int count=beam?4:bomb?12:gun?6:0;
    for(int j=0;j<count;j++){
        // The index and middle finger fire in parallel on each recoil.
        int volley=j/2;
        int age=f-(beam?107:bomb?release[j]:45+57*volley);
        if(age<0||age>=(beam?400:bomb?42:34)||h->shot_count>=8)continue;
        SmbHandShot* s=&h->shot[h->shot_count++];
        s->id=ai->serial*16+j;
        float v=beam?age/400.f:bomb?fminf(1,age/30.f):age/34.f;
        float along,side,height;
        int damage,angle,base;
        if(beam){
            /* A fan of four fingers sweeps the locked lane. Move the
             * beams together and leave clear escape lanes on both sides. */
            float sweep=12.56637f*v,fan=(j-1.5f);
            along=33*sinf(sweep)+fan*5*cosf(sweep);
            side=fan*(14+6*sinf(2*sweep))+31*cosf(sweep);
            height=1.2f;s->kind=SMB_BEAM;s->size=1.3f;
            damage=5;angle=64;base=25;
        }else if(bomb){
            float start=-52+104*r_hand_ramp(release[j],60,235);
            along=start+(j%3-1)*14*v;side=((j*7)%5-2)*12*v;
            height=3+47*(1-v*v);s->kind=age<30?SMB_BOMB:SMB_BURST;
            s->size=age<30?1.7f:7*(1-r_hand_ramp(age,33,42));
            damage=age>=30&&age<36?12:0;angle=76;base=43;
            if(age<2)battle.hand_fx[i]=320003|(0xa0<<20);
            /* The embedded renderer emits each blast at the impact point. */
        }else{
            // Lock once at launch. Later dodges never steer a live shot.
            if(age<2&&!(j&1)){
                ai->gun_hits=0;
                battle.hand_fx[i]=116|(0x233<<20);
                float* goal=royale.p[ai->target].xyz;
                float lane=(goal[0]-ai->aim[0])*dz-(goal[2]-ai->aim[2])*dx;
                float limit=16+1.5f*r_hand_skill();
                ai->gun_lane[volley]=fmaxf(-limit,fminf(limit,(.8f+.045f*r_hand_skill())*lane));
            }
            along=-54+118*v;side=ai->gun_lane[volley]*v*1.7f+((j&1)?3.4f:-3.4f);height=11;s->kind=SMB_BULLET;s->size=2.4f+v;
            damage=11;angle=34;base=50;
            if(getenv("SMB_SMOKE")&&age<2)
                fprintf(stderr,"SMB GUN hand=%d volley=%d finger=%d side=%.2f tick=%u\n",i,volley,j&1,side,royale.tick);
        }
        s->to[0]=ai->aim[0]+dx*along+dz*side;
        s->to[2]=ai->aim[2]+dz*along-dx*side;
        r_bound_attack(s->to);s->to[1]=r_hand_ground(s->to)+height;
        memcpy(s->from,beam?h->pos:s->to,sizeof s->from);
        if(!beam&&!bomb){float skew=ai->gun_lane[volley]*1.7f/118;
            s->from[0]-=(dx+dz*skew)*6;s->from[2]-=(dz-dx*skew)*6;}
        if(!damage)continue;
        SmbHit hit=smb_npc_environment_hit(damage,0,angle,base);
        hit.growth=18;hit.radius=bomb?8:beam?2.2f:3;
        hit.source=0x66000000u|(i<<20)|((s->id&0x7fff)<<5)|(beam?age/18:0);
        memcpy(hit.start,s->from,12);memcpy(hit.end,s->to,12);
        if(embedded_item_hit)embedded_item_hit(&hit);
        for(int n=0;n<8;n++){
            unsigned bit=1u<<n;
            if(!(royale.alive&bit)||(royale.platforms&bit)||ai->cooldown[n]>royale.tick)continue;
            if(r_dist(royale.p[n].xyz,royale.center)>royale.radius)continue;
            // Independent trajectories, but only one hit per fighter per pair.
            if(gun&&(ai->gun_hits&bit))continue;
            if(embedded_actor_world_hit(n,0,&hit,0)>0){
                if(gun)ai->gun_hits|=bit;
                ai->cooldown[n]=royale.tick+(beam?14:10);
                battle.hand_fx[i]=(beam?116:118)|(0x3f3<<20);
            }
        }
    }
}
static void r_hand_step(int i){
    RHandAI* ai=&r_hand_ai[i];
    SmbArenaHand* h=&battle.hands[i];
    int pair=ai->move>=RH_CLAP;
    int wind=pair?32:(ai->move==RH_POKE||ai->move==RH_GRAB)?37:i?26:29;
    int skill=r_hand_skill();
    // Slow levels show the approach longer and commit to the lane earlier.
    // Even level 9 leaves both team cues and the final dodge window intact.
    wind-=skill<0?4*skill:skill;
    int lock=wind+(skill<0?2*skill:0);
    int age=ai->age++,f=(age-wind)*2;
    if(!age&&getenv("SMB_SMOKE"))
        fprintf(stderr,"SMB HAND AI hand=%d level=%u wind=%d lock=%d pair=%d\n",i,royale.level,wind,lock,pair);
    // Stretch only the point preparation. Preserve each attack event once.
    if(ai->move==RH_POKE&&f>=0)f=f<36?f/2:f-18;
    if(age<lock){
        if(!(royale.alive&(1u<<ai->target)))ai->target=r_hand_target(i);
        if(pair&&i)memcpy(ai->aim,r_hand_ai[0].aim,sizeof ai->aim);
        else{
            float* goal=royale.p[ai->target].xyz;
            if(!age)memcpy(ai->aim,goal,sizeof ai->aim);
            else for(int k=0;k<3;k+=2)ai->aim[k]+=(.18f+.022f*skill)*(goal[k]-ai->aim[k]);
            r_sky_limit(ai->aim,78);
            r_bound_attack(ai->aim);
            if(pair){
                float len=r_dist(royale.center,ai->aim),limit=fmaxf(1,royale.radius-54);
                if(len>limit)for(int k=0;k<3;k+=2)
                    ai->aim[k]=royale.center[k]+(ai->aim[k]-royale.center[k])*limit/len;
            }
            ai->aim[1]=royale.arena[1];
        }
    }
    if(!age){
        float x=ai->aim[0]-h->pos[0],z=ai->aim[2]-h->pos[2];
        ai->heading=pair&&i?r_hand_ai[0].heading+3.14159265f:
            x*x+z*z<4?h->yaw:(float)atan2(x,z);
    }
    // Keep the lane fixed. Update its origin only between thrusts, leaving
    // time to dodge once the pointed finger commits to its line.
    int track=ai->move==RH_GUN?(f<42||(f>=80&&f<100)||(f>=138&&f<158)):ai->move==RH_GRAB?f<16:ai->move==RH_POKE?
        (f<36||(f>=64&&f<76)||(f>=100&&f<114)):0;
    if(f>=0&&track&&(royale.alive&(1u<<ai->target))){
        const float* goal=royale.p[ai->target].xyz;
        float gain=fminf(.32f+.025f*skill,(1.85f+.18f*skill)/fmaxf(.1f,r_dist(goal,ai->aim)));
        for(int k=0;k<3;k+=2)ai->aim[k]+=gain*(goal[k]-ai->aim[k]);
        r_sky_limit(ai->aim,78);r_bound_attack(ai->aim);
    }
    int clip=pair?8+(ai->move-RH_CLAP):ai->move+1,frame=f,end=0,pulse=0,damage=0,angle=48,base=52;
    unsigned sound=0,fx=0;
    float along=0,across=0,y=36,dir=ai->heading,radius=14;
    int warn=0;float plant=0;
    h->hold=h->shot_count=0;
    switch(ai->move){
    case RH_PUNCH:
        /* The original starts hundreds of units backstage. Keep the
         * horizontal pass and overhead return inside the playable rim. */
        // The two archives launch along opposite local X axes.
        end=180;dir+=i?1.5707963f:-1.5707963f;
        along=-72+121*r_hand_ramp(f,0,76)-72*r_hand_ramp(f,78,138);
        y=34-22*r_hand_ramp(f,-32,14)+(i?26:35)*r_hand_beat(f,60,94,126,180)+22*r_hand_ramp(f,126,180);
        warn=f>=-30&&f<0;
        if(f>=0&&f<59){damage=23;angle=35;base=68;}
        if(!f){sound=320014;fx=0x219;}
        if(f>=8&&f<56&&f%8==0)fx=0x219;
        if(f==58){sound=155;fx=0x217;}
        break;
    case RH_SWEEP:
        end=80;along=-55+102*r_hand_ramp(f,14,46);
        if(f<10)clip=12;
        else if(f<50)frame=f-10;
        else{clip=13;frame=f-50;}
        across=(i?1:-1)*5*sinf(.12f*f);
        y=31-20*r_hand_beat(f,0,24,46,78);
        warn=f>=0&&f<30;
        if(f>=30&&f<37){damage=i?14:17;angle=31;fx=0x407;}
        if(f==30)sound=320007;
        break;
    case RH_DRILL:
        end=280;
        y=36+61*r_hand_beat(f,68,86,96,108)-15*r_hand_beat(f,96,108,208,247);
        plant=r_hand_beat(f,102,108,186,209);warn=f>=8&&f<36;
        if(f>=36&&f<108){damage=i?6:5;base=14;angle=82;}
        if(f>=108&&f<190){
            pulse=1+(f-108)/12;damage=f>=180?14:i?3:2;
            base=f>=180?60:10;angle=82;
        }
        if(f==36)sound=320020;
        if(f==100)sound=320019;
        if(f==108)sound=152;
        if(f>=68&&f<100&&f%4==0)fx=0x405;
        if(f>=108&&f<190&&f%6==0)fx=0x407;
        if(f==214)fx=0x407;
        break;
    case RH_PALM:
        end=276;dir+=i?1.36f:-1.36f;
        y=37+39*r_hand_beat(f,55,100,110,120)-28*r_hand_beat(f,110,120,202,236);
        plant=r_hand_beat(f,110,116,203,222);warn=f>=80&&f<118;
        if(f>=118&&f<124){damage=24;angle=78;base=65;}
        if(f==28)sound=155;
        if(f==114)sound=320016;
        if(f==118){sound=117;fx=0x3fc;}
        if(i&&(f==216||f==238))sound=158;
        break;
    case RH_POKE:{
        end=180;
        if(f>=36){clip=11;frame=f-36;}
        along=-45;y=33-16*r_hand_beat(f,12,40,140,176);
        for(int j=0;j<3;j++){
            int hit=36+(i?(j==0?17:j==1?53:92):14+38*j);
            int stop=hit+(i&&j<2?6:8);
            along+=36*r_hand_beat(f,hit-12,hit,stop,stop+14);
            if(f>=hit-12&&f+1<hit)warn=1;
            if(f+1>=hit&&f<stop){pulse=j;damage=j==2?16:i?6:7;base=j==2?56:14;angle=52;}
            if(f==(hit&~1)){sound=j==2?(i?159:158):i?320009:159;fx=0x3f3;}
        }
        if(f==26){sound=131;fx=0x3f4;}
        break;}
    case RH_CRAWL:
        end=281;
        if(f<149)clip=14;
        else if(f<245)frame=f-149;
        else{clip=15;frame=f-245;}
        along=-52+98*r_hand_ramp(f,118,245);
        across=5*sinf(.13f*f)*r_hand_beat(f,115,149,245,273);
        y=34+22*r_hand_beat(f,10,57,90,120)-14*r_hand_beat(f,90,120,245,281);
        plant=r_hand_beat(f,118,149,245,263);warn=f>=96&&f<120;
        if(f>=120&&f<245){
            pulse=f<149?0:1+(f-149)/24;
            if(f<149||(f-149)%24<20){damage=9;base=32;angle=67;}
            if(f%12==0){sound=10;fx=0x3fb;}
        }
        if(f==60){sound=131;fx=0x218;}
        if(f==262)sound=165;
        break;
    case RH_FLAIL:
        end=238;
        y=41-28*r_hand_beat(f,27,60,192,233);
        across=6*sinf(.12f*(f-60))*r_hand_beat(f,60,85,176,200);
        plant=r_hand_beat(f,54,60,192,205);warn=f>=32&&f<60;
        if(f>=60&&f<192){
            pulse=(f-60)/12;damage=pulse==10?16:4;base=pulse==10?62:14;angle=74;
            if((f-60)%12==0){sound=135;fx=0x405;}
        }
        break;
    case RH_BEAM:
        end=620;clip=f<107?17:f<507?18:19;frame=f-(clip==19?507:clip==18?107:0);
        along=-49+26*sinf((f-108)*.031416f)*r_hand_beat(f,100,155,460,510);y=37+11*r_hand_beat(f,16,105,507,597);
        warn=f>=70&&f<108;
        if(f==10||f==40||f==106)fx=0x219;
        if(f==106)sound=320003;
        if(f>=108&&f<507&&f%18==0)fx=0x3f3;
        break;
    case RH_BOMBS:
        end=294;clip=20;along=-52+104*r_hand_ramp(f,60,235);y=50;
        warn=f>=40&&f<70;
        if(f==40)sound=131;
        if(f>=40&&f<52&&f%4==0)fx=0xa0;
        break;
    case RH_GUN:
        end=237;clip=f<45?21:f<216?22:23;frame=f-(clip==23?216:clip==22?45:0);
        along=-70;y=31-19*r_hand_beat(f,12,44,216,236);
        if(f>=45&&f<216)along-=5*r_hand_beat((f-45)%57,0,4,4,17);
        warn=f>=20&&f<46;
        if(f==24){sound=123;fx=0x3f3;}
        if(f==216)sound=166;
        break;
    case RH_FIST:
        end=247;clip=f<70?24:f<90?25:26;frame=f-(clip==26?90:clip==25?70:0);
        y=36+61*r_hand_beat(f,20,68,84,96)-26*r_hand_beat(f,84,96,182,233);
        plant=r_hand_beat(f,88,94,174,188);warn=f>=62&&f<96;
        if(f>=70&&f<90&&f%4==0)fx=0x405;
        if(f==90){sound=320015;fx=0x3f3;}
        if(f==96){sound=118;fx=0x3fc;}
        if(i&&(f==186||f==208))sound=158;
        if(f>=96&&f<101){damage=i?26:24;base=67;angle=80;radius=22;}
        break;
    case RH_DROP:
        end=170;dir+=i?1.60f:-1.60f;clip=f<50?27:28;frame=f-(clip==28?50:0);
        y=38+70*r_hand_beat(f,0,47,78,98)-29*r_hand_beat(f,78,98,127,165);
        plant=r_hand_beat(f,88,94,126,142);warn=f>=58&&f<96;
        if(f>=0&&f<50&&f%4==0)fx=0x22c;
        if(f==50){sound=320013;fx=0x23a;}
        if(f==96){sound=117;fx=0x3fc;}
        if(f>=96&&f<109){damage=f<102?25:13;base=65;angle=77;radius=22;}
        break;
    case RH_AIRPLANE:
        end=358;dir+=i?1.5707963f:-1.5707963f;clip=f<120?29:f<239?30:31;frame=f-(clip==31?239:clip==30?120:0);
        along=-63+126*r_hand_ramp(f,124,228)-(i?0:104*r_hand_ramp(f,244,346));
        across=18*sinf(f*.035f)*r_hand_beat(f,0,35,95,121);
        // Crazy returns along the locked lane and banks out after contact.
        if(i)across+=26*r_hand_beat(f,232,270,298,354);
        y=43-31*(i?r_hand_beat(f,99,151,213,258):r_hand_beat(f,108,153,208,246))
            +5*r_hand_beat(f,230,260,310,358);
        warn=f>=84&&f<120;
        if(f==0)sound=320011;
        if(f==50)fx=0x5f;
        if(f==100)fx=0x219;
        if(f==120)sound=320012;
        if(f>=120&&f<236&&f%6==0)fx=0x40c;
        if(f==214)fx=0x1b6;
        if(f==240)fx=0x405;
        if(f>=120&&f<239){damage=23;base=62;angle=37;}
        break;
    case RH_SLAP:
        // Mid-swat wrist to fingertip vector is (-28, -16) in XZ.
        end=60;dir+=i?-2.09f:2.09f;clip=i?32:7;along=-57+96*r_hand_ramp(f,20,50);
        y=34-22*r_hand_beat(f,0,22,48,60);warn=f>=0&&f<22;
        if(f>=22&&f<49){damage=20;angle=24;base=59;}
        if(f==22){sound=320008;fx=0x407;}
        break;
    case RH_WALK:
        if(f==168){
            ai->walk_contact=0;
            for(int n=0;n<8;n++)if((royale.alive&(1u<<n))&&!(royale.platforms&(1u<<n))&&
                r_dist(h->pos,royale.p[n].xyz)<30&&fabsf(h->pos[1]-royale.p[n].xyz[1])<39)ai->walk_contact=1;
        }
        if(f>=170&&!ai->walk_contact){
            end=208;clip=15;frame=f-170;along=-15;y=20+20*r_hand_ramp(f,170,208);break;
        }
        end=268;clip=f<67?14:f<169?6:f<229?33:15;
        frame=f-(clip==15?229:clip==33?169:clip==6?67:0);
        along=-69+54*r_hand_ramp(f,67,169)+12*r_hand_beat(f,169,182,186,212);
        y=40-20*r_hand_beat(f,30,67,226,265);
        plant=r_hand_beat(f,56,67,167,175);warn=f>=158&&f<182;
        if(f==18)sound=154;
        if(f>=68&&f<168&&(f-68)%24==0){sound=10;fx=0x3f8;}
        if(f>=182&&f<187){damage=20;base=68;angle=55;}
        if(f==182){sound=102;fx=0x3f3;}
        break;
    case RH_GRAB:case RH_TEAM_GRAB:{
        int grab=pair?78:52,reach=pair?44:26;
        if(!pair&&f>0&&f<grab)frame=f*30/grab;
        int slam=(ai->serial+i)%2;
        along=-(pair?28:38)+(pair?16:34)*r_hand_beat(f,0,reach,grab+64,grab+123);
        y=33-20*r_hand_beat(f,-6,reach,grab,grab+34);
        warn=f>=-24&&f<reach;
        if(f>=grab-5&&f<grab&&!ai->caught){
            for(int offset=0;offset<8;offset++){
                int n=(ai->target+offset)%8;
                if(!(royale.alive&(1u<<n))||(royale.platforms&(1u<<n))||battle.hands[1-i].hold==n+1)continue;
                float* pos=royale.p[n].xyz;
                if(r_dist(pos,h->pos)<16&&fabsf(pos[1]+8-h->pos[1])<15){
                    ai->caught=n+1;ai->escape=0;ai->axis=0;ai->buttons=battle.pad[n].buttons;break;
                }
            }
        }
        if(ai->caught&&!(royale.alive&(1u<<(ai->caught-1))))ai->caught=0;
        if(ai->caught&&f>=grab&&f<grab+(pair?160:108)){
            unsigned n=ai->caught-1;
            SmbInput* pad=&battle.pad[n];
            int axis=(pad->stick_x>.64f)-(pad->stick_x<-.64f)+3*((pad->stick_y>.64f)-(pad->stick_y<-.64f));
            if(royale.people&(1u<<n)){
                if(pad->buttons&~ai->buttons&0xf10)ai->escape+=7;
                if(axis&&axis!=ai->axis)ai->escape+=4;
            }else if((royale.tick+n)%(13-royale.level)==0)ai->escape+=5;
            ai->axis=axis;ai->buttons=pad->buttons;
            if(ai->escape>=34+fminf(28,fmaxf(0,(float)r_start_hp-royale.p[n].hp)*.18f)){
                ai->caught=0;fx=0x407;sound=10;
            }
        }
        clip=pair?40:34;end=grab+(pair?100:45);
        if(f>=grab){
            frame=f-grab;
            if(!ai->caught)clip=pair?42:39;
            else{
                int release=pair?160:108;
                end=grab+release+(slam?90:105);
                if(frame<release){
                    clip=pair?41:frame<19?35:36;
                    if(clip==36)frame-=19;
                }else{
                    frame-=release;clip=slam?38:37;
                    if(slam){y-=23*r_hand_beat(frame,20,34,49,80);plant=r_hand_beat(frame,28,34,49,62);}
                    if(frame==34){damage=slam?21:17;angle=slam?78:34;base=75;radius=21;fx=slam?0x3fc:0x3f3;sound=9;}
                }
            }
        }
        if(ai->caught&&f>=grab&&!damage&&clip!=37&&clip!=38)h->hold=ai->caught;
        if(ai->caught&&(clip==37||clip==38)&&frame<34)h->hold=ai->caught;
        if(f==(reach&~1)){sound=156;fx=0x219;}
        if(f==grab&&!ai->caught)fx=0x22c;
        break;}
    case RH_CLAP:{
        end=310;along=-48;y=35-18*r_hand_beat(f,25,62,240,300);
        /* Both clips are authored about a common axis. */
        /* The paired headings already oppose one another. */
        along+=23*r_hand_beat(f,40,140,146,164);
        if(f==40)fx=0x23b;
        const int beats[]={174,192,240};
        for(int j=0;j<3;j++){
            int b=beats[j];
            along+=39*r_hand_beat(f,b-10,b,b+2,b+10);
            if(f>=b-10&&f<b)warn=1;
            if(f>=b&&f<=b+2){pulse=j;damage=j==2?19:7;angle=78;base=j==2?64:16;}
            if(f==b){if(!i)sound=225;fx=0x22f;}
        }
        break;}
    case RH_ROCK_PAPER:
        end=245;
        // Center the fist and palm over the same strike point at contact.
        along=i?-60+52*r_hand_beat(f,124,140,166,201):-23+15*r_hand_beat(f,94,128,166,201);
        y=32-16*r_hand_beat(f,98,132,172,211)+(i?30*r_hand_beat(f,10,48,104,131):0);
        warn=f>=108&&f<132;
        if(f>=132&&f<148){damage=f<140?3:25;angle=60;base=f<140?12:67;pulse=f>=140;}
        if(f==132&&i){sound=320010;fx=0x22f;}
        if(f==140){if(i)sound=118;fx=0x3f3;}
        break;
    case RH_CRUSH:
        end=290;along=-36+23*r_hand_beat(f,108,155,202,252);
        y=38+32*r_hand_beat(f,112,144,147,158)-27*r_hand_beat(f,147,158,203,261);
        plant=r_hand_beat(f,148,154,200,215);warn=f>=120&&f<156;
        if(f>=156&&f<166){damage=26;base=67;angle=80;}
        if(f==130&&i)sound=110;
        if(f==130)fx=i?0x214:0x215;
        if(f==156){if(!i)sound=320015;fx=0x3fc;}
        if(f==162&&i)sound=117;
        break;
    }
    if(warn)royale.hand_windup|=1u<<i;
    int bank=i&&ai->move==RH_AIRPLANE;
    float retreat=bank?r_hand_ramp(f,246,356):r_hand_ramp(f,end-12,end+26);
    float sx=sinf(ai->heading),sz=cosf(ai->heading);
    float target[]={ai->aim[0]+sx*along+sz*across,ai->aim[1]+y,ai->aim[2]+sz*along-sx*across};
    if(ai->caught&&(ai->move==RH_GRAB||ai->move==RH_TEAM_GRAB)){
        float carry=pair?r_hand_ramp(f,78,136):r_hand_ramp(f,52,98);
        float lane=pair?(i?-15:15):0;
        target[0]+=carry*(royale.arena[0]+lane-target[0]);
        target[2]+=carry*(royale.arena[2]-target[2]);
    }
    for(int k=0;k<3;k++){
        float home=royale.center[k]+(k==1?42:k==0?(i?-55:55):0);
        target[k]+=(home-target[k])*retreat;
    }
    /* Only a committed background pass may stage outside the storm.
     * Keep the telegraph and damaging path over the playable floor. */
    float away=ai->move==RH_PUNCH?r_hand_beat(f,-56,-12,0,40):
               bank?r_hand_beat(f,40,94,112,164):ai->move==RH_AIRPLANE?r_hand_beat(f,40,95,122,169):0;
    ai->excursion=away>0;
    r_sky_limit(target,85);r_bound_attack(target);
    if(away>0){
        float depth=royale.radius+116;
        const float* origin=bank?ai->aim:royale.center;
        target[0]+=away*(origin[0]-sx*depth-target[0]);
        target[2]+=away*(origin[2]-sz*depth-target[2]);
        target[1]+=away*15;
    }
    // Separate independent moves before integrating the wrist. Preserve
    // intentional duo contact, grabs and committed low attack paths.
    const SmbArenaHand* other=&battle.hands[1-i];
    if(!pair&&royale.map==2&&other->hp>0&&!battle.hand_entry[1-i]&&!h->hold&&away==0){
        float x=target[0]-other->pos[0],z=target[2]-other->pos[2];
        float dy=fabsf(target[1]-other->pos[1]),d=hypotf(x,z);
        if(d<42&&dy<29){
            float gap=sqrtf(42*42-dy*dy);
            float push=fmaxf(0,gap-d)*(damage||plant>.5f?.28f:.9f);
            if(d<2){x=i?-1:1;z=0;d=1;}
            target[0]+=push*x/d;target[2]+=push*z/d;
            r_bound_attack(target);
        }
    }
    /* Saturate travel without overshooting a stop. Orders never depend
     * on last frame's camera or the current facing of the target. */
    float gain=f>=0?.87f:.21f,cap=away>0?(f>=0?24.f:13.f):f>=0?16.f:4.6f;
    float length=0;
    for(int k=0;k<3;k++){
        float d=target[k]-h->pos[k];
        float v=ai->velocity[k]+(gain*d-ai->velocity[k])*(f>=0?.92f:.56f);
        ai->velocity[k]=d*v<=0?0:copysignf(fminf(fabsf(d),fabsf(v)),d);
        length+=ai->velocity[k]*ai->velocity[k];
    }
    float limit=cap/fmaxf(cap,sqrtf(length));
    for(int k=0;k<3;k++){ai->velocity[k]*=limit;h->pos[k]+=ai->velocity[k];}
    if(!ai->excursion&&r_dist(h->pos,royale.center)>royale.radius+1&&
       (ai->move==RH_PUNCH||ai->move==RH_AIRPLANE))ai->excursion=1;
    if(!ai->excursion)r_bound_attack(h->pos);
    if(ai->excursion&&r_dist(h->pos,royale.center)>royale.radius)damage=0;
    h->floor=r_hand_ground(h->pos);h->plant=plant;
    if(plant>0){
        float contact=ai->move==RH_PALM||ai->move==RH_DROP||ai->move==RH_CRUSH?8.f:ai->move==RH_FIST?10.f:21.f;
        h->pos[1]+=plant*(h->floor+fminf(y,contact)-h->pos[1]);
    }
    /* Pick a single signed arc per approach. Never re-solve +/- pi from
     * the moving target, or add a second spin to the animated wrist. */
    if(!age){
        ai->start_yaw=h->yaw;
        ai->turn=remainderf(dir-h->yaw,6.2831853f);
    }
    h->yaw=ai->start_yaw+ai->turn*r_ease((age+1.f)/wind);
    float mix=r_hand_ramp(f,-22,0)*(1-r_hand_ramp(f,end,end+22));
    h->tilt=0;h->curl=.26f;
    battle.hand_roll[i]=battle.hand_flex[i]=0;
    if(i&&pair&&(f==-44||f==-18))fx=0x219;
    if(mix<=.01f||f>=end){clip=16;frame=2*royale.hand_tick;mix=1;h->tilt=0;}
    battle.hand_clip[i]=clip;
    battle.hand_phase[i]=fmaxf(0,frame);
    battle.hand_mix[i]=mix;
    if(damage)r_hand_strike(i,pulse,damage,angle,base,radius);
    battle.hand_fx[i]=sound|(fx<<20);
    r_hand_fire(i,f);
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_MOVES"))
        fprintf(stderr,"HAND_STEP %d %u %d %d %d %.5f %.3f %.3f %.3f %d\n",i,ai->move,f,clip,frame,h->yaw,h->pos[0],h->pos[1],h->pos[2],damage);
    if(f>=end+26)ai->done=1;
}
static void r_hand_down(int i){
    battle.hand_entry[i]=battle.hand_clip[i]=0;
    battle.hands[i].shot_count=battle.hands[i].hold=battle.hands[i].plant=0;
    if(battle.hand_death[i])return;
    r_hand_ai[i].death_y=battle.hands[i].pos[1];
    battle.hand_death[i]=1;
    if(royale.map==1||battle.hands[1-i].hp<=0)r_stop_stage_music();
    royale.hand_windup&=~(1u<<i);
    r_notice(i?"CRAZY HAND DEFEATED":"MASTER HAND DEFEATED");
}
/* Start each existing SM64 platform in Adventure's falling action.
 * Its behavior owns collision, shaking, both sounds, dust and deletion.
 * The usual trigger reads Bowser's state, which isn't needed in Arena. */
static void r_sky_collapse(void){
    if(!royale.sky_break||royale.tick<royale.sky_break)return;
    unsigned age=royale.tick-royale.sky_break;
    if(age>180||age%20)return;
    unsigned piece=1+age/20;
    for(int k=0;k<OBJECT_POOL_CAPACITY;k++){
        struct Object* o=&gObjectPool[k];
        if(!(o->activeFlags&ACTIVE_FLAG_ACTIVE)||o->behavior!=segmented_to_virtual(bhvFallingBowserPlatform)
           ||o->oBehParams2ndByte!=piece||o->oAction>=2)continue;
        o->oAction=2;o->oTimer=0;
        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB SKY collapse piece=%u tick=%u\n",piece,royale.tick);
        break;
    }
}
static void r_hand_fallout(void){
    int finished=1;
    for(int i=0;i<royale.map;i++){
        unsigned age=battle.hand_death[i];
        if(!age){finished=0;continue;}
        if(age>=90)continue;
        age=++battle.hand_death[i];
        SmbArenaHand* h=&battle.hands[i];
        float t=r_ease(age/78.f);
        // Six more arena units are roughly a third of a standing fighter.
        h->pos[1]=r_hand_ai[i].death_y+42*t;
        h->tilt+=(3.14159265f-h->tilt)*.115f;
        h->yaw+=remainderf(royale.orbit[0].yaw-h->yaw,6.2831853f)*.12f;
        h->curl+=(.12f-h->curl)*.14f;
        battle.hand_flex[i]*=.85f;
        battle.hand_roll[i]*=.85f;
        if(age<90)finished=0;
        else{
            /* land on a reachable part of the deck, even on a missing tile */
            if(!r_floor(h->pos[0]*10,h->pos[2]*10,royale.arena[1]*10,320,royale.boss))
                memcpy(royale.boss,royale.arena,12);
            r_sky_limit(royale.boss,78);
            royale.boss[1]=royale.sky_break?royale.arena[1]:fmaxf(royale.arena[1]-2,royale.boss[1]);
        }
    }
    if(finished&&!royale.reward){
        if(smb_seat_count(royale.alive)>1)royale.shared=royale.alive;
        royale.reward=48;
        memcpy(royale.center,royale.arena,12);royale.radius=180;
        fprintf(stderr,"SMB ARENA final burst tick=%u\n",royale.tick);
    }
}
static void r_hands(void){
    battle.hand_fx[0]=battle.hand_fx[1]=0;
    battle.hand_floor=royale.arena[1];
    if(royale.mode!=R_ARENA||!royale.map||royale.state!=R_FIGHT)return;
    if(!royale.hand_tick){
        unsigned remaining=r_contenders();
        if((remaining>r_boss_threshold()&&!(getenv("SMB_SMOKE")&&getenv("SMB_R_CARD")&&royale.tick>=260))||!remaining||!royale.alive)return;
        memset(r_hand_ai,0,sizeof r_hand_ai);
        if(royale.map==2&&gCurrLevelNum==LEVEL_BOWSER_3)
            royale.sky_break=royale.tick+SMB_HAND_STAGGER+1;
        r_pair_next=SMB_HAND_READY(1)+(getenv("SMB_SMOKE")&&getenv("SMB_R_MOVES")?548:130-12*r_hand_skill());
        r_pair_count=0;
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_ACTION_CARD"))royale.hand_tick=SMB_HAND_READY(1);
        for(int i=0;i<royale.map;i++){
            SmbArenaHand* h=&battle.hands[i];
            memcpy(h->pos,royale.center,12);h->pos[0]+=i?-65:65;h->pos[1]+=65;h->hp=200;
            h->yaw=i?1.57f:-1.57f;
            r_hand_ai[i].target=99;
            r_hand_pick(i,0);
        }
        r_notice(royale.map==1?"MASTER HAND APPROACHES":"MASTER HAND   +   CRAZY HAND");
        fprintf(stderr,"SMB ARENA spawn hands=%u hp=200 fighters=%u\n",royale.map,remaining);
    }
    royale.hand_windup=0;
    r_sky_collapse();
    r_hand_fallout();
    if(!royale.alive||royale.reward)return;
    unsigned clock=royale.hand_tick++;
    /* Both fighters and the storm keep ticking during a staggered fly-in.
     * Solid contact starts after arrival. Strikes have separate active frames. */
    for(int i=0;i<royale.map;i++){
        SmbArenaHand* h=&battle.hands[i];
        int age=(int)clock-SMB_HAND_STAGGER*i;
        battle.hand_entry[i]=0;
        if(h->hp<=0||age>=SMB_HAND_ENTRY_TICKS)continue;
        battle.hand_entry[i]=age<0?0:age+1;
        float u=fmaxf(0,age/(float)(SMB_HAND_ENTRY_TICKS-1)),side=i?-1:1;
        /* Settle over the rim before the fingers finish their entrance. */
        float a=r_ease(u*1.22f);
        float wave=sinf(3.141593f*u);
        /* Fly in across the far rim, independent of the fighters' jumps
         * and reversals. Finish level with the first approach. */
        float reach=fminf(99,fmaxf(55,royale.radius*.76f));
        /* Keep the reveal below the top gauges, with room for the radar. */
        float d=reach+(fminf(121,royale.radius+8)-reach)*(1-a);
        float arc=.28f+.14f*a+.04f*wave;
        h->pos[0]=royale.center[0]+side*d*cosf(arc);
        h->pos[1]=royale.arena[1]+42+7*(1-a)+3*wave;
        h->pos[2]=royale.center[2]-d*sinf(arc);
        r_sky_limit(h->pos,85+105*(1-a));
        h->yaw=side*(arc-1.5707963f);
        h->tilt=-1.82f+.39f*a;h->curl=.23f+.48f*wave;
        battle.hand_roll[i]=side*.22f*sinf(6.283185f*u);
        battle.hand_flex[i]=.05f;
    }
    for(int i=0;i<royale.map;i++){
        SmbArenaHand* h=&battle.hands[i];
        if(clock>=SMB_HAND_READY(i)&&h->hp>0&&!r_hand_ai[i].excursion&&royale.time%15==0&&r_dist(h->pos,royale.center)>royale.radius){
            h->hp=fmaxf(0,h->hp-.25f*r_storm_damage());
            if(!h->hp)r_hand_down(i);
        }
    }
    int both=battle.hands[0].hp>0&&battle.hands[1].hp>0;
    /* A longer team move must not consume the next solo interval. */
    if(both&&r_hand_ai[0].move>=RH_CLAP&&r_hand_ai[1].move>=RH_CLAP){
        if(r_hand_ai[0].done&&r_hand_ai[1].done){
            r_pair_next=clock+(220-20*r_hand_skill());
            for(int j=0;j<2;j++)r_hand_pick(j,0);
        }else r_pair_next=clock+1;
    }
    if(both&&clock>=r_pair_next&&r_hand_ai[0].done&&r_hand_ai[1].done){
        for(int i=0;i<2;i++)r_hand_pick(i,1);
        r_notice(r_hand_name[r_hand_ai[0].move]);
        r_pair_count++;r_pair_next=clock+(getenv("SMB_SMOKE")&&getenv("SMB_R_MOVES")?153:238);
    }
    for(int i=0;i<royale.map;i++){
        if(battle.hands[i].hp<=0)continue;
        RHandAI* ai=&r_hand_ai[i];
        if(ai->done&&both&&clock>=r_pair_next-36){
            /* Drift in place while the other glove finishes its action. */
            SmbArenaHand* h=&battle.hands[i];
            h->pos[1]+=.13f*(royale.arena[1]+42+2*sinf(.095f*clock+i)-h->pos[1]);
            r_bound_attack(h->pos);
            h->shot_count=h->hold=0;h->tilt*=.75f;
            battle.hand_clip[i]=16;battle.hand_phase[i]=clock*2;battle.hand_mix[i]=1;
            if(clock%18==0)battle.hand_fx[i]=0x42d<<20;
            continue;
        }
        if(ai->done||(!both&&ai->move>=RH_CLAP))r_hand_pick(i,0);
        if(clock<SMB_HAND_READY(i))continue;
        if(clock==SMB_HAND_READY(i)&&getenv("SMB_SMOKE"))
            fprintf(stderr,"SMB ARENA entered hand=%d tick=%u\n",i,royale.tick);
        r_hand_step(i);
    }
}
static void smb_boss_homing(void){
    if(!embedded_homing)return;
    float points[2][3]={{0}};
    unsigned mask=0;
    if(royale.state==R_FIGHT&&royale.hand_tick){
        for(unsigned i=0;i<2;i++)if(royale.hand_tick>SMB_HAND_READY(i)&&battle.hands[i].hp>0&&!battle.hand_death[i]){
            memcpy(points[i],battle.hands[i].pos,sizeof points[i]);mask|=1u<<i;
        }
    }else if((!royale.state||(royale.state==R_BOSS&&!royale.reward))&&smb_bowser.generation==world_generation){
        struct Object* o=smb_bowser.object;
        if(o&&o->activeFlags&&o->behavior==segmented_to_virtual(bhvBowser)&&smb_bowser_remaining(o)){
            points[0][0]=o->oPosX*.1f;points[0][1]=o->oPosY*.1f+14.f;points[0][2]=o->oPosZ*.1f;mask=1;
        }
    }
    embedded_homing(mask,points);
}
static void r_hand_hits(void){
    if(!royale.hand_tick||royale.state!=R_FIGHT)return;
    for(int i=0;i<2;i++){
        SmbArenaHand* h=&battle.hands[i];
        typeof(r_hand_ai[0])* ai=&r_hand_ai[i];
        if(royale.hand_tick<=SMB_HAND_READY(i))continue;
        for(unsigned j=0;h->hp>0&&j<snapshot.hit_count;j++){
            const SmbHit* a=&snapshot.hit[j];
            if(a->owner>=8||!(royale.alive&(1u<<a->owner))||a->flags&16||!(a->damage>0&&a->damage<=100))continue;
            int seen=0;for(int k=0;k<16;k++)if(ai->expiry[k]>royale.tick&&ai->source[k]==a->source)seen=1;
            if(seen)continue;
            float v[3],w[3],dot=0,len=0,dist=0;
            for(int k=0;k<3;k++){
                v[k]=a->end[k]-a->start[k];w[k]=h->pos[k]-a->start[k];
                dot+=v[k]*w[k];len+=v[k]*v[k];
            }
            float t=len>0?fminf(1,fmaxf(0,dot/len)):0;
            for(int k=0;k<3;k++){float d=w[k]-t*v[k];dist+=d*d;}
            float reach=20+a->radius;
            if(!(dist<reach*reach))continue;
            unsigned slot=ai->cursor++%16;
            ai->source[slot]=a->source;ai->expiry[slot]=royale.tick+12;
            royale.p[a->owner].boss_damage+=fminf(h->hp,a->damage);
            if(i==1&&a->damage>=h->hp)royale.p[a->owner].crazy_ko=1;
            h->hp=fmaxf(0,h->hp-a->damage);royale.hand_impact[i]=royale.tick+6;
            if(embedded_impact)embedded_impact(a->source,a->index,h->pos);
            if((a->flags&1)&&embedded_contact)embedded_contact(a->source);
            if(!h->hp)r_hand_down(i);
            fprintf(stderr,"SMB ARENA damage hand=%d hp=%.2f owner=%u\n",i,h->hp,a->owner);
        }
    }
}
/* Offline collision probe. Feed a known weapon capsule into the regular
 * target scan twice, using the same swing ID for both simulation steps. */
static void r_test_weapon(void){
    if(snapshot.hit_count>=SMB_HITS)return;
    struct Object* o=NULL;
    SmbHit a=smb_npc_environment_hit(15,0,45,38);
    a.source=0x6a000000u+royale.tick/30;a.radius=4;a.flags=1;a.kind=12;
    if(royale.state==R_BOSS&&royale.time>=20&&royale.time<=50){
        o=smb_bowser.object;a.owner=6;
    }else if(royale.hand_tick==28){
        memcpy(a.start,battle.hands[0].pos,12);
    }else if(!royale.mode&&royale.tick==213){
        for(int j=0;j<OBJECT_POOL_CAPACITY;j++){
            struct Object* b=&gObjectPool[j];
            if((b->activeFlags&ACTIVE_FLAG_ACTIVE)&&b->behavior==segmented_to_virtual(bhvBobomb)&&b->oInteractType&&b->hitboxRadius>0){o=b;break;}
        }
        if(!o)return;
    }else return;
    if(o){
        a.start[0]=o->oPosX*.1f;a.start[1]=o->oPosY*.1f+(royale.mode?14:3);a.start[2]=o->oPosZ*.1f;
    }
    memcpy(a.end,a.start,12);
    snapshot.hit[snapshot.hit_count++]=a;
}
/* Melee intervals are in 60 Hz frames. Both hosts simulate at 30 Hz,
 * independent of presentation speed. Only the Royale drop pool uses this clock. */
static void r_schedule_drop(void){
    royale.next_drop=0;
    if(!royale.items||!royale.frequency||royale.frequency>=R_FREQ_COUNT)return;
    royale.next_drop=royale.tick+r_drop_delay(royale.frequency);
    if(getenv("SMB_SMOKE"))
        fprintf(stderr,"SMB ROYALE rate=%u tick=%u next_drop=%u\n",royale.frequency,royale.tick,royale.next_drop);
}
/* Blast lines stay fixed to the level, independent of the moving storm.
 * Course geometry includes isolated platforms outside the spawn group. */
static float r_ceiling;
static void r_blast_setup(void){
    r_ceiling=royale.arena[1]+185;
    if(royale.mode==R_COURSE){
        for(int j=0;j<r_size;j++)r_ceiling=fmaxf(r_ceiling,r_nodes[j].p[1]+185);
        for(int j=0;j<R_COUNT;j++)if(r_roster()&(1u<<j))r_ceiling=fmaxf(r_ceiling,royale.start[j][1]+185);
    }
}
/* Fixed deck bounds plus roughly 40 units for recovery. Fire Sea rotates
 * about the origin, so bound the tilted rim by its full 3D radius. */
static float r_side_limit(void){
    switch(gCurrLevelNum){
    case LEVEL_BOWSER_1:return 348.f; /* Dark World rim 307.2 */
    case LEVEL_BOWSER_2:return 372.f; /* hypot(307.2,122.9) < 331 */
    case LEVEL_BOWSER_3:return 370.f; /* outer platforms reach 329.75 */
    default:return 255.f;
    }
}
static int r_blast_out(const RoyaleFighter* p){
    const float* v=p->xyz;
    if(!isfinite(v[0]+v[1]+v[2])||fabsf(v[0])>815||fabsf(v[2])>815||v[1]<royale.low)return 1;
    int launched=p->launched_until&&p->launched_until>=royale.tick;
    if(royale.mode!=R_COURSE){
        /* Give recoveries room beyond the deck. Only hit flight can KO
         * off the top, so a high jump or Up+B is safe. */
        return r_dist(v,royale.arena)>r_side_limit() || (launched&&v[1]>r_ceiling);
    }
    if(!launched)return 0;
    if(v[1]>r_ceiling)return 1;
    if(r_dist(v,p->launch)<145)return 0;
    struct Surface* floor=NULL;
    float x=v[0]*10,z=v[2]*10;
    float y=find_floor(x,v[1]*10+100,z,&floor);
    if(floor&&floor->type!=SURFACE_DEATH_PLANE&&floor->type!=SURFACE_VERTICAL_WIND)return 0;
    if(find_water_level(x,z)>-10000)return 0;
    /* Don't ring out a fighter over a small gap between ledges. */
    for(int j=0;j<r_size;j++)if(r_dist(r_nodes[j].p,v)<85)return 0;
    return 1;
}
static void r_damage(void){
    unsigned now=royale.time;
    if(royale.next_drop&&royale.tick>=royale.next_drop){
        float* source=royale.center;
        if(r_size){
            for(int j=0;j<80;j++){
                RNode* n=&r_nodes[royale_random()%r_size];
                if(n->group==r_group&&n->land&&r_dist(n->p,royale.center)<royale.radius-35){source=n->p;break;}
            }
        }
        r_drop(source,royale.tick,fminf(royale.radius*8,r_size?300:790));
        r_schedule_drop();
    }
    unsigned dead=0,breathe_alarm=0,stars=smb_stars();battle.drowned=0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_STAR_RING")&&royale.tick>=210)royale.radius=1;
    for(unsigned i=0;i<8;i++)if(royale.alive&(1u<<i)){
        RoyaleFighter* p=&royale.p[i];float* pos=p->xyz;
        float damage=fmaxf(0,embedded_actor_damage(i,0));
        if(stars&(1u<<i))p->storm_flash=0;
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_STAR_CHECK")&&i==0&&royale.tick%15==0)
            fprintf(stderr,"STAR CHECK tick=%u mask=%x hp=%.1f damage=%.1f\n",royale.tick,stars,p->hp,damage);
        if(royale.mode==R_COURSE){
            r_breathe(i,damage,stars);
            if((royale.people&(1u<<i))&&p->air[0].wet&&p->air[0].remaining<0x300&&p->hp>0)
                breathe_alarm=1;
        }
        if(damage>0){
            p->damage+=damage;
            unsigned k=battle.attacker[i];
            if(k<8&&(r_roster()&(1u<<k))&&r_team(k)!=r_team(i)){
                p->credit=k;p->last_hit=royale.tick;
                royale.p[k].dealt+=fminf(damage,p->hp);
            }
        }
        if(!(stars&(1u<<i))&&royale.state==R_FIGHT&&!royale.reward&&!(royale.platforms&(1u<<i))&&
           !p->respawn&&p->hp>0&&now%15==0&&hypotf(pos[0]-royale.center[0],pos[2]-royale.center[2])>royale.radius){
            if(!i&&getenv("SMB_SMOKE")&&getenv("SMB_R_STAR_RING"))fprintf(stderr,"STAR STORM tick=%u mask=%x\n",royale.tick,stars);
            damage+=r_storm_damage();
            p->storm_flash=royale.tick;
        }
        if(damage>0)p->hurt=1;
        p->hp=fmaxf(0,p->hp-damage);
        /* Don't let the proxy's fall with a defeated boss consume a stock.
         * A confirmed KO still requires somebody to pick up the star. */
        if(royale.state==R_BOSS&&p->hp>0&&(royale.reward||smb_host_bowser_health()==0)&&
           (r_blast_out(p)||npc_environment[i][0].dead||pos[1]<royale.arena[1]-55)){
            float back[]={royale.arena[0]+(i&1?42:-42),royale.arena[1]+14,royale.arena[2]+(i/2-1.f)*14};
            SmbNpc restored={0};
            if(!embedded_npc(i,back,&restored)){
                memcpy(pos,back,12);memset(npc_environment[i],0,sizeof npc_environment[i]);
                p->launched_until=0;p->flash=royale.tick+18;
            }
        }
        if(r_blast_out(p)){
            fprintf(stderr,"SMB ROYALE blast seat=%u pos=%.1f,%.1f,%.1f stocks=%u\n",i,pos[0],pos[1],pos[2],p->stocks);
            p->hp=0;
        }
        if(npc_environment[i][0].dead)p->hp=0;
        if(p->hp<=0){dead|=1u<<i;continue;}
        if(!i&&getenv("SMB_SMOKE")&&getenv("SMB_R_STAR_CHECK")&&(royale.tick==220||royale.tick==330)){
            SmbHit probe=smb_npc_environment_hit(9,0,55,12);probe.source=0x76000002;
            memcpy(probe.start,pos,12);memcpy(probe.end,pos,12);
            fprintf(stderr,"STAR PROBE hit=%d mask=%x\n",embedded_actor_world_hit(i,0,&probe,1),stars);
        }
        if(!i&&getenv("SMB_SMOKE")&&getenv("SMB_R_STAR_CHECK")&&royale.tick>=230&&royale.tick<=232){
            RoyaleDrop* d=&royale.drops[0];
            *d=(RoyaleDrop){.type=royale.tick-229,.expiry=royale.tick+120};
            memcpy(d->xyz,pos,12);
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_HEAL_CHECK")&&!i&&royale.tick==255){
            RoyaleDrop* test=&royale.drops[0];
            *test=(RoyaleDrop){.type=1,.expiry=royale.tick+120};
            memcpy(test->xyz,pos,12);p->hp=r_cap_hp;
        }
        int heal=royale.items?r_collect(pos,royale.tick,1u<<i,p->hp>=r_cap_hp):0;
        if(royale.items)heal+=battle.healing[i];
        battle.healing[i]=0;
        if(heal){
            p->healed+=fminf(r_cap_hp-p->hp,heal);
            p->hp=fminf(r_cap_hp,p->hp+heal);p->flash=royale.tick+22;
            char line[80];snprintf(line,sizeof line,"%s    +%d HP",p->name,heal);r_notice(line);
            fprintf(stderr,"SMB ROYALE pickup seat=%u heal=%d hp=%.1f\n",i,heal,p->hp);
        }
    }
    if(breathe_alarm)play_sound(SOUND_MOVING_ALMOST_DROWNING,gDefaultSoundArgs);
    if(dead)for(int j=0;j<5;j++)royale.drops[j].touching&=~dead;
    royale.alive&=~dead;
    for(unsigned i=0;i<8;i++)if(dead&(1u<<i)){
        RoyaleFighter* p=&royale.p[i];unsigned k=p->credit;
        /* A trade credits both finishers. Only survivors can heal. */
        if(k<8&&royale.tick-p->last_hit<=150&&r_team(k)!=r_team(i)){
            RoyaleFighter* winner=&royale.p[k];
            winner->kos++;
            if(royale.alive&(1u<<k)){
                winner->healed+=fminf(r_cap_hp-winner->hp,35);
                winner->hp=fminf(r_cap_hp,winner->hp+35);winner->flash=royale.tick+26;
            }
        }
        royale.platforms&=~(1u<<i);
        if(i<4&&(royale.people&(1u<<i))){
            typeof(royale.watch[0])* w=&royale.watch[i];
            w->target=w->next=i;w->fade=0;w->hold=royale.tick+81;
            memcpy(w->focus,p->xyz,sizeof w->focus);
        }
        r_grip_end(i,0);
        p->falls++;
        if(p->stocks&&--p->stocks)p->respawn=royale.tick+135;
        char line[80];
        if(p->respawn)snprintf(line,sizeof line,"%s    /    %u STOCK%s LEFT",p->name,p->stocks,p->stocks==1?"":"S");
        else snprintf(line,sizeof line,"%s    /    %s",p->name,(battle.drowned&(1u<<i))?"DROWNED":"KNOCKED OUT");
        r_notice(line);
        fprintf(stderr,"SMB ROYALE KO seat=%u credit=%u mask=%02x\n",i,k,royale.alive);
    }
    if(dead)r_places(99,0);
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_TIMEOUT")&&royale.tick==390)
        royale.tick=R_GO_TICK+(r_limit_ticks()?r_limit_ticks():18001);
    r_phase();
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_TIMEOUT")&&r_elapsed_ticks()==(r_limit_ticks()?r_limit_ticks():18001))
        fprintf(stderr,"SMB TIMEOUT limit=%u ended=%d boss=%u\n",r_limit_ticks(),royale.state==R_END,royale.boss_win);
    if(royale.alive!=battle.alive){
        battle.alive=royale.alive;battle.cue=0;
        embedded_royale(&battle);
    }
}
/* Pick once. The victory demo, its particles, the host shadow and the
 * camera must all refer to the same flat, visible patch of real terrain. */
static void r_podium(float* winner){
    float best=1e30f,spot[3]={0};
    int count=royale.mode?1:r_size;
    for(int j=-1;j<count;j++){
        const float* seed=j<0?winner:royale.mode?royale.arena:r_nodes[j].p;
        if(!royale.mode&&j>=0&&(r_nodes[j].wet||!r_nodes[j].land))continue;
        float x=seed[0]*10,z=seed[2]*10,v[3];
        if(!r_floor(x,z,seed[1]*10,j<0?2200:80,v))continue;
        float score=r_dist(v,winner)+.12f*fabsf(v[1]-winner[1]);
        if(royale.mode)score+=2*r_dist(v,royale.arena);
        if(score>=best)continue;
        if(find_water_level(x,z)>v[1]*10)continue;
        float height=v[1]*10-5;
        for(int k=0;k<5;k++){
            struct Surface* surface=NULL;
            float y=find_floor(x+(k==1?115:k==2?-115:0),height+100,z+(k==3?105:k==4?-105:0),&surface);
            if(!surface||fabsf(y-height)>21||surface->normal.y<.97f){score+=800;break;}
            if(surface->object)score+=90;
        }
        if(score>=best)continue;
        /* A clear face-level shot can still put a low railing across
         * the feet. Test the entire silhouette at both camera stops. */
        for(int k=0;k<6&&score<best;k++){
            int close=k>=3;
            float from[]={x+(k%3-1)*74,height+(k%3==1?165:12),z};
            float eye[]={x-(close?227:316),height+(close?206:299),z+(close?628:864)};
            if(smb_ttm_stream_ray(from,eye)<.99f){score+=1600;break;}
        }
        if(!royale.mode&&score<best)for(int k=1;k<=5;k++){
            /* Railings may ignore camera rays but still block players. */
            struct WallCollisionData rail={0};
            rail.x=x-22*k;rail.y=height+5;rail.z=z+80*k;
            rail.radius=85;rail.offsetY=35+11*k;
            if(find_wall_collisions(&rail)){score+=1350;break;}
            struct Surface* below=NULL;
            float y=find_floor(x-22*k,height+100,z+80*k,&below);
            if(!below||fabsf(y-height)>60){score+=350;break;}
        }
        /* Collision rays miss NPCs, cannons and most decorations. Keep
         * a clear corridor over the entire camera push, including a
         * little room behind the fighter for the opening pose. */
        if(!royale.mode&&score<best)for(int i=0;i<OBJECT_POOL_CAPACITY;i++){
            struct Object* obj=&gObjectPool[i];
            if(!obj->activeFlags||obj==gMarioObject||!obj->header.gfx.sharedChild||
               (obj->header.gfx.node.flags&GRAPH_RENDER_INVISIBLE))continue;
            float dz=obj->oPosZ-z,dy=obj->oPosY-height;
            if(dz< -240||dz>700||dy< -170||dy>385)continue;
            float dx=obj->oPosX-x+fmaxf(0,dz)*.275f;
            if(fabsf(dx)<220+fminf(100,fabsf(obj->hitboxRadius))){
                score+=dz< -100?300:1250;
                if(score>=best)break;
            }
        }
        if(score<best){best=score;memcpy(spot,v,sizeof spot);}
    }
    if(best<1e30f)memcpy(winner,spot,sizeof spot);
    else if(royale.mode)memcpy(winner,royale.arena,12);
    else if(r_size)memcpy(winner,r_nodes[0].p,12);
    /* r_floor includes five SM64 units of movement clearance. A
     * stationary demo has no physics step to settle onto the floor. */
    if(best<1e30f)winner[1]-=.5f;
    if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB PODIUM floor=%.2f anchor=%.2f,%.2f,%.2f score=%.1f\n",
        winner[1],winner[0],winner[1],winner[2],best);
}
static void r_results(unsigned tick){
    unsigned n=royale.winner,t=royale.time;
    unsigned reveal=royale.reward?1:55;
    if(royale.failed)return;
    if(royale.reward&&t==17)SDL_AtomicSet(&result_quiet,1);
    if(t==(royale.reward?17:reveal))r_fanfare(n);
    if(t<reveal){
        battle.freeze=1;battle.tick=tick;battle.platforms=0;
        memset(battle.pad,0,sizeof battle.pad);
        for(int step=0;step<2;step++){
            battle.cue=t==1&&!step?(r_time_up()?30:5):0;
            SmbInput empty={0};empty.magic=SMB_MAGIC;empty.sequence=++sequence;
            if(embedded_royale(&battle)||embedded_step(&empty,&snapshot)){royale.failed=1;return;}
        }
        return;
    }
    if(royale.boss_win){
        unsigned age=t-reveal;
        float u=r_ease(age/24.f);
        int bowser=royale.boss_win==4,pair=royale.boss_win==3;
        battle.hand_entry[0]=battle.hand_entry[1]=0;
        battle.tick=tick;battle.hand_final=1;battle.cue=age==0?12:0;
        battle.freeze=1;battle.platforms=0;
        if(bowser){
            struct Object* o=smb_bowser.object;
            if(o&&smb_bowser.generation==world_generation){
                o->oAction=5;o->oTimer=0;o->oSubAction=0;o->oIntangibleTimer=-1;
                o->oPosX=royale.arena[0]*10;o->oPosY=royale.arena[1]*10;o->oPosZ=royale.arena[2]*10;
                o->oVelX=o->oVelY=o->oVelZ=o->oForwardVel=0;
                o->oFaceAngleYaw=o->oMoveAngleYaw=-0x1000;
                o->oFaceAnglePitch=o->oFaceAngleRoll=0;
                o->header.gfx.node.flags&=~GRAPH_RENDER_INVISIBLE;
            }
        }else for(int i=0;i<2;i++){
            SmbArenaHand* h=&battle.hands[i];
            if(!(royale.boss_win&(1u<<i))){battle.hand_death[i]=0;continue;}
            float wave=sinf(age*.068f+2*i);
            h->pos[0]=royale.arena[0]+(pair?(i?20:-17):0)+wave*1.4f;
            h->pos[1]=royale.arena[1]+48+wave*2.2f;
            h->pos[2]=royale.arena[2];
            h->yaw=(i?-.62f:.62f)+wave*.12f;
            h->tilt=0;h->curl=.26f;h->hold=h->shot_count=0;
            battle.hand_clip[i]=16;battle.hand_phase[i]=2*age;battle.hand_mix[i]=1;
            battle.hand_roll[i]=battle.hand_flex[i]=0;
        }
        if(embedded_royale(&battle))royale.failed=1;
        royale.zoom=(bowser?101:pair?113:78)-u*10;
        royale.pitch=.14f;
        memcpy(royale.camera,royale.arena,12);
        royale.camera[0]-=royale.zoom*(pair?.27f:.235f);
        royale.camera[1]+=bowser?13:41;
        return;
    }
    if(n>=8)return;
    battle.tick=tick;
    /* The mixed track already includes every shared name. Keep the native
     * calls for single wins and as a fallback for other voice banks. */
    unsigned presented=r_shared_spoken?0:r_presented(n);
    battle.cue=t==reveal?11:0;
    unsigned at=reveal+(smb_seat_count(presented)>1?41:51);
    unsigned remaining=presented;
    while(remaining){
        unsigned i=r_next_announced(&remaining);
        if(t==at){
            battle.cue=20+i;
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB WIN call seat=%u mask=%x t=%u cue=%u\n",i,presented,t,battle.cue);
        }
        at+=33+(smb_seat_count(remaining)==1?8:0);
    }
    if(t==reveal||battle.cue)embedded_royale(&battle);
    if(embedded_celebrate&&(t==reveal||royale.showcase)){
        float* p=royale.p[n].xyz;
        if(t==reveal){
            if(getenv("SMB_SMOKE")&&getenv("SMB_R_RAIL_TEST")&&!royale.mode&&royale.map==1){
                p[0]=-150;p[1]=342;p[2]=120;
            }
            r_podium(p);
            if(embedded_presentation_heading)embedded_presentation_heading(.25f);
        }
        royale.showcase=embedded_celebrate(100+n,p)==0;
        if(!royale.showcase)return;
        float u=fminf(1,(t-reveal)/26.f);u=1-(1-u)*(1-u)*(1-u);
        for(int k=0;k<3;k++)royale.camera[k]=p[k];
        royale.pitch=.245f-.05f*u;royale.zoom=(royale.shared?66+18*smb_seat_count(royale.shared):royale.mode==R_DUOS?89:77)-13*u;
        royale.camera[1]+=1.25f;
        /* Center the winners in the clear area to the right of the score panel. */
        royale.camera[0]-=royale.zoom*.355f;
    }
}
static int royale_play(struct MarioState* m){
    if(!m||!m->marioObj||!gCurrentArea)return 0;
    const SmbStageStart* route=&stage_starts[r_adventure_route];
    unsigned dest=royale.state==R_RETURN?route->level:r_level();
    /* Go through a level boundary on rematch to restore platforms,
     * bosses, destructible geometry and collectibles before the countdown. */
    if(royale.state==R_TRAVEL&&royale.tick){
        /* Consume the rematch once. Repeated callbacks during a delayed warp
         * must not alternate between the detour and the selected level. */
        r_cleanup();royale.tick=0;
        if(gCurrLevelNum==(int)dest)
            royale_route_sent=dest==LEVEL_CASTLE_GROUNDS?LEVEL_CASTLE_COURTYARD:LEVEL_CASTLE_GROUNDS;
        if(royale_route_sent){
            int via=royale_route_sent;
            extern void initiate_warp(s16,s16,s16,s32);
            initiate_warp(via,1,via==LEVEL_CASTLE_GROUNDS?4:1,0);
            return 0;
        }
    }
    if(royale.state==R_TRAVEL&&royale_route_sent&&gCurrLevelNum==(int)dest&&royale_route_sent!=(int)dest)return 0;
    if(gCurrLevelNum!=(int)dest){
        if(royale_route_sent!=(int)dest){
            extern void initiate_warp(s16,s16,s16,s32);
            active=0;gCurrActNum=gDialogCourseActNum=1;
            if(royale.state==R_RETURN)initiate_warp(dest,route->area,route->node,0);
            else initiate_warp(dest,1,dest==LEVEL_CASTLE_GROUNDS?4:dest==LEVEL_CASTLE_COURTYARD?1:10,0);
            royale_route_sent=(int)dest;
        }
        return 0;
    }
    royale_route_sent=0;
    if(royale.state==R_RETURN){
        royale.state=R_OFF;active=0;respawn_pending=1;encounter_course=-1;manual_npcs=0;
        embedded_switch(royale.p[0].character,royale.p[0].costume);
        return 0;
    }
    if(royale.state==R_FIGHT||royale.state==R_BOSS)r_returns();
    publish_world();
    if(royale.state==R_TRAVEL||royale_scene!=world_generation){
        if(!r_begin(m)){r_end(99,1);royale_scene=world_generation;}
    }
    unsigned tick=++royale.tick;
    frames++;royale.time++;
    const Uint8* keys=SDL_GetKeyboardState(NULL);
#if SDL_VERSION_ATLEAST(2,0,14)
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_PADS"))r_pad_check(tick);
#endif
    royale_port(-1,0);
    if(tick%20==0)for(int i=0;i<SDL_NumJoysticks();i++)if(SDL_IsGameController(i)&&(royale.people&15)!=15){
        SDL_JoystickID id=SDL_JoystickGetDeviceInstanceID(i);
        if(royale_port(id,0)<0){
            SDL_GameController* pad=SDL_GameControllerOpen(i);
            if(pad&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START))royale_port(id,1);
            if(pad)SDL_GameControllerClose(pad);
        }
    }
    int menu=keys[SDL_SCANCODE_F2]||(r_button(0,SDL_CONTROLLER_BUTTON_BACK)&&r_button(0,SDL_CONTROLLER_BUTTON_START));
    if(royale.state==R_INTRO&&gPlayer1Controller)gPlayer1Controller->buttonPressed&=~START_BUTTON;
    if(menu&&tick>20)royale.menu=1;
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_BACK_TEST")&&tick==211)royale.menu=1;
    if(((getenv("SMB_SMOKE")&&getenv("SMB_R_PAUSE")&&royale.tick==263)||r_start_pressed())&&!menu&&(royale.state==R_FIGHT||royale.state==R_BOSS)&&gPlayer1Controller)
        gPlayer1Controller->buttonPressed|=START_BUTTON;
    if(royale.state==R_END) {
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_REMATCH")&&royale.time==(getenv("SMB_R_PODIUM")?150:22))royale.state=R_TRAVEL;
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_DUO_SWITCH")&&royale.mode==R_DUOS&&royale.time==158){
            royale.mode=R_ARENA;royale.state=R_TRAVEL;return 1;
        }
        r_results(tick);
        /* SM64 culls the entire native draw call using its proxy object.
         * On the podium the eliminated fighter can be behind the camera. */
        if(!royale.failed&&royale.time>=(royale.reward?1:55)){
            /* The proxy is also SM64's shadow caster. Never displace it
             * with the camera offset reserved for the results banner. */
            const float* anchor=royale.showcase&&royale.winner<8?royale.p[royale.winner].xyz:royale.camera;
            for(int k=0;k<3;k++)m->marioObj->header.gfx.pos[k]=10*anchor[k];
#ifdef SMB_COOP_CAMPAIGN
            if(royale.time==(royale.reward?1:55))m->marioObj->header.gfx.skipInterpolationTimestamp=gGlobalTimer;
#endif
        }
        /* Never turn the last held attack into a menu action. */
        static unsigned held;
        unsigned buttons=(!!keys[SDL_SCANCODE_RETURN])|(!!r_button(0,SDL_CONTROLLER_BUTTON_A)<<1)|
            (!!keys[SDL_SCANCODE_BACKSPACE]<<2)|(!!r_button(0,SDL_CONTROLLER_BUTTON_B)<<3);
        if(keys[SDL_SCANCODE_TAB])buttons|=16;
        if(keys[SDL_SCANCODE_LEFT]||keys[SDL_SCANCODE_UP])buttons|=32;
        if(keys[SDL_SCANCODE_RIGHT]||keys[SDL_SCANCODE_DOWN])buttons|=64;
        for(unsigned i=0;i<4;i++)if(royale.people&(1u<<i)){
            if(r_button(i,SDL_CONTROLLER_BUTTON_Y)||r_button(i,SDL_CONTROLLER_BUTTON_DPAD_LEFT)||
               r_button(i,SDL_CONTROLLER_BUTTON_DPAD_RIGHT)||r_button(i,SDL_CONTROLLER_BUTTON_B)||
               r_button(i,SDL_CONTROLLER_BUTTON_A))royale.prompt_port=i;
            if(r_button(i,SDL_CONTROLLER_BUTTON_Y))buttons|=16;
            int sx=rpad[i]?SDL_GameControllerGetAxis(rpad[i],SDL_CONTROLLER_AXIS_LEFTX):0;
            int sy=rpad[i]?SDL_GameControllerGetAxis(rpad[i],SDL_CONTROLLER_AXIS_LEFTY):0;
            int axis=abs(sx)>abs(sy)?sx:sy;
            if(axis<-17500||r_button(i,SDL_CONTROLLER_BUTTON_DPAD_UP)||r_button(i,SDL_CONTROLLER_BUTTON_DPAD_LEFT))buttons|=32;
            if(axis>17500||r_button(i,SDL_CONTROLLER_BUTTON_DPAD_DOWN))buttons|=64;
            if(r_button(i,SDL_CONTROLLER_BUTTON_DPAD_RIGHT))buttons|=64;
            if(royale.leaderboard&&r_button(i,SDL_CONTROLLER_BUTTON_B))buttons|=8;
        }
        if(keys[SDL_SCANCODE_RETURN]||keys[SDL_SCANCODE_BACKSPACE]||keys[SDL_SCANCODE_TAB]||
           keys[SDL_SCANCODE_LEFT]||keys[SDL_SCANCODE_RIGHT])royale.prompt_port=4;
        unsigned pressed=buttons&~held;held=buttons;
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_TABLE")&&royale.time==155){
            SDL_AtomicLock(&result_lock);
            unsigned samples=result_at;
            SDL_AtomicUnlock(&result_lock);
            fprintf(stderr,"SMB RESULTS played=%u\n",samples);
            pressed|=16;
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_TABLE")&&royale.time==166)pressed|=16;
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_TABLE")&&getenv("SMB_R_BACK_RECORDS")){
            if(royale.time==175||royale.time==180)pressed|=8;
            if(royale.time==176||royale.time==181)
                fprintf(stderr,"SMB RECORD BACK time=%u screen=%u\n",royale.time,royale.leaderboard);
        }
        if(royale.time>(royale.failed?25:royale.reward?90:145)){
            if(!royale.exit_action&&(pressed&(royale.failed?15:royale.leaderboard?124:31))){
                SDL_AtomicLock(&result_lock);select_at=0;SDL_AtomicUnlock(&result_lock);
            }
            if(royale.exit_action){
                if(tick-royale.exit_tick>=(royale.exit_action==1?11:47)){
                    if(royale.exit_action==1)royale.state=R_TRAVEL;else royale.menu=1;
                    royale.exit_action=0;
                }
            }else if(!royale.failed&&(pressed&16))royale.leaderboard=(royale.leaderboard+1)%3;
            else if(royale.leaderboard&&(pressed&96)){
                unsigned rows[8],n=0,at=0;
                for(unsigned rank=1;rank<=9;rank++)for(unsigned k=0;k<8;k++)
                    if((r_roster()&(1u<<k))&&(royale.p[k].place?royale.p[k].place:9)==rank){
                        if(k==royale.record_seat)at=n;
                        rows[n++]=k;
                    }
                if(n)royale.record_seat=rows[(at+((pressed&64)?1:n-1))%n];
            }
            else if(royale.leaderboard){if(pressed&12)royale.leaderboard--;}
            else if(pressed&15){royale.exit_action=(pressed&3)?1:2;royale.exit_tick=tick;}
        }
        goto finish;
    }
    active=1;
    if(royale.state==R_INTRO&&tick==R_GO_TICK){
        royale.state=R_FIGHT;royale.time=0;
        r_schedule_drop();
    }
    r_duo_music(tick);
    if(tick==330&&getenv("SMB_SMOKE")&&getenv("SMB_R_LAST5")&&r_limit_ticks())
        tick=royale.tick=R_GO_TICK+r_limit_ticks()-150;
    r_ring();
    if(royale.state==R_FIGHT||royale.state==R_BOSS)
        for(int i=0;i<4;i++)if(royale.people&(1u<<i))r_orbit_input(i);
    battle.tick=tick;battle.freeze=royale.state==R_INTRO;battle.finale=royale.state==R_BOSS||(royale.hand_tick&&(royale.reward||r_contenders()==1));
    battle.human=royale.people;battle.alive=royale.alive;
    battle.platforms=royale.platforms;
    memset(battle.pad,0,sizeof battle.pad);
    if(!battle.freeze){
        for(unsigned i=0;i<8;i++)if(royale.alive&(1u<<i)){
            if(i<4&&(royale.people&(1u<<i))){
                r_input(i,&battle.pad[i]);
                r_attack_direction(i,&battle.pad[i]);
                r_orient_pad(i,&battle.pad[i]);
                if(!i&&tick<253&&getenv("SMB_SMOKE")&&getenv("SMB_R_DOOR")){
                    battle.pad[i].stick_x=r_door_test[0];battle.pad[i].stick_y=r_door_test[1];
                }
            }
            else if(battle.finale&&royale.hand_tick)r_hand_pad(i,&battle.pad[i]);
            else if(battle.finale)r_boss_pad(i,&battle.pad[i]);
            else r_cpu_plan(i,&battle.pad[i]);
            if(!(royale.people&(1u<<i)))r_cpu_safety(i,&battle.pad[i]);
            if(getenv("SMB_SMOKE")&&getenv("SMB_R_TRACE")&&tick%3==0){
                float* p=royale.p[i].xyz;
                fprintf(stderr,"SMB PATH %u %u %u %.2f %.2f %u %.2f %.2f %u\n",tick,i,royale.p[i].character,p[0],p[2],battle.pad[i].flags,battle.pad[i].x,battle.pad[i].z,r_paths[i].reversals);
            }
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_CARRY")&&tick>=200&&tick<300){
            battle.human|=1;
            memset(&battle.pad[0],0,sizeof battle.pad[0]);
            if(tick==206){
                battle.drop=atoi(getenv("SMB_R_CARRY"))==5?5:2;
                memcpy(battle.drop_pos,royale.p[0].xyz,12);
            }
            if(tick>=211&&tick<231)battle.pad[0].stick_x=1;
            if(tick>=231&&tick<251)battle.pad[0].stick_y=1;
            if(tick>=251&&tick<271)battle.pad[0].stick_x=battle.pad[0].stick_y=-.7071f;
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_CRATES")&&(tick==206||tick==251)){
            battle.drop=tick==206?2:5;memcpy(battle.drop_pos,royale.p[0].xyz,12);
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_STOMP")&&royale.mode==R_COURSE){
            /* Exercise actual fighter velocity and the SM64 attack table.
             * Stage one live Goomba in each path, without injecting damage. */
            static struct Object* probe;
            static unsigned tested;
            if(tick==R_GO_TICK){tested=0;probe=NULL;}
            if(tick==R_GO_TICK+5||tick==R_GO_TICK+83)battle.pad[0].buttons|=0x400;
            if(tick>=R_GO_TICK+47&&tick<R_GO_TICK+72)battle.pad[0].stick_x=1;
            SmbFighterState s;
            if(!embedded_actor_state(0,0,&s)){
                float vx=s.velocity[0],vz=s.velocity[2],v=hypotf(vx,vz);
                int dash=s.grounded&&v>=1.5f,fall=!s.grounded&&s.velocity[1]<-.3f;
                if((dash&&!(tested&2))||(fall&&!(tested&1))){
                    probe=spawn_object_abs_with_rot(gMarioObject,0,MODEL_GOOMBA,bhvGoomba,
                        s.position[0]*10+(dash?55*vx/v:0),s.position[1]*10-(fall?86:0),
                        s.position[2]*10+(dash?55*vz/v:0),0,0,0);
                    if(probe){
                        probe->parentObj=probe;probe->oIntangibleTimer=0;
                        probe->oInteractType=INTERACT_BOUNCE_TOP;probe->hitboxRadius=72;probe->hitboxHeight=86;
                        tested|=dash?2:1;
                        fprintf(stderr,"SMB GOOMBA probe=%d v=%.2f vy=%.2f tick=%u\n",dash,v,s.velocity[1],tick);
                    }
                }
            }
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_CATCH")&&royale.mode==R_COURSE){
            static struct Object *probe;
            SmbFighterState s;
            if(!embedded_actor_state(0,0,&s)){
                int boxes=atoi(getenv("SMB_R_CATCH"));
                if(tick==202)battle.pad[0].stick_x=.8f;
                if(tick==(boxes?231:236)){
                    float x=s.position[0]*10,z=s.position[2]*10,y=s.position[1]*10;
                    if(boxes){
                        probe=spawn_object_abs_with_rot(gMarioObject,0,MODEL_EXCLAMATION_BOX,bhvExclamationBox,x,y+245,z,0,0,0);
                        if(probe){probe->oBehParams2ndByte=boxes-1;probe->oBehParams=(1u<<24)|((boxes-1)<<16);}
                    }else{
                        probe=spawn_object_abs_with_rot(gMarioObject,0,MODEL_CHUCKYA,bhvChuckya,
                            x+s.facing[0]*173,y,z+s.facing[2]*173,0,0,0);
                    }
                }
                if(tick==236||tick==237)battle.pad[0].buttons=boxes?0x400:0x10;
                if(!boxes&&tick==257)battle.pad[0].buttons=0x100;
                if(probe&&tick>=232&&tick<283&&(tick%5==0||snapshot.grab_active))
                    fprintf(stderr,"SMB WORLD PROBE t=%u held=%d action=%d grab=%d dy=%.1f motion=%u vy=%.1f\n",
                        tick,probe->oHeldState,probe->oAction,snapshot.grab_active,probe->oPosY-s.position[1]*10,s.motion,s.velocity[1]);
            }
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_TAIL")&&royale.state==R_BOSS){
            struct Object *boss=smb_bowser.object;
            SmbFighterState s;
            if(boss&&smb_bowser.generation==world_generation&&!embedded_actor_state(0,0,&s)){
                unsigned age=royale.time;
                if(age>=42&&age<=50&&!r_grip[0].obj){
                    float x=s.position[0]*10,z=s.position[2]*10,y=s.position[1]*10;
                    boss->oAction=0;boss->oOpacity=255;boss->oHeldState=HELD_FREE;
                    boss->oPosX=x+s.facing[0]*374;boss->oPosZ=z+s.facing[2]*374;boss->oPosY=y;
                    boss->oMoveAngleYaw=boss->oFaceAngleYaw=atan2s(s.facing[2],s.facing[0]);
                    if(age==42||age==43)battle.pad[0].buttons=0x10;
                    if(age<48)fprintf(stderr,"SMB TAIL PROBE t=%u motion=%u pos=%.1f vulnerable=%d state=%d grab=%u subtype=%x\n",
                        age,s.motion,y,smb_bowser_vulnerable(boss),boss->oAction,snapshot.grab_active,boss->oInteractionSubtype);
                }
                if(age==60)battle.pad[0].buttons=0x100;
            }
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_TORNADO")&&tick>=213&&tick<272)
            battle.pad[0]=(SmbInput){.buttons=0x200};
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_THROW_TEST")&&royale.state==R_BOSS&&royale.time==42){
            struct Object* b=smb_bowser.object;SmbFighterState s;
            if(b&&(royale.alive&2)&&!embedded_actor_state(1,0,&s)){
                b->oHeldState=HELD_HELD;b->oIntangibleTimer=-1;
                r_grip[1]=(SmbWorldGrip){.obj=b,.behavior=b->behavior,.generation=world_generation,
                    .start=tick,.tail=1,.percent=s.percent,.yaw=(float)atan2(s.facing[0],s.facing[2])};
            }
        }
        r_grips_tick();
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_THROW_TEST")&&royale.state==R_BOSS&&smb_bowser.object){
            struct Object* b=smb_bowser.object;
            if(b->oAction==1&&b->oTimer%4==0)fprintf(stderr,"SMB FLIGHT t=%u p=%.1f,%.1f,%.1f v=%.1f drag=%.1f gravity=%.1f\n",b->oTimer,b->oPosX,b->oPosY,b->oPosZ,b->oForwardVel,b->oDragStrength,b->oGravity);
        }
        memset(r_contacts,0,sizeof r_contacts);
        smb_host_npc_environment(m);
        r_hands();
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_CARD")){
            battle.human=255;
            for(unsigned i=0;i<8;i++)if(!r_grip[i].obj)memset(&battle.pad[i],0,sizeof battle.pad[i]);
            if(getenv("SMB_R_ACTION_CARD")&&tick>282){
                for(unsigned n=0;n<8;n++){
                    if(tick==320+7*n)battle.pad[n].buttons=0x400;
                    if(tick==329+7*n)battle.pad[n].buttons=0x100;
                }
            }
            if(royale.hand_tick&&!getenv("SMB_R_ACTION_CARD")){
                for(int j=0;j<royale.map;j++){
                    SmbArenaHand* hand=&battle.hands[j];
                    hand->pos[0]=royale.arena[0]+(royale.map==1?18:j?-35:35);
                    hand->pos[1]=royale.arena[1]+(j?43:37);
                    hand->pos[2]=royale.arena[2]-(j?19:10);
                    hand->yaw=j?.72f:-.72f;
                    battle.hand_entry[j]=0;battle.hand_clip[j]=tick<330?16:18;battle.hand_phase[j]=tick*2+31*j;battle.hand_mix[j]=1;
                }
            }
            if(royale.state==R_BOSS&&smb_bowser.object&&!getenv("SMB_R_THROW_TEST")){
                struct Object* o=smb_bowser.object;
                o->oPosX=royale.arena[0]*10;o->oPosZ=royale.arena[2]*10-159;
                o->oFaceAngleYaw=o->oMoveAngleYaw=-0xe00;
                o->oForwardVel=0;
            }
        }
        // Reproduce stage teardown with an attached blaster and live projectile.
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_EXIT_GUN")&&tick>=R_GO_TICK){
            battle.human|=2;
            battle.pad[1]=(SmbInput){0};
            if(tick>=205)battle.pad[1].buttons=0x200;
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_SPINDASH")&&tick>=318&&tick<372){
            battle.pad[0].stick_y=-1;
            battle.pad[0].buttons=64|((tick%7==3)?0x200:0);
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_BAT")){
            if(tick>=215&&tick<219&&(royale.people&(1u<<(tick-215)))){
                battle.drop=12;memcpy(battle.drop_pos,royale.p[tick-215].xyz,12);
            }
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_STAR_CHECK")&&!royale.mode&&tick==210){
        spawn_object(gMarioObject,MODEL_STAR,bhvStar);
        spawn_object(gMarioObject,MODEL_STAR,bhvStarSpawnCoordinates);
        spawn_object(gMarioObject,MODEL_STAR,bhvSpawnedStar);
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_COLLECT")&&tick==285&&!royale.mode){
        for(int i=0;i<8;i++){
            float* p=royale.p[i].xyz;
            int type=i%3;
            if(!type)royale.p[i].coins=49;
            if(type==1)royale.p[i].reds=7;
            spawn_object_abs_with_rot(gMarioObject,0,type==2?MODEL_1UP:type?MODEL_RED_COIN:MODEL_YELLOW_COIN,
                type==2?bhv1Up:type?bhvRedCoin:bhvYellowCoin,p[0]*10,p[1]*10+25,p[2]*10,0,0,0);
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_TURBO")&&tick==214&&!royale.mode){
        for(int i=0;i<8;i++){
            if(i%3==0){royale.p[i].coins=49;r_earn(i,1,0,0);}
            else if(i%3==1){royale.p[i].reds=7;r_earn(i,2,1,0);}
            else {
                float* p=royale.p[i].xyz;
                spawn_object_abs_with_rot(gMarioObject,0,MODEL_1UP,bhv1Up,p[0]*10,p[1]*10+35,p[2]*10,0,0,0);
            }
        }
    }
    battle.turbo=0;
    if(!royale.mode)for(int i=0;i<8;i++)
        if((royale.alive&(1u<<i))&&royale.p[i].turbo_until>tick)battle.turbo|=1u<<i;
    r_course_environment();
    for(int step=0;step<2;step++){
        battle.cue=step?0:tick==R_GO_TICK?4:tick==96?3:
            tick==36?10:0;
        if(!step&&r_counting()&&!r_time_up()){
            unsigned left=r_limit_ticks()-r_elapsed_ticks();
            if(!(left%30))battle.cue=30+left/30;
        }
        if(!step&&tick==232&&getenv("SMB_SMOKE")&&getenv("SMB_R_WARP")){
            battle.drop=30;memcpy(battle.drop_pos,royale.p[0].xyz,12);
        }
        const char* held_test=getenv("SMB_SMOKE")?getenv("SMB_R_HELD_TEST"):NULL;
        if(held_test){
            if(!step&&tick==214){
                battle.drop=atoi(held_test)+1;
                memcpy(battle.drop_pos,royale.p[0].xyz,12);
            }
            if(tick==222){
                battle.pad[0].stick_x=0;
                battle.pad[0].stick_y=1;
                battle.pad[0].buttons=0x200;
            }
            if((atoi(held_test)==0||atoi(held_test)==34||getenv("SMB_R_THROW_UP"))&&tick>=280&&tick<283){
                battle.pad[0]=(SmbInput){.stick_y=1,.buttons=0x100};
            }
            if(atoi(held_test)==21&&tick>=280&&tick<308){
                battle.pad[0].stick_x=battle.pad[0].stick_y=0;
                battle.pad[0].buttons=0x100;
            }
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_GRAB_CHECK")){
            if(tick==208)battle.pad[0].buttons=0x10;
            if(tick>=218&&tick<252&&tick%4==1)battle.pad[0].buttons=0x100;
            SmbFighterState a={0},b={0};
            if(!embedded_actor_state(0,0,&a)&&!embedded_actor_state(2,0,&b)&&tick>=206&&tick<=255){
                fprintf(stderr,"GRABCHECK t=%u m=%d/%d pos=%.1f,%.1f/%.1f,%.1f\n",tick,a.motion,b.motion,a.position[0],a.position[2],b.position[0],b.position[2]);
                if(a.motion==217){
                    SmbHit h={0};h.damage=2;h.kb_angle=55;h.base=12;h.growth=18;h.radius=10;h.source=0x76000002;
                    memcpy(h.start,b.position,12);memcpy(h.end,h.start,12);
                    embedded_actor_world_hit(getenv("SMB_R_OWNER")?0:2,0,&h,1);
                }
            }
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_FIRE_CHECK")&&(getenv("SMB_R_SONIC_TRACE")?(royale.mode==R_ARENA?(tick>=595&&tick<598):(tick>=350&&tick<353)):(tick>=237&&tick<240)))
            battle.pad[0]=(SmbInput){.buttons=0x200};
        if(!step&&getenv("SMB_SMOKE")&&getenv("SMB_R_ITEM_TEST")&&(tick==214||tick==215)){
            battle.drop=tick==214?12:27; /* Home-Run Bat and Super Mushroom */
            memcpy(battle.drop_pos,royale.p[0].xyz,12);
            battle.drop_pos[0]+=tick==214?15:-15;
        }
        if(!step&&getenv("SMB_SMOKE")&&getenv("SMB_R_POWER_TEST")&&
           ((tick>=216&&tick<224)||(tick>=288&&tick<296))){
            battle.drop=33+((tick&1)^(tick>=288));
            memcpy(battle.drop_pos,royale.p[tick%8].xyz,12);
        }
        /* embedded_switch applies P1 on the first native step. Sample only
         * after the new fighter and costume have replaced the outgoing slot. */
        if(tick==2&&!step){
            memset(royale.stock_art,0,sizeof royale.stock_art);
            battle.stock_art=royale.stock_art;
            royale.stock_dirty=1;
        }
#ifdef SMB_COOP_CAMPAIGN
        if(!step){extern void smb_present_if_due(void);smb_present_if_due();}
#endif
        if(embedded_royale(&battle)){r_end(99,1);break;}
        SmbInput cmd=battle.pad[0];cmd.magic=SMB_MAGIC;cmd.sequence=++sequence;
        if(tick==1&&!step){
            cmd.flags=5;cmd.x=royale.start[0][0];cmd.y=royale.start[0][1];cmd.z=royale.start[0][2];
        }
        smb_boss_homing();
        if(embedded_step(&cmd,&snapshot)){r_end(99,1);break;}
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_SONIC_TRACE")&&((tick>=347&&tick<=410)||(tick>=595&&tick<645))){
            SmbFighterState q={0};if(!embedded_actor_state(0,0,&q))
                fprintf(stderr,"SONIC state=%u kind=%u frame=%.1f vel=%.2f,%.2f,%.2f\n",q.motion,q.kind,q.frame,q.velocity[0],q.velocity[1],q.velocity[2]);
        }
#ifdef SMB_COOP_CAMPAIGN
        /* The first native tick is a safe point to present the completed
         * back buffer. All GL drawing for it finished on the preceding turn. */
        if(!step){extern void smb_present_if_due(void);smb_present_if_due();}
        else {extern void smb_finish_present(void);smb_finish_present();}
#endif
        if(!battle.freeze){
            if(getenv("SMB_SMOKE")&&getenv("SMB_R_WEAPON"))r_test_weapon();
            unsigned prior=snapshot.hit_count;
            smb_star_contacts();smb_host_apply_hits();r_hand_hits();
            snapshot.hit_count=prior;
        }
    }
    if(royale.state==R_END)goto finish;
    if(royale.state==R_FIGHT)smb_royale_contacts();
    for(unsigned i=0;i<8;i++)if(royale.alive&(1u<<i)){
        RoyaleFighter* p=&royale.p[i];
        SmbNpc n={0};if(embedded_npc(i,NULL,&n)){r_end(99,1);goto finish;}
        if(n.grounded)p->launched_until=0;
        else if(n.damage_flight&&n.knockback>.05f){
            if(p->launched_until<tick)memcpy(p->launch,p->xyz,12);
            p->launched_until=tick+24;
        }
        memcpy(p->xyz,n.position,12);
    }
    if(getenv("SMB_SMOKE")&&(tick==180||tick%300==0)){
        for(int i=0;i<R_COUNT;i++)if(royale.alive&(1u<<i))
            fprintf(stderr,"SMB ROYALE track tick=%u slot=%d xyz=%.1f,%.1f,%.1f travel=%.1f\n",
                tick,i,royale.p[i].xyz[0],royale.p[i].xyz[1],royale.p[i].xyz[2],r_dist(royale.start[i],royale.p[i].xyz));
    }
    if((royale.state==R_FIGHT||royale.state==R_BOSS)&&royale.platforms){
        for(unsigned i=0;i<R_COUNT;i++){
            const float *p=royale.p[i].xyz,*pad=royale.start[i];
            if(fabsf(p[0]-pad[0])>R_PAD_HALF||fabsf(p[2]-pad[2])>R_PAD_HALF||
               fabsf(p[1]-pad[1])>4||tick>=royale.p[i].pad_until)
                royale.platforms&=~(1u<<i);
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_PADS")&&(tick==185||tick==197||tick==205||tick==234)){
        for(int i=0;i<4;i++)fprintf(stderr,"SMB ROYALE PAD tick=%u seat=%d x=%.1f y=%.1f b=%x pos=%.2f,%.2f,%.2f\n",
            tick,i,battle.pad[i].stick_x,battle.pad[i].stick_y,battle.pad[i].buttons,royale.p[i].xyz[0],royale.p[i].xyz[1],royale.p[i].xyz[2]);
    }
    /* Reproducible offline checks still pass through ordinary elimination,
     * survivor selection, boss AI and the results controller. */
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_BLAST")&&tick==222){
        /* Check the same rule for P1 and rivals. Keep a high self-powered
         * recovery and a below-limit launch alive. Exercise real stock loss. */
        RoyaleFighter probe=royale.p[0];
        memcpy(probe.xyz,royale.arena,12);probe.xyz[1]=r_ceiling+5;probe.launched_until=0;
        int safe=!r_blast_out(&probe);probe.launched_until=tick+10;
        int top=r_blast_out(&probe);
        if(royale.mode){
            float rim=gCurrLevelNum==LEVEL_BOWSER_1?307.2f:gCurrLevelNum==LEVEL_BOWSER_2?331.f:330.f;
            for(int slot=0;slot<R_COUNT;slot++){
                float a=slot*.78539816f;
                probe=royale.p[slot];
                memcpy(probe.xyz,royale.arena,12);
                probe.xyz[0]+=(rim+39)*cosf(a);
                probe.xyz[2]+=(rim+39)*sinf(a);
                safe&=!r_blast_out(&probe);
                probe.xyz[0]+=10*cosf(a);
                probe.xyz[2]+=10*sinf(a);
                safe&=r_blast_out(&probe);
            }
            fprintf(stderr,"SMB ARENA side check seats=%d safe=%d limit=%.1f\n",R_COUNT,safe,r_side_limit());
        }
        if(!safe||!top)fprintf(stderr,"SMB HOST FAIL blast safe=%d top=%d\n",safe,top);
        for(int i=0;i<8;i+=7){
            RoyaleFighter* f=&royale.p[i];f->launched_until=tick+10;
            memcpy(f->launch,f->xyz,12);
            memcpy(f->xyz,royale.arena,12);
            if(i)f->xyz[1]=r_ceiling+5;
            else f->xyz[0]=royale.mode?royale.arena[0]+r_side_limit()+5:820;
        }
    }
    /* Keep one fighter per team first. Four survivors on four different
     * teams must not wake Bowser. The final solo seat counts normally. */
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_TEAM_TEST")&&royale.mode==R_DUOS){
        unsigned ko=tick==234?0x55u:tick==248?2u:tick==262?8u:0;
        for(unsigned i=0;i<8;i++)if((ko&royale.alive)&(1u<<i)){
            if(r_partner(i)<0)continue;
            royale.p[i].stocks=1;royale.p[i].hp=0;
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_PLACES")&&tick>=243&&tick<=303&&(tick-243)%10==0){
        unsigned seat=(tick-243)/10;
        if(royale.alive&(1u<<seat)){royale.p[seat].stocks=1;royale.p[seat].hp=0;}
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_SHARED_TEST")&&royale.reward>=79&&royale.shared){
        r_remove_reward();r_end(0,0);return 1;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_SUB_TEST")&&tick==231&&royale.mode==R_COURSE){
        for(int j=0;j<OBJECT_POOL_CAPACITY;j++){
            struct Object* target=&gObjectPool[j];
            if(!(target->activeFlags&ACTIVE_FLAG_ACTIVE)||r_boss_type(target)!=1)continue;
            float* p=royale.p[2].xyz;
            target->oPosX=target->oHomeX=p[0]*10+125;target->oPosY=target->oHomeY=p[1]*10;
            target->oPosZ=target->oHomeZ=p[2]*10;target->oTimer=2;
            r_course_wake(target);break;
        }
    }
    if(tick>=400&&tick<=433&&tick%10==0&&getenv("SMB_SMOKE")&&getenv("SMB_R_SUB_TEST")){
        /* Exercise capsule damage and reward accounting if the AI disengaged. */
        for(int j=0;j<8;j++)if(r_boss_live(&r_course_boss[j])&&r_course_boss[j].kind==1){
            struct Object* target=r_course_boss[j].actor;
            SmbHit save=snapshot.hit[0];unsigned count=snapshot.hit_count;
            SmbHit hit={.owner=2,.damage=22,.radius=10};
            r_boss_point(target,hit.end);hit.end[1]+=10;memcpy(hit.start,hit.end,12);
            snapshot.hit[0]=hit;snapshot.hit_count=1;
            fprintf(stderr,"SMB COURSE BOSS probe hp=%.1f\n",r_course_boss[j].hp);
            r_course_strike(target);
            snapshot.hit[0]=save;snapshot.hit_count=count;break;
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_CALL_TEST")&&tick==250){
        if(royale.mode!=R_DUOS)royale.shared=r_roster()&7;
        r_end(getenv("SMB_R_SECOND_WIN")&&(r_roster()&2)?1:0,0);return 1;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_FINISH")&&tick==272){
        int last=7;while(last&&!(r_roster()&(1u<<last)))last--;
        if(getenv("SMB_R_P1_WIN"))last=0;
        for(int i=0;i<8;i++)if((royale.alive&(1u<<i))&&r_team(i)!=r_team(last)){
            royale.p[i].stocks=1;royale.p[i].hp=0;
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_STOCKS")&&royale.mode==R_DUOS&&royale.state==R_BOSS&&royale.time==60)
        royale.p[7].hp=0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_STOCKS")&&!getenv("SMB_R_DROWN")&&tick==240&&royale.mode==R_COURSE)
        royale.p[0].hp=royale.p[7].hp=0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_STOCKS")&&royale.mode==R_ARENA&&tick==330)
        royale.p[0].hp=0;
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_HANDS")&&tick==272){
        unsigned keep=r_boss_threshold();
        for(int i=0;i<8;i++)if(royale.alive&(1u<<i)){
            if(keep){keep--;continue;}
            royale.p[i].stocks=1;royale.p[i].hp=0;
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_WATCH")&&tick==272&&royale.mode!=R_DUOS)
        for(int i=0;i<4;i++){royale.p[i].stocks=1;royale.p[i].hp=0;}
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_LONE")&&tick==302){
        int dead=atoi(getenv("SMB_R_LONE"))==2;
        battle.hands[dead].hp=0;r_hand_down(dead);
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_LOSS")&&tick==(getenv("SMB_R_LONE")?412:360))
        for(int i=0;i<8;i++)if(royale.alive&(1u<<i)){royale.p[i].stocks=1;royale.p[i].hp=0;}
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_FALLOUT")&&royale.hand_tick){
        for(int i=0;i<royale.map;i++)if(tick==310+i*45){
            battle.hands[i].hp=0;r_hand_down(i);
        }
    }
    for(int i=0;i<2;i++)royale.hand_hp[i]=battle.hands[i].hp;
    if(!battle.freeze)r_damage();
    else for(int i=0;i<8;i++)if(royale.alive&(1u<<i))embedded_actor_damage(i,0);
    r_focus();
    if(royale.alive) {
        unsigned target=0;while(!(royale.alive&(1u<<target)))target++;
        for(int k=0;k<3;k++)m->pos[k]=royale.p[target].xyz[k]*10;
        m->floorHeight=find_floor(m->pos[0],m->pos[1]+80,m->pos[2],&m->floor);
        memcpy(m->marioObj->header.gfx.pos,m->pos,12);
        m->marioObj->platform=gMarioPlatform=NULL;
        m->health=0x880;m->action=snapshot.grounded?ACT_IDLE:ACT_FREEFALL;
        m->forwardVel=0;memset(m->vel,0,sizeof m->vel);m->invincTimer=10;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_BLAST")&&tick==233){
        /* The proxy has no floor on the next host frame. */
        m->pos[0]=m->marioObj->header.gfx.pos[0]=9000;
        m->floor=NULL;
    }
    if(getenv("SMB_SMOKE")&&(tick%60==0||tick==2)){
        fprintf(stderr,"SMB ROYALE tick=%u state=%u alive=%02x pads=%02x radius=%.1f hp=",tick,royale.state,royale.alive,royale.platforms,royale.radius);
        for(int i=0;i<8;i++)fprintf(stderr,"%d ",(int)royale.p[i].hp);
        fprintf(stderr,"pos=%.2f,%.2f,%.2f\n",snapshot.x,snapshot.y,snapshot.z);
    }
finish:
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_TOUR")&&tick==(getenv("SMB_R_LONG")?221:42)&&royale.map<(royale.mode?2:15)){
        royale.map++;royale.state=R_TRAVEL;
    }
    if(getenv("SMB_SMOKE")&&frames>=(unsigned)atoi(getenv("SMB_SMOKE_FRAMES")?:"240")){
        fprintf(stderr,"SMB HOST SMOKE COMPLETE frames=%u\nSMB HOST EMBED COMPLETE pid=%d host_frames=%u native_ticks=%u\n",frames,getpid(),frames,snapshot.reserved);
#ifdef _WIN32
        smb_host_shutdown();
#endif
        exit(0);
    }
    return 1;
}

/* Build a top-down elevation atlas from the live SM64 collision mesh. Coordinates
 * stay in world units until projection. Dynamic surfaces are rebuilt separately. */
#define RT_N R_TERRAIN_SIZE
typedef struct { float y; unsigned char type; } RTCell;
static RTCell rt_land[RT_N*RT_N],rt_view[RT_N*RT_N];
static const struct Surface* rt_seen[8192];
static unsigned rt_generation,rt_tick,rt_mode,rt_map;
static int rt_valid;
static RoyaleTerrain rt;
static int rt_kind(int type){
    switch(type){
        case SURFACE_DEATH_PLANE:case SURFACE_VERTICAL_WIND:case SURFACE_WARP:return 0;
        case SURFACE_BURNING:case SURFACE_INSTANT_QUICKSAND:
        case SURFACE_INSTANT_MOVING_QUICKSAND:case SURFACE_DEEP_QUICKSAND:return 2;
        case SURFACE_ICE:return 3;
        default:return 1;
    }
}
static void rt_scan(int moving,RTCell* grid){
    memset(rt_seen,0,sizeof rt_seen);
    int cells=sizeof(gStaticSurfacePartition)/sizeof(gStaticSurfacePartition[0]);
    float scale=(RT_N*.5f)/(rt.extent*10);
    for(int j=0;j<cells;j++)for(int i=0;i<cells;i++){
        struct SurfaceNode* head=moving?gDynamicSurfacePartition[j][i]:gStaticSurfacePartition[j][i];
        for(struct SurfaceNode* node=head[SPATIAL_PARTITION_FLOORS].next;node;node=node->next){
            const struct Surface* f=node->surface;
            if(!f||f->normal.y<.04f)continue;
            unsigned key=((uintptr_t)f>>3)&8191;
            if(rt_seen[key]==f)continue;
            rt_seen[key]=f;
            int kind=rt_kind(f->type);
            if(!kind)continue;
            if(royale.mode&&f->upperY<rt.anchor[1]*10-550)continue;
            if(!grid){
                // Fit every playable triangle, even beyond the initial storm.
                // Never zoom out to include a lava lake or a death plane.
                if(kind!=2&&f->normal.y>.32f)for(int k=0;k<3;k++){
                    const s16* v=k==0?f->vertex1:k==1?f->vertex2:f->vertex3;
                    rt.extent=fmaxf(rt.extent,5+hypotf(v[0]*.1f-rt.anchor[0],v[2]*.1f-rt.anchor[2]));
                }
                continue;
            }
            float x[3],z[3];
            for(int k=0;k<3;k++){
                const s16* v=k==0?f->vertex1:k==1?f->vertex2:f->vertex3;
                x[k]=(v[0]-rt.anchor[0]*10)*scale+RT_N*.5f-.5f;
                z[k]=(v[2]-rt.anchor[2]*10)*scale+RT_N*.5f-.5f;
            }
            int l=fmaxf(0,ceilf(fminf(x[0],fminf(x[1],x[2]))));
            int r=fminf(RT_N-1,floorf(fmaxf(x[0],fmaxf(x[1],x[2]))));
            int a=fmaxf(0,ceilf(fminf(z[0],fminf(z[1],z[2]))));
            int b=fminf(RT_N-1,floorf(fmaxf(z[0],fmaxf(z[1],z[2]))));
            float dx=x[1]-x[0],dz=z[1]-z[0],ex=x[2]-x[0],ez=z[2]-z[0],det=dx*ez-dz*ex;
            if(fabsf(det)<1e-6f)continue;
            for(int v=a;v<=b;v++)for(int u=l;u<=r;u++){
                float m=((u-x[0])*ez-(v-z[0])*ex)/det,n=((v-z[0])*dx-(u-x[0])*dz)/det;
                if(m<-.0001f||n<-.0001f||m+n>1.0001f)continue;
                float y=f->vertex1[1]+m*(f->vertex2[1]-f->vertex1[1])+n*(f->vertex3[1]-f->vertex1[1]);
                RTCell* c=&grid[v*RT_N+u];
                if(!c->type||y>c->y)*c=(RTCell){y,kind};
            }
        }
    }
}
static void rt_mark(float x,float z,int id){
    if(rt.count>=128||hypotf(x-rt.anchor[0],z-rt.anchor[2])>rt.extent)return;
    int k=rt.count++;
    rt.pin[k][0]=x;rt.pin[k][1]=z;rt.pin[k][2]=id;
}
const RoyaleTerrain* smb_royale_terrain(void){
    int fresh=!rt_valid||rt_generation!=world_generation||rt_mode!=royale.mode||rt_map!=royale.map||rt_tick>royale.tick;
    if(fresh){
        rt_generation=world_generation;rt_mode=royale.mode;rt_map=royale.map;
        memcpy(rt.anchor,royale.mode?royale.arena:royale.center,12);
        rt.extent=royale.mode?220:fmaxf(135,royale.opening);
        rt_scan(0,NULL);rt_scan(1,NULL);
        rt_valid=1;
        memset(rt_land,0,sizeof rt_land);rt_scan(0,rt_land);
    }
    if(!fresh&&royale.tick-rt_tick<(royale.mode?3:8))return &rt;
    rt_tick=royale.tick;rt.version++;
    memcpy(rt_view,rt_land,sizeof rt_land);rt_scan(1,rt_view);
    float unit=20*rt.extent/RT_N;
    if(gEnvironmentRegions){
        const s16* p=gEnvironmentRegions+1;
        for(int j=0;j<gEnvironmentRegions[0];j++,p+=6)if(p[0]<50){
            int x0=fmaxf(0,ceilf((p[1]-10*rt.anchor[0])/unit+RT_N*.5f-.5f));
            int z0=fmaxf(0,ceilf((p[2]-10*rt.anchor[2])/unit+RT_N*.5f-.5f));
            int x1=fminf(RT_N,(p[3]-10*rt.anchor[0])/unit+RT_N*.5f+.5f);
            int z1=fminf(RT_N,(p[4]-10*rt.anchor[2])/unit+RT_N*.5f+.5f);
            for(int v=z0;v<z1;v++)for(int u=x0;u<x1;u++){
                RTCell* c=&rt_view[v*RT_N+u];
                if(!c->type||c->y<p[5]){if(!c->type)c->y=p[5];c->type=4;}
            }
        }
    }
    int coverage=0;
    memset(rt.rgba,0,sizeof rt.rgba);
    for(int v=1;v<RT_N-1;v++)for(int u=1;u<RT_N-1;u++){
        int k=v*RT_N+u;
        RTCell c=rt_view[k];
        float dx=u+.5f-RT_N*.5f,dz=v+.5f-RT_N*.5f;
        if(!c.type||dx*dx+dz*dz>RT_N*RT_N*.25f)continue;
        coverage++;
        int border=!rt_view[k-1].type||!rt_view[k-RT_N].type||!rt_view[k+1].type||!rt_view[k+RT_N].type;
        float step=fmaxf(100,unit*4);
        int contour=floorf(c.y/step)!=floorf(rt_view[k-1].y/step)||floorf(c.y/step)!=floorf(rt_view[k-RT_N].y/step);
        float h=fminf(1,fmaxf(0,.5f+(c.y-rt.anchor[1]*10)/(rt.extent*13)));
        float light=border?1.36f:contour?.68f:1.f;
        unsigned char* p=rt.rgba[k];
        p[0]=light*(c.type==2?180:c.type==4?18:32+80*h);
        p[1]=light*(c.type==2?65:c.type==4?75+55*h:78+92*h);
        p[2]=light*(c.type==2?42:c.type==4||c.type==3?178:99+76*h);
        p[3]=border?242:185;
    }
    rt.count=0;
    if(royale.reward)rt_mark(royale.boss[0],royale.boss[2],5);
    for(unsigned i=0;i<2;i++)if(royale.hand_tick>SMB_HAND_STAGGER*i&&battle.hands[i].hp>0&&royale.mode==R_ARENA)
        rt_mark(battle.hands[i].pos[0],battle.hands[i].pos[2],6+i);
    for(int i=0;i<5;i++)if(royale.drops[i].expiry>royale.tick)
        rt_mark(royale.drops[i].xyz[0],royale.drops[i].xyz[2],3);
    for(int j=0;j<OBJECT_POOL_CAPACITY;j++){
        struct Object* item=&gObjectPool[j];
        if(!(item->activeFlags&ACTIVE_FLAG_ACTIVE)||(item->header.gfx.node.flags&GRAPH_RENDER_INVISIBLE)||!(item->header.gfx.node.flags&GRAPH_RENDER_ACTIVE))continue;
        const void* beh=item->behavior;
        int id=beh==segmented_to_virtual(bhvRedCoin)?1:beh==segmented_to_virtual(bhvExclamationBox)&&item->oAction==2?2:
               beh==segmented_to_virtual(bhv1Up)?3:beh==segmented_to_virtual(bhvDoor)&&gCurrLevelNum!=LEVEL_CASTLE_GROUNDS?4:0;
        if(id)rt_mark(item->oPosX*.1f,item->oPosZ*.1f,id);
    }
    if(fresh&&getenv("SMB_SMOKE"))fprintf(stderr,"SMB TERRAIN mode=%u map=%u extent=%.2f cells=%d markers=%d\n",rt_mode,rt_map,rt.extent,coverage,rt.count);
    return &rt;
}
#undef RT_N
