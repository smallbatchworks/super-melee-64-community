/* Small host platform boundary; both simulations remain on the main thread. */
#ifndef SMB_PLATFORM_H
#define SMB_PLATFORM_H
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#include <io.h>
#include <direct.h>
#define getpid _getpid
/* SDL and the statically linked host have separate CRT environment caches.
 * Keep the host cache, SDL cache and Win32 process environment consistent. */
static int smb_host_setenv(const char* name,const char* value,int overwrite) {
    if(!overwrite&&getenv(name))return 0;
    if(_putenv_s(name,value))return -1;
    return SDL_setenv(name,value,1);
}
static int smb_host_unsetenv(const char* name) {
    int result=_putenv_s(name,"");
    if(SDL_setenv(name,"",1))result=-1;
    if(!SetEnvironmentVariableA(name,NULL))result=-1;
    return result;
}
#define setenv smb_host_setenv
#define unsetenv smb_host_unsetenv
#define unlink _unlink
#define usleep(us) Sleep(((us)+999)/1000)
#define RTLD_NOW 0
#define RTLD_LOCAL 0
static void* dlopen(const char* path,int flags){(void)flags;return (void*)LoadLibraryA(path);}
static void* dlsym(void* module,const char* name){return (void*)GetProcAddress((HMODULE)module,name);}
static const char* dlerror(void){static char message[80];snprintf(message,sizeof message,"Windows loader error %lu",GetLastError());return message;}
#else
#include <dlfcn.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/time.h>
#include <unistd.h>
#endif

/* SDL's generic HID fallback has different button/axis positions. Register
 * this measured Stealth Pivot profile without replacing known SDL mappings. */
static void smb_controller_prepare(void) {
#ifdef _WIN32
    for(int i=0;i<SDL_NumJoysticks();i++)if(SDL_JoystickGetDeviceVendor(i)==0x10f5&&SDL_JoystickGetDeviceProduct(i)==0x7103&&!SDL_IsGameController(i)) {
        SDL_JoystickGUID native_guid=SDL_JoystickGetDeviceGUID(i);char* existing=SDL_GameControllerMappingForGUID(native_guid);if(existing){SDL_free(existing);continue;}
        char guid[64],mapping[768];SDL_JoystickGetGUIDString(SDL_JoystickGetDeviceGUID(i),guid,sizeof guid);
        snprintf(mapping,sizeof mapping,"%s,Turtle Beach Stealth Pivot,a:b0,b:b1,x:b3,y:b4,leftshoulder:b6,rightshoulder:b7,back:b10,start:b11,leftstick:b13,rightstick:b14,lefttrigger:b8,righttrigger:b9,leftx:a0,lefty:a1,rightx:a3,righty:a4,dpup:h0.1,dpdown:h0.4,dpleft:h0.8,dpright:h0.2,platform:Windows,",guid);
        if(SDL_GameControllerAddMapping(mapping)>=0)fprintf(stderr,"SMB CONTROLLER PROFILE name=StealthPivot guid=%s\n",guid);
    }
#endif
}
static int smb_controller_preferred(int i) {
    const char* wanted=getenv("SMB_CONTROLLER_GUID");if(!wanted||strlen(wanted)!=32)return 0;
    SDL_JoystickGUID a=SDL_JoystickGetGUIDFromString(wanted),b=SDL_JoystickGetDeviceGUID(i);
    /* Connection/firmware versions may change; retain the chosen VID/PID. */
    return !memcmp(a.data,b.data,16)||(!memcmp(a.data+4,b.data+4,8)&&SDL_JoystickGetDeviceVendor(i)!=0);
}
/* A disconnected leader must never adopt a guest's controller. */
extern int smb_local_pad_owner(SDL_JoystickID id);
static int smb_controller_choose(int configured) {
    smb_controller_prepare();int count=SDL_NumJoysticks();
    int fallback=-1,preferred=-1;
    for(int i=0;i<count;i++)if(SDL_IsGameController(i)){
        int seat=smb_local_pad_owner(SDL_JoystickGetDeviceInstanceID(i));
        if(!seat)return i;
        if(seat>0)continue;
        if(preferred<0&&smb_controller_preferred(i))preferred=i;
        if(fallback<0||configured==i)fallback=i;
    }
    if(preferred>=0)return preferred;
    if(fallback>=0)return fallback;
    return -1;
}

/* Read both stick axes from the calibrated Windows receiver profile, even
 * when the wireless controller wakes without a new SDL device instance. */
static void smb_controller_read_left(SDL_GameController* pad,int16_t* x,int16_t* y) {
    *x=SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTX);
    *y=SDL_GameControllerGetAxis(pad,SDL_CONTROLLER_AXIS_LEFTY);
#ifdef _WIN32
    SDL_Joystick* joystick=SDL_GameControllerGetJoystick(pad);
    if(SDL_JoystickGetVendor(joystick)==0x10f5&&SDL_JoystickGetProduct(joystick)==0x7103&&
       SDL_JoystickNumAxes(joystick)>=5) {
        SDL_GameControllerButtonBind bx=SDL_GameControllerGetBindForAxis(pad,SDL_CONTROLLER_AXIS_LEFTX);
        SDL_GameControllerButtonBind by=SDL_GameControllerGetBindForAxis(pad,SDL_CONTROLLER_AXIS_LEFTY);
        if(bx.bindType==SDL_CONTROLLER_BINDTYPE_AXIS&&bx.value.axis==0&&
           by.bindType==SDL_CONTROLLER_BINDTYPE_AXIS&&by.value.axis==1) {
            *x=SDL_JoystickGetAxis(joystick,0);
            *y=SDL_JoystickGetAxis(joystick,1);
        }
    }
#endif
}
#endif
