/* Castle-floor fighter room, composited over the normally running world. */
int smb_host_castle_available(void);
int smb_host_castle_requirement(void);
int smb_host_castle_enter(void);
int smb_host_castle_can_enter(void);
void smb_host_castle_consume_start(void);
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
    int capture=(event->type==SDL_KEYDOWN&&!event->key.repeat)||event->type==SDL_CONTROLLERBUTTONDOWN||event->type==SDL_CONTROLLERBUTTONUP||event->type==SDL_MOUSEBUTTONDOWN||event->type==SDL_MOUSEWHEEL;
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
static float smb_castle_alt_start(unsigned count){return 239-(count*35.f+(count-1)*6.f)*.5f;}
static int smb_castle_hit(float x,float y,unsigned costumes) {
    if(y>=119&&y<317){if(x>=66&&x<165)return 1;if(x>=313&&x<412)return 2;}
    float first=smb_castle_alt_start(costumes);
    if(y>=332&&y<=381)for(unsigned k=0;k<costumes;k++)if(x>=first+k*41&&x<first+k*41+35)return 16+k;
    if(smb_select_inside(x,y,452,121,152,32))return x<528?32:33;
    if(smb_select_inside(x,y,452,187,152,32))return x<528?34:35;
    if(smb_select_inside(x,y,448,233,160,31))return 43;
    if(smb_select_inside(x,y,50,395,378,34))return 40;
    if(smb_select_inside(x,y,437,297,181,132)&&smb_host_castle_can_enter())return 41;
    if(smb_select_inside(x,y,488,20,130,30))return 42;
    return 0;
}
/* A cut-corner panel with a beveled edge. The scene remains visible behind it. */
static void smb_castle_plate(float x,float y,float w,float h,int active,int red) {
    for(int pass=0;pass<2;pass++){
        float l=x+pass,t=y+pass,r=x+w-pass,b=y+h-pass,cut=h<22?3:8;
        glDisable(GL_TEXTURE_2D);glBegin(GL_POLYGON);
        if(!pass)glColor4f(active?1:.35f,active?.8f:.45f,active?.3f:.62f,1);
        else if(red)glColor4f(.93f,.16f,.26f,1);
        else glColor4f(.15f,.21f,.33f,.97f);
        glVertex2f(l,t+cut);glVertex2f(l+cut,t);glVertex2f(r,t);
        if(pass){
            if(red)glColor4f(.50f,.015f,.1f,1);
            else glColor4f(.028f,.044f,.094f,.97f);
        }
        glVertex2f(r,b-cut);glVertex2f(r-cut,b);glVertex2f(l,b);
        glEnd();
    }
}
static void smb_castle_title(GLuint font,const char* text,float x,float y,float height){
    glPushMatrix();glTranslatef(x+height*.06f,y,0);
    GLfloat tilt[16]={1,0,0,0,-.15f,1,0,0,0,0,1,0,0,0,0,1};
    glMultMatrixf(tilt);smb_castle_bold(font,text,0,0,height,1);glPopMatrix();
}
static void smb_castle_key(GLuint font,const char* label,float x,float y,float w){
    smb_select_round_gradient(x,y,w,16,3,.42f,.51f,.67f);
    smb_select_round_gradient(x+1,y+1,w-2,14,2,.17f,.24f,.36f);
    smb_castle_bold(font,label,x+w*.5f,y+3.2f,10,1);
}
static void smb_castle_arrow(float x,float y,int right,float size){
    float d=right?size:-size;
    glDisable(GL_TEXTURE_2D);glColor4f(1,.81f,.35f,1);glBegin(GL_TRIANGLES);
    for(int i=-1;i<=1;i+=2){
        glVertex2f(x+d*.6f,y);glVertex2f(x+.15f*d,y);glVertex2f(x-d*.5f,y+i*size);
    }
    glEnd();
}


static void smb_castle_slashes(float x,float y,float h,float pixel){
    /* Feather both diagonal edges in drawable pixels, even without MSAA.
     * Keep the center of each stripe opaque and the space between them clear. */
    float edge=fminf(.62f*pixel,h*.06f),width=h*.23f;
    float stops[]={-edge,edge,width-edge,width+edge};
    glDisable(GL_TEXTURE_2D);
    for(int i=0;i<3;i++,x+=h*.36f){
        glBegin(GL_QUAD_STRIP);
        for(int k=0;k<4;k++){
            glColor4f(.54f+i*.23f,.07f+i*.06f,.19f+i*.05f,k==0||k==3?0:1);
            glVertex2f(x+stops[k]+h*.27f,y);
            glVertex2f(x+stops[k],y+h);
        }
        glEnd();
    }
}
static void smb_castle_section(GLuint font,const char* name,float y,float pixel){
    /* Follow the bevel of the parent panel, right up to its top edge. */
    glDisable(GL_TEXTURE_2D);glBegin(GL_POLYGON);
    glColor4f(.16f,.21f,.32f,1);
    glVertex2f(438,y+9);glVertex2f(446,y+1);glVertex2f(617,y+1);
    glColor4f(.042f,.065f,.135f,1);
    glVertex2f(617,y+30);glVertex2f(438,y+30);
    glEnd();
    smb_castle_slashes(449,y+10,11,pixel);
    smb_castle_title(font,name,533,y+8,16);
    smb_select_rect(438,y+29,179,1,.5f,.57f,.73f,.5f);
    smb_select_rect(438,y+29,28,1,.86f,.18f,.28f,1);
}
static void smb_castle_fighter_backdrop(void){
    /* Navy field with a reflected burgundy edge below the player banner. */
    glDisable(GL_TEXTURE_2D);glBegin(GL_QUADS);
    glColor4f(.23f,.103f,.192f,1);glVertex2f(51,110);
    glColor4f(.13f,.195f,.34f,1);glVertex2f(427,110);
    glColor4f(.115f,.16f,.288f,1);
    glVertex2f(427,182);glVertex2f(51,182);
    glVertex2f(51,182);glVertex2f(427,182);
    glColor4f(.021f,.033f,.09f,1);
    glVertex2f(427,318);glVertex2f(51,318);
    glEnd();
    glBegin(GL_LINES);
    for(int i=1;i<=13;i++){
        float d=i*12;
        glColor4f(.85f,.23f,.34f,.31f-i*.02f);
        glVertex2f(51,114+d);glVertex2f(51+d,114);
        glVertex2f(427-d,318);glVertex2f(427,318-d);
    }
    glEnd();
    glBegin(GL_POLYGON);
    glColor4f(.59f,.085f,.20f,1);
    glVertex2f(51,71);glVertex2f(59,63);glVertex2f(427,63);
    glColor4f(.275f,.025f,.103f,1);
    glVertex2f(427,105);glVertex2f(419,113);glVertex2f(51,113);
    glEnd();
    smb_select_rect(51,113,369,1,.81f,.22f,.32f,.84f);
}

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
    smb_select_rect(-ex,-ey,640+2*ex,480+2*ey,.015f,.03f,.086f,.6f);
    GLuint font=menu->font;
    int pad=menu->pad!=NULL,action=menu->action,unlocked=smb_host_castle_can_enter();
    unsigned count=menu->cells[menu->selected].costumes;
    int hover=smb_castle_hit(menu->mx,menu->my,count);
    float pixel=(640+2*ex)/dw;
    smb_castle_slashes(52,21,22,pixel);
    smb_castle_slashes(400,21,22,pixel);
    smb_castle_title(font,"CASTLE FIGHTER ROOM",239,18,30);
    smb_castle_plate(488,20,130,30,action==2||hover==42,0);
    smb_castle_key(font,pad?"B":"ESC",496,27,30);
    smb_castle_bold(font,"BACK TO GAME",568,29,12,1);

    smb_castle_plate(50,62,378,323,0,0);
    smb_castle_fighter_backdrop();
    unsigned emblem=menu->entries[menu->selected].emblem;
    smb_select_sprite(font,72,69,49,41,1024+(emblem%6)*96+.5f,(emblem/6)*80+.5f,95,79,2048,1024);
    const char* brands[]={"F-ZERO","DONKEY KONG","STAR FOX","GAME AND WATCH","ICE CLIMBERS","KIRBY","SUPER MARIO","METROID","MOTHER","POKEMON","SUPER SMASH BROS","NINTENDO","YOSHI","THE LEGEND OF ZELDA","NINTENDO","NINTENDO","NINTENDO","SONIC THE HEDGEHOG"};
    smb_castle_title(font,menu->entries[menu->selected].name,239,68,23);
    smb_castle_text(font,brands[emblem<18?emblem:11],239,96,10,1);
    char value[48];
    int cell=menu->selected==SMB_SHEIK_ROW?SMB_ZELDA_CELL:menu->selected;
    snprintf(value,sizeof value,"%02d / 32",cell+1);
    smb_castle_text(font,value,385,84,11,1);
    glDisable(GL_TEXTURE_2D);glColor4f(.57f,.72f,1,.105f);smb_select_emblem(239,215,97);
    smb_select_portrait(menu->portraits,167.4f,119,143.2f,198,menu->costume,menu->selected);
    for(int side=0;side<2;side++){
        int x=side?367:111;
        if(hover==1+side)smb_select_round_gradient(x-17,196,34,40,6,.41f,.33f,.16f);
        smb_castle_arrow(x,216,side,13);
    }
    smb_select_rect(51,318,376,1,.65f,.13f,.23f,.9f);
    float first=smb_castle_alt_start(count);
    for(unsigned k=0;k<count;k++){
        float x=first+k*41;
        int selected=k==(unsigned)menu->costume;
        if(selected)smb_select_round_gradient(x-2,330,39,52.4f,3,1,.8f,.26f);
        smb_select_rect(x,332,35,48.4f,.12f,.16f,.25f,1);
        smb_select_portrait(menu->portraits,x,332,35,48.4f,k,menu->selected);
        if(!selected)smb_select_hover(menu->mx,menu->my,x,332,35,48.4f,3,.2f);
    }
    smb_castle_plate(50,395,378,34,action==0||hover==40,1);
    smb_castle_key(font,pad?"A / START":"ENTER",65,404,pad?66:44);
    smb_castle_title(font,"CONFIRM FIGHTER",239,402,20);
    for(int i=0;i<3;i++)smb_castle_arrow(382+i*10,412,1,7);

    smb_castle_plate(437,62,181,223,0,0);
    smb_castle_section(font,"CPU OPPONENTS",62,pixel);
    for(int i=0;i<2;i++){
        int y=99+i*66;
        smb_castle_key(font,pad?(i?"LT / RT":"LB / RB"):(i?"L":"N"),453,y,48);
        smb_castle_bold(font,i?"CPU LEVEL":"CPU LIMIT",512,y+2,13,0);
        smb_castle_plate(452,y+22,152,32,action==3+i||hover==32+2*i||hover==33+2*i,0);
        snprintf(value,sizeof value,"%d",i?menu->cpu_level:menu->cpu_count);
        smb_castle_bold(font,!i&&!menu->cpu_count?"OFF":value,528,y+29,19,1);
        smb_castle_arrow(467,y+38,0,7);smb_castle_arrow(589,y+38,1,7);
        int n=i?9:4,pos=i?menu->cpu_level-1:menu->cpu_count;
        for(int k=0;k<n;k++)
            smb_select_rect(528-4*n+k*8+1,y+49,6,1.5f,1,.8f,.26f,k==pos?1:.22f);
    }
    smb_castle_plate(448,233,160,31,action==5||hover==43,action==5||hover==43);
    smb_castle_title(font,"APPLY CPUS",528,241,15);
    if(menu->cpu_error)smb_castle_bold(font,menu->cpu_error==-2?"HOST IN OTHER AREA":"COULD NOT APPLY",528,268,10,1);

    smb_castle_plate(437,297,181,132,action==1||hover==41,0);
    smb_castle_section(font,"CASTLE PORTAL",297,pixel);
    /* Preserve the visible bounds of the previous 17-unit radius star. */
    smb_select_sprite(font,457,338,32,31,1664,16,128,128,2048,1024);
    smb_castle_bold(font,"SUNLIGHT TOWER",548,338,14,1);
    snprintf(value,sizeof value,"%d STARS REQUIRED",smb_host_castle_requirement());
    smb_castle_text(font,unlocked?"AVAILABLE":value,548,360,10,1);
    smb_castle_plate(448,384,160,32,action==1||hover==41,unlocked);
    smb_castle_bold(font,unlocked?(pad?"VIEW   /   ENTER":"F6   /   ENTER"):"LOCKED",528,393,14,1);

    int form=cell==SMB_ZELDA_CELL;
    smb_select_rect(50,439,568,31,.025f,.043f,.088f,.91f);
    const char* hints[]={pad?"D-PAD":"ARROWS","X / Y",pad?"STICK":"WHEEL",pad?"RS":"Z"};
    const char* labels[]={"FIGHTER","COLOR",pad?"CURSOR":"SCROLL","SWITCH FORM"};
    for(int i=0;i<(form?4:3);i++){
        int x=form?65+i*134:100+i*170;
        smb_castle_key(font,hints[i],x,446,48);
        smb_castle_bold(font,labels[i],x+54,449,11,0);
    }


    if(menu->pointer){glPushMatrix();glScalef(.6666667f,.6666667f,1);smb_select_hand(menu->hand,menu->mx*1.5f,menu->my*1.5f,1,1);glPopMatrix();}
    if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_CAPTURE")&&menu->draws==(getenv("SMB_CASTLE_FORM_TEST")?130:getenv("SMB_CASTLE_PREVIEW_TEST")?35:5)){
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
    cells[SMB_SHEIK_ROW]=cells[SMB_ZELDA_CELL];cells[SMB_SHEIK_ROW].character=19;strcpy(cells[SMB_SHEIK_ROW].name,"sheik");
    fseek(f,(long)(960*720*4),SEEK_CUR);GLuint hand=smb_select_texture(512,4096,f);GLuint portraits=smb_select_texture(952,6204,f);fclose(f);smb_gl_menu_end();
    int cell=0,sheik=0,form_costume=smb_player_form_costume;
    int costume=getenv("SMB_PLAYER_COSTUME")?atoi(getenv("SMB_PLAYER_COSTUME")):0,action=0,done=0,changed=0;
    smb_select_named(cells,getenv("MELEE3D_NATIVE_CHARACTER"),&cell,&sheik);
    if(cell!=SMB_ZELDA_CELL)sheik=smb_player_sheik;
    int selected=smb_select_row(cell,sheik);
    if(costume<0||costume>=(int)cells[selected].costumes)costume=0;
    SDL_GameController* pad=NULL;unsigned blocked=0;unsigned trigger_latch=0;float mx=354,my=398;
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
        if(pad&&!SDL_GameControllerGetAttached(pad)){SDL_GameControllerClose(pad);pad=NULL;session.pad=NULL;}
        if(!pad){int index=smb_controller_choose(0);if(index>=0){pad=SDL_GameControllerOpen(index);blocked=0;for(int b=0;b<SDL_CONTROLLER_BUTTON_MAX;b++)if(SDL_GameControllerGetButton(pad,b))blocked|=1u<<b;session.pad=pad;session.pointer=1;}}
        mx=session.mx;my=session.my;
        int move=0,color=0,choose=0,cancel=0,transform=0,confirm_fighter=0;
        if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_FORM_TEST")&&select_tested<3&&session.draws>=60u+25u*select_tested){
            const Uint8 buttons[]={SDL_CONTROLLER_BUTTON_RIGHTSTICK,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,SDL_CONTROLLER_BUTTON_DPAD_LEFT};
            SDL_Event press={0};press.type=SDL_CONTROLLERBUTTONDOWN;press.cbutton.which=-98;
            press.cbutton.button=buttons[select_tested++];SDL_PushEvent(&press);
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_START_TEST")&&!automated&&session.draws>=150){
            /* Confirm the fighter even with the portal focused. */
            action=1;session.mx=535;session.my=380;
            SDL_Event start={0};start.type=SDL_CONTROLLERBUTTONDOWN;
            start.cbutton.which=-97;start.cbutton.button=SDL_CONTROLLER_BUTTON_START;
            SDL_PushEvent(&start);automated=1;
        }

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
            int synthetic=getenv("SMB_SMOKE")&&((getenv("SMB_CASTLE_SELECT_TEST")&&e.cbutton.which==-99)||(getenv("SMB_CASTLE_FORM_TEST")&&e.cbutton.which==-98)||(getenv("SMB_CASTLE_START_TEST")&&e.cbutton.which==-97));
            if(e.type==SDL_CONTROLLERBUTTONUP&&physical)blocked&=~(1u<<e.cbutton.button);
            if(e.type==SDL_CONTROLLERBUTTONDOWN&&(synthetic||(physical&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)))&&!(blocked&(1u<<e.cbutton.button))){
                switch(e.cbutton.button){
                    case SDL_CONTROLLER_BUTTON_A:click=1;break;
                    case SDL_CONTROLLER_BUTTON_START:smb_host_castle_consume_start();confirm_fighter=1;break;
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
                        session.mx=action==0?354:action==2?602:586;session.my=action==0?398:action==1?400:action==2?35:action==3?137:action==4?203:248;session.pointer=1;mx=session.mx;my=session.my;break;
                    case SDL_CONTROLLER_BUTTON_BACK:
                        if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB CASTLE SELECT pressed unlocked=%d\n",smb_host_castle_can_enter());
                        if(smb_host_castle_can_enter()){action=1;choose=1;}break;
                    default:break;
                }
            }
            if(e.type==SDL_MOUSEWHEEL&&e.wheel.y){
                int dir=(e.wheel.y>0?-1:1)*(e.wheel.direction==SDL_MOUSEWHEEL_FLIPPED?-1:1);
                int hit=smb_castle_hit(event_x,event_y,cells[selected].costumes);
                if(hit==32||hit==33)cpu_count=(cpu_count+4+dir)%4;
                else if(hit==34||hit==35)cpu_level=(cpu_level-1+9+dir)%9+1;
                else if(smb_select_inside(event_x,event_y,50,320,378,65))color=dir;
                else if(smb_select_inside(event_x,event_y,50,62,378,258))move=dir;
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
            for(int side=0;side<2;side++){
                int value=SDL_GameControllerGetAxis(pad,side?SDL_CONTROLLER_AXIS_TRIGGERRIGHT:SDL_CONTROLLER_AXIS_TRIGGERLEFT);
                unsigned bit=1u<<side;
                if(value<=2048)trigger_latch&=~bit;
                else if(value>=4096&&!(trigger_latch&bit)){
                    trigger_latch|=bit;
                    cpu_level=(cpu_level+(side?0:7))%9+1;
                }
            }
        }else trigger_latch=0;
        if(transform&&cell==SMB_ZELDA_CELL){
            sheik=!sheik;
            selected=smb_select_row(cell,sheik);
            fprintf(stderr,"SMB CASTLE FORM preview=%s costume=%d confirmed=0\n",cells[selected].name,costume);
        }
        if(move){
            smb_select_pick(&cell,(cell+32+move)%32,&costume,&form_costume);
            selected=smb_select_row(cell,sheik);
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB CASTLE BROWSE cell=%d fighter=%s costume=%d\n",cell,cells[selected].name,costume);
        }
        if(color)smb_select_costume(&costume,cells[selected].costumes,color);
        if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_PREVIEW_TEST")&&!previewed&&session.draws>=30){
            if(!getenv("SMB_CASTLE_FORM_TEST"))smb_select_named(cells,getenv("SMB_SWITCH_TEST_NAME"),&cell,&sheik);
            selected=smb_select_row(cell,sheik);
            costume=getenv("SMB_SWITCH_TEST_COSTUME")?atoi(getenv("SMB_SWITCH_TEST_COSTUME")):0;
            if(costume<0||costume>=(int)cells[selected].costumes)costume=0;
            fprintf(stderr,"SMB CASTLE PREVIEW fighter=%s costume=%d live_fighter=%s live_costume=%s confirmed=0\n",cells[selected].name,costume,getenv("MELEE3D_NATIVE_CHARACTER"),getenv("SMB_PLAYER_COSTUME")?:"0");previewed=1;
        }
        if(getenv("SMB_SMOKE")&&getenv("SMB_CASTLE_AUTOMATE")&&!automated&&session.draws>=automate_draw){
            if(!getenv("SMB_CASTLE_FORM_TEST")){
                smb_select_named(cells,getenv("SMB_SWITCH_TEST_NAME"),&cell,&sheik);
                selected=smb_select_row(cell,sheik);
                costume=getenv("SMB_SWITCH_TEST_COSTUME")?atoi(getenv("SMB_SWITCH_TEST_COSTUME")):0;
            }
            action=atoi(getenv("SMB_CASTLE_AUTOMATE"));choose=1;automated=1;
            if(costume<0||costume>=(int)cells[selected].costumes)costume=0;
        }
        if(confirm_fighter){action=0;choose=1;}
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
    smb_player_sheik=sheik;
    smb_player_form_costume=cell==SMB_ZELDA_CELL?costume:form_costume;
    smb_castle_session=NULL;
    fprintf(stderr,"SMB CASTLE MENU CLOSE changed=%d draws=%u music_ms=%u world_ticks=%u\n",changed,session.draws,SDL_GetTicks()-began,smb_host_castle_ticks()-initial_ticks);
    if(pad)SDL_GameControllerClose(pad);
    if(!relative)smb_select_release_pointer(window,session.mx,session.my,640,480);
    SDL_SetRelativeMouseMode(relative);SDL_ShowCursor(cursor);
    smb_gl_menu_begin();glDeleteTextures(1,&font);glDeleteTextures(1,&portraits);glDeleteTextures(1,&hand);smb_gl_menu_end();
}
