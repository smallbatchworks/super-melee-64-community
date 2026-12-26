/* Both engines share the same render resolution and depth buffer. Respect
 * explicit native 4K requests and retain adaptive tiers for auto mode. */
#ifndef SMB_VIDEO_PRESENT_RATE
#define SMB_VIDEO_PRESENT_RATE 30
#endif
static GLuint smb_video_fbo,smb_video_color,smb_video_depth;
static int smb_video_w,smb_video_h,smb_video_alloc_w,smb_video_alloc_h,smb_video_direct;
static Uint64 smb_video_begin,smb_video_previous;
static double smb_video_work[300],smb_video_period[300];
static unsigned smb_video_samples;
/* Increase detail only with sustained GPU headroom. Resizing an FBO every
 * frame would hitch, so use whole tiers with asymmetric hysteresis. */
static int smb_tier=1,smb_headroom,smb_slow;
static const int smb_heights[]={720,900,1080,1440,2160};
static int smb_video_compare(const void* a,const void* b){double x=*(const double*)a,y=*(const double*)b;return (x>y)-(x<y);}
static void smb_video_dimensions(SDL_Window* window,int* w,int* h) {
    SDL_GL_GetDrawableSize(window,w,h);
    int exact=getenv("SMB_RENDER_HEIGHT")?atoi(getenv("SMB_RENDER_HEIGHT")):0;
    extern int smb_royale_live(void);
    if(smb_royale_live()&&*h>0){
        int cap=smb_heights[smb_tier];
        if(exact==2160||(getenv("SMB_SMOKE")&&getenv("SMB_R_FIXED")))cap=2160;
        int requested=exact>=360&&exact<=2160?exact:*h;
        if(requested>cap){*w=(int)((double)*w*cap/(*h));*h=cap;return;}
    }
    if(exact>=360&&exact<=2160&&*h>0){*w=(int)((double)*w*exact/(*h));*h=exact;return;}
    int limit=getenv("SMB_RENDER_MAX_HEIGHT")?atoi(getenv("SMB_RENDER_MAX_HEIGHT")):1080;
    if(limit>0&&*h>limit){*w=(int)((double)*w*limit/(*h));*h=limit;}
}
static void smb_video_start(SDL_Window* window) {
    if(!getenv("SM64_MELEE_LIBRARY"))return;
    SDL_ShowCursor((SDL_GetWindowFlags(window)&SDL_WINDOW_INPUT_FOCUS)?SDL_DISABLE:SDL_ENABLE);
    int w,h;smb_video_dimensions(window,&w,&h);if(w<1||h<1)return;
    int drawable_w,drawable_h;SDL_GL_GetDrawableSize(window,&drawable_w,&drawable_h);
    smb_video_direct=w==drawable_w&&h==drawable_h;
    if(!smb_video_direct) {
      if(!smb_video_fbo){glGenFramebuffers(1,&smb_video_fbo);glGenRenderbuffers(1,&smb_video_color);glGenRenderbuffers(1,&smb_video_depth);}
      glBindFramebuffer(GL_FRAMEBUFFER,smb_video_fbo);
      if(w!=smb_video_alloc_w||h!=smb_video_alloc_h) {
        smb_video_alloc_w=w;smb_video_alloc_h=h;
        glBindRenderbuffer(GL_RENDERBUFFER,smb_video_color);glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA8,w,h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,smb_video_color);
        glBindRenderbuffer(GL_RENDERBUFFER,smb_video_depth);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH_COMPONENT24,w,h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,smb_video_depth);
        glBindRenderbuffer(GL_RENDERBUFFER,0);
        if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){fprintf(stderr,"SMB VIDEO FAIL framebuffer\n");exit(2);}
      }
    } else glBindFramebuffer(GL_FRAMEBUFFER,0);
    if(w!=smb_video_w||h!=smb_video_h) {
        smb_video_w=w;smb_video_h=h;

        fprintf(stderr,"SMB VIDEO resolution=%dx%d both_engines=1 target_hz=%u native_hz=60\n",w,h,(unsigned)SMB_VIDEO_PRESENT_RATE);
    }
    smb_video_begin=SDL_GetPerformanceCounter();
}
static double smb_render_cost;
static void smb_video_sample(void) {
    if(!smb_video_w||!smb_video_h)return;
    Uint64 now=SDL_GetPerformanceCounter();double freq=SDL_GetPerformanceFrequency();
    if(smb_video_previous) {
        unsigned i=smb_video_samples++%300;
        smb_video_work[i]=smb_render_cost;
        smb_video_period[i]=(now-smb_video_previous)*1000/freq;
        if(smb_video_samples%300==0) {
            double work[300],period[300],total=0;unsigned late=0;
            memcpy(work,smb_video_work,sizeof work);memcpy(period,smb_video_period,sizeof period);
            double budget=1000.0/(unsigned)SMB_VIDEO_PRESENT_RATE;
            for(int j=0;j<300;j++){total+=period[j];late+=work[j]>budget+.01;}
            qsort(work,300,sizeof(double),smb_video_compare);qsort(period,300,sizeof(double),smb_video_compare);
            extern int smb_royale_live(void);
            if(smb_royale_live()){
                /* A slow loading window alone should not lower the whole match. */
                smb_slow=total>budget*316?smb_slow+1:0;
                if(smb_tier>0&&(late>30||smb_slow>=2||(work[150]>budget*.87&&total>budget*311))){
                    smb_tier--;smb_headroom=smb_slow=0;
                }else if(smb_tier<4&&smb_video_h==smb_heights[smb_tier]&&
                        work[150]<budget*.50&&work[284]<budget*.78&&total<budget*309){
                    if(++smb_headroom>=2){smb_tier++;smb_headroom=0;}
                }else smb_headroom=0;
            }
            fprintf(stderr,"SMB PERFORMANCE fps=%.2f render_median_ms=%.2f render_p95_ms=%.2f frame_p95_ms=%.2f over_budget=%u/300 resolution=%dx%d\n",300000/total,work[150],work[284],period[284],late,smb_video_w,smb_video_h);
        }
    }
    smb_video_previous=now;
}
static void smb_video_blit(SDL_Window* window) {
    if(smb_video_direct)return;
    int w,h;SDL_GL_GetDrawableSize(window,&w,&h);
    glPushAttrib(GL_SCISSOR_BIT);glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,smb_video_fbo);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    glBlitFramebuffer(0,0,smb_video_w,smb_video_h,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER,0);glPopAttrib();
}
static void smb_video_present(SDL_Window* window) {
    smb_video_blit(window);
    smb_render_cost=(SDL_GetPerformanceCounter()-smb_video_begin)*1000.0/SDL_GetPerformanceFrequency();
    smb_video_sample();
}
