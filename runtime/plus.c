/* AlterFive Plus: editor additions, shared by the desktop build and the Android library (see plus.h).
   Delete tab: Select All / Left / Right, Filter, Align X / Y, and switches for Hitboxes, Animations, Portal grounds.
   Edit tab, page 3: four 1/60-block move arrows. Editor grid: six cells below the ground. Editor layers (key 20). */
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
/* the switches in the pause menu: gray, green while on */
static void color3(u32 item,int on){if(!item)return;u32 s=G(_ZN7cocos2d16CCMenuItemSprite14getNormalImageEv,item);
 if(s)G(_ZN12ButtonSprite13updateBGImageEPKc,s,(u32)(on?"GJ_button_01.png":"GJ_button_04.png"));}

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
   opacity, bit 24 = faded at the moment. In the level data it is the extra key 20, which the game's loader skips. */
#define LAYER_MAX 9999
static int ed_layer=-1,ed_pasting;static u32 ed_layer_label;
/* the select filter: object IDs that can be selected (none = all) */
static u32 filt[32];static int nfilt;static u32 filt_btn;
static int on_layer(u32 o){return ed_layer<0||(int)(obj_data(o)&0xffff)==ed_layer;}
static int passes(u32 o){if(!on_layer(o))return 0;if(!nfilt)return 1;u32 k=obj_key(o);for(int i=0;i<nfilt;i++)if(filt[i]==k)return 1;return 0;}
static void obj_fade(u32 o,void*x){(void)x;u32 d=obj_data(o);int off=!on_layer(o);if(off==(int)(d>>24&1))return;
 if(off){u32 op=G(_ZN7cocos2d8CCSprite10getOpacityEv,o)&255;obj_put(o,(d&0xffff)|op<<16|1u<<24);G(_ZN10GameObject10setOpacityEh,o,(op+2)/4);}
 else{obj_put(o,d&0xffff);G(_ZN10GameObject10setOpacityEh,o,d>>16&255);}}
static void fade_all(u32 l){each_object(l,obj_fade,0);}
static int layer_in(const char*s){while(s&&*s){int k=atoi(s);s=strchr(s,',');if(!s)break;s++;if(k==20){int v=atoi(s);return v<0?0:v>LAYER_MAX?LAYER_MAX:v;}s=strchr(s,',');if(s)s++;}return 0;}
static void layer_label(void){char b[16]="ALL";if(ed_layer>=0)snprintf(b,sizeof b,"%d",ed_layer);G(_ZN7cocos2d13CCLabelBMFont9setStringEPKc,ed_layer_label,(u32)b);
 PPt s;memset(&s,0,sizeof s);CALLF(M32(M32(ed_layer_label)+0x84),(u32)&s,ed_layer_label);   /* getContentSize: the result first */float k=0.5f;if(s.x*k>24)k=24/s.x;G(_ZN7cocos2d13CCLabelBMFont8setScaleEf,ed_layer_label,f2u(k));}
CB(cb_layer){int d=G(_ZN7cocos2d6CCNode6getTagEv,SENDER)==2?1:-1,l=ed_layer+d;if(l<-1||l>LAYER_MAX)return;
 G(_ZN8EditorUI11deselectAllEv,SELF);ed_layer=l;layer_label();fade_all(M32(SELF+0x1cc));}CB_END

/* ---- animations. The game spins saws and rotating decorations only while a level is played (GameObject::customSetup
   skips it in the editor), so here they get a spin of their own, tagged SPIN_TAG, at the game's speeds: saws 300 (88) or
   360 degrees a second, the others 90 to 180, either way round. Each object's rotation before it started is kept, so saving
   and stopping put it back. */
static int anim_on,anim_n;static u32 anim_btn;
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
static void anim_set(int on){if(!lel_)return;anim_on=on;anim_n=0;each_object(lel_,anim_one,&on);if(!on)memset(rots,0,sizeof rots);if(anim_btn)color3(anim_btn,on);PLOG("editor animation %s: %d objects\n",on?"on":"off",anim_n);}

/* ---- hitboxes, portal grounds, underground grid: drawn by the editor's grid layer */
static int show_hit,show_portals;static u32 hit_btn,portal_btn;

/* ---- the buttons */
CB(cb_select){u32 ui=SELF;int t=G(_ZN7cocos2d6CCNode6getTagEv,SENDER);   /* 0 all, 1 left, 2 right of the screen's middle */
 u32 g=G(_ZNK16LevelEditorLayer12getGameLayerEv,lel_);PPt w=winsize(),m=to_node(g,w.x/2,w.y/2);
 float x0=-100000,x1=1000000;if(t==1)x1=m.x;if(t==2)x0=m.x;
 PRect r;memset(&r,0,sizeof r);G(_ZN7cocos2d6CCRectC1Effff,(u32)&r,f2u(x0),f2u(-100000.f),f2u(x1-x0),f2u(1000000.f));
 G(_ZN8EditorUI11deselectAllEv,ui);G(_ZN8EditorUI19selectObjectsInRectEN7cocos2d6CCRectE,ui,(u32)&r);}CB_END
CB(cb_filter){u32 ui=SELF;if(nfilt){nfilt=0;color3(filt_btn,0);return;}
 u32 s[512];int n=selected(ui,s,512);for(int i=0;i<n&&nfilt<32;i++){u32 k=obj_key(s[i]);int j=0;while(j<nfilt&&filt[j]!=k)j++;if(j==nfilt)filt[nfilt++]=k;}
 color3(filt_btn,nfilt>0);}CB_END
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
CB(cb_hit){show_hit=!show_hit;color3(hit_btn,show_hit);}CB_END
CB(cb_anim){anim_set(!anim_on);}CB_END
CB(cb_portals){show_portals=!show_portals;color3(portal_btn,show_portals);}CB_END

static void add_overlay(u32 lel);
/* the editor pause menu: gray buttons in two columns on the left, above v1.4's Preview Mode and Enable Ground.
   They act on the editor (ui_), which stays under the pause menu. */
static u32 gray_btn(u32 menu,const char*t,u32 sel,int tag,float x,float y){
 u32 sp=G(_ZN12ButtonSprite6createEPKciifbS1_S1_f,(u32)t,52,0,f2u(0.32f),1,(u32)"bigFont.fnt",(u32)"GJ_button_04.png",f2u(26.f));
 u32 it=G(_ZN21CCMenuItemSpriteExtra6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,sp,0,ui_,sel,0);if(!it)return 0;
 G(_ZN7cocos2d6CCNode6setTagEi,it,tag);VCALL(menu,0xec,it);setpos(it,x,y);return it;}
HOOK(_ZN16EditorPauseLayer11customSetupEv){u32 self=ARG(0),r=ORIG();if(!ui_||!lel_)RET(r);
 PPt z=winsize();u32 m=G(_ZN7cocos2d6CCMenu6createEv);VCALL(self,0xf0,m,10);setpos(m,0,0);
 float x0=36,x1=104,y=z.y-30,dy=34;
 gray_btn(m,"Select\nAll",SEL(cb_select),0,x0,y);        filt_btn=gray_btn(m,"Filter",SEL(cb_filter),0,x1,y);
 gray_btn(m,"Select\nLeft",SEL(cb_select),1,x0,y-dy);    gray_btn(m,"Select\nRight",SEL(cb_select),2,x1,y-dy);
 gray_btn(m,"Align X",SEL(cb_align),0,x0,y-2*dy);          gray_btn(m,"Align Y",SEL(cb_align),1,x1,y-2*dy);
 hit_btn=gray_btn(m,"Hitboxes",SEL(cb_hit),0,x0,y-3*dy);  anim_btn=gray_btn(m,"Animate",SEL(cb_anim),0,x1,y-3*dy);
 portal_btn=gray_btn(m,"Portals",SEL(cb_portals),0,x0,y-4*dy);
 color3(filt_btn,nfilt>0);color3(hit_btn,show_hit);color3(anim_btn,anim_on);color3(portal_btn,show_portals);RET(r);}HOOK_END

static void add_layer_arrows(u32 ui){PPt z=winsize(),an=pt(0.5f,0.5f),o=pt(0,0);float x=z.x-34,y=z.y-172;
 u32 m=G(_ZN7cocos2d6CCMenu6createEv);VCALL(ui,0xf0,m,10);setpos(m,0,0);
 for(int i=1;i<3;i++){u32 s=G(_ZN7cocos2d8CCSprite25createWithSpriteFrameNameEPKc,(u32)"GJ_arrow_02_001.png");G(_ZN7cocos2d8CCSprite8setFlipXEb,s,i==2);G(_ZN7cocos2d6CCNode8setScaleEf,s,f2u(0.5f));
  u32 it=G(_ZN21CCMenuItemSpriteExtra6createEPN7cocos2d6CCNodeES2_PNS0_8CCObjectEMS3_FvS4_E,s,0,ui,SEL(cb_layer),0);
  G(_ZN7cocos2d6CCNode6setTagEi,it,i);VCALL(m,0xec,it);setpos(it,x+(i==2?23:-23),y);}
 ed_layer_label=G(_ZN7cocos2d13CCLabelBMFont6createEPKcS2_fNS_15CCTextAlignmentENS_7CCPointE,(u32)"ALL",(u32)"bigFont.fnt",0,0,(u32)&o);
 G(_ZN7cocos2d13CCLabelBMFont14setAnchorPointERKNS_7CCPointE,ed_layer_label,(u32)&an);VCALL(ui,0xf0,ed_layer_label,10);setpos(ed_layer_label,x,y);layer_label();}

HOOK(_ZN8EditorUI4initEP16LevelEditorLayer){u32 ui=ARG(0);ui_=lel_=0;u32 r=ORIG();
 if(r&255){ui_=ui;lel_=M32(ui+0x1cc);anim_on=0;memset(rots,0,sizeof rots);filt_btn=hit_btn=anim_btn=portal_btn=0;add_layer_arrows(ui);add_overlay(lel_);}
 RET(r);}HOOK_END
HOOK(_ZN16LevelEditorLayer4initEP11GJGameLevel){ed_layer=-1;ed_pasting=0;nfilt=0;RET(ORIG());}HOOK_END

/* Edit tab: four more move buttons, which the button bar puts on the page after AlterFive's rotate buttons */
static u32 move_ui;
HOOK(_ZN8EditorUI14createMoveMenuEv){move_ui=ARG(0);u32 r=ORIG();move_ui=0;RET(r);}HOOK_END
HOOK(_ZN13EditButtonBar6createEPN7cocos2d7CCArrayENS0_7CCPointE){u32 arr=ARG(0);
 if(move_ui&&arr){static const char*const fr[4]={"edit_upBtn_001.png","edit_downBtn_001.png","edit_leftBtn_001.png","edit_rightBtn_001.png"};
  for(int i=0;i<4;i++){u32 it=G(_ZN8EditorUI15getSpriteButtonEPKcMN7cocos2d8CCObjectEFvPS3_EPNS2_6CCMenuEf,move_ui,(u32)fr[i],SEL(cb_step),0,0,f2u(0.9f));
   if(!it)continue;G(_ZN7cocos2d6CCNode6setTagEi,it,i+1);G(_ZN7cocos2d7CCArray9addObjectEPNS_8CCObjectE,arr,it);}}
 RET(ORIG());}HOOK_END

/* objects outside the current layer, or not matching the select filter, cannot be picked */
HOOK(_ZN16LevelEditorLayer13objectsInRectEN7cocos2d6CCRectE){u32 a=ORIG();if(ed_layer<0&&!nfilt)RET(a);
 for(u32 i=cnt(a);i-->0;)if(!passes(at(a,i)))G(_ZN7cocos2d7CCArray19removeObjectAtIndexEjb,a,i,1);RET(a);}HOOK_END
HOOK(_ZN16LevelEditorLayer16objectAtPositionEN7cocos2d7CCPointE){if(ed_layer<0&&!nfilt)RET(ORIG());
 u32 l=ARG(0),p=ARG(1);PRect rc;memset(&rc,0,sizeof rc);G(_ZN7cocos2d6CCRectC1Effff,(u32)&rc,M32(p+0x18),M32(p+0x1c),0,0);
 u32 a=G(_ZN16LevelEditorLayer13objectsInRectEN7cocos2d6CCRectE,l,(u32)&rc);RET(cnt(a)?at(a,0):0);}HOOK_END
HOOK(_ZN16LevelEditorLayer19addObjectFromStringESs){int l=layer_in((const char*)(uintptr_t)M32(ARG(1)));u32 o=ORIG();
 if(o){obj_put(o,ed_pasting&&ed_layer>=0?ed_layer:l);obj_fade(o,0);}RET(o);}HOOK_END
HOOK(_ZN16LevelEditorLayer23createObjectsFromStringESs){ed_pasting=1;u32 r=ORIG();ed_pasting=0;RET(r);}HOOK_END
HOOK(_ZN16LevelEditorLayer12createObjectEPKcN7cocos2d7CCPointE){u32 o=ORIG();if(o)obj_put(o,ed_layer<0?0:ed_layer);RET(o);}HOOK_END
HOOK(_ZN16LevelEditorLayer14undoLastActionEv){u32 l=ARG(0),r=ORIG();fade_all(l);RET(r);}HOOK_END
HOOK(_ZN16LevelEditorLayer14redoLastActionEv){u32 l=ARG(0),r=ORIG();fade_all(l);RET(r);}HOOK_END
/* the save string: key 20 for the layer; a spinning saw is saved at the rotation it had before it started */
/* std::string::append(const char*), not exported: its address is found per library */
#ifdef PLUS_DESKTOP
static const u32 plus_str_append=0x502b19a4;
#else
extern u32 plus_str_append;
#endif
HOOK(_ZN10GameObject13getSaveStringEv){u32 res=ARG(0),o=ARG(1);float*rp=0,now=0;
 if(animating(o)&&(rp=rot_slot(o,0))){now=u2f(G(_ZN7cocos2d6CCNode11getRotationEv,o));G(_ZN7cocos2d6CCNode11setRotationEf,o,f2u(*rp));}
 u32 r=ORIG();if(rp)G(_ZN7cocos2d6CCNode11setRotationEf,o,f2u(now));
 u32 l=obj_data(o)&0xffff;if(l&&plus_str_append){char b[16];snprintf(b,sizeof b,",20,%u",l);CALLF(plus_str_append,res,(u32)b);}RET(r);}HOOK_END

/* ---- drawing on the grid layer, in level coordinates (30 units a block, ground at 90) */
static void line(float x0,float y0,float x1,float y1){PPt a=pt(x0,y0),b=pt(x1,y1);G(_ZN7cocos2d10ccDrawLineERKNS_7CCPointES2_,(u32)&a,(u32)&b);}
static void rgba(u32 r,u32 g,u32 b,u32 a){G(_ZN7cocos2d13ccDrawColor4BEhhhh,r,g,b,a);}
typedef struct{float x0,x1,y0,y1;}View;
static void hit_one(u32 o,void*x){View*v=x;float ox=px(o),oy=py(o);if(ox<v->x0-200||ox>v->x1+200||oy<v->y0-200||oy>v->y1+200)return;
 if(!on_layer(o))return;
 u32 t=G(_ZNK10GameObject7getTypeEv,o);if(t==7)return;            /* decoration */
 if(t==2)rgba(255,40,40,255);else if(t==0)rgba(60,120,255,255);else rgba(40,255,60,255);
 float rad=u2f(G(_ZNK10GameObject9getRadiusEv,o));
 if(rad>0){PPt c=pt(ox,oy);G(_ZN7cocos2d12ccDrawCircleERKNS_7CCPointEffjb,(u32)&c,f2u(rad),0,32,0);return;}
 PRect r;memset(&r,0,sizeof r);G(_ZN10GameObject13getObjectRectEv,(u32)&r,o);if(r.s.x<=0&&r.s.y<=0)return;
 PPt a=pt(r.o.x,r.o.y),b=pt(r.o.x+r.s.x,r.o.y+r.s.y);G(_ZN7cocos2d10ccDrawRectENS_7CCPointES0_,(u32)&a,(u32)&b);}
/* ship and UFO: 10 blocks, ball: 8, from a floor of max(floor((y-150 or -120)/30)*30, 90), as PlayLayer::switchToFlyMode/RollMode */
typedef struct{float x,y;int kind;}Portal;
static Portal portals[2048];static int nport;
static void portal_one(u32 o,void*x){(void)x;u32 k=obj_key(o);int kind=k==13||k==111?1:k==47?2:k==12?3:0;if(!kind||nport>=2048)return;
 portals[nport].x=px(o);portals[nport].y=py(o);portals[nport].kind=kind;nport++;}
static int by_px(const void*a,const void*b){float x=((const Portal*)a)->x,y=((const Portal*)b)->x;return x<y?-1:x>y;}
static void draw_portals(View*v){static int age;if(!age--||!nport){age=20;nport=0;each_object(lel_,portal_one,0);qsort(portals,nport,sizeof*portals,by_px);}
 GL_LINE_WIDTH(2.f);
 for(int i=0;i<nport;i++){if(portals[i].kind==3)continue;float x0=portals[i].x,x1=i+1<nport?portals[i+1].x:x0+3000;if(x1<v->x0||x0>v->x1)continue;
  int ball=portals[i].kind==2;float f=floorf((portals[i].y-(ball?120.f:150.f))/30.f)*30.f;if(f<90)f=90;float c=f+(ball?240.f:300.f);
  rgba(ball?255:0,ball?160:220,ball?0:255,220);line(x0,f,x1,f);line(x0,c,x1,c);}}
static View view_of(u32 node){PPt w=winsize(),a=to_node(node,0,0),b=to_node(node,w.x,w.y);
 View v={a.x<b.x?a.x:b.x,a.x<b.x?b.x:a.x,a.y<b.y?a.y:b.y,a.y<b.y?b.y:a.y};return v;}
/* the grid layer draws under the objects: six cells under the ground */
HOOK(_ZN13DrawGridLayer4drawEv){u32 self=ARG(0);u32 r=ORIG();if(!lel_)RET(r);View v=view_of(self);
 GL_LINE_WIDTH(1.f);rgba(0,0,0,90);float gx0=floorf(v.x0/30)*30;if(gx0<0)gx0=0;
 for(float x=gx0;x<=v.x1;x+=30)line(x,90-180,x,90);for(int k=1;k<=6;k++)line(gx0,90-30.f*k,v.x1,90-30.f*k);
 rgba(255,255,255,255);RET(r);}HOOK_END
/* hitboxes and portal grounds go over the objects: a plain node in the level's layer, given a copy of CCNode's vtable
   whose draw (at 0x10c) is ours */
#define NODE_VT_WORDS ((0x130-8)/4)
static u32 ovl_vt[2+NODE_VT_WORDS];   /* with the offset-to-top and type info words in front, as in a real vtable */
CB(ovl_draw){if(!lel_||(!show_hit&&!show_portals))return;View v=view_of(SELF);
 if(show_portals)draw_portals(&v);
 if(show_hit){GL_LINE_WIDTH(1.5f);each_object(lel_,hit_one,&v);}
 rgba(255,255,255,255);GL_LINE_WIDTH(1.f);}CB_END
static void add_overlay(u32 lel){u32 g=G(_ZNK16LevelEditorLayer12getGameLayerEv,lel),n=G(_ZN7cocos2d6CCNode6createEv);if(!g||!n)return;
 u32 vt=M32(n)-8;for(int i=0;i<2+NODE_VT_WORDS;i++)ovl_vt[i]=M32(vt+4*i);ovl_vt[2+0x10c/4]=SEL(ovl_draw);
 M32(n)=(u32)(uintptr_t)&ovl_vt[2];VCALL(g,0xf0,n,0x7fff);}
