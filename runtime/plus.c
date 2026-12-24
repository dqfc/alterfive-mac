/* AlterFive Plus: editor additions, shared by the desktop build and the Android library (see plus.h).
   Delete tab: Select All / Left / Right, Filter, Align X / Y, and switches for Hitboxes, Animations, Portal grounds.
   Edit tab, page 3: four 1/60-block move arrows. Editor grid: 40 cells below the ground. Editor layers (key 20). */
#include "plus.h"
#ifdef PLUS_DESKTOP
#include <stdio.h>
#include <stdlib.h>
#endif

/* ---- small helpers */
static PPt pt(float x,float y){PPt p;memset(&p,0,sizeof p);G(_ZN7cocos2d7CCPointC1Eff,(u32)&p,f2u(x),f2u(y));return p;}
static float px(u32 n){return u2f(G(_ZN7cocos2d6CCNode12getPositionXEv,n));}
static float py(u32 n){return u2f(G(_ZN7cocos2d6CCNode12getPositionYEv,n));}
static void setpos(u32 n,float x,float y){G(_ZN7cocos2d6CCNode11setPositionEff,n,f2u(x),f2u(y));}
static u32 cnt(u32 a){return a?G(_ZN7cocos2d7CCArray5countEv,a):0;}
static u32 at(u32 a,u32 i){return G(_ZN7cocos2d7CCArray13objectAtIndexEj,a,i);}
static PPt winsize(void){PPt r;memset(&r,0,sizeof r);G(_ZN7cocos2d10CCDirector10getWinSizeEv,(u32)&r,G(_ZN7cocos2d10CCDirector14sharedDirectorEv));return r;}
static PPt to_node(u32 n,float x,float y){PPt p=pt(x,y),r;memset(&r,0,sizeof r);G(_ZN7cocos2d6CCNode18convertToNodeSpaceERKNS_7CCPointE,(u32)&r,n,(u32)&p);return r;}
static u32 obj_key(u32 o){return G(_ZNK10GameObject12getObjectKeyEv,o);}
static u32 obj_data(u32 o){return G(_ZN7cocos2d6CCNode11getUserDataEv,o);}
static void obj_put(u32 o,u32 d){G(_ZN7cocos2d6CCNode11setUserDataEPv,o,d);}

/* the editor that is open: EditorUI and its LevelEditorLayer (+0x1cc). Objects live in sections: an array (+0x144) of arrays */
static u32 ui_,lel_;
#define SECTIONS(l) M32((l)+0x144)
#define SELECTED(ui) M32((ui)+0x180)     /* CCArray of selected objects */
#define SELECTED1(ui) M32((ui)+0x250)    /* the single selected object */
typedef void(*objfn)(u32 o,void*);
static void each_object(u32 l,objfn f,void*x){u32 a=SECTIONS(l),n=cnt(a);for(u32 i=0;i<n;i++){u32 b=at(a,i),m=cnt(b);for(u32 j=0;j<m;j++)f(at(b,j),x);}}
static int selected(u32 ui,u32*out,int max){int n=0;u32 one=SELECTED1(ui),a=SELECTED(ui),m=cnt(a);if(one&&n<max)out[n++]=one;
 for(u32 i=0;i<m&&n<max;i++){u32 o=at(a,i);if(o!=one)out[n++]=o;}return n;}

/* ---- layers. Each object's layer lives in its (otherwise unused) CCNode user data: bits 0-15 layer, bits 16-23 its own
   opacity, bit 24 = faded at the moment, bit 25 = a portal's ground preview is on, bit 26 = a Start Pos is disabled.
   In the level data they are the extra key 20 (layer, plus 65536 for the preview, plus 131072 for disabled), which the
   game's loader skips. */
#define PREVIEW_BIT (1u<<25)
#define DISABLED_BIT (1u<<26)
#define KEEP_BITS (0xffffu|PREVIEW_BIT|DISABLED_BIT)
static int portal_age;            /* frames until the portal list is gathered again */
static int portal_kind(u32 o);
#define LAYER_MAX 9999
static int ed_layer=-1,ed_pasting;static u32 ed_layer_label;
/* what can be selected (Delete tab): 0 any object, 1 details only, 2 only the objects (IDs) that were selected */
static int sel_mode;static u32 filt[32];static int nfilt;static u32 mode_tog[3];
/* the pause menu's Select Filter checkbox: the same as Selected Object Only, with IDs and an on/off of its own, so neither
   changes the other; both apply when both are on */
static int pf_on;static u32 pfilt[32];static int npfilt;
static int on_layer(u32 o){return ed_layer<0||(int)(obj_data(o)&0xffff)==ed_layer;}
static int in_ids(u32 o,const u32*ids,int n){u32 k=obj_key(o);for(int i=0;i<n;i++)if(ids[i]==k)return 1;return 0;}
static int passes(u32 o){if(!on_layer(o))return 0;if(pf_on&&npfilt&&!in_ids(o,pfilt,npfilt))return 0;
 if(sel_mode==1)return G(_ZNK10GameObject7getTypeEv,o)==7;if(sel_mode==2)return in_ids(o,filt,nfilt);return 1;}
static void obj_fade(u32 o,void*x){(void)x;u32 d=obj_data(o);int off=!on_layer(o);if(off==(int)(d>>24&1))return;
 u32 keep=d&KEEP_BITS;
 if(off){u32 op=G(_ZN7cocos2d8CCSprite10getOpacityEv,o)&255;obj_put(o,keep|op<<16|1u<<24);G(_ZN10GameObject10setOpacityEh,o,(op+2)/4);}
 else{obj_put(o,keep);G(_ZN10GameObject10setOpacityEh,o,d>>16&255);}}
static void fade_all(u32 l){each_object(l,obj_fade,0);}
static u32 layer_in(const char*s){while(s&&*s){int k=atoi(s);s=strchr(s,',');if(!s)break;s++;if(k==20){int v=atoi(s),l=v&0xffff;if(v<0)return 0;return (l>LAYER_MAX?LAYER_MAX:l)|(v>>16&1?PREVIEW_BIT:0)|(v>>17&1?DISABLED_BIT:0);}s=strchr(s,',');if(s)s++;}return 0;}
static void layer_label(void){char b[16]="ALL";if(ed_layer>=0)snprintf(b,sizeof b,"%d",ed_layer);G(_ZN7cocos2d13CCLabelBMFont9setStringEPKc,ed_layer_label,(u32)b);
 PPt s;memset(&s,0,sizeof s);CALLF(M32(M32(ed_layer_label)+0x84),(u32)&s,ed_layer_label);   /* getContentSize: the result first */float k=0.5f;if(s.x*k>24)k=24/s.x;G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,ed_layer_label,f2u(k));}
CB(cb_layer){int d=G(_ZN7cocos2d6CCNode6getTagEv,SENDER)==2?1:-1,l=ed_layer+d;if(l<-1||l>LAYER_MAX)return;
 G(_ZN8EditorUI11deselectAllEv,SELF);ed_layer=l;layer_label();fade_all(M32(SELF+0x1cc));}CB_END

/* ---- animations. The game spins saws and rotating decorations only while a level is played (GameObject::customSetup
   skips it in the editor), so here they get a spin of their own, tagged SPIN_TAG, at the game's speeds: saws 300 (88) or
   360 degrees a second, the others 90 to 180, either way round. Each object's rotation before it started is kept, so saving
   and stopping put it back. */
static int anim_on,anim_n,anim_pending,anim_tries;  /* anim_pending: turned on when the level's objects are there (the first frame) */
static u32 anim_btn;
#define SPIN_TAG 0x5a5
#define ROT_N 8192
static struct{u32 o;float r;}rots[ROT_N];
static float*rot_slot(u32 o,int add){u32 h=(o>>3)*2654435761u%ROT_N;for(int i=0;i<ROT_N;i++,h=(h+1)%ROT_N){if(rots[h].o==o)return &rots[h].r;if(!rots[h].o){if(!add)return 0;rots[h].o=o;return &rots[h].r;}}return 0;}
static float spin_speed(u32 o){u32 k=obj_key(o),h=o*2654435761u;float dir=h>>16&1?-1.f:1.f;
 if(k==88)return 300*dir;if(k==89||k==98)return 360*dir;if(k==85||k==86||k==87||k==97||(k>=137&&k<=139))return (90+(h>>20)%91)*dir;return 0;}
static int animating(u32 o){return G(_ZN7cocos2d6CCNode14getActionByTagEi,o,SPIN_TAG)!=0;}
static void anim_one(u32 o,void*x){float sp=spin_speed(o);if(sp==0)return;anim_n++;int want=*(int*)x;
 if(want&&!animating(o)){float*r=rot_slot(o,1);if(!r)return;*r=u2f(G(_ZN7cocos2d6CCNode11getRotationEv,o));
  u32 a=G(_ZN7cocos2d15CCRepeatForever6createEPNS_16CCActionIntervalE,G(_ZN7cocos2d10CCRotateBy6createEff,f2u(1.f),f2u(sp)));
  M32(a+0x20)=SPIN_TAG;G(_ZN7cocos2d6CCNode9runActionEPNS_8CCActionE,o,a);}
 else if(!want&&animating(o)){G(_ZN7cocos2d6CCNode15stopActionByTagEi,o,SPIN_TAG);float*r=rot_slot(o,0);if(r)G(_ZN10GameObject11setRotationEf,o,f2u(*r));}}
static void anim_set(int on){if(!lel_)return;anim_on=on;anim_n=0;each_object(lel_,anim_one,&on);if(!on)memset(rots,0,sizeof rots);if(!anim_pending||anim_n)PLOG("editor animation %s: %d objects\n",on?"on":"off",anim_n);}

/* ---- hitboxes, portal grounds, underground grid: drawn by the editor's grid layer */
static int show_hit;static u32 hit_btn;
/* Preview Mode and Show Ground: v1.4's checkboxes keep them in the level layer's tag (bits 2 and 4). AlterFive's iOS version has no
   such checkboxes; there the pause menu gets its own, kept here */
static int own_checks,own_pv,own_gr;

#ifdef PLUS_DEBUG
static int dbg_frames,dbg_hits,dbg_objs;
#define DBG(...) PLOG(__VA_ARGS__)
#define DBG_N(v) (v++)
#else
#define DBG(...) ((void)0)
#define DBG_N(v) ((void)0)
#endif


static void pref_put(int i,int v);
/* ---- the buttons */
CB(cb_select){u32 ui=SELF;int t=G(_ZN7cocos2d6CCNode6getTagEv,SENDER);   /* 0 all, 1 left, 2 right of the screen's middle */
 u32 g=G(_ZNK16LevelEditorLayer12getGameLayerEv,lel_);PPt w=winsize(),m=to_node(g,w.x/2,w.y/2);
 float x0=-100000,x1=1000000;if(t==1)x1=m.x;if(t==2)x0=m.x;
 PRect r;memset(&r,0,sizeof r);G(_ZN7cocos2d6CCRectC1Effff,(u32)&r,f2u(x0),f2u(-100000.f),f2u(x1-x0),f2u(1000000.f));
 G(_ZN8EditorUI11deselectAllEv,ui);G(_ZN8EditorUI19selectObjectsInRectEN7cocos2d6CCRectE,ui,(u32)&r);}CB_END
static u32 sel_buf[20000];
static int by_x(const void*a,const void*b){float x=px(*(const u32*)a),y=px(*(const u32*)b);return x<y?-1:x>y;}
static int by_y(const void*a,const void*b){float x=py(*(const u32*)a),y=py(*(const u32*)b);return x<y?-1:x>y;}
/* spread the selection evenly between its first and last object along x (tag 0) or y (tag 1) */
CB(cb_align){u32 ui=SELF;int t=G(_ZN7cocos2d6CCNode6getTagEv,SENDER),n=selected(ui,sel_buf,20000);if(n<3)return;
 qsort(sel_buf,n,4,t?by_y:by_x);float a=t?py(sel_buf[0]):px(sel_buf[0]),b=t?py(sel_buf[n-1]):px(sel_buf[n-1]);
 for(int i=1;i<n-1;i++){u32 o=sel_buf[i];float want=a+(b-a)*i/(n-1),d=want-(t?py(o):px(o));PPt p=pt(t?0:d,t?d:0);
  G(_ZN8EditorUI10moveObjectEP10GameObjectN7cocos2d7CCPointE,ui,o,(u32)&p);}}CB_END
/* 1/60 of a block (30 units) */
CB(cb_step){u32 ui=SELF;int t=G(_ZN7cocos2d6CCNode6getTagEv,SENDER),n=selected(ui,sel_buf,20000);const float s=0.5f;
 PPt p=pt(t==3?-s:t==4?s:0,t==1?s:t==2?-s:0);for(int i=0;i<n;i++)G(_ZN8EditorUI10moveObjectEP10GameObjectN7cocos2d7CCPointE,ui,sel_buf[i],(u32)&p);}CB_END
CB(cb_pv){own_pv=!own_pv;}CB_END
CB(cb_gr){own_gr=!own_gr;}CB_END
CB(cb_hit){show_hit=!show_hit;pref_put(0,show_hit);}CB_END
CB(cb_anim){anim_set(!anim_on);pref_put(2,anim_on);}CB_END

static void add_overlay(u32 lel);
#define DT_DX 82.f      /* Delete tab: button step, scale, row above / below the game's button, checkbox x offsets */
#define DT_S 0.62f
#define DT_UP 16.f
#define DT_DOWN 22.f
static const float DT_CX[3]={-140.f,-58.f,34.f};
#define SP_DX 22.f       /* Start Pos popup: Disable checkbox left of the middle of Flip and Mini, below them */
#define SP_DY 34.f
#define PV_X 82.f       /* portal Preview checkbox: from the right edge, from the top */
#define PV_TOP 200.f
/* ---- the editor pause menu. Left: one column of checkboxes, v1.4's Preview Mode and Enable Ground moved into it.
   Right: one column of gray buttons. They act on the editor (ui_), which stays open under the pause menu. */
static int show_grid=1;
static const char*const pref_key[3]={"afplus_show_hitboxes","afplus_show_grid","afplus_preview_animations"};
static int pref(int i,int def){return G(_ZN7cocos2d13CCUserDefault13getBoolForKeyEPKcb,G(_ZN7cocos2d13CCUserDefault17sharedUserDefaultEv),(u32)pref_key[i],def)&255;}
static void pref_put(int i,int v){u32 u=G(_ZN7cocos2d13CCUserDefault17sharedUserDefaultEv);G(_ZN7cocos2d13CCUserDefault13setBoolForKeyEPKcb,u,(u32)pref_key[i],v);G(_ZN7cocos2d13CCUserDefault5flushEv,u);}
CB(cb_grid){show_grid=!show_grid;pref_put(1,show_grid);}CB_END
static const char*class_of(u32 n){return (const char*)(uintptr_t)M32(M32(M32(n)-4)+4);}
static int is_class(u32 n,const char*c){const char*k=class_of(n);return k&&strstr(k,c)!=0;}
#define PB_CX 17.f      /* checkbox column: checkbox centre, label start, first row from the top, row step */
#define PB_LX 30.f
#define PB_CTOP 83.f
#define PB_CDY 21.7f
#define PB_BX 30.f      /* gray column: centre from the right edge, first row from the top, row step, size */
#define PB_BTOP 65.f
#define PB_BDY 26.5f
#define PB_TW 27.f      /* room for the text on a button */
#define PB_TH 15.f
/* the gray button: AF_pauseBtn_001.png of AF_GameSheet (34 x 22 points; extra-assets/sheet.py) with its text scaled to fit */
static u32 gray_lbl;   /* the label of the last one made */
static void gray_fit(u32 l){PPt c;memset(&c,0,sizeof c);CALLF(M32(M32(l)+0x84),(u32)&c,l);float k=0.5f;
 if(c.x*k>PB_TW)k=PB_TW/c.x;if(c.y*k>PB_TH)k=PB_TH/c.y;G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,l,f2u(k));}
static u32 gray_btn(u32 menu,const char*t,u32 sel,int tag,float x,float y){PPt o=pt(0,0);
 u32 fr=(u32)"AF_pauseBtn_001.png",fc=G(_ZN7cocos2d18CCSpriteFrameCache22sharedSpriteFrameCacheEv);if(!G(_ZN7cocos2d18CCSpriteFrameCache17spriteFrameByNameEPKc,fc,fr))return 0;
 u32 sp=G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,fr);if(!sp)return 0;
 u32 l=G(_ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,(u32)t,(u32)"bigFont.fnt",0,1,(u32)&o);
 gray_fit(l);gray_lbl=l;VCALL(sp,0xf0,l,1);setpos(l,17.f,11.5f);
 u32 it=G(_ZN21CCMenuItemSpriteExtra6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,sp,0,ui_,sel,0);if(!it)return 0;
 G(_ZN7cocos2d6CCNode6setTagEi,it,tag);VCALL(menu,0xec,it);setpos(it,x,y);return it;}
static void check_row(u32 layer,u32 menu,u32 tog,u32 lbl,float y){PPt o=to_node(menu,PB_CX,y);setpos(tog,o.x,o.y);setpos(lbl,PB_LX,y);(void)layer;}
static void new_check(u32 layer,u32 menu,const char*t,u32 sel,int on,float y,float ts,float ls){PPt an=pt(0,0.5f),o=pt(0,0);
 u32 off=G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,(u32)"GJ_checkOff_001.png"),onn=G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,(u32)"GJ_checkOn_001.png");
 u32 tog=G(_ZN17CCMenuItemToggler6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,off,onn,ui_,sel,0);if(!tog)return;
 G(_ZN7cocos2d6CCNode8setScaleEf,tog,f2u(ts));G(_ZN17CCMenuItemToggler6toggleEb,tog,on);VCALL(menu,0xec,tog);
 u32 l=G(_ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,(u32)t,(u32)"bigFont.fnt",0,0,(u32)&o);
 G(_ZN7cocos2d13CCLabelBMFont14setAnchorPointERKNS_7CCPointE,l,(u32)&an);G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,l,f2u(ls));VCALL(layer,0xf0,l,0);
 check_row(layer,menu,tog,l,y);}
static int ids_into(u32 ui,u32*ids);
/* Select Filter: ticking it takes the IDs of what is selected. Ticked with nothing selected, it waits: anything can be
   selected, and the IDs of the first selection become its filter (pf_wait, every frame) */
CB(cb_pfilt){u32 ui=SELF;if(pf_on){pf_on=0;npfilt=0;return;}
 pf_on=1;npfilt=ids_into(ui,pfilt);if(npfilt)G(_ZN8EditorUI11deselectAllEv,ui);}CB_END
static void pf_wait(void){if(pf_on&&!npfilt&&ui_)npfilt=ids_into(ui_,pfilt);}
HOOK(_ZN16EditorPauseLayer11customSetupEv){u32 self=ARG(0),r=ORIG();if(!ui_||!lel_)RET(r);
 PPt z=winsize();
 /* v1.4's checkboxes: a menu of two togglers (Preview Mode above Enable Ground) and two labels on the layer */
 u32 ch=G(_ZN7cocos2d6CCNode11getChildrenEv,self),tm=0,lp=0,lg=0,tg[2]={0,0};
 for(u32 i=0;i<cnt(ch);i++){u32 n=at(ch,i);
  if(is_class(n,"CCLabelBMFont")){const char*t=(const char*)(uintptr_t)G(_ZN7cocos2d13CCLabelBMFont9getStringEv,n);if(t&&!strcmp(t,"Preview Mode"))lp=n;else if(t&&!strcmp(t,"Enable Ground"))lg=n;}
  else if(is_class(n,"CCMenu")){u32 mc=G(_ZN7cocos2d6CCNode11getChildrenEv,n);if(cnt(mc)==2&&is_class(at(mc,0),"CCMenuItemToggler")){tm=n;tg[0]=at(mc,0);tg[1]=at(mc,1);}}}
 float ts=0.5f,ls=0.35f,y=z.y-PB_CTOP;
 if(tm&&lp&&lg){if(py(tg[0])<py(tg[1])){u32 t=tg[0];tg[0]=tg[1];tg[1]=t;}
  ts=u2f(G(_ZN7cocos2d6CCNode8getScaleEv,tg[0]));ls=u2f(G(_ZN7cocos2d6CCNode8getScaleEv,lp))*1.55f;
  G(_ZN7cocos2d13CCLabelBMFont9setStringEPKc,lg,(u32)"Show Ground");
  G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,lp,f2u(ls));G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,lg,f2u(ls));
  check_row(self,tm,tg[0],lp,y);check_row(self,tm,tg[1],lg,y-PB_CDY);}
 else{tm=G(_ZN7cocos2d6CCMenu6createEv);VCALL(self,0xf0,tm,10);setpos(tm,0,0);own_checks=1;   /* AlterFive's iOS version */
  new_check(self,tm,"Preview Mode",SEL(cb_pv),own_pv,y,ts,ls);new_check(self,tm,"Show Ground",SEL(cb_gr),own_gr,y-PB_CDY,ts,ls);}
 new_check(self,tm,"Show Hitboxes",SEL(cb_hit),show_hit,y-2*PB_CDY,ts,ls);
 new_check(self,tm,"Show Grid",SEL(cb_grid),show_grid,y-3*PB_CDY,ts,ls);
 new_check(self,tm,"Preview Animations",SEL(cb_anim),anim_on,y-4*PB_CDY,ts,ls);
 new_check(self,tm,"Select Filter",SEL(cb_pfilt),pf_on,y-5*PB_CDY,ts,ls);
 u32 m=G(_ZN7cocos2d6CCMenu6createEv);VCALL(self,0xf0,m,10);setpos(m,0,0);
 float bx=z.x-PB_BX,by=z.y-PB_BTOP;
 gray_btn(m,"Select\nAll",SEL(cb_select),0,bx,by);
 gray_btn(m,"Select\nAll Left",SEL(cb_select),1,bx,by-PB_BDY);
 gray_btn(m,"Select\nAll Right",SEL(cb_select),2,bx,by-2*PB_BDY);
 gray_btn(m,"Align X",SEL(cb_align),0,bx,by-3*PB_BDY);
 gray_btn(m,"Align Y",SEL(cb_align),1,bx,by-4*PB_BDY);
 RET(r);}HOOK_END

static void add_layer_arrows(u32 ui){PPt z=winsize(),an=pt(0.5f,0.5f),o=pt(0,0);float x=z.x-34,y=z.y-172;
 u32 m=G(_ZN7cocos2d6CCMenu6createEv);VCALL(ui,0xf0,m,10);setpos(m,0,0);
 for(int i=1;i<3;i++){u32 s=G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,(u32)"GJ_arrow_02_001.png");G(_ZN7cocos2d8CCSprite8setFlipXEb,s,i==2);G(_ZN7cocos2d6CCNode8setScaleEf,s,f2u(0.5f));
  u32 it=G(_ZN21CCMenuItemSpriteExtra6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,s,0,ui,SEL(cb_layer),0);
  G(_ZN7cocos2d6CCNode6setTagEi,it,i);VCALL(m,0xec,it);setpos(it,x+(i==2?23:-23),y);}
 ed_layer_label=G(_ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,(u32)"ALL",(u32)"bigFont.fnt",0,0,(u32)&o);
 G(_ZN7cocos2d13CCLabelBMFont14setAnchorPointERKNS_7CCPointE,ed_layer_label,(u32)&an);VCALL(ui,0xf0,ed_layer_label,10);setpos(ed_layer_label,x,y);layer_label();}

/* ---- Delete tab. Top: Delete Selected (the game's), Delete Start Pos, Delete Same Object. Below: what can be selected */
#define DELETE_MENU(ui) M32((ui)+0x184)  /* CCMenu shown in the Delete tab */
static u32 text_btn(u32 ui,u32 menu,const char*t,int w,u32 sel,int tag,float x,float y,float sc){
 u32 it=G(_ZN8EditorUI9getButtonEPKciMN7cocos2d8CCObjectEFvPS3_EPNS2_6CCMenuE,ui,(u32)t,w,sel,0,menu);if(!it)return 0;
 G(_ZN7cocos2d6CCNode6setTagEi,it,tag);G(_ZN7cocos2d6CCNode8setScaleEf,it,f2u(sc));
 /* CCMenuItemSpriteExtra scales back to its base scale (+0x150) after a tap */
 M32(it+0x150)=f2u(sc);setpos(it,x,y);return it;}
/* a checkbox with its label as a child, so it shows and hides with its menu */
static u32 check_box(u32 target,u32 menu,const char*t,u32 sel,int tag,int on,float x,float y,float sc,float ls){PPt an=pt(0,0.5f),o=pt(0,0);
 u32 off=G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,(u32)"GJ_checkOff_001.png"),onn=G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,(u32)"GJ_checkOn_001.png");
 u32 tog=G(_ZN17CCMenuItemToggler6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,off,onn,target,sel,0);if(!tog)return 0;
 G(_ZN7cocos2d6CCNode6setTagEi,tog,tag);G(_ZN7cocos2d6CCNode8setScaleEf,tog,f2u(sc));G(_ZN17CCMenuItemToggler6toggleEb,tog,on);VCALL(menu,0xec,tog);setpos(tog,x,y);
 u32 l=G(_ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,(u32)t,(u32)"bigFont.fnt",0,0,(u32)&o);
 G(_ZN7cocos2d13CCLabelBMFont14setAnchorPointERKNS_7CCPointE,l,(u32)&an);G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,l,f2u(ls/sc));
 VCALL(tog,0xf0,l,1);setpos(l,36.f,15.5f);return tog;}
static int ids_into(u32 ui,u32*ids){int m=0;u32 s[512];int n=selected(ui,s,512);
 for(int i=0;i<n&&m<32;i++){u32 k=obj_key(s[i]);int j=0;while(j<m&&ids[j]!=k)j++;if(j==m)ids[m++]=k;}return m;}
static void ids_of_selection(u32 ui){nfilt=ids_into(ui,filt);}
static void mode_set(int m){sel_mode=m;for(int i=0;i<3;i++)if(mode_tog[i])G(_ZN17CCMenuItemToggler6toggleEb,mode_tog[i],i==m);}
/* the toggler flips itself after this returns: the tapped one is set off here, so it ends up on */
CB(cb_mode){u32 ui=SELF;int m=G(_ZN7cocos2d6CCNode6getTagEv,SENDER);
 if(m==2){ids_of_selection(ui);if(!nfilt)m=sel_mode;}
 mode_set(m);G(_ZN17CCMenuItemToggler6toggleEb,SENDER,0);G(_ZN8EditorUI11deselectAllEv,ui);}CB_END
/* delete through the game's Delete Selected, so it can be undone */
static u32 del_ui;static int del_kind;
static void del_pick(u32 o,void*x){(void)x;if(del_kind==0?obj_key(o)==31:in_ids(o,filt,nfilt))G(_ZN7cocos2d7CCArray9addObjectEPNS_8CCObjectE,SELECTED(del_ui),o);}
CB(cb_delete){u32 ui=SELF;int t=G(_ZN7cocos2d6CCNode6getTagEv,SENDER);u32 keep[32];int nk=nfilt;memcpy(keep,filt,sizeof keep);
 if(t==1){ids_of_selection(ui);if(!nfilt){memcpy(filt,keep,sizeof keep);nfilt=nk;return;}}
 G(_ZN8EditorUI11deselectAllEv,ui);del_ui=ui;del_kind=t;each_object(lel_,del_pick,0);
 if(t==1){memcpy(filt,keep,sizeof keep);nfilt=nk;}
 if(cnt(SELECTED(ui)))G(_ZN8EditorUI16onDeleteSelectedEv,ui);portal_age=0;}CB_END
static void add_delete_tab(u32 ui){u32 m=DELETE_MENU(ui),ch=m?G(_ZN7cocos2d6CCNode11getChildrenEv,m):0,del=cnt(ch)?at(ch,0):0;if(!del)return;
 float x=px(del),y=py(del),dx=DT_DX,s=DT_S;
 setpos(del,x-dx,y+DT_UP);G(_ZN7cocos2d6CCNode8setScaleEf,del,f2u(s));M32(del+0x150)=f2u(s);
 text_btn(ui,m,"Delete\nStart Pos",90,SEL(cb_delete),0,x,y+DT_UP,s*0.8f);
 text_btn(ui,m,"Delete Same\nObject",90,SEL(cb_delete),1,x+dx,y+DT_UP,s*0.8f);
 static const char*const mt[3]={"Any Object","Details Only","Selected Object Only"};
 for(int i=0;i<3;i++)mode_tog[i]=check_box(ui,m,mt[i],SEL(cb_mode),i,sel_mode==i,x+DT_CX[i],y-DT_DOWN,0.5f,0.28f);}

/* ---- the portal Preview checkbox: shown while one ship, UFO, ball or cube portal is selected */
static u32 pv_menu,pv_tog,pv_obj;
CB(cb_preview){u32 o=pv_obj;if(!o)return;obj_put(o,obj_data(o)^PREVIEW_BIT);portal_age=0;}CB_END
static void add_preview_check(u32 ui){PPt z=winsize();pv_menu=G(_ZN7cocos2d6CCMenu6createEv);VCALL(ui,0xf0,pv_menu,10);setpos(pv_menu,0,0);
 pv_tog=check_box(ui,pv_menu,"Preview",SEL(cb_preview),0,0,z.x-PV_X,z.y-PV_TOP,0.6f,0.45f);pv_obj=0;G(_ZN7cocos2d6CCNode10setVisibleEb,pv_menu,0);}
static void preview_check_update(void){if(!pv_menu||!ui_)return;u32 o=SELECTED1(ui_);if(o&&cnt(SELECTED(ui_)))o=0;
 if(o&&!portal_kind(o))o=0;if(o==pv_obj)return;pv_obj=o;
 G(_ZN7cocos2d6CCNode10setVisibleEb,pv_menu,o!=0);if(o)G(_ZN17CCMenuItemToggler6toggleEb,pv_tog,(obj_data(o)&PREVIEW_BIT)!=0);}

/* ---- names for new levels: "Unnamed 0", "Unnamed 1", ... Every new level gets the number after the highest one among the player's own
   levels. A level without a name gets one too: when its name box is left empty, and when it is opened */
static int no_name(u32 l){const char*s=(const char*)(uintptr_t)M32(l+0x12c);while(s&&*s==' ')s++;return !s||!*s;}
static const char*name_level(u32 l){static struct{u32 len,cap;int ref;char s[24];}n;int top=-1;
 u32 a=G(_ZNK17LocalLevelManager14getLocalLevelsEv,G(_ZN17LocalLevelManager11sharedStateEv));
 for(u32 i=0,m=cnt(a);i<m;i++){const char*t=(const char*)(uintptr_t)M32(at(a,i)+0x12c);if(!t||strstr(t,"Unnamed ")!=t||!t[8])continue;
  int v=0,k=8;for(;t[k]>='0'&&t[k]<='9'&&k<16;k++)v=v*10+t[k]-'0';if(!t[k]&&v>top)top=v;}
 snprintf(n.s,sizeof n.s,"Unnamed %d",top+1);n.len=n.cap=strlen(n.s);n.ref=-1;   /* a std::string; count -1: "do not share, copy" */
 u32 p=(u32)(uintptr_t)n.s;G(_ZN11GJGameLevel12setLevelNameESs,l,(u32)(uintptr_t)&p);return n.s;}
HOOK(_ZN16GameLevelManager14createNewLevelEv){u32 l=ORIG();if(l)name_level(l);RET(l);}HOOK_END
HOOK(_ZN14EditLevelLayer5sceneEP11GJGameLevel){u32 l=ARG(0);if(l&&no_name(l))name_level(l);u32 r=ORIG();RET(r);}HOOK_END
HOOK(_ZN14EditLevelLayer15textInputClosedEP15CCTextInputNode){u32 self=ARG(0),box=ARG(1),r=ORIG(),l=M32(self+0x148);
 if(l&&G(_ZN7cocos2d6CCNode6getTagEv,box)==1&&no_name(l))G(_ZN15CCTextInputNode9setStringEPKc,box,(u32)(uintptr_t)name_level(l));RET(r);}HOOK_END

/* ---- Start Pos: a Disable checkbox under Flip and Mini in v1.4's Start Pos popup (its own code, found by its title while
   a Start Pos is selected), and a disabled one is not started from */
#define SP_TAG 0x5a7
static u32 sp_obj;
CB(cb_sp_disable){u32 o=sp_obj;if(o)obj_put(o,obj_data(o)^DISABLED_BIT);}CB_END
static u32 find_label(u32 n,const char*t,int depth){if(is_class(n,"CCLabelBMFont")){const char*k=(const char*)(uintptr_t)G(_ZN7cocos2d13CCLabelBMFont9getStringEv,n);return k&&!strcmp(k,t)?n:0;}
 if(depth<=0)return 0;u32 ch=G(_ZN7cocos2d6CCNode11getChildrenEv,n);for(u32 i=0;i<cnt(ch);i++){u32 r=find_label(at(ch,i),t,depth-1);if(r)return r;}return 0;}
static void sp_popup_update(void){
#ifdef PLUS_IOS
 return;   /* AlterFive's iOS version has no Start Pos popup */
#endif
 u32 o=ui_?SELECTED1(ui_):0;if(!o||obj_key(o)!=31)return;
 u32 sc=ui_,p;while((p=G(_ZN7cocos2d6CCNode9getParentEv,sc)))sc=p;
 u32 ch=G(_ZN7cocos2d6CCNode11getChildrenEv,sc);
 for(u32 i=cnt(ch);i-->0;){u32 c=at(ch,i);if(c==lel_||c==ui_)continue;u32 t=find_label(c,"Start Pos",3);if(!t)continue;
  u32 L=G(_ZN7cocos2d6CCNode9getParentEv,t),lc=G(_ZN7cocos2d6CCNode11getChildrenEv,L),menu=0,tg[8];int n=0;
  for(u32 j=0;j<cnt(lc)&&!menu;j++){u32 m=at(lc,j);if(!is_class(m,"CCMenu"))continue;u32 mc=G(_ZN7cocos2d6CCNode11getChildrenEv,m);
   for(u32 k=0;k<cnt(mc)&&n<8;k++)if(is_class(at(mc,k),"CCMenuItemToggler"))tg[n++]=at(mc,k);if(n)menu=m;else n=0;}
  if(!menu||G(_ZN7cocos2d6CCNode13getChildByTagEi,menu,SP_TAG))return;
  float y=1e9f,x0=1e9f,x1=-1e9f;for(int k=0;k<n;k++)if(py(tg[k])<y)y=py(tg[k]);           /* Flip and Mini: the lowest row */
  for(int k=0;k<n;k++)if(py(tg[k])<y+1){float x=px(tg[k]);if(x<x0)x0=x;if(x>x1)x1=x;}
  float ts=0.7f,ls=0.5f;for(int k=0;k<n;k++)if(py(tg[k])<y+1)ts=u2f(G(_ZN7cocos2d6CCNode8getScaleEv,tg[k]));u32 fl=find_label(L,"Flip",1);if(fl)ls=u2f(G(_ZN7cocos2d6CCNode8getScaleEv,fl));
  sp_obj=o;check_box(ui_,menu,"Disable",SEL(cb_sp_disable),SP_TAG,(obj_data(o)&DISABLED_BIT)!=0,(x0+x1)/2-SP_DX,y-SP_DY,ts,ls);return;}}
/* playing: GameObject::objectFromString notes each Start Pos the level creates; afterwards the one started from is
   chosen again among those not disabled, as v1.4 does (the furthest right). Not on iOS: its PlayLayer has no v1.4 fields */
#ifndef PLUS_IOS
static int in_setup,nsp;static u32 sp_list[256];static unsigned char sp_dis[256];
HOOK(_ZN10GameObject16objectFromStringESs){u32 str=M32(ARG(0)),v=in_setup&&str?layer_in((const char*)(uintptr_t)str):0;u32 o=ORIG();
 if(in_setup&&o&&nsp<256&&obj_key(o)==31){sp_list[nsp]=o;sp_dis[nsp]=(v&DISABLED_BIT)!=0;nsp++;}RET(o);}HOOK_END
HOOK(_ZN9PlayLayer22createObjectsFromSetupESs){u32 pl=ARG(0);unsigned char f0=M8(pl+0x278);u32 p0[8],u0=G(_ZN7cocos2d6CCNode11getUserDataEv,pl);
 for(int i=0;i<8;i++)p0[i]=M32(pl+0x290+4*i);   /* v1.4: +0x278 started from a Start Pos, +0x290 the point (x at +0x2a8), user data the object */
 in_setup=1;nsp=0;u32 r=ORIG();in_setup=0;int any=0;for(int i=0;i<nsp;i++)any|=sp_dis[i];if(!any)RET(r);
 u32 cur=G(_ZN7cocos2d6CCNode11getUserDataEv,pl);
 M8(pl+0x278)=f0;for(int i=0;i<8;i++)M32(pl+0x290+4*i)=p0[i];G(_ZN7cocos2d6CCNode11setUserDataEPv,pl,u0);
 if(cur&&cur!=u0)G(_ZN7cocos2d8CCObject7releaseEv,cur);
 u32 best=0;float bx=u2f(M32(pl+0x2a8));for(int i=0;i<nsp;i++)if(!sp_dis[i]&&px(sp_list[i])>bx){bx=px(sp_list[i]);best=sp_list[i];}
 if(best){PPt q=pt(px(best),py(best));G(_ZN7cocos2d7CCPointaSERKS0_,pl+0x290,(u32)&q);M8(pl+0x278)=1;
  G(_ZN7cocos2d8CCObject6retainEv,best);G(_ZN7cocos2d6CCNode11setUserDataEPv,pl,best);}
 PLOG("start pos: %d in the level, %s\n",nsp,best?"started from one that is not disabled":"all disabled, from the beginning");RET(r);}HOOK_END
#endif

static u32 init_ui;static int init_bars;static u32 extra_btn[7];
static const char*const extra_fr[7]={"plank_01_001.png","square_b_01_001.png","square_b_02_001.png","square_b_03_001.png","square_b_04_001.png","square_b_05_001.png","square_b_06_001.png"};
#ifdef PLUS_IOS
static void ios_more_move_buttons(u32 ui,u32 arr);static void ios_editor_ready(u32 ui);   /* ios-port/plus/af14.c */
#endif
#ifndef PLUS_IOS
/* The selected object. The game only notes its address (EditorUI +0x250), without a reference of its own. A player's game crashed in
   deselectAll, following that address to an object that was gone (not reproduced: what let go of it is not known). Now the object is
   retained for as long as it is noted there, and an editor that has been closed has nothing to deselect */
static u32 sel_kept;
static void sel_keep(u32 o){u32 was=sel_kept;if(o)G(_ZN7cocos2d8CCObject6retainEv,o);sel_kept=o;if(was)G(_ZN7cocos2d8CCObject7releaseEv,was);}
HOOK(_ZN8EditorUI12selectObjectEP10GameObject){u32 o=ARG(1);if(o)G(_ZN7cocos2d8CCObject6retainEv,o);u32 r=ORIG();   /* this deselects the last one first */
 sel_keep(o);if(o)G(_ZN7cocos2d8CCObject7releaseEv,o);RET(r);}HOOK_END
HOOK(_ZN8EditorUI14deselectObjectEv){u32 r=ORIG();sel_keep(0);RET(r);}HOOK_END
HOOK(_ZN8EditorUI11deselectAllEv){u32 ui=ARG(0);if(ui!=ui_&&ui!=init_ui){PLOG("deselect: editor %08x is not the open one (%08x)\n",ui,ui_);RET(0);}RET(ORIG());}HOOK_END
#endif
#ifdef PLUS_DESKTOP
void plus_editor_gone(u32 ui){if(ui!=ui_)return;ui_=lel_=0;sel_keep(0);}   /* main.c: this EditorUI is being destroyed */
#endif
HOOK(_ZN8EditorUI4initEP16LevelEditorLayer){u32 ui=ARG(0);ui_=lel_=0;init_ui=ui;
#ifndef PLUS_IOS
 sel_keep(0);   /* the last editor's */
#endif
 init_bars=0;memset(extra_btn,0,sizeof extra_btn);u32 r=ORIG();init_ui=0;
#ifndef PLUS_IOS
 /* getCreateBtn also appended the 7 extra buttons to the editor's create-button list (+0x1c4) in the middle,
    after the block tab. v1.4's highlight matches buttons by their place in that list, so move them to its end. */
 {u32 all=M32(ui+0x1c4);if(all)for(int i=0;i<7;i++)if(extra_btn[i]){u32 ix=G(_ZN7cocos2d7CCArray13indexOfObjectEPNS_8CCObjectE,all,extra_btn[i]);
   if(ix!=0xffffffffu){G(_ZN7cocos2d7CCArray9addObjectEPNS_8CCObjectE,all,extra_btn[i]);G(_ZN7cocos2d7CCArray19removeObjectAtIndexEjb,all,ix,1);}}}
#endif
 if(r&255){ui_=ui;lel_=M32(ui+0x1cc);anim_on=0;memset(rots,0,sizeof rots);hit_btn=anim_btn=0;memset(mode_tog,0,sizeof mode_tog);add_layer_arrows(ui);add_delete_tab(ui);add_preview_check(ui);add_overlay(lel_);
#ifdef PLUS_IOS
  ios_editor_ready(ui);
#endif
 
  show_hit=pref(0,0);show_grid=pref(1,1);anim_pending=pref(2,0);anim_tries=0;}
 RET(r);}HOOK_END
static void merge_pages(void);static u32 fine_btn[4];
static u32 bg_spr;static int lel_initing;
/* images AF_GameSheet has (extra-assets/sheet.py's LOOSE): the game still asks for them by file name. Until the sheet is loaded
   (the loading screen's bar) the file itself is used */
static const char*const sheet_imgs[]={"slidergroove.png","slidergroove_02.png","sliderthumb.png","sliderthumbsel.png","GJ_moveBtn.png","GJ_moveSBtn.png","smallDot.png"};
static int in_sheet(u32 name){const char*n=(const char*)(uintptr_t)name;if(!n)return 0;
 for(unsigned i=0;i<sizeof sheet_imgs/sizeof*sheet_imgs;i++)if(!strcmp(n,sheet_imgs[i]))
  return G(_ZN7cocos2d18CCSpriteFrameCache17spriteFrameByNameEPKc,G(_ZN7cocos2d18CCSpriteFrameCache22sharedSpriteFrameCacheEv),name)!=0;
 return 0;}
HOOK(_ZN7cocos2d8CCSprite6createEPKc){if(in_sheet(ARG(0)))RET(G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,ARG(0)));u32 r=ORIG();if(lel_initing&&!bg_spr)bg_spr=r;RET(r);}HOOK_END
HOOK(_ZN16LevelEditorLayer4initEP11GJGameLevel){ed_layer=-1;ed_pasting=0;nfilt=0;sel_mode=0;pf_on=0;npfilt=0;memset(fine_btn,0,sizeof fine_btn);bg_spr=0;lel_initing=1;u32 r=ORIG();lel_initing=0;if(r&255)merge_pages();RET(r);}HOOK_END

/* Edit tab: four more move buttons, which the button bar puts on the page after AlterFive's rotate buttons */
static u32 move_ui;
HOOK(_ZN8EditorUI14createMoveMenuEv){move_ui=ARG(0);u32 r=ORIG();move_ui=0;RET(r);}HOOK_END
HOOK(_ZN13EditButtonBar6createEPN7cocos2d7CCArrayENS0_7CCPointE){u32 arr=ARG(0);
 if(move_ui&&arr){
#ifdef PLUS_IOS
  static const char*const fr[4]={"edit_upBtn_001.png","edit_downBtn_001.png","edit_leftBtn_001.png","edit_rightBtn_001.png"};
#else   /* AlterFive's sheet has smaller arrows for them */
  static const char*const fr[4]={"edit_upBtnTiny_001.png","edit_downBtnTiny_001.png","edit_leftBtnTiny_001.png","edit_rightBtnTiny_001.png"};
#endif
  for(int i=0;i<4;i++){u32 it=G(_ZN8EditorUI15getSpriteButtonEPKcMN7cocos2d8CCObjectEFvPS3_EPNS2_6CCMenuEf,move_ui,(u32)fr[i],SEL(cb_step),0,0,f2u(0.9f));
   if(!it)continue;G(_ZN7cocos2d6CCNode6setTagEi,it,i+1);G(_ZN7cocos2d7CCArray9addObjectEPNS_8CCObjectE,arr,it);fine_btn[i]=it;}
#ifdef PLUS_IOS
  ios_more_move_buttons(move_ui,arr);   /* ios-port/plus/af14.c: half and quarter moves, 45 and Free rotate */
#endif
  }
#ifndef PLUS_IOS
 /* v1.4's object tabs leave out the plank and the square_b pieces (objects 40 and 62 to 68): they go at the end of the first (block) tab */
 else if(init_ui&&arr&&init_bars++==0&&cnt(arr)==35){
  for(int i=0;i<7;i++){u32 it=G(_ZN8EditorUI12getCreateBtnEPKci,init_ui,(u32)extra_fr[i],4);if(it){G(_ZN7cocos2d7CCArray9addObjectEPNS_8CCObjectE,arr,it);extra_btn[i]=it;}}}
#endif
 RET(ORIG());}HOOK_END
#ifndef PLUS_IOS
/* v1.4's own updateCreateMenu only lights up the 121 buttons it made: the seven above are lit (disabled, as the game shows the
   chosen object) when they hold the chosen object, and put back otherwise, after every click on an object button */
HOOK(_ZN8EditorUI14onCreateButtonEPN7cocos2d6CCNodeE){u32 ui=ARG(0);u32 r=ORIG();
 const char*sel=(const char*)(uintptr_t)M32(ui+0x1c0);   /* the chosen object's frame (std::string), "" when none */
 for(int i=0;i<7;i++)if(extra_btn[i]){if(sel&&!strcmp(sel,extra_fr[i]))G(_ZN8EditorUI13disableButtonEP21CCMenuItemSpriteExtra,ui,extra_btn[i]);
  else G(_ZN8EditorUI12enableButtonEP21CCMenuItemSpriteExtra,ui,extra_btn[i]);}
 RET(r);}HOOK_END
#endif
/* How to Play's first page shows which build this is instead (runtime/version.h, written by version.sh: the alterfive-all commit) */
#if defined(__has_include)
#if __has_include("version.h")
#include "version.h"
#endif
#endif
#ifndef AF_VERSION
#define AF_VERSION "unknown"
#endif
#ifdef PLUS_IOS
#define TUT_BOX 0x1c8   /* the page's picture box: one field earlier in AlterFive's iOS version */
#else
#define TUT_BOX 0x1cc
#endif
#if defined(PLUS_IOS)||!defined(AF_RELEASE)
#define PLUS_TITLE "AlterFive GDPS v1.4"     /* the iOS tweak goes on AlterFive's iOS v1.4 and is not in the releases */
#else
#define PLUS_TITLE "AlterFive GDPS " AF_RELEASE   /* the release's number (release.txt) */
#endif
#ifndef PLUS_IOS
/* ---- Check for updates: a button left of Next on that page. latest.txt in the public dqfc/alterfive-mac repository holds the
   version of the builds in its latest release, as AF_VERSION spells it ("bf1e17e2 2026-12-21"; windows-port/publish.sh writes
   it). A different one that is not older than this build is an update: its file for this platform is downloaded and put in
   by the game itself (plus_update_get: it is unpacked and the game restarts; on Android it is the update zip, whose files
   go to the app's own storage, android-plus/files.h), with the browser as the way out when that fails. UPD_TAG is the answer's label on the layer, UPD_BTN the button in the layer's
   button menu. */
#ifdef __EMSCRIPTEN__   /* the site itself: loading the page again is the update */
#define UPD_LIST "latest.txt"
#define UPD_DL ""
#define UPD_PAGE ""
#endif
#ifndef UPD_LIST   /* a test build points these at a server of its own (android-plus/build.sh's AF_TEST_CFLAGS) */
#define UPD_LIST "https://raw.githubusercontent.com/dqfc/alterfive-mac/main/latest.txt"
#define UPD_DL "https://github.com/dqfc/alterfive-mac/releases/latest/download/"
#define UPD_PAGE "https://github.com/dqfc/alterfive-mac/releases/latest"
#endif
#if defined(PLUS_ANDROID)   /* the same for both app IDs: android-plus/build.sh makes it, publish.sh uploads it */
#define UPD_FILE "AlterFive-GDPS-Android-update.zip"
#elif defined(__APPLE__)
#define UPD_FILE "AlterFiveGDPS-Mac.dmg"
#else
#define UPD_FILE "AlterFiveGDPS-Windows.zip"
#endif
#define UPD_TAG 0x7e573
#define UPD_BTN 0x7e574
#define TUT_MENU 0x1b0   /* TutorialLayer: its button menu and the Next button in it */
#define TUT_NEXT 0x1d4
static volatile int upd_state;   /* 0 not asked, 1 asking, 2 answer in upd_buf, 3 no answer */
static char upd_buf[256];
static char upd_msg[160];
static volatile int inst_state,inst_pct;   /* the update's download: 0 none, 1 under way, 2 ready, 3 failed, 4 needs a new APK */
static char inst_url[256];
/* "<id> <yyyy-mm-dd>": the date's place, or 0 when it is not that */
static const char*ver_date(const char*v){const char*d=strchr(v,' ');if(!d||d==v)return 0;d++;
 for(int i=0;i<10;i++)if(i==4||i==7?d[i]!='-':(d[i]<'0'||d[i]>'9'))return 0;return d[10]?0:d;}
static void upd_answer(void){char*s=upd_buf;while(*s==' '||*s=='\t'||*s=='\r'||*s=='\n')s++;
 char*e=s;while(*e&&*e!='\r'&&*e!='\n')e++;*e=0;while(e>s&&e[-1]==' ')*--e=0;
 const char*rd=upd_state==2?ver_date(s):0,*ld=ver_date(AF_VERSION);
 if(!rd){snprintf(upd_msg,sizeof upd_msg,"Could not check for updates");return;}
 if(!strcmp(s,AF_VERSION)){snprintf(upd_msg,sizeof upd_msg,"Up to date");return;}
 if(ld&&strcmp(rd,ld)<0){snprintf(upd_msg,sizeof upd_msg,"This build is newer than the release");return;}
 snprintf(upd_msg,sizeof upd_msg,"New version (%s): downloading...",rd);snprintf(inst_url,sizeof inst_url,"%s%s",UPD_DL,UPD_FILE);
 inst_state=1;plus_update_get(inst_url,&inst_state,&inst_pct);}
#ifdef PLUS_ANDROID
/* an image the update brought (android-plus/loader.c) is read in place of the APK's. The game frees what this returns with
   delete[]: it comes from the game's new[] */
int plus_asset_file(const char*,char*,int);int open(const char*,int,...);int read(int,void*,size_t);int close(int);int lseek(int,int,int);
HOOK(_ZN7cocos2d11CCFileUtils11getFileDataEPKcS2_Pm){char p[400];const char*n=(const char*)(uintptr_t)ARG(1);u32 szp=ARG(3);
 if(!plus_asset_file(n,p,sizeof p))RET(ORIG());
 int f=open(p,0),len=f>=0?lseek(f,0,2):-1;u32 b=len>0&&lseek(f,0,0)==0?G(_Znaj,(u32)len):0;int got=0;
 while(b&&got<len){int k=read(f,(void*)(uintptr_t)(b+got),(size_t)(len-got));if(k<=0)break;got+=k;}if(f>=0)close(f);
 if(!b||got!=len){PLOG("update image %s not read: the APK's\n",p);RET(ORIG());}   /* (a short read leaks the buffer: never seen) */
 if(szp)M32(szp)=(u32)len;RET(b);}HOOK_END
#endif
static void open_url(const char*u){G(_ZN7cocos2d13CCApplication7openURLEPKc,G(_ZN7cocos2d13CCApplication17sharedApplicationEv),(u32)u);}
/* The pause menu's Music and SFX sliders keep their volumes (gdps_music_vol, gdps_sfx_vol), but the game sets both to full when
   it starts and only took the kept ones once that menu was opened. They are set before the first fade of the menu's music, which
   goes up to the volume set, and again when the Options window's Music or SFX is switched back on (full volume, for the game).
   on: the switch's flag in GameManager; switched off stays off. The desktop Options window's sliders (main.c) use it too */
#ifndef PLUS_IOS
#define MUSIC_ON 0x171
#define SFX_ON 0x172
void plus_kept_volume(u32 gm,u32 on){if(!M8(gm+on))return;
 float v=u2f(G(_ZN7cocos2d13CCUserDefault14getFloatForKeyEPKcf,G(_ZN7cocos2d13CCUserDefault17sharedUserDefaultEv),(u32)(on==MUSIC_ON?"gdps_music_vol":"gdps_sfx_vol"),f2u(-1)));
 if(!(v>=0&&v<=1))return;   /* never moved */
 if(on==MUSIC_ON)G(_ZN16GameSoundManager16setBGMusicVolumeEf,G(_ZN16GameSoundManager13sharedManagerEv),f2u(v));
 else G(_ZN13CocosDenshion17SimpleAudioEngine16setEffectsVolumeEf,G(_ZN13CocosDenshion17SimpleAudioEngine12sharedEngineEv),f2u(v));}
HOOK(_ZN11GameManager11fadeInMusicEPKc){static int done;if(!done){done=1;plus_kept_volume(ARG(0),MUSIC_ON);plus_kept_volume(ARG(0),SFX_ON);}RET(ORIG());}HOOK_END
HOOK(_ZN11GameManager11toggleMusicEv){u32 gm=ARG(0),r=ORIG();plus_kept_volume(gm,MUSIC_ON);RET(r);}HOOK_END
HOOK(_ZN11GameManager8toggleFXEv){u32 gm=ARG(0),r=ORIG();plus_kept_volume(gm,SFX_ON);RET(r);}HOOK_END
/* The "Subscribe to AlterFive GDPS on YouTube" color (second row, 13): the game only gives it when the app comes back from the
   background after opening the link, which never happens on a computer. A tap on it gives it at once, takes its lock off and picks it */
HOOK(_ZN13GJGarageLayer14onPlayerColor2EPN7cocos2d6CCNodeE){u32 b=ARG(1),gm=G(_ZN11GameManager11sharedStateEv);
 if(G(_ZN7cocos2d6CCNode6getTagEv,b)==13&&!G(_ZN11GameManager15isColorUnlockedEib,gm,13,0)){
  G(_ZN11GameManager23reportAchievementWithIDEPKcib,gm,(u32)"geometry.ach.facebook",100,0);
  if(!G(_ZN11GameManager15isColorUnlockedEib,gm,13,0))G(_ZN11GameManager11unlockColorEib,gm,13,0);   /* earned before, color lost */
  u32 sq=G(_ZN7cocos2d16CCMenuItemSprite14getNormalImageEv,b);if(sq)G(_ZN7cocos2d6CCNode28removeAllChildrenWithCleanupEb,sq,1);}
 RET(ORIG());}HOOK_END
#endif
/* More Games: the Video Game picture (promo_mu, extra-assets) opens AlterFive's Discord. This is all the game's function does */
#ifndef PLUS_IOS
HOOK(_ZN8GameCell7onTouchEv){const char*u=(const char*)(uintptr_t)M32(ARG(0)+0x184);
 open_url(u&&strstr(u,"robtopgames.com/download/mu")?"https://discord.gg/NYBZ6As2B6":u);RET(0);}HOOK_END
#endif
/* The main menu's Google+ button is for Discord. It asks the game's server (donnie/web/discord.php) if this game account is linked to
   a Discord account. If it is, the player's profile is shown, with an Unlink button. If not, or without a clear answer, it opens that
   page in the browser to log in with Discord, and Donnie, the Discord bot, does the rest. The page has to know who is playing: the ID
   the game signs its comments and levels with (GameManager +0x164). It goes after a #, which browsers keep to themselves */
#ifndef PLUS_IOS
#ifndef DISCORD_ASK   /* a test build has a server of its own */
#define DISCORD_ASK "http://altr5.x10.network/discord.php"   /* http, as all the game's requests: its web code has no certificates */
#endif
#define DISCORD_LOGIN "https://altr5.x10.network/discord.php"
static PPt size_of(u32 n);
static int dc_asking;static u32 dc_circle;   /* 1 is it linked, 2 unlink */
static void with_id(char*u,int max,const char*start){int n=snprintf(u,max,"%s",start);
 const u8*id=(const u8*)(uintptr_t)M32(G(_ZN11GameManager11sharedStateEv)+0x164);
 for(;id&&*id&&n<max-4;id++){u8 k=*id;if((k>='0'&&k<='9')||((k|32)>='a'&&(k|32)<='z')||k=='-'||k=='_')u[n++]=(char)k;else n+=snprintf(u+n,max-n,"%%%02X",k);}
 u[n]=0;}
static void dc_login(void){static char u[400];with_id(u,sizeof u,DISCORD_LOGIN "#id=");open_url(u);}
static void dc_note(const char*title,const char*text){u32 a=G(_ZN12FLAlertLayer6createEP20FLAlertLayerProtocolPKcS3_S3_S3_f,0,(u32)title,(u32)text,(u32)"OK",0,f2u(300));if(a)G(_ZN12FLAlertLayer4showEv,a);}
/* the question is over: 0 if it already was (too late, or the player left the menu) */
static int dc_over(int what){if(dc_asking!=what)return 0;dc_asking=0;u32 k=dc_circle;dc_circle=0;
 int here=k&&(G(_ZN7cocos2d6CCNode9isRunningEv,k)&255);
 if(k){G(_ZN7cocos2d6CCNode26removeFromParentAndCleanupEb,k,1);G(_ZN7cocos2d8CCObject7releaseEv,k);}return here;}
#define DC_FAILED "Could not <cr>unlink</c> your account. Please try again later."
CB(dc_late){int what=dc_asking;if(!dc_over(what))return;PLOG("discord: no answer\n");if(what==1)dc_login();else dc_note("Unlink",DC_FAILED);}CB_END
static void dc_ask(u32 target,int what,u32 answer){static char d[400];
 if(dc_asking){if(dc_circle&&(G(_ZN7cocos2d6CCNode9isRunningEv,dc_circle)&255))return;dc_over(dc_asking);}   /* asked before the player left the menu: forgotten */
 u32 rq=G(_Znwj,0x4c);if(!rq)return;G(_ZN7cocos2d9extension13CCHttpRequestC1Ev,rq);
 G(_ZN7cocos2d9extension13CCHttpRequest6setUrlEPKc,rq,(u32)DISCORD_ASK);M32(rq+0x18)=1;   /* POST */
 G(_ZN7cocos2d9extension13CCHttpRequest19setResponseCallbackEPNS_8CCObjectEMS2_FvPNS_6CCNodeEPvE,rq,target,answer,0);
 with_id(d,sizeof d,what==1?"game=status&udid=":"game=unlink&udid=");
 G(_ZN7cocos2d9extension13CCHttpRequest14setRequestDataEPKcj,rq,(u32)d,(u32)strlen(d));
 dc_asking=what;dc_circle=G(_ZN13LoadingCircle6createEv);
 if(dc_circle){G(_ZN7cocos2d8CCObject6retainEv,dc_circle);G(_ZN13LoadingCircle4showEv,dc_circle);G(_ZN7cocos2d6CCNode8scheduleEMNS_8CCObjectEFvfEf,dc_circle,SEL(dc_late),0,f2u(12));}
 G(_ZN7cocos2d9extension12CCHttpClient4sendEPNS0_13CCHttpRequestE,G(_ZN7cocos2d9extension12CCHttpClient11getInstanceEv),rq);
 G(_ZN7cocos2d8CCObject7releaseEv,rq);}
/* CCHttpResponse: +0x1c it worked, +0x20 and +0x24 the answer's start and end, +0x2c its status */
static int dc_body(u32 rs,char*out,int max){out[0]=0;if(!rs||!M8(rs+0x1c)||M32(rs+0x2c)!=200)return 0;
 int n=(int)(M32(rs+0x24)-M32(rs+0x20));if(n<=0||n>=max)return 0;memcpy(out,(const void*)(uintptr_t)M32(rs+0x20),(size_t)n);out[n]=0;return n;}
/* the profile that a level's info window shows (v1.4.1's own code, with neither a name nor a place for a second button): the same
   window, sizes and places */
static u32 dc_text(u32 to,const char*t,const char*font,float x,float y,float k,float ax,float maxw){PPt o=pt(0,0);
 u32 l=G(_ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,(u32)t,(u32)font,f2u(-1),0,(u32)&o);if(!l)return 0;
 float w=size_of(l).x;if(w*k>maxw)k=maxw/w;G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,l,f2u(k));
 PPt a=pt(ax,.5f);VCALL(l,0x7c,(u32)&a);setpos(l,x,y);VCALL(to,0xf0,l,10);return l;}
static void dc_stat(u32 to,const char*pic,int v,float x,float y){u32 s=G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,(u32)pic);
 if(s){setpos(s,x-18,y);VCALL(to,0xf0,s,10);}char t[16];snprintf(t,sizeof t,"%d",v);dc_text(to,t,"bigFont.fnt",x-2,y,.5f,0,46);}
static u32 dc_icon(const char*form,int icon,int color){char n[40];snprintf(n,sizeof n,form,icon);u32 s=G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,(u32)n);
 if(s){u32 c=G(_ZN11GameManager11colorForIdxEi,G(_ZN11GameManager11sharedStateEv),(u32)color);u8 rgb[4]={(u8)c,(u8)(c>>8),(u8)(c>>16),0};VCALL(s,0x134,(u32)rgb);}return s;}
CB(dc_unlinked){char b[16];int ok=dc_body(ARG2,b,sizeof b)&&!strcmp(b,"1");if(!dc_over(2))return;
 PLOG("discord: unlink %s\n",ok?"done":"failed");
 dc_note("Unlink",ok?"Your account is <cg>no longer linked</c> to Discord.":DC_FAILED);}CB_END
static u32 dc_menu;   /* the main menu the profile was opened on */
CB(dc_clicked){if(ARG2&255)dc_ask(dc_menu,2,SEL(dc_unlinked));}CB_END   /* FLAlert_Clicked(window, the second button) */
static void dc_profile(char*p){static u32 vt[4],who[1];int v[12]={0};char name[40]="";
 while(*p){int k=atoi(p);char*a=strchr(p,':');if(!a)break;a++;char*z=strchr(a,':');if(z)*z=0;
  if(k==1)snprintf(name,sizeof name,"%s",a);else if(k>1&&k<12)v[k]=atoi(a);if(!z)break;p=z+1;}
 vt[0]=SEL(dc_clicked);who[0]=(u32)(uintptr_t)vt;
 u32 al=G(_ZN12FLAlertLayer6createEP20FLAlertLayerProtocolPKcS3_S3_S3_f,(u32)(uintptr_t)who,(u32)" ",(u32)" \n \n \n ",(u32)"OK",(u32)"Unlink",f2u(320));if(!al)return;
 u32 menu=M32(al+0x1b0),to=M32(al+0x1c8);PPt w=winsize();float x=w.x/2,y=w.y/2;
 char t[64];snprintf(t,sizeof t,"%s (%d)",name,v[2]);u32 l=dc_text(to,t,"goldFont.fnt",x+17,y+45,.8f,.5f,210);
 int ic=v[9]<1?1:v[9]>30?30:v[9];u32 s=dc_icon("player_%02d_001.png",ic,v[10]),s2=s?dc_icon("player_%02d_2_001.png",ic,v[11]):0;
 if(s&&l){PPt z=size_of(s);if(s2){setpos(s2,z.x/2,z.y/2);VCALL(s,0xf0,s2,(u32)-1);}
  float lw=size_of(l).x*u2f(G(_ZN7cocos2d6CCNode8getScaleEv,l));G(_ZN7cocos2d6CCNode8setScaleEf,s,f2u(.85f));setpos(s,x+17-lw/2-22,y+45);VCALL(to,0xf0,s,10);}
 dc_stat(to,"GJ_starsIcon_001.png",v[3],x-88,y);dc_stat(to,"GJ_demonIcon_001.png",v[4],x,y);dc_stat(to,"GJ_hammerIcon_001.png",v[8],x+88,y);
 u32 xs=G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,(u32)"GJ_closeBtn_001.png");
 u32 it=xs?G(_ZN21CCMenuItemSpriteExtra6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,xs,0,al,SYM(_ZN12FLAlertLayer6onBtn1Ev),0):0;
 if(it){setpos(it,x-154-px(menu),y+84-py(menu));VCALL(menu,0xec,it);}
 /* the X closes it: as there, the OK button (which the window cannot do without) is hidden, and Unlink takes the middle */
 u32 ch=G(_ZN7cocos2d6CCNode11getChildrenEv,menu);if(cnt(ch)>1){G(_ZN7cocos2d6CCNode10setVisibleEb,at(ch,0),!it);if(it)setpos(at(ch,1),x-px(menu),py(at(ch,1)));}
 G(_ZN12FLAlertLayer4showEv,al);}
CB(dc_answer){static char b[512];int n=dc_body(ARG2,b,sizeof b);if(!dc_over(1))return;
 int linked=n>2&&!strncmp(b,"1:",2);PLOG("discord: %s\n",linked?"linked":n==1&&b[0]=='0'?"not linked":"no clear answer");
 if(linked){dc_menu=SELF;dc_profile(b);}else dc_login();}CB_END
HOOK(_ZN9MenuLayer17onGooglePlayGamesEv){dc_ask(ARG(0),1,SEL(dc_answer));RET(0);}HOOK_END
/* its picture: AF_discordBtn_001.png of AF_GameSheet (extra-assets/discord.py). Without that sheet the old one stays */
HOOK(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc){const char*n=(const char*)(uintptr_t)ARG(0);
 if(n&&!strcmp(n,"GJ_gpBtn_001.png")){u32 f=G(_ZN7cocos2d18CCSpriteFrameCache17spriteFrameByNameEPKc,G(_ZN7cocos2d18CCSpriteFrameCache22sharedSpriteFrameCacheEv),(u32)"AF_discordBtn_001.png");
  if(f)RET(G(_ZN7cocos2d8CCSprite6createEPNS_13CCSpriteFrameE,f));}
 RET(ORIG());}HOOK_END
/* the menu asks for this once it is made, and it would put the Google+ picture back */
HOOK(_ZN9MenuLayer18googlePlaySignedInEv){RET(0);}HOOK_END
#endif
/* every frame on the answer's label until the answer is there */
static void upd_text(u32 l,const char*t){G(_ZN7cocos2d13CCLabelBMFont9setStringEPKc,l,(u32)t);float w=size_of(l).x,k=.45f;if(w*k>360)k=360/w;G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,l,f2u(k));}
CB(upd_tick){if(upd_state>=2){upd_answer();upd_state=0;upd_text(SELF,upd_msg);}
 if(inst_state==1){plus_update_poll();static int last=-2;if(inst_state==1&&inst_pct!=last){last=inst_pct;char t[80];
  if(inst_pct>=0)snprintf(t,sizeof t,"Downloading the update: %d%%",inst_pct);else snprintf(t,sizeof t,inst_pct==-2?"Installing the update...":"Downloading the update...");upd_text(SELF,t);}}
 if(inst_state==2){inst_state=0;upd_text(SELF,"Updated: restarting...");plus_update_restart();}
 else if(inst_state==4){inst_state=0;upd_text(SELF,"This update needs a new APK: opened in your browser");open_url(UPD_PAGE);}
 else if(inst_state==3){inst_state=0;upd_text(SELF,"Could not install it here: opened in your browser");open_url(inst_url);}
 if(upd_state==1||inst_state==1)return;G(_ZN7cocos2d6CCNode10unscheduleEMNS_8CCObjectEFvfE,SELF,SEL(upd_tick),0);}CB_END
CB(cb_update){u32 self=SELF;G(_ZN7cocos2d6CCNode16removeChildByTagEib,self,UPD_TAG,1);
 PPt w=winsize(),o=pt(0,0);u32 l=G(_ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,(u32)"Checking for updates...",(u32)"bigFont.fnt",0,1,(u32)&o);if(!l)return;
 upd_text(l,"Checking for updates...");setpos(l,w.x/2,w.y/2-46);G(_ZN7cocos2d6CCNode6setTagEi,l,UPD_TAG);VCALL(self,0xf0,l,100);
 if(inst_state==1)upd_text(l,"Downloading the update...");   /* the last click's download is still going: this label follows it */
 else if(upd_state!=1){upd_state=1;plus_fetch(UPD_LIST,upd_buf,sizeof upd_buf,&upd_state);}   /* else the last click's question is still out */
 G(_ZN7cocos2d6CCNode8scheduleEMNS_8CCObjectEFvfE,l,SEL(upd_tick),0);}CB_END
static PPt size_of(u32 n){PPt s;memset(&s,0,sizeof s);CALLF(M32(M32(n)+0x84),(u32)&s,n);return s;}   /* getContentSize: the result first */
static void update_button(u32 self,int show){u32 menu=M32(self+TUT_MENU),next=M32(self+TUT_NEXT);if(!menu)return;
 G(_ZN7cocos2d6CCNode16removeChildByTagEib,menu,UPD_BTN,1);G(_ZN7cocos2d6CCNode16removeChildByTagEib,self,UPD_TAG,1);if(!show||!next)return;
 u32 sp=G(_ZN12ButtonSprite6createEPKcf,(u32)"Check for updates",f2u(.7f));if(!sp)return;
 u32 it=G(_ZN21CCMenuItemSpriteExtra6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,sp,0,self,SEL(cb_update),0);if(!it)return;
 G(_ZN7cocos2d6CCNode6setTagEi,it,UPD_BTN);VCALL(menu,0xec,it);
 float nw=size_of(next).x*u2f(G(_ZN7cocos2d6CCNode8getScaleEv,next)),bw=size_of(it).x;
 setpos(it,px(next)-nw/2-bw/2-10,py(next));}
#endif
static void version_page(u32 self,u32 pg){u32 box=M32(self+TUT_BOX);
#ifdef PLUS_IOS
 for(int i=0;i<3;i++){u32 c=G(_ZN7cocos2d6CCNode13getChildByTagEi,self,0x7e570+i);if(c)G(_ZN7cocos2d6CCNode11removeChildEPS0_b,self,c,1);}   /* no removeChildByTag found there */
#else
 for(int i=0;i<3;i++)G(_ZN7cocos2d6CCNode16removeChildByTagEib,self,0x7e570+i,1);   /* last time's, when the page changes */
 update_button(self,pg==1);
#endif
 if(pg!=1)return;
 /* the page's own picture sits behind the panel (this menu shows nothing in v1.4): hidden, and the text goes on the layer, over the panel */
 u32 ch=box?G(_ZN7cocos2d6CCNode11getChildrenEv,box):0;for(u32 i=0;i<cnt(ch);i++)G(_ZN7cocos2d6CCNode10setVisibleEb,at(ch,i),0);
 PPt w=winsize(),o=pt(0,0);static const char*const t[3]={PLUS_TITLE,"Version",AF_VERSION};static const float y[3]={55,12,-22},k[3]={.55f,.8f,.7f};
 for(int i=0;i<3;i++){u32 l=G(_ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,(u32)t[i],(u32)(i==2?"goldFont.fnt":"bigFont.fnt"),0,1,(u32)&o);
  if(!l)continue;G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,l,f2u(k[i]));setpos(l,w.x/2,w.y/2+y[i]);G(_ZN7cocos2d6CCNode6setTagEi,l,0x7e570+i);VCALL(self,0xf0,l,100);}}
#ifdef PLUS_DESKTOP
void plus_version_page(u32 self,u32 pg){version_page(self,pg);}   /* main.c already replaces loadPage on desktop */
#elif !defined(PLUS_IOS)   /* iOS: v14.c's own loadPage hook calls version_page */
HOOK(_ZN13TutorialLayer8loadPageEi){u32 self=ARG(0),pg=ARG(1);u32 r=ORIG();version_page(self,pg);RET(r);}HOOK_END
#endif
/* Then (once v1.4 has added its own page of 45 and FREE rotate buttons) three pages instead of four:
   page 2 is the small moves and the 1/60 arrows, page 3 the flips, the 90, 45 and FREE rotates. The buttons are moved, not copied. */
static u32 page_menu(u32 pg){u32 ch=pg?G(_ZN7cocos2d6CCNode11getChildrenEv,pg):0;for(u32 i=0;i<cnt(ch);i++)if(is_class(at(ch,i),"CCMenu"))return at(ch,i);return 0;}
static void move_item(u32 it,u32 menu,float x,float y){G(_ZN7cocos2d8CCObject6retainEv,it);G(_ZN7cocos2d6CCNode26removeFromParentAndCleanupEb,it,0);
 VCALL(menu,0xec,it);setpos(it,x,y);G(_ZN7cocos2d8CCObject7releaseEv,it);}
static void merge_pages(void){if(!fine_btn[0])return;
#ifdef PLUS_IOS
 return;   /* iOS has no page of 45 and FREE rotate buttons, and its BoomScrollLayer is laid out differently */
#endif
 u32 m3=G(_ZN7cocos2d6CCNode9getParentEv,fine_btn[0]),pg3=m3?G(_ZN7cocos2d6CCNode9getParentEv,m3):0,bs=pg3;
 while(bs&&!is_class(bs,"BoomScrollLayer"))bs=G(_ZN7cocos2d6CCNode9getParentEv,bs);
 int n=bs?(int)G(_ZN15BoomScrollLayer13getTotalPagesEv,bs):0;
 if(n!=4||G(_ZN15BoomScrollLayer7getPageEi,bs,2)!=pg3){PLOG("edit pages: left as they are (%d pages)\n",n);return;}
 u32 m2=page_menu(G(_ZN15BoomScrollLayer7getPageEi,bs,1)),pg4=G(_ZN15BoomScrollLayer7getPageEi,bs,3),m4=page_menu(pg4);
 u32 c2=m2?G(_ZN7cocos2d6CCNode11getChildrenEv,m2):0,c4=m4?G(_ZN7cocos2d6CCNode11getChildrenEv,m4):0;
 if(cnt(c2)!=12||cnt(c4)!=3){PLOG("edit pages: left as they are (%u and %u buttons)\n",cnt(c2),cnt(c4));return;}
 u32 b2[12],b4[3];float sx[12],sy[12];for(int k=0;k<12;k++){b2[k]=at(c2,k);sx[k]=px(b2[k]);sy[k]=py(b2[k]);}for(int k=0;k<3;k++)b4[k]=at(c4,k);
 for(int k=0;k<4;k++)move_item(b2[8+k],m3,sx[k],sy[k]);
 for(int k=0;k<3;k++)move_item(b4[k],m3,sx[4+k],sy[4+k]);
 for(int k=0;k<4;k++)move_item(fine_btn[k],m2,sx[8+k],sy[8+k]);
 G(_ZN15BoomScrollLayer10removePageEPN7cocos2d7CCLayerE,bs,pg4);
 u32 dots=M32(bs+0x13c);   /* the page dots (sprites), one per page when it was made: the removed page's goes too */
 if(dots&&is_class(dots,"CCArray")&&cnt(dots)==4){u32 d=at(dots,3);G(_ZN7cocos2d6CCNode26removeFromParentAndCleanupEb,d,1);G(_ZN7cocos2d7CCArray16removeLastObjectEb,dots,1);}
 G(_ZN15BoomScrollLayer10updateDotsEv,bs);PLOG("edit pages: merged into 3\n");}

/* objects outside the current layer, or not matching the select filter, cannot be picked */
HOOK(_ZN16LevelEditorLayer13objectsInRectEN7cocos2d6CCRectE){u32 a=ORIG();if(ed_layer<0&&!sel_mode&&!pf_on)RET(a);
 for(u32 i=cnt(a);i-->0;)if(!passes(at(a,i)))G(_ZN7cocos2d7CCArray19removeObjectAtIndexEjb,a,i,1);RET(a);}HOOK_END
HOOK(_ZN16LevelEditorLayer16objectAtPositionEN7cocos2d7CCPointE){if(ed_layer<0&&!sel_mode&&!pf_on)RET(ORIG());
 u32 l=ARG(0),p=ARG(1);PRect rc;memset(&rc,0,sizeof rc);G(_ZN7cocos2d6CCRectC1Effff,(u32)&rc,M32(p+0x18),M32(p+0x1c),0,0);
 u32 a=G(_ZN16LevelEditorLayer13objectsInRectEN7cocos2d6CCRectE,l,(u32)&rc);RET(cnt(a)?at(a,0):0);}HOOK_END
HOOK(_ZN16LevelEditorLayer19addObjectFromStringESs){u32 l=layer_in((const char*)(uintptr_t)M32(ARG(1)));u32 o=ORIG();
 if(o){obj_put(o,ed_pasting&&ed_layer>=0?(u32)ed_layer|(l&(PREVIEW_BIT|DISABLED_BIT)):(u32)l);obj_fade(o,0);}RET(o);}HOOK_END
HOOK(_ZN16LevelEditorLayer23createObjectsFromStringESs){ed_pasting=1;u32 r=ORIG();ed_pasting=0;RET(r);}HOOK_END
HOOK(_ZN16LevelEditorLayer12createObjectEPKcN7cocos2d7CCPointE){u32 o=ORIG();if(o)obj_put(o,ed_layer<0?0:ed_layer);RET(o);}HOOK_END
static int paint_dirty;   /* undo or redo brought objects back, maybe with colors from before Preview Mode was turned off */
HOOK(_ZN16LevelEditorLayer14undoLastActionEv){u32 l=ARG(0),r=ORIG();paint_dirty=1;fade_all(l);RET(r);}HOOK_END
HOOK(_ZN16LevelEditorLayer14redoLastActionEv){u32 l=ARG(0),r=ORIG();paint_dirty=1;fade_all(l);RET(r);}HOOK_END
/* the save string: key 20 for the layer; a spinning saw is saved at the rotation it had before it started */
/* std::string::append(const char*), not exported: its address is found per library */
#ifdef PLUS_DESKTOP
#ifndef AF_BASE   /* where libgame.so is: elsewhere only in the browser */
#define AF_BASE 0x50000000u
#endif
static const u32 plus_str_append=AF_BASE+0x2b19a4;
#else
extern u32 plus_str_append;
#endif
HOOK(_ZN10GameObject13getSaveStringEv){u32 res=ARG(0),o=ARG(1);float*rp=0,now=0;
 if(animating(o)&&(rp=rot_slot(o,0))){now=u2f(G(_ZN7cocos2d6CCNode11getRotationEv,o));G(_ZN7cocos2d6CCNode11setRotationEf,o,f2u(*rp));}
 u32 r=ORIG();if(rp)G(_ZN7cocos2d6CCNode11setRotationEf,o,f2u(now));
 u32 d=obj_data(o),l=(d&0xffff)|(d&PREVIEW_BIT?0x10000:0)|(d&DISABLED_BIT?0x20000:0);if(l&&plus_str_append){char b[16];snprintf(b,sizeof b,",20,%u",l);CALLF(plus_str_append,res,(u32)b);}RET(r);}HOOK_END

/* ---- drawing on the grid layer, in level coordinates (30 units a block, ground at 90) */
static void line(float x0,float y0,float x1,float y1){PPt a=pt(x0,y0),b=pt(x1,y1);G(_ZN7cocos2d10ccDrawLineERKNS_7CCPointES2_,(u32)&a,(u32)&b);}
static void rgba(u32 r,u32 g,u32 b,u32 a){G(_ZN7cocos2d13ccDrawColor4BEhhhh,r,g,b,a);}
typedef struct{float x0,x1,y0,y1;}View;
static void hit_one(u32 o,void*x){View*v=x;float ox=px(o),oy=py(o);DBG_N(dbg_objs);if(ox<v->x0-200||ox>v->x1+200||oy<v->y0-200||oy>v->y1+200)return;
 if(!on_layer(o))return;
 u32 t=G(_ZNK10GameObject7getTypeEv,o);if(t==7)return;            /* decoration */
 DBG_N(dbg_hits);
 if(t==2)rgba(255,40,40,255);else if(t==0)rgba(60,120,255,255);else rgba(40,255,60,255);
 float rad=u2f(G(_ZNK10GameObject9getRadiusEv,o));
 if(rad>0){PPt c=pt(ox,oy);G(_ZN7cocos2d12ccDrawCircleERKNS_7CCPointEffjb,(u32)&c,f2u(rad),0,32,0);return;}
 PRect r;memset(&r,0,sizeof r);G(_ZN10GameObject13getObjectRectEv,(u32)&r,o);
#ifdef PLUS_DEBUG
 if(dbg_frames%120==1)DBG("  rect key %u type %u at %d,%d: %d,%d size %d x %d (fields %08x %08x, w %d h %d)\n",obj_key(o),t,(int)ox,(int)oy,(int)r.o.x,(int)r.o.y,(int)r.s.x,(int)r.s.y,M32(o+0x2bc),M32(o+0x2c0),(int)F32(o+0x2bc),(int)F32(o+0x2c0));
#endif
 if(r.s.x<=0&&r.s.y<=0)return;
 /* an object placed in this session may still have its box where it was made (iOS: the level's corner): centre it on the object */
 {float cx=r.o.x+r.s.x/2,cy=r.o.y+r.s.y/2;if(cx-ox>30||ox-cx>30||cy-oy>30||oy-cy>30){r.o.x=ox-r.s.x/2;r.o.y=oy-r.s.y/2;}}
 PPt a=pt(r.o.x,r.o.y),b=pt(r.o.x+r.s.x,r.o.y+r.s.y);G(_ZN7cocos2d10ccDrawRectENS_7CCPointES0_,(u32)&a,(u32)&b);}
/* ship and UFO: 10 blocks, ball: 8, from a floor of max(floor((y-150 or -120)/30)*30, 90), as PlayLayer::switchToFlyMode/RollMode */
typedef struct{float x,y;int kind,on;}Portal;
static Portal portals[2048];static int nport;
static int portal_kind(u32 o){u32 k=obj_key(o);return k==13||k==111?1:k==47?2:k==12?3:0;}
static void portal_one(u32 o,void*x){(void)x;int kind=portal_kind(o);if(!kind||nport>=2048)return;
 portals[nport].x=px(o);portals[nport].y=py(o);portals[nport].kind=kind;portals[nport].on=(obj_data(o)&PREVIEW_BIT)!=0;nport++;}
static int by_px(const void*a,const void*b){float x=((const Portal*)a)->x,y=((const Portal*)b)->x;return x<y?-1:x>y;}
static void draw_portals(View*v){int*age=&portal_age;if(!(*age)--||!nport){*age=20;nport=0;each_object(lel_,portal_one,0);qsort(portals,nport,sizeof*portals,by_px);}
 GL_LINE_WIDTH(2.f);
 for(int i=0;i<nport;i++){if(portals[i].kind==3||!portals[i].on)continue;float x0=portals[i].x,x1=i+1<nport?portals[i+1].x:x0+3000;if(x1<v->x0||x0>v->x1)continue;
  int ball=portals[i].kind==2;float f=floorf((portals[i].y-(ball?120.f:150.f))/30.f)*30.f;if(f<90)f=90;float c=f+(ball?240.f:300.f);
  rgba(ball?255:0,ball?160:220,ball?0:255,220);line(x0,f,x1,f);line(x0,c,x1,c);}}
static View view_of(u32 node){PPt w=winsize(),a=to_node(node,0,0),b=to_node(node,w.x,w.y);
 View v={a.x<b.x?a.x:b.x,a.x<b.x?b.x:a.x,a.y<b.y?a.y:b.y,a.y<b.y?b.y:a.y};return v;}
/* the grid layer draws under the objects: 40 cells under the ground (plus_ground_limits, recomp.py and main.c's camera go with it) */
#define UNDER 40
/* Show Grid off: the game draws its grid lines black and the start and ground lines white; only the black ones are left out */
static int grid_skip,grid_black;
#ifdef PLUS_IOS
/* iOS: ccDrawColor4B can't be hooked (it starts by loading a constant relative to itself, which Substrate's moved copy
   gets wrong); the colour it set is read back instead */
int plus_color_is_black(void);
HOOK(_ZN7cocos2d10ccDrawLineERKNS_7CCPointES2_){if(grid_skip&&plus_color_is_black())RET(0);RET(ORIG());}HOOK_END
#else
HOOK(_ZN7cocos2d13ccDrawColor4BEhhhh){if(grid_skip)grid_black=!(ARG(0)&255)&&!(ARG(1)&255)&&!(ARG(2)&255);RET(ORIG());}HOOK_END
HOOK(_ZN7cocos2d10ccDrawLineERKNS_7CCPointES2_){if(grid_skip&&grid_black)RET(0);RET(ORIG());}HOOK_END
#endif
HOOK(_ZN13DrawGridLayer4drawEv){u32 self=ARG(0);grid_skip=lel_&&!show_grid;grid_black=0;u32 r=ORIG();grid_skip=0;if(!lel_||!show_grid)RET(r);View v=view_of(self);
 GL_LINE_WIDTH(1.f);rgba(0,0,0,90);float gx0=floorf(v.x0/30)*30;if(gx0<0)gx0=0;
 for(float x=gx0;x<=v.x1;x+=30)line(x,90-30.f*UNDER,x,90);for(int k=1;k<=UNDER;k++)line(gx0,90-30.f*k,v.x1,90-30.f*k);
 rgba(255,255,255,255);RET(r);}HOOK_END
/* hitboxes and portal grounds go over the objects: a plain node in the level's layer, given a copy of CCNode's vtable
   whose draw (at 0x10c) is ours */
#define NODE_VT_WORDS ((0x130-8)/4)
static u32 ovl_vt[2+NODE_VT_WORDS];   /* with the offset-to-top and type info words in front, as in a real vtable */
static void preview_check_update(void);
static void sp_popup_update(void);
/* Show Ground: v1.4 keeps the setting as bit 4 of the level layer's tag and adds a ground layer (tag 0x6764) that it never shows.
   Ours: copies of the game's ground, side by side under the view, wherever it is scrolled or zoomed to. */
static int pv_on(u32 gl){return own_checks?own_pv:(G(_ZN7cocos2d6CCNode6getTagEv,gl)&2)!=0;}
static int gr_on(u32 gl){return own_checks?own_gr:(G(_ZN7cocos2d6CCNode6getTagEv,gl)&4)!=0;}
#ifdef PLUS_DESKTOP
/* the box in the top left corner that says what F3 or F5 did: see-through black with green chatFont text, fading in and out in 0.2 s and
   staying for a second in between. Another press changes the text of the one that is there. It starts below the FPS counter */
#define NOTE_TAG 0x7e580
static void note_fade(u32 n,int a){G(_ZN7cocos2d6CCNode14stopAllActionsEv,n);
 u32 q=G(_ZN7cocos2d10CCSequence6createEPNS_18CCFiniteTimeActionES2_,G(_ZN7cocos2d8CCFadeTo6createEfh,f2u(.2f),a),G(_ZN7cocos2d11CCDelayTime6createEf,f2u(1.f)));
 G(_ZN7cocos2d6CCNode9runActionEPNS_8CCActionE,n,G(_ZN7cocos2d10CCSequence6createEPNS_18CCFiniteTimeActionES2_,q,G(_ZN7cocos2d8CCFadeTo6createEfh,f2u(.2f),0)));}
static void editor_note(const char*what,int on){if(!ui_)return;static char t[40];snprintf(t,sizeof t,"%s: %s",what,on?"On":"Off");
 u32 b=G(_ZN7cocos2d6CCNode13getChildByTagEi,ui_,NOTE_TAG),l=b?G(_ZN7cocos2d6CCNode13getChildByTagEi,b,1):0;const float h=21,k=0.7f;
 if(b)G(_ZN7cocos2d13CCLabelBMFont9setStringEPKc,l,(u32)t);
 else{static const u8 black[4]={0,0,0,0},green[3]={0,230,20};b=G(_ZN7cocos2d12CCLayerColor6createERKNS_10_ccColor4BEff,(u32)black,f2u(h),f2u(h));PPt o=pt(0,0);l=G(_ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,(u32)t,(u32)"chatFont.fnt",0,0,(u32)&o);if(!b||!l)return;
  G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,l,f2u(k));G(_ZN7cocos2d13CCLabelBMFont8setColorERKNS_10_ccColor3BE,l,(u32)green);G(_ZN7cocos2d13CCLabelBMFont10setOpacityEh,l,0);
  G(_ZN7cocos2d6CCNode6setTagEi,b,NOTE_TAG);G(_ZN7cocos2d6CCNode6setTagEi,l,1);VCALL(b,0xf0,l,1);VCALL(ui_,0xf0,b,100);}
 PPt z;memset(&z,0,sizeof z);CALLF(M32(M32(l)+0x84),(u32)&z,l);   /* getContentSize: the result first */
 float w=z.x*k+22;G(_ZN7cocos2d12CCLayerColor20changeWidthAndHeightEff,b,f2u(w),f2u(h));setpos(b,7,winsize().y-12-h);setpos(l,w/2,h/2);
 note_fade(b,102);note_fade(l,255);}
/* the editor's F3 (Preview Mode) and F5 (hitboxes): the pause menu's checkboxes, which read the same settings when it opens */
void plus_editor_switch(int hit){if(!lel_)return;if(hit){show_hit=!show_hit;pref_put(0,show_hit);editor_note("Show Hitboxes",show_hit);return;}
 u32 gl=G(_ZNK16LevelEditorLayer12getGameLayerEv,lel_),t=G(_ZN7cocos2d6CCNode6getTagEv,gl)^2,u=G(_ZN7cocos2d13CCUserDefault17sharedUserDefaultEv);
 G(_ZN7cocos2d6CCNode6setTagEi,gl,t);G(_ZN7cocos2d13CCUserDefault13setBoolForKeyEPKcb,u,(u32)"gdps_preview_mode",t>>1&1);G(_ZN7cocos2d13CCUserDefault5flushEv,u);editor_note("Preview Mode",t>>1&1);}
#endif
#define GROUND_TAG 0x6764
#define NGROUND 8
static u32 grounds[NGROUND];static int nground;static u8 ground_col0[3]={255,255,255};
static u32 make_ground(u32 gl){u32 g=G(_ZN13GJGroundLayer6createEv);if(!g)return 0;
 u32 sp=G(_ZNK13GJGroundLayer15getGroundSpriteEv,g),ln=G(_ZNK13GJGroundLayer7getLineEv,g),ch=G(_ZN7cocos2d6CCNode11getChildrenEv,g);
 for(u32 i=0;i<cnt(ch);i++){u32 c=at(ch,i);if(c!=sp&&c!=ln)G(_ZN7cocos2d6CCNode10setVisibleEb,c,0);}

 if(ln)G(_ZN7cocos2d8CCSprite12setBlendFuncENS_12_ccBlendFuncE,ln,0x302,0x303);
 if(sp){const u8*c=(const u8*)(uintptr_t)G(_ZN7cocos2d8CCSprite8getColorEv,sp);if(c)memcpy(ground_col0,c,3);}   /* normal blending: its own (additive) would stay set for the grid lines after it, making the black ones vanish */
 VCALL(gl,0xf0,g,-2);return g;}
static void ground_update(void){
 static u32 for_lel;if(for_lel!=lel_){for_lel=lel_;nground=0;memset(grounds,0,sizeof grounds);}   /* a new editor: the old copies went with it */
 u32 gl=G(_ZNK16LevelEditorLayer12getGameLayerEv,lel_);if(!gl)return;
 u32 v14g=G(_ZN7cocos2d6CCNode13getChildByTagEi,gl,GROUND_TAG);if(v14g)G(_ZN7cocos2d6CCNode10setVisibleEb,v14g,0);
 int on=gr_on(gl),need=0;float x=0,w=winsize().x;
 if(on){View v=view_of(gl);float gw=0;
  if(!grounds[0]){grounds[0]=make_ground(gl);nground=grounds[0]?1:0;}
  if(grounds[0])gw=u2f(G(_ZNK13GJGroundLayer14getGroundWidthEv,grounds[0]));
  if(gw<1)gw=w;x=floorf(v.x0/gw)*gw;need=(int)ceilf((v.x1-x)/w);if(need<1)need=1;if(need>NGROUND)need=NGROUND;
  while(nground<need){u32 g=make_ground(gl);if(!g)break;grounds[nground++]=g;}}
 for(int i=0;i<nground;i++){int vis=i<need;G(_ZN7cocos2d6CCNode10setVisibleEb,grounds[i],vis);if(vis)setpos(grounds[i],x+i*w,0);}}
/* Preview Mode (bit 2 of the level layer's tag, v1.4's checkbox): the background, the ground and the objects in the level's colors,
   the start colors changed by the BG (29) and G (30) color triggers left of the middle of the view, as when playing.
   While the editor's music plays, its line (v1.4's Play button, tag MUSIC_LINE on the game layer, moving at the player's
   311.58 units a second) takes the place of the middle of the view, and each trigger it has passed fades its color in over
   the trigger's duration, from wherever the color was, as when playing. */
#ifdef PLUS_IOS
#define COL3(f,...) ({u8 _c[4]={0,0,0,0};CALLF(SYM(f),(u32)(uintptr_t)_c,__VA_ARGS__);(u32)_c[0]|(u32)_c[1]<<8|(u32)_c[2]<<16;})   /* iOS: a 3-byte struct comes back through a pointer */
#define TINT_DUR(o) 0.f   /* iOS: GameObject::getTintDuration has no address in the map yet, so the colors change at once */
#else
#define COL3(f,...) G(f,__VA_ARGS__)
#define TINT_DUR(o) u2f(G(_ZNK10GameObject15getTintDurationEv,(o)))
#endif
#define MUSIC_LINE 0x7a10
#define PLAYER_SPEED 311.58f
#define TINT_MAX 4096
typedef struct{float x,len;u32 c;}Trig;
typedef struct{float cx;int fade,n[3];Trig t[3][TINT_MAX];}Tint;   /* [0] BG triggers, [1] G triggers, [2] Obj triggers, left of cx */
static Tint tint;
static void tint_one(u32 o,void*x){Tint*t=x;u32 k=obj_key(o);if(k!=29&&k!=30&&k!=105)return;float ox=px(o);if(ox>t->cx)return;
 int ch=k==105?2:k==30;if(t->n[ch]>=TINT_MAX)return;Trig*r=&t->t[ch][t->n[ch]++];r->x=ox;r->c=COL3(_ZNK10GameObject12getTintColorEv,o);
 r->len=t->fade?TINT_DUR(o)*PLAYER_SPEED:0;}
static int by_trig_x(const void*a,const void*b){float x=((const Trig*)a)->x,y=((const Trig*)b)->x;return x<y?-1:x>y;}
static u32 mix_rgb(u32 a,u32 b,float k){u32 r=0;for(int s=0;s<24;s+=8){float p=a>>s&255,q=b>>s&255;r|=(u32)(p+(q-p)*k+0.5f)<<s;}return r;}
/* the color at x: each trigger, in order, fades from the color at its own x to its color over len units */
static u32 tint_at(Trig*t,int n,u32 start,float x){qsort(t,n,sizeof*t,by_trig_x);u32 from=start,to=start;float x0=0,len=0;
 for(int i=0;i<=n;i++){float at=i<n?t[i].x:x,k=len>0?(at-x0)/len:1;u32 c=k>=1?to:mix_rgb(from,to,k<0?0:k);if(i==n)return c;
  from=c;to=t[i].c;x0=t[i].x;len=t[i].len;}return to;}
static void set_rgb(u32 spr,u32 c){u8 b[4]={c&255,(c>>8)&255,(c>>16)&255,0};G(_ZN7cocos2d8CCSprite8setColorERKNS_10_ccColor3BE,spr,(u32)b);}
#ifndef PLUS_IOS   /* iOS: these GameObject functions have no address in the map yet */
/* Preview Mode on the objects, as PlayLayer does it: those the Obj trigger (105) tints get its color (white before the
   first), and the glowing ones are drawn adding their light, from a batch of their own behind the others, in the player's
   first or second color. Selected objects keep the editor's green. */
#define ADD_BATCH 0x7a11
#define SEL_GREEN 0x00ff00u
typedef struct{int on;u32 main,add,obj,p1,p2;}Paint;
/* Objects are drawn in the order of the batch's list. The glowing ones come back at the end of it, so each object's place from
   before is kept (by address: one deleted meanwhile is only never found) and the batch is sorted by it once they are back */
#define PLACES 65536
static struct{u32 o,at;}places[PLACES];static int nplaces,moved;
static u32 place_slot(u32 o){u32 h=o*2654435761u>>16;while(places[h].o&&places[h].o!=o)h=(h+1)%PLACES;return h;}
static void places_keep(u32 batch){memset(places,0,sizeof places);nplaces=0;u32 ch=G(_ZN7cocos2d6CCNode11getChildrenEv,batch),n=cnt(ch);
 for(u32 i=0;i<n&&nplaces<PLACES*3/4;i++){u32 o=at(ch,i),h=place_slot(o);if(!places[h].o)nplaces++;places[h].o=o;places[h].at=i;}}
static void places_restore(u32 batch){u32 ch=G(_ZN7cocos2d6CCNode11getChildrenEv,batch),n=cnt(ch);
 for(u32 i=0;i<n;i++){u32 o=at(ch,i),h=place_slot(o);G(_ZN7cocos2d6CCNode17setOrderOfArrivalEi,o,places[h].o?places[h].at:PLACES+i);}}   /* new ones after the others; moving marked the batch to be sorted */
static u32 player_color(u32 gm,u32 idx){return COL3(_ZN11GameManager11colorForIdxEi,gm,idx)&0xffffff;}
/* seen only in the editor: enter effects, triggers and the Start Pos */
static int editor_only(u32 o){u32 k=obj_key(o);return (k>=22&&k<=33)||(k>=55&&k<=59)||k==104||k==105;}
static void paint_one(u32 o,void*x){const Paint*p=x;u32 c;
 if(G(_ZNK10GameObject16getBlendAdditiveEv,o)&255){u32 from=p->on?p->main:p->add,to=p->on?p->add:p->main;
  if(from&&to&&G(_ZN7cocos2d6CCNode9getParentEv,o)==from){G(_ZN7cocos2d6CCNode26removeFromParentAndCleanupEb,o,0);VCALL(to,0xec,o);moved++;}
  if(G(_ZNK10GameObject17getUsePlayerColorEv,o)&255)c=p->p1;else if(G(_ZNK10GameObject18getUsePlayerColor2Ev,o)&255)c=p->p2;else return;}
 else if((G(_ZNK10GameObject15getIsTintObjectEv,o)&255)&&!editor_only(o))c=p->obj;
 else return;
 if(!p->on)c=0xffffff;else if(c==SEL_GREEN)c=0x01ff00;   /* that very green would count as selected */
 const u8*b=(const u8*)(uintptr_t)G(_ZN7cocos2d8CCSprite8getColorEv,o);u32 now=b[0]|b[1]<<8|b[2]<<16;
 if(now!=SEL_GREEN&&now!=c)G(_ZN10GameObject14setObjectColorEN7cocos2d10_ccColor3BE,o,c);}
static void paint_objects(u32 gl,int on,u32 obj){
 static int was;static u32 for_lel;if(for_lel!=lel_){for_lel=lel_;was=0;paint_dirty=0;}
 if(!on&&!was&&!paint_dirty)return;
 Paint p={on,M32(lel_+0x140),G(_ZN7cocos2d6CCNode13getChildByTagEi,gl,ADD_BATCH),obj&0xffffff,0xffffff,0xffffff};
 if(on&&!p.add&&p.main){u32 tex=G(_ZN7cocos2d17CCSpriteBatchNode10getTextureEv,p.main);p.add=tex?G(_ZN7cocos2d17CCSpriteBatchNode6createEPNS_11CCTexture2DEj,tex,29):0;
  if(p.add){G(_ZN7cocos2d17CCSpriteBatchNode12setBlendFuncENS_12_ccBlendFuncE,p.add,0x302,1);G(_ZN7cocos2d6CCNode6setTagEi,p.add,ADD_BATCH);VCALL(gl,0xf0,p.add,-1);}}
 u32 gm=on?G(_ZN11GameManager11sharedStateEv):0;
 if(gm){p.p1=player_color(gm,G(_ZNK11GameManager14getPlayerColorEv,gm));p.p2=player_color(gm,G(_ZNK11GameManager15getPlayerColor2Ev,gm));}
 if(on&&!was&&p.main)places_keep(p.main);
 moved=0;each_object(lel_,paint_one,&p);if(!on&&was&&moved)places_restore(p.main);was=on;paint_dirty=0;}
#endif
static void preview_update(void){
 static int was;u32 gl=G(_ZNK16LevelEditorLayer12getGameLayerEv,lel_);if(!gl)return;
 int on=pv_on(gl);
#ifndef PLUS_IOS
 if(!on)paint_objects(gl,0,0xffffff);
#endif
 if(!on&&!was)return;
 u32 bg=0xffffff,gc=ground_col0[0]|ground_col0[1]<<8|ground_col0[2]<<16;
 if(on){u32 ls=G(_ZNK16LevelEditorLayer16getLevelSettingsEv,lel_),line=G(_ZN7cocos2d6CCNode13getChildByTagEi,gl,MUSIC_LINE);View v=view_of(gl);
  Tint*t=&tint;t->cx=line?px(line):(v.x0+v.x1)/2;t->fade=line!=0;t->n[0]=t->n[1]=t->n[2]=0;each_object(lel_,tint_one,t);
  bg=tint_at(t->t[0],t->n[0],ls?COL3(_ZNK19LevelSettingsObject15getStartBGColorEv,ls):0xffffff,t->cx);
  gc=tint_at(t->t[1],t->n[1],ls?COL3(_ZNK19LevelSettingsObject14getStartGColorEv,ls):gc,t->cx);
#ifndef PLUS_IOS
  paint_objects(gl,1,tint_at(t->t[2],t->n[2],0xffffff,t->cx));
#endif
 }
 was=on;if(bg_spr&&is_class(bg_spr,"CCSprite"))set_rgb(bg_spr,bg);
 for(int i=0;i<nground;i++){u32 sp=G(_ZNK13GJGroundLayer15getGroundSpriteEv,grounds[i]);if(sp)set_rgb(sp,gc);}}
CB(ovl_draw){if(!lel_)return;
#ifdef PLUS_DEBUG
 if(dbg_frames++%120==0){View w=view_of(SELF);DBG("overlay frame %d: view %d..%d x %d..%d, hitboxes %d, last %d drawn of %d\n",dbg_frames,(int)w.x0,(int)w.x1,(int)w.y0,(int)w.y1,show_hit,dbg_hits,dbg_objs);}
 dbg_hits=dbg_objs=0;
#endif
 ground_update();preview_update();if(anim_pending){anim_set(1);if(anim_n||++anim_tries>120)anim_pending=0;}   /* until the level's objects are there (iOS: some frames after the first) */preview_check_update();pf_wait();sp_popup_update();View v=view_of(SELF);
 draw_portals(&v);
 if(show_hit){GL_LINE_WIDTH(1.5f);each_object(lel_,hit_one,&v);}
 rgba(255,255,255,255);GL_LINE_WIDTH(1.f);}CB_END
static void add_overlay(u32 lel){u32 g=G(_ZNK16LevelEditorLayer12getGameLayerEv,lel),n=G(_ZN7cocos2d6CCNode6createEv);if(!g||!n)return;
 u32 vt=M32(n)-8;for(int i=0;i<2+NODE_VT_WORDS;i++)ovl_vt[i]=M32(vt+4*i);ovl_vt[2+0x10c/4]=SEL(ovl_draw);
 M32(n)=(u32)(uintptr_t)&ovl_vt[2];VCALL(g,0xf0,n,0x7fff);DBG("overlay %08x added to %08x (vtable %08x, draw %08x)\n",n,g,vt,M32(vt+8+0x10c));}

/* Wave 4 and 5 songs: ids 57-66 (Wave 4) and 67-76 (Wave 5, by title) after AlterFive's 0-56, new artists 37-41 and 42-48
   after its 0-35 (36 is its empty entry). Levels store the song's number: only ever add at the end.
   The desktop build hooks the game's LevelTools functions, which AlterFive's extension answers (ORIG is the extension's);
   on Android the extension has hooked those already, so its own functions are hooked instead. The song pickers' limits
   are raised to match: recomp.py PATCHES_ALL on desktop, song_limits() below on Android. */
#define SONG4_FIRST 57
#define ART4_FIRST 37
static const struct{const char*title,*file,*url;int artist;}song4[]={
 {"ANTONYMPH","ANTONYMPH.mp3","https://www.newgrounds.com/audio/listen/1538347",37},
 {"Massive Discharge","MassiveDischarge.mp3","https://www.newgrounds.com/audio/listen/565377",30},
 {"30.000","30000.mp3","https://www.newgrounds.com/audio/listen/772738",38},
 {"Blaze","Blaze.mp3","https://www.newgrounds.com/audio/listen/71906",20},
 {"Summer Breeze","SummerBreeze.mp3","https://www.newgrounds.com/audio/listen/622111",3},
 {"Up In My Jam","UpInMyJam.mp3","https://www.newgrounds.com/audio/listen/538102",39},
 {"Captain Cool","CaptainCool.mp3","https://www.newgrounds.com/audio/listen/402814",16},
 {"Powerful Sample Generator","PowerfulSampleGenerator.mp3","https://www.youtube.com/watch?v=PK1hErnozbk",40},
 {"Chaoz Airflow","ChaozAirflow.mp3","https://www.newgrounds.com/audio/listen/245921",8},
 {"Colors","Colors.mp3","https://www.youtube.com/watch?v=eyLml-zzXzw",41},
 /* Wave 5 */
 {"Bouncy BitHouse","BouncyBitHouse.mp3","https://www.newgrounds.com/audio/listen/554044",2},
 {"Citrus","Citrus.mp3","https://www.newgrounds.com/audio/listen/1660304",42},
 {"Ego Renegade Boy","EgoRenegadeBoy.mp3","https://www.youtube.com/watch?v=OSYmTw6_bjc",43},
 {"Energy Drink","EnergyDrink.mp3","https://www.youtube.com/watch?v=5IOVkstxkdE",44},
 {"Eternity","Eternity.mp3","https://www.newgrounds.com/audio/listen/318016",0},
 {"hellooo wowowow","HelloooWowowow.mp3","https://www.newgrounds.com/audio/listen/1091342",45},
 {"Rebirth Blaster","RebirthBlaster.mp3","https://www.newgrounds.com/audio/listen/908247",46},
 {"Sound Blast","SoundBlast.mp3","https://www.newgrounds.com/audio/listen/422675",0},
 {"Time Lapse","TimeLapse.mp3","https://www.youtube.com/watch?v=3fxq7kqyWO8",47},
 {"Visions","Visions.mp3","https://www.youtube.com/watch?v=uluzEwwYOwg",48}};
/* Each artist has a Newgrounds page or a YouTube channel (0: none): the song's window shows a button for each it is given. */
static const struct{const char*name,*ng,*yt;}art4[]={
 {"Vylet Pony","https://vyletpony.newgrounds.com/",0},{"ColBreakz","https://colbreakz.newgrounds.com/",0},
 {"Kubbi","https://kubbi.newgrounds.com/",0},{"TOWBEENZ",0,"https://www.youtube.com/@towbeenz"},
 {"Tobu",0,"https://www.youtube.com/channel/UCAA6pKrh72sARBb7JCfp8AA"},
 /* Wave 5 */
 {"Avixel","https://avixel.newgrounds.com/",0},{"FLAVOR FOLEY",0,"https://www.youtube.com/@FLAVORFOLEY"},
 {"Virtual Riot",0,"https://www.youtube.com/@VirtualRiot"},{"rkz","https://rkz-music.newgrounds.com/",0},
 {"Plexity","https://plexitymusic.newgrounds.com/",0},{"TheFatRat","https://thisisthefatrat.newgrounds.com/",0},
 {"Pendulum",0,"https://www.youtube.com/@pendulum"}};
#define S4(i) ((unsigned)((int)(i)-SONG4_FIRST)<sizeof song4/sizeof*song4)
#define A4(i) ((unsigned)((int)(i)-ART4_FIRST)<sizeof art4/sizeof*art4)
#define SONG4_BODY(field) {int i=(int)ARG(0);if(S4(i))RET((u32)(uintptr_t)song4[i-SONG4_FIRST].field);RET(ORIG());}
#define ART4_BODY(field) {int i=(int)ARG(0);if(A4(i))RET((u32)(uintptr_t)art4[i-ART4_FIRST].field);RET(ORIG());}
#ifdef PLUS_ANDROID
HOOK(_ZN14LevelToolsHook14getAudioTitleHEi)SONG4_BODY(title)HOOK_END
HOOK(_ZN14LevelToolsHook17getAudioFileNameHEi)SONG4_BODY(file)HOOK_END
HOOK(_ZN14LevelToolsHook12urlForAudioHEi)SONG4_BODY(url)HOOK_END
HOOK(_ZN14LevelToolsHook15artistForAudioHEi){int i=(int)ARG(0);if(S4(i))RET((u32)song4[i-SONG4_FIRST].artist);RET(ORIG());}HOOK_END
HOOK(_ZN14LevelToolsHook14nameForArtistHEi)ART4_BODY(name)HOOK_END
HOOK(_ZN14LevelToolsHook15ngURLForArtistHEi)ART4_BODY(ng)HOOK_END
/* the extension leaves LevelTools::ytURLForArtist alone (v1.4 answers artists 29, 32 and 35 in the game itself): loader.c
   keeps the game's own answers for the artists before ours, then sends the function here */
u32 plus_yt_old[ART4_FIRST];
u32 plus_yt_artist(int i){return A4(i)?(u32)(uintptr_t)art4[i-ART4_FIRST].yt:(unsigned)i<ART4_FIRST?plus_yt_old[i]:0;}
/* LevelSettingsLayer::selectSong / audioNext and SongsLayer::customSetup in the armeabi-v7a libgame.so: the game's own
   11 / 12, which v1.4's extension sets to 56 / 57 when it loads (v1.4.1's registers that but no longer applies it, so all
   of AlterFive's songs were missing); 76 / 77 here for all of them and the twenty new ones, from either, or 56 / 57 when the
   new ones are off.
   Thumb "cmp/movs rN, #imm": the low byte is imm. */
void plus_song_limits(u32 base,int new4){static const struct{u32 off;u8 op,from,game,to;}p[4]={{0x145820,0x29,0x38,0x0b,0x4c},{0x145824,0x21,0x38,0x0b,0x4c},{0x14586c,0x28,0x38,0x0b,0x4c},{0x166df6,0x2d,0x39,0x0c,0x4d}};
 for(int i=0;i<4;i++){u8*b=(u8*)(uintptr_t)(base+p[i].off);if(b[1]!=p[i].op||(b[0]!=p[i].from&&b[0]!=p[i].game)){PLOG("song limit %d not as expected (%02x%02x): songs past 12 off\n",i,b[1],b[0]);return;}}
 for(int i=0;i<4;i++){u8*b=(u8*)(uintptr_t)(base+p[i].off);plus_poke8((u32)(uintptr_t)b,new4?p[i].to:p[i].from);}}
/* the editor keeps objects above the ground: EditorUI::onCreateObject puts them no lower than y 105, and v1.4's own
   EditorUI::moveObject (its first instructions jump there) no lower than 91. -29985 and -30000 instead, far below
   anything on screen, so nothing is pushed back up. The grid ends 40 cells under the ground (y -1110). The camera (EditorUI::constrainGameLayerPosition) stops with the level's
   point (60, 60) at the top of the toolbar: (60, -1140) instead. The limits are found by value in each one's constants. */
static u32 find4(u32 at,u32 len,const u32*w){for(u32 o=at&~3u;o<at+len;o+=4)if(M32(o)==w[0]&&M32(o+4)==w[1]&&M32(o+8)==w[2]&&M32(o+12)==w[3])return o;return 0;}
static void poke32(u32 a,u32 v){for(int i=0;i<4;i++)plus_poke8(a+i,(u8)(v>>8*i));}
void plus_ground_limits(void){static const u32 cr[4]={0x42d20000,0x42d20000,0x46ea4200,0x449f6000},mv[4]={0x42d20000,0x46ea6000,0x42b60000,0x44a14000};
 u32 f=SYM(_ZN8EditorUI14onCreateObjectEPKc)&~1u,a=f?find4(f,0x400,cr):0;
 u32 m=SYM(_ZN8EditorUI10moveObjectEP10GameObjectN7cocos2d7CCPointE)&~1u,c=0;
 if(m&&M16(m)==0x4b01&&M16(m+2)==0x447b&&M16(m+4)==0x4718)c=find4((m+6+M32(m+8))&~1u,0x200,mv);   /* ldr r3, =off; add r3, pc; bx r3 */
 static const u32 cam[4]={0x42700000,0x42700000,0x46ea9c00,0x44a50000};u32 g=SYM(_ZN8EditorUI26constrainGameLayerPositionEv)&~1u,e=g?find4(g,0x200,cam):0;
 if(a)poke32(a+4,f2u(-29985));if(c)poke32(c+8,f2u(-30000));if(e)poke32(e+4,f2u(90-30*UNDER-30));
 if(!a||!c||!e)PLOG("under the ground: a limit not found (%d%d%d)\n",!!a,!!c,!!e);}
#elif !defined(PLUS_IOS)   /* iOS: the songs are AlterFiveSongs.dylib's */
HOOK(_ZN10LevelTools13getAudioTitleEi)SONG4_BODY(title)HOOK_END
HOOK(_ZN10LevelTools16getAudioFileNameEi)SONG4_BODY(file)HOOK_END
HOOK(_ZN10LevelTools11urlForAudioEi)SONG4_BODY(url)HOOK_END
HOOK(_ZN10LevelTools14artistForAudioEi){int i=(int)ARG(0);if(S4(i))RET((u32)song4[i-SONG4_FIRST].artist);RET(ORIG());}HOOK_END
HOOK(_ZN10LevelTools13nameForArtistEi)ART4_BODY(name)HOOK_END
HOOK(_ZN10LevelTools14ngURLForArtistEi)ART4_BODY(ng)HOOK_END
HOOK(_ZN10LevelTools14ytURLForArtistEi)ART4_BODY(yt)HOOK_END
#endif
