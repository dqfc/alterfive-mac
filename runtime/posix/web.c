/* The browser (ChromeOS and others): WebGL 2, text, sound, files and the network for the WebAssembly build, see build-web.sh.
   The game runs on a thread (a web worker) of its own and draws straight to the page's canvas; page.js, on the page's own thread,
   posts the messages Windows would send, keeps the save folder in localStorage, and shows the file dialogs. */
#include "win.h"
#include <emscripten.h>
#include <emscripten/html5.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>
#include <GLES3/gl3.h>
#include <mpg123.h>
#include <zlib.h>
typedef uint32_t u32;typedef uint8_t u8;
void logf_(const char*,...);void game_main(void);void web_away(int);extern char exe_dir[1024],save_dir[1024];
int plat_w=1280,plat_h=720;static volatile int want_w=1280,want_h=720,scr_h=720,mini;static pthread_t game;static volatile int running;
/* ---- from page.js */
EMSCRIPTEN_KEEPALIVE void web_msg(int m,u32 w,int l){PostMessageW(0,m,w,l);}
EMSCRIPTEN_KEEPALIVE void web_size(int w,int h,int screen){if(w<1)w=1;if(h<1)h=1;want_w=w;want_h=h;scr_h=screen;if(!running){plat_w=w;plat_h=h;}}
volatile int web_saved=1;static void away(void*a){web_away((int)(intptr_t)a);}
/* the page was hidden (1) or is back (0): web_done() is 1 once the game has paused and written its save */
EMSCRIPTEN_KEEPALIVE void web_hidden(int h){mini=h;if(!running)return;web_saved=0;if(!emscripten_proxy_async(emscripten_proxy_get_system_queue(),game,away,(void*)(intptr_t)h))web_saved=1;}
EMSCRIPTEN_KEEPALIVE int web_done(void){return web_saved;}
/* for a page that is closing: do what the game's thread is waiting for from this one */
EMSCRIPTEN_KEEPALIVE void web_pump(void){emscripten_main_thread_process_queued_calls();}
/* localStorage is small: the files in it are packed. Both give a block (4 bytes of length, then the data), or 0 */
EMSCRIPTEN_KEEPALIVE u8*web_pack(const u8*d,u32 n){uLongf k=compressBound(n);u8*o=malloc(k+4);if(o&&compress2(o+4,&k,d,n,6)!=Z_OK){free(o);return 0;}if(o)*(u32*)o=k;return o;}
EMSCRIPTEN_KEEPALIVE u8*web_unpack(const u8*d,u32 n,u32 size){uLongf k=size;u8*o=malloc(size+5);if(o&&(uncompress(o+4,&k,d,n)!=Z_OK||k!=size)){free(o);return 0;}if(o)*(u32*)o=k;return o;}
/* ---- the game's files: in memory (assets.pack), or, the songs, on the site */
typedef struct{char n[60];const u8*d;u32 size;}Ast;static Ast ast[600];static int nast;
EMSCRIPTEN_KEEPALIVE void web_add(const char*n,const u8*d,u32 size){if(nast<600){snprintf(ast[nast].n,60,"%s",n);ast[nast].d=d;ast[nast++].size=size;}}
static Ast*find(const char*n){for(int i=0;i<nast;i++)if(!strcmp(ast[i].n,n))return &ast[i];return 0;}
int web_has(const char*n){return find(n)!=0;}
/* (Emscripten needs the spaces before the arguments' names to find them.) A request this thread waits for; not for the page's own thread */
EM_JS(int,js_http,(const char *url,const char *head,const void *body,int n,void **out,int *on),{
 try{const x=new XMLHttpRequest();x.open(body?'POST':'GET',new URL(UTF8ToString(url),self.location.href).href,false);x.responseType='arraybuffer';
  if(head)x.setRequestHeader('X-AF-Host',UTF8ToString(head));x.send(body?HEAPU8.slice(body,body+n):null);
  if(x.status!==200)return x.status;const b=new Uint8Array(x.response),p=_malloc(b.length+1);if(!p)return -2;HEAPU8.set(b,p);HEAPU8[p+b.length]=0;HEAPU32[out>>2]=p;HEAPU32[on>>2]=b.length;return 200;
 }catch(e){return -1;}});
void*web_asset(const char*n,u32*size){Ast*a=find(n);if(!a)return 0;if(a->d){u8*p=malloc(a->size+1);if(!p)return 0;memcpy(p,a->d,a->size);p[a->size]=0;if(size)*size=a->size;return p;}
 char u[200];snprintf(u,sizeof u,"music/%s",n);void*d=0;int k=0,st=js_http(u,0,0,0,&d,&k);logf_("song %s: %d, %d bytes",n,st,k);if(st!=200)return 0;if(size)*size=k;return d;}
static char relay[400];EMSCRIPTEN_KEEPALIVE void web_set_relay(const char*u){snprintf(relay,sizeof relay,"%s",u);}   /* config.js */
int web_relay(const char*host,int port,const void*req,u32 n,void**out,u32*on){char h[160];if(!relay[0]){logf_("no relay set: offline");return 0;}snprintf(h,sizeof h,"%s:%d",host,port);int st=js_http(relay,h,req,n,out,(int*)on);if(st!=200)logf_("relay: status %d",st);return st==200;}
int plat_fetch(const char*u,char*o,int n){void*d=0;int k=0;char q[700];o[0]=0;snprintf(q,sizeof q,"%s?%u",u,GetTickCount());if(js_http(q,0,0,0,&d,&k)!=200)return 0;if(k>n-1)k=n-1;memcpy(o,d,k);o[k]=0;free(d);return 1;}
/* ---- window */
static EMSCRIPTEN_WEBGL_CONTEXT_HANDLE gl;
void plat_gl(int vs){emscripten_set_canvas_element_size("#canvas",plat_w,plat_h);EmscriptenWebGLContextAttributes a;emscripten_webgl_init_context_attributes(&a);a.majorVersion=2;a.alpha=a.depth=a.stencil=a.antialias=0;a.enableExtensionsByDefault=1;a.powerPreference=EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
 gl=emscripten_webgl_create_context("#canvas",&a);void fatal(const char*,...);if(gl<=0)fatal("This browser could not start WebGL 2 (%d)",(int)gl);emscripten_webgl_make_context_current(gl);}
void web_begin(void){int w=want_w,h=want_h;if(w!=plat_w||h!=plat_h){plat_w=w;plat_h=h;emscripten_set_canvas_element_size("#canvas",w,h);PostMessageW(0,WM_SIZE,0,MAKELPARAM(w,h));}}
void plat_swap(void){}   /* the picture is shown when web_frame returns */
void*plat_proc(const char*n){static const struct{const char*n;void*f;}t[]={
#define E(x) {#x,(void*)x}
 E(glBindFramebuffer),E(glBlitFramebuffer),E(glGenRenderbuffers),E(glBindRenderbuffer),E(glRenderbufferStorage),E(glGenFramebuffers),E(glFramebufferTexture2D),E(glFramebufferRenderbuffer),E(glCheckFramebufferStatus)};
 for(u32 i=0;i<sizeof t/sizeof*t;i++)if(!strcmp(t[i].n,n))return t[i].f;return 0;}
int plat_screen_h(void){return scr_h>1080?1080:scr_h;}int plat_minimized(void){return mini;}
void plat_fullscreen(void){MAIN_THREAD_ASYNC_EM_ASM({Module.afFullscreen();});}
void plat_url(const char*u){MAIN_THREAD_EM_ASM({Module.afOpen(UTF8ToString($0));},u);}
void plat_box(const char*t,const char*s){MAIN_THREAD_EM_ASM({Module.afBox(UTF8ToString($0),UTF8ToString($1));},t,s);}
void web_quit(int reload){MAIN_THREAD_EM_ASM({Module.afQuit($0);},reload);}
/* files come in through /in; what is written to /out, the page hands to the browser as a download */
int plat_pick(int save,const char*title,const char*ext,const char*name,char*out,int n){if(save){snprintf(out,n,"/out/%s",name);return 1;}
 static volatile int st;static char got[300];st=0;got[0]=0;MAIN_THREAD_ASYNC_EM_ASM({Module.afPick(UTF8ToString($0),UTF8ToString($1),$2,$3);},title,ext,got,&st);
 while(!st)Sleep(30);if(st!=1)return 0;snprintf(out,n,"%s",got);return 1;}
void plat_pictures(char*p,int n){snprintf(p,n,"/out");}
void plat_ini(char*p,int n){snprintf(p,n,"%s/config.ini",save_dir);if(!access(p,F_OK))return;char q[1100];snprintf(q,sizeof q,"%s/config.ini",exe_dir);FILE*f=fopen(q,"rb"),*g=f?fopen(p,"wb"):0;char b[4096];size_t k;while(g&&(k=fread(b,1,sizeof b,f))>0)fwrite(b,1,k,g);if(f)fclose(f);if(g)fclose(g);}
void plat_test(const char*s){}const char*plat_bundle(void){return 0;}
EM_JS(int,js_text,(const char *s_,const char *font,int size,int bold,int al,int va,int *pw,int *ph),{
 const c=globalThis.afText||(globalThis.afText=new OffscreenCanvas(8,8).getContext('2d',{willReadFrequently:true}));if(size<1)size=1;
 const f=(bold?'bold ':"")+size+'px "'+UTF8ToString(font).split('"').join("")+'", Arial, Arimo, sans-serif';c.font=f;let w=HEAP32[pw>>2],h=HEAP32[ph>>2];const L=[];
 for(const p of UTF8ToString(s_).split('\n')){if(!w||c.measureText(p).width<=w){L.push(p);continue;}let l="";for(const o of p.split(' ')){const t=l?l+' '+o:o;if(l&&c.measureText(t).width>w){L.push(l);l=o;}else l=t;}L.push(l);}
 const lh=Math.ceil(size*1.15),th=L.length*lh+1;if(!w)w=Math.ceil(Math.max(...L.map(l=>c.measureText(l).width)))+2;if(!h)h=th;w=Math.min(8192,Math.max(1,w));h=Math.min(8192,Math.max(1,h));
 if(c.canvas.width<w||c.canvas.height<h){c.canvas.width=Math.max(w,c.canvas.width);c.canvas.height=Math.max(h,c.canvas.height);}c.clearRect(0,0,w,h);c.font=f;c.fillStyle='#fff';c.textBaseline='alphabetic';
 let y=va==2?(h-th)/2:va==1?h-th:0;if(y<0)y=0;y=Math.round(y+size*0.92);for(const l of L){const k=c.measureText(l).width;c.fillText(l,al==2?(w-k)/2:al==1?w-k:0,y);y+=lh;}
 const d=c.getImageData(0,0,w,h).data,o=_malloc(w*h);if(!o)return 0;for(let i=0,n=w*h;i<n;i++)HEAPU8[o+i]=d[4*i+3];HEAP32[pw>>2]=w;HEAP32[ph>>2]=h;return o;});
unsigned char*plat_text(const char*s,const char*font,int size,int bold,int al,int va,int*pw,int*ph){return(unsigned char*)js_text(s,font,size,bold,al,va,pw,ph);}
/* ---- MP3: frame by frame, in step with audio.c's list of them */
typedef struct{mpg123_handle*h;int ch;}Mp;
static mpg123_handle*mnew(int r,int ch){mpg123_handle*h=mpg123_new(0,0);if(!h)return 0;mpg123_param(h,MPG123_FLAGS,MPG123_QUIET|MPG123_SKIP_ID3V2|MPG123_IGNORE_INFOFRAME,0);mpg123_param(h,MPG123_REMOVE_FLAGS,MPG123_GAPLESS,0);mpg123_param(h,MPG123_RESYNC_LIMIT,-1,0);
 mpg123_format_none(h);mpg123_format(h,r,ch==1?MPG123_MONO:MPG123_STEREO,MPG123_ENC_SIGNED_16);mpg123_open_feed(h);return h;}
void*plat_mp3_open(int r,int ch,int spf){static int in;if(!in){in=1;mpg123_init();}Mp*m=calloc(1,sizeof*m);m->ch=ch;m->h=mnew(r,ch);if(!m->h){free(m);return 0;}return m;}
void plat_mp3_close(void*x){Mp*m=x;mpg123_delete(m->h);free(m);}
int plat_mp3(void*x,const unsigned char*d,const uint32_t*fr,int n,uint32_t end,short*o){Mp*m=x;size_t k=0,g;long r;int c,e,z;size_t cap=(size_t)n*1152*m->ch*2;
 for(int i=0;i<n;i++){u32 l=(i+1<n?fr[i+1]:end)-fr[i];mpg123_feed(m->h,d+fr[i],l);
  for(z=0;z<8;z++){g=0;e=mpg123_read(m->h,(void*)((char*)o+k),cap-k,&g);k+=g;if(e==MPG123_NEW_FORMAT){mpg123_getformat(m->h,&r,&c,&e);continue;}if(e!=MPG123_OK||!g||k>=cap)break;}}
 return k/2/m->ch;}
/* ---- sound: a thread mixes into a ring that audio.js, in the browser's sound thread, plays from */
#define RING 8192
static struct{volatile int w,r;short b[RING*2];}ring __attribute__((aligned(16)));static void(*mixer)(short*);static int mframes;
static void*mixing(void*x){static short b[4096*2];for(;;){int w=ring.w,r=__atomic_load_n(&ring.r,__ATOMIC_ACQUIRE);if((int)((u32)w-(u32)r)>2048){Sleep(3);continue;}mixer(b);for(int i=0;i<mframes;i++){int k=((u32)w+i)%RING;ring.b[2*k]=b[2*i];ring.b[2*k+1]=b[2*i+1];}__atomic_store_n(&ring.w,(int)((u32)w+mframes),__ATOMIC_RELEASE);}return 0;}
int plat_audio(void(*m)(short*),int n,int rate){mixer=m;mframes=n;if(!MAIN_THREAD_EM_ASM_INT({return Module.afAudio($0,$1)?1:0;},&ring,RING))return 0;pthread_t t;return !pthread_create(&t,0,mixing,0);}
/* ---- what has no place in a browser: Discord's pipe. An update is the page, loaded again */
void discord_init(const wchar_t*i){}void discord_set(const char*s,long long t){}int discord_on(void){return 0;}
static int restart;void update_cleanup(void){}void update_at_exit(void){}int update_quit_now(void){return restart&&!--restart;}
void plus_update_get(const char*u,volatile int*state,volatile int*pct){*pct=-1;*state=2;}void plus_update_poll(void){}void plus_update_restart(void){if(!restart)restart=20;}
/* the start page's "Use my PC player": checks and stages an exported save, as Import in the options does. 0, or what is wrong */
const char*import_package(const wchar_t*);
EMSCRIPTEN_KEEPALIVE const char*web_import(const char*f){wchar_t w[1100];snprintf(save_dir,1024,"/save");MultiByteToWideChar(CP_UTF8,0,f,-1,w,1100);return import_package(w);}
int main(void){game=pthread_self();snprintf(exe_dir,1024,"/app");snprintf(save_dir,1024,"/save");running=1;logf_("AlterFive GDPS in the browser: picture %dx%d",plat_w,plat_h);game_main();return 0;}
