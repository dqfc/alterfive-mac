/* Audio: MP3 music through the Windows ACM codec, WAV effects, waveOut mixer */
#include "rt.h"
#ifdef _WIN32
#include <mmsystem.h>
#include <mmreg.h>
#include <msacm.h>
#else
#define HACMSTREAM void*
#define acmStreamClose(s,f) plat_mp3_close(s)
#endif
#define RATE 44100
#define NB 4
#define BL 512
static CRITICAL_SECTION cs;
typedef struct Snd{char name[64];s16*pcm;u32 n,ch,rate;struct Snd*next;}Snd;static Snd*snds;
typedef struct{Snd*s;double pos,step;float gain,pan;int loop,paused,id;}Voice;static Voice vc[32];static int nextid=1;static float fxvol=1,musvol=1;
static struct{u8*d;u32 size,*fr,nfr,cur,spf,rate,ch;HACMSTREAM st;s16*pcm;u32 have,skip;double pos;int loop,on,paused;char name[128];}mu;
static const u16 brt[2][16]={{0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0},{0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0}};
static u32 frame(const u8*p,u32 left,u32*rate,u32*spf,u32*ch,u32*br){if(left<4||p[0]!=0xff||(p[1]&0xe6)!=0xe2)return 0;int v=p[1]>>3&3,b=p[2]>>4,s=p[2]>>2&3;if(v==1||s==3||!b||b==15)return 0;static const u32 sr[3]={44100,48000,32000};*rate=sr[s]>>(v==3?0:v==2?1:2);*spf=v==3?1152:576;*ch=p[3]>>6==3?1:2;*br=brt[v!=3][b]*1000;return(*spf/8)**br / *rate+(p[2]>>1&1);}
static void mus_close(void){if(mu.st){acmStreamClose(mu.st,0);}free(mu.d);free(mu.fr);free(mu.pcm);memset(&mu,0,sizeof mu);}
static int mus_open(const char*name){mus_close();mu.d=load_asset(name,&mu.size);if(!mu.d){LOG("music missing: %s",name);return 0;}
 u32 o=0,cap=0,r,sp,ch,br,first=0;if(mu.size>10&&!memcmp(mu.d,"ID3",3))o=10+(mu.d[6]<<21|mu.d[7]<<14|mu.d[8]<<7|mu.d[9]);
 while(o+4<mu.size){u32 l=frame(mu.d+o,mu.size-o,&r,&sp,&ch,&br);if(!l||o+l>mu.size||(mu.nfr&&r!=mu.rate)){o++;continue;}
  if(!mu.nfr){u32 r2,s2,c2,b2;if(!frame(mu.d+o+l,mu.size-o-l,&r2,&s2,&c2,&b2)){o++;continue;}if(!first){first=1;u32 x=o+(sp==1152?(ch==2?36:21):(ch==2?21:13));if(!memcmp(mu.d+x,"Xing",4)||!memcmp(mu.d+x,"Info",4)){o+=l;continue;}}mu.rate=r;mu.spf=sp;mu.ch=ch;}
  if(mu.nfr==cap)mu.fr=realloc(mu.fr,4*(cap=cap?cap*2:4096));mu.fr[mu.nfr++]=o;o+=l;}
 if(!mu.nfr){LOG("not an mp3: %s",name);mus_close();return 0;}
#ifdef _WIN32
 MPEGLAYER3WAVEFORMAT in={0};frame(mu.d+mu.fr[0],mu.size,&r,&sp,&ch,&br);in.wfx.wFormatTag=WAVE_FORMAT_MPEGLAYER3;in.wfx.cbSize=MPEGLAYER3_WFX_EXTRA_BYTES;in.wfx.nChannels=mu.ch;in.wfx.nSamplesPerSec=mu.rate;in.wfx.nAvgBytesPerSec=br/8;in.wfx.nBlockAlign=1;in.wID=MPEGLAYER3_ID_MPEG;in.fdwFlags=MPEGLAYER3_FLAG_PADDING_OFF;in.nBlockSize=mu.spf/8*br/mu.rate;in.nFramesPerBlock=1;in.nCodecDelay=0;
 WAVEFORMATEX out={WAVE_FORMAT_PCM,mu.ch,mu.rate,mu.rate*2*mu.ch,2*mu.ch,16,0};MMRESULT e=acmStreamOpen(&mu.st,0,&in.wfx,&out,0,0,0,0);if(e){LOG("MP3 codec unavailable (%u)",e);mus_close();return 0;}
#else
 mu.st=plat_mp3_open(mu.rate,mu.ch,mu.spf);if(!mu.st){LOG("MP3 decoder unavailable");mus_close();return 0;}
#endif
 mu.pcm=malloc(1<<18);snprintf(mu.name,sizeof mu.name,"%s",name);LOG("music %s: %u frames %u Hz %u ch",name,mu.nfr,mu.rate,mu.ch);return 1;}
static int mus_fill(void){/* decode next few frames */
 for(int tries=0;tries<12;tries++){if(mu.cur>=mu.nfr){if(!mu.loop)return 0;mu.cur=0;}u32 a=mu.fr[mu.cur],n=mu.cur+4<mu.nfr?4:mu.nfr-mu.cur;u32 e=mu.cur+n<mu.nfr?mu.fr[mu.cur+n]:mu.size;mu.cur+=n;
#ifdef _WIN32
  ACMSTREAMHEADER h={sizeof h};h.pbSrc=mu.d+a;h.cbSrcLength=e-a;h.pbDst=(u8*)mu.pcm;h.cbDstLength=1<<18;if(acmStreamPrepareHeader(mu.st,&h,0))return 0;acmStreamConvert(mu.st,&h,0);u32 got=h.cbDstLengthUsed/2/mu.ch;acmStreamUnprepareHeader(mu.st,&h,0);
#else
  int k_=plat_mp3(mu.st,mu.d,mu.fr+mu.cur-n,n,e,mu.pcm);u32 got=k_>0?k_:0;
#endif
  if(mu.skip){u32 k=mu.skip<got?mu.skip:got;mu.skip-=k;got-=k;memmove(mu.pcm,mu.pcm+k*mu.ch,got*2*mu.ch);}
  if(got){mu.have=got;return 1;}}return 0;}
static void mus_seek(double t){if(!mu.nfr)return;double f=t*mu.rate;if(f<0)f=0;u32 k=(u32)(f/mu.spf);if(k>=mu.nfr)k=mu.nfr-1;u32 pre=k<4?k:4;mu.cur=k-pre;mu.skip=(u32)(f-(double)mu.cur*mu.spf);mu.have=0;mu.pos=0;}
extern volatile LONG crashed;int minimized(void);
/* Minimized: silent, but everything plays on, so the music is still in time with the level when the window comes back. The change
   is spread over one block, to not click. */
static void mix(s16*o){if(crashed){memset(o,0,BL*4);return;}float b[BL*2];memset(b,0,sizeof b);EnterCriticalSection(&cs);
 if(mu.on&&!mu.paused){double st=(double)mu.rate/RATE;for(int i=0;i<BL;i++){while(mu.pos>=mu.have){mu.pos-=mu.have;if(!mus_fill()){mu.on=0;break;}}if(!mu.on)break;u32 p=(u32)mu.pos,q=p+1<mu.have?p+1:p;float f=(float)(mu.pos-p);int R_=mu.ch-1;b[2*i]+=(mu.pcm[p*mu.ch]*(1-f)+mu.pcm[q*mu.ch]*f)*musvol;b[2*i+1]+=(mu.pcm[p*mu.ch+R_]*(1-f)+mu.pcm[q*mu.ch+R_]*f)*musvol;mu.pos+=st;}}
 for(int k=0;k<32;k++){Voice*v=&vc[k];if(!v->s||v->paused)continue;float gl=v->gain*fxvol*(v->pan>0?1-v->pan:1),gr=v->gain*fxvol*(v->pan<0?1+v->pan:1);for(int i=0;i<BL;i++){if(v->pos>=v->s->n){if(v->loop)v->pos=0;else{v->s=0;break;}}u32 p=(u32)v->pos;b[2*i]+=v->s->pcm[p*v->s->ch]*gl;b[2*i+1]+=v->s->pcm[p*v->s->ch+v->s->ch-1]*gr;v->pos+=v->step;}}
 LeaveCriticalSection(&cs);static float g=1;float t=minimized()?0:1,d=(t-g)/(BL*2);for(int i=0;i<BL*2;i++){float s=b[i]>32767?32767:b[i]<-32768?-32768:b[i];o[i]=(s16)(s*(g+d*(i+1)));}g=t;}
static double peak;double audio_peak(void){double p=peak;peak=0;return p;}
#ifdef _WIN32
static HWAVEOUT wo;static HANDLE ev;
static DWORD WINAPI athr(void*x){static WAVEHDR h[NB];static s16 buf[NB][BL*2];SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_TIME_CRITICAL);for(int i=0;i<NB;i++){h[i].lpData=(char*)buf[i];h[i].dwBufferLength=BL*4;waveOutPrepareHeader(wo,&h[i],sizeof h[i]);h[i].dwFlags|=WHDR_DONE;}
 for(;;){for(int i=0;i<NB;i++){while(!(h[i].dwFlags&WHDR_DONE))WaitForSingleObject(ev,100);mix(buf[i]);for(int k=0;k<BL*2;k++)if(abs(buf[i][k])>peak)peak=abs(buf[i][k]);if(waveOutWrite(wo,&h[i],sizeof h[i])){h[i].dwFlags|=WHDR_DONE;Sleep(BL*1000/RATE);}}}return 0;}
void audio_init(void){InitializeCriticalSection(&cs);ev=CreateEventA(0,0,0,0);WAVEFORMATEX f={WAVE_FORMAT_PCM,2,RATE,RATE*4,4,16,0};MMRESULT e=waveOutOpen(&wo,WAVE_MAPPER,&f,(DWORD_PTR)ev,0,CALLBACK_EVENT);if(e){LOG("no audio device (%u)",e);wo=0;}CreateThread(0,0,athr,0,0,0);}
#else
static void mixp(s16*o){mix(o);for(int k=0;k<BL*2;k++)if(abs(o[k])>peak)peak=abs(o[k]);}
static DWORD silent(void*x){s16 b[BL*2];for(;;){mixp(b);Sleep(BL*1000/RATE);}return 0;}   /* no device: the music must still move on */
void audio_init(void){InitializeCriticalSection(&cs);if(!plat_audio(mixp,BL,RATE)){LOG("no audio device");CreateThread(0,0,silent,0,0,0);}}
#endif
static const char*bn(const char*p){const char*a=strrchr(p,'/');return a?a+1:p;}
static Snd*snd(const char*path){char n[64];snprintf(n,60,"%s",bn(path));for(Snd*s=snds;s;s=s->next)if(!strcmp(s->name,n))return s;char f[80];snprintf(f,sizeof f,"%s",n);char*d=strrchr(f,'.');if(d)strcpy(d,".wav");u32 sz;u8*b=load_asset(f,&sz);if(!b){LOG("effect missing: %s",f);return 0;}
 Snd*s=calloc(1,sizeof*s);strcpy(s->name,n);for(u32 o=12;o+8<sz;){u32 l=M32(b+o+4);if(!memcmp(b+o,"fmt ",4)){s->ch=M16(b+o+10);s->rate=M32(b+o+12);}if(!memcmp(b+o,"data",4)){if(l>sz-o-8)l=sz-o-8;s->pcm=(s16*)(b+o+8);s->n=l/2/s->ch;break;}o+=8+l+(l&1);}s->next=snds;snds=s;return s;}
#define E_ EnterCriticalSection(&cs)
#define L_ LeaveCriticalSection(&cs)
#define SA(x) O(_ZN13CocosDenshion17SimpleAudioEngine##x)
int keep_music;   /* set while practice mode is switched on in an editor level, see main.c */
SA(19playBackgroundMusicEPKcb){if(keep_music)return;const char*n=bn(S(1));E_;if(strcmp(mu.name,n)||!mu.d)mus_open(n);mu.loop=A(2)&1;mus_seek(0);mu.on=mu.d!=0;mu.paused=0;L_;}
SA(22preloadBackgroundMusicEPKc){const char*n=bn(S(1));E_;if(!mu.on&&(strcmp(mu.name,n)||!mu.d))mus_open(n);L_;}
SA(19stopBackgroundMusicEb){E_;mu.on=0;L_;}SA(20pauseBackgroundMusicEv){if(!keep_music)mu.paused=1;}SA(21resumeBackgroundMusicEv){mu.paused=0;}SA(21rewindBackgroundMusicEv){E_;mus_seek(0);mu.on=mu.d!=0;mu.paused=0;L_;}
SA(22setBackgroundMusicTimeEf){E_;mus_seek(F(1));L_;}SA(23willPlayBackgroundMusicEv){RET(0);}SA(24isBackgroundMusicPlayingEv){RET(mu.on&&!mu.paused);}
SA(24getBackgroundMusicVolumeEv){RET(f2u(musvol));}SA(24setBackgroundMusicVolumeEf){float v=F(1);musvol=v<0?0:v>1?1:v;}SA(16getEffectsVolumeEv){RET(f2u(fxvol));}SA(16setEffectsVolumeEf){float v=F(1);fxvol=v<0?0:v>1?1:v;}
SA(13preloadEffectEPKc){E_;snd(S(1));L_;}SA(12unloadEffectEPKc){}
SA(10playEffectEPKcbfff){E_;Snd*s=snd(S(1));int id=0;if(s){int k=0;for(int i=0;i<32;i++)if(!vc[i].s){k=i;break;}float pi=F(3),pan=F(4),g=F(5);if(!(pi>0.05f&&pi<8))pi=1;Voice*v=&vc[k];v->pos=0;v->step=(double)s->rate/RATE*pi;v->gain=g;v->pan=pan;v->loop=A(2)&1;v->paused=0;v->id=id=nextid++;v->s=s;}L_;RET(id);}
#define EACH(c_,x) E_;for(int i=0;i<32;i++){Voice*v=&vc[i];if(v->s&&(c_)){x;}}L_
SA(10stopEffectEj){u32 id=A(1);EACH(v->id==id,v->s=0);}SA(11pauseEffectEj){u32 id=A(1);EACH(v->id==id,v->paused=1);}SA(12resumeEffectEj){u32 id=A(1);EACH(v->id==id,v->paused=0);}
SA(14stopAllEffectsEv){EACH(1,v->s=0);}SA(15pauseAllEffectsEv){EACH(1,v->paused=1);}SA(16resumeAllEffectsEv){EACH(1,v->paused=0);}SA(3endEv){E_;mu.on=0;L_;}
void audio_suspend(int on){static int was;if(on){was=mu.paused;mu.paused=1;}else mu.paused=was;}
