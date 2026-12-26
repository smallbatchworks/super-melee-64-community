/* The local battle room reuses the installed fighter, outfit and title atlases. */
extern int royale_port(SDL_JoystickID,int);
extern int royale_local_available(void);
extern void royale_adventure_start(unsigned,unsigned,int,int);
extern void royale_release_ports(void);
static GLuint rfont,rpreview,rarenas,ritems,r_lineup;
/* Keep one compact strip for the lineup and rematches. No disk reads,
 * texture readback, or full character atlas during gameplay. */
static void r_pack_lineup(void){
    if(!smb_portrait_pixels)return;
    unsigned char* strip=calloc(8*136*188,4);
    if(!strip)return;
    for(int n=0;n<8;n++)if(r_roster()&(1u<<n)){
        const RoyaleFighter* p=&royale.p[n];
        int row=smb_select_row(p->cell,p->form);
        for(int y=0;y<188;y++)
            memcpy(strip+4*(y*1088+n*136),smb_portrait_pixels+4*((row*188+y)*952+136*p->costume),136*4);
    }
    if(!r_lineup)glGenTextures(1,&r_lineup);
    glBindTexture(GL_TEXTURE_2D,r_lineup);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,1088,188,0,GL_RGBA,GL_UNSIGNED_BYTE,strip);
    free(strip);
}
static unsigned r_rows;
static SmbCastleEntry rnames[33];
static int r_font(void){
    if(rfont)return 1;
    char path[4096];snprintf(path,sizeof path,"%s",getenv("SMB_SELECTION_ART")?:"");
    char* slash=strrchr(path,'/'),*back=strrchr(path,'\\');
    if(back&&(!slash||back>slash))slash=back;
    if(!slash||slash-path>4060)return 0;
    strcpy(slash+1,"castle-menu.bin");FILE* f=fopen(path,"rb");unsigned h[4];
    if(!f)return 0;
    if(fread(h,4,4,f)!=4||memcmp(h,"SCM2",4)||h[1]!=2048||h[2]!=1024||h[3]!=33||
        fread(smb_castle_widths,sizeof smb_castle_widths,1,f)!=1||fread(rnames,sizeof rnames,1,f)!=1){fclose(f);return 0;}
    rfont=smb_select_texture(2048,1024,f);fclose(f);
    strcpy(slash+1,"royale-icons.bin");f=fopen(path,"rb");
    if(f){
        if(!fseek(f,0,SEEK_END)&&ftell(f)==512*320*4){
            rewind(f);ritems=smb_select_texture(512,320,f);
        }
        fclose(f);
    }
    /* Generated from the stage screenshots. Keep procedural art as a fallback. */
    strcpy(slash+1,"royale-arenas.bin");f=fopen(path,"rb");
    if(f){
        if(!fseek(f,0,SEEK_END)&&ftell(f)==6*512*512*4){
            rewind(f);rarenas=smb_select_texture(512,3072,f);
        }
        fclose(f);
    }
    strcpy(slash+1,"royale-previews.bin");f=fopen(path,"rb");
    if(f){
        if(!fseek(f,0,SEEK_END)){
            long size=ftell(f);
            rewind(f);
            if(fread(h,4,4,f)==4&&!memcmp(h,"SMR1",4)&&h[1]==320&&h[2]==180&&(h[3]==18||h[3]==19)&&size==16+320*180*h[3]*4){
                r_rows=h[3];rpreview=smb_select_texture(320,180*r_rows,f);
            }
        }
        fclose(f);
    }
    return 1;
}
static void r_assign(SmbSelectCell* cells,RoyaleFighter* p,int cell,int form,unsigned outfit){
    int row=smb_select_row(cell,form);
    p->character=cells[row].character;p->costume=outfit%cells[row].costumes;p->cell=cell;p->form=form;
    snprintf(p->name,sizeof p->name,"%s",smb_fighter_label(rnames[row].name));
}
/* Draw from fighter rows, then reserve the shared Zelda/Sheik tile.
 * A token may use either portrait, but a shuffle cannot stack both. */
static void r_random_fighter(SmbSelectCell* cells,int seat,unsigned* used){
    unsigned row,cell;
    do{
        row=royale_random()%(SMB_SHEIK_ROW+1);
        cell=row==SMB_SHEIK_ROW?SMB_ZELDA_CELL:row;
    }while(*used&(1u<<cell));
    *used|=1u<<cell;
    r_assign(cells,&royale.p[seat],cell,row==SMB_SHEIK_ROW,0);
    if(getenv("SMB_SMOKE")&&cell==SMB_ZELDA_CELL)
        fprintf(stderr,"SMB RANDOM FORM seat=%d fighter=%s id=%u\n",seat,royale.p[seat].name,royale.p[seat].character);
}
static int r_show_sheik(int focus){
    unsigned active=r_roster();
    if((active&(1u<<focus))&&royale.p[focus].cell==SMB_ZELDA_CELL)return royale.p[focus].form;
    for(unsigned n=0;n<8;n++)if((active&(1u<<n))&&royale.p[n].cell==SMB_ZELDA_CELL&&royale.p[n].form)return 1;
    return 0;
}
static void r_init(SmbSelectCell* cells,int pick,int form,int outfit,SDL_GameController* pad){
    if(!royale.level){
        royale.people|=1;royale.items=1;royale.frequency=R_FREQ_MEDIUM;royale.item_mask=R_ALL;royale.level=5;royale.stocks=1;
        royale.rng=(unsigned)SDL_GetPerformanceCounter()|1;
        if(getenv("SMB_SMOKE")&&getenv("SMB_R_SEED"))royale.rng=strtoul(getenv("SMB_R_SEED"),NULL,10)|1u;
        unsigned used=1u<<pick;
        for(int i=1;i<8;i++)r_random_fighter(cells,i,&used);
        r_assign(cells,&royale.p[0],pick,form,outfit);
    }
    if(pad)royale_port(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)),1);
}
static const char* r_maps[]={
    "BOB-OMB BATTLEFIELD","WHOMP'S FORTRESS","JOLLY ROGER BAY","COOL, COOL MOUNTAIN","BIG BOO'S HAUNT",
    "HAZY MAZE CAVE","LETHAL LAVA LAND","SHIFTING SAND LAND","DIRE, DIRE DOCKS","SNOWMAN'S LAND",
    "WET-DRY WORLD","TALL, TALL MOUNTAIN","TINY-HUGE ISLAND","TICK TOCK CLOCK","RAINBOW RIDE",
    "DARK WORLD","FIRE SEA","IN THE SKY","CASTLE GROUNDS"
};
static const char* r_style[]={"COURSE ROYALE","ARENA SMASH","BOWSER DUOS"};
static void r_team_caption(char* line,size_t size){
    unsigned count=r_roster_size();
    snprintf(line,size,count%2?"%u DUOS   +   1 SOLO":"%u TEAMS OF TWO",count/2);
}
static void r_boss_caption(char* line,size_t size){
    if(royale.mode==R_DUOS&&r_roster_size()==8)snprintf(line,size,"FINAL 2 TEAMS");
    else snprintf(line,size,"FINAL %u FIGHTERS",r_boss_threshold());
}
static const float port_color[8][3]={
    {.91f,.14f,.22f},{.15f,.44f,1},{1,.71f,.10f},{.09f,.77f,.38f},
    {.73f,.32f,.88f},{.05f,.75f,.86f},{1,.31f,.64f},{.83f,.87f,.98f}
};
static void r_bar(int seat,float x,float y,float w,float h,float power){
    const float* c=port_color[seat];
    smb_select_rect(x,y,w,h,c[0]*power,c[1]*power,c[2]*power,1);
}
static void r_label(const char* text,float x,float y,float h,float width) {
    float tw=smb_castle_text_width(text,h,0);
    float s=tw>width?width/tw:1;
    glPushMatrix();glTranslatef(x,y,0);glScalef(s,1,1);smb_castle_bold(rfont,text,0,0,h,1);glPopMatrix();
}
/* Shared selector styling. Keep the hit rectangles and the character artwork
 * independent from the accents, key legends and focus treatment. */
enum { U_NAVY, U_WINE, U_TIDE, U_EMBER };
static void ui_stripes(float x,float y,float h,float width,float alpha){
    for(int i=0;i<3;i++)
        smb_soft_bar(x+i*width*1.55f+h*.32f,y,width,h,h*.32f,1,1,1,alpha*(.55f+.22f*i),1,smb_ui_pixel);
}
static void ui_panel(int theme,float x,float y,float w,float h,int lit,int focus){
    if(focus)smb_mode_plate(theme,x-2,y-2,w+4,h+4,1,1);
    smb_mode_plate(theme,x,y,w,h,focus,lit);
    glDisable(GL_TEXTURE_2D);glBegin(GL_QUADS);
    glColor4f(1,1,1,focus?.16f:lit?.095f:.052f);
    glVertex2f(x+9,y+1);glVertex2f(x+w-1,y+1);
    glVertex2f(x+w-1,y+h*.33f);glVertex2f(x+1,y+h*.54f);
    glEnd();
    if(focus)smb_select_rect(x+9,y+1,w-11,1,1,.93f,.63f,.94f);
}
static void ui_key(const char* text,float cx,float cy,float w){
    if(prompt_icon(rfont,text,cx,cy,w,20))return;
    smb_select_round_gradient(cx-w*.5f,cy-9,w,18,3,.62f,.74f,.9f);
    smb_select_round_gradient(cx-w*.5f+1,cy-8,w-2,16,2,.105f,.135f,.225f);
    r_label(text,cx,cy-6.5f,12.5f,w-5);
}
static void ui_guide(const char* key,const char* text,float cx,float y,float limit){
    float kw=fmaxf(26,smb_castle_text_width(key,12,0)+12);
    float tw=fminf(limit-kw-7,smb_castle_text_width(text,14,0));
    ui_key(key,cx-(tw+7)*.5f,y,kw);
    r_label(text,cx+(kw+7)*.5f,y-7,14,tw);
}
static void result_guide(const char* key,const char* text,float cx,float y,float width){
    float tw=fminf(width-46,smb_castle_text_width(text,22,0));
    prompt_icon(rfont,key,cx-tw*.5f-6,y,32,30);
    r_label(text,cx+19,y-11,22,tw);
}
static void ui_switch(float x,const char* title,int keys,int theme,int focus){
    smb_mode_plate(theme,x,13,101,56,focus,1);
    r_label(title,x+50.5f,19,19,85);
    ui_key(keys?"F2":"LS",x+50.5f,53,30);
}
static void ui_launch(float x,float y,float w,const char* label,const char* key,int enabled,int hover){
    int theme=enabled?U_NAVY:U_WINE;
    ui_panel(theme,x,y,w,46,enabled,enabled&&hover);
    if(enabled){
        smb_select_rect(x+9,y,w-10,1.5f,1,.69f,.36f,.96f);
        ui_stripes(x+112,y+3,40,9,.14f);
        ui_stripes(x+w-164,y+3,40,9,.14f);
        ui_key(key,x+58,y+23,84);
        for(int i=0;i<3;i++)smb_castle_arrow(x+w-75+i*17,y+23,1,12);
    }
    smb_castle_title(rfont,label,x+w*.5f,y+6,32);
}
static void ui_meter(float x,float y,int count,int max){
    for(int k=0;k<max;k++){
        float h=5+12.f*k/(max-1);
        smb_select_rect(x+4*k,y+8-h,3,h,.55f,.95f,1,k<count?1:.25f);
    }
}
static void ui_dice(float x,float y){
    smb_select_round_gradient(x-9,y-9,18,18,3,1,.8f,.4f);
    for(int j=-1;j<=1;j+=2)for(int i=-1;i<=1;i+=2)
        smb_select_rect(x+4*i-1.5f,y+4*j-1.5f,3,3,.18f,.10f,.22f,1);
    smb_select_rect(x-1.5f,y-1.5f,3,3,.18f,.10f,.22f,1);
}
static void ui_sliders(float x,float y){
    for(int j=-1;j<=1;j++){
        smb_select_rect(x-10,y+j*6-1,20,2,.57f,.95f,1,.83f);
        smb_select_rect(x+(j?-6:2),y+j*6-2.5f,4,5,1,1,1,1);
    }
}
#include "sm64_local_select.inc"
static void r_snapshot(const char* name,int w,int h){
    const char* folder=getenv("SMB_R_PATH");
    if(!getenv("SMB_SMOKE")||!folder)return;
    char path[4096];snprintf(path,sizeof path,"%s/%s.rgba",folder,name);
    FILE* out=fopen(path,"wb");if(!out)return;
    void* pixels=malloc((size_t)w*h*4);
    if(pixels){
        glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        fwrite(&w,4,1,out);fwrite(&h,4,1,out);fwrite(pixels,4,(size_t)w*h,out);free(pixels);
    }
    fclose(out);
}
/* Keep the light behind the fighter and fade into ink at the card edges. */
static void ui_portrait_backdrop(float x,float y,float w,float h,int seat){
    const float* c=port_color[seat];
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_TRIANGLE_FAN);
    glColor3f(.16f+.48f*c[0],.13f+.40f*c[1],.24f+.43f*c[2]);
    glVertex2f(x+w*.51f,y+h*.46f);
    glColor3f(.067f+.16f*c[0],.056f+.13f*c[1],.15f+.16f*c[2]);
    glVertex2f(x,y);glVertex2f(x+w,y);
    glColor3f(.043f,.029f,.096f);
    glVertex2f(x+w,y+h);glVertex2f(x,y+h);
    glColor3f(.067f+.16f*c[0],.056f+.13f*c[1],.15f+.16f*c[2]);
    glVertex2f(x,y);glEnd();
}
static int r_slot_at(float x,float y){
    for(int i=4;i<8;i++)if(smb_select_inside(x,y,40+222*(i-4),553,214,62))return i;
    return -1;
}
static void r_toggle_slot(SmbLocalBoard* b,int seat,int* focus){
    /* Never take a token from another local player's hand. */
    if(seat<4||seat>=8||local_holder(b,seat)>=0)return;
    royale.disabled^=1u<<seat;
    if(r_roster()&(1u<<seat))local_space(b,seat);
    else if(*focus==seat)*focus=0;
    smb_select_audio_play(b->audio,(r_roster()&(1u<<seat))?3:4);
}
static void r_card(int n,int focus,GLuint portraits,int hover,int keys){
    int compact=n>=4,sel=n==focus;
    RoyaleFighter* p=&royale.p[n];
    int row=smb_select_row(p->cell,p->form);
    float x=40+(n%4)*222,y=compact?553:367,w=214,h=compact?62:178;
    if(sel||hover==n)smb_select_rect(x-2,y-2,w+4,h+4,1,.79f,.26f,1);
    ui_panel(1+royale.mode,x,y,w,h,0,0);
    r_bar(r_team(n),x,y,w,compact?3:30,.68f);
    r_bar(r_team(n),x,y,w,3,1);
    if(compact){
        int on=!!(r_roster()&(1u<<n));
        char tag[40];
        if(on){
            r_bar(r_team(n),x+2,y+3,48,57,.34f);
            smb_select_portrait(portraits,x+6,y+4,40,56,p->costume,row);
        }else{
            smb_select_rect(x+1,y+3,w-2,h-5,.025f,.023f,.065f,.81f);
            r_bar(r_team(n),x+2,y+3,48,57,.18f);
            smb_select_rect(x+17,y+30,18,3,.79f,.82f,.95f,.82f);
            smb_select_rect(x+24.5f,y+22.5f,3,18,.79f,.82f,.95f,.82f);
        }
        r_bar(r_team(n),x+50,y+3,2,57,on?.94f:.51f);
        snprintf(tag,sizeof tag,"CPU %d",n+1);
        if(on&&royale.mode==R_DUOS){
            if(r_partner(n)<0)snprintf(tag,sizeof tag,"CPU %d  /  SOLO",n+1);
            else snprintf(tag,sizeof tag,"CPU %d  /  TEAM %u",n+1,r_team(n)+1);
        }
        r_label(tag,x+110,y+8,15,99);
        r_label(on?p->name:"EMPTY",x+110,y+30,19,101);
        smb_select_round_gradient(x+165,y+10,42,43,5,on?.045f:.18f,on?.51f:.15f,on?.42f:.23f);
        snprintf(tag,sizeof tag,"%c",keys?'1'+n:'A');
        if(!prompt_icon(rfont,tag,x+186,y+20,26,17))r_label(tag,x+186,y+13,14,26);
        r_label(on?"ON":"OFF",x+186,y+29,17,34);
        return;
    }
    {
        ui_portrait_backdrop(x+2,y+30,w-4,h-59,r_team(n));
        smb_select_portrait(portraits,x+51,y+28,111,149,p->costume,row);
        smb_select_rect(x+2,y+h-29,w-4,27,.068f,.025f,.102f,.90f);
        r_bar(r_team(n),x+2,y+h-29,5,27,1);
        r_label(p->name,x+107,y+h-26,22,165);
    }
    char line[64];
    snprintf(line,sizeof line,"%s %d   /   %s",royale.people&(1u<<n)?"P":"CPU",n+1,
        n==0?"LEADER":royale.people&(1u<<n)?"LOCAL":"START TO JOIN");
    if(royale.mode==R_DUOS)snprintf(line,sizeof line,"%s %d   /   TEAM %d",royale.people&(1u<<n)?"P":"CPU",n+1,r_team(n)+1);
    if(prompt_style&&n&&!(royale.people&(1u<<n))&&royale.mode!=R_DUOS){
        snprintf(line,sizeof line,"CPU %d   /",n+1);
        r_label(line,x+60,y+6,17,72);
        prompt_icon(rfont,"START",x+106,y+14,22,19);
        r_label("TO JOIN",x+151,y+6,17,70);
    }else r_label(line,x+107,y+6,17,194);
}
static void r_skyline(int id,float x,float y,float w,float h){
    /* Layered silhouettes and a horizon keyed to the course biome. */
    static const unsigned sky[]={0x358ee2,0x6886cb,0x278caa,0x78c9ef,0x62549b,0x597073,0xe75827,
        0xe4a34a,0x3276c7,0x80b1ed,0x5769b2,0x4a92cd,0x26a6a1,0xa56743,0x9067ca,0x713d9d,0xe33a21,0x4852b5,0x347dd2};
    float r=(sky[id]>>16)/255.f,g=((sky[id]>>8)&255)/255.f,b=(sky[id]&255)/255.f;
    glPushMatrix();glTranslatef(x,y,0);glScalef(w,h,1);
    glDisable(GL_TEXTURE_2D);glBegin(GL_QUADS);
    glColor3f(r*.44f,g*.48f,b*.68f);glVertex2f(0,0);glVertex2f(1,0);
    glColor3f(r+.2f,g+.21f,b+.23f);glVertex2f(1,1);glVertex2f(0,1);glEnd();
    float cx=.65f+.12f*sinf(id*1.2f);
    glBegin(GL_TRIANGLE_FAN);glColor4f(1,.93f,.69f,.9f);
    for(int k=0;k<=40;k++){float t=k*.15708f;glVertex2f(cx+.18f*h/w*cosf(t),.36f+.18f*sinf(t));}glEnd();
    for(int l=0;l<2;l++){
        glBegin(GL_QUAD_STRIP);glColor4f(.035f,.053f,.14f,l?.84f:.38f);
        for(int k=0;k<=20;k++){
            float fx=k*.05f,t=.53f+.24f*l+.105f*sinf(k*.7f+id+l)+.062f*cosf(k*1.5f+id*5);
            if(id==2||id==8||id==10||id==6||id==16)t=.68f+l*.14f+.027f*sinf(k*.92f+id+l);
            if(id==1||id==4||id==13||id==5)t=floorf(t*7)/7;
            glVertex2f(fx,1);glVertex2f(fx,t);
        }
        glEnd();
    }
    if(id==18){
        smb_select_rect(.29f,.53f,.42f,.4f,.92f,.88f,.79f,1);
        for(int i=0;i<3;i++){
            float u=.3f+.2f*i,t=i==1?.28f:.46f;
            smb_select_rect(u-.065f,t,.13f,.89f-t,.99f,.95f,.86f,1);
            glBegin(GL_TRIANGLES);glColor3f(.77f,.07f,.12f);glVertex2f(u-.093f,t);glVertex2f(u+.093f,t);glVertex2f(u,t-.24f);glEnd();
        }
        smb_select_rect(.46f,.68f,.08f,.25f,.23f,.11f,.1f,1);
    }else if(id>=15){
        glBegin(GL_TRIANGLE_FAN);glColor3f(.05f,.035f,.09f);
        for(int k=0;k<=8;k++){float a=k*.7854f;glVertex2f(.5f+.36f*cosf(a),.67f+.11f*sinf(a));}glEnd();
        for(int k=0;k<5;k++)smb_select_rect(.25f+.12f*k,.52f,.021f,.085f,1,.72f,.24f,1);
    }
    glPopMatrix();
}
static int r_map_id(int i){return royale.mode?15+i:i==15?18:i;}
static void r_boss_marker(float,float);
/* The stage and setup columns expand together on wider displays. */
typedef struct { int left,setup,grid,right; } RStageLayout;
static RStageLayout r_stage_layout(float margin){
    int extra=(int)fminf(134,fmaxf(0,margin*.80f));
    RStageLayout l={32-extra,176+extra/5,0,928+extra};
    l.grid=l.left+l.setup+18;
    return l;
}
enum { R_GRID_Y=145,R_GRID_STEP=101 };
static int r_stage_at(RStageLayout l,float x,float y){
    int cols=royale.mode?3:4;
    float w=(l.right-l.grid+8.f)/cols;
    if(x<l.grid||x>=l.right||y<R_GRID_Y||y>=(royale.mode?460:549))return -1;
    int col=(int)((x-l.grid)/w),row=royale.mode?0:(int)((y-R_GRID_Y)/R_GRID_STEP);
    if(x>=l.grid+col*w+w-8||(!royale.mode&&y>=R_GRID_Y+row*R_GRID_STEP+R_GRID_STEP-8))return -1;
    return row*cols+col;
}
/* Random Map (action 3) is above the grid, not a setup row. */
static const int r_setup_rows[]={0,1,2,4,5};
static void r_stage_move(int* row,int dx,int dy){
    int cols=royale.mode?3:4,count=royale.mode?3:16;
    if(*row>=0){
        if(dx>0)*row=-1;
        else if(dy)*row=(*row+5+dy)%5;
    }else if(dx<0&&royale.map%cols==0){
        *row=royale.map/cols;
    }else{
        royale.map=((int)royale.map+count+dx+dy*(royale.mode?1:cols))%count;
    }
}
/* A held stick need not send more motion events. Repeat on a clock,
 * release below a lower threshold and accept fresh taps immediately. */
static int r_stage_stick(SDL_GameController* pad,int* held,Uint32* repeat){
    if(!pad){*held=0;return 0;}
    int x=SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX);
    int y=SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY);
    int ax=abs(x),ay=abs(y);
    if(ax<12500&&ay<12500){*held=0;return 0;}
    if(ax<20000&&ay<20000)return 0;
    if(*held&&abs(ax-ay)<3500)return 0;
    int dir=ax>ay?(x<0?-1:1):(y<0?-2:2);
    Uint32 now=SDL_GetTicks();
    if(dir==*held&&!SDL_TICKS_PASSED(now,*repeat))return 0;
    *repeat=now+(dir==*held?155:335);
    *held=dir;
    return dir;
}
static void r_stage_grid(RStageLayout l,int hover,int setup){
    int count=royale.mode?3:16,cols=royale.mode?3:4;
    float width=l.right-l.grid,w=(width+8.f)/cols,h=royale.mode?460-R_GRID_Y:R_GRID_STEP-8;
    for(int i=0;i<count;i++){
        float x=l.grid+(i%cols)*w,y=R_GRID_Y+(i/cols)*R_GRID_STEP;
        int id=r_map_id(i),sel=i==royale.map;
        if(sel&&setup)smb_select_rect(x-2,y-2,w-4,h+4,.45f,.68f,.86f,.9f);
        else if(sel)smb_select_rect(x-3,y-3,w-2,h+6,1,.78f,.25f,1);
        else if(i==hover)smb_select_rect(x-2,y-2,w-4,h+4,.65f,.87f,1,1);
        else smb_select_rect(x-1,y-1,w-6,h+2,.48f,.62f,.8f,.48f);
        smb_select_rect(x,y,w-8,h,.036f,.05f,.10f,1);
        if(royale.mode&&rarenas){
            float ratio=(w-12)/(h-34);
            float sw=fminf(510,510*ratio),sh=sw/ratio;
            int row=(royale.mode==R_DUOS?3:0)+i;
            smb_select_sprite(rarenas,x+2,y+2,w-12,h-34,(512-sw)*.5f,row*512+(512-sh)*.5f,sw,sh,512,3072);
        }else if(rpreview&&id<(int)r_rows){
            float ratio=(w-12)/(h-34);
            float sw=fminf(319,179*ratio),sh=sw/ratio;
            float top=id==18?fminf(12,179-sh):(180-sh)*.5f;
            smb_select_sprite(rpreview,x+2,y+2,w-12,h-34,(320-sw)*.5f,id*180+fmaxf(.5f,top),sw,sh,320,180*r_rows);
        }else r_skyline(id,x+2,y+2,w-12,h-34);
        smb_mode_plate(sel?1+royale.mode:U_NAVY,x+2,y+2,36,26,sel,sel);
        char rank[12];snprintf(rank,sizeof rank,"%02d",i+1);
        smb_castle_bold(rfont,rank,x+20,y+6,18,1);
        if(sel)smb_select_sprite(rfont,x+w-43,y+8,26,25,1664,16,128,128,2048,1024);
        ui_panel(1+royale.mode,x+1,y+h-31,w-10,30,sel||i==hover,0);
        if(sel)ui_stripes(x+w-37,y+h-27,21,3,.22f);
        r_label(r_maps[id],x+w*.5f-4,y+h-25,royale.mode?20:17,w-21);
    }
    if(royale.mode){
        int duo=royale.mode==R_DUOS,stage=royale.map;
        const char* event=duo?"BOWSER SHOWDOWN":stage==2?"MASTER HAND + CRAZY HAND":stage?"MASTER HAND":"NO BOSS";
        char teams[40],trigger[48];
        r_team_caption(teams,sizeof teams);
        r_boss_caption(trigger,sizeof trigger);
        if(!duo&&!stage)snprintf(trigger,sizeof trigger,"UNINTERRUPTED FIGHT");
        float split=l.grid+width*.39f,stage_x=l.grid+width*.195f,detail_x=(l.right+split+96)*.5f;
        ui_panel(1+royale.mode,l.grid,476,width,141,0,0);
        ui_stripes(l.grid+16,490,110,13,.10f);
        ui_panel(1+royale.mode,split,486,l.right-split-9,121,1,0);
        ui_stripes(l.right-84,498,96,11,.12f);
        r_label(duo?teams:"FREE FOR ALL",stage_x,504,20,width*.35f);
        const char* name=r_maps[r_map_id(stage)];
        smb_castle_title(rfont,name,stage_x,536,fminf(39,width*.35f/smb_castle_text_width(name,1,0)));
        smb_select_rect(stage_x-width*.14f,586,width*.28f,2,1,.74f,.32f,.8f);
        if(duo){
            glPushMatrix();glTranslatef(split+50,546,0);glScalef(2.20f,2.62f,1);r_boss_marker(0,0);glPopMatrix();
        }else{
            glDisable(GL_TEXTURE_2D);glColor4f(.75f,.98f,1,.88f);
            smb_select_emblem(split+50,546,32);
        }
        smb_select_rect(split+96,509,1,74,1,1,1,.36f);
        r_label(trigger,detail_x,515,20,l.right-split-135);
        r_label(event,detail_x,547,29,l.right-split-135);
    }else{
        ui_panel(U_WINE,l.grid,555,width,62,0,0);
        ui_stripes(l.grid+15,564,44,10,.23f);ui_stripes(l.right-75,564,44,10,.23f);
        smb_castle_title(rfont,r_maps[r_map_id(royale.map)],l.grid+width*.5f,568,34);
    }
}
// Shared arena backdrop in 960 x 720 menu coordinates.
static void r_arena_backdrop(float ex,float ey){
    const float hues[][3]={{.62f,.29f,1},{.04f,.74f,1},{1,.19f,.24f}};
    const float* hue=hues[royale.mode%3];
    float span=hypotf(480+ex,360+ey),time=SDL_GetTicks()*.00012f;
    smb_select_rect(-ex,-ey,960+2*ex,720+2*ey,.013f,.023f,.068f,1);
    glPushMatrix();glTranslatef(480,309,0);glScalef(1,.67f,1);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    glBegin(GL_TRIANGLE_FAN);glColor4f(hue[0],hue[1],hue[2],.37f);glVertex2f(0,0);
    glColor4f(hue[0],hue[1],hue[2],0);
    for(int i=0;i<=96;i++)glVertex2f(span*cosf(i*.06545f),span*sinf(i*.06545f));
    glEnd();
    for(int n=0;n<8;n++){
        float radius=108+n*93;
        glBegin(GL_QUAD_STRIP);
        for(int j=0;j<=128;j++){
            float a=j*.0490874f+time*(n%2?1:-1);
            glColor4f(hue[0],hue[1],hue[2],.24f);glVertex2f(radius*cosf(a),radius*sinf(a));
            float outer=radius+(j%32<7?32:2);
            glColor4f(hue[0],hue[1],hue[2],0);glVertex2f(outer*cosf(a),outer*sinf(a));
        }
        glEnd();
    }
    glBegin(GL_LINES);glColor4f(hue[0],hue[1],hue[2],.09f);
    for(int j=0;j<64;j++){float a=j*.098175f+time*.24f;
        glVertex2f(85*cosf(a),85*sinf(a));glVertex2f(2*span*cosf(a),2*span*sinf(a));}
    glEnd();glPopMatrix();glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}
static void r_setup_header(RStageLayout l){
    int theme=1+royale.mode;
    smb_select_rect(l.left,133,l.setup,484,.023f,.033f,.086f,.95f);
    ui_panel(theme,l.left,87,l.setup,46,1,0);
    ui_stripes(l.left+10,99,21,4,.82f);
    smb_castle_title(rfont,"MATCH SETUP",l.left+l.setup*.57f,99,22);
    smb_select_rect(l.left,132,l.setup,2,1,.77f,.21f,1);
    smb_castle_bold(rfont,"SELECT STAGE",l.grid,96,27,0);
    float start=l.grid+smb_castle_text_width("SELECT STAGE",27,0)+16;
    smb_select_rect(start,109,l.right-start-232,2,.74f,.85f,1,.34f);
}
static void r_setup_option(int i,float x,float y,float w,float h,const char* key,float kw,
                           const char* action,const char* value,int hover){
    float mid=y+h*.5f;
    if(i==3){
        ui_panel(U_WINE,x,y,w,h,1,hover);
        ui_key(key,x+40,mid,kw);
        ui_dice(x+90,mid);r_label("RANDOM MAP",x+156,mid-10,20,101);
        return;
    }
    if(hover)ui_panel(1+royale.mode,x,y,w,h,1,1);
    else if(!i)smb_select_rect(x,y,w,h,.29f,.48f,.8f,.14f);
    if(i!=5)smb_select_rect(x+14,y+h-1,w-28,1,.59f,.74f,.97f,.28f);
    smb_select_rect(x,y+15,3,h-30,hover?1:.28f,hover?.8f:.75f,hover?.22f:1,1);
    mid=y+61;
    float ix=x+26;
    if(!i)ui_stripes(ix-12,mid-12,24,5,.87f);
    if(i==1)ui_sliders(ix,mid);
    if(i==2)ui_meter(ix-17,mid,royale.level,9);
    if(i==4)for(unsigned j=0;j<5;j++)smb_select_rect(ix-14+6*j,mid-9,4,18,1,.8f,.36f,j<royale.stocks?1:.24f);
    if(i==5){
        smb_select_round_gradient(ix-11,mid-11,22,22,11,1,.85f,.44f);
        smb_select_round_gradient(ix-9,mid-9,18,18,9,.035f,.16f,.25f);
        smb_select_rect(ix-1,mid-7,2,8,1,.88f,.5f,1);
        smb_select_rect(ix,mid-1,6,2,1,.88f,.5f,1);
    }
    // Keep long bindings above the value, including on 4:3 displays.
    float keyw=fmaxf(30,kw);
    ui_key(key,x+w-11-keyw*.5f,y+25,keyw);
    smb_castle_bold(rfont,action,x+15,y+17,16,0);
    float size=fminf(29,(w-60)/smb_castle_text_width(value,1,0));
    smb_castle_bold(rfont,value,x+50,mid-size*.5f,size,0);
}
enum { RULES_X=726, BACK_X=832, NAV_W=98, NAV_Y=20, NAV_H=38 };
static int r_rules_back(float x,float y){return smb_select_inside(x,y,67,578,826,46);}
static void r_rules_panel(float ex,float ey,int keys,int hover){
    int duo=royale.mode==R_DUOS,arena=royale.mode==R_ARENA;
    int hands=arena&&royale.map!=0;
    char wave[32],arrival[96];
    r_boss_caption(wave,sizeof wave);
    snprintf(arrival,sizeof arrival,duo?"BOWSER JOINS THE %s. CLAIM HIS STAR TO WIN.":
        royale.map==1?"MASTER HAND JOINS THE %s (200 HP).":"BOTH HANDS JOIN THE %s (200 HP EACH).",wave);
    if(hands){
        size_t len=strlen(arrival);
        snprintf(arrival+len,sizeof arrival-len,"   CPU LV. %u",royale.level);
    }
    const char* objective=duo?"BEAT BOWSER AND CLAIM THE STAR FOR YOUR TEAM":"BE THE LAST FIGHTER STANDING";
    const char* hazard=duo?arrival:
        !arena?"STAY INSIDE THE RING TO AVOID DAMAGE.":
        !hands?"FOLLOW THE MOVING RING. NO BOSS APPEARS.":
        arrival;
    char health[80];
    snprintf(health,sizeof health,"START WITH %u STOCK%s AND 150 HP PER STOCK.",royale.stocks,royale.stocks==1?"":"S");
    size_t used=strlen(health);
    if(r_limit_ticks())snprintf(health+used,sizeof health-used,"   %u MIN LIMIT.",r_limit_ticks()/1800);
    else snprintf(health+used,sizeof health-used,"   NO TIME LIMIT.");
    const char* details[]={health,"EACH KO RESTORES 35 HP, UP TO 300 HP.",hazard};
    static const float tint[][3]={{.83f,.56f,1},{.22f,.85f,1},{1,.52f,.19f}};
    const float* c=tint[royale.mode];

    /* A single illustrated page. Only the return action has a button face. */
    smb_select_rect(-ex,-ey,960+2*ex,720+2*ey,.008f,.01f,.04f,.93f);
    smb_select_rect(45,63,870,591,c[0],c[1],c[2],.48f);
    glBegin(GL_QUADS);
    glColor3f(.05f+.12f*c[0],.04f+.12f*c[1],.1f+.15f*c[2]);
    glVertex2f(46,64);glVertex2f(914,64);
    glColor3f(.024f,.033f,.078f);glVertex2f(914,653);glVertex2f(46,653);glEnd();
    glEnable(GL_SCISSOR_TEST);
    GLint viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);
    float scale=viewport[2]/(960+2*ex);
    glScissor((int)((46+ex)*scale),(int)((67+ey)*scale),(int)(868*scale),(int)(589*scale));
    /* Keep the guide watermark proportions independent of the stage badge. */
    glColor4f(c[0],c[1],c[2],.075f);
    smb_select_disc(853,319,244,-.48f,.19f,.355f,.105f);
    ui_stripes(725,65,500,38,.031f);
    glDisable(GL_SCISSOR_TEST);
    smb_select_rect(46,64,868,4,c[0],c[1],c[2],1);
    smb_castle_slashes(78,91,41,smb_ui_pixel);
    smb_castle_title(rfont,"MATCH RULES",145+.5f*smb_castle_text_width("MATCH RULES",46,0),88,46);
    const char* mode=r_style[royale.mode];
    const char* stage=r_maps[r_map_id(royale.map)];
    smb_castle_bold(rfont,mode,888-smb_castle_text_width(mode,20,0),84,20,0);
    smb_castle_bold(rfont,stage,888-smb_castle_text_width(stage,27,0),111,27,0);
    smb_castle_bold(rfont,objective,78,156,28,0);
    smb_select_rect(78,205,810,1,c[0],c[1],c[2],.52f);
    smb_select_rect(78,204,118,3,1,.75f,.25f,1);
    for(int i=0;i<3;i++){
        float y=royale.mode?266+112*i:248+79*i;
        char number[4];snprintf(number,sizeof number,"0%d",i+1);
        smb_castle_title(rfont,number,111,y-25,50);
        smb_select_rect(155,y-26,3,52,c[0],c[1],c[2],.83f);
        float size=fminf(35,700.f/smb_castle_text_width(details[i],1,0));
        smb_castle_bold(rfont,details[i],181,y-size*.5f,size,0);
        if(i<2)smb_select_rect(181,y+(royale.mode?56:39),706,1,1,1,1,.15f);
    }
    if(royale.mode==R_COURSE){
        smb_select_rect(78,456,810,1,c[0],c[1],c[2],.58f);
        smb_castle_title(rfont,"TURBO",141,480,35);
        smb_select_rect(213,476,3,66,1,.75f,.25f,1);
        smb_castle_bold(rfont,"50 COINS, 8 RED COINS OR A 1-UP",236,470,27,0);
        smb_castle_bold(rfont,"2 MINUTES   /   1.25x DAMAGE   /   CHAIN ON HIT OR SHIELD",236,509,22,0);
    }
    ui_launch(67,578,826,"BACK TO STAGE SELECT",keys?"ESC":"B",1,hover);
}
/* Both hosts store keyboard bindings as PC scan codes. Resolve them
 * once per lobby with the host's own translation, including remapped keys. */
#ifndef CONTROLLER_BIND_MAPPING_H
static int translate_scancode(int scancode);
#endif
typedef struct {
    unsigned char action[SDL_NUM_SCANCODES];
    char label[2][24];
} RoyaleTriggerKeys;
static void r_trigger_keys(RoyaleTriggerKeys* keys){
    const unsigned* binds[]={configKeyL,configKeyR};
    for(int side=0;side<2;side++){
        for(int j=0;j<MAX_BINDS;j++){
            unsigned code=binds[side][j];
            if(!code||code>=512)continue;
            for(int k=1;k<SDL_NUM_SCANCODES;k++){
#ifdef CONTROLLER_BIND_MAPPING_H
                unsigned scan=translate_sdl_scancode(k);
#else
                unsigned scan=translate_scancode(k);
#endif
                if(scan!=code||keys->action[k])continue;
                /* Keep navigation and token controls available even with
                 * conflicting gameplay binds. L and R remain shortcuts. */
                if(k==SDL_SCANCODE_B||k==SDL_SCANCODE_BACKSPACE||k==SDL_SCANCODE_F2||k==SDL_SCANCODE_F3||
                   k==SDL_SCANCODE_ESCAPE||k==SDL_SCANCODE_RETURN||k==SDL_SCANCODE_SPACE||
                   k==SDL_SCANCODE_T||k==SDL_SCANCODE_G||k==SDL_SCANCODE_M||k==SDL_SCANCODE_I||k==SDL_SCANCODE_TAB||
                   k==SDL_SCANCODE_X||k==SDL_SCANCODE_Y||k==SDL_SCANCODE_Z||
                   (k>=SDL_SCANCODE_RIGHT&&k<=SDL_SCANCODE_UP))continue;
                const char* name=k==SDL_SCANCODE_LSHIFT?"L SHIFT":k==SDL_SCANCODE_RSHIFT?"R SHIFT":SDL_GetScancodeName(k);
                if(!name||!*name)continue;
                keys->action[k]=side+1;
                if(!keys->label[side][0]){
                    SDL_strlcpy(keys->label[side],name,sizeof keys->label[side]);
                    SDL_strupr(keys->label[side]);
                }
            }
        }
    }
    if(!keys->action[SDL_SCANCODE_L])keys->action[SDL_SCANCODE_L]=1;
    if(!keys->action[SDL_SCANCODE_R])keys->action[SDL_SCANCODE_R]=2;
    for(int side=0;side<2;side++)if(!keys->label[side][0])
        SDL_strlcpy(keys->label[side],side?"R":"L",sizeof keys->label[side]);
}
/* Optional selector regression. Drive the same event loop as real players,
 * then return to Adventure instead of starting the automated match. */
static void r_navigation_check(int tick,int keyboard,SDL_Joystick* pad,SmbLocalBoard* b,const RoyaleTriggerKeys* keys){
#if SDL_VERSION_ATLEAST(2,0,14)
    static unsigned cell,level,rng;
    if(tick==6){
        cell=b->fighters[0].cell;level=royale.level;rng=royale.rng;
        SDL_JoystickSetVirtualButton(pad,SDL_CONTROLLER_BUTTON_B,1);
    }else if(tick==7){
        SDL_JoystickSetVirtualButton(pad,SDL_CONTROLLER_BUTTON_B,0);
        unsigned occupied=0;
        for(int i=0;i<8;i++)occupied|=1u<<b->fighters[i].cell;
        int tile=0;while(occupied&(1u<<tile))tile++;
        b->hand[0].x=b->cells[tile].x+40;b->hand[0].y=b->cells[tile].y+30;
        SDL_JoystickSetVirtualButton(pad,SDL_CONTROLLER_BUTTON_A,1);
    }else if(tick>=8&&tick<=13){
        if(!local_ready(b)||cell!=b->fighters[0].cell||
            (tick>=9&&royale.level!=level%9+1)||(tick==12&&royale.rng==rng)||tick==13){
            fprintf(stderr,"SMB HOST FAIL navigation tick=%d level=%u cell=%u\n",tick,royale.level,b->fighters[0].cell);
            exit(2);
        }
        SDL_JoystickSetVirtualButton(pad,SDL_CONTROLLER_BUTTON_A,0);
        if(tick==12)fprintf(stderr,"SMB ROYALE NAV empty_A=ok level=ok random=ok bindings=%s,%s\n",keys->label[0],keys->label[1]);
        if(keyboard){
            SDL_Event e={0};e.type=SDL_KEYDOWN;e.key.windowID=0x534d42;e.key.repeat=tick==9||tick==11;
            e.key.keysym.scancode=tick==12?SDL_SCANCODE_F2:tick<10?SDL_SCANCODE_LSHIFT:SDL_SCANCODE_RSHIFT;
            SDL_PushEvent(&e);
        }else{
            /* Virtual SDL trigger axes range from -32768 to 32767. */
            SDL_JoystickSetVirtualAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERLEFT,tick==8?-21000:tick==9?31000:-32768);
            SDL_JoystickSetVirtualAxis(pad,SDL_CONTROLLER_AXIS_TRIGGERRIGHT,tick==10?-21000:tick==11?31000:-32768);
            SDL_JoystickSetVirtualButton(pad,SDL_CONTROLLER_BUTTON_LEFTSTICK,tick==12);
        }
    }
#endif
}
static float smb_mode_x(float ex){return 732+ex*.5f;}
static int smb_mode_hit(float x,float y,float ex){
    return smb_select_inside(x,y,smb_mode_x(ex),13,101,56);
}
/* The default pool reserves one roll in four for map-specific drops.
 * Custom selections are literal, independent of the selected arena. */
static const char* r_item_name[]={
    "CAPSULE","CRATE","BARREL","EGG","PARTY BALL","BARREL CANNON",
    "BOB-OMB","MR. SATURN","HEART CONTAINER","MAXIM TOMATO","STARMAN","HOME-RUN BAT",
    "BEAM SWORD","PARASOL","GREEN SHELL","RED SHELL","RAY GUN","FREEZIE","FOOD",
    "PROXIMITY MINE","FLIPPER","SUPER SCOPE","STAR ROD","LIP'S STICK","FAN",
    "FIRE FLOWER","SUPER MUSHROOM","POISON MUSHROOM","HAMMER","WARP STAR",
    "SCREW ATTACK","BUNNY HOOD","METAL BOX","CLOAKING DEVICE","POKE BALL",
    "ROYALE +25","ROYALE +50","ROYALE +80"
};
static const char* r_presets[]={"STAGE","ALL","HEALING","OFF","CUSTOM"};
static const char* r_rates[R_FREQ_COUNT]={"NONE","VERY LOW","LOW","MEDIUM","HIGH","VERY HIGH"};
enum { R_PRESET=38, R_FREQUENCY, R_DONE, R_CELLS };
/* Share the card geometry between mouse hit tests and drawing. */
static void r_item_rect(int i,float* x,float* y,float* w,float* h){
    if(i<35){
        *x=34+i%5*180;*y=100+i/5*55;*w=172;*h=48;
    }else if(i<38){
        *x=192+(i-35)*196;*y=520;*w=184;*h=47;
    }else{
        *x=i==R_PRESET?34:i==R_FREQUENCY?328:662;
        *y=606;*w=i==R_PRESET?278:i==R_FREQUENCY?318:264;*h=53;
    }
}
static int r_switch_cell(float x,float y){
    for(int i=0;i<R_CELLS;i++){
        float u,v,w,h;r_item_rect(i,&u,&v,&w,&h);
        if(smb_select_inside(x,y,u,v,w,h))return i;
    }
    return -1;
}
static void r_item_center(int cell,float* x,float* y){
    float w,h;r_item_rect(cell,x,y,&w,&h);
    *x+=w*.5f;*y+=h*.5f;
}
static int r_item_vertical(int i,int down){
    if(down){
        if(i<30)return i+5;
        if(i<35)return i==30?35:i==34?37:i+4;
        if(i<R_PRESET)return i+3;
        return i==R_PRESET?0:i==R_FREQUENCY?2:4;
    }
    if(i<5)return i<2?R_PRESET:i==2?R_FREQUENCY:R_DONE;
    if(i<35)return i-5;
    if(i<R_PRESET)return i-4;
    return i-3;
}
static void r_loot(float,float,int);
/* A separate action strip keeps pool, timing and confirmation legible
 * against the darker grid, regardless of the current stage theme. */
static void r_item_action(int i,float x,float y,float w,float h,int focus){
    int preset=i==R_PRESET,done=i==R_DONE;
    int style=preset?1:done?0:2;
    const float* accent=preset?(const float[]){.97f,.73f,1}:
                        done?(const float[]){1,.86f,.49f}:(const float[]){.44f,.97f,1};
    if(focus)smb_mode_plate(style,x-3,y-3,w+6,h+6,1,1);
    smb_mode_plate(style,x,y,w,h,focus,1);
    float k=x+14,m=y+h/2;
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    glColor4f(1,1,1,.09f);
    glVertex2f(x+9,y+2);glVertex2f(x+w-2,y+2);
    glVertex2f(x+w-2,m-6);glVertex2f(x+2,m+4);
    glEnd();
    for(int j=0;j<3;j++)
        smb_soft_bar(x+w-31+7*j,y+7,4,h-14,12,1,1,1,.08f+.05f*j,1,smb_ui_pixel);
    if(done){
        glColor3fv(accent);glBegin(GL_QUADS);
        for(int j=0;j<2;j++){
            float u=x+w/2+39+j*10;
            glVertex2f(u,m-10);glVertex2f(u+6,m-10);glVertex2f(u+14,m);glVertex2f(u+8,m);
            glVertex2f(u+8,m);glVertex2f(u+14,m);glVertex2f(u+6,m+10);glVertex2f(u,m+10);
        }
        glEnd();
        smb_castle_title(rfont,"DONE",x+w/2-12,y+10,30);
        return;
    }
    if(preset){
        for(int j=0;j<3;j++){
            float v=m-10+9*j,u=k+5+(j==1?12:0);
            smb_select_rect(k,v,27,2,accent[0],accent[1],accent[2],.87f);
            smb_select_rect(u,v-2,5,6,1,1,1,1);
        }
    }else{
        for(unsigned j=0;j<5;j++){
            float size=7+j*4;
            smb_select_rect(k+j*6,m+11-size,4,size,accent[0],accent[1],accent[2],j<royale.frequency?1:.23f);
        }
    }
    smb_select_rect(x+55,y+10,1,h-20,1,1,1,.36f);
    float cx=x+w*.5f+11;
    r_label(preset?"PRESET":"FREQUENCY",cx,y+5,14,w-108);
    r_label(preset?r_presets[royale.preset]:r_rates[royale.frequency],cx,y+20,26,w-108);
}
static void r_item_panel(int cell,float ex,float ey){
    smb_select_rect(-ex,-ey,960+2*ex,720+2*ey,.025f,.019f,.065f,.97f);
    smb_castle_title(rfont,"ITEM SWITCH",480,14,40);
    r_label(royale.preset?"CHOOSE THE ITEMS THAT CAN APPEAR ON EVERY MAP":
        "STAGE   /   SHARED ITEMS AND THIS MAP'S SPECIALS     +     EDIT ANY ITEM FOR A CUSTOM POOL",480,65,16,880);
    unsigned long long pool=royale.item_mask;
    if(!royale.preset){
        for(int k=0;k<19;k++)pool&=~r_specials(k);
        pool|=r_specials(royale.mode?16+royale.map:royale.map);
    }
    smb_select_rect(34,496,338,1,.55f,.6f,.86f,.55f);
    smb_select_rect(588,496,338,1,.55f,.6f,.86f,.55f);
    smb_castle_title(rfont,"ROYALE EXTRAS",480,483,22);
    smb_select_rect(-ex,589,960+2*ex,131+ey,.065f,.061f,.125f,1);
    smb_select_rect(34,589,892,2,.52f,.56f,.8f,.54f);
    for(int i=0;i<R_CELLS;i++){
        float x,y,w,h;r_item_rect(i,&x,&y,&w,&h);
        if(i>=R_PRESET){r_item_action(i,x,y,w,h,i==cell);continue;}
        int on=!!(pool&R_ITEM(i));
        if(i==cell)smb_select_rect(x-2,y-2,w+4,h+4,1,.78f,.28f,1);
        smb_mode_plate(1+royale.mode,x,y,w,h,0,i==cell);
        /* Slots 34-38 hold the five individual container renders. */
        static const unsigned char tile[]={34,35,36,37,38,28,1,0,10,18,26,2,27,20,7,21,
            13,6,5,33,4,25,23,14,9,3,11,31,8,30,24,22,16,29,15};

        if(i<35&&ritems){
            int id=tile[i];
            glColor4f(0,0,0,.82f);
            for(int k=0;k<8;k++){
                float a=k*.78539816f;
                smb_select_sprite(ritems,x+5+1.1f*cosf(a),y+6+1.1f*sinf(a),36,36,64*(id%8)+.5f,64*(id/8)+.5f,63,63,512,320);
            }
            glColor4f(1,1,1,1);
            smb_select_sprite(ritems,x+5,y+6,36,36,64*(id%8)+.5f,64*(id/8)+.5f,63,63,512,320);
        }else if(i>=35)r_loot(x+23,y+24,i-34);
        r_label(r_item_name[i],x+(w+44)/2,y+6,16,w-51);
        if(!on)smb_select_rect(x+2,y+1,w-4,h-2,.018f,.013f,.035f,.42f);
        smb_select_rect(x+51,y+27,w-59,16,on?.03f:.24f,on?.39f:.12f,on?.32f:.2f,1);
        r_label(on?"ON":"OFF",x+(w+44)/2,y+28,13,29);
    }
    if(prompt_style){
        ui_guide("LS","CURSOR",172,685,185);ui_guide("D-PAD","MOVE",375,685,175);
        ui_guide("A","CHANGE",580,685,170);ui_guide("B","DONE",780,685,160);
    }else{
        ui_guide("MOUSE","CURSOR",172,685,185);ui_guide("ARROWS","MOVE",375,685,175);
        ui_guide("ENTER","CHANGE",580,685,170);ui_guide("ESC","DONE",780,685,160);
    }
}
static void r_best_panel(GLuint portraits,int seat,RoyaleFighter* p,const RoyaleRecord* best,int ok,float ex,float ey,const CareerView* stats){
    char line[96];
    const float* c=port_color[seat];
    int scored=ok&&best->score;
    smb_select_rect(-ex,78,960+2*ex,642+ey,.013f,.009f,.044f,.91f);
    ui_panel(U_NAVY,106,116,748,478,0,0);
    ui_panel(U_WINE,106,116,748,68,1,0);
    smb_castle_title(rfont,"PERSONAL BEST",295,132,36);
    r_label(r_style[royale.mode],681,137,27,296);
    smb_select_rect(128,208,219,288,c[0],c[1],c[2],.26f);
    smb_select_rect(128,204,219,4,c[0],c[1],c[2],1);
    smb_select_portrait(portraits,135,213,205,283,p->costume,smb_select_row(p->cell,p->form));
    snprintf(line,sizeof line,"P%d   /   %s",seat+1,p->name);
    r_label(line,238,505,24,216);
    ui_panel(U_TIDE,368,204,464,78,1,0);
    if(scored)snprintf(line,sizeof line,"%u  PTS",best->score);
    else snprintf(line,sizeof line,"%s",ok?"NO PERSONAL BEST YET":"RECORD UNAVAILABLE");
    career_glow(stats->x,stats->y,369,205,462,76);
    r_label(line,600,scored?220:228,scored?42:27,424);
    const char* labels[]={"KOS","HP HEALED","FIGHTER DAMAGE","BOSS DAMAGE","COINS","STOCKS LOST"};
    unsigned values[]={best->kos,best->healed,best->dealt,best->boss,best->coins,best->falls};
    for(int j=0;j<6;j++){
        float x=368+(j%2)*236,y=294+(j/2)*80;
        smb_select_rect(x,y,228,74,.012f,.01f,.056f,.72f);
        career_glow(stats->x,stats->y,x,y,228,74);
        r_label(labels[j],x+114,y+6,17,206);
        if(scored)snprintf(line,sizeof line,"%u",values[j]);
        r_label(scored?line:"-",x+114,y+27,35,209);
    }
    if(stats->pinned)r_label("CLOSE WITH STATS, RS, F3, B OR ESC",480,614,18,480);
    r_label(scored?"STATS FROM YOUR BEST MATCH":"FINISH A MATCH WITH A POSITIVE SCORE TO SET A RECORD",480,552,18,696);
}

/* The front end stays in the selector's GL/audio lifetime. No world ticks,
 * extra copies of the selection art or recursive menus on a return to title. */
static void smb_title_glint(float x,float y,float size,float alpha){
    glBegin(GL_TRIANGLE_FAN);
    glColor4f(1,1,1,alpha);glVertex2f(x,y);
    glColor4f(.7f,.88f,1,0);
    for(int k=0;k<=8;k++){
        float a=k*.78539816f,d=(k&1)?.14f:1;
        glVertex2f(x+size*d*cosf(a),y+size*d*sinf(a));
    }
    glEnd();
}
static void smb_title_sky(float t,float half,float tall){
    glDisable(GL_TEXTURE_2D);
    glClearColor(.008f,.012f,.05f,1);glClear(GL_COLOR_BUFFER_BIT);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    // A travelling wireframe surface, pinched at the vanishing point.
    float X[81][23],Y[81][23];
    float spin=.095f*t,phase=fmodf(t*1.65f+5*(1-expf(-2*t)),1);
    for(int i=0;i<=80;i++)for(int j=0;j<=22;j++){
        float z=(j+phase)/22.f,rad=95+z*z*1.65f*fmaxf(half,tall);
        float a=i*.078539816f+spin+.34f*sinf(z*3.8f+t*.43f);
        X[i][j]=rad*cosf(a)+48*sinf(4*z+t*.52f);
        Y[i][j]=rad*(.63f*sinf(a)+.087f*sinf(a*3+t*.65f)) + 32*cosf(5*z+t*.52f);
    }
    glBegin(GL_QUADS);
    for(int i=0;i<80;i++){
        int red=(i/10)&1;
        float shade=i%10==2?.37f:i%10==3?.21f:.038f+.08f*(1+cosf((i%10-2)*.64f));
        for(int j=0;j<22;j++)for(int v=0;v<4;v++){
            int k=i+(v==1||v==2),m=j+(v>=2);
            float z=(m+phase)/22.f,fade=fmaxf(0,1-fabsf(z-.46f)*1.82f);
            glColor4f(red?.93f:.06f,red?.05f:.35f,red?.28f:1,shade*fade);
            glVertex2f(X[k][m],Y[k][m]);
        }
    }
    glEnd();
    glBegin(GL_LINES);
    for(int i=0;i<80;i++)for(int j=0;j<22;j++){
        float fade=fmaxf(0,1-fabsf((j+phase)/22.f-.48f)*2);
        glColor4f(.33f,.60f,1,.29f*fade);
        glVertex2f(X[i][j],Y[i][j]);glVertex2f(X[i+1][j],Y[i+1][j]);
        glVertex2f(X[i][j],Y[i][j]);glVertex2f(X[i][j+1],Y[i][j+1]);
    }
    glEnd();
    for(int i=0;i<178;i++){
        float a=i*2.4f+t*.028f,r=fmodf(i*.618034f+t*.048f,1)*hypotf(half,tall);
        float x=r*cosf(a),y=r*sinf(a),p=.5f+.5f*sinf(i*7.4f+t*2.6f);
        smb_title_glint(x,y,(i%13?2.5f:13)*(.56f+p),.2f+.8f*p);
    }
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glBegin(GL_QUADS);
    for(int sign=-1;sign<=1;sign+=2){
        glColor4f(0,0,.04f,0);glVertex2f(-half,sign*100);glVertex2f(half,sign*100);
        glColor4f(0,0,.035f,.98f);glVertex2f(half,sign*330);glVertex2f(-half,sign*330);
    }
    glEnd();
    smb_select_rect(-half,330,2*half,tall+60,0,0,.035f,1);
    smb_select_rect(-half,-tall,2*half,tall-330,0,0,.035f,1);
}
/* Title-only silhouette clips in the native 136 x 188 cells. The CSS
 * crops run through hats, quills and ears. Join their contours across
 * scanlines, keeping the original texels and a one-pixel antialias. */
static void smb_title_contours(unsigned char *sheet){
    static const struct {int row,left;unsigned char points[32];} cuts[]={
        // Pairs of y and distance from cell edge, ending at y=255.
        {0,0,{82,12,91,7,103,3,118,2,132,4,148,10,163,0,255}},
        {1,0,{14,7,29,3,43,1,55,2,67,5,78,9,88,0,96,18,107,8,118,5,132,7,147,14,164,0,255}},
        {2,0,{0,22,8,14,16,9,23,6,32,5,36,5,39,10,47,12,63,16,76,16,85,8,95,3,104,9,117,0,255}},
        {6,0,{5,7,12,2,24,6,38,4,55,2,68,5,85,1,100,3,113,10,123,0,255}},
        {7,0,{36,5,45,2,53,6,68,0,79,11,95,3,109,4,125,11,139,0,255}},
        {9,0,{34,10,47,4,70,1,98,4,115,10,125,4,145,2,167,12,181,0,255}},
        {11,0,{80,13,98,5,114,2,132,7,144,15,156,0,255}},
        {12,0,{61,10,77,3,92,2,112,12,129,6,153,1,181,9,255}},
        {13,0,{55,14,73,4,88,2,102,8,116,0,129,9,148,3,171,14,255}},
        {21,0,{44,10,53,3,59,1,72,6,83,10,93,3,105,0,255}},
        {23,1,{6,8,14,3,23,2,31,8,39,0,255}},
        {28,0,{68,18,71,8,73,4,76,2,79,2,82,5,85,12,88,17,100,11,106,10,109,5,112,3,115,4,118,11,121,24,255}},
        {29,0,{54,11,75,2,94,4,110,12,130,3,162,6,180,14,255}},
        {8,0,{15,18,31,6,49,2,65,3,85,9,98,18,111,0,255}},
        {10,0,{33,10,43,5,61,1,75,4,88,11,104,0,113,16,133,6,148,5,163,10,185,26,255}},
        {26,0,{83,12,94,6,105,2,117,5,125,13,137,11,149,18,170,5,185,10,255}},
        {15,0,{28,8,46,3,61,1,77,3,93,9,103,0,120,8,134,4,145,10,155,0,255}},
        {17,0,{4,17,18,10,31,6,50,5,68,8,81,16,99,13,116,6,133,4,151,9,173,0,255}},
        {22,1,{10,10,18,3,25,2,32,3,43,6,52,10,61,12,72,15,83,0,255}},
        {23,0,{50,10,68,4,86,1,104,4,119,10,129,0,255}},
        {24,0,{24,12,38,6,55,2,70,1,84,4,93,7,112,1,155,0,255}},
        {30,0,{72,0,84,12,97,5,110,2,127,6,150,0,255}},
        {31,0,{4,15,14,5,21,1,28,18,36,9,49,1,53,0,58,20,71,8,90,0,96,0,102,13,117,0,255}}
    };
    for(unsigned i=0;i<sizeof cuts/sizeof *cuts;i++){
        const unsigned char *p=cuts[i].points;
        for(;p[2]!=255;p+=2)for(int y=p[0];y<p[2];y++){
            float inset=p[1]+(p[3]-p[1])*(float)(y-p[0])/(p[2]-p[0]);
            for(int j=0;j<inset+3;j++){
                unsigned char *pixel=sheet+4*((188*cuts[i].row+y)*136+(cuts[i].left?j:135-j));
                pixel[3]*=fminf(1,fmaxf(0,j+1-inset));
                for(int c=0;c<3;c++)pixel[c]*=fminf(1,.67f+.11f*(j-inset));
            }
        }
    }
}
static GLuint smb_title_atlas(void){
    enum { pitch=136,rows=33*188 };
    if(!smb_portrait_pixels)return 0;
    unsigned char* sheet=calloc(pitch*rows,4);
    if(!sheet)return 0;
    for(int y=0;y<rows;y++)for(int x=0;x<136;x++){
        unsigned char* src=smb_portrait_pixels+4*(952*y+x);
        if(src[3]<118)continue;
        if(y>=21*188+92&&y<=21*188+102&&x<26)continue;
        memcpy(sheet+4*(pitch*y+x),src,4);
    }
    smb_title_contours(sheet);
    GLuint tex;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,pitch,rows,0,GL_RGBA,GL_UNSIGNED_BYTE,sheet);
    free(sheet);return tex;
}
static float smb_title_feather(float u){
    u=fminf(1,fmaxf(0,u));return u*u*(3-2*u);
}
/* Run the bevel into the original blade. Match its 1:20 slope and
 * soften each edge over a texel for the same filtering as the portrait. */
static void smb_title_sword(float x,float y,float unit,float alpha){
    glDisable(GL_TEXTURE_2D);
    glPushMatrix();glTranslatef(x,y,0);glScalef(unit,unit,1);
    static const float dx[]={-14,-9,-2,4,28,47};
    static const float width[]={.48f,1.24f,2.48f,2.87f,2.87f,2.87f};
    static const float opacity[]={.15f,1,1,1,1,0};
    for(int band=0;band<3;band++){
        glBegin(GL_QUAD_STRIP);
        for(int j=0;j<6;j++){
            float cy=99.05f-dx[j]*.061f;
            for(int k=band;k<=band+1;k++){
                int outer=k==0||k==3;
                float shade=outer?.88f:1;
                glColor4f(shade,shade,1,outer?0:alpha*opacity[j]);
                glVertex2f(dx[j],cy+(k<2?-1:1)*(width[j]+(outer?.58f:-.48f)));
            }
        }
        glEnd();
    }
    glPopMatrix();glEnable(GL_TEXTURE_2D);
}
/* The folded wing sits on its own plane behind the neck. Vary the
 * opening across the membrane, keeping the leading edge and shoulder fixed. */
static void smb_title_charizard(float x,float y,float size,float alpha){
    glBindTexture(GL_TEXTURE_2D,smb_title_dragon);
    glPushMatrix();glTranslatef(x-size*.5f,y,0);glScalef(size,size,1);
    for(int j=0;j<32;j++){
        glBegin(GL_QUAD_STRIP);
        for(int k=0;k<=24;k++)for(int bottom=0;bottom<=1;bottom++){
            float v=(j+bottom)/32.f,u=k?(.55f+.45f*(k-1)/23.f):0;
            float root=.59f+.114f*smb_title_feather((v-.19f)/.32f);
            float span=smb_title_feather((u-root)/.052f);
            float edge=smb_title_feather((u-.75f)/.16f);
            float open=span*((edge*.135f)-.072f)*(1-smb_title_feather((v-.28f)/.23f));
            float py=v+.04f*edge*(1-smb_title_feather((v-.21f)/.3f));
            glColor4f(1,1,1,alpha*smb_title_feather((1-v)*6)*smb_title_feather((267-y-py*size)/70));
            glTexCoord2f(u,v);glVertex2f(u+open,py);
        }
        glEnd();
    }
    glPopMatrix();
}
// Seconds into the opening call. Returning from either CSS skips the cue sheet.
#define SMB_TITLE_MELEE 1.15f
#define SMB_TITLE_SIXTY 1.94f
#define SMB_TITLE_LANDING 2.42f
#define SMB_TITLE_SETTLED 3.22f
static void smb_title_cast(GLuint portraits,float t,float half,float leave){
    // Signed horizontal offsets in a 1280x720 frame. Draw back to front.
    static const struct {int row,mirror;float x,y,w,light;} cast[]={
        {2,0,-564,-356,143,.92f},{4,0,-423,-358,144,.95f},{5,0,-279,-350,158,.92f},
        {8,1,559,-355,154,.96f},{29,1,416,-354,149,.92f},{12,1,270,-343,143,.95f},
        {21,0,-393,-244,130,1},{19,0,-270,-230,120,1},
        {10,0,552,-235,152,1},{9,1,422,-231,138,1},{11,1,277,-232,130,1},
        {3,1,-549,-270,171,1},{6,0,-589,-116,169,1},{0,0,-420,-113,138,1},{1,0,-281,-120,158,1},
        {26,0,529,-143,142,1},{32,1,423,-147,138,1},{20,1,298,-124,174,1},
        {18,1,-554,0,175,1},{28,1,-404,2,146,1},
        {24,1,455,-31,141,1},{16,0,558,-30,178,1},{25,0,580,94,144,1},
        {14,1,-565,108,156,1},{30,1,414,80,154,1},
        // Akaneia newcomers line the foreground.
        {27,0,-278,22,147,1},{13,1,275,12,146,1},
        {23,1,-413,111,116,1},{7,0,-103,18,127,1},{22,1,86,29,107,1},{15,0,-188,95,130,1},{17,1,174,99,139,1},{31,1,7,92,151,1}
    };
    if(!portraits)return;
    // Keep a common frame for both sides on wider displays.
    float frame=fminf(half,640),ratio=frame/640;
    if(half>frame){GLint viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);
        int gutter=(int)roundf(viewport[2]*(half-frame)/(2*half));
        glEnable(GL_SCISSOR_TEST);glScissor(gutter,0,viewport[2]-2*gutter,viewport[3]);
    }
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,portraits);
    for(unsigned i=0;i<sizeof cast/sizeof *cast;i++){
        // Enter in paired rows on Melee and Sixty. The last five rise
        // from below so they never sweep across the other fighters' faces.
        float cue=i<6?SMB_TITLE_MELEE-.24f:i<12?SMB_TITLE_MELEE+.02f:
                  i<18?SMB_TITLE_SIXTY-.31f:i<25?SMB_TITLE_SIXTY-.08f:
                  i<28?SMB_TITLE_SIXTY+.10f:SMB_TITLE_LANDING-.50f;
        float arrival=smb_title_feather((t-cue-.034f*(i%3))/.46f);
        if(arrival<=0)continue;
        float depth=(1-arrival)*(1-arrival);
        float x=cast[i].x*ratio*.98f,w=cast[i].w*1.19f*ratio,h=w*188/136;
        float y=cast[i].y+(i<6?5:-10)+3*sinf(t*1.3f+i);
        if(i>=28)y+=220*depth;
        x+=(x<0?-1:1)*(((i<28?depth:0)+leave*leave)*half+2*sinf(t+i));
        if(cast[i].row==27&&smb_title_dragon){
            smb_title_charizard(x+.058f*w,y,h,arrival);
            glBindTexture(GL_TEXTURE_2D,portraits);continue;
        }
        int custom=cast[i].row==31&&smb_title_sonic;
        if(custom){
            // Match the native eye line. The new square has room for all three quills.
            x-=w*.073f;w=h;
            glBindTexture(GL_TEXTURE_2D,smb_title_sonic);
        }
        glBegin(GL_QUAD_STRIP);
        for(int j=0;j<=16;j++)for(int right=0;right<2;right++){
            float v=j/16.f,py=y+v*h,px=x+w*(right-.5f);
            float a=smb_title_feather((1-v)*6)*smb_title_feather((267-py)/70);
            float light=cast[i].light;
            if(cast[i].row==9&&!right&&v>.69f)px+=w*.08f*smb_title_feather((v-.69f)/.31f);
            glColor4f(light,light,light,a*light*arrival);
            if(custom)glTexCoord2f(right,v);
            else glTexCoord2f((.5f+(right^cast[i].mirror)*135)/136.f,(cast[i].row*188+.5f+187*v)/6204.f);
            glVertex2f(px,py);
        }
        glEnd();
        if(cast[i].row==21)smb_title_sword(x-w*.5f,y,w/136,arrival);
        if(custom)glBindTexture(GL_TEXTURE_2D,portraits);
    }
    if(half>frame)glDisable(GL_SCISSOR_TEST);
}
static void smb_title_plate(float width,float height,float r,float g,float b,float shadow,int face){
    // Keep every colour stop parallel to the slanted rim. The outer
    // texel blends into the layer below, including the four corners.
    static const float v[]={-1,-.94f,-.75f,-.48f,-.21f,0,.16f,.38f,.70f,.94f,1};
    glDisable(GL_TEXTURE_2D);
    for(int j=0;j<10;j++){
        glBegin(GL_QUAD_STRIP);
        for(int edge=0;edge<4;edge++)for(int k=j;k<=j+1;k++){
            float u=v[k],y=u*height,side=edge<2?-1:1;
            float rim=(edge==0||edge==3);
            float light=1-(1-shadow)*(.5f+.5f*u);
            float gleam=0;
            if(face){
                float lower=smb_title_feather((u+.31f)/.61f);
                float wash=smb_title_feather((u+.95f)/.95f);
                light=1-.28f*wash-.37f*lower-.15f*fmaxf(0,u);
                gleam=.14f*(1-wash)+.04f*lower;
            }
            float a=(k==0||k==10||rim)?0:1;
            glColor4f(r*light+gleam,g*light+gleam,b*light+gleam,a);
            glVertex2f(side*(width+rim*1.35f-.65f)-10*u,y);
        }
        glEnd();
    }
}
static float smb_title_mode_x(int side,float hot){return (side?1:-1)*(235-15*hot);}
static float smb_title_mode_scale(float hot){return .92f+hot*.15f;}
/* Title lettering on a 10 x 14 grid. Each outline is a sequence of
 * hex coordinate pairs, with h=3.5 and i=6.5 for centered stems.
 * A space separates the counter from the face. */
static GLuint smb_title_type;
static const char smb_title_letters[]="ADELNOPRSTUVY";
static GLuint smb_title_typeface(void){
    static const char *outlines[]={
        "0e032080a3ae7e7a3a3e 433437777463", // A
        "0070a3ab7e0e 3363747a6b3b", // D
        "00a09333369689393babae0e", // E
        "00303babae0e", // L
        "00307870a0ae7e363e0e", // N
        "2080a2ac8e2e0c02 4363747a6b4b3a34", // O
        "0080a2a789393e0e 33737636", // P
        "0080a2a779ae7e49393e0e 33737636", // R
        "20a093333586a8ac8e0e1b7b79280602", // S
        "00a0a3i3ieheh303", // T
        "00303a4b6b7a70a0ac8e2e0c", // U
        "00305a70a07e3e", // V
        "00305570a0i8ieheh8" // Y
    };
    enum { W=512,H=640 };
    unsigned char* a=calloc(W*H,1);if(!a)return 0;
    for(int glyph=0;smb_title_letters[glyph];glyph++){
        for(int y=0;y<140;y++){
            int cuts[32],n=0;
            for(const char* p=outlines[glyph];*p;){
                const char* start=p;
                do{
                    const char* next=p[2]&&p[2]!=' '?p+2:start;
                    int v[4]={p[0],p[1],next[0],next[1]};
                    for(int k=0;k<4;k++)v[k]=v[k]=='h'?35:v[k]=='i'?65:10*(v[k]>='a'?v[k]-'a'+10:v[k]-'0');
                    if((v[1]>y)!=(v[3]>y)){
                        int x=(int)(v[0]+.5f+(v[2]-v[0])*(y+.5f-v[1])/(v[3]-v[1]));
                        int j=n++;while(j&&cuts[j-1]>x){cuts[j]=cuts[j-1];j--;}cuts[j]=x;
                    }
                    p+=2;
                }while(*p&&*p!=' ');
                if(*p)p++;
            }
            unsigned char* line=a+((glyph/4)*160+y+10)*W+(glyph%4)*128+14;
            for(int j=0;j+1<n;j+=2)memset(line+cuts[j],255,cuts[j+1]-cuts[j]);
        }
    }
    GLuint tex;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    for(int level=0;level<=4;level++){
        int w=W>>level,h=H>>level;
        glTexImage2D(GL_TEXTURE_2D,level,GL_ALPHA,w,h,0,GL_ALPHA,GL_UNSIGNED_BYTE,a);
        for(int y=0;y<h/2;y++)for(int x=0;x<w/2;x++){
            unsigned char* q=a+2*(y*w+x);
            a[y*w/2+x]=(q[0]+q[1]+q[w]+q[w+1]+2)/4;
        }
    }
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,4);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    free(a);return tex;
}
// Use one scale for both axes. Tracking and spaces never squeeze individual words.
static float smb_title_word_width(const char* text,float height){
    float units=0;
    for(;*text;text++)units+=*text==' '?6.f:12.5f;
    return (units-2.5f)*height/14;
}
static void smb_title_word(const char* text,float cx,float cy,float height,int gold){
    float unit=height/14,left=cx-.5f*smb_title_word_width(text,height);
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,smb_title_type);
    glBegin(GL_QUADS);
    for(int pass=0;pass<6;pass++){
      float x=left;
      for(const char* p=text;*p;p++){
        if(*p==' '){x+=6*unit;continue;}
        const char* letter=strchr(smb_title_letters,*p);if(!letter)continue;
        int id=(int)(letter-smb_title_letters);
        static const float dx[]={0,-1,1,0,0,0},dy[]={2.7f,0,0,-1,1,0};
        static const float stops[]={0,.21f,.50f,.54f,1};
        static const float silver[][3]={{1,1,1},{1,1,1},{.88f,.95f,1},{.61f,.76f,.92f},{.96f,1,1}};
        static const float amber[][3]={{1,1,.88f},{1,.98f,.72f},{1,.82f,.27f},{1,.59f,.05f},{1,.9f,.37f}};
        for(int b=0;b<(pass==5?4:1);b++)for(int k=0;k<4;k++){
            int right=k==1||k==2,stop=b+(k>=2);
            float v=pass==5?stops[stop]:(float)(k>=2);
            if(pass==5)glColor3fv(gold?amber[stop]:silver[stop]);
            else glColor4f(.012f,.014f,.052f,.95f);
            glTexCoord2f((128*(id%4)+2+124*right)/512.f,(160*(id/4)+160*v)/640.f);
            glVertex2f(x+dx[pass]+unit*(12.4f*right-1.2f)+(.5f-v)*height*.21f,cy+dy[pass]+unit*(16*v-8));
        }
        x+=12.5f*unit;
      }
    }
    glEnd();
}
static void smb_title_credits(float focus){
    for(int side=0;side<2;side++){
        float hot=side?focus:1-focus,s=smb_title_mode_scale(hot);
        glPushMatrix();glTranslatef(smb_title_mode_x(side,hot),240-6*hot,0);glScalef(s,s,1);
        glTranslatef(0,5,0);smb_title_plate(177,36,.015f,.012f,.04f,.4f,0);glTranslatef(0,-5,0);
        smb_title_plate(176,35,.44f+.56f*hot,.51f+.36f*hot,.74f-.46f*hot,.66f,0);
        float light=.56f+.44f*hot;
        smb_title_plate(173,32,side?.98f*light:.03f,side?.13f:.58f*light,side?.34f*light:light,.18f,1);
        smb_title_word(side?"ROYALE":"ADVENTURE",0,-12,26,0);
        smb_castle_text_face(rfont,side?"3 MODES   /   UP TO 8 FIGHTERS":"1-4 PLAYERS   /   120 POWER STARS",0,7,16,1,1);
        glPopMatrix();
    }
    smb_castle_text_face(rfont,"SUPER MARIO 64     /     SUPER SMASH BROS. MELEE",0,283,17,1,1);
    smb_castle_text_face(rfont,"ORIGINAL GAMES BY NINTENDO AND HAL LABORATORY, INC.",0,305,14,1,1);
    smb_castle_text_face(rfont,"0.8.0 beta1    /    GitHub    /    memelees    +    smallbatchworks",0,326,16,1,1);
}
static void smb_title_banner(float pulse,float t){
    glDisable(GL_TEXTURE_2D);
    // Two illuminated wings under a continuous, bevelled centre plate.
    for(int side=-1;side<=1;side+=2){
        glPushMatrix();glScalef(side,1,1);
        float r=side<0?.07f:.94f,g=side<0?.64f:.08f,b=side<0?1:.24f;
        glBegin(GL_TRIANGLE_STRIP);
        glColor4f(r,g,b,0);glVertex2f(189,-23);glVertex2f(180,0);
        glColor4f(r,g,b,.94f);glVertex2f(150,-28);glVertex2f(140,0);
        glColor4f(r,g,b,.45f);glVertex2f(183,27);glEnd();
        for(int layer=0;layer<3;layer++){
            float w=163-3*layer,h=29-2*layer;
            glBegin(GL_TRIANGLE_STRIP);
            if(!layer)glColor3f(.025f,.012f,.06f);
            else if(layer==1)glColor3f(1,.96f,.72f);
            else glColor3f(.19f,.24f,.42f);
            glVertex2f(0,-h);glVertex2f(w-16,-h);
            if(layer==1)glColor3f(1,.65f,.14f);
            if(layer==2)glColor3f(.075f,.085f,.21f);
            glVertex2f(0,0);glVertex2f(w,0);
            if(layer==1)glColor3f(.77f,.39f,.06f);
            if(layer==2)glColor3f(.012f,.012f,.052f);
            glVertex2f(0,h);glVertex2f(w-16,h);glEnd();
        }
        // Fade into the bevel on all four sides, including the diagonal ends.
        for(int band=0;band<4;band++){
            static const float y[]={-25,-17,0,17,25},gain[]={0,.85f,1,.85f,0};
            glBegin(GL_QUAD_STRIP);
            for(int j=0;j<=16;j++)for(int k=band;k<=band+1;k++){
                float u=j/16.f,edge=157-16*fabsf(y[k])/25;
                float strength=smb_title_feather(u/.79f)*smb_title_feather((1-u)/.29f);
                glColor4f(r,g,b,.44f*strength*gain[k]);
                glVertex2f(24+u*(edge-24),y[k]);
            }
            glEnd();
        }
        for(int i=0;i<2;i++){
            float x=152+15*i-2*pulse;
            glBegin(GL_TRIANGLE_STRIP);glColor3f(1,1,.84f);
            glVertex2f(x,-22);glVertex2f(x+10,-22);
            glColor3f(i?r:1,i?g:.75f,i?b:.09f);
            glVertex2f(x+12,0);glVertex2f(x+22,0);
            glColor3f(i?r*.45f:.91f,i?g*.45f:.36f,i?b*.45f:.04f);
            glVertex2f(x,22);glVertex2f(x+10,22);glEnd();
        }
        glPopMatrix();
    }
    float shine=fmodf(t*.37f+.32f,1)*600-300;
    if(fabsf(shine)<140){
        glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        smb_title_glint(shine,-26,15,.7f*(1-fabsf(shine)/140));
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    }
}
static void smb_title_draw(GLuint bg,GLuint portraits,float t,float leave,int w,int h,int keyboard,float focus,
                           float hold,float shutdown){
    float scale=fminf(w/960.f,h/720.f),half=w/(2*scale),tall=h/(2*scale);
    glViewport(0,0,w,h);glMatrixMode(GL_PROJECTION);glLoadIdentity();
    glOrtho(-half,half,tall,-tall,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
    glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);
    glPushMatrix();glTranslatef(0,-48,0);smb_title_sky(t,half,tall+48);glPopMatrix();
    /* Two depth bands curve out of the tunnel behind the cast. */
    if(t<SMB_TITLE_SETTLED){
        float fade=smb_title_feather(t/.45f)*smb_title_feather((SMB_TITLE_SETTLED-t)/.85f)*(1-leave)*(1-shutdown);
        glDisable(GL_TEXTURE_2D);glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        glBegin(GL_TRIANGLES);
        for(int i=0;i<104;i++){
            float z=fmodf(i*.618034f+t*(.42f+.11f*(i%3))+.045f*t*t,1);
            float a=i*2.39996f+.44f*t+.48f*z*z;
            float d=.055f+1.38f*z*z*z,dx=half*cosf(a),dy=tall*sinf(a);
            float x=dx*d,y=dy*d-48,tail=.084f*z*z;
            float width=(.6f+1.45f*z)*sinf(z*3.14159f);
            glColor4f(.42f,.65f,1,0);glVertex2f(x-dx*tail-dy*.013f*z,y-dy*tail+dx*.013f*z);
            glColor4f(1,i%4?.87f:.65f,i%4?1:.35f,.55f*fade*sinf(z*3.14159f));
            glVertex2f(x-width*sinf(a),y+width*cosf(a));glVertex2f(x+width*sinf(a),y-width*cosf(a));
        }
        glEnd();glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    }
    // On exit the portraits part first. Let the logo recede into the grid last.
    float scatter=smb_title_feather(shutdown/.77f);
    float retract=smb_title_feather(shutdown/.46f);
    float recede=smb_title_feather((shutdown-.14f)/.72f);
    smb_title_cast(portraits,t,half,leave+scatter*1.42f);
    // Super fills the centre. Lift the mark into the header on Melee,
    // leaving the middle clear for the cast and the final prompt.
    float pulse=.5f+.5f*sinf(t*3.6f);
    float entrance=smb_title_feather(t/.38f);
    float lift=smb_title_feather((t-.68f)/(SMB_TITLE_MELEE-.68f));
    float meleeBeat=1-smb_title_feather(fabsf(t-SMB_TITLE_MELEE)/.20f);
    float sixtyBeat=1-smb_title_feather(fabsf(t-SMB_TITLE_SIXTY)/.21f);
    float land=1-smb_title_feather(fabsf(t-SMB_TITLE_LANDING)/.21f);
    float bloom=1-smb_title_feather(fabsf(t-.38f)/.30f);
    float zoom=358*fminf(1,half/574)*(entrance*(1+.43f*(1-lift)+.09f*bloom)
                                     +.09f*meleeBeat+.052f*sixtyBeat+leave*leave*1.3f);
    zoom*=1-recede;
    glPushMatrix();glTranslatef(4,-202*lift*(1-recede)+4*sinf(2.2f*t),0);
    glRotatef(-9*(1-entrance)+.6f*sinf(1.3f*t),0,0,1);
    if(smb_menu_logo)smb_select_sprite(smb_menu_logo,-zoom/2,-zoom/2,zoom,zoom,0,0,1024,1024,1024,1024);
    else smb_select_sprite(bg,-zoom/2,-zoom/2,zoom,zoom,28,4,95,95,960,720);
    glDisable(GL_TEXTURE_2D);glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    const float gx[]={-.38f,.241f,.185f,-.145f},gy[]={-.15f,-.34f,.065f,.26f};
    for(int i=0;i<4;i++){
        float a=fmaxf(0,1-5*fabsf(fmodf(t+4-i*1.05f,4.2f)-.5f));
        if(a>0)smb_title_glint(zoom*gx[i],zoom*gy[i],42*a,a);
    }
    if(land>0)smb_title_glint(-.148f*zoom,.26f*zoom,78*land,land);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glPopMatrix();
    if(meleeBeat>0)smb_select_rect(-half,-tall,2*half,2*tall,1,.92f,.77f,.18f*meleeBeat*meleeBeat);
    if(t>SMB_TITLE_LANDING||hold>0){
        float reveal=smb_title_feather((t-SMB_TITLE_LANDING)/.31f);
        float settle=1-smb_title_feather(fabsf(t-2.78f)/.14f);
        // A quit hold during the opening follows the logo up from below.
        glPushMatrix();glTranslatef(8,-21+leave*280+282*(1-lift),0);
        float size=.974f*fminf(1,half/635)*reveal*(1+.055f*settle);
        if(hold>0)size=.974f*fminf(1,half/635);
        glScalef(size*(1-retract),size*(1-retract),1);
        const float face_size=36.f;
        smb_title_banner(pulse,t);
        if(hold>0){
            if(shutdown>0)r_label("EXITING",0,-17,26,180);
            else{
                r_label("HOLD",-63,-17,24,66);
                if(!keyboard&&prompt_style)prompt_icon(rfont,"B",-10,-4,face_size,face_size);
                else ui_key(keyboard?"ESC":"B",-10,-5,38);
                r_label("TO EXIT",56,-17,24,81);
            }
            smb_select_rect(-104,16,208,4,.03f,.025f,.065f,1);
            smb_select_rect(-104,16,208*hold,4,1,.77f,.17f,1);
        }else if(!keyboard&&prompt_style){
            const float cap=21.25f,slot=46;
            float lhs=smb_title_word_width("PRESS",cap),rhs=smb_title_word_width("TO START",cap);
            smb_title_word("PRESS",-.5f*(rhs+slot),0,cap,1);
            prompt_icon(rfont,"A",.5f*(lhs-rhs),0,face_size,face_size);
            smb_title_word("TO START",.5f*(lhs+slot),0,cap,1);
        }else smb_title_word(keyboard?"PRESS ENTER":"PRESS START",0,0,26,1);
        glPopMatrix();
    }
    if(t>SMB_TITLE_LANDING-.31f){
        float rise=smb_title_feather((t-SMB_TITLE_LANDING+.31f)/.52f);
        glPushMatrix();glTranslatef(0,(tall+200)*(1-rise+leave*leave+retract),0);
        smb_title_credits(focus);glPopMatrix();
    }
    if(t<.33f)smb_select_rect(-half,-tall,2*half,2*tall,0,0,0,1-t*3);
    if(shutdown>0){
        float dim=smb_title_feather((shutdown-.19f)/.71f);
        smb_select_rect(-half,-tall,2*half,2*tall,0,0,0,dim);
    }else if(leave>0){
        // Sweep a team-coloured edge across the outgoing scene.
        float span=half+tall*.34f+140,front=span*(2*smb_title_feather(leave)-1);
        glDisable(GL_TEXTURE_2D);glPushMatrix();glScalef(focus>.5f?-1:1,1,1);
        glBegin(GL_QUADS);
        for(int stripe=0;stripe<3;stripe++){
            float edge=front+(stripe==0?91:stripe==1?16:0);
            if(!stripe)glColor4f(.06f+.83f*focus,.4f-.34f*focus,1-.78f*focus,.94f);
            else if(stripe==1)glColor3f(1,.74f,.19f);
            else glColor3f(0,0,0);
            glVertex2f(-span,-tall);glVertex2f(edge+tall*.34f,-tall);
            glVertex2f(edge-tall*.34f,tall);glVertex2f(-span,tall);
        }
        glEnd();glPopMatrix();
    }
}
static int smb_title_hit(SDL_Window* window,int x,int y,float focus){
    int w,h;SDL_GetWindowSize(window,&w,&h);
    if(w<=0||h<=0)return -1;
    float scale=fminf(w/960.f,h/720.f),mx=(x-.5f*w)/scale,my=(y-.5f*h)/scale;
    for(int side=0;side<2;side++){
        float hot=side?focus:1-focus,s=smb_title_mode_scale(hot);
        float dy=(my-240+6*hot)/s,dx=(mx-smb_title_mode_x(side,hot))/s+dy*10/35;
        if(fabsf(dx)<=176&&fabsf(dy)<=35)return side;
    }
    float size=.974f*fminf(1,w/(1270.f*scale));
    float dy=fabsf(my+21)/size;
    return dy<=29&&fabsf(mx-8)/size<=189-.55f*dy?2:-1;
}
static GLuint smb_title_portrait(const char* name){
    const char* logo=getenv("SMB_LOGO");if(!logo)return 0;
    size_t prefix=strlen(logo);
    while(prefix&&logo[prefix-1]!='/'&&logo[prefix-1]!='\\')prefix--;
    char path[1024];
    if(prefix+strlen(name)>=sizeof path)return 0;
    memcpy(path,logo,prefix);strcpy(path+prefix,name);
    FILE* f=fopen(path,"rb");if(!f)return 0;
    Uint32 size[2];GLuint portrait=0;
    if(!fseek(f,0,SEEK_END)&&ftell(f)==8+1254*1254*4&&!fseek(f,0,SEEK_SET)&&
        fread(size,4,2,f)==2&&size[0]==1254&&size[1]==1254)
        portrait=smb_select_texture(size[0],size[1],f);
    fclose(f);return portrait;
}
// A fresh down event owns the hold. A button still held from either CSS
// cannot start another countdown, and another player's release cannot end it.
typedef struct {
    Uint64 since;
    SDL_Scancode key;
    SDL_JoystickID pad;
} SmbTitleHold;
static void smb_title_hold_event(SmbTitleHold* hold,const SDL_Event* e){
    if(hold->since){
        if(hold->key){
            if(e->type==SDL_KEYUP&&e->key.keysym.scancode==hold->key)hold->since=0;
        }else if((e->type==SDL_CONTROLLERBUTTONUP&&e->cbutton.button==SDL_CONTROLLER_BUTTON_B&&
                  e->cbutton.which==hold->pad)||
                 (e->type==SDL_CONTROLLERDEVICEREMOVED&&e->cdevice.which==hold->pad))hold->since=0;
    }else if(e->type==SDL_KEYDOWN&&!e->key.repeat){
        SDL_Scancode k=e->key.keysym.scancode;
        if(k==SDL_SCANCODE_ESCAPE||k==SDL_SCANCODE_B||k==SDL_SCANCODE_BACKSPACE){
            hold->key=k;hold->since=SDL_GetPerformanceCounter();
        }
    }else if(e->type==SDL_CONTROLLERBUTTONDOWN&&e->cbutton.button==SDL_CONTROLLER_BUTTON_B){
        hold->key=SDL_SCANCODE_UNKNOWN;hold->pad=e->cbutton.which;hold->since=SDL_GetPerformanceCounter();
    }
}
// Padded body glyphs occupy the free lower-right area of the castle atlas.
static void smb_about_line(const char* text,float y){
    const float scale=18.f/64;
    float x=-.5f*smb_castle_text_width(text,18,1);
    for(;*text;text++){
        unsigned ch=(unsigned char)*text;
        if(ch<32||ch>126)ch='?';
        unsigned i=ch-32;
        if(ch!=' ')smb_select_sprite(rfont,x-8*scale,y,80*scale,80*scale,
            1024+(i%12)*80+.5f,320+(i/12)*80+.5f,79,79,2048,1024);
        x+=smb_castle_widths[1][ch]*scale/64;
    }
}
static void smb_about(float half,float tall,int keyboard,int open){
    if(!open){
        float x=half-86;
        smb_select_rect(x-73,tall-41,146,30,.018f,.035f,.09f,.94f);
        smb_select_rect(x-73,tall-41,3,30,1,.72f,.14f,1);
        ui_key(keyboard?"F1":"VIEW",x-47,tall-26,34);
        r_label("ABOUT",x+17,tall-35,18,82);
        return;
    }
    smb_select_rect(-half,-tall,2*half,2*tall,.005f,.008f,.042f,.88f);
    smb_select_rect(-414,-284,828,568,.24f,.53f,.88f,1);
    smb_select_rect(-411,-281,822,562,.025f,.046f,.115f,1);
    smb_select_rect(-411,-281,822,86,.035f,.22f,.36f,1);
    smb_select_rect(-411,-281,822,44,.08f,.45f,.60f,1);
    for(int j=0;j<6;j++){
        float x=255+21*j;
        glPushMatrix();glTranslatef(x,-239,0);glRotatef(19,0,0,1);
        smb_select_rect(-6,-40,12,80,.65f,.91f,1,.10f+.04f*j);
        glPopMatrix();
    }
    glDisable(GL_TEXTURE_2D);
    glColor4f(.75f,.98f,1,.88f);smb_select_emblem(-326,-240,32);
    smb_castle_title(rfont,"ABOUT THE GAME",0,-267,53);
    smb_select_rect(-411,-198,822,4,1,.77f,.16f,1);
    r_label("SUPER MELEE 64    /    COMMUNITY EDITION    /    0.8.0 beta1",0,-177,24,750);
    const char* title[]={"ADVENTURE    /    1-4 PLAYERS","MELEE ROYALE    /    UP TO 8 FIGHTERS","PROJECT CREDITS"};
    const char* detail[]={
        "Bring your fighter into Peach's Castle and explore the courses in 3D.",
        "Switch fighters in the castle and collect all 120 Power Stars.",
        "Escape the closing ring in Course Royale or face the Hands in Arena Smash.",
        "Pair up in Bowser Duos. Defeat Bowser and claim the Power Star to win.",
        "Original project    /    github.com/memelees/super-melee-64",
        "Community Edition    /    smallbatchworks"};
    for(int i=0;i<3;i++){
        float y=-132+i*113;
        smb_select_rect(-380,y,760,101,.05f,.075f,.16f,1);
        glDisable(GL_TEXTURE_2D);glBegin(GL_QUADS);
        glColor4f(i?1:.09f,i==1?.09f:.6f,i? .14f:1,.36f);
        glVertex2f(-375,y);glVertex2f(-375,y+101);
        glColor4f(.11f,.22f,.48f,.05f);
        glVertex2f(375,y+101);glVertex2f(375,y);glEnd();
        smb_select_rect(-375,y,755,1,.53f,.76f,1,.5f);
        smb_castle_title(rfont,i==0?"01":i==1?"02":"03",-340,y+4,27);
        smb_select_rect(-380,y,5,101,i==0?.12f:1,i==1?.12f:.72f,i==0?1:.23f,1);
        r_label(title[i],0,y+7,25,728);
        for(int j=0;j<2;j++)smb_about_line(detail[2*i+j],y+41+25*j);
    }

    ui_guide(keyboard?"ESC":"B","BACK",0,240,174);
}
/* 0 closes the game, 1 opens Adventure, 2 opens Royale. */
static int smb_title(SDL_Window* window,GLuint bg,SmbSelectAudio* audio,int test,int initial){
    static int played;
    int intro=!played,choice=!!initial,quit=0,about=0;
    float focus=choice;
    GLuint portraits=smb_title_atlas();
    smb_title_type=smb_title_typeface();
    smb_title_sonic=smb_title_portrait("title-sonic.rgba");
    smb_title_dragon=smb_title_portrait("title-charizard.rgba");
    SDL_SetRelativeMouseMode(SDL_FALSE);
    SDL_ShowCursor(SDL_ENABLE);
    int keyboard=smb_controller_choose(0)<0;
    SDL_GameController* device=NULL;
    if(intro)smb_title_voice(audio);
    played=1;
    Uint32 start=SDL_GetTicks(),last=start,out=0;
    SmbTitleHold hold={0};
    int exiting=0;
    Uint64 frequency=SDL_GetPerformanceFrequency();
    fprintf(stderr,"SMB TITLE open intro=%d portrait=%d wing=%d\n",intro,!!smb_title_sonic,!!smb_title_dragon);
    for(;;){
        Uint32 now=SDL_GetTicks();
        if(device&&!SDL_GameControllerGetAttached(device)){SDL_GameControllerClose(device);device=NULL;keyboard=1;}
        if(!device){
            int n=smb_controller_choose(0);
            if(n>=0){device=SDL_GameControllerOpen(n);if(device)keyboard=0;}
        }
        int w,h;SDL_GL_GetDrawableSize(window,&w,&h);
        SDL_Event e;int enter=0,old=choice;
        while(SDL_PollEvent(&e)){
            if(e.type==SDL_QUIT){quit=1;break;}
            if(!test&&e.type==SDL_WINDOWEVENT){
                if(e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){smb_css_away=1;hold.since=0;}
                if(e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED)smb_css_away=0;
            }
            if(out||test||smb_css_away||enter)continue;
            int keydown=e.type==SDL_KEYDOWN&&!e.key.repeat?e.key.keysym.scancode:0;
            int btn=e.type==SDL_CONTROLLERBUTTONDOWN?e.cbutton.button:-1;
            if(keydown==SDL_SCANCODE_F1||btn==SDL_CONTROLLER_BUTTON_BACK||
               (about&&(btn==SDL_CONTROLLER_BUTTON_B||keydown==SDL_SCANCODE_ESCAPE||
                        keydown==SDL_SCANCODE_B||keydown==SDL_SCANCODE_BACKSPACE))){
                keyboard=!!keydown;hold.since=0;about=!about;
                smb_select_audio_play(audio,about?3:4);continue;
            }
            if(about)continue;
            smb_title_hold_event(&hold,&e);
            if(hold.since){keyboard=hold.key!=SDL_SCANCODE_UNKNOWN;continue;}
            if(e.type==SDL_KEYDOWN&&!e.key.repeat){
                keyboard=1;
                SDL_Scancode key=e.key.keysym.scancode;
                if(key==SDL_SCANCODE_LEFT||key==SDL_SCANCODE_RIGHT)choice=key==SDL_SCANCODE_RIGHT;
                if(key==SDL_SCANCODE_RETURN||key==SDL_SCANCODE_KP_ENTER||key==SDL_SCANCODE_SPACE)enter=1;
            }
            if(e.type==SDL_CONTROLLERAXISMOTION&&abs(e.caxis.value)>16500&&e.caxis.axis<=SDL_CONTROLLER_AXIS_RIGHTY){
                keyboard=0;
                if(e.caxis.axis==SDL_CONTROLLER_AXIS_LEFTX)choice=e.caxis.value>0;
            }
            if(e.type==SDL_CONTROLLERBUTTONDOWN){
                keyboard=0;
                int b=e.cbutton.button;
                if(b==SDL_CONTROLLER_BUTTON_DPAD_LEFT||b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)choice=b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
                if(b==SDL_CONTROLLER_BUTTON_START||b==SDL_CONTROLLER_BUTTON_A)enter=1;
            }
            int click=e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT;
            if(click||e.type==SDL_MOUSEMOTION){
                int hit=smb_title_hit(window,click?e.button.x:e.motion.x,click?e.button.y:e.motion.y,focus);
                if(hit==0||hit==1)choice=hit;
                if(click&&hit>=0)enter=1;
            }
        }
        if(quit)break;
        if(w<=0||h<=0){
            if(exiting&&now-out>=SMB_TITLE_EXIT_MS){quit=1;break;}
            hold.since=0;SDL_Delay(20);continue;
        }
        Uint64 clock=SDL_GetPerformanceCounter();
        float progress=hold.since?fminf(1,(clock-hold.since)/(SMB_TITLE_HOLD*frequency)):0;
        if(!out&&smb_select_quit_elapsed(hold.since,clock,frequency)){
            out=now;exiting=1;SDL_ShowCursor(SDL_DISABLE);
            smb_title_audio_exit(audio);
            fprintf(stderr,"SMB TITLE exit hold=%.3f\n",(double)(clock-hold.since)/frequency);
        }
        if(!out&&old!=choice)smb_select_audio_play(audio,1);
        focus+=(choice-focus)*(1-expf(-.016f*(now-last)));last=now;
        float elapsed=(now-start)*.001f,t=elapsed+(intro?0:SMB_TITLE_SETTLED);
        int keys=prompt_device(device,keyboard);
        if(!out&&(enter||(test&&elapsed>=(intro?3.4f:.65f)))){
            if(test){
                smb_title_draw(bg,portraits,t,0,w,h,keys,focus,0,0);r_snapshot("title",w,h);
                if(getenv("SMB_TITLE_TEST")){
                    smb_title_draw(bg,portraits,7.5f,0,w,h,keys,focus,.48f,0);r_snapshot("exitHold",w,h);
                    smb_title_draw(bg,portraits,7.5f,0,w,h,keys,1-focus,0,0);r_snapshot("titleNext",w,h);
                    float scale=fminf(w/960.f,h/720.f);
                    smb_about(w/(2*scale),h/(2*scale),keys,1);r_snapshot("about",w,h);
                }
            }
            if(audio->device){
                SDL_LockAudioDevice(audio->device);audio->skip_call=1;SDL_UnlockAudioDevice(audio->device);
            }
            out=now;smb_select_audio_play(audio,audio->clip[5]?5:3);
        }
        float leave=out&&!exiting?fminf(1,(now-out)/450.f):0;
        float shutdown=exiting?fminf(1,(now-out)/(float)SMB_TITLE_EXIT_MS):0;
        smb_title_draw(bg,portraits,t,leave,w,h,keys,focus,progress,shutdown);
        if(!out&&(about||(t>=SMB_TITLE_SETTLED&&!hold.since))){
            float scale=fminf(w/960.f,h/720.f);
            smb_about(w/(2*scale),h/(2*scale),keys,about);
        }
        SDL_GL_SwapWindow(window);
        if(shutdown>=1){quit=1;break;}
        if(leave>=1)break;
        Uint32 frame=SDL_GetTicks()-now;
        if(frame<16)SDL_Delay(16-frame);
    }
    if(device)SDL_GameControllerClose(device);
    if(portraits)glDeleteTextures(1,&portraits);
    if(smb_title_type){glDeleteTextures(1,&smb_title_type);smb_title_type=0;}
    if(smb_title_dragon){glDeleteTextures(1,&smb_title_dragon);smb_title_dragon=0;}
    if(smb_title_sonic){glDeleteTextures(1,&smb_title_sonic);smb_title_sonic=0;}
    if(quit)return 0;
    SDL_SetRelativeMouseMode(smb_css_away?SDL_FALSE:SDL_TRUE);
    SDL_ShowCursor(smb_css_away?SDL_ENABLE:SDL_DISABLE);
    setenv("SMB_TITLE_STARTED","1",1);
    smb_css_fade_in=1;
    fprintf(stderr,"SMB TITLE start gl_error=%u route=%d\n",(unsigned)glGetError(),choice);
    return choice+1;
}

static void smb_title_button(float ex,int keyboard,int hover,Uint64 hold){
    float x=838+ex;
    ui_panel(U_NAVY,x,25,100,34,hold!=0,hover);
    ui_key(keyboard?"ESC":"B",x+23,42,32);
    r_label("HOLD FOR",x+68,27,12,53);
    r_label("TITLE",x+68,39,17,54);
    if(hold){
        float p=fminf(1,(SDL_GetPerformanceCounter()-hold)/(SMB_TITLE_HOLD*SDL_GetPerformanceFrequency()));
        smb_select_rect(x,60,100*p,3,1,.74f,.1f,1);
    }
}
static int r_match_hit(float x,float y){
    for(int i=0;i<7;i++)if(smb_select_inside(x,y,164,144+i*67,632,58))return i;
    return -1;
}
static void r_match_panel(float ex,float ey,int row,int keys,const char** shortcuts,const char* setup_key,const char* duration){
    smb_select_rect(-ex,-ey,960+2*ex,720+2*ey,.004f,.01f,.045f,.90f);
    smb_select_rect(146,59,668,570,.27f,.44f,.69f,1);
    smb_select_rect(148,61,664,566,.025f,.044f,.097f,1);
    ui_panel(1+royale.mode,152,65,656,64,1,0);
    ui_stripes(176,80,34,7,.63f);
    smb_castle_title(rfont,"MATCH SETUP",480,75,42);
    smb_select_rect(156,129,648,3,1,.74f,.14f,1);
    char cpu[12],stocks[12];
    snprintf(cpu,sizeof cpu,"%u",royale.level);
    snprintf(stocks,sizeof stocks,"%u",royale.stocks);
    const char* label[]={"MODE","ITEM SWITCH","CPU LEVEL","RANDOM CPUS","STOCKS","TIME","BACK"};
    const char* value[]={r_style[royale.mode],royale.items?r_presets[royale.preset]:"OFF",cpu,"SHUFFLE",stocks,duration};
    for(int i=0;i<=6;i++){
        int y=144+67*i;
        ui_panel(i==0?1+royale.mode:i==6?U_WINE:U_NAVY,164,y,632,58,row==i,row==i);
        ui_key(i==6?(keys?"ESC":"B"):i==4?(keys?"TAB":"X"):shortcuts[i],222,y+29,76);
        if(i==6){r_label("BACK",480,y+14,30,210);ui_key(setup_key,738,y+29,76);continue;}
        r_label(label[i],374,y+16,26,192);
        smb_select_rect(482,y+10,1,38,.67f,.83f,1,.34f);
        r_label(value[i],637,y+13,31,263);
        if(i==3)ui_dice(530,y+29);
    }
}
static int r_lobby(SDL_Window* window,SmbSelectCell* cells,GLuint bg,GLuint atlas,GLuint portraits,int runtime,SmbSelectAudio* audio,int trigger_latch[2],int* keys,
                   SmbLocalBoard* adventure,Uint64* cursor_clock){
    int match=0,option=0,match_mouse=0,match_move=0;
    float match_x=0,match_y=0;
    int panel=0,rules=0,cell=38,item_pointer=0;
    float item_x=0,item_y=0;
    GLuint outgoing=0;
    Uint64 fade_start=0;
    int page=0,focus=0,confirm=0,ticks=0;
    RoyaleRecord preview={0};
    CareerView stats={0};
    int preview_key=-1,preview_ok=0;
    Uint64 back_since=0;
    int back_key=0,show_title=0,exit_game=0;
    SDL_JoystickID back_pad=-1;
    RoyaleTriggerKeys bindings={0};r_trigger_keys(&bindings);
    SmbLocalBoard board;local_open(&board,cells,audio,royale.p,1);
    SmbLocalHand* leader=&board.hand[0];
    if(adventure)local_copy_positions(&board,adventure);
    Uint64 switch_start=adventure?SDL_GetPerformanceCounter():0;
    int pointer=0;
    const char* test=getenv("SMB_SMOKE")?getenv("SMB_ROYALE_TEST"):NULL;
    SDL_Joystick* test_pad=NULL;
    if(test){
        test_pad=local_check(&board);
        if(test_pad){leader->x=24;leader->y=440;} /* Recall away from any token. */
        int scenario=atoi(test);
        royale.mode=(scenario/100)%3;royale.map=scenario%(100)%(royale.mode?3:16);
        if(getenv("SMB_R_CPU")){
            int level=atoi(getenv("SMB_R_CPU"));
            if(level>=1&&level<=9)royale.level=level;
        }
        if(getenv("SMB_R_TIMER"))royale.timer_option=(unsigned)atoi(getenv("SMB_R_TIMER"))%9;
        if(getenv("SMB_R_STOCKS"))royale.stocks=1+(unsigned)(atoi(getenv("SMB_R_STOCKS"))-1)%5;
        if(getenv("SMB_R_FREQUENCY"))royale.frequency=(unsigned)atoi(getenv("SMB_R_FREQUENCY"))%R_FREQ_COUNT;
        if(getenv("SMB_R_NO_ITEMS")||!royale.frequency)royale.items=0;
    }
    int back_test=test_pad&&(royale.state||getenv("SMB_TITLE_RETURN_TEST"))&&getenv("SMB_R_BACK_TEST")?atoi(getenv("SMB_R_BACK_TEST")):0;
    int check_items=test_pad&&getenv("SMB_R_CURSOR");
    int check_rules=test_pad&&getenv("SMB_R_RULES");
    int nav=test_pad&&getenv("SMB_R_NAV")?atoi(getenv("SMB_R_NAV")):0;
    int check_setup=test_pad&&getenv("SMB_R_SETUP_TEST");
    int setup_row=-1,stick_dir=0;
    unsigned initial_map=royale.map,initial_mode=royale.mode,initial_level=royale.level,initial_stocks=royale.stocks,initial_timer=royale.timer_option;
    Uint32 next_move=0;
    /* Draw and hit-test the same row. Stage cards leave room for a
     * taller header and longer keyboard binding labels. */
    int time_latch=0,form_latch=0,focus_latch=0;
    const char* timer_test=test_pad?getenv("SMB_R_TIMER_TEST"):NULL;
    int row_x[2][6]={{40,321,0,0,0,0},{0}};
    int row_w[2][6]={{270,599,0,0,0,0},{0}};
    const int row_y[2][6]={{83,83,83,83,83,83},{137,233,329,87,425,521}};
    const int row_h[2][6]={{34,34,34,34,34,34},{96,96,96,46,96,96}};
    while(!confirm){
        int w,h,ww,wh;SDL_GL_GetDrawableSize(window,&w,&h);SDL_GetWindowSize(window,&ww,&wh);
        if(w<1||h<1||ww<1||wh<1){SDL_Delay(10);continue;}
        float scale=fminf(ww/960.f,wh/720.f),ex=.5f*(ww/scale-960),ey=.5f*(wh/scale-720);
        RStageLayout layout=r_stage_layout(ex);
        for(int i=0;i<6;i++){
            row_x[1][i]=i==3?layout.right-216:layout.left;
            row_w[1][i]=i==3?216:layout.setup;
        }
        float launch_x=page?layout.left:40,launch_w=page?layout.right-layout.left:880;
        if(test_pad&&ticks==3&&getenv("SMB_R_SLOT_CHECK")){
            leader->x=226;leader->y=581;
            SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_A,1);
        }
        if(test_pad&&ticks==4&&getenv("SMB_R_SLOT_CHECK")){
            SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_A,0);
            if((r_roster()&16)||local_can_move(&board,0,4)||!local_ready(&board))exit(2);
            fprintf(stderr,"SMB ROYALE controller disabled slot 5\n");
        }
        if(test&&!ticks&&getenv("SMB_R_SEATS")){
            unsigned seats=strtoul(getenv("SMB_R_SEATS"),NULL,0);
            for(int n=4;n<8;n++)if((seats^r_roster())&(1u<<n)){
                SDL_Event event={0};event.type=SDL_KEYDOWN;event.key.windowID=0x534d42;
                event.key.keysym.scancode=SDL_SCANCODE_5+n-4;
                SDL_PushEvent(&event);
            }
        }
        int previous_page=page;
        float dt=smb_cursor_elapsed(cursor_clock);
        int held=-1;
        if(!panel&&!page&&!rules&&!match){
            if(career_held(royale_controller(0)))held=0;
            for(int i=1;i<4&&held<0;i++)if(board.people&(1u<<i)){
                SDL_GameController* guest=royale_controller(i);
                if(guest&&SDL_GameControllerGetButton(guest,SDL_CONTROLLER_BUTTON_RIGHTSTICK))held=i;
            }
        }
        if(!stats.pinned)stats.seat=held<0?0:held;
        SmbLocalHand* owner=&board.hand[stats.seat];
        career_poll(&stats,held>=0,owner->x,owner->y);
        if(stats.open&&!test){
            back_since=0;
            SDL_GameController* pad=royale_controller(stats.seat);
            if(pad&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS))smb_cursor_stick(&stats.x,&stats.y,pad,dt,ex,ey);
        }else local_step(&board,dt,ex,ey,!match&&!panel&&!page&&!test&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS));
        if(focus&&(board.people&(1u<<focus)))focus=0;
#if SDL_VERSION_ATLEAST(2,0,14)
        if(test_pad){
            SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_B,
                                         back_test?(back_test==1&&ticks>=5):(ticks==0||ticks==2||ticks==4));
            if(getenv("SMB_R_MATCH")){
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,ticks==3);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_DPAD_DOWN,ticks==3);
            }
            if(back_test){
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_B,back_test==1&&ticks>=5);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_LEFTSTICK,back_test==2&&ticks==5);
                if(ticks>260){fprintf(stderr,"SMB HOST FAIL return to Adventure CSS\n");exit(2);}
            }else if(nav)r_navigation_check(ticks,nav==2,test_pad,&board,&bindings);
            else if(check_setup&&ticks>=5){
                // Cross between the two columns using both controller paths.
                SDL_JoystickSetVirtualAxis(test_pad,SDL_CONTROLLER_AXIS_LEFTX,ticks==5?-32767:ticks==20?32767:0);
                SDL_JoystickSetVirtualAxis(test_pad,SDL_CONTROLLER_AXIS_LEFTY,ticks==11||ticks==15?32767:0);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_DPAD_DOWN,ticks==7||ticks==13);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_DPAD_UP,ticks==19);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_DPAD_LEFT,ticks==21);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_B,ticks==10||ticks==22);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_A,ticks==6||ticks==8||ticks==12||ticks==14||ticks==16||ticks==23);
                if(ticks>24){fprintf(stderr,"SMB HOST FAIL Match Setup launch\n");exit(2);}
            }
            else if(check_items&&ticks>=5&&ticks<21){
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_BACK,ticks==5);
                SDL_JoystickSetVirtualAxis(test_pad,SDL_CONTROLLER_AXIS_LEFTX,ticks>=6&&ticks<14?32767:0);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_DPAD_UP,ticks==14);
                SDL_JoystickSetVirtualAxis(test_pad,SDL_CONTROLLER_AXIS_LEFTY,ticks>=15&&ticks<18?-32767:0);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_A,ticks==13||ticks==18);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_B,ticks==20);
            }else if(check_items&&ticks>=21){
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_B,ticks==22);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_START,ticks==36||ticks==51);
                if(ticks>53)exit(2);
            }else if(check_rules&&ticks>=5){
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_Y,ticks==5);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_B,ticks==7);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_START,ticks==9);
                if(ticks>10)exit(2);
            }else if(ticks>=5){
                /* The first column now opens Match Setup on left. Test a
                 * round trip inside this row even on the rightmost stage. */
                int last=initial_map%(initial_mode?3:4)==(initial_mode?2:3);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,ticks==(last?6:5));
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_DPAD_LEFT,ticks==(last?5:6));
                SDL_JoystickSetVirtualButton(test_pad,getenv("SMB_R_START")?SDL_CONTROLLER_BUTTON_START:SDL_CONTROLLER_BUTTON_A,ticks==7);
                if(ticks>9){fprintf(stderr,"SMB HOST FAIL stage confirmation\n");exit(2);}
            }
            if(timer_test){
                int delta=ticks==1||ticks==5?1:ticks==2||ticks==6?-1:0;
                if(!strcmp(timer_test,"keys")){
                    if(delta){
                        SDL_Event pair[2];memset(pair,0,sizeof pair);
                        pair[0].type=SDL_KEYDOWN;pair[0].key.windowID=0x534d42;
                        pair[0].key.state=SDL_PRESSED;
                        pair[0].key.keysym.scancode=delta>0?SDL_SCANCODE_T:SDL_SCANCODE_G;
                        pair[0].key.keysym.sym=delta>0?SDLK_t:SDLK_g;
                        pair[1]=pair[0];pair[1].key.repeat=1;
                        if(SDL_PeepEvents(pair,2,SDL_ADDEVENT,0,0)!=2)exit(2);
                    }
                }else SDL_JoystickSetVirtualAxis(test_pad,SDL_CONTROLLER_AXIS_RIGHTY,-32767*delta);
            }
            SDL_GameControllerUpdate();
        }
#endif
        match_move=0;
        if(match&&!panel&&(test_pad||(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS))){
            match_move=r_stage_stick(royale_controller(0),&stick_dir,&next_move);
        }else if(page&&!panel&&!rules&&(test_pad||(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS))){
            int dir=r_stage_stick(royale_controller(0),&stick_dir,&next_move);
            if(dir){
                pointer=0;*keys=0;
                int old_row=setup_row;
                r_stage_move(&setup_row,dir%2,dir/2);
                if(old_row!=setup_row||setup_row<0)smb_select_audio_play(audio,1);
            }
        }else stick_dir=0;
        /* Item Switch owns a separate pointer, so exploring it cannot drag
         * a borrowed token or move the hand on the underlying roster. */
        if(panel&&(check_items||(!test&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)))){
            SDL_GameController* pad=royale_controller(0);
            float x=item_x,y=item_y;
            if(pad)smb_cursor_stick(&item_x,&item_y,pad,check_items?.05f:dt,ex,ey);
            if(item_x!=x||item_y!=y){
                item_pointer=1;*keys=0;
                int hit=r_switch_cell(item_x,item_y);
                if(hit>=0&&hit!=cell){cell=hit;smb_select_audio_play(audio,1);}
            }
        }
        SDL_Event e;while(match_move||SDL_PollEvent(&e)){
            if(match_move){
                SDL_zero(e);e.type=SDL_CONTROLLERBUTTONDOWN;
                e.cbutton.which=SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(royale_controller(0)));
                e.cbutton.button=match_move==2?SDL_CONTROLLER_BUTTON_DPAD_DOWN:match_move==-2?SDL_CONTROLLER_BUTTON_DPAD_UP:
                    match_move==1?SDL_CONTROLLER_BUTTON_DPAD_RIGHT:SDL_CONTROLLER_BUTTON_DPAD_LEFT;
                match_move=0;
            }
            if(e.type==SDL_QUIT)exit(0);
            if(!test&&smb_css_focus(window,&e,stats.open?&stats.x:panel?&item_x:&leader->x,stats.open?&stats.y:panel?&item_y:&leader->y,scale,ex,ey)){
                if(panel)item_pointer=!smb_css_away;
                else pointer=!smb_css_away;
                continue;
            }
            if(test&&!(e.type==SDL_KEYDOWN&&e.key.windowID==0x534d42&&getenv("SMB_R_SEATS"))){
                if(!test_pad)continue;
                SDL_JoystickID id=SDL_JoystickInstanceID(test_pad);
                if(!(e.type==SDL_CONTROLLERBUTTONDOWN&&e.cbutton.which==id)&&
                   !((nav==1||timer_test||getenv("SMB_R_MATCH"))&&e.type==SDL_CONTROLLERAXISMOTION&&e.caxis.which==id)&&
                   !((nav==2||timer_test)&&e.type==SDL_KEYDOWN&&e.key.windowID==0x534d42))continue;
            }
            int left=0,right=0,up=0,down=0,go=0,back=0,mode=0,alt=0,form=0,level=0,items=0,cycle=0,randomize=0;
            int step=1,mouse=e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT;
            if(!test&&!page&&!panel&&!rules&&!match){
                if(stats.open&&e.type==SDL_MOUSEMOTION)smb_cursor_mouse(&stats.x,&stats.y,&e.motion,scale,ex,ey);
                float sx=stats.open?stats.x:leader->x,sy=stats.open?stats.y:leader->y;
                SDL_GameController* pad=royale_controller(0);
                if((stats.open||e.type!=SDL_CONTROLLERBUTTONDOWN||
                    (pad&&e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))))&&
                   career_event(&stats,&e,sx,sy,career_hot(sx,sy))){
                    owner->x=stats.x;owner->y=stats.y;
                    back_since=0;continue;
                }
            }
            int who=local_event(&board,&e);
            if(who==-2)continue;
            if(who>0){
                if(focus==who)focus=0;
                if(!match&&!panel&&!page&&e.type==SDL_CONTROLLERBUTTONDOWN){
                    int seat=r_slot_at(board.hand[who].x,board.hand[who].y);
                    if(e.cbutton.button==SDL_CONTROLLER_BUTTON_A&&seat>=4){
                        if(board.hand[who].carrying<0)r_toggle_slot(&board,seat,&focus);
                    }else local_guest_button(&board,who,e.cbutton.button);
                }
                continue;
            }
            if(e.type==SDL_KEYDOWN||e.type==SDL_MOUSEBUTTONDOWN)*keys=1;
            if(e.type==SDL_CONTROLLERBUTTONDOWN||(e.type==SDL_CONTROLLERAXISMOTION&&abs(e.caxis.value)>=4096))*keys=0;
            // SDL reports upward motion as negative. Ignore held axes until
            // neutral, but allow a deliberate reversal between sampled frames.
            int time_step=0;
            if(e.type==SDL_CONTROLLERAXISMOTION&&e.caxis.axis==SDL_CONTROLLER_AXIS_RIGHTY){
                int y=e.caxis.value;
                if(abs(y)<11000)time_latch=0;
                int dir=(y< -23500)-(y>23500);
                if(dir&&dir!=time_latch)time_step=time_latch=dir;
            }else if(e.type==SDL_KEYDOWN&&!e.key.repeat){
                int k=e.key.keysym.scancode;
                time_step=(k==SDL_SCANCODE_T)-(k==SDL_SCANCODE_G);
            }
            if(timer_test&&(time_step||e.type==SDL_KEYDOWN))
                fprintf(stderr,"SMB TIMER input page=%d tick=%d step=%d repeat=%d\n",
                        page,ticks,time_step,e.type==SDL_KEYDOWN&&e.key.repeat);
            if(!panel&&!rules&&!stats.open&&time_step){
                if(match){option=5;match_mouse=0;}
                royale.timer_option=((int)royale.timer_option+9+time_step)%9;
                smb_select_audio_play(audio,3);continue;
            }
            int trigger=e.type==SDL_CONTROLLERAXISMOTION?smb_select_trigger(&e.caxis,trigger_latch):-1;
            if(!page&&!stats.open&&!panel){
                int k=e.type==SDL_KEYDOWN?e.key.keysym.scancode:0;
                int b=e.type==SDL_CONTROLLERBUTTONDOWN?e.cbutton.button:-1;
                int key=(unsigned)k<SDL_NUM_SCANCODES?bindings.action[k]:0;
                if(e.type==SDL_KEYDOWN&&e.key.repeat&&(match||key==2||k==SDL_SCANCODE_F3))continue;
                int setup=b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER||k==SDL_SCANCODE_F3;
                int click=e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT;
                int accept=b==SDL_CONTROLLER_BUTTON_A||k==SDL_SCANCODE_RETURN||k==SDL_SCANCODE_SPACE;
                if(!match&&(setup||((click||b==SDL_CONTROLLER_BUTTON_A)&&
                   smb_select_inside(leader->x,leader->y,row_x[0][1],83,row_w[0][1],34)))){
                    match=1;option=0;match_mouse=click;match_x=480;match_y=172;back_since=0;stick_dir=0;
                    smb_select_audio_play(audio,3);continue;
                }
                if(match){
                    if(e.type==SDL_MOUSEMOTION||click){
                        if(!click)smb_cursor_mouse(&match_x,&match_y,&e.motion,scale,ex,ey);
                        match_mouse=1;
                        int hit=r_match_hit(match_x,match_y);
                        if(hit<0)continue;
                        option=hit;
                        if(!click)continue;
                    }else if(k||b>=0||trigger>=0)match_mouse=0;
                    int dy=(k==SDL_SCANCODE_DOWN||b==SDL_CONTROLLER_BUTTON_DPAD_DOWN)-
                           (k==SDL_SCANCODE_UP||b==SDL_CONTROLLER_BUTTON_DPAD_UP);
                    if(dy){option=(option+7+dy)%7;smb_select_audio_play(audio,1);continue;}
                    int dir=(k==SDL_SCANCODE_RIGHT||b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)-
                            (k==SDL_SCANCODE_LEFT||b==SDL_CONTROLLER_BUTTON_DPAD_LEFT);
                    if(setup||b==SDL_CONTROLLER_BUTTON_B||k==SDL_SCANCODE_ESCAPE||
                       k==SDL_SCANCODE_BACKSPACE||k==SDL_SCANCODE_B||((accept||click)&&option==6)){
                        match=0;pointer=0;stick_dir=0;smb_select_audio_play(audio,4);continue;
                    }
                    if(k==SDL_SCANCODE_M||b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER)option=0;
                    else if(k==SDL_SCANCODE_I||b==SDL_CONTROLLER_BUTTON_BACK)option=1;
                    else if(key==1||trigger==0)option=2;
                    else if(key==2||trigger==1||k==SDL_SCANCODE_Y||b==SDL_CONTROLLER_BUTTON_Y)option=3;
                    else if(k==SDL_SCANCODE_TAB||b==SDL_CONTROLLER_BUTTON_X)option=4;
                    else if(!accept&&!click&&(!dir||option==6))continue;
                    if(dir<0)step=-1;
                    if(option==5){
                        royale.timer_option=(royale.timer_option+(dir<0?8:1))%9;
                        smb_select_audio_play(audio,3);continue;
                    }
                    mode=option==0;items=option==1;level=option==2;randomize=option==3;cycle=option==4;
                    goto apply_option;
                }
            }
            if(e.type==SDL_CONTROLLERAXISMOTION&&e.caxis.axis==SDL_CONTROLLER_AXIS_RIGHTX){
                int x=e.caxis.value;
                if(x> -11000)focus_latch=0;
                if(x< -23500&&!focus_latch){
                    focus_latch=1;
                    if(!page&&!panel&&!stats.open&&leader->carrying<0){
                        do{focus=(focus+1)%8;}while(!local_can_move(&board,0,focus)&&focus);
                        leader->x=board.token[focus].x;leader->y=board.token[focus].y;
                    }
                }
                if(x<11000)form_latch=0;
                if(x>23500&&!form_latch){
                    form_latch=1;
                    SDL_GameController* pad=royale_controller(0);
                    if(!page&&!panel&&!stats.open&&!time_latch&&pad&&
                       abs(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_RIGHTY))<11000)
                        local_move(&board,0,focus,0,0,1);
                }
                continue;
            }
            if(page&&!panel){
                if(!rules&&(e.type==SDL_MOUSEMOTION||e.type==SDL_MOUSEBUTTONDOWN))setup_row=-1;
                int k=e.type==SDL_KEYDOWN&&!e.key.repeat?e.key.keysym.scancode:-1;
                int b=e.type==SDL_CONTROLLERBUTTONDOWN?e.cbutton.button:-1;
                int click=e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT;
                int help=k==SDL_SCANCODE_F1||b==SDL_CONTROLLER_BUTTON_Y;
                if(rules){
                    if(e.type==SDL_MOUSEMOTION){
                        pointer=1;smb_cursor_mouse(&leader->x,&leader->y,&e.motion,scale,ex,ey);
                    }
                    if(help||(click&&r_rules_back(leader->x,leader->y))||k==SDL_SCANCODE_ESCAPE||k==SDL_SCANCODE_RETURN||k==SDL_SCANCODE_SPACE||
                       k==SDL_SCANCODE_B||k==SDL_SCANCODE_BACKSPACE||b==SDL_CONTROLLER_BUTTON_B||
                       b==SDL_CONTROLLER_BUTTON_A||b==SDL_CONTROLLER_BUTTON_START){
                        rules=0;smb_select_audio_play(audio,4);
                    }
                    continue;
                }
                if(setup_row>=0&&(k==SDL_SCANCODE_ESCAPE||k==SDL_SCANCODE_B||k==SDL_SCANCODE_BACKSPACE||b==SDL_CONTROLLER_BUTTON_B)){
                    setup_row=-1;pointer=0;smb_select_audio_play(audio,4);continue;
                }
                if((click&&smb_select_inside(leader->x,leader->y,row_x[1][5],row_y[1][5],row_w[1][5],row_h[1][5]))){
                    royale.timer_option=(royale.timer_option+1)%9;
                    smb_select_audio_play(audio,3);continue;
                }
                if(help||(click&&smb_select_inside(leader->x,leader->y,RULES_X,NAV_Y,NAV_W,NAV_H))){
                    rules=1;smb_select_audio_play(audio,3);continue;
                }
            }
            if(panel){
                int k=e.type==SDL_KEYDOWN?e.key.keysym.scancode:-1;
                int b=e.type==SDL_CONTROLLERBUTTONDOWN?e.cbutton.button:-1;
                if(k==SDL_SCANCODE_ESCAPE||k==SDL_SCANCODE_BACKSPACE||k==SDL_SCANCODE_B||k==SDL_SCANCODE_I||
                   b==SDL_CONTROLLER_BUTTON_B||b==SDL_CONTROLLER_BUTTON_BACK){
                    panel=0;smb_select_audio_play(audio,4);continue;
                }
                int before=cell;
                if(e.type==SDL_MOUSEMOTION){
                    item_pointer=1;smb_cursor_mouse(&item_x,&item_y,&e.motion,scale,ex,ey);
                    int hit=r_switch_cell(item_x,item_y);if(hit>=0)cell=hit;
                }
                if(k==SDL_SCANCODE_LEFT||b==SDL_CONTROLLER_BUTTON_DPAD_LEFT)cell=(cell+R_CELLS-1)%R_CELLS;
                if(k==SDL_SCANCODE_RIGHT||b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)cell=(cell+1)%R_CELLS;
                if(k==SDL_SCANCODE_UP||b==SDL_CONTROLLER_BUTTON_DPAD_UP)cell=r_item_vertical(cell,0);
                if(k==SDL_SCANCODE_DOWN||b==SDL_CONTROLLER_BUTTON_DPAD_DOWN)cell=r_item_vertical(cell,1);
                if(cell!=before){
                    if(e.type!=SDL_MOUSEMOTION){
                        item_pointer=0;r_item_center(cell,&item_x,&item_y);
                    }
                    smb_select_audio_play(audio,1);
                }
                int click=e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT;
                if((k==SDL_SCANCODE_RETURN&&!e.key.repeat)||b==SDL_CONTROLLER_BUTTON_A||click){
                    if(item_pointer||click){
                        int hit=r_switch_cell(item_x,item_y);
                        if(hit<0)continue;
                        cell=hit;
                    }
                    if(cell==R_DONE)panel=0;
                    else if(cell==R_FREQUENCY)royale.frequency=(royale.frequency+1)%R_FREQ_COUNT;
                    else if(cell==R_PRESET){
                        royale.preset=(royale.preset+1)%4;
                        royale.item_mask=royale.preset==3?0:royale.preset==2?R_HEALS:R_ALL;
                    }else{
                        if(!royale.preset){
                            for(int i=0;i<19;i++)royale.item_mask&=~r_specials(i);
                            royale.item_mask|=r_specials(royale.mode?16+royale.map:royale.map);
                        }
                        royale.preset=4;royale.item_mask^=R_ITEM(cell);
                    }
                    royale.items=royale.frequency!=R_FREQ_NONE&&royale.item_mask!=0;smb_select_audio_play(audio,3);
                }
                continue;
            }
            int toggle=!page&&((e.type==SDL_CONTROLLERBUTTONDOWN&&e.cbutton.button==SDL_CONTROLLER_BUTTON_LEFTSTICK)||
                       (e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.scancode==SDL_SCANCODE_F2));
            /* Recall belongs to the hand, independent of what is under the cursor.
             * A held key must not cancel its own recall on the next repeat. */
            if(!page&&adventure&&e.type==SDL_KEYDOWN&&e.key.keysym.scancode==SDL_SCANCODE_ESCAPE){
                if(!e.key.repeat){back_since=SDL_GetPerformanceCounter();back_key=SDL_SCANCODE_ESCAPE;}
                continue;
            }
            if(!page&&e.type==SDL_KEYUP&&e.key.keysym.scancode==SDL_SCANCODE_ESCAPE&&back_since&&back_key==SDL_SCANCODE_ESCAPE){
                back_since=0;
                if(leader->carrying>=0){local_release(&board,0);focus=0;continue;}
                goto leave_lobby;
            }
            int recall_key=e.type==SDL_KEYDOWN&&(e.key.keysym.scancode==SDL_SCANCODE_B||
                                                 e.key.keysym.scancode==SDL_SCANCODE_BACKSPACE);
            if(recall_key||(e.type==SDL_CONTROLLERBUTTONDOWN&&e.cbutton.button==SDL_CONTROLLER_BUTTON_B)){
                if(recall_key&&e.key.repeat)continue;
                if(!page&&adventure){
                    back_since=SDL_GetPerformanceCounter();
                    back_key=recall_key?e.key.keysym.scancode:0;
                    back_pad=recall_key?-1:e.cbutton.which;
                }
                pointer=0;
                if(page){page=0;switch_start=SDL_GetPerformanceCounter();smb_select_audio_play(audio,4);}
                else {local_recall_or_cancel(&board,0);focus=0;}
                continue;
            }
            float mx=leader->x,my=leader->y;
            int select=e.type==SDL_CONTROLLERBUTTONDOWN&&e.cbutton.button==SDL_CONTROLLER_BUTTON_A;
            if(!page&&adventure&&(mouse||select)&&smb_select_quit_hit(mx,my,ex)){
                show_title=1;break;
            }
            if(!page){
                int seat=(mouse||select)?r_slot_at(mx,my):-1;
                if(e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.scancode>=SDL_SCANCODE_5&&
                   e.key.keysym.scancode<=SDL_SCANCODE_8)seat=4+e.key.keysym.scancode-SDL_SCANCODE_5;
                if(seat>=4){
                    if(leader->carrying<0)r_toggle_slot(&board,seat,&focus);
                    continue;
                }
            }
            if(e.type==SDL_MOUSEMOTION){
                pointer=1;smb_cursor_mouse(&leader->x,&leader->y,&e.motion,scale,ex,ey);continue;
            }else if((mouse||select)&&!page&&adventure&&smb_mode_hit(mx,my,ex)){
                toggle=1;
            }else if(mouse||(!page&&select)){
                /* Only a real token hit or a carried token can change the roster.
                 * Empty tiles and portrait cards never summon or place a token. */
                if(!page&&local_activate(&board,0)){
                    focus=leader->carrying>=0?leader->carrying:0;continue;
                }

                if(smb_select_inside(mx,my,launch_x,633,launch_w,46))go=1;
                else if((page||!adventure)&&smb_select_inside(mx,my,BACK_X,NAV_Y,NAV_W,NAV_H))back=1;
                else if(smb_select_inside(mx,my,row_x[page][0],row_y[page][0],row_w[page][0],row_h[page][0]))mode=1;
                else if(page&&smb_select_inside(mx,my,row_x[page][1],row_y[page][1],row_w[page][1],row_h[page][1]))items=1;
                else if(page&&smb_select_inside(mx,my,row_x[page][2],row_y[page][2],row_w[page][2],row_h[page][2]))level=1;
                else if(page&&smb_select_inside(mx,my,row_x[page][3],row_y[page][3],row_w[page][3],row_h[page][3]))randomize=1;
                else if(page&&smb_select_inside(mx,my,row_x[page][4],row_y[page][4],row_w[page][4],row_h[page][4])){
                    royale.stocks=royale.stocks%5+1;smb_select_audio_play(audio,3);continue;
                }
                else if(!page)continue;
                else{
                    int idx=r_stage_at(layout,mx,my);
                    if(idx<0)continue;
                    if(idx==(int)royale.map)go=1;else {royale.map=idx;smb_select_audio_play(audio,1);}
                }
            }else if(e.type==SDL_KEYDOWN){
                int k=e.key.keysym.scancode;pointer=0;
                left=k==SDL_SCANCODE_LEFT;right=k==SDL_SCANCODE_RIGHT;up=k==SDL_SCANCODE_UP;down=k==SDL_SCANCODE_DOWN;
                go=!e.key.repeat&&(k==SDL_SCANCODE_RETURN||k==SDL_SCANCODE_SPACE);back=k==SDL_SCANCODE_ESCAPE&&!e.key.repeat;
                int action=(unsigned)k<SDL_NUM_SCANCODES?bindings.action[k]:0;
                if(action&&e.key.repeat)continue;
                mode=k==SDL_SCANCODE_M;items=k==SDL_SCANCODE_I;level=action==1;cycle=k==SDL_SCANCODE_TAB;
                alt=(k==SDL_SCANCODE_X)-(k==SDL_SCANCODE_Y);form=k==SDL_SCANCODE_Z;randomize=action==2;
            }else if(e.type==SDL_CONTROLLERBUTTONDOWN){
                int b=e.cbutton.button;pointer=0;
                left=b==SDL_CONTROLLER_BUTTON_DPAD_LEFT;right=b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
                up=b==SDL_CONTROLLER_BUTTON_DPAD_UP;down=b==SDL_CONTROLLER_BUTTON_DPAD_DOWN;
                go=b==SDL_CONTROLLER_BUTTON_A||b==SDL_CONTROLLER_BUTTON_START;
                mode=b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER;items=b==SDL_CONTROLLER_BUTTON_BACK;
                cycle=b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
                alt=(b==SDL_CONTROLLER_BUTTON_X)-(b==SDL_CONTROLLER_BUTTON_Y);
            }else if(e.type==SDL_CONTROLLERAXISMOTION){
                if(trigger<0)continue;
                level=trigger==0;randomize=trigger==1;
            }else if(e.type==SDL_MOUSEWHEEL){alt=e.wheel.y>0?1:-1;}else continue;
            if(toggle||back){
                if(!toggle&&page){page=0;switch_start=SDL_GetPerformanceCounter();smb_select_audio_play(audio,4);continue;}
                if(!toggle&&leader->carrying>=0){local_release(&board,0);focus=0;continue;}
leave_lobby:
                for(int i=0;i<4;i++)local_release(&board,i);
                if(adventure){
                    local_refresh(adventure);
                    local_copy_positions(adventure,&board);
                }
                if(outgoing)glDeleteTextures(1,&outgoing);
                local_close(&board);
                /* Send a title exit through the shared menu cleanup. */
                return exit_game?-1:0;
            }
            if(page&&(left||right||up||down)){
                int old_row=setup_row;
                r_stage_move(&setup_row,right-left,down-up);
                if(old_row!=setup_row||setup_row<0)smb_select_audio_play(audio,1);
                continue;
            }
            if(page&&setup_row>=0&&go&&(select||e.type==SDL_KEYDOWN)){
                go=0;
                switch(r_setup_rows[setup_row]){
                    case 0:mode=1;break;
                    case 1:items=1;break;
                    case 2:level=1;break;
                    case 4:cycle=1;break;
                    case 5:royale.timer_option=(royale.timer_option+1)%9;
                        smb_select_audio_play(audio,3);continue;
                }
            }
apply_option:
            if(cycle)royale.stocks=1+((int)royale.stocks+4+step)%5;
            if(!match&&!page&&leader->carrying<0&&((e.type==SDL_KEYDOWN&&e.key.keysym.scancode==SDL_SCANCODE_F&&!e.key.repeat))){
                do{focus=(focus+1)%8;}while(!local_can_move(&board,0,focus)&&focus);
                leader->x=board.token[focus].x;leader->y=board.token[focus].y;
            }
            if(mode||items||level||cycle||randomize)smb_select_audio_play(audio,3);
            if(level)royale.level=1+((int)royale.level+8+step)%9;
            if(items){
                panel=1;cell=38;item_pointer=!match&&mouse;
                if(item_pointer){item_x=leader->x;item_y=leader->y;}
                else r_item_center(cell,&item_x,&item_y);
                continue;
            }
            if(mode){royale.mode=((int)royale.mode+3+step)%3;royale.map=0;switch_start=SDL_GetPerformanceCounter();}
            if(go){
                if(!local_ready(&board))continue;
                smb_select_audio_play(audio,5);
                if(page)confirm=1;else {page=1;pointer=0;switch_start=SDL_GetPerformanceCounter();}break;
            }
            if(page){
                if(randomize){royale.map=royale_random()%(royale.mode?3:16);setup_row=-1;}
            }else{
                if(randomize){
                    unsigned used=0;
                    /* Shuffling must leave humans and borrowed tokens alone. */
                    unsigned fixed=board.people;
                    for(int i=0;i<4;i++)if(board.hand[i].carrying>=0){
                        fixed|=1u<<board.hand[i].carrying;
                        used|=1u<<board.hand[i].previous.cell;
                    }
                    for(int i=0;i<8;i++)if(fixed&(1u<<i))used|=1u<<royale.p[i].cell;
                    for(int i=1;i<8;i++)if((r_roster()&(1u<<i))&&!(fixed&(1u<<i))){
                        r_random_fighter(cells,i,&used);local_center(&board,i,0);
                    }
                }
                if(left||right||up||down||alt||form)local_move(&board,0,focus,right-left+11*(down-up),alt,form);
            }
        }
        if(stats.open){owner->x=stats.x;owner->y=stats.y;}
        if(back_since){
            SDL_GameController* pad=royale_controller(0);
            int held=back_key?SDL_GetKeyboardState(NULL)[back_key]:
                pad&&SDL_GameControllerGetAttached(pad)&&SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))==back_pad&&
                SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_B);
            if(page||panel||rules||!held||(!back_test&&!(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)))back_since=0;
            else if(smb_select_quit_elapsed(back_since,SDL_GetPerformanceCounter(),SDL_GetPerformanceFrequency())){
                fprintf(stderr,"SMB ROYALE hold to title\n");
                show_title=1;
            }
        }
        if(show_title){
            back_since=0;show_title=0;
            smb_select_audio_play(audio,4);
            int route=smb_title(window,bg,audio,!!test,1);
            if(!route){exit_game=1;goto leave_lobby;}
            *cursor_clock=SDL_GetPerformanceCounter();
            if(route==1||back_test)goto leave_lobby;
            local_release(&board,0);focus=0;
            continue;
        }
        if(timer_test&&ticks<=6&&royale.timer_option!=(initial_timer+(ticks==1||ticks==5))%9){
            fprintf(stderr,"SMB HOST FAIL timer tick=%d page=%d option=%u\n",ticks,page,royale.timer_option);exit(2);
        }
        if(test_pad&&!back_test){
            if((ticks==0&&leader->carrying!=0)||(ticks==2&&!local_ready(&board))||(ticks==4&&page)){
                fprintf(stderr,"SMB HOST FAIL Royale B tick=%d page=%d carrying=%d\n",ticks,page,leader->carrying);
                exit(2);
            }
            if(ticks==2)local_center(&board,0,1);
            if(ticks==4){
                fprintf(stderr,"SMB ROYALE B recall=1 cancel=1 stage_back=1\n");
                page=1; /* Continue the normal stage selection smoke test. */
            }
        }
        if(check_setup&&ticks>=5&&ticks<=23){
            const int rows[]={0,0,1,1,1,1,2,2,3,3,4,4,4,4,3,-1,0,-1,-1};
            if(!page||setup_row!=rows[ticks-5]||!!panel!=(ticks==8||ticks==9)||royale.map!=0||
               royale.mode!=(initial_mode+(ticks>=6))%3||royale.level!=(ticks>=12?1+initial_level%9:initial_level)||
               royale.stocks!=(ticks>=14?1+initial_stocks%5:initial_stocks)||royale.timer_option!=(initial_timer+(ticks>=16))%9||
               !!confirm!=(ticks==23)){
                fprintf(stderr,"SMB HOST FAIL Match Setup tick=%d row=%d panel=%d mode=%u map=%u level=%u stocks=%u timer=%u confirm=%d\n",
                        ticks,setup_row,panel,royale.mode,royale.map,royale.level,royale.stocks,royale.timer_option,confirm);exit(2);
            }
            if(ticks==23)fprintf(stderr,"SMB SETUP stick+dpad mode=%u rows=5 items=ok return=ok launch=ok\n",initial_mode);
        }
        if(check_rules&&((ticks==5&&!rules)||(ticks==7&&(rules||!page)))){
            fprintf(stderr,"SMB HOST FAIL stage rules tick=%d\n",ticks);exit(2);
        }
        if(check_items){
            if((ticks==13&&(!item_pointer||cell!=R_FREQUENCY||royale.frequency!=R_FREQ_HIGH))||(ticks==14&&(item_pointer||cell!=36))||
               (ticks==18&&(!item_pointer||cell!=32||royale.preset!=4||royale.frequency!=R_FREQ_HIGH))||(ticks==20&&panel)){
                fprintf(stderr,"SMB HOST FAIL item navigation tick=%d cell=%d xy=%.1f,%.1f\n",ticks,cell,item_x,item_y);exit(2);
            }
            if(ticks==20)fprintf(stderr,"SMB ITEM SWITCH stick=xy dpad=up toggle=32 rate=high exit=ok\n");
        }
        /* On a page change, draw the outgoing page once, without the hand.
         * Fade this GPU copy over the destination with no input lockout. */
        int destination=page;
        int capture=previous_page!=page&&(!test||check_items);
        if(capture){page=previous_page;switch_start=0;}
        glViewport(0,0,w,h);glClearColor(.02f,.03f,.07f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(-ex,960+ex,720+ey,-ey,-1,1);
        glMatrixMode(GL_MODELVIEW);glLoadIdentity();
        smb_ui_pixel=(720+2*ey)/h;
        r_arena_backdrop(ex,ey);
        if(!page)smb_select_roster(bg,atlas,&cells[SMB_ZELDA_CELL],r_show_sheik(focus));
        else if(smb_menu_logo)smb_show_menu_logo();
        else smb_select_sprite(bg,0,0,210,80,0,0,210,80,960,720);
        smb_castle_slashes(235,20,35,smb_ui_pixel);
        const int keyboard=prompt_device(royale_controller(0),*keys);
        smb_castle_slashes(682,20,35,smb_ui_pixel);
        smb_castle_title(rfont,page?r_style[royale.mode]:"MELEE ROYALE",480,8,42);
        char caption[96],teams[40];
        r_team_caption(teams,sizeof teams);
        snprintf(caption,sizeof caption,"%u FIGHTERS    /    %s    /    %s",r_roster_size(),
            page?"STAGE SELECT":r_style[royale.mode],royale.mode==R_DUOS?teams:
            royale.mode==R_COURSE?"16 COURSES":"3 ARENAS");
        r_label(caption,480,56,15,480);
        const char* exit_label="ADVENTURE";
        int hoverable=!panel&&(!page||pointer)&&!smb_css_away;
        if(!page&&adventure){
            smb_title_button(ex,keyboard,hoverable&&smb_select_quit_hit(leader->x,leader->y,ex),back_since);
            ui_switch(smb_mode_x(ex),"ADVENTURE",keyboard,U_WINE,hoverable&&smb_mode_hit(leader->x,leader->y,ex));
        }else{
            if(page){
                int hot=hoverable&&smb_select_inside(leader->x,leader->y,RULES_X,NAV_Y,NAV_W,NAV_H);
                ui_panel(U_WINE,RULES_X,NAV_Y,NAV_W,NAV_H,1,hot);
                ui_key(keyboard?"F1":"Y",RULES_X+22,39,29);
                r_label("RULES",RULES_X+65,30,17,52);
            }
            int hover=hoverable&&smb_select_inside(leader->x,leader->y,BACK_X,NAV_Y,NAV_W,NAV_H);
            ui_panel(U_NAVY,BACK_X,NAV_Y,NAV_W,NAV_H,0,hover);
            ui_key(page?(keyboard?"ESC":"B"):keyboard?"F2":"LS",BACK_X+23,39,33);
            r_label(page?"BACK":exit_label,BACK_X+66,30,17,52);
        }
        const char* shortcuts[]={keyboard?"M":"LB",keyboard?"I":"VIEW",keyboard?bindings.label[0]:"LT",keyboard?bindings.label[1]:"RT",keyboard?"TAB":"RB",keyboard?"T+ G-":"RS +/-"};
        const char* setup_key=keyboard?"F3":"RB";
        char duration[16]="UNLIMITED";
        if(r_limit_ticks())snprintf(duration,sizeof duration,"%u:00",r_limit_ticks()/1800);
        if(page)r_setup_header(layout);
        for(int i=0;i<(page?6:2);i++){
            int x=row_x[page][i],bw=row_w[page][i],y=row_y[page][i],bh=row_h[page][i];
            int hover=page&&setup_row>=0?(!panel&&!rules&&i==r_setup_rows[setup_row]):
                hoverable&&smb_select_inside(leader->x,leader->y,x,y,bw,bh);
            int palette[]={1+royale.mode,U_TIDE,U_NAVY,U_WINE,U_NAVY,U_TIDE};
            if(!page)ui_panel(palette[i],x,y,bw,bh,i==0||(i==1&&royale.items),hover);
            float mid=y+bh*.5f;
            const char* action[]={"MODE","ITEMS","CPU LEVEL","RANDOM","STOCKS","TIME"};
            char number[12];snprintf(number,sizeof number,"%u",i==2?royale.level:royale.stocks);
            const char* value[]={r_style[royale.mode],royale.items?r_presets[royale.preset]:"OFF",number,page?"MAP":"CPUS",number,duration};
            float kw=fminf(65,fmaxf(28,smb_castle_text_width(shortcuts[i],12,0)+12));
            if(page){
                r_setup_option(i,x,y,bw,bh,shortcuts[i],kw,action[i],value[i],hover);
            }else{
                const char* key=i?setup_key:shortcuts[0];
                float badge=i?72:42;
                ui_key(key,x+badge*.5f+10,mid,badge);
                float left=x+badge+20;
                smb_select_rect(left,mid-10,1,20,1,1,1,.36f);
                if(!i)ui_stripes(left+10,y+7,20,4,.55f);
                r_label(i?"MATCH SETUP":value[0],(left+x+bw+(i?0:24))*.5f,mid-12,23,x+bw-left-42);
                if(i)ui_stripes(x+bw-54,y+7,20,4,.65f);
            }
        }
        if(page){
            float age=(SDL_GetPerformanceCounter()-switch_start)/(float)SDL_GetPerformanceFrequency();
            float slide=fmaxf(0,1-age/.21f);
            glPushMatrix();glTranslatef(0,slide*slide*7,0);
            int over=pointer?r_stage_at(layout,leader->x,leader->y):-1;
            r_stage_grid(layout,over,setup_row>=0);glPopMatrix();
        }
        else {
            int hover=hoverable&&leader->carrying<0?r_slot_at(leader->x,leader->y):-1;
            for(int n=0;n<8;n++)r_card(n,focus,portraits,hover,keyboard);

        }
        int ready=page||local_ready(&board);
        // During a crossfade the page just drawn may be the outgoing one.
        launch_x=page?layout.left:40;launch_w=page?layout.right-layout.left:880;
        ui_launch(launch_x,633,launch_w,page?"READY TO FIGHT":ready?"CHOOSE STAGE":"PLACE TOKENS",
                  keyboard?(page&&setup_row>=0?"ESC / ENTER":"ENTER"):page&&setup_row<0?"A / START":"START",ready,hoverable&&smb_select_inside(leader->x,leader->y,launch_x,633,launch_w,46));
        if(page){
            if(setup_row>=0){
                ui_guide(keyboard?"ARROWS":"D-PAD","MOVE",210,701,170);
                ui_guide(keyboard?"ENTER":"A",setup_row==1?"OPEN":"CHANGE",390,701,170);
                ui_guide(keyboard?"ESC":"B","STAGES",570,701,170);
                ui_guide(keyboard?"T+ G-":"RS +/-","TIME",750,701,170);
            }else{
                ui_guide(keyboard?"ARROWS":"D-PAD","MOVE",253,701,195);
                ui_guide(keyboard?"ESC":"B","BACK",480,701,195);
                ui_guide(keyboard?"T+ G-":"RS +/-","TIME",707,701,195);
            }
        }else{
            ui_guide(keyboard?"CLICK":"A","PICK UP / DROP",113,701,152);
            ui_guide("B","RECALL",260,701,105);
            ui_guide("X / Y","COLOR",388,701,131);
            int form_target=leader->carrying>=0?leader->carrying:focus;
            if(leader->carrying>=0?leader->hover==SMB_ZELDA_CELL:royale.p[form_target].cell==SMB_ZELDA_CELL)
                ui_guide(keyboard?"Z":"RS RIGHT","FORM",525,701,124);
            ui_guide(keyboard?"F":"RS LEFT","FOCUS",661,701,128);
            ui_guide(shortcuts[3],"RANDOM CPUS",827,701,179);
        }
        if(!page)local_draw_tokens(&board,atlas);
        if(capture){
            if(!outgoing)glGenTextures(1,&outgoing);
            glBindTexture(GL_TEXTURE_2D,outgoing);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glCopyTexImage2D(GL_TEXTURE_2D,0,GL_RGB,0,0,w,h,0);
            fade_start=SDL_GetPerformanceCounter();page=destination;
        }else if(outgoing){
            float t=(SDL_GetPerformanceCounter()-fade_start)/(.20f*SDL_GetPerformanceFrequency());
            if(t>=1){glDeleteTextures(1,&outgoing);outgoing=0;}
            else{
                glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,outgoing);
                glColor4f(1,1,1,1-t*t*(3-2*t));glBegin(GL_QUADS);
                glTexCoord2f(0,1);glVertex2f(-ex,-ey);
                glTexCoord2f(1,1);glVertex2f(960+ex,-ey);
                glTexCoord2f(1,0);glVertex2f(960+ex,720+ey);
                glTexCoord2f(0,0);glVertex2f(-ex,720+ey);
                glEnd();glDisable(GL_TEXTURE_2D);
            }
        }else smb_mode_gloss(ex,ey,page?0:1,switch_start);
        if(rules){
            r_rules_panel(ex,ey,keyboard,pointer&&r_rules_back(leader->x,leader->y));
            if(pointer&&!smb_css_away)smb_select_hand(atlas,leader->x,leader->y,1,-1);
            if(check_rules&&ticks==6)r_snapshot("rules",w,h);
        }else if(panel){
            r_item_panel(item_pointer?r_switch_cell(item_x,item_y):cell,ex,ey);
            if(item_pointer&&!smb_css_away)smb_select_hand(atlas,item_x,item_y,1,-1);
        }else if(match){
            r_match_panel(ex,ey,option,keyboard,shortcuts,setup_key,duration);
            if(match_mouse&&!smb_css_away)smb_select_hand(atlas,match_x,match_y,1,-1);
        }else if(!page){
            int seat=stats.open?stats.seat:-1;
            int over_stats=!smb_css_away&&career_hot(stats.open?stats.x:leader->x,stats.open?stats.y:leader->y);
            ui_panel(U_TIDE,135,20,94,42,stats.open,over_stats);
            career_hint(rfont,!keyboard,135,20,94,42);
            if(seat>=0){
                RoyaleFighter* fighter=&royale.p[seat];
                int key=(royale.mode*4+seat)*64+fighter->character;
                if(key!=preview_key){
                    preview_ok=smb_royale_best(royale.mode,seat,fighter->character,&preview);
                    preview_key=key;
                }
                r_best_panel(portraits,seat,fighter,&preview,preview_ok,ex,ey,&stats);
                if(!smb_css_away)smb_select_glove(atlas,stats.x,stats.y,1,-1,seat);
            }else{
                preview_key=-1;
                local_draw_hands(&board,atlas);
            }
        }
        else if(pointer&&!smb_css_away)smb_select_hand(atlas,leader->x,leader->y,1,-1);
        if(check_items&&ticks==39)r_snapshot("blend",w,h);
        if(check_items&&ticks==50)r_snapshot("after",w,h);
        if(check_items&&ticks==13)r_snapshot("frequency",w,h);
        if(check_items&&ticks==17)r_snapshot("stick",w,h);
        if(check_items&&ticks==14)r_snapshot("dpad",w,h);
        if(check_setup&&ticks==17)r_snapshot("setup",w,h);
        if(test&&ticks==2)r_snapshot("lobby",w,h);
        if(test_pad&&getenv("SMB_R_MATCH")&&ticks==3){
            if(!match||option!=1){fprintf(stderr,"SMB HOST FAIL RB setup match=%d option=%d\n",match,option);exit(2);}
            r_snapshot("match",w,h);
        }
        if(test_pad&&getenv("SMB_R_MATCH")&&ticks==4&&match){fprintf(stderr,"SMB HOST FAIL setup back\n");exit(2);}
        if(test&&ticks==3&&getenv("SMB_R_PANEL")){r_item_panel(38,ex,ey);r_snapshot("items",w,h);}
        if(test&&ticks==5){
            fprintf(stderr,"SMB TIMER option=%u ticks=%u\n",royale.timer_option,r_limit_ticks());
            r_snapshot("stages",w,h);
        }
        if(test_pad&&!nav&&ticks==(check_rules?8:6))r_snapshot("chosen",w,h);
        if(nav&&ticks==11)r_snapshot("controls",w,h);
        smb_css_reveal(ex,ey);
        SDL_GL_SwapWindow(window);ticks++;
        if(test&&!back_test&&!match&&ticks==4)page=1;
        if(test_pad&&!nav&&ticks==5)SDL_Delay(100);
        if(test&&!test_pad&&ticks==8&&!nav)confirm=1;
        SDL_Delay(16);
    }
    if(outgoing)glDeleteTextures(1,&outgoing);
    r_pack_lineup();local_close(&board);royale.state=R_TRAVEL;return 1;
}

static int r_project(const float* p,float height,float* x,float* y,float w,float h){
    float v[]={p[0],p[1]+height,p[2],1},eye[]={0,0,0,1},clip[]={0,0,0,0};
    for(int i=0;i<3;i++)for(int j=0;j<4;j++)eye[i]+=royale.view[i*4+j]*v[j];
    for(int i=0;i<4;i++)for(int j=0;j<4;j++)clip[i]+=royale.projection[i*4+j]*eye[j];
    if(clip[3]<1)return 0;
    *x=(.5f+.5f*clip[0]/clip[3])*w;*y=(.5f-.5f*clip[1]/clip[3])*h;
    return isfinite(*x)&&isfinite(*y);
}
#include "melee_bowser_emblem.inc"
static void r_boss_marker(float x,float y){
    static GLuint tex;
    if(!tex){
        /* Convert the original tiled GX alpha plane to a high-contrast badge. */
        unsigned char rgba[64*80*4];
        for(int j=0;j<64;j++)for(int i=0;i<80;i++){
            int src=((j/4)*20+i/4)*64+((j%4)*4+i%4)*2;
            unsigned char* p=rgba+4*(80*j+i);
            p[0]=255;p[1]=210;p[2]=80;p[3]=smb_bowser_emblem_pixels[src];
        }
        glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,80,64,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    }
    smb_select_sprite(tex,x-14,y-11,28,22,0,0,80,64,80,64);
}
/* Antialiased discs and rings. Cache the unit circle across the four views.
 * Keep at least one physical pixel of coverage even on small viewports. */
static void r_circle(float x,float y,float radius,int fill,float r,float g,float b,float alpha){
    static float unit[257][2];
    if(!unit[0][0])for(int i=0;i<=256;i++){
        float angle=(i%256)*.0245436926f;
        unit[i][0]=cosf(angle);unit[i][1]=sinf(angle);
    }
    if(radius<=0||alpha<=0)return;
    float pixel=fmaxf(.15f,smb_ui_pixel),aa=fminf(radius*.48f,.68f*pixel);
    int stride=radius<12?8:radius<50?4:pixel<.6f?1:2;
    float half=fmaxf(.82f,.78f*pixel);
    float inner=fill?0:fmaxf(0,radius-half),outer=fill?radius:radius+half;
    float band[]={fmaxf(0,inner-aa),inner+aa,outer-aa,outer+aa};
    glDisable(GL_TEXTURE_2D);
    if(fill){
        glColor4f(r,g,b,alpha);
        glBegin(GL_TRIANGLE_FAN);glVertex2f(x,y);
        for(int i=0;i<=256;i+=stride)
            glVertex2f(x+unit[i][0]*band[2],y+unit[i][1]*band[2]);
        glEnd();
    }
    for(int k=fill?2:0;k<3;k++){
        glBegin(GL_TRIANGLE_STRIP);
        for(int i=0;i<=256;i+=stride)for(int j=k;j<=k+1;j++){
            glColor4f(r,g,b,(j==0||j==3)?0:alpha);
            glVertex2f(x+unit[i][0]*band[j],y+unit[i][1]*band[j]);
        }
        glEnd();
    }
}
static void r_ribbon(float,float,float,float,float,float,float,float,float);
/* Feather the complete perimeter of each inset, including the inner rim.
 * Keep the radial band narrow at high resolution and wider in split view. */
static void r_hex(float size,float stretch,float lean,float r,float g,float b,float dr,float dg,float db){
    float aa=.84f*smb_ui_pixel;
    for(int pass=0;pass<2;pass++){
        glBegin(pass?GL_TRIANGLE_STRIP:GL_TRIANGLE_FAN);
        for(int i=0;i<=6;i++){
            float a=(i+.5f)*1.04719755f,v=sinf(a),u=stretch*cosf(a)+lean*v,t=.5f+.5f*v;
            for(int j=0;j<=pass;j++){
                float radius=size+(j?aa:-aa);
                glColor4f(r+(dr-r)*t,g+(dg-g)*t,b+(db-b)*t,1-j);
                glVertex2f(radius*u,radius*v);
            }
        }
        glEnd();
    }
}
static void r_crown_point(int k){
    float x[]={k*16,k*6-6,k*6+6},y[]={k?-8:-14,5,5};
    const float color[][3]={{1,.98f,.68f},{1,.65f,.04f},{1,.85f,.19f}};
    /* Scaling about the incenter offsets all three edges equally. */
    float a=hypotf(x[2]-x[0],5-y[0]),b=hypotf(x[1]-x[0],5-y[0]),perimeter=12+a+b;
    float cx=(12*x[0]+a*x[1]+b*x[2])/perimeter,rad=12*(5-y[0])/perimeter,cy=5-rad;
    float w=fminf(.42f,.65f*smb_ui_pixel/rad);
    for(int pass=0;pass<2;pass++){
        glBegin(pass?GL_TRIANGLE_STRIP:GL_TRIANGLES);
        for(int j=0;j<3+pass;j++){
            int i=j%3;
            float dx=x[i]-cx,dy=y[i]-cy;
            for(int p=0;p<=pass;p++){
                float scale=1+(p?w:-w);
                glColor4f(color[i][0],color[i][1],color[i][2],1-p);
                glVertex2f(cx+dx*scale,cy+dy*scale);
            }
        }
        glEnd();
    }
}
static void r_boss_gauge(float mid,float y,int j){
    int king=j<0;
    float age=king?(float)royale.time+1:(float)royale.hand_tick-SMB_HAND_STAGGER*j;
    if(age<=0)return;
    float u=fminf(1,age/16.f),ease=1-(1-u)*(1-u)*(1-u);
    float fill=fminf(1,fmaxf(0,(age-9)/25.f));
    float hp=king?fmaxf(0,royale.boss_hp):royale.hand_hp[j];
    float ratio=fminf(1,hp/(king?fmaxf(1,royale.boss_max):200))*fill*fill*(3-2*fill);
    mid+=(j?1:-1)*(1-ease)*118;
    y+=(king?-75:-205)*(1-ease)+7*sinf(3.141593f*u);
    float r=j?1.f:.08f,g=j?.19f:.75f,b=j?.56f:1.f;
    if(king){r=1;g=.36f;b=.045f;}
    int warn=!king&&(royale.hand_windup&(1u<<j)),flash=!king&&royale.hand_impact[j]>royale.tick;
    float x=mid-144;
    glPushMatrix();glTranslatef(x,y,0);
    /* Steel lip, ink face and a bright leading edge on the life meter. */
    r_ribbon(20,298,1,58,14,.012f,.009f,.035f,.93f);
    r_ribbon(20,296,0,56,14,r,g,b,1);
    r_ribbon(21,293,2,52,13,king?.23f:.115f,king?.035f:.096f,king?.04f:.21f,1);
    r_ribbon(45,289,3,28,7,r*.3f,g*.3f,b*.3f,.56f);
    const char* name=king?"BOWSER":j?"CRAZY HAND":"MASTER HAND";
    float size=fminf(23,144/smb_castle_text_width(name,1,0));
    smb_castle_title(rfont,name,130,17-size*.5f,size);
    char life[24];snprintf(life,sizeof life,"%d HP",(int)ceilf(hp));
    r_label(life,248,6,22,71);
    r_ribbon(49,280,33,16,4,.025f,.017f,.064f,1);
    r_ribbon(50,279,34,14,4,.25f,.21f,.34f,1);
    float edge=50+229*ratio;
    r_ribbon(50,edge,34,14,4,flash?1:r,flash?1:g,flash?1:b,1);
    r_ribbon(50,edge,34,4,1,1,1,1,.38f);
    for(int i=1;i<5;i++)r_ribbon(50+i*45.8f,52+i*45.8f,34,14,4,.01f,.01f,.05f,.68f);
    if(edge>52)r_ribbon(edge-2,edge,34,14,4,1,1,1,.87f);
    /* The badge breaks the frame. Only the rim lights up on a windup. */
    if(warn)r_ribbon(45,296,0,3,1,1,.75f,.15f,.8f+.2f*sinf(royale.tick*.6f));
    glTranslatef(24,27,0);
    glDisable(GL_TEXTURE_2D);
    r_hex(34,1,-.19f,.015f,.01f,.055f,.015f,.01f,.055f);
    r_hex(32,1,-.19f,warn?1:r,warn?.76f:g,warn?.1f:b,warn?1:r,warn?.76f:g,warn?.1f:b);
    r_hex(29,1,-.19f,r*.85f+.04f,g*.85f+.025f,b*.85f+.09f,r*.11f+.04f,g*.11f+.025f,b*.11f+.09f);
    if(king){
        glScalef(1.65f,1.9f,1);
        r_boss_marker(0,0);
    }else if(smb_hand_poses){
        if(j)glScalef(-1,1,1);
        smb_select_sprite(smb_hand_poses,j?-29:-25,j?-39:-32,j?59:50,j?79:67,j?.5f:80.5f,.5f,71,95,152,96);
    }
    glPopMatrix();
}
static void r_terrain_draw(const RoyaleTerrain* chart,float x,float y,float scale,float yaw){
    static GLuint tex;
    static unsigned version;
    if(!tex){
        glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,R_TERRAIN_SIZE,R_TERRAIN_SIZE,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    }
    if(version!=chart->version){
        glBindTexture(GL_TEXTURE_2D,tex);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,R_TERRAIN_SIZE,R_TERRAIN_SIZE,GL_RGBA,GL_UNSIGNED_BYTE,chart->rgba);
        version=chart->version;
    }
    glPushMatrix();glTranslatef(x,y,0);glRotatef(yaw*57.29578f,0,0,1);
    float half=chart->extent*scale;
    smb_select_sprite(tex,-half,-half,2*half,2*half,0,0,1,1,1,1);
    glDisable(GL_TEXTURE_2D);
    static const float colors[][3]={{0},{1,.19f,.12f},{1,.72f,.12f},{.28f,1,.57f},{.87f,.85f,1},{1,.93f,.12f},{.2f,.78f,1},{1,.15f,.65f}};
    for(int i=chart->count-1;i>=0;i--){
        int id=chart->pin[i][2];
        float u=(chart->pin[i][0]-chart->anchor[0])*scale,v=(chart->pin[i][1]-chart->anchor[2])*scale;
        float size=id>=5?4.5f:id==1?1.7f:2.35f;
        glPushMatrix();glTranslatef(u,v,0);glRotatef((id==1||id==4?0:45)-yaw*57.29578f,0,0,1);
        smb_select_rect(-size-1,-size-1,2*size+2,2*size+2,.01f,.02f,.05f,.9f);
        smb_select_rect(-size,-size,2*size,2*size,colors[id][0],colors[id][1],colors[id][2],1);
        if(id==4)smb_select_rect(-1,-1,2,4,.05f,.06f,.12f,1);
        glPopMatrix();
    }
    glPopMatrix();
}
static void r_radar(float width,int camera){
    int listener=royale.watch[camera].target;
    if(royale.state==R_FIGHT&&royale.hand_tick){
        int both=royale.hand_hp[0]>0&&royale.hand_hp[1]>0;
        glPushMatrix();glTranslatef(width*.5f,royale.views>1?128:93,0);
        float size=fminf(1,(width-380)/(both?640.f:320.f));
        glScalef(size,size,1);
        for(int j=0;j<2;j++)if(royale.hand_hp[j]>0)r_boss_gauge(both?(j?158:-158):0,0,j);
        glPopMatrix();
    }
    const RoyaleTerrain* chart=smb_royale_terrain();
    const float* anchor=chart->anchor;
    float x=width-100,y=149;
    float extent=chart->extent;
    for(int i=0;i<8;i++)if((royale.alive&(1u<<i)))
        extent=fmaxf(extent,10+hypotf(royale.p[i].xyz[0]-anchor[0],royale.p[i].xyz[2]-anchor[2]));
    float scale=73/extent;
    r_circle(x,y,82,1,.018f,.034f,.08f,.83f);
    r_terrain_draw(chart,x,y,scale,royale.orbit[camera].yaw);
    r_circle(x,y,82,0,.62f,.72f,.9f,.7f);
    r_circle(x,y,40,0,.5f,.6f,.78f,.28f);
    smb_select_rect(x-75,y,150,1,.5f,.6f,.8f,.25f);
    smb_select_rect(x,y-75,1,150,.5f,.6f,.8f,.25f);

    glPushMatrix();glTranslatef(x,y,0);glRotatef(royale.orbit[camera].yaw*57.29578f,0,0,1);glTranslatef(-x,-y,0);
    r_circle(x+(royale.center[0]-anchor[0])*scale,y+(royale.center[2]-anchor[2])*scale,scale*royale.radius,0,.76f,.47f,1,1);
    /* Draw the local ring last, even when two fighters coincide. */
    for(int k=7;k>=-1;k--){
        if(k==listener)continue;
        int i=k<0?listener:k;
        if(!(royale.alive&(1u<<i)))continue;
        float px=x+(royale.p[i].xyz[0]-anchor[0])*scale,py=y+(royale.p[i].xyz[2]-anchor[2])*scale;
        const float* c=port_color[r_team(i)];
        r_circle(px,py,8,1,.02f,.02f,.05f,1);
        r_circle(px,py,6.4f,1,.12f+.88f*c[0],.12f+.88f*c[1],.12f+.88f*c[2],1);
        if(i==listener){r_circle(px,py,9,0,1,1,1,1);r_circle(px,py,2,1,1,1,1,1);}
    }
    if(royale.state==R_BOSS&&!royale.reward)r_boss_marker(x+(royale.boss[0]-anchor[0])*scale,y+(royale.boss[2]-anchor[2])*scale);
    glPopMatrix();
}
static void r_loot(float x,float y,int type){
    glDisable(GL_TEXTURE_2D);
    glPushMatrix();glTranslatef(x,y,0);
    for(int pass=0;pass<2;pass++){
        if(!pass)glColor4f(.03f,.02f,.1f,.9f);
        else if(type==3)glColor3f(1,.14f,.37f);
        else if(type==2)glColor3f(1,.18f,.08f);
        else glColor3f(.19f,.88f,.55f);
        glBegin(GL_TRIANGLE_FAN);glVertex2f(0,0);
        for(int i=0;i<=40;i++){
            float a=i*.15708f,r=pass?13:15;
            if(type==3)glVertex2f(r*(sinf(a)*sinf(a)*sinf(a)),-r*(.81f*cosf(a)-.31f*cosf(2*a)-.125f*cosf(3*a)-.0625f*cosf(4*a)));
            else glVertex2f(r*cosf(a),r*sinf(a));
        }
        glEnd();
    }
    if(type==2){smb_select_rect(-3,-16,7,5,.15f,.8f,.29f,1);r_label("M",0,-9,18,20);}
    else {smb_select_rect(-2,-6,4,13,1,1,.98f,1);smb_select_rect(-6,-2,12,4,1,1,.98f,1);}
    glPopMatrix();
}
static void r_ribbon(float left,float right,float y,float h,float skew,float red,float green,float blue,float alpha){
    smb_soft_bar(left,y,right-left,h,skew,red,green,blue,alpha,.52f,smb_ui_pixel);
}
static float r_progress(float t,float delay,float duration){
    return fminf(1,fmaxf(0,(t-delay)/duration));
}
static float r_impact(float t,float delay,float duration){
    float u=r_progress(t,delay,duration)-1;
    return 1+u*u*(2.6f*u+1.6f);
}
static void r_burst(float x,float y,float radius,float time){
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_TRIANGLES);
    for(int i=0;i<31;i++){
        float theta=i*2.4f+.025f*time;
        float dx=cosf(theta),dy=sinf(theta);
        float reach=radius*(1.05f+(i%5)*.1f);
        float base=radius*(.11f+time*.031f);
        float w=8+(i%4)*4;
        glColor4f(1,.86f,.41f,0);glVertex2f(x+dx*base,y+dy*base);
        glColor4f(1,i%3?.89f:.53f,.32f,.63f*(1-time/24));
        glVertex2f(x+dx*reach-w*dy,y+dy*reach+w*dx);
        glVertex2f(x+dx*reach+w*dy,y+dy*reach-w*dx);
    }
    glEnd();
}
static void r_confetti(float width,float age,const float* ink){
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    for(int i=0;i<54;i++){
        float t=fmodf(age-18+i*11,138);
        float x=fmodf(width*.46f+i*169.f+32*sinf(t*.056f+i),width);
        float y=t*5.25f-42;
        if(x<width*.44f||(x>width*.53f&&x<width*.84f&&y>128&&y<551)||y>636)continue;
        float a=i+t*.1f,dx=7*cosf(a),dy=7*sinf(a),fold=3.2f*cosf(t*.19f+i);
        float u=fold*sinf(a),v=-fold*cosf(a);
        if(i%3)glColor4f(1,.8f,.27f,.86f);else glColor4f(ink[0],ink[1],ink[2],.86f);
        glVertex2f(x-dx-u,y-dy-v);glVertex2f(x+dx-u,y+dy-v);
        glVertex2f(x+dx+u,y+dy+v);glVertex2f(x-dx+u,y-dy+v);
    }
    glEnd();
}
/* Keep the boss result separate from player rankings. The winner mask
 * captures who was alive at the last KO, independently of the map. */
static void r_boss_podium(float edge,float age){
    unsigned mask=royale.boss_win;
    int pair=mask==3;
    const float shades[][3]={{.025f,.51f,.84f},{.81f,.095f,.45f},{.91f,.245f,.045f}};
    const char* names[]={"MASTER HAND","CRAZY HAND","BOWSER"};
    float cx=edge*.46f,w=edge*.84f;
    float top=pair?126:169;
    float enter=1-r_progress(age,6,10);
    glPushMatrix();glTranslatef(-edge*enter,0,0);
    r_ribbon(cx-w*.41f,cx+w*.44f,top-7,42,14,.025f,.045f,.115f,.97f);
    r_ribbon(cx-w*.41f,cx+w*.44f,top+32,3,1,1,.71f,.18f,1);
    for(int side=-1;side<=1;side+=2){
        float x=cx+side*w*.345f+5;
        r_ribbon(x-5,x+5,top-4,33,11,1,.71f,.18f,1);
    }
    r_label(r_style[royale.mode],cx,top-2,30,w*.61f);
    r_ribbon(cx-w*.46f,cx+w*.46f,top+49,58,20,.51f,.025f,.13f,.84f);
    r_ribbon(cx-w*.46f,cx+w*.46f-10,top+77,30,10,.18f,.015f,.07f,.65f);
    float h=fminf(73,w/smb_castle_text_width("DEFEAT",1,0));
    smb_castle_title(rfont,"DEFEAT",cx,top+38,h);
    glPopMatrix();
    int row=0;
    for(int i=0;i<3;i++)if(mask&(1u<<i)){
        const float* c=shades[i];
        float y=top+133+row*102;
        float fly=1-r_impact(age,13+row*4,12);
        float right=edge*.935f-row*30;
        glPushMatrix();glTranslatef(-edge*1.2f*fly,y,0);
        r_ribbon(-6,right+6,5,94,33,.015f,.008f,.045f,.94f);
        r_ribbon(-6,right,0,92,33,c[0],c[1],c[2],1);
        r_ribbon(-6,right-16,46,46,17,.01f,.01f,.09f,.22f);
        r_ribbon(-6,right,0,4,2,1,.82f,.35f,1);
        float inset=right*.18f;
        r_ribbon(-6,inset+12,4,88,24,.035f,.023f,.095f,.88f);
        r_ribbon(inset+9,inset+13,4,88,24,c[0],c[1],c[2],1);
        if(i<2&&smb_hand_poses)
            smb_select_sprite(smb_hand_poses,inset*.46f-27,10,54,72,i?.5f:80.5f,.5f,71,95,152,96);
        else if(i==2)r_boss_marker(inset*.46f,46);
        float size=fminf(62,(right-inset-55)/smb_castle_text_width(names[i],1,0));
        smb_castle_title(rfont,names[i],(right+inset-20)*.5f,46-size*.51f,size);
        glPopMatrix();row++;
    }
    glPushMatrix();glTranslatef(0,240*(1-r_progress(age,22,11)),0);
    float sy=top+144+row*102;
    r_ribbon(-8,edge*.77f,sy-5,43,15,.035f,.075f,.16f,.98f);
    r_ribbon(-8,edge*.77f,sy-5,3,1,.43f,.76f,1,1);
    r_ribbon(edge*.77f+4,edge*.77f+11,sy-5,43,15,1,.71f,.18f,1);
    r_label(r_maps[r_map_id(royale.map)],edge*.36f,sy,31,edge*.65f);
    glPopMatrix();
}
static void r_podium(float width){
    static const float inks[][3]={{.73f,.12f,.33f},{.05f,.52f,.76f},{.88f,.28f,.08f}};
    const float* ink=inks[royale.mode];
    float age=(float)royale.time-(royale.reward?1:55);
    /* Sample between logic frames on Smooth. A paused host cannot run
     * the presentation clock ahead of the result and announcer events. */
    static unsigned frame;
    static Uint64 stamp;
    Uint64 now=SDL_GetPerformanceCounter();
    if(frame!=royale.tick){frame=royale.tick;stamp=now;}
    age+=fminf(.99f,(now-stamp)*30.f/SDL_GetPerformanceFrequency());
    if(royale.failed)age=150;
    float slide=1-r_progress(age,2,11);
    float edge=width*.45f;
    int won=royale.winner<8;
    RoyaleFighter* p=won?&royale.p[royale.winner]:NULL;
    int partner=won&&royale.mode==R_DUOS&&!royale.boss_win&&!royale.failed?r_partner(royale.winner):-1;
    char line[120];
    if((won||royale.boss_win)&&age<24)r_burst(width*.67f,339,width*.53f,age);
    if(won&&!royale.boss_win&&age>=18)r_confetti(width,age,ink);
    /* Cut in from the left, leaving the live stage visible at the right. */
    glPushMatrix();glTranslatef(-width*slide*slide,0,0);
    r_ribbon(-10,edge+148,0,720,265,ink[0],ink[1],ink[2],.55f);
    r_ribbon(-10,edge+112,0,720,265,1,.76f,.26f,1);
    r_ribbon(-10,edge+105,0,720,265,.08f,.065f,.155f,.97f);
    for(int i=0;i<11;i++)r_ribbon(edge+38-50*i,edge+67-50*i,0,720,265,ink[0],ink[1],ink[2],.11f);
    /* Keep the horizontal cut below the slanted name ribbon. */
    glDisable(GL_TEXTURE_2D);glColor4f(.79f,.79f,1,.135f);
    float mark=fminf(233,edge*.40f);
    smb_select_emblem(mark*.86f,348,mark);
    if(royale.boss_win){
        r_boss_podium(edge,age);
    }else{
    r_ribbon(-5,edge+52,30,41,15,ink[0],ink[1],ink[2],1);
    r_label(r_style[royale.mode],edge*.42f,37,25,edge*.76f);
    glPushMatrix();glTranslatef(0,edge>470?0:10,0);glRotatef(-5,0,0,1);
    if(won){
        float stampScale=r_impact(age,8,10);
        glPushMatrix();glTranslatef(106,215,0);glScalef(stampScale,stampScale,1);glRotatef(19*(stampScale-1),0,0,1);glTranslatef(-106,-215,0);
        glDisable(GL_TEXTURE_2D);r_circle(106,215,69,1,1,.75f,.2f,1);
        r_circle(106,215,62,1,.10f,.063f,.13f,1);
        smb_castle_title(rfont,"1",103,159,105);
        float ring=r_progress(age,15,13);
        r_circle(106,215,69+ring*53,0,1,.89f,.38f,1-ring);
        glPopMatrix();
        float slam=r_impact(age,11,11);
        glPushMatrix();glTranslatef(0,-260*(1-slam),0);
        for(int j=0;j<3;j++)r_ribbon(193+j*23,208+j*23,160,42,14,1,.74f,.17f,1);
        smb_castle_title(rfont,royale.shared?"SHARED WIN":partner>=0?"WINNERS":"WINNER",180+edge*.22f,209,fminf(75,edge*(royale.shared?.091f:partner>=0?.122f:.134f)));
        glPopMatrix();
    }
    float fly=r_impact(age,16,13);
    glPushMatrix();glTranslatef(-(edge+130)*(1-fly),0,0);
    const char* name=royale.failed?"FIGHT UNAVAILABLE":won?p->name:"DRAW";
    if(royale.shared){
        int count=smb_seat_count(royale.shared),row=0;
        float step=fminf(102,322.f/count),size=step*.62f;
        for(unsigned i=0;i<8;i++)if(royale.shared&(1u<<i))
            size=fminf(size,(edge-158)/fmaxf(1,smb_castle_text_width(royale.p[i].name,1,0)));
        for(unsigned i=0;i<8;i++)if(royale.shared&(1u<<i)){
            float y=303+(322-step*count)*.5f+row*step,h=step*.91f;
            float right=edge+31-(y-303)*.47f;
            const float* c=port_color[i];
            glPushMatrix();glTranslatef(-(edge+100)*(1-r_impact(age,17+2*row++,12)),0,0);
            r_ribbon(-10,right+5,y+4,h, h*.46f,.01f,.008f,.035f,1);
            r_ribbon(-10,right,y,h,h*.46f,c[0],c[1],c[2],1);
            r_ribbon(99,right-10,y,h,h*.46f,.025f,.045f,.12f,.83f);
            r_ribbon(-10,right,y,2,1,1,.83f,.44f,1);
            snprintf(line,sizeof line,royale.people&(1u<<i)?"P%u":"CPU %u",i+1);
            smb_castle_title(rfont,line,42,y+h*.29f,fminf(25,h*.42f));
            smb_castle_title(rfont,royale.p[i].name,(86+right-h*.46f)*.5f,y+(h-size)*.5f,size);
            glPopMatrix();
        }
    }else{
        r_ribbon(-10,edge+78,310,124,54,.022f,.02f,.055f,1);
        r_ribbon(-10,edge+67,307,115,48,ink[0],ink[1],ink[2],1);
        r_ribbon(-10,edge+67,307,5,2,1,.82f,.43f,1);
        if(partner>=0){
            const char* mate=royale.p[partner].name;
            snprintf(line,sizeof line,"%s + %s",name,mate);
            float size=fminf(85,(edge-28)/fmaxf(1,smb_castle_text_width(line,1,0)));
            if(size>=50)smb_castle_title(rfont,line,edge*.49f,364-size*.51f,size);
            else{
                /* Equal billing for long names. Follow the angled edge and
                 * use one common size so neither name looks subordinate. */
                float widest=fmaxf(smb_castle_text_width(name,1,0),smb_castle_text_width(mate,1,0));
                size=fminf(53,(edge-28)/fmaxf(1,widest));
                smb_castle_title(rfont,name,edge*.49f+9,338-size*.51f,size);
                smb_castle_title(rfont,mate,edge*.49f-9,390-size*.51f,size);
            }
        }else{
            float h=fminf(90,(edge-23)/fmaxf(1,smb_castle_text_width(name,1,0)));
            smb_castle_title(rfont,name,edge*.49f,364-h*.51f,h);
        }
        float gleam=fmodf(age+130,176);
        if(gleam<13){
            float x=(edge+140)*gleam/13-74;
            r_ribbon(x,x+41,307,115,48,1,1,1,.36f);
            r_ribbon(x+46,x+55,307,115,48,1,1,1,.72f);
        }
    }
    glPopMatrix();glPopMatrix();
    if(won&&!royale.shared){
        if(royale.mode==R_DUOS){
            if(partner<0)snprintf(line,sizeof line,"TEAM %u   /   SOLO",r_team(royale.winner)+1);
            else snprintf(line,sizeof line,"TEAM %u   /   %s %u STATS",r_team(royale.winner)+1,
                royale.people&(1u<<royale.winner)?"PLAYER":"CPU",royale.winner+1);
        }
        else snprintf(line,sizeof line,"%s %u    /    %s",royale.people&(1u<<royale.winner)?"PLAYER":"CPU",royale.winner+1,r_maps[r_map_id(royale.map)]);
        glPushMatrix();glTranslatef(0,248*(1-r_impact(age,24,12)),0);
        float statsLeft=26,statsWidth=edge*.78f-statsLeft;
        r_label(line,statsLeft+statsWidth/2,482,24,statsWidth);
        snprintf(line,sizeof line,"%u KO%s     /     %d HP",p->kos,p->kos==1?"":"S",(int)ceilf(p->hp));
        r_label(line,statsLeft+statsWidth/2,514,36,statsWidth);
        snprintf(line,sizeof line,"%u PTS    /    %s",p->run.score,p->new_best?"NEW BEST":"MATCH SCORE");
        r_label(line,statsLeft+statsWidth/2,560,24,statsWidth);
        glPopMatrix();
    }
    }
    glPopMatrix();
    /* Stack local finishers above the stage strip. Keep the winning team
     * on the main banner and reserve the stage center for the animation. */
    if(won){
        static const char* suffix[]={"","","2ND","3RD","4TH","5TH","6TH","7TH","8TH"};
        int row=0;
        for(unsigned rank=2;rank<=8;rank++)for(int seat=0;seat<4;seat++)
            if((royale.people&(1u<<seat))&&royale.p[seat].place==rank)row++;
        int index=0;
        for(unsigned rank=2;rank<=8;rank++)for(int seat=0;seat<4;seat++){
            if(!(royale.people&(1u<<seat))||royale.p[seat].place!=rank)continue;
            float x=width-295+316*(1-r_impact(age,30+index*3,12)),y=634-39*(row-index++);
            const float* c=port_color[seat];
            r_ribbon(x,x+278,y,35,12,.06f,.05f,.14f,.96f);
            r_ribbon(x,x+53,y,35,12,c[0],c[1],c[2],1);
            snprintf(line,sizeof line,"P%d",seat+1);
            smb_castle_title(rfont,line,x+20,y+5,24);
            r_label(royale.p[seat].name,x+123,y+8,18,136);
            smb_castle_title(rfont,suffix[rank],x+232,y+4,26);
        }
    }
    r_ribbon(-10,width+65,640,80,20,.035f,.025f,.08f,.94f);
    r_ribbon(-10,width+65,640,5,2,ink[0],ink[1],ink[2],1);
    if(royale.time>(royale.failed?25:royale.reward?90:145))
        if(prompt_style){
            if(!royale.failed)result_guide("Y","STANDINGS",width*.215f,677,width*.28f);
            result_guide("A","REMATCH",width*(royale.failed?.34f:.49f),677,width*.25f);
            result_guide("B","FIGHTER ROOM",width*(royale.failed?.66f:.775f),677,width*.31f);
        }else r_label(royale.failed?"A / ENTER    REMATCH          B / BACKSPACE    FIGHTER ROOM":
            "Y / TAB   STANDINGS         A / ENTER   REMATCH         B / BACKSPACE   FIGHTER ROOM",width*.5f,664,25,width-100);
    else r_label(r_maps[r_map_id(royale.map)],width*.5f,664,25,width-100);
    if(slide>0)smb_select_rect(0,0,width,720,1,1,1,.24f*slide);
}
/* Keep the medallion, title and clock on one baseline even in split view. */
static void r_match_banner(float width){
    static const float palettes[][3]={{.65f,.32f,1},{.04f,.78f,1},{1,.35f,.08f}};
    const float* c=palettes[royale.mode];
    unsigned limit=r_limit_ticks(),elapsed=r_elapsed_ticks();
    unsigned sec=limit>elapsed?(limit-elapsed+29)/30:0;
    int intro=royale.state==R_INTRO,boss=royale.state==R_BOSS||royale.reward;
    const char* title=intro?"MELEE ROYALE":royale.reward?"POWER STAR":r_style[royale.mode];
    char value[24];
    if(limit)snprintf(value,sizeof value,"%u:%02u",sec/60,sec%60);
    else strcpy(value,"NO LIMIT");
    if(boss&&!royale.reward){
        float zoom=fminf(royale.views>1?1.25f:1.08f,(width-556)/320.f);
        glPushMatrix();glTranslatef(width*.5f,10,0);glScalef(zoom,zoom,1);
        r_boss_gauge(-7,0,-1);
        if(r_counting()){glPopMatrix();return;}
        r_ribbon(-47,46,50,28,9,.05f,.035f,.1f,.94f);
        r_label(value,0,53,21,70);
        glPopMatrix();return;
    }
    int clock=!intro&&!r_counting()&&!(boss&&royale.reward);
    float t=r_progress(royale.tick,1,13),arrival=(1-t)*(1-t);
    float scale=royale.views>1?fminf(1.23f,(width-345)/388.f):fminf(1,(width-556)/388.f);
    glPushMatrix();glTranslatef(width*.5f,9-60*arrival,0);glScalef(scale,scale,1);
    float l=clock?-159:-125,r=clock?172:139;
    /* Cut steel frame, colored enamel and short speed lines behind the crown. */
    for(int j=0;j<3;j++){
        float x=l-26+j*9;
        r_ribbon(x,x+6,6,34,11,c[0],c[1],c[2],.42f+.23f*j);
    }
    r_ribbon(l-3,r+4,2,46,14,.016f,.019f,.06f,.96f);
    r_ribbon(l-1,r+2,0,44,14,.9f,.94f,1,1);
    r_ribbon(l,r,2,40,13,.07f,.07f,.16f,1);
    r_ribbon(l+2,r-2,3,38,12,c[0]*.56f,c[1]*.56f,c[2]*.56f,1);
    r_ribbon(l-4,r-8,23,17,6,.02f,.018f,.08f,.59f);
    r_ribbon(l+4,r-1,2,3,1,c[0],c[1],c[2],1);
    r_ribbon(l+1,r-10,41,3,1,c[0],c[1],c[2],1);
    float badge=l+18;
    glPushMatrix();glTranslatef(badge,22,0);
    glDisable(GL_TEXTURE_2D);
    r_hex(27,1.09f,0,1,.77f,.16f,1,.77f,.16f);
    r_hex(24,1.09f,0,.065f,.048f,.14f,.065f,.048f,.14f);
    for(int k=-1;k<=1;k++)r_crown_point(k);
    r_ribbon(-11,11,7,3,0,1,.77f,.09f,1);
    glPopMatrix();
    float start=badge+30,stop=clock?r-92:r-16;
    float size=fminf(29,(stop-start)/smb_castle_text_width(title,1,0));
    smb_castle_title(rfont,title,(start+stop)*.5f,21-size*.5f,size);
    if(clock){
        int danger=limit&&!boss&&sec<=30;
        r_ribbon(r-78,r-2,3,38,12,danger?.85f:.035f,.023f,.09f,1);
        r_ribbon(r-80,r-77,3,38,12,1,.78f,.15f,1);
        r_label(value,r-46,9,25,65);
    }
    glPopMatrix();
}
static void r_field_hud(float width,int live,const float* focus){
    if(live?royale.items:royale_adventure_items)for(int i=0;i<5;i++){
        RoyaleDrop* d=&royale.drops[i];float x,y;
        if(!d->expiry||(!royale.mode&&hypotf(d->xyz[0]-focus[0],d->xyz[2]-focus[2])>85)||!r_project(d->xyz,6+sinf((live?royale.tick:SDL_GetTicks()*.03f)*.13333f),&x,&y,width,720))continue;
        r_loot(x,y,d->type);
    }
}
static void r_air_hud(int seat,float x,float y,float width){
    const RoyaleFighter* p=&royale.p[seat];
    if(!p->air[0].wet&&p->air[0].remaining>=0x880)return;
    int air=p->air[0].remaining;
    float step=(width-4)/8.f;
    smb_select_rect(x,y,width,18,.01f,.04f,.1f,.92f);
    for(int k=0;k<8;k++){
        float fill=fminf(1,fmaxf(0,(air-128-k*256)/256.f));
        smb_select_rect(x+2+k*step,y+5,step-2,8,.12f,.21f,.32f,1);
        if(fill>0)smb_select_rect(x+2+k*step,y+5,(step-2)*fill,8,air<0x300?1:.19f,air<0x300?.22f:.88f,air<0x300?.16f:1,1);
    }
}
static void r_bonus_hud(int seat,float x,float y,float w){
    if(royale.mode||royale.state!=R_FIGHT||!(royale.alive&(1u<<seat)))return;
    RoyaleFighter* p=&royale.p[seat];
    int turbo=p->turbo_until>royale.tick;
    if(!turbo&&!p->coins)return;
    char text[64];
    if(turbo){
        unsigned left=(p->turbo_until-royale.tick+29)/30;
        snprintf(text,sizeof text,"TURBO   %u:%02u",left/60,left%60);
        smb_select_rect(x,y,w,23,.34f,.055f,.56f,.96f);
        smb_select_rect(x,y+21,w*(p->turbo_until-royale.tick)/3600.f,2,.99f,.75f,.24f,1);
    }else{
        snprintf(text,sizeof text,"%u/50     %u/8 RED",p->coins%50,p->reds%8);
        smb_select_rect(x,y,w,23,.045f,.035f,.105f,.88f);
    }
    r_label(text,x+w*.5f,y+3,16,w-6);
}
static void r_stock(int,float,float,float,int);
static void r_watch_hud(int seat,float width){
    const typeof(royale.watch[0])* w=&royale.watch[seat];
    if(w->fade){
        float t=w->fade>5?(9-w->fade)*.25f:w->fade*.2f;
        smb_select_rect(0,0,width,720,.018f,.014f,.052f,.9f*t*t*(3-2*t));
    }
    if(w->hold>royale.tick||(royale.alive&(1u<<seat))||!royale.alive)return;
    int id=w->target;
    if(id<0||id>10)return;
    static const float boss_color[][3]={{.08f,.75f,1},{1,.19f,.56f},{1,.38f,.06f}};
    static const char* const boss_name[]={"MASTER HAND","CRAZY HAND","BOWSER"};
    const float* c=id<8?port_color[id]:boss_color[id-8];
    const char* name=id<8?royale.p[id].name:boss_name[id-8];
    char tag[12]="BOSS";
    if(id<8)snprintf(tag,sizeof tag,(royale.people&(1u<<id))?"P%d":"CPU %d",id+1);

    /* Keep the subject anchored while names and camera targets change. */
    glPushMatrix();
    glTranslatef(width*.5f,royale.views>1?544:526,0);
    r_ribbon(-200,218,2,79,18,.01f,.008f,.04f,.91f);
    r_ribbon(-198,216,0,76,18,.22f,.22f,.38f,1);
    r_ribbon(-196,214,2,72,17,.103f,.091f,.19f,1);
    r_ribbon(-198,216,0,3,1,c[0],c[1],c[2],1);
    r_ribbon(-196,-111,3,70,17,c[0],c[1],c[2],.61f);
    r_ribbon(-111,-109,3,70,17,c[0],c[1],c[2],1);

    /* A quiet control line above a separate, high-contrast identity row. */
    r_circle(-96,17,4,1,c[0],c[1],c[2],1);
    r_label("SPECTATING",-38,8,17,93);
    r_ribbon(19,seat?117:51,16,2,0,.57f,.59f,.8f,.68f);
    if(prompt_style)prompt_icon(rfont,"D-PAD",152,17,24,17);else r_label(seat?"D-PAD":"D-PAD OR ARROWS",seat?152:119,9,16,seat?56:122);
    r_ribbon(-105,-32,32,33,8,c[0]*.78f,c[1]*.78f,c[2]*.78f,1);
    r_ribbon(-105,-101,32,33,8,c[0],c[1],c[2],1);
    r_label(tag,-71,37,22,56);
    float size=fminf(32,203/smb_castle_text_width(name,1,0));
    smb_castle_title(rfont,name,73,48-size*.5f,size);

    /* Dress the boss slots with their emblems, never a fighter stock. */
    if(id<8)r_stock(id,-181,10,56,0);
    else if(id==10){
        glPushMatrix();glTranslatef(-153,38,0);glScalef(1.8f,2.05f,1);
        r_boss_marker(0,0);glPopMatrix();
    }else if(smb_hand_poses){
        glPushMatrix();glTranslatef(-153,38,0);
        if(id==9)glScalef(-1,1,1);
        smb_select_sprite(smb_hand_poses,-24,-32,48,64,id==9?.5f:80.5f,.5f,71,95,152,96);
        glPopMatrix();
    }
    for(int side=-1;side<=1;side+=2){
        float x=side<0?-197:193;
        r_ribbon(x-7*side-2,x-7*side+2,27,11,-7*side,1,.85f,.44f,1);
        r_ribbon(x-2,x+2,38,11,7*side,1,.85f,.44f,1);
    }
    glPopMatrix();
}
#include "sm64_pause.h"
/* One presentation across all local views. The entrance uses the original
 * 96-tick pre-countdown window, then clears the screen for READY. */
static void r_lineup_draw(float width){
    /* Keep motion continuous between host updates on Smooth displays.
     * The clock never advances a whole tick while gameplay is paused. */
    static unsigned prior_tick;
    static Uint64 began;
    Uint64 now=SDL_GetPerformanceCounter();
    if(prior_tick!=royale.tick){began=now;prior_tick=royale.tick;}
    float t=royale.tick+fminf(.99f,30.f*(now-began)/SDL_GetPerformanceFrequency());
    float exit=r_progress(t,68,20);
    exit=exit*exit*(3-2*exit);
    float cover=1-exit;
    float cx=width*.5f;
    int count=r_roster_size(),duos=royale.mode==R_DUOS;
    static const float accent[][3]={{.67f,.34f,1},{.09f,.81f,1},{1,.38f,.11f}};
    const float* ink=accent[royale.mode];
    smb_select_rect(0,0,width,720,.018f,.011f,.059f,.84f*cover);
    /* Reveal the live spawn view from the center, reserving a clean beat
     * between the opening curtain and the native Ready graphic. */
    float letterbox=165*(1-exit);
    smb_select_rect(0,0,width,letterbox,.012f,.009f,.04f,.72f*cover);
    smb_select_rect(0,720-letterbox,width,letterbox,.012f,.009f,.04f,.72f*cover);
    if(t>=35&&t<59)r_burst(cx,350,width*.55f,t-35);
    for(int k=-5;k<=5;k++){
        float x=cx+k*180+fmodf(t*1.4f,180);
        r_ribbon(x,x+74,0,720,265,ink[0],ink[1],ink[2],.055f*cover);
    }
    float rise=r_impact(t,0,10),hit=r_progress(t,35,9);
    float thump=sinf(hit*3.141593f);
    glPushMatrix();glTranslatef(cx,-205*(1-rise)-225*exit,0);
    float sweep=r_impact(t,5,12);
    glPushMatrix();glTranslatef(-width*(1-sweep),0,0);
    r_ribbon(-width,width,111,42,15,ink[0]*.66f,ink[1]*.66f,ink[2]*.66f,.76f);
    r_ribbon(-width,width,110,2,0,ink[0],ink[1],ink[2],1);
    r_ribbon(-width,width,152,2,0,ink[0],ink[1],ink[2],.8f);
    char label[128];
    snprintf(label,sizeof label,"%s     /     %s",r_style[royale.mode],r_maps[r_map_id(royale.map)]);
    r_label(label,0,117,28,width-90);
    glPopMatrix();
    float scale=1+.40f*(1-rise)+.095f*thump;
    glTranslatef(0,60,0);glScalef(scale,scale,1);glTranslatef(0,-60,0);
    float title=smb_castle_text_width("MELEE ROYALE",79,0)*.5f;
    for(int side=-1;side<=1;side+=2){
        float x=side*(title+45);
        for(int j=0;j<3;j++){
            float a=x+side*j*18+8+side*width*(1-r_impact(t,4+2*j,10));
            r_ribbon(a-7,a+6,43,46,16,1,.74f,.14f,1-.25f*j);
        }
    }
    smb_castle_title(rfont,"MELEE ROYALE",0,20,79);
    glPopMatrix();

    /* Crop each costume in a parallelogram. Sample a matching horizontal
     * offset at each edge so the diagonal cut never shears a face. */
    float step=fminf(216,(width-84)/count),half=(step-5)*.5f;
    /* Face centers in the supplied 136-pixel portrait rows. */
    static const unsigned char face[]={85,99,94,63,70,66,106,58,77,107,41,
        95,90,70,92,92,83,85,85,88,104,93,46,94,91,96,90,53,77,96,93,85,65};
    float span=step*count;
    for(int i=0,j=0;i<8;i++)if(r_roster()&(1u<<i)){
        float delay=4+j*2,arrive=r_impact(t,delay,11);
        float leave=r_progress(t,69,18);
        leave=leave*leave*(3-2*leave);
        float x=cx+(j+.5f)*step-span*.5f;
        float shift=(j<count/2?-1:1)*(cx+step*.65f+33)*leave;
        int dir=j%2?1:-1;
        j++;
        if(t<=delay||leave>=1)continue;
        float y=dir*590*(1-arrive);
        const float* c=port_color[r_team(i)];
        glPushMatrix();glTranslatef(x+shift,y,0);
        float snap=1+.045f*fmaxf(0,1-fabsf(t-delay-9)/4);
        glTranslatef(0,351,0);glScalef(1,snap,1);glTranslatef(0,-351,0);
        r_ribbon(17-half,17+half,188,340,34,.01f,.01f,.045f,1);
        r_ribbon(17-half,17+half,181,340,34,c[0],c[1],c[2],1);
        r_ribbon(18-half,16+half,187,327,33,c[0]*.60f,c[1]*.60f,c[2]*.60f,1);
        r_ribbon(18-half,16+half,187,327,33,.021f,.015f,.09f,.33f);
        float zoom=fmaxf(213,step+45)*(1+.14f*(1-r_progress(t,delay,29)));
        float top=216,bottom=477;
        float margin=67.4f-135*(half+14)/zoom;
        int row=smb_select_row(royale.p[i].cell,royale.p[i].form);
        float bias=fminf(margin,fmaxf(-margin,face[row]-73.f));
        if(r_lineup){
            glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,r_lineup);
            glColor4f(1,1,1,1);glBegin(GL_QUADS);
            for(int k=0;k<4;k++){
                float v=k>=2?bottom:top;
                float u=17-(v-181)*.1f+((k==0||k==3)?-1:1)*(half-1);
                glTexCoord2f((i*136+68+bias+135*u/zoom)/1088,(.5f+135*(v-top)/zoom)/188);
                glVertex2f(u,v);
            }
            glEnd();
        }
        r_ribbon(17-half,17+half,188,32,3,.025f,.021f,.08f,.92f);
        if(duos&&r_partner(i)<0)snprintf(label,sizeof label,"CPU %d   /   SOLO",i+1);
        else if(duos)snprintf(label,sizeof label,"%s%d   /   TEAM %u",royale.people&(1u<<i)?"P":"CPU ",i+1,r_team(i)+1);
        else snprintf(label,sizeof label,royale.people&(1u<<i)?"PLAYER %d":"CPU %d",i+1);
        glPushMatrix();glTranslatef(0,204,0);glScalef(1,r_impact(t,delay+6,6),1);
        r_label(label,15,-12,23,step-20);
        glPopMatrix();
        r_ribbon(-11-half,-11+half,462,52,5,.035f,.029f,.09f,.97f);
        r_ribbon(-11-half,-11+half,461,3,0,c[0],c[1],c[2],1);
        const char* name=royale.p[i].name;
        float size=fminf(34,fmaxf(22,(step-16)/smb_castle_text_width(name,1,0)));
        glPushMatrix();glTranslatef(-13,488,0);glScalef(1,r_impact(t,delay+9,7),1);
        r_label(name,0,-size*.5f,size,step-15);glPopMatrix();
        float shine=fmaxf(0,1-fabsf(t-(34+j*2))/5);
        if(shine>0)r_ribbon(17-half,17+half,181,340,34,1,1,1,.19f*shine);
        /* A continuous rail covers the seams between the four layers. */
        for(int side=-1;side<=1;side+=2){
            float rail=17+side*(half-1);
            smb_soft_bar(rail-1.4f,181,2.8f,340,34,c[0],c[1],c[2],1,.68f,smb_ui_pixel);
            if(shine>0)smb_soft_bar(rail-1.4f,181,2.8f,340,34,1,1,1,shine,1,smb_ui_pixel);
        }
        glPopMatrix();
    }
    float peel=r_progress(t,69,18);
    float rim=sinf(3.141593f*peel);
    if(rim>0)for(int side=-1;side<=1;side+=2){
        float edge=cx+(count%2?-.5f*step:0)+side*(cx+step*.65f+33)*peel*peel*(3-2*peel)+17;
        r_ribbon(edge-11,edge+11,181,340,34,ink[0],ink[1],ink[2],.42f*rim);
        r_ribbon(edge-2,edge+2,181,340,34,1,.92f,.67f,.96f*rim);
    }
    glPushMatrix();glTranslatef(cx,205*(1-r_impact(t,17,12))+215*exit,0);
    r_ribbon(-340,365,563,66,26,.026f,.018f,.072f,.97f);
    r_ribbon(-340,365,561,3,1,1,.81f,.29f,1);
    r_ribbon(-366,339,628,3,1,1,.66f,.09f,1);
    char roster[40];
    if(duos)r_team_caption(roster,sizeof roster);
    else snprintf(roster,sizeof roster,"%d FIGHTERS",count);
    snprintf(label,sizeof label,"%s     /     %u STOCK%s     /     150 HP",roster,royale.stocks,royale.stocks==1?"":"S");
    glPushMatrix();glTranslatef(0,595,0);glScalef(r_impact(t,23,9),1,1);
    r_label(label,0,-18,35,637);glPopMatrix();
    float glint=r_progress(t,34,24);
    if(glint>0&&glint<1){
        float u=-321+645*glint;
        r_ribbon(u-14,u+14,563,65,26,1,.95f,.72f,.20f*sinf(glint*3.141593f));
    }
    const char* goal=duos?"DEFEAT BOWSER AND CLAIM THE STAR":royale.mode!=R_ARENA||!royale.map?
        "LAST FIGHTER STANDING":royale.map==1?"DEFEAT MASTER HAND AND CLAIM THE STAR":"DEFEAT BOTH HANDS AND CLAIM THE STAR";
    r_label(goal,0,648+86*(1-r_impact(t,26,10)),24,670);
    glPopMatrix();
}
/* One upload per lineup. Shade only the silhouette, including on KO. */
static void r_stock(int i,float x,float y,float size,int out){
    /* Reserve the original spacing, centering the icon at three-quarter size. */
    x+=size*.125f;y+=size*.125f;size*=.75f;
    static GLuint sheet;
    if(!sheet)glGenTextures(1,&sheet);
    if(royale.stock_dirty){
        glBindTexture(GL_TEXTURE_2D,sheet);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,24,192,0,GL_RGBA,GL_UNSIGNED_BYTE,royale.stock_art);
        royale.stock_dirty=0;
    }
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,sheet);
    float v=(24*i+.5f)/192.f;
    glBegin(GL_QUADS);
    for(int pass=0;pass<2;pass++){
        float dx=x+(pass?0:-.035f*size),dy=y+(pass?0:.048f*size);
        if(pass)glColor4f(1,1,1,out?.38f:1);
        else glColor4f(0,0,0,out?.15f:.42f);
        glTexCoord2f(.5f/24,v);glVertex2f(dx,dy);
        glTexCoord2f(23.5f/24,v);glVertex2f(dx+size,dy);
        glTexCoord2f(23.5f/24,v+23.f/192);glVertex2f(dx+size,dy+size);
        glTexCoord2f(.5f/24,v+23.f/192);glVertex2f(dx,dy+size);
    }
    glEnd();glColor4f(1,1,1,1);
}
static void r_record_footer(float width,int card){
    float left=width*.205f,right=width*.812f,mid=width*.505f;
    float span=fminf(width*.335f,334);
    r_ribbon(right-span/2,right+span/2,657,49,14,.53f,.072f,.19f,1);
    r_ribbon(right-span/2,right+span/2,657,2,1,1,.74f,.27f,1);
    const char* back=card?"BACK TO STANDINGS":"BACK TO RESULTS";
    if(prompt_style){
        if(card)result_guide("D-PAD","CHANGE FIGHTER",left,682,width*.345f);
        result_guide("Y",card?"RESULTS":"FIGHTER RECORDS",card?mid:width*.32f,682,width*.29f);
        result_guide("B",back,right,682,span-24);
    }else{
        if(card)r_label("LEFT / RIGHT   CHANGE FIGHTER",left,671,21,width*.33f);
        r_label(card?"TAB   RESULTS":"TAB   FIGHTER RECORDS",card?mid:width*.32f,671,21,width*.28f);
        r_label(card?"BACKSPACE   BACK TO STANDINGS":"BACKSPACE   BACK TO RESULTS",right,671,21,span-32);
    }
}
static void r_score_card(float width){
    unsigned i=royale.record_seat;
    RoyaleFighter* p=&royale.p[i];RoyaleRecord* r=&p->run;
    float cx=width*.5f,w=fminf(width-92,1040),x=cx-w/2;
    const float* c=port_color[i];char s[108];
    smb_select_rect(0,0,width,720,.018f,.012f,.06f,.94f);
    r_ribbon(-10,width+35,25,78,24,.12f,.065f,.22f,1);
    r_ribbon(-10,cx+42,25,78,24,c[0]*.72f,c[1]*.72f,c[2]*.72f,1);
    r_stock(i,x+6,43,42,0);
    snprintf(s,sizeof s,"%s%u   /   %s",royale.people&(1u<<i)?"P":"CPU ",i+1,p->name);
    smb_castle_title(rfont,s,x+w*.28f,43,32);
    r_label(r_style[royale.mode],cx+w*.26f,37,26,w*.41f);
    r_label("FIGHTER RECORD",cx+w*.26f,70,18,w*.4f);
    r_ribbon(-10,width+35,103,3,1,1,.76f,.2f,1);
    const char* labels[]={"SCORE","KOS","HP HEALED","VS FIGHTERS","VS BOSSES","STOCKS LOST","COINS"};
    for(int j=0;j<7;j++){
        float y=183+j*58;
        r_ribbon(x,x+w*.63f,y,53,10,j?.105f:.42f,j?.085f:.13f,j?.2f:.21f,1);
        r_label(labels[j],x+w*.115f,y+16,21,w*.2f);
        for(int b=0;b<2;b++){
            RoyaleRecord* a=b?&p->best:r;
            unsigned values[]={a->score,a->kos,a->healed,a->dealt,a->boss,a->falls,a->coins};
            snprintf(s,sizeof s,"%u",values[j]);
            r_label(b&&(royale.record_error||!p->best.score)?"-":s,x+w*(b?.52f:.315f),y+(j?12:7),j?27:34,w*.17f);
        }
    }
    r_label("STATS",x+w*.115f,143,21,w*.19f);
    r_label("MATCH",x+w*.315f,143,21,w*.18f);
    r_label(royale.people&(1u<<i)?"PERSONAL BEST":"CPU",x+w*.52f,143,21,w*.205f);
    float mid=x+.835f*w;
    r_ribbon(x+w*.66f,x+w,134,40,10,.45f,.12f,.28f,1);
    r_label("BONUS POINTS",mid,143,22,.30f*w);
    const char* names[]={"ROYALE CLEAR","HALF-MINUTE MAN","NO-MISS CLEAR","IMPERVIOUS","CRAZY HAND KO","KO MASTER","OFFENSIVE MASTER"};
    unsigned row=0;
    for(int k=0;k<7;k++)if(r->flags&(1u<<k)){
        float y=183+row++*46;
        r_ribbon(x+w*.66f,x+w,y,42,9,.19f,.13f,.27f,1);
        r_label(names[k],x+w*.776f,y+11,19,w*.214f);
        snprintf(s,sizeof s,"+%d",r_awards[k]);r_label(s,x+w*.94f,y+10,21,w*.1f);
    }
    if(!row)r_label("NO BONUSES",mid,205,22,w*.29f);
    r_label("10 PTS PER DAMAGE",mid,519,19,w*.3f);
    r_label("KO  +500     /     FALL  -500",mid,550,19,w*.31f);
    r_label(!(royale.people&(1u<<i))?"CPU   /   MATCH ONLY":royale.record_error?"RECORD UNAVAILABLE":!p->best.score?"NO PERSONAL BEST YET":p->new_best?"NEW PERSONAL BEST":"BEST RUN STATS SHOWN TOGETHER",cx,598,23,w*.8f);
    r_ribbon(-10,width+40,647,73,20,.14f,.08f,.243f,1);
    r_record_footer(width,1);
}
static void r_standings(float width){
    char s[96];int duo=royale.mode==R_DUOS;
    float cx=width*.5f,w=fminf(width-100,1060),x=cx-w*.5f;
    const float* ink=port_color[royale.winner<8?royale.winner:0];
    smb_select_rect(0,0,width,720,.023f,.013f,.067f,.91f);
    r_ribbon(-8,width+35,23,71,28,.12f,.065f,.22f,1);
    r_ribbon(-8,cx+26,23,71,28,ink[0]*.72f,ink[1]*.72f,ink[2]*.72f,1);
    r_ribbon(-8,width+8,93,3,1,1,.77f,.19f,1);
    smb_castle_title(rfont,"STANDINGS",cx-w*.25f,34,47);
    r_label(r_style[royale.mode],cx+w*.25f,32,26,w*.44f);
    r_label(r_maps[r_map_id(royale.map)],cx+w*.25f,63,20,w*.44f);
    const char* outcome=royale.boss_win==4?"BOWSER WINS":royale.boss_win==3?"MASTER HAND & CRAZY HAND WIN":
        royale.boss_win==2?"CRAZY HAND WINS":royale.boss_win?"MASTER HAND WINS":NULL;
    if(!outcome){
        if(royale.winner>=8)snprintf(s,sizeof s,"NO SURVIVORS");
        else if(royale.shared)snprintf(s,sizeof s,"SHARED VICTORY   /   TIED FOR FIRST");
        else if(duo)snprintf(s,sizeof s,"TEAM %u WINS",r_team(royale.winner)+1);
        else snprintf(s,sizeof s,"%s WINS",royale.p[royale.winner].name);
        outcome=s;
    }
    r_label(outcome,cx,108,28,w);
    const float col[]={.052f,.165f,.393f,.564f,.653f,.757f,.914f};
    const char* label[]={duo?"TEAM RANK":"PLACE","SLOT","FIGHTER",duo?"TEAM":"STOCKS","KOS","HP LEFT","SCORE"};
    for(int j=0;j<7;j++)r_label(label[j],x+col[j]*w,150,18,w*.10f);
    unsigned row=0,count=smb_seat_count(r_roster());
    for(int rank=1;rank<=9;rank++)for(int i=0;i<8;i++){
        RoyaleFighter* p=&royale.p[i];
        if(!(r_roster()&(1u<<i))||(p->place?p->place:9)!=rank)continue;
        const float* c=port_color[r_team(i)];float y=180+(8-count)*27+row++*55;
        int gold=rank==1&&royale.winner<8;
        r_ribbon(x,x+w,y,50,14,.095f+c[0]*.11f,.06f+c[1]*.11f,.16f+c[2]*.11f,.98f);
        r_ribbon(x,x+w*.104f,y,50,14,gold?.98f:.16f,gold?.61f:.12f,gold?.06f:.26f,1);
        r_ribbon(x+w*.104f,x+w*.233f,y,50,14,c[0]*.72f,c[1]*.72f,c[2]*.72f,1);
        if(i==royale.record_seat){
            smb_select_rect(x,y,w,50,1,.78f,.18f,.18f);
            smb_select_rect(x,y,5,50,1,.82f,.21f,1);
            smb_select_rect(x,y+48,w,2,1,.82f,.21f,1);
        }
        if(gold)r_ribbon(x,x+w,y,2,1,1,.82f,.26f,1);
        snprintf(s,sizeof s,"%u",rank);r_label(p->place?s:"-",x+col[0]*w-6,y+8,32,65);
        snprintf(s,sizeof s,(royale.people&(1u<<i))?"P%d":"CPU %d",i+1);
        r_label(s,x+col[1]*w-5,y+12,25,w*.10f);
        r_stock(i,x+.25f*w-16,y+9,32,0);
        r_label(p->name,x+col[2]*w,y+10,28,w*.211f);
        snprintf(s,sizeof s,"%u",duo?r_team(i)+1:p->stocks);r_label(s,x+col[3]*w,y+11,26,64);
        snprintf(s,sizeof s,"%u",p->kos);r_label(s,x+col[4]*w,y+11,26,64);
        snprintf(s,sizeof s,"%d HP",p->stocks?(int)ceilf(fmaxf(p->hp,0)):0);r_label(s,x+col[5]*w,y+11,24,w*.108f);
        r_ribbon(x+w*.826f,x+w,y,50,12,p->new_best?.67f:.17f,p->new_best?.35f:.11f,.19f,1);
        snprintf(s,sizeof s,"%u",p->run.score);
        r_label(s,x+col[6]*w,y+(p->new_best?3:10),27,w*.142f);
        if(p->new_best)r_label("NEW BEST",x+col[6]*w,y+32,14,w*.14f);
    }
    r_ribbon(-10,width+40,647,73,20,.14f,.08f,.243f,1);
    r_record_footer(width,0);
}
static void r_live_table(float width){
    float w=fminf(width-64,1130),x=(width-w)/2;
    r_tally(99);
    smb_select_rect(0,0,width,720,.003f,.005f,.035f,.74f);
    r_ribbon(x,x+w,36,648,22,.035f,.049f,.109f,.98f);
    ui_panel(U_TIDE,x+12,36,w-24,66,1,0);
    ui_stripes(x+34,46,46,9,.72f);ui_stripes(x+w-85,46,46,9,.72f);
    smb_select_rect(x+13,101,w-26,3,1,.76f,.15f,1);
    smb_castle_title(rfont,royale.live_stats?"FIGHTER STATS":"LIVE STANDINGS",width/2,46,44);
    int detail=royale.live_stats&&royale.stats_detail;
    const float col[]={.045f,.134f,.265f,.405f,.50f,.564f,.65f,.76f,.9f};
    const char* head[]={"RANK","SLOT","FIGHTER","HP","LIVES","KOS","DAMAGE","BONUS","SCORE"};
    if(!detail)for(int k=0;k<9;k++)r_label(head[k],x+col[k]*w,117,17,w*(k==2?.15f:.075f));
    RStanding value[8];r_standings_values(value);
    unsigned order[8],count=0;
    for(int i=0;i<8;i++)if(r_roster()&(1u<<i)){
        unsigned j=count++;
        while(j){
            unsigned prev=order[j-1];
            int cmp=r_compare(value[r_team(i)],value[r_team(prev)]);
            if(cmp<0||(!cmp&&(value[r_team(i)].lives?r_team(i)>=r_team(prev):royale.p[i].place>=royale.p[prev].place)))break;
            order[j]=prev;j--;
        }
        order[j]=i;
    }
    unsigned rank=0,teams=0;
    for(unsigned j=0;j<count;j++){
        unsigned i=order[j],team=r_team(i);
        RoyaleFighter* p=&royale.p[i];
        if(!j||team!=r_team(order[j-1])){
            teams++;
            if(!j||r_compare(value[team],value[r_team(order[j-1])]))rank=teams;
        }
        char s[9][48];unsigned bonus=0;
        for(int b=0;b<7;b++)if(p->run.flags&(1u<<b))bonus+=r_awards[b];
        snprintf(s[0],48,"%u",value[team].lives?rank:p->place?p->place:teams);
        snprintf(s[1],48,"%s%u",royale.people&(1u<<i)?"P":"CPU ",i+1);
        snprintf(s[2],48,"%s",p->name);
        if(!p->stocks||p->respawn)strcpy(s[3],p->respawn?"BACK SOON":"OUT");
        else snprintf(s[3],48,"%u",(unsigned)ceilf(p->hp));
        snprintf(s[4],48,"%u",p->stocks);snprintf(s[5],48,"%u",p->kos);
        snprintf(s[6],48,"%u",p->run.dealt+p->run.boss);
        snprintf(s[7],48,"+%u",bonus);snprintf(s[8],48,"%u",p->run.score);
        float y=150+58*j;
        if(royale.live_stats&&royale.stats_detail){
            if(j!=royale.stats_row)continue;
            float card=x+.04f*w,cw=w*.33f,mid=card+cw*.5f;
            ui_panel(U_NAVY,card,126,cw,452,0,0);
            // Same player-color lighting, header and base as the CSS cards.
            ui_portrait_backdrop(card+3,129,cw-6,395,team);
            r_bar(team,card+3,129,cw-6,42,.71f);
            r_bar(team,card+3,129,cw-6,3,1);
            ui_stripes(card+15,139,23,5,.45f);
            ui_stripes(card+cw-44,139,23,5,.45f);
            r_label(s[1],mid,137,26,cw-100);
            float pw=fminf(cw-6,250),ph=pw*187/135;
            if(r_lineup)smb_select_sprite(r_lineup,mid-pw*.5f,519-ph,pw,ph,i*136+.5f,.5f,135,187,1088,188);
            smb_select_rect(card+3,517,cw-6,58,.068f,.025f,.102f,.96f);
            r_bar(team,card+3,517,7,58,1);
            r_label(s[2],mid,527,37,cw-20);
            float left=x+w*.41f,span=w*.55f;
            ui_panel(U_NAVY,left,125,span,56,1,0);
            r_label("MATCH RECORD",left+span*.5f,137,30,span*.76f);
            ui_stripes(left+16,137,30,6,.42f);
            for(int k=0;k<8;k++){
                int idx=k<2?k:k+1,hot=k==royale.stats_field;
                float top=194+48*k;
                ui_panel(hot?U_WINE:U_NAVY,left,top,span,42,hot,hot);
                smb_select_rect(left+span*.54f,top+6,1,30,1,1,1,.28f);
                if(hot)ui_stripes(left+8,top+9,24,4,.85f);
                r_label(head[idx],left+span*.28f,top+9,23,span*.36f);
                r_label(s[idx],left+span*.77f,top+6,28,span*.37f);
            }
            break;
        }
        if(royale.live_stats&&j==royale.stats_row)smb_select_rect(x+15,y-2,w-30,58,1,.79f,.22f,1);
        smb_select_rect(x+18,y,w-36,54,.09f,.11f,.19f,1);
        r_bar(team,x+18,y,w-36,54,p->stocks?.21f:.065f);
        r_bar(team,x+18,y,6,54,1);
        for(int k=0;k<9;k++)r_label(s[k],x+w*col[k],y+14,24,w*(k==2?.16f:k==8?.14f:k==7?.106f:.067f));
    }
    static const char* notes[]={
        "RANK    /    CURRENT PLACEMENT IN THE MATCH",
        "SLOT    /    LOCAL PLAYER OR CPU POSITION",
        "HP    /    HEALTH LEFT ON THIS STOCK",
        "LIVES    /    STOCKS REMAINING INCLUDING THE CURRENT ONE",
        "KOS    /    FIGHTERS KNOCKED OUT",
        "DAMAGE    /    TOTAL DEALT TO FIGHTERS AND BOSSES",
        "BONUS    /    POINTS EARNED FROM MATCH AWARDS",
        "SCORE    /    TOTAL POINTS AFTER BONUSES AND PENALTIES"
    };
    r_label(detail?notes[royale.stats_field]:"TOP KOS   +1,500      /      MOST DAMAGE   +1,000      /      FALL   -500",
            width/2,detail?594:617,20,w*.91f);
    if(royale.live_stats){
        int keys=prompt_device(royale_controller(0),royale.stats_keyboard);
        float gap=fminf(230,w*.23f);
        for(int k=0;k<4;k++){
            const char* key[]={keys?"ARROWS":"D-PAD",detail?(keys?"LEFT / RIGHT":"LS"):(keys?"ENTER":"A"),keys?"ESC":"B",keys?"Z":"RB"};
            const char* action[]={detail?"STAT":"SELECT",detail?"FIGHTER":"DETAILS",detail?"LIST":"BACK","PAUSE"};
            float cx=width*.5f+(k-1.5f)*gap;
            ui_panel(U_NAVY,cx-gap*.48f,643,gap*.96f,37,0,0);
            float kw=fminf(gap*.46f,keys?fmaxf(38,smb_castle_text_width(key[k],13,0)+13):36);
            ui_key(key[k],cx-gap*.36f+kw*.5f,661,kw);
            r_label(action[k],cx+kw*.49f,651,19,gap*.77f-kw);
        }
    }else r_label("LIVE   /   RELEASE VIEW TO CLOSE",width/2,653,17,w*.83f);
}
static void r_draw(void){
    int paused=smb_host_pause_active();
    int live=royale.state>=R_INTRO&&royale.state<=R_END;
    if(!live&&!royale_adventure_items)return;
    SDL_Window* window=SDL_GL_GetCurrentWindow();int w,h;if(!window)return;
    SDL_GL_GetDrawableSize(window,&w,&h);if(w<=0||h<=0)return;
    float width=720.f*w/h;
    smb_ui_pixel=720.f/h;
    if(live&&getenv("SMB_SMOKE")&&getenv("SMB_R_CARD")&&royale.tick>=250){
        if(royale.tick%(getenv("SMB_R_ACTION_CARD")?5:20)==0){
            char card[24];snprintf(card,sizeof card,"card%03u",royale.tick);r_snapshot(card,w,h);
        }
        return;
    }
    if(live&&royale.tick==36&&getenv("SMB_SMOKE")&&getenv("SMB_R_TOUR")){
        // Exercise terrain generation during the short all-course smoke tour.
        smb_royale_terrain();
        char shot[30];snprintf(shot,sizeof shot,"stage%02d",r_map_id(royale.map));
        r_snapshot(shot,w,h);
    }
    /* Classic can present a smaller internal framebuffer. Reset the clip
     * rectangle and viewport for both the countdown and the battle HUD. */
    smb_gl_menu_begin();glViewport(0,0,w,h);
    extern void smb_host_render_hud_at(unsigned,unsigned);
    int split_countdown=live&&royale.views>1&&royale.state!=R_END&&royale.tick>=96&&royale.tick<230;
    if(live&&!split_countdown&&(r_counting()||(royale.tick>=96&&royale.tick<230)||(royale.state==R_END&&!royale.reward&&royale.time<55))) {
        smb_host_render_hud_at(w,h);
    }
    glDisable(GL_DEPTH_TEST);glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,width,720,0,-1,1);
    glMatrixMode(GL_MODELVIEW);glLoadIdentity();
    if(!r_font()){smb_gl_menu_end();return;}
    prompt_device(royale_controller(royale.state==R_END?royale.prompt_port:0),0);
    if(live&&royale.state!=R_END&&(r_show_live()||(getenv("SMB_SMOKE")&&getenv("SMB_R_BOARD")&&royale.tick==260))){r_live_table(width);goto capture;}
    int opening=!paused&&royale.state==R_INTRO&&royale.tick<96;
    if(opening&&royale.tick<68)goto capture;
    if(live&&royale.views>1&&royale.state!=R_END){
        for(int j=0;j<royale.views;j++){
            int seat=royale.seat[j],wide=royale.views==2||(royale.views==3&&j==2);
            int left=!wide&&(j&1)?w/2:0,bottom=j<(royale.views==2?1:2)?h/2:0;
            int vw=wide?w:w/2,vh=h/2;
            float span=720.f*vw/vh;smb_ui_pixel=720.f/vh;
            glViewport(left,bottom,vw,vh);
            glEnable(GL_SCISSOR_TEST);glScissor(left,bottom,vw,vh);
            glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,span,720,0,-1,1);
            glMatrixMode(GL_MODELVIEW);glLoadIdentity();
            memcpy(royale.view,royale.local_view[j],sizeof royale.view);
            memcpy(royale.projection,royale.local_proj[j],sizeof royale.projection);
            r_field_hud(span,live,(royale.alive&(1u<<seat))?royale.p[seat].xyz:royale.watch[seat].focus);
            /* Leave the center free for the shared countdown and start cue. */
            if(split_countdown&&royale.tick<R_GO_TICK+16)continue;
            if(!paused)r_watch_hud(seat,span);
            glPushMatrix();glTranslatef(0,-44,0);r_radar(span,seat);glPopMatrix();
            char info[128];
            if(!paused){
                if(royale.alive&(1u<<seat))snprintf(info,sizeof info,"P%d    %s    /    %d HP    x%u",seat+1,royale.p[seat].name,(int)ceilf(royale.p[seat].hp),royale.p[seat].stocks);
                else if(royale.p[seat].respawn)snprintf(info,sizeof info,"P%d   RETURN IN %u   /   x%u",seat+1,(royale.p[seat].respawn-royale.tick+29)/30,royale.p[seat].stocks);
                else snprintf(info,sizeof info,"P%d    /    OUT",seat+1);
                if(royale.alive&(1u<<seat)){
                    r_air_hud(seat,20,628,430);
                    r_bonus_hud(seat,20,royale.p[seat].air[0].wet||royale.p[seat].air[0].remaining<0x880?603:623,175);
                }
                smb_mode_plate(1+royale.mode,20,648,430,56,0,0);
                r_bar(r_team(seat),20,648,8,56,1);
                r_stock(seat,32,652,48,!royale.p[seat].stocks);
                r_label(info,262,660,30,350);
            }
            r_match_banner(span);
        }
        glDisable(GL_SCISSOR_TEST);glViewport(0,0,w,h);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,width,720,0,-1,1);
        glMatrixMode(GL_MODELVIEW);glLoadIdentity();
        smb_select_rect(0,358,width,4,.025f,.02f,.08f,1);
        if(royale.views>2)smb_select_rect(width/2-2,0,4,royale.views==3?360:720,.025f,.02f,.08f,1);
        if(split_countdown)smb_host_render_hud_at(w,h);
        goto capture;
    }
    r_field_hud(width,live,royale.camera);
    if(!live){smb_gl_menu_end();return;}
    char s[100];int count=0;
    for(int i=0;i<8;i++)if((royale.alive&(1u<<i))||royale.p[i].respawn){
        count++;
    }
    if(royale.state!=R_END){
    if(!paused)r_watch_hud(0,width);
    r_radar(width,0);
    smb_select_rect(14,13,258,37,.02f,.036f,.09f,.91f);
    smb_select_rect(14,13,5,37,.91f,.13f,.24f,1);
    r_label(r_maps[r_map_id(royale.map)],145,22,19,239);
    smb_select_rect(width-269,13,255,37,.02f,.036f,.09f,.91f);
    snprintf(s,sizeof s,"%d LEFT    /    F2   OR   BACK + START",count);
    r_label(s,width-141,24,16,242);
    r_match_banner(width);
    if(royale.state==R_FIGHT||royale.state==R_BOSS){
        if(paused){
            unsigned n=royale.pause_target;
            if(n&&n<=8){
                RoyaleFighter* f=&royale.p[n-1];
                snprintf(s,sizeof s,"%s    /    %u STOCK%s    /    %.0f HP",f->name,f->stocks,f->stocks==1?"":"S",ceilf(f->hp));
            }else if(n==9||n==10)snprintf(s,sizeof s,"%s    /    %.0f HP",n==9?"MASTER HAND":"CRAZY HAND",ceilf(royale.hand_hp[n-9]));
            else if(n==11)snprintf(s,sizeof s,"64 BOWSER    /    %.0f HP",ceilf(royale.boss_hp));else strcpy(s,"STAGE VIEW");
            smb_select_rect(width/2-185,62,370,27,.02f,.035f,.08f,.92f);
            r_label(s,width/2,67,17,353);
        }else if(royale.notice_until>royale.tick&&(royale.state!=R_BOSS||royale.reward)){
            float top=62;
            smb_select_rect(width/2-172,top,344,27,.02f,.035f,.08f,.86f);
            r_label(royale.notice,width/2,top+5,17,320);
        }else if(royale.state==R_FIGHT&&royale.time>450){
            smb_select_rect(width/2-88,61,176,23,.26f,.065f,.39f,.9f);
            r_label(royale.mode?"MOVING ZONE":"RING CLOSING",width/2,65,15,162);
        }
    }
    if(paused)goto capture;
    float cw=(width-24)/r_roster_size();
    for(int i=0,column=0;i<8;i++)if(r_roster()&(1u<<i)){
        float x=14+column++*cw;RoyaleFighter* p=&royale.p[i];int alive=royale.alive&(1u<<i);
        smb_select_rect(x,636,cw-4,72,.018f,.035f,.088f,.94f);
        r_bar(r_team(i),x,636,cw-4,4,alive?1:.45f);
        snprintf(s,sizeof s,"%d   %s",i+1,p->name);
        r_label(s,x+cw*.5f-2,644,16,cw-12);
        float badge=fminf(35,cw*.265f),cx=x+(cw+badge)*.5f;
        if(alive&&p->flash>royale.tick)smb_select_rect(x,662,cw-4,31,.06f,.52f,.28f,.8f);
        r_stock(i,cx-fminf(cw*.45f,65)-badge*.5f,677-badge*.5f,badge,!alive&&!p->respawn);
        if(alive){
            r_air_hud(i,x+4,618,cw-12);
            r_bonus_hud(i,x+4,p->air[0].wet||p->air[0].remaining<0x880?594:612,cw-12);
            snprintf(s,sizeof s,"%d HP",(int)ceilf(p->hp));smb_castle_title(rfont,s,cx,663,fminf(27,(cw-badge-14)/smb_castle_text_width(s,1,0)));
            smb_select_rect(x+6,695,cw-16,6,.21f,.25f,.36f,1);
            r_bar(r_team(i),x+6,695,(cw-16)*fminf(1,p->hp/150),6,1);
            if(p->hp>150)smb_select_rect(x+6,695,(cw-16)*(p->hp-150)/150,6,.32f,1,.71f,1);
        }else if(p->respawn){
            snprintf(s,sizeof s,"BACK IN %u",(p->respawn-royale.tick+29)/30);
            r_label(s,cx,668,19,cw-badge-14);
        }else r_label("OUT",cx,667,21,cw-badge-14);
        if(royale.stocks>1)for(unsigned j=0;j<royale.stocks;j++)
            r_bar(r_team(i),x+cw*.5f-royale.stocks*6+j*12,703,9,4,j<p->stocks?1:.18f);
        if(royale.mode==R_DUOS&&column%2==1)r_bar(r_team(i),x,710,(r_partner(i)<0?1:2)*cw-4,3,1);
    }
    }else if(royale.failed||royale.reward||royale.time>=55){
        if(royale.leaderboard==2)r_score_card(width);else if(royale.leaderboard)r_standings(width);else r_podium(width);
    }
capture:
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_PAUSE")&&royale.live_stats)r_snapshot(royale.stats_detail?"detail":"table",w,h);
    if(live&&royale.state==R_END){
        int age=(int)royale.time-(royale.reward?0:55);
        if(age>=-5&&age<12){
            float opacity=age<0?(age+5)/5.f:1-age/12.f;
            smb_select_rect(0,0,width,720,.92f,.87f,1,.76f*opacity);
        }
        if(royale.exit_action){
            float t=(royale.tick-royale.exit_tick)/10.f;
            if(royale.exit_action==1)smb_select_rect(0,0,width,720,.02f,.01f,.06f,t);
            else{
                float u=r_progress(royale.tick-royale.exit_tick,0,14);
                float edge=(width+330)*u-55;
                smb_select_rect(0,0,width,720,.03f,.018f,.08f,.65f*u);
                r_ribbon(-5,edge+34,0,720,210,.83f,.09f,.29f,1);
                r_ribbon(-5,edge+8,0,720,210,1,.78f,.24f,1);
                r_ribbon(-5,edge,0,720,210,.098f,.054f,.18f,1);
                if(u>.6f){
                    static GLuint logo;
                    if(!logo&&getenv("SMB_LOGO")){
                        FILE* f=fopen(getenv("SMB_LOGO"),"rb");unsigned size[2];
                        if(f){
                            if(fread(size,4,2,f)==2&&size[0]==1024&&size[1]==1024)
                                logo=smb_select_texture(1024,1024,f);
                            fclose(f);
                        }
                    }
                    float a=smb_title_feather((u-.60f)/.40f),side=280*a;
                    if(u>=1){glPushMatrix();glTranslatef(width*.5f-480,0,0);r_arena_backdrop(width*.5f-480,0);glPopMatrix();}
                    if(logo)smb_select_sprite(logo,(width-side)*.5f,(720-side)*.5f,side,side,0,0,1024,1024,1024,1024);
                }
                if(t>3.5f)smb_select_rect(0,0,width,720,0,0,0,fminf(1,(t-3.5f)/1.05f));
            }
        }
    }
    if(opening){
        smb_ui_pixel=720.f/h;
        r_lineup_draw(width);
    }
    if(getenv("SMB_SMOKE")){
        if(opening&&getenv("SMB_R_SEATS")&&(royale.tick==16||royale.tick==38||royale.tick==77||royale.tick==89)){
            char shot[24];snprintf(shot,sizeof shot,"lineup%u",royale.tick);r_snapshot(shot,w,h);
        }
        if(paused&&getenv("SMB_R_PAUSE")){
            static int captured;
            if(!captured++)r_snapshot("paused",w,h);
        }
        if(royale.tick==65)r_snapshot("spawn",w,h);
        if(royale.tick==110)r_snapshot("ready",w,h);
        if(royale.tick==191)r_snapshot("go",w,h);
        if(royale.tick==260)r_snapshot("fight",w,h);
        if(getenv("SMB_R_TORNADO")&&royale.tick>=225&&royale.tick<302&&royale.tick%12==0){
            char name[16];snprintf(name,sizeof name,"spin%u",royale.tick);r_snapshot(name,w,h);
        }
        if(r_counting()&&r_limit_ticks()-r_elapsed_ticks()==111)r_snapshot("last",w,h);
        if(royale.tick==320&&getenv("SMB_R_DROWN"))r_snapshot("air",w,h);
        if(royale.tick==325&&getenv("SMB_R_COLLECT"))r_snapshot("bonus",w,h);
        if(royale.tick==340&&getenv("SMB_R_BAT"))r_snapshot("charge",w,h);
        if(royale.tick==364&&getenv("SMB_R_BAT"))r_snapshot("swing",w,h);
        if(royale.tick==246&&getenv("SMB_R_POWER_TEST"))r_snapshot("metal",w,h);
        if(royale.tick==316&&getenv("SMB_R_POWER_TEST"))r_snapshot("vanish",w,h);
        if(royale.tick==319&&getenv("SMB_R_HANDS"))r_snapshot("entrance",w,h);
        if(royale.hand_tick==SMB_HAND_READY(royale.map-1)+1&&getenv("SMB_R_HANDS"))r_snapshot("entered",w,h);
        if(getenv("SMB_R_WATCH")&&royale.tick==329)r_snapshot("watch",w,h);
        if(getenv("SMB_R_WATCH")&&royale.tick==357)r_snapshot("watch2",w,h);
        if(getenv("SMB_R_WATCH")&&royale.tick==385)r_snapshot("watchNext",w,h);
        if(getenv("SMB_R_WATCH")&&royale.tick==415)r_snapshot("watchPrev",w,h);
        if(royale.tick==228&&getenv("SMB_R_ITEM_TEST"))r_snapshot("loose",w,h);
        if(royale.hand_tick&&royale.reward==78)r_snapshot("landing",w,h);
        if(royale.tick==350&&royale.hand_tick)r_snapshot("hands",w,h);
        if(royale.hand_tick&&getenv("SMB_R_HANDS")&&royale.tick%(getenv("SMB_R_RIG")||getenv("SMB_R_PAIR_TEST")?6:75)==0&&royale.tick<1250){
            char label[24];snprintf(label,sizeof label,"motion%u",royale.tick);
            r_snapshot(label,w,h);
        }
        if(royale.tick==395&&getenv("SMB_R_STOCKS"))r_snapshot("return",w,h);
        if(royale.hand_tick&&getenv("SMB_R_FALLOUT")){
            if(royale.tick==380)r_snapshot("rise",w,h);
            if(royale.tick==402)r_snapshot("bang",w,h);
            if(royale.tick==450)r_snapshot("star",w,h);
        }
        if(royale.state==R_BOSS&&royale.time==65)r_snapshot("boss",w,h);
        if(royale.state==R_END&&royale.time==8)r_snapshot("result",w,h);
        if(royale.state==R_END&&royale.time==65)r_snapshot("burst",w,h);
        if(royale.state==R_END&&royale.time==108)r_snapshot("victory",w,h);
        if(royale.leaderboard&&royale.time==160)r_snapshot("standings",w,h);
        if(royale.leaderboard==2&&royale.time==172)r_snapshot("scorecard",w,h);
        if(royale.state==R_END&&royale.time==146)r_snapshot("podium",w,h);
    }
    smb_gl_menu_end();
}
