/* bionic libc / libm / pthread / zlib / socket emulation */
#include "rt.h"
#include "tables.h"
#include "../gen/funcs.h"
#ifdef _WIN32
#include <process.h>
#endif
#include <time.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <io.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <poll.h>
#include <dlfcn.h>
#include <zlib.h>
#endif
#include <fcntl.h>
#include <ctype.h>
__thread CPU*cur; char exe_dir[1024],save_dir[1024];
static FILE*logfp; static CRITICAL_SECTION logcs;
void logf_(const char*fmt,...){va_list a;va_start(a,fmt);char b[2048];__mingw_vsnprintf(b,sizeof b,fmt,a);va_end(a);
 static int init;if(!init){init=1;InitializeCriticalSection(&logcs);char p[1100];snprintf(p,sizeof p,"%s" SEP "log.txt",save_dir);logfp=u8open(p,"wb");}
 EnterCriticalSection(&logcs);if(logfp){fprintf(logfp,"%s\n",b);fflush(logfp);}fprintf(stderr,"%s\n",b);fflush(stderr);LeaveCriticalSection(&logcs);}
volatile LONG crashed;
/* the registers and the game functions on the stack, into the log */
void log_calls(void){CPU*c=cur;if(c){LOG("pc~%08x lr=%08x sp=%08x r0=%08x r1=%08x r2=%08x r3=%08x r4=%08x r5=%08x",0,c->r[14],c->r[13],c->r[0],c->r[1],c->r[2],c->r[3],c->r[4],c->r[5]);
  int n=0;for(u32 p=c->r[13];p<(u32)c->stack&&n<24;p+=4){u32 v=M32(p);if((v&1)&&v>=mods[0].base+mods[0].text&&v<mods[0].base+mods[0].text+mods[0].textsz){LOG("  stack %08x %s",v,sym_at(v));n++;}}}}
void fatal(const char*fmt,...){if(InterlockedExchange(&crashed,1))for(;;)Sleep(1000); /* report only the first failure */
 va_list a;va_start(a,fmt);char b[2048];static char b2[4096];__mingw_vsnprintf(b,sizeof b,fmt,a);va_end(a);LOG("FATAL: %s",b);
 log_calls();
 {char p[1100],q[1100];snprintf(p,sizeof p,"%s" SEP "log.txt",save_dir);snprintf(q,sizeof q,"%s" SEP "crash.txt",save_dir);FILE*i=u8open(p,"rb"),*o=i?u8open(q,"wb"):0;   /* log.txt starts anew with the game: a copy stays */
  if(o){size_t n;while((n=fread(b2,1,sizeof b2,i)))fwrite(b2,1,n,o);fclose(o);}if(i)fclose(i);}

 if(!getenv("AF_NOBOX")){extern char bad_asset[];snprintf(b2,sizeof b2,"%s",b);
  if(bad_asset[0])snprintf(b2+strlen(b2),sizeof b2-strlen(b2),"\n\nThe game's file assets" SEP "%s is missing or damaged. Install the game again: extract the whole zip or copy the whole app. Your save is kept.",bad_asset);
#ifdef _WIN32
  snprintf(b2+strlen(b2),sizeof b2-strlen(b2),"\n\nThe details are in %%LOCALAPPDATA%%\\AlterFiveGDPS\\crash.txt");
  MessageBoxA(0,b2,"AlterFive GDPS - crash",MB_ICONERROR);
#else
  plat_box("AlterFive GDPS - crash",b2);
#endif
 }

 TerminateProcess(GetCurrentProcess(),3);}
/* per-thread buffers the game gets pointers to; thread-local storage itself may be out of its reach */
typedef struct{u32 err,tm[4][12];char msg[200];int i;}Low;static __thread Low*lowp;static Low*low(void){if(!lowp)lowp=calloc(1,sizeof*lowp);return lowp;}
/* ---- loader & dispatch */
static void(**ftab[2])(CPU*);
#define NDATA 7
static u8 sF[3*84];static u8 ctype_tab[257];static const u8*ctype_p=ctype_tab;static s16 lo_tab[257],up_tab[257];static const s16*lo_p=lo_tab,*up_p=up_tab;
static u32 guard=0x5afe57ac,optarg_,optind_=1;
static const struct{const char*n;void*p;}datasyms[NDATA]={{"__sF",sF},{"_ctype_",&ctype_p},{"_tolower_tab_",&lo_p},{"_toupper_tab_",&up_p},{"__stack_chk_guard",&guard},{"optarg",&optarg_},{"optind",&optind_}};
H(__sF){}H(_ctype_){}H(_tolower_tab_){}H(_toupper_tab_){}H(__stack_chk_guard){}H(optarg){}H(optind){}
static u32 hle_addr(u32 id){for(int i=0;i<NDATA;i++)if(!strcmp(hle_table[id].name,datasyms[i].n))return(u32)datasyms[i].p;return HLE_BASE+id*4;}
typedef struct{u32 a;const char*n;}Sym;static Sym*syms;static int nsyms;
static int symcmp(const void*a,const void*b){u32 x=((Sym*)a)->a,y=((Sym*)b)->a;return x<y?-1:x>y;}
const char*sym_at(u32 a){static __thread char b[300];int l=0,h=nsyms;while(l<h){int m=(l+h)/2;if(syms[m].a<=a)l=m+1;else h=m;}if(!l)return"?";snprintf(b,sizeof b,"%s+0x%x",syms[l-1].n,a-syms[l-1].a);return b;}
/* The translated code needs the libraries at fixed addresses. This array makes 0x50000000-0x51000000 part of the exe's own image
   (linked at 0x4e000000 without ASLR, see build.sh), so no DLL, heap or stack can be there first. */
#ifdef _WIN32
static u8 region[0x3000000];
#elif defined __EMSCRIPTEN__
#define region ((u8*)AF_BASE)   /* kept free by GLOBAL_BASE, see build-web.sh */
#else
#define region ((u8*)0x50000000)   /* set aside by lo_init */
#endif
void load_modules(void){
 for(int i=0;i<257;i++){int ch=i-1;u8 f=0;if(i&&ch<128){if(isupper(ch))f|=1;if(islower(ch))f|=2;if(isdigit(ch))f|=4;if(isspace(ch))f|=8;if(ispunct(ch))f|=16;if(iscntrl(ch))f|=32;if(isxdigit(ch)&&!isdigit(ch))f|=64;if(ch==' ')f|=0x80;}
  ctype_tab[i]=f;lo_tab[i]=i?(ch<128?tolower(ch):ch):-1;up_tab[i]=i?(ch<128?toupper(ch):ch):-1;}
 for(int k=0;k<mod_count;k++){const Mod*m=&mods[k];
  u8*b=(u8*)m->base;
  if(b<region||b+m->size>region+0x3000000)fatal("Could not reserve memory at %08x for %s",m->base,m->name);
  char p[1200];snprintf(p,sizeof p,"%s" SEP "data" SEP "%s",exe_dir,m->name);FILE*f=u8open(p,"rb");if(!f)fatal("Missing file: data" SEP "%s\n\nExtract the whole zip first (right-click it, Extract All) and start the game from the extracted folder.",m->name);
  for(int i=0;i<m->nseg;i++){fseek(f,m->seg[i].off,SEEK_SET);fread(b+m->seg[i].va,1,m->seg[i].size,f);}fclose(f);
  for(int i=0;i<m->nrr;i++)M32(m->base+m->rr[i])+=m->base;
  for(int i=0;i<m->nrel;i++){const Reloc*r=&m->rel[i];u32 a=m->base+r->off;u32 v=r->kind&1?r->val:hle_addr(r->val);M32(a)=r->kind>=3?M32(a)+v:v;}
  ftab[k]=calloc(m->size/2+8,sizeof*ftab[k]);}
 for(int i=0;i<patch_count;i++)M16(patches[i].addr)=patches[i].val;
 for(int i=0;i<func_count;i++){u32 a=func_table[i].addr;int k=a>=mods[1].base;ftab[k][(a-mods[k].base)/2]=func_table[i].fn;}
 /* dynsym for crash logs: symtab at known header position */
 u32 b=mods[0].base,sym=0,str=0,hash=0;u32 ph=b+M32(b+28);int n=M16(b+44);for(int i=0;i<n;i++)if(M32(ph+32*i)==2)for(u32 d=b+M32(ph+32*i+8);M32(d);d+=8){u32 t=M32(d),v=b+M32(d+4);if(t==6)sym=v;if(t==5)str=v;if(t==4)hash=v;}
 n=M32(hash+4);syms=malloc(n*sizeof*syms);for(int i=0;i<n;i++)if(M16(sym+16*i+14)&&(M8(sym+16*i+12)&15)==2){syms[nsyms].a=b+(M32(sym+16*i+4)&~1);syms[nsyms++].n=(char*)str+M32(sym+16*i);}qsort(syms,nsyms,sizeof*syms,symcmp);
 logf_("modules loaded");}
void run_init(void){for(int k=mod_count-1;k>=0;k--){if(k==1)continue;for(int i=0;i<mods[k].ninit;i++){u32 f=M32(mods[k].base+mods[k].init+4*i);if(f&&f!=0xffffffff)guest(f,0);}}
 /* the extension is only needed for its string tables; run its static init too */
 for(int i=0;i<mods[1].ninit;i++){u32 f=M32(mods[1].base+mods[1].init+4*i);if(f&&f!=0xffffffff)guest(f,0);}}
void call_ind(CPU*c,u32 a){
 for(int k=0;k<2;k++){u32 o=(a&~1u)-mods[k].base;if(o<mods[k].size){void(*f)(CPU*)=ftab[k][o/2];if(f){f(c);return;}fatal("Untranslated code at %08x (%s)",a,sym_at(a));}}
 if(a>=HLE_BASE&&a<HLE_BASE+4*hle_count){hle_table[(a-HLE_BASE)/4].fn(c);return;}
 switch(a&~1u){
 case 0xffff0fc0:c->r[0]=InterlockedCompareExchange((LONG*)c->r[2],c->r[1],c->r[0])!=(LONG)c->r[0];return;
 case 0xffff0fa0:MemoryBarrier();return;
 case 0xffff0fe0:c->r[0]=(u32)c->tls;return;}
 extern int host_cb(CPU*c,u32 a);if(host_cb(c,a))return;            /* buttons of the port's own */
 extern int jni_dispatch(CPU*c,u32 a);if(jni_dispatch(c,a))return;
 fatal("Bad jump to %08x from %s",a,sym_at(c->r[14]));}
/* v1.4's own code sometimes returns past its call (skipping code it replaces) or for the function that called it:
   unwind to the frame that has that address as a resume point, like a longjmp */
static int is_entry(u32 a){for(int k=0;k<2;k++){u32 o=(a&~1u)-mods[k].base;if(o<mods[k].size)return ftab[k][o/2]!=0;}return 0;}
int cave_ret(CPU*c,u32 t){u32 a=t&~1u;int lo=0,hi=resume_count-1,hit=0;
 while(lo<=hi){int m=(lo+hi)/2;if(resume_pts[m]==a){hit=1;break;}if(resume_pts[m]<a)lo=m+1;else hi=m-1;}
 /* not a known resume point: a function's start is a tail call; anything else (a caller's return address, or the
    port's own code: 0xfffffff0) is returned to by unwinding, each call site checking its own return address */
 if(!hit&&is_entry(a))return 0;
 for(int i=0;i<15;i++)c->rr[i]=c->r[i];c->rr[15]=t;c->resume_pc=a;c->resume_sp=c->r[13];c->unw=1;return 1;}
void bad_insn(CPU*c,u32 a){fatal("Undefined instruction at %08x (%s)",a,sym_at(a));}
void bad_stack(CPU*c,u32 w,u32 a){fatal("Unbalanced stack (%d) after call returning to %08x (%s)",(int)(c->r[13]-w),a,sym_at(a));}
CPU*new_cpu(u32 sz){CPU*c=calloc(1,sizeof*c);u8*s=VirtualAlloc(0,sz,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);c->stack=s+sz-64;c->r[13]=(u32)c->stack&~7u;c->tid=GetCurrentThreadId();return c;}
u32 guest(u32 a,int n,...){CPU*c=cur;u32 sp=c->r[13],lr=c->r[14];va_list v;va_start(v,n);u32 x[12];for(int i=0;i<n;i++)x[i]=va_arg(v,u32);va_end(v);
 if(n>4){c->r[13]=(c->r[13]-4*(n-4))&~7u;for(int i=4;i<n;i++)M32(c->r[13]+4*(i-4))=x[i];}for(int i=0;i<n&&i<4;i++)c->r[i]=x[i];
 c->r[14]=c->tl=0xfffffff1;call_ind(c,a);if(c->unw&&c->resume_pc==0xfffffff0u)resume(c);   /* v1.4 code returned for a function the port called */
 if(c->unw)fatal("Uncaught exception / longjmp to %08x (%s)",c->resume_pc,sym_at(c->resume_pc));c->r[13]=sp;c->r[14]=lr;return c->r[0];}
void restore_core(CPU*c){u32 p=c->r[0];for(int i=0;i<16;i++)c->rr[i]=M32(p+4*i);c->resume_pc=c->rr[15]&~1u;c->resume_sp=c->rr[13];c->unw=1;}
H(setjmp){u32 b=A(0);for(int i=4;i<15;i++)M32(b+4*i)=c->r[i];RET(0);}
H(sigsetjmp){h_setjmp(c);}
H(longjmp){u32 b=A(0),v=A(1);for(int i=4;i<15;i++)c->rr[i]=M32(b+4*i);c->rr[0]=v?v:1;c->resume_pc=c->rr[14]&~1u;c->resume_sp=c->rr[13];c->unw=1;}
H(__gnu_Unwind_Find_exidx){u32 pc=A(0),n=A(1);for(int k=0;k<2;k++)if(pc-mods[k].base<mods[k].size){M32(n)=mods[k].nexidx;RET(mods[k].base+mods[k].exidx);return;}RET(0);}
/* ---- formatted output */
typedef struct{u32*regs;u32 ap;int i;CPU*c;}Args;
static u32 aw(Args*a){if(a->c){int i=a->i++;CPU*c=a->c;return A(i);}u32 v=M32(a->ap);a->ap+=4;return v;}
static u64 aq(Args*a){if(a->c)a->i=(a->i+1)&~1;else a->ap=(a->ap+7)&~7u;u32 l=aw(a);return l|(u64)aw(a)<<32;}
static int dofmt(char*out,u32 cap,const char*f,Args*a){u32 n=0;
#define PUT(ch) do{if(n+1<cap)out[n]=(ch);n++;}while(0)
 while(*f){if(*f!='%'){PUT(*f);f++;continue;}const char*s=f++;if(*f=='%'){PUT('%');f++;continue;}
  char sp[64];int k=0;sp[k++]='%';int ll=0,prec=-1;
  while(*f&&strchr("-+ #0",*f)&&k<20)sp[k++]=*f++;
  if(*f=='*'){k+=sprintf(sp+k,"%d",(int)aw(a));f++;}else while(isdigit((u8)*f)&&k<30)sp[k++]=*f++;
  if(*f=='.'){sp[k++]=*f++;if(*f=='*'){prec=aw(a);f++;}else{prec=0;while(isdigit((u8)*f))prec=prec*10+*f++-'0';}if(prec>=0)k+=sprintf(sp+k,"%d",prec);else k--;}
  while(*f&&strchr("hlLqjzt",*f)){if(*f=='l')ll++;else if(*f=='h'){sp[k++]='h';}else if(*f=='q'||*f=='j')ll=2;f++;}
  char b[512],*r=b;int len=0;char cv=*f?*f++:0;
  switch(cv){
  case'd':case'i':case'u':case'x':case'X':case'o':if(ll>=2){sp[k++]='l';sp[k++]='l';sp[k++]=cv;sp[k]=0;len=__mingw_snprintf(b,sizeof b,sp,aq(a));}else{sp[k++]=cv;sp[k]=0;len=__mingw_snprintf(b,sizeof b,sp,aw(a));}break;
  case'f':case'F':case'e':case'E':case'g':case'G':case'a':{u64 q=aq(a);double d;memcpy(&d,&q,8);sp[k++]=cv;sp[k]=0;len=__mingw_snprintf(b,sizeof b,sp,d);break;}
  case'c':sp[k++]='c';sp[k]=0;len=__mingw_snprintf(b,sizeof b,sp,aw(a));break;
  case'p':len=sprintf(b,"0x%x",aw(a));break;
  case's':{char*p=(char*)aw(a);if(!p)p="(null)";sp[k++]='s';sp[k]=0;len=__mingw_snprintf(0,0,sp,p);if(len>=(int)sizeof b)r=malloc(len+1);__mingw_snprintf(r,len+1,sp,p);break;}
  case'n':M32(aw(a))=n;break;
  default:while(s<f){PUT(*s);s++;}}
  for(int i=0;i<len;i++)PUT(r[i]);if(r!=b)free(r);}
 if(cap)out[n<cap?n:cap-1]=0;return n;}
static char*afmt(const char*f,Args*a,int*len){Args b=*a;int n=dofmt(0,0,f,&b);char*p=malloc(n+1);dofmt(p,n+1,f,a);*len=n;return p;}
static FILE*gf(u32 p);
H(sprintf){Args a={.c=c,.i=2};RET(dofmt(S(0),0x7fffffff,S(1),&a));}
H(snprintf){Args a={.c=c,.i=3};RET(dofmt(S(0),A(1),S(2),&a));}
H(vsprintf){Args a={.ap=A(2)};RET(dofmt(S(0),0x7fffffff,S(1),&a));}
H(vsnprintf){Args a={.ap=A(3)};RET(dofmt(S(0),A(1),S(2),&a));}
static void fout(CPU*c,FILE*f,const char*fm,Args*a){int n;char*s=afmt(fm,a,&n);if(f==stdout||f==stderr)LOG("[out] %s",s);else fwrite(s,1,n,f);free(s);RET(n);}
H(printf){Args a={.c=c,.i=1};fout(c,stdout,S(0),&a);}
H(fprintf){Args a={.c=c,.i=2};fout(c,gf(A(0)),S(1),&a);}
H(vfprintf){Args a={.ap=A(2)};fout(c,gf(A(0)),S(1),&a);}
/* the game logs the player's ID ("PlayerID: ..., PlayerUID: ..."), which is as good as a password: players send their log.txt around */
static void game_log(const char*tag,const char*s){int id=strncmp(s,"PlayerID: ",10)==0;LOG("[%s] %s",tag,id?"PlayerID: (hidden)":s);}
H(__android_log_print){Args a={.c=c,.i=3};int n;char*s=afmt(S(2),&a,&n);game_log(S(1),s);free(s);RET(0);}
H(__android_log_vprint){Args a={.ap=A(3)};int n;char*s=afmt(S(2),&a,&n);game_log(S(1),s);free(s);RET(0);}
#ifndef _WIN32
/* the game's long has 4 bytes: drop single l's from whole numbers, and hand the pointers over one by one */
H(sscanf){char f[512];const char*s=S(1);int k=0;while(*s&&k<505){f[k++]=*s;if(*s++!='%')continue;if(*s=='%'){f[k++]=*s++;continue;}while(*s=='*'||isdigit((u8)*s))f[k++]=*s++;int l=0;while(*s=='l')l++,s++;if(*s=='q'||*s=='L')l=2,s++;
  if(l&&strchr("diouxXn",*s)){if(l>1)f[k++]='l',f[k++]='l';}else if(l)f[k++]='l';if(*s=='['){f[k++]=*s++;if(*s=='^')f[k++]=*s++;if(*s==']')f[k++]=*s++;while(*s&&*s!=']'&&k<505)f[k++]=*s++;}}f[k]=0;
 void*v[20];for(int i=0;i<20;i++)v[i]=P(i+2);RET(sscanf(S(0),f,v[0],v[1],v[2],v[3],v[4],v[5],v[6],v[7],v[8],v[9],v[10],v[11],v[12],v[13],v[14],v[15],v[16],v[17],v[18],v[19]));}
#else
H(sscanf){u32 v[20];for(int i=0;i<20;i++)v[i]=A(i+2);RET(__mingw_vsscanf(S(0),S(1),(va_list)v));}
#endif
/* ---- errno: guest numbers */
#define gerr (low()->err)
H(__errno){RET((uptr)&gerr);}
static int errmap(int e){switch(e){case 10035:return 11;case 10036:return 115;case 10037:return 114;case 10056:return 106;case 10061:return 111;case 10060:return 110;case 10054:return 104;case 10057:return 107;case 10051:return 101;case 10065:return 113;case 10004:return 4;case 10048:return 98;default:return e>10000?5:e;}}
/* ---- memory / string */
H(malloc){RET(malloc(A(0)));}H(calloc){RET(calloc(A(0),A(1)));}H(realloc){RET(realloc(P(0),A(1)));}H(free){free(P(0));}
H(memcpy){memmove(P(0),P(1),A(2));}H(memmove){memmove(P(0),P(1),A(2));}H(memset){memset(P(0),A(1),A(2));}
H(__aeabi_memcpy){h_memcpy(c);}H(__aeabi_memcpy4){h_memcpy(c);}H(__aeabi_memmove){h_memcpy(c);}H(__aeabi_memmove4){h_memcpy(c);}H(__aeabi_memclr){memset(P(0),0,A(1));}H(__aeabi_memset){memset(P(0),A(2),A(1));}
H(memcmp){RET(memcmp(P(0),P(1),A(2)));}H(memchr){RET(memchr(P(0),A(1),A(2)));}
H(memrchr){u8*p=P(0);u32 r=0;for(u32 n=A(2);n--;)if(p[n]==(u8)A(1)){r=(u32)(p+n);break;}RET(r);}
H(strcmp){RET(strcmp(S(0),S(1)));}H(strcoll){RET(strcmp(S(0),S(1)));}H(strncmp){RET(strncmp(S(0),S(1),A(2)));}H(strcasecmp){RET(_stricmp(S(0),S(1)));}H(strncasecmp){RET(_strnicmp(S(0),S(1),A(2)));}
H(strcpy){strcpy(S(0),S(1));}H(strncpy){strncpy(S(0),S(1),A(2));}H(strcat){strcat(S(0),S(1));}
H(strlcat){char*d=S(0);u32 n=A(2),l=strnlen(d,n),s=strlen(S(1));if(l<n){u32 k=n-l-1<s?n-l-1:s;memcpy(d+l,S(1),k);d[l+k]=0;}RET(l+s);}
H(strlen){RET(strlen(S(0)));}H(strchr){RET(strchr(S(0),A(1)));}H(strrchr){RET(strrchr(S(0),A(1)));}H(strstr){RET(strstr(S(0),S(1)));}H(strdup){RET(_strdup(S(0)));}
static char*tokr(char*s,const char*d,char**sv){if(!s)s=*sv;if(!s)return 0;s+=strspn(s,d);if(!*s){*sv=0;return 0;}char*e=s+strcspn(s,d);if(*e){*e=0;*sv=e+1;}else*sv=0;return s;}
H(strtok){static __thread char*sv;RET(tokr(S(0),S(1),&sv));}H(strtok_r){char*sv=(char*)(uptr)M32(A(2));char*r=tokr(S(0),S(1),&sv);M32(A(2))=(u32)(uptr)sv;RET((uptr)r);}
#define END(x) char*e;x;if(A(1))M32(A(1))=(u32)(uptr)e;
static u32 tol(const char*s,char**e,int b){long long v=strtoll(s,e,b);return v>0x7fffffffll?0x7fffffff:v<-0x80000000ll?0x80000000u:(u32)v;}
static u32 toul(const char*s,char**e,int b){while(isspace((u8)*s))s++;unsigned long long v=strtoull(s,e,b);return *s=='-'?(0-v>0xffffffffull?0xffffffffu:(u32)v):v>0xffffffffull?0xffffffffu:(u32)v;}
H(strtol){END(u32 v=tol(S(0),&e,A(2)))RET(v);}H(strtoul){END(u32 v=toul(S(0),&e,A(2)))RET(v);}H(strtoll){END(u64 v=strtoll(S(0),&e,A(2)))setQ(c,0,v);}H(strtod){END(double v=__strtod(S(0),&e))setD(c,v);}H(atoi){RET(tol(S(0),0,10));}
H(strxfrm){u32 l=strlen(S(1)),n=A(2);if(n){u32 k=l<n-1?l:n-1;memcpy(S(0),S(1),k);S(0)[k]=0;}RET(l);}
H(strerror){char*m=low()->msg;snprintf(m,200,"%s",strerror(A(0)));RET((uptr)m);}H(strerror_r){strncpy(S(1),strerror(A(0)),A(2));RET(0);}
H(isxdigit){RET(isxdigit(A(0)&255));}H(basename){char*s=S(0),*r=strrchr(s,'/');RET(r?r+1:s);}
/* guest wchar_t is 4 bytes */
H(btowc){RET(A(0)<128?A(0):~0u);}H(wctob){RET(A(0)<128?A(0):~0u);}
H(mbrtowc){u32 n=A(2);char*s=S(1);if(!s){RET(0);return;}if(!n){RET(-2);return;}if(A(0))M32(A(0))=(u8)*s;RET(*s?1:0);}
H(wcrtomb){if(!A(0)){RET(1);return;}M8(A(0))=(u8)A(1);RET(1);}
H(wcslen){u32*p=P(0),n=0;while(p[n])n++;RET(n);}H(wcscoll){u32*a=P(0),*b=P(1);while(*a&&*a==*b)a++,b++;RET(*a-*b);}H(wcsxfrm){u32*d=P(0),*s=P(1),n=A(2),i=0;for(;s[i];i++)if(i+1<n)d[i]=s[i];if(n)d[i<n?i:n-1]=0;RET(i);}H(wcsftime){RET(0);}
H(wmemchr){u32*p=P(0),v=A(1),n=A(2);while(n--){if(*p==v){RET(p);return;}p++;}RET(0);}H(wmemcpy){memmove(P(0),P(1),4*A(2));}H(wmemmove){memmove(P(0),P(1),4*A(2));}H(wmemset){u32*p=P(0),v=A(1),n=A(2);while(n--)*p++=v;}
static const char*wcl[]={"","alnum","alpha","blank","cntrl","digit","graph","lower","print","punct","space","upper","xdigit"};
H(wctype){u32 r=0;for(int i=1;i<13;i++)if(!strcmp(S(0),wcl[i]))r=i;RET(r);}
H(iswctype){u32 w=A(0);int r=0;if(w<128)switch(A(1)){case 1:r=isalnum(w);break;case 2:r=isalpha(w);break;case 3:r=w==' '||w=='\t';break;case 4:r=iscntrl(w);break;case 5:r=isdigit(w);break;case 6:r=isgraph(w);break;case 7:r=islower(w);break;case 8:r=isprint(w);break;case 9:r=ispunct(w);break;case 10:r=isspace(w);break;case 11:r=isupper(w);break;case 12:r=isxdigit(w);}RET(r);}
H(towlower){u32 w=A(0);RET(w<128?tolower(w):w);}H(towupper){u32 w=A(0);RET(w<128?toupper(w):w);}
H(setlocale){RET("C");}
/* ---- sort */
static __thread u32 cmpf;static int gcmp(const void*a,const void*b){return(int)guest(cmpf,2,(u32)(uptr)a,(u32)(uptr)b);}
#ifdef _WIN32
#define sort qsort
#else
static void merge(u8*a,u8*t,u32 n,u32 z,int(*f)(const void*,const void*)){if(n<2)return;u32 h=n/2;merge(a,t,h,z,f);merge(a+h*z,t,n-h,z,f);memcpy(t,a,h*z);u32 i=0,j=h,k=0;while(i<h&&j<n)if(f(t+i*z,a+j*z)<=0)memmove(a+k++*z,t+i++*z,z);else memmove(a+k++*z,a+j++*z,z);memcpy(a+k*z,t+i*z,(h-i)*z);}
static void sort(void*a,u32 n,u32 z,int(*f)(const void*,const void*)){if(n<2)return;u8*t=malloc((size_t)n*z);merge(a,t,n,z,f);free(t);}
#endif
H(qsort){u32 o=cmpf;cmpf=A(3);sort(P(0),A(1),A(2),gcmp);cmpf=o;}H(bsearch){u32 o=cmpf;cmpf=A(4);void*r=bsearch(P(0),P(1),A(2),A(3),gcmp);cmpf=o;RET(r);}
/* ---- math */
#define D1(n) H(n){setD(c,n(getD(c,0)));}
#define D2(n) H(n){setD(c,n(getD(c,0),getD(c,2)));}
#define F1(n) H(n){RET(f2u(n(F(0))));}
D1(acos)D1(sin)D1(cos)D1(exp)D1(log)D1(ceil)D1(floor)D1(sqrt)D1(round)D2(atan2)D2(pow)D2(fmod)
F1(acosf)F1(asinf)F1(sinf)F1(cosf)F1(tanf)F1(expf)F1(ceilf)F1(floorf)F1(sqrtf)F1(roundf)
H(atan2f){RET(f2u(atan2f(F(0),F(1))));}H(powf){RET(f2u(powf(F(0),F(1))));}H(fmodf){RET(f2u(fmodf(F(0),F(1))));}
H(logf){RET(f2u((float)log(F(0))));}
H(__fpclassifyd){int k=fpclassify(getD(c,0));RET(k==FP_INFINITE?1:k==FP_NAN?2:k==FP_NORMAL?4:k==FP_SUBNORMAL?8:16);}
static u64 rseed=0x1234abcd330eull;H(srand48){rseed=(u64)A(0)<<16|0x330e;}H(lrand48){rseed=(rseed*0x5deece66dull+11)&0xffffffffffffull;RET(rseed>>17);}
#ifndef _WIN32
H(arc4random){u32 r=0;FILE*f=fopen("/dev/urandom","rb");if(f){fread(&r,4,1,f);fclose(f);}RET(r);}
#else
H(arc4random){u32 r;extern BOOLEAN NTAPI SystemFunction036(PVOID,ULONG);SystemFunction036(&r,4);RET(r);}
#endif
/* ---- time */
H(time){u32 t=(u32)time(0);if(A(0))M32(A(0))=t;RET(t);}
H(gettimeofday){FILETIME f;GetSystemTimePreciseAsFileTime(&f);u64 t=((u64)f.dwHighDateTime<<32|f.dwLowDateTime)/10-11644473600000000ull;u32 p=A(0);M32(p)=(u32)(t/1000000);M32(p+4)=(u32)(t%1000000);RET(0);}
H(clock_gettime){LARGE_INTEGER q,f;QueryPerformanceCounter(&q);QueryPerformanceFrequency(&f);u32 p=A(1);if(A(0)==0){u32 b=p;u32 t[2];c->r[0]=(u32)(uptr)t;h_gettimeofday(c);M32(b)=t[0];M32(b+4)=t[1]*1000;}else{M32(p)=(u32)(q.QuadPart/f.QuadPart);M32(p+4)=(u32)((q.QuadPart%f.QuadPart)*1000000000ll/f.QuadPart);}RET(0);}
H(clock){RET((u32)((u64)clock()*(1000000/CLOCKS_PER_SEC)));}
H(ftime){u32 t[2],b=A(0);c->r[0]=(u32)t;h_gettimeofday(c);M32(b)=t[0];M16(b+4)=t[1]/1000;M32(b+6)=0;RET(0);}
static u32 tmr(struct tm*t,u32 out){Low*b=low();u32 o=out?out:(u32)(uptr)b->tm[b->i++&3];if(!t)return 0;memset((void*)o,0,44);memcpy((void*)o,t,36);return o;}
H(gmtime){time_t t=M32(A(0));RET(tmr(gmtime(&t),0));}H(localtime){time_t t=M32(A(0));RET(tmr(localtime(&t),0));}H(gmtime_r){time_t t=M32(A(0));RET(tmr(gmtime(&t),A(1)));}
H(strftime){struct tm t;memset(&t,0,sizeof t);memcpy(&t,P(3),36);RET(strftime(S(0),A(1),S(2),&t));}
/* ---- process */
H(abort){fatal("abort() called from %s",sym_at(c->r[14]));}H(__stack_chk_fail){fatal("Stack corruption in %s",sym_at(c->r[14]));}H(raise){fatal("raise(%d) from %s",A(0),sym_at(c->r[14]));}
H(exit){LOG("exit(%d)",A(0));TerminateProcess(GetCurrentProcess(),A(0));}
H(__cxa_atexit){RET(0);}H(__cxa_finalize){}
H(dlopen){RET(0);}H(dlsym){RET(0);}H(dlclose){RET(0);}H(dlerror){RET("not supported");}
H(getenv){RET(0);}H(geteuid){RET(1000);}H(getpwuid){RET(0);}H(getcwd){strncpy(S(0),"/",A(1));}H(getopt){RET(-1);}H(sysconf){RET(4096);}H(syscall){RET(GetCurrentThreadId());}H(alarm){RET(0);}H(sigaction){RET(0);}
/* ---- files */
#ifndef _WIN32
FILE*u8open(const char*p,const char*m){return fopen(p,m);}
/* the game's FILE* is a small block in its memory with the real one in it. feof() and ferror() are macros on Android that read
   bits 0x20 and 0x40 of the 16-bit word at +12 */
static FILE*gf(u32 p){u32 o=p-(u32)(uptr)sF;if(o<sizeof sF)return o/84==0?stdin:o/84==1?stdout:stderr;return p?*(FILE**)(uptr)p:0;}
static u32 gnew(FILE*f){if(!f)return 0;FILE**p=calloc(1,84);*p=f;return(u32)(uptr)p;}
static void gflag(u32 p){FILE*f;if(p&&p-(u32)(uptr)sF>=sizeof sF&&(f=gf(p)))M16(p+12)=(feof(f)?0x20:0)|(ferror(f)?0x40:0);}
static int gend(u32 p,FILE*f){if(p-(u32)(uptr)sF>=sizeof sF)free((void*)(uptr)p);return fclose(f);}
#else
static FILE*gf(u32 p){u32 o=p-(u32)sF;if(o<sizeof sF)return o/84==0?stdin:o/84==1?stdout:stderr;return(FILE*)p;}
#define gflag(p) ((void)0)
static u32 gnew(FILE*f){return(u32)f;}static int gend(u32 p,FILE*f){return fclose(f);}
static wchar_t*w(const char*p,wchar_t*b,int n){MultiByteToWideChar(CP_UTF8,0,p,-1,b,n);return b;}
FILE*u8open(const char*p,const char*m){wchar_t a[2048],b[16];return _wfopen(w(p,a,2048),w(m,b,16));}
#endif
const char*map_path(const char*p,char*buf){static const char pre[]="/data/data/";if(!strncmp(p,pre,11)){const char*r=strchr(p+11,'/');snprintf(buf,2048,"%s%s",save_dir,r?r:"");return buf;}return p;}
H(fopen){char b[2048],m[8];const char*q=S(1);int k=0;for(;*q&&k<5;q++)if(*q!='b'&&*q!='t')m[k++]=*q;m[k++]='b';m[k]=0;FILE*f=u8open(map_path(S(0),b),m);if(getenv("AF_TRACE"))LOG("fopen %s %s -> %p",S(0),m,f);if(!f)gerr=2;RET(gnew(f));}
H(fclose){FILE*f=gf(A(0));RET(f==stdout||f==stderr?0:gend(A(0),f));}H(fread){u32 f_=A(3);RET(fread(P(0),A(1),A(2),gf(A(3))));gflag(f_);}H(fwrite){u32 f_=A(3);RET(fwrite(P(0),A(1),A(2),gf(A(3))));gflag(f_);}
H(fseek){u32 f_=A(0);RET(fseek(gf(A(0)),(s32)A(1),A(2)));gflag(f_);}H(ftell){RET(ftell(gf(A(0))));}H(fflush){u32 f_=A(0);RET(A(0)?fflush(gf(A(0))):0);gflag(f_);}H(fputc){u32 f_=A(1);RET(fputc(A(0),gf(A(1))));gflag(f_);}H(putc){u32 f_=A(1);RET(fputc(A(0),gf(A(1))));gflag(f_);}H(fputs){u32 f_=A(1);RET(fputs(S(0),gf(A(1))));gflag(f_);}H(fgets){u32 f_=A(2);RET((uptr)fgets(S(0),A(1),gf(A(2))));gflag(f_);}H(getc){u32 f_=A(0);RET(fgetc(gf(A(0))));gflag(f_);}H(ungetc){RET(ungetc(A(0),gf(A(1))));}H(getwc){u32 f_=A(0);RET(fgetc(gf(A(0))));gflag(f_);}H(ungetwc){RET(ungetc(A(0),gf(A(1))));}H(putwc){u32 f_=A(1);RET(fputc(A(0),gf(A(1))));gflag(f_);}H(fileno){RET(fileno(gf(A(0))));}
#define SK 0x10000000
#define P_(a) ((void*)(uptr)(a))
#ifdef _WIN32
H(open){char b[2048];wchar_t wb[2048];int f=A(1),o=_O_BINARY|(f&3);if(f&0100)o|=_O_CREAT;if(f&01000)o|=_O_TRUNC;if(f&02000)o|=_O_APPEND;int r=_wopen(w(map_path(S(0),b),wb,2048),o,_S_IREAD|_S_IWRITE);if(r<0)gerr=2;RET(r);}
static void gstat(u32 p,struct _stat64*s){memset((void*)p,0,104);M32(p+16)=(s->st_mode&_S_IFDIR?040000:0100000)|0666;M32(p+20)=1;M32(p+48)=(u32)s->st_size;M32(p+52)=(u32)(s->st_size>>32);M32(p+56)=4096;M32(p+72)=(u32)s->st_atime;M32(p+80)=(u32)s->st_mtime;M32(p+88)=(u32)s->st_ctime;}
H(stat){char b[2048];wchar_t wb[2048];struct _stat64 s;if(_wstat64(w(map_path(S(0),b),wb,2048),&s)){gerr=2;RET(-1);return;}gstat(A(1),&s);RET(0);}
H(fstat){struct _stat64 s;if(_fstat64(A(0),&s)){gerr=9;RET(-1);return;}gstat(A(1),&s);RET(0);}
H(lseek){RET(_lseek(A(0),A(1),A(2)));}
H(mmap){if((int)A(4)<0||A(3)&0x20){void*p=VirtualAlloc(0,A(1),MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);RET(p?(u32)p:~0u);}else RET(-1);}H(munmap){VirtualFree(P(0),0,MEM_RELEASE);RET(0);}H(mprotect){RET(0);}
#else
H(open){char b[2048];int f=A(1),o=f&3;if(f&0100)o|=O_CREAT;if(f&0200)o|=O_EXCL;if(f&01000)o|=O_TRUNC;if(f&02000)o|=O_APPEND;int r=open(map_path(S(0),b),o,0644);if(r<0)gerr=2;RET(r);}
static void gstat(u32 p,struct stat*s){memset(P_(p),0,104);M32(p+16)=(S_ISDIR(s->st_mode)?040000:0100000)|0666;M32(p+20)=1;M32(p+48)=(u32)s->st_size;M32(p+52)=(u32)((u64)s->st_size>>32);M32(p+56)=4096;M32(p+72)=(u32)s->st_atime;M32(p+80)=(u32)s->st_mtime;M32(p+88)=(u32)s->st_ctime;}
H(stat){char b[2048];struct stat s;if(stat(map_path(S(0),b),&s)){gerr=2;RET(-1);return;}gstat(A(1),&s);RET(0);}
H(fstat){struct stat s;if(fstat(A(0),&s)){gerr=9;RET(-1);return;}gstat(A(1),&s);RET(0);}
H(lseek){RET(lseek(A(0),(s32)A(1),A(2)));}
H(mmap){if((int)A(4)<0||A(3)&0x20){void*p=calloc(1,A(1));RET(p?(u32)(uptr)p:~0u);}else RET(-1);}H(munmap){free(P(0));RET(0);}H(mprotect){RET(0);}
#endif
/* ---- sockets */
#ifdef _WIN32
static SOCKET sk(u32 f){return(SOCKET)(f&~SK);}static u32 sret(int r){if(r<0)gerr=errmap(WSAGetLastError());return r;}
H(socket){int af=A(0)==10?23:A(0);SOCKET s=socket(af,A(1)&15,A(2));if(s==INVALID_SOCKET){sret(-1);RET(-1);}else RET(s|SK);}
H(close){u32 f=A(0);RET(f&SK&&(int)f>0?sret(closesocket(sk(f))):_close(f));}
H(connect){struct sockaddr_storage s;memcpy(&s,P(1),A(2));if(s.ss_family==10)s.ss_family=23;int r=connect(sk(A(0)),(void*)&s,A(2));if(r<0){int e=WSAGetLastError();gerr=e==10035?115:errmap(e);}RET(r);}
H(bind){RET(sret(bind(sk(A(0)),P(1),A(2))));}H(listen){RET(sret(listen(sk(A(0)),A(1))));}
H(send){RET(sret(send(sk(A(0)),P(1),A(2),0)));}H(recv){RET(sret(recv(sk(A(0)),P(1),A(2),A(3)&2)));}H(sendto){RET(sret(sendto(sk(A(0)),P(1),A(2),0,P(4),A(5))));}H(recvfrom){RET(sret(recvfrom(sk(A(0)),P(1),A(2),A(3)&2,P(4),P(5))));}
H(read){u32 f=A(0);RET((int)f>0&&f&SK?sret(recv(sk(f),P(1),A(2),0)):_read(f,P(1),A(2)));}H(write){u32 f=A(0);RET((int)f>0&&f&SK?sret(send(sk(f),P(1),A(2),0)):_write(f,P(1),A(2)));}
H(writev){u32 v=A(1),t=0;for(u32 i=0;i<A(2);i++)t+=_write(A(0),(void*)M32(v+8*i),M32(v+8*i+4));RET(t);}
H(getpeername){RET(sret(getpeername(sk(A(0)),P(1),P(2))));}H(getsockname){RET(sret(getsockname(sk(A(0)),P(1),P(2))));}
static int sopt(int l,int o){if(l!=1)return o;switch(o){case 4:return SO_ERROR;case 9:return SO_KEEPALIVE;case 7:return SO_SNDBUF;case 8:return SO_RCVBUF;case 2:return SO_REUSEADDR;case 3:return SO_TYPE;}return-1;}
H(getsockopt){int l=A(1),o=sopt(l,A(2));int r=getsockopt(sk(A(0)),l==1?SOL_SOCKET:l,o,P(3),P(4));if(!r&&l==1&&A(2)==4)M32(A(3))=errmap(M32(A(3)));RET(sret(r));}
H(setsockopt){int l=A(1),o=sopt(l,A(2));RET(o<0?0:sret(setsockopt(sk(A(0)),l==1?SOL_SOCKET:l,o,P(3),A(4))));}
H(fcntl){u32 f=A(0);if(f&SK&&A(1)==4){u_long nb=!!(A(2)&04000);RET(sret(ioctlsocket(sk(f),FIONBIO,&nb)));}else RET(0);}
H(ioctl){if(A(1)==0x5421){u_long nb=M32(A(2));RET(sret(ioctlsocket(sk(A(0)),FIONBIO,&nb)));}else RET(-1);}
H(poll){u32 p=A(0),n=A(1);int to=A(2);fd_set rs,ws,es;FD_ZERO(&rs);FD_ZERO(&ws);FD_ZERO(&es);int any=0;
 for(u32 i=0;i<n;i++){u32 f=M32(p+8*i);M16(p+8*i+6)=0;if((int)f<0)continue;any=1;u16 e=M16(p+8*i+4);if(e&0xc3)FD_SET(sk(f),&rs);if(e&0x304)FD_SET(sk(f),&ws);FD_SET(sk(f),&es);}
 if(!any){Sleep(to<0?0:to);RET(0);return;}struct timeval tv={to/1000,to%1000*1000};int r=select(0,&rs,&ws,&es,to<0?0:&tv);if(r<0){RET(sret(-1));return;}r=0;
 for(u32 i=0;i<n;i++){u32 f=M32(p+8*i);if((int)f<0)continue;u16 e=M16(p+8*i+4),o=0;if(FD_ISSET(sk(f),&rs))o|=e&0x43;if(FD_ISSET(sk(f),&ws))o|=e&0x104;if(FD_ISSET(sk(f),&es))o|=8;M16(p+8*i+6)=o;r+=!!o;}RET(r);}
H(getaddrinfo){struct addrinfo h={0};u32 g=A(2);h.ai_family=AF_INET;h.ai_socktype=g?M32(g+8):SOCK_STREAM;if(g)h.ai_flags=M32(g)&7;int r=getaddrinfo(S(0),S(1),&h,P(3));LOG("resolve %s -> %d",S(0)?S(0):"",r);RET(r?8:0);}H(freeaddrinfo){freeaddrinfo(P(0));}
H(gethostname){RET(gethostname(S(0),A(1)));}H(inet_ntop){RET(inet_ntop(A(0)==10?23:A(0),P(1),S(2),A(3)));}H(inet_pton){RET(inet_pton(A(0)==10?23:A(0),S(1),P(2)));}
#elif defined __EMSCRIPTEN__
#include "posix/webnet.h"
#else
#define sk(f) ((int)((f)&~SK))
static int errno_(int e){static const int m[][2]={{EAGAIN,11},{EINPROGRESS,115},{EALREADY,114},{EISCONN,106},{ECONNREFUSED,111},{ETIMEDOUT,110},{ECONNRESET,104},{ENOTCONN,107},{ENETUNREACH,101},{EHOSTUNREACH,113},{EINTR,4},{EADDRINUSE,98},{EADDRNOTAVAIL,99},{EAFNOSUPPORT,97},{EPIPE,32},{EBADF,9},{EINVAL,22},{EACCES,13}};if(!e)return 0;for(u32 i=0;i<sizeof m/sizeof*m;i++)if(m[i][0]==e)return m[i][1];return 5;}
static u32 sret(long r){if(r<0)gerr=errno_(errno);return(u32)r;}
/* Android: 16-bit family, IPv6 = 10. macOS: a length byte, then an 8-bit family, IPv6 = 30 */
static int fam(int f){return f==10?AF_INET6:f;}static int unfam(int f){return f==AF_INET6?10:f;}
static socklen_t sa_in(struct sockaddr_storage*s,const void*p,u32 n){memset(s,0,sizeof*s);if(n>sizeof*s)n=sizeof*s;if(n<2)return 0;memcpy(s,p,n);u32 f=M16(p);s->ss_family=fam(f);
#ifdef __APPLE__
 s->ss_len=n;
#endif
 return n;}
static void sa_out(const struct sockaddr_storage*s,u32 p,u32 max,u32 n){if(!p)return;memcpy(P_(p),s,n<max?n:max);if(max>1)M16(p)=unfam(s->ss_family);}
H(socket){int s=socket(fam(A(0)),A(1)&15,A(2));if(s<0){sret(-1);RET(-1);return;}fcntl(s,F_SETFD,FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
 int one=1;setsockopt(s,SOL_SOCKET,SO_NOSIGPIPE,&one,sizeof one);
#endif
 RET(s|SK);}
H(close){RET(sret(close(sk(A(0)))));}
H(connect){struct sockaddr_storage s;socklen_t n=sa_in(&s,P(1),A(2));RET(sret(connect(sk(A(0)),(void*)&s,n)));}
H(bind){struct sockaddr_storage s;socklen_t n=sa_in(&s,P(1),A(2));RET(sret(bind(sk(A(0)),(void*)&s,n)));}H(listen){RET(sret(listen(sk(A(0)),A(1))));}
H(send){RET(sret(send(sk(A(0)),P(1),A(2),0)));}H(recv){RET(sret(recv(sk(A(0)),P(1),A(2),A(3)&2)));}
H(sendto){struct sockaddr_storage s;socklen_t n=A(4)?sa_in(&s,P(4),A(5)):0;RET(sret(sendto(sk(A(0)),P(1),A(2),0,n?(void*)&s:0,n)));}
H(recvfrom){struct sockaddr_storage s;socklen_t n=sizeof s;memset(&s,0,n);long r=recvfrom(sk(A(0)),P(1),A(2),A(3)&2,(void*)&s,&n);if(r>=0&&A(4)&&A(5)){sa_out(&s,A(4),M32(A(5)),n);M32(A(5))=n;}RET(sret(r));}
H(read){RET(sret(read(sk(A(0)),P(1),A(2))));}H(write){RET(sret(write(sk(A(0)),P(1),A(2))));}
H(writev){u32 v=A(1),t=0;for(u32 i=0;i<A(2);i++){long r=write(sk(A(0)),P_(M32(v+8*i)),M32(v+8*i+4));if(r<0){if(!t){RET(sret(-1));return;}break;}t+=r;}RET(t);}
#define NAME(fn) H(fn){struct sockaddr_storage s;socklen_t n=sizeof s;memset(&s,0,n);int r=fn(sk(A(0)),(void*)&s,&n);if(!r){sa_out(&s,A(1),M32(A(2)),n);M32(A(2))=n;}RET(sret(r));}
NAME(getpeername)NAME(getsockname)
static int sopt(int l,int o){if(l!=1)return o;switch(o){case 4:return SO_ERROR;case 9:return SO_KEEPALIVE;case 7:return SO_SNDBUF;case 8:return SO_RCVBUF;case 2:return SO_REUSEADDR;case 3:return SO_TYPE;}return-1;}
H(getsockopt){int l=A(1),o=sopt(l,A(2));int r=getsockopt(sk(A(0)),l==1?SOL_SOCKET:l,o,P(3),P(4));if(!r&&l==1&&A(2)==4)M32(A(3))=errno_(M32(A(3)));RET(sret(r));}
H(setsockopt){int l=A(1),o=sopt(l,A(2));RET(o<0||(l!=1&&l!=6)?0:sret(setsockopt(sk(A(0)),l==1?SOL_SOCKET:l,o,P(3),A(4))));}
static int nonblock(int f,int on){int v=fcntl(f,F_GETFL);return v<0?-1:fcntl(f,F_SETFL,on?v|O_NONBLOCK:v&~O_NONBLOCK);}
H(fcntl){u32 f=A(0);if(f&SK&&A(1)==4)RET(sret(nonblock(sk(f),!!(A(2)&04000))));else if(f&SK&&A(1)==3){int v=fcntl(sk(f),F_GETFL);RET(v<0?sret(-1):2|(v&O_NONBLOCK?04000:0));}else RET(0);}
H(ioctl){if(A(1)==0x5421)RET(sret(nonblock(sk(A(0)),M32(A(2))!=0)));else RET(-1);}
H(poll){u32 p=A(0),n=A(1);if(n>256){RET(-1);return;}struct pollfd f[256];for(u32 i=0;i<n;i++){u32 d=M32(p+8*i);u16 e=M16(p+8*i+4);f[i]=(struct pollfd){(int)d<0?-1:sk(d),(e&0xc3?POLLIN:0)|(e&0x304?POLLOUT:0),0};M16(p+8*i+6)=0;}
 int r=poll(f,n,(int)A(2));if(r<0){RET(sret(-1));return;}r=0;for(u32 i=0;i<n;i++){if(f[i].fd<0)continue;u16 e=M16(p+8*i+4),o=0;if(f[i].revents&(POLLIN|POLLHUP))o|=e&0x43;if(f[i].revents&POLLOUT)o|=e&0x104;if(f[i].revents&(POLLERR|POLLNVAL))o|=8;M16(p+8*i+6)=o;r+=!!o;}RET(r);}
/* flags, family, type, protocol, address length, name, address, next: 4 bytes each, with the address behind them */
H(getaddrinfo){struct addrinfo h,*l=0;memset(&h,0,sizeof h);u32 g=A(2),first=0,*at=&first;h.ai_family=AF_INET;h.ai_socktype=g?M32(g+8):SOCK_STREAM;if(g)h.ai_flags=M32(g)&7;int r=getaddrinfo(S(0),S(1),&h,&l);LOG("resolve %s -> %d",S(0)?S(0):"",r);
 for(struct addrinfo*i=r?0:l;i;i=i->ai_next){if(i->ai_addrlen>sizeof(struct sockaddr_storage))continue;u32*b=calloc(1,32+sizeof(struct sockaddr_storage));struct sockaddr_storage s;memset(&s,0,sizeof s);memcpy(&s,i->ai_addr,i->ai_addrlen);b[0]=i->ai_flags;b[1]=unfam(i->ai_family);b[2]=i->ai_socktype;b[3]=i->ai_protocol;b[4]=i->ai_addrlen;b[6]=(u32)(uptr)(b+8);sa_out(&s,b[6],sizeof s,i->ai_addrlen);*at=(u32)(uptr)b;at=b+7;}
 if(!r){freeaddrinfo(l);M32(A(3))=first;}RET(r?8:0);}
H(freeaddrinfo){u32 p=A(0);while(p){u32 n=M32(p+28);free(P_(p));p=n;}}
H(gethostname){RET(gethostname(S(0),A(1)));}H(inet_ntop){RET((uptr)inet_ntop(fam(A(0)),P(1),S(2),A(3)));}H(inet_pton){RET(inet_pton(fam(A(0)),S(1),P(2)));}
#endif
#ifdef _WIN32
#define close_sem CloseHandle
#else
#define close_sem close_semaphore
#endif
/* ---- threads: bionic mutex/sem words hold a lazily created host object */
static CRITICAL_SECTION*mx(u32 a){LONG v=M32(a);if((u32)v>=0x10000)return(void*)v;CRITICAL_SECTION*s=malloc(sizeof*s);InitializeCriticalSection(s);LONG o=InterlockedCompareExchange((LONG*)a,(LONG)s,v);if(o!=v){DeleteCriticalSection(s);free(s);return(void*)o;}return s;}
H(pthread_mutex_init){M32(A(0))=0;RET(0);}H(pthread_mutex_destroy){u32 v=M32(A(0));if(v>=0x10000){DeleteCriticalSection((void*)v);free((void*)v);}M32(A(0))=0;RET(0);}H(pthread_mutex_lock){EnterCriticalSection(mx(A(0)));RET(0);}H(pthread_mutex_unlock){LeaveCriticalSection(mx(A(0)));RET(0);}
H(sem_init){M32(A(0))=(u32)CreateSemaphoreA(0,A(2),0x7fffffff,0);RET(0);}H(sem_destroy){close_sem((HANDLE)(uptr)M32(A(0)));RET(0);}H(sem_post){ReleaseSemaphore((HANDLE)M32(A(0)),1,0);RET(0);}H(sem_wait){WaitForSingleObject((HANDLE)M32(A(0)),INFINITE);RET(0);}
static LONG nkeys=1;H(pthread_key_create){LONG k=InterlockedIncrement(&nkeys);if(k>=64)fatal("out of TLS keys");M32(A(0))=k;RET(0);}H(pthread_key_delete){RET(0);}H(pthread_getspecific){RET(c->tls[A(0)&63]);}H(pthread_setspecific){c->tls[A(0)&63]=A(1);RET(0);}
H(pthread_once){static CRITICAL_SECTION*g;static u32 gw;g=mx((u32)&gw);EnterCriticalSection(g);if(!M32(A(0))){u32 f=A(1);M32(A(0))=1;guest(f,0);}LeaveCriticalSection(g);RET(0);}
struct tb{u32 f,a;};static unsigned __stdcall thr(void*p){struct tb t=*(struct tb*)p;free(p);cur=new_cpu(1<<20);guest(t.f,1,t.a);return 0;}
H(pthread_create){struct tb*t=malloc(sizeof*t);t->f=A(2);t->a=A(3);u32 p=A(0);unsigned id;HANDLE h=(HANDLE)_beginthreadex(0,1<<21,thr,t,0,&id);M32(p)=id;LOG("thread %s",sym_at(A(2)));
#ifdef _WIN32
 CloseHandle(h);
#endif
 RET(h?0:11);}
H(pthread_detach){RET(0);}H(pthread_exit){_endthreadex(0);}
/* ---- zlib: same 32-bit struct layout; guest allocators are dropped */
#ifdef _WIN32
FARPROC zf(const char*n){static HMODULE z;if(!z){char p[1100];snprintf(p,sizeof p,"%s" SEP "zlib1.dll",exe_dir);wchar_t b[1100];z=LoadLibraryW(w(p,b,1100));if(!z)fatal("zlib1.dll is missing");}FARPROC f=GetProcAddress(z,n);if(!f)fatal("zlib1.dll has no %s",n);return f;}
#define Z0(n,k,pre) H(n){static FARPROC f;if(!f)f=zf(#n);pre;u32 a[8];for(int i=0;i<k;i++)a[i]=A(i);RET(((u32 __cdecl(*)(u32,u32,u32,u32,u32,u32,u32,u32))f)(a[0],a[1],a[2],a[3],a[4],a[5],a[6],a[7]));}
#define ZA memset((void*)(A(0)+32),0,12)
Z0(inflateInit_,3,ZA)Z0(inflateInit2_,4,ZA)Z0(deflateInit_,4,ZA)Z0(deflateInit2_,8,ZA)Z0(inflate,2,)Z0(inflateEnd,1,)Z0(inflateReset,1,)Z0(inflateCopy,2,)Z0(deflate,2,)Z0(deflateEnd,1,)Z0(deflateReset,1,)Z0(deflateParams,3,)Z0(crc32,3,)Z0(uncompress,4,)Z0(gzread,3,)Z0(gzclose,1,)
H(gzopen){char b[2048];RET(((u32 __cdecl(*)(const char*,const char*))zf("gzopen"))(map_path(S(0),b),S(1)));}
#else
FARPROC zf(const char*n){
#define Z_(x) if(!strcmp(n,#x))return(FARPROC)x;
 Z_(inflateInit2_)Z_(inflate)Z_(inflateEnd)Z_(deflateInit2_)Z_(deflate)Z_(deflateEnd)Z_(crc32)fatal("zlib: %s",n);return 0;}
/* the game's z_stream: in, available, total, out, available, total, message, state, three allocator words, type, check, reserved. Its
   state word holds our own 64-bit one */
static z_stream*zin(u32 g){z_stream*z=P_(M32(g+28));if(!z)return 0;z->next_in=P_(M32(g));z->avail_in=M32(g+4);z->next_out=P_(M32(g+12));z->avail_out=M32(g+16);return z;}
static u32 zout(u32 g,z_stream*z,int r){M32(g)=(u32)(uptr)z->next_in;M32(g+4)=z->avail_in;M32(g+8)=(u32)z->total_in;M32(g+12)=(u32)(uptr)z->next_out;M32(g+16)=z->avail_out;M32(g+20)=(u32)z->total_out;M32(g+24)=z->msg?(u32)(uptr)"damaged data":0;M32(g+44)=z->data_type;M32(g+48)=(u32)z->adler;return r;}
static u32 znew(u32 g,int(*f)(z_stream*,u32*),u32*a){z_stream*z=calloc(1,sizeof*z);M32(g+28)=(u32)(uptr)z;zin(g);int r=f(z,a);zout(g,z,r);if(r){M32(g+28)=0;free(z);}return r;}
static int zi(z_stream*z,u32*a){return inflateInit(z);}static int zi2(z_stream*z,u32*a){return inflateInit2(z,(int)a[0]);}static int zd(z_stream*z,u32*a){return deflateInit(z,(int)a[0]);}static int zd2(z_stream*z,u32*a){return deflateInit2(z,(int)a[0],a[1],(int)a[2],a[3],a[4]);}
H(inflateInit_){RET(znew(A(0),zi,0));}H(inflateInit2_){u32 a[1]={A(1)};RET(znew(A(0),zi2,a));}H(deflateInit_){u32 a[1]={A(1)};RET(znew(A(0),zd,a));}H(deflateInit2_){u32 a[5]={A(1),A(2),A(3),A(4),A(5)};RET(znew(A(0),zd2,a));}
#define ZS1(n,x) H(n){u32 g=A(0);z_stream*z=g?zin(g):0;if(!z){RET(Z_STREAM_ERROR);return;}int r=x;RET(zout(g,z,r));}
ZS1(inflate,inflate(z,A(1)))ZS1(deflate,deflate(z,A(1)))ZS1(inflateReset,inflateReset(z))ZS1(deflateReset,deflateReset(z))ZS1(deflateParams,deflateParams(z,A(1),A(2)))
#define ZE(n) H(n){u32 g=A(0);z_stream*z=g?zin(g):0;if(!z){RET(Z_STREAM_ERROR);return;}int r=n(z);zout(g,z,r);M32(g+28)=0;M32(g+24)=0;free(z);RET(r);}
ZE(inflateEnd)ZE(deflateEnd)
H(inflateCopy){u32 d=A(0),s=A(1);z_stream*z=zin(s),*n;if(!z){RET(Z_STREAM_ERROR);return;}n=calloc(1,sizeof*n);int r=inflateCopy(n,z);memcpy(P_(d),P_(s),56);M32(d+28)=r?0:(u32)(uptr)n;if(r)free(n);RET(r);}
H(crc32){RET(crc32(A(0),P(1),A(2)));}H(uncompress){uLongf n=M32(A(1));int r=uncompress(P(0),&n,P(2),A(3));M32(A(1))=(u32)n;RET(r);}
H(gzopen){char b[2048];gzFile f=gzopen(map_path(S(0),b),S(1));if(!f){RET(0);return;}gzFile*p=malloc(16);*p=f;RET((uptr)p);}H(gzread){RET(gzread(*(gzFile*)P(0),P(1),A(2)));}H(gzclose){gzFile f=*(gzFile*)P(0);free(P(0));RET(gzclose(f));}
#endif
H(siglongjmp){h_longjmp(c);}
#ifdef _WIN32
H(accept){SOCKET s=accept(sk(A(0)),P(1),P(2));if(s==INVALID_SOCKET)RET(sret(-1));else RET(s|SK);}
#elif defined __EMSCRIPTEN__
H(accept){RET(-1);}const char*where(void){return cur?sym_at(cur->r[14]):"?";}
#else
H(accept){struct sockaddr_storage s;socklen_t n=sizeof s;int r=accept(sk(A(0)),(void*)&s,&n);if(r>=0&&A(1)&&A(2)){sa_out(&s,A(1),M32(A(2)),n);M32(A(2))=n;}RET(r<0?sret(-1):(u32)(r|SK));}
const char*where(void){return cur?sym_at(cur->r[14]):"?";}
#endif
