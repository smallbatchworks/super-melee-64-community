/* Castle-floor fighter room, composited over the normally running world. */
int smb_host_castle_available(void);
int smb_host_castle_requirement(void);
int smb_host_castle_enter(void);
int smb_host_castle_can_enter(void);
void produce_one_frame(void);
unsigned smb_host_castle_ticks(void);
int smb_host_cpu_settings(int,int);
typedef struct {char name[32];unsigned emblem;} SmbCastleEntry;
static unsigned short smb_castle_widths[2][128];
static float smb_castle_text_width(const char* text,float height,int bank) {
    float w=0;
    for(;*text;text++)w+=smb_castle_widths[bank][(unsigned char)*text&127]*height/4096;
    return w;
}
static void smb_castle_text_face(GLuint tex,const char* text,float x,float y,float height,int centered,int bank) {
    if(centered)x-=smb_castle_text_width(text,height,bank)*.5f;
    for(;*text;text++){
        unsigned c=(unsigned char)*text&127;
        if(c!=32)smb_select_sprite(tex,x,y,height,height,(c%16)*64+.5f,bank*512+(c/16)*64+.5f,63,63,2048,1024);
        x+=smb_castle_widths[bank][c]*height/4096;
    }
}
static void smb_castle_text(GLuint tex,const char* text,float x,float y,float h,int centered){smb_castle_text_face(tex,text,x,y,h,centered,h<=13);}
static void smb_castle_bold(GLuint tex,const char* text,float x,float y,float h,int centered){smb_castle_text_face(tex,text,x,y,h,centered,0);}
typedef struct {SDL_Event event;float x,y;} SmbCastleQueued;
typedef struct {
    SDL_Window* window;GLuint font,portraits,hand;SmbCastleEntry* entries;SmbSelectCell* cells;
    int selected,costume,action;float mx,my;unsigned draws;int pointer,cpu_count,cpu_level,cpu_error;
    SDL_GameController* pad;Uint64 cursor_clock;SmbCastleQueued events[64];unsigned event_read,event_write,event_count;
} SmbCastleSession;
static SmbCastleSession* smb_castle_session;
static void smb_castle_mouse(SmbCastleSession* s,int dx,int dy) {
    int w,h;SDL_GetWindowSize(s->window,&w,&h);if(w<1||h<1)return;
    float scale=fminf(w/640.f,h/480.f),ex=(w/scale-640)*.5f,ey=(h/scale-480)*.5f;
    /* CSS's exact physical-pixel gain, with the full drawable's bounds. */
    s->mx=smb_select_cursor_clamp(s->mx+dx*(1.2f/scale),ex,640);
    s->my=smb_select_cursor_clamp(s->my+dy*(1.2f/scale),ey,480);s->pointer=1;
}
int smb_host_castle_event(const SDL_Event* event) {
    SmbCastleSession* s=smb_castle_session;if(!s)return 0;
    if(event->type==SDL_MOUSEMOTION&&event->motion.which!=SDL_TOUCH_MOUSEID){smb_castle_mouse(s,event->motion.xrel,event->motion.yrel);return 1;}
    int capture=(event->type==SDL_KEYDOWN&&!event->key.repeat)||event->type==SDL_CONTROLLERBUTTONDOWN||event->type==SDL_CONTROLLERBUTTONUP||event->type==SDL_MOUSEBUTTONDOWN;
    if(!capture)return 0;
    if(s->event_count<64){SmbCastleQueued* q=&s->events[s->event_write];q->event=*event;q->x=s->mx;q->y=s->my;s->event_write=(s->event_write+1)%64;s->event_count++;}
    return 1;
}
static int smb_castle_next_event(SmbCastleSession* s,SDL_Event* event,float* x,float* y) {
    if(s->event_count){SmbCastleQueued* q=&s->events[s->event_read];*event=q->event;*x=q->x;*y=q->y;s->event_read=(s->event_read+1)%64;s->event_count--;return 1;}
    *x=s->mx;*y=s->my;return SDL_PollEvent(event);
}
static void smb_castle_cursor_tick(SmbCastleSession* s) {
    /* Presentations can occur between SM64 updates. Capture their input here
     * as well, instead of losing it to the running world's SDL event loop. */
    SDL_PumpEvents();SDL_Event events[128];int count=SDL_PeepEvents(events,128,SDL_GETEVENT,SDL_FIRSTEVENT,SDL_LASTEVENT);
    for(int i=0;i<count;i++)if(!smb_host_castle_event(&events[i]))SDL_PushEvent(&events[i]);
    Uint64 now=SDL_GetPerformanceCounter();float dt=fminf(.05f,(now-s->cursor_clock)/(float)SDL_GetPerformanceFrequency());s->cursor_clock=now;
    if(!s->pad||!SDL_GameControllerGetAttached(s->pad)||!(SDL_GetWindowFlags(s->window)&SDL_WINDOW_INPUT_FOCUS))return;
    float dx=smb_select_axis(SDL_GameControllerGetAxis(s->pad,SDL_CONTROLLER_AXIS_LEFTX)),dy=smb_select_axis(SDL_GameControllerGetAxis(s->pad,SDL_CONTROLLER_AXIS_LEFTY));
    if(dx||dy){int w,h;SDL_GetWindowSize(s->window,&w,&h);float scale=fminf(w/640.f,h/480.f),ex=(w/scale-640)*.5f,ey=(h/scale-480)*.5f;
        s->mx=smb_select_cursor_clamp(s->mx+dx*(650.f*2.f/3.f)*dt,ex,640);s->my=smb_select_cursor_clamp(s->my+dy*(650.f*2.f/3.f)*dt,ey,480);s->pointer=1;}
}
static int smb_castle_hit(float x,float y,unsigned costumes) {
    if(y>=130&&y<306){if(x>=80&&x<144)return 1;if(x>336&&x<=402)return 2;}
    float first=239-(costumes*35.f+(costumes-1)*6.f)*.5f;
    if(y>=333&&y<=386)for(unsigned k=0;k<costumes;k++)if(x>=first+k*41&&x<first+k*41+35)return 16+k;
    if(x>=466&&x<=604&&y>=90&&y<=120)return x<535?32:33;
    if(x>=466&&x<=604&&y>=154&&y<=184)return x<535?34:35;
    if(x>=466&&x<=604&&y>=204&&y<=231)return 43;
    if(x>=94&&x<=384&&y>=391&&y<=417)return 40;
    if(x>=454&&x<=616&&y>=284&&y<=416&&smb_host_castle_can_enter())return 41;
    if(x>=454&&x<=616&&y>=426&&y<=451)return 42;
    return 0;
}
static void smb_castle_panel(float x,float y,float w,float h,float radius,float alpha) {
    float points[36][2];smb_select_round_path(points,x,y,w,h,radius);
    glDisable(GL_TEXTURE_2D);glColor4f(.035f,.05f,.075f,alpha);glBegin(GL_TRIANGLE_FAN);glVertex2f(x+w*.5f,y+h*.5f);
    for(int i=0;i<=36;i++)glVertex2fv(points[i%36]);glEnd();
}
static void smb_castle_frame(float x,float y,float w,float h,float alpha,int selected) {
    smb_castle_panel(x,y,w,h,12,alpha);float p[36][2];smb_select_round_path(p,x+1,y+1,w-2,h-2,11);
    glDisable(GL_TEXTURE_2D);glLineWidth(selected?2.5f:1.5f);glColor4f(selected?.81f:.43f,selected?.85f:.50f,selected?.90f:.60f,.95f);
    glBegin(GL_LINE_LOOP);for(int i=0;i<36;i++)glVertex2fv(p[i]);glEnd();
    if(h>40)smb_select_rect(x+15,y+7,w-30,1,.75f,.81f,.89f,.25f);
}
static void smb_castle_arrow(float x,float y,int right) {
    glDisable(GL_TEXTURE_2D);glColor4f(.80f,.84f,.90f,1);glBegin(GL_TRIANGLES);
    glVertex2f(x+(right?7:-7),y);glVertex2f(x+(right?-4:4),y-8);glVertex2f(x+(right?-4:4),y+8);glEnd();
}
static float smb_castle_alt_start(unsigned count){return 239-(count*35.f+(count-1)*6.f)*.5f;}
/* Every normal presentation, including Smooth's interpolated frames, receives
 * the overlay before the single existing swap. No separate menu framebuffer. */
void smb_host_castle_draw(void) {
    SmbCastleSession* menu=smb_castle_session;if(!menu)return;
    smb_castle_cursor_tick(menu);
    int ww,wh,dw,dh;SDL_GetWindowSize(menu->window,&ww,&wh);SDL_GL_GetDrawableSize(menu->window,&dw,&dh);
    if(ww<1||wh<1||dw<1||dh<1)return;
    float scale=fminf(ww/640.f,wh/480.f),ex=(ww-640*scale)/(2*scale),ey=(wh-480*scale)/(2*scale);
    smb_gl_menu_begin();glViewport(0,0,dw,dh);
    glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(-ex,640+ex,480+ey,-ey,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
    smb_select_rect(-ex,-ey,640+2*ex,480+2*ey,0,0,0,.12f);
    smb_castle_frame(44,20,390,406,.86f,1);
    smb_select_rect(62,70,354,1,.77f,.82f,.89f,.30f);
    smb_select_round_gradient(56,32,366,34,7,.58f,.085f,.14f);
    smb_castle_bold(menu->font,"CASTLE FIGHTER ROOM",239,41,17,1);
    unsigned emblem=menu->entries[menu->selected].emblem;
    smb_select_sprite(menu->font,72,78,58,48.3f,1024+(emblem%6)*96,(emblem/6)*80,96,80,2048,1024);
    const char* brands[]={"F-ZERO","DONKEY KONG","STAR FOX","GAME AND WATCH","ICE CLIMBERS","KIRBY","SUPER MARIO","METROID","MOTHER","POKEMON","SUPER SMASH BROS","NINTENDO","YOSHI","THE LEGEND OF ZELDA","NINTENDO","NINTENDO","NINTENDO","SONIC THE HEDGEHOG"};
    smb_castle_text(menu->font,menu->entries[menu->selected].name,274,78,22,1);
    smb_castle_text(menu->font,brands[emblem<18?emblem:11],274,107,11,1);
    smb_select_sprite(menu->portraits,167.4f,119,143.2f,198,menu->costume*136,menu->selected*188,136,188,952,6204);
    smb_castle_arrow(116,216,0);smb_castle_arrow(362,216,1);
    smb_castle_bold(menu->font,"COLOR ALTS",239,318,12,1);
    unsigned count=menu->cells[menu->selected].costumes;float start=smb_castle_alt_start(count);
    for(unsigned k=0;k<count;k++){
        float x=start+k*41.f;int selected=k==(unsigned)menu->costume;
        smb_select_round_gradient(x-2,333,39,52.4f,4,selected?.84f:.16f,selected?.88f:.19f,selected?.94f:.24f);
        smb_select_sprite(menu->portraits,x,335,35,48.4f,k*136,menu->selected*188,136,188,952,6204);
        if(selected)smb_select_rect(x,380.4f,35,3,.66f,.11f,.17f,1);
        if(!selected)smb_select_hover(menu->mx,menu->my,x,335,35,48.4f,3,.12f);
    }
    smb_select_round_gradient(94,391,290,26,6,menu->action==0?.62f:.32f,.08f,.14f);
    smb_select_hover(menu->mx,menu->my,94,391,290,26,6,.12f);
    smb_castle_bold(menu->font,"CONFIRM FIGHTER",239,396,16,1);
    smb_castle_frame(454,20,162,248,.94f,menu->action>=3);
    smb_select_round_gradient(463,31,144,25,5,.25f,.30f,.38f);
    smb_castle_bold(menu->font,"CPU OPPONENTS",535,37,13,1);
    smb_castle_bold(menu->font,"LB / RB: CPU COUNT",535,72,11,1);
    smb_select_round_gradient(466,90,138,30,5,menu->action==3?.32f:.12f,menu->action==3?.36f:.16f,menu->action==3?.43f:.22f);
    char value[16];snprintf(value,sizeof value,menu->cpu_count?"%d":"OFF",menu->cpu_count);
    smb_castle_bold(menu->font,value,535,94,20,1);smb_castle_arrow(478,105,0);smb_castle_arrow(592,105,1);
    smb_castle_bold(menu->font,"LT / RT: DIFFICULTY",535,136,11,1);
    smb_select_round_gradient(466,154,138,30,5,menu->action==4?.32f:.12f,menu->action==4?.36f:.16f,menu->action==4?.43f:.22f);
    snprintf(value,sizeof value,"LEVEL %d",menu->cpu_level);smb_castle_bold(menu->font,value,535,159,18,1);
    smb_castle_arrow(478,169,0);smb_castle_arrow(592,169,1);
    smb_select_round_gradient(466,204,138,27,5,menu->action==5?.63f:.36f,.075f,.14f);
    smb_castle_bold(menu->font,"APPLY CPUS",535,210,14,1);
    smb_castle_bold(menu->font,menu->cpu_error== -2?"HOST IN OTHER AREA":menu->cpu_error?"COULD NOT APPLY":"0 = OFF   LEVEL 1 - 9",535,245,10,1);
    int unlocked=smb_host_castle_can_enter();
    /* Separate level-travel card: restrained metal, star seal, clear shortcut.
     * Locked cards use only neutral gray and are excluded from hit testing. */
    if(unlocked)smb_castle_frame(454,284,162,132,.94f,menu->action==1);
    else {
        smb_select_round_gradient(454,284,162,132,12,.19f,.19f,.19f);
        smb_select_round_gradient(457,287,156,126,10,.095f,.095f,.095f);
    }
    smb_select_round_gradient(463,293,144,23,5,unlocked?.24f:.14f,unlocked?.29f:.14f,unlocked?.36f:.14f);
    smb_castle_bold(menu->font,"CASTLE PORTAL",535,299,12,1);
    glDisable(GL_TEXTURE_2D);glLineWidth(2);glColor4f(unlocked?.73f:.28f,unlocked?.79f:.28f,unlocked?.87f:.28f,1);
    glBegin(GL_LINE_LOOP);for(int i=0;i<6;i++){float a=i*6.2831853f/6-1.5707963f;glVertex2f(484+cosf(a)*19,342+sinf(a)*19);}glEnd();
    glBegin(GL_TRIANGLE_FAN);glColor4f(unlocked?.87f:.40f,unlocked?.89f:.40f,unlocked?.82f:.40f,1);glVertex2f(484,342);
    for(int i=0;i<=10;i++){float a=i*6.2831853f/10-1.5707963f,r=i%2?5.5f:12.f;glVertex2f(484+cosf(a)*r,342+sinf(a)*r);}glEnd();
    smb_castle_bold(menu->font,"SUNLIGHT",554,329,13,1);smb_castle_bold(menu->font,"TOWER",554,345,13,1);
    smb_select_round_gradient(466,369,138,24,5,unlocked?.53f:.15f,unlocked?.08f:.15f,unlocked?.14f:.15f);
    smb_castle_bold(menu->font,unlocked?"SELECT: ENTER":"LOCKED",535,374,13,1);
    char gate[48];snprintf(gate,sizeof gate,unlocked?"ENTER THE LIGHT":"%d STARS REQUIRED",smb_host_castle_requirement());
    smb_castle_bold(menu->font,gate,535,399,10.5f,1);
    if(unlocked)smb_select_hover(menu->mx,menu->my,454,284,162,132,12,.09f);
    else smb_select_rect(458,288,154,124,.08f,.08f,.08f,.44f);
    smb_castle_frame(454,426,162,25,.85f,menu->action==2);smb_castle_bold(menu->font,"BACK TO GAME",535,433,12,1);
    smb_castle_panel(44,443,390,34,7,.94f);
    smb_castle_bold(menu->font,"STICK / MOUSE: CURSOR  X / Y: COLOR  RS: ZELDA / SHEIK",239,446,10.5f,1);
    smb_castle_bold(menu->font,"D-PAD L / R: FIGHTER   A: SELECT   B: BACK",239,462,12,1);
    if(menu->pointer){glPushMatrix();glScalef(.6666667f,.6666667f,1);smb_select_hand(menu->hand,menu->mx*1.5f,menu->my*1.5f,1,1);glPopMatrix();}
    if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_CAPTURE")&&menu->draws==(getenv("SMB_CASTLE_PREVIEW_TEST")?35:5)){
        unsigned size[2]={(unsigned)dw,(unsigned)dh};unsigned char* pixels=malloc((size_t)dw*dh*4);
        if(pixels){glReadPixels(0,0,dw,dh,GL_RGBA,GL_UNSIGNED_BYTE,pixels);FILE* image=fopen(getenv("SMB_CASTLE_CAPTURE"),"wb");if(image){fwrite(size,4,2,image);fwrite(pixels,4,(size_t)dw*dh,image);fclose(image);}free(pixels);}
    }
    menu->draws++;smb_gl_menu_end();
}
static int smb_castle_next_action(int action,int direction) {
    const int order[]={0,3,4,5,1,2};int at=0;for(int i=0;i<6;i++)if(order[i]==action)at=i;
    do {at=(at+6+direction)%6;action=order[at];}while(action==1&&!smb_host_castle_can_enter());
    return action;
}
static void smb_host_castle_menu(SDL_Window* window) {
    if(!smb_host_castle_available())return;
    char path[4096];snprintf(path,sizeof path,"%s",getenv("SMB_SELECTION_ART"));
    char* slash=strrchr(path,'/');char* back=strrchr(path,'\\');if(back&&(!slash||back>slash))slash=back;
    if(!slash)return;strcpy(slash+1,"castle-menu.bin");
    FILE* f=fopen(path,"rb");unsigned header[4];SmbCastleEntry entries[33];
    if(!f||fread(header,4,4,f)!=4||memcmp(header,"SCM2",4)||header[1]!=2048||header[2]!=1024||header[3]!=33){if(f)fclose(f);fprintf(stderr,"SMB CASTLE MENU missing atlas\n");return;}
    if(fread(smb_castle_widths,1,sizeof smb_castle_widths,f)!=sizeof smb_castle_widths||fread(entries,sizeof entries,1,f)!=1){fclose(f);return;}
    smb_gl_menu_begin();GLuint font=smb_select_texture(2048,1024,f);fclose(f);
    f=fopen(getenv("SMB_SELECTION_ART"),"rb");SmbSelectCell cells[33];unsigned css[6];
    if(!f||fread(css,4,6,f)!=6||memcmp(css,"SSC5",4)||fread(cells,sizeof(SmbSelectCell),32,f)!=32){if(f)fclose(f);glDeleteTextures(1,&font);smb_gl_menu_end();return;}
    cells[32]=cells[19];cells[32].character=19;strcpy(cells[32].name,"sheik");
    fseek(f,(long)(960*720*4),SEEK_CUR);GLuint hand=smb_select_texture(512,4096,f);GLuint portraits=smb_select_texture(952,6204,f);fclose(f);smb_gl_menu_end();
    int selected=0,costume=getenv("SMB_PLAYER_COSTUME")?atoi(getenv("SMB_PLAYER_COSTUME")):0,action=0,done=0,changed=0;
    for(int i=0;i<33;i++)if(getenv("MELEE3D_NATIVE_CHARACTER")&&!strcmp(cells[i].name,getenv("MELEE3D_NATIVE_CHARACTER")))selected=i;
    if(costume<0||costume>=(int)cells[selected].costumes)costume=0;
    SDL_GameController* pad=NULL;unsigned blocked=0;unsigned trigger_latch=0;float mx=320,my=410;
    SDL_bool relative=SDL_GetRelativeMouseMode();int cursor=SDL_ShowCursor(SDL_QUERY);
    SDL_SetRelativeMouseMode(SDL_TRUE);SDL_ShowCursor(SDL_DISABLE);
    Uint32 began=SDL_GetTicks();unsigned initial_ticks=smb_host_castle_ticks();int automated=0,previewed=0,select_tested=0;
    int cpu_count,cpu_level;smb_cpu_settings_load(&cpu_count,&cpu_level);
    SmbCastleSession session={.window=window,.font=font,.portraits=portraits,.hand=hand,.entries=entries,.cells=cells,.selected=selected,.costume=costume,.action=action,.mx=mx,.my=my,.cpu_count=cpu_count,.cpu_level=cpu_level,.cursor_clock=SDL_GetPerformanceCounter()};smb_castle_session=&session;
    unsigned automate_draw=180;if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_DRAW_TEST")){unsigned value=(unsigned)atoi(getenv("SMB_CASTLE_DRAW_TEST"));if(value>=180&&value<=6000)automate_draw=value;}
    fprintf(stderr,"SMB CASTLE MENU OPEN music=continue world=live preview_only=1 forms=33\n");
    while(!done){
        if(!smb_host_castle_available()){done=1;break;}
        int ww,wh,dw,dh;SDL_GetWindowSize(window,&ww,&wh);SDL_GL_GetDrawableSize(window,&dw,&dh);
        if(ww<1||wh<1){SDL_Delay(16);continue;}
        float scale=fminf(ww/640.f,wh/480.f),ox=(ww-640*scale)/2,oy=(wh-480*scale)/2;
        if(pad&&!SDL_GameControllerGetAttached(pad)){SDL_GameControllerClose(pad);pad=NULL;session.pad=NULL;}
        if(!pad){int index=smb_controller_choose(0);if(index>=0){pad=SDL_GameControllerOpen(index);blocked=0;for(int b=0;b<SDL_CONTROLLER_BUTTON_MAX;b++)if(SDL_GameControllerGetButton(pad,b))blocked|=1u<<b;session.pad=pad;session.pointer=1;}}
        mx=session.mx;my=session.my;
        int move=0,color=0,choose=0,cancel=0,transform=0;
        if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_FORM_TEST")&&!select_tested&&session.draws>=60){SDL_Event toggle={0};toggle.type=SDL_CONTROLLERBUTTONDOWN;toggle.cbutton.button=SDL_CONTROLLER_BUTTON_RIGHTSTICK;toggle.cbutton.which=-98;SDL_PushEvent(&toggle);select_tested=1;}

        if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_CPU_TEST")&&!select_tested&&session.draws>=90){
            int wanted=atoi(getenv("SMB_CASTLE_CPU_TEST")),level=getenv("SMB_CASTLE_CPU_LEVEL_TEST")?atoi(getenv("SMB_CASTLE_CPU_LEVEL_TEST")):9;
            SDL_Event key={0};key.type=SDL_KEYDOWN;key.key.repeat=0;
            for(int i=0;i<(wanted-cpu_count+4)%4;i++){key.key.keysym.scancode=SDL_SCANCODE_N;SDL_PushEvent(&key);}
            for(int i=0;i<(level-cpu_level+9)%9;i++){key.key.keysym.scancode=SDL_SCANCODE_L;SDL_PushEvent(&key);}
            for(int i=0;i<3;i++){key.key.keysym.scancode=SDL_SCANCODE_DOWN;SDL_PushEvent(&key);}
            key.key.keysym.scancode=SDL_SCANCODE_RETURN;SDL_PushEvent(&key);select_tested=1;
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_SELECT_TEST")&&!select_tested&&session.draws>=60){
            SDL_Event select={0};
            if(getenv("SMB_CASTLE_CLICK_TEST")) {
                session.mx=535;session.my=380;
                select.type=SDL_MOUSEBUTTONDOWN;select.button.button=SDL_BUTTON_LEFT;
            } else {
                select.type=SDL_CONTROLLERBUTTONDOWN;select.cbutton.button=SDL_CONTROLLER_BUTTON_BACK;select.cbutton.which=-99;
            }
            SDL_PushEvent(&select);select_tested=1;
        }
        SDL_Event e;float event_x,event_y;while(smb_castle_next_event(&session,&e,&event_x,&event_y)){
            if(e.type==SDL_QUIT){done=1;cancel=1;SDL_PushEvent(&e);break;}
            if(e.type==SDL_MOUSEMOTION){smb_host_castle_event(&e);mx=session.mx;my=session.my;}
            int click=e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT;
            int physical=pad&&e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad));
            int synthetic=getenv("SMB_SMOKE")&&((getenv("SMB_CASTLE_SELECT_TEST")&&e.cbutton.which==-99)||(getenv("SMB_CASTLE_FORM_TEST")&&e.cbutton.which==-98));
            if(e.type==SDL_CONTROLLERBUTTONUP&&physical)blocked&=~(1u<<e.cbutton.button);
            if(e.type==SDL_CONTROLLERBUTTONDOWN&&(synthetic||(physical&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)))&&!(blocked&(1u<<e.cbutton.button))){
                switch(e.cbutton.button){
                    case SDL_CONTROLLER_BUTTON_A:click=1;break;
                    case SDL_CONTROLLER_BUTTON_B:cancel=1;break;
                    case SDL_CONTROLLER_BUTTON_X:color=1;break;
                    case SDL_CONTROLLER_BUTTON_Y:color=-1;break;
                    case SDL_CONTROLLER_BUTTON_RIGHTSTICK:transform=1;break;
                    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:move=-1;break;
                    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:move=1;break;
                    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:cpu_count=(cpu_count+3)%4;break;
                    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER:cpu_count=(cpu_count+1)%4;break;
                    case SDL_CONTROLLER_BUTTON_DPAD_UP:case SDL_CONTROLLER_BUTTON_DPAD_DOWN:
                        action=smb_castle_next_action(action,e.cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_UP?-1:1);
                        session.mx=action==0?239:535;session.my=action==0?404:action==1?380:action==2?438:action==3?105:action==4?169:218;session.pointer=1;mx=session.mx;my=session.my;break;
                    case SDL_CONTROLLER_BUTTON_BACK:
                        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB CASTLE SELECT pressed unlocked=%d\n",smb_host_castle_can_enter());
                        if(smb_host_castle_can_enter()){action=1;choose=1;}break;
                    default:break;
                }
            }
            if(click){
                int hit=smb_castle_hit(event_x,event_y,cells[selected].costumes);
                if(hit==1)move=-1;else if(hit==2)move=1;else if(hit>=16&&hit<24)costume=hit-16;
                else if(hit==32||hit==33){cpu_count=(cpu_count+4+(hit==32?-1:1))%4;action=3;}
                else if(hit==34||hit==35){cpu_level=(cpu_level-1+9+(hit==34?-1:1))%9+1;action=4;}
                else if(hit>=40&&hit<=43){action=hit==43?5:hit-40;choose=1;}
            }
            if(e.type==SDL_KEYDOWN&&!e.key.repeat){switch(e.key.keysym.scancode){
                case SDL_SCANCODE_LEFT:move=-1;break;case SDL_SCANCODE_RIGHT:move=1;break;
                case SDL_SCANCODE_UP:action=smb_castle_next_action(action,-1);break;case SDL_SCANCODE_DOWN:action=smb_castle_next_action(action,1);break;
                case SDL_SCANCODE_N:cpu_count=(cpu_count+((e.key.keysym.mod&KMOD_SHIFT)?3:1))%4;break;
                case SDL_SCANCODE_L:cpu_level=(cpu_level-1+((e.key.keysym.mod&KMOD_SHIFT)?8:1))%9+1;break;
                case SDL_SCANCODE_X:color=1;break;case SDL_SCANCODE_Y:color=-1;break;case SDL_SCANCODE_Z:transform=1;break;
                case SDL_SCANCODE_F6:if(smb_host_castle_can_enter()){action=1;choose=1;}break;
                case SDL_SCANCODE_RETURN:case SDL_SCANCODE_SPACE:choose=1;break;case SDL_SCANCODE_ESCAPE:cancel=1;break;default:break;
            }}
        }
        if(pad&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)){
            unsigned triggers=(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERLEFT)>16000?1:0)|(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT)>16000?2:0);
            unsigned edges=triggers&~trigger_latch;trigger_latch=triggers;
            if(edges&1)cpu_level=(cpu_level+7)%9+1;if(edges&2)cpu_level=cpu_level%9+1;
        }
        if(transform&&(selected==19||selected==32)){selected=selected==19?32:19;if(costume>=(int)cells[selected].costumes)costume=0;fprintf(stderr,"SMB CASTLE FORM preview=%s costume=%d confirmed=0\n",cells[selected].name,costume);}
        if(move){selected=(selected+33+move)%33;costume=0;}if(color)costume=(costume+(int)cells[selected].costumes+color)%cells[selected].costumes;
        if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_PREVIEW_TEST")&&!previewed&&session.draws>=30){
            const char* name=getenv("SMB_SWITCH_TEST_NAME");if(name&&!getenv("SMB_CASTLE_FORM_TEST"))for(int i=0;i<33;i++)if(!strcmp(name,cells[i].name))selected=i;
            costume=getenv("SMB_SWITCH_TEST_COSTUME")?atoi(getenv("SMB_SWITCH_TEST_COSTUME")):0;
            if(costume<0||costume>=(int)cells[selected].costumes)costume=0;
            fprintf(stderr,"SMB CASTLE PREVIEW fighter=%s costume=%d live_fighter=%s live_costume=%s confirmed=0\n",cells[selected].name,costume,getenv("MELEE3D_NATIVE_CHARACTER"),getenv("SMB_PLAYER_COSTUME")?:"0");previewed=1;
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_AUTOMATE")&&!automated&&session.draws>=automate_draw){
            const char* name=getenv("SMB_SWITCH_TEST_NAME");if(name&&!getenv("SMB_CASTLE_FORM_TEST"))for(int i=0;i<33;i++)if(!strcmp(name,cells[i].name))selected=i;
            costume=getenv("SMB_SWITCH_TEST_COSTUME")?atoi(getenv("SMB_SWITCH_TEST_COSTUME")):0;
            action=atoi(getenv("SMB_CASTLE_AUTOMATE"));choose=1;automated=1;
            if(costume<0||costume>=(int)cells[selected].costumes)costume=0;
        }
        if(action==1&&!smb_host_castle_can_enter()){
            if(choose)fprintf(stderr,"SMB CASTLE PORTAL DISABLED required=%d\n",smb_host_castle_requirement());
            action=2;if(automated)choose=1;else choose=0;
        }
        if(cancel)done=1;
        else if(choose){if(action==0){changed=smb_host_change_character(cells[selected].character,costume,cells[selected].name)==0;done=changed;}
            else if(action==1){int result=smb_host_castle_enter();if(!result)done=1;else {fprintf(stderr,"SMB CASTLE LIGHT locked required=%d\n",smb_host_castle_requirement());if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_AUTOMATE"))done=1;}}
            else if(action==3)cpu_count=(cpu_count+1)%4;
            else if(action==4)cpu_level=cpu_level%9+1;
            else if(action==5){int result=smb_host_cpu_settings(cpu_count,cpu_level);fprintf(stderr,"SMB CASTLE CPU APPLY count=%d level=%d result=%d\n",cpu_count,cpu_level,result);session.cpu_error=result<0?result:0;if(result>=0)done=1;}
            else done=1;}
        session.selected=selected;session.costume=costume;session.action=action;session.cpu_count=cpu_count;session.cpu_level=cpu_level;
        if(!done)produce_one_frame();
        if(getenv("SMB_SMOKE")&&session.draws>automate_draw+1800){fprintf(stderr,"SMB HOST FAIL castle menu timeout\n");done=1;}
    }
    smb_castle_session=NULL;
    fprintf(stderr,"SMB CASTLE MENU CLOSE changed=%d draws=%u music_ms=%u world_ticks=%u\n",changed,session.draws,SDL_GetTicks()-began,smb_host_castle_ticks()-initial_ticks);
    if(pad)SDL_GameControllerClose(pad);SDL_SetRelativeMouseMode(relative);SDL_ShowCursor(cursor);
    smb_gl_menu_begin();glDeleteTextures(1,&font);glDeleteTextures(1,&portraits);glDeleteTextures(1,&hand);smb_gl_menu_end();
}
