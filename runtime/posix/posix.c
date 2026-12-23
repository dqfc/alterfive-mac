#define HOST_HEAP
#ifdef __APPLE__
#define _XOPEN_SOURCE 600
#define _DARWIN_C_SOURCE
#else
#define _GNU_SOURCE
#endif
#include "win.h"
#include <sys/mman.h>
#include <sys/time.h>
#include <fcntl.h>
#include <signal.h>
#ifndef __EMSCRIPTEN__
#include <ucontext.h>
#endif
#include <sched.h>
#include <locale.h>
#include <limits.h>
void logf_(const char*fmt,...);void fatal(const char*fmt,...);
#ifdef __EMSCRIPTEN__   /* the browser: every address has 32 bits, and any thread stack will do */
void lo_init(void){}void*lo_malloc(size_t n){return malloc(n);}void lo_free(void*p){free(p);}void*lo_calloc(size_t a,size_t b){return calloc(a,b);}void*lo_realloc(void*p,size_t n){return realloc(p,n);}char*lo_strdup(const char*s){return strdup(s);}
static int spawn(void*(*f)(void*),void*a,size_t n){pthread_t t;pthread_attr_t at;pthread_attr_init(&at);pthread_attr_setstacksize(&at,n<1<<20?1<<20:n);pthread_attr_setdetachstate(&at,PTHREAD_CREATE_DETACHED);int e=pthread_create(&t,&at,f,a);pthread_attr_destroy(&at);if(e)logf_("thread failed: %s",strerror(e));return !e;}
#else
/* ---- memory below 2 GB. Small blocks: one free list per size; large ones: whole pages from an address-ordered list that joins neighbours */
#define HEAP 0x10000000ul
#define HEAP_END 0x4c000000ul
#define CODE 0x50000000ul
#define CODE_END 0x53000000ul
#define PG 16384ul
typedef struct Free{size_t n;struct Free*next;}Free;typedef struct{size_t n;uint32_t cls,magic;}Head;
#define MAGIC 0xa11f1fe5u
static pthread_mutex_t hm=PTHREAD_MUTEX_INITIALIZER;static Free*big,*small[64];
static void reserve(unsigned long a,unsigned long e){void*p=mmap((void*)a,e-a,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON|MAP_NORESERVE,-1,0);
 if(p!=(void*)a){fprintf(stderr,"memory at %lx is not free (got %p, %s)\n",a,p,strerror(errno));plat_box("AlterFive GDPS","The memory this game needs is not available on this system.");_exit(4);}}
void lo_init(void){reserve(CODE,CODE_END);reserve(HEAP,HEAP_END);big=(Free*)HEAP;big->n=HEAP_END-HEAP;big->next=0;}
static void*pages(size_t n){for(Free**f=&big;*f;f=&(*f)->next)if((*f)->n>=n){Free*b=*f;if(b->n>n){Free*r=(Free*)((char*)b+n);r->n=b->n-n;r->next=b->next;*f=r;}else*f=b->next;return b;}return 0;}
static void unpages(void*p,size_t n){Free**f=&big,*prev=0;while(*f&&(char*)*f<(char*)p){prev=*f;f=&prev->next;}Free*b=p;b->n=n;b->next=*f;*f=b;
 if(b->next&&(char*)b+b->n==(char*)b->next){b->n+=b->next->n;b->next=b->next->next;}if(prev&&(char*)prev+prev->n==(char*)b){prev->n+=b->n;prev->next=b->next;}}
/* classes: 16-byte steps up to 256, then four per power of two up to 32 KB */
static int cls(size_t n,size_t*sz){if(n<=256){int k=n?(n-1)/16:0;*sz=(k+1)*16;return k;}int b=63-__builtin_clzl(n-1);size_t st=1ul<<(b-2);int q=(n-1-(1ul<<b))/st;*sz=(1ul<<b)+(q+1)*st;return 16+(b-8)*4+q;}
void*lo_malloc(size_t n){if(n>0x3c000000)return 0;Head*h;pthread_mutex_lock(&hm);
 if(n>32768){size_t z=(n+sizeof*h+PG-1)&~(PG-1);h=pages(z);if(h){h->n=z-sizeof*h;h->cls=~0u;}}
 else{size_t z;int k=cls(n,&z);h=(Head*)small[k];if(h)small[k]=((Free*)h)->next;
  else{size_t e=z+sizeof*h,run=e*8>65536?(e*8+PG-1)&~(PG-1):65536;char*b=pages(run);if(b){for(size_t o=e;o+e<=run;o+=e){Free*f=(Free*)(b+o);f->next=small[k];small[k]=f;}h=(Head*)b;}}
  if(h){h->n=z;h->cls=k;}}
 pthread_mutex_unlock(&hm);if(!h){logf_("out of memory (%zu bytes)",n);return 0;}h->magic=MAGIC;return h+1;}
void lo_free(void*p){if(!p)return;Head*h=(Head*)p-1;if((unsigned long)p<HEAP||(unsigned long)p>=HEAP_END||h->magic!=MAGIC){logf_("bad free of %p",p);return;}
 pthread_mutex_lock(&hm);h->magic=0;if(h->cls==~0u)unpages(h,h->n+sizeof*h);else{int k=h->cls;Free*f=(Free*)h;f->next=small[k];small[k]=f;}pthread_mutex_unlock(&hm);}
void*lo_calloc(size_t a,size_t b){if(b&&a>(size_t)-1/b)return 0;void*p=lo_malloc(a*b);if(p)memset(p,0,a*b);return p;}
void*lo_realloc(void*p,size_t n){if(!p)return lo_malloc(n);if(!n){lo_free(p);return 0;}Head*h=(Head*)p-1;if(h->magic!=MAGIC)return 0;if(n<=h->n&&(n>=h->n/2||h->n<=256))return p;void*q=lo_malloc(n);if(q){memcpy(q,p,n<h->n?n:h->n);lo_free(p);}return q;}
char*lo_strdup(const char*s){size_t n=strlen(s)+1;char*p=lo_malloc(n);if(p)memcpy(p,s,n);return p;}
/* ---- threads: stacks come from the low memory, and are kept for the next thread */
typedef struct Stk{void*p;size_t n;pthread_t t;int busy;struct Stk*next;}Stk;static Stk*stks;static pthread_mutex_t sm=PTHREAD_MUTEX_INITIALIZER;
typedef struct{void*(*f)(void*);void*a;Stk*s;}Start;static __thread Stk*mine;
static void done(void*s){__atomic_store_n(&((Stk*)s)->busy,2,__ATOMIC_RELEASE);}
static pthread_key_t sk;static pthread_once_t so=PTHREAD_ONCE_INIT;static void mk(void){pthread_key_create(&sk,done);}
static void*entry(void*x){Start s=*(Start*)x;free(x);mine=s.s;pthread_setspecific(sk,s.s);return s.f(s.a);}
static int spawn(void*(*f)(void*),void*a,size_t n){pthread_once(&so,mk);n=(n+PG-1)&~(PG-1);if(n<1<<20)n=1<<20;pthread_mutex_lock(&sm);Stk*s;
 for(s=stks;s;s=s->next)if(s->n>=n&&__atomic_load_n(&s->busy,__ATOMIC_ACQUIRE)==2){pthread_join(s->t,0);break;}   /* joined: the old thread is really off it */
 if(!s){pthread_mutex_lock(&hm);void*p=pages(n);pthread_mutex_unlock(&hm);if(!p){pthread_mutex_unlock(&sm);return 0;}s=calloc(1,sizeof*s);s->p=p;s->n=n;s->next=stks;stks=s;}
 s->busy=1;Start*st=malloc(sizeof*st);st->f=f;st->a=a;st->s=s;pthread_attr_t at;pthread_attr_init(&at);pthread_attr_setstack(&at,s->p,s->n);int e=pthread_create(&s->t,&at,entry,st);pthread_attr_destroy(&at);if(e){s->busy=0;free(st);}pthread_mutex_unlock(&sm);
 if(e)logf_("thread failed: %s",strerror(e));return !e;}
#endif
typedef struct{DWORD(*d)(void*);unsigned(*u)(void*);void*a;}Tr;static void*tramp(void*x){Tr t=*(Tr*)x;free(x);if(t.d)t.d(t.a);else t.u(t.a);return 0;}
static unsigned ids;static __thread unsigned my_id;DWORD GetCurrentThreadId(void){if(!my_id)my_id=__sync_add_and_fetch(&ids,1)+1000;return my_id;}
HANDLE CreateThread(void*s,size_t n,DWORD(*f)(void*),void*a,DWORD g,DWORD*id){Tr*t=malloc(sizeof*t);*t=(Tr){f,0,a};return spawn(tramp,t,n)?(HANDLE)1:0;}
HANDLE _beginthreadex(void*s,unsigned n,unsigned(*f)(void*),void*a,unsigned g,unsigned*id){Tr*t=malloc(sizeof*t);*t=(Tr){0,f,a};*id=__sync_add_and_fetch(&ids,1)+1000;return spawn(tramp,t,n)?(HANDLE)1:0;}
void _endthreadex(unsigned r){pthread_exit(0);}
void InitializeCriticalSection(CRITICAL_SECTION*m){pthread_mutexattr_t a;pthread_mutexattr_init(&a);pthread_mutexattr_settype(&a,PTHREAD_MUTEX_RECURSIVE);pthread_mutex_init(m,&a);pthread_mutexattr_destroy(&a);}
/* macOS has no unnamed semaphores */
typedef struct{pthread_mutex_t m;pthread_cond_t c;LONG n;}Sem;
HANDLE CreateSemaphoreA(void*x,LONG n,LONG mx,const char*nm){Sem*s=lo_malloc(sizeof*s);pthread_mutex_init(&s->m,0);pthread_cond_init(&s->c,0);s->n=n;return s;}
BOOL ReleaseSemaphore(HANDLE h,LONG k,LONG*o){Sem*s=h;pthread_mutex_lock(&s->m);s->n+=k;pthread_cond_signal(&s->c);pthread_mutex_unlock(&s->m);return 1;}
DWORD WaitForSingleObject(HANDLE h,DWORD ms){Sem*s=h;pthread_mutex_lock(&s->m);while(s->n<=0)pthread_cond_wait(&s->c,&s->m);s->n--;pthread_mutex_unlock(&s->m);return 0;}
void close_semaphore(HANDLE h){Sem*s=h;pthread_mutex_destroy(&s->m);pthread_cond_destroy(&s->c);lo_free(s);}
/* ---- time */
#ifdef __APPLE__
#include <mach/mach_time.h>
static int64_t ns(void){static mach_timebase_info_data_t b;if(!b.denom)mach_timebase_info(&b);uint64_t t=mach_absolute_time();return(int64_t)(t/b.denom*b.numer+t%b.denom*b.numer/b.denom);}
#else
static int64_t ns(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000000ll+t.tv_nsec;}
#endif
BOOL QueryPerformanceCounter(LARGE_INTEGER*q){q->QuadPart=ns();return 1;}BOOL QueryPerformanceFrequency(LARGE_INTEGER*q){q->QuadPart=1000000000;return 1;}
DWORD GetTickCount(void){return(DWORD)(ns()/1000000);}void Sleep(DWORD ms){if(!ms){sched_yield();return;}struct timespec t={ms/1000,ms%1000*1000000l};while(nanosleep(&t,&t)&&errno==EINTR);}
void GetSystemTimePreciseAsFileTime(FILETIME*f){struct timeval t;gettimeofday(&t,0);uint64_t v=(t.tv_sec*1000000ull+t.tv_usec+11644473600000000ull)*10;f->dwLowDateTime=(DWORD)v;f->dwHighDateTime=v>>32;}
void GetLocalTime(SYSTEMTIME*s){time_t t=time(0);struct tm m;localtime_r(&t,&m);*s=(SYSTEMTIME){m.tm_year+1900,m.tm_mon+1,m.tm_mday,m.tm_hour,m.tm_min,m.tm_sec};}
/* ---- text and files. Strict UTF-8, independent of the locale */
int MultiByteToWideChar(int cp,DWORD fl,const char*s,int n,wchar_t*o,int max){const unsigned char*p=(const void*)s;int k=0,z=n<0;size_t len=z?strlen(s):(size_t)n,i=0;
 while(i<len){unsigned c=p[i],v,m;if(c<0x80)v=c,m=1;else if(c>=0xc2&&c<0xe0)v=c&31,m=2;else if(c>=0xe0&&c<0xf0)v=c&15,m=3;else if(c>=0xf0&&c<0xf5)v=c&7,m=4;else m=0;
  if(m>1){if(i+m>len)m=0;for(unsigned j=1;j<m;j++){if((p[i+j]&0xc0)!=0x80){m=0;break;}v=v<<6|(p[i+j]&63);}if((m==3&&(v<0x800||(v>=0xd800&&v<0xe000)))||(m==4&&(v<0x10000||v>0x10ffff)))m=0;}
  if(!m){if(fl&MB_ERR_INVALID_CHARS)return 0;v=0xfffd;m=1;}i+=m;if(max){if(k>=max)return 0;o[k]=v;}k++;}
 if(z){if(max){if(k>=max)return 0;o[k]=0;}k++;}return k;}
int WideCharToMultiByte(int cp,DWORD fl,const wchar_t*s,int n,char*o,int max,void*a,void*b){int k=0;for(int i=0;n<0||i<n;i++){unsigned v=s[i];char t[4];int m;if(v<0x80)t[0]=v,m=1;else if(v<0x800)t[0]=0xc0|v>>6,t[1]=0x80|(v&63),m=2;else if(v<0x10000)t[0]=0xe0|v>>12,t[1]=0x80|(v>>6&63),t[2]=0x80|(v&63),m=3;else t[0]=0xf0|v>>18,t[1]=0x80|(v>>12&63),t[2]=0x80|(v>>6&63),t[3]=0x80|(v&63),m=4;
  if(max){if(k+m>max)return 0;memcpy(o+k,t,m);}k+=m;if(n<0&&!v)break;}return k;}
#define U(w,b) char b[4096];WideCharToMultiByte(CP_UTF8,0,w,-1,b,sizeof b,0,0)
FILE*_wfopen(const wchar_t*p,const wchar_t*m){U(p,a);char k[16];WideCharToMultiByte(CP_UTF8,0,m,-1,k,16,0,0);return fopen(a,k);}
int _wremove(const wchar_t*p){U(p,a);return remove(a);}BOOL CreateDirectoryW(const wchar_t*p,void*x){U(p,a);return!mkdir(a,0755);}BOOL RemoveDirectoryW(const wchar_t*p){U(p,a);return!rmdir(a);}
DWORD GetFileAttributesW(const wchar_t*p){U(p,a);struct stat s;return stat(a,&s)?INVALID_FILE_ATTRIBUTES:S_ISDIR(s.st_mode)?16:128;}
BOOL MoveFileExW(const wchar_t*p,const wchar_t*q,DWORD f){U(p,a);U(q,b);return!rename(a,b);}
BOOL CopyFileW(const wchar_t*p,const wchar_t*q,BOOL fail){U(p,a);U(q,b);FILE*f=fopen(a,"rb"),*g=f?fopen(b,"wb"):0;int ok=f&&g;char t[65536];size_t n;while(ok&&(n=fread(t,1,sizeof t,f))>0)if(fwrite(t,1,n,g)!=n)ok=0;if(f&&ferror(f))ok=0;if(f)fclose(f);if(g&&fclose(g))ok=0;return ok;}
/* ---- .ini files */
static int ini_line(const char*l,char*sec,char*key,char*val){while(*l==' '||*l=='\t')l++;size_t n=strcspn(l,"\r\n");while(n&&(l[n-1]==' '||l[n-1]=='\t'))n--;if(!n||*l==';')return 0;
 if(*l=='['){const char*e=memchr(l,']',n);if(!e||e-l>60)return 0;memcpy(sec,l+1,e-l-1);sec[e-l-1]=0;return 1;}const char*q=memchr(l,'=',n);if(!q||q-l>60)return 0;size_t k=q-l,m=n-k-1;memcpy(key,l,k);while(k&&key[k-1]==' ')k--;key[k]=0;q++;while(m&&*q==' ')q++,m--;if(m>250)m=250;memcpy(val,q,m);val[m]=0;return 2;}
DWORD GetPrivateProfileStringW(const wchar_t*s,const wchar_t*k,const wchar_t*d,wchar_t*o,DWORD n,const wchar_t*p){U(s,a);U(k,b);U(p,f);char ln[512],sec[64]="",key[64],val[256];int hit=0;FILE*h=fopen(f,"rb");while(h&&!hit&&fgets(ln,sizeof ln,h))if(ini_line(ln,sec,key,val)==2&&!strcasecmp(sec,a)&&!strcasecmp(key,b))hit=1;if(h)fclose(h);
 if(hit){if(!MultiByteToWideChar(CP_UTF8,0,val,-1,o,n))*o=0;}else{wcsncpy(o,d,n-1);o[n-1]=0;}return wcslen(o);}
UINT GetPrivateProfileIntW(const wchar_t*s,const wchar_t*k,int d,const wchar_t*p){wchar_t w[64];GetPrivateProfileStringW(s,k,L"",w,64,p);return*w?(UINT)wcstol(w,0,10):(UINT)d;}
BOOL WritePrivateProfileStringW(const wchar_t*s,const wchar_t*k,const wchar_t*v,const wchar_t*p){U(s,a);U(k,b);U(v,c);U(p,f);char t[4200],ln[512],sec[64]="",key[64],val[256];snprintf(t,sizeof t,"%s.tmp",f);FILE*h=fopen(f,"rb"),*g=fopen(t,"wb");if(!g){if(h)fclose(h);return 0;}int done=0,in=0;
 while(h&&fgets(ln,sizeof ln,h)){int r=ini_line(ln,sec,key,val);if(r==1){if(in&&!done){fprintf(g,"%s=%s\n",b,c);done=1;}in=!strcasecmp(sec,a);}else if(r==2&&in&&!strcasecmp(key,b)){if(!done)fprintf(g,"%s=%s\n",b,c);done=1;continue;}fputs(ln,g);if(!strchr(ln,'\n'))fputc('\n',g);}
 if(h)fclose(h);if(!done){if(!in)fprintf(g,"[%s]\n",a);fprintf(g,"%s=%s\n",b,c);}int ok=!ferror(g);if(fclose(g))ok=0;if(!ok||rename(t,f)){remove(t);return 0;}return 1;}
/* ---- messages. Which keys are down follows the messages as they are taken, like on Windows */
#define NQ 1024
static MSG q[NQ];static unsigned qr,qw;static pthread_mutex_t qm=PTHREAD_MUTEX_INITIALIZER;static unsigned char down[256];
BOOL PostMessageW(HWND h,UINT m,WPARAM w,LPARAM l){pthread_mutex_lock(&qm);int ok=1;if(m==WM_MOUSEMOVE&&qw!=qr&&q[(qw-1)%NQ].message==m)q[(qw-1)%NQ]=(MSG){m,w,l};else if(qw-qr<NQ)q[qw++%NQ]=(MSG){m,w,l};else ok=0;pthread_mutex_unlock(&qm);return ok;}
BOOL PeekMessageW(MSG*o,HWND h,UINT a,UINT b,UINT f){pthread_mutex_lock(&qm);int ok=qr!=qw;if(ok)*o=q[qr++%NQ];pthread_mutex_unlock(&qm);if(!ok)return 0;
 if(o->message==WM_KEYDOWN||o->message==WM_SYSKEYDOWN)down[o->wParam&255]=1;if(o->message==WM_KEYUP||o->message==WM_SYSKEYUP)down[o->wParam&255]=0;if(o->message==WM_ACTIVATE&&!LOWORD(o->wParam))memset(down,0,sizeof down);return 1;}
short GetKeyState(int k){return down[k&255]?-32768:0;}
#ifndef __EMSCRIPTEN__   /* web.c has its own */
/* ---- start */
void game_main(void);static DWORD game(void*x){game_main();return 0;}extern char exe_dir[1024],save_dir[1024];
static void crash(int s,siginfo_t*i,void*u){extern const char*where(void);unsigned long pc=0;
#if defined __APPLE__&&defined __x86_64__
 pc=((ucontext_t*)u)->uc_mcontext->__ss.__rip;
#endif
 signal(s,SIG_DFL);fatal("Signal %d at %lx accessing %p (near %s)",s,pc,i->si_addr,where());}
void game_start(const char*d,const char*s){snprintf(exe_dir,1024,"%s",d);snprintf(save_dir,1024,"%s",s);mkdir(save_dir,0755);signal(SIGPIPE,SIG_IGN);setlocale(LC_ALL,"C");
 struct sigaction a;memset(&a,0,sizeof a);a.sa_sigaction=crash;a.sa_flags=SA_SIGINFO;sigemptyset(&a.sa_mask);sigaction(SIGSEGV,&a,0);sigaction(SIGBUS,&a,0);sigaction(SIGILL,&a,0);sigaction(SIGFPE,&a,0);
 if(!CreateThread(0,16<<20,game,0,0,0))fatal("Could not start");}
#endif
