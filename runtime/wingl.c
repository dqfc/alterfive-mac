/* Windows: which OpenGL the game draws with. The PC's own driver comes first. Where that has no usable OpenGL (Windows then
   answers with "GDI Generic", OpenGL 1.1), the game starts again with the Mesa in the mesa folder, which draws on the processor.
   It takes a new process: gdi32 keeps the first opengl32.dll it saw. The driver is tried again at each start.
   The exe does not import opengl32.dll (build.sh has no -lopengl32): the pointers its OpenGL 1.1 calls go through are here. */
#include "rt.h"
#ifdef _WIN32
#include <wchar.h>
/* name, bytes of arguments: `i686-w64-mingw32-nm -u obj/rt_*.o | grep __imp__gl` lists what is needed */
#define GL11(X) X(glBindTexture,8)X(glClear,4)X(glClearColor,16)X(glClearDepth,8)X(glDisable,4)X(glEnable,4)X(glGenTextures,8)X(glGetFloatv,8)\
 X(glGetIntegerv,8)X(glGetString,4)X(glIsEnabled,4)X(glLineWidth,4)X(glPixelStorei,8)X(glReadPixels,28)X(glTexImage2D,36)X(glTexParameteri,12)\
 X(glTexSubImage2D,36)X(wglCreateContext,4)X(wglGetProcAddress,4)X(wglMakeCurrent,8)
#define X(n,k) FARPROC imp_##n __asm__("__imp__" #n "@" #k);
GL11(X)
#undef X
static HMODULE lib;static int mesa;
static int(WINAPI*choose)(HDC,const PIXELFORMATDESCRIPTOR*)=ChoosePixelFormat;static int(WINAPI*describe)(HDC,int,UINT,PIXELFORMATDESCRIPTOR*)=(void*)DescribePixelFormat;
static BOOL(WINAPI*set)(HDC,int,const PIXELFORMATDESCRIPTOR*)=SetPixelFormat,(WINAPI*swap)(HDC)=SwapBuffers;
extern char exe_dir[1024];int relaunch(void);
static HMODULE load_mesa(void){char p[1100];wchar_t w[1100];snprintf(p,sizeof p,"%s\\mesa\\opengl32.dll",exe_dir);if(!MultiByteToWideChar(CP_UTF8,0,p,-1,w,1100))return 0;
 HMODULE m=LoadLibraryExW(w,0,LOAD_WITH_ALTERED_SEARCH_PATH);if(!m)LOG("no Mesa in the mesa folder (error %lu)",GetLastError());return m;}
/* soft: config.ini asks for Mesa. An opengl32.dll next to the exe goes before Windows' own, as with any program */
void gl_load(int soft){wchar_t e[16]=L"";GetEnvironmentVariableW(L"AF_GL",e,16);SetEnvironmentVariableW(L"AF_GL",0);
 {OSVERSIONINFOW v={sizeof v};LONG(WINAPI*g)(OSVERSIONINFOW*)=(void*)GetProcAddress(GetModuleHandleA("ntdll.dll"),"RtlGetVersion");if(g&&!g(&v))LOG("Windows %lu.%lu.%lu",v.dwMajorVersion,v.dwMinorVersion,v.dwBuildNumber);}
 if((soft||!wcscmp(e,L"mesa"))&&(lib=load_mesa())){mesa=1;char y[256]="";GetEnvironmentVariableA("AF_GLWHY",y,sizeof y);LOG("OpenGL: using Mesa from the mesa folder%s%s",y[0]?", as the driver would not do: ":"",y);void*f;
#define X(v,n) if((f=(void*)GetProcAddress(lib,n)))v=f;
  X(choose,"wglChoosePixelFormat")X(describe,"wglDescribePixelFormat")X(set,"wglSetPixelFormat")X(swap,"wglSwapBuffers")
#undef X
 }
 SetEnvironmentVariableW(L"AF_GLWHY",0);if(!lib)lib=LoadLibraryW(L"opengl32.dll");if(!lib)fatal("opengl32.dll could not be loaded (error %lu)",GetLastError());
#define X(n,k) if(!(imp_##n=GetProcAddress(lib,#n)))fatal("opengl32.dll has no %s",#n);
 GL11(X)
#undef X
}
/* 0 when the driver does not have it. Before OpenGL 3 the framebuffer functions can be there as ...EXT only */
FARPROC gl_find(const char*n){char b[80];for(int i=0;i<2;i++){snprintf(b,sizeof b,"%s%s",n,i?"EXT":"");FARPROC f=((FARPROC(WINAPI*)(const char*))imp_wglGetProcAddress)(b);
  if((u32)f<4||(int)f==-1)f=GetProcAddress(lib,b);if(f)return f;if(!strstr(n,"buffer"))break;}return 0;}
/* this OpenGL will not do: start again with Mesa, or, if this is Mesa or there is none, say so */
void gl_giveup(const char*why){const char*r=imp_glGetString?((const char*(WINAPI*)(u32))imp_glGetString)(0x1F01):0;char b[128];snprintf(b,sizeof b,"%s",r?r:"none");LOG("OpenGL: %s (renderer: %s)",why,b);
 if(!mesa&&!getenv("AF_NOMESA")){char p[1100];wchar_t w[1100];snprintf(p,sizeof p,"%s\\mesa\\libgallium_wgl.dll",exe_dir);MultiByteToWideChar(CP_UTF8,0,p,-1,w,1100);
  if(GetFileAttributesW(w)!=INVALID_FILE_ATTRIBUTES){LOG("starting again with Mesa");char y[256];snprintf(y,sizeof y,"%s (renderer: %s)",why,b);SetEnvironmentVariableA("AF_GLWHY",y);   /* the new process starts log.txt anew */SetEnvironmentVariableW(L"AF_GL",L"mesa");if(relaunch())TerminateProcess(GetCurrentProcess(),0);}}
 fatal("This PC's graphics driver has no usable OpenGL: %s (renderer: %s).\n\nInstall the newest graphics driver from NVIDIA, AMD or Intel and restart the PC. "
  "If the game's mesa folder is missing, extract the whole zip again: with it the game runs without a driver.",why,b);}
/* Windows can put its own OpenGL 1.1 first although the driver has formats: then the driver's first fitting one */
static int pick(HDC dc,const PIXELFORMATDESCRIPTOR*want){PIXELFORMATDESCRIPTOR p;int f=choose(dc,want);
#define PLAIN(p) (((p).dwFlags&(PFD_GENERIC_FORMAT|PFD_GENERIC_ACCELERATED))==PFD_GENERIC_FORMAT)
 if(f&&describe(dc,f,sizeof p,&p)&&!PLAIN(p))return f;
 int n=describe(dc,1,sizeof p,&p);for(int i=1;i<=n;i++)if(describe(dc,i,sizeof p,&p)&&(p.dwFlags&want->dwFlags)==want->dwFlags&&!PLAIN(p)&&p.iPixelType==PFD_TYPE_RGBA&&p.cColorBits>=24){LOG("pixel format %d instead of %d",i,f);return i;}
 return f;}
void gl_open(HDC dc){PIXELFORMATDESCRIPTOR p={sizeof p,1,PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER,PFD_TYPE_RGBA,32,.cDepthBits=24,.cStencilBits=8};
 int f=pick(dc,&p);HGLRC rc=0;if(!f||!set(dc,f,&p))gl_giveup("no pixel format");
 rc=((HGLRC(WINAPI*)(HDC))imp_wglCreateContext)(dc);if(!rc||!((BOOL(WINAPI*)(HDC,HGLRC))imp_wglMakeCurrent)(dc,rc))gl_giveup("could not create a context");
 static const char*const need[]={"glBindFramebuffer","glBlitFramebuffer","glGenFramebuffers","glRenderbufferStorage","glCreateShader","glUseProgram","glBufferData"};
 for(int i=0;i<7;i++)if(!gl_find(need[i])){char b[100];snprintf(b,sizeof b,"%s is missing",need[i]);gl_giveup(b);}}
void gl_swap(HDC dc){swap(dc);}
#endif
