#pragma once
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;
/* Guest CPU state, one per thread. Guest addresses are host addresses. */
typedef struct CPU { u32 r[16]; u32 tl; u32 fl[4]; u32 s[32]; u32 unw, resume_pc, resume_sp, rr[16]; u32 tls[64]; void*stack; int tid; u32 fpscr; } CPU;
#define R(n) (c->r[n])
#define UNLIKELY(x) __builtin_expect(!!(x),0)
typedef struct __attribute__((packed,may_alias)) {u32 v;} pu32; typedef struct __attribute__((packed,may_alias)) {u16 v;} pu16;
typedef u8 __attribute__((may_alias)) pu8;
#define M32(a) (((pu32*)(a))->v)
#define M16(a) (((pu16*)(a))->v)
#define M8(a) (*(pu8*)(a))
#define NZ(x) do{u32 _x=(x);N=_x>>31;Z=_x==0;}while(0)
#define ADDS(d,x,y) do{u32 _p=(x),_q=(y),_s=_p+_q;C=_s<_p;V=((_p^_s)&(_q^_s))>>31;N=_s>>31;Z=_s==0;d _s;}while(0)
#define SUBS(d,x,y) do{u32 _p=(x),_q=(y),_s=_p-_q;C=_p>=_q;V=((_p^_q)&(_p^_s))>>31;N=_s>>31;Z=_s==0;d _s;}while(0)
#define ADCS(d,x,y) do{u32 _p=(x),_q=(y);u64 _w=(u64)_p+_q+C;u32 _s=(u32)_w;C=(u32)(_w>>32);V=((_p^_s)&(_q^_s))>>31;N=_s>>31;Z=_s==0;d _s;}while(0)
#define SBCS(d,x,y) ADCS(d,x,~(y))
#define LSLR(d,s) do{u32 _n=(s)&255;if(_n){C=_n<=32?(d)>>(32-_n)&1:0;(d)=_n<32?(d)<<_n:0;}}while(0)
#define LSRR(d,s) do{u32 _n=(s)&255;if(_n){C=_n<=32?(d)>>(_n-1)&1:0;(d)=_n<32?(d)>>_n:0;}}while(0)
#define ASRR(d,s) do{u32 _n=(s)&255;if(_n){if(_n>31){C=(d)>>31;(d)=(u32)((s32)(d)>>31);}else{C=(d)>>(_n-1)&1;(d)=(u32)((s32)(d)>>_n);}}}while(0)
#define RORR(d,s) do{u32 _n=(s)&255;if(_n){_n&=31;if(_n)(d)=(d)>>_n|(d)<<(32-_n);C=(d)>>31;}}while(0)
#define SHREG0(m,n) do{u32 _m=(m),_k=(n);_so=_k<32?_m<<_k:0;if(_k)_sc=_k<=32?_m>>(32-_k)&1:0;}while(0)
#define SHREG1(m,n) do{u32 _m=(m),_k=(n);_so=_k<32?_m>>_k:0;if(_k)_sc=_k<=32?_m>>(_k-1)&1:0;}while(0)
#define SHREG2(m,n) do{u32 _m=(m),_k=(n);_so=(u32)((s32)_m>>(_k>31?31:_k));if(_k)_sc=_k>31?_m>>31:_m>>(_k-1)&1;}while(0)
#define SHREG3(m,n) do{u32 _m=(m),_k=(n)&31;_so=_k?_m>>_k|_m<<(32-_k):_m;if(_k)_sc=_so>>31;}while(0)
#define CLZ(x) ({u32 _x=(x);(u32)(_x?__builtin_clz(_x):32);})
#define SWP32(a,v) __sync_lock_test_and_set((u32*)(a),v)
#define SWP8(a,v) __sync_lock_test_and_set((u8*)(a),(u8)(v))
static inline float u2f(u32 x){float f;__builtin_memcpy(&f,&x,4);return f;}
static inline u32 f2u(float f){u32 x;__builtin_memcpy(&x,&f,4);return x;}
static inline u64 getQ(CPU*c,int i){return (u64)c->r[i+1]<<32|c->r[i];}
static inline void setQ(CPU*c,int i,u64 v){c->r[i]=(u32)v;c->r[i+1]=(u32)(v>>32);}
static inline double getD(CPU*c,int i){u64 q=getQ(c,i);double d;__builtin_memcpy(&d,&q,8);return d;}
static inline void setD(CPU*c,double d){u64 q;__builtin_memcpy(&q,&d,8);setQ(c,0,q);}
static inline u32 sdiv(u32 a,u32 b){return b==0?0:b==0xffffffffu?0-a:(u32)((s32)a/(s32)b);}
static inline u32 d2i(double d){return d!=d?0:d>=2147483647.0?0x7fffffffu:d<=-2147483648.0?0x80000000u:(u32)(s32)d;}
static inline u32 d2ui(double d){return !(d>0)?0:d>=4294967295.0?0xffffffffu:(u32)d;}
static inline u64 d2l(double d){return d!=d?0:d>=9.2233720368547758e18?0x7fffffffffffffffull:d<=-9.2233720368547758e18?0x8000000000000000ull:(u64)(s64)d;}
static inline u64 d2ul(double d){return !(d>0)?0:d>=1.8446744073709552e19?~0ull:(u64)d;}
static inline u32 cmp3(double a,double b,int un){return a<b?(u32)-1:a==b?0:a>b?1:(u32)un;}
/* tl: return address expected by the function being entered. fl: flags passed in/out of injected code */
#define PUTF do{c->fl[0]=N;c->fl[1]=Z;c->fl[2]=C;c->fl[3]=V;}while(0)
#define GETF do{N=c->fl[0];Z=c->fl[1];C=c->fl[2];V=c->fl[3];}while(0)
#define RETF do{PUTF;return;}while(0)
void bad_stack(CPU*c,u32 want,u32 at);int cave_ret(CPU*c,u32 t);
#define CALLB const u32 _sp=R(13)
#define CALLE(a) if(UNLIKELY(R(13)!=_sp))bad_stack(c,_sp,a)
void call_ind(CPU*c,u32 addr);
void bad_insn(CPU*c,u32 addr);
void restore_core(CPU*c);
static inline void resume(CPU*c){for(int i=0;i<15;i++)c->r[i]=c->rr[i];c->unw=0;}
