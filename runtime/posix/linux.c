/* Linux window for testing the 64-bit build before it goes to a Mac. Not shipped. */
#include "win.h"
#include <SDL2/SDL.h>
#include <cairo/cairo.h>
#include <libavcodec/avcodec.h>
#include <semaphore.h>
void logf_(const char*,...);int plat_w=1280,plat_h=720;static SDL_Window*w;static SDL_GLContext gc;
void plat_gl(int vs){SDL_GL_MakeCurrent(w,gc);SDL_GL_SetSwapInterval(vs);}void plat_swap(void){SDL_GL_SwapWindow(w);}void*plat_proc(const char*n){return SDL_GL_GetProcAddress(n);}int plat_screen_h(void){return 720;}static int mini;int plat_minimized(void){return mini;}
void plat_fullscreen(void){}void plat_test(const char*s){if(!strcmp(s,"min"))mini=1;if(!strcmp(s,"restore"))mini=0;}void plat_url(const char*u){logf_("would open %s",u);}void plat_box(const char*t,const char*s){fprintf(stderr,"[%s] %s\n",t,s);}int plat_pick(int s,const char*t,const char*e,const char*n,char*o,int k){return 0;}
int plat_fetch(const char*u,char*out,int n){char c[600];snprintf(c,sizeof c,"curl -fsSL --max-time 15 '%s'",u);FILE*f=popen(c,"r");out[0]=0;if(!f)return 0;int k=fread(out,1,n-1,f);out[k>0?k:0]=0;return pclose(f)==0;}
void plat_pictures(char*p,int n){const char*h=getenv("HOME");snprintf(p,n,"%s/Pictures",h?h:".");}
void plat_ini(char*p,int n){extern char exe_dir[];snprintf(p,n,"%s/config.ini",exe_dir);}
unsigned char*plat_text(const char*s,const char*font,int size,int bold,int al,int va,int*pw,int*ph){cairo_surface_t*q=cairo_image_surface_create(CAIRO_FORMAT_A8,1,1);cairo_t*c=cairo_create(q);cairo_text_extents_t e;cairo_select_font_face(c,"sans",0,bold);cairo_set_font_size(c,size);cairo_text_extents(c,s,&e);int W=*pw?*pw:(int)e.x_advance+2,H=*ph?*ph:size*5/4+1;cairo_destroy(c);cairo_surface_destroy(q);
 q=cairo_image_surface_create(CAIRO_FORMAT_A8,W,H);c=cairo_create(q);cairo_select_font_face(c,"sans",0,bold);cairo_set_font_size(c,size);cairo_move_to(c,al==2?(W-e.x_advance)/2:al==1?W-e.x_advance:0,size);cairo_show_text(c,s);cairo_surface_flush(q);unsigned char*o=lo_malloc(W*H),*d=cairo_image_surface_get_data(q);int st=cairo_image_surface_get_stride(q);for(int y=0;y<H;y++)memcpy(o+y*W,d+y*st,W);cairo_destroy(c);cairo_surface_destroy(q);*pw=W;*ph=H;return o;}
typedef struct{AVCodecContext*c;AVPacket*p;AVFrame*f;int ch;}Mp;
void*plat_mp3_open(int r,int ch,int spf){Mp*m=lo_calloc(1,sizeof*m);m->c=avcodec_alloc_context3(avcodec_find_decoder(AV_CODEC_ID_MP3));m->c->sample_rate=r;avcodec_open2(m->c,0,0);m->p=av_packet_alloc();m->f=av_frame_alloc();m->ch=ch;return m;}
void plat_mp3_close(void*x){Mp*m=x;avcodec_free_context(&m->c);av_packet_free(&m->p);av_frame_free(&m->f);lo_free(m);}
int plat_mp3(void*x,const unsigned char*d,const uint32_t*fr,int n,uint32_t end,short*o){Mp*m=x;int k=0;for(int i=0;i<n;i++){int l=(i+1<n?fr[i+1]:end)-fr[i];av_new_packet(m->p,l);memcpy(m->p->data,d+fr[i],l);avcodec_send_packet(m->c,m->p);av_packet_unref(m->p);while(!avcodec_receive_frame(m->c,m->f)){for(int j=0;j<m->f->nb_samples;j++)for(int h=0;h<m->ch;h++){float v=((float*)m->f->data[h])[j]*32767;o[k*m->ch+h]=v>32767?32767:v<-32768?-32768:v;if(h==m->ch-1)k++;}}}return k;}
int plat_audio(void(*m)(short*),int n,int r){return 0;}
int main(int c,char**v){char d[4097];lo_init();if(!realpath(getenv("AF_DATA")?getenv("AF_DATA"):"dist",d))return 1;SDL_Init(SDL_INIT_VIDEO);SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE,8);w=SDL_CreateWindow("AlterFive GDPS",0,0,1280,720,SDL_WINDOW_OPENGL);gc=SDL_GL_CreateContext(w);if(!gc){puts(SDL_GetError());return 1;}SDL_GL_MakeCurrent(w,0);
 game_start(d,getenv("AF_SAVE"));SDL_Event e;for(;;){if(SDL_WaitEvent(&e)&&e.type==SDL_QUIT)PostMessageW(0,WM_CLOSE,0,0);}}
const char*plat_bundle(void){return 0;}   /* no app folder: updates open in the browser */
