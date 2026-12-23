#pragma once
#ifdef _WIN32
#define SEP "\\"
#define WIN32_LEAN_AND_MEAN
#define _WIN32_WINNT 0x0601
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#define SEP "/"
#include "posix/win.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "cpu.h"
extern __thread CPU*cur;
#define A(i) ((i)<4?c->r[i]:M32(c->r[13]+4*((i)-4)))
#define P(i) ((void*)(uintptr_t)A(i))
#define S(i) ((char*)(uintptr_t)A(i))
#define F(i) u2f(A(i))
#define H(name) void h_##name(CPU*c)
#define O(name) void o_##name(CPU*c)
#define RET(x) (c->r[0]=(u32)(x))
typedef uintptr_t uptr;
void logf_(const char*fmt,...); 
#define LOG logf_
void fatal(const char*fmt,...);void log_calls(void);
u32 guest(u32 addr,int n,...);      /* call guest function with n word args */
CPU*new_cpu(u32 stack);
int vfmt(char*out,u32 cap,const char*fmt,u32*regs,u32 ap); /* guest printf: regs!=0 -> contiguous array */
const char*map_path(const char*p,char*buf); /* guest path -> host path (utf8) */
FILE*u8open(const char*p,const char*mode);
extern char exe_dir[1024],save_dir[1024];
void*load_asset(const char*name,u32*size);
const char*sym_at(u32 a);
