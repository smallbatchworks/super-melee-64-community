/* The local battle room reuses the installed fighter, outfit and title atlases. */
extern int royale_port(SDL_JoystickID,int);
extern int royale_local_available(void);
extern void royale_adventure_start(unsigned,unsigned,int,int);
extern void royale_release_ports(void);
static const struct {const char *region,*name,*second;} st_stage_titles[63]={
    {"MUSHROOM KINGDOM","PRINCESS PEACH'S","CASTLE"},{"MUSHROOM KINGDOM","RAINBOW CRUISE"},
    {"DK ISLAND","KONGO JUNGLE"},{"DK ISLAND","JUNGLE JAPES"},
    {"TERMINA","GREAT BAY"},{"HYRULE","TEMPLE"},
    {"DREAM LAND","FOUNTAIN OF","DREAMS"},{"DREAM LAND","GREEN GREENS"},
    {"LYLAT SYSTEM","CORNERIA"},{"LYLAT SYSTEM","VENOM"},
    {"PLANET ZEBES","BRINSTAR"},{"PLANET ZEBES","BRINSTAR DEPTHS"},
    {"YOSHI'S ISLAND","YOSHI'S STORY"},{"YOSHI'S ISLAND","YOSHI'S ISLAND"},
    {"KANTO","POKEMON STADIUM"},{"KANTO SKIES","POKE FLOATS"},
    {"F-ZERO GRAND PRIX","MUTE CITY"},{"F-ZERO GRAND PRIX","BIG BLUE"},
    {"EAGLELAND","ONETT"},{"EAGLELAND","FOURSIDE"},
    {"MUSHROOM","KINGDOM"},{"MUSHROOM","KINGDOM II"},
    {"INFINITE GLACIER","ICICLE MOUNTAIN"},{"SUPERFLAT WORLD","FLAT ZONE"},
    {"SPECIAL STAGES","BATTLEFIELD"},{"SPECIAL STAGES","FINAL","DESTINATION"},
    {"PAST STAGES","DREAM LAND"},{"PAST STAGES","YOSHI'S ISLAND"},{"PAST STAGES","KONGO JUNGLE"},
    [30]={"ISLE DELFINO","DELFINO PLAZA"},[32]={"BOO WOODS","LUIGI'S MANSION"},
    [34]={"MT. DEDEDE","DEDEDE ARENA"},[36]={"LYLAT SYSTEM","FICHINA"},
    [38]={"EAGLELAND","SATURN VALLEY"},[40]={"ANIMAL FOREST","VILLAGE"},
    [42]={"VIOLET CITY","SPROUT TOWER"},[48]={"TROPICAL ISLAND","DOLPHIN PARK"},
    [52]={"SYSTEM BIOS","GAMECUBE REALM"},{"SOUTH ISLAND","GREEN HILL ZONE"},
    {"PAST STAGES","HYRULE CASTLE"},{"PAST STAGES","SAFFRON CITY"},
    {"PAST STAGES","PLANET ZEBES"},{"PAST STAGES","MUSHROOM","KINGDOM"},
    {"PAST STAGES","SECTOR Z"},{"PAST STAGES","PEACH'S CASTLE"},
    [61]={"SPECIAL PAST STAGES","META CRYSTAL"}
};
static GLuint rfont,rpreview,rarenas,ritems,r_lineup,sound_trophies,sound_stages,sound_items;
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
    strcpy(slash+1,"sound-items.bin");f=fopen(path,"rb");
    if(f){sound_items=smb_select_texture(192,1344,f);fclose(f);}
    strcpy(slash+1,"sound-stages.bin");f=fopen(path,"rb");
    if(f){
        if(!fseek(f,0,SEEK_END)&&ftell(f)==288*56*63*4){
            rewind(f);sound_stages=smb_select_texture(288,56*63,f);
        }
        fclose(f);
    }
    strcpy(slash+1,"sound-portraits.bin");f=fopen(path,"rb");
    if(f){
        // Four square tiles. Accept older installations until the cache rebuilds.
        if(!fseek(f,0,SEEK_END)){
            long bytes=ftell(f);
            int side=bytes==384*1536*4?384:bytes==192*768*4?192:0;
            if(side){rewind(f);sound_trophies=smb_select_texture(side,4*side,f);}
        }
        fclose(f);
    }
    strcpy(slash+1,"royale-icons.bin");f=fopen(path,"rb");
    if(f){
        if(!fseek(f,0,SEEK_END)&&ftell(f)==512*320*4){
            rewind(f);ritems=smb_select_texture(512,320,f);
        }
        fclose(f);
    }
    /* The optional sheet is built from the local game's own tour frames.
     * Keep the procedural art on fresh installs or partial cache writes. */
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

static void stamina_preferences(int save){
    if(getenv("SMB_SMOKE"))return;
    char* root=SDL_GetPrefPath("Super Melee 64","Royale");
    if(!root)return;
    char path[2048];snprintf(path,sizeof path,"%sstamina.cfg",root);SDL_free(root);
    FILE* file=fopen(path,save?"w":"r");
    if(!file)return;
    unsigned a,b;
    if(save)fprintf(file,"%u %u\n",r_start_hp,r_cap_hp);
    else if(fscanf(file,"%u %u",&a,&b)==2&&a>=1&&a<=999&&b>=a&&b<=999){
        r_start_hp=a;r_cap_hp=b;
    }
    fclose(file);
}
static void r_init(SmbSelectCell* cells,int pick,int form,int outfit,SDL_GameController* pad){
    if(!royale.level){
        stamina_preferences(0);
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
static const int r_setup_rows[]={0,1,2,4,5,6,7};
static void r_stage_move(int* row,int dx,int dy){
    int cols=royale.mode?3:4,count=royale.mode?3:16;
    if(*row>=0){
        if(dx>0)*row=-1;
        else if(dy)*row=(*row+7+dy)%7;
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
    *repeat=now+(dir==*held?85:1000);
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
    mid=y+h-22;
    if(i>=6){
        smb_select_rect(x+16,mid-2,20,4,.23f,.94f,.78f,1);
        smb_select_rect(x+24,mid-10,4,20,.23f,.94f,.78f,1);
    }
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
    ui_key(key,x+w-11-keyw*.5f,y+17,keyw);
    smb_castle_bold(rfont,action,x+15,y+9,16,0);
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
    char health[80],limit_text[96];
    snprintf(health,sizeof health,"START WITH %u STOCK%s AND %u HP PER STOCK.",royale.stocks,royale.stocks==1?"":"S",r_start_hp);
    size_t used=strlen(health);
    if(r_limit_ticks())snprintf(health+used,sizeof health-used,"   %u MIN LIMIT.",r_limit_ticks()/1800);
    else snprintf(health+used,sizeof health-used,"   NO TIME LIMIT.");
    snprintf(limit_text,sizeof limit_text,"EACH KO RESTORES 35 HP, UP TO %u HP.",r_cap_hp);
    const char* details[]={health,limit_text,hazard};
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
    for(int j=0;j<2;j++){
        int x=68+j*418;
        char label[60];snprintf(label,sizeof label,"%s      %u",j?"HEALING CAP":"START HP",j?r_cap_hp:r_start_hp);
        smb_select_rect(x,538,405,36,.04f,.12f,.24f,1);
        r_label(label,x+202,543,24,385);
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
static const unsigned char r_item_tile[]={34,35,36,37,38,28,1,0,10,18,26,2,27,20,7,21,
            13,6,5,33,4,25,23,14,9,3,11,31,8,30,24,22,16,29,15};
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
static void r_item_action(int i,float x,float y,float w,float h,int focus,int adventure){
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
            smb_select_rect(k+j*6,m+11-size,4,size,accent[0],accent[1],accent[2],j<(adventure?adventure_items.frequency:royale.frequency)?1:.23f);
        }
    }
    smb_select_rect(x+55,y+10,1,h-20,1,1,1,.36f);
    float cx=x+w*.5f+11;
    r_label(preset?"PRESET":"FREQUENCY",cx,y+5,14,w-108);
    r_label(preset?r_presets[(adventure?adventure_items.preset:royale.preset)]:r_rates[(adventure?adventure_items.frequency:royale.frequency)],cx,y+20,26,w-108);
}
static void r_item_panel_mode(int cell,float ex,float ey,int adventure){
    smb_select_rect(-ex,-ey,960+2*ex,720+2*ey,.025f,.019f,.065f,.97f);
    smb_castle_title(rfont,adventure?"ADVENTURE ITEM SWITCH":"ITEM SWITCH",480,14,40);
    r_label(adventure&&!adventure_items.preset?"STAGE   /   SHARED ITEMS WITH SPECIALS THAT VARY BY COURSE":(adventure?adventure_items.preset:royale.preset)?"CHOOSE THE ITEMS THAT CAN APPEAR ON EVERY MAP":
        "STAGE   /   SHARED ITEMS AND THIS MAP'S SPECIALS     +     EDIT ANY ITEM FOR A CUSTOM POOL",480,65,16,880);
    unsigned long long pool=(adventure?adventure_items.item_mask:royale.item_mask);
    if(!adventure&&!(adventure?adventure_items.preset:royale.preset)){
        for(int k=0;k<19;k++)pool&=~r_specials(k);
        pool|=r_specials(royale.mode?16+royale.map:royale.map);
    }
    smb_select_rect(34,496,338,1,.55f,.6f,.86f,.55f);
    smb_select_rect(588,496,338,1,.55f,.6f,.86f,.55f);
    smb_castle_title(rfont,adventure?"HEALING EXTRAS":"ROYALE EXTRAS",480,483,22);
    smb_select_rect(-ex,589,960+2*ex,131+ey,.065f,.061f,.125f,1);
    smb_select_rect(34,589,892,2,.52f,.56f,.8f,.54f);
    for(int i=0;i<R_CELLS;i++){
        float x,y,w,h;r_item_rect(i,&x,&y,&w,&h);
        if(i>=R_PRESET){r_item_action(i,x,y,w,h,i==cell,adventure);continue;}
        int on=!!(pool&R_ITEM(i));
        if(i==cell)smb_select_rect(x-2,y-2,w+4,h+4,1,.78f,.28f,1);
        smb_mode_plate(adventure?0:1+royale.mode,x,y,w,h,0,i==cell);
        /* Slots 34-38 hold the five individual container renders. */


        if(i<35&&ritems){
            int id=r_item_tile[i];
            glColor4f(0,0,0,.82f);
            for(int k=0;k<8;k++){
                float a=k*.78539816f;
                smb_select_sprite(ritems,x+5+1.1f*cosf(a),y+6+1.1f*sinf(a),36,36,64*(id%8)+.5f,64*(id/8)+.5f,63,63,512,320);
            }
            glColor4f(1,1,1,1);
            smb_select_sprite(ritems,x+5,y+6,36,36,64*(id%8)+.5f,64*(id/8)+.5f,63,63,512,320);
        }else if(i>=35)r_loot(x+23,y+24,i-34);
        static const char* heals[]={"HEAL 25%","HEAL 50%","HEAL 80%"};
        r_label(adventure&&i>=35?heals[i-35]:r_item_name[i],x+(w+44)/2,y+6,16,w-51);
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

static void r_item_panel(int cell,float ex,float ey){r_item_panel_mode(cell,ex,ey,0);}
static void r_switch_event(SDL_Event e,SmbSelectAudio* audio,float scale,float ex,float ey,
        int* open,int* selection,int* pointer,float* x,float* y,int adventure){
    int panel=*open,cell=*selection,item_pointer=*pointer;
    float item_x=*x,item_y=*y;
    unsigned preset=adventure?adventure_items.preset:royale.preset;
    unsigned rate=adventure?adventure_items.frequency:royale.frequency;
    unsigned long long mask=adventure?adventure_items.item_mask:royale.item_mask;
    if(e.type==SDL_KEYDOWN&&e.key.repeat&&e.key.keysym.scancode==SDL_SCANCODE_I)return;
    int k=e.type==SDL_KEYDOWN?e.key.keysym.scancode:-1;
    int b=e.type==SDL_CONTROLLERBUTTONDOWN?e.cbutton.button:-1;
    if(k==SDL_SCANCODE_ESCAPE||k==SDL_SCANCODE_BACKSPACE||k==SDL_SCANCODE_B||k==SDL_SCANCODE_I||
       b==SDL_CONTROLLER_BUTTON_B||b==SDL_CONTROLLER_BUTTON_BACK){
        panel=0;smb_select_audio_play(audio,4);goto finish;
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
            if(hit<0)goto finish;
            cell=hit;
        }
        if(cell==R_DONE)panel=0;
        else if(cell==R_FREQUENCY)rate=(rate+1)%R_FREQ_COUNT;
        else if(cell==R_PRESET){
            preset=(preset+1)%4;
            mask=preset==3?0:preset==2?R_HEALS:R_ALL;
        }else{
            if(!adventure&&!preset){
                for(int i=0;i<19;i++)mask&=~r_specials(i);
                mask|=r_specials(royale.mode?16+royale.map:royale.map);
            }
            preset=4;mask^=R_ITEM(cell);
        }
        int on=rate!=R_FREQ_NONE&&mask!=0;if(adventure)royale_adventure_items=on;else royale.items=on;smb_select_audio_play(audio,3);
    }
finish:
    if(adventure)adventure_items=(AdventureItems){preset,rate,mask};
    else {royale.preset=preset;royale.frequency=rate;royale.item_mask=mask;}
    *open=panel;*selection=cell;*pointer=item_pointer;*x=item_x;*y=item_y;
}
static void adventure_item_settings(int save){
    char file[2048],tmp[2056];
    char* dir=getenv("SMB_SMOKE")?NULL:SDL_GetPrefPath("Super Melee 64","Adventure");
    const char* path=dir?dir:getenv("SMB_R_PATH");
    int n=path?snprintf(file,sizeof file,"%s/items-v1.txt",path):-1;
    SDL_free(dir);
    if(n<1||n>=sizeof file)return;
    if(save){
        snprintf(tmp,sizeof tmp,"%s.tmp",file);
        SDL_RWops* f=SDL_RWFromFile(tmp,"wb");
        if(!f){fprintf(stderr,"Adventure items: %s\n",SDL_GetError());return;}
        char line[64];
        int len=snprintf(line,sizeof line,"%u %u %llx\n",adventure_items.preset,adventure_items.frequency,adventure_items.item_mask);
        int ok=SDL_RWwrite(f,line,len,1)==1;
        if(SDL_RWclose(f)||!ok)return;
#ifdef _WIN32
        WCHAR from[2056],to[2048];
        if(!MultiByteToWideChar(CP_UTF8,0,tmp,-1,from,2056)||
           !MultiByteToWideChar(CP_UTF8,0,file,-1,to,2048)||
           !MoveFileExW(from,to,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))fprintf(stderr,"Adventure item save failed\n");
#else
        if(rename(tmp,file))perror("Adventure items");
#endif
    }else{
        SDL_RWops* f=SDL_RWFromFile(file,"rb");
        if(!f)return;
        AdventureItems v;
        char line[64]={0};
        SDL_RWread(f,line,1,sizeof line-1);
        SDL_RWclose(f);
        int ok=sscanf(line,"%u %u %llx",&v.preset,&v.frequency,&v.item_mask)==3;
        if(ok&&v.preset<=4&&v.frequency<R_FREQ_COUNT&&!(v.item_mask&~R_ALL)){
            adventure_items=v;royale_adventure_items=v.frequency&&v.item_mask;
        }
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
        // Title and Sound Test share the same portrait sheet.
        // Pairs of y and distance from cell edge, ending at y=255.
        {0,0,{82,12,91,7,103,3,118,2,132,4,148,10,163,0,255}},
        {1,0,{14,7,29,3,43,1,55,2,67,5,78,9,88,0,96,18,107,8,118,5,132,7,147,14,164,0,255}},
        {2,0,{0,22,8,14,16,9,23,6,32,5,36,5,39,10,47,12,63,16,76,16,85,8,95,3,104,9,117,0,255}},
        {6,0,{5,7,12,2,24,6,38,4,55,2,68,5,85,1,100,3,113,10,123,0,255}},
        // Stop at Diddy's raised elbow, excluding the detached tail tip.
        {7,0,{36,5,42,21,57,14,61,14,66,18,74,30,80,26,83,10,95,3,109,4,125,11,139,0,255}},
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
static void smb_title_charizard(float x,float y,float size,float alpha,float visible){
    glBindTexture(GL_TEXTURE_2D,smb_title_dragon);
    glPushMatrix();glTranslatef(x-size*.5f,y,0);glScalef(size,size,1);
    for(int j=0;j<64&&j<64*visible;j++){
        glBegin(GL_QUAD_STRIP);
        for(int k=0;k<=24;k++)for(int bottom=0;bottom<=1;bottom++){
            float v=fminf(visible,(j+bottom)/64.f),u=k?(.55f+.45f*(k-1)/23.f):0;
            float root=.59f+.114f*smb_title_feather((v-.19f)/.32f);
            float span=smb_title_feather((u-root)/.052f);
            float edge=smb_title_feather((u-.75f)/.16f);
            // The leading edge continues below the shoulder. Ease the
            // outer curve all the way to its tip, keeping the claw fixed.
            float shoulder=1-smb_title_feather((v-.28f)/.23f);
            float tip=fminf(1,fmaxf(0,(v-.28f)/.33f));
            float curve=1-tip*tip*(1.85f-.85f*tip);
            float outer=smb_title_feather((u-.815f)/.065f);
            float open=span*(edge*.135f-.072f)*(shoulder+outer*(curve-shoulder));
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
            smb_title_charizard(x+.058f*w,y,h,arrival,1);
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
static const char smb_title_letters[]="ADELNOPRSTUVYBCHMW";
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
        "00305570a0i8ieheh8", // Y
        "0080a2a587a9ac8e0e 33737535 38787b3b", // B
        "2080a2a57473333b7b79a9ac8e2e0c02", // C
        "0030357570a0ae7e78383e0e", // H
        "00305470a0ae7e7659363e0e", // M
        "002039557980a08e6e594e2e" // W
    };
    enum { W=512,H=800 };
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
            glTexCoord2f((128*(id%4)+2+124*right)/512.f,(160*(id/4)+160*v)/800.f);
            glVertex2f(x+dx[pass]+unit*(12.4f*right-1.2f)+(.5f-v)*height*.21f,cy+dy[pass]+unit*(16*v-8));
        }
        x+=12.5f*unit;
      }
    }
    glEnd();
}
// Keep submenu focus separate from the committed match settings.
static int title_modes, title_mode;
static float title_mode_light[3];
static float title_card_x(int i){return (i-1)*298.f;}
static float title_card_zoom(int i){return .95f+.09f*title_mode_light[i];}
static void smb_title_credits(float focus){
    if(title_modes){
        static const float tint[][3]={{.98f,.13f,.34f},{.08f,.67f,.84f},{1,.42f,.09f}};
        static const char *detail[]={"16 COURSES   /   SURVIVAL","3 ARENAS   /   FREE FOR ALL","TEAM UP   /   FIGHT BOWSER"};
        for(int i=0;i<3;i++){
            float hot=title_mode_light[i],s=title_card_zoom(i),l=.61f+.39f*hot;
            glPushMatrix();glTranslatef(title_card_x(i),240-6*hot,0);glScalef(s,s,1);
            glTranslatef(0,5,0);smb_title_plate(143,36,.015f,.012f,.04f,.4f,0);glTranslatef(0,-5,0);
            smb_title_plate(142,35,.44f+.56f*hot,.51f+.36f*hot,.74f-.46f*hot,.66f,0);
            smb_title_plate(139,32,l*tint[i][0],l*tint[i][1],l*tint[i][2],.18f,1);
            smb_title_word(r_style[i],0,-12,22,0);
            smb_castle_text_face(rfont,detail[i],0,7,15,1,1);
            glPopMatrix();
        }
        smb_castle_text_face(rfont,"CHOOSE A ROYALE MODE",0,283,18,1,1);
    }else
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
    if(!title_modes)smb_castle_text_face(rfont,"SUPER MARIO 64     /     SUPER SMASH BROS. MELEE",0,283,17,1,1);
    smb_castle_text_face(rfont,"ORIGINAL GAMES BY NINTENDO AND HAL LABORATORY, INC.",0,305,14,1,1);
    smb_castle_text_face(rfont,"0.8.0 beta2    /    GitHub    /    memelees    +    smallbatchworks",0,326,16,1,1);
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
    if(title_modes){
        for(int i=0;i<3;i++){
            float s=title_card_zoom(i),dy=(my-240+6*title_mode_light[i])/s;
            if(fabsf(dy)<=35&&fabsf((mx-title_card_x(i))/s+dy*10/35)<=142)return i;
        }
        return -1;
    }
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

#if defined(_WIN32) || defined(__APPLE__)
extern int smb_preview64(int);
#else
static int smb_preview64(int id){return !id;}
#endif
extern short* smb_track_loop(const char*,unsigned*,unsigned*);
extern int smb_bank(const char*,int,short**,unsigned*);
/* Sound Test clip metadata. IDs are zero-based SSM sample indices, not
 * event IDs. Keep the ID with its caption so regrouping does not change playback. */
typedef struct {int loaded;float seconds,bars[40];} SoundProfile;
typedef struct {unsigned short sample; const char* title; SoundProfile profile;} SoundClip;
static SoundClip st_captain[] = {
    {0,"FALCON CHANT AND CLAPS"}, {1,"QUICK SWOOSH"}, {2,"YEAH ROAR"},
    {3,"SHOW ME YOUR MOVES"}, {4,"SHORT GRUNT"}, {5,"RISING BATTLE CRY"},
    {6,"SHARP KICK YELL"}, {7,"HUP GRUNT"}, {8,"HEAVY STRIKE YELL"},
    {9,"FALCON"}, {10,"FALCON KICK"}, {11,"ATTACK SHOUT"},
    {12,"FALLING SCREAM"}, {13,"PAINED GROAN"}, {14,"CUT OFF GASP"},
    {15,"HURT YELL"}, {16,"SHORT EFFORT"}, {17,"LOW GRUNT"},
    {18,"PUNCH"}, {19,"HIGH FALLING CRY"}, {20,"SNORE INHALE"},
    {21,"SNORE EXHALE"}, {22,"BLUE FALCON"}, {23,"COME ON"},
    {24,"YES"}, {25,"DEEP IMPACT"}, {26,"AIR WHISTLE"},
    {27,"RUSHING SLASH"},
};
static SoundClip st_link[] = {
    {0,"CROWD CHANT AND CLAPS"}, {1,"QUICK SWOOSH"}, {2,"HOLLOW POP"},
    {3,"BLADE RING"}, {4,"BLADE DRAW"}, {5,"HEAVY EXHALE"},
    {6,"HUP GRUNT"}, {7,"SHARP ATTACK CRY"}, {8,"HYAH SHOUT"},
    {9,"SHORT STRIKE YELL"}, {10,"HA GRUNT"}, {11,"BREATHY GASP"},
    {12,"STARTLED GRUNT"}, {13,"RISING ATTACK YELL"}, {14,"LONG FALLING SCREAM"},
    {15,"EXHAUSTED SIGH"}, {16,"HURT SHOUT"}, {17,"LOW GRUNT"},
    {18,"QUICK YIP"}, {19,"EFFORT GRUNT"}, {20,"STARTLED GASP"},
    {21,"STRAINED SCREAM"}, {22,"PANT"}, {23,"SHARP SNAP"},
    {24,"HOOKSHOT CHAIN"}, {25,"METAL RATTLE"}, {26,"SHORT HISS"},
    {27,"LONG HISS"}, {28,"RELEASE CLICK"}, {29,"BOMB BLAST"},
    {30,"LOW WHIP"}, {31,"HIGH WHIP"}, {32,"QUICK POP"},
    {33,"SPINNING RUSH"}, {34,"SOFT TAP"}, {35,"HEAVY THUD"},
    {36,"WOODEN KNOCK"},
};
static SoundClip st_clink[] = {
    {0,"CROWD CHANT"}, {1,"QUICK SWOOSH"}, {2,"BLADE RING"},
    {3,"BLADE DRAW"}, {4,"TINY CLICK"}, {5,"HIGH ATTACK YELL"},
    {6,"HUP GRUNT"}, {7,"QUICK GRUNT"}, {8,"STRIKE SHOUT"},
    {9,"HURT YELP"}, {10,"RISING BATTLE CRY"}, {11,"FALLING SCREAM"},
    {12,"LOW GROAN"}, {13,"SHORT PAIN CRY"}, {14,"HUP"},
    {15,"YIP"}, {16,"MILK GULP"}, {17,"RELIEVED EXHALE"},
    {18,"QUICK YIP"}, {19,"STARTLED CRY"}, {20,"HIGH SCREAM"},
    {21,"SHIVERING WHIMPER"}, {22,"QUICK HUP"}, {23,"SHARP SNAP"},
    {24,"HOOKSHOT CHAIN"}, {25,"BLADE SCRAPE"}, {26,"BLADE RING REPRISE"},
    {27,"METAL RATTLE"}, {28,"SHORT HISS"}, {29,"LONG HISS"},
    {30,"RELEASE CLICK"}, {31,"BOMB BLAST"}, {32,"LOW WHIP"},
    {33,"HIGH WHIP"}, {34,"QUICK POP"}, {35,"SPINNING RUSH"},
    {36,"SOFT TAP"}, {37,"HEAVY THUD"}, {38,"WOODEN KNOCK"},
    {39,"HOLLOW CLACK"},
};
static SoundClip st_ganon[] = {
    {0,"CROWD CHANT"}, {1,"QUICK SWOOSH"}, {2,"METAL CLANG"},
    {3,"CHARGING ROAR"}, {4,"STRONG ATTACK CRY"}, {5,"EFFORT GRUNT"},
    {6,"LONG EVIL LAUGH"}, {7,"SHORT EVIL LAUGH"}, {8,"LOW SCOFF"},
    {9,"HIGH SCOFF"}, {10,"HA SHOUT"}, {11,"STRIKE GRUNT"},
    {12,"LOW GRUNT"}, {13,"SHORT GRUNT"}, {14,"HEAVY BREATHING"},
    {15,"CHUCKLE"}, {16,"ORIYA SHOUT"}, {17,"SNORE INHALE"},
    {18,"SNORE EXHALE"}, {19,"STARTLED CRY"}, {20,"FALLING ROAR"},
    {21,"CHOKED GRUNT"}, {22,"PAIN YELL"}, {23,"SHARP HA"},
    {24,"VICTORY LAUGH"}, {25,"DEEP IMPACT"}, {26,"AIR WHISTLE"},
    {27,"RUSHING SLASH"},
};
static SoundClip st_mario[] = {
    {0,"CROWD CHANT"}, {1,"POWER UP CHIME"}, {2,"POWER DOWN CHIME"},
    {3,"RETRO POP"}, {4,"COIN CHIME"}, {5,"RETRO JUMP"},
    {6,"QUICK SWISH"}, {7,"SHORT SWISH"}, {8,"CAPE FLUTTER"},
    {9,"DEEP WHOOSH"}, {10,"CAPE SWEEP"}, {11,"WAH"},
    {12,"WA HA"}, {13,"YAH"}, {14,"HOO"},
    {15,"HA HA"}, {16,"EFFORT GRUNT"}, {17,"YEE HAW"},
    {18,"FALLING SCREAM"}, {19,"WINDED GASP"}, {20,"OH"},
    {21,"HOO HOO"}, {22,"LET'S A GO"}, {23,"STRAINED GRUNT"},
    {24,"SNORE"}, {25,"SLEEP WHISTLE"}, {26,"GULP"},
    {27,"DOH"}, {28,"HERE WE GO"}, {29,"SHORT GRUNT"},
    {30,"OOF"}, {31,"WHOA"},
};
static SoundClip st_drmario[] = {
    {0,"GO DOC CHANT"}, {1,"CAPSULE TRILL"}, {2,"BUBBLING CHIME"},
    {3,"OH 1"}, {4,"HOO HOO 1"}, {5,"HA HA 1"},
    {6,"POWER UP CHIME"}, {7,"POWER DOWN CHIME"}, {8,"COIN CHIME"},
    {9,"RETRO JUMP"}, {10,"QUICK SWISH"}, {11,"SHORT SWISH"},
    {12,"SHEET FLUTTER"}, {13,"RETRO BUZZ"}, {14,"SHEET SWEEP"},
    {15,"WAH"}, {16,"WA HA"}, {17,"YAH"},
    {18,"HOO"}, {19,"HA HA 2"}, {20,"EFFORT GRUNT"},
    {21,"YEE HAW"}, {22,"FALLING SCREAM"}, {23,"WINDED GASP"},
    {24,"OH 2"}, {25,"HOO HOO 2"}, {26,"LET'S A GO"},
    {27,"STRAINED GRUNT"}, {28,"SNORE"}, {29,"SLEEP WHISTLE"},
    {30,"GULP"}, {31,"DOH"}, {32,"HERE WE GO"},
    {33,"SHORT GRUNT"}, {34,"OOF"}, {35,"WHOA"},
};
static SoundClip st_luigi[] = {
    {0,"CROWD CHANT"}, {1,"COMIC WARBLE"}, {2,"POWER UP CHIME"},
    {3,"POWER DOWN CHIME"}, {4,"RETRO POP"}, {5,"COIN CHIME"},
    {6,"RETRO JUMP"}, {7,"QUICK SWISH"}, {8,"SHORT SWISH"},
    {9,"CLOTH FLUTTER"}, {10,"DEEP WHOOSH"}, {11,"SWEEPING RUSH"},
    {12,"MISSILE CHARGE"}, {13,"MISSILE LAUNCH"}, {14,"MISFIRE BLAST"},
    {15,"OH"}, {16,"YIPPEE"}, {17,"YAH"},
    {18,"HOO"}, {19,"HA HA"}, {20,"EFFORT GRUNT"},
    {21,"YAHOO"}, {22,"LONG LAUGH"}, {23,"WINDED OOF"},
    {24,"YAH SHOUT"}, {25,"HOO HOO"}, {26,"LET'S A GO"},
    {27,"STRAINED GRUNT"}, {28,"SNORE"}, {29,"SLEEP WHISTLE"},
    {30,"GULP"}, {31,"SHORT GRUNT"}, {32,"OOF"},
    {33,"LOW GRUNT"}, {34,"WHOA"},
};
static SoundClip st_dk[] = {
    {0,"CROWD CHANT"}, {1,"LOW THUMP"}, {2,"HEAVY SWING"},
    {3,"ROUGH IMPACT"}, {4,"RISING ROAR"}, {5,"SHORT GROWL"},
    {6,"DOUBLE BARK"}, {7,"LIGHT SWISH"}, {8,"HOLLOW BOOM"},
    {9,"SOFT HIT"}, {10,"FAST SWISH"}, {11,"GROUND RUMBLE"},
    {12,"HAND SLAP"}, {13,"LOW GRUNT"}, {14,"HOARSE GRUNT"},
    {15,"ANGRY ROAR"}, {16,"DEEP BELLOW"}, {17,"ROLLING GROWL"},
    {18,"RASPY GRUNT"}, {19,"LOUD ROAR"}, {20,"SHORT ROAR"},
    {21,"SLEEP GROWL"}, {22,"SHARP BARK"},
};
static SoundClip st_fox[] = {
    {0,"GO FOX CHANT"}, {1,"BLASTER DRAW"}, {2,"BLASTER CLICK"},
    {3,"RAPID SWOOSH"}, {4,"MISSION COMPLETE"}, {5,"HA GRUNT"},
    {6,"TEI GRUNT"}, {7,"TORYA SHOUT"}, {8,"SHORT GRUNT"},
    {9,"HA SHOUT"}, {10,"COME ON"}, {11,"FIRE"},
    {12,"GASP"}, {13,"FALLING SCREAM"}, {14,"LOW GROAN"},
    {15,"PAIN YELL"}, {16,"GAH SHOUT"}, {17,"SHARP BREATH"},
    {18,"LIGHT EFFORT"}, {19,"STARTLED GASP"}, {20,"SNORING"},
    {21,"QUICK STRIKE CRY"}, {22,"LOUD HURT YELL"}, {23,"WINDED GRUNT"},
    {24,"SHORT COUGH"}, {25,"REFLECTOR PULSE"}, {26,"FIRE RUSH"},
    {27,"METALLIC SWEEP"}, {28,"HIGH CHIRP"}, {29,"FALLING CHIRP"},
    {30,"BLASTER SHOT 1"}, {31,"BLASTER SHOT 2"}, {32,"BLASTER SHOT 3"},
    {33,"SLIPPY ON SWIMMING"}, {34,"FALCO ON SWIMMING"}, {35,"SLIPPY AND BIRDBRAIN"},
    {36,"PEPPY ON YOUTH"}, {37,"PEPPY WARNS FOX"}, {38,"SLIPPY IS HERE"},
    {39,"FALCO WORRIES"}, {40,"SLIPPY ON SPECIALS"}, {41,"PEPPY ON JUMPING"},
    {42,"FALCO ON CONTROLS"}, {43,"PEPPY ON RADAR"}, {44,"KEEP YOUR EYES OPEN"},
    {45,"FALCO URGES FOX"}, {46,"SLIPPY SNAPS BACK"}, {47,"BEHIND YOU FOX"},
    {48,"TRUST YOUR SENSES"}, {49,"COME ON FOX"},
};
static SoundClip st_falco[] = {
    {0,"CROWD CHANT"}, {1,"SHORT TAP"}, {2,"HIGH POP"},
    {3,"LOW THUD"}, {4,"QUICK STEP"}, {5,"SCOFF"},
    {6,"MISSION COMPLETE"}, {7,"HMPH"}, {8,"HUP"},
    {9,"TOH"}, {10,"RISING GRUNT"}, {11,"ATTACK SHOUT"},
    {12,"FIRE"}, {13,"GASP"}, {14,"FALLING SCREAM"},
    {15,"LOW GROAN"}, {16,"STRAINED GRUNT"}, {17,"PAIN YELL"},
    {18,"QUICK EFFORT"}, {19,"SHORT BREATH"}, {20,"SHARP GRUNT"},
    {21,"SNORING"}, {22,"STARTLED GRUNT"}, {23,"LOUD HURT YELL"},
    {24,"THROAT CLEAR"}, {25,"LOW GRUNT"}, {26,"REFLECTOR PULSE"},
    {27,"BLASTER CLICK"}, {28,"FIRE RUSH"}, {29,"METALLIC SWEEP"},
    {30,"HIGH CHIRP"}, {31,"FALLING CHIRP"}, {32,"BLASTER DRAW"},
    {33,"BLASTER SHOT 1"}, {34,"BLASTER SHOT 2"}, {35,"BLASTER SHOT 3"},
    {36,"ALL SHIPS REPORT IN"}, {37,"SLIPPY REPORTS"}, {38,"PEPPY REPORTS"},
    {39,"PEPPY APOLOGIZES"}, {40,"PEPPY WARNS SLIPPY"}, {41,"SLIPPY NEEDS HELP"},
    {42,"FOX WARNS SLIPPY"}, {43,"SLIPPY THANKS FOX"}, {44,"SLIPPY ON CHARGING"},
    {45,"PEPPY ON BOOSTING"}, {46,"FOX QUESTIONS ADVICE"}, {47,"PEPPY CHEERS FALCO"},
    {48,"SLIPPY GETS EXCITED"}, {49,"REAL BATTLE BEGINS"}, {50,"SLIPPY CALLS ANDROSS"},
    {51,"PEPPY CALMS SLIPPY"}, {52,"FOX WARNS TEAM"},
};
static SoundClip st_wolf[] = {
    {0,"CROWD CHANT AND HOWL"}, {1,"BLASTER DRAW"}, {2,"BLASTER CLICK"},
    {3,"RAPID SWOOSH"}, {4,"SCOFF"}, {5,"HEY"},
    {6,"STRAINED GRUNT"}, {7,"GROWL"}, {8,"HMPH"},
    {9,"STRIKE CRY"}, {10,"DOUSHITA TAUNT"}, {11,"ORIYA SHOUT"},
    {12,"HUP"}, {13,"FALLING HOWL"}, {14,"GROWLING EXHALE"},
    {15,"HURT BARK"}, {16,"PAIN GROWL"}, {17,"SHARP BREATH"},
    {18,"SHORT GRUNT"}, {19,"HUP REPRISE"}, {20,"SNORING"},
    {21,"EFFORT GRUNT"}, {22,"HURT YELL"}, {23,"GASP"},
    {24,"STARTLED YELP"}, {25,"REFLECTOR PULSE"}, {26,"FIRE RUSH"},
    {27,"METALLIC SWEEP"}, {28,"HIGH CHIRP"}, {29,"FALLING CHIRP"},
    {30,"BLASTER SHOT 1"}, {31,"BLASTER SHOT 2"}, {32,"BLASTER SHOT 3"},
    {33,"VICTORY ROAR"}, {34,"MISSION COMPLETE"},
};
static SoundClip st_dedede[] = {
    {0,"KING D CHANT"}, {1,"BASS DROP"}, {2,"DOUBLE BOUNCE"},
    {3,"SOFT THUMP"}, {4,"HAMMER THUD"}, {5,"RISING BLIP"},
    {6,"HIGH SLIDE"}, {7,"INHALE START"}, {8,"INHALE RUSH"},
    {9,"AIR BURST"}, {10,"SHORT AIR BURST"}, {11,"HUP GRUNT"},
    {12,"RASPY GRUNT"}, {13,"BREATHY HOOT"}, {14,"GROWL"},
    {15,"LOW HOOT"}, {16,"PUFF AND CLICK"}, {17,"QUICK HOOT"},
    {18,"FALLING WAIL"}, {19,"DEEP GROAN"}, {20,"HUP"},
    {21,"HOP"}, {22,"SNORING AND WHISTLE"}, {23,"GULP"},
    {24,"MUFFLED GRUNT"}, {25,"ATTACK ROAR"}, {26,"SHORT HURT CRY"},
    {27,"STARTLED BARK"}, {28,"HEAVY ROAR"}, {29,"LOW MOAN"},
    {30,"SLIDE WHISTLE"}, {31,"BUBBLE POP"}, {32,"HAMMER SLAM"},
};
static SoundClip st_diddy[] = {
    {0,"CROWD CHANT"}, {1,"CHATTERING SQUEAKS"}, {2,"SHARP CRACK"},
    {3,"SLOW CHARGE PULSES"}, {4,"FAST CHARGE PULSES"}, {5,"POPGUN SHOT"},
    {6,"SPRINGY HIT"}, {7,"RISING SWOOSH"}, {8,"HIGH BLIP"},
    {9,"ROCKETBARREL THRUST"}, {10,"ROCKET BLAST"}, {11,"HIGH SQUEAK"},
    {12,"QUICK CHIRP"}, {13,"LONG SCREECH"}, {14,"RASPY SQUAWK"},
    {15,"BARK"}, {16,"DOUBLE CHIRP"}, {17,"SHARP SHRIEK"},
    {18,"LONG WHOOP"}, {19,"SHORT WHOOP"}, {20,"WARBLING CRY"},
    {21,"LOW WHINE"}, {22,"LIGHT SQUEAK"}, {23,"TRILL"},
    {24,"BRIEF BARK"}, {25,"SLAP"}, {26,"LIGHT SWISH"},
    {27,"FAST SWISH"}, {28,"HOLLOW BOOM"}, {29,"EXPLOSION"},
    {30,"TINY CLICK"},
};
static SoundClip st_gw[] = {
    {0,"CROWD CHANT"}, {1,"RINGING ALARM"}, {2,"TINY TICK"},
    {3,"SHORT BUZZER"}, {4,"SHORT CLICK"}, {5,"HIGH TICK"},
    {6,"DIGITAL BEEP"}, {7,"LOW CLICK"}, {8,"STEADY BEEP"},
    {9,"PULSING ALARM"}, {10,"PAIRED TICKS"}, {11,"HIGH CHIRRUP"},
    {12,"LONG BUZZER"}, {13,"SPACED TICKS"}, {14,"REPEATING BUZZ"},
    {15,"QUICK BUZZER"}, {16,"METAL PING"}, {17,"SOFT CLICK"},
    {18,"LOW BEEP"}, {19,"HIGH BLIP"}, {20,"LOW BUZZER"},
};
static SoundClip st_ice[] = {
    {0,"CROWD CHANT"}, {1,"RETRO JUMP"}, {2,"HAMMER THUMP"},
    {3,"HIGH YAH"}, {4,"LOW YAH"}, {5,"RISING POP"},
    {6,"IMPACT CLICK"}, {7,"BLIZZARD RUSH"}, {8,"BLIZZARD GUSTS"},
    {9,"SWING WHOOSH"}, {10,"HEAVY HAMMER HIT"}, {11,"RISING WIND"},
    {12,"NANA EI"}, {13,"NANA TA"}, {14,"NANA ORIYA"},
    {15,"NANA GASP"}, {16,"NANA YAH"}, {17,"NANA EFFORT"},
    {18,"NANA FALLING CRY"}, {19,"NANA WHIMPER"}, {20,"NANA HURT YELL"},
    {21,"NANA SHRIEK"}, {22,"NANA HEAVE"}, {23,"NANA SLEEPY SIGH"},
    {24,"NANA YELP"}, {25,"NANA LOUD CRY"}, {26,"NANA HA"},
    {27,"NANA ITA"}, {28,"POPO EI"}, {29,"POPO OH"},
    {30,"POPO ORIYA"}, {31,"POPO RISING CRY"}, {32,"POPO YAH"},
    {33,"POPO EFFORT"}, {34,"POPO FALLING CRY"}, {35,"POPO WHIMPER"},
    {36,"POPO HURT YELL"}, {37,"POPO SHRIEK"}, {38,"POPO HEAVE"},
    {39,"POPO SLEEPY SIGH"}, {40,"POPO YELP"}, {41,"POPO LOUD CRY"},
    {42,"POPO HA"}, {43,"POPO ITA"},
};
static SoundClip st_kirby[] = {
    {0,"CROWD CHANT"}, {1,"TINY POP"}, {2,"HEAVY THUMP"},
    {3,"SOFT THUD"}, {4,"ROLLING RATTLE"}, {5,"SLIDE WHISTLE"},
    {6,"QUICK TAP"}, {7,"SPARKLING POP"}, {8,"DEEP HIT"},
    {9,"CHIRP"}, {10,"SPARKLING CHIME"}, {11,"SHARP IMPACT"},
    {12,"INHALE"}, {13,"GULP"}, {14,"RISING BLIP"},
    {15,"LOW WOBBLE"}, {16,"HIGH WOBBLE"}, {17,"AIR PUFF"},
    {18,"STATIC BURST"}, {19,"RUSHING BLAST"}, {20,"HI"},
    {21,"EI"}, {22,"TOH"}, {23,"HA"},
    {24,"EFFORT GRUNT"}, {25,"TORYA"}, {26,"HMPH"},
    {27,"GROWLING ROAR"}, {28,"FALCON"}, {29,"PUNCH"},
    {30,"LOW GROWL"}, {31,"GASP"}, {32,"RISING SHOUT"},
    {33,"SHORT GRUNT"}, {34,"PK FLASH"}, {35,"PICHU"},
    {36,"PIKACHU"}, {37,"LONG EFFORT"}, {38,"SHARP HA"},
    {39,"HIGH HA"}, {40,"ATTACK YELL"}, {41,"QUICK GRUNT"},
    {42,"FALLING SCREAM"}, {43,"LOW WHIMPER"}, {44,"PAIN SHRIEK"},
    {45,"HURT WAIL"}, {46,"HEAVE"}, {47,"SNORING"},
    {48,"STARTLED GRUNT"}, {49,"HURT SHOUT"}, {50,"STRONG HEAVE"},
    {51,"SHORT YELP"},
};
static SoundClip st_koopa[] = {
    {0,"CROWD CHANT"}, {1,"DESCENDING WHISTLE"}, {2,"SHARP HISS"},
    {3,"HEAVY THUD"}, {4,"RASPING ROAR"}, {5,"HIGH ROAR"},
    {6,"ECHOING BARK"}, {7,"SHORT BARK"}, {8,"LOW BARK"},
    {9,"LONG BELLOW"}, {10,"ROLLING GROWL"}, {11,"RASPY LAUGH"},
    {12,"RISING ROAR"}, {13,"DEEP GRUNT"}, {14,"RUMBLING GROWL"},
    {15,"SHORT GROWL"}, {16,"SNARL"}, {17,"FIRE BREATH STREAM"},
    {18,"FIRE BURST"}, {19,"SHORT FLAME"}, {20,"FLAME PUFF"},
    {21,"CRUNCH"}, {22,"BITE"}, {23,"QUICK IMPACT"},
    {24,"GROUND SLAM"}, {25,"LOW RUSH"},
};
static SoundClip st_lizardon[] = {
    {0,"POKEMON CHANT"}, {1,"WET GROWL"}, {2,"SHORT ROAR"},
    {3,"SNORT"}, {4,"SHARP BARK"}, {5,"RISING GRUNT"},
    {6,"DEEP BARK"}, {7,"WING BEAT"}, {8,"STRAINED BARK"},
    {9,"LOW GRUNT"}, {10,"SHORT GROAN"}, {11,"THROATY GROWL"},
    {12,"LONG GROWL"}, {13,"RISING WAIL"}, {14,"STARTLED GRUNT"},
    {15,"LOUD ROAR"}, {16,"LOW MOAN"}, {17,"SLEEP GROWL"},
    {18,"HEAVY SLAM"}, {19,"WING RUSH"}, {20,"LOW THUD"},
    {21,"HEAVY STOMP"}, {22,"ROCK SMASH"}, {23,"SHARP PING"},
    {24,"ROARING BLAST"}, {25,"QUICK SLAM"}, {26,"FIERY RUSH"},
    {27,"WING FLAP"}, {28,"LOW WING FLAP"}, {29,"ROAR REPRISE"},
    {30,"LOUD FLAP"}, {31,"WING BEAT REPRISE"}, {32,"QUICK BARK"},
    {33,"DESCENDING GROWL"}, {34,"FIRE BREATH STREAM"}, {35,"FIRE BURST"},
    {36,"SHORT FLAME"}, {37,"FLAME PUFF"},
};
static SoundClip st_lucas[] = {
    {0,"CROWD CHANT"}, {1,"TOH"}, {2,"HA"},
    {3,"YAH"}, {4,"HUP"}, {5,"ATTACK CRY"},
    {6,"SHORT GRUNT"}, {7,"FALLING SCREAM"}, {8,"TREMBLING GROAN"},
    {9,"HURT GRUNT"}, {10,"STRAINED GRUNT"}, {11,"WHOOP"},
    {12,"SLEEP BREATHING"}, {13,"QUICK PUFF"}, {14,"PK FIRE"},
    {15,"PK FREEZE"}, {16,"EFFORT GRUNT"}, {17,"PK THUNDER"},
    {18,"STARTLED CRY"}, {19,"GAH"}, {20,"HEAVY SWING"},
    {21,"PSYCHIC SWEEP"}, {22,"DEEP PSI PULSE"}, {23,"STATIC CRACKLE"},
    {24,"LOW HUM"}, {25,"HIGH CHIME"}, {26,"QUICK SWISH"},
    {27,"ELECTRIC CRACKLE"}, {28,"BLAST"}, {29,"BAT CRACK"},
    {30,"HIYA"}, {31,"ROLLING RATTLE"}, {32,"PK FREEZE LONG"},
    {33,"RISING CHIME"}, {34,"RAPID SWISHES"}, {35,"ENERGY BLAST"},
    {36,"RISING BLIP"}, {37,"FALLING BLIP"}, {38,"HUH"},
};
static SoundClip st_ness[] = {
    {0,"CROWD CHANT"}, {1,"QUICK SWOOSH"}, {2,"LOW IMPACT"},
    {3,"TAP"}, {4,"OKAY"}, {5,"SHORT GRUNT"},
    {6,"TOH"}, {7,"YAH"}, {8,"EFFORT GRUNT"},
    {9,"TA SHOUT"}, {10,"OOPS"}, {11,"FALLING SCREAM"},
    {12,"SOFT GROAN"}, {13,"PAIN CRY"}, {14,"NO"},
    {15,"GASP"}, {16,"SNORING"}, {17,"OH"},
    {18,"PK FIRE"}, {19,"PK FLASH"}, {20,"RISING YELL"},
    {21,"PK THUNDER"}, {22,"OUCH"}, {23,"HURT GRUNT"},
    {24,"HEAVY SWING"}, {25,"PSYCHIC SWEEP"}, {26,"DEEP PSI PULSE"},
    {27,"STATIC CRACKLE"}, {28,"LOW HUM"}, {29,"HIGH CHIME"},
    {30,"RISING WHISTLE"}, {31,"SHORT HISS"}, {32,"DOUBLE HISS"},
    {33,"TINY CLICK"}, {34,"AIR PUFF"},
};
static SoundClip st_mhands[] = {
    {0,"DEFEAT SCREAM"}, {1,"MASTER HAND LAUGH"}, {2,"CRAZY HAND LAUGH"},
    {3,"HEAVY SLAM"}, {4,"SQUEAK"}, {5,"SHARP SWAT"},
    {6,"ROUGH SWISH"}, {7,"FADING JET"}, {8,"RISING JET"},
    {9,"DEEP RUSH"}, {10,"HOLLOW BLAST"}, {11,"LOW SWEEP"},
    {12,"SHORT POP"}, {13,"LIQUID WOBBLE"}, {14,"RAPID LASER BURST"},
    {15,"HEAVY IMPACT"}, {16,"ROLLING RUMBLE"}, {17,"METALLIC SCREECH"},
    {18,"DOUBLE HISS"}, {19,"SHORT HISS"},
};
static SoundClip st_mars[] = {
    {0,"CROWD CHANT"}, {1,"METAL CLICK"}, {2,"BLADE DRAW"},
    {3,"BLADE SCRAPE"}, {4,"HIGH CLANG"}, {5,"BLADE TICK"},
    {6,"SWORD CLASH"}, {7,"TA GRUNT"}, {8,"TEI GRUNT"},
    {9,"HUP"}, {10,"HA"}, {11,"RISING TA"},
    {12,"TOA"}, {13,"TORYA"}, {14,"YAH"},
    {15,"HMPH"}, {16,"I CANNOT LOSE"}, {17,"I SAW THROUGH IT"},
    {18,"I WILL NOT LET YOU"}, {19,"RIGHT THERE"}, {20,"TOA SHOUT"},
    {21,"HURT GRUNT"}, {22,"FALLING SCREAM"}, {23,"LOW GROAN"},
    {24,"SHARP YELP"}, {25,"PAIN CRY"}, {26,"QUICK EFFORT"},
    {27,"I WON THIS TIME"}, {28,"I SURVIVED TODAY"}, {29,"LET'S DANCE"},
    {30,"EVERYONE WATCH ME"}, {31,"GASP"}, {32,"SLEEP BREATHING"},
    {33,"OOPS"}, {34,"SURPRISED CRY"}, {35,"BATTLE YELL"},
    {36,"STRAINED GRUNT"}, {37,"METAL HISS"}, {38,"SWORD PING"},
    {39,"BLADE CHARGE"}, {40,"METAL IMPACT"}, {41,"WHIRLING SLASH"},
    {42,"LOW SWOOP"}, {43,"HIGH SWOOP"}, {44,"SHORT SWOOP"},
    {45,"LONG SWOOP"},
};
static SoundClip st_mewtwo[] = {
    {0,"CROWD CHANT"}, {1,"QUIET CHUCKLE"}, {2,"HMPH"},
    {3,"HA"}, {4,"TA"}, {5,"LOW HUM"},
    {6,"HUH"}, {7,"HOARSE GRUNT"}, {8,"QUICK GRUNT"},
    {9,"FALLING SCREAM"}, {10,"LOW GROAN"}, {11,"STARTLED CRY"},
    {12,"HURT MOAN"}, {13,"DEEP LAUGHTER"}, {14,"RISING ROAR"},
    {15,"SHORT GRUNT"}, {16,"SLEEP GROWL"}, {17,"PAIN CRY"},
    {18,"STRAINED GRUNT"}, {19,"SHARP BREATH"}, {20,"GASP"},
    {21,"ENERGY CRACK"}, {22,"ECHOING PULSE"}, {23,"LOW WARP"},
    {24,"RISING WARP"}, {25,"WOBBLING TONE"}, {26,"ENERGY RUSH"},
    {27,"RAPID SPARKS"}, {28,"SWIRLING ENERGY"}, {29,"QUICK ZAP"},
    {30,"DEEP DRONE"}, {31,"PSYCHIC IMPACT"},
};
static SoundClip st_peach[] = {
    {0,"GO PEACH CHANT"}, {1,"SWEET"}, {2,"HA"},
    {3,"YAHOO"}, {4,"YAH SHOUT"}, {5,"HYU"},
    {6,"QUICK YAH"}, {7,"WHOA"}, {8,"HA CHA"},
    {9,"FALLING SCREAM"}, {10,"SOFT GROAN"}, {11,"HIGH SHRIEK"},
    {12,"HURT CRY"}, {13,"GASP"}, {14,"SLEEP SIGH"},
    {15,"STARTLED YELL"}, {16,"OW"}, {17,"WOBBLING CRY"},
    {18,"QUICK POP"}, {19,"OH DID I WIN"}, {20,"THIS IS FUN"},
    {21,"LOW BOUNCE"}, {22,"FLUTTERING PULSES"}, {23,"RISING WHISTLE"},
    {24,"PLUCKING POP"}, {25,"SHORT HISS"}, {26,"EXPLOSIVE HIT"},
    {27,"PAN CLANG"}, {28,"QUICK SWING"}, {29,"HOLLOW HIT"},
};
static SoundClip st_pichu[] = {
    {0,"CROWD CHANT"}, {1,"CHEERFUL PICHU"}, {2,"RASPY CHU"},
    {3,"SHARP PICHU"}, {4,"PI SHOUT"}, {5,"QUICK PICHU"},
    {6,"QUESTIONING PICHU"}, {7,"DRAWN OUT PICHU"}, {8,"LOW PI"},
    {9,"HIGH PI"}, {10,"TINY SQUEAK"}, {11,"FALLING SCREAM"},
    {12,"GROGGY PICHU"}, {13,"HURT PICHU"}, {14,"CHU SCREAM"},
    {15,"LOUD PICHU"}, {16,"QUICK CHU"}, {17,"SLEEP BREATHING"},
    {18,"STARTLED PICHU"}, {19,"CHARGING PI"}, {20,"CHU SHOUT"},
    {21,"RISING PICHU YELL"}, {22,"CHU YELP"}, {23,"ELECTRIC CRACKLE"},
    {24,"SHORT SPARK"}, {25,"THUNDER RUMBLE"}, {26,"HIGH CHIRP"},
    {27,"CHARGE BUILDUP"}, {28,"ELECTRIC RUSH"}, {29,"SPARK HIT"},
    {30,"THUNDER STRIKE"}, {31,"PI GASP"},
};
static SoundClip st_pikachu[] = {
    {0,"CROWD CHANT"}, {1,"LIGHT STEP"}, {2,"QUICK TAP"},
    {3,"HOLLOW POP"}, {4,"PIKA PIKA QUESTION"}, {5,"QUICK STEPS"},
    {6,"SLEEP BREATHING"}, {7,"HIGH PIKA"}, {8,"FORCEFUL PI"},
    {9,"LOW PIKA"}, {10,"RISING PIKA"}, {11,"SHARP PIKACHU"},
    {12,"LONG PIKACHU"}, {13,"HIGH PI"}, {14,"MID PI"},
    {15,"LOW PI"}, {16,"FALLING SCREAM"}, {17,"GROGGY PIKA"},
    {18,"PAIN SHRIEK"}, {19,"LOUD PIKA"}, {20,"PIKA SHOUT"},
    {21,"BREATHY PIKA"}, {22,"QUICK PIKA"}, {23,"GROWLING PIKA"},
    {24,"CHARGING PI"}, {25,"KA SHOUT"}, {26,"STRONG PIKA"},
    {27,"SOFT PIKA"}, {28,"ELECTRIC CRACKLE"}, {29,"SHORT SPARK"},
    {30,"THUNDER RUMBLE"}, {31,"HIGH CHIRP"}, {32,"CHARGE BUILDUP"},
    {33,"ELECTRIC RUSH"}, {34,"SPARK HIT"}, {35,"THUNDER STRIKE"},
};
static SoundClip st_purin[] = {
    {0,"CROWD CHANT"}, {1,"JIGGLYPUFF CALL"}, {2,"QUICK PUFF"},
    {3,"JIGGLY"}, {4,"FORCEFUL PUFF"}, {5,"SOFT PUFF"},
    {6,"HIGH PUFF"}, {7,"FALLING SCREAM"}, {8,"WAVERING PUFF"},
    {9,"JIGGLY SHOUT"}, {10,"LONG JIGGLY"}, {11,"ATTACK YELL"},
    {12,"SOFT COO"}, {13,"ECHOING TRILL"}, {14,"GIGGLE"},
    {15,"SLEEP BREATHING"}, {16,"SLEEPY SIGH"}, {17,"LOW HUM"},
    {18,"TINY SQUEAK"}, {19,"SHORT BUBBLE"}, {20,"BUBBLING TRILL"},
    {21,"SPRINGY SWEEP"}, {22,"BUBBLE DROP"},
};
static SoundClip st_sonic[] = {
    {0,"GO SONIC CHANT"}, {1,"JUMP CHIME"}, {2,"JUMP CHIME ALT"},
    {3,"SPIN RUSH"}, {4,"SPIN RUSH REPRISE"}, {5,"SPIN CHARGE CHIRP"},
    {6,"RISING SPIN TONE"}, {7,"SPRING BOUNCE"}, {8,"DASH BLAST"},
    {9,"HEAVY SMACK"}, {10,"RING CHIME"}, {11,"YEAH"},
    {12,"HEH"}, {13,"HUP"}, {14,"HA"},
    {15,"GO"}, {16,"SHORT GRUNT"}, {17,"READY"},
    {18,"NO"}, {19,"PAINED GROAN"}, {20,"QUICK HUP"},
    /* Silent Sonic sample 21 omitted. */ {22,"DOUBLE CLICK"}, {23,"EFFORT GRUNT"},
    {24,"SNORING"}, {25,"SLEEP WHISTLE"}, {26,"OOPS"},
    {27,"STARTLED GRUNT"}, {28,"I'M SONIC THE HEDGEHOG"}, {29,"CLIPPED GRUNT"},
    {30,"OUCH"}, {31,"HURT GRUNT"}, {32,"HIGH HA SHOUT"},
    {33,"SHORT SPIN HISS"}, {34,"SPIN TONE"}, {35,"QUICK ZOOM"},
    {36,"HA LAUGH"}, {37,"TOO EASY PIECE OF CAKE"}, {38,"LET'S PLAY AGAIN"},
    {39,"SEE YOU LATER TAILS"},
};
static SoundClip st_tails[] = {
    {0,"CROWD APPLAUSE"}, {1,"JUMP CHIME"}, {2,"JUMP CHIME ALT"},
    {3,"SPIN RUSH"}, {4,"SPIN CHARGE CHIRP"}, {5,"YAH"},
    {6,"HA"}, {7,"HUP"}, {8,"YIP"},
    {9,"GO"}, {10,"HOI"}, {11,"FALLING SCREAM"},
    {12,"PANTING"}, {13,"HUP REPRISE"}, {14,"ALL RIGHT"},
    {15,"STRAINED GRUNT"}, {16,"SNORING"}, {17,"OOPS"},
    {18,"NOT FAIR"}, {19,"AH"}, {20,"OW"},
    {21,"WHOA"}, {22,"HA SHOUT"}, {23,"SHORT SPIN HISS"},
    {24,"DEEP RUSHING ECHO"}, {25,"LIGHT POP"}, {26,"QUICK POP"},
    {27,"SLEEP EXHALE"}, {28,"DASH BLAST"}, {29,"YEAH I WON"},
    {30,"LIKE SONIC I WON'T GIVE UP"}, {31,"I DID IT SONIC"},
};
static SoundClip st_samus[] = {
    {0,"CROWD CHANT"}, {1,"ARMOR SWISH"}, {2,"METAL STEP"},
    {3,"HEAVY STEP"}, {4,"TINY TAP"}, {5,"ELECTRONIC CHIRP"},
    {6,"CHARGE SHOT BUILDUP"}, {7,"CHARGE SHOT PULSE"}, {8,"CHARGE SHOT SURGE"},
    {9,"CHARGE SHOT RUMBLE"}, {10,"CHARGE SHOT LOOP"}, {11,"ENERGY DISCHARGE"},
    {12,"EXPLOSION"}, {13,"HIGH BEEP"}, {14,"ELECTRONIC RATTLE"},
    {15,"QUICK TRILL"}, {16,"TRILL REPRISE"}, {17,"ENERGY BURST"},
    {18,"SHORT HISS"}, {19,"LOW POP"}, {20,"ROLLING POP"},
    {21,"ENGINE RUSH"}, {22,"HOLLOW SWEEP"}, {23,"HIGH SQUEAK"},
    {24,"HEAVY BLAST"},
};
static SoundClip st_yoshi[] = {
    {0,"CROWD CHANT"}, {1,"YOSHI CALL"}, {2,"LOW GRUNT"},
    {3,"HA"}, {4,"WOW"}, {5,"QUICK HA"},
    {6,"STRONG HA"}, {7,"TONGUE FLICK VOICE"}, {8,"EFFORT GRUNT"},
    {9,"FALLING WARBLE"}, {10,"SHARP BREATH"}, {11,"HURT YELL"},
    {12,"SHORT WARBLE"}, {13,"QUICK GRUNT"}, {14,"LONG MOAN"},
    {15,"STRIKE CRY"}, {16,"RAPID WARBLE"}, {17,"OW"},
    {18,"SLEEP SIGH"}, {19,"SNORT"}, {20,"CHEERFUL YOSHI"},
    {21,"POM"}, {22,"LONG YOSHI"}, {23,"HURT YELP"},
    {24,"BUBBLE POP"}, {25,"TINY BLIP"}, {26,"LOW THUMP"},
    {27,"WET POP"}, {28,"HEAVY POP"}, {29,"IMPACT"},
    {30,"SHELL CRACK"}, {31,"GULP"}, {32,"EGG BREAK"},
};
static SoundClip st_zs[] = {
    {0,"SHEIK CROWD CHANT"}, {1,"ZELDA CROWD CHANT"}, {2,"ZELDA HUP"},
    {3,"ZELDA HUH"}, {4,"ZELDA TA"}, {5,"ZELDA YAH"},
    {6,"ZELDA GASP"}, {7,"MAGIC SHIMMER"}, {8,"ZELDA STRIKE CRY"},
    {9,"ZELDA HA"}, {10,"ZELDA SHOUT"}, {11,"ZELDA FALLING SCREAM"},
    {12,"ZELDA GRUNT"}, {13,"ZELDA HURT YELL"}, {14,"ZELDA DOUBLE CRY"},
    {15,"ZELDA QUICK GRUNT"}, {16,"ZELDA SIGH"}, {17,"ZELDA QUICK YAH"},
    {18,"ZELDA EFFORT"}, {19,"ZELDA SHARP BREATH"}, {20,"ZELDA SQUEAL"},
    {21,"ZELDA SHORT GASP"}, {22,"SHEIK HMPH"}, {23,"SHEIK HUH"},
    {24,"SHEIK TOH"}, {25,"SHEIK GRUNT"}, {26,"SHEIK TA"},
    {27,"SHEIK TEI"}, {28,"MAGIC SHIMMER ALT"}, {29,"SHEIK QUICK HUP"},
    {30,"SHEIK LONG EXHALE"}, {31,"SHEIK FALLING SCREAM"}, {32,"SHEIK GROAN"},
    {33,"SHEIK HURT CRY"}, {34,"SHEIK YELP"}, {35,"SHEIK TOH GRUNT"},
    {36,"SHEIK HMPH SHORT"}, {37,"SHEIK MORATTA"}, {38,"SHEIK SNORE"},
    {39,"SHEIK GASP"}, {40,"SHEIK LOUD PAIN CRY"}, {41,"SHEIK EFFORT"},
    {42,"SHEIK SHARP BREATH"}, {43,"SHEIK STRAINED GRUNT"}, {44,"MAGIC BLAST"},
    {45,"HEAVY HIT"}, {46,"CHAIN CLACK"}, {47,"SOFT TAP"},
    {48,"QUICK SNAP"}, {49,"METAL HISS"}, {50,"QUICK FLICK"},
    {51,"TINY CHIME"}, {52,"MAGIC CHIMES"}, {53,"BLADE RING"},
    {54,"TRANSFORM SHIMMER"}, {55,"RISING SQUEAK"}, {56,"MAGIC RATTLE"},
    {57,"LOW SWEEP"}, {58,"SHARP SLASH"}, {59,"SPARKLE"},
    {60,"HIGH CLANG"}, {61,"SHORT RING"},
};
static SoundClip st_pokemon[] = {
    {0,"BELL CHIME"}, {1,"CHIKORITA"}, {2,"QUICK PUFF"},
    {3,"WEEZING"}, {4,"HEAVY IMPACT"}, {5,"DEEP BEAST ROAR"},
    {6,"ECHOING LEGENDARY CRY"}, {7,"AIR BLAST"}, {8,"BLASTOISE"},
    {9,"STATIC CRACKLE"}, {10,"EXPLOSION"}, {11,"SCIZOR"},
    {12,"HEAVY SLAM"}, {13,"SNORLAX"}, {14,"SNORLAX DESCENDING"},
    {15,"BELLOSSOM"}, {16,"LOW RUMBLE"}, {17,"MAMA CALL"},
    {18,"MEW"}, {19,"CLEFAIRY"}, {20,"WOBBUFFET"},
    {21,"TOGEPI"}, {22,"WET SLAP"}, {23,"GOLDEEN"},
    {24,"VENUSAUR"}, {25,"DEEP PULSE"}, {26,"SHORT PULSE"},
    {27,"CYNDAQUIL"}, {28,"SHARP STRIKE"}, {29,"SHORT SQUEAK"},
    {30,"CHANSEY"}, {31,"TINY POP"}, {32,"MARILL"},
    {33,"LASER TWANG"}, {34,"FAST SWOOSH"}, {35,"ENERGY STREAM"},
    {36,"SHORT BURST"}, {37,"WATER RUSH"}, {38,"SHARP SPRAY"},
    {39,"RATTLE"}, {40,"ROLLING RUMBLE"}, {41,"SPRAY"},
    {42,"HIGH WHISTLE"}, {43,"SHIMMERING CHIMES"},
};
static SoundClip st_main[] = {
    {0,"METAL JINGLE"}, {1,"ROUGH STEP"}, {2,"SHORT SHUFFLE"},
    {3,"SOLID TAP"}, {4,"SCRAPE"}, {5,"SOFT HIT"},
    {6,"RUNNING STEP"}, {7,"DOUBLE THUD"}, {8,"HEAVY LANDING"},
    {9,"LOW IMPACT"}, {10,"TUMBLING THUD"}, {11,"DOUBLE STEP"},
    {12,"ECHOING IMPACT"}, {13,"HOLLOW THUD"}, {14,"ROUGH THUMP"},
    {15,"MUFFLED TAP"}, {16,"GRITTY SLIDE"}, {17,"LONG SKID"},
    {18,"SHORT SKID"}, {19,"SHARP SCRAPE"}, {20,"SCUFF 1"},
    {21,"QUICK CRUNCH"}, {22,"HOLLOW KNOCK"}, {23,"WOODEN CLACK"},
    {24,"WET CRUNCH"}, {25,"SHORT SQUISH"}, {26,"TINY POP 1"},
    {27,"BASS PULSE"}, {28,"TINY TICK"}, {29,"HEAVY FOOTFALL"},
    {30,"QUICK STEP"}, {31,"WIDE SWING"}, {32,"SHORT SWING"},
    {33,"FAST SWING"}, {34,"LIGHT SWING"}, {35,"DULL HIT"},
    {36,"HEAVY SMACK"}, {37,"TINY SNAP"}, {38,"LONG WIND RUSH"},
    {39,"SHORT WIND RUSH"}, {40,"CRUNCH 1"}, {41,"COIN CHIME"},
    {42,"QUICK SLAP 1"}, {43,"EXPLOSIVE HIT"}, {44,"HEAVY STRIKE"},
    {45,"PUNCH IMPACT"}, {46,"WHIP CRACK"}, {47,"HARD SMACK"},
    {48,"LIGHT SMACK"}, {49,"ECHOING SMACK"}, {50,"SHARP SMACK"},
    {51,"DEEP THUMP"}, {52,"DIZZY CHIRPING"}, {53,"RISING RUSH"},
    {54,"ENERGY SWEEP"}, {55,"ELECTRIC HIT"}, {56,"DOUBLE SHOCK"},
    {57,"ELECTRIC CRASH"}, {58,"BASS BLAST"}, {59,"RUMBLING HIT"},
    {60,"HEAVY CRASH 1"}, {61,"METAL THUD"}, {62,"HIGH METAL PING"},
    {63,"METALLIC STRIKE"}, {64,"METAL CLASH"}, {65,"LOW PULSE"},
    {66,"LIGHT SLASH"}, {67,"MEDIUM SLASH"}, {68,"HEAVY SLASH"},
    {69,"FLAME BURST"}, {70,"DEEP FLAME BURST"}, {71,"EXPLOSION"},
    {72,"ROLLING EXPLOSION"}, {73,"LARGE EXPLOSION"}, {74,"FIRE RUMBLE"},
    {75,"FIRE SURGE"}, {76,"QUICK FLAME"}, {77,"TINY TAP 1"},
    {78,"TRIGGER CLICK"}, {79,"HIGH BLIP"}, {80,"SHORT POP"},
    {81,"LOW POP"}, {82,"LASER CHIRP"}, {83,"METAL CRASH"},
    {84,"BELL RING"}, {85,"HAMMER THEME"}, {86,"RETRO HAMMER BEEPS"},
    {87,"LOW RUMBLE"}, {88,"RISING RUMBLE"}, {89,"ENERGY RUSH"},
    {90,"FADING ENERGY"}, {91,"LONG HISS"}, {92,"SOFT KNOCK"},
    {93,"HARD KNOCK"}, {94,"RAPID SPARKS"}, {95,"SHORT HISS"},
    {96,"METAL BEEP"}, {97,"DOUBLE CHIME"}, {98,"SHORT CHIME"},
    {99,"TINY BEEP"}, {100,"HEAVY SWING HIT"}, {101,"SOFT TAP"},
    {102,"SHORT SPIN SWOOSH"}, {103,"RAPID SWOOSH"}, {104,"LOW SWISH"},
    {105,"LOW THUD"}, {106,"QUICK SWOOSH"}, {107,"LIGHT SWISH"},
    {108,"SHORT SWISH"}, {109,"FAST SWISH"}, {110,"FAST TAP"},
    {111,"LOW CLICK"}, {112,"WOOD CLICK"}, {113,"WOODEN CREAK"},
    {114,"RATTLING KNOCKS"}, {115,"ORCHESTRA HIT"}, {116,"DRAMATIC STING"},
    {117,"STATIC CHIRP"}, {118,"ECHOING CHIME"}, {119,"HIGH CHIRP"},
    {120,"MENU BUZZER"}, {121,"QUICK TICK"}, {122,"METALLIC CHIME"},
    {123,"DIGITAL TRILL"}, {124,"LIGHT CLICK"}, {125,"BRIGHT CHIME"},
    {126,"SPRING TWANG"}, {127,"BUBBLE POP"}, {128,"SHORT POP CLICK"},
    {129,"DOOR CREAK"}, {130,"DOOR SLAM"}, {131,"RISING WHISTLE"},
    {132,"ERROR HORN"}, {133,"BASS HIT"}, {134,"FALLING WHISTLE"},
    {135,"CAMERA SHUTTER"}, {136,"MALE ATTACK SHOUT"}, {137,"SHORT GROWL"},
    {138,"MARIO LAUGH"}, {139,"PIKACHU CALL"}, {140,"HIGH DOUBLE BLIP"},
    {141,"LOW DOUBLE BLIP"}, {142,"LIQUID POP"}, {143,"SOFT IMPACT"},
    {144,"ECHOING SCREECH"}, {145,"GUNSHOT"}, {146,"LASER SHOT HIGH"},
    {147,"LASER SHOT LOW"}, {148,"METAL CLICK"}, {149,"SPARKLING CHIRP"},
    {150,"HIGH SQUEAK"}, {151,"QUICK SQUEAK"}, {152,"SWITCH CLICK"},
    {153,"LONG SPRAY"}, {154,"DOUBLE SPRAY"}, {155,"SHORT SPRAY"},
    {156,"BURSTING BLAST"}, {157,"TINY HIT"}, {158,"ECHOING POP"},
    {159,"LIGHT TICK"}, {160,"SPRING CLICK"}, {161,"SHORT CLACK"},
    {162,"EXPLOSIVE CRACK"}, {163,"HIGH WHISTLE"}, {164,"WOODEN CRASH"},
    {165,"QUICK RUSH"}, {166,"LOW BLIP"}, {167,"BELL HIT"},
    {168,"HIGH BELL HIT"}, {169,"CRUMBLING CRASH"}, {170,"SHARP STRIKE"},
    {171,"METAL LATCH"}, {172,"ENERGY BUILDUP"}, {173,"ENERGY SLASH"},
    {174,"ENERGY SLASH REPRISE"}, {175,"TINY TAP 2"}, {176,"SOFT TICK"},
    {177,"HOLLOW THUMP"}, {178,"HARD THUMP"}, {179,"WOODEN TAP"},
    {180,"SNAP"}, {181,"BUBBLE RISE"}, {182,"RUBBER SQUEAK"},
    {183,"HORN BEEP"}, {184,"ECHOING CRY"}, {185,"SHIMMERING CHIMES"},
    {186,"RAPID CLICKS"}, {187,"UPWARD WHISTLE"}, {188,"DOWNWARD WHISTLE"},
    {189,"RATTLE"}, {190,"POWER UP CHIME"}, {191,"CRUNCHING HIT"},
    {192,"SOFT HARP CHIME"}, {193,"SHORT KNOCK"}, {194,"GLASS SHATTER"},
    {195,"LOW THUMP"}, {196,"BRIGHT CRASH"}, {197,"WATER DROP"},
    {198,"SHORT FANFARE"}, {199,"LONG FANFARE"}, {200,"BRIEF TAP"},
    {201,"HEAVY BLAST"}, {202,"RISING WARP"}, {203,"FALLING WARP"},
    {204,"DOUBLE CLICK"}, {205,"SPRING POP"}, {206,"METAL CLANG"},
    {207,"ROUGH IMPACT"}, {208,"SPRING BOUNCE"}, {209,"ROLLING GROWL"},
    {210,"RAPID RATTLE"}, {211,"LIGHT CLAP"}, {212,"SHARP SNAP"},
    {213,"DEEP RUMBLE"}, {214,"ELECTRONIC SWIRL"}, {215,"SLAM"},
    {216,"CROWD GASP"}, {217,"CROWD CHEER"}, {218,"CROWD APPLAUSE"},
    {219,"CROWD GROAN"}, {220,"SCATTERED CLAPPING"}, {221,"HEAVY RUSTLE"},
    {222,"CRUNCH 2"}, {223,"WET SQUISH"}, {224,"TINY POP 2"},
    {225,"HEAVY STEP"}, {226,"LIGHT STEP"}, {227,"SOFT STEP"},
    {228,"STOMP"}, {229,"HIGH METAL TAP"}, {230,"SHORT STEP"},
    {231,"METAL PING"}, {232,"SCUFF 2"}, {233,"HIGH TICK"},
    {234,"LOW TAP"}, {235,"HOLLOW STEP"}, {236,"JUMP BLIP"},
    {237,"HEAVY CRASH 2"}, {238,"LOW CRASH"}, {239,"QUICK SLAP 2"},
    {240,"LIGHT POP"}, {241,"SHARP CLICK"}, {242,"LOW BLOOP"},
    {243,"METAL SLAM"}, {244,"SOFT POP"}, {245,"LOW BUBBLE"},
};
static SoundClip st_title_call[] = {
    {0,"SUPER MELEE 64"},
};
static SoundClip st_names[] = {
    {0,"CAPTAIN FALCON"}, {1,"DONKEY KONG"}, {2,"DR MARIO"},
    {3,"FIGHTING WIRE FRAMES"}, {4,"FALCO"}, {5,"FOX"},
    {6,"GANONDORF"}, {8,"GIGA BOWSER"}, {9,"GIGA KOOPA"},
    {10,"MR GAME AND WATCH"}, {11,"ICE CLIMBERS"}, {12,"ROY"},
    {13,"JIGGLYPUFF"}, {14,"PURIN"}, {15,"KIRBY"},
    {16,"BOWSER"}, {17,"KOOPA"}, {18,"LINK"},
    {19,"YOUNG LINK"}, {20,"LUIGI"}, {21,"MARIO"},
    {22,"MARTH"}, {24,"MEWTWO"}, {25,"MASTER HAND"},
    {26,"NESS"}, {27,"PEACH"}, {28,"PICHU"},
    {29,"PIKACHU"}, {30,"SAMUS"}, {31,"YOSHI"},
    {32,"SHEIK"}, {33,"ZELDA"}, {53,"WOLF"},
    {54,"CHARIZARD"}, {55,"DIDDY KONG"}, {56,"KING DEDEDE"},
    {57,"LUCAS"}, {58,"SONIC"}, {59,"TAILS"},
};
static SoundClip st_players[] = {
    {40,"PLAYER ONE"}, {41,"PLAYER TWO"}, {42,"PLAYER THREE"},
    {43,"PLAYER FOUR"}, {51,"COMPUTER PLAYER"}, {49,"TEAM"},
    {52,"BONUS CHARACTER"}, {7,"GIANT"}, {23,"METAL"},
};
static SoundClip st_countdown[] = {
    {44,"READY"}, {35,"FIVE"}, {36,"FOUR"},
    {46,"THREE"}, {48,"TWO"}, {39,"ONE"},
    {38,"GO"},
};
static SoundClip st_match[] = {
    {37,"GAME"}, {47,"TIME"}, {34,"DEFEATED"},
    {45,"SUCCESS"}, {50,"BREAK THE TARGETS"},
};
static SoundClip st_nr_vs[] = {
    {0,"NO CONTEST"}, {1,"SUDDEN DEATH"}, {2,"BLUE TEAM"},
    {3,"GREEN TEAM"}, {4,"RED TEAM"}, {5,"THIS GAME'S WINNER IS"},
    {6,"WINS"},
};
static SoundClip st_nr_1p[] = {
    {0,"A NEW RECORD"}, {1,"CONGRATULATIONS"}, {2,"CONTINUE"},
    {3,"GAME OVER"}, {4,"AND"}, {5,"WOW INCREDIBLE"},
    {6,"COMPLETE"}, {7,"BONUS STAGE"}, {8,"FAILURE"},
    {9,"RACE TO THE FINISH"}, {10,"VERSUS"},
};
static SoundClip st_nr_select[] = {
    {0,"MULTI MAN MELEE"}, {1,"HOME RUN CONTEST"}, {2,"TRAINING MODE"},
    {3,"ALL STAR"}, {4,"CHOOSE YOUR CHARACTER"}, {5,"MELEE"},
    {6,"DECISION"}, {7,"GRAB THE COINS"}, {8,"SURVIVAL"},
    {9,"TOURNAMENT MODE"}, {10,"CAMERA"}, {11,"STAMINA"},
    {12,"SUPER SUDDEN DEATH"}, {13,"GIANT MELEE"}, {14,"TINY MELEE"},
    {15,"INVISIBLE MELEE"}, {16,"FIXED CAMERA"}, {17,"SINGLE BUTTON"},
    {18,"HOW TO PLAY"}, {19,"COMPUTER PLAYER"}, {20,"STOCK PLAYER REMOVED"},
    {21,"WINNER DROPS OUT"}, {22,"LOSER DROPS OUT"},
};
static SoundClip st_nr_title[] = {
    {0,"NINTENDO ALL STAR"}, {1,"SUPER SMASH BROTHERS MELEE"}, {2,"DAIRANTOU"},
    {3,"SMASH BROTHERS LONG"}, {4,"SMASH BROTHERS MELEE"},
};
static SoundClip st_it0[]={{71,"EXPLOSION"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it1[]={{164,"WOODEN CRASH"},{71,"EXPLOSION"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{177,"HOLLOW THUMP"}};
static SoundClip st_it2[]={{169,"CRUMBLING CRASH"},{178,"HARD THUMP"},{71,"EXPLOSION"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"}};
static SoundClip st_it3[]={{162,"EXPLOSIVE CRACK"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{181,"BUBBLE RISE"}};
static SoundClip st_it4[]={{197,"WATER DROP"},{198,"SHORT FANFARE"},{199,"LONG FANFARE"},{166,"LOW BLIP"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"}};
static SoundClip st_it5[]={{200,"BRIEF TAP"},{201,"HEAVY BLAST"},{178,"HARD THUMP"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"}};
static SoundClip st_it6[]={{158,"ECHOING POP"},{72,"ROLLING EXPLOSION"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it7[]={{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{181,"BUBBLE RISE"}};
static SoundClip st_it8[]={{192,"SOFT HARP CHIME"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{176,"SOFT TICK"}};
static SoundClip st_it9[]={{142,"LIQUID POP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{176,"SOFT TICK"}};
static SoundClip st_it10[]={{168,"HIGH BELL HIT"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"}};
static SoundClip st_it11[]={{100,"HEAVY SWING HIT"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{179,"WOODEN TAP"}};
static SoundClip st_it12[]={{172,"ENERGY BUILDUP"},{173,"ENERGY SLASH"},{174,"ENERGY SLASH REPRISE"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it13[]={{165,"QUICK RUSH"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it14[]={{160,"SPRING CLICK"},{159,"LIGHT TICK"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it15[]={{160,"SPRING CLICK"},{159,"LIGHT TICK"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it16[]={{145,"GUNSHOT"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{180,"SNAP"}};
static SoundClip st_it17[]={{194,"GLASS SHATTER"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{163,"HIGH WHISTLE"}};
static SoundClip st_it18[]={{181,"BUBBLE RISE"},{142,"LIQUID POP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"}};
static SoundClip st_it19[]={{161,"SHORT CLACK"},{71,"EXPLOSION"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{180,"SNAP"}};
static SoundClip st_it20[]={{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it21[]={{146,"LASER SHOT HIGH"},{147,"LASER SHOT LOW"},{148,"METAL CLICK"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{180,"SNAP"}};
static SoundClip st_it22[]={{149,"SPARKLING CHIRP"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it23[]={{150,"HIGH SQUEAK"},{151,"QUICK SQUEAK"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it24[]={{152,"SWITCH CLICK"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it25[]={{153,"LONG SPRAY"},{154,"DOUBLE SPRAY"},{155,"SHORT SPRAY"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it26[]={{181,"BUBBLE RISE"},{202,"RISING WARP"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"}};
static SoundClip st_it27[]={{181,"BUBBLE RISE"},{203,"FALLING WARP"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"}};
static SoundClip st_it28[]={{85,"HAMMER THEME"},{86,"RETRO HAMMER BEEPS"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it29[]={{187,"UPWARD WHISTLE"},{188,"DOWNWARD WHISTLE"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{168,"HIGH BELL HIT"}};
static SoundClip st_it30[]={{103,"RAPID SWOOSH"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{176,"SOFT TICK"}};
static SoundClip st_it31[]={{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
static SoundClip st_it32[]={{63,"METALLIC STRIKE"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{36,"HEAVY SMACK"}};
static SoundClip st_it33[]={{89,"ENERGY RUSH"},{90,"FADING ENERGY"},{140,"HIGH DOUBLE BLIP"},{141,"LOW DOUBLE BLIP"},{180,"SNAP"}};
static SoundClip st_it34[]={{184,"ECHOING CRY"},{140,"HIGH DOUBLE BLIP"},{182,"RUBBER SQUEAK"},{141,"LOW DOUBLE BLIP"},{143,"SOFT IMPACT"},{176,"SOFT TICK"}};
#define ST_BANK(group,name,path,clips) {group,name,path,sizeof(clips)/sizeof((clips)[0]),clips}
static const struct {int group;const char* title,*file;int id;SoundClip* clips;} library[]={
    {0,"COLLECT A STAR","",1},
    {0,"TITLE THEME","",2},
    {0,"BOB-OMB BATTLEFIELD","",3},
    {0,"INSIDE THE CASTLE","",4},
    {0,"DIRE DIRE DOCKS","",5},
    {0,"LETHAL LAVA LAND","",6},
    {0,"BOWSER BATTLE","",7},
    {0,"COOL COOL MOUNTAIN","",8},
    {0,"SLIDER","",9},
    {0,"BIG BOOS HAUNT","",10},
    {0,"PIRANHA PLANT","",11},
    {0,"HAZY MAZE CAVE","",12},
    {0,"STAR SELECT","",13},
    {0,"POWER UP","",14},
    {0,"METAL CAP","",15},
    {0,"BOWSER MESSAGE","",16},
    {0,"ROAD TO BOWSER","",17},
    {0,"HIGH SCORE","",18},
    {0,"MERRY GO ROUND","",19},
    {0,"RACE","",20},
    {0,"STAR APPEARS","",21},
    {0,"BOSS BATTLE","",22},
    {0,"COLLECT A KEY","",23},
    {0,"ENDLESS STAIRS","",24},
    {0,"FINAL BOWSER","",25},
    {0,"STAFF ROLL","",26},
    {0,"PUZZLE SOLVED","",27},
    {0,"TOAD","",28},
    {0,"PEACH","",29},
    {0,"INTRO","",30},
    {0,"VICTORY","",31},
    {0,"ENDING","",32},
    {0,"FILE SELECT","",33},
    {0,"LAKITU","",34},
    {1,"1AM","1am",0},
    {1,"ALL STAR REST AREA","1p_qk",0},
    {1,"2PM","2pm",0},
    {1,"5PM","5pm",0},
    {1,"7AM","7am",0},
    {1,"ANIMAL CROSSING TITLE","ac_title",0},
    {1,"FIRE EMBLEM","akaneia",0},
    {1,"AREA 6","area6",0},
    {1,"BALLOON FIGHT","baloon",0},
    {1,"BIG BLUE","bigblue",0},
    {1,"CASTLE","castle",0},
    {1,"CASTLE THEME","castleisland",0},
    {1,"CONTINUE","continue",0},
    {1,"CORNERIA","corneria",0},
    {1,"KING DEDEDE","dedede",0},
    {1,"DELFINO","delfino",0},
    {1,"DR MARIO","docmari",0},
    {1,"DOLPHIN PARK TITLE","doltitle",0},
    {1,"ENDING","ending",0},
    {1,"FAMIDEMO","famidemo",0},
    {1,"FICHINA","Fichina",0},
    {1,"FLAT ZONE","flatzone",0},
    {1,"FLIPPANT FOE","flippant",0},
    {1,"FOURSIDE","fourside",0},
    {1,"GAME OVER","gameover",0},
    {1,"KONGO JUNGLE","garden",0},
    {1,"GAMECUBE REALM","gcnrealm",0},
    {1,"GREEN HILL ZONE","ghz",0},
    {1,"GREEN HILL ZONE 2","ghz2",0},
    {1,"GOLDEN LAND","goldenland",0},
    {1,"GREAT BAY","greatbay",0},
    {1,"GREEN GREENS","greens",0},
    {1,"HOW TO PLAY","howto",0},
    {1,"HOW TO PLAY 2","howto_s",0},
    {1,"MULTI MAN MELEE","hyaku",0},
    {1,"MULTI MAN MELEE 2","hyaku2",0},
    {1,"ICICLE MOUNTAIN","icemt",0},
    {1,"MUSHROOM KINGDOM","inis1_01",0},
    {1,"MUSHROOM KINGDOM HURRY","inis1_02",0},
    {1,"MUSHROOM KINGDOM ALT","inis2_01",0},
    {1,"KINGDOM ALT HURRY","inis2_02",0},
    {1,"INTRO ES","intro_es",0},
    {1,"INTRO NM","intro_nm",0},
    {1,"ITEM TROPHY 1","item_h",0},
    {1,"ITEM TROPHY 2","item_s",0},
    {1,"FOUNTAIN OF DREAMS","izumi",0},
    {1,"KK EURO","kk_euro",0},
    {1,"KK GO","kk_go",0},
    {1,"KK NEW","kk_new",0},
    {1,"KK PERU","kk_peru",0},
    {1,"KK ROCK","kk_rock",0},
    {1,"KK URBAN","kk_urban",0},
    {1,"KK WEST","kk_west",0},
    {1,"JUNGLE JAPES","kongo",0},
    {1,"COFFEE BREAK","kouhi",0},
    {1,"KRAID","kraid",0},
    {1,"MANSION","mansion",0},
    {1,"METAL CAVERN","mcavern",0},
    {1,"MENU 1","menu01",0},
    {1,"MENU 2","menu02",0},
    {1,"MENU 3","menu3",0},
    {1,"MACH RIDER","mrider",0},
    {1,"MOUNT DEDEDE","mtdedede",0},
    {1,"MUTE CITY","mutecity",0},
    {1,"OLD CASTLE","old_castle",0},
    {1,"OLD DK","old_dk",0},
    {1,"OLD HYRULE","old_hyrule",0},
    {1,"OLD KB","old_kb",0},
    {1,"OLD MUSH","old_mush",0},
    {1,"OLD SAFFRON","old_saffron",0},
    {1,"OLD SECTORZ","old_sectorz",0},
    {1,"OLD YS","old_ys",0},
    {1,"OLD ZEBES","old_zebes",0},
    {1,"ONETT","onetto",0},
    {1,"ONETT 2","onetto2",0},
    {1,"OPENING","opening",0},
    {1,"GYM THEME","pgym",0},
    {1,"POKESTA","pokesta",0},
    {1,"POKEMON STADIUM","pstadium",0},
    {1,"POKE FLOATS","pura",0},
    {1,"RAINBOW CRUISE","rcruise",0},
    {1,"RICCO","ricco",0},
    {1,"S INFO1","s_info1",0},
    {1,"S INFO2","s_info2",0},
    {1,"S INFO3","s_info3",0},
    {1,"S NEW1","s_new1",0},
    {1,"S NEW2","s_new2",0},
    {1,"S NEWCOM","s_newcom",0},
    {1,"STAGE SELECT","s_select",0},
    {1,"SARIA","saria",0},
    {1,"SHRINE","shrine",0},
    {1,"BRINSTAR ESCAPE SHAFT","siren",0},
    {1,"SUPER MARIO BROS 3","smari3",0},
    {1,"OPEN YOUR HEART","sonic",0},
    {1,"IT DOESN'T MATTER","sonic2",0},
    {1,"FINAL DESTINATION","sp_end",0},
    {1,"GIGA BOWSER","sp_giga",0},
    {1,"METAL BATTLE","sp_metal",0},
    {1,"FIGHTING WIRE FRAMES","sp_zako",0},
    {1,"STAR WOLF","starwolf",0},
    {1,"15 MINUTE MELEE","swm_15min",0},
    {1,"BELIEVE IN MYSELF","tails",0},
    {1,"TARGET TEST","target",0},
    {1,"VENOM","venom",0},
    {1,"VIOLET","violet",0},
    {1,"GIANT BOWSER DEFEAT","vl_battle",0},
    {1,"ENTER LUIGI","vl_castle",0},
    {1,"ARWINGS ASSIST","vl_corneria",0},
    {1,"BRINSTAR EXPLODES","vl_cosmos",0},
    {1,"GIANT BOWSER DEFEAT ALT","vl_figure1",0},
    {1,"GIGA BOWSER DEFEAT","vl_figure2",0},
    {1,"GRAND PRIX INTRO","vl_fzero",0},
    {1,"ENTER GIGA BOWSER","vl_last_v2",0},
    {1,"VS HYOU1","vs_hyou1",0},
    {1,"VS HYOU2","vs_hyou2",0},
    {1,"YOSHI ISLAND","yorster",0},
    {1,"YOSHI STORY","ystory",0},
    {1,"ZEBES","zebes",0},
    {2,"CLASSIC CLEAR 1","ff_1p01",0},
    {2,"CLASSIC CLEAR 2","ff_1p02",0},
    {2,"BAD","ff_bad",0},
    {2,"DONKEY KONG","ff_dk",0},
    {2,"FIRE EMBLEM","ff_emb",0},
    {2,"GAME AND WATCH","ff_flat",0},
    {2,"FOX","ff_fox",0},
    {2,"F ZERO","ff_fzero",0},
    {2,"GOOD","ff_good",0},
    {2,"ICE CLIMBERS","ff_ice",0},
    {2,"KIRBY","ff_kirby",0},
    {2,"LINK","ff_link",0},
    {2,"MARIO","ff_mario",0},
    {2,"NESS","ff_nes",0},
    {2,"POKEMON","ff_poke",0},
    {2,"SAMUS","ff_samus",0},
    {2,"SONIC","ff_sonic",0},
    {2,"STAGE CLEAR 1","ff_step1",0},
    {2,"STAGE CLEAR 2","ff_step2",0},
    {2,"STAGE CLEAR 3","ff_step3",0},
    {2,"YOSHI","ff_yoshi",0},
    ST_BANK(3,"CAPTAIN FALCON","us/captain",st_captain),
    ST_BANK(3,"YOUNG LINK","us/clink",st_clink),
    ST_BANK(3,"KING DEDEDE","us/dedede",st_dedede),
    ST_BANK(3,"DIDDY KONG","us/diddy",st_diddy),
    ST_BANK(3,"DONKEY KONG","us/dk",st_dk),
    ST_BANK(3,"DR MARIO","us/drmario",st_drmario),
    ST_BANK(3,"FALCO","us/falco",st_falco),
    ST_BANK(3,"FOX","us/fox",st_fox),
    ST_BANK(3,"GANONDORF","us/ganon",st_ganon),
    ST_BANK(3,"MR GAME AND WATCH","us/gw",st_gw),
    ST_BANK(3,"ICE CLIMBERS","us/ice",st_ice),
    ST_BANK(3,"KIRBY","us/kirby",st_kirby),
    ST_BANK(3,"BOWSER","us/koopa",st_koopa),
    ST_BANK(3,"LINK","us/link",st_link),
    ST_BANK(3,"CHARIZARD","us/lizardon",st_lizardon),
    ST_BANK(3,"LUCAS","us/lucas",st_lucas),
    ST_BANK(3,"LUIGI","us/luigi",st_luigi),
    ST_BANK(3,"MARIO","us/mario",st_mario),
    ST_BANK(3,"MARTH","us/mars",st_mars),
    ST_BANK(3,"MEWTWO","us/mewtwo",st_mewtwo),
    ST_BANK(3,"THE HANDS","us/mhands",st_mhands),
    ST_BANK(3,"NESS","us/ness",st_ness),
    ST_BANK(3,"PEACH","us/peach",st_peach),
    ST_BANK(3,"PICHU","us/pichu",st_pichu),
    ST_BANK(3,"PIKACHU","us/pikachu",st_pikachu),
    ST_BANK(3,"JIGGLYPUFF","us/purin",st_purin),
    ST_BANK(3,"SAMUS","us/samus",st_samus),
    ST_BANK(3,"SONIC","us/sonic",st_sonic),
    ST_BANK(3,"TAILS","us/tails",st_tails),
    ST_BANK(3,"WOLF","us/wolf",st_wolf),
    ST_BANK(3,"YOSHI","us/yoshi",st_yoshi),
    ST_BANK(3,"ZELDA AND SHEIK","us/zs",st_zs),
    ST_BANK(4,"SUPER MELEE 64",NULL,st_title_call),
    ST_BANK(4,"FIGHTER NAMES","us/nr_name",st_names),
    ST_BANK(4,"PLAYERS AND TEAMS","us/nr_name",st_players),
    ST_BANK(4,"COUNTDOWN","us/nr_name",st_countdown),
    ST_BANK(4,"MATCH CALLS","us/nr_name",st_match),
    ST_BANK(4,"VERSUS AND RESULTS","us/nr_vs",st_nr_vs),
    ST_BANK(4,"CLASSIC MODE","us/nr_1p",st_nr_1p),
    ST_BANK(4,"MODE SELECT","us/nr_select",st_nr_select),
    ST_BANK(4,"MELEE TITLES","us/nr_title",st_nr_title),
    ST_BANK(5,"CAPSULE","us/main",st_it0),
    ST_BANK(5,"CRATE","us/main",st_it1),
    ST_BANK(5,"BARREL","us/main",st_it2),
    ST_BANK(5,"EGG","us/main",st_it3),
    ST_BANK(5,"PARTY BALL","us/main",st_it4),
    ST_BANK(5,"BARREL CANNON","us/main",st_it5),
    ST_BANK(5,"BOB-OMB","us/main",st_it6),
    ST_BANK(5,"MR. SATURN","us/main",st_it7),
    ST_BANK(5,"HEART CONTAINER","us/main",st_it8),
    ST_BANK(5,"MAXIM TOMATO","us/main",st_it9),
    ST_BANK(5,"STARMAN","us/main",st_it10),
    ST_BANK(5,"HOME-RUN BAT","us/main",st_it11),
    ST_BANK(5,"BEAM SWORD","us/main",st_it12),
    ST_BANK(5,"PARASOL","us/main",st_it13),
    ST_BANK(5,"GREEN SHELL","us/main",st_it14),
    ST_BANK(5,"RED SHELL","us/main",st_it15),
    ST_BANK(5,"RAY GUN","us/main",st_it16),
    ST_BANK(5,"FREEZIE","us/main",st_it17),
    ST_BANK(5,"FOOD","us/main",st_it18),
    ST_BANK(5,"PROXIMITY MINE","us/main",st_it19),
    ST_BANK(5,"FLIPPER","us/main",st_it20),
    ST_BANK(5,"SUPER SCOPE","us/main",st_it21),
    ST_BANK(5,"STAR ROD","us/main",st_it22),
    ST_BANK(5,"LIP'S STICK","us/main",st_it23),
    ST_BANK(5,"FAN","us/main",st_it24),
    ST_BANK(5,"FIRE FLOWER","us/main",st_it25),
    ST_BANK(5,"SUPER MUSHROOM","us/main",st_it26),
    ST_BANK(5,"POISON MUSHROOM","us/main",st_it27),
    ST_BANK(5,"HAMMER","us/main",st_it28),
    ST_BANK(5,"WARP STAR","us/main",st_it29),
    ST_BANK(5,"SCREW ATTACK","us/main",st_it30),
    ST_BANK(5,"BUNNY HOOD","us/main",st_it31),
    ST_BANK(5,"METAL BOX","us/main",st_it32),
    ST_BANK(5,"CLOAKING DEVICE","us/main",st_it33),
    ST_BANK(5,"POKE BALL","us/main",st_it34),
    ST_BANK(5,"POKEMON CALLS","us/pokemon",st_pokemon),
    ST_BANK(5,"ITEMS AND COMMON","us/main",st_main),
    {6,"COLLECT COIN","",100},
    {6,"COLLECT UNDERWATER COIN","",101},
    {6,"COLLECT RED COIN","",102},
    {6,"COLLECT 1 UP","",103},
    {6,"1 UP APPEARS","",104},
    {6,"SHORT STAR CHIME","",105},
    {6,"STAR APPEARS","",106},
    {6,"ACTIVATE CAP SWITCH","",107},
    {6,"KEY SWISH","",108},
    {6,"RIDING KOOPA SHELL","",109},
};
#undef ST_BANK
enum { MUSIC_COUNT=173, LIB_COUNT=sizeof library/sizeof library[0] };

static const char* sound_categories[]={"SM64 MUSIC","MELEE MUSIC","VICTORY","FIGHTERS","ANNOUNCER","MELEE ITEMS","SM64 ITEMS"};
static unsigned char setlist[38][MUSIC_COUNT],chance[38];
static Uint32 preview_expiry;
static int sound_tab,sound_row,sound_page,sound_stage,now_playing=-1,playing_clip;
/* Bank choices are scoped to one visit. The mixer keeps its own playing_clip. */
static int sound_choices[LIB_COUNT],sound_last_row[7],sound_library_tab;
static int sound_clip_index(void){return sound_choices[sound_row];}
static void sound_category(int tab){
    sound_tab=tab;
    sound_row=sound_last_row[tab];
    if(library[sound_row].group!=tab){
        sound_row=0;
        while(sound_row<LIB_COUNT-1&&library[sound_row].group!=tab)sound_row++;
    }
}
static void sound_reset_clips(void){
    memset(sound_choices,0,sizeof sound_choices);
}
// Keep the outgoing artwork on the GPU. The second surface holds the
// actual composite seen on screen if navigation interrupts a dissolve.
static struct {
    GLuint tex[2];
    int width,height,key,front,valid;
    Uint32 since,last;
} sleeve;
static GLuint st_records[3];
typedef struct {Uint32 last;float angle,speed;int initialized;} StMotor;
static StMotor st_motor;

// Integrate the ramp, including any part of a frame spent at full speed.
// Each record retains its angle while stationary.
static float st_spin(StMotor* motor,Uint32 now,int powered){
    float dt=motor->initialized?fminf(.1f,(now-motor->last)*.001f):0;
    motor->initialized=1;motor->last=now;
    float start=motor->speed,rate=powered?1.f/.19f:-1.f/.32f;
    float end=fminf(1,fmaxf(0,start+rate*dt));
    float ramp=(end-start)/rate;
    motor->angle=fmodf(motor->angle+128.f*(.5f*(start+end)*ramp+end*(dt-ramp)),360.f);
    motor->speed=end;
    return motor->angle;
}
static StMotor st_rows[MUSIC_COUNT];
static int st_owner=-1;
static void st_update_rows(int playing,Uint32 now){
    // Only an explicit Melee track owns a list record. A replacement
    // freezes the old one immediately. Stop lets that one record coast.
    if(playing!=-1&&playing!=st_owner){
        if(st_owner>=0)st_rows[st_owner].speed=0;
        st_owner=playing>=0&&playing<MUSIC_COUNT&&library[playing].group==1?playing:-1;
        if(st_owner>=0)st_rows[st_owner].last=now;
    }
    if(st_owner>=0){
        st_spin(&st_rows[st_owner],now,playing==st_owner);
        if(playing<0&&!st_rows[st_owner].speed)st_owner=-1;
    }
}
static void sound_reset_session(void){
    memset(st_rows,0,sizeof st_rows);st_owner=-1;
    st_motor=(StMotor){0};
    glDeleteTextures(3,st_records);memset(st_records,0,sizeof st_records);
    glDeleteTextures(2,sleeve.tex);
    memset(&sleeve,0,sizeof sleeve);
    sound_reset_clips();
    memset(sound_last_row,0,sizeof sound_last_row);
    sound_tab=sound_row=sound_page=sound_stage=sound_library_tab=0;
    sound_room=0;
}
static void sound_config(int save){
    static int loaded;
    if(!save&&loaded)return;
    loaded=1;
    char* dir=SDL_GetPrefPath("Super Melee 64","Sound");if(!dir)return;
    char path[2048];snprintf(path,sizeof path,"%ssets-v1.bin",dir);SDL_free(dir);
    if(!save)memset(chance,100,sizeof chance);
    if(getenv("SMB_SMOKE"))return;
    FILE* file=fopen(path,save?"wb":"rb");if(!file)return;
    if(save){fwrite(chance,1,sizeof chance,file);fwrite(setlist,1,sizeof setlist,file);}
    else if(fread(chance,1,sizeof chance,file)!=sizeof chance||fread(setlist,1,sizeof setlist,file)!=sizeof setlist){
        memset(chance,100,sizeof chance);memset(setlist,0,sizeof setlist);
    }
    fclose(file);
}
const char* sound_pick(int stage,int* seq){
    sound_config(0);if(stage<0||stage>=38||SDL_GetPerformanceCounter()%100>=chance[stage])return NULL;
    int n=0,pick=-1;
    for(int i=0;i<MUSIC_COUNT;i++)if(setlist[stage][i])n++;
    if(!n)return NULL;
    int rank=(SDL_GetPerformanceCounter()/101)%n;
    for(int i=0;i<MUSIC_COUNT;i++)if(setlist[stage][i]&&rank--==0){pick=i;break;}
    if(pick<0)return NULL;
    if(!library[pick].group){*seq=library[pick].id;return NULL;}
    return library[pick].file;
}
static void sound_stop(SmbSelectAudio* audio,int open){
    smb_preview64(0);
    if(audio->device)SDL_LockAudioDevice(audio->device);
    smb_meter_reset();
    free(preview_pcm);preview_pcm=NULL;preview_at=preview_count=0;preview_loop=~0u;now_playing=-1;preview_override=open;
    if(audio->device)SDL_UnlockAudioDevice(audio->device);
}
/* The Sound Test and waveform always resolve the same source sample.
 * The title call is embedded mono. The preview mixer owns stereo buffers. */
static int sound_decode(int row,int clip,short** data,unsigned* frames){
    if(row<0||row>=LIB_COUNT||!library[row].clips||clip<0||clip>=library[row].id)return 0;
    SoundClip* c=&library[row].clips[clip];
    if(library[row].file)return smb_bank(library[row].file,c->sample,data,frames);
    short* stereo=malloc(2*sizeof smb_title_pcm);
    if(!stereo)return 0;
    *frames=sizeof smb_title_pcm/sizeof smb_title_pcm[0];
    for(unsigned i=0;i<*frames;i++)stereo[2*i]=stereo[2*i+1]=smb_title_pcm[i];
    *data=stereo;
    return 1;
}
static void sound_play(SmbSelectAudio* audio){
    sound_stop(audio,1);
    const __typeof__(library[0])* t=library+sound_row;
    short* pcm=NULL;unsigned frames=0,loop=~0u;now_playing=sound_row;playing_clip=sound_clip_index();
    if(!t->group||t->group==6){preview_expiry=SDL_GetTicks()+5000;if(!smb_preview64(t->id))now_playing=-2;return;}
    if(t->group<3)pcm=smb_track_loop(t->file,&frames,&loop);
    else sound_decode(sound_row,playing_clip,&pcm,&frames);
    if(!pcm||!audio->device){free(pcm);now_playing=-2;return;}
    SDL_LockAudioDevice(audio->device);preview_pcm=pcm;preview_count=2*frames;preview_loop=loop<frames?2*loop:~0u;SDL_AtomicSet(&preview_finished,0);SDL_UnlockAudioDevice(audio->device);
}
static GLuint sound_art;
extern int r_name_clip(unsigned);
static int sound_fighter_rows[60];
static void sound_index_fighters(const SmbSelectCell* cells){
    for(int i=0;i<60;i++)sound_fighter_rows[i]=-1;
    for(int i=0;i<33;i++){
        int id=r_name_clip(cells[i].character);
        if(id>=0&&id<60)sound_fighter_rows[id]=i;
    }
    sound_fighter_rows[14]=sound_fighter_rows[13]; /* Purin */
    sound_fighter_rows[17]=sound_fighter_rows[16]; /* Koopa */
    sound_fighter_rows[8]=sound_fighter_rows[9]=sound_fighter_rows[16];
}
enum { ST_GIGA, ST_WIRES, ST_MASTER, ST_CRAZY, ST_BOTH };
static int sound_model(int index,int clip){
    SoundClip* bank=library[index].clips;
    if(bank==st_names){
        switch(bank[clip].sample){
            case 8:case 9:return ST_GIGA;
            case 3:return ST_WIRES;
            case 25:return ST_MASTER;
        }
    }
    if(bank==st_mhands)return clip==1?ST_MASTER:clip==2?ST_CRAZY:ST_BOTH;
    if(!strcmp(library[index].title,"GIGA BOWSER"))return ST_GIGA;
    if(!strcmp(library[index].title,"FIGHTING WIRE FRAMES"))return ST_WIRES;
    return -1;
}
static int sound_mouse_top=-1;
enum { ST_NONE, ST_LEFT, ST_RIGHT, ST_ADD, ST_CHANCE, ST_RESET, ST_STOP, ST_PLAY,
       ST_UP_PAGE, ST_DOWN_PAGE, ST_MODE=10, ST_CATEGORY=20, ST_FOOT=30, ST_ROW=40 };
static struct {float x,y;int visible,hot,blocked;} sound_pointer;
static void sound_hide_pointer(void){
    sound_pointer.visible=0;
    sound_pointer.hot=ST_NONE;
    sound_pointer.blocked=1;
    sound_mouse_top=-1;
}
static int sound_top(void){
    if(sound_mouse_top>=0)return sound_mouse_top;
    int lo=sound_row,hi=sound_row;
    while(lo&&library[lo-1].group==sound_tab)lo--;
    while(hi+1<LIB_COUNT&&library[hi+1].group==sound_tab)hi++;
    return fmaxf(lo,fminf(hi-8,sound_row-4));
}
static void sound_input(SmbSelectAudio* audio,int k,int b){

    int d=(k==SDL_SCANCODE_DOWN||b==SDL_CONTROLLER_BUTTON_DPAD_DOWN)-(k==SDL_SCANCODE_UP||b==SDL_CONTROLLER_BUTTON_DPAD_UP);
    int x=(k==SDL_SCANCODE_RIGHT||b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)-(k==SDL_SCANCODE_LEFT||b==SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    int tab=(k==SDL_SCANCODE_E||b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)-(k==SDL_SCANCODE_Q||b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER);
    if(k==SDL_SCANCODE_ESCAPE||b==SDL_CONTROLLER_BUTTON_B){sound_room=0;sound_hide_pointer();smb_select_audio_play(audio,4);return;}
    if(k==SDL_SCANCODE_SPACE||b==SDL_CONTROLLER_BUTTON_START){sound_stop(audio,1);smb_select_audio_play(audio,4);return;}
    if(d||tab||x)smb_select_audio_play(audio,1);
    if(k==SDL_SCANCODE_TAB||b==SDL_CONTROLLER_BUTTON_Y||k==SDL_SCANCODE_X||k==SDL_SCANCODE_C||b==SDL_CONTROLLER_BUTTON_BACK||b==SDL_CONTROLLER_BUTTON_X)smb_select_audio_play(audio,3);
    if(!sound_page&&(k==SDL_SCANCODE_C||b==SDL_CONTROLLER_BUTTON_BACK)){
        sound_reset_clips();
        return;
    }
    if(k==SDL_SCANCODE_TAB||b==SDL_CONTROLLER_BUTTON_Y){
        sound_last_row[sound_tab]=sound_row;
        if(!sound_page)sound_library_tab=sound_tab;
        sound_page=(sound_page+1)%3;sound_stage=sound_page==2?22:0;
        sound_category(!sound_page?sound_library_tab:sound_tab>2?0:sound_tab);
        sound_mouse_top=-1;
    }
    if(tab){
        int n=sound_page?3:7;
        sound_last_row[sound_tab]=sound_row;
        sound_category((sound_tab+n+tab)%n);
        sound_mouse_top=-1;
    }
    if(d){
        do{sound_row=(sound_row+d+LIB_COUNT)%LIB_COUNT;}while(library[sound_row].group!=sound_tab);
        sound_mouse_top=-1;
    }
    if(sound_page){
        int base=sound_page==1?0:22,n=base?16:22;
        sound_stage=base+(sound_stage-base+x+n)%n;
        if(k==SDL_SCANCODE_X||b==SDL_CONTROLLER_BUTTON_X){
            int any=0;for(int j=0;j<MUSIC_COUNT;j++)any|=setlist[sound_stage][j];
            if(!any)chance[sound_stage]=100;
            setlist[sound_stage][sound_row]^=1;sound_config(1);
        }
        if(k==SDL_SCANCODE_C||b==SDL_CONTROLLER_BUTTON_BACK){
            int any=0;for(int j=0;j<MUSIC_COUNT;j++)any|=setlist[sound_stage][j];
            if(!any)return;
            chance[sound_stage]=(chance[sound_stage]+10)%110;sound_config(1);
        }
    }else if(sound_tab>=3&&sound_tab<=5){
        int count=library[sound_row].id;sound_choices[sound_row]=(sound_clip_index()+x+count)%count;
    }else if(x){
        // Track and individual effect lists step once, just like clip banks.
        do{sound_row=(sound_row+x+LIB_COUNT)%LIB_COUNT;}while(library[sound_row].group!=sound_tab);
        sound_mouse_top=-1;
    }
    if(k==SDL_SCANCODE_RETURN||b==SDL_CONTROLLER_BUTTON_A)sound_play(audio);
}

typedef struct {SDL_Event down;Uint32 due;int context,again;} MenuHold;
/* Whitelist scalable controls. Never replay a selection across panels. */
static int menu_event(MenuHold* hold,SDL_Event* e,int context,int accept,const unsigned char* bindings){
    hold->again=0;
    if(context!=hold->context||smb_css_away)hold->due=0;
    if(!SDL_PollEvent(e)){
        if(!hold->due||!SDL_TICKS_PASSED(SDL_GetTicks(),hold->due))return 0;
        if((hold->down.type==SDL_CONTROLLERBUTTONDOWN&&hold->down.cbutton.button==SDL_CONTROLLER_BUTTON_A&&!accept)||
           (hold->down.type==SDL_KEYDOWN&&hold->down.key.keysym.scancode==SDL_SCANCODE_RETURN&&!accept)){
            hold->due=0;return 0;
        }
        *e=hold->down;hold->again=1;hold->due=SDL_GetTicks()+85;return 1;
    }
    if(e->type==SDL_WINDOWEVENT||e->type==SDL_CONTROLLERDEVICEREMOVED||e->type==SDL_MOUSEBUTTONDOWN)hold->due=0;
    if(!context)return 1;
    if(e->type==SDL_KEYUP&&hold->down.type==SDL_KEYDOWN&&e->key.keysym.scancode==hold->down.key.keysym.scancode)hold->due=0;
    if(e->type==SDL_CONTROLLERBUTTONUP&&hold->down.type==SDL_CONTROLLERBUTTONDOWN&&e->cbutton.which==hold->down.cbutton.which&&e->cbutton.button==hold->down.cbutton.button)hold->due=0;
    if(e->type==SDL_CONTROLLERAXISMOTION){
        int axis=e->caxis.axis;
        int same=hold->due&&hold->down.type==e->type&&hold->down.caxis.which==e->caxis.which&&hold->down.caxis.axis==axis;
        if(same&&(abs(e->caxis.value)<4000||((e->caxis.value<0)!=(hold->down.caxis.value<0))))hold->due=0;
        if(!same&&((axis==SDL_CONTROLLER_AXIS_TRIGGERLEFT&&(context==2||context==3||context==4||context==5)&&e->caxis.value>=4096)||
            (axis==SDL_CONTROLLER_AXIS_TRIGGERRIGHT&&context==2&&e->caxis.value>=4096)||
            (axis==SDL_CONTROLLER_AXIS_RIGHTY&&context>=3&&context<=5&&abs(e->caxis.value)>23500))){
            hold->down=*e;hold->context=context;hold->due=SDL_GetTicks()+1000;
        }
        return 1;
    }
    if(e->type!=SDL_KEYDOWN&&e->type!=SDL_CONTROLLERBUTTONDOWN)return 1;
    if(e->type==SDL_KEYDOWN&&e->key.repeat){e->type=SDL_FIRSTEVENT;return 1;}
    int k=e->type==SDL_KEYDOWN?e->key.keysym.scancode:0,b=e->type==SDL_CONTROLLERBUTTONDOWN?e->cbutton.button:-1;
    int arrow=(k>=SDL_SCANCODE_RIGHT&&k<=SDL_SCANCODE_UP)||(b>=SDL_CONTROLLER_BUTTON_DPAD_UP&&b<=SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    int shoulder=b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER||b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER;
    int start=accept&&(k==SDL_SCANCODE_RETURN||b==SDL_CONTROLLER_BUTTON_A);
    int ok=arrow||start;
    if(context==1)ok|=shoulder||k==SDL_SCANCODE_Q||k==SDL_SCANCODE_E||k==SDL_SCANCODE_C||b==SDL_CONTROLLER_BUTTON_BACK;
    if(context==2)ok=(arrow&&b>=0)||shoulder||k==SDL_SCANCODE_N||k==SDL_SCANCODE_L||k==SDL_SCANCODE_M||k==SDL_SCANCODE_P||k==SDL_SCANCODE_LEFTBRACKET||k==SDL_SCANCODE_RIGHTBRACKET;
    if(context>=3&&context<=5){
        ok=(context!=3&&arrow)||start||k==SDL_SCANCODE_T||k==SDL_SCANCODE_G||k==SDL_SCANCODE_M||k==SDL_SCANCODE_TAB||
            b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER||(context==4&&b==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)||
            (context==5&&b==SDL_CONTROLLER_BUTTON_X)||(context!=3&&(k==SDL_SCANCODE_H||k==SDL_SCANCODE_J))||
            (bindings&&k>0&&k<SDL_NUM_SCANCODES&&bindings[k]==1);
        if(bindings&&k>0&&k<SDL_NUM_SCANCODES&&bindings[k]==2)ok=0;
    }
    hold->due=ok?SDL_GetTicks()+1000:0;hold->down=*e;hold->context=context;
    return 1;
}
static int sound_hit(float x,float y){
    if(x< -454||x>=454)return ST_NONE;
    if(y>=-319&&y< -271&&x>=-135)return ST_MODE+(int)((x+135)/197);
    if(y>=-253&&y< -210)return ST_CATEGORY+(int)((x+454)*(sound_page?3:7)/908);
    if(y>=-168&&y<183&&x<31){
        int idx=sound_top()+(int)((y+168)/39);
        if(idx<LIB_COUNT&&library[idx].group==sound_tab)return ST_ROW+idx;
    }
    if(y>=-207&&y< -169&&x>=-72&&x<35){
        int top=sound_top();
        if(x< -18)return top&&library[top-1].group==sound_tab?ST_UP_PAGE:ST_NONE;
        return top+9<LIB_COUNT&&library[top+9].group==sound_tab?ST_DOWN_PAGE:ST_NONE;
    }
    if(y>=-168&&y<183&&x>=56){
        if(sound_page&&y>=130)return x<255?ST_ADD:ST_CHANCE;
        if(!sound_page&&sound_tab>=3&&sound_tab<=5&&y>=125&&x>=251)return ST_RESET;
        if(y<34)return ST_PLAY;
        if(y>=78)return ST_NONE;
        return x<105?ST_LEFT:x>=405?ST_RIGHT:ST_PLAY;
    }
    if(y>=199&&y<261)return x>322?ST_STOP:ST_PLAY;
    if(y>=278&&y<323)return ST_FOOT+(int)((x+454)*6/908);
    return ST_NONE;
}
static void sound_point(SmbSelectAudio* a,float x,float y,int click){
    sound_pointer.x=x;sound_pointer.y=y;sound_pointer.visible=1;
    int hot=sound_hit(x,y);
    if(hot&&sound_pointer.hot!=hot)smb_select_audio_play(a,1);
    sound_pointer.hot=hot;
    if(hot>=ST_ROW){
        sound_mouse_top=sound_top();
        sound_row=hot-ST_ROW;
        if(click)sound_play(a);
        return;
    }
    if(!click||!hot)return;
    int k=0;
    if(hot>=ST_FOOT){
        static const int map[]={SDL_SCANCODE_Q,SDL_SCANCODE_E,SDL_SCANCODE_TAB,SDL_SCANCODE_RETURN,SDL_SCANCODE_SPACE,SDL_SCANCODE_ESCAPE};
        k=map[hot-ST_FOOT];
    }else if(hot>=ST_CATEGORY){
        sound_last_row[sound_tab]=sound_row;
        sound_category(hot-ST_CATEGORY);
        sound_mouse_top=-1;
        smb_select_audio_play(a,3);
    }else if(hot>=ST_MODE){
        while(sound_page!=hot-ST_MODE)sound_input(a,SDL_SCANCODE_TAB,-1);
    }else if(hot==ST_UP_PAGE||hot==ST_DOWN_PAGE){
        int top=sound_top(),step=hot==ST_UP_PAGE?-1:1;
        for(int i=0;i<9;i++){
            int next=step<0?top-1:top+9;
            if(next<0||next>=LIB_COUNT||library[next].group!=sound_tab)break;
            top+=step;
        }
        sound_mouse_top=sound_row=top;
        smb_select_audio_play(a,1);
    }else if(hot==ST_PLAY)k=SDL_SCANCODE_RETURN;
    else if(hot==ST_STOP)k=SDL_SCANCODE_SPACE;
    else if(hot==ST_ADD)k=SDL_SCANCODE_X;
    else if(hot==ST_RESET||hot==ST_CHANCE)k=SDL_SCANCODE_C;
    else k=hot==ST_LEFT?SDL_SCANCODE_LEFT:SDL_SCANCODE_RIGHT;
    if(k)sound_input(a,k,-1);
    if(sound_room)sound_pointer.hot=sound_hit(x,y);
}
// Wheel and right stick move the list, keeping the hovered row under
// the glove. At either end, stop instead of wrapping on sustained input.
static void sound_scroll(SmbSelectAudio* a,int steps){
    int lo=sound_row,hi=sound_row,top=sound_top();
    while(lo&&library[lo-1].group==sound_tab)lo--;
    while(hi+1<LIB_COUNT&&library[hi+1].group==sound_tab)hi++;
    int end=hi-8>lo?hi-8:lo;
    int next=top+steps;
    next=next<lo?lo:next>end?end:next;
    int row=sound_row+steps;
    if(sound_pointer.visible&&sound_pointer.hot>=ST_ROW)row=sound_row+next-top;
    row=row<lo?lo:row>hi?hi:row;
    if(row!=sound_row||next!=top)smb_select_audio_play(a,1);
    sound_mouse_top=next;
    sound_row=row;
    if(sound_pointer.visible)sound_pointer.hot=sound_hit(sound_pointer.x,sound_pointer.y);
}
static void sound_scroll_axis(SmbSelectAudio* a,float axis,float dt,float* phase){
    if(!axis){*phase=0;return;}
    if(*phase*axis<=0){sound_scroll(a,axis>0?1:-1);*phase=0;}
    *phase+=axis*(4+14*fabsf(axis))*dt;
    int steps=(int)*phase;
    if(steps){*phase-=steps;sound_scroll(a,steps);}
    if(!*phase)*phase=copysignf(.00001f,axis);
}
static void sound_stick(SmbSelectAudio* a,float dx,float dy,float dt){
    if(!dx&&!dy){sound_pointer.blocked=0;return;}
    if(sound_pointer.blocked)return;
    float x=sound_pointer.visible?sound_pointer.x:-247;
    float y=sound_pointer.visible?sound_pointer.y:-149+39*(sound_row-sound_top());
    sound_point(a,fmaxf(-453,fminf(453,x+dx*650*dt)),fmaxf(-320,fminf(322,y+dy*650*dt)),0);
}
static void sound_button(SmbSelectAudio* a,int key,int button){
    if(sound_pointer.visible&&(button==SDL_CONTROLLER_BUTTON_A||key==SDL_SCANCODE_RETURN)){
        sound_point(a,sound_pointer.x,sound_pointer.y,1);
        return;
    }
    sound_hide_pointer();
    sound_input(a,key,button);
}
static SoundProfile* sound_profile(int row,int clip){
    if(row<0||row>=LIB_COUNT||!library[row].clips||clip<0||clip>=library[row].id)return NULL;
    SoundProfile* p=&library[row].clips[clip].profile;
    if(p->loaded)return p;
    unsigned frames=0;short* data=NULL;
    if(!sound_decode(row,clip,&data,&frames)||!frames)return NULL;
    int peak=1;
    for(unsigned j=0;j<frames;j++){
        int v=abs(data[j*2]);int b=(unsigned long long)j*40/frames;
        if(v>peak)peak=v;
        if(v>p->bars[b])p->bars[b]=v;
    }
    free(data);
    for(int i=0;i<40;i++)p->bars[i]/=peak;
    p->seconds=frames/32000.f;
    p->loaded=1;
    return p;
}
static const char* sound_caption(int row,int clip){
    if(library[row].clips&&clip>=0&&clip<library[row].id)return library[row].clips[clip].title;
    return library[row].title;
}
static const char* sound_now_playing(int row,int clip,char* label){
    const char* title=sound_caption(row,clip);
    if(library[row].group==3){
        snprintf(label,120,"%s   /   %s",library[row].title,title);
        return label;
    }
    return title;
}
/* The listening room has its own palette. Controller glyphs keep their device colors. */
#define ST_GOLD 1.f,.817f,.045f
#define ST_COAL .068f,.07f,.078f
#define ST_WHITE .99f,.99f,.97f
#define ST_SILVER .75f,.755f,.75f
static void st_text(const char* text,float x,float y,float h,float width,int center,float slant,float r,float g,float b){
    float length=smb_castle_text_width(text,h,0);
    float fit=fminf(1,width/fmaxf(1,length)),l=center?-length/2:0;
    glPushMatrix();glTranslatef(x,y,0);glScalef(fit,1,1);
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,rfont);glColor4f(r,g,b,1);
    glBegin(GL_QUADS);
    for(;*text;text++){
        unsigned c=(unsigned char)*text&127;
        float u=((c%16)*64+.5f)/2048,v=((c/16)*64+.5f)/1024;
        if(c!=32){
            float a=l+h*slant*.5f,d=l-h*slant*.5f;
            glTexCoord2f(u,v);glVertex2f(a,0);
            glTexCoord2f(u+63.f/2048,v);glVertex2f(a+h,0);
            glTexCoord2f(u+63.f/2048,v+63.f/1024);glVertex2f(d+h,h);
            glTexCoord2f(u,v+63.f/1024);glVertex2f(d,h);
        }
        l+=smb_castle_widths[0][c]*h/4096.f;
    }
    glEnd();glColor4f(1,1,1,1);glPopMatrix();
}
static void st_band(float x,float y,float w,float h,float slope,float r,float g,float b,float shade){
    smb_soft_bar(x+slope*.5f,y,w,h,slope,r,g,b,1,shade,.85f);
}
// Filter the platter independently of the rotating label. This keeps the
// concentric grooves stationary even at fractional viewport scales.
static GLuint st_record_texture(int part){
    if(!st_records[part]){
        int side=part==0?1024:256;
        unsigned char *pixels=malloc(side*side*4);
        if(!pixels)return 0;
        for(int i=0;i<side*side;i++){
            float a=((i%side+.5f)/side-.5f)*2.08f,b=((i/side+.5f)/side-.5f)*2.08f;
            float d=sqrtf(a*a+b*b);
            unsigned char *p=pixels+4*i;
            p[3]=d<=1?255:0;
            if(part==1){
                int bar=roundf(a*12);
                int ink=d<.26f||fabsf(d-.91f)<.018f||
                    (abs(bar)<=4&&fabsf(a*12-bar)<.34f&&b<-.39f&&b>-.55f-.22f*cosf(bar*.38f))||
                    (fabsf(a)<.27f&&fabsf(b-.49f)<.03f)||(fabsf(a)<.18f&&fabsf(b-.6f)<.025f);
                p[0]=ink?16:255;p[1]=ink?15:208;p[2]=ink?15:14;
                if(fabsf(d-.11f)<.025f)p[0]=p[1]=p[2]=205;
            }else{
                float c=(a-b)*.707107f/fmaxf(.01f,d);
                float shine=c*c;shine*=shine;shine*=shine;shine*=shine;
                float v=20+43*shine+(part?5:8)*cosf((part?32:157)*d);
                if(d<.395f||d>.95f)v=12;
                if(d>.978f)v=80+85*shine;
                if(part&&d>.94f)v=75;
                p[0]=v;p[1]=v+1;p[2]=v+5;
                if(part&&d<.4f){
                    int ink=d<.103f||(b<-.19f&&b>-.28f&&fabsf(a)<.12f);
                    p[0]=ink?16:255;p[1]=ink?15:208;p[2]=ink?15:14;
                }
            }
        }
        glGenTextures(1,st_records+part);glBindTexture(GL_TEXTURE_2D,st_records[part]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        for(int n=side,level=0;n;n/=2,level++){
            glTexImage2D(GL_TEXTURE_2D,level,GL_RGBA,n,n,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
            for(int j=0;j<n/2;j++)for(int i=0;i<n/2;i++)for(int c=0;c<4;c++){
                unsigned char *p=pixels+8*(j*n+i)+c;
                pixels[4*(j*(n/2)+i)+c]=(p[0]+p[4]+p[4*n]+p[4*n+4]+2)/4;
            }
        }
        free(pixels);
    }
    return st_records[part];
}
static void st_vinyl(float x,float y,float r,float angle){
    int small=r<20;
    float edge=r*1.04f;
    glPushMatrix();glTranslatef(x,y,0);
    if(!small){
        smb_select_sprite(st_record_texture(0),-edge,-edge,2*edge,2*edge,0,0,1,1,1,1);
        edge*=.36f;
    }
    glRotatef(angle,0,0,1);
    smb_select_sprite(st_record_texture(small?2:1),-edge,-edge,2*edge,2*edge,0,0,1,1,1,1);
    glPopMatrix();
}
// Keep motion in the margins while browsing.
static void st_backdrop(float half,float tall,float t){
    smb_select_rect(-half,-tall,2*half,2*tall,.047f,.048f,.054f,1);
    float margin=half-475.f;
    if(margin<6)return;
    for(int side=-1;side<=1;side+=2){
        glPushMatrix();
        glTranslatef(side*475.f,0,0);
        glScalef(side,side,1);
        /* Swept graphite facets. */
        glDisable(GL_TEXTURE_2D);
        glBegin(GL_QUADS);
        glColor3f(.055f,.053f,.059f);
        glVertex2f(0,-tall);glVertex2f(margin,-tall);
        glColor3f(.24f,.226f,.182f);
        glVertex2f(margin,-12);glVertex2f(0,-124);
        glColor3f(.113f,.112f,.12f);
        glVertex2f(0,-124);glVertex2f(margin,-12);
        glColor3f(.028f,.028f,.032f);
        glVertex2f(margin,tall);glVertex2f(0,tall);
        glEnd();
        /* A faint halftone follows the diagonal cut and fades into the graphite. */
        glBegin(GL_QUADS);
        for(float x=6; x<margin; x+=9){
            float edge=-124+112*x/margin;
            for(int j=0;j<18;j++){
                float y=edge-5-9*j;
                float fade=(1-j/18.f)*(.35f+.65f*x/margin);
                float r=1.95f*fade;
                glColor4f(1,.81f,.34f,.29f*fade);
                glVertex2f(x-r,y-r);glVertex2f(x+r,y-r);
                glVertex2f(x+r,y+r);glVertex2f(x-r,y+r);
            }
        }
        glEnd();
        /* A gold wire surface with two gently moving folds. */
        float phase=t*.19f+side*.65f;
        float wave[65][18];
        for(int i=0;i<=64;i++){
            float x=margin*i/64.f;
            float bend=58*sinf(.008f*x+phase)+.19f*x;
            float spread=82+67*cosf(.009f*x+phase*.7f);
            for(int j=0;j<18;j++){
                float z=j/17.f;
                wave[i][j]=112+bend+spread*z-158*z*z+31*sinf(3.6f*z+.005f*x+phase);
            }
        }
        glDisable(GL_TEXTURE_2D);
        for(int j=0;j<18;j++){
            float alpha=j==0?.93f:j==17?.55f:.12f+.16f*(1-j/17.f);
            glBegin(GL_QUAD_STRIP);
            for(int i=0;i<=64;i++){
                float x=margin*i/64.f,y=wave[i][j];
                glColor4f(1,.76f,.08f,alpha);
                glVertex2f(x,y);glVertex2f(x,y+(j?1.1f:2.f));
            }
            glEnd();
        }
        for(int i=0;i<64;i+=4){
            glColor4f(1,.85f,.52f,.15f);
            glBegin(GL_LINE_STRIP);
            for(int j=0;j<18;j++)glVertex2f(margin*i/64.f+j*.8f,wave[i][j]);
            glEnd();
        }
        /* Soft light along the leading edge, with sparse drifting sparks. */
        for(int k=-1;k<=1;k+=2){
            glBegin(GL_QUAD_STRIP);
            for(int i=0;i<=64;i++){
                float x=margin*i/64.f,y=wave[i][0];
                glColor4f(1,.68f,.02f,.28f);glVertex2f(x,y);
                glColor4f(1,.61f,.04f,0);glVertex2f(x,y+k*34);
            }
            glEnd();
        }
        for(int i=0;i<36;i++){
            float x=margin*fmodf(.618034f*i+.37f,1.f);
            float y=tall-fmodf(i*157.1f+t*(2.5f+i%4),2*tall);
            float a=.22f+.17f*sinf(phase*3+i);
            float w=i%5==0?3:1.5f;
            smb_select_rect(x,y,w,w,ST_GOLD,a);
            if(i%9==0){
                smb_select_rect(x-5,y,12,1,ST_WHITE,a);
                smb_select_rect(x,y-5,1,12,ST_WHITE,a);
            }
        }
        glPopMatrix();
    }
    smb_select_rect(-475,-tall,950,2*tall,.047f,.048f,.054f,1);
    for(int side=-1;side<=1;side+=2){
        float x=side*475;
        smb_select_rect(x,-tall,1,2*tall,ST_SILVER,.21f);
        smb_select_rect(x-1,-252,3,42,ST_GOLD,.84f);
        smb_select_rect(x-1,199,3,62,ST_GOLD,.84f);
    }
}
static void st_key(const char* key,float x,float y,float w){
    if(prompt_icon(rfont,key,x,y,w,24))return;
    smb_select_round_gradient(x-w*.5f,y-11,w,22,4,.57f,.57f,.57f);
    smb_select_round_gradient(x-w*.5f+1,y-10,w-2,20,3,.12f,.12f,.13f);
    st_text(key,x,y-7,14,w-5,1,0,ST_WHITE);
}
static void st_guide(const char* key,const char* label,float x,float y,float width,int accent){
    float kw=fmaxf(32,smb_castle_text_width(key,14,0)+12);
    float tw=fminf(width-kw-7,smb_castle_text_width(label,17,0));
    st_key(key,x-(tw+7)*.5f,y,kw);
    st_text(label,x+(kw+7)*.5f,y-8.5f,17,tw,1,.09f,1,accent?.82f:1,accent?.05f:1);
}
static void st_logo(float x,float y,float t){
    for(int i=0;i<7;i++){
        float h=10+32*fabsf(sinf(.74f*i+t*.8f));
        st_band(x+7*i,y-h*.5f,5,h,h*.17f,ST_GOLD,.83f);
    }
    st_text("SOUND",x+58,y-26,51,140,0,.2f,ST_WHITE);
    st_text("TEST",x+202,y-26,51,99,0,.2f,ST_GOLD);
}
static void st_item_art(int id,float t){
    static const int tile[]={0,0,1,2,2,3,3,4,5,6};
    if(!sound_items||id<100||id>109)return;
    st_band(275,-168,139,202,64,ST_GOLD,.74f);
    float y=-146+2*sinf(t*.65f);
    for(int j=0;j<9;j++){
        float a=j*.785398f;
        if(j==8)glColor4f(1,1,1,1);else glColor4f(0,0,0,.65f);
        smb_select_sprite(sound_items,257+(j==8?0:2*cosf(a)),y+(j==8?0:2*sinf(a)),146,146,.5f,tile[id-100]*192+.5f,191,191,192,1344);
    }
}
static void st_hover(int target,float x,float y,float w,float h){
    if(sound_pointer.hot!=target)return;
    if(target==ST_ADD||target==ST_CHANCE||target==ST_RESET||target>=ST_FOOT){
        st_band(x-3,y,w+6,h,9,ST_GOLD,1);
        st_band(x,y+2,w,h-4,8,.19f,.16f,.07f,.72f);
        return;
    }
    smb_select_rect(x,y,w,h,ST_GOLD,.22f);
    smb_select_rect(x,y+h-3,w,3,ST_GOLD,1);
}
// One angled panel passes through the screen. Swap menus under full cover.
static void sound_wipe(float half,float tall,float progress,int entering){
    float t=entering?progress:1-progress;
    float skew=tall*.32f,span=2*half+skew+12;
    float shift=(t<.5f?smb_title_feather(t/.48f)-1:smb_title_feather((t-.52f)/.48f))*span;
    float x=shift-span*.5f;
    st_band(x,-tall-2,span,2*tall+4,skew,.105f,.105f,.115f,.72f);
    // One waveform travels with the wipe in both directions.
    float center=shift+(t-.5f)*half*.42f;
    if(t>.17f&&t<.83f)
    for(int j=-18;j<=18;j++){
        float h=4+76*expf(-j*j*.014f)*(.23f+.77f*fabsf(cosf(j*.69f-t*7)));
        st_band(center+j*10-h*.11f,-h*.5f,5,h,h*.22f,ST_GOLD,.84f);
    }
    st_band(t<.5f?x+span-5:x,-tall-2,5,2*tall+4,skew,ST_GOLD,.82f);
}
static int sound_stage_icon(const char* file){
    static const struct {const char* file;int stage;} tracks[]={
        {"doltitle",48},{"flippant",38},{"pura",15},{"siren",10},{"sp_end",25},
        {"vl_figure1",25},{"vl_figure2",25},{"kouhi",38},{"target",24},
        {"area6",36},{"starwolf",36},{"baloon",22},{"docmari",20},{"mrider",17},
        {"inis1_01",20},{"inis1_02",20},{"inis2_01",21},{"inis2_02",21},{"pgym",14},
        {"saria",4},{"sonic",53},{"sonic2",53},{"tails",53},{"sp_metal",24},
        {"hyaku",24},{"hyaku2",24},{"vl_castle",0},{"vl_corneria",8},{"vl_fzero",16},
        {"vl_cosmos",10},{"ricco",30},{"garden",2},{"castleisland",32},{"goldenland",5},
        {"castle",0},{"rcruise",1},{"kongo",3},{"greatbay",4},{"shrine",5},{"akaneia",5},
        {"izumi",6},{"greens",7},{"corneria",8},{"venom",9},{"zebes",10},{"kraid",11},
        {"ystory",12},{"yorster",13},{"pstadium",14},{"pokesta",14},{"mutecity",16},
        {"bigblue",17},{"onetto",18},{"onetto2",18},{"fourside",19},{"smari3",20},
        {"icemt",22},{"flatzone",23},{"vl_battle",25},{"sp_zako",24},{"vl_last_v2",25},
        {"sp_giga",25},{"old_kb",26},{"old_ys",27},{"old_dk",28},{"delfino",30},
        {"mansion",32},{"mtdedede",34},{"dedede",34},{"Fichina",36},{"violet",42},
        {"1am",40},{"2pm",40},{"5pm",40},{"7am",40},{"ac_title",40},
        {"gcnrealm",52},{"ghz",53},{"ghz2",53},{"old_hyrule",54},{"old_saffron",55},
        {"old_zebes",56},{"old_mush",57},{"old_sectorz",58},{"old_castle",59},{"mcavern",61}
    };
    if(!file||!sound_stages)return -1;
    if(!strncmp(file,"kk_",3))return 40;
    for(unsigned i=0;i<sizeof tracks/sizeof *tracks;i++)
        if(!SDL_strcasecmp(file,tracks[i].file))return st_stage_titles[tracks[i].stage].name!=NULL?tracks[i].stage:-1;
    return -1;
}
static void sound_dissolve(int key,int moving,int w,int h,Uint32 now){
    float scale=fminf(w/960.f,h/720.f);
    int x=roundf(w*.5f+56*scale),y=roundf(h*.5f-34*scale);
    int width=roundf(w*.5f+454*scale)-x,height=roundf(h*.5f+168*scale)-y;
    if(width<1||height<1)return;
    if(width!=sleeve.width||height!=sleeve.height){
        if(!sleeve.tex[0])glGenTextures(2,sleeve.tex);
        for(int i=0;i<2;i++){
            glBindTexture(GL_TEXTURE_2D,sleeve.tex[i]);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,width,height,0,GL_RGB,GL_UNSIGNED_BYTE,NULL);
        }
        sleeve.width=width;sleeve.height=height;sleeve.valid=0;
    }
    if(sleeve.valid&&key!=sleeve.key){
        // A small first step also advances previews on consecutive-frame changes.
        Uint32 step=now-sleeve.last;
        sleeve.front^=1;sleeve.since=now-(step>24?24:step);
    }
    Uint32 age=sleeve.valid?now-sleeve.since:150;
    if(age<150){
        float p=age/150.f;
        float left=(x-w*.5f)/scale,right=left+width/scale;
        float bottom=(h*.5f-y)/scale,top=bottom-height/scale;
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,sleeve.tex[1-sleeve.front]);
        glColor4f(1,1,1,1-p*p*(3-2*p));
        glBegin(GL_QUADS);
        glTexCoord2f(0,1);glVertex2f(left,top);glTexCoord2f(1,1);glVertex2f(right,top);
        glTexCoord2f(1,0);glVertex2f(right,bottom);glTexCoord2f(0,0);glVertex2f(left,bottom);
        glEnd();glDisable(GL_TEXTURE_2D);glColor4f(1,1,1,1);
    }
    if(!sleeve.valid||moving||age<150||sleeve.valid==2){
        glBindTexture(GL_TEXTURE_2D,sleeve.tex[sleeve.front]);
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,x,y,width,height);
    }
    sleeve.key=key;sleeve.last=now;sleeve.valid=age<150?2:1;
    if(age>=150)sleeve.since=now-150;
}
static void sound_render(float half,float tall,int keys,int wpx,int hpx,Uint32 frame_time){
    char s[180],active[120];
    int g=sound_tab,bank=g>=3&&g<=5,sound_clip=sound_clip_index();
    const char* title=sound_caption(sound_row,sound_clip);
    float t=SDL_GetTicks()*.004f;
    if(now_playing>=0&&library[now_playing].group==6&&SDL_TICKS_PASSED(SDL_GetTicks(),preview_expiry))now_playing=-1;
    if(now_playing>=0&&library[now_playing].group!=0&&library[now_playing].group!=6&&audio_preview_complete())now_playing=-1;
    int running=now_playing>=0||(now_playing==-1&&!preview_override);
    float levels[14]={0};
    smb_meter_read(levels);
    // Native previews may finish before their helper exits. Use the meter
    // envelope for those and for very short clips between display frames.
    int audible=0;
    for(int i=0;i<14;i++)if(levels[i]>.003f)audible=1;
    int streaming=now_playing>=0&&library[now_playing].group>=1&&library[now_playing].group<=5;
    Uint32 tick=SDL_GetTicks();
    float angle=st_spin(&st_motor,tick,streaming||audible);
    st_update_rows(now_playing,tick);
    st_backdrop(half,tall,t);
    st_logo(-449,-297,t);
    const char* tabs[]={"LIBRARY","ROYALE MIX","ADVENTURE MIX"};
    for(int i=0;i<3;i++){
        float x=-135+i*197;int sel=sound_page==i;
        st_band(x,-319,191,48,14,.42f,.42f,.43f,.36f);
        if(sel)st_band(x,-318,190,46,14,ST_GOLD,.81f);
        else st_band(x+1,-317,189,45,14,.225f,.225f,.235f,.47f);
        if(sound_pointer.hot==ST_MODE+i){
            st_band(x,-319,191,48,14,ST_WHITE,1);
            st_band(x+2,-317,187,44,13,ST_GOLD,1);
            if(!sel)st_band(x+5,-314,181,38,11,.12f,.11f,.07f,1);
        }
        const char* info[]={"PLAY MUSIC AND SOUNDS","SET ARENA AND COURSE MUSIC","SET ADVENTURE MUSIC"};
        st_text(info[i],x+93,-291,13,159,1,.06f,sel?.07f:1,sel?.07f:.87f,sel?.07f:.47f);
        st_text(tabs[i],x+97,-315,21,166,1,.15f,sel?.07f:1,sel?.07f:1,sel?.07f:1);
    }
    int count=sound_page?3:7;
    smb_select_rect(-454,-253,908,43,.135f,.137f,.145f,1);
    for(int i=0;i<count;i++){
        float w=908.f/count,x=-454+i*w;
        int sel=i==g;
        if(sel){
            smb_select_rect(x,-253,w,43,.245f,.225f,.135f,1);
            smb_select_rect(x,-213,w,4,ST_GOLD,1);
        }
        if(i)smb_select_rect(x,-244,1,24,ST_SILVER,.32f);
        st_hover(ST_CATEGORY+i,x,-253,w,43);
        st_text(sound_categories[i],x+w*.5f,-242,20,w-10,1,.06f,sel?1:.84f,sel?.83f:.84f,sel?.06f:.84f);
    }
    int lo=sound_row,hi=sound_row;
    while(lo&&library[lo-1].group==g)lo--;
    while(hi+1<LIB_COUNT&&library[hi+1].group==g)hi++;
    int top=sound_top();
    snprintf(s,sizeof s,"%s  /  %02d OF %02d",bank?"SOUND BANK":g==6?"ITEM EFFECT":"TRACK",sound_row-lo+1,hi-lo+1);
    st_text(s,-450,-198,17,242,0,.12f,ST_GOLD);
    int paging=hi-lo>=9;
    st_text(sound_page?"SETLIST":bank?"SELECT BANK":"BROWSE",paging?-136:-28,-198,16,114,1,.12f,ST_SILVER);
    if(paging)for(int i=0;i<2;i++){
        float x=-45+53*i;
        int enabled=i?top+8<hi:top>lo;
        smb_select_rect(x-24,-204,48,29,.17f,.17f,.18f,1);
        st_hover(i?ST_DOWN_PAGE:ST_UP_PAGE,x-24,-204,48,29);
        glDisable(GL_TEXTURE_2D);
        glColor4f(ST_GOLD,enabled?1:.22f);
        glBegin(GL_TRIANGLES);
        glVertex2f(x-9,i?-194:-184);glVertex2f(x+9,i?-194:-184);glVertex2f(x,i?-184:-194);
        glEnd();
    }
    for(int i=top;i<=hi&&i<top+9;i++){
        float y=-168+(i-top)*39;int on=i==sound_row;
        if(on){
            st_band(-455,y-1,485,39,9,ST_GOLD,.84f);
            st_band(-455,y-1,485,2,0,1,1,.72f,1);
            st_band(-454,y,65,37,9,.105f,.105f,.105f,.6f);
            for(int n=0;n<3;n++)st_band(-384+5*n,y+2,2,32,8,.25f,.215f,.08f,.75f);
        }else{
            float v=i%2?.15f:.125f;
            smb_select_rect(-454,y,483,37,v,v,v+.008f,1);
            smb_select_rect(-454,y,63,37,0,0,0,.23f);
        }
        snprintf(s,sizeof s,"%03d",i-lo+1);
        st_text(s,-422,y+8,20,48,1,.12f,on?1:.7f,on?.83f:.7f,on?.05f:.7f);
        int tile=g==1?sound_stage_icon(library[i].file):-1;
        if(g==1&&tile<0)st_vinyl(-342,y+18,14,st_rows[i].angle);
        if(tile>=0)smb_select_sprite(sound_stages,-358,y+4,33,29,.5f,tile*56+.5f,63,55,288,3528);
        if(on)st_text(library[i].title,g==1?-317:-360,y+5,26,g==1?296:345,0,.13f,ST_COAL);
        else st_text(library[i].title,g==1?-317:-372,y+7,22,g==1?296:354,0,.04f,ST_WHITE);
        if(sound_page&&setlist[sound_stage][i])st_text("+",8,y+4,27,26,1,0,on?.08f:1,on?.08f:.83f,on?.08f:.05f);
        else if(i==now_playing&&(!bank||playing_clip==sound_clip))for(int k=0;k<4;k++){
            float h=6+13*fabsf(sinf(t+k));
            smb_select_rect(-4+k*5,y+26-h,3,h,on?.06f:1,on?.06f:.82f,on?.06f:.05f,1);
        }
    }
    smb_select_rect(38,-168,4,349,.24f,.24f,.24f,1);
    smb_select_rect(38,-168+349.f*(top-lo)/(hi-lo+1),4,349.f*fminf(1,9.f/(hi-lo+1)),ST_GOLD,1);
    int m=sound_stage>=22?sound_stage-22:sound_stage;
    int map=m<15?m:m==15?18:15+(m-16)%3;
    static const int courses[]={18,18,0,18,8,6,15,3,11,4,1,5,18,14,5,15,16,18,4,0,18,15,16,18,17,14,1,18,18,18,18,18,18,18};
    if(!sound_page)map=g==0?courses[sound_row]:strstr(title,"BOWSER")?17:strstr(title,"RAINBOW")?14:strstr(title,"CAVE")?5:18;
    float x=56;
    const char* context=sound_page?(sound_page==2?"ADVENTURE   /   COURSE":m<16?"COURSE ROYALE":m<19?"STAGE ARENA":"BOWSER DUOS"):bank?"SOUND PREVIEW":g==6?"ITEM PREVIEW":"TRACK PREVIEW";
    st_text(context,x+3,-198,17,338,0,.12f,ST_GOLD);
    for(int j=0;j<5;j++)st_band(414+8*j,-198,5,16,5,ST_GOLD,.86f);
    smb_select_rect(x-1,-169,400,351,.38f,.38f,.38f,1);
    smb_select_rect(x,-168,398,349,.117f,.117f,.123f,1);
    int row=-1;
    if(!sound_page&&g!=1&&g!=5){
        const char* who=g==3||g==5?library[sound_row].title:title;
        if(library[sound_row].clips==st_zs&&strstr(title,"SHEIK"))who="SHEIK";
        if(!strcmp(who,"DR MARIO"))who="DR. MARIO";
        if(!strcmp(who,"MR GAME AND WATCH"))who="MR. GAME AND WATCH";
        if(!strcmp(who,"KING DEDEDE"))who="DEDEDE";
        const char* match=strstr(who,"ZELDA AND SHEIK")?"ZELDA":strstr(who,"POKE BALL")?"PIKACHU":
            strstr(who,"MUTE CITY")||strstr(who,"BIG BLUE")||strstr(who,"F ZERO")?"CAPTAIN FALCON":
            strstr(who,"GREEN HILL")?"SONIC":strstr(who,"BOWSER")?"BOWSER":strstr(who,"CORNERIA")?"FOX":
            strstr(who,"FOUNTAIN OF DREAMS")||strstr(who,"GREEN GREENS")?"KIRBY":
            strstr(who,"KONGO")?"DONKEY KONG":strstr(who,"GREAT BAY")?"LINK":strstr(who,"ZEBES")?"SAMUS":who;
        for(int i=0;i<33;i++){
            const char* name=smb_fighter_label(rnames[i].name);
            if(!SDL_strcasecmp(name,match)||!SDL_strcasecmp(name,who))row=i;
        }
    }
    if(library[sound_row].clips==st_names)row=sound_fighter_rows[st_names[sound_clip].sample];
    int model=!sound_page&&sound_trophies?sound_model(sound_row,sound_clip):-1;
    int disc=!sound_page&&(g==1||g==2||g==4||g==5||g==6||(g==3&&(row>=0||model>=0)));
    int stage_icon=!sound_page&&g==1?sound_stage_icon(library[sound_row].file):-1;
    if(stage_icon>=0){
        const __typeof__(st_stage_titles[0])* label=&st_stage_titles[stage_icon];
        smb_select_rect(x,-168,398,202,.075f,.075f,.085f,1);
        // Use the same font atlas as the menu at the final display size.
        st_vinyl(143,-67,84,angle);
        st_band(163,-168,34,202,54,ST_GOLD,.68f);
        st_band(171,-168,4,202,54,ST_COAL,1);
        float top=label->second?-127:-108;
        st_text(label->region,334,top,21,206,1,.08f,ST_GOLD);
        st_text(label->name,334,top+25,label->second?36:43,211,1,.17f,ST_WHITE);
        if(label->second)st_text(label->second,334,top+61,39,211,1,.17f,ST_WHITE);
    }else if(disc){
        smb_select_rect(x,-168,398,202,.195f,.195f,.205f,1);
        for(int i=0;i<17;i++)st_band(x+87+i*17,-168,7,202,62,.15f,.15f,.16f,.6f);
        float dx=g==1?150:row>=0||model>=0||g==5||g==6?173:255,dy=-67;
        st_vinyl(dx,dy,99,angle);
        if(g==1){
            st_band(223,-168,13,202,54,ST_GOLD,.8f);
            st_text("MELEE   /   ACE",337,-110,19,186,1,.13f,ST_GOLD);
            st_text(title,337,-82,32,185,1,.14f,ST_WHITE);
        }else if(g==6)st_item_art(library[sound_row].id,t);
        else if(model>=0||(row>=0&&sound_art)){
            st_band(275,-168,139,202,64,ST_GOLD,.74f);
            for(int i=0;i<3;i++)st_band(193+7*i,-168,4,202,64,ST_GOLD,.74f);
            if(model==ST_BOTH){
                smb_select_sprite(sound_trophies,205,-165,142,142,.5f,384.5f,191,191,192,768);
                smb_select_sprite(sound_trophies,313,-157,136,136,.5f,576.5f,191,191,192,768);
            }else if(model==ST_MASTER||model==ST_CRAZY){
                // Keep the entire sleeve above the waveform.
                smb_select_sprite(sound_trophies,244,-165,146,146,.5f,model*192+.5f,191,191,192,768);
            }else if(model==ST_WIRES){
                // Fill the panel with both upper bodies. Keep the raised foot
                // inside the top edge and let the legs recede behind the meter.
                smb_select_sprite(sound_trophies,201,-168,273,202,.5f,192.5f+191.f*3.5f/273,191,191.f*202/273,192,768);
            }else if(model==ST_GIGA){
                smb_select_sprite(sound_trophies,193,-168,248,202,.5f,.5f+191.f*11/248,191,191.f*202/248,192,768);
            }else if(row==27&&smb_title_dragon){
                // Frame the square title art as close-ups, with the faces
                // clear of the waveform and Sonic looking into the panel.
                // Mask only the preview at the gold band's diagonal. The
                // title cast still draws the complete articulated wing.
                const GLdouble border[]={-1,-64./202,0,447.-168.*64./202};
                glClipPlane(GL_CLIP_PLANE0,border);
                glEnable(GL_CLIP_PLANE0);
                glEnable(GL_TEXTURE_2D);
                smb_title_charizard(306,-168,252,1,202.f/252);
                glDisable(GL_CLIP_PLANE0);
                // Cover the gold band's antialiased fringe at the cut.
                st_band(414,-168,7,202,64,.15f,.15f,.16f,1);
            }else if(row==31&&smb_title_sonic){
                smb_select_sprite(smb_title_sonic,143,-168,292,202,1254,0,-1254,1254.f*202/292,1254,1254);
            }else smb_select_sprite(sound_art,204,-168,211,202,1,row*188+1,134,128,136,6204);
        }else if(g==5&&ritems){
            int index=sound_row-lo;
            int id=r_item_tile[index<35?index:index==35?34:4];
            st_band(275,-168,139,202,64,ST_GOLD,.74f);
            glColor4f(1,1,1,1);
            smb_select_sprite(ritems,257,-162,146,146,id%8*64+.5f,id/8*64+.5f,63,63,512,320);
        }else{
            for(int k=0;k<2;k++)for(int j=0;j<10;j++){
                float h=10+70*fabsf(sinf(j*.43f+t*.65f));
                smb_select_rect((k?367:73)+j*7,dy-h*.5f,4,h,ST_GOLD,.76f);
            }
        }
    }else if(!sound_page&&g==3&&rarenas)smb_select_sprite(rarenas,x,-168,398,202,1,2*512+100,510,260,512,3072);
    else if(sound_page&&m>=16&&rarenas)smb_select_sprite(rarenas,x,-168,398,202,1,(m-16)*512+126,510,260,512,3072);
    else if(rpreview&&map<r_rows)smb_select_sprite(rpreview,x,-168,398,202,1,map*180+9,318,162,320,r_rows*180);
    else r_skyline(map,x,-168,398,202);
    if(wpx){
        int key=sound_page?100000+sound_stage:g==0?map:
            g==3||g==4?200000+(model+2)*128+row+1:1000+sound_row;
        sound_dissolve(key,disc,wpx,hpx,frame_time);
    }
    glDisable(GL_TEXTURE_2D);glShadeModel(GL_SMOOTH);
    glBegin(GL_QUAD_STRIP);
    for(int j=0;j<=24;j++){
        float v=j/24.f;
        glColor4f(.04f,.04f,.045f,.96f*smb_title_feather(v));
        glVertex2f(x,-32+66*v);glVertex2f(x+398,-32+66*v);
    }
    glEnd();
    if(bank){
        SoundProfile* p=sound_profile(sound_row,sound_clip);
        if(p){
            smb_select_rect(64,-18,382,42,.05f,.05f,.055f,.90f);
            for(int j=0;j<40;j++){
                float v=2+32*p->bars[j];
                smb_select_rect(74+j*7,3-v*.5f,5,v,ST_GOLD,1);
            }
            snprintf(s,sizeof s,"%.2f S",p->seconds);st_text(s,401,-6,18,78,1,0,ST_WHITE);
        }
    }
    smb_select_rect(x,34,398,44,.055f,.055f,.059f,1);
    smb_select_rect(x,34,398,2,ST_GOLD,1);
    st_hover(ST_PLAY,x,-168,398,202);
    st_hover(ST_LEFT,x,34,41,44);
    st_hover(ST_RIGHT,x+357,34,41,44);
    st_text(sound_page?r_maps[map]:title,255,43,26,300,1,.12f,ST_WHITE);
    st_text("<",76,40,28,24,1,0,ST_GOLD);st_text(">",434,40,28,24,1,0,ST_GOLD);
    if(sound_page){
        int n=0;for(int i=0;i<MUSIC_COUNT;i++)n+=!!setlist[sound_stage][i];
        smb_select_rect(x+8,-159,380,28,.03f,.03f,.035f,.88f);
        st_text("1  CHOOSE STAGE    2  PICK SONG    3  ADD TO MIX",255,-154,16,357,1,.08f,ST_GOLD);
        if(n)snprintf(s,sizeof s,"%d %s   /   %d%% MIX   /   %d%% ORIGINAL",n,n==1?"SONG":"SONGS",chance[sound_stage],100-chance[sound_stage]);
        else snprintf(s,sizeof s,"ADD A SONG TO REPLACE STAGE MUSIC");
        st_text(s,255,81,18,375,1,.09f,ST_GOLD);
        st_text("LEFT / RIGHT  STAGE     UP / DOWN  SONG     AUTO SAVE",255,106,15,369,1,.04f,ST_WHITE);
        for(int i=0;i<2;i++)st_band(x+9+i*194,133,185,41,9,.27f,.27f,.28f,.53f);
        st_hover(ST_ADD,x+10,133,183,41);
        st_hover(ST_CHANCE,x+204,133,183,41);
        st_guide("X",setlist[sound_stage][sound_row]?"REMOVE":"ADD TRACK",157,154,173,1);
        st_guide(keys?"C":"VIEW","MIX %",354,154,172,1);
    }else{
        snprintf(s,sizeof s,bank?"CLIP   %02d   /   %02d":g==6?"EFFECT   %02d   /   %02d":"TRACK   %02d   /   %02d",bank?sound_clip+1:sound_row-lo+1,bank?library[sound_row].id:hi-lo+1);
        st_text(s,255,91,26,350,1,.13f,ST_GOLD);
        if(bank){
            st_guide(keys?"ARROWS":"D-PAD","CHANGE CLIP",154,149,180,0);
            st_band(252,129,192,40,9,.27f,.27f,.28f,.53f);
            st_hover(ST_RESET,257,129,182,40);
            st_guide(keys?"C":"VIEW","RESET ALL CLIPS",348,149,178,1);
        }else st_guide(keys?"ARROWS":"D-PAD",g==6?"CHANGE EFFECT":"CHANGE TRACK",255,147,355,0);
    }
    const float deckLeft=-451,statusLeft=-344;
    const float meterCenter=(deckLeft+statusLeft)*.5f;
    st_band(deckLeft,199,904,62,14,.22f,.22f,.23f,.39f);
    st_band(statusLeft,199,214,62,14,ST_GOLD,.83f);

    for(int i=0;i<14;i++){
        float h=4+36*levels[i];
        smb_select_rect(meterCenter+(i-6.5f)*6-2,230-h*.5f,4,h,ST_GOLD,running||levels[i]>.01f?1:.5f);
    }
    const char* state=now_playing==-2?"UNAVAILABLE":now_playing<0?(preview_override?"STOPPED":"TITLE MUSIC"):"NOW PLAYING";
    st_text(state,-237,218,24,180,1,.15f,ST_COAL);
    st_text(now_playing>=0?sound_now_playing(now_playing,playing_clip,active):preview_override?"SELECT A TRACK":"TROPHY TUSSLE",99,216,28,408,1,.14f,ST_WHITE);
    smb_select_rect(322,209,1,42,ST_SILVER,.36f);
    st_hover(ST_STOP,324,201,119,58);
    st_guide(keys?"SPACE":"START","STOP",389,230,116,0);
    const char* hints[]={"PREV","NEXT","SWITCH MODE","PLAY","STOP","BACK"};
    const char* key[]={"Q","E","TAB","ENTER","SPACE","ESC"},*pad[]={"LB","RB","Y","A","START","B"};
    for(int i=0;i<6;i++){
        float left=-454+i*908.f/6;
        st_band(left+2,278,145,44,9,.205f,.205f,.215f,.52f);
        if(i==2)smb_select_rect(left,322,145,2,ST_GOLD,1);
        st_hover(ST_FOOT+i,left+6,278,135,44);
        st_guide(keys?key[i]:pad[i],hints[i],left+74,300,139,i==2);
    }
}
static void sound_draw(float half,float tall,int keys){
    sound_render(half,tall,keys,0,0,0);
}
#undef ST_GOLD
#undef ST_COAL
#undef ST_WHITE
#undef ST_SILVER
static void smb_about(float half,float tall,int keyboard,int open){
    if(!open){

        float x=half-106;
        smb_select_rect(x-93,tall-41,186,30,.075f,.075f,.08f,.96f);
        smb_select_rect(x-93,tall-41,3,30,1,.817f,.045f,1);
        st_key(keyboard?"Z":"RB",x-67,tall-26,34);
        r_label("SOUND TEST",x+19,tall-35,18,124);
        x=-half+86;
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
    r_label("SUPER MELEE 64    /    COMMUNITY EDITION    /    0.8.0 beta2",0,-177,24,750);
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
static int smb_title(SDL_Window* window,GLuint bg,GLuint atlas,SmbSelectAudio* audio,int test,int initial,SmbSelectCell* cells){
    static int played;
    int intro=!played,choice=!!initial,quit=0,about=0;
    float focus=choice;
    title_modes=0;int mode_latch=0;
    sound_config(0);
    if(getenv("SMB_SMOKE")&&getenv("SMB_R_AUDIO_CHECK")){
        int ok=0,total=0,intros=0,full=0,once=0;
        for(int j=34;j<LIB_COUNT;j++){
            if(library[j].group==6)continue;
            short* data=NULL;unsigned frames=0;
            if(j<MUSIC_COUNT){
                unsigned loop;
                data=smb_track_loop(library[j].file,&frames,&loop);
                if(loop==~0u)once++;else if(loop==0)full++;else if(loop<frames)intros++;
            }
            else {
                for(int k=0;k<library[j].id;k++){
                    SoundProfile* p=sound_profile(j,k);total++;
                    if(p&&p->seconds>0&&sound_caption(j,k)[0])ok++;
                    else fprintf(stderr,"LIBRARY FAIL %s %d\n",library[j].title,k);
                }
                continue;
            }
            if(data&&frames)ok++;else fprintf(stderr,"LIBRARY FAIL %s\n",library[j].file);
            total++;free(data);
        }
        fprintf(stderr,"LOOP TEST intro=%d full=%d once=%d\n",intros,full,once);
        fprintf(stderr,"LIBRARY TEST %d/%d\n",ok,total);
        setlist[16][34]=1;
    }
    sound_index_fighters(cells);
    GLuint portraits=smb_title_atlas();sound_art=portraits;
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
    SmbTitleHold hold={0};MenuHold sound_hold={0};float scroll_phase=0;
    int exiting=0,ready=0,stick_blocked=0;
    Uint32 presented=0,wipe_start=0;int wiping=0;
    Uint64 frequency=SDL_GetPerformanceFrequency();
    fprintf(stderr,"SMB TITLE open intro=%d portrait=%d wing=%d\n",intro,!!smb_title_sonic,!!smb_title_dragon);
    for(;;){
        Uint32 now=SDL_GetTicks();
        if(device&&!SDL_GameControllerGetAttached(device)){SDL_GameControllerClose(device);device=NULL;stick_blocked=0;keyboard=1;}
        if(!device){
            int n=smb_controller_choose(0);
            if(n>=0){device=SDL_GameControllerOpen(n);if(device)keyboard=0;}
        }
        int w,h;SDL_GL_GetDrawableSize(window,&w,&h);
        float wipe=wiping?(now-wipe_start)/300.f:0;
        if(wiping&&wipe>=1){
            wiping=0;
            if(!sound_room){sound_reset_session();SDL_ShowCursor(SDL_ENABLE);}
        }
        int previous_room=sound_room;
        SDL_Event e;int enter=0,old=choice;
        while(menu_event(&sound_hold,&e,sound_room?1:0,0,NULL)){
            if(e.type==SDL_QUIT){quit=1;break;}
            if(!test&&e.type==SDL_WINDOWEVENT){
                if(e.window.event==SDL_WINDOWEVENT_FOCUS_LOST){smb_css_away=1;hold.since=0;}
                if(e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED)smb_css_away=0;
            }
            // Drain intro events, including those queued during the last swap.
            if(wiping||previous_room!=sound_room||!ready||SDL_TICKS_PASSED(presented,e.common.timestamp)||out||test||smb_css_away||enter)continue;
            if(stick_blocked&&e.type==SDL_CONTROLLERAXISMOTION&&e.caxis.axis==SDL_CONTROLLER_AXIS_LEFTX){
                if(abs(e.caxis.value)<9000)stick_blocked=0;
                continue;
            }
            int keydown=e.type==SDL_KEYDOWN&&!e.key.repeat?e.key.keysym.scancode:0;
            int btn=e.type==SDL_CONTROLLERBUTTONDOWN?e.cbutton.button:-1;
            if(sound_room){
                if(keydown||btn>=0){keyboard=!!keydown;SDL_ShowCursor(SDL_DISABLE);sound_button(audio,keydown,btn);}
                else if(e.type==SDL_MOUSEWHEEL&&e.wheel.y){
                    sound_hold.due=0;keyboard=1;
                    sound_scroll(audio,e.wheel.direction==SDL_MOUSEWHEEL_FLIPPED?e.wheel.y:-e.wheel.y);
                }
                else if(e.type==SDL_MOUSEMOTION||e.type==SDL_MOUSEBUTTONDOWN){
                    int sw,sh;SDL_GetWindowSize(window,&sw,&sh);float unit=fminf(sw/960.f,sh/720.f);
                    int click=e.type==SDL_MOUSEBUTTONDOWN;
                    if(unit>0&&(!click||e.button.button==SDL_BUTTON_LEFT)){
                        keyboard=1;SDL_ShowCursor(SDL_DISABLE);
                        sound_point(audio,((click?e.button.x:e.motion.x)-sw*.5f)/unit,((click?e.button.y:e.motion.y)-sh*.5f)/unit,click);
                    }
                }
                continue;
            }
            int sound_click=0;
            if(e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT){
                int sw,sh;SDL_GetWindowSize(window,&sw,&sh);float unit=fminf(sw/960.f,sh/720.f);
                sound_click=sw-e.button.x>=13*unit&&sw-e.button.x<=199*unit&&sh-e.button.y>=11*unit&&sh-e.button.y<=41*unit;
                if(sound_click)keydown=SDL_SCANCODE_Z;
            }
            if(title_modes){
                int before=title_mode,step=0;
                if(keydown||btn>=0)keyboard=!!keydown;
                if(keydown==SDL_SCANCODE_ESCAPE||keydown==SDL_SCANCODE_BACKSPACE||keydown==SDL_SCANCODE_B||
                   btn==SDL_CONTROLLER_BUTTON_B||(e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_RIGHT)){
                    title_modes=0;stick_blocked=1;hold.since=0;smb_select_audio_play(audio,4);break;
                }
                if(keydown==SDL_SCANCODE_LEFT||keydown==SDL_SCANCODE_UP||btn==SDL_CONTROLLER_BUTTON_DPAD_LEFT||btn==SDL_CONTROLLER_BUTTON_DPAD_UP)step=-1;
                if(keydown==SDL_SCANCODE_RIGHT||keydown==SDL_SCANCODE_DOWN||btn==SDL_CONTROLLER_BUTTON_DPAD_RIGHT||btn==SDL_CONTROLLER_BUTTON_DPAD_DOWN)step=1;
                if(e.type==SDL_CONTROLLERAXISMOTION&&e.caxis.axis==SDL_CONTROLLER_AXIS_LEFTX){
                    int x=e.caxis.value;
                    if(abs(x)<9000)mode_latch=0;
                    if(abs(x)>16500&&mode_latch!=(x>0?1:-1)){keyboard=0;step=mode_latch=x>0?1:-1;}
                }
                if(e.type==SDL_MOUSEWHEEL&&e.wheel.y)step=e.wheel.y>0?-1:1;
                title_mode=(title_mode+step+3)%3;
                int clicked=e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT;
                if(clicked||e.type==SDL_MOUSEMOTION){
                    int hit=smb_title_hit(window,clicked?e.button.x:e.motion.x,clicked?e.button.y:e.motion.y,focus);
                    if(hit>=0){title_mode=hit;if(clicked)enter=1;}
                }
                if(before!=title_mode)smb_select_audio_play(audio,1);
                if(keydown==SDL_SCANCODE_RETURN||keydown==SDL_SCANCODE_KP_ENTER||keydown==SDL_SCANCODE_SPACE||
                   btn==SDL_CONTROLLER_BUTTON_START||btn==SDL_CONTROLLER_BUTTON_A)enter=1;
                continue;
            }
            if(!about&&(keydown==SDL_SCANCODE_Z||btn==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)){
                keyboard=!!keydown;sound_config(0);sound_hide_pointer();sound_pointer.blocked=0;sound_room=1;hold.since=0;SDL_ShowCursor(SDL_DISABLE);smb_select_audio_play(audio,3);continue;
            }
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
        if(previous_room!=sound_room){
            wiping=1;wipe_start=now;wipe=0;sound_hold.due=0;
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
        if(sound_room&&!wiping&&device&&!smb_css_away&&!out){
            float dx=smb_select_axis(SDL_GameControllerGetAxis(device,SDL_CONTROLLER_AXIS_LEFTX));
            float dy=smb_select_axis(SDL_GameControllerGetAxis(device,SDL_CONTROLLER_AXIS_LEFTY));
            if((dx||dy)&&!sound_pointer.blocked){keyboard=0;sound_hold.due=0;}
            float dt=fminf(.05f,(now-last)*.001f);
            sound_stick(audio,dx,dy,dt);
            float scroll=smb_select_axis(SDL_GameControllerGetAxis(device,SDL_CONTROLLER_AXIS_RIGHTY));
            if(scroll){keyboard=0;sound_hold.due=0;}
            sound_scroll_axis(audio,scroll,dt,&scroll_phase);
        }else scroll_phase=0;
        if(enter&&choice&&!title_modes&&!test){
            title_modes=1;title_mode=royale.mode<3?royale.mode:0;enter=0;
            int axis=device?SDL_GameControllerGetAxis(device,SDL_CONTROLLER_AXIS_LEFTX):0;
            mode_latch=axis>9000?1:axis< -9000?-1:0;
            for(int i=0;i<3;i++)title_mode_light[i]=i==title_mode;
            smb_select_audio_play(audio,3);
        }
        if(title_modes){
            for(int i=0;i<3;i++)title_mode_light[i]+=((i==title_mode)-title_mode_light[i])*(1-expf(-.016f*(now-last)));
            if(enter&&royale.mode!=title_mode){royale.mode=title_mode;royale.map=0;}
        }
        focus+=(choice-focus)*(1-expf(-.016f*(now-last)));last=now;
        float elapsed=(now-start)*.001f,t=elapsed+(intro?0:SMB_TITLE_SETTLED);
        int keys=prompt_device(device,keyboard);
        if(ready&&!out&&!sound_room&&(enter||(test&&elapsed>=(intro?3.4f:.65f)))){
            if(test){
                smb_title_draw(bg,portraits,t,0,w,h,keys,focus,0,0);r_snapshot("title",w,h);
                if(getenv("SMB_TITLE_GALLERY")){
                    float scale=fminf(w/960.f,h/720.f);
                    smb_title_draw(bg,portraits,7.5f,0,w,h,0,0,0,0);
                    smb_about(w/(2*scale),h/(2*scale),0,0);r_snapshot("home",w,h);
                    title_modes=1;title_mode_light[0]=1;
                    smb_title_draw(bg,portraits,7.5f,0,w,h,0,1,0,0);
                    smb_castle_text_face(rfont,"B    BACK",-w/(2*scale)+75,h/(2*scale)-36,18,1,1);
                    r_snapshot("modes",w,h);title_modes=0;
                    sound_draw(w/(2*scale),h/(2*scale),0);r_snapshot("sounds",w,h);
                    exit(0);
                }
                if(getenv("SMB_TITLE_TEST")){
                    smb_title_draw(bg,portraits,7.5f,0,w,h,keys,focus,.48f,0);r_snapshot("exitHold",w,h);
                    smb_title_draw(bg,portraits,7.5f,0,w,h,keys,1-focus,0,0);r_snapshot("titleNext",w,h);
                    float scale=fminf(w/960.f,h/720.f);
                    smb_about(w/(2*scale),h/(2*scale),keys,1);r_snapshot("about",w,h);
                    sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("library",w,h);
                    sound_input(audio,SDL_SCANCODE_DOWN,-1);
                    sound_input(audio,SDL_SCANCODE_TAB,-1);
                    sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("setlist",w,h);
                    sound_input(audio,SDL_SCANCODE_TAB,-1);
                    sound_stage=31;sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("adventureMix",w,h);
                    sound_input(audio,SDL_SCANCODE_TAB,-1);
                    sound_input(audio,SDL_SCANCODE_E,-1);
                    sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("meleeMusic",w,h);
                    sound_input(audio,SDL_SCANCODE_E,-1);
                    sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("victoryAudio",w,h);
                    sound_input(audio,SDL_SCANCODE_Q,-1);
                    sound_input(audio,SDL_SCANCODE_Q,-1);
                    for(int j=0;j<3;j++)sound_input(audio,SDL_SCANCODE_E,-1);
                    sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("fighterbank",w,h);
                    for(int j=4;j<=6;j++){
                        sound_input(audio,SDL_SCANCODE_E,-1);
                        sound_draw(w/(2*scale),h/(2*scale),keys);
                        r_snapshot(j==4?"announcer":j==5?"meleeItem":"sm64Item",w,h);
                    }
                    for(int item=1;item<10;item++){
                        char shot[24];snprintf(shot,sizeof shot,"effect%02d",item);
                        sound_input(audio,SDL_SCANCODE_DOWN,-1);
                        sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot(shot,w,h);
                    }
                    sound_tab=5;sound_row=MUSIC_COUNT;while(sound_row<LIB_COUNT-1&&library[sound_row].clips!=st_main)sound_row++;
                    sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("commonItems",w,h);
                    if(getenv("SMB_SOUND_NAV_TEST")){
                        int failures=0,covered=0;
                        StMotor motor={0};
                        st_spin(&motor,0,0);
                        if(st_spin(&motor,50,0)!=0)failures++;
                        st_spin(&motor,100,1);
                        if(motor.speed<=0||motor.speed>=1)failures++;
                        st_spin(&motor,200,1);st_spin(&motor,300,1);
                        float full=motor.angle;
                        st_spin(&motor,400,0);
                        if(motor.angle<=full||motor.speed<=0||motor.speed>=1)failures++;
                        st_spin(&motor,450,1);
                        if(motor.speed<=.69f)failures++;
                        for(int ms=500;ms<=900;ms+=50)st_spin(&motor,ms,0);
                        float stopped=motor.angle;
                        if(motor.speed!=0||st_spin(&motor,1000,0)!=stopped)failures++;
                        int firstDisc=-1,nextDisc=-1;
                        for(int j=0;j<MUSIC_COUNT;j++)if(library[j].group==1&&sound_stage_icon(library[j].file)<0){
                            if(firstDisc<0)firstDisc=j;else{nextDisc=j;break;}
                        }
                        if(nextDisc<0)failures++;
                        else{
                            st_update_rows(firstDisc,100);st_update_rows(firstDisc,200);
                            float held=st_rows[firstDisc].angle;
                            if(held<=0||st_rows[nextDisc].angle!=0)failures++;
                            st_update_rows(nextDisc,210);st_update_rows(nextDisc,310);
                            if(st_rows[firstDisc].angle!=held||st_rows[nextDisc].angle<=0)failures++;
                            for(int ms=410;ms<=810;ms+=100)st_update_rows(-1,ms);
                            if(st_owner!=-1||st_rows[firstDisc].angle!=held)failures++;
                            st_update_rows(0,910);
                            if(st_owner!=-1)failures++;
                        }
                        fprintf(stderr,"SMB VINYL ramp/coast failures=%d\n",failures);
                        sound_room=1;sound_category(3);
                        int falcon=sound_row;
                        sound_button(audio,0,SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
                        sound_button(audio,0,SDL_CONTROLLER_BUTTON_DPAD_DOWN);
                        sound_button(audio,SDL_SCANCODE_LEFT,-1);
                        int second=sound_row;
                        sound_button(audio,SDL_SCANCODE_UP,-1);
                        if(sound_clip_index()!=1||sound_choices[second]!=library[second].id-1)failures++;
                        for(int i=0;i<3;i++)sound_button(audio,SDL_SCANCODE_TAB,-1);
                        if(sound_row!=falcon||sound_clip_index()!=1)failures++;
                        sound_stick(audio,0,0,.016f);
                        sound_stick(audio,0,1,.05f);
                        if(!sound_pointer.visible||sound_row!=second||sound_clip_index()!=library[second].id-1)failures++;
                        sound_point(audio,434,56,0);
                        sound_button(audio,0,SDL_CONTROLLER_BUTTON_A);
                        if(sound_clip_index()!=0||sound_choices[falcon]!=1)failures++;
                        sound_point(audio,6,-189,1);
                        if(sound_top()!=falcon+9)failures++;
                        sound_button(audio,0,SDL_CONTROLLER_BUTTON_DPAD_UP);
                        if(sound_pointer.visible)failures++;
                        sound_point(audio,123,-232,1);
                        sound_button(audio,SDL_SCANCODE_DOWN,-1);
                        if(sound_tab!=4||library[sound_row].clips!=st_names)failures++;
                        for(int j=0;j<library[sound_row].id;j++){
                            int id=st_names[j].sample;
                            if(sound_model(sound_row,j)>=0?sound_trophies!=0:sound_fighter_rows[id]>=0)covered++;
                            char filename[24];snprintf(filename,sizeof filename,"call%02d",id);
                            sound_choices[sound_row]=j;
                            sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot(filename,w,h);
                        }
                        sound_button(audio,0,SDL_CONTROLLER_BUTTON_BACK);
                        for(int j=0;j<LIB_COUNT;j++)if(sound_choices[j])failures++;
                        sound_button(audio,SDL_SCANCODE_Q,-1);
                        for(int j=0;j<32;j++){
                            char filename[24];snprintf(filename,sizeof filename,"fighter%02d",j);
                            sound_row=falcon+j;
                            sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot(filename,w,h);
                        }
                        sound_row=falcon+20;
                        for(int j=1;j<=2;j++){
                            sound_choices[sound_row]=j;
                            sound_draw(w/(2*scale),h/(2*scale),keys);
                            r_snapshot(j==1?"master":"crazy",w,h);
                        }
                        sound_last_row[5]=0;sound_category(5);
                        for(int j=0;j<35;j++){
                            if(library[sound_row].group!=5||strcmp(library[sound_row].title,r_item_name[j]))failures++;
                            if(j==11||j==34){
                                sound_draw(w/(2*scale),h/(2*scale),keys);
                                r_snapshot(j==11?"batBank":"ballBank",w,h);
                            }
                            sound_row++;
                        }
                        sound_last_row[6]=0;sound_category(6);
                        for(int j=0;j<10;j++){
                            sound_draw(w/(2*scale),h/(2*scale),keys);
                            char tag[32];snprintf(tag,sizeof tag,"native%d",j);r_snapshot(tag,w,h);
                            if(j<9)sound_row++;
                        }
                        sound_category(1);
                        int first=sound_row;
                        sound_draw(w/(2*scale),h/(2*scale),keys);
                        sound_wipe(w/(2*scale),h/(2*scale),.73f,1);r_snapshot("wipe",w,h);
                        for(int i=first;i<LIB_COUNT&&library[i].group==1;i++){
                            if(!strcmp(library[i].file,"castle")){
                                sound_row=i;sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("longStage",w,h);
                            }
                            if(!strcmp(library[i].file,"corneria")){
                                sound_row=i;sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("corneria",w,h);
                                if(sound_stage_icon(library[i].file)!=8)failures++;
                            }
                        }
                        sound_page=1;sound_pointer.hot=ST_MODE+2;
                        sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("mixHelp",w,h);
                        sound_page=0;sound_pointer.hot=0;
                        sound_row=first+1;
                        sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("recordList",w,h);
                        int previousOverride=preview_override;
                        if(audio->device)SDL_LockAudioDevice(audio->device);
                        preview_override=1;
                        if(audio->device)SDL_UnlockAudioDevice(audio->device);
                        sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("meterStopped",w,h);
                        if(audio->device)SDL_LockAudioDevice(audio->device);
                        preview_override=previousOverride;
                        if(audio->device)SDL_UnlockAudioDevice(audio->device);
                        smb_select_rect(-480,-360,960,720,.16f,.16f,.17f,1);
                        for(int j=0;j<3;j++){
                            float r=(float[]){66,97,144}[j];
                            st_vinyl(-300+j*300,0,r,1.4f*j);
                            st_vinyl(-300+j*300,220,r*.14f,1.4f*j);
                        }
                        r_snapshot("discScales",w,h);
                        sound_row=first;
                        sound_point(audio,76,56,1);
                        if(sound_row<=first||library[sound_row].group!=1)failures++;
                        sound_button(audio,0,SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
                        if(sound_row!=first)failures++;
                        sound_point(audio,434,56,1);
                        if(sound_row!=first+1)failures++;
                        sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("trackstep",w,h);
                        float phase=0;
                        for(int j=0;j<30;j++)sound_scroll_axis(audio,.3f,1.f/60,&phase);
                        int slow=sound_top()-first;
                        sound_scroll(audio,-100);
                        for(int j=0;j<30;j++)sound_scroll_axis(audio,1,1.f/60,&phase);
                        if(slow<1||sound_top()-first<=slow)failures++;
                        sound_scroll(audio,-100);
                        sound_category(3);
                        sound_mouse_top=-1;
                        sound_row=falcon;
                        sound_choices[falcon]=5;
                        sound_play(audio);
                        sound_draw(w/(2*scale),h/(2*scale),keys);r_snapshot("longname",w,h);
                        sound_stop(audio,1);
                        sound_choices[falcon]=0;
                        sound_point(audio,436,55,1);
                        sound_draw(w/(2*scale),h/(2*scale),keys);
                        smb_select_hand(atlas,sound_pointer.x,sound_pointer.y,1,-1);r_snapshot("glove",w,h);
                        sound_button(audio,SDL_SCANCODE_C,-1);
                        if(sound_clip_index()!=0)failures++;
                        sound_button(audio,SDL_SCANCODE_RIGHT,-1);
                        sound_button(audio,SDL_SCANCODE_ESCAPE,-1);
                        sound_reset_session();
                        for(int j=0;j<6;j++){
                            static const int picks[]={0,2,2,4,4,4},times[]={100,120,180,190,260,340};
                            sound_row=picks[j];
                            sound_render(w/(2*scale),h/(2*scale),keys,w,h,times[j]);
                            char tag[24];snprintf(tag,sizeof tag,"fade%d",j);r_snapshot(tag,w,h);
                        }
                        sound_reset_session();
                        if(sound_room||sound_choices[falcon]||covered!=39)failures++;
                        fprintf(stderr,"SMB SOUND NAV portraits=%d/39 failures=%d gl_error=%d\n",covered,failures,glGetError());
                    }
                    sound_row=sound_tab=0;
                }
            }
            if(audio->device){
                SDL_LockAudioDevice(audio->device);audio->skip_call=1;SDL_UnlockAudioDevice(audio->device);
            }
            out=now;smb_select_audio_play(audio,audio->clip[5]?5:3);
        }
        float leave=out&&!exiting?fminf(1,(now-out)/450.f):0;
        float shutdown=exiting?fminf(1,(now-out)/(float)SMB_TITLE_EXIT_MS):0;
        int draw_sound=wiping&&wipe<.5f?!sound_room:sound_room;
        if(draw_sound&&!out){
            float scale=fminf(w/960.f,h/720.f),half=w/(2*scale),tall=h/(2*scale);
            glViewport(0,0,w,h);glMatrixMode(GL_PROJECTION);glLoadIdentity();
            glOrtho(-half,half,tall,-tall,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
            glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glDisable(GL_SCISSOR_TEST);
            glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            sound_render(half,tall,keys,w,h,now);
            if(sound_pointer.visible&&!smb_css_away)smb_select_hand(atlas,sound_pointer.x,sound_pointer.y,1,-1);
        }else smb_title_draw(bg,portraits,t,leave,w,h,keys,focus,progress,shutdown);
        if(!draw_sound&&!out&&(about||(t>=SMB_TITLE_SETTLED&&!hold.since))){
            float scale=fminf(w/960.f,h/720.f);
            if(!title_modes)smb_about(w/(2*scale),h/(2*scale),keys,about);
            else smb_castle_text_face(rfont,keys?"ESC    BACK":"B    BACK",-w/(2*scale)+75,h/(2*scale)-36,18,1,1);
        }
        if(wiping){
            float scale=fminf(w/960.f,h/720.f);
            sound_wipe(w/(2*scale),h/(2*scale),wipe,sound_room);
        }
        SDL_GL_SwapWindow(window);
        if(!ready&&t>=SMB_TITLE_SETTLED){
            presented=SDL_GetTicks();
            stick_blocked=device&&abs(SDL_GameControllerGetAxis(device,SDL_CONTROLLER_AXIS_LEFTX))>=9000;
            ready=1;
            if(test)fprintf(stderr,"SMB TITLE ready elapsed=%.3f choice=%d\n",elapsed,choice);
        }
        if(shutdown>=1){quit=1;break;}
        if(leave>=1)break;
        Uint32 frame=SDL_GetTicks()-now;
        if(frame<16)SDL_Delay(16-frame);
    }
    sound_reset_session();sound_hide_pointer();
    if(preview_override){
        sound_stop(audio,0);
        if(audio->device){SDL_LockAudioDevice(audio->device);audio->music_pos=0;SDL_UnlockAudioDevice(audio->device);}
    }
    if(device)SDL_GameControllerClose(device);
    sound_art=0;if(portraits)glDeleteTextures(1,&portraits);
    if(smb_title_type){glDeleteTextures(1,&smb_title_type);smb_title_type=0;}
    if(smb_title_dragon){glDeleteTextures(1,&smb_title_dragon);smb_title_dragon=0;}
    if(smb_title_sonic){glDeleteTextures(1,&smb_title_sonic);smb_title_sonic=0;}
    if(quit)return 0;
    SDL_SetRelativeMouseMode(smb_css_away?SDL_FALSE:SDL_TRUE);
    SDL_ShowCursor(smb_css_away?SDL_ENABLE:SDL_DISABLE);
    setenv("SMB_TITLE_STARTED","1",1);
    smb_css_fade_in=1;
    fprintf(stderr,"SMB TITLE start gl_error=%u route=%d\n",(unsigned)glGetError(),choice);
    title_modes=0;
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
static void stamina_step(int cap,int delta,SmbSelectAudio* audio){
    unsigned* value=cap?&r_cap_hp:&r_start_hp;
    int lo=cap?(int)r_start_hp:1;
    int next=(int)*value+delta;
    *value=next>999?lo:next<lo?999:next;
    if(r_cap_hp<r_start_hp)r_cap_hp=r_start_hp;
    stamina_preferences(1);smb_select_audio_play(audio,1);
}
static int r_match_hit(float x,float y){
    for(int i=0;i<9;i++)if(smb_select_inside(x,y,164,141+i*53,632,49))return i;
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
    char cpu[12],stocks[12],hp[12],cap[12];snprintf(hp,12,"%u",r_start_hp);snprintf(cap,12,"%u",r_cap_hp);
    snprintf(cpu,sizeof cpu,"%u",royale.level);
    snprintf(stocks,sizeof stocks,"%u",royale.stocks);
    const char* label[]={"MODE","ITEM SWITCH","CPU LEVEL","RANDOM CPUS","STOCKS","TIME","START HP","HEALING CAP","BACK"};
    const char* value[]={r_style[royale.mode],royale.items?r_presets[royale.preset]:"OFF",cpu,"SHUFFLE",stocks,duration,hp,cap};
    for(int i=0;i<=8;i++){
        int y=141+53*i;
        ui_panel(i==0?1+royale.mode:i==8?U_WINE:U_NAVY,164,y,632,49,row==i,row==i);
        ui_key(i==8?(keys?"ESC":"B"):i==4?(keys?"TAB":"X"):shortcuts[i],222,y+29,76);
        if(i==8){r_label("BACK",480,y+14,30,210);ui_key(setup_key,738,y+29,76);continue;}
        r_label(label[i],374,y+16,26,192);
        smb_select_rect(482,y+10,1,38,.67f,.83f,1,.34f);
        r_label(value[i],637,y+13,31,263);
        if(i==3)ui_dice(530,y+29);
    }
}
static int r_lobby(SDL_Window* window,SmbSelectCell* cells,GLuint bg,GLuint atlas,GLuint portraits,int runtime,SmbSelectAudio* audio,int trigger_latch[2],int* keys,
                   SmbLocalBoard* adventure,Uint64* cursor_clock){
    MenuHold lobby_hold={0};int match=0,option=0,match_mouse=0,match_move=0;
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
    int check_rules=test_pad&&getenv("SMB_R_RULES")&&!getenv("SMB_R_SETUP_TEST");
    int nav=test_pad&&getenv("SMB_R_NAV")?atoi(getenv("SMB_R_NAV")):0;
    int check_setup=test_pad&&getenv("SMB_R_SETUP_TEST");
    if(test_pad&&getenv("SMB_R_AUDIO_CHECK")){
        unsigned oldhp=r_start_hp,oldcap=r_cap_hp;
        r_start_hp=r_cap_hp=998;
        stamina_step(0,1,audio);if(r_start_hp!=999||r_cap_hp!=999)exit(2);
        stamina_step(0,1,audio);if(r_start_hp!=1||r_cap_hp!=999)exit(2);
        stamina_step(1,1,audio);if(r_cap_hp!=1)exit(2);
        r_start_hp=oldhp;r_cap_hp=oldcap;
        fprintf(stderr,"SMB STAMINA bounds and wrap passed\n");
    }
    int setup_row=-1,stick_dir=0;
    unsigned initial_mode=royale.mode,initial_level=royale.level,initial_stocks=royale.stocks,initial_timer=royale.timer_option;
    Uint32 next_move=0;
    /* Draw and hit-test the same row. Stage cards leave room for a
     * taller header and longer keyboard binding labels. */
    int time_latch=0,form_latch=0,focus_latch=0;
    const char* timer_test=test_pad?getenv("SMB_R_TIMER_TEST"):NULL;
    int row_x[2][8]={{40,321,0,0,0,0},{0}};
    int row_w[2][8]={{270,599,0,0,0,0},{0}};
    const int row_y[2][8]={{83,83,83,83,83,83},{137,205,273,87,341,409,477,545}};
    const int row_h[2][8]={{34,34,34,34,34,34},{68,68,68,46,68,68,68,68}};
    while(!confirm){
        int w,h,ww,wh;SDL_GL_GetDrawableSize(window,&w,&h);SDL_GetWindowSize(window,&ww,&wh);
        if(w<1||h<1||ww<1||wh<1){SDL_Delay(10);continue;}
        float scale=fminf(ww/960.f,wh/720.f),ex=.5f*(ww/scale-960),ey=.5f*(wh/scale-720);
        RStageLayout layout=r_stage_layout(ex);
        for(int i=0;i<8;i++){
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
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_DPAD_RIGHT,ticks==5);
                SDL_JoystickSetVirtualButton(test_pad,SDL_CONTROLLER_BUTTON_DPAD_LEFT,ticks==6);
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
        SDL_Event e;while(match_move||menu_event(&lobby_hold,&e,test||rules||stats.open?0:panel?6:match?5:page?4:3,
                panel?(cell==R_PRESET||cell==R_FREQUENCY):match?(option!=1&&option!=3&&option!=8):page&&setup_row>=0&&setup_row!=1,bindings.action)){
            if(!match_move&&lobby_hold.again&&e.type==SDL_CONTROLLERAXISMOTION){
                if(e.caxis.axis==SDL_CONTROLLER_AXIS_TRIGGERLEFT)trigger_latch[0]=0;
                if(e.caxis.axis==SDL_CONTROLLER_AXIS_RIGHTY)time_latch=0;
            }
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
            if(!panel&&!rules&&!stats.open&&(match||page)&&e.type==SDL_KEYDOWN&&!e.key.repeat&&
               (e.key.keysym.scancode==SDL_SCANCODE_H||e.key.keysym.scancode==SDL_SCANCODE_J)){
                int cap=e.key.keysym.scancode==SDL_SCANCODE_J;
                if(match)option=6+cap;else setup_row=5+cap;
                stamina_step(cap,(SDL_GetModState()&KMOD_SHIFT)?10:1,audio);continue;
            }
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
                    if(dy){option=(option+9+dy)%9;smb_select_audio_play(audio,1);continue;}
                    int dir=(k==SDL_SCANCODE_RIGHT||b==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)-
                            (k==SDL_SCANCODE_LEFT||b==SDL_CONTROLLER_BUTTON_DPAD_LEFT);
                    if(setup||b==SDL_CONTROLLER_BUTTON_B||k==SDL_SCANCODE_ESCAPE||
                       k==SDL_SCANCODE_BACKSPACE||k==SDL_SCANCODE_B||((accept||click)&&option==8)){
                        match=0;pointer=0;stick_dir=0;smb_select_audio_play(audio,4);continue;
                    }
                    if(k==SDL_SCANCODE_M||b==SDL_CONTROLLER_BUTTON_LEFTSHOULDER)option=0;
                    else if(k==SDL_SCANCODE_I||b==SDL_CONTROLLER_BUTTON_BACK)option=1;
                    else if(key==1||trigger==0)option=2;
                    else if(key==2||trigger==1||k==SDL_SCANCODE_Y||b==SDL_CONTROLLER_BUTTON_Y)option=3;
                    else if(k==SDL_SCANCODE_TAB||b==SDL_CONTROLLER_BUTTON_X)option=4;
                    else if(!accept&&!click&&(!dir||option==8))continue;
                    if(lobby_hold.again&&option==3)continue;
                    if(dir<0)step=-1;
                    if(option==6||option==7){
                        stamina_step(option==7,(dir<0?-1:1)*((SDL_GetModState()&KMOD_SHIFT)?10:1),audio);continue;
                    }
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
                if(click&&smb_select_inside(leader->x,leader->y,row_x[1][6],477,row_w[1][6],136)){
                    stamina_step(leader->y>=545,1,audio);continue;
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
                r_switch_event(e,audio,scale,ex,ey,&panel,&cell,&item_pointer,&item_x,&item_y,0);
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
                    case 6:case 7:stamina_step(r_setup_rows[setup_row]==7,1,audio);continue;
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
            int route=smb_title(window,bg,atlas,audio,!!test,1,cells);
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
        const char* shortcuts[]={keyboard?"M":"LB",keyboard?"I":"VIEW",keyboard?bindings.label[0]:"LT",keyboard?bindings.label[1]:"RT",keyboard?"TAB":"RB",keyboard?"T+ G-":"RS +/-",keyboard?"H":"A",keyboard?"J":"A"};
        const char* setup_key=keyboard?"F3":"RB";
        char duration[16]="UNLIMITED";
        if(r_limit_ticks())snprintf(duration,sizeof duration,"%u:00",r_limit_ticks()/1800);
        if(page)r_setup_header(layout);
        for(int i=0;i<(page?8:2);i++){
            int x=row_x[page][i],bw=row_w[page][i],y=row_y[page][i],bh=row_h[page][i];
            int hover=page&&setup_row>=0?(!panel&&!rules&&i==r_setup_rows[setup_row]):
                hoverable&&smb_select_inside(leader->x,leader->y,x,y,bw,bh);
            int palette[]={1+royale.mode,U_TIDE,U_NAVY,U_WINE,U_NAVY,U_TIDE};
            if(!page)ui_panel(palette[i],x,y,bw,bh,i==0||(i==1&&royale.items),hover);
            float mid=y+bh*.5f;
            const char* action[]={"MODE","ITEMS","CPU LEVEL","RANDOM","STOCKS","TIME","START HP","HEALING CAP"};
            char number[12];snprintf(number,sizeof number,"%u",i==2?royale.level:i==6?r_start_hp:i==7?r_cap_hp:royale.stocks);
            const char* value[]={r_style[royale.mode],royale.items?r_presets[royale.preset]:"OFF",number,page?"MAP":"CPUS",number,duration,number,number};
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
            if(check_rules&&ticks==6){
                r_snapshot("rules",w,h);
                glPushMatrix();glTranslatef(480,360,0);sound_draw(480+ex,360+ey,1);glPopMatrix();
                r_snapshot("sound",w,h);
            }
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
        unsigned now=SDL_GetTicks();
        int sparkle=!d->expiry&&d->collected_until&&(int)(d->collected_until-now)>0;
        if((!d->expiry&&!sparkle)||(!royale.mode&&hypotf(d->xyz[0]-focus[0],d->xyz[2]-focus[2])>85)||!r_project(d->xyz,6+sinf((live?royale.tick:SDL_GetTicks()*.03f)*.13333f),&x,&y,width,720))continue;
        if(sparkle){
            float t=1-(d->collected_until-now)/410.f;
            for(int j=0;j<7;j++){
                float a=j*6.2831853f/7,r=8+21*t;
                float s=(3+(j&1)*2)*sinf(t*3.14159265f);
                glPushMatrix();glTranslatef(x+cosf(a)*r,y+sinf(a)*r-14*t,0);
                glRotatef(28*t,0,0,1);
                for(int axis=0;axis<2;axis++){
                    smb_select_rect(-s,-s*.18f,2*s,s*.36f,1,1,.68f,.95f*(1-t));
                    glRotatef(90,0,0,1);
                }
                glPopMatrix();
            }
            continue;
        }
        r_loot(x,y,d->type);
        if(d->denied_until&&(int)(d->denied_until-now)>0){
            float t=1-(d->denied_until-now)/520.f;
            float alpha=fminf(1,(1-t)*2);
            float pulse=sinf(fminf(1,t*2)*3.14159265f);
            r_circle(x,y,16+11*t,0,1,.76f,.24f,.72f*(1-t)*(1-t));
            glPushMatrix();glTranslatef(x+12,y-12,0);
            glScalef(1+.16f*pulse,1+.16f*pulse,1);
            r_circle(0,0,10,1,.06f,.035f,.075f,.95f*alpha);
            r_circle(0,0,7,0,1,.77f,.25f,alpha);
            glRotatef(-45,0,0,1);
            smb_select_rect(-7,-1.3f,14,2.6f,1,.77f,.25f,alpha);
            glPopMatrix();
        }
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
    snprintf(label,sizeof label,"%s     /     %u STOCK%s     /     %u HP",roster,royale.stocks,royale.stocks==1?"":"S",r_start_hp);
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
extern int smb_host_pause_overlay(void);
int smb_pause_family(void){
    SDL_GameController* pad=royale_controller(0);
    if(!pad)for(int j=0;j<SDL_NumJoysticks();j++){
        pad=SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(j));if(pad)break;
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_PROMPT_TEST"))return atoi(getenv("SMB_PROMPT_TEST"));
    return prompt_family(pad);
}
static void pause_bindings(float width){
    int family=smb_pause_family();
    if(family==1)return;
    float start=width-348;
    const char* ps[]={"R1","L2","R2","X","OPT"};
    const char* kb[]={"Z","LSH","RSH","J","ENT"};
    for(int j=0;j<5;j++){
        float x=start+(j?108+57*(j-1):42),w=j?39:63;
        if(j>1)r_label("+",x-29,643,19,16);
        smb_select_round_gradient(x-w/2,637,w,29,j==3?14:10,j==0?.2f:j==3?.015f:.58f,j==0?.22f:j==3?.5f:.6f,j==0?.72f:j==3?.24f:.65f);
        r_label(family==2?ps[j]:kb[j],x,643,17,w-3);
    }
    for(int j=0;j<2;j++){
        float x=start+(j?86:0),w=j?214:81;
        smb_select_rect(x,667,w,21,.81f,.83f,.88f,1);
        smb_select_rect(x+2,668,w-4,18,.055f,.06f,.1f,1);
        r_label(j?"RESET":"MENU",x+w/2,668,16,w-5);
    }
}

static void r_draw(void){
    int paused=smb_host_pause_active();
    int live=royale.state>=R_INTRO&&royale.state<=R_END;
    if(!live&&!royale_adventure_items&&!paused)return;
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
    if(!live){if(smb_host_pause_overlay())pause_bindings(width);smb_gl_menu_end();return;}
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
    if(!paused){smb_select_rect(width-269,13,255,37,.02f,.036f,.09f,.91f);
    snprintf(s,sizeof s,"%d LEFT    /    F2   OR   BACK + START",count);
    r_label(s,width-141,24,16,242);}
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
            r_bar(r_team(i),x+6,695,(cw-16)*fminf(1,p->hp/r_start_hp),6,1);
            if(p->hp>r_start_hp)smb_select_rect(x+6,695,(cw-16)*(p->hp-r_start_hp)/fmaxf(1,r_cap_hp-r_start_hp),6,.32f,1,.71f,1);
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
    if(paused&&live&&smb_host_pause_overlay()){
        smb_host_render_hud_at(w,h);
        glViewport(0,0,w,h);glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,width,720,0,-1,1);
        glMatrixMode(GL_MODELVIEW);glLoadIdentity();
        pause_bindings(width);
        ui_panel(U_NAVY,width-177,12,163,41,1,0);
        char pause_title[32];snprintf(pause_title,sizeof pause_title,"P%u   PAUSE",royale.prompt_port+1);
        r_label(pause_title,width-96,20,23,147);
    }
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
            if(captured++==2)r_snapshot("paused",w,h);
            if(captured==18)r_snapshot("tracked",w,h);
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
