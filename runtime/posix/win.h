/* What the shared code uses of the Windows API, for 64-bit macOS (and Linux, for tests). Everything the translated 32-bit game can
   see (its heap, stacks, CPU blocks) lives below 2 GB: malloc and friends are redirected to lo_*, and every thread that may call
   the game gets its stack from there too. */
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <wchar.h>
#include <math.h>
#include <errno.h>
#include <unistd.h>
#include <pthread.h>
#include <time.h>
#include <sys/stat.h>
void lo_init(void);void*lo_malloc(size_t);void*lo_calloc(size_t,size_t);void*lo_realloc(void*,size_t);void lo_free(void*);char*lo_strdup(const char*);
#ifdef __EMSCRIPTEN__
#define _strdup strdup
#elif !defined HOST_HEAP
#undef strdup
#define malloc lo_malloc
#define calloc lo_calloc
#define realloc lo_realloc
#define free lo_free
#define strdup lo_strdup
#define _strdup lo_strdup
#endif
typedef uint32_t DWORD,UINT;typedef int32_t LONG;
#ifdef __OBJC__
#include <objc/objc.h>
#else
typedef int BOOL;
#endif
typedef uint16_t WORD;typedef uintptr_t WPARAM;typedef intptr_t LPARAM;typedef intptr_t LRESULT;typedef void*HANDLE;typedef void*HWND;
typedef void*(*FARPROC)();typedef union{int64_t QuadPart;}LARGE_INTEGER;typedef struct{DWORD dwLowDateTime,dwHighDateTime;}FILETIME;typedef struct{int x,y;}POINT;
typedef struct{WORD wYear,wMonth,wDay,wHour,wMinute,wSecond;}SYSTEMTIME;typedef struct{UINT message;WPARAM wParam;LPARAM lParam;}MSG;
#define __cdecl
#define __stdcall
#define CDECL
#define WINAPI
#define CALLBACK
#define INFINITE 0xffffffffu
#define CP_UTF8 65001
#define MB_ERR_INVALID_CHARS 8
#define MB_ICONERROR 16
#define MOVEFILE_REPLACE_EXISTING 1
#define MOVEFILE_WRITE_THROUGH 8
#define INVALID_FILE_ATTRIBUTES 0xffffffffu
#define LOWORD(x) ((WORD)(x))
#define HIWORD(x) ((WORD)((uintptr_t)(x)>>16))
#define MAKELPARAM(a,b) ((LPARAM)(uint32_t)((uint16_t)(a)|(uint32_t)(uint16_t)(b)<<16))
#define GET_X_LPARAM(l) ((int)(short)LOWORD(l))
#define GET_Y_LPARAM(l) ((int)(short)HIWORD(l))
#define GET_WHEEL_DELTA_WPARAM(w) ((short)HIWORD(w))
#define MK_CONTROL 8
#define WA_INACTIVE 0
#define PM_REMOVE 1
#define MAPVK_VK_TO_CHAR 2
#define SC_KEYMENU 0xf100
enum{WM_ACTIVATE=6,WM_SIZE=5,WM_CLOSE=16,WM_ERASEBKGND=20,WM_KEYDOWN=0x100,WM_KEYUP,WM_CHAR,WM_SYSKEYDOWN=0x104,WM_SYSKEYUP,WM_SYSCHAR,WM_SYSCOMMAND=0x112,WM_MOUSEMOVE=0x200,WM_LBUTTONDOWN,WM_LBUTTONUP,WM_MOUSEWHEEL=0x20a};
enum{VK_BACK=8,VK_TAB=9,VK_RETURN=13,VK_SHIFT=16,VK_CONTROL,VK_MENU,VK_ESCAPE=27,VK_SPACE=32,VK_LEFT=37,VK_UP,VK_RIGHT,VK_DOWN,VK_DELETE=46,VK_F3=114,VK_F5=116,VK_F11=122,VK_F12,VK_OEM_1=186};
typedef pthread_mutex_t CRITICAL_SECTION;
void InitializeCriticalSection(CRITICAL_SECTION*);
#define EnterCriticalSection(m) pthread_mutex_lock(m)
#define LeaveCriticalSection(m) pthread_mutex_unlock(m)
#define DeleteCriticalSection(m) pthread_mutex_destroy(m)
#define InterlockedExchange(p,v) __sync_lock_test_and_set(p,v)
#define InterlockedCompareExchange(p,n,o) __sync_val_compare_and_swap(p,o,n)
#define InterlockedIncrement(p) __sync_add_and_fetch(p,1)
#define MemoryBarrier() __sync_synchronize()
HANDLE CreateThread(void*,size_t,DWORD(*)(void*),void*,DWORD,DWORD*);HANDLE _beginthreadex(void*,unsigned,unsigned(*)(void*),void*,unsigned,unsigned*);void _endthreadex(unsigned);
HANDLE CreateSemaphoreA(void*,LONG,LONG,const char*);BOOL ReleaseSemaphore(HANDLE,LONG,LONG*);DWORD WaitForSingleObject(HANDLE,DWORD);void close_semaphore(HANDLE);
DWORD GetCurrentThreadId(void);DWORD GetTickCount(void);void Sleep(DWORD);BOOL QueryPerformanceCounter(LARGE_INTEGER*);BOOL QueryPerformanceFrequency(LARGE_INTEGER*);
void GetSystemTimePreciseAsFileTime(FILETIME*);void GetLocalTime(SYSTEMTIME*);
#define MEM_RESERVE 0
#define MEM_COMMIT 0
#define PAGE_READWRITE 0
#define VirtualAlloc(a,n,f,p) lo_calloc(1,n)
#define GetCurrentProcess() 0
#define GetCurrentProcessId() ((DWORD)getpid())
#define TerminateProcess(p,n) _exit(n)
int MultiByteToWideChar(int,DWORD,const char*,int,wchar_t*,int);int WideCharToMultiByte(int,DWORD,const wchar_t*,int,char*,int,void*,void*);
FILE*_wfopen(const wchar_t*,const wchar_t*);int _wremove(const wchar_t*);BOOL CreateDirectoryW(const wchar_t*,void*);BOOL RemoveDirectoryW(const wchar_t*);DWORD GetFileAttributesW(const wchar_t*);BOOL CopyFileW(const wchar_t*,const wchar_t*,BOOL);BOOL MoveFileExW(const wchar_t*,const wchar_t*,DWORD);
UINT GetPrivateProfileIntW(const wchar_t*,const wchar_t*,int,const wchar_t*);DWORD GetPrivateProfileStringW(const wchar_t*,const wchar_t*,const wchar_t*,wchar_t*,DWORD,const wchar_t*);BOOL WritePrivateProfileStringW(const wchar_t*,const wchar_t*,const wchar_t*,const wchar_t*);
#define _snwprintf swprintf
#define _stricmp strcasecmp
#define _strnicmp strncasecmp
#define __mingw_vsnprintf vsnprintf
#define __mingw_snprintf snprintf
#define __strtod strtod
/* input: the window's thread posts the messages Windows would send, the game's thread takes them */
BOOL PostMessageW(HWND,UINT,WPARAM,LPARAM);BOOL PeekMessageW(MSG*,HWND,UINT,UINT,UINT);short GetKeyState(int);
#define MapVirtualKeyW(w,k) ((w)==VK_OEM_1?';':(UINT)(w))
#define SetCapture(h) ((void)0)
#define ReleaseCapture() ((void)0)
#define ScreenToClient(h,p) ((void)0)
#define DefWindowProcW(h,m,w,l) 0
/* ---- one per system: mac.m, linux.c */
extern int plat_w,plat_h;                                  /* size of the picture area in pixels, once the window is there */
void plat_gl(int vsync);void plat_swap(void);void*plat_proc(const char*);int plat_screen_h(void);int plat_minimized(void);
void plat_fullscreen(void);void plat_url(const char*);int plat_fetch(const char*url,char*out,int n);   /* https GET into out (ended by a 0); 1 = status 200 */
void plat_box(const char*title,const char*text);
int plat_pick(int save,const char*title,const char*ext,const char*name,char*out,int n);   /* file dialog; 1 = chosen */
/* white text on nothing: one byte of opacity per pixel, from lo_malloc. w, h: 0 = as large as needed. align 0 left 1 right 2 centre */
unsigned char*plat_text(const char*s,const char*font,int size,int bold,int align,int valign,int*w,int*h);
void*plat_mp3_open(int rate,int ch,int spf);void plat_mp3_close(void*);
int plat_mp3(void*,const unsigned char*d,const uint32_t*fr,int n,uint32_t end,short*out);   /* n frames starting at d+fr[i]; samples per channel */
int plat_audio(void(*mix)(short*),int frames,int rate);    /* calls mix for that many stereo frames whenever it needs more; 0 = no device */
void plat_test(const char*);                               /* for test scripts: "key <code> <char> <down> <mods>", "click x y", "wheel dy", "size w h", "min", "restore" */
void plat_ini(char*path,int n);                            /* where config.ini is */
void plat_pictures(char*path,int n);                       /* the user's Pictures folder; empty = none */
/* ---- the game's side, called by the platform on the thread made by game_start */
void game_start(const char*data_dir,const char*save);
