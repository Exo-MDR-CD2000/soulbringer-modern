/* sbm_display.asi: Soulbringer Modern's early display module (docs/DISPLAY_MODE_PLAN.md).
 *
 * Loaded by DXWrapper at process start ([Plugins] LoadPlugins=1 with the file in scripts\, or one
 * [General] LoadCustomDllPath line). Never in the launcher, nothing with [Debug] Stock=1.
 * [Display] Mode (phase 3): borderless (the default) or windowed: the module shows the game (the
 *   video's 640x480 display mode emulated, DXWrapper only ever asked for the monitor's saved mode, the
 *   video's frames stretched into the centred 4:3 rectangle; the devices made windowed); exclusive:
 *   DXWrapper alone, the module changes nothing.
 * [Debug] DisplayLog=1: phase 0 logging (section 6.1), changes nothing by itself.
 * Log: SoulbringerModern\logs\<process start>_<exe>_<pid>_display.log (module base names only).
 *
 * Logged: DirectDraw creation on both sides of GOG's patch.dll (import-table entries), DirectDraw and
 * surface calls (entries in each object's existing vtable), every module's window and display-settings
 * calls (user32 hot-patches, chained onto hooks already there), callers with two outer frames, and the
 * primary monitor's mode and the foreground window every 100 ms.
 *
 * Rules as the main DLL: no C runtime, verify bytes before patching, never replace a vtable pointer.
 * The module pins itself in memory, so its patches never point into an unloaded DLL. */

#define WINAPI __stdcall
typedef unsigned int   DWORD;
typedef int            BOOL;
typedef void*          HANDLE;
typedef void*          HMODULE;
typedef void*          HWND;
typedef void*          FARPROC;
typedef long           HRESULT;
typedef long           LONG;
typedef struct { DWORD w[6]; } CRITSEC;
typedef struct { unsigned short y, mo, dow, d, h, mi, s, ms; } SYSTIME_;
typedef struct { DWORD lo, hi; } FILETIME_;
typedef struct { void *base, *allocBase; DWORD allocProt, size, state, prot, type; } MBI_;
typedef struct { DWORD d1; unsigned short d2, d3; unsigned char d4[8]; } GUID_;

__declspec(dllimport) FARPROC WINAPI GetProcAddress(HMODULE, const char*);
__declspec(dllimport) HMODULE WINAPI GetModuleHandleA(const char*);
__declspec(dllimport) BOOL    WINAPI GetModuleHandleExA(DWORD, const char*, HMODULE*);
__declspec(dllimport) DWORD   WINAPI GetModuleFileNameA(HMODULE, char*, DWORD);
__declspec(dllimport) HANDLE  WINAPI CreateFileA(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL    WINAPI WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
__declspec(dllimport) BOOL    WINAPI ReadFile(HANDLE, void*, DWORD, DWORD*, void*);
__declspec(dllimport) BOOL    WINAPI CloseHandle(HANDLE);
__declspec(dllimport) BOOL    WINAPI VirtualProtect(void*, DWORD, DWORD, DWORD*);
__declspec(dllimport) void*   WINAPI VirtualAlloc(void*, DWORD, DWORD, DWORD);
__declspec(dllimport) DWORD   WINAPI VirtualQuery(const void*, MBI_*, DWORD);
__declspec(dllimport) BOOL    WINAPI FlushInstructionCache(HANDLE, const void*, DWORD);
__declspec(dllimport) HANDLE  WINAPI GetCurrentProcess(void);
__declspec(dllimport) unsigned WINAPI GetPrivateProfileIntA(const char*, const char*, int, const char*);
__declspec(dllimport) DWORD WINAPI GetPrivateProfileStringA(const char*, const char*, const char*, char*, DWORD, const char*);
__declspec(dllimport) DWORD   WINAPI GetCurrentThreadId(void);
__declspec(dllimport) DWORD   WINAPI GetCurrentProcessId(void);
__declspec(dllimport) void    WINAPI GetLocalTime(SYSTIME_*);
__declspec(dllimport) BOOL    WINAPI GetProcessTimes(HANDLE, FILETIME_*, FILETIME_*, FILETIME_*, FILETIME_*);
__declspec(dllimport) BOOL    WINAPI FileTimeToLocalFileTime(const FILETIME_*, FILETIME_*);
__declspec(dllimport) BOOL    WINAPI FileTimeToSystemTime(const FILETIME_*, SYSTIME_*);
__declspec(dllimport) BOOL    WINAPI CreateDirectoryA(const char*, void*);
__declspec(dllimport) HANDLE  WINAPI CreateThread(void*, DWORD, DWORD (WINAPI*)(void*), void*, DWORD, DWORD*);
__declspec(dllimport) void    WINAPI Sleep(DWORD);
__declspec(dllimport) void    WINAPI InitializeCriticalSection(CRITSEC*);
__declspec(dllimport) void    WINAPI EnterCriticalSection(CRITSEC*);
__declspec(dllimport) void    WINAPI LeaveCriticalSection(CRITSEC*);
__declspec(dllimport) DWORD   WINAPI GetTickCount(void);
__declspec(dllimport) BOOL    WINAPI QueryPerformanceCounter(long long*);
__declspec(dllimport) BOOL    WINAPI QueryPerformanceFrequency(long long*);
__declspec(dllimport) DWORD   WINAPI GetFileAttributesA(const char*);
__declspec(dllimport) DWORD   WINAPI GetEnvironmentVariableA(const char*, char*, DWORD);
__declspec(dllimport) int __cdecl  wsprintfA(char*, const char*, ...);
__declspec(dllimport) int WINAPI   wvsprintfA(char*, const char*, __builtin_va_list);
__declspec(dllimport) BOOL    WINAPI EnumDisplaySettingsA(const char*, DWORD, void*);
__declspec(dllimport) HWND    WINAPI GetForegroundWindow(void);
__declspec(dllimport) DWORD   WINAPI GetWindowThreadProcessId(HWND, DWORD*);
__declspec(dllimport) int     WINAPI GetClassNameA(HWND, char*, int);

int _fltused = 0;
void* memset(void* d, int c, unsigned n) { unsigned char* p = d; while (n--) *p++ = (unsigned char)c; return d; }
void* memcpy(void* d, const void* s, unsigned n) { unsigned char* p = d; const unsigned char* q = s; while (n--) *p++ = *q++; return d; }

#include "display_core.inc"

/* ======================================================================== log */

static HANDLE  g_log;
static CRITSEC g_cs;          /* held only around file writes and table updates: never around loader calls */
static int     g_on, g_inited;  /* g_on: logging */
static int     g_active;        /* hooks installed (logging or emulation) */
static int     g_fmv;           /* the module shows the game: [Display] Mode borderless or windowed */
static unsigned g_lastEmuW, g_lastEmuH;   /* the last emulated video mode (kept after the video ends) */
static HWND volatile g_logoWin;          /* the logo screen's overlay window (6.6) */
static HMODULE g_self;
static volatile int g_logoHold;          /* 1 = the logo screen is held (6.6) */
static volatile int g_logoFree;          /* 1 = the logo screen is over: our copies are freed at the next Flip */
static volatile int g_logoWinAlive;      /* 1 = the overlay window exists (it may still paint from our copy) */
static void logo_free(void);
static void logo_end(const char *why);
static HRESULT logo_flip(void *prim, void *o, void *target, DWORD fl);
static void logo_overlay(HWND game);
static unsigned g_tw, g_th;     /* the monitor's saved mode (display changes of another size are held) */
static unsigned g_vw, g_vh;     /* what DXWrapper is asked for in place of a video mode: the monitor (borderless) or the window's client area (windowed) */
static int g_mode;              /* [Display] Mode: 0 borderless, 1 windowed (2c), 2 exclusive fullscreen (DXWrapper's own) */
static int g_native;            /* Mode=exclusive: the module changes nothing, DXWrapper shows the game */
static char g_modeName[16];     /* the value as written, for the log when unknown */
static char g_monWant[40];      /* [Display] Monitor (LAUNCHER_PLAN E5): "\\\\.\\DISPLAYn", empty = the main monitor */
static int g_ww, g_wh;          /* windowed: the picture size before the renderer asks (W1: remembered, else 4:3) */
static int g_vcw, g_vch;        /* windowed: the client area the video is shown in (its 4:3 rectangle is placed by this aspect) */
static char g_dir[260];
static DWORD   g_t0;          /* GetTickCount at start-up */

static void lg(const char *fmt, ...) {
    char buf[1024], line[1100];
    SYSTIME_ st;
    DWORD n, wr;
    __builtin_va_list ap;
    if (!g_on) return;
    __builtin_va_start(ap, fmt);
    wvsprintfA(buf, fmt, ap);
    __builtin_va_end(ap);
    GetLocalTime(&st);
    n = (DWORD)wsprintfA(line, "%02u:%02u:%02u.%03u %5u %s\r\n", st.h, st.mi, st.s, st.ms, GetCurrentThreadId(), buf);
    EnterCriticalSection(&g_cs);
    WriteFile(g_log, line, n, &wr, 0);
    LeaveCriticalSection(&g_cs);
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int streqi(const char *a, const char *b) {
    while (*a && lower(*a) == lower(*b)) { a++; b++; }
    return lower(*a) == lower(*b);
}
static const char *basename_of(const char *p) {
    const char *b = p;
    for (; *p; p++) if (*p == '\\' || *p == '/') b = p + 1;
    return b;
}
static void copyn(char *d, const char *s, int max) {
    int i = 0;
    if (s) for (; i < max - 1 && s[i]; i++) d[i] = s[i];
    d[i] = 0;
}

/* ================================================================= callers */

/* "module+offset" for an address in a loaded module; 0 when it is in none.
 * Uses the loader (GetModuleHandleEx), so never call it inside g_cs. */
static int addr_name(unsigned a, char *out, int max) {
    HMODULE m = 0;
    char p[260];
    if (!a || !GetModuleHandleExA(6 /* FROM_ADDRESS | UNCHANGED_REFCOUNT */, (const char*)a, &m) || !m) return 0;
    p[0] = 0;
    GetModuleFileNameA(m, p, sizeof p);
    p[259] = 0;
    {
        char nm[64];
        copyn(nm, basename_of(p), sizeof nm);
        if (max < 80) return 0;
        wsprintfA(out, "%s+%X", nm, a - (unsigned)m);
    }
    return 1;
}

static unsigned fs_dword(unsigned off) {
    unsigned v;
    __asm__ volatile("movl %%fs:(%1), %0" : "=r"(v) : "r"(off));
    return v;
}

/* the return address plus up to two outer frames through the frame-pointer chain (each only when it
 * falls in a module): "patch.dll+4F1 <- SoulbringeVCnoeax.exe+2A11EC" */
__attribute__((noinline)) static void callers(char *out, unsigned ra, unsigned fp) {
    unsigned base = fs_dword(4), limit = fs_dword(8), k;
    char nm[96];
    if (!addr_name(ra, out, 96)) wsprintfA(out, "%08X", ra);
    for (k = 0; k < 2; k++) {
        unsigned next, r;
        if (fp < limit || fp + 8 > base || (fp & 3)) break;
        next = *(unsigned*)fp;
        if (next <= fp || next < limit || next + 8 > base || (next & 3)) break;
        r = *(unsigned*)(next + 4);
        if (!addr_name(r, nm, sizeof nm)) break;
        {   /* append */
            char *e = out; while (*e) e++;
            if (e - out > 200) break;
            wsprintfA(e, " <- %s", nm);
        }
        fp = next;
    }
}

#define CALLERS(buf) char buf[300]; callers(buf, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0))

/* ================================================================ call counts */

enum {
    F_DDC_EXE, F_DDC_PD, F_DDCEX_PD, F_DDCEX_RD, F_LOADLIB,
    F_DD_QI, F_DD_CREATESURF, F_DD_FLIPGDI, F_DD_GETMODE, F_DD_RESTORE, F_DD_COOP, F_DD_SETMODE,
    F_S_QI, F_S_BLT, F_S_BLTFAST, F_S_FLIP, F_S_ATTACHED, F_S_LOCK, F_S_UNLOCK,
    F_CWA, F_CWW, F_DESTROY, F_SHOW, F_SHOWASYNC, F_SWP, F_MOVE, F_SWLA, F_SWLW, F_SWPL,
    F_CDSA, F_CDSW, F_CDSEXA, F_CDSEXW, F_CLIP, F_SCP, F_COUNT
};
static const char *const g_fname[F_COUNT] = {
    "DirectDrawCreate (exe -> patch.dll)", "DirectDrawCreate (patch.dll -> ddraw)", "DirectDrawCreateEx (patch.dll -> ddraw)",
    "DirectDrawCreateEx (renderer -> patch.dll)", "LoadLibraryA (exe)",
    "DD::QueryInterface", "DD::CreateSurface", "DD::FlipToGDISurface", "DD::GetDisplayMode", "DD::RestoreDisplayMode",
    "DD::SetCooperativeLevel", "DD::SetDisplayMode",
    "Surface::QueryInterface", "Surface::Blt", "Surface::BltFast", "Surface::Flip", "Surface::GetAttachedSurface",
    "Surface::Lock", "Surface::Unlock",
    "CreateWindowExA", "CreateWindowExW", "DestroyWindow", "ShowWindow", "ShowWindowAsync", "SetWindowPos", "MoveWindow",
    "SetWindowLongA", "SetWindowLongW", "SetWindowPlacement",
    "ChangeDisplaySettingsA", "ChangeDisplaySettingsW", "ChangeDisplaySettingsExA", "ChangeDisplaySettingsExW", "ClipCursor", "SetCursorPos"
};

#define MAXSTAT 512
static DcStat   g_stat[MAXSTAT];
static unsigned g_statDumped[MAXSTAT];
static int      g_nstat;
static unsigned g_statDirty;

/* counts the call; 1 = log it in full (the first `limit` calls per function and caller) */
static int note(int fn, unsigned ra, unsigned limit) {
    DcStat *s;
    int show = 0;
    if (!g_on) return 0;
    EnterCriticalSection(&g_cs);
    s = dc_stat_hit(g_stat, &g_nstat, MAXSTAT, fn, ra);
    if (s && s->shown < limit) { s->shown++; show = 1; }
    if (!s) show = 0;
    g_statDirty++;
    LeaveCriticalSection(&g_cs);
    return show;
}

static DcStat   g_snap[MAXSTAT];
static unsigned g_snapDumped[MAXSTAT];

/* writes the counts that changed since the last time (watcher thread and exit only) */
static void dump_stats(const char *why) {
    int i, n, any = 0;
    char nm[96];
    EnterCriticalSection(&g_cs);
    n = g_nstat;
    for (i = 0; i < n; i++) { g_snap[i] = g_stat[i]; g_snapDumped[i] = g_statDumped[i]; g_statDumped[i] = g_stat[i].count; }
    g_statDirty = 0;
    LeaveCriticalSection(&g_cs);
    for (i = 0; i < n; i++) {
        if (g_snap[i].count == g_snapDumped[i]) continue;
        if (!any) { lg("calls (%s): total, +new since the last count", why); any = 1; }
        if (!addr_name(g_snap[i].caller, nm, sizeof nm)) wsprintfA(nm, "%08X", g_snap[i].caller);
        lg("  %s from %s: %u (+%u)", g_fname[g_snap[i].fn], nm, g_snap[i].count, g_snap[i].count - g_snapDumped[i]);
    }
    if (n >= MAXSTAT) lg("  (count table full: later callers not counted)");
}

/* ============================================================== patching */

static int is_code(const void *p) {
    MBI_ m;
    if (!p || !VirtualQuery(p, &m, sizeof m)) return 0;
    return m.state == 0x1000 /* MEM_COMMIT */ && (m.prot & 0xF0) != 0;
}
static int is_readable(const void *p, DWORD n) {
    MBI_ m;
    if (!p || !VirtualQuery(p, &m, sizeof m)) return 0;
    if (m.state != 0x1000 || (m.prot & 0x101) || !(m.prot & 0xFE)) return 0;   /* not NOACCESS/GUARD */
    return (unsigned)p + n <= (unsigned)m.base + m.size;
}

static void write_code(void *at, const void *bytes, DWORD n) {
    DWORD old;
    if (!VirtualProtect(at, n, 0x40, &old)) return;
    memcpy(at, bytes, n);
    VirtualProtect(at, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), at, n);
}

static void write_ptr(void **at, void *v) {
    DWORD old;
    if (!VirtualProtect(at, 4, 0x04 /* PAGE_READWRITE */, &old)) return;
    *at = v;
    VirtualProtect(at, 4, old, &old);
}

/* Re-points one import of module m (from dll, currently = target) to hook. 1 = patched or already ours. */
static int iat_patch(HMODULE m, const char *dll, void *target, void *hook) {
    unsigned char *b = (unsigned char*)m;
    unsigned nt, rva, *thunk;
    unsigned char *d;
    int done = 0;
    if (!m || !target || *(unsigned short*)b != 0x5A4D) return 0;
    nt = *(unsigned*)(b + 0x3C);
    rva = *(unsigned*)(b + nt + 128);
    if (!rva) return 0;
    for (d = b + rva; *(unsigned*)(d + 12); d += 20) {
        if (!streqi((const char*)(b + *(unsigned*)(d + 12)), dll)) continue;
        for (thunk = (unsigned*)(b + *(unsigned*)(d + 16)); *thunk; thunk++) {
            if (*thunk == (unsigned)hook) done = 1;
            else if (*thunk == (unsigned)target) { write_ptr((void**)thunk, hook); done = 1; }
        }
    }
    return done;
}

static const char *const g_hpkind[] = { "not hooked (unknown start bytes)", "hot-patched", "chained (hot-patch already there)", "chained (jump already there)", "chained (indirect jump)", "patched with a trampoline (no free bytes before it)" };

/* user32 function hooks. Returns the kind, 0 = left alone. */
static int hotpatch(const char *dll, const char *name, void *hook, void **orig) {
    unsigned char *f = (unsigned char*)GetProcAddress(GetModuleHandleA(dll), name);
    unsigned char b[10];
    unsigned t;
    int k;
    if (!f || !is_readable(f - 5, 10)) { lg("hook %s: not found", name); return 0; }
    memcpy(b, f - 5, 10);
    k = dc_hotpatch_kind(b, (unsigned)f, &t);
    if (k == DC_HP_NONE && f[0] == 0xFF && f[1] == 0x25) {             /* jmp [slot]: re-point the slot */
        void **slot = *(void***)(f + 2);
        if (is_readable(slot, 4) && is_code(*slot)) {
            *orig = *slot;
            write_ptr(slot, hook);
            lg("hook %s: %s", name, g_hpkind[4]);
            return 4;
        }
    }
    if (k == DC_HP_NONE || !is_code((void*)t)) {
        lg("hook %s: %s: %02X %02X %02X %02X %02X | %02X %02X %02X %02X %02X", name, g_hpkind[0],
           f[-5], f[-4], f[-3], f[-2], f[-1], f[0], f[1], f[2], f[3], f[4]);
        return 0;
    }
    if (k == DC_HP_FRAME) {
        /* trampoline: the 5 original bytes, then jmp f+5 */
        static unsigned char *tramp;
        static int used;
        unsigned char *tp;
        int rel;
        if (!tramp) tramp = (unsigned char*)VirtualAlloc(0, 4096, 0x3000, 0x40);
        if (!tramp || used + 10 > 4096) { lg("hook %s: no trampoline memory", name); return 0; }
        tp = tramp + used; used += 16;
        memcpy(tp, f, 5);
        tp[5] = 0xE9; rel = (int)((unsigned)(f + 5) - (unsigned)(tp + 10)); memcpy(tp + 6, &rel, 4);
        FlushInstructionCache(GetCurrentProcess(), tp, 10);
        t = (unsigned)tp;
    }
    *orig = (void*)t;
    if (k == DC_HP_FRAME) {
        unsigned char j[5];
        int rel = (int)((unsigned)hook - (unsigned)(f + 5));
        j[0] = 0xE9; memcpy(j + 1, &rel, 4);
        write_code(f, j, 5);
    } else if (k == DC_HP_FRESH) {
        unsigned char j[5];
        int rel = (int)((unsigned)hook - (unsigned)f);
        unsigned short sj = 0xF9EB;
        j[0] = 0xE9; memcpy(j + 1, &rel, 4);
        write_code(f - 5, j, 5);
        write_code(f, &sj, 2);
    } else if (k == DC_HP_SHORT) {
        int rel = (int)((unsigned)hook - (unsigned)f);
        write_code(f - 4, &rel, 4);
    } else {
        int rel = (int)((unsigned)hook - (unsigned)(f + 5));
        write_code(f + 1, &rel, 4);
    }
    lg("hook %s: %s (was %02X %02X %02X %02X %02X | %02X %02X %02X %02X %02X)", name, g_hpkind[k],
       b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9]);
    return k;
}

/* ===================================================== DirectDraw vtables */

typedef struct { void **vt; int kind; void *orig[36]; } Vt;
#define MAXVT 64
static Vt  g_vt[MAXVT];
static volatile int g_nvt;

/* slots hooked per interface (all versions share these indexes) */
static const int g_ddSlots[] = { 0, 2, 6, 10, 12, 19, 20, 21 };
static const int g_sfSlots[] = { 0, 2, 5, 7, 11, 12, 22, 25, 32 };

static Vt *vt_of(void *self) {
    void **vt = *(void***)self;
    int i, n = g_nvt;
    for (i = 0; i < n; i++) if (g_vt[i].vt == vt) return &g_vt[i];
    /* a copy of a hooked vtable (someone copied its entries): match by AddRef/Release, never hooked */
    for (i = 0; i < n; i++) if (g_vt[i].vt[1] == vt[1] && g_vt[i].vt[2] == vt[2]) return &g_vt[i];
    return 0;
}

static void *orig_of(void *self, int slot) {
    Vt *v = vt_of(self);
    return v ? v->orig[slot] : 0;
}

static int vt_kind(void *self) {
    Vt *v = vt_of(self);
    return v ? v->kind : 0;
}

static void hook_object(void *obj, int kind);

/* surfaces we have seen: pointer -> id, size, caps (for readable Blt/Flip lines) */
typedef struct { void *p; int id; unsigned w, h, caps, bpp; } SurfInfo;
static SurfInfo g_surf[256];
static int g_surfNext, g_surfIds;

static SurfInfo *surf_find(void *p) {
    int i;
    for (i = 0; i < 256; i++) if (g_surf[i].p == p && p) return &g_surf[i];
    return 0;
}

/* "surf3 640x480x16 caps 00000218" or the pointer for one not seen */
static void surf_str(char *out, void *p) {
    SurfInfo *s;
    if (!p) { wsprintfA(out, "none"); return; }
    EnterCriticalSection(&g_cs);
    s = surf_find(p);
    if (s) wsprintfA(out, "surf%d %ux%ux%u caps %08X", s->id, s->w, s->h, s->bpp, s->caps);
    else wsprintfA(out, "%08X", (unsigned)p);
    LeaveCriticalSection(&g_cs);
}

/* records a surface (its description through its own, unhooked GetSurfaceDesc, slot 22) */
static void surf_note(void *p, int kind) {
    unsigned char d[124];
    HRESULT (WINAPI *gsd)(void*, void*);
    SurfInfo *s;
    if (!p) return;
    memset(d, 0, sizeof d);
    *(unsigned*)d = kind >= 104 ? 124 : 108;
    gsd = (HRESULT (WINAPI*)(void*, void*))(*(void***)p)[22];
    if (gsd(p, d) < 0) memset(d, 0, sizeof d);
    EnterCriticalSection(&g_cs);
    s = surf_find(p);
    if (!s) { s = &g_surf[g_surfNext]; g_surfNext = (g_surfNext + 1) & 255; s->p = p; s->id = ++g_surfIds; }
    s->w = *(unsigned*)(d + 12); s->h = *(unsigned*)(d + 8);
    s->bpp = *(unsigned*)(d + 84); s->caps = *(unsigned*)(d + 104);
    LeaveCriticalSection(&g_cs);
}

static void rect_str(char *out, const int *r) {
    if (!r) wsprintfA(out, "all");
    else wsprintfA(out, "(%d,%d)-(%d,%d)", r[0], r[1], r[2], r[3]);
}

static void desc_str(char *out, const unsigned char *d) {
    if (!d) { wsprintfA(out, "null"); return; }
    wsprintfA(out, "size %u flags %08X %ux%u bpp %u caps %08X back %u pitch %d",
              *(unsigned*)d, *(unsigned*)(d + 4), *(unsigned*)(d + 12), *(unsigned*)(d + 8),
              *(unsigned*)(d + 84), *(unsigned*)(d + 104), *(unsigned*)(d + 20), *(int*)(d + 16));
}

static void obj_str(char *out, void *o) {
    char nm[96];
    if (!o) { wsprintfA(out, "null"); return; }
    if (!addr_name((unsigned)*(void**)o, nm, sizeof nm)) wsprintfA(nm, "%08X", (unsigned)*(void**)o);
    wsprintfA(out, "%08X (vtable %s)", (unsigned)o, nm);
}

typedef HRESULT (WINAPI *Fn1)(void*);
typedef HRESULT (WINAPI *Fn2)(void*, void*);
typedef HRESULT (WINAPI *Fn3)(void*, void*, void*);
typedef HRESULT (WINAPI *Fn4)(void*, void*, void*, void*);
typedef HRESULT (WINAPI *Fn5)(void*, void*, void*, void*, void*);
typedef HRESULT (WINAPI *Fn6)(void*, void*, void*, void*, void*, void*);

#define NOORIG(name) do { lg("%s: vtable %08X unknown, cannot call the original", name, (unsigned)*(void**)self); return 0x80004005; } while (0)

/* ---- phase 1a: the emulated video mode (DISPLAY_MODE_PLAN 6.3) ---- */

typedef struct {
    void *dd;                   /* the IDirectDraw* whose SetDisplayMode was emulated */
    int ver;                    /* its interface version (1, 2, 4, 7) */
    unsigned w, h, bpp;         /* the emulated mode (640 x 480 x 16) */
    void *prim, *back;          /* the real primary and its back buffer (DXWrapper's, target size) */
    void *S;                    /* our private surface of the emulated size */
    unsigned rw, rh;            /* the real primary's size */
    int bars;                   /* black bars drawn */
    unsigned frames, fails;
    long long tsum, tmax;       /* present time, QueryPerformanceCounter ticks */
} Emu;
static Emu g_emu;
static long long g_qpf;

/* ---- phase 2b: borderless below native (DISPLAY_MODE_PLAN 6.7) ---- */
static void *volatile g_rdd[8];     /* the renderer's IDirectDraw objects (DirectDrawCreateEx from D3d7Lib_orig.dll) */
static volatile int g_nrdd;
static volatile int g_below;        /* 1 = the renderer asked for a size other than the monitor's (shown scaled over it) */
static volatile unsigned g_gw, g_gh; /* that size: the game's picture */
static unsigned g_cdsHeld;          /* display changes answered without a switch */

static int is_rdd(void *dd) {
    int i, n = g_nrdd;
    for (i = 0; i < n; i++) if (g_rdd[i] == dd) return 1;
    return 0;
}
static void add_rdd(void *dd) {
    if (!dd || is_rdd(dd)) return;
    if (g_nrdd < 8) { g_rdd[g_nrdd] = dd; g_nrdd = g_nrdd + 1; }
}

/* The renderer's own SetDisplayMode: never emulated (its picture is the game's own, at the launcher's
 * size); below the monitor's size the device is made at that size and shown scaled (2b). */
/* windowed (W1): the launcher's size is remembered for the next start's videos and logo */
static void size_save(unsigned w, unsigned h) {
    char p[300], t[32];
    HANDLE f;
    DWORD n, wr;
    wsprintfA(p, "%sSoulbringerModern", g_dir); CreateDirectoryA(p, 0);
    wsprintfA(p, "%sSoulbringerModern\\window_size.txt", g_dir);
    n = (DWORD)wsprintfA(t, "%ux%u\r\n", w, h);
    f = CreateFileA(p, 0x40000000, 1, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
    if (f == (HANDLE)-1) { lg("windowed: window_size.txt not written"); return; }
    WriteFile(f, t, n, &wr, 0);
    CloseHandle(f);
}
static void size_load(void) {
    char p[300], t[40];
    HANDLE f;
    DWORD n = 0;
    wsprintfA(p, "%sSoulbringerModern\\window_size.txt", g_dir);
    f = CreateFileA(p, 0x80000000, 3, 0, 3 /* OPEN_EXISTING */, 0, 0);
    if (f == (HANDLE)-1) return;
    ReadFile(f, t, sizeof t - 1, &n, 0);
    CloseHandle(f);
    t[n] = 0;
    if (!dc_parse_size(t, &g_ww, &g_wh)) g_ww = g_wh = 0;
}

/* the launcher's choice and the sizes learned for it (SoulbringerModern\\window_modes.txt, dc_modes_*) */
static int g_lDev = -1, g_lMode = -1;
static void launcher_choice(void) {
    char ad[200], p[300];
    DWORD n = GetEnvironmentVariableA("APPDATA", ad, sizeof ad);
    if (!n || n >= sizeof ad) return;
    wsprintfA(p, "%s\\GOG\\SoulBringer\\LauncherConfig.ini", ad);
    if (GetFileAttributesA(p) == (DWORD)-1) return;
    g_lDev = (int)GetPrivateProfileIntA("Launcher", "Device", -1, p);
    g_lMode = (int)GetPrivateProfileIntA("Launcher", "GraphicsMode", -1, p);
    if (g_lDev < 0 || g_lMode < 0) g_lDev = g_lMode = -1;
}
static int modes_read(char *t, int max) {
    char p[300];
    HANDLE f;
    DWORD n = 0;
    wsprintfA(p, "%sSoulbringerModern\\window_modes.txt", g_dir);
    f = CreateFileA(p, 0x80000000, 3, 0, 3 /* OPEN_EXISTING */, 0, 0);
    if (f == (HANDLE)-1) return 0;
    if (!ReadFile(f, t, (DWORD)max, &n, 0)) n = 0;
    CloseHandle(f);
    return (int)n;
}
static void modes_learn(unsigned w, unsigned h) {
    static char t[4096], o[4096];
    char p[300];
    int n, m, ow = 0, oh = 0;
    HANDLE f;
    DWORD wr;
    if (g_lMode < 0) return;
    n = modes_read(t, sizeof t);
    if (dc_modes_find(t, n, g_lDev, g_lMode, &ow, &oh) && ow == (int)w && oh == (int)h) return;
    m = dc_modes_set(t, n, g_lDev, g_lMode, (int)w, (int)h, o, sizeof o);
    if (m < 0) { lg("windowed: window_modes.txt full: not learned"); return; }
    wsprintfA(p, "%sSoulbringerModern\\window_modes.txt", g_dir);
    f = CreateFileA(p, 0x40000000, 1, 0, 2 /* CREATE_ALWAYS */, 0x80, 0);
    if (f == (HANDLE)-1) { lg("windowed: window_modes.txt not written"); return; }
    WriteFile(f, o, (DWORD)m, &wr, 0);
    CloseHandle(f);
    lg("windowed: learned: the launcher's choice (Device %d, GraphicsMode %d) is %ux%u%s", g_lDev, g_lMode, w, h, ow ? " (was another size)" : "");
}

static void rdd_mode(void *dd, unsigned w, unsigned h, unsigned bpp) {
    if (!g_fmv) return;
    if (g_mode == 1 && w && h) {
        g_gw = w; g_gh = h;
        lg("windowed: the renderer %08X asks for %ux%ux%u: passed to DXWrapper at that size, the window's client area follows it (remembered for the next start: %s)",
           (unsigned)dd, w, h, bpp, (int)w == g_ww && (int)h == g_wh ? "unchanged" : "saved");
        if ((int)w != g_ww || (int)h != g_wh) { size_save(w, h); g_ww = (int)w; g_wh = (int)h; }
        modes_learn(w, h);
        return;
    }
    if (w && h && (w != g_tw || h != g_th)) {
        g_gw = w; g_gh = h; g_below = 1;
        lg("below native: the renderer %08X asks for %ux%ux%u on the %ux%u monitor: passed to DXWrapper at that size, its display change held, the picture shown over the whole monitor",
           (unsigned)dd, w, h, bpp, g_tw, g_th);
    } else if (g_below) {
        g_below = 0;
        lg("below native: off (the renderer %08X asks for %ux%u, the monitor's size)", (unsigned)dd, w, h);
    }
}

static Emu *emu_dd(void *dd)  { return g_fmv && dd && g_emu.dd == dd ? &g_emu : 0; }
static Emu *emu_prim(void *s) { return g_fmv && s && g_emu.prim == s && g_emu.S ? &g_emu : 0; }
static Emu *emu_surf(void *s) { return g_fmv && s && g_emu.dd && (g_emu.prim == s || g_emu.back == s) ? &g_emu : 0; }

static unsigned us_of(long long t) { return g_qpf ? (unsigned)((double)t * 1000000.0 / (double)g_qpf) : 0; }  /* x87: no 64-bit division helper without a C runtime */

/* after the real primary exists: our private surface of the emulated size, in its pixel format */
static DcRect emu_rect(Emu *e);
static void emu_make_private(Emu *e, void *dd) {
    unsigned char pd[124], sd[124];
    void *s = 0;
    unsigned size = e->ver >= 4 ? 124 : 108;
    Fn2 gsd = (Fn2)orig_of(e->prim, 22);
    Fn4 cs = (Fn4)orig_of(dd, 6);
    HRESULT r;
    memset(pd, 0, sizeof pd); *(unsigned*)pd = size;
    if (!gsd || !cs || gsd(e->prim, pd) < 0) { lg("fmv: primary description not readable: video not redirected"); e->prim = 0; return; }
    e->rw = *(unsigned*)(pd + 12); e->rh = *(unsigned*)(pd + 8);
    memset(sd, 0, sizeof sd);
    *(unsigned*)sd = size;
    *(unsigned*)(sd + 4) = 0x1 | 0x2 | 0x4 | 0x1000;          /* CAPS | HEIGHT | WIDTH | PIXELFORMAT */
    *(unsigned*)(sd + 8) = e->h;
    *(unsigned*)(sd + 12) = e->w;
    memcpy(sd + 72, pd + 72, 32);                              /* the primary's pixel format */
    *(unsigned*)(sd + 104) = 0x40;                             /* DDSCAPS_OFFSCREENPLAIN */
    r = cs(dd, sd, &s, 0);
    if (r < 0 || !s) { lg("fmv: private %ux%u surface not created (%08X): video not redirected", e->w, e->h, (unsigned)r); e->prim = 0; return; }
    hook_object(s, dc_surface_kind_for(e->ver));
    e->S = s;
    e->bars = 0; e->frames = 0; e->fails = 0; e->tsum = 0; e->tmax = 0;
    {   DcRect q = emu_rect(e);
        lg("fmv: primary %08X is %ux%u (%u bpp); the video draws into private surface %08X (%ux%u) shown at (%d,%d)-(%d,%d)",
           (unsigned)e->prim, e->rw, e->rh, *(unsigned*)(pd + 84), (unsigned)s, e->w, e->h, q.x, q.y, q.x + q.w, q.y + q.h); }
}

/* the video's 4:3 rectangle in the real primary: borderless, of the primary itself; windowed, of the
 * client area the primary is scaled into (2c: the back buffer has the monitor's size, the window another) */
static DcRect emu_rect(Emu *e) {
    if (g_mode == 1 && g_vcw > 0 && g_vch > 0) return dc_map_rect(dc_fit43(g_vcw, g_vch), g_vcw, g_vch, (int)e->rw, (int)e->rh);
    return dc_fit43((int)e->rw, (int)e->rh);
}

/* one video frame: S stretched into the 4:3 rectangle of the real primary (DXWrapper's Blt) */
static void emu_present(Emu *e) {
    Fn6 blt = (Fn6)orig_of(e->prim, 5);
    DcRect q = emu_rect(e);
    int dr[4];
    long long t0 = 0, t1 = 0;
    HRESULT r;
    if (!blt) return;
    if (!e->bars) {
        unsigned char fx[100];
        memset(fx, 0, sizeof fx);
        *(unsigned*)fx = 100;                                  /* dwFillColor (offset 80) = 0: black */
        r = blt(e->prim, 0, 0, 0, (void*)0x01000400, fx);      /* DDBLT_WAIT | DDBLT_COLORFILL */
        lg("fmv: bars cleared to black -> %08X", (unsigned)r);
        e->bars = 1;
    }
    dr[0] = q.x; dr[1] = q.y; dr[2] = q.x + q.w; dr[3] = q.y + q.h;
    QueryPerformanceCounter(&t0);
    r = blt(e->prim, dr, e->S, 0, (void*)0x01000000, 0);       /* DDBLT_WAIT */
    QueryPerformanceCounter(&t1);
    e->frames++;
    if (r < 0) e->fails++;
    e->tsum += t1 - t0;
    if (t1 - t0 > e->tmax) e->tmax = t1 - t0;
    if (e->frames <= 5 || (r < 0 && e->fails <= 5))
        lg("fmv: frame %u presented: Blt %ux%u -> %dx%d at %d,%d -> %08X in %u us", e->frames, e->w, e->h, q.w, q.h, q.x, q.y, (unsigned)r, us_of(t1 - t0));
}

static void emu_summary(Emu *e, const char *why) {
    if (e->frames)
        lg("fmv: %s: %u video frames presented, %u failed, %u us on average, %u us at most", why, e->frames, e->fails,
           (unsigned)((double)us_of(e->tsum) / (double)e->frames), us_of(e->tmax));
}

/* ---- IDirectDraw* ---- */

static HRESULT WINAPI dd_QI(void *self, GUID_ *iid, void **out) {
    Fn3 o = (Fn3)orig_of(self, 0);
    HRESULT r;
    int k;
    if (!o) NOORIG("DD::QueryInterface");
    r = o(self, iid, out);
    k = iid ? dc_iid_kind(iid->d1, iid->d2, iid->d3) : 0;
    if (note(F_DD_QI, (unsigned)__builtin_return_address(0), 40)) {
        CALLERS(c); char ob[128];
        obj_str(ob, r >= 0 && out ? *out : 0);
        lg("DD::QueryInterface %08X v%d {%08X-%04X-%04X} (%s%d) -> %08X %s, from %s", (unsigned)self, vt_kind(self),
           iid ? iid->d1 : 0, iid ? iid->d2 : 0, iid ? iid->d3 : 0, k >= 100 ? "surface v" : "ddraw v", k >= 100 ? k - 100 : k,
           (unsigned)r, ob, c);
    }
    if (r >= 0 && out && *out && k) {
        hook_object(*out, k);
        if (k >= 100) surf_note(*out, k);
    }
    return r;
}

static HRESULT WINAPI dd_CreateSurface(void *self, unsigned char *desc, void **out, void *outer) {
    Fn4 o = (Fn4)orig_of(self, 6);
    HRESULT r;
    int sk = dc_surface_kind_for(vt_kind(self));
    if (!o) NOORIG("DD::CreateSurface");
    r = o(self, desc, out, outer);
    if (r >= 0 && out && *out) { hook_object(*out, sk); surf_note(*out, sk); }
    if (r >= 0 && out && *out && desc && (*(unsigned*)(desc + 104) & 0x200)) {   /* DDSCAPS_PRIMARYSURFACE */
        Emu *e = emu_dd(self);
        if (e && !e->prim) { e->prim = *out; emu_make_private(e, self); }
    }
    if (note(F_DD_CREATESURF, (unsigned)__builtin_return_address(0), 200)) {
        CALLERS(c); char ds[160], ss[96];
        desc_str(ds, desc);
        surf_str(ss, r >= 0 && out ? *out : 0);
        lg("DD::CreateSurface %08X v%d [%s] -> %08X %s, from %s", (unsigned)self, vt_kind(self), ds, (unsigned)r, ss, c);
    }
    return r;
}

static HRESULT WINAPI dd_FlipToGDI(void *self) {
    Fn1 o = (Fn1)orig_of(self, 10);
    HRESULT r;
    if (!o) NOORIG("DD::FlipToGDISurface");
    r = o(self);
    if (note(F_DD_FLIPGDI, (unsigned)__builtin_return_address(0), 40)) { CALLERS(c); lg("DD::FlipToGDISurface %08X -> %08X, from %s", (unsigned)self, (unsigned)r, c); }
    return r;
}

static HRESULT WINAPI dd_GetDisplayMode(void *self, unsigned char *desc) {
    Fn2 o = (Fn2)orig_of(self, 12);
    HRESULT r;
    if (!o) NOORIG("DD::GetDisplayMode");
    r = o(self, desc);
    if (r >= 0 && desc) { Emu *e = emu_dd(self); if (e) dc_desc_emulate(desc, e->w, e->h, e->bpp); }
    if (note(F_DD_GETMODE, (unsigned)__builtin_return_address(0), 12)) {
        CALLERS(c); char ds[160];
        desc_str(ds, r >= 0 ? desc : 0);
        lg("DD::GetDisplayMode %08X v%d -> %08X [%s], from %s", (unsigned)self, vt_kind(self), (unsigned)r, ds, c);
    }
    return r;
}

static HRESULT WINAPI dd_Restore(void *self) {
    Fn1 o = (Fn1)orig_of(self, 19);
    HRESULT r;
    if (!o) NOORIG("DD::RestoreDisplayMode");
    r = o(self);
    if (note(F_DD_RESTORE, (unsigned)__builtin_return_address(0), 200)) { CALLERS(c); lg("DD::RestoreDisplayMode %08X -> %08X, from %s", (unsigned)self, (unsigned)r, c); }
    return r;
}

static HRESULT WINAPI dd_SetCoop(void *self, HWND w, DWORD flags) {
    Fn3 o = (Fn3)orig_of(self, 20);
    HRESULT r;
    if (!o) NOORIG("DD::SetCooperativeLevel");
    r = o(self, w, (void*)flags);
    if (note(F_DD_COOP, (unsigned)__builtin_return_address(0), 200)) {
        CALLERS(c);
        lg("DD::SetCooperativeLevel %08X v%d hwnd %08X flags %08X%s%s -> %08X, from %s", (unsigned)self, vt_kind(self), (unsigned)w, flags,
           (flags & 0x10) ? " EXCLUSIVE" : "", (flags & 0x8) ? " NORMAL" : "", (unsigned)r, c);
    }
    return r;
}

static HRESULT WINAPI dd_SetMode3(void *self, DWORD w, DWORD h, DWORD bpp) {
    Fn4 o = (Fn4)orig_of(self, 21);
    HRESULT r;
    if (!o) NOORIG("DD::SetDisplayMode");
    lg("DD::SetDisplayMode %08X v1 %ux%ux%u ...", (unsigned)self, w, h, bpp);
    if (is_rdd(self)) rdd_mode(self, w, h, bpp);
    if (dc_emulate(g_fmv && !is_rdd(self), w, h, g_vw, g_vh)) {
        r = o(self, (void*)g_vw, (void*)g_vh, (void*)bpp);
        if (r >= 0) {
            memset(&g_emu, 0, sizeof g_emu);
            g_emu.dd = self; g_emu.ver = 1; g_emu.w = w; g_emu.h = h; g_emu.bpp = bpp;
            g_lastEmuW = w; g_lastEmuH = h;                         /* the logo screen (6.6) is drawn at this size */
            lg("fmv: %ux%ux%u emulated on %08X; DXWrapper asked for %ux%ux%u -> %08X", w, h, bpp, (unsigned)self, g_vw, g_vh, bpp, (unsigned)r);
            return r;
        }
        lg("fmv: DXWrapper refused %ux%ux%u (%08X): the game's own mode is used", g_vw, g_vh, bpp, (unsigned)r);
    }
    if (g_emu.dd == self) memset(&g_emu, 0, sizeof g_emu);
    r = o(self, (void*)w, (void*)h, (void*)bpp);
    if (note(F_DD_SETMODE, (unsigned)__builtin_return_address(0), 200)) { CALLERS(c); lg("DD::SetDisplayMode %08X v1 %ux%ux%u -> %08X, from %s", (unsigned)self, w, h, bpp, (unsigned)r, c); }
    return r;
}

static HRESULT WINAPI dd_SetMode5(void *self, DWORD w, DWORD h, DWORD bpp, DWORD hz, DWORD fl) {
    Fn6 o = (Fn6)orig_of(self, 21);
    HRESULT r;
    if (!o) NOORIG("DD::SetDisplayMode");
    lg("DD::SetDisplayMode %08X v%d %ux%ux%u %u Hz flags %X ...", (unsigned)self, vt_kind(self), w, h, bpp, hz, fl);
    if (is_rdd(self)) rdd_mode(self, w, h, bpp);
    if (dc_emulate(g_fmv && !is_rdd(self), w, h, g_vw, g_vh)) {
        r = o(self, (void*)g_vw, (void*)g_vh, (void*)bpp, (void*)0, (void*)fl);
        if (r >= 0) {
            memset(&g_emu, 0, sizeof g_emu);
            g_emu.dd = self; g_emu.ver = vt_kind(self); g_emu.w = w; g_emu.h = h; g_emu.bpp = bpp;
            g_lastEmuW = w; g_lastEmuH = h;                         /* the logo screen (6.6) is drawn at this size */
            lg("fmv: %ux%ux%u emulated on %08X; DXWrapper asked for %ux%ux%u -> %08X", w, h, bpp, (unsigned)self, g_vw, g_vh, bpp, (unsigned)r);
            return r;
        }
        lg("fmv: DXWrapper refused %ux%ux%u (%08X): the game's own mode is used", g_vw, g_vh, bpp, (unsigned)r);
    }
    if (g_emu.dd == self) memset(&g_emu, 0, sizeof g_emu);
    r = o(self, (void*)w, (void*)h, (void*)bpp, (void*)hz, (void*)fl);
    if (note(F_DD_SETMODE, (unsigned)__builtin_return_address(0), 200)) {
        CALLERS(c);
        lg("DD::SetDisplayMode %08X v%d %ux%ux%u %u Hz flags %X -> %08X, from %s", (unsigned)self, vt_kind(self), w, h, bpp, hz, fl, (unsigned)r, c);
    }
    return r;
}

/* ---- IDirectDrawSurface* ---- */

static HRESULT WINAPI sf_QI(void *self, GUID_ *iid, void **out) {
    Fn3 o = (Fn3)orig_of(self, 0);
    HRESULT r;
    int k;
    if (!o) NOORIG("Surface::QueryInterface");
    r = o(self, iid, out);
    k = iid ? dc_iid_kind(iid->d1, iid->d2, iid->d3) : 0;
    if (r >= 0 && out && *out && k) { hook_object(*out, k); if (k >= 100) surf_note(*out, k); }
    if (note(F_S_QI, (unsigned)__builtin_return_address(0), 20)) {
        CALLERS(c); char a[96], b[96];
        surf_str(a, self); surf_str(b, r >= 0 && out ? *out : 0);
        lg("Surface::QueryInterface %s {%08X-%04X} -> %08X %s, from %s", a, iid ? iid->d1 : 0, iid ? iid->d2 : 0, (unsigned)r, b, c);
    }
    return r;
}

static HRESULT WINAPI sf_Blt(void *self, int *dr, void *src, int *sr, DWORD fl, void *fx) {
    Fn6 o = (Fn6)orig_of(self, 5);
    HRESULT r;
    if (!o) NOORIG("Surface::Blt");
    r = o(self, dr, src, sr, (void*)fl, fx);
    if (note(F_S_BLT, (unsigned)__builtin_return_address(0), 6)) {
        CALLERS(c); char a[96], b[96], ra[64], rb[64];
        surf_str(a, self); surf_str(b, src); rect_str(ra, dr); rect_str(rb, sr);
        lg("Surface::Blt to %s %s from %s %s flags %08X -> %08X, from %s", a, ra, b, rb, fl, (unsigned)r, c);
    }
    return r;
}

static HRESULT WINAPI sf_BltFast(void *self, DWORD x, DWORD y, void *src, int *sr, DWORD tr) {
    Fn6 o = (Fn6)orig_of(self, 7);
    HRESULT r;
    if (!o) NOORIG("Surface::BltFast");
    r = o(self, (void*)x, (void*)y, src, sr, (void*)tr);
    if (note(F_S_BLTFAST, (unsigned)__builtin_return_address(0), 6)) {
        CALLERS(c); char a[96], b[96], rb[64];
        surf_str(a, self); surf_str(b, src); rect_str(rb, sr);
        lg("Surface::BltFast to %s at %u,%u from %s %s flags %08X -> %08X, from %s", a, x, y, b, rb, tr, (unsigned)r, c);
    }
    return r;
}

static HRESULT WINAPI sf_Flip(void *self, void *target, DWORD fl) {
    Fn3 o = (Fn3)orig_of(self, 11);
    HRESULT r;
    if (!o) NOORIG("Surface::Flip");
    if (g_logoFree && !g_logoHold && !g_logoWinAlive) logo_free();   /* on this thread: logo_flip used the copies here */
    r = g_logoHold ? logo_flip(self, (void*)o, target, fl) : o(self, target, (void*)fl);   /* the logo screen (6.6) */
    if (note(F_S_FLIP, (unsigned)__builtin_return_address(0), 6)) {
        CALLERS(c); char a[96];
        surf_str(a, self);
        lg("Surface::Flip %s flags %08X -> %08X, from %s", a, fl, (unsigned)r, c);
    }
    return r;
}

static HRESULT WINAPI sf_GetAttached(void *self, DWORD *caps, void **out) {
    Fn3 o = (Fn3)orig_of(self, 12);
    HRESULT r;
    int k = vt_kind(self);
    if (!o) NOORIG("Surface::GetAttachedSurface");
    r = o(self, caps, out);
    if (r >= 0 && out && *out) { hook_object(*out, k); surf_note(*out, k); }
    if (r >= 0 && out && *out && g_fmv && g_emu.prim == self && !g_emu.back) g_emu.back = *out;
    if (note(F_S_ATTACHED, (unsigned)__builtin_return_address(0), 20)) {
        CALLERS(c); char a[96], b[96];
        surf_str(a, self); surf_str(b, r >= 0 && out ? *out : 0);
        lg("Surface::GetAttachedSurface %s caps %08X -> %08X %s, from %s", a, caps ? caps[0] : 0, (unsigned)r, b, c);
    }
    return r;
}

static HRESULT WINAPI sf_Lock(void *self, int *rc, unsigned char *desc, DWORD fl, void *ev) {
    Fn5 o = (Fn5)orig_of(self, 25);
    HRESULT r;
    if (!o) NOORIG("Surface::Lock");
    {   Emu *e = emu_prim(self);
        Fn5 os = e ? (Fn5)orig_of(e->S, 25) : 0;
        if (os) {                                                  /* the video writes into our surface */
            r = os(e->S, rc, desc, (void*)fl, ev);
            if (note(F_S_LOCK, (unsigned)__builtin_return_address(0), 3)) {
                CALLERS(c); char ds[160];
                desc_str(ds, r >= 0 ? desc : 0);
                lg("fmv: Lock of the primary redirected to %08X -> %08X [%s], from %s", (unsigned)e->S, (unsigned)r, ds, c);
            }
            return r;
        }
    }
    r = o(self, rc, desc, (void*)fl, ev);
    if (note(F_S_LOCK, (unsigned)__builtin_return_address(0), 6)) {
        CALLERS(c); char a[96], ra[64], ds[160];
        surf_str(a, self); rect_str(ra, rc); desc_str(ds, r >= 0 ? desc : 0);
        lg("Surface::Lock %s %s flags %08X -> %08X [%s], from %s", a, ra, fl, (unsigned)r, ds, c);
    }
    return r;
}

static HRESULT WINAPI sf_Unlock(void *self, void *p) {
    Fn2 o = (Fn2)orig_of(self, 32);
    HRESULT r;
    if (!o) NOORIG("Surface::Unlock");
    {   Emu *e = emu_prim(self);
        Fn2 os = e ? (Fn2)orig_of(e->S, 32) : 0;
        if (os) {
            r = os(e->S, p);
            note(F_S_UNLOCK, (unsigned)__builtin_return_address(0), 0);
            if (r >= 0) emu_present(e);
            return r;
        }
    }
    r = o(self, p);
    if (note(F_S_UNLOCK, (unsigned)__builtin_return_address(0), 6)) {
        CALLERS(c); char a[96];
        surf_str(a, self);
        lg("Surface::Unlock %s -> %08X, from %s", a, (unsigned)r, c);
    }
    return r;
}

static HRESULT WINAPI dd_Release(void *self) {
    Fn1 o = (Fn1)orig_of(self, 2);
    HRESULT r;
    if (!o) return 0;
    r = o(self);
    if (r == 0 && g_emu.dd == self) {                         /* its surfaces went with it */
        emu_summary(&g_emu, "video DirectDraw released");
        lg("fmv: emulated DirectDraw %08X released", (unsigned)self);
        memset(&g_emu, 0, sizeof g_emu);
    }
    return r;
}

static HRESULT WINAPI sf_Release(void *self) {
    Fn1 o = (Fn1)orig_of(self, 2);
    HRESULT r;
    if (!o) return 0;
    r = o(self);
    if (r == 0) {
        if (g_emu.prim == self) {
            Fn1 rs = g_emu.S ? (Fn1)orig_of(g_emu.S, 2) : 0;
            emu_summary(&g_emu, "video primary released");
            if (rs) rs(g_emu.S);
            g_emu.S = 0; g_emu.prim = 0; g_emu.back = 0;
        } else if (g_emu.back == self) g_emu.back = 0;
        EnterCriticalSection(&g_cs);
        { SurfInfo *si = surf_find(self); if (si) si->p = 0; }
        LeaveCriticalSection(&g_cs);
    }
    return r;
}

static HRESULT WINAPI sf_GetDesc(void *self, unsigned char *desc) {
    Fn2 o = (Fn2)orig_of(self, 22);
    HRESULT r;
    Emu *e;
    if (!o) return 0x80004005;
    r = o(self, desc);
    if (r >= 0 && desc && (e = emu_surf(self)) != 0) dc_desc_emulate(desc, e->w, e->h, e->bpp);
    return r;
}

static void *dd_hook_for(int slot, int kind) {
    switch (slot) {
    case 0:  return (void*)dd_QI;
    case 2:  return (void*)dd_Release;
    case 6:  return (void*)dd_CreateSurface;
    case 10: return (void*)dd_FlipToGDI;
    case 12: return (void*)dd_GetDisplayMode;
    case 19: return (void*)dd_Restore;
    case 20: return (void*)dd_SetCoop;
    case 21: return kind == 1 ? (void*)dd_SetMode3 : (void*)dd_SetMode5;
    }
    return 0;
}
static void *sf_hook_for(int slot) {
    switch (slot) {
    case 0:  return (void*)sf_QI;
    case 2:  return (void*)sf_Release;
    case 22: return (void*)sf_GetDesc;
    case 5:  return (void*)sf_Blt;
    case 7:  return (void*)sf_BltFast;
    case 11: return (void*)sf_Flip;
    case 12: return (void*)sf_GetAttached;
    case 25: return (void*)sf_Lock;
    case 32: return (void*)sf_Unlock;
    }
    return 0;
}

/* Patches the hooked slots in obj's vtable (once per vtable; originals kept per vtable). */
static void hook_object(void *obj, int kind) {
    void **vt;
    const int *slots;
    int ns, i, n, bad = 0;
    char nm[96];
    if (!g_active || !obj || !is_readable(obj, 4)) return;
    vt = *(void***)obj;
    if (!is_readable(vt, (kind >= 100 ? 33 : 22) * 4)) { lg("vtable %08X of %08X not readable: not hooked", (unsigned)vt, (unsigned)obj); return; }
    slots = kind >= 100 ? g_sfSlots : g_ddSlots;
    ns = kind >= 100 ? (int)(sizeof g_sfSlots / sizeof *g_sfSlots) : (int)(sizeof g_ddSlots / sizeof *g_ddSlots);
    EnterCriticalSection(&g_cs);
    n = g_nvt;
    for (i = 0; i < n; i++) if (g_vt[i].vt == vt) { LeaveCriticalSection(&g_cs); return; }
    if (n >= MAXVT) { LeaveCriticalSection(&g_cs); return; }
    for (i = 0; i < ns; i++) if (!is_code(vt[slots[i]])) bad = 1;
    if (bad) { LeaveCriticalSection(&g_cs); lg("vtable %08X: an entry is not code, not hooked", (unsigned)vt); return; }
    g_vt[n].vt = vt;
    g_vt[n].kind = kind;
    for (i = 0; i < ns; i++) {
        void *h = kind >= 100 ? sf_hook_for(slots[i]) : dd_hook_for(slots[i], kind);
        void *cur = vt[slots[i]];
        /* an entry that is already one of our hooks (shared function in another table): keep that table's original */
        if (cur == h) {
            int j;
            for (j = 0; j < n; j++) if (g_vt[j].orig[slots[i]] && g_vt[j].vt[slots[i]] == h && g_vt[j].kind == kind) { cur = g_vt[j].orig[slots[i]]; break; }
            if (cur == h) { cur = 0; }
        }
        g_vt[n].orig[slots[i]] = cur;
    }
    g_nvt = n + 1;                       /* published before the entries point at us */
    for (i = 0; i < ns; i++) {
        void *h = kind >= 100 ? sf_hook_for(slots[i]) : dd_hook_for(slots[i], kind);
        if (g_vt[n].orig[slots[i]] && vt[slots[i]] != h) write_ptr(&vt[slots[i]], h);
    }
    LeaveCriticalSection(&g_cs);
    if (!addr_name((unsigned)vt, nm, sizeof nm)) wsprintfA(nm, "%08X", (unsigned)vt);
    lg("hooked vtable %s (%s v%d), first object %08X", nm, kind >= 100 ? "surface" : "ddraw", kind >= 100 ? kind - 100 : kind, (unsigned)obj);
}

/* ============================================ phase 1b: borderless (6.5) */
/* DXWrapper's Direct3D 9 devices: a fullscreen request becomes a windowed device on a borderless
 * window covering the adapter's monitor. Real d3d9.dll objects, hooked in their vtables. */

typedef void *(WINAPI *D3c9Fn)(unsigned);
typedef HRESULT (WINAPI *D3c9ExFn)(unsigned, void**);
typedef HRESULT (WINAPI *CdFn)(void*, unsigned, unsigned, HWND, DWORD, unsigned char*, void**);
typedef HRESULT (WINAPI *CdExFn)(void*, unsigned, unsigned, HWND, DWORD, unsigned char*, void*, void**);
typedef HRESULT (WINAPI *ResetFn)(void*, unsigned char*);
typedef HRESULT (WINAPI *ResetExFn)(void*, unsigned char*, void*);
typedef void *(WINAPI *GamFn)(void*, unsigned);
typedef void *(WINAPI *MfwFn)(HWND, DWORD);
typedef BOOL (WINAPI *GmiFn)(void*, void*);
typedef LONG (WINAPI *GwlFn)(HWND, int);
typedef LONG (WINAPI *Swl2Fn)(HWND, int, LONG);
typedef BOOL (WINAPI *Swp2Fn)(HWND, HWND, int, int, int, int, DWORD);
static D3c9Fn o_d3c9;
static D3c9ExFn o_d3c9ex;
static MfwFn p_mfw;
static GmiFn p_gmi;
static GwlFn p_gwl;
static Swl2Fn p_swl;
static Swp2Fn p_swp;

typedef struct { void **vt; int dev; void *o16, *oex, *o17; } D3Vt;   /* dev: 0 = IDirect3D9, 1 = device (o17: Present) */
#define MAXD3 64
static D3Vt g_d3[MAXD3];
static volatile int g_nd3;
static int g_blDevices, g_blRefused;

static D3Vt *d3_of(void *self) {
    void **vt = *(void***)self;
    int i, n = g_nd3;
    for (i = 0; i < n; i++) if (g_d3[i].vt == vt) return &g_d3[i];
    return 0;
}

static HRESULT WINAPI h_cd(void *self, unsigned ad, unsigned type, HWND focus, DWORD fl, unsigned char *pp, void **out);
static HRESULT WINAPI h_cdex(void *self, unsigned ad, unsigned type, HWND focus, DWORD fl, unsigned char *pp, void *mode, void **out);
static HRESULT WINAPI h_reset(void *self, unsigned char *pp);
static HRESULT WINAPI h_resetex(void *self, unsigned char *pp, void *mode);
static HRESULT WINAPI h_present(void *self, const int *src, const int *dst, HWND w, void *dirty);

/* Patches CreateDevice (+ CreateDeviceEx) of an IDirect3D9, or Reset (+ ResetEx) of a device, once per vtable. */
static void d3_hook(void *obj, int dev, int ex) {
    void **vt;
    D3Vt *v = 0;
    int i, n, exslot = dev ? 132 : 20, added = 0;
    void *h16 = dev ? (void*)h_reset : (void*)h_cd, *hex = dev ? (void*)h_resetex : (void*)h_cdex;
    char nm[96];
    if (!g_active || !obj || !is_readable(obj, 4)) return;
    vt = *(void***)obj;
    if (!is_readable(vt, ((ex ? exslot : 16) + 1) * 4)) { lg("d3d9: vtable %08X not readable: not hooked", (unsigned)vt); return; }
    EnterCriticalSection(&g_cs);
    n = g_nd3;
    for (i = 0; i < n; i++) if (g_d3[i].vt == vt) v = &g_d3[i];
    /* device vtables live on the heap (one per device, 2026-12-04 log): a new device can get the
     * address of a released one's table, with fresh entries; hook it again */
    if (v && v->dev == dev && is_code(vt[16]) && vt[16] != h16) {
        v->o16 = vt[16]; v->oex = 0; v->o17 = 0;
        write_ptr(&vt[16], h16);
        added = 1;
    }
    if (!v && n < MAXD3 && is_code(vt[16]) && vt[16] != h16) {
        g_d3[n].vt = vt; g_d3[n].dev = dev; g_d3[n].o16 = vt[16]; g_d3[n].oex = 0; g_d3[n].o17 = 0;
        v = &g_d3[n];
        g_nd3 = n + 1;                                   /* published before the entry points at us */
        write_ptr(&vt[16], h16);
        added = 1;
    }
    /* the device's Present (slot 17): the picture below native placed in the monitor (2b) */
    if (v && dev && g_fmv && !v->o17 && is_readable(vt, 18 * 4) && is_code(vt[17]) && vt[17] != (void*)h_present) {
        v->o17 = vt[17];
        write_ptr(&vt[17], (void*)h_present);
        added = 1;
    }
    if (v && ex && !v->oex && is_code(vt[exslot]) && vt[exslot] != hex) {
        v->oex = vt[exslot];
        write_ptr(&vt[exslot], hex);
        added = 1;
    }
    LeaveCriticalSection(&g_cs);
    if (!added) return;
    if (!addr_name((unsigned)vt, nm, sizeof nm)) wsprintfA(nm, "%08X", (unsigned)vt);
    lg("d3d9: hooked vtable %s (%s%s), first object %08X", nm, dev ? (v && v->o17 ? "device: Reset, Present" : "device: Reset") : "IDirect3D9: CreateDevice", ex ? (dev ? " + ResetEx" : " + CreateDeviceEx") : "", (unsigned)obj);
}

typedef BOOL (WINAPI *AwrFn)(int*, DWORD, BOOL, DWORD);
typedef BOOL (WINAPI *AwrdFn)(int*, DWORD, BOOL, DWORD, unsigned);
typedef unsigned (WINAPI *GdwFn)(HWND);
typedef unsigned (WINAPI *GdsFn)(void);
static AwrFn p_awr;
static AwrdFn p_awrd;
static GdwFn p_gdw;
static GdsFn p_gds;

/* 2c: the windowed window for a picture of pw x ph on w's monitor (the primary one without a window):
 * wr = the window's rectangle, *cw x *ch its client area. 0 = the monitor is not known. */
static int win_parked(HWND w);
/* ---- [Display] Monitor (LAUNCHER_PLAN E5) ------------------------------------------------------
 * The launcher writes the chosen monitor's device name. Direct3D 9's adapter for it replaces the one
 * DXWrapper asks for at CreateDevice (in every Mode; in exclusive that is all the module does), and
 * windowed places its first window there. Not there (unplugged): nothing changes. */
typedef unsigned (WINAPI *GacFn)(void*);
typedef BOOL (WINAPI *EdmFn)(void*, const void*, BOOL (WINAPI*)(void*, void*, void*, long), long);
static void *g_monH;                                  /* the chosen monitor's handle, once found */
static int mon_name(void *hm, char *dev) {            /* the display device name of a monitor handle */
    struct { DWORD cb; int mon[4]; int work[4]; DWORD fl; char dev[32]; } mi;
    mi.cb = sizeof mi;
    if (!hm || !p_gmi || !p_gmi(hm, &mi)) return 0;
    copyn(dev, mi.dev, 32);
    return 1;
}
static BOOL WINAPI mon_enum_cb(void *hm, void *dc, void *rc, long lp) {
    char d[32];
    (void)dc; (void)rc; (void)lp;
    if (mon_name(hm, d) && dc_mon_eq(d, g_monWant)) { g_monH = hm; return 0; }
    return 1;
}
static void *mon_handle(void) {                       /* the chosen monitor, or 0 */
    if (!g_monWant[0]) return 0;
    if (!g_monH) {
        EdmFn e = (EdmFn)GetProcAddress(GetModuleHandleA("user32.dll"), "EnumDisplayMonitors");
        if (e) e(0, 0, mon_enum_cb, 0);
    }
    return g_monH;
}
/* the adapter on the chosen monitor, or -1 */
static int mon_adapter(void *d3) {
    void **vt = *(void***)d3;
    unsigned n, a;
    char d[32];
    if (!g_monWant[0] || !is_code(vt[4]) || !is_code(vt[15])) return -1;
    n = ((GacFn)vt[4])(d3);
    for (a = 0; a < n && a < 16; a++)
        if (mon_name(((GamFn)vt[15])(d3, a), d) && dc_mon_eq(d, g_monWant)) return (int)a;
    return -1;
}
static int g_monMissLogged;

static void *g_winMon;                                 /* the monitor the window was last on while not minimised */
static int g_winMonFirst;                              /* windowed: the first placement went to the chosen monitor */
static int win_place(HWND w, int pw, int ph, int *wr, int *cw, int *ch) {
    struct { DWORD cb; int mon[4]; int work[4]; DWORD fl; } mi;
    void *hm;
    int fr[4] = { 0, 0, 100, 100 };
    DWORD st = 0x10CA0000u, ex = 0;                   /* the windowed style, visible */
    unsigned dpi = 0;
    if (!p_mfw || !p_gmi) return 0;
    /* minimised (or being restored) the window sits at -32000,-32000, nearest to whichever monitor is
     * leftmost: the window goes back to the monitor it was on (user, 2026-12-04 22:24: restored on the second monitor) */
    if (w && g_winMon && win_parked(w)) hm = g_winMon;
    else if (!g_winMonFirst && mon_handle()) {         /* E5: the first window on the chosen monitor */
        hm = g_monH;
        if (w) { g_winMonFirst = 1; g_winMon = hm; }
    } else {
        hm = p_mfw(w, w ? 2 /* NEAREST */ : 1 /* PRIMARY */);
        if (w && hm) g_winMon = hm;
    }
    mi.cb = sizeof mi;
    if (!hm || !p_gmi(hm, &mi)) return 0;
    if (w && p_gwl) { ex = (DWORD)dc_borderless_exstyle((unsigned)p_gwl(w, -20)); }
    if (p_awrd) dpi = w && p_gdw ? p_gdw(w) : p_gds ? p_gds() : 0;
    if (p_awrd && dpi) p_awrd(fr, st, 0, ex, dpi);
    else if (p_awr) p_awr(fr, st, 0, ex);
    dc_window_place(pw, ph, mi.work, -fr[0], -fr[1], fr[2] - 100, fr[3] - 100, cw, ch, wr);
    return 1;
}
static void win_picture(int *pw, int *ph) {           /* the renderer's size once it asked, else W1's */
    if (g_gw && g_gh) { *pw = (int)g_gw; *ph = (int)g_gh; } else { *pw = g_ww; *ph = g_wh; }
}

/* 2c: where the window belongs: centred in the work area, or where the player last dragged it (same size) */
static volatile int g_userPlaced, g_userX, g_userY;
static int win_want(HWND w, int *rc) {
    int pw, ph, cw, ch;
    win_picture(&pw, &ph);
    if (!win_place(w, pw, ph, rc, &cw, &ch)) return 0;
    if (g_userPlaced) {
        int dx = g_userX - rc[0], dy = g_userY - rc[1];
        rc[0] += dx; rc[2] += dx; rc[1] += dy; rc[3] += dy;
    }
    return 1;
}

/* 2c: DXWrapper's own window procedure moves the window so that its client area sits at the screen's 0,0
 * (seen 2026-12-04 21:59: the game's SetWindowPos at 86,0 came out at -3,-37, title bar off screen, during
 * the videos and the logo). That move is no SetWindowPos call we see, so the game window's procedure is
 * wrapped: after the earlier procedures, WM_WINDOWPOSCHANGING is put back to the window's place, and
 * WM_WINDOWPOSCHANGED checks it (in case a procedure wrapped over ours changes it after us). The player's
 * own drags (WM_ENTERSIZEMOVE .. WM_EXITSIZEMOVE) pass and are remembered; minimising passes. */
typedef LONG (WINAPI *CwpFn)(void*, HWND, unsigned, unsigned, LONG);
typedef BOOL (WINAPI *GwrFn2)(HWND, int*);
typedef BOOL (WINAPI *IsIcFn)(HWND);
static CwpFn p_cwp;
static GwrFn2 p_gwr2;
static IsIcFn p_isic;
static void *g_wpPrev;
static HWND g_wpWin;
static int g_sizing, g_wpBusy;
static unsigned g_wpFixed, g_wpLogged;
static int win_minimised(HWND w) {
    return (p_isic && p_isic(w)) || (p_gwl && (p_gwl(w, -16) & 0x20000000 /* WS_MINIMIZE */));
}
static int win_parked(HWND w) {                       /* minimised, or still at the minimised place while restored */
    int wr[4];
    return win_minimised(w) || (p_gwr2 && p_gwr2(w, wr) && wr[0] <= -32000 && wr[1] <= -32000);
}
static void win_pos_fix(HWND w, unsigned m, int *p) {      /* p = WINDOWPOS: hwnd, after, x, y, cx, cy, flags */
    int rc[4], wr[4];
    if (win_minimised(w) || p[2] <= -32000 || !win_want(w, rc)) return;
    if (m == 0x46) {                                       /* WM_WINDOWPOSCHANGING */
        int ox = p[2], oy = p[3], ocx = p[4], ocy = p[5], ch = 0;
        if (!(p[6] & 0x2 /* NOMOVE */) && (p[2] != rc[0] || p[3] != rc[1])) { p[2] = rc[0]; p[3] = rc[1]; ch = 1; }
        if (!(p[6] & 0x1 /* NOSIZE */) && (p[4] != rc[2] - rc[0] || p[5] != rc[3] - rc[1])) { p[4] = rc[2] - rc[0]; p[5] = rc[3] - rc[1]; ch = 1; }
        if (ch) {
            g_wpFixed++;
            if (++g_wpLogged <= 20) lg("windowed: a move of the game window to %d,%d size %dx%d (flags %04X) put back at (%d,%d)-(%d,%d)",
                                       ox, oy, ocx, ocy, (unsigned)p[6], rc[0], rc[1], rc[2], rc[3]);
        }
    } else if (!g_wpBusy && p_gwr2 && p_swp && p_gwr2(w, wr)
               && (wr[0] != rc[0] || wr[1] != rc[1] || wr[2] != rc[2] || wr[3] != rc[3]) && g_wpFixed < 500) {
        g_wpBusy = 1;                                      /* WM_WINDOWPOSCHANGED: still elsewhere, moved back once */
        g_wpFixed++;
        if (++g_wpLogged <= 20) lg("windowed: the game window ended at (%d,%d)-(%d,%d): moved back to (%d,%d)-(%d,%d)", wr[0], wr[1], wr[2], wr[3], rc[0], rc[1], rc[2], rc[3]);
        p_swp(w, 0, rc[0], rc[1], rc[2] - rc[0], rc[3] - rc[1], 0x0014 /* NOZORDER | NOACTIVATE */);
        g_wpBusy = 0;
    }
}
/* The game hides the Windows pointer for its whole window (it draws its own in the picture), so over the
 * title bar and frame the pointer was invisible (user, 2026-12-04 22:15 run). Over them it is shown (the
 * thread's display count raised to 0, an arrow set), and lowered again by as much once it is back over the
 * picture. Runs on the game's thread (the count is per thread). */
typedef int (WINAPI *ShcFn)(BOOL);
typedef void *(WINAPI *SetcFn)(void*);
typedef void *(WINAPI *LdcFn)(void*, const char*);
static ShcFn p_shc;
static SetcFn p_setc;
static LdcFn p_ldc;
static int g_ptrRaised, g_ptrOver;
static unsigned g_ptrShown;
static int ptr_nonclient(HWND w, unsigned wp, LONG lp) {   /* 1 = handled: the arrow is shown over the frame */
    short ht = (short)(lp & 0xFFFF);
    if ((HWND)wp != w || !p_shc) return 0;
    if (ht == 1 /* HTCLIENT */) {
        while (g_ptrRaised > 0) { p_shc(0); g_ptrRaised--; }
        g_ptrOver = 0;
        return 0;
    }
    if (ht <= 0 || win_minimised(w)) return 0;            /* HTNOWHERE, HTERROR, HTTRANSPARENT */
    {   int c = p_shc(1), n = 1;
        while (c < 0 && n < 256) { c = p_shc(1); n++; }
        if (c > 0) { p_shc(0); n--; }                       /* exactly visible, no more */
        g_ptrRaised += n;
        if (!g_ptrOver) {                                    /* the pointer has come onto the frame */
            g_ptrOver = 1;
            if (++g_ptrShown <= 5) lg("windowed: the Windows pointer shown over the window's frame (hit test %d; display count raised by %d)", (int)ht, n);
        }
    }
    if (p_setc && p_ldc) p_setc(p_ldc(0, (const char*)32512 /* IDC_ARROW */));
    return 1;
}
/* while the player drags the window, DXWrapper's procedure snaps it to the screen's corner (its client at 0,0)
 * (user, 2026-12-04 22:33: the window went wonky while dragged, and the corner was remembered as the player's place):
 * the place Windows proposes for the drag is given back after the earlier procedures */
static unsigned g_dragUndone;
static LONG WINAPI win_proc(HWND w, unsigned m, unsigned wp, LONG lp) {
    LONG r;
    int keep[4], *q = 0;
    if (m == 0x0231 /* WM_ENTERSIZEMOVE */) g_sizing = 1;
    if (m == 0x0020 /* WM_SETCURSOR */ && w == g_wpWin && ptr_nonclient(w, wp, lp)) return 1;
    if (g_sizing && lp && w == g_wpWin) {
        if (m == 0x0046 /* WM_WINDOWPOSCHANGING */) q = (int*)lp + 2;          /* x, y, cx, cy */
        else if (m == 0x0216 /* WM_MOVING */ || m == 0x0214 /* WM_SIZING */) q = (int*)lp;   /* RECT */
        if (q) { keep[0] = q[0]; keep[1] = q[1]; keep[2] = q[2]; keep[3] = q[3]; }
    }
    r = p_cwp(g_wpPrev, w, m, wp, lp);
    if (q && (q[0] != keep[0] || q[1] != keep[1] || q[2] != keep[2] || q[3] != keep[3])) {
        g_dragUndone++;
        if (++g_wpLogged <= 20) lg("windowed: during the player's drag (message %04X) %d,%d,%d,%d was changed to %d,%d,%d,%d by an earlier window procedure: given back",
                                   m, keep[0], keep[1], keep[2], keep[3], q[0], q[1], q[2], q[3]);
        q[0] = keep[0]; q[1] = keep[1]; q[2] = keep[2]; q[3] = keep[3];
    }
    if (m == 0x0232 /* WM_EXITSIZEMOVE */) {
        int wr[4];
        g_sizing = 0;
        if (!win_minimised(w) && p_gwr2 && p_gwr2(w, wr)) {
            g_userX = wr[0]; g_userY = wr[1]; g_userPlaced = 1;
            lg("windowed: the player moved the window to %d,%d: kept there", wr[0], wr[1]);
        }
    } else if ((m == 0x0046 || m == 0x0047) && lp && !g_sizing && w == g_wpWin) win_pos_fix(w, m, (int*)lp);
    return r;
}
static void win_subclass(HWND w) {
    LONG cur;
    if (w == g_wpWin || !p_cwp || !p_gwl || !p_swl) return;  /* once per window: wrapping twice would loop */
    cur = p_gwl(w, -4 /* GWL_WNDPROC */);
    if (!cur) return;
    g_wpPrev = (void*)cur;
    g_wpWin = w;
    p_swl(w, -4, (LONG)win_proc);
    {   char nm[96];
        if (!addr_name((unsigned)cur, nm, sizeof nm)) wsprintfA(nm, "%08X", (unsigned)cur);
        lg("windowed: window procedure of %08X wrapped (the earlier one at %s): its place is kept", (unsigned)w, nm);
    }
}

/* The borderless window: no border or caption, covering the adapter's monitor (or the nearest one). rc = the monitor.
 * Windowed (2c): caption and fixed frame, client area = the picture's size, centred in the work area. rc = the window. */
static void bl_window(void *d3, unsigned adapter, HWND w, int *rc) {
    struct { DWORD cb; int mon[4]; int work[4]; DWORD fl; } mi;
    void *hm = 0;
    rc[0] = rc[1] = rc[2] = rc[3] = 0;
    if (g_mode == 1) {
        int pw, ph, cw, ch;
        win_picture(&pw, &ph);
        if (!w || !p_gwl || !p_swl || !p_swp || !win_place(w, pw, ph, rc, &cw, &ch)) return;
        win_want(w, rc);
        win_subclass(w);
        {   LONG st = p_gwl(w, -16), ex = p_gwl(w, -20);
            LONG nst = (LONG)dc_windowed_style((unsigned)st), nex = (LONG)dc_borderless_exstyle((unsigned)ex);
            if (nst != st) p_swl(w, -16, nst);
            if (nex != ex) p_swl(w, -20, nex);
            p_swp(w, 0 /* HWND_TOP */, rc[0], rc[1], rc[2] - rc[0], rc[3] - rc[1], 0x0020 /* FRAMECHANGED */ | 0x0040 /* SHOWWINDOW */ | 0x0200 /* NOOWNERZORDER */);
        }
        return;
    }
    if (d3 && is_code((*(void***)d3)[15])) hm = ((GamFn)(*(void***)d3)[15])(d3, adapter);
    if (!hm && w && p_mfw) hm = p_mfw(w, 2 /* MONITOR_DEFAULTTONEAREST */);
    mi.cb = sizeof mi;
    if (!hm || !p_gmi || !p_gmi(hm, &mi)) return;
    rc[0] = mi.mon[0]; rc[1] = mi.mon[1]; rc[2] = mi.mon[2]; rc[3] = mi.mon[3];
    if (!w || !p_gwl || !p_swl || !p_swp) return;
    {   LONG st = p_gwl(w, -16), ex = p_gwl(w, -20);
        LONG nst = (LONG)dc_borderless_style((unsigned)st), nex = (LONG)dc_borderless_exstyle((unsigned)ex);
        if (nst != st) p_swl(w, -16, nst);
        if (nex != ex) p_swl(w, -20, nex);
        p_swp(w, 0 /* HWND_TOP */, rc[0], rc[1], rc[2] - rc[0], rc[3] - rc[1], 0x0010 /* NOACTIVATE */ | 0x0020 /* FRAMECHANGED */ | 0x0200 /* NOOWNERZORDER */);
    }
}

static void pp_str(char *out, const unsigned char *pp) {
    wsprintfA(out, "%ux%u format %u, %u back buffer(s), swap %u, window %08X, windowed %d, %u Hz, interval %08X",
              *(unsigned*)pp, *(unsigned*)(pp + 4), *(unsigned*)(pp + 8), *(unsigned*)(pp + 12), *(unsigned*)(pp + 24),
              *(unsigned*)(pp + 28), *(int*)(pp + 32), *(unsigned*)(pp + 48), *(unsigned*)(pp + 52));
}

/* ---- the logo screen after the videos (6.6) ---------------------------------------------------
 * The exe draws its logo with GDI StretchBlt at the video's 640x480: redrawn into the window's 4:3
 * rectangle, and kept in the windowed device's frames until the game draws its first one. */
typedef BOOL (WINAPI *SbFn)(void*, int, int, int, int, void*, int, int, int, int, DWORD);
typedef HWND (WINAPI *WfdFn)(void*);
typedef BOOL (WINAPI *GcrFn)(HWND, int*);
typedef BOOL (WINAPI *PatFn)(void*, int, int, int, int, DWORD);
typedef int (WINAPI *SsbmFn)(void*, int);
typedef BOOL (WINAPI *SboFn)(void*, int, int, void*);
typedef void *(WINAPI *CcdcFn)(void*);
typedef void *(WINAPI *CcbFn)(void*, int, int);
typedef void *(WINAPI *SelFn)(void*, void*);
typedef BOOL (WINAPI *BbFn)(void*, int, int, int, int, void*, int, int, DWORD);
typedef DWORD (WINAPI *GpFn)(void*, int, int);
typedef HRESULT (WINAPI *PresFn)(void*, void*, void*, HWND, void*);
typedef HRESULT (WINAPI *GbbFn)(void*, unsigned, unsigned, unsigned, void**);
typedef HRESULT (WINAPI *SGetDcFn)(void*, void**);
typedef HRESULT (WINAPI *SRelDcFn)(void*, void*);
static SbFn o_exe_sb;                        /* GDI32!StretchBlt (the exe's import) */
static WfdFn p_wfd;
static GcrFn p_gcr;
static PatFn p_pat;
static SsbmFn p_ssbm;
static SboFn p_sbo;
static CcdcFn p_ccdc;
static CcbFn p_ccb;
static SelFn p_sel;
static BbFn p_bb;
static void *g_logoDC;                       /* our copy of the logo bitmap */
static void *g_logoBm, *g_logoBmOld;         /* its bitmap, and the DC's own one */
static int g_logoW, g_logoH;
static HWND g_logoWnd;
static DWORD g_logoT0;
static struct { void *dev; HWND w; } g_blDev[16];   /* devices made windowed, and their window */
static int g_nBlDev;
static int bl_dev_window_known(HWND w) {           /* a window one of the made-windowed devices presents to */
    int i;
    for (i = 0; i < g_nBlDev; i++) if (g_blDev[i].w == w) return 1;
    return 0;
}

/* the logo in the 4:3 rectangle of a cw x ch DC, the rest black, smooth stretching */
static void logo_draw(void *dc, int cw, int ch) {
    DcRect r = dc_fit43(cw, ch);
    p_pat(dc, 0, 0, cw, ch, 0x00000042 /* BLACKNESS */);
    p_ssbm(dc, 4 /* HALFTONE */);
    p_sbo(dc, 0, 0, 0);
    o_exe_sb(dc, r.x, r.y, r.w, r.h, g_logoDC, 0, 0, g_logoW, g_logoH, 0x00CC0020 /* SRCCOPY */);
}

static BOOL WINAPI h_exe_sb(void *dc, int x, int y, int w, int h, void *src, int sx, int sy, int sw, int sh, DWORD rop) {
    int rc[4];
    HWND wnd;
    if (g_fmv && g_lastEmuW && x == 0 && y == 0 && (unsigned)w == g_lastEmuW && (unsigned)h == g_lastEmuH && rop == 0x00CC0020 &&
        sw > 0 && sh > 0 && p_wfd && p_gcr && p_pat && p_ssbm && p_sbo && p_ccdc && p_ccb && p_sel && p_bb &&
        (wnd = p_wfd(dc)) != 0 && p_gcr(wnd, rc) && (rc[2] != w || rc[3] != h)) {
        if (!g_logoDC) {
            void *bm;
            g_logoDC = p_ccdc(dc);
            bm = g_logoDC ? p_ccb(dc, sw, sh) : 0;
            if (bm) { g_logoBm = bm; g_logoBmOld = p_sel(g_logoDC, bm); p_bb(g_logoDC, 0, 0, sw, sh, src, sx, sy, 0x00CC0020); g_logoW = sw; g_logoH = sh; }
            else g_logoDC = 0;
        }
        if (g_logoDC) {
            DcRect r = dc_fit43(rc[2], rc[3]);
            CALLERS(c);
            logo_draw(dc, rc[2], rc[3]);
            g_logoWnd = wnd; g_logoT0 = GetTickCount(); g_logoHold = 1;
            lg("logo: StretchBlt %dx%d -> %dx%d at (0,0) redrawn to %dx%d at (%d,%d) in window %08X (client %dx%d), from %s",
               sw, sh, w, h, r.w, r.h, r.x, r.y, (unsigned)wnd, rc[2], rc[3], c);
            logo_overlay(wnd);
            return 1;
        }
    }
    return o_exe_sb(dc, x, y, w, h, src, sx, sy, sw, sh, rop);
}

/* The overlay: a topmost, click-through, never-activated window over the game window showing the
 * logo (4:3, black bars), so the windowed device's black frames cannot cover it. Released at the
 * renderer's first Flip (sf_Flip), at the latest after 60 s (WM_TIMER). */
typedef LONG (WINAPI *WndProcFn)(HWND, unsigned, unsigned, LONG);
typedef unsigned short (WINAPI *RegClsFn)(const void*);
typedef HWND (WINAPI *CwaFn)(DWORD, const char*, const char*, DWORD, int, int, int, int, HWND, void*, void*, void*);
typedef void *(WINAPI *BpFn)(HWND, void*);
typedef BOOL (WINAPI *EpFn)(HWND, const void*);
typedef BOOL (WINAPI *ShowFn2)(HWND, int);
typedef BOOL (WINAPI *PostFn)(HWND, unsigned, unsigned, LONG);
typedef unsigned (WINAPI *SetTimerFn)(HWND, unsigned, unsigned, void*);
typedef void *(WINAPI *GdcFn)(HWND);
typedef int (WINAPI *RdcFn)(HWND, void*);
typedef void *(WINAPI *GsoFn)(int);
static WndProcFn p_dwp;
static RegClsFn p_regcls;
static CwaFn p_cwa;
static BpFn p_bp;
static EpFn p_ep;
static ShowFn2 p_showasync, p_show2;
static PostFn p_post;
static SetTimerFn p_settimer;
static GdcFn p_getdc;
static RdcFn p_reldc;
static GsoFn p_gso;

static void logo_paint(HWND w, void *dc) {
    int rc[4];
    if (p_gcr(w, rc)) logo_draw(dc, rc[2], rc[3]);
}

static LONG WINAPI logo_wndproc(HWND w, unsigned msg, unsigned wp, LONG lp) {
    if (msg == 0x000F) {                                     /* WM_PAINT */
        unsigned char ps[64];
        void *dc = p_bp(w, ps);
        if (dc) { logo_paint(w, dc); p_ep(w, ps); }
        return 0;
    }
    if (msg == 0x0014) return 1;                             /* WM_ERASEBKGND: painted above */
    if (msg == 0x0084) return -1;                            /* WM_NCHITTEST: HTTRANSPARENT */
    if (msg == 0x0021) return 3;                             /* WM_MOUSEACTIVATE: MA_NOACTIVATE */
    if (msg == 0x0113) { logo_end("60 s without a drawn frame"); return 0; }   /* WM_TIMER */
    if (msg == 0x0082) g_logoWinAlive = 0;                   /* WM_NCDESTROY: it paints no more */
    return p_dwp(w, msg, wp, lp);
}

static void logo_overlay(HWND game) {
    static int registered;
    int wr[4];
    typedef BOOL (WINAPI *C2sFn)(HWND, int*);
    C2sFn c2s = (C2sFn)GetProcAddress(GetModuleHandleA("user32.dll"), "ClientToScreen");
    if (g_logoWin || !p_regcls || !p_cwa || !p_dwp || !p_bp || !p_ep || !p_gcr || !c2s || !p_gcr(game, wr)) return;
    c2s(game, wr); c2s(game, wr + 2);                  /* the client area on the screen (windowed: not the caption) */
    if (!registered) {
        struct { unsigned style; void *proc; int cls, wnd; void *inst, *icon, *cur, *bg; const char *menu, *name; } wc;
        memset(&wc, 0, sizeof wc);
        wc.proc = (void*)logo_wndproc; wc.inst = g_self; wc.bg = p_gso ? p_gso(4 /* BLACK_BRUSH */) : 0; wc.name = "SbmLogoScreen";
        registered = p_regcls(&wc) != 0;
        if (!registered) { lg("logo: overlay window class not registered"); return; }
    }
    g_logoWin = p_cwa(0x00000008 | 0x00000020 | 0x00000080 | 0x08000000,   /* TOPMOST, TRANSPARENT, TOOLWINDOW, NOACTIVATE */
                      "SbmLogoScreen", "", 0x80000000 /* WS_POPUP */, wr[0], wr[1], wr[2] - wr[0], wr[3] - wr[1], 0, 0, g_self, 0);
    if (!g_logoWin) { lg("logo: overlay window not created"); return; }
    g_logoWinAlive = 1;
    p_show2(g_logoWin, 4 /* SW_SHOWNOACTIVATE */);
    {   void *dc = p_getdc(g_logoWin);
        if (dc) { logo_paint(g_logoWin, dc); p_reldc(g_logoWin, dc); }
    }
    if (p_settimer) p_settimer(g_logoWin, 1, 60000, 0);
    lg("logo: overlay %08X over the game window (%d,%d)-(%d,%d), until the renderer's first Flip", (unsigned)g_logoWin, wr[0], wr[1], wr[2], wr[3]);
}

/* keeps the overlay above the game window (DXWrapper changes its z-order when it makes a device) */
static void logo_raise(void) {
    if (g_logoWin && p_swp) p_swp(g_logoWin, (HWND)-1 /* HWND_TOPMOST */, 0, 0, 0, 0, 0x0001 | 0x0002 | 0x0010 /* NOSIZE NOMOVE NOACTIVATE */);
}

static void logo_overlay_close(const char *why) {
    HWND w = g_logoWin;
    if (!w) return;
    g_logoWin = 0;
    if (p_showasync) p_showasync(w, 0 /* SW_HIDE */);
    if (p_post) p_post(w, 0x0010 /* WM_CLOSE: destroyed on its own thread */, 0, 0);
    lg("logo: overlay closed (%s) after %u ms", why, (unsigned)(GetTickCount() - g_logoT0));
}

static int g_logoPipe;                       /* logo frames written into the renderer's back buffer */
static unsigned *g_logoBits;                 /* the logo at the 4:3 rectangle's size, 32-bit, top-down */
static void *g_logoBitsDC, *g_logoBitsBm, *g_logoBitsOld;
static DcRect g_logoRect;
static int g_logoBitsFail;

static void logo_end(const char *why) {
    if (!g_logoHold) return;
    g_logoHold = 0;
    g_logoFree = 1;
    logo_overlay_close(why);
    lg("logo: the game's frames take over (%s): %d logo frame(s) in the game's own picture, %u ms in all", why, g_logoPipe, (unsigned)(GetTickCount() - g_logoT0));
}

/* the logo scaled once (GDI HALFTONE) to the 4:3 rectangle of a W x H back buffer */
static int logo_bits(int W, int H) {
    typedef void *(WINAPI *CdsFn)(void*, const void*, unsigned, void**, void*, DWORD);
    typedef BOOL (WINAPI *GfFn)(void);
    static CdsFn cds;
    static GfFn gf;
    struct { DWORD size; int w, h; unsigned short planes, bits; DWORD comp, img, xp, yp, used, imp; } bi;
    void *dc, *bm, *bits = 0;
    HMODULE g = GetModuleHandleA("gdi32.dll");
    if (g_logoBits) return 1;
    if (g_logoBitsFail) return 0;
    g_logoBitsFail = 1;
    if (!cds) { cds = (CdsFn)GetProcAddress(g, "CreateDIBSection"); gf = (GfFn)GetProcAddress(g, "GdiFlush"); }
    g_logoRect = dc_fit43(W, H);
    if (!cds || !g_logoDC || g_logoRect.w <= 0) return 0;
    memset(&bi, 0, sizeof bi);
    bi.size = 40; bi.w = g_logoRect.w; bi.h = -g_logoRect.h; bi.planes = 1; bi.bits = 32;
    dc = p_ccdc(0);
    bm = dc ? cds(dc, &bi, 0 /* DIB_RGB_COLORS */, &bits, 0, 0) : 0;
    if (!bm || !bits) return 0;
    g_logoBitsDC = dc; g_logoBitsBm = bm; g_logoBitsOld = p_sel(dc, bm);
    p_ssbm(dc, 4 /* HALFTONE */);
    p_sbo(dc, 0, 0, 0);
    o_exe_sb(dc, 0, 0, g_logoRect.w, g_logoRect.h, g_logoDC, 0, 0, g_logoW, g_logoH, 0x00CC0020);
    if (gf) gf();
    g_logoBits = (unsigned*)bits;                /* about 25 MB at 4K: freed when the game's frames take over (logo_free) */
    g_logoBitsFail = 0;
    return 1;
}

/* The logo screen is over and the overlay window is gone: our two copies of the logo are freed. Runs on
 * the renderer's thread (the only one that wrote from them since); the exe draws the logo again if it
 * ever shows the screen again (h_exe_sb makes a new copy). */
static void logo_free(void) {
    typedef BOOL (WINAPI *DelFn)(void*);
    HMODULE g = GetModuleHandleA("gdi32.dll");
    DelFn delobj = (DelFn)GetProcAddress(g, "DeleteObject"), deldc = (DelFn)GetProcAddress(g, "DeleteDC");
    unsigned kb = 0;
    g_logoFree = 0;
    if (!delobj || !deldc) return;
    if (g_logoBitsDC) {
        kb += (unsigned)g_logoRect.w * (unsigned)g_logoRect.h * 4 / 1024;
        g_logoBits = 0;
        p_sel(g_logoBitsDC, g_logoBitsOld); delobj(g_logoBitsBm); deldc(g_logoBitsDC);
        g_logoBitsDC = g_logoBitsBm = g_logoBitsOld = 0;
    }
    g_logoBitsFail = 0;
    if (g_logoDC) {
        kb += (unsigned)g_logoW * (unsigned)g_logoH * 4 / 1024;
        p_sel(g_logoDC, g_logoBmOld); delobj(g_logoBm); deldc(g_logoDC);
        g_logoDC = g_logoBm = g_logoBmOld = 0;
    }
    g_logoPipe = 0;
    lg("logo: our copies of the logo freed (about %u KB)", kb);
}

/* A renderer Flip while the logo is held: the back buffer is sampled (8x8 grid); while it is black, or
 * for the first 6 logo frames, the logo is written into it, so DXWrapper shows it as a game frame.
 * The overlay closes after 3 logo frames (the same picture is under it). */
static HRESULT logo_flip(void *prim, void *o, void *target, DWORD fl) {
    DWORD caps[4] = { 0x4 /* DDSCAPS_BACKBUFFER */, 0, 0, 0 };
    unsigned char d[124];
    void *bb = 0;
    Fn3 ga = (Fn3)orig_of(prim, 12);
    Fn5 lk;
    Fn2 ul;
    HRESULT r;
    int drawn = -1, wrote = 0, i, j, sx = 0, sy = 0;
    unsigned sv = 0;
    if (GetTickCount() - g_logoT0 > 60000) { logo_end("60 s without a drawn frame"); return ((Fn3)o)(prim, target, (void*)fl); }
    if (ga && ga(prim, caps, &bb) >= 0 && bb) {
        lk = (Fn5)orig_of(bb, 25); ul = (Fn2)orig_of(bb, 32);
        memset(d, 0, sizeof d); *(DWORD*)d = 124;
        if (lk && ul && lk(bb, 0, d, (void*)0x1 /* WAIT */, 0) >= 0) {
            unsigned char *p = *(unsigned char**)(d + 36);
            int pitch = *(int*)(d + 16);
            int W = (int)*(unsigned*)(d + 12), H = (int)*(unsigned*)(d + 8);
            unsigned bpp = *(unsigned*)(d + 84);
            if (p && W > 0 && H > 0 && (bpp == 32 || bpp == 16)) {
                drawn = 0;
                for (i = 0; i < 8 && !drawn; i++)
                    for (j = 0; j < 8; j++) {
                        int x = W * (2 * i + 1) / 16, y = H * (2 * j + 1) / 16;
                        unsigned v = bpp == 32 ? *(unsigned*)(p + y * pitch + x * 4) & 0xFFFFFF : *(unsigned short*)(p + y * pitch + x * 2);
                        if (v) { drawn = 1; sx = x; sy = y; sv = v; break; }
                    }
                if (bpp == 32 && (!drawn || g_logoPipe < 6) && logo_bits(W, H)) {
                    DcRect rr = g_logoRect;
                    int y, x;
                    for (y = 0; y < H; y++) {
                        unsigned *row = (unsigned*)(p + y * pitch);
                        if (y < rr.y || y >= rr.y + rr.h) { for (x = 0; x < W; x++) row[x] = 0; continue; }
                        {   const unsigned *src = g_logoBits + (y - rr.y) * rr.w;
                            for (x = 0; x < rr.x; x++) row[x] = 0;
                            for (x = 0; x < rr.w; x++) row[rr.x + x] = src[x];
                            for (x = rr.x + rr.w; x < W; x++) row[x] = 0;
                        }
                    }
                    wrote = 1;
                }
            }
            ul(bb, 0);
        }
        ((Fn1)(*(void***)bb)[2])(bb);
    }
    r = ((Fn3)o)(prim, target, (void*)fl);
    if (wrote) {
        if (!g_logoPipe++) lg("logo: now drawn into the game's own frames (back buffer, %dx%d at %d,%d)", g_logoRect.w, g_logoRect.h, g_logoRect.x, g_logoRect.y);
        if (g_logoPipe == 3) logo_overlay_close("the same logo is in the game's frames under it");
    } else if (drawn) {
        char why[96];
        if (drawn > 0) wsprintfA(why, "first drawn frame, pixel %06X at %d,%d", sv, sx, sy);
        else wsprintfA(why, "the back buffer could not be read");
        logo_end(why);
    }
    return r;
}

static void arm_logo(void) {
    HMODULE g = GetModuleHandleA("gdi32.dll"), u = GetModuleHandleA("user32.dll");
    void *t = g ? (void*)GetProcAddress(g, "StretchBlt") : 0;
    p_wfd = (WfdFn)GetProcAddress(u, "WindowFromDC");
    p_dwp = (WndProcFn)GetProcAddress(u, "DefWindowProcA");
    p_regcls = (RegClsFn)GetProcAddress(u, "RegisterClassA");
    p_cwa = (CwaFn)GetProcAddress(u, "CreateWindowExA");
    p_bp = (BpFn)GetProcAddress(u, "BeginPaint");
    p_ep = (EpFn)GetProcAddress(u, "EndPaint");
    p_show2 = (ShowFn2)GetProcAddress(u, "ShowWindow");
    p_showasync = (ShowFn2)GetProcAddress(u, "ShowWindowAsync");
    p_post = (PostFn)GetProcAddress(u, "PostMessageA");
    p_settimer = (SetTimerFn)GetProcAddress(u, "SetTimer");
    p_getdc = (GdcFn)GetProcAddress(u, "GetDC");
    p_reldc = (RdcFn)GetProcAddress(u, "ReleaseDC");
    if (!p_swp) p_swp = (Swp2Fn)GetProcAddress(u, "SetWindowPos");
    p_gcr = (GcrFn)GetProcAddress(u, "GetClientRect");
    if (g) {
        p_pat = (PatFn)GetProcAddress(g, "PatBlt");
        p_ssbm = (SsbmFn)GetProcAddress(g, "SetStretchBltMode");
        p_sbo = (SboFn)GetProcAddress(g, "SetBrushOrgEx");
        p_ccdc = (CcdcFn)GetProcAddress(g, "CreateCompatibleDC");
        p_ccb = (CcbFn)GetProcAddress(g, "CreateCompatibleBitmap");
        p_sel = (SelFn)GetProcAddress(g, "SelectObject");
        p_bb = (BbFn)GetProcAddress(g, "BitBlt");
        p_gso = (GsoFn)GetProcAddress(g, "GetStockObject");
    }
    o_exe_sb = (SbFn)t;
    lg("exe import GDI32.DLL!StretchBlt (the logo screen): %s", t && iat_patch(GetModuleHandleA(0), "GDI32.DLL", t, (void*)h_exe_sb) ? "hooked" : "not found");
}

/* CreateDevice and CreateDeviceEx: ex = 1 passes mode (dropped when made windowed). */
static HRESULT bl_create(void *self, int ex, unsigned ad, unsigned type, HWND focus, DWORD fl, unsigned char *pp, void *mode, void **out, unsigned ra, unsigned fp) {
    D3Vt *v = d3_of(self);
    void *o = v ? (ex ? v->oex : v->o16) : 0;
    unsigned char keep[56];
    char a[200], cl[300];
    int ch = 0, rc[4] = { 0, 0, 0, 0 };
    unsigned asked;
    HRESULT r;
    if (!o) { lg("d3d9: CreateDevice%s: vtable %08X unknown, cannot call the original", ex ? "Ex" : "", (unsigned)*(void**)self); return 0x80004005; }
    asked = ad;
    if (g_monWant[0] && !(fl & 0x8 /* ADAPTERGROUP_DEVICE */)) {   /* E5: the adapter on [Display] Monitor */
        int m = mon_adapter(self);
        if (m >= 0 && (unsigned)m != ad) { lg("monitor: CreateDevice%s adapter %u -> %d (%s)", ex ? "Ex" : "", ad, m, g_monWant); ad = (unsigned)m; }
        else if (m < 0 && !g_monMissLogged++) lg("monitor: %s is not an adapter's monitor now: adapter %u as asked", g_monWant, ad);
    }
    a[0] = 0;
    if (pp && is_readable(pp, 56)) {
        pp_str(a, pp);
        if (g_fmv && !(fl & 0x8 /* ADAPTERGROUP_DEVICE */)) { memcpy(keep, pp, 56); ch = dc_pp_windowed(pp); }
    }
    if (ch) bl_window(self, ad, *(HWND*)(pp + 28) ? *(HWND*)(pp + 28) : focus, rc);
    r = ex ? ((CdExFn)o)(self, ad, type, focus, fl, pp, ch ? 0 : mode, out) : ((CdFn)o)(self, ad, type, focus, fl, pp, out);
    callers(cl, ra, fp);
    if (ch && r < 0) {
        lg("borderless: CreateDevice%s refused the windowed device (%08X): exclusive fullscreen as before", ex ? "Ex" : "", (unsigned)r);
        memcpy(pp, keep, 56);
        g_blRefused++;
        r = ex ? ((CdExFn)o)(self, ad, type, focus, fl, pp, mode, out) : ((CdFn)o)(self, ad, type, focus, fl, pp, out);
        ch = 0;
    }
    if (r < 0 && ad != asked && pp && is_readable(pp, 56)) {   /* E5: the chosen monitor refused */
        unsigned hz = *(unsigned*)(pp + 48);
        if (!ex && !*(int*)(pp + 32) && hz) {           /* exclusive at a refresh rate only the main monitor has */
            *(unsigned*)(pp + 48) = 0;
            r = ((CdFn)o)(self, ad, type, focus, fl, pp, out);
            lg("monitor: adapter %u refused %u Hz: the monitor's default rate -> %08X", ad, hz, (unsigned)r);
            if (r < 0) *(unsigned*)(pp + 48) = hz;
        }
        if (r < 0) {
            lg("monitor: adapter %u refused the device (%08X): adapter %u as asked", ad, (unsigned)r, asked);
            ad = asked;
            if (ch) bl_window(self, ad, *(HWND*)(pp + 28) ? *(HWND*)(pp + 28) : focus, rc);
            r = ex ? ((CdExFn)o)(self, ad, type, focus, fl, pp, ch ? 0 : mode, out) : ((CdFn)o)(self, ad, type, focus, fl, pp, out);
        }
    }
    if (r >= 0 && out && *out && (g_fmv || g_on)) d3_hook(*out, 1, ex);   /* exclusive without a log: the device is left alone */
    if (ch && r >= 0 && out && *out) {
        HWND dw = *(HWND*)(pp + 28) ? *(HWND*)(pp + 28) : focus;
        int i;
        for (i = 0; i < g_nBlDev && g_blDev[i].dev != *out; i++) ;
        if (i == g_nBlDev && g_nBlDev < 16) g_nBlDev++;
        if (i < 16) { g_blDev[i].dev = *out; g_blDev[i].w = dw; }
        if (g_logoWin && dw == g_logoWnd) {             /* the logo stays above the new device's frames (6.6) */
            logo_raise();
            lg("logo: overlay kept above the new device %08X", (unsigned)*out);
        }
    }
    if (ch) {
        g_blDevices++;
        lg("%s: CreateDevice%s adapter %u [%s]: fullscreen -> windowed %s (%d,%d)-(%d,%d) -> %08X, device %08X, from %s",
           g_mode == 1 ? "windowed" : "borderless", ex ? "Ex" : "", ad, a, g_mode == 1 ? "in a window at" : "on monitor", rc[0], rc[1], rc[2], rc[3], (unsigned)r, out ? (unsigned)*out : 0, cl);
    } else lg("d3d9: CreateDevice%s adapter %u type %u flags %08X [%s] -> %08X, from %s", ex ? "Ex" : "", ad, type, (unsigned)fl, a, (unsigned)r, cl);
    return r;
}

static HRESULT WINAPI h_cd(void *self, unsigned ad, unsigned type, HWND focus, DWORD fl, unsigned char *pp, void **out) {
    return bl_create(self, 0, ad, type, focus, fl, pp, 0, out, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0));
}
static HRESULT WINAPI h_cdex(void *self, unsigned ad, unsigned type, HWND focus, DWORD fl, unsigned char *pp, void *mode, void **out) {
    return bl_create(self, 1, ad, type, focus, fl, pp, mode, out, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0));
}

static HRESULT bl_reset(void *self, int ex, unsigned char *pp, void *mode, unsigned ra, unsigned fp) {
    D3Vt *v = d3_of(self);
    void *o = v ? (ex ? v->oex : v->o16) : 0;
    unsigned char keep[56];
    char a[200], cl[300];
    int ch = 0, rc[4] = { 0, 0, 0, 0 };
    HRESULT r;
    if (!o) { lg("d3d9: Reset%s: vtable %08X unknown, cannot call the original", ex ? "Ex" : "", (unsigned)*(void**)self); return 0x80004005; }
    a[0] = 0;
    if (pp && is_readable(pp, 56)) {
        pp_str(a, pp);
        if (g_fmv) { memcpy(keep, pp, 56); ch = dc_pp_windowed(pp); }
    }
    if (ch) bl_window(0, 0, *(HWND*)(pp + 28), rc);
    r = ex ? ((ResetExFn)o)(self, pp, ch ? 0 : mode) : ((ResetFn)o)(self, pp);
    callers(cl, ra, fp);
    if (ch && r < 0) {
        lg("borderless: Reset%s refused the windowed device (%08X): exclusive fullscreen as before", ex ? "Ex" : "", (unsigned)r);
        memcpy(pp, keep, 56);
        g_blRefused++;
        r = ex ? ((ResetExFn)o)(self, pp, mode) : ((ResetFn)o)(self, pp);
        ch = 0;
    }
    if (ch) lg("%s: Reset%s of %08X [%s]: fullscreen -> windowed %s (%d,%d)-(%d,%d) -> %08X, from %s",
               g_mode == 1 ? "windowed" : "borderless", ex ? "Ex" : "", (unsigned)self, a, g_mode == 1 ? "in a window at" : "on monitor", rc[0], rc[1], rc[2], rc[3], (unsigned)r, cl);
    else lg("d3d9: Reset%s of %08X [%s] -> %08X, from %s", ex ? "Ex" : "", (unsigned)self, a, (unsigned)r, cl);
    return r;
}

static HRESULT WINAPI h_reset(void *self, unsigned char *pp) {
    return bl_reset(self, 0, pp, 0, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0));
}
static HRESULT WINAPI h_resetex(void *self, unsigned char *pp, void *mode) {
    return bl_reset(self, 1, pp, mode, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0));
}

/* ---- 2b: the device's Present below native ----
 * The back buffer has the launcher's size, the window covers the monitor. Same aspect: Direct3D 9
 * stretches the back buffer over the whole client area by itself. Another aspect (W2): the largest
 * rectangle of the picture's aspect, centred, and the bars painted black with GDI. */
static int g_presQ[4] = { -1, -1, -1, -1 };
static unsigned g_presCount;

static HWND bl_dev_window(void *dev) {
    int i;
    for (i = 0; i < g_nBlDev; i++) if (g_blDev[i].dev == dev) return g_blDev[i].w;
    return 0;
}

static void pres_bars(HWND w, int cw, int ch, DcRect q) {
    void *dc;
    if (!p_getdc || !p_reldc || !p_pat || !(dc = p_getdc(w))) return;
    if (q.x > 0) p_pat(dc, 0, 0, q.x, ch, 0x00000042 /* BLACKNESS */);
    if (q.x + q.w < cw) p_pat(dc, q.x + q.w, 0, cw - (q.x + q.w), ch, 0x00000042);
    if (q.y > 0) p_pat(dc, q.x, 0, q.w, q.y, 0x00000042);
    if (q.y + q.h < ch) p_pat(dc, q.x, q.y + q.h, q.w, ch - (q.y + q.h), 0x00000042);
    p_reldc(w, dc);
}

static HRESULT WINAPI h_present(void *self, const int *src, const int *dst, HWND w, void *dirty) {
    D3Vt *v = d3_of(self);
    PresFn o = v ? (PresFn)v->o17 : 0;
    HWND win;
    int cr[4];
    if (!o) { lg("d3d9: Present: vtable %08X unknown, cannot call the original", (unsigned)*(void**)self); return 0x80004005; }
    g_presCount++;
    if (g_below && !dst && g_gw && g_gh && p_gcr && (win = w ? w : bl_dev_window(self)) != 0 && p_gcr(win, cr) && cr[2] > 0 && cr[3] > 0) {
        DcRect q = dc_fit_aspect(cr[2], cr[3], (int)g_gw, (int)g_gh);
        int d[4];
        d[0] = q.x; d[1] = q.y; d[2] = q.x + q.w; d[3] = q.y + q.h;
        if (d[0] != g_presQ[0] || d[1] != g_presQ[1] || d[2] != g_presQ[2] || d[3] != g_presQ[3]) {
            g_presQ[0] = d[0]; g_presQ[1] = d[1]; g_presQ[2] = d[2]; g_presQ[3] = d[3];
            if (q.w == cr[2] && q.h == cr[3])
                lg("below native: device %08X presents its %ux%u picture over the whole %dx%d window (same aspect, stretched by Direct3D 9), present %u",
                   (unsigned)self, g_gw, g_gh, cr[2], cr[3], g_presCount);
            else
                lg("below native: device %08X presents its %ux%u picture into (%d,%d)-(%d,%d) of the %dx%d window, black bars, present %u",
                   (unsigned)self, g_gw, g_gh, d[0], d[1], d[2], d[3], cr[2], cr[3], g_presCount);
        }
        if (q.w != cr[2] || q.h != cr[3]) {
            pres_bars(win, cr[2], cr[3], q);
            return o(self, (void*)src, d, w, dirty);
        }
    }
    return o(self, (void*)src, (void*)dst, w, dirty);
}

static void *WINAPI h_d3c9(unsigned sdk) {
    void *r = o_d3c9(sdk);
    if (r) d3_hook(r, 0, 0);
    return r;
}
static HRESULT WINAPI h_d3c9ex(unsigned sdk, void **out) {
    HRESULT r = o_d3c9ex(sdk, out);
    if (r >= 0 && out && *out) d3_hook(*out, 0, 1);
    return r;
}

static void arm_borderless(void) {
    HMODULE u = GetModuleHandleA("user32.dll");
    p_mfw = (MfwFn)GetProcAddress(u, "MonitorFromWindow");
    p_gmi = (GmiFn)GetProcAddress(u, "GetMonitorInfoA");
    p_gwl = (GwlFn)GetProcAddress(u, "GetWindowLongA");
    p_swl = (Swl2Fn)GetProcAddress(u, "SetWindowLongA");
    p_swp = (Swp2Fn)GetProcAddress(u, "SetWindowPos");
    p_awr = (AwrFn)GetProcAddress(u, "AdjustWindowRectEx");
    p_awrd = (AwrdFn)GetProcAddress(u, "AdjustWindowRectExForDpi");
    p_gdw = (GdwFn)GetProcAddress(u, "GetDpiForWindow");
    p_gds = (GdsFn)GetProcAddress(u, "GetDpiForSystem");
    p_cwp = (CwpFn)GetProcAddress(u, "CallWindowProcA");
    p_gwr2 = (GwrFn2)GetProcAddress(u, "GetWindowRect");
    p_isic = (IsIcFn)GetProcAddress(u, "IsIconic");
    p_shc = (ShcFn)GetProcAddress(u, "ShowCursor");
    p_setc = (SetcFn)GetProcAddress(u, "SetCursor");
    p_ldc = (LdcFn)GetProcAddress(u, "LoadCursorA");
    if (!GetModuleHandleA("d3d9.dll")) { lg("borderless: d3d9.dll not loaded at start-up: not hooked (exclusive fullscreen as before)"); return; }
    hotpatch("d3d9.dll", "Direct3DCreate9", (void*)h_d3c9, (void**)&o_d3c9);
    hotpatch("d3d9.dll", "Direct3DCreate9Ex", (void*)h_d3c9ex, (void**)&o_d3c9ex);
}

/* ====================================================== DirectDraw creation */

typedef HRESULT (WINAPI *DdCreate)(GUID_*, void**, void*);
typedef HRESULT (WINAPI *DdCreateEx)(GUID_*, void**, GUID_*, void*);
static DdCreate   o_exe_ddc, o_pd_ddc;
static DdCreateEx o_pd_ddcex, o_rd_ddcex;

static void guid_str(char *out, GUID_ *g) {
    if ((unsigned)g < 0x10000) wsprintfA(out, "%u", (unsigned)g);
    else wsprintfA(out, "{%08X-%04X}", g->d1, g->d2);
}

static void create_logged(int fn, const char *side, GUID_ *g, void **out, HRESULT r, unsigned ra, unsigned fp, int ver) {
    char c[300], gs[48], ob[128];
    if (out && r >= 0 && *out) hook_object(*out, ver);
    if (!g_on) return;
    note(fn, ra, 0);
    callers(c, ra, fp);
    guid_str(gs, g);
    obj_str(ob, r >= 0 && out ? *out : 0);
    lg("%s guid %s -> %08X %s, from %s (%u ms after start-up)", side, gs, (unsigned)r, ob, c, GetTickCount() - g_t0);
}

static HRESULT WINAPI h_exe_ddc(GUID_ *g, void **out, void *outer) {
    HRESULT r = o_exe_ddc(g, out, outer);
    create_logged(F_DDC_EXE, "DirectDrawCreate (exe -> patch.dll)", g, out, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0), 1);
    return r;
}
static HRESULT WINAPI h_pd_ddc(GUID_ *g, void **out, void *outer) {
    HRESULT r = o_pd_ddc(g, out, outer);
    create_logged(F_DDC_PD, "DirectDrawCreate (patch.dll -> ddraw)", g, out, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0), 1);
    return r;
}
static HRESULT WINAPI h_pd_ddcex(GUID_ *g, void **out, GUID_ *iid, void *outer) {
    HRESULT r = o_pd_ddcex(g, out, iid, outer);
    create_logged(F_DDCEX_PD, "DirectDrawCreateEx (patch.dll -> ddraw)", g, out, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0), 7);
    return r;
}
static HRESULT WINAPI h_rd_ddcex(GUID_ *g, void **out, GUID_ *iid, void *outer) {
    HRESULT r = o_rd_ddcex(g, out, iid, outer);
    if (r >= 0 && out && *out) add_rdd(*out);
    create_logged(F_DDCEX_RD, "DirectDrawCreateEx (renderer -> patch.dll)", g, out, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0), 7);
    return r;
}

static const char *const g_renderers[] = { "D3d7Lib_orig.dll", "D3d7Lib.dll", "D3d6Lib.dll", "D3d6Lib_orig.dll" };

static HMODULE g_armed[4];

static void arm_renderers(void) {
    HMODULE pd = GetModuleHandleA("patch.dll");
    void *t = pd ? (void*)GetProcAddress(pd, "DirectDrawCreateEx") : 0;
    unsigned i;
    if (!t) return;
    if (!o_rd_ddcex) o_rd_ddcex = (DdCreateEx)t;
    for (i = 0; i < sizeof g_renderers / sizeof *g_renderers; i++) {
        HMODULE m = GetModuleHandleA(g_renderers[i]);
        if (m && m != g_armed[i] && iat_patch(m, "PATCH.dll", t, (void*)h_rd_ddcex)) {
            g_armed[i] = m;
            lg("renderer %s: import PATCH.dll!DirectDrawCreateEx hooked", g_renderers[i]);
        }
    }
}

typedef HMODULE (WINAPI *LoadLibA)(const char*);
static LoadLibA o_exe_loadlib;

static HMODULE WINAPI h_exe_loadlib(const char *name) {
    HMODULE m = o_exe_loadlib(name);
    if (name && note(F_LOADLIB, (unsigned)__builtin_return_address(0), 100)) {
        char nm[64];
        copyn(nm, basename_of(name), sizeof nm);
        lg("LoadLibraryA (exe) %s -> %08X (%u ms after start-up)", nm, (unsigned)m, GetTickCount() - g_t0);
    }
    arm_renderers();
    return m;
}

/* ======================================================== user32 hooks */

static void hwnd_str(char *out, HWND w) {
    char cls[48];
    DWORD pid = 0;
    if (!w) { wsprintfA(out, "0"); return; }
    GetWindowThreadProcessId(w, &pid);
    cls[0] = 0;
    if (pid == GetCurrentProcessId()) GetClassNameA(w, cls, sizeof cls);   /* only our own windows' class names */
    wsprintfA(out, "%08X%s%s%s", (unsigned)w, cls[0] ? " [" : "", cls, cls[0] ? "]" : "");
}

static void wide_to(char *d, const unsigned short *s, int max) {
    int i = 0;
    if ((unsigned)s < 0x10000) { wsprintfA(d, "atom %u", (unsigned)s); return; }
    for (; i < max - 1 && s[i]; i++) d[i] = s[i] < 128 ? (char)s[i] : '?';
    d[i] = 0;
}
static void narrow_to(char *d, const char *s, int max) {
    if ((unsigned)s < 0x10000) { wsprintfA(d, "atom %u", (unsigned)s); return; }
    copyn(d, s, max);
}

typedef HWND (WINAPI *CwFn)(DWORD, const void*, const void*, DWORD, int, int, int, int, HWND, void*, void*, void*);
static CwFn o_cwa, o_cww;

static void cw_log(int fn, const char *name, int wide, DWORD ex, const void *cls, const void *title, DWORD st, int x, int y, int w, int h, HWND parent, HWND r, unsigned ra, unsigned fp) {
    char c[300], cs[48], ts[48];
    if (!note(fn, ra, 60)) return;
    callers(c, ra, fp);
    if (wide) { wide_to(cs, cls, sizeof cs); wide_to(ts, title, sizeof ts); }
    else      { narrow_to(cs, cls, sizeof cs); narrow_to(ts, title, sizeof ts); }
    if (!title) ts[0] = 0;
    lg("%s class '%s' title '%s' style %08X ex %08X at %d,%d size %dx%d parent %08X -> %08X, from %s",
       name, cs, ts, st, ex, x, y, w, h, (unsigned)parent, (unsigned)r, c);
}

static HWND WINAPI h_cwa(DWORD ex, const char *cls, const char *title, DWORD st, int x, int y, int w, int h, HWND p, void *m, void *i, void *prm) {
    HWND r = o_cwa(ex, cls, title, st, x, y, w, h, p, m, i, prm);
    cw_log(F_CWA, "CreateWindowExA", 0, ex, cls, title, st, x, y, w, h, p, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0));
    return r;
}
static HWND WINAPI h_cww(DWORD ex, const unsigned short *cls, const unsigned short *title, DWORD st, int x, int y, int w, int h, HWND p, void *m, void *i, void *prm) {
    HWND r = o_cww(ex, cls, title, st, x, y, w, h, p, m, i, prm);
    cw_log(F_CWW, "CreateWindowExW", 1, ex, cls, title, st, x, y, w, h, p, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0));
    return r;
}

typedef BOOL (WINAPI *DestroyFn)(HWND);
static DestroyFn o_destroy;
static BOOL WINAPI h_destroy(HWND w) {
    char ws[80];
    BOOL r;
    hwnd_str(ws, w);                               /* before it is gone */
    r = o_destroy(w);
    if (note(F_DESTROY, (unsigned)__builtin_return_address(0), 60)) { CALLERS(c); lg("DestroyWindow %s -> %d, from %s", ws, r, c); }
    return r;
}

typedef BOOL (WINAPI *ShowFn)(HWND, int);
static ShowFn o_show, o_showasync;
static BOOL WINAPI h_show(HWND w, int cmd) {
    BOOL r = o_show(w, cmd);
    if (note(F_SHOW, (unsigned)__builtin_return_address(0), 60)) { CALLERS(c); char ws[80]; hwnd_str(ws, w); lg("ShowWindow %s cmd %d -> %d, from %s", ws, cmd, r, c); }
    return r;
}
static BOOL WINAPI h_showasync(HWND w, int cmd) {
    BOOL r = o_showasync(w, cmd);
    if (note(F_SHOWASYNC, (unsigned)__builtin_return_address(0), 60)) { CALLERS(c); char ws[80]; hwnd_str(ws, w); lg("ShowWindowAsync %s cmd %d -> %d, from %s", ws, cmd, r, c); }
    return r;
}

/* 2b: below native the game's (borderless) window stays over its whole monitor, whatever DXWrapper
 * or the game ask for. rc = the monitor; 1 = the request differs from it.
 * 2c windowed: a size other than the window's is replaced by the window's place (centred); a call with
 * the window's own size passes, so the player can move it. */
static unsigned g_winFixed;
static int below_fix(HWND w, int x, int y, int cx, int cy, int *rc) {
    struct { DWORD cb; int mon[4]; int work[4]; DWORD fl; } mi;
    void *hm;
    if (g_mode == 1) {
        int pw, ph, ccw, cch;
        if (!w || !bl_dev_window_known(w)) return 0;
        win_picture(&pw, &ph);
        if (!win_place(w, pw, ph, rc, &ccw, &cch) || !win_want(w, rc)) return 0;
        return cx != rc[2] - rc[0] || cy != rc[3] - rc[1];
    }
    if (!w || !bl_dev_window_known(w) || !p_mfw || !p_gmi) return 0;
    /* E5: with [Display] Monitor the borderless window stays over that monitor at any size (the exe moves
     * it to (0,0) at the main monitor's size for its logo, 2026-12-13); else only below native, over its own */
    if (g_fmv && g_mode == 0 && mon_handle()) hm = g_monH;
    else if (g_below) hm = p_mfw(w, 2 /* MONITOR_DEFAULTTONEAREST */);
    else return 0;
    mi.cb = sizeof mi;
    if (!hm || !p_gmi(hm, &mi)) return 0;
    rc[0] = mi.mon[0]; rc[1] = mi.mon[1]; rc[2] = mi.mon[2]; rc[3] = mi.mon[3];
    return x != rc[0] || y != rc[1] || cx != rc[2] - rc[0] || cy != rc[3] - rc[1];
}
static void below_fix_log(const char *name, HWND w, int x, int y, int cx, int cy, const int *rc, unsigned ra, unsigned fp) {
    char c[300], ws[80];
    if (++g_winFixed > 30) return;
    callers(c, ra, fp);
    hwnd_str(ws, w);
    if (g_mode == 1) lg("windowed: %s %s at %d,%d size %dx%d kept at the window's place (%d,%d)-(%d,%d), from %s", name, ws, x, y, cx, cy, rc[0], rc[1], rc[2], rc[3], c);
    else lg("%s: %s %s at %d,%d size %dx%d kept over the monitor (%d,%d)-(%d,%d), from %s", g_below ? "below native" : "monitor", name, ws, x, y, cx, cy, rc[0], rc[1], rc[2], rc[3], c);
}

typedef BOOL (WINAPI *SwpFn)(HWND, HWND, int, int, int, int, DWORD);
static SwpFn o_swp;
static BOOL WINAPI h_swp(HWND w, HWND after, int x, int y, int cx, int cy, DWORD fl) {
    BOOL r;
    int rc[4];
    if (!(fl & 0x1 /* NOSIZE */) && below_fix(w, x, y, cx, cy, rc)) {
        below_fix_log("SetWindowPos", w, x, y, cx, cy, rc, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0));
        x = rc[0]; y = rc[1]; cx = rc[2] - rc[0]; cy = rc[3] - rc[1];
        fl &= ~0x2u;                                     /* NOMOVE off: the position comes with the size */
    }
    r = o_swp(w, after, x, y, cx, cy, fl);
    if (note(F_SWP, (unsigned)__builtin_return_address(0), 60)) {
        CALLERS(c); char ws[80];
        hwnd_str(ws, w);
        lg("SetWindowPos %s after %08X at %d,%d size %dx%d flags %04X -> %d, from %s", ws, (unsigned)after, x, y, cx, cy, fl, r, c);
    }
    return r;
}

typedef BOOL (WINAPI *MoveFn)(HWND, int, int, int, int, BOOL);
static MoveFn o_move;
static BOOL WINAPI h_move(HWND w, int x, int y, int cx, int cy, BOOL rp) {
    BOOL r;
    int rc[4];
    if (below_fix(w, x, y, cx, cy, rc)) {
        below_fix_log("MoveWindow", w, x, y, cx, cy, rc, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0));
        x = rc[0]; y = rc[1]; cx = rc[2] - rc[0]; cy = rc[3] - rc[1];
    }
    r = o_move(w, x, y, cx, cy, rp);
    if (note(F_MOVE, (unsigned)__builtin_return_address(0), 60)) { CALLERS(c); char ws[80]; hwnd_str(ws, w); lg("MoveWindow %s at %d,%d size %dx%d -> %d, from %s", ws, x, y, cx, cy, r, c); }
    return r;
}

typedef LONG (WINAPI *SwlFn)(HWND, int, LONG);
static SwlFn o_swla, o_swlw;
static const char *gwl_name(int i) {
    switch (i) { case -16: return "STYLE"; case -20: return "EXSTYLE"; case -4: return "WNDPROC"; case -21: return "USERDATA"; case -12: return "ID"; case -6: return "HINSTANCE"; }
    return "?";
}
static void swl_log(int fn, const char *name, HWND w, int i, LONG v, LONG r, unsigned ra, unsigned fp) {
    char c[300], ws[80], vs[96];
    if (!note(fn, ra, 60)) return;
    callers(c, ra, fp);
    hwnd_str(ws, w);
    if (i == -4) { if (!addr_name((unsigned)v, vs, sizeof vs)) wsprintfA(vs, "%08X", (unsigned)v); }
    else wsprintfA(vs, "%08X", (unsigned)v);
    lg("%s %s %s = %s (was %08X), from %s", name, ws, gwl_name(i), vs, (unsigned)r, c);
}
/* 2c: the game window keeps its windowed style (the exe sets WS_POPUP when it shows the logo) */
static unsigned g_styleKept;
static LONG style_keep(HWND w, int i, LONG v, unsigned ra, unsigned fp) {
    LONG nv;
    if (g_mode != 1 || i != -16 || !bl_dev_window_known(w)) return v;
    nv = (LONG)dc_windowed_style((unsigned)v);
    if (nv != v && ++g_styleKept <= 20) { char c[300], ws[80]; callers(c, ra, fp); hwnd_str(ws, w); lg("windowed: SetWindowLong %s STYLE %08X kept windowed as %08X, from %s", ws, (unsigned)v, (unsigned)nv, c); }
    return nv;
}
static LONG WINAPI h_swla(HWND w, int i, LONG v) { LONG r; v = style_keep(w, i, v, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0)); r = o_swla(w, i, v); swl_log(F_SWLA, "SetWindowLongA", w, i, v, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0)); return r; }
static LONG WINAPI h_swlw(HWND w, int i, LONG v) { LONG r; v = style_keep(w, i, v, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0)); r = o_swlw(w, i, v); swl_log(F_SWLW, "SetWindowLongW", w, i, v, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0)); return r; }

typedef BOOL (WINAPI *SwplFn)(HWND, const void*);
static SwplFn o_swpl;
static BOOL WINAPI h_swpl(HWND w, const void *wp) {
    BOOL r;
    int fixed[11], rc[4];
    const int *q = (const int*)wp;
    if (q && is_readable(q, 44) && below_fix(w, q[7], q[8], q[9] - q[7], q[10] - q[8], rc)) {   /* rcNormalPosition */
        below_fix_log("SetWindowPlacement", w, q[7], q[8], q[9] - q[7], q[10] - q[8], rc, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0));
        memcpy(fixed, q, 44);
        fixed[7] = rc[0]; fixed[8] = rc[1]; fixed[9] = rc[2]; fixed[10] = rc[3];
        wp = fixed;
    }
    r = o_swpl(w, wp);
    if (note(F_SWPL, (unsigned)__builtin_return_address(0), 60)) {
        CALLERS(c); char ws[80];
        const int *p = (const int*)wp;
        hwnd_str(ws, w);
        if (p) lg("SetWindowPlacement %s show %d normal (%d,%d)-(%d,%d) -> %d, from %s", ws, p[2], p[7], p[8], p[9], p[10], r, c);
        else lg("SetWindowPlacement %s null -> %d, from %s", ws, r, c);
    }
    return r;
}

typedef LONG (WINAPI *CdsFn)(void*, DWORD);
typedef LONG (WINAPI *CdsExFn)(const void*, void*, HWND, DWORD, void*);
static CdsFn o_cdsa, o_cdsw;
static CdsExFn o_cdsexa, o_cdsexw;

static void cds_log(int fn, const char *name, const unsigned char *dm, int wide, DWORD fl, LONG r, unsigned ra, unsigned fp) {
    char c[300];
    DcMode m;
    unsigned fields;
    note(fn, ra, 0);                                   /* every call is logged: rare and the key question */
    callers(c, ra, fp);
    if (!dm) { lg("%s null (back to the registry mode) flags %X -> %d, from %s", name, fl, (int)r, c); return; }
    dc_devmode(dm, wide, &m, &fields);
    lg("%s %ux%ux%u %u Hz (fields %08X) flags %X -> %d, from %s", name, m.w, m.h, m.bpp, m.hz, fields, fl, (int)r, c);
}
/* 2b: a display change of another size is answered "done" (DISP_CHANGE_SUCCESSFUL) without changing the monitor.
 * E5 (2026-12-13): with [Display] Monitor set every sized change is held in borderless and windowed: DXWrapper asks
 * for the chosen monitor's size while its window is still on the main monitor, and the change landed there.
 * dev: the device name an Ex call was given (A or W), for the log */
static int cds_held(const char *name, const unsigned char *dm, int wide, DWORD fl, unsigned ra, unsigned fp, const void *dev) {
    DcMode m;
    unsigned f = 0;
    char c[300], dn[40];
    int mon;
    memset(&m, 0, sizeof m);
    if (dm) dc_devmode(dm, wide, &m, &f);
    mon = g_fmv && g_monWant[0] && dm && (f & 0x00180000u) == 0x00180000u && m.w && m.h;
    if (!mon && !dc_cds_hold(g_fmv, dm != 0, f, m.w, m.h, g_tw, g_th)) return 0;
    g_cdsHeld++;
    callers(c, ra, fp);
    dn[0] = 0;
    if (dev) { int i; for (i = 0; i < 39; i++) { unsigned ch = wide ? ((const unsigned short*)dev)[i] : ((const unsigned char*)dev)[i]; if (!ch) break; dn[i] = ch < 128 ? (char)ch : '?'; dn[i + 1] = 0; } }
    lg("%s %s %ux%ux%u %u Hz flags %X held: answered done, the monitor stays %ux%u%s, from %s", name, dn[0] ? dn : "(no device: the main monitor)", m.w, m.h, m.bpp, m.hz, fl, g_tw, g_th,
       mon ? " ([Display] Monitor: no display change in this mode)" : "", c);
    return 1;
}
static LONG WINAPI h_cdsa(void *dm, DWORD fl) { LONG r; if (cds_held("ChangeDisplaySettingsA", dm, 0, fl, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0), 0)) return 0; lg("ChangeDisplaySettingsA ..."); r = o_cdsa(dm, fl); cds_log(F_CDSA, "ChangeDisplaySettingsA", dm, 0, fl, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0)); return r; }
static LONG WINAPI h_cdsw(void *dm, DWORD fl) { LONG r; if (cds_held("ChangeDisplaySettingsW", dm, 1, fl, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0), 0)) return 0; lg("ChangeDisplaySettingsW ..."); r = o_cdsw(dm, fl); cds_log(F_CDSW, "ChangeDisplaySettingsW", dm, 1, fl, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0)); return r; }
static LONG WINAPI h_cdsexa(const void *dev, void *dm, HWND w, DWORD fl, void *lp) { LONG r; if (cds_held("ChangeDisplaySettingsExA", dm, 0, fl, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0), dev)) return 0; lg("ChangeDisplaySettingsExA ..."); r = o_cdsexa(dev, dm, w, fl, lp); cds_log(F_CDSEXA, "ChangeDisplaySettingsExA", dm, 0, fl, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0)); return r; }
static LONG WINAPI h_cdsexw(const void *dev, void *dm, HWND w, DWORD fl, void *lp) { LONG r; if (cds_held("ChangeDisplaySettingsExW", dm, 1, fl, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0), dev)) return 0; lg("ChangeDisplaySettingsExW ..."); r = o_cdsexw(dev, dm, w, fl, lp); cds_log(F_CDSEXW, "ChangeDisplaySettingsExW", dm, 1, fl, r, (unsigned)__builtin_return_address(0), (unsigned)__builtin_frame_address(0)); return r; }

/* the Windows cursor (logging only; 2c: is it kept in the window, does anything move it) */
typedef BOOL (WINAPI *ClipFn)(const int*);
typedef BOOL (WINAPI *ScpFn)(int, int);
static ClipFn o_clip;
static ScpFn o_scp;
/* 2c, the cursor locked in the window while playing (user, 2026-12-04): the game window's client area on the screen */
typedef BOOL (WINAPI *C2sFn2)(HWND, int*);
typedef BOOL (WINAPI *IsIconFn)(HWND);
typedef BOOL (WINAPI *GccFn)(int*);
static C2sFn2 p_c2s;
static IsIconFn p_iconic;
static GccFn p_gcc;
static unsigned g_exeLo, g_exeHi;               /* the exe's image: SetCursorPos calls from it are the game's */
static unsigned g_clipSet, g_clipRepl, g_scpMapped, g_locks;
/* locked only after a click in the game picture (user, 2026-12-04 second run: the title bar's buttons were out of
 * reach, because clicking the title bar to come back put the game in front and locked the cursor at once):
 * 1 at start; 0 once the game has been out of front for a moment; 1 again at a left click inside the client area */
static volatile int g_lock = 1;
typedef short (WINAPI *GaksFn)(int);
typedef BOOL (WINAPI *GcpFn)(int*);
static GaksFn p_gaks;
static GcpFn p_gcp;
static HWND game_window(void) { return g_nBlDev ? g_blDev[g_nBlDev - 1].w : 0; }
static int client_screen(HWND w, int *r) {
    if (!w || !p_gcr || !p_c2s || !p_gcr(w, r)) return 0;
    p_c2s(w, r); p_c2s(w, r + 2);
    return r[2] > r[0] && r[3] > r[1];
}
static int game_in_front(HWND *pw, int *r) {      /* 1 = the game window is in front and not minimised; r = its client area */
    HWND w = game_window();
    if (!w || GetForegroundWindow() != w || (p_iconic && p_iconic(w))) return 0;
    *pw = w;
    return client_screen(w, r);
}

static BOOL WINAPI h_clip(const int *r) {
    BOOL ok;
    int cr[4];
    const int *use = r;
    HWND w;
    if (g_mode == 1 && r) {                       /* DXWrapper's EnableCursorClip builds its rectangle from the mode size */
        if (g_lock && game_in_front(&w, cr)) use = cr; else use = 0;
        if (use != r) g_clipRepl++;
    } else if (g_fmv && g_mode == 0 && g_monWant[0] && r && game_in_front(&w, cr)) {
        use = cr;                                 /* E5: a clip built at (0,0) from the mode size would hold the pointer on the main monitor */
        if (r[0] != cr[0] || r[1] != cr[1] || r[2] != cr[2] || r[3] != cr[3]) g_clipRepl++;
    }
    ok = o_clip(use);
    if (note(F_CLIP, (unsigned)__builtin_return_address(0), 40)) {
        CALLERS(c);
        if (r) lg("ClipCursor (%d,%d)-(%d,%d)%s -> %d, from %s", r[0], r[1], r[2], r[3], use == r ? "" : use ? " replaced by the game window's client area" : " replaced by none (the game is not in front, or the cursor is free until a click in the picture)", ok, c);
        else lg("ClipCursor null (free) -> %d, from %s", ok, c);
    }
    return ok;
}
static BOOL WINAPI h_scp(int x, int y) {
    BOOL ok;
    unsigned ra = (unsigned)__builtin_return_address(0);
    int ox = x, oy = y, cr[4];
    HWND w;
    if (g_mode == 1 && ra >= g_exeLo && ra < g_exeHi) {   /* the game puts the Windows cursor on its own, in its picture's pixels */
        if (!g_lock || !game_in_front(&w, cr)) return 1;   /* not in front or not locked: the Windows cursor is the player's */
        dc_cursor_to_screen(x, y, (int)g_gw, (int)g_gh, cr[0], cr[1], cr[2] - cr[0], cr[3] - cr[1], &x, &y);
        g_scpMapped++;
    } else if (g_fmv && g_mode == 0 && g_monWant[0] && ra >= g_exeLo && ra < g_exeHi) {
        /* E5 borderless on a chosen monitor: the exe's positions assume its window at (0,0) (2026-12-13: it parked
         * the hidden pointer on the main monitor ~60 times a second); moved by the window's client origin */
        if (!game_in_front(&w, cr)) return 1;     /* not in front: the Windows cursor is the player's */
        x += cr[0]; y += cr[1];
        g_scpMapped++;
    }
    ok = o_scp(x, y);
    if (note(F_SCP, ra, 20)) { CALLERS(c); if (x != ox || y != oy) lg("SetCursorPos %d,%d mapped to %d,%d (the window's client area) -> %d, from %s", ox, oy, x, y, ok, c); else lg("SetCursorPos %d,%d -> %d, from %s", x, y, ok, c); }
    return ok;
}

/* E5 borderless on a chosen monitor: the exe reads the pointer, keeps it inside its picture (0,0)-(w,h) and puts it
 * back (2026-12-13: with only SetCursorPos moved, each round added the window's origin again and the pointer ended
 * held at the picture's bottom left); so what the exe reads is moved by the client origin the other way */
static GcpFn o_gcp;
static unsigned g_gcpMapped;
static BOOL WINAPI h_gcp(int *pt) {
    unsigned ra = (unsigned)__builtin_return_address(0);
    int cr[4];
    HWND w;
    BOOL ok = o_gcp(pt);
    if (ok && pt && g_fmv && g_mode == 0 && g_monWant[0] && ra >= g_exeLo && ra < g_exeHi && game_in_front(&w, cr)) {
        if (!g_gcpMapped++) lg("monitor: GetCursorPos %d,%d read by the exe as %d,%d (the window's client area at %d,%d)", pt[0], pt[1], pt[0] - cr[0], pt[1] - cr[1], cr[0], cr[1]);
        pt[0] -= cr[0]; pt[1] -= cr[1];
    }
    return ok;
}

/* keeps the Windows cursor in the game window's client area while the game is in front and locked (DXWrapper's
 * EnableCursorClip may be off in a player's own dxwrapper.ini), frees it otherwise. Every 15 ms: a click in the
 * picture must lock before the game sees much of the drag. */
static DWORD WINAPI cursor_keeper(void *unused) {
    int held = 0, out = 0, cr[4], cur[4], last[4] = { 0, 0, 0, 0 };
    HWND w;
    (void)unused;
    for (;;) {
        int front;
        Sleep(15);
        front = game_in_front(&w, cr);
        if (!front) {
            if (held) { o_clip(0); held = 0; lg("windowed: cursor freed (the game is not in front)"); }
            if (g_lock && (out += 15) >= 300) { g_lock = 0; lg("windowed: cursor free until a click in the game picture"); }
            continue;
        }
        out = 0;
        if (!g_lock) {
            int pt[2];
            if (p_gaks && p_gcp && (p_gaks(0x01 /* VK_LBUTTON */) & 0x8000) && p_gcp(pt)
                && pt[0] >= cr[0] && pt[0] < cr[2] && pt[1] >= cr[1] && pt[1] < cr[3]) {
                g_lock = 1; g_locks++;
                lg("windowed: cursor locked again (a click in the game picture at %d,%d)", pt[0], pt[1]);
            } else continue;
        }
        if (!p_gcc || !p_gcc(cur) || cur[0] != cr[0] || cur[1] != cr[1] || cur[2] != cr[2] || cur[3] != cr[3]) { o_clip(cr); g_clipSet++; }
        if (!held || last[0] != cr[0] || last[1] != cr[1] || last[2] != cr[2] || last[3] != cr[3]) {
            lg("windowed: cursor locked in the game window's client area (%d,%d)-(%d,%d)", cr[0], cr[1], cr[2], cr[3]);
            last[0] = cr[0]; last[1] = cr[1]; last[2] = cr[2]; last[3] = cr[3];
        }
        held = 1;
    }
    return 0;
}

/* ========================================================== start-up facts */

static void mode_now(DWORD which, DcMode *m) {
    unsigned char dm[220];
    unsigned f;
    memset(dm, 0, sizeof dm);
    *(unsigned short*)(dm + 36) = 156;                 /* dmSize of DEVMODEA */
    if (!(g_monWant[0] && EnumDisplaySettingsA(g_monWant, which, dm))) {   /* the chosen monitor's (E5), else the main one's */
        memset(dm, 0, sizeof dm);
        *(unsigned short*)(dm + 36) = 156;
        if (!EnumDisplaySettingsA(0, which, dm)) { memset(m, 0, sizeof *m); return; }
    }
    dc_devmode(dm, 0, m, &f);
}

static void log_dpi(const char *when) {
    HMODULE u = GetModuleHandleA("user32.dll");
    void *(WINAPI *gt)(void) = (void*(WINAPI*)(void))GetProcAddress(u, "GetThreadDpiAwarenessContext");
    int (WINAPI *ga)(void*) = (int(WINAPI*)(void*))GetProcAddress(u, "GetAwarenessFromDpiAwarenessContext");
    if (!gt || !ga) { lg("DPI awareness (%s): unknown (needs Windows 10 1607)", when); return; }
    {
        void *ctx = gt();
        int a = ga(ctx);
        lg("DPI awareness (%s): %d (%s), context %08X", when, a,
           a == 0 ? "unaware" : a == 1 ? "system" : a == 2 ? "per-monitor" : "?", (unsigned)ctx);
    }
}

/* logs the lines of a small text file that contain '=' (settings only; never paths) */
static void log_ini(const char *label, const char *path) {
    char buf[2048], line[200];
    DWORD n = 0, i, k = 0, lines = 0, blank = 0;
    HANDLE f = CreateFileA(path, 0x80000000, 3, 0, 3, 0, 0);
    if (f == (HANDLE)-1) { lg("%s: not there", label); return; }
    ReadFile(f, buf, sizeof buf - 1, &n, 0);
    CloseHandle(f);
    buf[n] = 0;
    lg("%s: %u bytes", label, n);
    for (i = 0; i <= n; i++) {
        char ch = buf[i];
        if (ch == '\n' || ch == 0) {
            int eq = 0, j, nb = 0;
            line[k] = 0;
            for (j = 0; j < (int)k; j++) { if (line[j] == '=') eq = 1; if (line[j] != ' ' && line[j] != '\t') nb = 1; }
            if (k || ch) { lines++; if (!nb) blank++; }
            if (eq) lg("  %s", line);
            else if (nb && line[0] == '[') lg("  %s", line);
            k = 0;
        } else if (ch != '\r' && k < sizeof line - 1) line[k++] = ch;
    }
    lg("%s: %u lines, %u blank", label, lines, blank);
}

static void log_modules(void) {
    static const char *const names[] = { "patch.dll", "ddraw.dll", "dxwrapper.dll", "BINKW32.DLL", "D3d7Lib.dll", "D3d7Lib_orig.dll", "d3d9.dll", "dsound.dll", "dinput.dll" };
    unsigned i;
    for (i = 0; i < sizeof names / sizeof *names; i++) {
        HMODULE m = GetModuleHandleA(names[i]);
        lg("module %s: %s", names[i], m ? "loaded" : "not loaded");
    }
}

/* =================================================================== watcher */

static DWORD WINAPI watcher(void *unused) {
    DcMode last, cur;
    HWND lastfg = (HWND)-1;
    DWORD lastDump = GetTickCount();
    int ours = -1;
    (void)unused;
    int lastWin[5] = { 0, 0, 0, 0, 0 };
    mode_now((DWORD)-1, &last);
    lg("watcher: started, monitor %ux%ux%u %u Hz", last.w, last.h, last.bpp, last.hz);
    log_dpi("watcher start");
    for (;;) {
        HWND fg;
        Sleep(100);
        if (g_mode == 1 && game_window() && p_gwl) {       /* 2c: where the game window really is */
            HWND gw = game_window();
            typedef BOOL (WINAPI *GwrFn)(HWND, int*);
            static GwrFn gwr;
            int wr[4], cr[4] = { 0, 0, 0, 0 };
            LONG st = p_gwl(gw, -16);
            if (!gwr) gwr = (GwrFn)GetProcAddress(GetModuleHandleA("user32.dll"), "GetWindowRect");
            if (gwr && gwr(gw, wr) && (wr[0] != lastWin[0] || wr[1] != lastWin[1] || wr[2] != lastWin[2] || wr[3] != lastWin[3] || st != lastWin[4])) {
                client_screen(gw, cr);
                lg("window: game window (%d,%d)-(%d,%d), client (%d,%d)-(%d,%d), style %08X", wr[0], wr[1], wr[2], wr[3], cr[0], cr[1], cr[2], cr[3], (unsigned)st);
                lastWin[0] = wr[0]; lastWin[1] = wr[1]; lastWin[2] = wr[2]; lastWin[3] = wr[3]; lastWin[4] = st;
            }
        }
        mode_now((DWORD)-1, &cur);
        if (!dc_mode_same(&cur, &last)) {
            lg("monitor: %ux%ux%u %u Hz -> %ux%ux%u %u Hz", last.w, last.h, last.bpp, last.hz, cur.w, cur.h, cur.bpp, cur.hz);
            last = cur;
        }
        fg = GetForegroundWindow();
        if (fg != lastfg) {
            DWORD pid = 0;
            int now;
            GetWindowThreadProcessId(fg, &pid);
            now = pid == GetCurrentProcessId();
            if (now) { char ws[80]; hwnd_str(ws, fg); lg("foreground: our window %s", ws); }
            else if (ours != 0) lg("foreground: another program's window");
            ours = now;
            lastfg = fg;
        }
        if (GetTickCount() - lastDump >= 10000) {
            lastDump = GetTickCount();
            if (g_statDirty) dump_stats("every 10 s");
        }
    }
    return 0;
}

/* ============================================= language files (LAUNCHER_PLAN 13.6) */

/* DisplayLog=1 only: every file opened under ...\lang\, with its time, as kernel32's CreateFileA receives it. The
   renderer DLL's [Interface] Subtitles redirect (subtitles.inc) sits in the game exe's import slot, in front of
   this hook, so these lines show the name actually opened, and any text file opened before the renderer DLL had
   loaded (still ...\lang\english\e_*). Nothing is changed. */
typedef HANDLE (WINAPI *CfaFn)(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
static CfaFn o_cfa;
static volatile long g_langN;
static int has_lang(const char *n) {
    const char *p;
    if (!n) return 0;
    for (p = n; *p; p++)
        if ((p[0] == '\\' || p[0] == '/') && lower(p[1]) == 'l' && lower(p[2]) == 'a' && lower(p[3]) == 'n' && lower(p[4]) == 'g' && (p[5] == '\\' || p[5] == '/')) return 1;
    return 0;
}
static HANDLE WINAPI h_cfa(const char *name, DWORD acc, DWORD share, void *sa, DWORD disp, DWORD fl, HANDLE tmpl) {
    HANDLE h = o_cfa(name, acc, share, sa, disp, fl, tmpl);
    if (has_lang(name) && ++g_langN <= 200)
        lg("lang file: %s %s%s", name, (acc & 0x40000000) ? "(write) " : "", h == (HANDLE)-1 ? "-> not opened" : "");
    return h;
}

/* ===================================================================== init */

static void init(HMODULE self, const char *how) {
    char exe[260], ini[300], p[300];
    const char *en;
    HMODULE pin = 0, pd, dd;
    int i;
    if (g_inited) return;
    g_inited = 1;
    GetModuleFileNameA(0, exe, sizeof exe);
    exe[259] = 0;
    en = basename_of(exe);
    if (streqi(en, "Soulbringer.exe") || streqi(en, "SoulbringerModern.exe")) return;   /* a launcher (ours: its --detect child loads DXWrapper): nothing */
    copyn(g_dir, exe, sizeof g_dir);
    {   char *b = (char*)basename_of(g_dir); *b = 0; }
    wsprintfA(ini, "%sSoulbringerModern.ini", g_dir);
    {
        int logon = GetPrivateProfileIntA("Debug", "DisplayLog", 0, ini) == 1;
        if (GetPrivateProfileIntA("Debug", "Stock", 0, ini) == 1) return;   /* Stock: the game as shipped */
        GetPrivateProfileStringA("Display", "Mode", "borderless", g_modeName, sizeof g_modeName, ini);   /* user, 2026-12-04: borderless by default */
        if (streqi(g_modeName, "windowed")) g_mode = 1;
        else if (streqi(g_modeName, "exclusive")) { g_mode = 2; g_native = 1; }   /* exclusive fullscreen: DXWrapper's own (user, 2026-12-04) */
        else if (streqi(g_modeName, "borderless")) g_mode = 0;
        else g_mode = -1;                                               /* unknown: borderless, logged below */
        {   char mon[64];
            GetPrivateProfileStringA("Display", "Monitor", "", mon, sizeof mon, ini);
            dc_mon_norm(mon, g_monWant, sizeof g_monWant);
        }
        if (!logon && g_native) {
            if (!g_monWant[0]) return;
            /* exclusive with a monitor chosen (E5): only the adapter at CreateDevice, nothing else, no log */
            GetModuleHandleExA(1 /* PIN */ | 4 /* FROM_ADDRESS */, (const char*)init, &pin);
            InitializeCriticalSection(&g_cs);
            g_self = self;
            g_active = 1;
            g_log = (HANDLE)-1;
            arm_borderless();
            return;
        }
        g_fmv = !g_native;
        if (!logon) g_log = (HANDLE)-1;
    }

    /* never unloaded: our patches must not point into freed code */
    GetModuleHandleExA(1 /* PIN */ | 4 /* FROM_ADDRESS */, (const char*)init, &pin);
    InitializeCriticalSection(&g_cs);
    g_self = self;
    g_active = 1;
    QueryPerformanceFrequency(&g_qpf);
    {   DcMode r;
        mode_now((DWORD)-2, &r);                                /* the target: the monitor's saved mode */
        if (!r.w) mode_now((DWORD)-1, &r);
        g_tw = r.w; g_th = r.h;
        if (!g_tw || !g_th) g_fmv = 0;
    }
    if (!g_log) {
        SYSTIME_ st; FILETIME_ c, x, k, u, lc;
        char nm[64];
        copyn(nm, en, sizeof nm);
        for (i = 0; nm[i]; i++) if (nm[i] == '.') { nm[i] = 0; break; }
        wsprintfA(p, "%sSoulbringerModern", g_dir); CreateDirectoryA(p, 0);
        wsprintfA(p, "%sSoulbringerModern\\logs", g_dir); CreateDirectoryA(p, 0);
        if (GetProcessTimes(GetCurrentProcess(), &c, &x, &k, &u) && FileTimeToLocalFileTime(&c, &lc) && FileTimeToSystemTime(&lc, &st))
            wsprintfA(p, "%sSoulbringerModern\\logs\\%04u-%02u-%02u_%02u-%02u-%02u_%s_%u_display.log", g_dir,
                      st.y, st.mo, st.d, st.h, st.mi, st.s, nm, GetCurrentProcessId());
        else
            wsprintfA(p, "%sSoulbringerModern\\logs\\%s_%u_display.log", g_dir, nm, GetCurrentProcessId());
        g_log = CreateFileA(p, 0x40000000, 1, 0, 2, 0x80, 0);
    }
    g_on = g_log && g_log != (HANDLE)-1;
    g_t0 = GetTickCount();
    lg("Soulbringer Modern display module in %s, process %u: logging, display %s (target %ux%u)", en, GetCurrentProcessId(), g_fmv ? "ours" : "DXWrapper's alone", g_tw, g_th);
    lg("started from %s (module %08X)", how, (unsigned)self);
    log_modules();
    {
        DcMode m, r;
        mode_now((DWORD)-1, &m); mode_now((DWORD)-2, &r);
        lg("monitor now %ux%ux%u %u Hz, registry %ux%ux%u %u Hz", m.w, m.h, m.bpp, m.hz, r.w, r.h, r.bpp, r.hz);
    }
    log_dpi("start-up");
    if (g_on) hotpatch("kernel32.dll", "CreateFileA", (void*)h_cfa, (void**)&o_cfa);   /* "lang file:" lines (LAUNCHER_PLAN 13.6) */
    wsprintfA(p, "%sdata\\devopt.ini", g_dir);
    log_ini("data\\devopt.ini", p);
    {
        char ad[200];
        DWORD n = GetEnvironmentVariableA("APPDATA", ad, sizeof ad);
        if (n && n < sizeof ad) {
            wsprintfA(p, "%s\\GOG\\SoulBringer\\LauncherConfig.ini", ad);
            log_ini("GOG LauncherConfig.ini", p);
            wsprintfA(p, "%s\\GOG\\SoulBringer\\Config.ini", ad);
            lg("GOG Config.ini: %s", GetFileAttributesA(p) == (DWORD)-1 ? "not there (patch.dll defaults)" : "present");
            if (GetFileAttributesA(p) != (DWORD)-1) log_ini("GOG Config.ini", p);
        }
    }

    /* DirectDraw creation, both sides of patch.dll */
    pd = GetModuleHandleA("patch.dll");
    dd = GetModuleHandleA("ddraw.dll");
    if (pd) {
        void *t = (void*)GetProcAddress(pd, "DirectDrawCreate");
        o_exe_ddc = (DdCreate)t;
        lg("exe import PATCH.DLL!DirectDrawCreate: %s", iat_patch(GetModuleHandleA(0), "PATCH.DLL", t, (void*)h_exe_ddc) ? "hooked" : "not found");
    }
    if (pd && dd) {
        void *t1 = (void*)GetProcAddress(dd, "DirectDrawCreate"), *t2 = (void*)GetProcAddress(dd, "DirectDrawCreateEx");
        o_pd_ddc = (DdCreate)t1; o_pd_ddcex = (DdCreateEx)t2;
        lg("patch.dll import DDRAW.dll!DirectDrawCreate: %s", iat_patch(pd, "DDRAW.dll", t1, (void*)h_pd_ddc) ? "hooked" : "not found");
        lg("patch.dll import DDRAW.dll!DirectDrawCreateEx: %s", iat_patch(pd, "DDRAW.dll", t2, (void*)h_pd_ddcex) ? "hooked" : "not found");
    }
    {
        HMODULE k32 = GetModuleHandleA("kernel32.dll");
        void *t = (void*)GetProcAddress(k32, "LoadLibraryA");
        o_exe_loadlib = (LoadLibA)t;
        lg("exe import KERNEL32.DLL!LoadLibraryA: %s", iat_patch(GetModuleHandleA(0), "KERNEL32.DLL", t, (void*)h_exe_loadlib) ? "hooked" : "not found");
    }
    arm_renderers();
    if (g_fmv) arm_borderless();                               /* phase 1b */
    if (g_fmv) arm_logo();                                     /* the logo screen (6.6) */
    g_vw = g_tw; g_vh = g_th;
    if (g_fmv && g_mode != 0 && g_mode != 1) { lg("[Display] Mode=%s unknown: borderless", g_modeName); g_mode = 0; }
    if (g_fmv && g_mode == 1) {                                /* 2c: the window before the renderer asks (W1) */
        int wr[4], cw = 0, ch = 0;
        size_load();
        if (g_ww && g_wh) lg("windowed: remembered picture size %dx%d (SoulbringerModern\\window_size.txt)", g_ww, g_wh);
        launcher_choice();                                     /* a launcher choice seen before gives its own size */
        if (g_lMode >= 0) {
            static char t[4096];
            int lw = 0, lh = 0, n = modes_read(t, sizeof t);
            if (dc_modes_find(t, n, g_lDev, g_lMode, &lw, &lh)) {
                lg("windowed: the launcher's choice (Device %d, GraphicsMode %d) is %dx%d (learned before): the window takes that size", g_lDev, g_lMode, lw, lh);
                g_ww = lw; g_wh = lh;
            } else lg("windowed: the launcher's choice (Device %d, GraphicsMode %d) not seen before: the remembered size until the renderer asks (then learned)", g_lDev, g_lMode);
        } else lg("windowed: no launcher choice found (GOG's LauncherConfig.ini): the remembered size until the renderer asks");
        if (win_place(0, g_ww ? g_ww : 0, g_wh ? g_wh : 0, wr, &cw, &ch) && !g_ww) {
            struct { DWORD cb; int mon[4]; int work[4]; DWORD fl; } mi;
            mi.cb = sizeof mi;
            if (p_gmi(mon_handle() ? g_monH : p_mfw(0, 1), &mi)) dc_window_default(mi.work[3] - mi.work[1], &g_ww, &g_wh);
            lg("windowed: no remembered size: first window %dx%d (4:3, two thirds of the work area's height)", g_ww, g_wh);
            win_place(0, g_ww, g_wh, wr, &cw, &ch);
        }
        g_vcw = cw; g_vch = ch;                                /* DXWrapper is asked for the monitor's own mode (always one it has) */
        lg("windowed: Mode=windowed; window (%d,%d)-(%d,%d), client %dx%d: the videos are asked at the monitor's %ux%u and shown 4:3 in that client",
           wr[0], wr[1], wr[2], wr[3], cw, ch, g_tw, g_th);
    } else if (g_native) {
        if (g_monWant[0]) arm_borderless();            /* E5: the adapter at CreateDevice */
        lg("exclusive: Mode=exclusive: exclusive fullscreen is DXWrapper's own; the module changes %s", g_monWant[0] ? "only the adapter (Monitor)" : "nothing (logging only)");
    }
    if (g_monWant[0]) lg("monitor: [Display] Monitor=%s: %s", g_monWant, mon_handle() ? "found" : "not connected now (the main monitor)");
    else if (g_fmv) lg("borderless: Mode=borderless");

    /* window and display-settings calls: 2b needs these whenever the module shows the game (window kept over
     * the monitor, display changes held); with only DisplayLog they log */
    hotpatch("user32.dll", "SetWindowPos", (void*)h_swp, (void**)&o_swp);
    hotpatch("user32.dll", "MoveWindow", (void*)h_move, (void**)&o_move);
    hotpatch("user32.dll", "SetWindowPlacement", (void*)h_swpl, (void**)&o_swpl);
    hotpatch("user32.dll", "ChangeDisplaySettingsA", (void*)h_cdsa, (void**)&o_cdsa);
    hotpatch("user32.dll", "ChangeDisplaySettingsW", (void*)h_cdsw, (void**)&o_cdsw);
    hotpatch("user32.dll", "ChangeDisplaySettingsExA", (void*)h_cdsexa, (void**)&o_cdsexa);
    hotpatch("user32.dll", "ChangeDisplaySettingsExW", (void*)h_cdsexw, (void**)&o_cdsexw);
    hotpatch("user32.dll", "SetWindowLongA", (void*)h_swla, (void**)&o_swla);   /* 2c: the windowed style kept */
    hotpatch("user32.dll", "SetWindowLongW", (void*)h_swlw, (void**)&o_swlw);
    hotpatch("user32.dll", "ClipCursor", (void*)h_clip, (void**)&o_clip);       /* 2c: the cursor in the window */
    hotpatch("user32.dll", "SetCursorPos", (void*)h_scp, (void**)&o_scp);
    if (g_fmv && g_mode == 0 && g_monWant[0]) hotpatch("user32.dll", "GetCursorPos", (void*)h_gcp, (void**)&o_gcp);
    if (g_fmv && (g_mode == 1 || (g_mode == 0 && g_monWant[0]))) {   /* E5: borderless on a chosen monitor maps the exe's cursor too */
        HMODULE u = GetModuleHandleA("user32.dll");
        unsigned char *b = (unsigned char*)GetModuleHandleA(0);
        p_c2s = (C2sFn2)GetProcAddress(u, "ClientToScreen");
        p_iconic = (IsIconFn)GetProcAddress(u, "IsIconic");
        p_gcc = (GccFn)GetProcAddress(u, "GetClipCursor");
        p_gaks = (GaksFn)GetProcAddress(u, "GetAsyncKeyState");
        p_gcp = (GcpFn)GetProcAddress(u, "GetCursorPos");
        g_exeLo = (unsigned)b; g_exeHi = (unsigned)b + *(DWORD*)(b + *(int*)(b + 0x3C) + 0x50);   /* SizeOfImage */
        if (g_mode != 1) { if (!o_scp || !p_c2s) lg("monitor: SetCursorPos not hooked: the exe's cursor positions stay on the main monitor"); }
        else if (o_clip && o_scp && p_c2s) CreateThread(0, 0, cursor_keeper, 0, 0, 0);
        else lg("windowed: ClipCursor/SetCursorPos not hooked: the cursor is not kept in the window");
    }

    /* every module's other window calls: logging only */
    if (!g_on) return;
    hotpatch("user32.dll", "CreateWindowExA", (void*)h_cwa, (void**)&o_cwa);
    hotpatch("user32.dll", "CreateWindowExW", (void*)h_cww, (void**)&o_cww);
    hotpatch("user32.dll", "DestroyWindow", (void*)h_destroy, (void**)&o_destroy);
    hotpatch("user32.dll", "ShowWindow", (void*)h_show, (void**)&o_show);
    hotpatch("user32.dll", "ShowWindowAsync", (void*)h_showasync, (void**)&o_showasync);

    CreateThread(0, 0, watcher, 0, 0, 0);
    lg("start-up done");
}

/* DXWrapper's LoadPlugins calls this after loading the .asi */
__declspec(dllexport) void __cdecl InitializeASI(void) {
    HMODULE self = 0;
    GetModuleHandleExA(6, (const char*)InitializeASI, &self);
    if (g_on) lg("InitializeASI called (DXWrapper LoadPlugins)");
    init(self, "InitializeASI");
}

/* for the smoke test only: hooks a DirectDraw-like object as if the game had created it */
__declspec(dllexport) void __cdecl SbmDisplayTestHook(void *obj, int kind) {
    if (kind >= 300) d3_hook(obj, (kind - 300) & 1, (kind - 300) >> 1);   /* 300 IDirect3D9, 301 device, 302/303 Ex */
    else if (kind == 207) { add_rdd(obj); hook_object(obj, 7); }        /* the renderer's IDirectDraw7 */
    else hook_object(obj, kind);
}

BOOL WINAPI DllMain(HMODULE h, DWORD reason, void *r) {
    (void)r;
    if (reason == 1) init(h, "DllMain");                          /* LoadCustomDllPath loads without InitializeASI */
    else if (reason == 0 && g_on && r) {
        dump_stats("at exit");
        {   const char *logo = g_logoT0 ? (g_logoWin ? "still shown" : g_logoDC ? "shown and released, copies not freed" : "shown, released and freed") : "never drawn";
            if (g_fmv) lg("borderless: %d device(s) made windowed, %d refused; logo %s", g_blDevices, g_blRefused, logo);
        }
        if (g_fmv && g_mode == 1) lg("windowed: picture %ux%u; %u display change(s) held, %u window call(s) kept at the window's place, %u style change(s) kept windowed; %u hidden move(s) put back, %u drag change(s) given back; pointer shown over the frame %u time(s); cursor: %u clip(s) set, %u of DXWrapper's replaced, %u game SetCursorPos mapped, locked again by %u click(s) in the picture",
                                     g_gw, g_gh, g_cdsHeld, g_winFixed, g_styleKept, g_wpFixed, g_dragUndone, g_ptrShown, g_clipSet, g_clipRepl, g_scpMapped, g_locks);
        else if (g_fmv && g_mode == 0) lg("below native: %s; %u display change(s) held, %u window call(s) kept over the monitor, %u present(s)",
                      g_gw ? "used" : "not used (the renderer asked for the monitor's size)", g_cdsHeld, g_winFixed, g_presCount);
        if (g_fmv && g_mode == 0 && g_monWant[0]) lg("monitor: %u game SetCursorPos moved onto the game window, %u GetCursorPos read in its client area, %u clip(s) replaced by its client area", g_scpMapped, g_gcpMapped, g_clipRepl);
        lg("process exit");
    }
    return 1;
}
