/* Discord Rich Presence over Discord's local pipe. The game thread calls discord_set(); everything that can wait happens on a
   thread of its own. "Playing <name>" is the name of the Discord application that the client ID belongs to. */
#include "rt.h"
#ifndef _WIN32
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <poll.h>
#endif
#include <time.h>
#define DISCORD_CLIENT_ID "1581858461434511392"   /* config.ini [discord] client_id overrides it */
static CRITICAL_SECTION cs;static char id[32],want[300];static long long want_since;static LONG rev;static int on;
#ifdef _WIN32
static HANDLE pipe=INVALID_HANDLE_VALUE;
/* Under Wine or Proton on Linux there is no such pipe: Discord listens on a unix socket, which Windows calls cannot reach. 32-bit
   code can ask the Linux kernel directly, so that is what happens here, and only after Wine has said that the host is Linux. */
static int is_linux,fd=-1;
static int sys(int n,u32 a,u32 b,u32 c){int r;do __asm__ volatile("int $0x80":"=a"(r):"a"(n),"b"(a),"c"(b),"d"(c):"memory","cc");while(r==-4);return r;}
enum{SYS_read=3,SYS_close=6,SYS_getpid=20,SYS_ioctl=54,SYS_socketcall=102,SYS_poll=168,SYS_getuid=199};
static void look_for_linux(void){HMODULE n=GetModuleHandleA("ntdll.dll");void(CDECL*f)(const char**,const char**)=(void*)GetProcAddress(n,"wine_get_host_version");const char*os=0,*v=0;if(f){f(&os,&v);is_linux=os&&!strcmp(os,"Linux");}}
static int dial_linux(void){static const char*sub[]={"","app/com.discordapp.Discord/","app/dev.vencord.Vesktop/",".flatpak/dev.vencord.Vesktop/xdg-run/","snap.discord/"};
 char dir[80];DWORD n=GetEnvironmentVariableA("XDG_RUNTIME_DIR",dir,sizeof dir);if(!n||n>=sizeof dir||*dir!='/')snprintf(dir,sizeof dir,"/run/user/%d",sys(SYS_getuid,0,0,0));
 for(int k=0;k<5;k++)for(int i=0;i<10;i++){struct{unsigned short family;char path[108];}sa={1};if(snprintf(sa.path,sizeof sa.path,"%s/%sdiscord-ipc-%d",dir,sub[k],i)>=(int)sizeof sa.path)continue;
  u32 a[3]={1,1|02000000,0};int s=sys(SYS_socketcall,1,(u32)a,0);if(s<0){LOG("discord: no socket (%d)",s);return 0;}
  u32 c[3]={s,(u32)&sa,sizeof sa};if(sys(SYS_socketcall,3,(u32)c,0)==0){fd=s;return 1;}sys(SYS_close,s,0,0);}
 return 0;}
static void hang_up(void){if(fd>=0)sys(SYS_close,fd,0,0);fd=-1;if(pipe!=INVALID_HANDLE_VALUE)CloseHandle(pipe);pipe=INVALID_HANDLE_VALUE;}
#else
/* macOS: the same socket protocol, in the temporary folder */
static int fd=-1;
static void hang_up(void){if(fd>=0)close(fd);fd=-1;}
static void look_for_linux(void){}
static int dial(void){const char*d[4]={getenv("XDG_RUNTIME_DIR"),getenv("TMPDIR"),getenv("TMP"),"/tmp"};
 for(int k=0;k<4;k++)for(int i=0;d[k]&&*d[k]&&i<10;i++){struct sockaddr_un sa;memset(&sa,0,sizeof sa);sa.sun_family=AF_UNIX;size_t l=strlen(d[k]);if(snprintf(sa.sun_path,sizeof sa.sun_path,"%s%sdiscord-ipc-%d",d[k],d[k][l-1]=='/'?"":"/",i)>=(int)sizeof sa.sun_path)continue;
  int s=socket(AF_UNIX,SOCK_STREAM,0);if(s<0)return 0;fcntl(s,F_SETFD,FD_CLOEXEC);if(!connect(s,(void*)&sa,sizeof sa)){fd=s;return 1;}close(s);}
 return 0;}
static int send_frame(u32 op,const char*js,u32 n){char b[2600];if(n>sizeof b-8)return 0;memcpy(b,&op,4);memcpy(b+4,&n,4);memcpy(b+8,js,n);n+=8;for(u32 i=0;i<n;){long r=send(fd,b+i,n-i,0);if(r<0&&errno==EINTR)continue;if(r<=0)return 0;i+=r;}return 1;}
static int read_all(char*b,u32 n){while(n){long r=read(fd,b,n);if(r<0&&errno==EINTR)continue;if(r<=0)return 0;b+=r;n-=r;}return 1;}
static int get_frame(char*js,u32 max){u32 h[2];struct pollfd p={fd,POLLIN,0};if(poll(&p,1,0)<=0)return 0;int a=0;if(ioctl(fd,FIONREAD,&a)<0||!a)return -1;if(a<8)return 0;if(!read_all((char*)h,8)||h[1]>=max||!read_all(js,h[1]))return -1;js[h[1]]=0;return 1+h[0];}
#endif
#ifdef _WIN32
static int send_frame(u32 op,const char*js,u32 n){char b[2600];if(n>sizeof b-8)return 0;memcpy(b,&op,4);memcpy(b+4,&n,4);memcpy(b+8,js,n);n+=8;
 if(fd>=0){for(u32 i=0;i<n;){u32 a[4]={fd,(u32)b+i,n-i,0x4000/*MSG_NOSIGNAL*/};int r=sys(SYS_socketcall,9,(u32)a,0);if(r<=0)return 0;i+=r;}return 1;}
 DWORD w;return WriteFile(pipe,b,n,&w,0)&&w==n;}
static int read_all(char*b,u32 n){while(n){DWORD r;if(fd>=0){int k=sys(SYS_read,fd,(u32)b,n);if(k<=0)return 0;r=k;}else if(!ReadFile(pipe,b,n,&r,0)||!r)return 0;b+=r;n-=r;}return 1;}
/* 0 = nothing there, -1 = connection lost, otherwise 1 + opcode */
static int get_frame(char*js,u32 max){DWORD a;u32 h[2];
 if(fd>=0){struct{int fd;short want,got;}p={fd,1,0};if(sys(SYS_poll,(u32)&p,1,0)<=0)return 0;int k=0;if(sys(SYS_ioctl,fd,0x541B/*FIONREAD*/,(u32)&k)<0||!k)return -1;a=k;}
 else if(!PeekNamedPipe(pipe,0,0,0,&a,0))return -1;
 if(a<8)return 0;if(!read_all((char*)h,8)||h[1]>=max||!read_all(js,h[1]))return -1;js[h[1]]=0;return 1+h[0];}
static int dial(void){for(int i=0;i<10;i++){char p[40];snprintf(p,sizeof p,"\\\\.\\pipe\\discord-ipc-%d",i);pipe=CreateFileA(p,GENERIC_READ|GENERIC_WRITE,0,0,OPEN_EXISTING,0,0);if(pipe!=INVALID_HANDLE_VALUE)return 1;}return is_linux&&dial_linux();}
#endif
static void quote(char*o,int max,const char*s){char*e=o+max-8;int bad=!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,0,0);
 for(;*s&&o<e;s++){u8 c=*s;if(c=='"'||c=='\\'){*o++='\\';*o++=c;}else if(c>=32&&!(bad&&c>126))*o++=c;}*o=0;}
#ifdef _WIN32
#define PID (fd>=0?(unsigned long)sys(SYS_getpid,0,0,0):GetCurrentProcessId())
#else
#define PID (unsigned long)getpid()
#define CloseHandle(t) ((void)0)
#endif
static DWORD WINAPI worker(void*x){static char js[16384];look_for_linux();
 for(;;Sleep(15000)){
  if(!dial())continue;
  int n=snprintf(js,sizeof js,"{\"v\":1,\"client_id\":\"%s\"}",id),ready=0,nonce=0,accepted=0;LONG sent=-1;DWORD last=0;
  if(send_frame(0,js,n))for(;;Sleep(100)){
   int r=get_frame(js,sizeof js);if(r<0)break;
   if(r==3){LOG("discord refused: %.200s",js);if(strstr(js,"4000")){LOG("discord: the client ID is not valid");hang_up();return 0;}break;}
   if(r==4){if(!send_frame(4,js,strlen(js)))break;continue;}
   if(r==2){if(!ready){ready=1;LOG("discord connected%s",fd>=0?" (socket)":"");}else if(strstr(js,"\"ERROR\""))LOG("discord: %.300s",js);else if(strstr(js,"SET_ACTIVITY")&&!accepted){accepted=1;LOG("discord accepted the status");}}
   if(!ready||!rev||sent==rev||last&&GetTickCount()-last<4000)continue;   /* Discord takes 5 updates in 20 seconds */
   char t[300],q[620];EnterCriticalSection(&cs);strcpy(t,want);long long s=want_since;sent=rev;LeaveCriticalSection(&cs);quote(q,sizeof q,t);
   n=snprintf(js,sizeof js,"{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%lu,\"activity\":{\"details\":\"%s\",\"timestamps\":{\"start\":%lld},\"assets\":{\"large_image\":\"alterfive_icon\",\"large_text\":\"AlterFive GDPS\"}}},\"nonce\":\"%d\"}",PID,q,s,++nonce);
   if(!send_frame(1,js,n))break;last=GetTickCount()|1;}
  hang_up();}
 return 0;}
/* what is being done, and since when (unix seconds) */
void discord_set(const char*text,long long since){if(!on)return;EnterCriticalSection(&cs);if(strcmp(want,text)||since!=want_since){snprintf(want,sizeof want,"%s",text);want_since=since;InterlockedIncrement(&rev);}LeaveCriticalSection(&cs);}
void discord_init(const wchar_t*ini){wchar_t w[32];GetPrivateProfileStringW(L"discord",L"client_id",L"",w,32,ini);WideCharToMultiByte(CP_UTF8,0,w,-1,id,32,0,0);if(!*id)strcpy(id,DISCORD_CLIENT_ID);
 if(!*id||strspn(id,"0123456789")!=strlen(id)||!GetPrivateProfileIntW(L"discord",L"enabled",1,ini))return;
 InitializeCriticalSection(&cs);HANDLE t=CreateThread(0,1<<20,worker,0,0,0);if(t){on=1;CloseHandle(t);}}
int discord_on(void){return on;}
