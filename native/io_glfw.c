#include "io_bus.h"
#include "io_glfw_bridge.h"
#include <string.h>
#ifndef io_res
typedef uintptr_t Term;
typedef void* Env;
typedef struct IoWork { int code; const char* text; } IoWork;
extern Term io_res(Env e, IoWork* w, Term value);
extern Term term_pak(uint32_t cid, uint32_t value);
extern void io_eff(uint32_t cid, Term (*run)(Env, Term*, IoWork*));
#endif
#ifndef CID
#define C_ID(x) 0
#define CID C_ID
#endif
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
typedef struct IoWindow { GLFWwindow* window; double last_time; float delta_time; float scroll_y; uint32_t text_codepoint; uint32_t mouse_pressed; uint32_t mouse_released; IoBus bus; int key_states[8]; int mouse_states[3]; int active; } IoWindow;
static IoWindow windows[16];
static IoWindow* io_window(uint32_t h);
static void io_glfw_scroll(GLFWwindow* window,double x,double y){
 (void)x;for(uint32_t i=0;i<16;i++)if(windows[i].active&&windows[i].window==window){windows[i].scroll_y+=(float)y;break;}
}
static void io_glfw_character(GLFWwindow* window,unsigned int codepoint){
 for(uint32_t i=0;i<16;i++)if(windows[i].active&&windows[i].window==window){windows[i].text_codepoint=(uint32_t)codepoint;break;}
}
static void io_glfw_mouse_button(GLFWwindow* window,int button,int action,int mods){
 (void)mods;if(button<0||button>=3)return;for(uint32_t i=0;i<16;i++)if(windows[i].active&&windows[i].window==window){uint32_t bit=1u<<(unsigned)button;if(action==GLFW_PRESS)windows[i].mouse_pressed|=bit;else if(action==GLFW_RELEASE)windows[i].mouse_released|=bit;break;}
}
int io_glfw_init(uint32_t width,uint32_t height,uint32_t title_id,uint32_t* out_handle){
 (void)title_id; if(!out_handle||!width||!height)return EINVAL;
 if(!glfwInit())return EIO;
 glfwDefaultWindowHints();
 glfwWindowHint(GLFW_CLIENT_API,GLFW_OPENGL_API);
 glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,3);
 glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
 glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_COMPAT_PROFILE);
 glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT,GLFW_FALSE);
 for(uint32_t i=0;i<16;i++)if(!windows[i].active){
  GLFWwindow*w=glfwCreateWindow((int)width,(int)height,"bend-SDK",NULL,NULL);
  if(!w){glfwTerminate();return EIO;}
  memset(&windows[i],0,sizeof(windows[i]));windows[i].window=w;windows[i].last_time=glfwGetTime();windows[i].active=1;glfwSetScrollCallback(w,io_glfw_scroll);glfwSetCharCallback(w,io_glfw_character);glfwSetMouseButtonCallback(w,io_glfw_mouse_button);*out_handle=i+1;return 0;
 }
 glfwTerminate();return ENOSPC;
}
int io_glfw_init_vk(uint32_t width,uint32_t height,uint32_t title_id,uint32_t* out_handle){
 (void)title_id; if(!out_handle||!width||!height)return EINVAL;
 if(!glfwInit())return EIO;
 glfwWindowHint(GLFW_CLIENT_API,GLFW_NO_API);
 for(uint32_t i=0;i<16;i++)if(!windows[i].active){
  GLFWwindow*w=glfwCreateWindow((int)width,(int)height,"bend-SDK Vulkan",NULL,NULL);
  glfwDefaultWindowHints();
  if(!w){glfwTerminate();return EIO;}
  memset(&windows[i],0,sizeof(windows[i]));windows[i].window=w;windows[i].last_time=glfwGetTime();windows[i].active=1;glfwSetScrollCallback(w,io_glfw_scroll);glfwSetCharCallback(w,io_glfw_character);glfwSetMouseButtonCallback(w,io_glfw_mouse_button);*out_handle=i+1;return 0;
 }
 glfwDefaultWindowHints();
 glfwTerminate();return ENOSPC;
}
static IoWindow* io_window(uint32_t h){if(!h||h>16||!windows[h-1].active)return NULL;return &windows[h-1];}
int io_glfw_ui_get_input(uint32_t h,IoUiInput*out){
 IoWindow*w=io_window(h);if(!w||!out)return EINVAL;memset(out,0,sizeof(*out));glfwPollEvents();
 double x=0.0,y=0.0;int ww=0,wh=0,fw=0,fh=0;glfwGetCursorPos(w->window,&x,&y);glfwGetWindowSize(w->window,&ww,&wh);glfwGetFramebufferSize(w->window,&fw,&fh);
 if(ww>0&&wh>0){out->mouse_x=(float)x*(float)fw/(float)ww;out->mouse_y=(float)y*(float)fh/(float)wh;}
 out->width=fw>0?(uint32_t)fw:0u;out->height=fh>0?(uint32_t)fh:0u;
 for(int i=0;i<3;i++)if(glfwGetMouseButton(w->window,i)==GLFW_PRESS)out->mouse_buttons|=1u<<(unsigned)i;
 out->mouse_pressed=w->mouse_pressed;w->mouse_pressed=0u;out->mouse_released=w->mouse_released;w->mouse_released=0u;
 if(glfwGetKey(w->window,GLFW_KEY_ESCAPE)==GLFW_PRESS)out->keys|=1u;
 if(glfwGetKey(w->window,GLFW_KEY_LEFT_CONTROL)==GLFW_PRESS||glfwGetKey(w->window,GLFW_KEY_RIGHT_CONTROL)==GLFW_PRESS)out->keys|=2u;
 if(glfwGetKey(w->window,GLFW_KEY_V)==GLFW_PRESS)out->keys|=4u;
 if(glfwGetKey(w->window,GLFW_KEY_C)==GLFW_PRESS)out->keys|=8u;
 if(glfwGetKey(w->window,GLFW_KEY_BACKSPACE)==GLFW_PRESS)out->keys|=IO_UI_KEY_BACKSPACE;
 if(glfwGetKey(w->window,GLFW_KEY_ENTER)==GLFW_PRESS||glfwGetKey(w->window,GLFW_KEY_KP_ENTER)==GLFW_PRESS)out->keys|=IO_UI_KEY_ENTER;
 out->scroll_y=w->scroll_y;w->scroll_y=0.0f;out->text_codepoint=w->text_codepoint;w->text_codepoint=0u;
 if((out->keys&6u)==6u){const char*clipboard=glfwGetClipboardString(w->window);if(clipboard)snprintf(out->clipboard,sizeof(out->clipboard),"%s",clipboard);}
 out->should_close=glfwWindowShouldClose(w->window)!=0;return 0;
}
int io_glfw_ui_wait_events(uint32_t h){IoWindow*w=io_window(h);if(!w)return EINVAL;glfwWaitEvents();return 0;}
int io_glfw_poll(uint32_t h,uint32_t arena,uint32_t* count){
 IoWindow*w=io_window(h);if(!w||!count)return EINVAL;
 glfwPollEvents();int e=io_bus_init(&w->bus,arena);if(e)return e;
 int keys[]={GLFW_KEY_SPACE,GLFW_KEY_ESCAPE,GLFW_KEY_ENTER,GLFW_KEY_LEFT,GLFW_KEY_RIGHT,GLFW_KEY_UP,GLFW_KEY_DOWN,GLFW_KEY_R};
 for(size_t i=0;i<sizeof(keys)/sizeof(keys[0]);i++){int s=glfwGetKey(w->window,keys[i])==GLFW_PRESS; if(s!=w->key_states[i]){IoEvent ev={s?IO_EVENT_KEY_DOWN:IO_EVENT_KEY_UP,keys[i],0,0,0,s,0,0};if((e=io_bus_push(&w->bus,&ev)))return e;w->key_states[i]=s;}} for(int i=0;i<3;i++){int s=glfwGetMouseButton(w->window,i)==GLFW_PRESS;if(s!=w->mouse_states[i]){IoEvent ev={IO_EVENT_MOUSE_BUTTON,0,0,0,i,s,0,0};if((e=io_bus_push(&w->bus,&ev)))return e;w->mouse_states[i]=s;}}
 double x=0,y=0;glfwGetCursorPos(w->window,&x,&y);IoEvent move={IO_EVENT_MOUSE_MOVE,0,(float)x,(float)y,0,0,0,0};if((e=io_bus_push(&w->bus,&move)))return e;
 int width=0,height=0;glfwGetWindowSize(w->window,&width,&height);IoEvent resize={IO_EVENT_WINDOW_RESIZE,0,0,0,0,0,(uint32_t)width,(uint32_t)height};if((e=io_bus_push(&w->bus,&resize)))return e;
 double now=glfwGetTime();w->delta_time=(float)(now-w->last_time);w->last_time=now;return io_bus_count(&w->bus,count);
}
int io_glfw_should_close(uint32_t h){IoWindow*w=io_window(h);return w?glfwWindowShouldClose(w->window):1;}
float io_glfw_delta_time(uint32_t h){IoWindow*w=io_window(h);return w?w->delta_time:0.0f;}
int io_glfw_shutdown(uint32_t h){IoWindow*w=io_window(h);if(!w)return EINVAL;glfwDestroyWindow(w->window);w->window=NULL;w->active=0;glfwTerminate();return 0;}

static __attribute__((unused)) int io_glfw_event_read(uint32_t h,uint32_t index,IoEvent*ev){IoWindow*w=io_window(h);if(!w||!ev)return EINVAL;return io_bus_read(&w->bus,index,ev);}
static __attribute__((unused)) Term io_glfw_result(Env e,IoWork*w,Term value,int code){w->code=code;w->text=NULL;return io_res(e,w,value);}
#if CID(init_vk)
Term io_init_vk_run(Env e,Term*f,IoWork*w){uint32_t h=0;int c=io_glfw_init_vk((uint32_t)f[0],(uint32_t)f[1],(uint32_t)f[2],&h);return io_glfw_result(e,w,(Term)h,c);}
static void __attribute__((constructor)) io_init_vk_use(void){io_eff(CID(init_vk),io_init_vk_run);}
#endif
#if CID(init)
Term io_init_run(Env e,Term*f,IoWork*w){uint32_t h=0;int c=io_glfw_init((uint32_t)f[0],(uint32_t)f[1],(uint32_t)f[2],&h);return io_glfw_result(e,w,(Term)h,c);}
static void __attribute__((constructor)) io_init_use(void){io_eff(CID(init),io_init_run);}
#endif

#if CID(poll)
Term io_poll_run(Env e,Term*f,IoWork*w){uint32_t n=0;int c=io_glfw_poll((uint32_t)f[0],(uint32_t)f[1],&n);return io_glfw_result(e,w,(Term)n,c);}
static void __attribute__((constructor)) io_poll_use(void){io_eff(CID(poll),io_poll_run);}
#endif

#if CID(should_close)
Term io_should_close_run(Env e,Term*f,IoWork*w){int c=io_glfw_should_close((uint32_t)f[0]);return io_glfw_result(e,w,(Term)(c!=0),0);}
static void __attribute__((constructor)) io_should_close_use(void){io_eff(CID(should_close),io_should_close_run);}
#endif

#if CID(delta_time)
Term io_delta_time_run(Env e,Term*f,IoWork*w){float v=io_glfw_delta_time((uint32_t)f[0]);uint32_t bits=0;memcpy(&bits,&v,sizeof(bits));return io_glfw_result(e,w,(Term)bits,0);}
static void __attribute__((constructor)) io_delta_time_use(void){io_eff(CID(delta_time),io_delta_time_run);}
#endif

#if CID(shutdown)
Term io_shutdown_run(Env e,Term*f,IoWork*w){int c=io_glfw_shutdown((uint32_t)f[0]);return io_glfw_result(e,w,term_pak(CID(Unit),0),c);}
static void __attribute__((constructor)) io_shutdown_use(void){io_eff(CID(shutdown),io_shutdown_run);}
#endif

#if CID(event_type)
Term io_event_type_run(Env e,Term*f,IoWork*w){IoEvent v;int c=io_glfw_event_read((uint32_t)f[0],(uint32_t)f[1],&v);return io_glfw_result(e,w,c?0:(Term)(uint32_t)v.type,c);}
static void __attribute__((constructor)) io_event_type_use(void){io_eff(CID(event_type),io_event_type_run);}
#endif

#if CID(event_key)
Term io_event_key_run(Env e,Term*f,IoWork*w){IoEvent v;int c=io_glfw_event_read((uint32_t)f[0],(uint32_t)f[1],&v);return io_glfw_result(e,w,c?0:(Term)(uint32_t)v.key,c);}
static void __attribute__((constructor)) io_event_key_use(void){io_eff(CID(event_key),io_event_key_run);}
#endif

#if CID(event_button)
Term io_event_button_run(Env e,Term*f,IoWork*w){IoEvent v;int c=io_glfw_event_read((uint32_t)f[0],(uint32_t)f[1],&v);return io_glfw_result(e,w,c?0:(Term)(uint32_t)v.button,c);}
static void __attribute__((constructor)) io_event_button_use(void){io_eff(CID(event_button),io_event_button_run);}
#endif

#if CID(event_action)
Term io_event_action_run(Env e,Term*f,IoWork*w){IoEvent v;int c=io_glfw_event_read((uint32_t)f[0],(uint32_t)f[1],&v);return io_glfw_result(e,w,c?0:(Term)(uint32_t)v.action,c);}
static void __attribute__((constructor)) io_event_action_use(void){io_eff(CID(event_action),io_event_action_run);}
#endif

#if CID(event_width)
Term io_event_width_run(Env e,Term*f,IoWork*w){IoEvent v;int c=io_glfw_event_read((uint32_t)f[0],(uint32_t)f[1],&v);return io_glfw_result(e,w,c?0:(Term)(uint32_t)v.width,c);}
static void __attribute__((constructor)) io_event_width_use(void){io_eff(CID(event_width),io_event_width_run);}
#endif

#if CID(event_height)
Term io_event_height_run(Env e,Term*f,IoWork*w){IoEvent v;int c=io_glfw_event_read((uint32_t)f[0],(uint32_t)f[1],&v);return io_glfw_result(e,w,c?0:(Term)(uint32_t)v.height,c);}
static void __attribute__((constructor)) io_event_height_use(void){io_eff(CID(event_height),io_event_height_run);}
#endif

#if CID(event_x)
Term io_event_x_run(Env e,Term*f,IoWork*w){IoEvent v;uint32_t bits=0;int c=io_glfw_event_read((uint32_t)f[0],(uint32_t)f[1],&v);if(!c)memcpy(&bits,&v.x,sizeof(bits));return io_glfw_result(e,w,(Term)bits,c);}
static void __attribute__((constructor)) io_event_x_use(void){io_eff(CID(event_x),io_event_x_run);}
#endif

#if CID(event_y)
Term io_event_y_run(Env e,Term*f,IoWork*w){IoEvent v;uint32_t bits=0;int c=io_glfw_event_read((uint32_t)f[0],(uint32_t)f[1],&v);if(!c)memcpy(&bits,&v.y,sizeof(bits));return io_glfw_result(e,w,(Term)bits,c);}
static void __attribute__((constructor)) io_event_y_use(void){io_eff(CID(event_y),io_event_y_run);}
#endif

int io_glfw_get_window(uint32_t handle, GLFWwindow **out_window)
{
    IoWindow *entry = io_window(handle);
    if (!entry || !out_window) return EINVAL;
    *out_window = entry->window;
    return 0;
}
