#include "gfx_font8x8.h"
#include "gfx.h"
#include "buffer_bridge.h"
#include "io_glfw_bridge.h"
#include "gfx_gl_api.h"
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef io_res
typedef uintptr_t Term;
typedef void *Env;
typedef struct IoWork{int code;const char*text;}IoWork;
extern char *io_cstr(Env, Term, uint64_t *);
#endif
#define NG 16u
#define NS 64u
#define NB 128u
#define MASK 255u
static char *f32_to_cstr(float value);
static __attribute__((unused)) char *f32_to_cstr(float value)
{
    static char buffers[4][32];
    static unsigned int next_buffer;
    char *buffer = buffers[next_buffer++ % 4u];
    (void)snprintf(buffer, 32u, "%.9g", (double)value);
    return buffer;
}
typedef struct { GLFWwindow *window; uint32_t gen; int active; } G;
typedef struct { GLuint id; uint32_t owner,gen; int active; } S;
typedef struct { GLuint vao,vbo; const void *ptr; size_t size; uint32_t stride,owner,gen; int active; } B;
static G gs[NG]; static S ss[NS]; static B bs[NB];
static uint32_t handle(uint32_t g,uint32_t i){return (g<<8)|(i+1u);}
static int decode(uint32_t h,uint32_t cap,uint32_t *i,uint32_t *g){uint32_t n=h&MASK;*g=h>>8;if(!h||!n||n>cap||!*g)return EINVAL;*i=n-1;return 0;}
static G *lookup(uint32_t h){uint32_t i,g;if(decode(h,NG,&i,&g)||!gs[i].active||gs[i].gen!=g)return NULL;return &gs[i];}
static char *load(const char *p){FILE*f;long n;char*s;if(!p||(f=fopen(p,"rb"))==NULL)return NULL;if(fseek(f,0,SEEK_END)||(n=ftell(f))<0||fseek(f,0,SEEK_SET)){fclose(f);return NULL;}s=malloc((size_t)n+1);if(!s){fclose(f);return NULL;}if(fread(s,1,(size_t)n,f)!=(size_t)n){free(s);fclose(f);return NULL;}s[n]=0;fclose(f);return s;}
static GLuint compile(GLenum type,const char *path){char *src=load(path);GLuint id;GLint ok=0;if(!src)return 0;id=glCreateShader(type);if(!id){free(src);return 0;}const GLchar *p=src;glShaderSource(id,1,&p,NULL);glCompileShader(id);glGetShaderiv(id,GL_COMPILE_STATUS,&ok);free(src);if(!ok){glDeleteShader(id);return 0;}return id;}
int gfx_init(uint32_t w,uint32_t*out){GLFWwindow*p=NULL;if(!out)return EINVAL;*out=0;if(io_glfw_get_window(w,&p)||!p)return EINVAL;for(uint32_t i=0;i<NG;i++)if(!gs[i].active){GLint profile=0,major=0,minor=0;if(!gs[i].gen)gs[i].gen=1;gs[i].window=p;gs[i].active=1;*out=handle(gs[i].gen,i);glfwMakeContextCurrent(p);glGetIntegerv(GL_MAJOR_VERSION,&major);glGetIntegerv(GL_MINOR_VERSION,&minor);glGetIntegerv(GL_CONTEXT_PROFILE_MASK,&profile);fprintf(stderr,"[gfx-gl] context=%d.%d profile=%s version=%s renderer=%s\\n",major,minor,(profile&GL_CONTEXT_COMPATIBILITY_PROFILE_BIT)?"compatibility":(profile&GL_CONTEXT_CORE_PROFILE_BIT)?"core":"unknown",(const char*)glGetString(GL_VERSION),(const char*)glGetString(GL_RENDERER));return 0;}return ENOSPC;}
static GfxOverlayRect gfx_overlay_rects[GFX_OVERLAY_MAX_RECTS];
static uint32_t gfx_overlay_rect_count = 0u;

static int gfx_gl_draw_overlay(G *gfx)
{
    if (gfx_overlay_rect_count == 0u)
        return 0;
    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(gfx->window, &width, &height);
    if (width <= 0 || height <= 0)
        return 0;

    GLint program = 0;
    GLint matrix_mode = GL_MODELVIEW;
    GLint blend_factors[4] = { GL_ONE, GL_ZERO, GL_ONE, GL_ZERO };
    GLint polygon_modes[2] = { GL_FILL, GL_FILL };
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_MATRIX_MODE, &matrix_mode);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blend_factors[0]);
    glGetIntegerv(GL_BLEND_DST_RGB, &blend_factors[1]);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend_factors[2]);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blend_factors[3]);
    glGetIntegerv(GL_POLYGON_MODE, polygon_modes);
    GLboolean blend_enabled = glIsEnabled(GL_BLEND);
    GLboolean depth_enabled = glIsEnabled(GL_DEPTH_TEST);
    GLboolean texture_enabled = glIsEnabled(GL_TEXTURE_2D);
    GLboolean cull_enabled = glIsEnabled(GL_CULL_FACE);
    GLboolean scissor_enabled = glIsEnabled(GL_SCISSOR_TEST);
    GLfloat current_color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glGetFloatv(GL_CURRENT_COLOR, current_color);

    glUseProgram(0u);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                        GL_ONE_MINUS_SRC_ALPHA);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0.0, (double)width, (double)height, 0.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glBegin(GL_QUADS);
    for (uint32_t i = 0u; i < gfx_overlay_rect_count; ++i) {
        const GfxOverlayRect *rect = &gfx_overlay_rects[i];
        glColor4ub((GLubyte)(rect->rgba >> 24),
                   (GLubyte)(rect->rgba >> 16),
                   (GLubyte)(rect->rgba >> 8),
                   (GLubyte)rect->rgba);
        glVertex2f(rect->x, rect->y);
        glVertex2f(rect->x + rect->w, rect->y);
        glVertex2f(rect->x + rect->w, rect->y + rect->h);
        glVertex2f(rect->x, rect->y + rect->h);
    }
    glEnd();
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode((GLenum)matrix_mode);

    glBlendFuncSeparate((GLenum)blend_factors[0], (GLenum)blend_factors[1],
                        (GLenum)blend_factors[2], (GLenum)blend_factors[3]);
    glPolygonMode(GL_FRONT, (GLenum)polygon_modes[0]);
    glPolygonMode(GL_BACK, (GLenum)polygon_modes[1]);
    glColor4fv(current_color);
    if (!blend_enabled)
        glDisable(GL_BLEND);
    if (depth_enabled)
        glEnable(GL_DEPTH_TEST);
    if (texture_enabled)
        glEnable(GL_TEXTURE_2D);
    if (cull_enabled)
        glEnable(GL_CULL_FACE);
    if (scissor_enabled)
        glEnable(GL_SCISSOR_TEST);
    glUseProgram((GLuint)program);
    return glGetError() == GL_NO_ERROR ? 0 : EIO;
}

int gfx_begin_frame(uint32_t h,float r,float g,float b,float a){G*x=lookup(h);int w=0,he=0;if(!x)return EINVAL;gfx_overlay_rect_count=0u;glfwMakeContextCurrent(x->window);glfwGetFramebufferSize(x->window,&w,&he);glViewport(0,0,w,he);glClearColor(r,g,b,a);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);return glGetError()==GL_NO_ERROR?0:EIO;}
int gfx_create_shader(uint32_t h,const char*vp,const char*fp,uint32_t*out){G*x=lookup(h);GLuint v,f,p;GLint ok=0;if(!x||!vp||!fp||!out)return EINVAL;*out=0;glfwMakeContextCurrent(x->window);v=compile(GL_VERTEX_SHADER,vp);if(!v)return EINVAL;f=compile(GL_FRAGMENT_SHADER,fp);if(!f){glDeleteShader(v);return EINVAL;}p=glCreateProgram();if(!p){glDeleteShader(v);glDeleteShader(f);return ENOMEM;}glAttachShader(p,v);glAttachShader(p,f);glLinkProgram(p);glDeleteShader(v);glDeleteShader(f);glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(p);return EINVAL;}for(uint32_t i=0;i<NS;i++)if(!ss[i].active){if(!ss[i].gen)ss[i].gen=1;ss[i].id=p;ss[i].owner=h;ss[i].active=1;*out=handle(ss[i].gen,i);return 0;}glDeleteProgram(p);return ENOSPC;}
int gfx_bind_instance_buffer(uint32_t h,uint32_t mem,uint32_t stride,uint32_t*out){G*x=lookup(h);void*ptr=NULL;size_t size=0;uint32_t actual=0;if(!x||!out||stride<16||stride%4)return EINVAL;*out=0;if(bend_buffer_view(mem,&ptr,&size,&actual)||!ptr||!size||stride!=actual||size%stride)return EINVAL;glfwMakeContextCurrent(x->window);for(uint32_t i=0;i<NB;i++)if(!bs[i].active){B*b=&bs[i];if(!b->gen)b->gen=1;glGenVertexArrays(1,&b->vao);glGenBuffers(1,&b->vbo);if(!b->vao||!b->vbo){if(b->vao)glDeleteVertexArrays(1,&b->vao);if(b->vbo)glDeleteBuffers(1,&b->vbo);return EIO;}glBindVertexArray(b->vao);glBindBuffer(GL_ARRAY_BUFFER,b->vbo);glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)size,ptr,GL_DYNAMIC_DRAW);glEnableVertexAttribArray(1);glVertexAttribPointer(1,4,GL_FLOAT,GL_FALSE,(GLsizei)stride,(const void*)0);glVertexAttribDivisor(1,1);glBindVertexArray(0);b->ptr=ptr;b->size=size;b->stride=stride;b->owner=h;b->active=1;*out=handle(b->gen,i);return glGetError()==GL_NO_ERROR?0:EIO;}return ENOSPC;}
int gfx_draw_instanced(uint32_t h,uint32_t sh,uint32_t bh,uint32_t count){G*x=lookup(h);uint32_t si,sg,bi,bg;if(!x||decode(sh,NS,&si,&sg)||decode(bh,NB,&bi,&bg))return EINVAL;S*s=&ss[si];B*b=&bs[bi];if(!s->active||s->gen!=sg||s->owner!=h||!b->active||b->gen!=bg||b->owner!=h||(uint64_t)count*b->stride>b->size||count>INT32_MAX)return EINVAL;glfwMakeContextCurrent(x->window);glUseProgram(s->id);glBindVertexArray(b->vao);glBindBuffer(GL_ARRAY_BUFFER,b->vbo);glBufferData(GL_ARRAY_BUFFER,(GLsizeiptr)b->size,b->ptr,GL_DYNAMIC_DRAW);glDrawArraysInstanced(GL_TRIANGLES,0,3,(GLsizei)count);glBindVertexArray(0);return glGetError()==GL_NO_ERROR?0:EIO;}
int gfx_end_frame(uint32_t h){G*x=lookup(h);if(!x)return EINVAL;glfwMakeContextCurrent(x->window);int code=gfx_gl_draw_overlay(x);gfx_overlay_rect_count=0u;if(code)return code;glfwSwapBuffers(x->window);return 0;}
int gfx_shutdown(uint32_t h){G*x=lookup(h);if(!x)return EINVAL;glfwMakeContextCurrent(x->window);for(uint32_t i=0;i<NS;i++)if(ss[i].active&&ss[i].owner==h){glDeleteProgram(ss[i].id);ss[i].active=0;if(ss[i].gen<UINT32_MAX)ss[i].gen++;}for(uint32_t i=0;i<NB;i++)if(bs[i].active&&bs[i].owner==h){glDeleteBuffers(1,&bs[i].vbo);glDeleteVertexArrays(1,&bs[i].vao);bs[i].active=0;if(bs[i].gen<UINT32_MAX)bs[i].gen++;}x->active=0;x->window=NULL;if(x->gen<UINT32_MAX)x->gen++;return 0;}
#ifndef BEND_GFX_GL_NO_BEND_FFI
#ifndef io_res
extern Term io_res(Env,IoWork*,Term);extern void io_eff(uint32_t,Term(*)(Env,Term*,IoWork*));
#endif
#ifndef CID
#define C_ID(x) 0
#define CID C_ID
#endif
static Term result(Env e,IoWork*w,Term v,int c){w->code=c;w->text=NULL;return io_res(e,w,v);}
Term gfx_init_run(Env e,Term*f,IoWork*w){uint32_t h=0;int c=gfx_init((uint32_t)f[0],&h);return result(e,w,h,c);}static void __attribute__((constructor)) gfx_init_use(void){io_eff(CID(init),gfx_init_run);}
Term gfx_begin_frame_run(Env e,Term*f,IoWork*w){float v[4];for(int i=0;i<4;i++){uint32_t bits=(uint32_t)f[i+1];memcpy(&v[i],&bits,4);}int c=gfx_begin_frame((uint32_t)f[0],v[0],v[1],v[2],v[3]);return result(e,w,0,c);}static void __attribute__((constructor)) gfx_begin_frame_use(void){io_eff(CID(begin_frame),gfx_begin_frame_run);}
Term gfx_create_shader_run(Env e,Term*f,IoWork*w){uint32_t h=0;uint64_t vs_len=0,fs_len=0;char*vs=io_cstr(e,f[1],&vs_len);char*fs=io_cstr(e,f[2],&fs_len);if(!vs||!fs){free(vs);free(fs);return result(e,w,0,ENOMEM);}int c=gfx_create_shader((uint32_t)f[0],vs,fs,&h);free(vs);free(fs);return result(e,w,h,c);}static void __attribute__((constructor)) gfx_create_shader_use(void){io_eff(CID(create_shader),gfx_create_shader_run);}
Term gfx_bind_instance_buffer_run(Env e,Term*f,IoWork*w){uint32_t h=0;int c=gfx_bind_instance_buffer((uint32_t)f[0],(uint32_t)f[1],(uint32_t)f[2],&h);return result(e,w,h,c);}static void __attribute__((constructor)) gfx_bind_instance_buffer_use(void){io_eff(CID(bind_instance_buffer),gfx_bind_instance_buffer_run);}
Term gfx_draw_instanced_run(Env e,Term*f,IoWork*w){int c=gfx_draw_instanced((uint32_t)f[0],(uint32_t)f[1],(uint32_t)f[2],(uint32_t)f[3]);return result(e,w,0,c);}static void __attribute__((constructor)) gfx_draw_instanced_use(void){io_eff(CID(draw_instanced),gfx_draw_instanced_run);}
Term gfx_end_frame_run(Env e,Term*f,IoWork*w){int c=gfx_end_frame((uint32_t)f[0]);return result(e,w,0,c);}static void __attribute__((constructor)) gfx_end_frame_use(void){io_eff(CID(end_frame),gfx_end_frame_run);}
Term gfx_shutdown_run(Env e,Term*f,IoWork*w){int c=gfx_shutdown((uint32_t)f[0]);return result(e,w,0,c);}static void __attribute__((constructor)) gfx_shutdown_use(void){io_eff(CID(shutdown),gfx_shutdown_run);}

static float gfx_bits_to_f32(uint32_t bits) { float v = 0.0f; memcpy(&v, &bits, 4); return v; }
Term gfx_draw_rect_run(Env e, Term *f, IoWork *w) {
    int c = gfx_draw_rect((uint32_t)f[0], gfx_bits_to_f32((uint32_t)f[1]), gfx_bits_to_f32((uint32_t)f[2]),
                          gfx_bits_to_f32((uint32_t)f[3]), gfx_bits_to_f32((uint32_t)f[4]), (uint32_t)f[5]);
    return result(e, w, 0, c);
}
#if defined(CID____src_gfx_draw_rect)
static void __attribute__((constructor)) gfx_draw_rect_use(void) { io_eff(CID(draw_rect), gfx_draw_rect_run); }
#endif


Term gfx_draw_text_run(Env e, Term *f, IoWork *w) {
    uint64_t len = 0;
    char *txt = io_cstr(e, f[3], &len);
    if (!txt) return result(e, w, 0, ENOMEM);
    int c = gfx_draw_text((uint32_t)f[0], gfx_bits_to_f32((uint32_t)f[1]), gfx_bits_to_f32((uint32_t)f[2]),
                          txt, (uint32_t)f[4]);
    free(txt);
    return result(e, w, 0, c);
}
#if defined(CID____src_gfx_draw_text)
static void __attribute__((constructor)) gfx_draw_text_use(void) { io_eff(CID(draw_text), gfx_draw_text_run); }
#endif
#endif

int gfx_create_compute_pipeline(uint32_t gfx, const char *spirv_path, uint32_t *out) {
    (void)gfx; (void)spirv_path;
    if (out) *out = 0u;
    return ENOSYS;
}
int gfx_bind_compute_buffer(uint32_t gfx, uint32_t pipeline, uint32_t binding, uint32_t buffer) {
    (void)gfx; (void)pipeline; (void)binding; (void)buffer;
    return ENOSYS;
}
int gfx_dispatch_compute(uint32_t gfx, uint32_t pipeline, uint32_t gx, uint32_t gy, uint32_t gz) {
    (void)gfx; (void)pipeline; (void)gx; (void)gy; (void)gz;
    return ENOSYS;
}

int gfx_draw_rect(uint32_t gfx, float x, float y, float w, float h, uint32_t rgba) {
    if (!gfx || w <= 0.0f || h <= 0.0f) return EINVAL;
    (void)gfx_overlay_push_rect(gfx_overlay_rects, &gfx_overlay_rect_count, GFX_OVERLAY_MAX_RECTS, x, y, w, h, rgba);
    return 0;
}
int gfx_draw_text(uint32_t gfx, float x, float y, const char *text, uint32_t rgba) {
    if (!gfx || !text) return EINVAL;
    gfx_overlay_append_text(gfx_overlay_rects, &gfx_overlay_rect_count, GFX_OVERLAY_MAX_RECTS, x, y, 2.0f, text, rgba);
    return 0;
}
int gfx_draw_graph(uint32_t gfx, float x, float y, float w, float h, const float *samples, uint32_t count) {
    if (!gfx || !samples || count == 0u || w <= 0.0f || h <= 0.0f) return EINVAL;
    gfx_overlay_append_graph(gfx_overlay_rects, &gfx_overlay_rect_count, GFX_OVERLAY_MAX_RECTS, x, y, w, h, samples, count, 0x40E080FFu);
    return 0;
}
