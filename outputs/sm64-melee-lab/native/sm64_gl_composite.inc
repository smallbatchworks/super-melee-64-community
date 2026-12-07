#include "sm64_record_capture.inc"
#include "bridge_protocol.h"
/* Native C + world*T carries alpha, additive, subtractive and darkening FX. */
static unsigned smb_capture_frames,smb_capture_w,smb_capture_h;
int smb_host_refraction_active(void);
static GLuint smb_refraction_background;
static int smb_refraction_copy(int overlay) {
    if(overlay||!smb_host_refraction_active())return 0;
    GLint viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);if(viewport[2]<1||viewport[3]<1)return 0;
    static int width,height;
    if(!smb_refraction_background)glGenTextures(1,&smb_refraction_background);
    glActiveTexture(GL_TEXTURE3);glBindTexture(GL_TEXTURE_2D,smb_refraction_background);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    if(width!=viewport[2]||height!=viewport[3]){glCopyTexImage2D(GL_TEXTURE_2D,0,GL_RGB,viewport[0],viewport[1],viewport[2],viewport[3],0);width=viewport[2];height=viewport[3];}
    else glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,viewport[0],viewport[1],width,height);
    static int reported;if(!reported++){fprintf(stderr,"SMB CLOAK RENDER retail_uv=1 sm64_background=1 gpu_copy=1\n");}
    glActiveTexture(GL_TEXTURE0);return 1;
}
static void smb_gl_composite_format(const void* rgba,const float* depth,const unsigned char* transmission,unsigned w,unsigned h,int overlay,int half_color,const SmbMappedFrame* mapped,int upload,const SmbRegionFrame* region) {
    static GLuint program,textures[2][3][3],unpack_buffers[2][3],tile_vao,tile_vbo;
    static GLsync unpack_fences[2][3];static size_t unpack_capacity[2][3];static unsigned slots[2];
    GLint previous_unpack,previous_array,previous_vao=0;glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&previous_unpack);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&previous_array);
    if(!program) {
        const char* vertex="#version 120\nvarying vec2 uv;void main(){gl_Position=gl_Vertex;uv=gl_MultiTexCoord0.xy;}";
        const char* fragment="#version 120\nuniform sampler2D rgbaTex;uniform sampler2D depthTex;uniform sampler2D transmissionTex;uniform sampler2D backgroundTex;uniform int refractionReady;uniform vec4 texelBounds;uniform int layer;varying vec2 uv;void main(){vec2 st=clamp(uv,texelBounds.xy,texelBounds.zw);vec4 c=texture2D(rgbaTex,st);vec3 t=texture2D(transmissionTex,st).rgb;if(c.a< -0.01){if(refractionReady==0)discard;float coverage=clamp(-c.a,0.0,1.0);vec2 refr=c.rg/coverage;c=vec4(texture2D(backgroundTex,clamp(vec2(refr.x,1.0-refr.y),vec2(0.0),vec2(1.0))).rgb*coverage,0.0);}if(max(max(abs(c.r),abs(c.g)),abs(c.b))<0.00001&&min(min(t.r,t.g),t.b)>0.99999)discard;if(layer==3&&max(max(t.r,t.g),t.b)>0.001)discard;gl_FragDepth=1.0-texture2D(depthTex,st).r;gl_FragColor=layer==0?vec4(t,1.0):layer==1?vec4(max(-c.rgb,vec3(0.0)),0.0):vec4(max(c.rgb,vec3(0.0)),0.0);}";
        GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);
        glShaderSource(vs,1,&vertex,NULL);glCompileShader(vs);glShaderSource(fs,1,&fragment,NULL);glCompileShader(fs);
        program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);
        GLint good=0;glGetProgramiv(program,GL_LINK_STATUS,&good);
        if(!good){char error[4096];glGetProgramInfoLog(program,sizeof error,NULL,error);fprintf(stderr,"SMB GL FAIL %s\n",error);exit(2);}
        glDeleteShader(vs);glDeleteShader(fs);glGenTextures(18,&textures[0][0][0]);glGenBuffers(6,&unpack_buffers[0][0]);
    }
    GLint previous;glGetIntegerv(GL_CURRENT_PROGRAM,&previous);
    glPushAttrib(GL_ALL_ATTRIB_BITS);glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    glUseProgram(program);glPixelStorei(GL_UNPACK_ALIGNMENT,1);
    int refraction=smb_refraction_copy(overlay);
    glUniform1i(glGetUniformLocation(program,"backgroundTex"),3);glUniform1i(glGetUniformLocation(program,"refractionReady"),refraction);
    unsigned bank=overlay?1:0;
    if(upload)slots[bank]=(slots[bank]+1)%3;unsigned slot=slots[bank];
    static unsigned allocated_w[2][3],allocated_h[2][3],content_w[2][3],content_h[2][3];
    if(!upload&&(content_w[bank][slot]!=w||content_h[bank][slot]!=h)){glUseProgram(previous);glPopClientAttrib();glPopAttrib();return;}
    unsigned reserve_w=w,reserve_h=h;
    if(region){if(region->surface_width>reserve_w)reserve_w=region->surface_width;if(region->surface_height>reserve_h)reserve_h=region->surface_height;}
    int allocate=reserve_w>allocated_w[bank][slot]||reserve_h>allocated_h[bank][slot];
    if(allocate){if(!allocated_w[bank][slot])allocated_w[bank][slot]=256;if(!allocated_h[bank][slot])allocated_h[bank][slot]=256;while(reserve_w>allocated_w[bank][slot])allocated_w[bank][slot]*=2;while(reserve_h>allocated_h[bank][slot])allocated_h[bank][slot]*=2;}
    unsigned tw=allocated_w[bank][slot],th=allocated_h[bank][slot];content_w[bank][slot]=w;content_h[bank][slot]=h;
    int use_unpack=0;size_t plane_offsets[3]={0,0,0};
    if(upload&&mapped&&(GLEW_VERSION_3_2||(GLEW_ARB_sync&&GLEW_ARB_map_buffer_range))) {
        size_t color_bytes=(size_t)mapped->color_pitch*h,plane_bytes=(size_t)mapped->plane_pitch*h,bytes=color_bytes+2*plane_bytes;
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack_buffers[bank][slot]);
        int orphan=0;if(unpack_fences[bank][slot]){GLenum ready=glClientWaitSync(unpack_fences[bank][slot],0,0);orphan=ready!=GL_ALREADY_SIGNALED&&ready!=GL_CONDITION_SATISFIED;glDeleteSync(unpack_fences[bank][slot]);unpack_fences[bank][slot]=0;}
        if(bytes>unpack_capacity[bank][slot]){size_t reserve=bytes;if(region){size_t full=((region->surface_width*8+255)&~255u)+2*((region->surface_width*4+255)&~255u);full*=region->surface_height;if(full>reserve)reserve=full;}size_t capacity=65536;while(capacity<reserve)capacity*=2;unpack_capacity[bank][slot]=capacity;orphan=1;}
        if(orphan)glBufferData(GL_PIXEL_UNPACK_BUFFER,unpack_capacity[bank][slot],NULL,GL_STREAM_DRAW);
        unsigned char* target=glMapBufferRange(GL_PIXEL_UNPACK_BUFFER,0,bytes,GL_MAP_WRITE_BIT|GL_MAP_UNSYNCHRONIZED_BIT);
        if(target){memcpy(target,rgba,color_bytes);memcpy(target+color_bytes,depth,plane_bytes);memcpy(target+color_bytes+plane_bytes,transmission,plane_bytes);use_unpack=glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);}
        plane_offsets[1]=color_bytes;plane_offsets[2]=color_bytes+plane_bytes;
    }
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER,use_unpack?unpack_buffers[bank][slot]:0);
    for(int i=0;i<3;i++) {
        glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,textures[bank][slot][i]);
        glPixelStorei(GL_UNPACK_ROW_LENGTH,mapped?(i==0?mapped->color_pitch/8:mapped->plane_pitch/4):0);
        /* Depth remains nearest: interpolating across silhouettes pulls FX
         * behind the floor. C and T may be smoothly filtered on window resize. */
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,i==1?GL_NEAREST:GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,i==1?GL_NEAREST:GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        if(!upload)continue;
        GLenum type=i==2?GL_UNSIGNED_BYTE:(i==0&&half_color)?GL_HALF_FLOAT_ARB:GL_FLOAT;
        if(allocate) {
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);
            if(i==0)glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA16F_ARB,tw,th,0,GL_RGBA,type,NULL);
            else if(i==1)glTexImage2D(GL_TEXTURE_2D,0,GL_LUMINANCE32F_ARB,tw,th,0,GL_LUMINANCE,GL_FLOAT,NULL);
            else glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,tw,th,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
            glBindBuffer(GL_PIXEL_UNPACK_BUFFER,use_unpack?unpack_buffers[bank][slot]:0);
        }
        const void* pixels=use_unpack?(const void*)(uintptr_t)plane_offsets[i]:i==0?rgba:i==1?(const void*)depth:(const void*)transmission;
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,i==1?GL_LUMINANCE:GL_RGBA,type,pixels);
    }
    if(use_unpack)unpack_fences[bank][slot]=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
    glUniform1i(glGetUniformLocation(program,"rgbaTex"),0);glUniform1i(glGetUniformLocation(program,"depthTex"),1);
    glUniform1i(glGetUniformLocation(program,"transmissionTex"),2);
    glUniform4f(glGetUniformLocation(program,"texelBounds"),.5f/tw,.5f/th,(w-.5f)/tw,(h-.5f)/th);
    float backdrop[5][3];static unsigned diagnostic_frame;
    int probe=getenv("SMB_RENDER_DIAGNOSTIC")&&++diagnostic_frame==91;
    if(probe)for(unsigned i=0;i<5;i++)glReadPixels(w*(48+80*i)/640,h-1-h*152/480,1,1,GL_RGB,GL_FLOAT,backdrop[i]);
    if(overlay)glDisable(GL_DEPTH_TEST);else glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);glDisable(GL_CULL_FACE);glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_BLEND);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);
    if(GLEW_ARB_color_buffer_float)glClampColorARB(GL_CLAMP_FRAGMENT_COLOR_ARB,GL_FALSE);
    float left=-1,right=1,top=1,bottom=-1;
    if(region){left=-1+2.f*region->x/region->surface_width;right=-1+2.f*(region->x+w)/region->surface_width;top=1-2.f*region->y/region->surface_height;bottom=1-2.f*(region->y+h)/region->surface_height;}
    int batch_tiles=region&&region->tile_count&&(GLEW_VERSION_3_0||GLEW_ARB_vertex_array_object);
    if(batch_tiles) {
        static float* vertices;static size_t capacity;size_t count=(size_t)region->tile_count*16;
        if(count>capacity){capacity=count*2;vertices=realloc(vertices,capacity*sizeof(float));if(!vertices)exit(2);}
        for(unsigned i=0;i<region->tile_count;i++) {
            const SmbTransferTile* tile=&region->tiles[i];unsigned x=tile->x,y=tile->y,cw=tile->width,ch=tile->height;
            float l=-1+2.f*x/region->surface_width,r=-1+2.f*(x+cw)/region->surface_width,t=1-2.f*y/region->surface_height,b=1-2.f*(y+ch)/region->surface_height;
            float offset=tile->uniform?.5f:1.f,u=(tile->atlas_x+offset)/tw,v=(tile->atlas_y+offset)/th,du=tile->uniform?0:(float)cw/tw,dv=tile->uniform?0:(float)ch/th;
            float quad[16]={l,b,u,v+dv,r,b,u+du,v+dv,r,t,u+du,v,l,t,u,v};memcpy(vertices+i*16,quad,sizeof quad);
        }
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&previous_vao);
        if(!tile_vao){glGenVertexArrays(1,&tile_vao);glGenBuffers(1,&tile_vbo);}
        glBindVertexArray(tile_vao);glBindBuffer(GL_ARRAY_BUFFER,tile_vbo);glBufferData(GL_ARRAY_BUFFER,count*sizeof(float),vertices,GL_STREAM_DRAW);
        glEnableClientState(GL_VERTEX_ARRAY);glVertexPointer(2,GL_FLOAT,4*sizeof(float),(void*)0);
        glClientActiveTexture(GL_TEXTURE0);glEnableClientState(GL_TEXTURE_COORD_ARRAY);glTexCoordPointer(2,GL_FLOAT,4*sizeof(float),(void*)(2*sizeof(float)));
    }
    for(int layer=0;layer<(overlay?3:4);layer++) {
        if(layer==3){glDepthMask(GL_TRUE);glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);}
        glUniform1i(glGetUniformLocation(program,"layer"),layer);
        glBlendEquation(layer==1?GL_FUNC_REVERSE_SUBTRACT:GL_FUNC_ADD);
        glBlendFunc(layer?GL_ONE:GL_ZERO,layer?GL_ONE:GL_SRC_COLOR);
        if(batch_tiles)glDrawArrays(GL_QUADS,0,region->tile_count*4);
        else if(region&&region->tile_count) {
            glBegin(GL_QUADS);
            for(unsigned i=0;i<region->tile_count;i++) {
                unsigned x=region->tiles[i].x,y=region->tiles[i].y;
                const SmbTransferTile* tile=&region->tiles[i];unsigned cw=tile->width,ch=tile->height;
                float l=-1+2.f*x/region->surface_width,r=-1+2.f*(x+cw)/region->surface_width;
                float t=1-2.f*y/region->surface_height,b=1-2.f*(y+ch)/region->surface_height;
                float offset=tile->uniform?.5f:1.f;
                float u=(tile->atlas_x+offset)/tw,v=(tile->atlas_y+offset)/th;
                float du=tile->uniform?0:(float)cw/tw,dv=tile->uniform?0:(float)ch/th;
                glTexCoord2f(u,v+dv);glVertex2f(l,b);glTexCoord2f(u+du,v+dv);glVertex2f(r,b);
                glTexCoord2f(u+du,v);glVertex2f(r,t);glTexCoord2f(u,v);glVertex2f(l,t);
            }
            glEnd();
        } else {
            glBegin(GL_TRIANGLE_STRIP);
            glTexCoord2f(0,(float)h/th);glVertex2f(left,bottom);glTexCoord2f((float)w/tw,(float)h/th);glVertex2f(right,bottom);
            glTexCoord2f(0,0);glVertex2f(left,top);glTexCoord2f((float)w/tw,0);glVertex2f(right,top);glEnd();
        }
    }
    if(probe)for(unsigned i=0;i<5;i++) {
        unsigned x=w*(48+80*i)/640,y=h*152/480,j=(y*w+x)*4;
        float actual[3],error=0;glReadPixels(x,h-1-y,1,1,GL_RGB,GL_FLOAT,actual);
        for(unsigned k=0;k<3;k++) {
            float expected=fmaxf(0,fminf(1,((const float*)rgba)[j+k]+backdrop[i][k]*transmission[j+k]/255.f));
            error=fmaxf(error,fabsf(expected-actual[k]));
        }
        fprintf(stderr,"SMB COMPOSITE WORLD mode=%u error=%.6f pass=%d\n",i,error,error<.015f);
    }
    if(!overlay){smb_capture_frames++;smb_capture_w=region?region->surface_width:w;smb_capture_h=region?region->surface_height:h;}
    if(batch_tiles)glBindVertexArray(previous_vao);
    glBindBuffer(GL_ARRAY_BUFFER,previous_array);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,previous_unpack);
    glUseProgram(previous);glPopClientAttrib();glPopAttrib();
}
void smb_gl_composite(const float* rgba,const float* depth,const unsigned char* transmission,unsigned w,unsigned h,int overlay) {
    smb_gl_composite_format(rgba,depth,transmission,w,h,overlay,0,NULL,1,NULL);
}
void smb_gl_composite_f16(const void* rgba,const float* depth,const unsigned char* transmission,unsigned w,unsigned h,int overlay) {
    smb_gl_composite_format(rgba,depth,transmission,w,h,overlay,1,NULL,1,NULL);
}
void smb_gl_composite_mapped(const SmbMappedFrame* frame,int overlay) {
    smb_gl_composite_format(frame->color,frame->depth,frame->transmission,frame->width,frame->height,overlay,1,frame,1,NULL);
}
void smb_gl_composite_region_overlay(const SmbRegionFrame* frame,int overlay) {
    SmbMappedFrame mapped={sizeof mapped,SMB_MAGIC,frame->width,frame->height,frame->color_pitch,frame->plane_pitch,frame->color,frame->depth,frame->transmission};
    smb_gl_composite_format(frame->color,frame->depth,frame->transmission,frame->width,frame->height,overlay,1,&mapped,1,frame);
}
void smb_gl_composite_region(const SmbRegionFrame* frame){smb_gl_composite_region_overlay(frame,0);}
void smb_gl_composite_cached(unsigned w,unsigned h,int overlay) {
    smb_gl_composite_format(NULL,NULL,NULL,w,h,overlay,1,NULL,0,NULL);
}

/* Capture after SM64 has also drawn held objects, scenery and its lives count. */
void smb_host_render_hud(void);
unsigned smb_host_title_frames(void);
void smb_gl_capture_frame(void) {
    unsigned title_limit=60;
    if(getenv("SMB_SMOKE")&&getenv("SMB_TITLE_PREVIEW_FRAMES")){unsigned n=(unsigned)atoi(getenv("SMB_TITLE_PREVIEW_FRAMES"));if(n>=60&&n<=1200)title_limit=n;}
    if(getenv("SMB_SMOKE")&&getenv("SMB_TITLE_CLOSE_TEST")&&smb_host_title_frames()>=60){
        static int queued;if(!queued){SDL_Event e={0};e.type=SDL_QUIT;SDL_PushEvent(&e);queued=1;fprintf(stderr,"SMB TITLE CLOSE TEST normal_sdl_quit=1\n");}return;
    }
    if(getenv("SMB_TITLE_PREVIEW")&&smb_host_title_frames()>=title_limit) {
        GLint viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);unsigned w=viewport[2],h=viewport[3];
        unsigned char* pixels=malloc((size_t)w*h*4);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        FILE* f=fopen(getenv("SMB_TITLE_CAPTURE"),"wb");if(f){fwrite(&w,4,1,f);fwrite(&h,4,1,f);fwrite(pixels,4,(size_t)w*h,f);fclose(f);}free(pixels);
        fprintf(stderr,"SMB TITLE COMPLETE original_sm64_scene=1 frames=%u\n",smb_host_title_frames());
#ifdef _WIN32
        extern void smb_host_shutdown(void);smb_host_shutdown();
#endif
        exit(0);
    }
    smb_host_render_hud();
    smb_record_capture();
    if(getenv("SMB_SMOKE")&&getenv("SMB_INTRO_CAPTURE")){
        extern unsigned smb_host_intro_capture(void);unsigned tag=smb_host_intro_capture();static unsigned captured;
        if(tag>=1&&tag<=3&&!(captured&(1u<<tag))){
            captured|=1u<<tag;GLint v[4];glGetIntegerv(GL_VIEWPORT,v);unsigned w=v[2],h=v[3];unsigned char* px=malloc((size_t)w*h*4);
            if(px){glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,px);char path[4096];snprintf(path,sizeof path,"%s.%u.rgba",getenv("SMB_INTRO_CAPTURE"),tag);FILE* f=fopen(path,"wb");if(f){fwrite(&w,4,1,f);fwrite(&h,4,1,f);fwrite(px,4,(size_t)w*h,f);fclose(f);}free(px);}
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_CARRY_ROSTER")&&getenv("SMB_SCENE_CAPTURE")) {
        extern unsigned smb_host_carry_capture(void);unsigned tag=smb_host_carry_capture();static unsigned saved_tag;
        if(tag&&tag!=saved_tag) {
            saved_tag=tag;GLint vp[4];glGetIntegerv(GL_VIEWPORT,vp);unsigned w=vp[2],h=vp[3];
            unsigned char* pixels=malloc((size_t)w*h*4);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
            char path[4096];snprintf(path,sizeof path,"%s.carry-%03u.rgba",getenv("SMB_SCENE_CAPTURE"),tag);FILE* f=fopen(path,"wb");
            if(f){fwrite(&w,4,1,f);fwrite(&h,4,1,f);fwrite(pixels,4,(size_t)w*h,f);fclose(f);}free(pixels);
        }
    }
    if(getenv("SMB_SMOKE")&&getenv("SMB_SCENARIO")&&(!strcmp(getenv("SMB_SCENARIO"),"powerups")||getenv("SMB_CLOTH_TRACE"))&&getenv("SMB_SCENE_CAPTURE")) {
        extern unsigned smb_host_game_frames(void);unsigned frame=smb_host_game_frames();
        static unsigned captured;unsigned bit=frame==30?1:frame==60?2:frame==100?4:frame==140?8:frame==180?16:0;
        if(bit&&!(captured&bit)) {
            captured|=bit;GLint viewport[4];glGetIntegerv(GL_VIEWPORT,viewport);unsigned w=viewport[2],h=viewport[3];
            unsigned char* pixels=malloc((size_t)w*h*4);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
            char path[4096];snprintf(path,sizeof path,"%s.%u.rgba",getenv("SMB_SCENE_CAPTURE"),frame);FILE* f=fopen(path,"wb");
            if(f){fwrite(&w,4,1,f);fwrite(&h,4,1,f);fwrite(pixels,4,(size_t)w*h,f);fclose(f);}free(pixels);
        }
    }
    static int saved;if(saved||smb_capture_frames<90||!getenv("SMB_SCENE_CAPTURE"))return;
    saved=1;unsigned w=smb_capture_w,h=smb_capture_h;
    unsigned char* pixels=malloc((size_t)w*h*4);glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    FILE* f=fopen(getenv("SMB_SCENE_CAPTURE"),"wb");
    if(f){fwrite(&w,4,1,f);fwrite(&h,4,1,f);fwrite(pixels,4,(size_t)w*h,f);fclose(f);}free(pixels);
}

static GLint smb_menu_program,smb_menu_framebuffer,smb_menu_unpack;
void smb_gl_menu_begin(void) {
    glGetIntegerv(GL_CURRENT_PROGRAM,&smb_menu_program);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING,&smb_menu_framebuffer);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING,&smb_menu_unpack);
    glPushAttrib(GL_ALL_ATTRIB_BITS);glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    glMatrixMode(GL_PROJECTION);glPushMatrix();glMatrixMode(GL_MODELVIEW);glPushMatrix();
    glBindFramebuffer(GL_FRAMEBUFFER,0);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,0);glUseProgram(0);
    glPixelStorei(GL_UNPACK_ROW_LENGTH,0);glPixelStorei(GL_UNPACK_ALIGNMENT,4);
    for(int i=0;i<3;i++){glActiveTexture(GL_TEXTURE0+i);glDisable(GL_TEXTURE_2D);}
    glActiveTexture(GL_TEXTURE0);glDisable(GL_SCISSOR_TEST);glDisable(GL_ALPHA_TEST);glDisable(GL_LIGHTING);glDisable(GL_FOG);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthMask(GL_TRUE);
    glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
}
void smb_gl_menu_end(void) {
    glMatrixMode(GL_MODELVIEW);glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();
    glBindFramebuffer(GL_FRAMEBUFFER,smb_menu_framebuffer);glBindBuffer(GL_PIXEL_UNPACK_BUFFER,smb_menu_unpack);
    glUseProgram(smb_menu_program);glPopClientAttrib();glPopAttrib();
}
