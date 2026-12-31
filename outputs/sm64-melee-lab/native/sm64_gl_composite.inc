#include "sm64_record_capture.inc"
#include "bridge_protocol.h"
#include "sm64_royale.h"
/* Match the damage tick and stop immediately on re-entry or stock loss. */
static float smb_ring_pulse(unsigned seat) {
    const RoyaleFighter* f=&royale.p[seat];
    unsigned age=royale.tick-f->storm_flash;
    if(royale.state!=R_FIGHT||royale.reward||!(royale.alive&(1u<<seat))||
       (royale.platforms&(1u<<seat))||f->respawn||f->hp<=0||!f->storm_flash||age>=10||
       hypotf(f->xyz[0]-royale.center[0],f->xyz[2]-royale.center[2])<=royale.radius)return 0;
    return 1-age*.1f;
}

/* The boundary belongs to the scenery. Test it against the stage, then
 * composite every fighter over it without putting the wall in the depth buffer. */
void smb_gl_stage_marks(const SmbRender* request,const float (*shadow)[6],int count) {
    float mv[16]={0},proj[16];
    mv[15]=1;
    for(int c=0;c<4;c++){
        for(int r=0;r<3;r++)mv[4*c+r]=request->view[4*r+c];
        for(int r=0;r<4;r++)proj[4*c+r]=request->projection[4*r+c];
        /* Undo the host's conversion from OpenGL to GX clip depth. */
        proj[4*c+2]=2*proj[4*c+2]+proj[4*c+3];
    }
    GLint program;
    glGetIntegerv(GL_CURRENT_PROGRAM,&program);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glUseProgram(0);
    glActiveTexture(GL_TEXTURE0);glDisable(GL_TEXTURE_2D);
    glDisable(GL_LIGHTING);glDisable(GL_FOG);glDisable(GL_ALPHA_TEST);
    glDisable(GL_CULL_FACE);glDisable(GL_POLYGON_OFFSET_FILL);
    glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);
    glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glShadeModel(GL_SMOOTH);
    glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadMatrixf(proj);
    glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadMatrixf(mv);

    for(int k=0;k<count;k++){
        const float* s=shadow[k];
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(0,0,0,s[5]);glVertex3fv(s);
        glColor4f(0,0,0,0);
        for(int j=0;j<=24;j++){
            float a=j*.26179939f,x=7*cosf(a),z=7*sinf(a);
            glVertex3f(s[0]+x,s[1]+x*s[3]+z*s[4],s[2]+z);
        }
        glEnd();
    }
    if(royale.state==R_FIGHT){
    // Use a shared stage elevation for every viewport. Damage uses only
    // horizontal distance, so the faint wall continues above and below it.
    float plane=royale.arena[1];
    static const float band[][5]={
        {-7,.32f,.04f,1,0},{-1.5f,.58f,.12f,1,.58f},
        {-.4f,.82f,.52f,1,.95f},{.55f,1,.89f,1,1},
        {1.4f,.68f,.28f,1,.8f},{6,.44f,.06f,1,.16f},{11,.4f,.05f,1,0}
    };
    enum { segments=160 };
    float edge[segments][2];
    for(int i=0;i<segments;i++){
        float a=i*(6.28318531f/segments);
        edge[i][0]=royale.center[0]+royale.radius*cosf(a);
        edge[i][1]=royale.center[2]+royale.radius*sinf(a);
    }
    for(unsigned b=1;b<sizeof band/sizeof band[0];b++){
        glBegin(GL_TRIANGLE_STRIP);
        for(int i=0;i<=segments;i++){
            const float* p=edge[i%segments];
            for(unsigned j=b-1;j<=b;j++){
                glColor4fv(band[j]+1);
                glVertex3f(p[0],plane+band[j][0],p[1]);
            }
        }
        glEnd();
    }
    if(royale.mode==R_COURSE){
        glColor4f(.59f,.26f,1,.065f);
        glBegin(GL_TRIANGLE_STRIP);
        for(int i=0;i<=segments;i++){
            const float* p=edge[i%segments];
            glVertex3f(p[0],plane-380,p[1]);
            glVertex3f(p[0],plane+380,p[1]);
        }
        glEnd();
    }
    // A continuous, feathered inner rim stays legible at steep angles.
    // The luminous outer edge remains at the exact damage threshold.
    if(royale.mode==R_ARENA){
        float inset=fminf(5.f,royale.radius*.05f)/fmaxf(1.f,royale.radius);
        glBegin(GL_TRIANGLE_STRIP);
        for(int i=0;i<=segments;i++){
            const float* p=edge[i%segments];
            glColor4f(.82f,.60f,1,.66f);
            glVertex3f(p[0],plane+.55f,p[1]);
            glColor4f(.45f,.12f,1,0);
            glVertex3f(p[0]+(royale.center[0]-p[0])*inset,plane+.55f,
                       p[1]+(royale.center[2]-p[1])*inset);
        }
        glEnd();
    }

    /* A brief violet pulse at the fighter's feet marks each damage tick.
     * Render it with the stage marks so terrain can occlude it. */
    for(unsigned seat=0;seat<8;seat++){
        const RoyaleFighter* fighter=&royale.p[seat];
        float pulse=smb_ring_pulse(seat);
        if(pulse<=0)continue;
        float progress=1-pulse;
        float radius=4+progress*8;
        float opacity=.48f*(1-progress);
        const float* p=fighter->xyz;
        glBegin(GL_TRIANGLE_STRIP);
        for(int j=0;j<=24;j++){
            float angle=j*.26179939f;
            float x=cosf(angle),z=sinf(angle);
            glColor4f(.89f,.65f,1,opacity);
            glVertex3f(p[0]+x*radius,p[1]+2+5*progress,p[2]+z*radius);
            glColor4f(.51f,.17f,1,0);
            glVertex3f(p[0]+x*(radius+2.8f),p[1]+5+5*progress,p[2]+z*(radius+2.8f));
        }
        glEnd();
    }
    }
    glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();
    glUseProgram(program);glPopAttrib();
}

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
    static int dual;
    if(!program){
        dual=GLEW_VERSION_3_3&&!getenv("SMB_GL_MULTIPASS");
retry_shader:;
        const char* version=dual?"#version 330 compatibility\n":"#version 120\n";
        const char* outputs=dual?
            "layout(location=0,index=0)out vec4 result;layout(location=0,index=1)out vec4 transmit;\n":
            "#define result gl_FragColor\nvec4 transmit;\n";
        const char* vertex="varying vec2 uv;void main(){gl_Position=gl_Vertex;uv=gl_MultiTexCoord0.xy;}";
        const char* fragment="uniform sampler2D rgbaTex;uniform sampler2D depthTex;uniform sampler2D transmissionTex;uniform sampler2D backgroundTex;uniform int refractionReady;uniform vec4 texelBounds;uniform int layer;varying vec2 uv;"
            "uniform float ringPulse[8];uniform vec3 tint[8];uniform vec2 edgeStep;"
            "float solid(vec2 p){vec3 t=texture2D(transmissionTex,p).rgb;"
            " return max(t.r,max(t.g,t.b))<0.001?texture2D(depthTex,p).r:0.0;}"
            "void main(){vec2 st=clamp(uv,texelBounds.xy,texelBounds.zw);"
            /* Exterior-only dilation of opaque fighter pixels. Use their depth
             * for the rim, so foreground terrain still occludes it. */
            "if(layer==4){"
            " if(solid(st)>0.00001)discard;"
            " float d=0.0,hits=0.0;int owner=0;for(int k=0;k<8;k++){float a=float(k)*0.785398;"
            " vec2 q=clamp(st+edgeStep*vec2(sin(a),cos(a)),texelBounds.xy,texelBounds.zw);"
            " vec4 tag=texture2D(transmissionTex,q);int id=int(tag.a*255.0+0.5);"
            " if(id<1||id>8||max(tag.r,max(tag.g,tag.b))>0.001)continue;"
            " float z=texture2D(depthTex,q).r;if(z>0.00001)hits+=1.0;if(z>d){d=z;owner=id;}}"
            " if(owner==0||d<0.00001)discard;"
            " gl_FragDepth=max(0.0,1.0-d-min(0.00012,d*0.003));result=vec4(tint[owner-1],0.86*smoothstep(0.0,3.0,hits));return;}"
            "vec4 pixel=texture2D(transmissionTex,st);vec3 t=pixel.rgb;"
            "if(layer==3&&max(max(t.r,t.g),t.b)>0.001)discard;"
            "vec4 c=texture2D(rgbaTex,st);if(c.a< -0.01){if(layer==3||refractionReady==0)discard;float coverage=clamp(-c.a,0.0,1.0);vec2 refr=c.rg/coverage;t=mix(vec3(1.0),t,0.58);coverage*=0.58;c=vec4(texture2D(backgroundTex,clamp(vec2(refr.x,1.0-refr.y),vec2(0.0),vec2(1.0))).rgb*coverage,0.0);}if(max(max(abs(c.r),abs(c.g)),abs(c.b))<0.00001&&min(min(t.r,t.g),t.b)>0.99999)discard;float fxZ=texture2D(depthTex,st).r;gl_FragDepth=max(0.0,1.0-fxZ-((layer!=3&&c.a>=0.0)?smoothstep(0.0,0.18,max(t.r,max(t.g,t.b)))*min(0.0004,fxZ*0.06):0.0));"
            "int seat=int(pixel.a*255.0+0.5);"
            "if(seat>=1&&seat<=8&&max(t.r,max(t.g,t.b))<0.001)"
            " c.rgb=mix(c.rgb,vec3(1.0,0.035,0.025),0.62*ringPulse[seat-1]);"
            "if(layer==5){result=vec4(max(c.rgb,vec3(0.0)),0.0);transmit=vec4(t,1.0);return;}result=layer==0?vec4(t,1.0):layer==1?vec4(max(-c.rgb,vec3(0.0)),0.0):vec4(max(c.rgb,vec3(0.0)),0.0);}";
        GLuint vs=glCreateShader(GL_VERTEX_SHADER),fs=glCreateShader(GL_FRAGMENT_SHADER);
        const char* vsrc[]={version,vertex},*fsrc[]={version,outputs,fragment};
        glShaderSource(vs,2,vsrc,NULL);glCompileShader(vs);glShaderSource(fs,3,fsrc,NULL);glCompileShader(fs);
        program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);
        GLint good=0;glGetProgramiv(program,GL_LINK_STATUS,&good);
        if(!good&&dual){
            glDeleteProgram(program);glDeleteShader(vs);glDeleteShader(fs);
            dual=0;goto retry_shader;
        }
        fprintf(stderr,"SMB GL dual_source=%d\n",dual);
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
    /* Reserve for the packed atlas, not six power-of-two copies of the
     * whole 4K window. Round up in coarse chunks to avoid resizing on hits. */
    /* Reserve one typical 4K fighter atlas on first use. Spreading the
     * initial allocation across the upload slots avoids growth at GO. */
    int large=region&&!overlay&&region->surface_height>=2160;
    if(region){reserve_w=(w+511u)&~511u;reserve_h=(h+511u)&~511u;}
    if(large){if(reserve_w<1024)reserve_w=1024;if(reserve_h<1024)reserve_h=1024;}
    int allocate=reserve_w>allocated_w[bank][slot]||reserve_h>allocated_h[bank][slot];
    if(allocate&&region){if(reserve_w>allocated_w[bank][slot])allocated_w[bank][slot]=reserve_w;if(reserve_h>allocated_h[bank][slot])allocated_h[bank][slot]=reserve_h;}
    else if(allocate){if(!allocated_w[bank][slot])allocated_w[bank][slot]=256;if(!allocated_h[bank][slot])allocated_h[bank][slot]=256;while(reserve_w>allocated_w[bank][slot])allocated_w[bank][slot]*=2;while(reserve_h>allocated_h[bank][slot])allocated_h[bank][slot]*=2;}
    unsigned tw=allocated_w[bank][slot],th=allocated_h[bank][slot];content_w[bank][slot]=w;content_h[bank][slot]=h;
    int use_unpack=0;size_t plane_offsets[3]={0,0,0};
    if(upload&&mapped&&(GLEW_VERSION_3_2||(GLEW_ARB_sync&&GLEW_ARB_map_buffer_range))) {
        size_t color_bytes=(size_t)mapped->color_pitch*h,plane_bytes=(size_t)mapped->plane_pitch*h,bytes=color_bytes+2*plane_bytes;
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER,unpack_buffers[bank][slot]);
        int orphan=0;if(unpack_fences[bank][slot]){GLenum ready=glClientWaitSync(unpack_fences[bank][slot],0,0);orphan=ready!=GL_ALREADY_SIGNALED&&ready!=GL_CONDITION_SATISFIED;glDeleteSync(unpack_fences[bank][slot]);unpack_fences[bank][slot]=0;}
        if(bytes>unpack_capacity[bank][slot]){size_t reserve=bytes;size_t minimum=(large?16u:4u)<<20;if(region&&reserve<minimum)reserve=minimum;size_t capacity=65536;while(capacity<reserve)capacity*=2;unpack_capacity[bank][slot]=capacity;orphan=1;}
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
         * behind the floor. Royale also needs exact per-pixel owner IDs. */
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,(i==1||(i==2&&royale.state&&!overlay))?GL_NEAREST:GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,(i==1||(i==2&&royale.state&&!overlay))?GL_NEAREST:GL_LINEAR);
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
    /* Quads occupy disjoint screen tiles. Batch the rim subset first
     * so effects-only tiles bypass the eight depth/owner lookups. */
    unsigned rim_count=0,tail=region?region->tile_count:0;
    if(batch_tiles) {
        static float* vertices;static size_t capacity;size_t count=(size_t)region->tile_count*16;
        if(count>capacity){capacity=count*2;vertices=realloc(vertices,capacity*sizeof(float));if(!vertices)exit(2);}
        for(unsigned i=0;i<region->tile_count;i++) {
            const SmbTransferTile* tile=&region->tiles[i];unsigned x=tile->x,y=tile->y,cw=tile->width,ch=tile->height;
            float l=-1+2.f*x/region->surface_width,r=-1+2.f*(x+cw)/region->surface_width,t=1-2.f*y/region->surface_height,b=1-2.f*(y+ch)/region->surface_height;
            float offset=tile->uniform?.5f:(!overlay&&royale.state?SMB_ROYALE_GUTTER:1.f),u=(tile->atlas_x+offset)/tw,v=(tile->atlas_y+offset)/th,du=tile->uniform?0:(float)cw/tw,dv=tile->uniform?0:(float)ch/th;
            float quad[16]={l,b,u,v+dv,r,b,u+du,v+dv,r,t,u+du,v,l,t,u,v};
            unsigned index=(tile->padding&SMB_TILE_NO_RIM)?--tail:rim_count++;
            memcpy(vertices+index*16,quad,sizeof quad);
        }
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&previous_vao);
        if(!tile_vao){glGenVertexArrays(1,&tile_vao);glGenBuffers(1,&tile_vbo);}
        glBindVertexArray(tile_vao);glBindBuffer(GL_ARRAY_BUFFER,tile_vbo);glBufferData(GL_ARRAY_BUFFER,count*sizeof(float),vertices,GL_STREAM_DRAW);
        glEnableClientState(GL_VERTEX_ARRAY);glVertexPointer(2,GL_FLOAT,4*sizeof(float),(void*)0);
        glClientActiveTexture(GL_TEXTURE0);glEnableClientState(GL_TEXTURE_COORD_ARRAY);glTexCoordPointer(2,GL_FLOAT,4*sizeof(float),(void*)(2*sizeof(float)));
    }
    unsigned surface_w=region?region->surface_width:w,surface_h=region?region->surface_height:h;
    int outline=!overlay&&(royale.state==R_INTRO||royale.state==R_FIGHT||royale.state==R_BOSS);
    int rim_left=surface_w,rim_right=0,rim_bottom=surface_h,rim_top=0;
    GLfloat pulses[8]={0};
    if(outline&&royale.state==R_FIGHT)
        for(unsigned i=0;i<8;i++)pulses[i]=smb_ring_pulse(i);
    glUniform1fv(glGetUniformLocation(program,"ringPulse[0]"),8,pulses);
    if(outline){
        static const GLfloat palette[8][3]={
            {1,.18f,.23f},{.19f,.52f,1},{1,.76f,.12f},{.12f,.95f,.43f},
            {.84f,.36f,1},{.1f,.9f,1},{1,.38f,.70f},{.85f,.9f,1}
        };
        GLfloat bounds[8][4]={{0}},tints[8][3];
        for(unsigned i=0;i<8;i++){
            memcpy(tints[i],palette[r_team(i)],sizeof tints[i]);
            if(!(royale.alive&(1u<<i))||(!royale.mode&&royale.state==R_INTRO&&i&&royale.views<2))continue;
            float* p=royale.p[i].xyz;
            float point[]={p[0],p[1]+10,p[2],1},eye[]={0,0,0,1},clip[4]={0};
            for(int j=0;j<3;j++)for(int k=0;k<4;k++)eye[j]+=royale.view[4*j+k]*point[k];
            for(int j=0;j<4;j++)for(int k=0;k<4;k++)clip[j]+=royale.projection[4*j+k]*eye[k];
            if(clip[3]<1)continue;
            bounds[i][0]=surface_w*(.5f+.5f*clip[0]/clip[3]);bounds[i][1]=surface_h*(.5f+.5f*clip[1]/clip[3]);
            bounds[i][2]=surface_h*16.f*fabsf(royale.projection[5])/clip[3];
            if(royale.views>1){
                bounds[i][0]+=royale.rect[royale.current_view][0];
                bounds[i][1]+=royale.rect[royale.current_view][1];
            }
            bounds[i][3]=-clip[2]/clip[3];
            float x=bounds[i][0],y=bounds[i][1],r=bounds[i][2]+2;
            if(royale.views>1){
                x-=royale.rect[royale.current_view][0];
                y-=royale.rect[royale.current_view][1];
            }
            if(x+r<0||x-r>surface_w||y+r<0||y-r>surface_h)continue;
            rim_left=fminf(rim_left,fmaxf(0,x-r));rim_right=fmaxf(rim_right,fminf(surface_w,x+r));
            rim_bottom=fminf(rim_bottom,fmaxf(0,y-r));rim_top=fmaxf(rim_top,fminf(surface_h,y+r));
        }
        glUniform3fv(glGetUniformLocation(program,"tint[0]"),8,&tints[0][0]);
        float radius=fminf(5.f,fmaxf(1.5f,surface_h*.003f));
        glUniform2f(glGetUniformLocation(program,"edgeStep"),radius/tw,radius/th);
    }
    /* Place the rim on the depth-tested backdrop. The transmission pass
     * then attenuates it by the smoke opacity before adding the effect's
     * own color. Drawing the rim last painted it over foreground particles. */
    int draw_rim=outline&&royale.mode!=R_ARENA&&rim_right>rim_left&&rim_top>rim_bottom;
    /* Dual-source blend gives color + transmission * scene in one pass.
     * Keep the ordered passes for subtractive effects and legacy drivers. */
    int positive=region&&region->tile_count&&(region->tiles[0].padding&0x80000000u);
    for(int pass=draw_rim?-1:0;pass<(overlay?3:4);pass++) {
        int layer=pass<0?4:pass;
        /* The GPU marked the entire image free of subtractive contributions. */
        if(layer==1&&positive)continue;
        if(dual&&positive&&layer==0)continue;
        if(dual&&positive&&layer==2)layer=5;
        if(layer==3){glDepthMask(GL_TRUE);glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);}
        glUniform1i(glGetUniformLocation(program,"layer"),layer);
        glBlendEquation(layer==1?GL_FUNC_REVERSE_SUBTRACT:GL_FUNC_ADD);
        glBlendFunc(layer?GL_ONE:GL_ZERO,layer==5?GL_SRC1_COLOR:layer?GL_ONE:GL_SRC_COLOR);
        if(layer==4){
            glPushAttrib(GL_SCISSOR_BIT);
            glEnable(GL_SCISSOR_TEST);
            glScissor(rim_left+(royale.views>1?royale.rect[royale.current_view][0]:0),
                      rim_bottom+(royale.views>1?royale.rect[royale.current_view][1]:0),
                      rim_right-rim_left,rim_top-rim_bottom);
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        }
        if(batch_tiles)glDrawArrays(GL_QUADS,0,(layer==4?rim_count:region->tile_count)*4);
        else if(region&&region->tile_count) {
            glBegin(GL_QUADS);
            for(unsigned i=0;i<region->tile_count;i++) {
                unsigned x=region->tiles[i].x,y=region->tiles[i].y;
                const SmbTransferTile* tile=&region->tiles[i];unsigned cw=tile->width,ch=tile->height;
                float l=-1+2.f*x/region->surface_width,r=-1+2.f*(x+cw)/region->surface_width;
                float t=1-2.f*y/region->surface_height,b=1-2.f*(y+ch)/region->surface_height;
                float offset=tile->uniform?.5f:(!overlay&&royale.state?SMB_ROYALE_GUTTER:1.f);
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
        if(layer==4)glPopAttrib();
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
void smb_gl_replay_region(const SmbRegionFrame* region){
    smb_gl_composite_format(NULL,NULL,NULL,region->width,region->height,0,1,NULL,0,region);
}
void smb_gl_composite_cached(unsigned w,unsigned h,int overlay) {
    smb_gl_composite_format(NULL,NULL,NULL,w,h,overlay,1,NULL,0,NULL);
}

/* Capture after SM64 has also drawn held objects, scenery and its lives count. */
void smb_host_render_hud(void);
unsigned smb_host_title_frames(void);
void smb_gl_capture_frame(void) {
    if(getenv("SMB_SMOKE")&&getenv("SMB_END_REPLAY")){
        extern int smb_end_record(void);
        static FILE* movie;static unsigned count;
        if(smb_end_record()){
            GLint vp[4];glGetIntegerv(GL_VIEWPORT,vp);
            if(!movie){movie=fopen(getenv("SMB_END_REPLAY"),"wb");fprintf(stderr,"ENDING capture=%dx%d\n",vp[2],vp[3]);}
            if(movie){
                static unsigned char pixels[960*540*4];
                glReadPixels(0,0,960,540,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
                fwrite(pixels,1,sizeof pixels,movie);
                if(++count%300==0)fprintf(stderr,"ENDING frame=%u\n",count);
            }
        }
    }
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
        if(getenv("SMB_RIDE_VIEW"))bit=frame>=10&&frame<=135&&frame%5==0?1u<<(frame/5):0;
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
