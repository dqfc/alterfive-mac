/* Installing an update from inside the game (plus.c's Check for updates, when the release is newer than this build).
   On a thread of its own the release's file is downloaded next to the game and unpacked there, ready to go in:
   - Windows: AlterFiveGDPS-Windows.zip goes to update.zip; its AlterFiveGDPS folder is unpacked into update.new (each file's
     CRC checked). When the game closes, after its save, each file is moved over the game's own; one that is in use (the exe,
     zlib1.dll) is renamed to <name>.old first, and those are deleted on the next start (update-old.txt lists them). A
     config.ini that is there already is kept.
   - Mac: AlterFiveGDPS-Mac.dmg goes to the save folder; the app in it is copied next to this one as "<app>.new". When the
     game has closed, a shell started on the way out swaps the two folders.
   Then the game restarts into the new version. Anything that goes wrong leaves the game as it was, and plus.c opens the
   download in the browser instead. AF_UPDATE_DL, for tests, downloads from another address. */
#include "rt.h"
#ifdef _WIN32
#include <wininet.h>
#include <shellapi.h>
void plus_update_get(const char*url,volatile int*state,volatile int*pct);
#else
#include <sys/stat.h>
#include <unistd.h>
#include <signal.h>
#endif
extern char exe_dir[1024],save_dir[1024];
void logf_(const char*,...);
#define ULOG(...) logf_(__VA_ARGS__)
typedef struct{char url[600];volatile int*state,*pct;}Job;
static volatile int staged;          /* 1: an update is unpacked and goes in when the game closes */
static int restart_at=-1;            /* frame at which the game closes to restart, -1 not asked */
static int frame;
#ifdef _WIN32
FARPROC zf(const char*n);
typedef struct{const u8*in;u32 nin;unsigned long tin;u8*out;u32 nout;unsigned long tout;const char*msg;void*st,*za,*zfr,*op;int dt;unsigned long ad,rs;}ZS;
static wchar_t*wide(const char*s,wchar_t*b,int n){if(!MultiByteToWideChar(CP_UTF8,0,s,-1,b,n))b[0]=0;return b;}
static int download(const char*url,const char*path,volatile int*pct){int ok=0;DWORD code=0,len=sizeof code,to=30000,total=0,got=0;FILE*f=0;
 HINTERNET h=InternetOpenA("AlterFiveGDPS",INTERNET_OPEN_TYPE_PRECONFIG,0,0,0);if(!h){ULOG("update: InternetOpen error %lu",GetLastError());return 0;}
 InternetSetOptionA(h,INTERNET_OPTION_CONNECT_TIMEOUT,&to,sizeof to);InternetSetOptionA(h,INTERNET_OPTION_RECEIVE_TIMEOUT,&to,sizeof to);
 HINTERNET r=InternetOpenUrlA(h,url,"Cache-Control: no-cache\r\n",(DWORD)-1,INTERNET_FLAG_RELOAD|INTERNET_FLAG_NO_CACHE_WRITE|INTERNET_FLAG_NO_UI|INTERNET_FLAG_NO_COOKIES,0);
 if(!r)ULOG("update: InternetOpenUrl error %lu",GetLastError());
 else if(!HttpQueryInfoA(r,HTTP_QUERY_STATUS_CODE|HTTP_QUERY_FLAG_NUMBER,&code,&len,0)||code!=200)ULOG("update: HTTP status %lu",code);
 else if(!(f=u8open(path,"wb")))ULOG("update: can't write %s",path);
 else{len=sizeof total;if(!HttpQueryInfoA(r,HTTP_QUERY_CONTENT_LENGTH|HTTP_QUERY_FLAG_NUMBER,&total,&len,0))total=0;
  static char b[1<<16];DWORD k;ok=1;
  for(;;){if(!InternetReadFile(r,b,sizeof b,&k)){ULOG("update: read error %lu",GetLastError());ok=0;break;}if(!k)break;
   if(fwrite(b,1,k,f)!=k){ok=0;break;}got+=k;*pct=total?(int)((double)got*100/total):-1;}
  if(total&&got!=total)ok=0;if(fclose(f))ok=0;ULOG("update: downloaded %lu of %lu bytes",got,total);}
 if(r)InternetCloseHandle(r);InternetCloseHandle(h);return ok;}
/* every folder on the way to path (a file's) */
static void mkdirs(const char*path){char p[1400];snprintf(p,sizeof p,"%s",path);wchar_t w[1400];
 for(char*s=p+3;*s;s++)if(*s=='\\'){*s=0;CreateDirectoryW(wide(p,w,1400),0);*s='\\';}}
#define U16(p) ((p)[0]|(p)[1]<<8)
#define U32(p) ((u32)U16(p)|(u32)U16((p)+2)<<16)
static const char PREFIX[]="AlterFiveGDPS/";
/* the zip's AlterFiveGDPS folder into dir; the files' names (from that folder) one per line into list */
static int unpack(const char*zip,const char*dir,FILE*list){FILE*f=u8open(zip,"rb");if(!f)return 0;int ok=0,n=0;u8*cd=0,*in=0,*out=0;
 fseek(f,0,SEEK_END);long size=ftell(f),tl=size<65557?size:65557;u8*t=malloc(tl);fseek(f,size-tl,SEEK_SET);
 if(!t||fread(t,1,tl,f)!=(size_t)tl)goto done;long e=-1;for(long i=tl-22;i>=0;i--)if(U32(t+i)==0x06054b50){e=i;break;}if(e<0)goto done;
 u32 cnt=U16(t+e+10),cds=U32(t+e+12),cdo=U32(t+e+16);if(!(cd=malloc(cds))||fseek(f,cdo,SEEK_SET)||fread(cd,1,cds,f)!=cds)goto done;
 unsigned long(__cdecl*crc)(unsigned long,const u8*,unsigned)=(void*)zf("crc32");
 for(u32 i=0,o=0;i<cnt;i++){u8*c=cd+o;if(o+46>cds||U32(c)!=0x02014b50)goto done;
  u32 m=U16(c+10),cr=U32(c+16),cs=U32(c+20),us=U32(c+24),nl=U16(c+28),lo=U32(c+42);char name[512];o+=46+nl+U16(c+30)+U16(c+32);
  if(nl>=sizeof name)goto done;memcpy(name,c+46,nl);name[nl]=0;
  if(strncmp(name,PREFIX,sizeof PREFIX-1)||!name[sizeof PREFIX-1]||name[nl-1]=='/')continue;const char*rel=name+sizeof PREFIX-1;
  if(strstr(rel,"..")||strchr(rel,':')||rel[0]=='/'||rel[0]=='\\'){ULOG("update: odd name %s",name);goto done;}
  u8 lh[30];if(fseek(f,lo,SEEK_SET)||fread(lh,1,30,f)!=30||U32(lh)!=0x04034b50)goto done;fseek(f,lo+30+U16(lh+26)+U16(lh+28),SEEK_SET);
  free(in);free(out);in=malloc(cs+1);out=malloc(us+1);if(!in||!out||fread(in,1,cs,f)!=cs)goto done;
  if(m==0&&cs==us)memcpy(out,in,us);
  else if(m==8){ZS s;memset(&s,0,sizeof s);s.in=in;s.nin=cs;s.out=out;s.nout=us;
   if(((int __cdecl(*)(ZS*,int,const char*,int))zf("inflateInit2_"))(&s,-15,"1.2.11",sizeof s))goto done;
   int r=((int __cdecl(*)(ZS*,int))zf("inflate"))(&s,4);((int __cdecl(*)(ZS*))zf("inflateEnd"))(&s);if(r!=1||s.nout)goto done;}
  else{ULOG("update: %s packed with method %u",name,m);goto done;}
  if(crc(0,out,us)!=cr){ULOG("update: %s is damaged",name);goto done;}
  char p[1400];snprintf(p,sizeof p,"%s\\%s",dir,rel);for(char*s=p;*s;s++)if(*s=='/')*s='\\';mkdirs(p);
  FILE*g=u8open(p,"wb");if(!g||fwrite(out,1,us,g)!=us){if(g)fclose(g);ULOG("update: can't write %s",p);goto done;}
  if(fclose(g))goto done;fprintf(list,"%s\n",rel);n++;}
 ok=n>0&&!ferror(list);ULOG("update: unpacked %d files",n);
done:fclose(f);free(t);free(cd);free(in);free(out);if(!ok)ULOG("update: unpacking failed");return ok;}
/* deletes a folder and everything in it */
static void rmtree(const wchar_t*d){wchar_t q[1400];_snwprintf(q,1400,L"%ls\\*",d);q[1399]=0;WIN32_FIND_DATAW fd;HANDLE h=FindFirstFileW(q,&fd);
 if(h!=INVALID_HANDLE_VALUE){do{if(!wcscmp(fd.cFileName,L".")||!wcscmp(fd.cFileName,L".."))continue;_snwprintf(q,1400,L"%ls\\%ls",d,fd.cFileName);q[1399]=0;
  if(fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)rmtree(q);else{SetFileAttributesW(q,FILE_ATTRIBUTE_NORMAL);DeleteFileW(q);}}while(FindNextFileW(h,&fd));FindClose(h);}
 RemoveDirectoryW(d);}
static void path_of(char*p,int n,const char*name){snprintf(p,n,"%s\\%s",exe_dir,name);}
static DWORD WINAPI job(void*a){Job*j=a;char zip[1200],dir[1200],lst[1200];int ok=0;
 path_of(zip,sizeof zip,"update.zip");path_of(dir,sizeof dir,"update.new");path_of(lst,sizeof lst,"update.new\\files.txt");
 wchar_t w[1200];rmtree(wide(dir,w,1200));
 if(download(j->url,zip,j->pct)){*j->pct=-2;mkdirs(lst);FILE*l=u8open(lst,"wb");if(l){ok=unpack(zip,dir,l);if(fclose(l))ok=0;}}
 DeleteFileW(wide(zip,w,1200));
 if(ok)staged=1;__sync_synchronize();*j->state=ok?2:3;free(j);return 0;}
/* the staged files over the game's own */
static int put_in(void){char lst[1200],ln[600],old[1200];path_of(lst,sizeof lst,"update.new\\files.txt");path_of(old,sizeof old,"update-old.txt");
 FILE*l=u8open(lst,"rb"),*o=u8open(old,"ab");if(!l){if(o)fclose(o);return 0;}int n=0,bad=0;wchar_t me[1024];GetModuleFileNameW(0,me,1024);
 while(fgets(ln,sizeof ln,l)){char*e=ln+strlen(ln);while(e>ln&&(e[-1]=='\n'||e[-1]=='\r'))*--e=0;if(!*ln)continue;
  char src[1400],dst[1400];snprintf(src,sizeof src,"%s\\update.new\\%s",exe_dir,ln);snprintf(dst,sizeof dst,"%s\\%s",exe_dir,ln);
  for(char*s=src;*s;s++)if(*s=='/')*s='\\';for(char*s=dst;*s;s++)if(*s=='/')*s='\\';
  wchar_t ws[1400],wd[1400],wo[1420];wide(src,ws,1400);wide(dst,wd,1400);if(!strcmp(ln,"AlterFiveGDPS.exe"))wcscpy(wd,me);
  if(!strcmp(ln,"config.ini")&&GetFileAttributesW(wd)!=INVALID_FILE_ATTRIBUTES)continue;   /* the player's own settings stay */
  mkdirs(dst);if(MoveFileExW(ws,wd,MOVEFILE_REPLACE_EXISTING))continue;
  _snwprintf(wo,1420,L"%ls.old",wd);wo[1419]=0;DeleteFileW(wo);   /* in use: out of the way first */
  if(MoveFileExW(wd,wo,MOVEFILE_REPLACE_EXISTING)&&MoveFileExW(ws,wd,MOVEFILE_REPLACE_EXISTING)){char u[1420];WideCharToMultiByte(CP_UTF8,0,wo,-1,u,sizeof u,0,0);if(o)fprintf(o,"%s\n",u);continue;}
  ULOG("update: can't replace %s (error %lu)",dst,GetLastError());bad++;}
 fclose(l);if(o)fclose(o);wchar_t w[1200];char d[1200];path_of(d,sizeof d,"update.new");rmtree(wide(d,w,1200));ULOG("update: put in, %d failed",bad);return !bad;}
/* on start: the files left by the last update */
void update_cleanup(void){char p[1200],ln[1500];path_of(p,sizeof p,"update-old.txt");FILE*f=u8open(p,"rb");wchar_t w[1500];
 if(f){int n=0;while(fgets(ln,sizeof ln,f)){char*e=ln+strlen(ln);while(e>ln&&(e[-1]=='\n'||e[-1]=='\r'))*--e=0;if(*ln&&strlen(ln)>4&&!strcmp(ln+strlen(ln)-4,".old")&&DeleteFileW(wide(ln,w,1500)))n++;}
  fclose(f);DeleteFileW(wide(p,w,1500));ULOG("update: %d old files deleted",n);}
 path_of(p,sizeof p,"update.new");rmtree(wide(p,w,1500));path_of(p,sizeof p,"update.zip");DeleteFileW(wide(p,w,1500));}
int relaunch(void){SetEnvironmentVariableW(L"AF_SCRIPT",0);   /* a test's script is for one run */
 wchar_t me[1024],cl[1100];GetModuleFileNameW(0,me,1024);_snwprintf(cl,1100,L"\"%ls\"",me);cl[1099]=0;
 STARTUPINFOW si;memset(&si,0,sizeof si);si.cb=sizeof si;PROCESS_INFORMATION pi;
 if(CreateProcessW(me,cl,0,0,0,0,0,0,&si,&pi)){CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return 1;}ULOG("update: restart failed (error %lu)",GetLastError());return 0;}
void update_at_exit(void){if(!staged)return;int ok=put_in();staged=0;if(restart_at>=0&&ok)relaunch();}
/* ---- the game's files, on start: data\files.txt (recomp/filelist.py) has a line "<size> <CRC-32> <path>" for each. A file is bad when it
   is not there or empty, a picture also when it is cut off, and data\*.so when its contents differ, as the exe is made for exactly
   those. Other changed files are fine: they are how players put in their own music and textures. */
int png_ok(const u8*d,u32 n);   /* main.c */
static u32 crc_of(const u8*d,u32 n){static u32 t[256];if(!t[1])for(u32 i=0;i<256;i++){u32 c=i;for(int k=0;k<8;k++)c=c&1?0xedb88320u^c>>1:c>>1;t[i]=c;}u32 c=~0u;while(n--)c=t[(c^*d++)&255]^c>>8;return ~c;}
static int file_ok(const char*rel,u32 size,u32 crc){char p[1400];wchar_t w[1400];path_of(p,sizeof p,rel);WIN32_FILE_ATTRIBUTE_DATA a;
 if(!GetFileAttributesExW(wide(p,w,1400),GetFileExInfoStandard,&a)||a.nFileSizeLow==0)return size==0;
 size_t l=strlen(rel);int png=l>4&&!strcmp(rel+l-4,".png"),so=l>3&&!strcmp(rel+l-3,".so");if(so&&a.nFileSizeLow!=size)return 0;if(!png&&!so)return 1;
 FILE*f=u8open(p,"rb");if(!f)return 0;u32 n=a.nFileSizeLow;u8*d=malloc(n);int ok=d&&fread(d,1,n,f)==n&&(so?crc_of(d,n)==crc:png_ok(d,n));free(d);fclose(f);return ok;}
static int bad_files(char*first,int max){char p[1200],ln[600];path_of(p,sizeof p,"data\\files.txt");FILE*f=u8open(p,"rb");if(!f){ULOG("no data\\files.txt: the files are not checked");return 0;}
 int bad=0;while(fgets(ln,sizeof ln,f)){ln[strcspn(ln,"\r\n")]=0;u32 size,crc;int at=0;if(sscanf(ln,"%u %x %n",&size,&crc,&at)<2||!at||!ln[at])continue;
  for(char*s=ln+at;*s;s++)if(*s=='/')*s='\\';if(file_ok(ln+at,size,crc))continue;if(!bad++)snprintf(first,max,"%s",ln+at);if(bad<=20)ULOG("file missing or damaged: %s",ln+at);}
 fclose(f);if(bad)ULOG("%d files missing or damaged",bad);return bad;}
#define DL_PAGE L"https://github.com/dqfc/alterfive-mac/releases/latest"
#define DL_FILE "https://github.com/dqfc/alterfive-mac/releases/latest/download/AlterFiveGDPS-Windows.zip"
/* gets the newest release's zip and puts all of it in; 0 when that did not work. Closing the little window ends the game */
static int repair(void){volatile int state=0,pct=-1;int shown=-9;HWND h=CreateWindowExW(0,L"STATIC",L"",WS_CAPTION|WS_SYSMENU|WS_VISIBLE|SS_CENTER|SS_CENTERIMAGE,CW_USEDEFAULT,CW_USEDEFAULT,460,130,0,0,GetModuleHandleW(0),0);
 if(h){SetWindowTextW(h,L"AlterFive GDPS");SendMessageW(h,WM_SETFONT,(WPARAM)GetStockObject(DEFAULT_GUI_FONT),1);}
 plus_update_get(DL_FILE,&state,&pct);
 while(state<2){MSG m;while(PeekMessageW(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}if(h&&!IsWindow(h)){ULOG("repair: closed");TerminateProcess(GetCurrentProcess(),0);}
  if(pct!=shown&&h){shown=pct;wchar_t t[120];if(shown==-2)wcscpy(t,L"Unpacking the game's files...");else if(shown<0)wcscpy(t,L"Downloading the game's files...");else _snwprintf(t,120,L"Downloading the game's files: %d%%",shown);
   HDC d=GetDC(h);RECT r;GetClientRect(h,&r);FillRect(d,&r,GetSysColorBrush(COLOR_BTNFACE));SetBkMode(d,TRANSPARENT);SelectObject(d,GetStockObject(DEFAULT_GUI_FONT));DrawTextW(d,t,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE);ReleaseDC(h,d);}
  Sleep(30);}
 int ok=state==2&&put_in();staged=0;if(h)DestroyWindow(h);return ok;}
/* AF_REPAIR=yes/no/cancel answers for tests */
void files_check(void){char first[300]="";int n=bad_files(first,sizeof first);if(!n)return;char t[1200];const char*e=getenv("AF_REPAIR");int a;
 snprintf(t,sizeof t,"%d of the game's files %s missing or damaged%s\n\n%s\n\nIf the zip is still being extracted, choose Cancel, wait until that is done and start the game again.\n\n"
  "Download the game's files again now (about 310 MB)? Your save and config.ini are kept.\n\nYes: download and repair\nNo: start the game anyway\nCancel: close",n,n==1?"is":"are",n==1?":":", the first being:",first);
 if(e)a=*e=='y'?IDYES:*e=='c'?IDCANCEL:IDNO;else a=getenv("AF_NOBOX")?IDNO:MessageBoxA(0,t,"AlterFive GDPS",MB_ICONWARNING|MB_YESNOCANCEL);
 if(a==IDNO)return;if(a==IDCANCEL)TerminateProcess(GetCurrentProcess(),0);
 if(repair()&&relaunch())TerminateProcess(GetCurrentProcess(),0);
 if(!getenv("AF_NOBOX"))MessageBoxA(0,"The files could not be downloaded and put in.\n\nThe download page opens in your browser now. Get AlterFiveGDPS-Windows.zip there, right-click it, choose Extract All and start the game from the new folder.","AlterFive GDPS",MB_ICONERROR);
 ShellExecuteW(0,L"open",DL_PAGE,0,0,SW_SHOWNORMAL);TerminateProcess(GetCurrentProcess(),1);}
#else
/* Mac: curl and hdiutil, as the system has them */
const char*plat_bundle(void);   /* the .app folder, or 0 where there is none (Linux) */
static int safe(const char*s){return s&&!strchr(s,'\'');}
static int download(const char*url,const char*path,volatile int*pct){char c[1500],ln[512];long total=0,got=0;if(!safe(url)||!safe(path))return 0;
 snprintf(c,sizeof c,"curl -fsSL --max-time 30 -r 0-0 -D - -o /dev/null '%s' 2>/dev/null",url);FILE*p=popen(c,"r");
 if(p){while(fgets(ln,sizeof ln,p))if(!strncasecmp(ln,"content-range:",14)){char*s=strchr(ln,'/');if(s)total=atol(s+1);}pclose(p);}
 snprintf(c,sizeof c,"curl -fsSL --connect-timeout 30 '%s'",url);p=popen(c,"r");if(!p)return 0;FILE*f=fopen(path,"wb");int ok=f!=0;static char b[1<<16];size_t k;
 while(f&&(k=fread(b,1,sizeof b,p))>0){if(fwrite(b,1,k,f)!=k){ok=0;break;}got+=k;*pct=total?(int)((double)got*100/total):-1;}
 if(pclose(p)!=0)ok=0;if(f&&fclose(f))ok=0;if(total&&got!=total)ok=0;ULOG("update: downloaded %ld of %ld bytes",got,total);return ok;}
static int sh(const char*c){int r=system(c);ULOG("update: %s: %d",c,r);return r==0;}
static DWORD WINAPI job(void*a){Job*j=a;const char*app=plat_bundle();char dmg[1200],mnt[1200],c[4000];int ok=0;
 snprintf(dmg,sizeof dmg,"%s/update.dmg",save_dir);snprintf(mnt,sizeof mnt,"%s/update-disk",save_dir);
 if(!safe(app)||!safe(save_dir))ULOG("update: no app folder here");
 else if(download(j->url,dmg,j->pct)){*j->pct=-2;mkdir(mnt,0755);
  snprintf(c,sizeof c,"hdiutil attach -nobrowse -readonly -noautoopen -noverify -mountpoint '%s' '%s' >/dev/null 2>&1",mnt,dmg);
  if(sh(c)){snprintf(c,sizeof c,"rm -rf '%s.new' && ditto '%s/AlterFive GDPS.app' '%s.new'",app,mnt,app);ok=sh(c);
   snprintf(c,sizeof c,"hdiutil detach '%s' -force >/dev/null 2>&1",mnt);sh(c);}
  rmdir(mnt);}
 unlink(dmg);if(ok)staged=1;__sync_synchronize();*j->state=ok?2:3;free(j);return 0;}
void update_cleanup(void){}
/* a shell outside the game waits for it to end, then swaps the app folders and opens the new one */
void update_at_exit(void){if(!staged)return;staged=0;const char*app=plat_bundle();char c[4000];if(!safe(app))return;
 snprintf(c,sizeof c,"(while kill -0 %d 2>/dev/null; do sleep 0.2; done; rm -rf '%s.old'; mv '%s' '%s.old' && { mv '%s.new' '%s' || mv '%s.old' '%s'; }; rm -rf '%s.old'%s%s%s) >/dev/null 2>&1 &",
  (int)getpid(),app,app,app,app,app,app,app,app,restart_at>=0?"; open '":"",restart_at>=0?app:"",restart_at>=0?"'":"");
 sh(c);}
#endif
void plus_update_get(const char*url,volatile int*state,volatile int*pct){*pct=-1;
#ifdef AF_OWNER
 *state=3;return;   /* the owner's build is not the release's */
#endif
 if(staged){*state=2;return;}
 Job*j=calloc(1,sizeof*j);const char*o=getenv("AF_UPDATE_DL");if(!j){*state=3;return;}snprintf(j->url,sizeof j->url,"%s",o&&*o?o:url);j->state=state;j->pct=pct;*state=1;
 ULOG("update: getting %s",j->url);HANDLE t=CreateThread(0,1<<20,job,j,0,0);
#ifdef _WIN32
 if(t)CloseHandle(t);
#endif
 if(!t){free(j);*state=3;}}
void plus_update_poll(void){}
/* plus.c, once the update is unpacked: the game closes (saving, as always) a moment later and starts again */
void plus_update_restart(void){if(restart_at<0)restart_at=frame+20;}
int update_quit_now(void){frame++;return restart_at>=0&&frame>=restart_at;}
