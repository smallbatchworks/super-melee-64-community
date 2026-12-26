/* Hands belong to physical controllers. Pucks belong to fighter slots.
 * A hand can borrow an unclaimed CPU puck without moving its own. */
extern SDL_GameController* royale_controller(unsigned);
/* Use the same wrist anchor for the pointing, open and pinching poses.
 * The original single-player label remains a fallback for older art packs. */
static int local_badge(int port,float x,float y){
    if(!rfont)return 0;
    const float* c=port_color[port];
    const char* number[]={"1P","2P","3P","4P"};
    smb_select_round_gradient(x-16,y-11,32,22,4,.04f,.055f,.09f);
    smb_select_round_gradient(x-14.5f,y-9.5f,29,19,3,c[0],c[1],c[2]);
    smb_select_rect(x-11,y-9,22,1,1,1,1,.4f);
    r_label(number[port],x,y-8.5f,17,23);
    return 1;
}
typedef struct {
    float x,y;
    int carrying,hover;
    SmbSelectToken parked;
    RoyaleFighter previous;
} SmbLocalHand;
typedef struct {
    SmbLocalHand hand[4];
    SmbSelectToken token[8];
    SDL_GameController* listening[4];
    SmbSelectCell* cells;
    SmbSelectAudio* audio;
    RoyaleFighter* fighters;
    unsigned people;
    int battle;
} SmbLocalBoard;

/* Separate coincident pucks while keeping each centre on its chosen tile.
 * Position and hit-testing use exactly the same points. */
static void local_space(SmbLocalBoard* b,int n){
    if(!b->battle)return;
    SmbSelectToken* t=&b->token[n];SmbSelectCell* c=&b->cells[t->last_cell];
    float best=-1,bx=t->x,by=t->y;
    for(int k=-1;k<9;k++){
        float x=k<0?t->x:c->x+c->w*(.17f+(k%3)*.33f);
        float y=k<0?t->y:c->y+c->h*(.19f+(k/3)*.31f);
        float gap=100;
        for(int j=0;j<8;j++)if((r_roster()&(1u<<j))&&j!=n&&b->token[j].placed&&b->token[j].last_cell==t->last_cell)
            gap=fminf(gap,hypotf(b->token[j].x-x,b->token[j].y-y));
        if(k<0&&gap>=SMB_TOKEN_RADIUS*1.52f)return;
        if(gap>best){best=gap;bx=x;by=y;}
    }
    t->x=t->last_x=bx;t->y=t->last_y=by;
}
static void local_center(SmbLocalBoard* b,int n,int move_hand){
    SmbSelectCell* c=&b->cells[b->fighters[n].cell];
    SmbSelectToken* t=&b->token[n];
    t->x=c->x+c->w*.51f;t->y=c->y+c->h*.65f;
    smb_select_token_place(t,b->cells);local_space(b,n);
    if(move_hand&&n<4){
        b->hand[n].x=t->x;b->hand[n].y=t->y;
    }
}
static void local_listen(SmbLocalBoard* b){
    /* SDL needs an open handle to report a button press. Merely enumerating
     * or attaching a device must not reserve a player slot. */
    for(int n=0;n<4;n++)if(b->listening[n]&&!SDL_GameControllerGetAttached(b->listening[n])){
        SDL_GameControllerClose(b->listening[n]);b->listening[n]=NULL;
    }
    for(int j=0;j<SDL_NumJoysticks();j++)if(SDL_IsGameController(j)){
        int free_port=-1,open=0;
        SDL_JoystickID id=SDL_JoystickGetDeviceInstanceID(j);
        for(int n=0;n<4;n++){
            if(!b->listening[n]){if(free_port<0)free_port=n;continue;}
            if(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(b->listening[n]))==id)open=1;
        }
        if(!open&&free_port>=0)b->listening[free_port]=SDL_GameControllerOpen(j);
    }
}
static void local_close(SmbLocalBoard* b){
    for(int i=0;i<4;i++)if(b->listening[i])SDL_GameControllerClose(b->listening[i]);
}
static void local_open(SmbLocalBoard* b,SmbSelectCell* cells,SmbSelectAudio* audio,RoyaleFighter* fighters,int battle){
    memset(b,0,sizeof *b);b->cells=cells;b->audio=audio;b->fighters=fighters;b->battle=battle;
    b->people=royale.people|1;
    for(int i=0;i<4;i++){b->hand[i].carrying=-1;b->hand[i].hover=-1;}
    for(int i=0;i<(battle?8:4);i++)local_center(b,i,i<4);
    local_listen(b);
}
/* Only hand coordinates cross the mode boundary. A CPU puck, its
 * ownership and any unfinished recall stay on the originating board. */
static void local_copy_positions(SmbLocalBoard* dst,const SmbLocalBoard* src){
    unsigned shared=(dst->people&src->people)|1u;
    for(int i=0;i<4;i++)if(shared&(1u<<i)){
        dst->hand[i].x=src->hand[i].x;
        dst->hand[i].y=src->hand[i].y;
    }
}
static int local_holder(const SmbLocalBoard* b,int n){
    for(int i=0;i<4;i++)if(b->hand[i].carrying==n)return i;
    return -1;
}
static int local_ready(const SmbLocalBoard* b){
    for(int i=0;i<4;i++)if(b->hand[i].carrying>=0)return 0;
    return 1;
}
static void local_release(SmbLocalBoard* b,int who){
    int n=b->hand[who].carrying;
    if(n>=0){
        b->token[n]=b->hand[who].parked;
        b->fighters[n]=b->hand[who].previous;
        b->hand[who].carrying=-1;
    }
}
static void local_refresh(SmbLocalBoard* b){
    royale_port(-1,0);
    unsigned changed=b->people^(royale.people|1);
    for(int i=1;i<4;i++)if(changed&(1u<<i)){
        local_release(b,i);
        int thief=local_holder(b,i);if(thief>=0)local_release(b,thief);
        if(royale.people&(1u<<i)){
            b->hand[i].x=b->token[i].x;b->hand[i].y=b->token[i].y;
            smb_select_audio_play(b->audio,3);
        }
    }
    b->people=royale.people|1;
}
/* A deliberate stick deflection or button press joins. Ignore initial axis
 * drift and trigger noise. Consume the join press so it can't also drop. */
static int local_event(SmbLocalBoard* b,const SDL_Event* e){
    if(e->type==SDL_CONTROLLERDEVICEADDED||e->type==SDL_CONTROLLERDEVICEREMOVED){
        local_listen(b);local_refresh(b);return -1;
    }
    int axis=e->type==SDL_CONTROLLERAXISMOTION;
    if(!axis&&e->type!=SDL_CONTROLLERBUTTONDOWN&&e->type!=SDL_CONTROLLERBUTTONUP)return -1;
    int deliberate=axis?(e->caxis.axis<=SDL_CONTROLLER_AXIS_RIGHTY&&abs(e->caxis.value)>16500):
                   e->type==SDL_CONTROLLERBUTTONDOWN;
    SDL_JoystickID id=axis?e->caxis.which:e->cbutton.which;
    int n=royale_port(id,deliberate);
    if(n<0)return -2;
    if(!n)return 0;
    if(!(b->people&(1u<<n))){
        if(deliberate){royale.people|=1u<<n;local_refresh(b);}
        return -2;
    }
    if(e->type==SDL_CONTROLLERBUTTONDOWN&&e->cbutton.button==SDL_CONTROLLER_BUTTON_BACK){
        royale.people&=~(1u<<n);local_refresh(b);return -2;
    }
    return n;
}
static int local_can_move(SmbLocalBoard* b,int who,int n){
    return (!b->battle||(r_roster()&(1u<<n)))&&(who==n||(b->battle&&!(b->people&(1u<<n))))&&local_holder(b,n)<0;
}
static void local_pickup(SmbLocalBoard* b,int who,int n,int recall){
    if(!local_can_move(b,who,n)||b->hand[who].carrying>=0)return;
    b->hand[who].parked=b->token[n];b->hand[who].previous=b->fighters[n];
    b->hand[who].carrying=n;b->hand[who].hover=-1;
    b->token[n].placed=0;b->token[n].recalling=recall;
    smb_select_audio_play(b->audio,recall?4:2);
}
static void local_select_cell(SmbLocalBoard* b,int n,int cell,int outfit,int form){
    r_assign(b->cells,&b->fighters[n],cell,form,outfit);
}
static int local_activate(SmbLocalBoard* b,int who){
    SmbLocalHand* h=&b->hand[who];
    if(h->carrying>=0){
        int n=h->carrying;SmbSelectToken* t=&b->token[n];
        if(t->recalling)return 1;
        int cell=smb_select_token_place(t,b->cells);local_space(b,n);
        RoyaleFighter* p=&b->fighters[n];
        local_select_cell(b,n,cell,cell==(int)p->cell?p->costume:0,p->form);
        h->carrying=-1;smb_select_audio_play(b->audio,3);
        fprintf(stderr,"SMB LOCAL TOKEN player=%d slot=%d cell=%d\n",who+1,n+1,cell);
        return 1;
    }
    int found=-1;float nearest=1e6f;
    for(int n=0;n<(b->battle?8:4);n++)if(local_can_move(b,who,n)){
        SmbSelectToken* t=&b->token[n];
        float d=hypotf(t->x-h->x,t->y-h->y);
        // Include the thumb and palm, but favour a direct fingertip hit.
        if(!smb_select_token_hit(t,h->x,h->y)){
            float palm=hypotf(t->x-h->x+6,t->y-h->y-13);
            if(!b->battle||fminf(d,palm)>SMB_TOKEN_RADIUS+8)continue;
            d=SMB_TOKEN_RADIUS+fminf(d,palm);
        }
        if(d<nearest){nearest=d;found=n;}
    }
    if(found<0)return 0;
    local_pickup(b,who,found,0);return 1;
}
static void local_move(SmbLocalBoard* b,int who,int focus,int move,int alt,int swap){
    int n=b->hand[who].carrying;
    if(n<0)n=local_can_move(b,who,focus)?focus:who;
    RoyaleFighter* p=&b->fighters[n];
    int cell=((int)p->cell+32+move)%32;
    int form=p->form^(swap&&cell==SMB_ZELDA_CELL);
    int count=b->cells[smb_select_row(cell,form)].costumes;
    local_select_cell(b,n,cell,move?0:((int)p->costume+count+alt)%count,form);
    if(move){
        b->hand[who].carrying=-1;local_center(b,n,0);
        b->hand[who].x=b->token[n].x;b->hand[who].y=b->token[n].y;
        smb_select_audio_play(b->audio,1);
    }
}
static void local_recall_or_cancel(SmbLocalBoard* b,int who){
    if(b->hand[who].carrying>=0)local_release(b,who);
    else local_pickup(b,who,who,1);
}
static void local_guest_button(SmbLocalBoard* b,int who,int button){
    if(button==SDL_CONTROLLER_BUTTON_A){local_activate(b,who);return;}
    if(button==SDL_CONTROLLER_BUTTON_B){local_recall_or_cancel(b,who);return;}
    int move=(button==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)-(button==SDL_CONTROLLER_BUTTON_DPAD_LEFT)+
         11*((button==SDL_CONTROLLER_BUTTON_DPAD_DOWN)-(button==SDL_CONTROLLER_BUTTON_DPAD_UP));
    int alt=(button==SDL_CONTROLLER_BUTTON_X)-(button==SDL_CONTROLLER_BUTTON_Y);
    if(move||alt)local_move(b,who,who,move,alt,0);
}
static void local_step(SmbLocalBoard* b,float dt,float ex,float ey,int focused){
    local_refresh(b);
    for(int who=b->battle?0:1;who<4;who++)if(b->people&(1u<<who)){
        SmbLocalHand* h=&b->hand[who];SDL_GameController* pad=royale_controller(who);
        if(who&&form_up(pad,who)&&focused)local_move(b,who,who,0,0,1);
        if(focused&&pad)smb_cursor_stick(&h->x,&h->y,pad,dt,ex,ey);
        if(h->carrying<0)continue;
        int n=h->carrying;SmbSelectToken* t=&b->token[n];RoyaleFighter* p=&b->fighters[n];
        smb_select_token_step(t,h->x-5*SMB_SELECT_HAND_SCALE,h->y+7*SMB_SELECT_HAND_SCALE,dt);
        if(t->recalling)continue;
        int cell=smb_select_token_remember(t,b->cells);
        if(cell>=0&&h->hover!=cell){
            if((int)p->cell!=cell)local_select_cell(b,n,cell,0,p->form);
            smb_select_audio_play(b->audio,1);
        }
        h->hover=cell;
    }
}
static void local_draw_tokens(SmbLocalBoard* b,GLuint atlas){
    for(int layer=0;layer<2;layer++)for(int i=b->battle?0:1;i<(b->battle?8:4);i++){
        SmbSelectToken* t=&b->token[i];
        int human=!!(b->people&(1u<<i));
        if((b->battle&&!(r_roster()&(1u<<i)))||(!human&&!b->battle)||layer==t->placed)continue;
        if(i==0){smb_select_token_draw(atlas,t);continue;}
        int variant=human?i-1:3;
        float size=human?SMB_TOKEN_SIZE:SMB_TOKEN_SIZE*.91f;
        smb_select_sprite(smb_local_coins,t->x-size/2,t->y-size/2,size,size,128*variant+.5f,.5f,127,127,512,128);
        char name[8];snprintf(name,sizeof name,human?"%dP":"CP%d",i+1);
        r_label(name,t->x,t->y-(human?10:7),human?20:14,26);
    }
}
static void local_draw_hands(SmbLocalBoard* b,GLuint atlas){
    for(int i=3;i>=(b->battle?0:1);i--)if(b->people&(1u<<i)){
        if(i==0&&smb_css_away)continue;
        SmbLocalHand* h=&b->hand[i];int placed=h->carrying<0;
        smb_select_glove(atlas,h->x,h->y,placed,smb_select_hit(b->cells,h->x,h->y),i);
    }
}

static int local_cpu_count(const SmbLocalBoard* b,int limit){
    int free_slots=0;
    for(int i=1;i<4;i++)if(!(b->people&(1u<<i)))free_slots++;
    return limit<free_slots?limit:free_slots;
}
static int local_cpu_step(const SmbLocalBoard* b,int limit,int step){
    int choices=1+local_cpu_count(b,3);
    return (local_cpu_count(b,limit)+choices+step)%choices;
}
static void local_cards(const SmbLocalBoard* b,GLuint portraits,int cpus){
    for(int i=1;i<4;i++){
        int x=270+(i-1)*220;
        int human=!!(b->people&(1u<<i)),cpu=!human&&cpus>0;
        if(cpu)cpus--;
        ui_panel(U_NAVY,x,372,210,95,0,0);
        if(!human&&!cpu)smb_select_rect(x+1,380,208,78,.018f,.03f,.07f,.45f);
        r_bar(i,x,372,210,3,human?1:.56f);
        if(!human&&!cpu)continue;
        char label[20];
        if(cpu){
            smb_select_round_gradient(x+2,376,206,89,1,.18f,.21f,.275f);
            ui_stripes(x+7,390,69,13,.08f);
            smb_select_rect(x+2,376,206,22,.015f,.023f,.04f,.55f);
            ui_dice(x+18,387);
            r_label("CPU",x+53,379,16,43);
            r_label("RANDOMIZED",x+105,400,25,188);
            r_label("DURING GAMEPLAY...",x+105,430,18,192);
            smb_select_rect(x+14,456,182,1,.66f,.73f,.85f,.26f);
        }else{
            const RoyaleFighter* p=&b->fighters[i];
            r_bar(i,x+2,376,65,89,.44f);
            smb_select_portrait(portraits,x+2,376,65,89,p->costume,smb_select_row(p->cell,p->form));
            r_bar(i,x+67,376,141,22,.68f);
            snprintf(label,sizeof label,"P%d  /  LOCAL",i+1);
            r_label(label,x+137,379,16,123);
            r_label(p->name,x+137,404,23,126);
            ui_guide(b->hand[i].carrying<0?"VIEW":"A",b->hand[i].carrying<0?"LEAVE":"PLACE",x+137,447,124);
        }
    }
}
static void local_commit_party(const SmbLocalBoard* b){
    memset(&adventure_party,0,sizeof adventure_party);
    for(int i=1;i<4;i++)if(b->people&(1u<<i)){
        unsigned k=adventure_party.count++;
        adventure_party.port[k]=i;
        adventure_party.character[k]=b->fighters[i].character;
        adventure_party.costume[k]=b->fighters[i].costume;
    }
    fprintf(stderr,"SMB LOCAL PARTY guests=%u ports=%u,%u,%u\n",adventure_party.count,
        adventure_party.port[0],adventure_party.port[1],adventure_party.port[2]);
}

#if SDL_VERSION_ATLEAST(2,0,14)
/* Local smoke runs only. Idle connected devices must stay spectators. */
static SDL_Joystick* local_check(SmbLocalBoard* b){
    if(!getenv("SMB_SMOKE")||!getenv("SMB_LOCAL_TEST"))return NULL;
    int total=atoi(getenv("SMB_LOCAL_TEST"));
    if(total<1||total>4)return NULL;
    SDL_Joystick* sticks[4];
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS,"1");
    royale_release_ports();local_refresh(b);
    SDL_Event e={0};
    for(int i=0;i<4;i++){
        int j=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,SDL_CONTROLLER_AXIS_MAX,SDL_CONTROLLER_BUTTON_MAX,0);
        if(j<0||!(sticks[i]=SDL_JoystickOpen(j)))goto fail;
    }
    local_listen(b);
    if(royale_port(SDL_JoystickInstanceID(sticks[0]),1)!=0||b->people!=1)goto fail;
    e.type=SDL_CONTROLLERBUTTONDOWN;
    for(int i=1;i<total;i++){
        e.cbutton.which=SDL_JoystickInstanceID(sticks[i]);e.cbutton.button=SDL_CONTROLLER_BUTTON_START;
        if(local_event(b,&e)!=-2||b->people!=(2u<<i)-1)goto fail;
        if(i==1){
            e.cbutton.button=SDL_CONTROLLER_BUTTON_BACK;
            if(local_event(b,&e)!=-2||b->people!=1)goto fail;
            e.cbutton.button=SDL_CONTROLLER_BUTTON_START;
            if(local_event(b,&e)!=-2||b->people!=3)goto fail;
        }
        local_guest_button(b,i,SDL_CONTROLLER_BUTTON_X);
        if(!b->fighters[i].costume)goto fail;

    }
    SDL_GameControllerUpdate();
    if(b->battle){
        for(int i=0;i<total;i++){
            unsigned own=b->fighters[i].cell;
            int n=7;
            b->hand[i].x=b->token[n].x;b->hand[i].y=b->token[n].y;
            if(!local_activate(b,i)||b->hand[i].carrying!=n||local_ready(b))goto fail;
            if(total>1&&local_can_move(b,(i+1)%total,n))goto fail;
            unsigned to=b->fighters[n].cell;
            for(;;){
                to=(to+1)%32;int occupied=0;
                for(int j=0;j<8;j++)if(b->fighters[j].cell==to)occupied++;
                if(!occupied)break;
            }
            b->hand[i].x=b->cells[to].x+40;b->hand[i].y=b->cells[to].y+32;
            local_step(b,1,0,0,0);
            if(!local_activate(b,i)||!local_ready(b)||b->fighters[n].cell!=to||b->fighters[i].cell!=own)goto fail;
            /* Cancel a borrowed CPU after previewing another fighter. */
            local_pickup(b,i,n,0);local_center(b,i,1);local_step(b,1,0,0,0);
            local_recall_or_cancel(b,i);
            if(!local_ready(b)||b->fighters[n].cell!=to||b->fighters[i].cell!=own)goto fail;
        }
    }
    fprintf(stderr,"SMB LOCAL CHECK battle=%d players=%d mask=%x ok\n",b->battle,total,b->people);
    return sticks[0];
fail:
    fprintf(stderr,"SMB HOST FAIL local selection battle=%d players=%d mask=%x\n",b->battle,total,b->people);exit(2);
}
#else
static SDL_Joystick* local_check(SmbLocalBoard* b){(void)b;return NULL;}
#endif
