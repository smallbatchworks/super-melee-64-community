#ifndef SMB_CHARACTER_SELECT_INC
#define SMB_CHARACTER_SELECT_INC
/* One SM64 window, local-disc Melee CSS artwork, keyboard/mouse/controller. */
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
void smb_host_boot(void);
void smb_record_set_wanted(int);
int smb_record_wanted(void);
#ifdef __APPLE__
void smb_record_menu_update(void);
#endif
#include "fs/fs.h"
#include "sm64_stage_starts.inc"
#include "configfile.h"
#include "cliopts.h"
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(path,mode) _mkdir(path)
#include "sm64_platform.h"
#endif
#include "sm64_cpu_settings.inc"
static int smb_select_can_continue(void) {
    const char* profile=getenv("SMB_PROFILE_CONTINUE");
    if(!profile||!*profile)return 0;
    char save[SYS_MAX_PATH];
    int length=snprintf(save,sizeof save,"%s/%s",profile,SAVE_FILENAME);
    struct stat status;
    return length>0&&(size_t)length<sizeof save&&!stat(save,&status)&&
           S_ISREG(status.st_mode)&&status.st_size>0;
}

static void smb_select_save_mode(int mode) {
    int stage=getenv("SMB_START_STAGE")?atoi(getenv("SMB_START_STAGE")):-1;
    if(stage>=0&&stage<27) {
        /* Never mix a recording route's earned progress with the 120-star
         * sandbox or a normal adventure save. Each course resumes its stars. */
        char root[SYS_MAX_PATH],path[SYS_MAX_PATH];
        snprintf(root,sizeof root,"%s",getenv("SMB_PROFILE_RECOMMENDED")?:fs_writepath);
        mkdir(root,0755);snprintf(path,sizeof path,"%s/stage-%02d",root,stage);
        mkdir(path,0755);snprintf(fs_writepath,SYS_MAX_PATH,"%s",path);
        setenv("SMB_SAVE_MODE","recommended",1);unsetenv("SMB_ALL_STARS");
        configSkipIntro=true;gCLIOpts.SkipIntro=1;
        fprintf(stderr,"SMB SAVE PROFILE mode=recommended stage=%d path=%s\n",stage,fs_writepath);
        return;
    }
    const char* names[]={"unlocked","continue","new"};
    const char* keys[]={"SMB_PROFILE_UNLOCKED","SMB_PROFILE_CONTINUE","SMB_PROFILE_NEW"};
    const char* path=getenv(keys[mode]);char fresh_path[SYS_MAX_PATH];
    if(mode==2&&path) {
        char save[SYS_MAX_PATH];snprintf(save,sizeof save,"%s/sm64_save_file.bin",path);FILE* existing=fopen(save,"rb");
        if(existing){fclose(existing);snprintf(fresh_path,sizeof fresh_path,"%s/new-%llu",path,(unsigned long long)SDL_GetPerformanceCounter());path=fresh_path;}
    }
    if(path){mkdir(path,0755);snprintf(fs_writepath,SYS_MAX_PATH,"%s",path);}
    setenv("SMB_SAVE_MODE",names[mode],1);
    if(mode){unsetenv("SMB_ALL_STARS");configSkipIntro=false;gCLIOpts.SkipIntro=0;}
    else {if(!getenv("SMB_SMOKE")||getenv("SMB_ALL_STARS"))setenv("SMB_ALL_STARS","1",1);configSkipIntro=true;gCLIOpts.SkipIntro=1;}
    if(mode==2&&!getenv("SMB_SMOKE")&&getenv("SMB_PLAYTHROUGH_LATEST")) {
        FILE* latest=fopen(getenv("SMB_PLAYTHROUGH_LATEST"),"w");if(latest){fprintf(latest,"%s\n",fs_writepath);fclose(latest);}
    }
    fprintf(stderr,"SMB SAVE PROFILE mode=%s path=%s\n",names[mode],fs_writepath);
}
typedef struct {unsigned character,x,y,w,h,kind,costumes;char name[24];} SmbSelectCell;
static void smb_select_rect(float x,float y,float w,float h,float r,float g,float b,float a) {
    glDisable(GL_TEXTURE_2D);glColor4f(r,g,b,a);glBegin(GL_QUADS);
    glVertex2f(x,y);glVertex2f(x+w,y);glVertex2f(x+w,y+h);glVertex2f(x,y+h);glEnd();
}
static void smb_select_sprite(GLuint tex,float x,float y,float w,float h,float sx,float sy,float sw,float sh,float tw,float th) {
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,tex);glColor4f(1,1,1,1);glBegin(GL_QUADS);
    glTexCoord2f(sx/tw,sy/th);glVertex2f(x,y);glTexCoord2f((sx+sw)/tw,sy/th);glVertex2f(x+w,y);
    glTexCoord2f((sx+sw)/tw,(sy+sh)/th);glVertex2f(x+w,y+h);glTexCoord2f(sx/tw,(sy+sh)/th);glVertex2f(x,y+h);glEnd();
}
/* Sample from the first to the last texel center of one portrait. The atlas
 * has no padding, so sampling a tile boundary mixes in a neighboring fighter. */
static void smb_select_portrait(GLuint tex,float x,float y,float w,float h,unsigned outfit,unsigned row) {
    smb_select_sprite(tex,x,y,w,h,outfit*136+.5f,row*188+.5f,135,187,952,6204);
}
static GLuint smb_select_texture(unsigned w,unsigned h,FILE* file) {
    unsigned char* pixels=malloc((size_t)w*h*4);if(!pixels||fread(pixels,4,(size_t)w*h,file)!=(size_t)w*h)exit(2);
    GLuint tex;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);free(pixels);return tex;
}
/* Original Super Melee 64 chrome: cut corners, warm metal and ink panels. */
static void smb_select_round_path(float points[36][2],float x,float y,float w,float h,float radius) {
    float r=fmaxf(0,fminf(radius,fminf(w,h)*.5f));
    const float cx[]={x+r,x+w-r,x+w-r,x+r},cy[]={y+r,y+r,y+h-r,y+h-r};
    for(int corner=0;corner<4;corner++)for(int step=0;step<=8;step++){
        float angle=(corner+2)*1.57079632679f+step*(1.57079632679f/8);
        points[corner*9+step][0]=cx[corner]+cosf(angle)*r;points[corner*9+step][1]=cy[corner]+sinf(angle)*r;
    }
}
static void smb_select_round_gradient(float x,float y,float w,float h,float radius,float red,float green,float blue) {
    float points[36][2];smb_select_round_path(points,x,y,w,h,radius);
    glDisable(GL_TEXTURE_2D);glBegin(GL_TRIANGLE_FAN);glColor4f(red*.72f,green*.74f,blue*.8f,1);glVertex2f(x+w*.5f,y+h*.5f);
    for(int i=0;i<=36;i++){
        float* p=points[i%36],shade=1-.45f*(p[1]-y)/h;
        glColor4f(red*shade,green*shade,blue*shade,1);glVertex2f(p[0],p[1]);
    }glEnd();
}
static void smb_select_hover(float mx,float my,float x,float y,float w,float h,float radius,float alpha) {
    if(mx<x||mx>=x+w||my<y||my>=y+h)return;
    float p[36][2];smb_select_round_path(p,x,y,w,h,radius);
    glDisable(GL_TEXTURE_2D);glColor4f(1,1,1,alpha);glBegin(GL_TRIANGLE_FAN);glVertex2f(x+w*.5f,y+h*.5f);
    for(int i=0;i<=36;i++)glVertex2fv(p[i%36]);glEnd();
}
static void smb_select_ui(GLuint ui,float x,float y,float w,float h,float sx,float sy) {
    /* Half a physical texel inset keeps bilinear filtering inside this tile. */
    smb_select_sprite(ui,x,y,w,h,sx+.25f,sy+.25f,w-.5f,h-.5f,1024,2048);
}
/* The shared cell remembers its form independently for each token. Resolve
 * that preference only on this cell, never on the next fighter hovered. */
enum { SMB_ZELDA_CELL=19, SMB_SHEIK_ROW=32 };
static int smb_select_row(int cell,int sheik) {
    return cell==SMB_ZELDA_CELL&&sheik?SMB_SHEIK_ROW:cell;
}
static void smb_select_pick(int* pick,int cell,int* costume,int* form_costume) {
    if(*pick==cell)return;
    if(costume){
        if(*pick==SMB_ZELDA_CELL)*form_costume=*costume;
        *costume=cell==SMB_ZELDA_CELL?*form_costume:0;
    }
    *pick=cell;
}
static void smb_select_named(SmbSelectCell* cells,const char* name,int* pick,int* sheik) {
    if(!name)return;
    if(!strcmp(name,"sheik")){*pick=SMB_ZELDA_CELL;*sheik=1;return;}
    for(int i=0;i<32;i++)if(!strcmp(cells[i].name,name)){*pick=i;*sheik=0;return;}
}
int smb_host_change_menu_ready(void);
void smb_host_change_menu_request(void);void smb_host_change_menu_closed(void);
int smb_host_change_character(unsigned,unsigned,const char*);
int smb_host_spawn_enemy(unsigned,unsigned,unsigned);
void smb_gl_menu_begin(void);void smb_gl_menu_end(void);
static void smb_select_costume(int* costume,unsigned count,int direction) {
    if(count)*costume=(*costume+(direction>0?1:(int)count-1))%count;
}

/* The artwork keeps one uniform scale. The surrounding canvas expands to
 * every display ratio, rather than leaving cleared black letterbox regions. */
static unsigned smb_select_emblem_clip(float src[196][2],unsigned n,float dst[196][2],int axis,float edge,int side) {
    unsigned out=0;if(!n)return 0;
    for(unsigned i=0;i<n;i++) {
        float* a=src[(i+n-1)%n];float* b=src[i];
        int ai=side*(a[axis]-edge)>=0,bi=side*(b[axis]-edge)>=0;
        if(ai!=bi){float t=(edge-a[axis])/(b[axis]-a[axis]);dst[out][0]=a[0]+t*(b[0]-a[0]);dst[out++][1]=a[1]+t*(b[1]-a[1]);}
        if(bi){dst[out][0]=b[0];dst[out++][1]=b[1];}
    }
    return out;
}
static void smb_select_emblem(float cx,float cy,float radius) {
    /* Reference proportions: wide divider left of center, thinner divider
     * below center. Four clipped disc sections, never a centered plus sign. */
    float a[196][2],b[196][2],c[196][2];
    for(int quadrant=0;quadrant<4;quadrant++) {
        for(int i=0;i<192;i++){float t=i*6.28318530718f/192;a[i][0]=cx+radius*cosf(t);a[i][1]=cy+radius*sinf(t);}
        int right=quadrant&1,bottom=quadrant&2;
        float vx=cx+radius*(-.42f+(right?.25f:-.25f));
        float hy=cy+radius*(.34f+(bottom?.09f:-.09f));
        unsigned n=smb_select_emblem_clip(a,192,b,0,vx,right?1:-1);
        n=smb_select_emblem_clip(b,n,c,1,hy,bottom?1:-1);
        glBegin(GL_POLYGON);for(unsigned i=0;i<n;i++)glVertex2f(c[i][0],c[i][1]);glEnd();
    }
}
/* The glove and its hit targets share a 960x720 canvas, expanded at wide ratios. */
static void smb_select_backdrop(float ex,float ey) {
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUAD_STRIP);
    float ys[]={-ey,0,250,470,720,720+ey};
    float rgb[][3]={{7,10,23},{10,14,31},{29,49,84},{16,24,46},{7,9,22},{7,9,22}};
    for(int i=0;i<6;i++) {
        glColor3f(rgb[i][0]/255,rgb[i][1]/255,rgb[i][2]/255);
        glVertex2f(-ex,ys[i]);glVertex2f(960+ex,ys[i]);
    }
    glEnd();
    glColor4f(.48f,.61f,.86f,.105f);smb_select_emblem(900,98,290);
    glBegin(GL_LINES);
    for(float x=-ex-900-ey;x<980+ex+ey;x+=56) {
        glColor4f(.55f,.69f,1,.07f);
        glVertex2f(x,720+ey);glVertex2f(x+720+2*ey,-ey);
    }
    glEnd();
    glBegin(GL_QUADS);
    for(int i=0;i<3;i++){
        float x=240-i*32+ey;
        glColor4f(.8f,.08f,.2f,.0f);glVertex2f(x,-ey);glVertex2f(x+20,-ey);
        glColor4f(.87f,.06f,.2f,.22f);glVertex2f(x-340-ey,720+ey);glVertex2f(x-360-ey,720+ey);
    }
    glEnd();
}

static void smb_select_roster(GLuint bg,GLuint atlas,const SmbSelectCell* tile,int sheik) {
    if(!sheik){
        smb_select_sprite(bg,0,0,960,720,0,0,960,720,960,720);
        return;
    }
    /* Zelda is baked into the roster. Leave her cell out so the transparent
     * parts of Sheik's frame reveal the same backdrop as the other fighters. */
    float x=tile->x,y=tile->y,w=tile->w,h=tile->h,right=x+w,bottom=y+h;
    smb_select_sprite(bg,0,0,960,y,0,0,960,y,960,720);
    smb_select_sprite(bg,0,y,x,h,0,y,x,h,960,720);
    smb_select_sprite(bg,right,y,960-right,h,right,y,960-right,h,960,720);
    smb_select_sprite(bg,0,bottom,960,720-bottom,0,bottom,960,720-bottom,960,720);
    smb_select_sprite(atlas,x,y,w,h,0,3900,80,70,512,4096);
}

static int smb_select_boot_cell(void) {
    /* Mix the platform clock without reseeding the simulation's random stream. */
    Uint64 seed=SDL_GetPerformanceCounter();
    seed=(seed^(seed>>30))*0xbf58476d1ce4e5b9ULL;
    seed=(seed^(seed>>27))*0x94d049bb133111ebULL;
    return (int)((seed^(seed>>31))&31);
}

static void smb_select_release_pointer(SDL_Window* window,float x,float y,float width,float height) {
    int w,h;SDL_GetWindowSize(window,&w,&h);
    if(w<=0||h<=0||!(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS))return;
    float scale=fminf(w/width,h/height);
    int px=(int)lroundf((w-width*scale)*.5f+x*scale);
    int py=(int)lroundf((h-height*scale)*.5f+y*scale);
    SDL_SetRelativeMouseMode(SDL_FALSE);
    SDL_SetWindowGrab(window,SDL_FALSE);
    /* Window coordinates account for the client origin, borders and desktop DPI. */
    SDL_WarpMouseInWindow(window,px,py);
}

enum SmbSelectSetting { CSS_NONE, CSS_SAVE, CSS_RECORD, CSS_COLOR, CSS_MODE, CSS_STAGE, CSS_COUNT, CSS_LEVEL, CSS_FORM };
typedef struct {int setting,choice,dir;} SmbSelectHit;
static int smb_select_inside(float x,float y,float l,float t,float w,float h) {
    return x>=l&&x<l+w&&y>=t&&y<t+h;
}
static SmbSelectHit smb_select_control(float x,float y,int runtime,int course,int count,int form) {
    if(!runtime){
        for(int i=0;i<3;i++)if(smb_select_inside(x,y,248+166*i,83,164,30))
            return (SmbSelectHit){CSS_SAVE,i,0};
        if(smb_select_inside(x,y,752,83,168,30))return (SmbSelectHit){CSS_RECORD,0,0};
    }
    if(smb_select_inside(x,y,40,480,28,60)||smb_select_inside(x,y,224,480,28,60))
        return (SmbSelectHit){CSS_COLOR,-1,x<146?-1:1};
    if(course) {
        for(int i=0;i<count;i++)if(smb_select_inside(x,y,310+(runtime?84:62)*i,runtime?420:380,runtime?78:44,runtime?108:61))
            return (SmbSelectHit){CSS_COLOR,i,0};
        if(runtime&&form&&smb_select_inside(x,y,612,552,158,38))return (SmbSelectHit){CSS_FORM,0,0};
        if(!runtime){
            if(smb_select_inside(x,y,270,372,650,76)){
                if(form&&x>=744&&y>=410)return (SmbSelectHit){CSS_FORM,0,0};
                return (SmbSelectHit){CSS_COLOR,-1,0};
            }
            if(smb_select_inside(x,y,270,459,650,50))return (SmbSelectHit){CSS_MODE,-1,x<680?-1:1};
            if(smb_select_inside(x,y,270,519,650,50))return (SmbSelectHit){CSS_STAGE,-1,x<680?-1:1};
            if(smb_select_inside(x,y,270,579,320,50))return (SmbSelectHit){CSS_COUNT,-1,x<514?-1:1};
            if(smb_select_inside(x,y,600,579,320,50))return (SmbSelectHit){CSS_LEVEL,-1,x<844?-1:1};
        }
    }
    return (SmbSelectHit){0};
}

static void smb_select_stage_step(int* route,int* save_mode,int step) {
    *route=(*route+1+step+28)%28-1;
    if(*route>=0)*save_mode=0;
}

static void smb_select_arrows(GLuint ui,int left,int right,int cy,int hover) {
    for(int i=0;i<2;i++){
        int x=i?right:left;
        if(hover==(i?1:-1))smb_select_round_gradient(x-15,cy-16,30,32,5,.47f,.35f,.19f);
        smb_select_ui(ui,x-10,cy-13,20,26,680+i*26,1400);
    }
}
static void smb_select_settings(GLuint ui,int keys,SmbSelectHit hot,int mode,int route,int count,int level) {
    const int row[]={CSS_MODE,CSS_STAGE,CSS_COUNT,CSS_LEVEL};
    for(int i=0;i<4;i++){
        int x=i==3?600:270,y=i<2?459+i*60:579,width=i<2?650:320;
        int h=hot.setting==row[i]?hot.dir:0;
        smb_select_ui(ui,x,y,width,50,0,i<2?1400:1456);
        if(h)smb_select_rect(x+6,y+2,width-14,46,.64f,.8f,1,.08f);
        smb_select_ui(ui,x+11,y+12,56,26,0,885+keys*136+26*i);
        smb_select_ui(ui,x+74,y+10,114,30,94,558+32*i);
        smb_select_rect(x+162,y+10,1,30,.56f,.70f,.97f,.3f);
        smb_select_arrows(ui,x+183,x+width-21,y+25,h);
        if(i==0){
            smb_select_ui(ui,x+188,y+8,436,30,440,1070+mode*32);
            for(int j=0;j<3;j++)smb_select_rect(x+381+18*j,y+40,14,2,1,.79f,.3f,j==mode?1:.24f);
        }else if(i==1){
            int sy=172+(route+1)*32;
            smb_select_ui(ui,x+205,y+10,326,30,440,sy);
            smb_select_ui(ui,x+532,y+10,80,30,882,sy);
        }else smb_select_ui(ui,x+196,y+10,90,30,0,558+32*(i==2?count:level));
    }
}



static int smb_select_hit(SmbSelectCell* cells,float x,float y) {
    for(int i=0;i<32;i++)if(x>=cells[i].x&&x<cells[i].x+cells[i].w&&y>=cells[i].y&&y<cells[i].y+cells[i].h)return i;
    return -1;
}
static float smb_select_axis(int value) {
    float x=value/32767.f,a=fabsf(x);return a<=.18f?0:copysignf((a-.18f)/.82f,x);
}
#define SMB_SELECT_HAND_SCALE .825f
static void smb_select_hand(GLuint atlas,float x,float y,int placed,int hover) {
    /* Native Melee IA8 artwork: point outside the roster, open over it, and
     * pinch while carrying the selection token. Keep its original aspect. */
    int pose=placed?(hover>=0?2:0):1;
    static const float hot_x[]={49,40,45},hot_y[]={7,19,8};
    /* Fit the native glove to this denser 33-character roster: its visible
     * silhouette is approximately one cell tall at every uniform UI scale. */
    const float scale=SMB_SELECT_HAND_SCALE;
    float left=x-hot_x[pose]*scale,top=y-hot_y[pose]*scale;
    smb_select_sprite(atlas,left,top,72*scale,96*scale,pose*80,3760,72,96,512,4096);
    smb_select_sprite(atlas,left+20*scale,top+78*scale,32*scale,24*scale,240,3760,32,24,512,4096);
}


/* Menu-local PCM playback: no match boot, announcer bank, or native voices. */
typedef struct {
    SDL_AudioDeviceID device;Sint16* clip[6];Uint32 frames[6],loop,music_pos,sound_pos;
    int sound,closing,owned_audio,silent;float fade;Uint32 last_sound;unsigned starts[6],wraps;
} SmbSelectAudio;
static void smb_select_audio_mix(void* userdata,Uint8* bytes,int length) {
    SmbSelectAudio* a=userdata;Sint16* out=(Sint16*)bytes;memset(bytes,0,length);
    for(int frame=0;frame<length/4;frame++){
        a->fade=fmaxf(0,fminf(1,a->fade+(a->closing?-1.f/(32000*.04f):1.f/(32000*.18f))));
        if(a->music_pos>=a->frames[0]){a->music_pos=a->loop;a->wraps++;}
        for(int channel=0;channel<2;channel++){
            float sample=a->clip[0]?a->clip[0][a->music_pos*2+channel]*.42f:0;
            if(a->sound>0&&a->sound_pos<a->frames[a->sound])sample+=a->clip[a->sound][a->sound_pos*2+channel]*(a->sound==5?.34f:.27f);
            sample*=a->fade;if(a->silent)sample=0;
            out[frame*2+channel]=(Sint16)fmaxf(-32768,fminf(32767,sample));
        }
        if(a->frames[0])a->music_pos++;
        if(a->sound>0&&++a->sound_pos>=a->frames[a->sound]){a->sound=0;a->sound_pos=0;}
    }
}
static void smb_select_audio_load(FILE* f,SmbSelectAudio* a) {
    memset(a,0,sizeof *a);Uint32 h[10]={0};if(fread(h,4,9,f)!=9||(h[0]!=0x31414d53u&&h[0]!=0x32414d53u)||h[1]!=32000||h[2]!=2)return;
    int clips=h[0]==0x32414d53u?6:5;if(clips==6&&fread(&h[9],4,1,f)!=1)return;
    if(h[3]>=h[4]||h[4]>32000*600)return;
    for(int i=1;i<clips;i++)if(h[4+i]>32000*10)return;
    a->loop=h[3];
    for(int i=0;i<clips;i++){
        a->frames[i]=h[4+i];size_t bytes=(size_t)a->frames[i]*4;a->clip[i]=malloc(bytes);
        if(!a->clip[i]||fread(a->clip[i],1,bytes,f)!=bytes){for(int j=0;j<6;j++){free(a->clip[j]);a->clip[j]=NULL;}memset(a->frames,0,sizeof a->frames);return;}
    }
}
static void smb_select_audio_start(SmbSelectAudio* a) {
    if(!a->clip[0]||getenv("SMB_MENU_AUDIO_OFF"))return;
    a->silent=getenv("SMB_MENU_AUDIO_SILENT")!=NULL;
    a->owned_audio=!(SDL_WasInit(SDL_INIT_AUDIO)&SDL_INIT_AUDIO);
    if(a->owned_audio&&SDL_InitSubSystem(SDL_INIT_AUDIO)){a->owned_audio=0;return;}
    SDL_AudioSpec want;SDL_zero(want);want.freq=32000;want.format=AUDIO_S16SYS;want.channels=2;want.samples=512;want.callback=smb_select_audio_mix;want.userdata=a;
    a->device=SDL_OpenAudioDevice(NULL,0,&want,NULL,0);
    if(a->device){SDL_PauseAudioDevice(a->device,0);fprintf(stderr,"SMB MENU AUDIO start track=menu02.hps frames=%u loop=%u music_gain=0.42 token_sfx_gain=0.27 confirm_gain=0.34 announcer=0\n",a->frames[0],a->loop);}
    else fprintf(stderr,"SMB MENU AUDIO unavailable error=%s\n",SDL_GetError());
}
static void smb_select_audio_play(SmbSelectAudio* a,int sound) {
    if(!a->device||sound<1||sound>5||!a->clip[sound])return;
    Uint32 now=SDL_GetTicks();if(sound==1&&now-a->last_sound<80)return;
    SDL_LockAudioDevice(a->device);a->sound=sound;a->sound_pos=0;a->last_sound=now;a->starts[sound]++;SDL_UnlockAudioDevice(a->device);
}
static void smb_select_audio_finish_confirm(SmbSelectAudio* a) {
    if(!a->device||!a->starts[5])return;
    Uint32 began=SDL_GetTicks(),limit=(Uint32)(((Uint64)a->frames[5]*1000)/32000+100);
    /* The original confirmation is short. Bound even a stalled audio driver. */
    if(limit>1500)limit=1500;
    while(SDL_GetTicks()-began<limit){
        SDL_LockAudioDevice(a->device);int playing=a->sound==5;SDL_UnlockAudioDevice(a->device);
        if(!playing)break;SDL_Delay(4);
    }
}
static void smb_select_audio_stop(SmbSelectAudio* a) {
    if(a->device){
        SDL_LockAudioDevice(a->device);a->closing=1;SDL_UnlockAudioDevice(a->device);SDL_Delay(50);
        SDL_CloseAudioDevice(a->device);a->device=0;
        fprintf(stderr,"SMB MENU AUDIO stop move=%u pickup=%u place=%u recall=%u confirm=%u loops=%u\n",a->starts[1],a->starts[2],a->starts[3],a->starts[4],a->starts[5],a->wraps);
    }
    for(int i=0;i<6;i++){free(a->clip[i]);a->clip[i]=NULL;}
    if(a->owned_audio){SDL_QuitSubSystem(SDL_INIT_AUDIO);a->owned_audio=0;}
}
void smb_host_world_audio_pause(int);
void smb_host_menu_native_audio(int);

/* Original CSS camera: 480-high viewport, 25-degree vertical field of
 * view, eye z=130 and token z=1. Convert its 6.2-unit sprite to 720 UI units.
 * Native token motion advances 3 world units per 60-Hz tick (mnCharSel). */
#define SMB_TOKEN_WORLD_PIXEL (720.f/(2.f*129.f*.2216946626f))
#define SMB_TOKEN_UI_SCALE .653125f /* Fit the denser roster, like the approved hand. */
#define SMB_TOKEN_SIZE (6.2f*SMB_TOKEN_WORLD_PIXEL*SMB_TOKEN_UI_SCALE)
#define SMB_TOKEN_RADIUS (2.296875f*SMB_TOKEN_WORLD_PIXEL*SMB_TOKEN_UI_SCALE)
typedef struct {float x,y;int placed,recalling;int last_cell;float last_x,last_y;} SmbSelectToken;
/* Remember the actual puck centre, including positions over a nameplate.
 * Invalid drops return to the most recent valid overlap, never a cell centre. */
static int smb_select_token_remember(SmbSelectToken* t,SmbSelectCell* cells) {
    int hit=smb_select_hit(cells,t->x,t->y);
    if(hit>=0){t->last_cell=hit;t->last_x=t->x;t->last_y=t->y;}return hit;
}
static int smb_select_token_place(SmbSelectToken* t,SmbSelectCell* cells) {
    if(smb_select_token_remember(t,cells)<0){t->x=t->last_x;t->y=t->last_y;}
    t->placed=1;t->recalling=0;return t->last_cell;
}
static int smb_select_quit_hit(float x,float y,float ex) {
    return x>=838+ex&&x<938+ex&&y>=25&&y<59;
}
static int smb_select_quit_elapsed(Uint64 start,Uint64 now,Uint64 frequency) {
    return start&&now>=start&&frequency&&now-start>=3*frequency;
}
static float smb_select_cursor_clamp(float value,float extent,float base) {
    return fmaxf(2-extent,fminf(base+extent-2,value));
}
static int smb_select_token_hit(const SmbSelectToken* t,float x,float y) {
    float dx=x-t->x,dy=y-t->y;return dx*dx+dy*dy<=SMB_TOKEN_RADIUS*SMB_TOKEN_RADIUS;
}
static void smb_select_token_step(SmbSelectToken* t,float x,float y,float dt) {
    if(t->placed)return;
    float dx=x-t->x,dy=y-t->y,d=hypotf(dx,dy),step=3.f*SMB_TOKEN_WORLD_PIXEL*60.f*dt;
    if(d<=step||d<.001f){t->x=x;t->y=y;t->recalling=0;}
    else {t->x+=dx*step/d;t->y+=dy*step/d;}
}
static void smb_select_token_draw(GLuint atlas,const SmbSelectToken* t) {
    float half=SMB_TOKEN_SIZE*.5f;
    smb_select_sprite(atlas,t->x-half,t->y-half,SMB_TOKEN_SIZE,SMB_TOKEN_SIZE,300,3760,128,128,512,4096);
}

/* P1's shared slot follows the player into the castle for this game session. */
static int smb_player_sheik, smb_player_form_costume;
#include "sm64_castle_menu.inc"
static void smb_host_select(SDL_Window* window,int runtime) {
    if(runtime==3){smb_host_castle_menu(window);return;}
#ifdef __APPLE__
    smb_record_menu_update();
#endif
    const char* configured_mode=getenv("SMB_SAVE_MODE");
    int save_mode=configured_mode&&!strcmp(configured_mode,"new")?2:configured_mode&&!strcmp(configured_mode,"continue")?1:0;
    int record=getenv("SMB_RECORD_AUTO")&&atoi(getenv("SMB_RECORD_AUTO"));
    if(!runtime)smb_record_set_wanted(record);
    if(!runtime&&!getenv("SMB_CHARACTER_SELECT")){smb_select_save_mode(save_mode);return;}
    int route=getenv("SMB_START_STAGE")?atoi(getenv("SMB_START_STAGE")):-1;
    if(route< -1||route>=27)route=-1;
    if(!runtime&&!save_mode&&route<0&&smb_select_can_continue())save_mode=1;
    if(runtime)smb_gl_menu_begin();
    FILE* f=fopen(getenv("SMB_SELECTION_ART"),"rb");unsigned header[6];SmbSelectCell cells[33];
    if(!f||fread(header,4,6,f)!=6||memcmp(header,"SSC5",4)||header[1]!=960||header[2]!=720||header[5]!=32||fread(cells,sizeof *cells,32,f)!=32){fprintf(stderr,"SMB SELECT FAIL artwork\n");exit(2);}
    cells[SMB_SHEIK_ROW]=cells[SMB_ZELDA_CELL];
    cells[SMB_SHEIK_ROW].character=19;
    strcpy(cells[SMB_SHEIK_ROW].name,"sheik");
    GLuint bg=smb_select_texture(960,720,f),atlas=smb_select_texture(512,4096,f),portraits=smb_select_texture(952,6204,f),ui=0;
    unsigned style[3];
    if(fread(style,4,3,f)!=3||memcmp(style,"SUI2",4)||style[1]!=2048||style[2]!=4096){
        fprintf(stderr,"SMB SELECT FAIL rebuild selection artwork for SUI2\n");exit(2);
    }
    ui=smb_select_texture(style[1],style[2],f);
    SmbSelectAudio menu_audio;smb_select_audio_load(f,&menu_audio);fclose(f);
    if(runtime){smb_host_world_audio_pause(1);smb_host_menu_native_audio(1);}smb_select_audio_start(&menu_audio);
    int course=runtime||getenv("SMB_COURSE_ENEMIES")!=NULL;
    const char* encounter_modes[]={"default","impossible","none"};
    int encounter_mode=getenv("SMB_DIFFICULTY")&&!strcmp(getenv("SMB_DIFFICULTY"),"none")?2:
        getenv("SMB_DIFFICULTY")&&!strcmp(getenv("SMB_DIFFICULTY"),"impossible")?1:0;
    int cpu_limit,cpu_level;smb_cpu_settings_load(&cpu_limit,&cpu_level);
    int pick[4]={20,12,29,13},sheik[4]={0},slot=0,cpus=getenv("SMB_CPU_COUNT")?atoi(getenv("SMB_CPU_COUNT")):3;
    if(cpus<0)cpus=0;if(cpus>3)cpus=3;
    smb_select_named(cells,getenv("MELEE3D_NATIVE_CHARACTER"),&pick[0],&sheik[0]);
    char configured[128];snprintf(configured,sizeof configured,"%s",getenv("SMB_CPU_CHARACTERS")?getenv("SMB_CPU_CHARACTERS"):"fox,marth,wolf");
    char* token=strtok(configured,",");for(int i=1;i<4&&token;i++,token=strtok(NULL,","))smb_select_named(cells,token,&pick[i],&sheik[i]);
    int form_costume=0;
    int costume=getenv("SMB_PLAYER_COSTUME")?atoi(getenv("SMB_PLAYER_COSTUME")):0;
    if(costume<0||costume>=cells[pick[0]].costumes)costume=0;
    if(runtime&&getenv("SMB_SWITCH_TEST_NAME")) {
        smb_select_named(cells,getenv("SMB_SWITCH_TEST_NAME"),&pick[0],&sheik[0]);
        costume=atoi(getenv("SMB_SWITCH_TEST_COSTUME"));
    }
    int automated=getenv("SMB_SELECT_AUTOSTART")!=NULL;
    if(!runtime&&!automated){
        pick[0]=smb_select_boot_cell();
        sheik[0]=0;costume=0;
        fprintf(stderr,"SMB SELECT BOOT random=%s\n",cells[pick[0]].name);
    }
    SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);SDL_GameControllerEventState(SDL_ENABLE);SDL_GameController* pad=NULL;
    int initial_pad=smb_controller_choose(0);if(initial_pad>=0)pad=SDL_GameControllerOpen(initial_pad);
    SDL_bool saved_relative=SDL_GetRelativeMouseMode(),saved_grab=SDL_GetWindowGrab(window);
    int saved_cursor=SDL_ShowCursor(SDL_QUERY);SDL_SetRelativeMouseMode(SDL_TRUE);SDL_ShowCursor(SDL_DISABLE);
    float cursor_x=cells[pick[0]].x+cells[pick[0]].w*.5f,cursor_y=cells[pick[0]].y+cells[pick[0]].h*.5f;
    int pointer=1;Uint32 pad_blocked=0;
    SmbSelectToken pucks[4];for(int i=0;i<4;i++)pucks[i]=(SmbSelectToken){cells[pick[i]].x+cells[pick[i]].w*.5f,cells[pick[i]].y+cells[pick[i]].h*.7f,1,0};
    for(int i=0;i<4;i++)smb_select_token_remember(&pucks[i],cells);
    SmbSelectToken* puck=&pucks[slot];
    if(pad)for(int b=0;b<SDL_CONTROLLER_BUTTON_MAX;b++)if(SDL_GameControllerGetButton(pad,b))pad_blocked|=1u<<b;
    Uint64 cursor_clock=SDL_GetPerformanceCounter();
    glUseProgram(0);glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    int menu_quit=!getenv("SMB_MENU_QUIT")||atoi(getenv("SMB_MENU_QUIT"));Uint64 quit_hold=0;int b_cancel_on_release=0;
    float stage_hold=0,stage_repeat=.38f;int held_dir=0;
    int trigger_latch[2]={0};unsigned ticks=0;int done=0,cancel=0,quit=0,last_token_hover=-1;fprintf(stderr,"SMB SELECT OPEN native_portraits=32 forms=33 window=sm64 editable_slots=4\n");
    fprintf(stderr,"SMB SELECT CONTEXT runtime=%d costume=%d\n",runtime,costume);
    while(!done) {
#ifdef __APPLE__
        if(!runtime)record=smb_record_wanted();
        smb_record_menu_update();
#endif
        int prior_record=record;
        int ww,wh,w,h;SDL_GetWindowSize(window,&ww,&wh);SDL_GL_GetDrawableSize(window,&w,&h);
        if(ww<=0||wh<=0||w<=0||h<=0){SDL_Delay(16);continue;}
        float scale=fminf(ww/960.f,wh/720.f),ox=(ww-960*scale)*.5f,oy=(wh-720*scale)*.5f;
        float ex=ox/scale,ey=oy/scale;
        if(pad&&!SDL_GameControllerGetAttached(pad)){SDL_GameControllerClose(pad);pad=NULL;pad_blocked=0;trigger_latch[0]=trigger_latch[1]=0;}
        int candidate=smb_controller_choose(0);
        if(pad&&candidate>=0&&smb_controller_preferred(candidate)&&SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))!=SDL_JoystickGetDeviceInstanceID(candidate)){SDL_GameControllerClose(pad);pad=NULL;pad_blocked=0;trigger_latch[0]=trigger_latch[1]=0;}
        if(!pad&&candidate>=0){int i=candidate;
            pad=SDL_GameControllerOpen(i);if(pad){pointer=1;pad_blocked=0;for(int b=0;b<SDL_CONTROLLER_BUTTON_MAX;b++)if(SDL_GameControllerGetButton(pad,b))pad_blocked|=1u<<b;fprintf(stderr,"SMB SELECT CONTROLLER connected=%s\n",SDL_GameControllerName(pad));}
        }
        Uint64 now=SDL_GetPerformanceCounter();float dt=fminf(.05f,(now-cursor_clock)/(float)SDL_GetPerformanceFrequency());cursor_clock=now;
        if(!pad||!(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)){quit_hold=0;b_cancel_on_release=0;}
        SDL_Event e;while(!done&&SDL_PollEvent(&e)) {
            if(e.type==SDL_QUIT){quit=1;done=1;break;}
            if(automated)continue; /* Deterministic smoke choice, independent of a live controller. */
            int move=0,route_move=0;
            if(e.type==SDL_MOUSEMOTION&&e.motion.which!=SDL_TOUCH_MOUSEID){
                float mouse_scale=1.2f/scale;
                cursor_x=smb_select_cursor_clamp(cursor_x+e.motion.xrel*mouse_scale,ex,960);
                cursor_y=smb_select_cursor_clamp(cursor_y+e.motion.yrel*mouse_scale,ey,720);
            }
            if(e.type==SDL_CONTROLLERBUTTONUP&&pad&&e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)))pad_blocked&=~(1u<<e.cbutton.button);
            if(e.type==SDL_CONTROLLERBUTTONUP&&pad&&e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))&&e.cbutton.button==SDL_CONTROLLER_BUTTON_B){
                quit_hold=0;if(b_cancel_on_release){cancel=1;done=1;}b_cancel_on_release=0;
            }
            if(e.type==SDL_KEYDOWN&&(!e.key.repeat||e.key.keysym.scancode==SDL_SCANCODE_LEFTBRACKET||e.key.keysym.scancode==SDL_SCANCODE_RIGHTBRACKET)) {
                switch(e.key.keysym.scancode) {
                    case SDL_SCANCODE_LEFTBRACKET:if(!runtime)route_move=-1;break;
                    case SDL_SCANCODE_RIGHTBRACKET:if(!runtime)route_move=1;break;
                    case SDL_SCANCODE_RIGHT:move=1;break;
                    case SDL_SCANCODE_LEFT:move=31;break;
                    case SDL_SCANCODE_DOWN:move=11;break;
                    case SDL_SCANCODE_UP:move=21;break;
                    case SDL_SCANCODE_TAB:if(course)break;slot=(slot+1)%(cpus+1);break;
                    case SDL_SCANCODE_P:if(runtime)break;save_mode=(save_mode+1)%3;route=-1;break;
                    case SDL_SCANCODE_R:if(runtime||(e.key.keysym.mod&KMOD_GUI))break;record=!record;break;
                    case SDL_SCANCODE_N:if(!runtime){cpu_limit=(cpu_limit+((e.key.keysym.mod&KMOD_SHIFT)?3:1))%4;if(cpu_limit&&encounter_mode==2)encounter_mode=0;}break;
                    case SDL_SCANCODE_L:if(!runtime)cpu_level=(cpu_level-1+((e.key.keysym.mod&KMOD_SHIFT)?8:1))%9+1;break;
                    case SDL_SCANCODE_M:if(runtime)break;if(course)encounter_mode=(encounter_mode+1)%3;break;
                    case SDL_SCANCODE_C:if(course)break;cpus=(cpus+1)%4;if(slot>cpus)slot=0;break;
                    case SDL_SCANCODE_V:if(slot==0)smb_select_costume(&costume,cells[pick[0]].costumes,(e.key.keysym.mod&KMOD_SHIFT)?-1:1);break;
                    case SDL_SCANCODE_Z:if(cells[pick[slot]].character==18)sheik[slot]=!sheik[slot];break;
                    case SDL_SCANCODE_RETURN:case SDL_SCANCODE_SPACE:if(puck->placed)done=1;break;
                    case SDL_SCANCODE_ESCAPE:if(runtime){cancel=1;done=1;break;}quit=1;done=1;break;
                    default:break;
                }
            }
            int pad_down=e.type==SDL_CONTROLLERBUTTONDOWN&&pad&&e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad));
            if(pad_down&&(pad_blocked&(1u<<e.cbutton.button)))continue;
            int click=e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT;
            int activate=click||(pad_down&&e.cbutton.button==SDL_CONTROLLER_BUTTON_A);
            int wheel=e.type==SDL_MOUSEWHEEL&&e.wheel.y!=0;
            if(activate||wheel){
                float x=cursor_x,y=cursor_y;
                if(activate&&menu_quit&&smb_select_quit_hit(x,y,ex)){
                    fprintf(stderr,"SMB SELECT QUIT reason=%s\n",click?"mouse":"A");
                    quit=1;done=1;break;
                }
                SmbSelectHit hit=smb_select_control(x,y,runtime,course,cells[pick[0]].costumes,cells[pick[0]].character==18);
                int step=wheel?(e.wheel.y>0?-1:1)*(e.wheel.direction==SDL_MOUSEWHEEL_FLIPPED?-1:1):hit.dir;
                if(activate&&puck->placed&&smb_select_token_hit(puck,x,y)){
                    puck->placed=0;puck->recalling=0;smb_select_audio_play(&menu_audio,2);
                }else if(activate&&!puck->placed&&!puck->recalling&&hit.setting==CSS_NONE){
                    int cell=smb_select_token_place(puck,cells);
                    smb_select_pick(&pick[slot],cell,slot==0?&costume:NULL,&form_costume);
                    smb_select_audio_play(&menu_audio,3);
                    fprintf(stderr,"SMB SELECT TOKEN cell=%d character=%s position=%.2f,%.2f\n",cell,cells[smb_select_row(cell,sheik[slot])].name,puck->x,puck->y);
                }else switch(hit.setting){
                    case CSS_SAVE:save_mode=wheel?(save_mode+3+step)%3:hit.choice;route=-1;break;
                    case CSS_RECORD:if(activate)record=!record;break;
                    case CSS_COLOR:
                        if(slot==0){
                            if(step)smb_select_costume(&costume,cells[pick[0]].costumes,step);
                            else if(hit.choice>=0)costume=hit.choice;
                        }
                        break;
                    case CSS_MODE:encounter_mode=(encounter_mode+3+step)%3;break;
                    case CSS_COUNT:
                        cpu_limit=(cpu_limit+4+step)%4;
                        if(cpu_limit&&encounter_mode==2)encounter_mode=0;
                        break;
                    case CSS_LEVEL:cpu_level=(cpu_level-1+9+step)%9+1;break;
                    case CSS_STAGE:route_move=step;break;
                    case CSS_FORM:if(activate)sheik[0]=!sheik[0];break;
                    default:
                        if(activate&&puck->placed&&smb_select_inside(x,y,28,646,904,46))done=1;
                        if(activate&&!course)for(int i=0;i<4;i++)if(smb_select_inside(x,y,40+i*226,372,212,264)){
                            slot=i;if(i>cpus)cpus=i;
                        }
                        break;
                }
            }
            if(pad_down) {
                pointer=1;


                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_B){if(menu_quit)quit_hold=SDL_GetPerformanceCounter();if(puck->placed){puck->placed=0;puck->recalling=1;smb_select_audio_play(&menu_audio,4);fprintf(stderr,"SMB SELECT TOKEN recall=B\n");}else if(runtime&&!puck->recalling){b_cancel_on_release=1;}}
                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_BACK){if(runtime){cancel=1;done=1;}else record=!record;}
                if(!runtime&&e.cbutton.button==SDL_CONTROLLER_BUTTON_LEFTSHOULDER){save_mode=(save_mode+2)%3;route=-1;}
                if(!runtime&&e.cbutton.button==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER){save_mode=(save_mode+1)%3;route=-1;}
                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_RIGHTSTICK&&cells[pick[slot]].character==18)sheik[slot]=!sheik[slot];
                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_START&&puck->placed)done=1;
                if(!runtime&&course&&e.cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_UP){cpu_limit=(cpu_limit+1)%4;if(cpu_limit&&encounter_mode==2)encounter_mode=0;}
                if(!runtime&&course&&e.cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_DOWN)cpu_level=cpu_level%9+1;
                if(!runtime&&course&&e.cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_LEFT)route_move=-1;
                if(!runtime&&course&&e.cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)route_move=1;
                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_X&&slot==0)smb_select_costume(&costume,cells[pick[0]].costumes,1);
                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_Y&&slot==0)smb_select_costume(&costume,cells[pick[0]].costumes,-1);
            }
            if(e.type==SDL_CONTROLLERAXISMOTION&&pad&&e.caxis.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))&&slot==0) {
                int side=e.caxis.axis==SDL_CONTROLLER_AXIS_TRIGGERLEFT?0:e.caxis.axis==SDL_CONTROLLER_AXIS_TRIGGERRIGHT?1:-1;
                /* Only latch an actual press. A gradual squeeze crosses the release
                 * threshold first, and an analog trigger can jitter while held. */
                if(side>=0&&!runtime&&course){
                    if(e.caxis.value<=2048)trigger_latch[side]=0;
                    else if(e.caxis.value>=4096&&!trigger_latch[side]){
                        trigger_latch[side]=1;
                        encounter_mode=(encounter_mode+(side?1:2))%3;
                    }
                }
            }
            if(route_move)smb_select_stage_step(&route,&save_mode,route_move);
            puck=&pucks[slot];
            if(move){
                SmbSelectCell* prev=&cells[pick[slot]];float rx=fmaxf(0,fminf(.999f,(puck->last_x-prev->x)/prev->w)),ry=fmaxf(0,fminf(.999f,(puck->last_y-prev->y)/prev->h));
                smb_select_pick(&pick[slot],(pick[slot]+move)%32,slot==0?&costume:NULL,&form_costume);
                SmbSelectCell* next=&cells[pick[slot]];puck->x=next->x+next->w*rx;puck->y=next->y+next->h*ry;smb_select_token_place(puck,cells);
                cursor_x=next->x+next->w*.5f;cursor_y=next->y+next->h*.5f;
            }
        }
        if(menu_quit&&pad&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_B)&&smb_select_quit_elapsed(quit_hold,SDL_GetPerformanceCounter(),SDL_GetPerformanceFrequency())){fprintf(stderr,"SMB SELECT QUIT reason=B-hold\n");quit=1;done=1;}
        if(!runtime&&record!=prior_record)smb_record_set_wanted(record);
        if(!automated&&pad&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)) {
            float dx=smb_select_axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX));
            float dy=smb_select_axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY));
            if(dx||dy)pointer=1;
            cursor_x=smb_select_cursor_clamp(cursor_x+fmaxf(-1,fminf(1,dx))*650*dt,ex,960);
            cursor_y=smb_select_cursor_clamp(cursor_y+fmaxf(-1,fminf(1,dy))*650*dt,ey,720);
        }
        /* A tap moves one stage. Holding accelerates after the first repeat. */
        int dir=0;
        if(!done&&!runtime&&course&&!automated&&pad&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)){
            int l=SDL_CONTROLLER_BUTTON_DPAD_LEFT,r=SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
            dir=(!(pad_blocked&(1u<<r))&&SDL_GameControllerGetButton(pad,r))-
                (!(pad_blocked&(1u<<l))&&SDL_GameControllerGetButton(pad,l));
        }
        if(dir!=held_dir){stage_hold=0;stage_repeat=.38f;held_dir=dir;}
        if(dir&&(stage_hold+=dt)>=stage_repeat){
            smb_select_stage_step(&route,&save_mode,dir);
            stage_repeat+=stage_hold<1.2f?.15f:.085f;
        }
        /* The pinch is five sprite pixels left and seven below the hand hotspot. */
        smb_select_token_step(puck,cursor_x-5*SMB_SELECT_HAND_SCALE,
                              cursor_y+7*SMB_SELECT_HAND_SCALE,dt);
        int token_hover=smb_select_hit(cells,puck->x,puck->y);
        if(!puck->placed&&!puck->recalling&&token_hover>=0&&token_hover!=last_token_hover)smb_select_audio_play(&menu_audio,1);
        if(!puck->placed&&!puck->recalling&&token_hover>=0){
            smb_select_token_remember(puck,cells);
            smb_select_pick(&pick[slot],token_hover,slot==0?&costume:NULL,&form_costume);
        }
        last_token_hover=token_hover;
        if(done&&!quit&&!cancel&&puck->placed)smb_select_audio_play(&menu_audio,runtime?3:5);

        SDL_ShowCursor(SDL_DISABLE);
        glViewport(0,0,w,h);glClearColor(.025f,.035f,.055f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(-ex,960+ex,720+ey,-ey,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
        smb_select_backdrop(ex,ey);
        smb_select_roster(bg,atlas,&cells[SMB_ZELDA_CELL],sheik[slot]);
        int keys=!pad;
        int form=cells[pick[0]].character==18;
        SmbSelectHit hot=smb_select_control(cursor_x,cursor_y,runtime,course,cells[pick[0]].costumes,form);
        smb_select_ui(ui,230,5,500,54,0,0);
        smb_select_ui(ui,230,57,500,16,0,56+17*(runtime?runtime:course?0:3));
        if(!runtime){
            smb_select_ui(ui,140,89,58,20,630+64*keys,5);
            smb_select_ui(ui,198,84,50,28,756,0);
            for(int i=0;i<3;i++) {
                int x=248+i*166;
                smb_select_ui(ui,x,83,164,30,512+(save_mode==i)*166,38+32*(!i&&route>=0?3:i));
                if(hot.setting==CSS_SAVE&&hot.choice==i)smb_select_rect(x+7,85,149,26,1,1,1,.13f);
            }
            smb_select_ui(ui,752,83,168,30,848,38+32*!!record);
            smb_select_ui(ui,866,89,42,20,898,105+23*keys);
            if(hot.setting==CSS_RECORD)smb_select_rect(759,85,153,26,1,1,1,.12f);
        }
        SmbSelectCell* c=&cells[pick[slot]];
        if(puck->placed||(!puck->recalling&&token_hover>=0))smb_select_rect(c->x-3,c->y-3,c->w+6,c->h+6,1,.75f,.2f,puck->placed?.95f:.50f);
        if(sheik[slot]&&pick[slot]==SMB_ZELDA_CELL)
            smb_select_sprite(atlas,c->x,c->y,c->w,c->h,0,3900,80,70,512,4096);
        else
            smb_select_sprite(bg,c->x,c->y,c->w,c->h,c->x,c->y,c->w,c->h,960,720);
        for(int i=0;i<(course?1:4);i++) {
            int x=40+i*226;
            smb_select_ui(ui,x-2,372,216,268,0,128);
            smb_select_ui(ui,x+10,374,200,28,0,403+(runtime==2?4:i)*30);
            if(!course&&i==slot)smb_select_rect(x,402,212,3,1,.75f,.2f,1);
            if(i<=cpus){
                unsigned row=smb_select_row(pick[i],sheik[i]),outfit=i?0:costume;
                smb_select_portrait(portraits,x+32,406,148,204,outfit,row);
                smb_select_rect(x,610,210,26,.03f,.045f,.095f,.91f);
                smb_select_ui(ui,x+2,609,208,28,224,128+row*32);
            }else smb_select_ui(ui,x+6,490,200,28,800,1196);
        }
        smb_select_arrows(ui,55,237,510,hot.setting==CSS_COLOR?hot.dir:0);
        if(course){
            if(!runtime){
                smb_select_ui(ui,270,372,650,76,0,1512);
                smb_select_settings(ui,keys,hot,encounter_mode,route,encounter_mode==2?0:cpu_limit,cpu_level);
            }
            else smb_select_ui(ui,270,390,650,220,0,1700);
            int x=runtime?(form?432:522):762,y=runtime?561:form?384:401;
            smb_select_ui(ui,x,y,56,20,0,992+keys*136);
            smb_select_ui(ui,x+62,y-6,86,30,94,686);
            if(form){
                int dx=runtime?180:0,dy=runtime?0:30;
                smb_select_ui(ui,x+8+dx,y+dy,40,20,65,888+keys*136);
                smb_select_ui(ui,x+53+dx,y+dy-4,100,26,110,884+keys*136);
            }
            for(unsigned k=0;k<cells[pick[0]].costumes;k++) {
                float step=runtime?84:62,cw=runtime?78:44,ch=cw*188/136,top=runtime?420:380,left=310+k*step;
                int chosen=k==(unsigned)costume;
                if(chosen)smb_select_round_gradient(left-3,top-3,cw+6,ch+6,4,1,.79f,.28f);
                smb_select_rect(left,top,cw,ch,.12f,.16f,.25f,1);
                smb_select_portrait(portraits,left,top,cw,ch,k,smb_select_row(pick[0],sheik[0]));
                if(!chosen)smb_select_hover(cursor_x,cursor_y,left,top,cw,ch,3,.18f);
            }
        }
        smb_select_ui(ui,28,646,904,46,0,puck->placed?1596:1648);
        smb_select_ui(ui,220,647,520,44,0,1200+46*(puck->placed?runtime:3));
        if(puck->placed){
            smb_select_ui(ui,68,659,62,20,540,1200+keys*26);
            smb_select_hover(cursor_x,cursor_y,39,648,880,41,5,.1f);
        }
        /* Show only relevant actions, with the same alignment for pad and mouse. */
        int left=runtime&&!keys?161:245;
        smb_select_ui(ui,left,697,60,20,814,1230+keys*26);
        smb_select_ui(ui,left+68,693,90,26,662,1196+5*26);
        smb_select_ui(ui,left+164,697,48,20,610,1200+keys*52);
        smb_select_ui(ui,left+220,693,100,26,662,1196+(!puck->placed)*26);
        if(keys&&!runtime&&course){
            smb_select_ui(ui,left+335,697,60,20,814,1282);
            smb_select_ui(ui,left+403,693,90,26,662,1196+6*26);
        }else{
            smb_select_ui(ui,left+335,697,48,20,610,1200+26*(keys?4:1));
            smb_select_ui(ui,left+391,693,100,26,662,1196+26*(keys?3:2));
        }
        if(runtime&&!keys){
            smb_select_ui(ui,left+505,697,48,20,610,1278);
            smb_select_ui(ui,left+561,693,100,26,662,1274);
        }
        if(menu_quit){
            float qx=838+ex;
            smb_select_ui(ui,qx,25,100,34,520,0);
            smb_select_hover(cursor_x,cursor_y,qx,25,100,34,5,.14f);
            if(quit_hold){
                float progress=fminf(1,(SDL_GetPerformanceCounter()-quit_hold)/(3.f*SDL_GetPerformanceFrequency()));
                smb_select_rect(qx,62,100*progress,3,.85f,.17f,.28f,1);
            }
        }


        if(pointer){
            int hover=smb_select_hit(cells,cursor_x,cursor_y);
            smb_select_token_draw(atlas,puck);
            smb_select_hand(atlas,cursor_x,cursor_y,puck->placed,hover);
        }
        if(!pointer)smb_select_token_draw(atlas,puck);
        if((runtime||getenv("SMB_PICKER_CAPTURE"))&&ticks==10&&getenv("SMB_MENU_CAPTURE")) {
            unsigned dims[2]={(unsigned)w,(unsigned)h};unsigned char* pixels=malloc((size_t)w*h*4);
            if(pixels){glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);FILE* capture=fopen(getenv("SMB_MENU_CAPTURE"),"wb");if(capture){fwrite(dims,4,2,capture);fwrite(pixels,4,(size_t)w*h,capture);fclose(capture);}free(pixels);}
        }
        SDL_GL_SwapWindow(window);ticks++;
        if(automated&&ticks==20)done=1;
        SDL_Delay(16);
    }
    if(quit)goto cleanup;
    if(runtime) {
        if(automated&&getenv("SMB_SWITCH_TEST_CANCEL")&&atoi(getenv("SMB_SWITCH_TEST_CANCEL")))cancel=1;
        if(!cancel) {
            SmbSelectCell* c=&cells[smb_select_row(pick[0],sheik[0])];
            if(runtime==2){if(smb_host_spawn_enemy(c->character,costume,(unsigned)cpu_level))fprintf(stderr,"SMB SPAWN FAILED\n");}
            else if(smb_host_change_character(c->character,costume,c->name))fprintf(stderr,"SMB SWITCH FAILED\n");
        } else fprintf(stderr,"SMB SWITCH CANCEL unchanged=1\n");
        goto cleanup;
    }
    if(route>=0){char number[16];snprintf(number,sizeof number,"%d",route);setenv("SMB_START_STAGE",number,1);save_mode=0;}
    else unsetenv("SMB_START_STAGE");
    char selected_costume[16];snprintf(selected_costume,sizeof selected_costume,"%d",costume);setenv("SMB_PLAYER_COSTUME",selected_costume,1);
    smb_select_save_mode(save_mode);setenv("SMB_RECORD_AUTO",record?"1":"0",1);smb_record_set_wanted(record);
    fprintf(stderr,"SMB SELECT RECORD enabled=%d toggle=F9\n",record);
    smb_cpu_settings_apply(cpu_limit,cpu_level,1);
    if(course){setenv("SMB_DIFFICULTY",encounter_modes[encounter_mode],1);cpus=encounter_mode==2?0:cpu_limit;fprintf(stderr,"SMB SELECT MODE name=%s\n",encounter_modes[encounter_mode]);}
    smb_player_sheik=sheik[0];
    smb_player_form_costume=pick[0]==SMB_ZELDA_CELL?costume:form_costume;
    char text[64],lineup[64]={0},enemies[128]={0};
    for(int i=0;i<=cpus;i++) {
        SmbSelectCell* c=&cells[smb_select_row(pick[i],sheik[i])];const char* name=c->name;unsigned character=c->character;
        snprintf(text,sizeof text,"%s%u",i?",":"",character);strcat(lineup,text);
        if(i){if(i>1)strcat(enemies,",");strcat(enemies,name);}else setenv("MELEE3D_NATIVE_CHARACTER",name,1);
        fprintf(stderr,"SMB SELECT SLOT slot=%d character=%s external=%u\n",i,name,character);
    }
    snprintf(text,sizeof text,"%d",cpus);setenv("SMB_CPU_COUNT",text,1);setenv("SMB_CPU_CHARACTERS",enemies,1);
    snprintf(text,sizeof text,"%d",cpus+1);setenv("MELEE3D_NATIVE_LAB",text,1);setenv("MELEE3D_NATIVE_LINEUP",lineup,1);
    fprintf(stderr,"SMB SELECT CONFIRM character=%s external=%u cpus=%d limit=%d difficulty=%d enemies=%s\n",getenv("MELEE3D_NATIVE_CHARACTER"),cells[smb_select_row(pick[0],sheik[0])].character,cpus,cpu_limit,cpu_level,enemies);
cleanup:
    if(!quit&&!cancel)smb_select_audio_finish_confirm(&menu_audio);
    smb_select_audio_stop(&menu_audio);if(runtime){smb_host_menu_native_audio(0);smb_host_world_audio_pause(0);}
    if(pad)SDL_GameControllerClose(pad);
    if(!automated&&(quit||!saved_relative))smb_select_release_pointer(window,cursor_x,cursor_y,960,720);
    if(!quit){SDL_SetWindowGrab(window,saved_grab);SDL_SetRelativeMouseMode(saved_relative);}
    SDL_ShowCursor(saved_cursor);
    glDeleteTextures(1,&bg);glDeleteTextures(1,&atlas);glDeleteTextures(1,&portraits);if(ui)glDeleteTextures(1,&ui);
    glDisable(GL_BLEND);glDisable(GL_TEXTURE_2D);SDL_FlushEvents(SDL_KEYDOWN,SDL_KEYUP);
    if(runtime){smb_gl_menu_end();fprintf(stderr,"SMB SELECT CLOSE gl_error=%u\n",(unsigned)glGetError());}
    if(quit)exit(0);
}

static void smb_host_character_select(SDL_Window* window){smb_host_select(window,0);}
#endif
