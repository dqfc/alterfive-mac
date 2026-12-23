/* AlterFive Plus: game features written once, built two ways.
   Desktop (PLUS_DESKTOP): part of the Windows/Mac runtime; game functions run translated, through guest().
   Android (PLUS_ANDROID): a small ARM library, libafplus.so, loaded next to libgame.so; game functions are called directly.
   iOS (PLUS_IOS, with PLUS_ANDROID's calling scheme): a Substrate tweak, AlterFivePlus.dylib (ios-port/plus); game
   addresses come from ios-port/symmap.py, and the few functions iOS doesn't have are small replacements in its loader.

   G(sym, args...)     call a libgame function by its mangled name, with up to 8 word arguments; returns r0
   VCALL(o, off, ...)  call virtual function at vtable offset off on object o
   M32/M8/F32          read or write game memory (pointers are 32-bit words on both)
   HOOK(sym) ... HOOK_END   replace a libgame function; ARG(i) is its i-th argument word, ORIG() runs the original
                            with the same arguments and gives r0, RET(v) returns v
   CB(name) ... CB_END      a selector for menus and schedulers: SELF is the target, SENDER the button (or dt bits), ARG2 what follows it;
                            SEL(name) is the value to pass as the selector's function word */
#ifndef PLUS_H
#define PLUS_H
#if !defined(PLUS_ANDROID)&&!defined(PLUS_IOS)
#define PLUS_DESKTOP
#endif
#include <stdint.h>

#ifdef PLUS_DESKTOP
#include <string.h>
#include <math.h>
#include "rt.h"
#include "../gen/syms.h"
#include "../gen/plus_orig.h"
#define SYM(s) G_##s
#define NARG_(a,b,c,d,e,f,g,h,i,n,...) n
#define NARG(...) NARG_(_ __VA_OPT__(,) __VA_ARGS__,8,7,6,5,4,3,2,1,0)
#define CALLF(f,...) guest((f),NARG(__VA_ARGS__) __VA_OPT__(,) __VA_ARGS__)
u32 plus_cb_addr(void(*f)(CPU*));
#define HOOK(s) void o_##s(CPU*c){u32 _s[4]={R(0),R(1),R(2),R(3)};void(*const _orig)(CPU*)=ORIG_##s;
#define HOOK_END }
#define ARG(i) ((i)<4?_s[i]:A(i))
#define ORIG() ({R(0)=_s[0];R(1)=_s[1];R(2)=_s[2];R(3)=_s[3];_orig(c);if(c->unw)return;R(0);})
#define RET(v) do{R(0)=(v);return;}while(0)
#define RETV() return
#define CB(n) static void n(CPU*c){u32 SELF=R(0),SENDER=R(1),ARG2=R(2);(void)SELF;(void)SENDER;(void)ARG2;
#define CB_END }
#define SEL(n) plus_cb_addr(n)
#define PLOG(...) LOG(__VA_ARGS__)
void plus_line_width(float);
#define GL_LINE_WIDTH(w) plus_line_width(w)
#else /* PLUS_ANDROID and PLUS_IOS: built without an SDK, so the few libc functions used are declared here */
typedef __SIZE_TYPE__ size_t;
void*memcpy(void*,const void*,size_t);void*memset(void*,int,size_t);char*strchr(const char*,int);size_t strlen(const char*);char*strstr(const char*,const char*);int strcmp(const char*,const char*);int strncmp(const char*,const char*,size_t);
int snprintf(char*,size_t,const char*,...);int atoi(const char*);void qsort(void*,size_t,size_t,int(*)(const void*,const void*));
float floorf(float);float ceilf(float);
typedef uint32_t u32;typedef uint16_t u16;typedef uint8_t u8;typedef int32_t s32;
static inline u32 f2u(float f){u32 u;memcpy(&u,&f,4);return u;}
static inline float u2f(u32 u){float f;memcpy(&f,&u,4);return f;}
#define M32(a) (*(volatile u32*)(uintptr_t)(a))
#define M16(a) (*(volatile u16*)(uintptr_t)(a))
#define M8(a)  (*(volatile u8*)(uintptr_t)(a))
#include "plus_syms.h"      /* generated: u32 sym__Z...; one per name used here, filled in at load */
#define SYM(s) sym_##s
typedef u32(*fn8)(u32,u32,u32,u32,u32,u32,u32,u32);
#define PAD8_(a,b,c,d,e,f,g,h,...) a,b,c,d,e,f,g,h
#define PAD8(...) PAD8_(__VA_ARGS__ __VA_OPT__(,) 0,0,0,0,0,0,0,0,0)
#define CALLF(f,...) ((fn8)(uintptr_t)(f))(PAD8(__VA_ARGS__))
#define HOOK(s) u32 h_##s(u32 a0,u32 a1,u32 a2,u32 a3,u32 a4,u32 a5,u32 a6,u32 a7){u32 _a[8]={a0,a1,a2,a3,a4,a5,a6,a7};fn8 _orig=(fn8)(uintptr_t)orig_##s;
#define HOOK_END }
#define ARG(i) _a[i]
#define ORIG() _orig(_a[0],_a[1],_a[2],_a[3],_a[4],_a[5],_a[6],_a[7])
#define RET(v) return (v)
#define RETV() return 0
#define CB(n) static void n(u32 SELF,u32 SENDER,u32 ARG2){(void)SELF;(void)SENDER;(void)ARG2;
#define CB_END }
#define SEL(n) ((u32)(uintptr_t)&n)
void plus_log(const char*f,...);
#define PLOG(...) plus_log(__VA_ARGS__)
void plus_poke8(u32 a,u8 v);
#ifdef PLUS_IOS
void plus_line_width(float);
#define GL_LINE_WIDTH(w) plus_line_width(w)
#else
void glLineWidth(float);
#define GL_LINE_WIDTH(w) glLineWidth(w)
#endif
#endif

#define G(s,...) CALLF(SYM(s) __VA_OPT__(,) __VA_ARGS__)
#define VCALL(o,off,...) CALLF(M32(M32(o)+(off)),(o) __VA_OPT__(,) __VA_ARGS__)
#define F32(a) u2f(M32(a))
/* cocos2d objects here derive from CCObject (0x18 bytes): CCPoint/CCSize are 0x20 bytes with x,y at +0x18; CCRect is 0x58 */
typedef struct{u32 h[6];float x,y;}PPt;
typedef struct{u32 h[6];PPt o;PPt s;}PRect;
/* Check for updates (not on iOS): fetches an https URL on a thread of its own, with the platform's own web code (main.c on
   desktop, android-plus/loader.c on Android). *state becomes 2 with the body in out (ended by a 0), or 3 if it failed. */
void plus_fetch(const char*url,char*out,int max,volatile int*state);
const char*plus_app_id(void);   /* Android: the app's ID */
/* Installing an update (update.c on desktop, android-plus/loader.c on Android): downloads url on a thread of its own, *pct the
   percentage so far (-1 while the size is unknown, -2 once it is being unpacked). *state becomes 2 once it is ready (desktop: unpacked, it goes in when the
   game closes; Android: the system's installer is open with it) or 3 if it failed. plus_update_poll is called every frame
   while *state is 1 (Android checks the download there); plus_update_restart closes the game and starts the new version. */
void plus_update_get(const char*url,volatile int*state,volatile int*pct);
void plus_update_poll(void);
void plus_update_restart(void);
#endif
