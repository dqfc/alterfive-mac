/* GDShare .gmd files: an XML dictionary of one level, with the level itself (k4) gzipped and in URL-safe base64.
   Levels from newer Geometry Dash versions are turned into what this game's own editor writes: the two start colours, and objects
   with keys 1-11 (and 20, the editor layer). Objects it has no picture for are left out. */
#include "rt.h"
#ifdef _WIN32
#include <commdlg.h>
#endif
FARPROC zf(const char*n);
#define MAXF (64u<<20)
typedef struct{const u8*in;u32 nin;unsigned long tin;u8*out;u32 nout;unsigned long tout;const char*msg;void*st,*za,*zfr,*op;int dt;unsigned long ad,rs;}ZS;
typedef struct{char*p;u32 n,cap;}Buf;
static int put(Buf*b,const void*s,u32 n){if(b->n+n+1>b->cap){u32 c=(b->n+n+1)*2;char*q=realloc(b->p,c);if(!q)return 0;b->p=q;b->cap=c;}memcpy(b->p+b->n,s,n);b->n+=n;b->p[b->n]=0;return 1;}
static int puts_(Buf*b,const char*s){return put(b,s,strlen(s));}
/* gzip or zlib data */
static char*unzip(const u8*in,u32 n,u32*size){ZS s;memset(&s,0,sizeof s);Buf b={0};static u8 t[65536];s.in=in;s.nin=n;
 if(((int __cdecl(*)(ZS*,int,const char*,int))zf("inflateInit2_"))(&s,47,"1.2.11",sizeof s))return 0;int r;
 do{s.out=t;s.nout=sizeof t;r=((int __cdecl(*)(ZS*,int))zf("inflate"))(&s,0);if((r!=0&&r!=1)||b.n>MAXF||!put(&b,t,sizeof t-s.nout)){r=-1;break;}}while(r!=1&&(s.nin||!s.nout));
 ((int __cdecl(*)(ZS*))zf("inflateEnd"))(&s);if(r!=1){free(b.p);return 0;}*size=b.n;return b.p;}
/* wbits: 31 = gzip, 15 = zlib (the screenshots in main.c) */
char*zip(const void*in,u32 n,u32*size,int level,int wbits){ZS s;memset(&s,0,sizeof s);u32 cap=n+n/1000+200;u8*o=malloc(cap);if(!o)return 0;s.in=(u8*)in;s.nin=n;s.out=o;s.nout=cap;
 int r=((int __cdecl(*)(ZS*,int,int,int,int,int,const char*,int))zf("deflateInit2_"))(&s,level,8,wbits,8,0,"1.2.11",sizeof s);if(r){free(o);return 0;}
 r=((int __cdecl(*)(ZS*,int))zf("deflate"))(&s,4);((int __cdecl(*)(ZS*))zf("deflateEnd"))(&s);if(r!=1){free(o);return 0;}*size=s.tout;return(char*)o;}
static u8*unb64(const char*s,u32*size){u32 n=strlen(s),k=0,v=0,bits=0;u8*o=malloc(n*3/4+4);if(!o)return 0;
 for(;*s;s++){int c=*s,d;if(c>='A'&&c<='Z')d=c-'A';else if(c>='a'&&c<='z')d=c-'a'+26;else if(c>='0'&&c<='9')d=c-'0'+52;else if(c=='-'||c=='+')d=62;else if(c=='_'||c=='/')d=63;else if(c=='=')break;else if(c<=32)continue;else{free(o);return 0;}
  v=v<<6|d;bits+=6;if(bits>=8){bits-=8;o[k++]=v>>bits;}}
 o[k]=0;*size=k;return o;}
static int put64(Buf*b,const u8*s,u32 n){static const char a[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
 for(u32 i=0;i<n;i+=3){u32 v=s[i]<<16|(i+1<n?s[i+1]<<8:0)|(i+2<n?s[i+2]:0);char o[4]={a[v>>18],a[v>>12&63],i+1<n?a[v>>6&63]:'=',i+2<n?a[v&63]:'='};if(!put(b,o,4))return 0;}return 1;}
/* the text of the value that follows key k; 0 if there is none */
static char*value(const char*x,const char*k){char t[2][40];snprintf(t[0],40,"<k>%s</k>",k);snprintf(t[1],40,"<key>%s</key>",k);const char*p=0;for(int i=0;i<2&&!p;i++)if((p=strstr(x,t[i])))p+=strlen(t[i]);if(!p)return 0;
 while(*p&&*p<=32)p++;if(*p++!='<')return 0;const char*e=strchr(p,'>');if(!e)return 0;if(e[-1]=='/')return _strdup("");p=e+1;e=strchr(p,'<');if(!e)return 0;
 char*o=malloc(e-p+1),*w=o;if(!o)return 0;static const struct{const char*s;char c;}en[]={{"&amp;",'&'},{"&lt;",'<'},{"&gt;",'>'},{"&quot;",'"'},{"&apos;",'\''}};
 while(p<e){if(*p=='&'){int i;for(i=0;i<5&&strncmp(p,en[i].s,strlen(en[i].s));i++);if(i<5){*w++=en[i].c;p+=strlen(en[i].s);continue;}if(p[1]=='#'){char*q;long v=p[2]=='x'?strtol(p+3,&q,16):strtol(p+2,&q,10);if(*q==';'&&q<e){*w++=v>0&&v<127?(char)v:'?';p=q+1;continue;}}}*w++=*p++;}
 *w=0;return o;}
static void keep(char*s,const char*also,u32 max){char*w=s;for(char*p=s;*p&&(u32)(w-s)<max;p++)if((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||(*p&&strchr(also,*p)))*w++=*p;*w=0;while(w>s&&w[-1]==' ')*--w=0;}
/* the text that s is the base64 of, or 0 if it is just text */
static char*text64(const char*s){u32 m;if(strlen(s)<4||strlen(s)%4||strchr(s,' '))return 0;u8*d=unb64(s,&m);if(!d)return 0;int ok=m>0;for(u32 i=0;i<m;i++)if((d[i]<32&&d[i]!=10&&d[i]!=13)||d[i]==127)ok=0;
 if(ok&&MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(char*)d,-1,0,0))return(char*)d;free(d);return 0;}
static int clamp8(int v){return v<0?0:v>255?255:v;}
typedef struct{char name[24],desc[160];int song,custom_song,objects,skipped;float last_x;char*level;}Gmd;
/* the start colours of a 1.x header, or of a 2.x one (kS38: channels split by |, each "1_r_2_g_3_b_..._6_channel") */
static void colours(const char*h,int*c){
 const char*p=strstr(h,"kS38,");if(p&&(p==h||p[-1]==',')){for(p+=5;*p&&*p!=',';){int r=-1,g=-1,b=-1,id=0;while(*p&&*p!='|'&&*p!=','){int k=strtol(p,(char**)&p,10);if(*p!='_')break;p++;int v=strtol(p,(char**)&p,10);if(k==1)r=v;else if(k==2)g=v;else if(k==3)b=v;else if(k==6)id=v;while(*p&&*p!='_'&&*p!='|'&&*p!=',')p++;if(*p=='_')p++;}
   if((id==1000||id==1001)&&r>=0&&g>=0&&b>=0){int*o=c+(id-1000)*3;o[0]=r;o[1]=g;o[2]=b;}while(*p&&*p!='|'&&*p!=',')p++;if(*p=='|')p++;}return;}
 for(int i=0;i<6;i++){char k[8];sprintf(k,"kS%d,",i+1);for(p=h;(p=strstr(p,k));p++)if(p==h||p[-1]==','){c[i]=atoi(p+strlen(k));break;}}
 static const char*const s19[2]={"kS29,","kS30,"};for(int i=0;i<2;i++)for(p=h;(p=strstr(p,s19[i]));p++)if(p==h||p[-1]==','){int r,g,b;if(sscanf(p+5,"1_%d_2_%d_3_%d",&r,&g,&b)==3){c[i*3]=r;c[i*3+1]=g;c[i*3+2]=b;}break;}}
static int convert(char*lv,Gmd*g,int(*known)(int)){
 Buf o={0};char*end=strchr(lv,';');if(end)*end++=0;int c[6]={40,125,255,0,102,255};colours(lv,c);char t[160];
 snprintf(t,sizeof t,"kS1,%d,kS2,%d,kS3,%d,kS4,%d,kS5,%d,kS6,%d,kA1,%d",clamp8(c[0]),clamp8(c[1]),clamp8(c[2]),clamp8(c[3]),clamp8(c[4]),clamp8(c[5]),g->song);puts_(&o,t);
 for(char*s=end;s&&*s;){char*nx=strchr(s,';');if(nx)*nx++=0;const char*v[21]={0};int target=1;
  for(char*p=s;*p;){int k=strtol(p,&p,10);if(*p!=',')break;char*q=++p;while(*p&&*p!=',')p++;if(*p)*p++=0;if(k>0&&k<21&&!v[k])v[k]=q;if(k==23)target=atoi(q);}
  s=nx;if(!v[1])continue;int id=atoi(v[1]);
  if(id==899)id=target==1000?29:target==1001?30:target==1002?104:target==1004?105:0;                      /* 2.x colour trigger */
  if(id<=0||!v[2]||!v[3]||!known(id)){g->skipped++;continue;}
  /* left of the start (2.x allows it) this game's editor would look for the object's section forever */
  float x=atof(v[2]),y=atof(v[3]);if(!(x>=0&&x<=1e6&&y>=-1e5&&y<=1e5)){g->skipped++;continue;}
  int n=snprintf(t,sizeof t,";1,%d,2,%d,3,%d",id,(int)floorf(x+.5f),(int)floorf(y+.5f));
  if(v[4]&&atoi(v[4]))n+=sprintf(t+n,",4,1");if(v[5]&&atoi(v[5]))n+=sprintf(t+n,",5,1");if(v[6]&&atoi(v[6]))n+=sprintf(t+n,",6,%d",atoi(v[6])%360);
  if(id==29||id==30||id==104||id==105){   /* background, ground, line and object colour triggers */
   float d=v[10]?atof(v[10]):0;if(!(d>=0&&d<=1000))d=0;for(int i=7;i<10;i++)n+=sprintf(t+n,",%d,%d",i,v[i]?clamp8(atoi(v[i])):255);n+=sprintf(t+n,",10,%.1f,11,%d",d,v[11]?atoi(v[11])!=0:0);}
  if(v[20]&&atoi(v[20])>0)sprintf(t+n,",20,%d",atoi(v[20])>9999?9999:atoi(v[20]));
  if(!puts_(&o,t)){free(o.p);return 0;}g->objects++;if(x>g->last_x)g->last_x=x;}
 puts_(&o,";");g->level=o.p;return o.p!=0;}
/* 0 on success, otherwise a message for the player. known(id): does this game have that object; songs: how many built-in songs */
const char*gmd_read(const wchar_t*file,Gmd*g,int(*known)(int),int songs){
 memset(g,0,sizeof*g);FILE*f=_wfopen(file,L"rb");if(!f)return "The file could not be opened.";
 fseek(f,0,SEEK_END);long n=ftell(f);fseek(f,0,SEEK_SET);if(n<10||n>(long)MAXF){fclose(f);return "This is not a .gmd level file.";}
 char*x=malloc(n+1);if(!x||fread(x,1,n,f)!=(size_t)n){fclose(f);free(x);return "The file could not be read.";}fclose(f);x[n]=0;u32 k;
 if((u8)x[0]==0x1f&&(u8)x[1]==0x8b||x[0]==0x78){char*y=unzip((u8*)x,n,&k);free(x);x=y;if(!x)return "The file is damaged.";}
 const char*err=0;char*s=value(x,"k4");if(!s)err=strstr(x,"<k>k2</k>")||strstr(x,"<key>k2</key>")?"There is no level data in this file.":"This is not a .gmd level file.";
 if(!err&&!*s)err="There is no level data in this file.";
 if(!err&&!strchr(s,';')){u32 m=0;u8*z=unb64(s,&m);free(s);s=z&&m>2?unzip(z,m,&k):0;free(z);if(!s||!*s)err="The level data is damaged.";}
 if(!err&&strncmp(s,"kS",2)&&strncmp(s,"kA",2)&&strncmp(s,"1,",2)&&*s!=';'&&!strstr(s,";1,"))err="The level data is damaged.";
 if(!err){char*v=value(x,"k2");snprintf(g->name,sizeof g->name,"%s","");if(v){keep(v,"-.,!?()'+*$ ",20);strcpy(g->name,v);free(v);}if(!*g->name)strcpy(g->name,"Unnamed");
  if((v=value(x,"k3"))){for(int i=0;i<2;i++){char*d=text64(v);if(!d)break;free(v);v=d;}   /* downloaded levels have it encoded twice */
   keep(v,".,-!? ",140);strcpy(g->desc,v);free(v);}
  if((v=value(x,"k8"))){g->song=atoi(v);free(v);}if(g->song<0||g->song>=songs)g->song=0;if((v=value(x,"k45"))){g->custom_song=atoi(v)>0;free(v);}
  if(!convert(s,g,known))err="Not enough memory for this level.";else if(!g->objects&&g->skipped){free(g->level);g->level=0;err="None of this level's objects can be used in this version.";}}
 free(s);free(x);return err;}
static int text(Buf*b,const char*s){for(;*s;s++){const char*e=*s=='&'?"&amp;":*s=='<'?"&lt;":*s=='>'?"&gt;":*s=='"'?"&quot;":0;if(e?!puts_(b,e):!put(b,s,1))return 0;}return 1;}
const char*gmd_write(const wchar_t*file,const char*name,const char*desc,const char*by,const char*level,int song){
 u32 n;char*z=strncmp(level,"H4sI",4)?zip(level,strlen(level),&n,9,31):0;Buf b={0};char t[64];
 puts_(&b,"<?xml version=\"1.0\"?><plist version=\"1.0\" gjver=\"2.0\"><dict><k>kCEK</k><i>4</i><k>k2</k><s>");text(&b,name);
 if(*desc){puts_(&b,"</s><k>k3</k><s>");put64(&b,(u8*)desc,strlen(desc));}puts_(&b,"</s><k>k4</k><s>");if(z)put64(&b,(u8*)z,n);else puts_(&b,level);puts_(&b,"</s>");
 if(*by){puts_(&b,"<k>k5</k><s>");text(&b,by);puts_(&b,"</s>");}
 if(song){sprintf(t,"<k>k8</k><i>%d</i>",song);puts_(&b,t);}int ok=puts_(&b,"<k>k13</k><t /><k>k21</k><i>2</i></dict></plist>")&&(z||!strncmp(level,"H4sI",4));free(z);
 if(!ok){free(b.p);return "Not enough memory for this level.";}
 /* written next to the target first, so a full disk cannot leave half a level in place of a good file */
 wchar_t tmp[2100];_snwprintf(tmp,2100,L"%ls.tmp",file);tmp[2099]=0;FILE*f=_wfopen(tmp,L"wb");if(!f){free(b.p);return "The file could not be created there.";}
 ok=fwrite(b.p,1,b.n,f)==b.n;if(fflush(f))ok=0;if(fclose(f))ok=0;free(b.p);if(ok&&!MoveFileExW(tmp,file,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))ok=0;if(!ok)_wremove(tmp);
 return ok?0:"The file could not be written.";}
#ifndef _WIN32
int gmd_pick(HWND owner,wchar_t*file,int n,const char*save_name){char p[4096],k[80];const char*t=getenv(save_name?"AF_GMD_SAVE":"AF_GMD_OPEN");if(t)snprintf(p,sizeof p,"%s",t);
 else{int i=0;for(const char*s=save_name?save_name:"";*s&&i<60;s++)k[i++]=(u8)*s<32||(u8)*s>126||strchr(":/\\",*s)||(*s=='.'&&!i)?'_':*s;while(i&&k[i-1]==' ')i--;k[i]=0;strcat(i?k:strcpy(k,"level"),".gmd");
  if(!plat_pick(save_name!=0,save_name?"Export level":"Import level","gmd",k,p,sizeof p))return 0;}
 return MultiByteToWideChar(CP_UTF8,0,p,-1,file,n);}
#else
static const wchar_t filter[]=L"Geometry Dash level (*.gmd)\0*.gmd\0All files\0*.*\0";
int gmd_pick(HWND owner,wchar_t*file,int n,const char*save_name){const wchar_t*t=_wgetenv(save_name?L"AF_GMD_SAVE":L"AF_GMD_OPEN");if(t){wcsncpy(file,t,n-1);file[n-1]=0;return 1;}
 int k=0;if(save_name){for(const char*p=save_name;*p&&k<60;p++)file[k++]=(u8)*p<32||(u8)*p>126||strchr("<>:\"/\\|?*",*p)?'_':*p;while(k&&(file[k-1]=='.'||file[k-1]==' '))k--;if(!k)wcscpy(file,L"level"),k=5;wcscpy(file+k,L".gmd");}else *file=0;
 OPENFILENAMEW o;memset(&o,0,sizeof o);o.lStructSize=sizeof o;o.hwndOwner=owner;o.lpstrFile=file;o.nMaxFile=n;o.lpstrFilter=filter;o.lpstrDefExt=L"gmd";o.lpstrTitle=save_name?L"Export level":L"Import level";
 o.Flags=OFN_HIDEREADONLY|OFN_NOCHANGEDIR|OFN_EXPLORER|(save_name?OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST:OFN_FILEMUSTEXIST);return save_name?GetSaveFileNameW(&o):GetOpenFileNameW(&o);}
#endif
