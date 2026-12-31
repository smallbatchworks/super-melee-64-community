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
static GLuint smb_local_coins,smb_hand_poses;
/* Keep only the two unlabelled glove poses when the selection atlas closes. */
static void smb_cache_hand_poses(const unsigned char* atlas){
    if(smb_hand_poses)return;
    unsigned char poses[96][152*4];
    for(int y=0;y<96;y++)memcpy(poses[y],atlas+((3760+y)*512+80)*4,sizeof poses[y]);
    glGenTextures(1,&smb_hand_poses);glBindTexture(GL_TEXTURE_2D,smb_hand_poses);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,152,96,0,GL_RGBA,GL_UNSIGNED_BYTE,poses);
}
/* Keep the source coin's silhouette and highlights. Reconstruct the base
 * underneath the baked 1P lettering from the clear parts of its inner bevel. */
static void smb_select_coin_variants(const unsigned char* atlas){
    if(smb_local_coins)return;
    unsigned char* sheet=malloc(4*128*128*4);if(!sheet)return;
    static const float tint[][3]={{.13f,.44f,1.f},{1.f,.68f,.025f},{.04f,.8f,.28f},{.35f,.4f,.5f}};
    for(int y=0;y<128;y++)for(int x=0;x<128;x++){
        const unsigned char* src=atlas+((3760+y)*512+300+x)*4;
        const unsigned char* light=src;
        if(x>=36&&x<94&&y>=39&&y<=88&&hypotf(x-64,y-64)<36)
            light=atlas+((3760+34)*512+300+64+(x-64)/3)*4;
        for(int i=0;i<4;i++){
            unsigned char* dest=sheet+(y*512+i*128+x)*4;
            for(int k=0;k<3;k++)dest[k]=(unsigned char)fminf(255,light[1]*.68f+(light[0]-.68f*light[1])*tint[i][k]);
            dest[3]=src[3];
        }
    }
    glGenTextures(1,&smb_local_coins);glBindTexture(GL_TEXTURE_2D,smb_local_coins);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,512,128,0,GL_RGBA,GL_UNSIGNED_BYTE,sheet);free(sheet);
}
static unsigned char* smb_portrait_pixels;
/* Shade the five posed variants once at atlas upload. Keep the bottom
 * anchored, removing seven rows of headroom without clipping the hand.
 * Feather the light bands so skin, cloth and bright wraps retain detail. */
static void smb_sheik_light(unsigned char* tile){
    for(int y=0;y<188;y++){
        float row=7.f+y*(180.f/187.f);
        int sy=(int)row;
        float t=row-sy;
        for(int x=0;x<136;x++){
            unsigned char* dst=tile+4*(y*952+x);
            const unsigned char* a=tile+4*(sy*952+x);
            const unsigned char* b=sy<187?a+4*952:a;
            float wa=(1-t)*a[3],wb=t*b[3],alpha=wa+wb;
            dst[3]=(unsigned char)(alpha+.5f);
            if(alpha<.5f)continue;
            float rgb[3];
            for(int k=0;k<3;k++)rgb[k]=(wa*a[k]+wb*b[k])/alpha;
            float l=.25f*rgb[0]+.625f*rgb[1]+.125f*rgb[2];
            float gain=.77f+.13f*fminf(1,fmaxf(0,(l-36)/14))+
                      .12f*fminf(1,fmaxf(0,(l-89)/18))+
                      .08f*fminf(1,fmaxf(0,(l-160)/19));
            for(int k=0;k<3;k++){
                float v=(l+(rgb[k]-l)*1.14f)*gain;
                dst[k]=(unsigned char)fminf(255,fmaxf(0,v+.5f));
            }
        }
    }
}
/* The other portrait silhouettes carry a black 109/255 shadow, offset
 * nine texels down and left. Composite behind each Sheik pose in place,
 * bottom-up so every source row still has its original alpha. */
static void smb_sheik_shadows(unsigned char* atlas){
    for(int costume=0;costume<5;costume++){
        unsigned char* tile=atlas+4*(952*188*32+136*costume);
        smb_sheik_light(tile);
        for(int y=187;y>=9;y--)for(int x=0;x<136-9;x++){
            unsigned char* dst=tile+4*(952*y+x);
            unsigned a=dst[3],mask=tile[4*(952*(y-9)+x+9)+3];
            unsigned out=a+((255-a)*mask*109+32512)/65025;
            if(out==a)continue;
            for(int k=0;k<3;k++)dst[k]=(dst[k]*a+out/2)/out;
            dst[3]=out;
        }
    }
}
static GLuint smb_menu_logo,smb_title_sonic,smb_title_dragon;
static GLuint smb_texture_read(unsigned w,unsigned h,FILE* file,unsigned char** retain) {
    unsigned char* pixels=malloc((size_t)w*h*4);if(!pixels||fread(pixels,4,(size_t)w*h,file)!=(size_t)w*h)exit(2);
    if(w==952&&h==6204)smb_sheik_shadows(pixels);
    // Clear just the old 95px logo baked into the shared selection sheet.
    if(smb_menu_logo&&w==960&&h==720)
        for(unsigned y=4;y<99;y++)memset(pixels+(y*w+28)*4,0,95*4);
    if(w==512&&h==4096){smb_select_coin_variants(pixels);smb_cache_hand_poses(pixels);}
    GLuint tex;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    if((w==2048&&h==1024)||(w==1024&&h==1024)||(w==1254&&h==1254)){
        /* The shared font has 64px cells. Filter each 2x2 footprint in
         * straight alpha before sampling at HUD sizes. Stop at 16px cells
         * so letter edges stay separate. Reuse the temporary upload buffer. */
        for(int level=1;level<=2;level++){
            unsigned stride=w*4;
            w/=2;h/=2;
            for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
                const unsigned char* q=pixels+2*y*stride+8*x;
                unsigned char* dst=pixels+4*(y*w+x);
                unsigned a=q[3]+q[7]+q[stride+3]+q[stride+7];
                for(int k=0;k<3;k++){
                    unsigned sum=q[k]*q[3]+q[k+4]*q[7]+q[stride+k]*q[stride+3]+q[stride+k+4]*q[stride+7];
                    dst[k]=a?(sum+a/2)/a:0;
                }
                dst[3]=(a+2)/4;
            }
            glTexImage2D(GL_TEXTURE_2D,level,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        }
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAX_LEVEL,2);
        glTexParameterf(GL_TEXTURE_2D,GL_TEXTURE_LOD_BIAS,-.4f);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    }
    /* The lobby packs only the selected costumes before closing. */
    if(retain)*retain=pixels;
    else free(pixels);
    return tex;
}
static GLuint smb_select_texture(unsigned w,unsigned h,FILE* file){
    return smb_texture_read(w,h,file,NULL);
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
static float smb_ui_pixel=1;
/* The four convex pieces share the same feather on curves and straight
 * dividers. Center it on the existing contour to preserve the gap widths. */
static void smb_emblem_piece(float p[][2],unsigned n,const float color[4]){
    if(n<3)return;
    float normal[196][2],edge[196][2];
    for(unsigned i=0;i<n;i++){
        unsigned j=(i+1)%n;
        float x=p[j][0]-p[i][0],y=p[j][1]-p[i][1];
        float len=fmaxf(.0001f,hypotf(x,y));
        normal[i][0]=y/len;normal[i][1]=-x/len;
    }
    /* A perimeter vertex as the fan origin produces near-degenerate
     * triangles along the arc and bright specks on translucent pieces. */
    float cx=0,cy=0;
    for(unsigned i=0;i<n;i++){cx+=p[i][0];cy+=p[i][1];}
    glColor4fv(color);glBegin(GL_TRIANGLE_FAN);
    glVertex2f(cx/n,cy/n);
    for(unsigned i=0;i<n;i++){
        float *a=normal[(i+n-1)%n],*b=normal[i];
        float d=.74f*smb_ui_pixel/fmaxf(.5f,1+a[0]*b[0]+a[1]*b[1]);
        edge[i][0]=d*(a[0]+b[0]);edge[i][1]=d*(a[1]+b[1]);
        glVertex2f(p[i][0]-edge[i][0],p[i][1]-edge[i][1]);
    }
    glVertex2f(p[0][0]-edge[0][0],p[0][1]-edge[0][1]);
    glEnd();
    glBegin(GL_TRIANGLE_STRIP);
    for(unsigned j=0;j<=n;j++){
        unsigned i=j%n;
        glColor4fv(color);glVertex2f(p[i][0]-edge[i][0],p[i][1]-edge[i][1]);
        glColor4f(color[0],color[1],color[2],0);
        glVertex2f(p[i][0]+edge[i][0],p[i][1]+edge[i][1]);
    }
    glEnd();glColor4fv(color);
}
static void smb_select_disc(float cx,float cy,float radius,float ax,float dx,float ay,float dy) {
    /* Reference proportions: wide divider left of center, thinner divider
     * below center. Four clipped disc sections, never a centered plus sign. */
    float a[196][2],b[196][2],c[196][2],color[4];
    glGetFloatv(GL_CURRENT_COLOR,color);
    for(int i=0;i<192;i++){float t=i*6.28318530718f/192;a[i][0]=cx+radius*cosf(t);a[i][1]=cy+radius*sinf(t);}
    for(int quadrant=0;quadrant<4;quadrant++) {
        int right=quadrant&1,bottom=quadrant&2;
        float vx=cx+radius*(ax+(right?dx:-dx));
        float hy=cy+radius*(ay+(bottom?dy:-dy));
        unsigned n=smb_select_emblem_clip(a,192,b,0,vx,right?1:-1);
        n=smb_select_emblem_clip(b,n,c,1,hy,bottom?1:-1);
        smb_emblem_piece(c,n,color);
    }
}
static void smb_select_emblem(float cx,float cy,float radius){
    smb_select_disc(cx,cy,radius,-.42f,.25f,.34f,.09f);
}
/* The glove and its hit targets share a 960x720 canvas, expanded at wide ratios. */
/* The sweep is painted over the completed layout, beneath the hands.
 * Its travel includes both slanted ends even on ultrawide displays. */
static void smb_mode_gloss(float ex,float ey,int violet,Uint64 start){
    if(!start)return;
    float t=(SDL_GetPerformanceCounter()-start)/(.275f*SDL_GetPerformanceFrequency());
    if(t>=1)return;
    float dir=violet?1:-1,slant=(360+ey)*.36f;
    float reach=480+ex+slant;
    float x=480+dir*(-reach-80+t*(2*reach+360));
    /* A single soft white pulse as the leading edge enters the grid. */
    float pulse=fmaxf(0,1-fabsf(t-.28f)/.21f);
    smb_select_rect(-ex,-ey,960+2*ex,720+2*ey,1,1,1,.11f*pulse*pulse*(3-2*pulse));
    static const float offsets[]={-280,-180,-44,-12,-6,0,80};
    static const float alpha[]={0,.12f,.23f,.2f,.42f,.17f,0};
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<7;i++){
        float px=x+dir*offsets[i];
        if(i==4)glColor4f(1,1,1,alpha[i]);
        else glColor4f(violet?.86f:.60f,violet?.76f:.82f,1,alpha[i]);
        glVertex2f(px+slant,-ey);glVertex2f(px-slant,720+ey);
    }
    glEnd();
}
/* One drawable-pixel coverage ramp around all four edges of a slanted
 * plate. Works in the legacy GL path without enabling scene-wide MSAA. */
static void smb_soft_bar(float x,float y,float w,float h,float skew,
                         float r,float g,float b,float alpha,float shade,float pixel){
    if(w<=0||h<=0||alpha<=0)return;
    float edge=fminf(pixel*.72f,.46f*fminf(w,h));
    float dx=edge*sqrtf(1+skew*skew/(h*h)),slope=skew/h;
    dx=fminf(dx,.48f*w);
    float u[]={0,w,w,0},v[]={0,0,h,h};
    float ix[4],iy[4],ox[4],oy[4];
    for(int k=0;k<4;k++){
        float a=u[k]?-dx:dx,d=v[k]?-edge:edge;
        ix[k]=x+u[k]+a-slope*(v[k]+d);iy[k]=y+v[k]+d;
        ox[k]=x+u[k]-a-slope*(v[k]-d);oy[k]=y+v[k]-d;
    }
    glDisable(GL_TEXTURE_2D);glBegin(GL_QUADS);
    for(int k=0;k<4;k++){
        float light=k<2?1:shade;
        glColor4f(r*light,g*light,b*light,alpha);glVertex2f(ix[k],iy[k]);
    }
    for(int k=0;k<4;k++){
        int next=(k+1)%4;
        float a=k<2?1:shade,bottom=next<2?1:shade;
        glColor4f(r*a,g*a,b*a,alpha);glVertex2f(ix[k],iy[k]);
        glColor4f(r*a,g*a,b*a,0);glVertex2f(ox[k],oy[k]);
        glColor4f(r*bottom,g*bottom,b*bottom,0);glVertex2f(ox[next],oy[next]);
        glColor4f(r*bottom,g*bottom,b*bottom,alpha);glVertex2f(ix[next],iy[next]);
    }
    glEnd();
}
/* Adventure's rolling cobalt hills and gold star trails sit behind the
 * existing panels. Coordinates are in the 960 x 720 menu space. */
static void smb_adventure_sky(float ex,float ey){
    float t=SDL_GetTicks()*.001f;
    glDisable(GL_TEXTURE_2D);
    for(int j=0;j<4;j++){
        glBegin(GL_QUAD_STRIP);
        for(int n=0;n<=80;n++){
            float x=-ex+(960+2*ex)*n/80.f;
            float y=282+78*j+61*sinf(x*.004f+t*.28f+j)+28*cosf(x*.008f-t*.2f);
            glColor4f(.19f,.54f+.08f*j,.95f,.24f);glVertex2f(x,y);
            glColor4f(.07f,.19f,.47f,0);glVertex2f(x,y+140);
        }
        glEnd();
    }
    glBegin(GL_TRIANGLES);
    for(int i=0;i<50;i++){
        float x=fmodf(i*311.f+t*(5+i%4*3),1020+2*ex)-ex-30;
        float y=fmodf(i*159.37f,720+2*ey)-ey+10*sinf(.4f*t+i);
        float size=(i%6?3:11)*(1+.17f*sinf(t*1.5f+i));
        for(int j=0;j<10;j++){
            glColor4f(1,.96f,.74f,.64f);glVertex2f(x,y);
            glColor4f(1,j<4?.7f:.86f,j<4?.24f:.54f,j%2?.22f:.43f);
            for(int k=j;k<=j+1;k++){
                float a=k*.62831853f+.17f*sinf(.62f*t+i),r=size*(k%2?.48f:1);
                glVertex2f(x+r*sinf(a),y-r*cosf(a));
            }
        }
    }
    glEnd();
}
static void smb_select_backdrop(float ex,float ey,int violet) {
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUAD_STRIP);
    float ys[]={-ey,0,250,470,720,720+ey};
    float rgb[][3]={{7,10,23},{10,14,31},{29,49,84},{16,24,46},{7,9,22},{7,9,22}};
    const float plum[][3]={{10,8,21},{16,12,32},{43,31,72},{26,19,47},{12,9,24},{10,8,21}};
    const float cobalt[][3]={{4,10,22},{5,21,38},{17,54,78},{12,33,55},{5,12,28},{4,10,22}};
    const float ember[][3]={{18,7,17},{34,11,26},{82,30,38},{42,16,31},{20,8,19},{18,7,17}};
    if(violet)memcpy(rgb,violet==2?cobalt:violet==3?ember:plum,sizeof rgb);
    for(int i=0;i<6;i++) {
        glColor3f(rgb[i][0]/255,rgb[i][1]/255,rgb[i][2]/255);
        glVertex2f(-ex,ys[i]);glVertex2f(960+ex,ys[i]);
    }
    glEnd();
    if(!violet)smb_adventure_sky(ex,ey);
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

static void smb_show_menu_logo(void){
    if(smb_menu_logo)smb_select_sprite(smb_menu_logo,28,4,95,95,0,0,1024,1024,1024,1024);
}
static void smb_select_roster(GLuint bg,GLuint atlas,const SmbSelectCell* tile,int sheik) {
    smb_show_menu_logo();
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

enum SmbSelectSetting { CSS_NONE, CSS_SAVE, CSS_RECORD, CSS_NEXT_COLOR, CSS_COLOR, CSS_MODE, CSS_STAGE, CSS_COUNT, CSS_LEVEL, CSS_FORM };
typedef struct {int setting,choice,dir;} SmbSelectHit;
static int smb_select_inside(float x,float y,float l,float t,float w,float h) {
    return x>=l&&x<l+w&&y>=t&&y<t+h;
}
// The costume tray accepts wheel input, but only its beveled buttons light up.
typedef struct { int x,y,w,h; } SmbCostumeButton;
static SmbCostumeButton smb_costume_button(int form,int toggle){
    return (SmbCostumeButton){753,(form?482:499)+30*toggle,157,29};
}
static int smb_costume_hit(float x,float y,SmbCostumeButton b){
    float diagonal=(x-b.x)+(y-b.y);
    return smb_select_inside(x,y,b.x,b.y,b.w,b.h)&&diagonal>=8&&diagonal<=b.w+b.h-8;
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
        for(int i=0;i<count;i++)if(smb_select_inside(x,y,310+(runtime?84:62)*i,runtime?420:483,runtime?78:44,runtime?108:61))
            return (SmbSelectHit){CSS_COLOR,i,0};
        if(runtime&&smb_select_inside(x,y,form?431:521,557,142,29))return (SmbSelectHit){CSS_NEXT_COLOR,-1,1};
        if(runtime&&form&&smb_select_inside(x,y,617,557,148,29))return (SmbSelectHit){CSS_FORM,0,0};
        if(!runtime){
            if(smb_select_inside(x,y,270,475,650,76)){
                if(smb_costume_hit(x,y,smb_costume_button(form,0)))return (SmbSelectHit){CSS_NEXT_COLOR,-1,1};
                if(form&&smb_costume_hit(x,y,smb_costume_button(form,1)))return (SmbSelectHit){CSS_FORM,0,0};
                return (SmbSelectHit){CSS_COLOR,-1,0};
            }
            if(smb_select_inside(x,y,270,557,320,39))return (SmbSelectHit){CSS_MODE,-1,x<465?-1:1};
            if(smb_select_inside(x,y,600,557,320,39))return (SmbSelectHit){CSS_STAGE,-1,x<795?-1:1};
            if(smb_select_inside(x,y,270,600,320,39))return (SmbSelectHit){CSS_COUNT,-1,x<465?-1:1};
            if(smb_select_inside(x,y,600,600,320,39))return (SmbSelectHit){CSS_LEVEL,-1,x<795?-1:1};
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
static void r_label(const char*,float,float,float,float);
static int smb_select_hit(SmbSelectCell* cells,float x,float y) {
    for(int i=0;i<32;i++)if(x>=cells[i].x&&x<cells[i].x+cells[i].w&&y>=cells[i].y&&y<cells[i].y+cells[i].h)return i;
    return -1;
}
static float smb_select_axis(int value) {
    float x=value/32767.f,a=fabsf(x);return a<=.18f?0:copysignf((a-.18f)/.82f,x);
}
#define SMB_SELECT_HAND_SCALE .825f
static int local_badge(int port,float x,float y);
static void smb_select_glove(GLuint atlas,float x,float y,int placed,int hover,int port) {
    /* Native Melee IA8 artwork: point outside the roster, open over it, and
     * pinch while carrying the selection token. Keep its original aspect. */
    int pose=placed?(hover>=0?2:0):1;
    static const float hot_x[]={49,40,45},hot_y[]={7,19,8};
    /* Fit the native glove to this denser 33-character roster: its visible
     * silhouette is approximately one cell tall at every uniform UI scale. */
    const float scale=SMB_SELECT_HAND_SCALE;
    float left=x-hot_x[pose]*scale,top=y-hot_y[pose]*scale;
    smb_select_sprite(atlas,left,top,72*scale,96*scale,pose*80,3760,72,96,512,4096);
    if(!local_badge(port,left+36*scale,top+87*scale))
        smb_select_sprite(atlas,left+20*scale,top+78*scale,32*scale,24*scale,240,3760,32,24,512,4096);
}
static void smb_select_hand(GLuint atlas,float x,float y,int placed,int hover) {
    smb_select_glove(atlas,x,y,placed,hover,0);
}


/* Menu-local music, cues and the optional title call. */
#define SMB_TITLE_EXIT_MS 900
#define SMB_TITLE_CALL_GAIN .48f
typedef struct {
    SDL_AudioDeviceID device;Sint16* clip[6];Uint32 frames[6],loop,music_pos,sound_pos;
    const Sint16* call;Uint32 call_frames,call_pos;int skip_call;float call_gain;
    int sound,closing,owned_audio,silent;float fade,fade_step;Uint32 last_sound;unsigned starts[6],wraps;
} SmbSelectAudio;
#if defined(_WIN32) || defined(__APPLE__)
extern void smb_meter_reset(void);
extern void smb_meter_feed(const short*,int,int,unsigned);
extern void smb_meter_read(float*);
#else
static void smb_meter_reset(void){}
static void smb_meter_feed(const short* data,int frames,int native,unsigned delay){}
static void smb_meter_read(float* levels){}
#endif
static int sound_room,preview_override;
static short* preview_pcm;
static unsigned preview_count,preview_at,preview_loop=~0u;
static SDL_atomic_t preview_finished;
static int audio_preview_complete(void){return SDL_AtomicGet(&preview_finished);}
static void smb_select_audio_mix(void* userdata,Uint8* bytes,int length) {
    SmbSelectAudio* a=userdata;Sint16* out=(Sint16*)bytes;memset(bytes,0,length);
    Sint16 meter[1024];
    for(int frame=0;frame<length/4;frame++){
        a->fade=fmaxf(0,fminf(1,a->fade+(a->closing?-a->fade_step:1.f/(32000*.18f))));
        if(a->music_pos>=a->frames[0]){a->music_pos=a->loop;a->wraps++;}
        float voice=0,music=.42f;
        if(a->call_pos<a->call_frames&&a->call_gain>0){
            if(a->skip_call)a->call_gain=fmaxf(0,a->call_gain-SMB_TITLE_CALL_GAIN/3200.f);
            voice=a->call[a->call_pos++]*a->call_gain;
        }
        for(int channel=0;channel<2;channel++){
            float sample=voice+(a->clip[0]?a->clip[0][a->music_pos*2+channel]*music:0);
            if(preview_override){
                sample=preview_at<preview_count?preview_pcm[preview_at++]*.42f:0;
                if(preview_at==preview_count&&preview_loop<preview_count)preview_at=preview_loop;
            }
            // Tap the selected program before adding navigation sounds.
            meter[(frame%512)*2+channel]=a->silent?0:(Sint16)fmaxf(-32768,fminf(32767,sample*a->fade));
            if(a->sound>0&&a->sound_pos<a->frames[a->sound])sample+=a->clip[a->sound][a->sound_pos*2+channel]*(a->sound==5?.34f:.27f);
            sample*=a->fade;if(a->silent)sample=0;
            out[frame*2+channel]=(Sint16)fmaxf(-32768,fminf(32767,sample));
        }
        if(frame%512==511||frame+1==length/4)smb_meter_feed(meter,frame%512+1,0,0);
        if(preview_override&&preview_pcm&&preview_at==preview_count){SDL_AtomicSet(&preview_finished,1);preview_at++;}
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
    smb_meter_reset();
    a->device=SDL_OpenAudioDevice(NULL,0,&want,NULL,0);
    if(a->device){SDL_PauseAudioDevice(a->device,0);fprintf(stderr,"SMB MENU AUDIO start track=menu02.hps frames=%u loop=%u music_gain=0.42 token_sfx_gain=0.27 confirm_gain=0.34 announcer=0\n",a->frames[0],a->loop);}
    else fprintf(stderr,"SMB MENU AUDIO unavailable error=%s\n",SDL_GetError());
}
static void smb_select_audio_play(SmbSelectAudio* a,int sound) {
    if(!a->device||sound<1||sound>5||!a->clip[sound])return;
    Uint32 now=SDL_GetTicks();if(sound==1&&now-a->last_sound<80)return;
    SDL_LockAudioDevice(a->device);a->sound=sound;a->sound_pos=0;a->last_sound=now;a->starts[sound]++;SDL_UnlockAudioDevice(a->device);
}
static const Sint16 smb_title_pcm[]={
#include "sm64_title_call.inc"
};
static void smb_title_voice(SmbSelectAudio* a){
    const Uint32 frames=sizeof smb_title_pcm/sizeof smb_title_pcm[0];
    fprintf(stderr,"SMB TITLE announcer frames=%u enabled=%d\n",frames,!!a->device);
    if(!a->device)return;
    SDL_LockAudioDevice(a->device);
    a->call=smb_title_pcm;a->call_frames=frames;a->call_pos=0;
    a->call_gain=SMB_TITLE_CALL_GAIN;a->skip_call=0;
    SDL_UnlockAudioDevice(a->device);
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
static void smb_title_audio_exit(SmbSelectAudio* a){
    if(!a->device)return;
    // Restart the menu back cue and begin the fade on the same audio buffer.
    SDL_LockAudioDevice(a->device);
    if(a->clip[4]){a->sound=4;a->sound_pos=0;a->starts[4]++;}
    a->skip_call=1;
    a->fade_step=a->fade/(32.f*(SMB_TITLE_EXIT_MS-80));
    a->closing=1;
    SDL_UnlockAudioDevice(a->device);
}
static void smb_select_audio_stop(SmbSelectAudio* a) {
    if(a->device){
        SDL_LockAudioDevice(a->device);
        a->fade_step=1.f/(32000*.04f);a->closing=1;
        SDL_UnlockAudioDevice(a->device);SDL_Delay(50);
        SDL_CloseAudioDevice(a->device);a->device=0;
        fprintf(stderr,"SMB MENU AUDIO stop move=%u pickup=%u place=%u recall=%u confirm=%u loops=%u\n",a->starts[1],a->starts[2],a->starts[3],a->starts[4],a->starts[5],a->wraps);
    }
    a->call=NULL;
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
#define SMB_TITLE_HOLD 1.25f
static int smb_select_quit_elapsed(Uint64 start,Uint64 now,Uint64 frequency) {
    return start&&now>=start&&frequency&&now-start>=SMB_TITLE_HOLD*frequency;
}
static float smb_select_cursor_clamp(float value,float extent,float base) {
    return fmaxf(2-extent,fminf(base+extent-2,value));
}
/* Keep the Windows pointer free until the game has actually regained
 * keyboard focus. The activating click only transfers pointer ownership. */
static int smb_css_away;
static int smb_css_focus(SDL_Window* window,const SDL_Event* e,float* x,float* y,float scale,float ex,float ey){
    if(e->type==SDL_WINDOWEVENT&&e->window.event==SDL_WINDOWEVENT_FOCUS_LOST){
        smb_css_away=1;
        SDL_SetRelativeMouseMode(SDL_FALSE);SDL_SetWindowGrab(window,SDL_FALSE);
        SDL_ShowCursor(SDL_ENABLE);
    }
    if(!smb_css_away)return 0;
    if(e->type==SDL_WINDOWEVENT&&e->window.event==SDL_WINDOWEVENT_FOCUS_GAINED){
        int mx,my;SDL_GetMouseState(&mx,&my);
        *x=smb_select_cursor_clamp(mx/scale-ex,ex,960);
        *y=smb_select_cursor_clamp(my/scale-ey,ey,720);
        SDL_ShowCursor(SDL_DISABLE);SDL_SetRelativeMouseMode(SDL_TRUE);
        smb_css_away=0;
    }
    return 1;
}
static void smb_cursor_delta(float* x,float* y,float dx,float dy,float ex,float ey){
    *x=smb_select_cursor_clamp(*x+dx,ex,960);
    *y=smb_select_cursor_clamp(*y+dy,ey,720);
}
static void smb_cursor_mouse(float* x,float* y,const SDL_MouseMotionEvent* motion,float scale,float ex,float ey){
    if(motion->which==SDL_TOUCH_MOUSEID)return;
    smb_cursor_delta(x,y,motion->xrel*(1.2f/scale),motion->yrel*(1.2f/scale),ex,ey);
}
static void smb_cursor_stick(float* x,float* y,SDL_GameController* pad,float dt,float ex,float ey){
    float dx=smb_select_axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX));
    float dy=smb_select_axis(SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY));
    smb_cursor_delta(x,y,fmaxf(-1,fminf(1,dx))*650*dt,fmaxf(-1,fminf(1,dy))*650*dt,ex,ey);
}
static float smb_cursor_elapsed(Uint64* clock){
    Uint64 now=SDL_GetPerformanceCounter();
    float dt=fminf(.05f,(now-*clock)/(float)SDL_GetPerformanceFrequency());
    *clock=now;return dt;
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
#include "sm64_royale.h"
static void r_draw(void);
static int r_castle_request;
#include "sm64_castle_menu.inc"
/* Share the press and release thresholds across both screens so a held
 * trigger cannot fire a second time when the player switches modes. */
static int smb_select_trigger(const SDL_ControllerAxisEvent* axis,int latch[2]){
    int side=axis->axis==SDL_CONTROLLER_AXIS_TRIGGERLEFT?0:axis->axis==SDL_CONTROLLER_AXIS_TRIGGERRIGHT?1:-1;
    if(side<0)return -1;
    if(axis->value<=2048)latch[side]=0;
    if(axis->value<4096||latch[side])return -1;
    latch[side]=1;
    return side;
}
/* Freeze the last presented world while the selector loads. The two
 * fades use elapsed time, independent of Classic/Smooth simulation rates. */
static Uint64 smb_css_fade_in;
static void smb_css_fade_out(SDL_Window* window){
    int w,h;SDL_GL_GetDrawableSize(window,&w,&h);
    if(w<1||h<1)return;
    glViewport(0,0,w,h);glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(0,w,h,0,-1,1);
    glMatrixMode(GL_MODELVIEW);glLoadIdentity();
    GLuint still;glGenTextures(1,&still);glBindTexture(GL_TEXTURE_2D,still);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glReadBuffer(GL_FRONT);glCopyTexImage2D(GL_TEXTURE_2D,0,GL_RGB,0,0,w,h,0);glReadBuffer(GL_BACK);
    Uint32 start=SDL_GetTicks();
    for(;;){
        float t=fminf(1,(SDL_GetTicks()-start)/180.f);
        smb_select_sprite(still,0,0,w,h,0,h,w,-h,w,h);
        smb_select_rect(0,0,w,h,0,0,0,t*t*(3-2*t));
        SDL_GL_SwapWindow(window);
        if(t>=1)break;
        SDL_Delay(8);
    }
    glDeleteTextures(1,&still);smb_css_fade_in=1;
}
static void smb_css_reveal(float ex,float ey){
    if(!smb_css_fade_in)return;
    Uint64 now=SDL_GetPerformanceCounter();
    if(smb_css_fade_in==1)smb_css_fade_in=now;
    float t=(now-smb_css_fade_in)/(.22f*SDL_GetPerformanceFrequency());
    if(t>=1){smb_css_fade_in=0;return;}
    smb_select_rect(-ex,-ey,960+2*ex,720+2*ey,0,0,0,1-t*t*(3-2*t));
}
#include "sm64_royale_ui.inc"
static void smb_adventure_top(int keys,float ex,float mx,float my,SmbSelectHit hot,int route,int save_mode,int record){
    ui_switch(smb_mode_x(ex),"ROYALE",keys,U_WINE,smb_mode_hit(mx,my,ex));
    ui_panel(U_TIDE,18,83,113,30,royale_adventure_items,smb_select_inside(mx,my,18,83,113,30));
    ui_key(keys?"I":"A",36,98,21);
    r_label(royale_adventure_items?"ITEMS ON":"ITEMS OFF",86,90,15,69);
    ui_guide(keys?"P":"LB / RB","SAVE",190,98,101);
    const char* saves[]={route>=0?"STAGE PROGRESS":"UNLOCKED","CONTINUE","NEW PLAYTHROUGH"};
    for(int i=0;i<3;i++){
        int x=248+166*i,selected=save_mode==i;
        int hover=hot.setting==CSS_SAVE&&hot.choice==i;
        ui_panel(selected?U_WINE:U_NAVY,x+2,83,160,30,selected,hover);
        if(selected){
            ui_stripes(x+9,89,18,3,.6f);
            smb_select_rect(x+9,111,144,2,1,.78f,.3f,1);
        }
        r_label(saves[i],x+82+selected*8,90,16,146-selected*21);
    }
    ui_panel(U_NAVY,752,83,168,30,record,hot.setting==CSS_RECORD);
    ui_key(keys?"R":"VIEW",889,98,44);
    r_circle(769,98,5,1,1,.38f,.4f,1);
    if(!record)r_circle(769,98,3.4f,1,.09f,.13f,.21f,1);
    r_label(record?"RECORD ON":"RECORD OFF",822,90,15,83);
}
/* Follow the Adventure route, including its castle and bonus destinations.
 * Use the same font as the roster controls, never stretch a label texture. */
static const char* smb_start_name(int route){
    static const char* castle[]={"CASTLE START","CASTLE GROUNDS","INSIDE THE CASTLE","CASTLE COURTYARD"};
    static const char* bonus[]={"BOWSER IN THE DARK WORLD","BOWSER IN THE FIRE SEA","BOWSER IN THE SKY",
        "THE PRINCESS'S SECRET SLIDE","CAVERN OF THE METAL CAP","TOWER OF THE WING CAP",
        "VANISH CAP UNDER THE MOAT","WING MARIO OVER THE RAINBOW","THE SECRET AQUARIUM"};
    if(route<3)return castle[route+1];
    return route<18?r_maps[route-3]:bonus[route-18];
}
static void smb_start_label(const char* name,float cx,float cy){
    float width=smb_castle_text_width(name,20,0);
    if(width<=218){
        float h=width>190?20*190/width:20;
        smb_castle_bold(rfont,name,cx,cy-h/2,h,1);
        return;
    }
    char first[64];
    const char* split=NULL;float best=1e6f;
    for(const char* p=name;*p;p++)if(*p==' '){
        float imbalance=fabsf(width*.5f-smb_castle_text_width(p+1,20,0));
        if(imbalance<best){best=imbalance;split=p;}
    }
    if(!split){r_label(name,cx,cy-9,18,190);return;}
    snprintf(first,sizeof first,"%.*s",(int)(split-name),name);
    smb_castle_bold(rfont,first,cx,cy-17,16,1);
    smb_castle_bold(rfont,split+1,cx,cy+1,16,1);
}
static void smb_select_settings(GLuint ui,int keys,SmbSelectHit hot,int mode,int route,int count,int level){
    const int row[]={CSS_MODE,CSS_STAGE,CSS_COUNT,CSS_LEVEL};
    const char* modes[]={"DEFAULT","IMPOSSIBLE","NO MELEE ENEMIES"};
    for(int i=0;i<4;i++){
        int x=i%2?600:270,y=i<2?557:600;
        int h=hot.setting==row[i]?hot.dir:0;
        if(!rfont){
            smb_select_sprite(ui,x,y,320,39,.25f,1456.25f,319.5f,49.5f,1024,2048);
            if(h)smb_select_rect(x+6,y+2,306,35,.64f,.8f,1,.08f);
        }else ui_panel(i==1?U_TIDE:i?U_NAVY:U_WINE,x,y,320,39,i<2,h!=0);
        smb_select_rect(x+71,y+6,1,27,.72f,.86f,1,.42f);
        smb_select_arrows(ui,x+88,x+302,y+20,h);
        if(rfont&&i<2){
            char stage[30];snprintf(stage,sizeof stage,"%02d / 28",route+2);
            r_label(i?stage:"MODE",x+36,y+2,13,57);
            if(!prompt_icon(rfont,i?"D-PAD":"LT / RT",x+36,y+26,52,20))
                smb_select_sprite(ui,x+12,y+15,48,22,.25f,885.25f+keys*136+26*i,55.5f,25.5f,1024,2048);
            smb_start_label(i?smb_start_name(route):modes[mode],x+195,y+19.5f);
            continue;
        }
        smb_select_ui(ui,x+9,y+7,56,26,0,885+keys*136+26*i);
        if(i<2){
            int sy=i?172+(route+1)*32:1070+mode*32;
            smb_select_sprite(ui,x+99,y+5,192,28,440.25f,sy+.25f,i?325.5f:435.5f,29.5f,1024,2048);
        }else if(rfont){
            r_label(i==2?"CPU LIMIT":"CPU LEVEL",x+147,y+11,16,90);
            if(i==3)ui_meter(x+197,y+20,level,9);
            else for(int j=0;j<3;j++)smb_select_rect(x+198+12*j,y+13,9,13,.54f,.93f,1,j<count?1:.22f);
            char value[16];snprintf(value,sizeof value,"%d",i==2?count:level);
            r_label(i==2&&!count?"OFF":value,x+262,y+9,20,44);
        }else{
            smb_select_ui(ui,x+102,y+5,104,30,94,558+32*i);
            smb_select_ui(ui,x+200,y+5,90,30,0,558+32*(i==2?count:level));
        }
    }
}
static void smb_host_select(SDL_Window* window,int runtime) {
    int pause_css=runtime==5||runtime==6;
    if(pause_css)runtime=runtime==6?4:1;
    if(runtime==3){
        r_castle_request=0;smb_host_castle_menu(window);
        if(!r_castle_request)return;
        runtime=4;
    }
#ifdef __APPLE__
    smb_record_menu_update();
#endif
    /* Keep the in-game audio/GL lifetime separate from the menu layout.
     * Both pause destinations and the rematch lobby use the boot CSS. */
    int in_game=runtime!=0,full_return=runtime==4||pause_css,start_royale=runtime==4;
    char previous_profile[SYS_MAX_PATH];
    snprintf(previous_profile,sizeof previous_profile,"%s",fs_writepath);
    const char* configured_mode=getenv("SMB_SAVE_MODE");
    int save_mode=configured_mode&&!strcmp(configured_mode,"new")?2:configured_mode&&!strcmp(configured_mode,"continue")?1:0;
    int record=getenv("SMB_RECORD_AUTO")&&atoi(getenv("SMB_RECORD_AUTO"));
    if(!runtime)smb_record_set_wanted(record);
    if(!runtime&&!getenv("SMB_CHARACTER_SELECT")){smb_select_save_mode(save_mode);return;}
    int route=getenv("SMB_START_STAGE")?atoi(getenv("SMB_START_STAGE")):-1;
    if(route< -1||route>=27)route=-1;
    if(!runtime&&!save_mode&&route<0&&smb_select_can_continue())save_mode=1;
    if(pause_css&&getenv("SMB_SMOKE"))fprintf(stderr,"SMB CSS incoming GL=%u\n",glGetError());
    if(runtime)smb_gl_menu_begin();
    if(pause_css)smb_css_fade_out(window);
    if(pause_css&&getenv("SMB_SMOKE"))fprintf(stderr,"SMB CSS fade GL=%u\n",glGetError());
    FILE* f=fopen(getenv("SMB_SELECTION_ART"),"rb");unsigned header[6];SmbSelectCell cells[33];
    if(!f||fread(header,4,6,f)!=6||memcmp(header,"SSC5",4)||header[1]!=960||header[2]!=720||header[5]!=32||fread(cells,sizeof *cells,32,f)!=32){fprintf(stderr,"SMB SELECT FAIL artwork\n");exit(2);}
    cells[SMB_SHEIK_ROW]=cells[SMB_ZELDA_CELL];
    cells[SMB_SHEIK_ROW].character=19;
    strcpy(cells[SMB_SHEIK_ROW].name,"sheik");
    const char* logo_path=getenv("SMB_LOGO");
    FILE* logo=logo_path?fopen(logo_path,"rb"):NULL;
    if(logo){
        unsigned size[2];
        if(!fseek(logo,0,SEEK_END)&&ftell(logo)==8+1024*1024*4&&!fseek(logo,0,SEEK_SET)&&
           fread(size,4,2,logo)==2&&size[0]==1024&&size[1]==1024){
            smb_menu_logo=smb_select_texture(1024,1024,logo);
            if(getenv("SMB_SMOKE"))fprintf(stderr,"SMB MENU LOGO 1024\n");
        }
        fclose(logo);
    }
    GLuint bg=smb_select_texture(960,720,f),atlas=smb_select_texture(512,4096,f),portraits=smb_texture_read(952,6204,f,&smb_portrait_pixels),ui=0;
    unsigned style[3];
    if(fread(style,4,3,f)!=3||memcmp(style,"SUI2",4)||style[1]!=2048||style[2]!=4096){
        fprintf(stderr,"SMB SELECT FAIL rebuild selection artwork for SUI2\n");exit(2);
    }
    ui=smb_select_texture(style[1],style[2],f);
    SmbSelectAudio menu_audio;smb_select_audio_load(f,&menu_audio);fclose(f);
    extern void smb_result_select_load(const Sint16*,unsigned);
    if(menu_audio.clip[5])smb_result_select_load(menu_audio.clip[5],menu_audio.frames[5]);
    if(runtime){smb_host_world_audio_pause(1);smb_host_menu_native_audio(1);}smb_select_audio_start(&menu_audio);
    int course=runtime||getenv("SMB_COURSE_ENEMIES")!=NULL;
    if(full_return)runtime=0;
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
    if(!in_game&&!automated){
        pick[0]=smb_select_boot_cell();
        sheik[0]=0;costume=0;
        fprintf(stderr,"SMB SELECT BOOT random=%s\n",cells[pick[0]].name);
    }
    SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);SDL_GameControllerEventState(SDL_ENABLE);SDL_GameController* pad=NULL;
    int initial_pad=smb_controller_choose(0);if(initial_pad>=0)pad=SDL_GameControllerOpen(initial_pad);
    SDL_bool saved_relative=SDL_GetRelativeMouseMode(),saved_grab=SDL_GetWindowGrab(window);
    int saved_cursor=SDL_ShowCursor(SDL_QUERY);
    smb_css_away=!automated&&!(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS);
    SDL_SetRelativeMouseMode(smb_css_away?SDL_FALSE:SDL_TRUE);
    SDL_ShowCursor(smb_css_away?SDL_ENABLE:SDL_DISABLE);
    float cursor_x=cells[pick[0]].x+cells[pick[0]].w*.5f,cursor_y=cells[pick[0]].y+cells[pick[0]].h*.5f;
    int pointer=1;Uint32 pad_blocked=0;
    SmbSelectToken pucks[4];for(int i=0;i<4;i++)pucks[i]=(SmbSelectToken){cells[pick[i]].x+cells[pick[i]].w*.5f,cells[pick[i]].y+cells[pick[i]].h*.7f,1,0};
    for(int i=0;i<4;i++)smb_select_token_remember(&pucks[i],cells);
    SmbSelectToken* puck=&pucks[slot];
    if(pad)for(int b=0;b<SDL_CONTROLLER_BUTTON_MAX;b++)if(SDL_GameControllerGetButton(pad,b))pad_blocked|=1u<<b;
    Uint64 cursor_clock=SDL_GetPerformanceCounter(),switch_start=0;
    glUseProgram(0);glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    int battle_room=start_royale||(!in_game&&automated&&getenv("SMB_SMOKE")&&getenv("SMB_ROYALE_TEST")&&!getenv("SMB_R_CASTLE"));
    int have_battle_font=r_font();
    if(!runtime)adventure_item_settings(0);
    int item_open=0,item_cell=R_PRESET,item_pointer=0;
    float item_x=0,item_y=0;
    int party_ui=!runtime&&course&&have_battle_font&&royale_local_available();
    SmbLocalBoard board={0};RoyaleFighter guests[4]={0};
    if(party_ui){
        royale.people|=1;royale.rng=(unsigned)SDL_GetPerformanceCounter()|1;
        if(pad)royale_port(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)),1);
        unsigned used=1u<<pick[0];
        for(int n=1;n<4;n++){
            unsigned c=pick[n];
            while(used&(1u<<c))c=royale_random()%32;
            used|=1u<<c;r_assign(cells,&guests[n],c,sheik[n],0);
        }
        local_open(&board,cells,&menu_audio,guests,0);
        if(automated&&!battle_room)local_check(&board);
    }
    int menu_quit=!getenv("SMB_MENU_QUIT")||atoi(getenv("SMB_MENU_QUIT"));Uint64 quit_hold=0;int b_cancel_on_release=0;
    CareerView stats={0};
    MenuHold adventure_hold={0};
    int keys=!pad,trigger_latch[2]={0};unsigned ticks=0;int done=0,cancel=0,quit=0,last_token_hover=-1;fprintf(stderr,"SMB SELECT OPEN native_portraits=32 forms=33 window=sm64 editable_slots=4\n");
    int title_key=0,show_title=!in_game&&have_battle_font&&(!automated||(getenv("SMB_SMOKE")&&getenv("SMB_TITLE_TEST")));
    fprintf(stderr,"SMB SELECT CONTEXT runtime=%d costume=%d\n",runtime,costume);
    while(!done) {
#ifdef __APPLE__
        if(!runtime)record=smb_record_wanted();
        smb_record_menu_update();
#endif
        if(show_title){
            show_title=0;quit_hold=0;b_cancel_on_release=0;title_key=0;
            int route=smb_title(window,bg,atlas,&menu_audio,automated,battle_room,cells);
            if(!route){quit=1;goto cleanup;}
            battle_room=route==2;
            if(!puck->placed){
                puck->x=puck->last_x;puck->y=puck->last_y;smb_select_token_place(puck,cells);
            }
            cursor_clock=SDL_GetPerformanceCounter();pad_blocked=0;
        }
        if(battle_room){
            battle_room=0;
            if(have_battle_font&&royale_local_available()){
                r_init(cells,pick[0],sheik[0],costume,pad);
                if(party_ui)for(int n=1;n<4;n++)if(board.people&(1u<<n))royale.p[n]=guests[n];
                board.hand[0].x=cursor_x;board.hand[0].y=cursor_y;
                int lobby=r_lobby(window,cells,bg,atlas,portraits,runtime,&menu_audio,trigger_latch,&keys,
                                  runtime?NULL:&board,&cursor_clock);
                if(lobby<0){quit=1;goto cleanup;}
                if(lobby){
                    pick[0]=royale.p[0].cell;sheik[0]=royale.p[0].form;costume=royale.p[0].costume;
                    route=-1;save_mode=0;done=1;
                    if(in_game)goto cleanup;
                    break;
                }
                cursor_x=board.hand[0].x;cursor_y=board.hand[0].y;
                title_key=0;quit_hold=0;b_cancel_on_release=0;
                switch_start=SDL_GetPerformanceCounter();
                if(party_ui){
                    for(int n=1;n<4;n++)if(royale.people&(1u<<n)){
                        local_release(&board,n);guests[n]=royale.p[n];local_center(&board,n,0);
                    }
                }
            }
            if(runtime){cancel=1;goto cleanup;}
        }
        int prior_record=record;
        int ww,wh,w,h;SDL_GetWindowSize(window,&ww,&wh);SDL_GL_GetDrawableSize(window,&w,&h);
        if(ww<=0||wh<=0||w<=0||h<=0){SDL_Delay(16);continue;}
        float scale=fminf(ww/960.f,wh/720.f),ox=(ww-960*scale)*.5f,oy=(wh-720*scale)*.5f;
        float ex=ox/scale,ey=oy/scale;
        if(pad&&!SDL_GameControllerGetAttached(pad)){SDL_GameControllerClose(pad);pad=NULL;pad_blocked=0;trigger_latch[0]=trigger_latch[1]=0;}
        int candidate=smb_controller_choose(0);
        if(!party_ui&&pad&&candidate>=0&&smb_controller_preferred(candidate)&&SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))!=SDL_JoystickGetDeviceInstanceID(candidate)){SDL_GameControllerClose(pad);pad=NULL;pad_blocked=0;trigger_latch[0]=trigger_latch[1]=0;}
        if(!pad&&candidate>=0){int i=candidate;
            pad=SDL_GameControllerOpen(i);if(pad){pointer=1;pad_blocked=0;for(int b=0;b<SDL_CONTROLLER_BUTTON_MAX;b++)if(SDL_GameControllerGetButton(pad,b))pad_blocked|=1u<<b;fprintf(stderr,"SMB SELECT CONTROLLER connected=%s\n",SDL_GameControllerName(pad));}
        }
        float dt=smb_cursor_elapsed(&cursor_clock);
        if(item_open){
            if(pad&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)){
                float x=item_x,y=item_y;
                smb_cursor_stick(&item_x,&item_y,pad,dt,ex,ey);
                if(x!=item_x||y!=item_y){
                    item_pointer=1;keys=0;
                    int hit=r_switch_cell(item_x,item_y);
                    if(hit>=0&&hit!=item_cell){item_cell=hit;smb_select_audio_play(&menu_audio,1);}
                }
            }
        }
        if(!item_open&&!runtime&&have_battle_font)career_poll(&stats,career_held(pad),cursor_x,cursor_y);
        if(stats.open){quit_hold=0;b_cancel_on_release=0;}
        if(party_ui){
            if(pad&&!royale_controller(0))royale_port(SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)),1);
            if(!item_open&&!stats.open)local_step(&board,dt,ex,ey,!automated&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS));
        }
        if((!title_key&&!pad)||!(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)){title_key=0;quit_hold=0;b_cancel_on_release=0;}
        if(!item_open&&!automated&&pad&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS))
            smb_cursor_stick(stats.open?&stats.x:&cursor_x,stats.open?&stats.y:&cursor_y,pad,dt,ex,ey);
        int check_items=automated&&getenv("SMB_SMOKE")&&getenv("SMB_ADVENTURE_SWITCH_TEST")&&getenv("SMB_R_PATH");
        if(check_items&&ticks>=3&&ticks<=9){
            static const SDL_Scancode script[]={SDL_SCANCODE_I,SDL_SCANCODE_RETURN,SDL_SCANCODE_RETURN,
                SDL_SCANCODE_RIGHT,SDL_SCANCODE_RETURN,SDL_SCANCODE_RIGHT,SDL_SCANCODE_RETURN};
            SDL_Event key={0};key.type=SDL_KEYDOWN;key.key.keysym.scancode=script[ticks-3];SDL_PushEvent(&key);
        }
        SDL_Event e;while(!done&&menu_event(&adventure_hold,&e,automated||runtime||stats.open?0:item_open?6:2,
                item_open&&(item_cell==R_PRESET||item_cell==R_FREQUENCY),NULL)) {
            if(adventure_hold.again&&e.type==SDL_CONTROLLERAXISMOTION)
                trigger_latch[e.caxis.axis==SDL_CONTROLLER_AXIS_TRIGGERRIGHT]=0;
            if(e.type==SDL_QUIT){quit=1;done=1;break;}
            if(item_open){
                if(smb_css_focus(window,&e,&item_x,&item_y,scale,ex,ey))continue;
                if(e.type==SDL_CONTROLLERBUTTONUP)pad_blocked&=~(1u<<e.cbutton.button);
                if(e.type==SDL_CONTROLLERBUTTONDOWN)keys=0;
                if(e.type==SDL_KEYDOWN||e.type==SDL_MOUSEMOTION)keys=1;
                r_switch_event(e,&menu_audio,scale,ex,ey,&item_open,&item_cell,&item_pointer,&item_x,&item_y,1);
                if(!item_open)adventure_item_settings(1);
                continue;
            }
            if(!automated&&smb_css_focus(window,&e,stats.open?&stats.x:&cursor_x,stats.open?&stats.y:&cursor_y,scale,ex,ey))continue;
            if(!automated&&!runtime&&have_battle_font){
                if(stats.open&&e.type==SDL_MOUSEMOTION)smb_cursor_mouse(&stats.x,&stats.y,&e.motion,scale,ex,ey);
                if(stats.open&&e.type==SDL_CONTROLLERBUTTONUP)pad_blocked&=~(1u<<e.cbutton.button);
                float sx=stats.open?stats.x:cursor_x,sy=stats.open?stats.y:cursor_y;
                if((stats.open||e.type!=SDL_CONTROLLERBUTTONDOWN||
                    (pad&&e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))))&&
                   career_event(&stats,&e,sx,sy,career_hot(sx,sy))){
                    cursor_x=stats.x;cursor_y=stats.y;
                    quit_hold=0;b_cancel_on_release=0;continue;
                }
            }
            if(automated&&!(check_items&&e.type==SDL_KEYDOWN&&e.key.keysym.scancode==SDL_SCANCODE_I))continue; /* Deterministic smoke choice, independent of a live controller. */
            if(party_ui){
                int who=local_event(&board,&e);
                if(who==-2)continue;
                if(who>0){
                    if(e.type==SDL_CONTROLLERBUTTONDOWN)local_guest_button(&board,who,e.cbutton.button);
                    continue;
                }
            }
            if(e.type==SDL_KEYDOWN||e.type==SDL_MOUSEBUTTONDOWN)keys=1;
            if(e.type==SDL_CONTROLLERBUTTONDOWN||(e.type==SDL_CONTROLLERAXISMOTION&&abs(e.caxis.value)>=4096))keys=0;
            int move=0,route_move=0;
            if(e.type==SDL_MOUSEMOTION)smb_cursor_mouse(&cursor_x,&cursor_y,&e.motion,scale,ex,ey);
            if(e.type==SDL_CONTROLLERBUTTONUP&&pad&&e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad)))pad_blocked&=~(1u<<e.cbutton.button);
            if(e.type==SDL_CONTROLLERBUTTONUP&&pad&&e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))&&e.cbutton.button==SDL_CONTROLLER_BUTTON_B){
                quit_hold=0;if(b_cancel_on_release){cancel=1;done=1;}b_cancel_on_release=0;
            }
            if(e.type==SDL_KEYUP&&title_key&&e.key.keysym.scancode==title_key){quit_hold=0;title_key=0;}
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
                    case SDL_SCANCODE_N:if(!runtime){cpu_limit=local_cpu_step(&board,cpu_limit,(e.key.keysym.mod&KMOD_SHIFT)?-1:1);if(cpu_limit&&encounter_mode==2)encounter_mode=0;}break;
                    case SDL_SCANCODE_L:if(!runtime)cpu_level=(cpu_level-1+((e.key.keysym.mod&KMOD_SHIFT)?8:1))%9+1;break;
                    case SDL_SCANCODE_M:if(runtime)break;if(course)encounter_mode=(encounter_mode+1)%3;break;
                    case SDL_SCANCODE_C:if(course)break;cpus=(cpus+1)%4;if(slot>cpus)slot=0;break;
                    case SDL_SCANCODE_V:if(slot==0)smb_select_costume(&costume,cells[pick[0]].costumes,(e.key.keysym.mod&KMOD_SHIFT)?-1:1);break;
                    case SDL_SCANCODE_Z:if(cells[pick[slot]].character==18)sheik[slot]=!sheik[slot];break;
                    case SDL_SCANCODE_RETURN:case SDL_SCANCODE_SPACE:if(puck->placed)done=1;break;
                    case SDL_SCANCODE_B:case SDL_SCANCODE_BACKSPACE:case SDL_SCANCODE_ESCAPE:
                        if(runtime){if(e.key.keysym.scancode==SDL_SCANCODE_ESCAPE){cancel=1;done=1;}break;}
                        title_key=e.key.keysym.scancode;quit_hold=SDL_GetPerformanceCounter();break;
                    default:break;
                }
            }
            int pad_down=e.type==SDL_CONTROLLERBUTTONDOWN&&pad&&e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad));
            if(pad_down&&(pad_blocked&(1u<<e.cbutton.button)))continue;
            int click=e.type==SDL_MOUSEBUTTONDOWN&&e.button.button==SDL_BUTTON_LEFT;
            int activate=click||(pad_down&&e.cbutton.button==SDL_CONTROLLER_BUTTON_A);
            if(!runtime&&have_battle_font&&
               ((e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.scancode==SDL_SCANCODE_F2)||
                (pad_down&&e.cbutton.button==SDL_CONTROLLER_BUTTON_LEFTSTICK)||
                (activate&&smb_mode_hit(cursor_x,cursor_y,ex)))){
                if(!party_ui||local_ready(&board))battle_room=1;break;
            }
            if(!runtime&&have_battle_font&&((e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.scancode==SDL_SCANCODE_I)||
               (activate&&cursor_x>=18&&cursor_x<131&&cursor_y>=81&&cursor_y<114))){
                item_open=1;item_cell=R_PRESET;item_pointer=0;
                r_item_center(item_cell,&item_x,&item_y);
                quit_hold=0;b_cancel_on_release=0;smb_select_audio_play(&menu_audio,3);continue;
            }
            int wheel=e.type==SDL_MOUSEWHEEL&&e.wheel.y!=0;
            if(activate||wheel){
                float x=cursor_x,y=cursor_y;
                if(activate&&(menu_quit||!runtime)&&smb_select_quit_hit(x,y,ex)){
                    if(!runtime){show_title=1;break;}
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
                    case CSS_NEXT_COLOR:
                    case CSS_COLOR:
                        if(slot==0){
                            if(step)smb_select_costume(&costume,cells[pick[0]].costumes,step);
                            else if(hit.choice>=0)costume=hit.choice;
                        }
                        break;
                    case CSS_MODE:encounter_mode=(encounter_mode+3+step)%3;break;
                    case CSS_COUNT:
                        cpu_limit=local_cpu_step(&board,cpu_limit,step);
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


                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_B){title_key=0;if(menu_quit||!runtime)quit_hold=SDL_GetPerformanceCounter();if(puck->placed){puck->placed=0;puck->recalling=1;smb_select_audio_play(&menu_audio,4);fprintf(stderr,"SMB SELECT TOKEN recall=B\n");}else if(runtime&&!puck->recalling){b_cancel_on_release=1;}}
                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_BACK){if(runtime){cancel=1;done=1;}else record=!record;}
                if(!runtime&&e.cbutton.button==SDL_CONTROLLER_BUTTON_LEFTSHOULDER){save_mode=(save_mode+2)%3;route=-1;}
                if(!runtime&&e.cbutton.button==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER){save_mode=(save_mode+1)%3;route=-1;}

                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_START&&puck->placed)done=1;
                if(!runtime&&course&&e.cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_UP){cpu_limit=local_cpu_step(&board,cpu_limit,1);if(cpu_limit&&encounter_mode==2)encounter_mode=0;}
                if(!runtime&&course&&e.cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_DOWN)cpu_level=cpu_level%9+1;
                if(!runtime&&course&&e.cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_LEFT)route_move=-1;
                if(!runtime&&course&&e.cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_RIGHT)route_move=1;
                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_X&&slot==0)smb_select_costume(&costume,cells[pick[0]].costumes,1);
                if(e.cbutton.button==SDL_CONTROLLER_BUTTON_Y&&slot==0)smb_select_costume(&costume,cells[pick[0]].costumes,-1);
            }
            if(e.type==SDL_CONTROLLERAXISMOTION&&pad&&e.caxis.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad))&&slot==0) {
                int side=smb_select_trigger(&e.caxis,trigger_latch);
                if(side>=0&&!runtime&&course)encounter_mode=(encounter_mode+(side?1:2))%3;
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
        if(stats.open){cursor_x=stats.x;cursor_y=stats.y;}
        if(quit_hold&&(title_key?SDL_GetKeyboardState(NULL)[title_key]:pad&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_B))&&
           (runtime?SDL_GetPerformanceCounter()-quit_hold>=3*SDL_GetPerformanceFrequency():
                    smb_select_quit_elapsed(quit_hold,SDL_GetPerformanceCounter(),SDL_GetPerformanceFrequency()))){
            if(runtime){quit=1;done=1;}else show_title=1;
        }
        if(show_title){smb_select_audio_play(&menu_audio,4);continue;}
        if(!runtime&&record!=prior_record)smb_record_set_wanted(record);
        if(battle_room)continue;
        if(!item_open&&form_up(pad,0)&&!stats.open&&!automated&&(SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)&&pick[slot]==SMB_ZELDA_CELL)
            sheik[slot]=!sheik[slot];
        /* The pinch is five sprite pixels left and seven below the hand hotspot. */
        if(!stats.open)smb_select_token_step(puck,cursor_x-5*SMB_SELECT_HAND_SCALE,
                              cursor_y+7*SMB_SELECT_HAND_SCALE,dt);
        int token_hover=smb_select_hit(cells,puck->x,puck->y);
        if(!stats.open&&!puck->placed&&!puck->recalling&&token_hover>=0&&token_hover!=last_token_hover)smb_select_audio_play(&menu_audio,1);
        if(!stats.open&&!puck->placed&&!puck->recalling&&token_hover>=0){
            smb_select_token_remember(puck,cells);
            smb_select_pick(&pick[slot],token_hover,slot==0?&costume:NULL,&form_costume);
        }
        last_token_hover=token_hover;
        int all_set=puck->placed&&(!party_ui||local_ready(&board));
        if(done&&!quit&&!cancel&&party_ui&&!local_ready(&board))done=0;
        if(done&&!quit&&!cancel&&puck->placed)smb_select_audio_play(&menu_audio,runtime?3:5);

        SDL_ShowCursor(smb_css_away?SDL_ENABLE:SDL_DISABLE);
        glViewport(0,0,w,h);glClearColor(.025f,.035f,.055f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);glLoadIdentity();glOrtho(-ex,960+ex,720+ey,-ey,-1,1);glMatrixMode(GL_MODELVIEW);glLoadIdentity();
        smb_ui_pixel=(720+2*ey)/h;
        smb_select_backdrop(ex,ey,0);
        smb_select_roster(bg,atlas,&cells[SMB_ZELDA_CELL],sheik[slot]);
        if(!pad)keys=1;
        int form=cells[pick[0]].character==18;
        SmbSelectHit hot=smb_select_control(cursor_x,cursor_y,runtime,course,cells[pick[0]].costumes,form);
        smb_select_ui(ui,230,5,500,54,0,0);
        smb_select_ui(ui,230,57,500,16,0,56+17*(pause_css?0:runtime?runtime:course?0:3));
        const int keyboard_prompts=prompt_device(pad,keys);
        if(!runtime&&have_battle_font)smb_adventure_top(keyboard_prompts,ex,cursor_x,cursor_y,hot,route,save_mode,record);
        else if(!runtime){
            smb_select_ui(ui,140,89,58,20,630+64*keyboard_prompts,5);
            smb_select_ui(ui,198,84,50,28,756,0);
            for(int i=0;i<3;i++) {
                int x=248+i*166;
                smb_select_ui(ui,x,83,164,30,512+(save_mode==i)*166,38+32*(!i&&route>=0?3:i));
                if(hot.setting==CSS_SAVE&&hot.choice==i)smb_select_rect(x+7,85,149,26,1,1,1,.13f);
            }
            smb_select_ui(ui,752,83,168,30,848,38+32*!!record);
            smb_select_ui(ui,866,89,42,20,898,105+23*keyboard_prompts);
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
            if(have_battle_font){
                ui_panel(U_WINE,x,373,212,28,1,0);
                if(i<=cpus)ui_portrait_backdrop(x+1,405,209,205,i);
            }
            smb_select_ui(ui,x+10,374,200,28,0,403+(runtime==2?4:i)*30);
            if(!course&&i==slot)smb_select_rect(x,402,212,3,1,.75f,.2f,1);
            if(i<=cpus){
                unsigned row=smb_select_row(pick[i],sheik[i]),outfit=i?0:costume;
                smb_select_portrait(portraits,x+32,406,148,204,outfit,row);
                if(have_battle_font)ui_panel(U_NAVY,x,610,210,26,0,0);
                else smb_select_rect(x,610,210,26,.03f,.045f,.095f,.91f);
                if(have_battle_font&&!strcmp(cells[row].name,"diddy"))
                    r_label(smb_fighter_label(cells[row].name),x+106,611,24,197);
                else smb_select_ui(ui,x+2,609,208,28,224,128+row*32);
            }else smb_select_ui(ui,x+6,490,200,28,800,1196);
        }
        smb_select_arrows(ui,55,237,510,hot.setting==CSS_COLOR?hot.dir:0);
        if(course){
            if(!runtime){
                int active_cpus=encounter_mode==2?0:cpu_limit;
                if(party_ui){
                    active_cpus=local_cpu_count(&board,active_cpus);
                    local_cards(&board,portraits,active_cpus);
                }
                if(have_battle_font){
                    ui_panel(U_NAVY,270,475,650,76,0,0);
                    ui_stripes(278,484,58,4,.16f);
                    smb_select_rect(744,484,1,58,.51f,.68f,.97f,.34f);
                }else smb_select_ui(ui,270,475,650,76,0,1512);
                smb_select_settings(ui,keyboard_prompts,hot,encounter_mode,route,active_cpus,cpu_level);
            }
            else if(have_battle_font){
                ui_panel(U_NAVY,270,390,650,220,0,0);
                ui_stripes(279,407,182,5,.065f);
                ui_stripes(834,407,182,5,.065f);
            }else smb_select_ui(ui,270,390,650,220,0,1700);
            int x=runtime?(form?432:522):762,y=runtime?561:form?487:504;
            if(have_battle_font){
                if(!runtime){
                    SmbCostumeButton color=smb_costume_button(form,0),toggle=smb_costume_button(form,1);
                    ui_panel(U_NAVY,color.x,color.y,color.w,color.h,hot.setting==CSS_NEXT_COLOR,0);
                    if(form)ui_panel(U_WINE,toggle.x,toggle.y,toggle.w,toggle.h,hot.setting==CSS_FORM,0);
                }
                ui_guide(keyboard_prompts?"V":"X / Y","COLOR",runtime?x+70:831,y+10,142);
                if(form)ui_guide(keyboard_prompts?"Z":"RS UP","SWITCH FORM",runtime?691:831,runtime?y+10:y+40,148);
            }else{
                smb_select_ui(ui,x,y,56,20,0,992+keyboard_prompts*136);
                smb_select_ui(ui,x+62,y-6,86,30,94,686);
                if(form){
                    int dx=runtime?180:0,dy=runtime?0:30;
                    smb_select_ui(ui,x+8+dx,y+dy,40,20,65,888+keyboard_prompts*136);
                    smb_select_ui(ui,x+53+dx,y+dy-4,100,26,110,884+keyboard_prompts*136);
                }
            }
            for(unsigned k=0;k<cells[pick[0]].costumes;k++) {
                float step=runtime?84:62,cw=runtime?78:44,ch=cw*188/136,top=runtime?420:483,left=310+k*step;
                int chosen=k==(unsigned)costume;
                if(chosen)smb_select_round_gradient(left-3,top-3,cw+6,ch+6,4,1,.79f,.28f);
                smb_select_rect(left,top,cw,ch,.12f,.16f,.25f,1);
                smb_select_portrait(portraits,left,top,cw,ch,k,smb_select_row(pick[0],sheik[0]));
                if(!chosen)smb_select_hover(cursor_x,cursor_y,left,top,cw,ch,3,.18f);
            }
        }
        if(have_battle_font){
            const char* title=runtime==2?"SPAWN ENEMY":runtime&&!pause_css?"READY TO FIGHT":"READY TO ADVENTURE";
            ui_launch(28,646,904,all_set?title:"CHOOSE A FIGHTER",keyboard_prompts?"ENTER":"START",
                      all_set,smb_select_inside(cursor_x,cursor_y,28,646,904,46));
            int join=party_ui&&board.people!=15;
            ui_guide(keyboard_prompts?"MOUSE":"STICK","MOVE",join?133:209,706,155);
            ui_guide(keyboard_prompts?"CLICK":"A",puck->placed?"PICK UP":"PLACE",join?329:480,706,155);
            ui_guide(keyboard_prompts?(runtime?"ESC":"WHEEL"):"B",keyboard_prompts?(runtime?"BACK":"SCROLL"):"RECALL",join?520:747,706,155);
            if(join)ui_guide("START","P2-P4 JOIN",784,706,235);
            if(runtime&&!keyboard_prompts)ui_guide("VIEW","BACK",888,706,122);
        }else{
            smb_select_ui(ui,28,646,904,46,0,all_set?1596:1648);
            smb_select_ui(ui,220,647,520,44,0,1200+46*(all_set?runtime:3));
            if(all_set){
                smb_select_ui(ui,68,659,62,20,540,1200+keyboard_prompts*26);
                smb_select_hover(cursor_x,cursor_y,39,648,880,41,5,.1f);
            }
            /* Show only relevant actions, with the same alignment for pad and mouse. */
            int left=runtime&&!keyboard_prompts?161:party_ui?154:245;
            smb_select_ui(ui,left,697,60,20,814,1230+keyboard_prompts*26);
            smb_select_ui(ui,left+68,693,90,26,662,1196+5*26);
            smb_select_ui(ui,left+164,697,48,20,610,1200+keyboard_prompts*52);
            smb_select_ui(ui,left+220,693,100,26,662,1196+(!puck->placed)*26);
            if(keyboard_prompts&&!runtime&&course){
                smb_select_ui(ui,left+335,697,60,20,814,1282);
                smb_select_ui(ui,left+403,693,90,26,662,1196+6*26);
            }else{
                smb_select_ui(ui,left+335,697,48,20,610,1200+26*(keyboard_prompts?4:1));
                smb_select_ui(ui,left+391,693,100,26,662,1196+26*(keyboard_prompts?3:2));
            }
            if(runtime&&!keyboard_prompts){
                smb_select_ui(ui,left+505,697,48,20,610,1278);
                smb_select_ui(ui,left+561,693,100,26,662,1274);
            }
        }
        if(!runtime&&have_battle_font){
            smb_title_button(ex,keyboard_prompts,!stats.open&&smb_select_quit_hit(cursor_x,cursor_y,ex),quit_hold);
        }else if(menu_quit){
            float qx=838+ex;
            if(have_battle_font){
                int hover=smb_select_quit_hit(cursor_x,cursor_y,ex);
                ui_panel(U_NAVY,qx,25,100,34,hover,hover);
                ui_key(keyboard_prompts?(runtime?"X":"ESC"):"B",qx+24,42,32);
                r_label(keyboard_prompts?"QUIT":"HOLD QUIT",qx+68,35,14,54);
            }else{
                smb_select_ui(ui,qx,25,100,34,520,0);
                smb_select_hover(cursor_x,cursor_y,qx,25,100,34,5,.14f);
            }
            if(quit_hold){
                float progress=fminf(1,(SDL_GetPerformanceCounter()-quit_hold)/(3.f*SDL_GetPerformanceFrequency()));
                smb_select_rect(qx,62,100*progress,3,.85f,.17f,.28f,1);
            }
        }


        if(party_ui)local_draw_tokens(&board,atlas);
        smb_select_token_draw(atlas,puck);
        smb_mode_gloss(ex,ey,0,switch_start);
        int showing_stats=0;
        if(have_battle_font&&!runtime){
            int show=stats.open;
            int over_stats=!smb_css_away&&career_hot(show?stats.x:cursor_x,show?stats.y:cursor_y);
            ui_panel(U_TIDE,135,20,94,42,show,over_stats);
            career_hint(rfont,!keyboard_prompts,135,20,94,42);
            showing_stats=show;
            if(show){
                int row=smb_select_row(pick[0],sheik[0]);
                glPushMatrix();glScalef(1.5f,1.5f,1);
                career_card(rfont,portraits,cells[row].name,row,costume,stats.x/1.5f,stats.y/1.5f,stats.pinned);
                glPopMatrix();
                if(!smb_css_away)smb_select_hand(atlas,stats.x,stats.y,1,-1);
            }
        }
        if(!showing_stats&&party_ui)local_draw_hands(&board,atlas);
        if(!showing_stats&&pointer&&!smb_css_away){
            int hover=smb_select_hit(cells,cursor_x,cursor_y);
            smb_select_hand(atlas,cursor_x,cursor_y,puck->placed,hover);
        }
        if((in_game||getenv("SMB_PICKER_CAPTURE"))&&ticks==10&&getenv("SMB_MENU_CAPTURE")) {
            unsigned dims[2]={(unsigned)w,(unsigned)h};unsigned char* pixels=malloc((size_t)w*h*4);
            if(pixels){glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);FILE* capture=fopen(getenv("SMB_MENU_CAPTURE"),"wb");if(capture){fwrite(dims,4,2,capture);fwrite(pixels,4,(size_t)w*h,capture);fclose(capture);}free(pixels);}
        }
        if(item_open){
            r_item_panel_mode(item_pointer?r_switch_cell(item_x,item_y):item_cell,ex,ey,1);
            if(check_items&&ticks==7)r_snapshot("adventure-items",w,h);
            if(item_pointer&&!smb_css_away)smb_select_hand(atlas,item_x,item_y,1,-1);
        }
        smb_css_reveal(ex,ey);
        SDL_GL_SwapWindow(window);ticks++;
        if(automated&&ticks==20){
            if(full_return){
                fprintf(stderr,"SMB FULL CSS course=%d party=%d runtime=%d pause=%d\n",course,party_ui,runtime,pause_css);
                if(getenv("SMB_R_PATH"))r_snapshot("full",w,h);
            }
            done=1;
        }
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
    if(!full_return&&royale.state)cpus=0;
    else if(party_ui){
        local_commit_party(&board);
        cpus=local_cpu_count(&board,cpus);
        setenv("SMB_RANDOM_LOCAL_CPUS","1",1);
    }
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
    if(full_return)royale_adventure_start(cells[smb_select_row(pick[0],sheik[0])].character,costume,route,strcmp(previous_profile,fs_writepath)!=0);
cleanup:
    if(party_ui)local_close(&board);
    smb_css_away=0;
    if(!quit&&!cancel)smb_select_audio_finish_confirm(&menu_audio);
    smb_select_audio_stop(&menu_audio);if(in_game){smb_host_menu_native_audio(0);smb_host_world_audio_pause(0);}
    if(pad)SDL_GameControllerClose(pad);
    if(!automated&&(quit||!saved_relative))smb_select_release_pointer(window,cursor_x,cursor_y,960,720);
    if(!quit){SDL_SetWindowGrab(window,saved_grab);SDL_SetRelativeMouseMode(saved_relative);}
    SDL_ShowCursor(saved_cursor);
    free(smb_portrait_pixels);smb_portrait_pixels=NULL;
    if(smb_menu_logo){glDeleteTextures(1,&smb_menu_logo);smb_menu_logo=0;}
    glDeleteTextures(1,&bg);glDeleteTextures(1,&atlas);glDeleteTextures(1,&portraits);if(ui)glDeleteTextures(1,&ui);
    glDisable(GL_BLEND);glDisable(GL_TEXTURE_2D);SDL_FlushEvents(SDL_KEYDOWN,SDL_KEYUP);
    smb_css_fade_in=0;
    if(in_game){smb_gl_menu_end();fprintf(stderr,"SMB SELECT CLOSE gl_error=%u\n",(unsigned)glGetError());}
    if(quit)exit(0);
}

static void smb_host_character_select(SDL_Window* window){smb_host_select(window,0);}
#endif
