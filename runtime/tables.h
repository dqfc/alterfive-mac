#pragma once
typedef struct{u32 addr;void(*fn)(CPU*);}FuncEnt; typedef struct{const char*name;void(*fn)(CPU*);}HleEnt;
typedef struct{u32 off;int kind;u32 val;}Reloc; typedef struct{u32 off,va,size;}Seg; typedef struct{u32 addr,val;}Patch;
typedef struct{const char*name;u32 base,size;const Reloc*rel;int nrel;const u32*rr;int nrr;const Seg*seg;int nseg;u32 init;int ninit;u32 exidx;int nexidx;u32 text,textsz;}Mod;
extern const FuncEnt func_table[];extern const int func_count;extern const HleEnt hle_table[];extern const int hle_count;
extern const u32 resume_pts[];extern const int resume_count;
extern const Mod mods[];extern const int mod_count;extern const Patch patches[];extern const int patch_count;
#define HLE_BASE 0x5F000000u
