/* Import of save packages made by the Android companion app (.afsave: a zip with manifest.txt and the CC*.dat files).
   The package is checked completely and staged in <save dir>\import_pending; import_apply() swaps it in at the next launch,
   because the running game writes its own save again when it closes. */
#include "rt.h"
#ifdef _WIN32
#include <commdlg.h>
#endif
FARPROC zf(const char*n);
static const char*const names[]={"CCGameManager.dat","CCLocalLevels.dat","CCGameStore.dat"};
#define NF 3
#define MAXF (64u<<20)
typedef struct{const u8*in;u32 nin;unsigned long tin;u8*out;u32 nout;unsigned long tout;const char*msg;void*st,*za,*zfr,*op;int dt;unsigned long ad,rs;}ZS;
static u32 rd16(const u8*p){return p[0]|p[1]<<8;}static u32 rd32(const u8*p){return rd16(p)|rd16(p+2)<<16;}
static wchar_t*wide(const char*s,wchar_t*b,int n){if(!MultiByteToWideChar(CP_UTF8,0,s,-1,b,n))*b=0;return b;}
static void path(char*o,const char*dir,const char*f){snprintf(o,1400,"%s%s%s%s%s",save_dir,*dir?SEP:"",dir,f?SEP:"",f?f:"");}
/* returns 1 ok, 0 not present, -1 damaged */
static int zip_get(const u8*z,u32 n,const char*name,u8**out,u32*size){
 if(n<22)return -1;u32 e=n-22,lo=n>65557?n-65557:0;while(rd32(z+e)!=0x06054b50){if(e==lo)return -1;e--;}
 u32 cnt=rd16(z+e+10),o=rd32(z+e+16);
 for(u32 i=0;i<cnt;i++){if(o>n||n-o<46||rd32(z+o)!=0x02014b50)return -1;
  u32 m=rd16(z+o+10),crc=rd32(z+o+16),cs=rd32(z+o+20),us=rd32(z+o+24),nl=rd16(z+o+28),xl=rd16(z+o+30),cl=rd16(z+o+32),lh=rd32(z+o+42);
  if(n-o-46<nl)return -1;
  if(nl==strlen(name)&&!memcmp(z+o+46,name,nl)){
   if(lh>n||n-lh<30||rd32(z+lh)!=0x04034b50)return -1;u32 d=30+rd16(z+lh+26)+rd16(z+lh+28);if(n-lh<d)return -1;d+=lh;
   if(cs>n-d||us>MAXF||(m==0&&cs!=us)||(m!=0&&m!=8))return -1;
   u8*b=malloc(us+1);if(!b)return -1;b[us]=0;
   if(m==0)memcpy(b,z+d,us);
   else{ZS s;memset(&s,0,sizeof s);s.in=z+d;s.nin=cs;s.out=b;s.nout=us;
    int r=((int __cdecl(*)(ZS*,int,const char*,int))zf("inflateInit2_"))(&s,-15,"1.2.11",sizeof s);
    if(r==0){u8 pad;if(!us){s.out=&pad;s.nout=1;}r=((int __cdecl(*)(ZS*,int))zf("inflate"))(&s,4);((int __cdecl(*)(ZS*))zf("inflateEnd"))(&s);}
    if(r!=1||s.tout!=us){free(b);return -1;}}
   if(((u32 __cdecl(*)(u32,const u8*,u32))zf("crc32"))(0,b,us)!=crc){free(b);return -1;}
   *out=b;*size=us;return 1;}
  if(n-o-46<nl+xl+cl)return -1;o+=46+nl+xl+cl;}
 return 0;}
static int is_plist(const u8*b,u32 n){while(n&&(b[n-1]<=32))n--;return n>20&&!strncmp((char*)b,"<?xml",5)&&strstr((char*)b,"<plist")&&!memcmp(b+n-8,"</plist>",8)&&strlen((char*)b)>=n;}
static int put(const char*p,const void*b,u32 n){FILE*f=u8open(p,"wb");if(!f)return 0;int ok=fwrite(b,1,n,f)==n;if(fflush(f))ok=0;if(fclose(f))ok=0;return ok;}
/* 0 on success, otherwise a message for the player */
const char*import_package(const wchar_t*file){
 FILE*f=_wfopen(file,L"rb");if(!f)return "The file could not be opened.";
 fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);if(n<22||n>(long)MAXF){fclose(f);return "This is not an AlterFive save package.";}
 u8*z=malloc(n),*d[NF]={0},*mf=0;u32 s[NF],ms;const char*err=0;if(!z||fread(z,1,n,f)!=n)err="The file could not be read.";fclose(f);
 if(!err&&(zip_get(z,n,"manifest.txt",&mf,&ms)!=1||strncmp((char*)mf,"alterfive-save 1\n",17)))err="This is not an AlterFive save package.";
 for(int i=0;i<NF&&!err;i++){int r=zip_get(z,n,names[i],&d[i],&s[i]);if(r<0||(r&&!is_plist(d[i],s[i])))err="The save package is damaged.";else if(!r&&!i)err="The package has no game data in it.";}
 if(!err){char p[1400];wchar_t w[1400];path(p,"import_pending",0);CreateDirectoryW(wide(p,w,1400),0);
  path(p,"import_pending","ready");_wremove(wide(p,w,1400));
  for(int i=0;i<NF&&!err;i++){path(p,"import_pending",names[i]);if(!d[i])_wremove(wide(p,w,1400));else if(!put(p,d[i],s[i]))err="The save data could not be written.";}
  path(p,"import_pending","ready");if(!err&&!put(p,"1",1))err="The save data could not be written.";}
 LOG("import %s",err?err:"staged");free(z);free(mf);for(int i=0;i<NF;i++)free(d[i]);return err;}
/* called before the game starts */
void import_apply(void){char p[1400],q[1400],bk[64];wchar_t a[1400],b[1400];
 path(p,"import_pending","ready");if(GetFileAttributesW(wide(p,a,1400))==INVALID_FILE_ATTRIBUTES)return;
 SYSTEMTIME t;GetLocalTime(&t);snprintf(bk,sizeof bk,"backup-%04d%02d%02d-%02d%02d%02d",t.wYear,t.wMonth,t.wDay,t.wHour,t.wMinute,t.wSecond);
 path(p,bk,0);CreateDirectoryW(wide(p,a,1400),0);
 for(int i=0;i<NF;i++){path(p,"",names[i]);path(q,bk,names[i]);if(GetFileAttributesW(wide(p,a,1400))!=INVALID_FILE_ATTRIBUTES&&!CopyFileW(a,wide(q,b,1400),0)){LOG("import: backup failed, save left unchanged");return;}}
 for(int i=0;i<NF;i++){path(q,"import_pending",names[i]);path(p,"",names[i]);if(GetFileAttributesW(wide(q,a,1400))!=INVALID_FILE_ATTRIBUTES&&!MoveFileExW(a,wide(p,b,1400),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){LOG("import: could not replace %s, will retry next launch",names[i]);return;}}
 path(p,"import_pending","ready");_wremove(wide(p,a,1400));path(p,"import_pending",0);RemoveDirectoryW(wide(p,a,1400));
 LOG("import: save replaced, previous one kept in %s",bk);}
#ifndef _WIN32
int import_pick(HWND owner,wchar_t*file,int n){char p[4096];const char*t=getenv("AF_IMPORT");if(t)snprintf(p,sizeof p,"%s",t);else if(!plat_pick(0,"Import AlterFive save package","afsave",0,p,sizeof p))return 0;return MultiByteToWideChar(CP_UTF8,0,p,-1,file,n);}
#else
int import_pick(HWND owner,wchar_t*file,int n){const wchar_t*t=_wgetenv(L"AF_IMPORT");if(t){wcsncpy(file,t,n-1);file[n-1]=0;return 1;}
 *file=0;OPENFILENAMEW o;memset(&o,0,sizeof o);o.lStructSize=sizeof o;o.hwndOwner=owner;o.lpstrFile=file;o.nMaxFile=n;o.lpstrTitle=L"Import AlterFive save package";
 o.lpstrFilter=L"AlterFive save package (*.afsave)\0*.afsave;*.zip\0All files\0*.*\0";o.Flags=OFN_FILEMUSTEXIST|OFN_HIDEREADONLY|OFN_NOCHANGEDIR|OFN_EXPLORER;
 return GetOpenFileNameW(&o);}
#endif
