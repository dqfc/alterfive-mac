/* Window, input, OpenGL bridge, file access and Java-side replacements */
#include "rt.h"
#ifdef _WIN32
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <mmsystem.h>
#include <wininet.h>
#include <GL/gl.h>
#elif defined __APPLE__
#include <OpenGL/gl.h>
#elif defined __EMSCRIPTEN__
#include <GLES3/gl3.h>
#include <emscripten.h>
#define glClearDepth glClearDepthf
#else
#include <GL/gl.h>
#endif
#include <time.h>
#include "../gen/syms.h"
void load_modules(void);void run_init(void);void audio_init(void);double audio_peak(void);void audio_suspend(int);
static HWND win;static int W=1280,H_=720,cw,ch_,fullscreen,quit,kbd,vsync=0;static double interval=0;   /* seconds per frame, 0 = unlimited */
#ifdef _WIN32
static HDC dc;
/* Opening a web page: on a thread of its own, after Ctrl and Shift are let go (Windows and browsers give held keys a meaning of
   their own), and by other routes if Windows reports that the first one failed. Every result goes to log.txt. */
static int run_hidden(const wchar_t*exe,const wchar_t*args){wchar_t sys[MAX_PATH],path[MAX_PATH+40],cmd[2400];GetWindowsDirectoryW(sys,MAX_PATH);_snwprintf(path,MAX_PATH+40,L"%ls\\%ls",sys,exe);_snwprintf(cmd,2400,L"\"%ls\" %ls",path,args);cmd[2399]=0;
 STARTUPINFOW si={sizeof si};PROCESS_INFORMATION pi;if(!CreateProcessW(path,cmd,0,0,0,0,0,0,&si,&pi)){LOG("  %ls failed, error %lu",exe,GetLastError());return 0;}CloseHandle(pi.hThread);CloseHandle(pi.hProcess);LOG("  started %ls",exe);return 1;}
static DWORD WINAPI url_thread(void*a){wchar_t*u=a,q[2100];
 for(int i=0;i<200&&((GetAsyncKeyState(VK_CONTROL)|GetAsyncKeyState(VK_SHIFT))&0x8000);i++)Sleep(10);
 HRESULT co=CoInitializeEx(0,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);AllowSetForegroundWindow(ASFW_ANY);int ok=0;
 for(int k=0;k<2&&!ok;k++){SHELLEXECUTEINFOW e={sizeof e};e.fMask=SEE_MASK_NOASYNC|SEE_MASK_FLAG_NO_UI;e.lpVerb=k?0:L"open";e.lpFile=u;e.nShow=SW_SHOWNORMAL;
  ok=ShellExecuteExW(&e);LOG("  ShellExecute (%s): %s, code %d, error %lu",k?"default":"open",ok?"ok":"failed",(int)(INT_PTR)e.hInstApp,ok?0:GetLastError());}
 if(!ok){_snwprintf(q,2100,L"\"%ls\"",u);q[2099]=0;ok=run_hidden(L"explorer.exe",q);}
 if(!ok){_snwprintf(q,2100,L"url.dll,FileProtocolHandler %ls",u);q[2099]=0;run_hidden(L"system32\\rundll32.exe",q);}
 if(SUCCEEDED(co))CoUninitialize();free(u);return 0;}
static void open_url(const char*u){LOG("openURL %.*s",(int)strcspn(u,"#"),u);   /* what follows a # is private (plus.c, the Discord login) */
 if(strncmp(u,"http://",7)&&strncmp(u,"https://",8))return;wchar_t*w=malloc(2048*2);if(!MultiByteToWideChar(CP_UTF8,0,u,-1,w,2048)){free(w);return;}
 HANDLE t=CreateThread(0,1<<20,url_thread,w,0,0);if(t)CloseHandle(t);else{LOG("  no thread, error %lu",GetLastError());url_thread(w);}}
#else
static void open_url(const char*u){LOG("openURL %.*s",(int)strcspn(u,"#"),u);   /* what follows a # is private (plus.c, the Discord login) */
 if(strncmp(u,"http://",7)&&strncmp(u,"https://",8))return;plat_url(u);}
#endif
/* ---- Check for updates (plus.c): one https GET, on a thread of its own. Windows: WinINet; Mac: plat_fetch in mac.m.
   AF_UPDATE_URL, for tests, asks another address instead. */
#ifdef _WIN32
static int http_get(const char*url,char*out,int n){int ok=0;DWORD got=0,code=0,len=sizeof code,to=15000;out[0]=0;
 HINTERNET h=InternetOpenA("AlterFiveGDPS",INTERNET_OPEN_TYPE_PRECONFIG,0,0,0);if(!h){LOG("  InternetOpen: error %lu",GetLastError());return 0;}
 InternetSetOptionA(h,INTERNET_OPTION_CONNECT_TIMEOUT,&to,sizeof to);InternetSetOptionA(h,INTERNET_OPTION_RECEIVE_TIMEOUT,&to,sizeof to);
 HINTERNET r=InternetOpenUrlA(h,url,"Cache-Control: no-cache\r\n",(DWORD)-1,INTERNET_FLAG_RELOAD|INTERNET_FLAG_NO_CACHE_WRITE|INTERNET_FLAG_NO_UI|INTERNET_FLAG_NO_COOKIES,0);
 if(!r)LOG("  InternetOpenUrl: error %lu",GetLastError());
 else{if(HttpQueryInfoA(r,HTTP_QUERY_STATUS_CODE|HTTP_QUERY_FLAG_NUMBER,&code,&len,0)&&code==200){DWORD k;ok=1;while(got+1<(DWORD)n&&InternetReadFile(r,out+got,n-1-got,&k)&&k)got+=k;}
  else LOG("  HTTP status %lu",code);InternetCloseHandle(r);}
 out[got]=0;InternetCloseHandle(h);return ok;}
#else
#define http_get plat_fetch
#endif
typedef struct{char url[400];char*out;int max;volatile int*state;}Fetch;
static DWORD WINAPI fetch_thread(void*a){Fetch*f=a;int ok=http_get(f->url,f->out,f->max);LOG("update check %s: %s",f->url,ok?f->out:"failed");
 __sync_synchronize();*f->state=ok?2:3;free(f);return 0;}
void plus_fetch(const char*url,char*out,int max,volatile int*state){Fetch*f=calloc(1,sizeof*f);const char*o=getenv("AF_UPDATE_URL");
 snprintf(f->url,sizeof f->url,"%s",o&&*o?o:url);f->out=out;f->max=max;f->state=state;
 HANDLE t=CreateThread(0,1<<20,fetch_thread,f,0,0);
#ifdef _WIN32
 if(t)CloseHandle(t);
#endif
 if(!t){LOG("update check: no thread");free(f);*state=3;}}
void update_cleanup(void);void update_at_exit(void);int update_quit_now(void);void files_check(void);   /* update.c */
/* ---- assets */
#ifdef __EMSCRIPTEN__   /* web.c: from assets.pack, or one song from the site */
void*web_asset(const char*,u32*);int web_has(const char*);
void*load_asset(const char*name,u32*size){const char*b=strrchr(name,'/');b=b?b+1:name;void*d=web_asset(b,size);if(!d&&!strstr(name,".dat"))LOG("asset %s MISSING",name);return d;}
static int has_asset(const char*name){const char*b=strrchr(name,'/');b=b?b+1:name;return *b&&web_has(b);}
#else
/* the game crashes over a picture it can't load (CCTextureAtlas::initWithFile frees itself, and its caller goes on with it), so a missing
   or cut off one is replaced by a small see-through one. bad_asset, the first of them, is named in the crash message (hle.c) */
char bad_asset[128];
int png_ok(const u8*d,u32 n){if(n<57||memcmp(d,"\x89PNG\r\n\x1a\n",8))return 0;for(u32 i=n-8;i+1024>n&&i>8;i--)if(!memcmp(d+i,"IEND",4))return 1;return 0;}
static void*blank_png(const char*b,u32*size){static const u8 px[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,8,0,0,0,8,8,6,0,0,0,196,15,190,139,0,0,0,13,73,68,65,84,120,218,99,96,24,5,32,0,0,1,8,0,1,93,183,25,13,0,0,0,0,73,69,78,68,174,66,96,130};
 u8*d=malloc(sizeof px);if(!d)return 0;memcpy(d,px,sizeof px);if(size)*size=sizeof px;if(!bad_asset[0])snprintf(bad_asset,sizeof bad_asset,"%s",b);return d;}
static int is_png(const char*b){size_t n=strlen(b);return n>4&&!strcmp(b+n-4,".png");}
void*load_asset(const char*name,u32*size){const char*b=strrchr(name,'/');b=b?b+1:name;char p[1400];snprintf(p,sizeof p,"%s" SEP "assets" SEP "%s",exe_dir,b);FILE*f=u8open(p,"rb");static int tr=-1;if(tr<0)tr=getenv("AF_TRACE")!=0;if(tr||(!f&&!strstr(name,".dat")))LOG("asset %s%s",name,f?"":" MISSING");if(!f)return is_png(b)?blank_png(b,size):0;fseek(f,0,SEEK_END);u32 n=ftell(f);fseek(f,0,SEEK_SET);u8*d=malloc(n+1);if(!d)fatal("Out of memory loading %s",name);n=fread(d,1,n,f);d[n]=0;fclose(f);
 if(is_png(b)&&!png_ok(d,n)){LOG("asset %s DAMAGED",name);free(d);return blank_png(b,size);}if(size)*size=n;return d;}
static int has_asset(const char*name){const char*b=strrchr(name,'/');b=b?b+1:name;if(!*b)return 0;char p[1400];wchar_t w[1400];snprintf(p,sizeof p,"%s" SEP "assets" SEP "%s",exe_dir,b);MultiByteToWideChar(CP_UTF8,0,p,-1,w,1400);return GetFileAttributesW(w)!=INVALID_FILE_ATTRIBUTES;}
#endif
O(_ZN7cocos2d11CCFileUtils18getFileDataFromZipEPKcS2_Pm){u32 n=0;void*d=A(2)?load_asset(S(2),&n):0;if(A(3))M32(A(3))=n;RET(d);}
O(_ZN7cocos2d11CCFileUtils20existFileDataFromZipEPKcS2_){RET(A(2)&&has_asset(S(2)));}
O(_ZN7cocos2d7unzOpenEPKc){RET(1);}O(_ZN7cocos2d8unzCloseEPv){RET(0);}O(_ZN7cocos2d13unzLocateFileEPvPKci){RET(has_asset(S(1))?0:-100);}
/* ---- JNI: only static calls to a handful of Java helpers are ever made */
#define JB 0x5E000000u
static u32 envvt[240],vmvt[8],env_=0,vm_=0;typedef struct{void*p;u32 n;}JArr;
static const char*jm[]={"getCocos2dxPackageName","getCurrentLanguage","openURL","setAnimationInterval","showMessageBox","terminateProcess","openIMEKeyboard","closeIMEKeyboard","getUserID","isNetworkAvailable","createTextBitmap","doesFileExist","loadAndDecryptFileToString","setKeyboardState","shouldResumeSound","sendMail","openAppPage","logEvent","loadingFinished","onToggleKeyboard",0};
O(_ZN7cocos2d9JniHelper19getStaticMethodInfoERNS_14JniMethodInfo_EPKcS4_S4_){u32 i=A(0);const char*n=S(2);for(int k=0;jm[k];k++)if(!strcmp(jm[k],n)){M32(i)=(u32)&env_;M32(i+4)=1;M32(i+8)=k+1;RET(1);return;}static char seen[2000];if(!strstr(seen,n)&&strlen(seen)<1900){strcat(seen,n);strcat(seen," ");LOG("java method ignored: %s %s",n,S(3));}RET(0);}
#ifdef _WIN32
static u32 text_bitmap(const char*t,const char*font,int size,int al,int w,int h){wchar_t wt[4096],wf[128];int n=MultiByteToWideChar(CP_UTF8,0,t,-1,wt,4096)-1;MultiByteToWideChar(CP_UTF8,0,font&&*font?font:"Arial",-1,wf,128);HDC d=CreateCompatibleDC(0);HFONT f=CreateFontW(-size,0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,wf);SelectObject(d,f);
 RECT r={0,0,w?w:8192,0};u32 fl=DT_NOPREFIX|(w?DT_WORDBREAK:0)|((al&15)==3?DT_CENTER:(al&15)==2?DT_RIGHT:0);DrawTextW(d,wt,n,&r,fl|DT_CALCRECT);if(!w)w=r.right+1;int th=r.bottom;if(!h)h=th;if(w<1)w=1;if(h<1)h=1;
 BITMAPINFO bi={{sizeof(BITMAPINFOHEADER),w,-h,1,32}};u8*px;HBITMAP bm=CreateDIBSection(d,&bi,0,(void**)&px,0,0);SelectObject(d,bm);SetBkMode(d,TRANSPARENT);SetTextColor(d,0xffffff);int v=al>>4;int y=v==3?(h-th)/2:v==2?h-th:0;r=(RECT){0,y<0?0:y,w,h};DrawTextW(d,wt,n,&r,fl);GdiFlush();for(int i=0;i<w*h;i++){u8 a=px[4*i+1];px[4*i]=px[4*i+1]=px[4*i+2]=px[4*i+3]=a;}
 JArr a={px,w*h*4};guest(G_Java_org_cocos2dx_lib_Cocos2dxBitmap_nativeInitBitmapDC,5,(u32)&env_,1,w,h,(u32)&a);DeleteDC(d);DeleteObject(bm);DeleteObject(f);return 0;}
#else
static u32 text_bitmap(const char*t,const char*font,int size,int al,int w,int h){int a=al&15,v=al>>4;u8*g=plat_text(t,font&&*font?font:"Arial",size,0,a==3?2:a==2?1:0,v==3?2:v==2?1:0,&w,&h);if(!g)return 0;u32*px=malloc(w*h*4);for(int i=0;i<w*h;i++)px[i]=g[i]*0x01010101u;free(g);
 JArr a_={px,w*h*4};guest(G_Java_org_cocos2dx_lib_Cocos2dxBitmap_nativeInitBitmapDC,5,(u32)(uptr)&env_,1,w,h,(u32)(uptr)&a_);free(px);return 0;}
#endif
static u64 jcall(int id,u32 ap){const char*n=jm[id-1];u32 a0=ap?M32(ap):0;
 if(!strcmp(n,"getCocos2dxPackageName"))return(u32)_strdup("com.avixel.alterfivegdps");
 if(!strcmp(n,"getCurrentLanguage"))return(u32)_strdup("en");
 if(!strcmp(n,"setAnimationInterval")){double d;memcpy(&d,(void*)((ap+7)&~7u),8);return 0;}   /* the port paces frames itself, see fps_limit */
 if(!strcmp(n,"openURL")){open_url((char*)a0);return 0;}
 if(!strcmp(n,"showMessageBox")){
#ifdef _WIN32
  MessageBoxA(win,(char*)M32(ap+4),(char*)a0,0);
#else
  plat_box((char*)(uptr)a0,(char*)(uptr)M32(ap+4));
#endif
  return 0;}
 if(!strcmp(n,"terminateProcess")){quit=1;return 0;}
 if(!strcmp(n,"openIMEKeyboard")){kbd=1;return 0;}if(!strcmp(n,"closeIMEKeyboard")){kbd=0;return 0;}
 if(!strcmp(n,"isNetworkAvailable")||!strcmp(n,"shouldResumeSound"))return 1;
 if(!strcmp(n,"doesFileExist")){char b[2048];FILE*f=u8open(map_path((char*)a0,b),"rb");if(f)fclose(f);return f!=0;}
 if(!strcmp(n,"loadAndDecryptFileToString"))return(u32)_strdup("");
 if(!strcmp(n,"createTextBitmap"))return text_bitmap((char*)a0,(char*)M32(ap+4),M32(ap+8),M32(ap+12),M32(ap+16),M32(ap+20));
 if(!strcmp(n,"getUserID")){/* stable random per-install id */char p[1100],b[64]="";snprintf(p,sizeof p,"%s" SEP "device_id.txt",save_dir);FILE*f=u8open(p,"rb");if(f){fgets(b,60,f);fclose(f);}if(strlen(b)<16){
#ifdef _WIN32
  GUID g;CoCreateGuid(&g);snprintf(b,sizeof b,"%08lx%04x%04x%02x%02x%02x%02x",g.Data1,g.Data2,g.Data3,g.Data4[0],g.Data4[1],g.Data4[2],g.Data4[3]);
#else
  u32 g[3]={0};FILE*q=fopen("/dev/urandom","rb");if(q){fread(g,4,3,q);fclose(q);}snprintf(b,sizeof b,"%08x%08x%08x",g[0],g[1],g[2]);
#endif
  f=u8open(p,"wb");if(f){fputs(b,f);fclose(f);}}return(u32)_strdup(b);}
 return 0;}
int jni_dispatch(CPU*c,u32 a){u32 s=(a-JB)/4;if(a<JB||s>=240+8)return 0;if(s>=240){if(s-240==6||s-240==4)M32(A(1))=(u32)&env_;RET(0);return 1;}
 switch(s){case 6:RET(1);break;case 15:case 17:case 228:RET(0);break;case 21:case 25:RET(A(1));break;case 22:case 23:break;case 113:RET(1);break;
 case 115:case 118:case 130:case 142:case 136:case 133:case 139:{u64 r=jcall(A(2),A(3));if(s==139||s==133)setQ(c,0,r);else RET((u32)r);break;}
 case 167:RET(_strdup(A(1)?S(1):""));break;case 168:RET(strlen(S(1)));break;case 169:if(A(2))M8(A(2))=0;RET(A(1));break;case 170:break;
 case 171:RET(((JArr*)A(1))->n);break;
 case 200:memcpy(P(4),(u8*)((JArr*)A(1))->p+A(2),A(3));break;case 203:case 205:memcpy(P(4),(u8*)((JArr*)A(1))->p+4*A(2),4*A(3));break;
 default:fatal("JNI slot %u used from %s",s,sym_at(c->r[14]));}return 1;}
/* ---- OpenGL: the guest's framebuffer 0 is an internal texture, scaled to the window */
#ifdef _WIN32
void gl_load(int soft);FARPROC gl_find(const char*n);void gl_open(HDC dc);void gl_swap(HDC dc);void gl_giveup(const char*why);   /* wingl.c */
static FARPROC glf(const char*n){FARPROC f=gl_find(n);if(!f)fatal("Your graphics driver lacks %s (OpenGL 2.1+ with framebuffer objects is needed)",n);return f;}
#else
static FARPROC glf(const char*n){FARPROC f=(FARPROC)plat_proc(n);if(!f)fatal("Your graphics driver lacks %s (OpenGL 2.1+ with framebuffer objects is needed)",n);return f;}
#endif
#ifdef __EMSCRIPTEN__   /* direct calls: WebAssembly refuses a call through a pointer of another type. Those that return something: */
#define IS_glCheckFramebufferStatus ,1
#define IS_glCreateProgram ,1
#define IS_glCreateShader ,1
#define IS_glGetAttribLocation ,1
#define IS_glGetError ,1
#define IS_glGetUniformLocation ,1
#define IS_glIsEnabled ,1
#define GL(n,k) GLa(n,k,IS_##n)
#define GLa(n,k,x) GLb(n,k,x,0,0)
#define GLb(n,k,x,y,...) GLc##y(n,k)
#define GLc0(n,k) H(n){n GA##k;}
#define GLc1(n,k) H(n){RET(n GA##k);}
#else
#define GL(n,k) H(n){static FARPROC f;if(!f)f=glf(#n);RET(((u32 WINAPI(*)GT##k)f)GA##k);}
#endif
#define GT0 (void)
#define GA0 ()
#define GT1 (uptr)
#define GA1 (A(0))
#define GT2 (uptr,uptr)
#define GA2 (A(0),A(1))
#define GT3 (uptr,uptr,uptr)
#define GA3 (A(0),A(1),A(2))
#define GT4 (uptr,uptr,uptr,uptr)
#define GA4 (A(0),A(1),A(2),A(3))
#define GT5 (uptr,uptr,uptr,uptr,uptr)
#define GA5 (A(0),A(1),A(2),A(3),A(4))
#define GT6 (uptr,uptr,uptr,uptr,uptr,uptr)
#define GA6 (A(0),A(1),A(2),A(3),A(4),A(5))
#define GT7 (uptr,uptr,uptr,uptr,uptr,uptr,uptr)
#define GA7 (A(0),A(1),A(2),A(3),A(4),A(5),A(6))
#define GT8 (uptr,uptr,uptr,uptr,uptr,uptr,uptr,uptr)
#define GA8 (A(0),A(1),A(2),A(3),A(4),A(5),A(6),A(7))
#define GT9 (uptr,uptr,uptr,uptr,uptr,uptr,uptr,uptr,uptr)
#define GA9 (A(0),A(1),A(2),A(3),A(4),A(5),A(6),A(7),A(8))
#ifdef _WIN32
#define GF1(n) GL(n,1)
#define GU(n,k,t,a) GL(n,k)
#elif defined __EMSCRIPTEN__
#define GF1(n) H(n){n(F(0));}
#define GU(n,k,t,a) H(n){n a;}
#else
#define GF1(n) H(n){static FARPROC f;if(!f)f=glf(#n);((void(*)(float))f)(F(0));}
#define GU(n,k,t,a) H(n){static FARPROC f;if(!f)f=glf(#n);((void(*)t)f)a;}
#endif
GL(glActiveTexture,1)GL(glAttachShader,2)GL(glBindAttribLocation,3)GL(glBindBuffer,2)GL(glBindRenderbuffer,2)GL(glBindTexture,2)GL(glBlendFunc,2)GL(glBufferData,4)GL(glBufferSubData,4)GL(glCheckFramebufferStatus,1)GL(glClear,1)GU(glClearColor,4,(float,float,float,float),(F(0),F(1),F(2),F(3)))GL(glClearStencil,1)GL(glCompileShader,1)GL(glCompressedTexImage2D,8)GL(glCreateProgram,0)GL(glCreateShader,1)GL(glDeleteBuffers,2)GL(glDeleteFramebuffers,2)GL(glDeleteProgram,1)GL(glDeleteRenderbuffers,2)GL(glDeleteShader,1)GL(glDeleteTextures,2)GL(glDepthFunc,1)GL(glDisable,1)GL(glDisableVertexAttribArray,1)GL(glDrawArrays,3)GL(glDrawElements,4)GL(glEnable,1)GL(glEnableVertexAttribArray,1)GL(glFramebufferRenderbuffer,4)GL(glFramebufferTexture2D,5)GL(glGenBuffers,2)GL(glGenFramebuffers,2)GL(glGenRenderbuffers,2)GL(glGenTextures,2)GL(glGenerateMipmap,1)GL(glGetError,0)GL(glGetFloatv,2)GL(glGetProgramInfoLog,4)GL(glGetProgramiv,3)GL(glGetShaderInfoLog,4)GL(glGetShaderiv,3)
#ifdef _WIN32
GL(glGetString,1)
#else
H(glGetString){static char*s[8];u32 k=A(0)==0x8B8C?4:A(0)-0x1F00;if(k>4){RET(0);return;}if(!s[k]){const char*t=(const char*)glGetString(A(0));s[k]=strdup(t?t:"");}RET((uptr)s[k]);}
#endif
GL(glGetUniformLocation,2)GF1(glLineWidth)GL(glLinkProgram,1)GL(glPixelStorei,2)GL(glReadPixels,7)GL(glRenderbufferStorage,4)GL(glScissor,4)GL(glTexImage2D,9)GL(glTexParameteri,3)GU(glUniform1f,2,(int,float),(A(0),F(1)))GL(glUniform1i,2)GU(glUniform2f,3,(int,float,float),(A(0),F(1),F(2)))GL(glUniform2fv,3)GU(glUniform3f,4,(int,float,float,float),(A(0),F(1),F(2),F(3)))GL(glUniform3fv,3)GU(glUniform4f,5,(int,float,float,float,float),(A(0),F(1),F(2),F(3),F(4)))GL(glUniform4fv,3)GL(glUniformMatrix4fv,4)GL(glUseProgram,1)GL(glVertexAttribPointer,6)GL(glViewport,4)
H(glClearDepthf){glClearDepth(F(0));}
static u32 fbo,ftex,frb;typedef void(WINAPI*GF)();
#define G(n) ((void(WINAPI*)())glf(#n))
static void(WINAPI*bindfb)(u32,u32);static void(WINAPI*blit)(int,int,int,int,int,int,int,int,u32,u32);
H(glBindFramebuffer){u32 f=A(1);bindfb(0x8D40,f?f:fbo);}
H(glGetIntegerv){glGetIntegerv(A(0),P(1));if(A(0)==0x8CA6&&M32(A(1))==fbo)M32(A(1))=0;}
#ifdef __EMSCRIPTEN__   /* the game's shaders are what WebGL takes */
H(glShaderSource){glShaderSource(A(0),A(1),P(2),P(3));}
/* WebGL reads RGBA only */
static void read_px(int x,int y,int w,int h,u32 fmt,u32 type,void*o){if(fmt!=GL_RGB){glReadPixels(x,y,w,h,fmt,type,o);return;}u8*t=malloc(w*h*4),*d=o;if(!t)return;glReadPixels(x,y,w,h,GL_RGBA,type,t);for(int i=0;i<w*h;i++)memcpy(d+3*i,t+4*i,3);free(t);}
#define glReadPixels read_px
#else
H(glShaderSource){static void(WINAPI*f)(u32,u32,const char**,int*);if(!f)f=(void*)glf("glShaderSource");u32 n=A(1),*g=P(2);const char*s[16];int*l=P(3);if(n>16)n=16;for(u32 i=0;i<n;i++)s[i]=(char*)(uptr)g[i];size_t t=0;for(u32 i=0;i<n;i++)t+=l&&l[i]>=0?l[i]:strlen(s[i]);char*b=malloc(t+200),*o=b+sprintf(b,"#version 120\n#define lowp\n#define mediump\n#define highp\n");for(u32 i=0;i<n;i++){size_t k=l&&l[i]>=0?l[i]:strlen(s[i]);memcpy(o,s[i],k);o+=k;}*o=0;
 for(char*p=b;(p=strstr(p,"precision "));){char*e=strchr(p,';');if(!e)break;memset(p,' ',e-p+1);}
 const char*q=b;f(A(0),1,&q,0);free(b);}
#endif
#ifdef _WIN32
static void gl_window(void){dc=GetDC(win);gl_open(dc);
 BOOL(WINAPI*si)(int)=(void*)wglGetProcAddress("wglSwapIntervalEXT");if(si)si(vsync);}
#define SWAP() gl_swap(dc)
#else
static void gl_window(void){plat_gl(vsync);}
#define SWAP() plat_swap()
#endif
static int auto_res;   /* config.ini leaves the resolution to us */
static void gl_init(void){gl_window();
 LOG("GL: %s / %s",(char*)glGetString(GL_VERSION),(char*)glGetString(GL_RENDERER));
#ifdef _WIN32
 /* drawn by the processor: the monitor's full height is too much for it, unless config.ini asks for it */
 {const char*r=(const char*)glGetString(GL_RENDERER);if(auto_res&&r&&(strstr(r,"llvmpipe")||strstr(r,"softpipe"))){W=1280;H_=720;LOG("software OpenGL: drawing at %dx%d",W,H_);}}
#endif
 bindfb=(void*)glf("glBindFramebuffer");blit=(void*)glf("glBlitFramebuffer");
 glGenTextures(1,&ftex);glBindTexture(GL_TEXTURE_2D,ftex);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,W,H_,0,GL_RGBA,GL_UNSIGNED_BYTE,0);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glBindTexture(GL_TEXTURE_2D,0);
 ((void(WINAPI*)(int,u32*))glf("glGenRenderbuffers"))(1,&frb);((void(WINAPI*)(u32,u32))glf("glBindRenderbuffer"))(0x8D41,frb);((void(WINAPI*)(u32,u32,int,int))glf("glRenderbufferStorage"))(0x8D41,0x88F0,W,H_);
 ((void(WINAPI*)(int,u32*))glf("glGenFramebuffers"))(1,&fbo);bindfb(0x8D40,fbo);((void(WINAPI*)(u32,u32,u32,u32,int))glf("glFramebufferTexture2D"))(0x8D40,0x8CE0,GL_TEXTURE_2D,ftex,0);void(WINAPI*fr)(u32,u32,u32,u32)=(void*)glf("glFramebufferRenderbuffer");
 fr(0x8D40,0x8D00,0x8D41,frb);fr(0x8D40,0x8D20,0x8D41,frb);   /* what the older framebuffer extension knows as well */
 if(((u32(WINAPI*)(u32))glf("glCheckFramebufferStatus"))(0x8D40)!=0x8CD5)
#ifdef _WIN32
  gl_giveup("framebuffer setup failed");
#else
  fatal("Framebuffer setup failed");
#endif
}
static void box(int*x,int*y,int*w,int*h){*w=cw;*h=cw*H_/W;if(*h>ch_){*h=ch_;*w=ch_*W/H_;}*x=(cw-*w)/2;*y=(ch_-*h)/2;}
/* optional counters in the top left corner of the picture: small text images, redrawn when their text or colour changes and copied over each frame */
static int show_fps,show_cps;
typedef struct{u32 tex,fb;int tw,th,mh;u32 col;char s[48];}Lbl;
static double now_s(void){LARGE_INTEGER q,f;QueryPerformanceCounter(&q);QueryPerformanceFrequency(&f);return (double)q.QuadPart/f.QuadPart;}
/* draws text b in colour col (0xRRGGBB) with its top edge at y=top; returns its height */
static int lbl_draw(Lbl*L,const char*b,u32 col,int x,int top,int h){enum{TW=256,TH=64};
 if(!L->tex||L->mh!=h||L->col!=col||strcmp(L->s,b)){L->mh=h;L->col=col;snprintf(L->s,sizeof L->s,"%s",b);int s=h/36;if(s<12)s=12;if(s>44)s=44;
#ifdef _WIN32
  static u8*px;static HDC d;static HFONT fo;static int fs;
  if(!d){BITMAPINFO bi={{sizeof(BITMAPINFOHEADER),TW,TH,1,32}};d=CreateCompatibleDC(0);SelectObject(d,CreateDIBSection(d,&bi,0,(void**)&px,0,0));SetBkColor(d,0);}
  if(fs!=s){fs=s;HFONT nf=CreateFontW(-s,0,0,0,700,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Arial");SelectObject(d,nf);if(fo)DeleteObject(fo);fo=nf;}
  SetTextColor(d,RGB(col>>16&255,col>>8&255,col&255));
  SIZE z;GetTextExtentPoint32A(d,b,strlen(b),&z);L->tw=z.cx+8>TW?TW:z.cx+8;L->th=z.cy+2>TH?TH:z.cy+2;
  RECT r={0,0,TW,TH};ExtTextOutA(d,4,1,ETO_OPAQUE,&r,b,strlen(b),0);GdiFlush();
#else
  static u32 px[TW*TH];int gw=0,gh=0;u8*g=plat_text(b,"Arial",s,1,0,0,&gw,&gh);u32 cr=col>>16&255,cg=col>>8&255,cb=col&255;
  L->tw=gw+8>TW?TW:gw+8;L->th=gh+2>TH?TH:gh+2;for(int j=0;j<TH;j++)for(int i=0;i<TW;i++){u32 v=g&&i>=4&&i-4<gw&&j>=1&&j-1<gh?g[(j-1)*gw+i-4]:0;px[(TH-1-j)*TW+i]=0xff000000u|(v*cr/255)<<16|(v*cg/255)<<8|v*cb/255;}free(g);
#endif
#ifdef __EMSCRIPTEN__
#define LBL_FMT GL_RGBA   /* WebGL has no BGRA */
  for(int i=0;i<TW*TH;i++)px[i]=(px[i]&0xff00ff00u)|(px[i]>>16&255)|(px[i]&255)<<16;
#else
#define LBL_FMT 0x80E1/*BGRA*/
#endif
  int ot,oa;glGetIntegerv(GL_TEXTURE_BINDING_2D,&ot);glGetIntegerv(GL_UNPACK_ALIGNMENT,&oa);glPixelStorei(GL_UNPACK_ALIGNMENT,4);
  if(!L->tex){glGenTextures(1,&L->tex);glBindTexture(GL_TEXTURE_2D,L->tex);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,TW,TH,0,LBL_FMT,GL_UNSIGNED_BYTE,px);
   ((void(WINAPI*)(int,u32*))glf("glGenFramebuffers"))(1,&L->fb);bindfb(0x8CA8,L->fb);((void(WINAPI*)(u32,u32,u32,u32,int))glf("glFramebufferTexture2D"))(0x8CA8,0x8CE0,GL_TEXTURE_2D,L->tex,0);}
  else{glBindTexture(GL_TEXTURE_2D,L->tex);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,TW,TH,LBL_FMT,GL_UNSIGNED_BYTE,px);}
  glBindTexture(GL_TEXTURE_2D,ot);glPixelStorei(GL_UNPACK_ALIGNMENT,oa);}
 bindfb(0x8CA8,L->fb);blit(0,TH-L->th,L->tw,TH,x,top-L->th,x+L->tw,top,GL_COLOR_BUFFER_BIT,GL_NEAREST);return L->th;}
static int fps_draw(int x,int top,int h){static Lbl L;static double last;static int n,fps=-1;double t=now_s();n++;if(!last)last=t;
 if(t-last>=0.5){fps=(int)(n/(t-last)+0.5);last=t;n=0;}
 char b[32];if(fps<0)strcpy(b,"FPS");else snprintf(b,sizeof b,"%d FPS",fps);return lbl_draw(&L,b,0xffffff,x,top,h);}
/* click counter, in levels only: clicks in the last second / most in any second this attempt / all clicks this attempt; green while a click is held.
   A new attempt (PlayLayer::resetLevel: death, restart, practice respawn) or another level starts it again from 0. */
static double cps_t[1024];static int cps_total,cps_max;static u8 cps_key[256];static int cps_keys;static int cps_held(void);
static int cps_now(double t){int c=0;for(int i=1;i<=cps_total&&i<=1024;i++){if(t-cps_t[(cps_total-i)&1023]<1.0)c++;else break;}return c;}
static int level_in_front(void);static u32 child_of(u32 node,u32 vt);static u32 director(void);
static void cps_reset(void){cps_total=cps_max=0;}
static void cps_click(void){if(!level_in_front())return;double t=now_s();cps_t[cps_total&1023]=t;cps_total++;int c=cps_now(t);if(c>cps_max)cps_max=c;}
static void cps_key_down(int k){k&=255;if(cps_key[k]||!level_in_front())return;cps_key[k]=1;cps_keys++;cps_click();}
static void cps_key_up(int k){k&=255;if(!cps_key[k])return;cps_key[k]=0;cps_keys--;}
static void cps_keys_clear(void){memset(cps_key,0,sizeof cps_key);cps_keys=0;}
static int cps_draw(int x,int top,int h){static Lbl L;static u32 last_pl;u32 pl=child_of(M32(director()+0x70),G__ZTV9PlayLayer);if(pl!=last_pl){last_pl=pl;cps_reset();}if(!pl)return 0;char b[48];snprintf(b,sizeof b,"%d/%d/%d CPS",cps_now(now_s()),cps_max,cps_total);return lbl_draw(&L,b,cps_held()?0x00ff00:0xffffff,x,top,h);}
/* ---- F12: a picture of the game as it is in the window (counters included, black bars left out), saved as a PNG in the user's
   Pictures\AlterFive. Read before the frame is shown, then packed and written on a thread, so that the game does not stop for it. */
static int want_shot;static volatile LONG shots;char*zip(const void*in,u32 n,u32*size,int level,int wbits);FARPROC zf(const char*n);
typedef struct{u8*px;int w,h;FILE*f;char path[1400];}Shot;
static void mkdir8(const char*p){wchar_t b[1400];if(MultiByteToWideChar(CP_UTF8,0,p,-1,b,1400))CreateDirectoryW(b,0);}
static void be32(u8*p,u32 v){p[0]=v>>24;p[1]=v>>16;p[2]=v>>8;p[3]=v;}
static int chunk(FILE*f,const char*id,const void*d,u32 n){u8 h[8],e[4];be32(h,n);memcpy(h+4,id,4);u32(__cdecl*crc)(u32,const u8*,u32)=(void*)zf("crc32");
 u32 c=crc(0,h+4,4);if(n)c=crc(c,d,n);be32(e,c);return fwrite(h,1,8,f)==8&&fwrite(d,1,n,f)==n&&fwrite(e,1,4,f)==4;}
static DWORD WINAPI shot_thread(void*a){Shot*s=a;u32 l=s->w*3,n=0;int ok=0;u8*raw=malloc((l+1)*s->h),*q=raw;char*z=0;
 if(raw){for(int r=0;r<s->h;r++){const u8*p=s->px+(s->h-1-r)*l;*q++=r?2:0;for(u32 i=0;i<l;i++)*q++=r?p[i]-p[i+l]:p[i];}z=zip(raw,q-raw,&n,5,15);}   /* rows bottom up in p; each as the difference to the one above it */
 if(z){u8 h[13]={0};be32(h,s->w);be32(h+4,s->h);h[8]=8;h[9]=2;ok=fwrite("\x89PNG\r\n\x1a\n",1,8,s->f)==8&&chunk(s->f,"IHDR",h,13)&&chunk(s->f,"IDAT",z,n)&&chunk(s->f,"IEND","",0);}
 if(fclose(s->f))ok=0;if(!ok){wchar_t b[1400];if(MultiByteToWideChar(CP_UTF8,0,s->path,-1,b,1400))_wremove(b);}
 LOG("screenshot %dx%d %s: %s",s->w,s->h,ok?"saved":"could not be written",s->path);free(z);free(raw);free(s->px);free(s);__sync_sub_and_fetch(&shots,1);return 0;}
static void shot_take(int x,int y,int w,int h){if(w<16||h<16||shots>=4)return;Shot*s=calloc(1,sizeof*s);u8*px=malloc(w*h*3);char d[1100]="";if(!s||!px){free(s);free(px);return;}
#ifdef _WIN32
 wchar_t b[MAX_PATH];if(!SHGetFolderPathW(0,CSIDL_PROFILE,0,0,b)&&WideCharToMultiByte(CP_UTF8,0,b,-1,d,1000,0,0))strcat(d,"\\Pictures");else*d=0;
#else
 plat_pictures(d,1000);
#endif
 if(*d){mkdir8(d);strcat(d,SEP "AlterFive");mkdir8(d);SYSTEMTIME t;GetLocalTime(&t);
  for(int i=1;i<100;i++){char no[8]="";if(i>1)snprintf(no,sizeof no,"_%d",i);snprintf(s->path,sizeof s->path,"%s" SEP "AlterFive_%04d-%02d-%02d_%02d-%02d-%02d%s.png",d,t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond,no);
   FILE*o=u8open(s->path,"rb");if(o){fclose(o);continue;}s->f=u8open(s->path,"wb");break;}}
 if(!s->f){LOG("screenshot: no file could be made in %s",*d?d:"the Pictures folder");free(s);free(px);return;}
 int pa;glGetIntegerv(GL_PACK_ALIGNMENT,&pa);bindfb(0x8CA8,0);glPixelStorei(GL_PACK_ALIGNMENT,1);glReadPixels(x,y,w,h,GL_RGB,GL_UNSIGNED_BYTE,px);glPixelStorei(GL_PACK_ALIGNMENT,pa);
 s->px=px;s->w=w;s->h=h;__sync_add_and_fetch(&shots,1);HANDLE t=CreateThread(0,1<<20,shot_thread,s,0,0);
#ifdef _WIN32
 if(t)CloseHandle(t);
#endif
 if(!t)shot_thread(s);}
static char wshot[128];
static void present(void){int x,y,w,h;box(&x,&y,&w,&h);int sc=glIsEnabled(GL_SCISSOR_TEST);if(sc)glDisable(GL_SCISSOR_TEST);bindfb(0x8CA8,fbo);bindfb(0x8CA9,0);if(x||y){float c[4];glGetFloatv(GL_COLOR_CLEAR_VALUE,c);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);glClearColor(c[0],c[1],c[2],c[3]);}blit(0,0,W,H_,x,y,x+w,y+h,GL_COLOR_BUFFER_BIT,GL_LINEAR);{int top=y+h;if(show_fps)top-=fps_draw(x,top,h);if(show_cps)cps_draw(x,top,h);}if(want_shot){want_shot=0;shot_take(x,y,w,h);}if(wshot[0]){bindfb(0x8CA8,0);u8*b=malloc(cw*ch_*3);glPixelStorei(GL_PACK_ALIGNMENT,1);glReadPixels(0,0,cw,ch_,GL_RGB,GL_UNSIGNED_BYTE,b);FILE*o=fopen(wshot,"wb");if(o){fprintf(o,"P6\n%d %d\n255\n",cw,ch_);for(int r=ch_-1;r>=0;r--)fwrite(b+r*cw*3,3,cw,o);fclose(o);}free(b);wshot[0]=0;}SWAP();bindfb(0x8D40,fbo);if(sc)glEnable(GL_SCISSOR_TEST);}
/* ---- input */
static void touch(int t,int id,float x,float y){JArr ia={&id,1},xa={&x,1},ya={&y,1};u32 e=(u32)&env_;
 if(t==0)guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeTouchesBegin,5,e,1,id,f2u(x),f2u(y));else if(t==2)guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeTouchesEnd,5,e,1,id,f2u(x),f2u(y));
 else if(t==1)guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeTouchesMove,5,e,1,(u32)&ia,(u32)&xa,(u32)&ya);else guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeTouchesCancel,5,e,1,(u32)&ia,(u32)&xa,(u32)&ya);}
static int mdown,active=1;
static void mpos(LPARAM l,float*x,float*y){int a,b,w,h;box(&a,&b,&w,&h);if(!w||!h){*x=*y=0;return;}*x=(float)(GET_X_LPARAM(l)-a)*W/w;*y=(float)(GET_Y_LPARAM(l)-b)*H_/h;}
/* Jump keys are a tap. The level takes taps anywhere, so use the middle of the top edge, where no button is (the practice
   mode checkpoint buttons are at the bottom), and only while the level is in front, so that menus never get one. */
static int level_in_front(void){u32 sc=M32(guest(G__ZN7cocos2d10CCDirector14sharedDirectorEv,0)+0x70),ch=sc?guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,sc):0;
 if(!ch||!guest(G__ZN7cocos2d7CCArray5countEv,1,ch))return 0;u32 top=guest(G__ZN7cocos2d7CCArray10lastObjectEv,1,ch);return top&&M32(top)==G__ZTV9PlayLayer+8;}
static u32 child_of(u32 node,u32 vt);static u32 director(void);
/* Jump keys. Every key press is a click of its own, also while others are held: the old click ends and a new one starts at once.
   The click lasts until the last of the keys is let go. */
static u8 jheld[256];static int jcount;
static void jtouch(int down){touch(down?0:2,1,W*0.5f,H_*0.01f);static int t=-1;if(t<0)t=getenv("AF_SCRIPT")!=0;
 u32 pl=child_of(M32(director()+0x70),G__ZTV9PlayLayer);
 if(pl&&!down&&!mdown&&M8(M32(pl+0x250)+0x38e))guest(G__ZN12PlayerObject13releaseButtonE12PlayerButton,2,M32(pl+0x250),1);   /* a paused game does not see the key go up */
 if(t)LOG("click %s, %d held, player button %d",down?"start":"end",jcount,pl?M8(M32(pl+0x250)+0x38e):-1);}
static void jump_down(int k){k&=255;if(jheld[k]||!level_in_front())return;if(jcount)jtouch(0);jheld[k]=1;jcount++;jtouch(1);}
static void jump_up(int k){k&=255;if(!jheld[k])return;jheld[k]=0;if(!--jcount)jtouch(0);}
static void jump_clear(void){if(!jcount)return;memset(jheld,0,sizeof jheld);jcount=0;jtouch(0);}
static int cps_held(void){return mdown||jcount||cps_keys;}
/* v1.4 overwrote v1.3.1's grid drawing hook with other code but left the editor grid's vtable pointing at it (into the middle
   of a function, which crashes the editor): point it back at the game's own DrawGridLayer::draw */
static void fix_stale(void){u32 slot=G__ZTV13DrawGridLayer+0x114;
 if(M32(slot)==0x501ee2adu&&M8(0x501ee2adu)!=0xb5){M32(slot)=G__ZN13DrawGridLayer4drawEv;LOG("editor grid: using the game's own drawing");}}
/* Buttons of the port's own: a menu selector is a guest code address, so these addresses (never mapped) lead back here via call_ind */
#define CB_BASE 0x5E000000u
typedef struct Pt{u32 v[6];float x,y;}Pt;static Pt win_size(void);
static void(*cbs[64])(CPU*);static u32 ncb;
static u32 cb_addr(void(*f)(CPU*)){for(u32 i=0;i<ncb;i++)if(cbs[i]==f)return CB_BASE+4*i;if(ncb>=64)fatal("too many callbacks");cbs[ncb]=f;return CB_BASE+4*ncb++;}
int host_cb(CPU*c,u32 a){a&=~1u;if(a>=CB_BASE&&a<CB_BASE+4*ncb){cbs[(a-CB_BASE)/4](c);return 1;}return 0;}
/* v1.4 keeps its options as floats in CCUserDefault ("gdps_..."), reading them every frame and never saving them.
   Here they live in memory and in settings.ini [v1.4]; its Noclip, Confirm Exit and No Particles stay off (the port has its own). */
typedef struct{const char*k;float v;int set,ini,off;}V14;
static V14 v14[40]={{"gdps_hideAttempts",0,0,1},{"gdps_hidePractice",0,0,1},{"gdps_percentage",0,0,1},{"gdps_hitboxes",0,0,1},{"gdps_pmSync",0,0,1},
 {"gdps_noglow",0,0,1},{"gdps_nopulse",0,0,1},{"gdps_preview_mode",0,0,1},{"gdps_preview_ground",0,0,1},{"gdps_music_vol",0,0,1},{"gdps_sfx_vol",0,0,1},
 {"gdps_noclip",0,0,0,1},{"gdps_confirmExit",0,0,0,1},{"gdps_noparticles",0,0,0,1},{"gdps_noParticles",0,0,0,1}};
static void settings_path(wchar_t*w);
static V14*v14_find(const char*k){int i=0;for(;i<40&&v14[i].k;i++)if(!strcmp(v14[i].k,k))return &v14[i];if(i==40)return 0;v14[i].k=_strdup(k);return &v14[i];}
static void v14_load(void){wchar_t w[1200],n[64];settings_path(w);for(int i=0;i<40&&v14[i].k;i++)if(v14[i].ini){MultiByteToWideChar(CP_UTF8,0,v14[i].k+5,-1,n,64);
 int x=GetPrivateProfileIntW(L"v1.4",n,-1,w);if(x>=0){v14[i].v=x/1000.f;v14[i].set=1;}}}
static void v14_put(V14*e,float v){e->v=v;e->set=1;if(!e->ini)return;wchar_t w[1200],n[64],t[16];settings_path(w);MultiByteToWideChar(CP_UTF8,0,e->k+5,-1,n,64);
 _snwprintf(t,16,L"%d",(int)(v*1000+.5f));t[15]=0;WritePrivateProfileStringW(L"v1.4",n,t,w);}
static float v14_get(const char*k,float d){V14*e=v14_find(k);return !e?d:e->off?0:e->set?e->v:d;}
void f_501bf03c(CPU*);void f_501bf140(CPU*);void f_501befa8(CPU*);void f_501bf170(CPU*);
O(_ZN7cocos2d13CCUserDefault14getFloatForKeyEPKcf){if(!strncmp(S(1),"gdps_",5)){R(0)=f2u(v14_get(S(1),u2f(A(2))));return;}f_501bf03c(c);}
O(_ZN7cocos2d13CCUserDefault14setFloatForKeyEPKcf){if(!strncmp(S(1),"gdps_",5)){V14*e=v14_find(S(1));if(e)v14_put(e,u2f(A(2)));return;}f_501bf140(c);}
O(_ZN7cocos2d13CCUserDefault13getBoolForKeyEPKcb){if(!strncmp(S(1),"gdps_",5)){R(0)=v14_get(S(1),A(2)&255?1.f:0.f)!=0;return;}f_501befa8(c);}
O(_ZN7cocos2d13CCUserDefault13setBoolForKeyEPKcb){if(!strncmp(S(1),"gdps_",5)){V14*e=v14_find(S(1));if(e)v14_put(e,A(2)&255?1.f:0.f);return;}f_501bf170(c);}
static void v14_flip(const char*k){V14*e=v14_find(k);if(e){v14_put(e,v14_get(k,0)!=0?0.f:1.f);LOG("setting %s = %g",k,e->v);}}
#define V14CB(n,k) static void cb_##n(CPU*c){v14_flip(k);}
V14CB(hide_att,"gdps_hideAttempts")V14CB(hide_prac,"gdps_hidePractice")V14CB(percent,"gdps_percentage")V14CB(hitbox,"gdps_hitboxes")
V14CB(pmsync,"gdps_pmSync")V14CB(noglow,"gdps_noglow")V14CB(nopulse,"gdps_nopulse")
/* the port's own switches in the options menu, kept in <save dir>\settings.ini */
static int confirm_exit=1,noclip,no_particles;
static int noclip_try;   /* Safe Noclip was on at some point in this attempt: turning it off before the end must not let the attempt count */
#define NOCLIP_TRY (noclip||noclip_try)
static u32 frame_no;
static void settings_path(wchar_t*w){char p[1100];snprintf(p,sizeof p,"%s" SEP "settings.ini",save_dir);MultiByteToWideChar(CP_UTF8,0,p,-1,w,1200);}
static void settings_load(void){wchar_t w[1200];settings_path(w);v14_load();confirm_exit=GetPrivateProfileIntW(L"options",L"confirm_exit",1,w)!=0;noclip=GetPrivateProfileIntW(L"options",L"safe_noclip",0,w)!=0;no_particles=GetPrivateProfileIntW(L"options",L"no_particles",0,w)!=0;}
static void setting_flip(int*v,const wchar_t*key){wchar_t w[1200];settings_path(w);*v=!*v;WritePrivateProfileStringW(L"options",key,*v?L"1":L"0",w);LOG("setting %ls = %d",key,*v);}
/* leaving a level (pause menu exit button, or Esc there) asks first, using the game's own alert box */
void f_5014bf90(CPU*);                       /* the original PauseLayer::onQuit */
static u32 quit_delegate[1],quit_layer;static DWORD quit_time;
void o__ZN10PauseLayer6onQuitEv(CPU*c){
 if(quit_time&&GetTickCount()-quit_time<1500)return;   /* already leaving */
 if(!confirm_exit){quit_time=GetTickCount()|1;f_5014bf90(c);return;}
 quit_layer=R(0);quit_delegate[0]=G__ZTV20FLAlertLayerProtocol+8;
 u32 a=guest(G__ZN12FLAlertLayer6createEP20FLAlertLayerProtocolPKcS3_S3_S3_f,6,(u32)quit_delegate,(u32)"Exit Level",(u32)"Are you sure you want to <cr>leave</c> the level?",(u32)"NO",(u32)"YES",f2u(300.f));
 if(a)guest(M32(M32(a)+0x184),1,a);}          /* show() */
static u32 import_delegate[1];static int want_import;
void o__ZN20FLAlertLayerProtocol15FLAlert_ClickedEP12FLAlertLayerb(CPU*c){
 if(R(0)==(u32)import_delegate){quit=1;return;}        /* "Successfully imported": OK closes the game */
 if(R(0)!=(u32)quit_delegate||!(R(2)&255))return;
 quit_time=GetTickCount()|1;R(0)=quit_layer;f_5014bf90(c);}
/* settings: the Google+ sign-in button becomes "Import" */
void f_501658f4(CPU*);                       /* the original OptionsLayer::customSetup */
/* The checkboxes moved to a window of their own, opened by the button that used to say "Rate". The menu's setup still asks for
   them one by one: note the two columns and make none. The callbacks of the port's own two reuse methods whose buttons never
   appear here: Game Center and Google+ sign-out. */
void f_50165600(CPU*);void f_5010a974(CPU*);void f_50168100(CPU*);
static int in_setup,in_options;static float colx[2];
/* two pages of four rows; the window's Next arrow turns the page */
#define OPT_TOP 208.f
#define OPT_STEP 40.f
#define OPT_COL0 160.f
#define OPT_COL1 20.f
static u32 opt_nodes[2][24],opt_n[2],opt_page,opt_next,opt_fill;static u32 opt_btn[4];
O(_ZN12OptionsLayer18createToggleButtonESsMN7cocos2d8CCObjectEFvPS1_EbPNS0_6CCMenuENS0_7CCPointE){
 if(!in_setup){f_50165600(c);return;}
 if(in_setup<3)colx[in_setup-1]=u2f(M32(A(6)+0x18));in_setup++;}
O(_ZN12ButtonSprite6createEPKciifb){const char*t=S(0);int i=-1;
 if(in_setup){i=!strcmp(t,"Support")?0:!strcmp(t,"How to play")||!strcmp(t,"How to Play")?1:!strcmp(t,"Rate")?2:!strcmp(t,"Soundtracks")?3:-1;if(i==2)R(0)=(u32)"Options";}
 f_5010a974(c);if(i>=0&&!c->unw)opt_btn[i]=R(0);}
static void add_toggle(u32 self,u32 menu,const char*name,u32 fn,int on,float x,float y){
 static struct{u32 len,cap,ref;char s[32];}str;str.len=str.cap=strlen(name);str.ref=1;strcpy(str.s,name);u32 sp=(u32)str.s;u32 pt[8]={0};   /* a std::string is a pointer to its text */
 guest(G__ZN7cocos2d7CCPointC1Eff,3,pt,f2u(x),f2u(y));
 guest(G__ZN12OptionsLayer18createToggleButtonESsMN7cocos2d8CCObjectEFvPS1_EbPNS0_6CCMenuENS0_7CCPointE,7,self,&sp,fn,0,!on,menu,pt);   /* the game, too, passes "off" here */
 /* that placed the box as seen on the screen, but the menu is still sliding in: put it where the game's own boxes are, relative to the menu */
 u32 box=guest(G__ZN7cocos2d7CCArray10lastObjectEv,1,guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,menu));
 guest(G__ZN7cocos2d6CCNode11setPositionEff,3,box,f2u(x-u2f(guest(G__ZN7cocos2d6CCNode12getPositionXEv,1,menu))),f2u(y-u2f(guest(G__ZN7cocos2d6CCNode12getPositionYEv,1,menu))));
 if(in_options>1){u32 lab=guest(G__ZN7cocos2d7CCArray10lastObjectEv,1,guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,M32(self+0x1f8)));u32 pg=opt_fill,*n=&opt_n[pg];
  if(*n<23){opt_nodes[pg][(*n)++]=box;opt_nodes[pg][(*n)++]=lab;}if(pg){guest(G__ZN7cocos2d6CCNode10setVisibleEb,2,box,0);guest(G__ZN7cocos2d6CCNode10setVisibleEb,2,lab,0);}}}
/* Engine bug: a menu that closes while the mouse is held, after being dragged off a button, resets a button it no longer has */
void f_501a8828(CPU*);
O(_ZN7cocos2d6CCMenu6onExitEv){u32 m=A(0);if(M32(m+0x148)==1&&!M32(m+0x14c))M32(m+0x148)=0;f_501a8828(c);}
O(_ZN12OptionsLayer4onGCEv){setting_flip(&confirm_exit,L"confirm_exit");}
O(_ZN12OptionsLayer11onGPSignOutEv){setting_flip(&noclip,L"safe_noclip");if(noclip)noclip_try=1;}
O(_ZN12OptionsLayer15onRecordReplaysEv){setting_flip(&no_particles,L"no_particles");}
/* No Particles: effects drawn with square.png are still simulated, as the game waits for some of them to end, but not drawn */
void f_501b28cc(CPU*);
O(_ZN7cocos2d20CCParticleSystemQuad4drawEv){
 if(no_particles){static u32 at=~0u,square;u32 self=A(0);
  if(at!=frame_no){at=frame_no;square=guest(G__ZN7cocos2d14CCTextureCache13textureForKeyEPKc,2,guest(G__ZN7cocos2d14CCTextureCache18sharedTextureCacheEv,0),(u32)"square.png");}
  if(square&&guest(G__ZN7cocos2d16CCParticleSystem10getTextureEv,1,self)==square)return;R(0)=self;}
 f_501b28cc(c);}
/* A player's game (v1.5.3 or later) crashed here after moving volume sliders and pressing Esc: the value of a slider that no longer
   existed was asked for. Not reproduced. Such a slider is left alone now, and who asked goes into the log, once */
void f_501258b0(CPU*);void f_50125be0(CPU*);   /* the original SliderThumb::getValue and Slider::updateBar */
static int slider_gone(u32 o,u32 vt){if(o&&M32(o)==vt+8)return 0;static int told;if(!told){told=1;LOG("slider %08x is gone (%08x)",o,o?M32(o):0);log_calls();}return 1;}
O(_ZN11SliderThumb8getValueEv){if(slider_gone(R(0),G__ZTV11SliderThumb))R(0)=0;else f_501258b0(c);}
O(_ZN6Slider9updateBarEv){if(!slider_gone(R(0),G__ZTV6Slider))f_50125be0(c);}
/* Music and SFX volume under their checkboxes, as in the pause menu: the same kept values (gdps_music_vol, gdps_sfx_vol). While the
   checkbox is off a slider only keeps the value: the sound stays off. SELF is the percentage's label, SENDER the slider's thumb */
void plus_kept_volume(u32 gm,u32 on);
static void vol_text(u32 lab,float v){static char t[8];snprintf(t,sizeof t,"%d%%",(int)(v*100+.5f));guest(G__ZN7cocos2d13CCLabelBMFont9setStringEPKc,2,lab,(u32)t);}
static void vol_moved(CPU*c,const char*k,u32 on){u32 lab=R(0);if(slider_gone(R(1),G__ZTV11SliderThumb))return;float v=u2f(guest(G__ZN11SliderThumb8getValueEv,1,R(1)));v=v>0?v<1?v:1:0;V14*e=v14_find(k);if(e)v14_put(e,v);
 vol_text(lab,v);plus_kept_volume(guest(G__ZN11GameManager11sharedStateEv,0),on);}
static void cb_music_vol(CPU*c){vol_moved(c,"gdps_music_vol",0x171);}static void cb_sfx_vol(CPU*c){vol_moved(c,"gdps_sfx_vol",0x172);}
static void add_volume(u32 box,int i,float x,float y){float v=v14_get(i?"gdps_sfx_vol":"gdps_music_vol",1);v=v>0?v<1?v:1:0;
 Pt o={{0}};u32 lab=guest(G__ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,5,(u32)"0%",(u32)"bigFont.fnt",0,0,(u32)&o),sl=lab?guest(G__ZN6Slider6createEPN7cocos2d6CCNodeEMNS0_8CCObjectEFvPS3_E,3,lab,cb_addr(i?cb_sfx_vol:cb_music_vol),0):0;if(!sl)return;
 vol_text(lab,v);guest(G__ZN7cocos2d6CCNode8setScaleEf,2,lab,f2u(.4f));guest(G__ZN7cocos2d6CCNode11setPositionEff,3,lab,f2u(x+138),f2u(y));guest(G__ZN7cocos2d6CCNode8addChildEPS0_i,3,box,lab,3);
 guest(G__ZN6Slider15setLiveDraggingEb,2,sl,1);guest(G__ZN6Slider8setValueEf,2,sl,f2u(v));guest(G__ZN7cocos2d6CCNode8setScaleEf,2,sl,f2u(.6f));
 Pt ws=win_size();   /* a slider is a layer as large as the screen, scaled around its middle */
 guest(G__ZN7cocos2d6CCNode11setPositionEff,3,sl,f2u(x+50-ws.x*.2f),f2u(y-ws.y*.2f));guest(G__ZN7cocos2d6CCNode8addChildEPS0_i,3,box,sl,3);
 guest(G__ZN7cocos2d6CCMenu18setCustomTouchPrioEi,2,M32(sl+0x13c),0x80000000u);   /* +0x13c: what takes its clicks; before the window, which keeps every click it gets */
 opt_nodes[0][opt_n[0]++]=lab;opt_nodes[0][opt_n[0]++]=sl;}
static int want_export;static void cb_export(CPU*c){want_export=1;}
static void cb_page(CPU*c){opt_page^=1;for(int p=0;p<2;p++)for(u32 i=0;i<opt_n[p];i++)guest(G__ZN7cocos2d6CCNode10setVisibleEb,2,opt_nodes[p][i],p==opt_page);
 if(opt_next){u32 b=guest(G__ZN7cocos2d16CCMenuItemSprite14getNormalImageEv,1,opt_next);if(b&&M32(b)==G__ZTV12ButtonSprite+8)guest(G__ZN12ButtonSprite9setStringEPKc,2,b,(u32)(opt_page?"Back":"Next"));}}
/* settings page: v1.4's grid of four buttons stays; its "Export data" button exports a save package, and "Import" goes beside it */
void o__ZN12OptionsLayer11customSetupEv(CPU*c){u32 self=R(0);in_setup=1;memset(opt_btn,0,sizeof opt_btn);f_501658f4(c);in_setup=0;if(c->unw)return;u32 r0=R(0);
 u32 ex=M32(self+0x20c);if(ex){guest(G__ZN7cocos2d10CCMenuItem9setTargetEPNS_8CCObjectEMS1_FvS2_E,4,ex,self,cb_addr(cb_export),0);
  u32 sp=guest(G__ZN12ButtonSprite6createEPKciifb,5,(u32)"Import",80,0,f2u(.8f),1);
  u32 it=guest(G__ZN21CCMenuItemSpriteExtra6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,5,sp,0,self,G__ZN12OptionsLayer10onGPSignInEv,0);
  u32 par=guest(G__ZN7cocos2d6CCNode9getParentEv,1,ex);guest(M32(M32(par)+0xec),2,par,it);
  float x=u2f(guest(G__ZN7cocos2d6CCNode12getPositionXEv,1,ex)),y=u2f(guest(G__ZN7cocos2d6CCNode12getPositionYEv,1,ex));

  guest(G__ZN7cocos2d6CCNode11setPositionEff,3,ex,f2u(x+55),f2u(y));guest(G__ZN7cocos2d6CCNode11setPositionEff,3,it,f2u(x-75),f2u(y));}
 R(0)=r0;}
static u32 child_of(u32 node,u32 vt);
/* the Options button: what "Rate" did for the Supporter achievement, then the "How to play" window with the checkboxes in it.
   TutorialLayer: +0x1c8 contents, +0x1b0 its button menu, +0x1d4 the Next button. OptionsLayer +0x1f8: where checkbox labels go */
void plus_version_page(u32 self,u32 pg);
O(_ZN13TutorialLayer8loadPageEi){if(!in_options){u32 s=A(0),p=A(1);f_50168100(c);plus_version_page(s,p);}}   /* How to Play's first page: the build's version */
static u32 opt_win;   /* the last Options window opened, for Tab to close it again */
static void options_window(u32 self){u32 gm=guest(G__ZN11GameManager11sharedStateEv,0);
 in_options=1;u32 w=guest(G__ZN13TutorialLayer6createEv,0);in_options=0;if(!w)return;opt_win=w;
 u32 box=M32(w+0x1c8),menu=M32(w+0x1b0),ch=guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,box);
 for(u32 i=guest(G__ZN7cocos2d7CCArray5countEv,1,ch);i-->0;){u32 o=guest(G__ZN7cocos2d7CCArray13objectAtIndexEj,2,ch,i);if(M32(o)==G__ZTVN7cocos2d13CCLabelBMFontE+8)guest(G__ZN7cocos2d13CCLabelBMFont9setStringEPKc,2,o,(u32)"Options");}
 opt_next=M32(w+0x1d4);opt_page=0;opt_n[0]=opt_n[1]=0;opt_fill=0;in_options=2;
 if(opt_next){guest(G__ZN7cocos2d10CCMenuItem9setTargetEPNS_8CCObjectEMS1_FvS2_E,4,opt_next,self,cb_addr(cb_page),0);   /* below the last row */
  guest(G__ZN7cocos2d6CCNode11setPositionEff,3,opt_next,guest(G__ZN7cocos2d6CCNode12getPositionXEv,1,opt_next),f2u(u2f(guest(G__ZN7cocos2d6CCNode12getPositionYEv,1,opt_next))-22.f));guest(G__ZN7cocos2d6CCNode8setScaleEf,2,guest(G__ZN7cocos2d16CCMenuItemSprite14getNormalImageEv,1,opt_next),f2u(.8f));}
 u32 labels=M32(self+0x1f8);M32(self+0x1f8)=box;
#define ROW(i) (OPT_TOP-OPT_STEP*(i))
 Pt ws=win_size();colx[0]=ws.x/2-OPT_COL0;colx[1]=ws.x/2+OPT_COL1;
#define V(k) (v14_get(k,0)!=0)
 /* volume sliders on the first page, its rows closer together to make room; not over the pause menu, which has them itself */
 int vols=!child_of(M32(director()+0x70),G__ZTV9PlayLayer);
#define ROW1(i) (!vols?ROW(i):(i)?192.f-34.f*(i):214.f)
 if(vols){add_volume(box,0,colx[0],188.f);add_volume(box,1,colx[1],188.f);}
 add_toggle(self,menu,"Music",G__ZN12OptionsLayer7onMusicEv,M8(gm+0x171),colx[0],ROW1(0));
 add_toggle(self,menu,"SFX",G__ZN12OptionsLayer4onFXEv,M8(gm+0x172),colx[1],ROW1(0));
 add_toggle(self,menu,"Auto-Checkpoints",G__ZN12OptionsLayer17onAutoCheckpointsEv,guest(G__ZNK11GameManager18getAutoCheckpointsEv,1,gm)&255,colx[0],ROW1(1));
 add_toggle(self,menu,"Auto-Retry",G__ZN12OptionsLayer11onAutoRetryEv,guest(G__ZNK11GameManager17getAutoRetryLevelEv,1,gm)&255,colx[1],ROW1(1));
 add_toggle(self,menu,"Progress Bar",G__ZN12OptionsLayer13onProgressBarEv,guest(G__ZNK11GameManager18getShowProgressBarEv,1,gm)&255,colx[0],ROW1(2));
 add_toggle(self,menu,"Percentage",cb_addr(cb_percent),V("gdps_percentage"),colx[1],ROW1(2));
 add_toggle(self,menu,"Confirm Exit",G__ZN12OptionsLayer4onGCEv,confirm_exit,colx[0],ROW1(3));
 add_toggle(self,menu,"Safe Noclip",G__ZN12OptionsLayer11onGPSignOutEv,noclip,colx[1],ROW1(3));
 opt_fill=1;
 add_toggle(self,menu,"Hide Attempts",cb_addr(cb_hide_att),V("gdps_hideAttempts"),colx[0],ROW(0));
 add_toggle(self,menu,"Hide Practice Buttons",cb_addr(cb_hide_prac),V("gdps_hidePractice"),colx[1],ROW(0));
 add_toggle(self,menu,"Show Hitboxes",cb_addr(cb_hitbox),V("gdps_hitboxes"),colx[0],ROW(1));
 add_toggle(self,menu,"Practice Music Sync",cb_addr(cb_pmsync),V("gdps_pmSync"),colx[1],ROW(1));
 add_toggle(self,menu,"No Particles",G__ZN12OptionsLayer15onRecordReplaysEv,no_particles,colx[0],ROW(2));
 add_toggle(self,menu,"No Glow",cb_addr(cb_noglow),V("gdps_noglow"),colx[1],ROW(2));
 add_toggle(self,menu,"No Audio Scale",cb_addr(cb_nopulse),V("gdps_nopulse"),colx[0],ROW(3));
 in_options=0;
 M32(self+0x1f8)=labels;guest(M32(M32(w)+0x184),1,w);
 /* the achievement banner slides in on the same layer: keep it in front of the window */
 u32 par=guest(G__ZN7cocos2d6CCNode9getParentEv,1,w),bar=par?child_of(par,G__ZTV14AchievementBar):0;
 if(bar)guest(G__ZN7cocos2d6CCNode12reorderChildEPS0_i,3,par,bar,guest(G__ZN7cocos2d6CCNode9getZOrderEv,1,w)+1);}
O(_ZN12OptionsLayer6onRateEv){u32 self=A(0),gm=guest(G__ZN11GameManager11sharedStateEv,0);
 guest(G__ZN11GameManager14setDidRateGameEb,2,gm,1);guest(G__ZN11GameManager23reportAchievementWithIDEPKcib,4,gm,(u32)"geometry.ach.rate",100,0);options_window(self);}
/* v1.4's own options window, which the pause menu's gear opens: the port's window instead. Its checkboxes belong to an
   OptionsLayer, so one is made (never shown) and kept. */
static void v14_options(void){static u32 ol;if(!ol){ol=guest(G__ZN12OptionsLayer6createEv,0);if(!ol)return;guest(G__ZN7cocos2d8CCObject6retainEv,1,ol);}options_window(ol);}
void o_v14_options(CPU*c){v14_options();}
static void key(int k);
/* Tab: the same Options window, from anywhere. A level that is being played is paused first (as Esc does); Tab again closes the window. */
static void tab_options(void){u32 sc=M32(director()+0x70),ch=sc?guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,sc):0;
 u32 top=ch&&guest(G__ZN7cocos2d7CCArray5countEv,1,ch)?guest(G__ZN7cocos2d7CCArray10lastObjectEv,1,ch):0;if(!top)return;
 if(top==opt_win){key(4);return;}
 if(M32(top)==G__ZTV9PlayLayer+8){if(M8(top+0x2bd)||M8(top+0x2bc))return;key(4);}   /* finished levels show their end screen: leave it */
 v14_options();}
void o__ZN12OptionsLayer10onGPSignInEv(CPU*c){want_import=1;}   /* handled between frames: the file dialog runs its own message loop */
int import_pick(HWND,wchar_t*,int);const char*import_package(const wchar_t*);void import_apply(void);
int export_pick(HWND,wchar_t*,int);const char*export_package(const wchar_t*);
static void do_export(void){wchar_t f[2048];guest(G__ZN11AppDelegate11trySaveGameEv,1,guest(G__ZN11AppDelegate3getEv,0));if(!export_pick(win,f,2048))return;const char*e=export_package(f);
 u32 a=guest(G__ZN12FLAlertLayer6createEP20FLAlertLayerProtocolPKcS3_S3_S3_f,6,0,(u32)(e?"Export Failed":"Export"),(u32)(e?e:"<cg>Save exported!</c> Use Import on another computer to load it."),(u32)"OK",0,f2u(320.f));
 if(a)guest(M32(M32(a)+0x184),1,a);}
static void do_import(void){wchar_t f[2048];if(!import_pick(win,f,2048))return;const char*e=import_package(f);import_delegate[0]=G__ZTV20FLAlertLayerProtocol+8;
 u32 a=guest(G__ZN12FLAlertLayer6createEP20FLAlertLayerProtocolPKcS3_S3_S3_f,6,e?0:(u32)import_delegate,(u32)(e?"Import Failed":"Import"),(u32)(e?e:"<cg>Successfully imported!</c> Please restart the game."),(u32)"OK",0,f2u(320.f));
 if(a)guest(M32(M32(a)+0x184),1,a);}
/* if the in-level pause menu is the topmost layer of the running scene, do what its Resume button does */
static int unpause(void){u32 sc=M32(guest(G__ZN7cocos2d10CCDirector14sharedDirectorEv,0)+0x70);if(!sc)return 0;
 u32 ch=guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,sc);if(!ch||!guest(G__ZN7cocos2d7CCArray5countEv,1,ch))return 0;
 u32 top=guest(G__ZN7cocos2d7CCArray10lastObjectEv,1,ch);if(!top||M32(top)!=G__ZTV10PauseLayer+8)return 0;
 guest(G__ZN10PauseLayer8onResumeEv,2,top,0);return 1;}
/* ---- R: restart the level, using whichever restart the current screen offers */
static u32 child_of(u32 node,u32 vt);
static void restart_level(void){static DWORD last;u32 sc=M32(guest(G__ZN7cocos2d10CCDirector14sharedDirectorEv,0)+0x70),ch=sc?guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,sc):0;
 if(!ch||!guest(G__ZN7cocos2d7CCArray5countEv,1,ch))return;
 u32 top=guest(G__ZN7cocos2d7CCArray10lastObjectEv,1,ch),o;if(!top)return;
 if(M32(top)==G__ZTV10PauseLayer+8){guest(G__ZN10PauseLayer9onRestartEv,2,top,0);return;}
 if(M32(top)!=G__ZTV9PlayLayer+8||GetTickCount()-last<1000&&last)return;      /* a popup is in front, or an end screen is still closing */
 if((o=child_of(top,G__ZTV13EndLevelLayer))){last=GetTickCount()|1;guest(G__ZN13EndLevelLayer8onReplayEv,2,o,0);return;}
 if((o=child_of(top,G__ZTV15RetryLevelLayer))){last=GetTickCount()|1;guest(G__ZN15RetryLevelLayer8onReplayEv,2,o,0);return;}
 if(!M8(top+0x2bd)&&!M8(top+0x2bc))guest(G__ZN9PlayLayer10resetLevelEv,1,top);}   /* not finished, no end screen */
/* ---- Z / X: the practice mode checkpoint buttons */
static int checkpoint_key(WPARAM w){if(w!='Z'&&w!='X')return 0;u32 sc=M32(guest(G__ZN7cocos2d10CCDirector14sharedDirectorEv,0)+0x70),ch=sc?guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,sc):0;
 if(!ch||!guest(G__ZN7cocos2d7CCArray5countEv,1,ch))return 1;
 u32 top=guest(G__ZN7cocos2d7CCArray10lastObjectEv,1,ch);
 if(!top||M32(top)!=G__ZTV9PlayLayer+8||!M8(top+0x279)||M8(top+0x2bd)||M8(top+0x2bc))return 1;   /* in front, practice mode, not finished */
 u32 ui=M32(top+0x24c);if(ui)guest(w=='Z'?G__ZN7UILayer7onCheckEv:G__ZN7UILayer13onDeleteCheckEv,2,ui,0);return 1;}
/* The ship only tilts if it moved 1.1 units since the last step, which is never true at high frame rates. Stretch the
   distance from the last position (+0x43c) to what a 60 fps frame would have covered; direction and tilt speed are unchanged. */
void f_5013f1d4(CPU*);
void o__ZN12PlayerObject18updateShipRotationEf(CPU*c){u32 p=R(0),dt=R(1);float d=u2f(dt);if(!(d>0))return;if(d>=0.999f){f_5013f1d4(c);return;}
 float x=u2f(guest(G__ZN7cocos2d6CCNode12getPositionXEv,1,p)),y=u2f(guest(G__ZN7cocos2d6CCNode12getPositionYEv,1,p));u32 lx=M32(p+0x43c),ly=M32(p+0x440);
 M32(p+0x43c)=f2u(x-(x-u2f(lx))/d);M32(p+0x440)=f2u(y-(y-u2f(ly))/d);R(0)=p;R(1)=dt;f_5013f1d4(c);M32(p+0x43c)=lx;M32(p+0x440)=ly;}
/* Practice mode in your own (editor) levels keeps the level's music, in step with the player, instead of the practice song.
   Same rule as normal mode: position = player x / 311.58, stopped on death, picked up again on respawn. */
void f_50136558(CPU*);void f_50135d74(CPU*);void f_501361b4(CPU*);void f_50133c2c(CPU*);extern int keep_music;
static int editor_level(u32 pl){u32 l=M32(pl+0x254);return l&&guest(G__ZNK11GJGameLevel12getLevelTypeEv,1,l)==2;}
static void sync_music(u32 pl){if(!M8(pl+0x279)||!editor_level(pl))return;
 u32 au=guest(G__ZN13CocosDenshion17SimpleAudioEngine12sharedEngineEv,0);float x=u2f(guest(G__ZN7cocos2d6CCNode12getPositionXEv,1,M32(pl+0x250)));
 if(!(guest(G__ZN13CocosDenshion17SimpleAudioEngine24isBackgroundMusicPlayingEv,1,au)&255))
  guest(G__ZN13CocosDenshion17SimpleAudioEngine19playBackgroundMusicEPKcb,3,au,guest(G__ZN10LevelTools16getAudioFileNameEi,1,guest(G__ZNK11GJGameLevel13getAudioTrackEv,1,M32(pl+0x254))),0);
 guest(G__ZN13CocosDenshion17SimpleAudioEngine22setBackgroundMusicTimeEf,2,au,f2u(x>0?x/311.58f:0));}
O(_ZN9PlayLayer18togglePracticeModeEb){u32 pl=A(0),on=A(1)&255;keep_music=on&&editor_level(pl);R(0)=pl;R(1)=on;f_50136558(c);keep_music=0;}   /* the pause menu resumes the level right after */
/* ---- Safe Noclip: nothing kills the player, and nothing is recorded: no percentages, stars, achievements, verified mark,
   attempts or jumps. It can only be switched in the main menu, so it never changes during a level. */
void f_50130b38(CPU*);void f_50141040(CPU*);void f_50164660(CPU*);void f_50156eda(CPU*);
static int no_record;       /* inside code that counts attempts or jumps */
O(_ZN9PlayLayer13levelCompleteEv){u32 pl=A(0),t=M8(pl+0x278);if(NOCLIP_TRY)M8(pl+0x278)=1;f_50130b38(c);M8(pl+0x278)=t;}   /* +0x278: the game's own test mode */
void f_50166324(CPU*);void f_501662e4(CPU*);    /* the end screen says so */
void f_50124884(CPU*);static int end_text;
O(_ZN8TextArea9setStringEPKc){if(end_text&&!strncmp(S(1),"You cannot verify",17))R(1)=(u32)"Noclip, not verified!";f_50124884(c);}   /* test mode text for own levels */
static DWORD end_shown;   /* when the complete screen appeared */
O(_ZN13EndLevelLayer11customSetupEv){end_shown=GetTickCount();u32 self=R(0),gm=guest(G__ZN11GameManager11sharedStateEv,0),pl=guest(G__ZNK11GameManager12getPlayLayerEv,1,gm),t=pl?M8(pl+0x278):0;
 if(NOCLIP_TRY&&pl)M8(pl+0x278)=1;R(0)=self;end_text=NOCLIP_TRY;f_50166324(c);end_text=0;if(pl)M8(pl+0x278)=t;}
O(_ZN13EndLevelLayer10getEndTextEv){if(NOCLIP_TRY)R(0)=(u32)"Noclip, not saved!";else f_501662e4(c);}
O(_ZN12PlayerObject10updateJumpEf){no_record+=noclip;f_50141040(c);no_record-=noclip;}
O(_ZN16GameStatsManager13incrementStatEPKc){if(!no_record)f_50164660(c);}
O(_ZN11GJGameLevel11setAttemptsEi){if(!no_record)f_50156eda(c);}
O(_ZN9PlayLayer10resetLevelEv){u32 pl=A(0);cps_reset();noclip_try=noclip;no_record+=noclip;f_50135d74(c);no_record-=noclip;if(!c->unw)sync_music(pl);}
O(_ZN9PlayLayer6resumeEv){u32 pl=A(0);f_501361b4(c);if(!c->unw)sync_music(pl);}
#ifdef AF_OWNER
static u32 owner_won;   /* the PlayLayer finished with F6: nothing kills its player any more */
#endif
O(_ZN9PlayLayer13destroyPlayerEv){if(noclip)return;
#ifdef AF_OWNER
 if(A(0)==owner_won)return;
#endif
 u32 pl=A(0),p=M32(pl+0x250);int dies=!guest(M32(M32(p)+0x320),1,p)&&!M8(pl+0x1c0);R(0)=pl;f_50133c2c(c);
 if(!c->unw&&dies&&M8(pl+0x279)&&editor_level(pl))guest(G__ZN13CocosDenshion17SimpleAudioEngine19stopBackgroundMusicEb,2,guest(G__ZN13CocosDenshion17SimpleAudioEngine12sharedEngineEv,0),0);}
/* ---- level editor shortcuts */
static u32 child_of(u32 node,u32 vt){u32 ch=node?guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,node):0;if(!ch)return 0;
 u32 n=guest(G__ZN7cocos2d7CCArray5countEv,1,ch);for(u32 i=0;i<n;i++){u32 o=guest(G__ZN7cocos2d7CCArray13objectAtIndexEj,2,ch,i);if(M32(o)==vt+8)return o;}return 0;}
static u32 editor_ui(void){return child_of(child_of(M32(guest(G__ZN7cocos2d10CCDirector14sharedDirectorEv,0)+0x70),G__ZTV16LevelEditorLayer),G__ZTV8EditorUI);}
/* popups and the pause menu register for the back key, the editor itself does not: no registrations = nothing is in front of it */
static int editor_front(void){u32 k=guest(G__ZN7cocos2d10CCDirector19getKeypadDispatcherEv,1,guest(G__ZN7cocos2d10CCDirector14sharedDirectorEv,0));
 return k&&!guest(G__ZN7cocos2d7CCArray5countEv,1,M32(k+0x18));}
/* the edit functions read their command from the tag of the button that was pressed */
static void ed_cmd(u32 ui,u32 fn,int tag){u32 n=guest(G__ZN7cocos2d6CCNode6createEv,0);guest(G__ZN7cocos2d6CCNode6setTagEi,2,n,tag);guest(fn,2,ui,n);}
static void ed_song(u32 ui){u32 ch=guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,ui);u32 n=ch?guest(G__ZN7cocos2d7CCArray5countEv,1,ch):0;
 for(u32 i=0;i<n;i++){u32 m=guest(G__ZN7cocos2d7CCArray13objectAtIndexEj,2,ch,i),play=guest(G__ZN7cocos2d6CCNode13getChildByTagEi,2,m,0x7a01),stop=guest(G__ZN7cocos2d6CCNode13getChildByTagEi,2,m,0x7a02);
  if(!play||!stop)continue;
  /* press whichever is showing: its own callback, wherever the version keeps it */
  guest(G__ZN7cocos2d10CCMenuItem8activateEv,1,guest(G__ZN7cocos2d6CCNode9isVisibleEv,1,play)&255?play:stop);return;}}
#define HELD(k) (GetKeyState(k)<0)
void plus_editor_switch(int hit);
/* returns 1 when the editor is open, so the key never becomes a jump tap on its toolbar */
static int editor_key(WPARAM w,int rep){u32 ui=editor_ui();if(!ui)return 0;if(!editor_front())return 1;
 int sh=HELD(VK_SHIFT),ct=HELD(VK_CONTROL),al=HELD(VK_MENU);if(ct&&al)return 1;
 const u32 mv=G__ZN8EditorUI14moveObjectCallEPN7cocos2d6CCNodeE,tr=G__ZN8EditorUI19transformObjectCallEPN7cocos2d6CCNodeE,md=G__ZN8EditorUI10toggleModeEPN7cocos2d6CCNodeE;
 if(ct){if(w=='Z')guest(sh?G__ZN8EditorUI14redoLastActionEv:G__ZN8EditorUI14undoLastActionEv,1,ui);else if(w=='D'&&!rep)guest(G__ZN8EditorUI11onDuplicateEv,1,ui);return 1;}
 if(al){if(!rep){if(w=='Q')ed_cmd(ui,tr,13);else if(w=='E')ed_cmd(ui,tr,14);else if(w=='D')guest(G__ZN8EditorUI11deselectAllEv,1,ui);}return 1;}
 int g=sh?0:4;   /* button tags: 1-4 = small arrows (2 units), 5-8 = one grid space (30 units) */
 switch(w){case 'A':ed_cmd(ui,mv,g+1);return 1;case 'D':ed_cmd(ui,mv,g+2);return 1;case 'W':ed_cmd(ui,mv,g+3);return 1;case 'S':ed_cmd(ui,mv,g+4);return 1;}
 if(!rep)switch(w){case 'Q':ed_cmd(ui,tr,16);break;case 'E':ed_cmd(ui,tr,15);break;case '1':ed_cmd(ui,md,2);break;case '2':ed_cmd(ui,md,3);break;case '3':ed_cmd(ui,md,1);break;case 'T':guest(G__ZN8EditorUI11toggleSwipeEv,1,ui);break;
  case VK_BACK:case VK_DELETE:guest(G__ZN8EditorUI16onDeleteSelectedEv,1,ui);break;case VK_SPACE:ed_song(ui);break;case VK_F3:plus_editor_switch(0);break;case VK_F5:plus_editor_switch(1);break;}
 return 1;}
static void key(int k);
/* Esc and Tab close windows: a slider or button the mouse still holds in one is let go of first, without clicking it */
static void mouse_let_go(void){if(!mdown||level_in_front()||(editor_ui()&&editor_front()))return;mdown=0;ReleaseCapture();touch(3,0,0,0);}
static void escape(void){mouse_let_go();u32 ui=kbd?0:editor_ui();if(ui&&editor_front())guest(G__ZN8EditorUI7onPauseEv,1,ui);else key(4);}
/* ---- mouse wheel: scrolls the list under the cursor, Ctrl+wheel zooms the editor. Points are 0x20 byte objects with x at +0x18 */
static u32 director(void){return guest(G__ZN7cocos2d10CCDirector14sharedDirectorEv,0);}
static Pt to_node(u32 n,float x,float y){Pt p={{0},x,y},r={{0}};guest(G__ZN7cocos2d6CCNode18convertToNodeSpaceERKNS_7CCPointE,3,(u32)&r,n,(u32)&p);return r;}
static Pt to_world(u32 n,float x,float y){Pt p={{0},x,y},r={{0}};guest(G__ZN7cocos2d6CCNode19convertToWorldSpaceERKNS_7CCPointE,3,(u32)&r,n,(u32)&p);return r;}
static Pt size_of(u32 n){Pt r={{0}};guest(M32(M32(n)+0x84),2,(u32)&r,n);return r;}
static Pt win_size(void){Pt r={{0}};guest(G__ZN7cocos2d10CCDirector10getWinSizeEv,2,(u32)&r,director());return r;}
static void node_pos(u32 n,float*x,float*y){*x=u2f(guest(G__ZN7cocos2d6CCNode12getPositionXEv,1,n));*y=u2f(guest(G__ZN7cocos2d6CCNode12getPositionYEv,1,n));}
static void set_pos(u32 n,float x,float y){Pt p={{0},x,y};guest(M32(M32(n)+0x4c),2,n,(u32)&p);}
static float node_scale(u32 n){return u2f(guest(G__ZN7cocos2d6CCNode9getScaleXEv,1,n));}
#define GAME_LAYER(ui) guest(G__ZNK16LevelEditorLayer12getGameLayerEv,1,M32((ui)+0x1cc))
/* No zoom limits. Each step is a percentage, so zooming out never reaches zero; 0.001x-1000x only keeps the maths finite
   (the whole 30000 unit grid already fits on screen at 0.02x). The point (x,y) on screen stays where it is. */
static void ed_zoom(u32 ui,float f,float x,float y){u32 g=GAME_LAYER(ui);float s=node_scale(g)*f,a,b;if(!(s>=0.001f))s=0.001f;if(s>1000)s=1000;if(s>0.985f&&s<1.015f)s=1;
 Pt n=to_node(g,x,y);guest(G__ZN7cocos2d6CCNode8setScaleEf,2,g,f2u(s));Pt w=to_world(g,n.x,n.y);node_pos(g,&a,&b);set_pos(g,a+x-w.x,b+y-w.y);
 guest(G__ZN8EditorUI26constrainGameLayerPositionEv,1,ui);guest(G__ZN8EditorUI12updateSliderEv,1,ui);}
O(_ZN8EditorUI13zoomGameLayerEb){u32 ui=A(0),in=A(1)&255;Pt z=win_size();ed_zoom(ui,in?1.15f:1/1.15f,z.x/2,z.y/2);}
/* The camera limits assume the level is larger than the screen. Once it is smaller the two limits cross over; swap them then, so the
   level can be anywhere on screen instead of being stuck to an edge. */
void f_50149190(CPU*);
O(_ZN8EditorUI26constrainGameLayerPositionEv){u32 ui=A(0),g=GAME_LAYER(ui);float s=node_scale(g);if(s>=0.499f&&s<=1.001f){R(0)=ui;f_50149190(c);return;}
 float x,y;node_pos(g,&x,&y);u32 v=M32(director()+0x30);float l=u2f(guest(M32(M32(v)+0x48),1,v)),r=u2f(guest(M32(M32(v)+0x4c),1,v)),t=u2f(guest(M32(M32(v)+0x40),1,v)),b=u2f(M32(ui+0x154));
 set_pos(g,0,0);Pt p=to_world(g,60,-1140),q=to_world(g,30030,1320);float x1=l-p.x,x0=r-q.x,y1=b-p.y,y0=t-q.y,k;if(x0>x1)k=x0,x0=x1,x1=k;if(y0>y1)k=y0,y0=y1,y1=k;
 if(x>x1)x=x1;if(x<x0)x=x0;if(y>y1)y=y1;if(y<y0)y=y0;set_pos(g,x,y);}
/* ---- for plus.c, the editor additions (and the editor layers) */
void plus_editor_gone(u32 ui);void f_50147e60(CPU*);   /* the original ~EditorUI */
O(_ZN8EditorUID2Ev){u32 ui=A(0);plus_editor_gone(ui);R(0)=ui;f_50147e60(c);}
u32 plus_cb_addr(void(*f)(CPU*)){return cb_addr(f);}
void plus_line_width(float w){glLineWidth(w);}
/* main menu: the Avixel logo */
O(_ZN9MenuLayer8onRobTopEv){guest(G__ZN7cocos2d13CCApplication7openURLEPKc,2,guest(G__ZN7cocos2d13CCApplication17sharedApplicationEv,0),(u32)"http://youtube.com/channel/UCPforcVDA8YKHNcJzTXSVzg");}
/* ---- .gmd files: an import button above NEW in My Levels, an export button under the help button of a level's page */
typedef struct{char name[24],desc[160];int song,custom_song,objects,skipped;float last_x;char*level;}Gmd;
const char*gmd_read(const wchar_t*,Gmd*,int(*)(int),int);const char*gmd_write(const wchar_t*,const char*,const char*,const char*,const char*,int);int gmd_pick(HWND,wchar_t*,int,const char*);
static int want_gmd;static u32 gmd_level;static char gmd_note[300];
static u32 find_item(u32 n,u32 fn,int depth){if(depth>8)return 0;u32 ch=guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,n),r;
 for(u32 i=ch?guest(G__ZN7cocos2d7CCArray5countEv,1,ch):0;i-->0;){u32 o=guest(G__ZN7cocos2d7CCArray13objectAtIndexEj,2,ch,i);if(M32(o)==G__ZTV21CCMenuItemSpriteExtra+8?M32(o+0x130)==fn:(r=find_item(o,fn,depth+1))!=0)return M32(o)==G__ZTV21CCMenuItemSpriteExtra+8?o:r;}return 0;}
/* a button as large as the one that calls fn, up or down from it */
static void button_by(u32 self,u32 fn,const char*frame,float turn,int dir,u32 cb){u32 at=find_item(self,fn,0),s=at?guest(G__ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,1,(u32)frame):0;if(!s)return;
 Pt z=size_of(at),q=size_of(s),p={{0},u2f(guest(G__ZN7cocos2d6CCNode12getPositionXEv,1,at)),u2f(guest(G__ZN7cocos2d6CCNode12getPositionYEv,1,at))};float big=z.y>z.x?z.y:z.x,k=big/(q.y>q.x?q.y:q.x);guest(G__ZN7cocos2d6CCNode8setScaleEf,2,s,f2u(k));
 /* the turned and scaled picture sits in a plain square, so that the menu sees an ordinary button */
 u32 box=guest(G__ZN7cocos2d6CCNode6createEv,0);float sz[8]={0};sz[6]=sz[7]=big;guest(M32(M32(box)+0x88),2,box,(u32)sz);guest(M32(M32(box)+0xec),2,box,s);set_pos(s,big/2,big/2);guest(G__ZN7cocos2d6CCNode11setRotationEf,2,s,f2u(turn));
 u32 it=guest(G__ZN21CCMenuItemSpriteExtra6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,5,box,0,self,cb,0),menu=guest(G__ZN7cocos2d6CCNode9getParentEv,1,at);
 guest(M32(M32(menu)+0xec),2,menu,it);set_pos(it,p.x,p.y+dir*(z.y/2+big/2+6));}
void f_50156404(CPU*);void f_501540ac(CPU*);
O(_ZN17LevelBrowserLayer4initEP14GJSearchObject){u32 n=A(0);f_50156404(c);if(c->unw)return;u32 r=R(0);if(r&255)button_by(n,G__ZN17LevelBrowserLayer5onNewEv,"GJ_undoBtn_001.png",90,1,G__ZN9MenuLayer11onEveryplayEv);R(0)=r;}
O(_ZN14EditLevelLayer4initEP11GJGameLevel){u32 n=A(0);f_501540ac(c);if(c->unw)return;u32 r=R(0);if(r&255)button_by(n,G__ZN14EditLevelLayer6onHelpEv,"GJ_redoBtn_001.png",0,-1,G__ZN9MenuLayer12onGameCenterEv);R(0)=r;}
O(_ZN9MenuLayer11onEveryplayEv){want_gmd=1;}   /* done between frames: the file dialogs run their own message loop */
O(_ZN9MenuLayer12onGameCenterEv){u32 self=A(0);guest(G__ZN14EditLevelLayer15closeTextInputsEv,1,self);gmd_level=M32(self+0x148);want_gmd=2;}
static void note(const char*title,const char*text){u32 a=guest(G__ZN12FLAlertLayer6createEP20FLAlertLayerProtocolPKcS3_S3_S3_f,6,0,(u32)title,(u32)text,(u32)"OK",0,f2u(340.f));guest(M32(M32(a)+0x184),1,a);}
static int has_object(int id){static signed char k[2048];if(id<=0||id>=2048)return 0;if(!k[id]){char t[12];sprintf(t,"%d",id);const char*s=(char*)guest(G__ZN13ObjectToolbox10keyToFrameEPKc,2,guest(G__ZN13ObjectToolbox11sharedStateEv,0),(u32)t);k[id]=s&&*s?1:-1;}return k[id]>0;}
static int song_count(void){static int n;if(!n)for(n=1;n<200;n++){const char*t=(char*)guest(G__ZN10LevelTools13getAudioTitleEi,1,n);if(!t||!*t||!strcmp(t,"Unknown"))break;}return n;}
static void set_text(u32 level,u32 setter,const char*s){u32 n=strlen(s),*b=malloc(n+16);b[0]=b[1]=n;b[2]=~0u;memcpy(b+3,s,n+1);u32 sp=(u32)(b+3);guest(setter,2,level,(u32)&sp);free(b);}   /* count -1: "do not share, copy" */
static void gmd_import(void){wchar_t f[2048];if(!gmd_pick(win,f,2048,0))return;Gmd g;const char*e=gmd_read(f,&g,has_object,song_count());LOG("gmd import: %s, %d objects, %d left out",e?e:g.name,g.objects,g.skipped);
 if(e){note("Import Failed",e);return;}
 u32 l=guest(G__ZN16GameLevelManager14createNewLevelEv,1,guest(G__ZN16GameLevelManager11sharedStateEv,0));float t=g.last_x/311.58f;
 if(*g.name)set_text(l,G__ZN11GJGameLevel12setLevelNameESs,g.name);set_text(l,G__ZN11GJGameLevel12setLevelDescESs,g.desc);set_text(l,G__ZN11GJGameLevel14setLevelStringESs,g.level);free(g.level);
 guest(G__ZN11GJGameLevel13setAudioTrackEi,2,l,g.song);guest(G__ZN11GJGameLevel14setLevelLengthEi,2,l,t<10?0:t<30?1:t<60?2:3);
 *gmd_note=0;if(g.skipped)sprintf(gmd_note,"<cr>%d</c> of %d objects cannot be used in this version and were left out.",g.skipped,g.skipped+g.objects);
 if(g.custom_song)strcat(gmd_note,*gmd_note?" Its custom song was replaced too.":"Its custom song does not exist in this version and was replaced.");
 static u32 black;guest(G__ZN7cocos2d10CCDirector12replaceSceneEPNS_7CCSceneE,2,director(),guest(G__ZN7cocos2d16CCTransitionFade6createEfPNS_7CCSceneERKNS_10_ccColor3BE,3,f2u(.5f),guest(G__ZN14EditLevelLayer5sceneEP11GJGameLevel,1,l),(u32)&black));}
static void gmd_export(u32 l){wchar_t f[2048];const char*name=(char*)M32(l+0x12c),*lv=(char*)M32(l+0x134),*by=(char*)M32(l+0x138);if(!*lv){note("Export Failed","This level is empty. Open it in the editor and save it first.");return;}
 if(!*by)by=(char*)M32(guest(G__ZN11GameManager11sharedStateEv,0)+0x168);if(!gmd_pick(win,f,2048,name))return;
 const char*e=gmd_write(f,name,(char*)M32(l+0x130),by,lv,guest(G__ZNK11GJGameLevel13getAudioTrackEv,1,l));LOG("gmd export: %s",e?e:"ok");note(e?"Export Failed":"Export",e?e:"<cg>Level exported!</c>");}
static void gmd_step(void){if(want_gmd){int w=want_gmd;want_gmd=0;u32 sc=M32(director()+0x70);if(w==1&&child_of(sc,G__ZTV17LevelBrowserLayer))gmd_import();else if(w==2&&child_of(sc,G__ZTV14EditLevelLayer))gmd_export(gmd_level);}
 if(*gmd_note&&child_of(M32(director()+0x70),G__ZTV14EditLevelLayer)){note("Import",gmd_note);*gmd_note=0;}}
/* main menu: a close button in the top left corner, asking the same question as the Esc key */
void f_5012de8c(CPU*);
O(_ZN9MenuLayer4initEv){u32 n=A(0);f_5012de8c(c);if(c->unw)return;u32 r=R(0);if(r&255){Pt z=win_size();
  u32 m=guest(G__ZN7cocos2d6CCMenu6createEv,0),s=guest(G__ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,1,(u32)"GJ_closeBtn_001.png");
  if(m&&s){u32 it=guest(G__ZN21CCMenuItemSpriteExtra6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,5,s,0,n,G__ZN9MenuLayer14keyBackClickedEv,0);
   set_pos(m,0,0);guest(M32(M32(m)+0xec),2,m,it);set_pos(it,28,z.y-28);guest(M32(M32(n)+0xf0),3,n,m,10);}}R(0)=r;}
/* C++ type check through the class information in front of every vtable */
static int derives(u32 ti,u32 base){if(ti==base)return 1;if(M32(ti)==G__ZTVN10__cxxabiv120__si_class_type_infoE+8)return derives(M32(ti+8),base);
 if(M32(ti)==G__ZTVN10__cxxabiv121__vmi_class_type_infoE+8)for(u32 i=0;i<M32(ti+12);i++)if(derives(M32(ti+16+8*i),base))return 1;return 0;}
#define ISA(o,t) derives(M32(M32(o)-4),t)
/* topmost list under the cursor; 1 = a popup without one is in front */
static u32 list_at(u32 n,float x,float y,int depth){if(depth>12||!(guest(G__ZN7cocos2d6CCNode9isVisibleEv,1,n)&255))return 0;
 if(ISA(n,G__ZTI16CCScrollLayerExt)){Pt p=to_node(n,x,y),z=size_of(n);return p.x>=0&&p.y>=0&&p.x<=z.x&&p.y<=z.y?n:0;}
 u32 ch=guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,n),r;for(u32 i=ch?guest(G__ZN7cocos2d7CCArray5countEv,1,ch):0;i-->0;)if((r=list_at(guest(G__ZN7cocos2d7CCArray13objectAtIndexEj,2,ch,i),x,y,depth+1)))return r;
 return ISA(n,G__ZTI12FLAlertLayer)||ISA(n,G__ZTI12CCBlockLayer)||ISA(n,G__ZTI15GJDropDownLayer);}
static float ed_y;   /* editor camera distance still to go */
static void ed_scroll(double dt){u32 ui=editor_ui();if(!ui||kbd||!editor_front()){ed_y=0;return;}
 float d=fabsf(ed_y)<0.3f?ed_y:ed_y*(1-expf(-18*dt)),x,y;ed_y-=d;u32 g=GAME_LAYER(ui);node_pos(g,&x,&y);set_pos(g,x,y-d);guest(G__ZN8EditorUI26constrainGameLayerPositionEv,1,ui);}
static float wheel_y,wheel_mx,wheel_my;   /* scroll distance still to go, and where the cursor is */
static void wheel(int delta,float px,float py,int ctrl){Pt z=win_size();float x=px*z.x/W,y=z.y-py*z.y/H_;u32 ui=editor_ui();
 if(ui){wheel_y=0;if(ctrl&&!kbd&&editor_front())ed_zoom(ui,powf(1.12f,delta/120.f),x,y);else if(!ctrl){if(ed_y*delta<0)ed_y=0;ed_y+=delta/120.f*45;}return;}
 if(ctrl)return;wheel_mx=x;wheel_my=y;if(wheel_y*delta>0)wheel_y=0;wheel_y-=delta/120.f*60;}
/* called every frame: glide to the new position */
static void wheel_step(void){static LARGE_INTEGER last;LARGE_INTEGER q,f;QueryPerformanceCounter(&q);QueryPerformanceFrequency(&f);double dt=(double)(q.QuadPart-last.QuadPart)/f.QuadPart;last=q;if(dt>0.05)dt=0.05;if(ed_y)ed_scroll(dt);if(!wheel_y)return;
 u32 sc=M32(director()+0x70),li=sc&&!child_of(sc,G__ZTV9PlayLayer)&&!child_of(sc,G__ZTV16LevelEditorLayer)?list_at(sc,wheel_mx,wheel_my,0):0;if(li<2||mdown){wheel_y=0;return;}
 float d=fabsf(wheel_y)<0.3f?wheel_y:wheel_y*(1-expf(-18*dt)),x,y;wheel_y-=d;
 u32 n=M32(li+0x198);guest(G__ZN7cocos2d6CCNode14stopAllActionsEv,1,n);node_pos(n,&x,&y);float lo=u2f(guest(G__ZN16CCScrollLayerExt7getMinYEv,1,li)),hi=u2f(guest(G__ZN16CCScrollLayerExt7getMaxYEv,1,li));
 if(lo>=hi){wheel_y=0;return;}   /* everything already fits */
 y+=d;if(y<=lo){y=lo;wheel_y=0;}if(y>=hi){y=hi;wheel_y=0;}set_pos(n,x,y);}
/* ---- copied levels: the game adds collaborationIcon_001.png as a child of the "By ..." text label, but labels draw all their children from
   the font texture, so only a scrap of some letter showed up. Put a working copy of the icon next to the label instead. */
void f_5013b4c4(CPU*);void f_50152758(CPU*);void f_5016a754(CPU*);
/* shift: how much of the added width moves the name to the left, so it stays centred or clear of the button beside it */
static void fix_icon(u32 n,float shift,int depth){u32 ch=depth<10?guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,n):0;if(!ch)return;
 for(u32 i=guest(G__ZN7cocos2d7CCArray5countEv,1,ch);i-->0;){u32 o=guest(G__ZN7cocos2d7CCArray13objectAtIndexEj,2,ch,i);
  if(M32(n)!=G__ZTVN7cocos2d13CCLabelBMFontE+8){fix_icon(o,shift,depth+1);continue;}
  if(M32(o)!=G__ZTVN7cocos2d8CCSpriteE+8||guest(G__ZN7cocos2d8CCSprite10getTextureEv,1,o)==guest(G__ZN7cocos2d17CCSpriteBatchNode10getTextureEv,1,n))continue;
  u32 p=guest(G__ZN7cocos2d6CCNode9getParentEv,1,n),s=guest(G__ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,1,(u32)"collaborationIcon_001.png");if(!p||!s)continue;
  float x,y,k=node_scale(n);node_pos(n,&x,&y);Pt z=size_of(n),*a=(Pt*)guest(G__ZN7cocos2d6CCNode14getAnchorPointEv,1,n),an={{0},0,0.5f};float w=size_of(s).x;x-=shift*(1.2f*w+3)*k;set_pos(n,x,y);
  guest(G__ZN7cocos2d6CCNode26removeFromParentAndCleanupEb,2,o,1);guest(G__ZN7cocos2d6CCNode14setAnchorPointERKNS_7CCPointE,2,s,(u32)&an);
  guest(G__ZN7cocos2d6CCNode8setScaleEf,2,s,f2u(1.2f*k));set_pos(s,x+(z.x*(1-a->x)+3)*k,y+z.y*(0.5f-a->y)*k);guest(M32(M32(p)+0xf0),3,p,s,guest(G__ZN7cocos2d6CCNode9getZOrderEv,1,n));
 }}
O(_ZN9LevelCell19loadCustomLevelCellEv){u32 n=A(0);f_5013b4c4(c);if(!c->unw)fix_icon(n,0,0);}
O(_ZN14LevelInfoLayer4initEP11GJGameLevel){u32 n=A(0);f_50152758(c);if(c->unw)return;u32 r=R(0);if(r&255)fix_icon(n,0.5f,0);R(0)=r;}
O(_ZN9InfoLayer4initEP11GJGameLevel){u32 n=A(0);f_5016a754(c);if(c->unw)return;u32 r=R(0);if(r&255)fix_icon(n,0.4f,0);R(0)=r;}
/* ---- text cursor: a "|" in the input's own font after the last character, fading between 50% and 75% opacity */
#define CARET 0x7c7c
static u32 typing;   /* the input being edited; only compared, never followed */
void f_50126f50(CPU*);void f_5012ba7c(CPU*);void f_5012b144(CPU*);
O(_ZN15CCTextInputNode24onTextFieldAttachWithIMEEPN7cocos2d14CCTextFieldTTFE){u32 n=A(0);f_50126f50(c);if(!c->unw)typing=n;}
O(_ZN15CCTextInputNode24onTextFieldDetachWithIMEEPN7cocos2d14CCTextFieldTTFE){if(typing==A(0))typing=0;f_5012ba7c(c);}
/* the label that shows the text. The level description and comment boxes draw theirs with a separate multi-line TextArea: its last line,
   or the first one (the placeholder) when nothing is typed */
static u32 text_label(u32 n,int empty){u32 la=M32(n+0x174);if(la&&guest(G__ZN7cocos2d6CCNode9isVisibleEv,1,la)&255)return la;
 u32 p=n,ta=0;while((p=guest(G__ZN7cocos2d6CCNode9getParentEv,1,p))){if(M32(p)==G__ZTV14EditLevelLayer+8){ta=M32(p+0x14c);break;}if(M32(p)==G__ZTV17ShareCommentLayer+8){ta=M32(p+0x1d4);break;}}
 u32 ch=ta&&M32(ta+0x26c)?guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,M32(ta+0x26c)):0,k=ch?guest(G__ZN7cocos2d7CCArray5countEv,1,ch):0;la=0;
 for(u32 i=0;i<k;i++){u32 o=guest(G__ZN7cocos2d7CCArray13objectAtIndexEj,2,ch,i);if(M32(o)!=G__ZTVN7cocos2d13CCLabelBMFontE+8)continue;la=o;if(empty)break;}return la;}
static void caret(u32 n){u32 ca=guest(G__ZN7cocos2d6CCNode13getChildByTagEi,2,n,CARET),la=0;const char*s="";
 if(kbd&&typing==n){s=(char*)guest(G__ZN7cocos2d14CCTextFieldTTF9getStringEv,1,M32(n+0x168));la=text_label(n,!s||!*s);}
 if(!la){if(ca)guest(G__ZN7cocos2d6CCNode10setVisibleEb,2,ca,0);return;}
 Pt an={{0}};if(!ca){ca=guest(G__ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,5,(u32)"|",guest(G__ZN7cocos2d13CCLabelBMFont10getFntFileEv,1,la),0,0,(u32)&an);if(!ca)return;
  guest(G__ZN7cocos2d13CCLabelBMFont14setAnchorPointERKNS_7CCPointE,2,ca,(u32)&an);guest(G__ZN7cocos2d6CCNode8addChildEPS0_ii,4,n,ca,100,CARET);}
 Pt z=size_of(la),a=to_world(la,s&&*s?z.x:0,0),b=to_world(la,0,z.y);a=to_node(n,a.x,a.y);b=to_node(n,b.x,b.y);
 set_pos(ca,a.x,a.y);guest(G__ZN7cocos2d13CCLabelBMFont8setScaleEf,2,ca,f2u(z.y>0?(b.y-a.y)/z.y:1));
 float o=0.625f+0.125f*sinf(GetTickCount()%1200*(6.2831853f/1200));guest(G__ZN7cocos2d13CCLabelBMFont10setOpacityEh,2,ca,(u32)(o*255+0.5f));guest(G__ZN7cocos2d6CCNode10setVisibleEb,2,ca,1);}
O(_ZN15CCTextInputNode5visitEv){u32 n=A(0);caret(n);R(0)=n;f_5012b144(c);}
/* ---- Space: replay from the complete screen, or press the play button of the level page in front. Only a button the mouse could press
   counts: visible, enabled, and the one nearest the middle of the screen (the built-in levels sit side by side on one long strip) */
static void find_play(u32 n,float mid,u32*best,float*dist,int depth){if(depth>12||!(guest(G__ZN7cocos2d6CCNode9isVisibleEv,1,n)&255))return;
 if(ISA(n,G__ZTIN7cocos2d10CCMenuItemE)){u32 f=M32(n+0x130);   /* +0x128 enabled, +0x12c target, +0x130 method */
  if(M8(n+0x128)&&M32(n+0x12c)&&(f==G__ZN9LevelPage6onPlayEv||f==G__ZN14LevelInfoLayer6onPlayEv||f==G__ZN14EditLevelLayer6onPlayEv)){float d=fabsf(to_world(n,0,0).x-mid);if(d<mid&&d<*dist){*dist=d;*best=n;}}return;}
 u32 ch=guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,n);for(u32 i=ch?guest(G__ZN7cocos2d7CCArray5countEv,1,ch):0;i-->0;)find_play(guest(G__ZN7cocos2d7CCArray13objectAtIndexEj,2,ch,i),mid,best,dist,depth+1);}
static int space_key(void){static DWORD last;u32 sc=M32(director()+0x70),ch=sc?guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,sc):0;
 if(!ch||!guest(G__ZN7cocos2d7CCArray5countEv,1,ch))return 0;u32 top=guest(G__ZN7cocos2d7CCArray10lastObjectEv,1,ch);if(!top)return 0;
 if(M32(top)==G__ZTV9PlayLayer+8){if(!child_of(top,G__ZTV13EndLevelLayer))return 0;
  if(GetTickCount()-end_shown>1500)restart_level();return 1;}   /* not while it drops in: the last jump of the level must not skip it */
 if(M32(top)!=G__ZTV16LevelSelectLayer+8&&M32(top)!=G__ZTV14LevelInfoLayer+8&&M32(top)!=G__ZTV14EditLevelLayer+8)return 0;
 ch=guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,top);
 for(u32 i=ch?guest(G__ZN7cocos2d7CCArray5countEv,1,ch):0;i-->0;){u32 o=guest(G__ZN7cocos2d7CCArray13objectAtIndexEj,2,ch,i);if(ISA(o,G__ZTI12FLAlertLayer)||ISA(o,G__ZTI15GJDropDownLayer))return 1;}
 u32 it=0;float d=1e9f;find_play(top,win_size().x/2,&it,&d,0);if(it&&(!last||GetTickCount()-last>1000)){last=GetTickCount()|1;
  guest(M32(it)==G__ZTV21CCMenuItemSpriteExtra+8?G__ZN21CCMenuItemSpriteExtra8activateEv:G__ZN7cocos2d10CCMenuItem8activateEv,1,it);}
 return 1;}
static int jumpkey(WPARAM w){return w==VK_SPACE||w==VK_UP||w=='W'||w=='6'||w=='7'||(MapVirtualKeyW(w,MAPVK_VK_TO_CHAR)&0xffff)==';';}
static void key(int k){guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeKeyDown,3,(u32)&env_,1,k);}
static void type(const char*s){guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeInsertText,3,(u32)&env_,1,(u32)s);}
static void back(void){guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeDeleteBackward,2,(u32)&env_,1);}
#ifdef _WIN32
static void toggle_fs(void){static WINDOWPLACEMENT wp={sizeof wp};fullscreen=!fullscreen;if(fullscreen){GetWindowPlacement(win,&wp);MONITORINFO m={sizeof m};GetMonitorInfoA(MonitorFromWindow(win,MONITOR_DEFAULTTONEAREST),&m);SetWindowLongA(win,GWL_STYLE,WS_POPUP|WS_VISIBLE);SetWindowPos(win,HWND_TOP,m.rcMonitor.left,m.rcMonitor.top,m.rcMonitor.right-m.rcMonitor.left,m.rcMonitor.bottom-m.rcMonitor.top,SWP_FRAMECHANGED);}else{SetWindowLongA(win,GWL_STYLE,WS_OVERLAPPEDWINDOW|WS_VISIBLE);SetWindowPlacement(win,&wp);SetWindowPos(win,0,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_FRAMECHANGED);}}
#else
static void toggle_fs(void){plat_fullscreen();}
#endif
static int ready;
/* Discord status: what is on screen, once it has been there for a second (so fades between screens do not count) */
void discord_init(const wchar_t*);void discord_set(const char*,long long);int discord_on(void);
static void presence(void){static DWORD next,seen;static u32 was=1;static long long since,begun;static char old[300];if(!discord_on()||(int)(GetTickCount()-next)<0)return;next=GetTickCount()+250;
 long long now=time(0);if(!begun)begun=now;u32 sc=M32(director()+0x70),l=0,play=child_of(sc,G__ZTV9PlayLayer),ed=play?0:child_of(sc,G__ZTV16LevelEditorLayer),key=play?play:ed;char b[300]="In the menus";
 if(play&&(l=M32(play+0x254))){const char*name=(char*)M32(l+0x12c),*by=(char*)M32(l+0x138);if(guest(G__ZNK11GJGameLevel12getLevelTypeEv,1,l)==2)by=(char*)M32(guest(G__ZN11GameManager11sharedStateEv,0)+0x168);
  if(by&&*by)snprintf(b,sizeof b,"%.120s by %.60s",name,by);else snprintf(b,sizeof b,"%.120s",name);}
 else if(ed)strcpy(b,"In the editor");
 if(key!=was||strcmp(b,old)){was=key;strcpy(old,b);since=key?now:begun;seen=GetTickCount();}else if(GetTickCount()-seen>=1000)discord_set(b,since);}
#ifdef AF_OWNER
/* ---- Owner build only (./build.sh owner, never in dist/): F6 completes the level in front as if the end was reached, with its
   stars, percentage and verification; F7 / Shift+F7 add 10 / 100 to the stars stat ("6") and send the leaderboard score. */
static void owner_complete(void){u32 sc=M32(director()+0x70),ch=sc?guest(G__ZN7cocos2d6CCNode11getChildrenEv,1,sc):0;
 u32 top=ch&&guest(G__ZN7cocos2d7CCArray5countEv,1,ch)?guest(G__ZN7cocos2d7CCArray10lastObjectEv,1,ch):0;
 const char*why=!top||M32(top)!=G__ZTV9PlayLayer+8?"no level in front":M8(top+0x2bd)||M8(top+0x2bc)?"already finished":
  M8(top+0x279)?"practice mode":NOCLIP_TRY?"Safe Noclip was on in this attempt (it would complete in test mode)":0;
 if(why){LOG("owner: complete refused, %s",why);MessageBeep(MB_ICONWARNING);return;}
 LOG("owner: completing the level");owner_won=top;guest(G__ZN9PlayLayer13levelCompleteEv,1,top);}
static void owner_stars(int n){
 if(child_of(M32(director()+0x70),G__ZTV9PlayLayer)){MessageBeep(MB_ICONWARNING);return;}   /* not during a level */
 u32 gs=guest(G__ZN16GameStatsManager11sharedStateEv,0);guest(G__ZN16GameStatsManager13incrementStatEPKci,3,gs,(u32)"6",n);
 int now=(int)guest(G__ZN16GameStatsManager7getStatEPKc,2,gs,(u32)"6");LOG("owner: +%d stars, %d now",n,now);
 guest(G__ZN16GameLevelManager15updateUserScoreEv,1,guest(G__ZN16GameLevelManager11sharedStateEv,0));
 static char t[160];snprintf(t,sizeof t,"<cy>+%d</c> stars, <cg>%d</c> in total.\nThe leaderboard score has been sent.",n,now);
 u32 a=guest(G__ZN12FLAlertLayer6createEP20FLAlertLayerProtocolPKcS3_S3_S3_f,6,0,(u32)"Owner",(u32)t,(u32)"OK",0,f2u(300.f));
 if(a)guest(M32(M32(a)+0x184),1,a);}
#endif
extern volatile LONG crashed;
static LRESULT CALLBACK proc(HWND h,UINT m,WPARAM w,LPARAM l){float x,y;if(ready&&!crashed)switch(m){
 case WM_LBUTTONDOWN:SetCapture(h);if(!mdown)cps_click();mdown=1;mpos(l,&x,&y);touch(0,0,x,y);return 0;case WM_LBUTTONUP:if(mdown){mdown=0;ReleaseCapture();mpos(l,&x,&y);touch(2,0,x,y);}return 0;case WM_MOUSEMOVE:if(mdown){mpos(l,&x,&y);touch(1,0,x,y);}return 0;
 case WM_MOUSEWHEEL:{POINT p={GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(h,&p);mpos(MAKELPARAM(p.x,p.y),&x,&y);wheel(GET_WHEEL_DELTA_WPARAM(w),x,y,!!(LOWORD(w)&MK_CONTROL));return 0;}
 case WM_KEYDOWN:if(w=='P'&&HELD(VK_CONTROL)&&!HELD(VK_SHIFT)&&!HELD(VK_MENU)&&!kbd&&child_of(M32(director()+0x70),G__ZTV9MenuLayer)){if(!(l&1<<30))open_url("https://google.com/search?q=bird&udm=2");return 0;}
#ifdef AF_OWNER
  if(!kbd&&(w==VK_F6||w==VK_F7)){if(!(l&1<<30)){if(w==VK_F6)owner_complete();else owner_stars(HELD(VK_SHIFT)?100:10);}return 0;}
#endif
  if(w==VK_F12){if(!(l&1<<30))want_shot=1;}else if(w==VK_F11){if(!(l&1<<30))toggle_fs();}else if(w==VK_ESCAPE){if(!(l&1<<30))escape();}else if(w==VK_TAB){if(!(l&1<<30)&&!kbd){mouse_let_go();tab_options();}}else if(!kbd&&editor_key(w,l>>30&1)){}else if(!kbd&&!HELD(VK_CONTROL)&&(l>>30&1?w=='Z'||w=='X':checkpoint_key(w))){}else if(!kbd&&w=='R'){if(!(l&1<<30)&&!HELD(VK_CONTROL))restart_level();}else if(!kbd&&jumpkey(w)&&!(l&1<<30)){cps_key_down(w);if(w!=VK_SPACE||!unpause()&&!space_key())jump_down(w);}return 0;
 case WM_KEYUP:jump_up(w);cps_key_up(w);return 0;case WM_SYSKEYDOWN:if(w==VK_RETURN){toggle_fs();return 0;}if((w=='Q'||w=='E'||w=='D')&&!kbd&&editor_key(w,l>>30&1))return 0;break;
 case WM_SYSCHAR:if(strchr("qedQED\r",(int)w))return 0;break;case WM_SYSCOMMAND:if((w&0xfff0)==SC_KEYMENU&&!l)return 0;break;   /* releasing Alt must not open the window menu */
 case WM_CHAR:if(kbd){if(w==8)back();else if(w==13)type("\n");else if(w>=32&&w<127){char s[2]={(char)w,0};type(s);}}return 0;
 /* another window in front (Alt+Tab, a click elsewhere, minimized) keeps the game running, music and level included: only
    the keys and buttons held are let go, and minimized there is no sound (minimized() in audio.c). The game's own pause for the background (nativeOnPause) is left for closing. */
 case WM_ACTIVATE:{int a=LOWORD(w)!=WA_INACTIVE;if(a!=active){active=a;if(!a){jump_clear();cps_keys_clear();}}break;}}
 if(m==WM_SIZE){cw=LOWORD(l);ch_=HIWORD(l);if(!cw||!ch_)cw=ch_=1;return 0;}if(m==WM_CLOSE){quit=1;return 0;}if(m==WM_ERASEBKGND)return 1;return DefWindowProcW(h,m,w,l);}
/* ---- scripted testing: AF_SCRIPT=file with "<frame> tap x y | down x y | up x y | shot name | key n | text s | wheel x y delta ctrl | jump 0/1 | vk code | min 1/0 | quit" */
static void script(int fr){static FILE*f;static int init,nf=-1;static char ln[256];if(!init){init=1;char*p=getenv("AF_SCRIPT");if(p)f=fopen(p,"r");}static int rel=-1;static float rx,ry;if(rel==fr){touch(2,0,rx,ry);rel=-1;}
 while(f){if(nf<0){if(!fgets(ln,sizeof ln,f)){fclose(f);f=0;return;}if(sscanf(ln,"%d",&nf)!=1){nf=-1;continue;}}if(nf>fr)return;char op[32]="",a[128]="";float x=0,y=0;sscanf(ln,"%*d %31s %127[^\r\n]",op,a);sscanf(a,"%f %f",&x,&y);nf=-1;LOG("script %d %s %s",fr,op,a);
  if(!strcmp(op,"tap")){touch(0,0,x,y);rel=fr+4;rx=x;ry=y;}if(!strcmp(op,"down")){mdown=1;touch(0,0,x,y);}if(!strcmp(op,"move")&&mdown)touch(1,0,x,y);if(!strcmp(op,"up")&&mdown){mdown=0;touch(2,0,x,y);}if(!strcmp(op,"key"))key(atoi(a));if(!strcmp(op,"back"))back();if(!strcmp(op,"text"))for(char*q=a;*q;q++){char s[2]={*q,0};type(s);}if(!strcmp(op,"wheel")){float d=0,ct=0;sscanf(a,"%*f %*f %f %f",&d,&ct);wheel((int)d,x,y,ct!=0);}if(!strcmp(op,"jump")){if(atoi(a))jump_down(1);else jump_up(1);}if(!strcmp(op,"kd"))PostMessageW(win,WM_KEYDOWN,atoi(a),0);if(!strcmp(op,"ku"))PostMessageW(win,WM_KEYUP,atoi(a),0xC0000000);if(!strcmp(op,"vk")){PostMessageW(win,WM_KEYDOWN,atoi(a),0);PostMessageW(win,WM_KEYUP,atoi(a),0);}if(!strcmp(op,"quit"))quit=1;
#ifndef _WIN32
  if(!strcmp(op,"sys"))plat_test(a);   /* real system events, see mac.m */
  if(!strcmp(op,"fs"))toggle_fs();
#endif
  if(!strcmp(op,"min"))
#ifdef _WIN32
   ShowWindow(win,atoi(a)?SW_MINIMIZE:SW_RESTORE);
#else
   plat_test(atoi(a)?"min":"restore");
#endif
  if(!strcmp(op,"peak"))LOG("audio peak %.0f",audio_peak());
  if(!strcmp(op,"wshot"))snprintf(wshot,sizeof wshot,"%s",a);   /* the whole window, corner counters included */
  if(!strcmp(op,"shot")){u8*b=malloc(W*H_*3);glPixelStorei(GL_PACK_ALIGNMENT,1);glReadPixels(0,0,W,H_,GL_RGB,GL_UNSIGNED_BYTE,b);FILE*o=fopen(a,"wb");if(o){fprintf(o,"P6\n%d %d\n255\n",W,H_);for(int r=H_-1;r>=0;r--)fwrite(b+r*W*3,3,W,o);fclose(o);}free(b);}}}
#ifdef _WIN32
static LONG WINAPI seh(EXCEPTION_POINTERS*e){fatal("Exception %08lx at %p accessing %08lx (near %s)",e->ExceptionRecord->ExceptionCode,e->ExceptionRecord->ExceptionAddress,e->ExceptionRecord->NumberParameters>1?e->ExceptionRecord->ExceptionInformation[1]:0,cur?sym_at(cur->r[14]):"?");return 1;}
int minimized(void){return IsIconic(win);}
int WINAPI WinMain(HINSTANCE hi,HINSTANCE p,LPSTR cmd,int show){wchar_t b[1024];GetModuleFileNameW(0,b,1024);*wcsrchr(b,'\\')=0;WideCharToMultiByte(CP_UTF8,0,b,-1,exe_dir,1024,0,0);
 SHGetFolderPathW(0,CSIDL_LOCAL_APPDATA,0,0,b);wcscat(b,L"\\AlterFiveGDPS");CreateDirectoryW(b,0);WideCharToMultiByte(CP_UTF8,0,b,-1,save_dir,1024,0,0);
 SetUnhandledExceptionFilter(seh);SetProcessDPIAware();timeBeginPeriod(1);WSADATA wd;WSAStartup(0x202,&wd);CoInitialize(0);
 wchar_t ini[1100];MultiByteToWideChar(CP_UTF8,0,exe_dir,-1,ini,1000);wcscat(ini,L"\\config.ini");
#else
int minimized(void){return plat_minimized();}
static wchar_t*ini_;
#ifdef __EMSCRIPTEN__
/* the browser calls this for each picture. The page being hidden or closed comes in through web_away, between two of them */
void web_begin(void);void web_quit(int reload);extern volatile int web_saved;static double web_iv;static int web_go;
static void web_save(void){guest(G__ZN11AppDelegate11trySaveGameEv,1,guest(G__ZN11AppDelegate3getEv,0));}
void web_away(int away){static int was;if(!web_go||crashed||away==was){web_saved=1;return;}was=away;
 if(away){jump_clear();cps_keys_clear();guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeOnPause,0);web_save();}else guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeOnResume,0);web_saved=1;}
static void web_frame(void){static int fr;static double next;static int in,out;if(crashed||!web_go)return;double t=now_s();
 if(web_iv>0){if(t<next-0.002)return;next=next+web_iv<t-0.05?t:next+web_iv;}   /* fps_limit; the screen's own rate is the most there is */
 web_begin();MSG m;while(PeekMessageW(&m,0,0,0,PM_REMOVE))proc(0,m.message,m.wParam,m.lParam);
 int reload=update_quit_now();if(quit||reload){web_go=0;LOG("closing");guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeOnPause,0);web_save();emscripten_cancel_main_loop();web_quit(reload);return;}
 script(fr);if(want_import){want_import=0;do_import();}if(want_export){want_export=0;do_export();}gmd_step();wheel_step();
 double a=now_s();guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeRender,1,(u32)&env_);static double work,t0;static int n;work+=now_s()-a;present();fr++;frame_no++;
 n++;if(!t0)t0=t;if(t-t0>=10){LOG("%.1f fps, %.2f ms/frame in game code",n/(t-t0),work/n*1000);t0=t;work=0;n=0;}
 /* a tab can be gone without a word: save each time a level or the editor has been left */
 u32 sc=M32(director()+0x70);int lv=child_of(sc,G__ZTV9PlayLayer)||child_of(sc,G__ZTV16LevelEditorLayer);if(in&&!lv)out=45;in=lv;if(lv)out=0;else if(out&&!--out)web_save();}
#endif
void game_main(void){{char p[1100];plat_ini(p,sizeof p);wchar_t*w=malloc(1100*sizeof*w);MultiByteToWideChar(CP_UTF8,0,p,-1,w,1100);cur=0;ini_=w;}const wchar_t*ini=ini_;
#endif
 int ww=GetPrivateProfileIntW(L"video",L"window_width",1280,ini),wh=GetPrivateProfileIntW(L"video",L"window_height",720,ini),fs=GetPrivateProfileIntW(L"video",L"fullscreen",0,ini);W=GetPrivateProfileIntW(L"video",L"render_width",0,ini);H_=GetPrivateProfileIntW(L"video",L"render_height",0,ini);vsync=GetPrivateProfileIntW(L"video",L"vsync",0,ini);show_fps=GetPrivateProfileIntW(L"video",L"show_fps",1,ini);show_cps=GetPrivateProfileIntW(L"video",L"show_cps",0,ini);{char*e=getenv("AF_FPS");int l=e?atoi(e):GetPrivateProfileIntW(L"video",L"fps_limit",60,ini);interval=l>0?1.0/(l<30?30:l):0;}if(W<320||H_<200){
#ifdef _WIN32
  H_=GetSystemMetrics(SM_CYSCREEN);
#else
  H_=getenv("AF_RENDER")?atoi(getenv("AF_RENDER")):plat_screen_h();
#endif
  if(H_<720)H_=720;W=H_*16/9;auto_res=1;}
 for(int i=0;i<240;i++)envvt[i]=JB+4*i;for(int i=0;i<8;i++)vmvt[i]=JB+4*(240+i);env_=(u32)envvt;vm_=(u32)vmvt;
#ifdef _WIN32
 files_check();
#endif
 import_apply();settings_load();discord_init(ini);load_modules();fix_stale();cur=new_cpu(8<<20);
#ifdef _WIN32
 WNDCLASSW wc={CS_OWNDC,proc,0,0,hi,LoadIconA(hi,(char*)1),LoadCursorA(0,IDC_ARROW),0,0,L"AlterFiveGDPS"};RegisterClassW(&wc);RECT r={0,0,ww,wh};AdjustWindowRect(&r,WS_OVERLAPPEDWINDOW,0);win=CreateWindowW(wc.lpszClassName,
#ifdef AF_OWNER
  L"AlterFive GDPS (Owner)",
#else
  L"AlterFive GDPS",
#endif
  WS_OVERLAPPEDWINDOW|WS_VISIBLE,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,0,0,hi,0);GetClientRect(win,&r);cw=r.right;ch_=r.bottom;
#else
 cw=plat_w;ch_=plat_h;
#endif
 if(fs)toggle_fs();
#ifdef _WIN32
 gl_load(GetPrivateProfileIntW(L"video",L"software_opengl",0,ini)==1);
#endif
 update_cleanup();gl_init();audio_init();LOG("running static constructors");run_init();LOG("constructors done");
 guest(G_JNI_OnLoad,2,(u32)&vm_,0);char*apk="/apk";guest(G_Java_org_cocos2dx_lib_Cocos2dxActivity_nativeSetPaths,3,(u32)&env_,1,(u32)apk);LOG("nativeInit %dx%d",W,H_);guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeInit,4,(u32)&env_,1,W,H_);LOG("started");ready=1;
#ifdef __EMSCRIPTEN__
 web_iv=interval;web_go=1;emscripten_set_main_loop(web_frame,0,1);}
#else
 LARGE_INTEGER q,f;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&q);double next=(double)q.QuadPart/f.QuadPart;int fr=0;double t0=next,work=0;
 while(!quit){MSG m;while(PeekMessageW(&m,0,0,0,PM_REMOVE)){
#ifdef _WIN32
  TranslateMessage(&m);DispatchMessageW(&m);
#else
  proc(0,m.message,m.wParam,m.lParam);
#endif
  }if(quit||update_quit_now())break;presence();
  script(fr);if(want_import){want_import=0;do_import();}if(want_export){want_export=0;do_export();}gmd_step();wheel_step();LARGE_INTEGER a,z;QueryPerformanceCounter(&a);guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeRender,1,(u32)&env_);QueryPerformanceCounter(&z);work+=(double)(z.QuadPart-a.QuadPart)/f.QuadPart;present();fr++;frame_no++;
  {static int n;n++;QueryPerformanceCounter(&q);double t=(double)q.QuadPart/f.QuadPart;if(t-t0>=10){LOG("%.1f fps, %.2f ms/frame in game code",n/(t-t0),work/n*1000);t0=t;work=0;n=0;}}
  double iv=active||interval>1.0/60?interval:1.0/60;   /* in the background 60 is plenty */
  if(iv>0){next+=iv;for(;;){QueryPerformanceCounter(&q);double t=(double)q.QuadPart/f.QuadPart;if(t>next+0.1)next=t;if(t>=next-0.0005)break;Sleep(next-t>0.002?1:0);}}}
 for(int i=0;i<500&&shots;i++)Sleep(10);   /* a screenshot still being written */
 LOG("closing");guest(G_Java_org_cocos2dx_lib_Cocos2dxRenderer_nativeOnPause,0);update_at_exit();LOG("bye");TerminateProcess(GetCurrentProcess(),0);}
#endif
