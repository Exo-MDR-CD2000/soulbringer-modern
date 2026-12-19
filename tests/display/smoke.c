/* Smoke test of sbm_display.asi (Windows, i686; tests/display/smoke.sh builds and runs it).
 * Loads the module as DXWrapper would (LoadLibrary + InitializeASI), with DisplayLog=1 and
 * [Display] Mode left out (borderless, the default), windowed or exclusive. Makes window calls and a test-only display change (CDS_TEST: nothing changes),
 * then plays a fake 640x480 video through a fake IDirectDraw7 and its surfaces via the hooked vtable
 * entries (phase 1a): DXWrapper's side must be asked for the monitor's saved mode, the video's Lock of
 * the primary must land in the private surface, each Unlock must stretch it into the 4:3 rectangle.
 * Exit code 0 = all of that held; smoke.sh then checks the log lines. */

#define WINAPI __stdcall
typedef unsigned int DWORD;
typedef int BOOL;
typedef void *HANDLE, *HMODULE, *HWND;
typedef long HRESULT;

__declspec(dllimport) HMODULE WINAPI LoadLibraryA(const char*);
__declspec(dllimport) void*   WINAPI GetProcAddress(HMODULE, const char*);
__declspec(dllimport) void    WINAPI ExitProcess(DWORD);
__declspec(dllimport) void    WINAPI Sleep(DWORD);
__declspec(dllimport) HANDLE  WINAPI CreateFileA(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL    WINAPI ReadFile(HANDLE, void*, DWORD, DWORD*, void*);
__declspec(dllimport) BOOL    WINAPI CloseHandle(HANDLE);
__declspec(dllimport) unsigned WINAPI GetPrivateProfileIntA(const char*, const char*, int, const char*);
__declspec(dllimport) BOOL     WINAPI WritePrivateProfileStringA(const char*, const char*, const char*, const char*);
__declspec(dllimport) HWND    WINAPI CreateWindowExA(DWORD, const char*, const char*, DWORD, int, int, int, int, HWND, void*, void*, void*);
__declspec(dllimport) BOOL    WINAPI SetWindowPos(HWND, HWND, int, int, int, int, DWORD);
__declspec(dllimport) BOOL    WINAPI ShowWindow(HWND, int);
__declspec(dllimport) long    WINAPI SetWindowLongA(HWND, int, long);
__declspec(dllimport) BOOL    WINAPI DestroyWindow(HWND);
__declspec(dllimport) BOOL    WINAPI PeekMessageA(void*, HWND, unsigned, unsigned, unsigned);
__declspec(dllimport) long    WINAPI DispatchMessageA(const void*);
__declspec(dllimport) BOOL    WINAPI EnumDisplaySettingsA(const char*, DWORD, void*);
__declspec(dllimport) long    WINAPI ChangeDisplaySettingsExA(const char*, void*, HWND, DWORD, void*);
__declspec(dllimport) long    WINAPI GetWindowLongA(HWND, int);
__declspec(dllimport) BOOL    WINAPI GetWindowRect(HWND, int*);
__declspec(dllimport) long    WINAPI SendMessageA(HWND, unsigned, unsigned, long);
__declspec(dllimport) int     WINAPI ShowCursor(BOOL);
__declspec(dllimport) BOOL    WINAPI GetClientRect(HWND, int*);
__declspec(dllimport) void*   WINAPI MonitorFromWindow(HWND, DWORD);
__declspec(dllimport) BOOL    WINAPI GetMonitorInfoA(void*, void*);
__declspec(dllimport) BOOL    WINAPI SetCursorPos(int, int);
__declspec(dllimport) BOOL    WINAPI GetCursorPos(int*);
__declspec(dllimport) BOOL    WINAPI ClientToScreen(HWND, int*);
__declspec(dllimport) HWND    WINAPI GetForegroundWindow(void);
__declspec(dllimport) void*   WINAPI GetDC(HWND);
__declspec(dllimport) int     WINAPI ReleaseDC(HWND, void*);
__declspec(dllimport) void*   WINAPI CreateCompatibleDC(void*);
__declspec(dllimport) void*   WINAPI CreateCompatibleBitmap(void*, int, int);
__declspec(dllimport) void*   WINAPI SelectObject(void*, void*);
__declspec(dllimport) BOOL    WINAPI PatBlt(void*, int, int, int, int, DWORD);
__declspec(dllimport) BOOL    WINAPI StretchBlt(void*, int, int, int, int, void*, int, int, int, int, DWORD);

int _fltused = 0;
void* memset(void* d, int c, unsigned n) { unsigned char* p = d; while (n--) *p++ = (unsigned char)c; return d; }

static int g_fail;
__declspec(dllimport) long    WINAPI CallWindowProcA(void*, HWND, unsigned, unsigned, long);
/* stands in for DXWrapper's window procedure, which snaps the window's client to the screen's 0,0 */
static void *g_fakeOld;
static int g_snap;
static long WINAPI fake_dxw_proc(HWND w, unsigned m, unsigned wp, long lp) {
    long r = CallWindowProcA(g_fakeOld, w, m, wp, lp);
    if (g_snap && m == 0x0046 && !(((int*)lp)[6] & 2)) { ((int*)lp)[2] = -3; ((int*)lp)[3] = -37; }
    return r;
}
static unsigned g_tw, g_th;                       /* the module's target for the video: the monitor's saved mode (borderless) or the window's client (windowed) */
static int g_win;                                 /* [Display] Mode=windowed: the windowed run (2c; remembered size 800x600) */
static int g_excl;                                /* [Display] Mode=exclusive: exclusive fullscreen, DXWrapper's own (the module only logs) */
static unsigned g_askW, g_askH;                   /* what "DXWrapper" was asked for */
static unsigned g_rW, g_rH;                       /* what "DXWrapper" was asked for by the renderer (32 bit) */
static int g_flip, g_lockS, g_lockP, g_unlockS, g_fills, g_stretch, g_badBlt, g_relS, g_createdS;
static int g_dr[4];

/* ---- fake surfaces: the real primary (target size) and the module's private one (640x480) ---- */
static void *g_svt[40];
static struct { void **vt; } g_prim = { g_svt }, g_S = { g_svt }, g_bb = { g_svt };   /* g_bb: the renderer's back buffer (logo screen) */
static unsigned g_bbuf[64 * 48];
static int g_bbOn;

static HRESULT WINAPI s_ok(void *s) { (void)s; return 0; }
static HRESULT WINAPI s_release(void *s) { if (s == &g_S) g_relS++; return 0; }
static HRESULT WINAPI s_getattached(void *s, DWORD *caps, void **out) { (void)s; (void)caps; *out = g_bbOn ? (void*)&g_bb : 0; return g_bbOn ? 0 : 0x80004005; }
static HRESULT WINAPI s_flip(void *s, void *t, DWORD fl) { (void)t; if (s == &g_prim && fl == 0x1234) g_flip++; return 0; }
static HRESULT WINAPI s_lock(void *s, int *r, unsigned char *d, DWORD fl, void *e) {
    if (s == &g_bb) { *(DWORD*)(d + 8) = 48; *(DWORD*)(d + 12) = 64; *(int*)(d + 16) = 256; *(void**)(d + 36) = g_bbuf; *(DWORD*)(d + 84) = 32; return 0; }
    (void)r; (void)e; (void)fl;
    if (s == &g_S) { g_lockS++; *(DWORD*)(d + 8) = 480; *(DWORD*)(d + 12) = 640; *(int*)(d + 16) = 1280; }
    else { g_lockP++; *(DWORD*)(d + 8) = g_th; *(DWORD*)(d + 12) = g_tw; *(int*)(d + 16) = (int)g_tw * 2; }
    *(DWORD*)(d + 84) = 16;
    return 0;
}
static HRESULT WINAPI s_unlock(void *s, void *p) { (void)p; if (s == &g_S) g_unlockS++; return 0; }
static HRESULT WINAPI s_desc(void *s, unsigned char *d) {
    *(DWORD*)(d + 8) = s == &g_S ? 480 : g_th; *(DWORD*)(d + 12) = s == &g_S ? 640 : g_tw;
    *(DWORD*)(d + 16) = s == &g_S ? 1280 : g_tw * 2;
    *(DWORD*)(d + 72) = 32; *(DWORD*)(d + 76) = 0x40; *(DWORD*)(d + 84) = 16;   /* DDPF_RGB, 16 bit */
    *(DWORD*)(d + 104) = s == &g_S ? 0x40 : 0x218;
    return 0;
}
static HRESULT WINAPI s_blt(void *s, int *dr, void *src, int *sr, DWORD fl, unsigned char *fx) {
    (void)sr;
    if (s != &g_prim) { g_badBlt++; return 0; }
    if (fl == 0x01000400 && !dr && fx && *(DWORD*)(fx + 80) == 0) { g_fills++; return 0; }
    if (src == &g_S && dr && fl == 0x01000000) { g_stretch++; g_dr[0] = dr[0]; g_dr[1] = dr[1]; g_dr[2] = dr[2]; g_dr[3] = dr[3]; return 0; }
    g_badBlt++;
    return 0;
}

/* ---- a fake IDirectDraw7 ---- */
static void *g_dvt[30];
static struct { void **vt; } g_dobj = { g_dvt };
static void *g_rvt[30];                           /* the renderer's IDirectDraw7 (2b) */
static struct { void **vt; } g_robj = { g_rvt };
static HRESULT WINAPI d_setmode(void *s, DWORD w, DWORD h, DWORD bpp, DWORD hz, DWORD fl) {
    (void)s; (void)hz; (void)fl;
    if (bpp == 16) { g_askW = w; g_askH = h; } else { g_rW = w; g_rH = h; }
    return 0;
}
static HRESULT WINAPI d_getmode(void *s, unsigned char *d) {
    (void)s;
    *(DWORD*)(d + 8) = g_th; *(DWORD*)(d + 12) = g_tw; *(int*)(d + 16) = (int)g_tw * 2; *(DWORD*)(d + 84) = 16;
    return 0;
}
static HRESULT WINAPI d_create(void *s, unsigned char *desc, void **out, void *outer) {
    (void)s; (void)outer;
    if (*(DWORD*)(desc + 104) & 0x200) { *out = &g_prim; return 0; }
    if ((*(DWORD*)(desc + 104) & 0x40) && *(DWORD*)(desc + 12) == 640 && *(DWORD*)(desc + 8) == 480 && *(DWORD*)(desc + 84) == 16) {
        g_createdS++; *out = &g_S; return 0;
    }
    return 0x80004005;
}
static HRESULT WINAPI d_3(void *s, void *a, void *b) { (void)s; (void)a; (void)b; return 0; }

/* ---- phase 1b: a fake IDirect3D9 and device ---- */
static void *g_d3vt[21], *g_devvt[19];
static struct { void **vt; } g_d3 = { g_d3vt }, g_dev = { g_devvt };
static int g_cdCalls, g_cdWin[4], g_cdHz[4], g_cdAd[4], g_refuse, g_refuseAd1, g_resetWin = -1;
static int g_run;                                 /* [Smoke] Run: 0 borderless, 1 windowed, 2 exclusive, 3 borderless + Monitor, 4 exclusive + Monitor, 5 language files logged */
static void *g_mainMon;                           /* runs 3/4: the main monitor, named in [Display] Monitor, is adapter 1 */
static unsigned WINAPI d3_gac(void *s) { (void)s; return g_run >= 3 ? 2 : 1; }
static void *WINAPI d3_gam(void *s, unsigned a) { (void)s; return g_run >= 3 && a == 1 ? g_mainMon : 0; }   /* else no monitor: the module uses the window's */
static HRESULT WINAPI d3_cd(void *s, unsigned ad, unsigned ty, HWND f, DWORD fl, unsigned char *pp, void **out) {
    (void)s; (void)ad; (void)ty; (void)f; (void)fl;
    if (g_cdCalls < 4) { g_cdWin[g_cdCalls] = *(int*)(pp + 32); g_cdHz[g_cdCalls] = (int)*(unsigned*)(pp + 48); g_cdAd[g_cdCalls] = (int)ad; }
    g_cdCalls++;
    if (g_refuse && *(int*)(pp + 32)) return 0x8876086C;                             /* D3DERR_INVALIDCALL */
    if (g_refuseAd1 && ad == 1) return 0x8876086C;                                 /* the chosen monitor refuses */
    *out = &g_dev;
    return 0;
}
static HRESULT WINAPI dev_reset(void *s, unsigned char *pp) { (void)s; g_resetWin = *(int*)(pp + 32); return 0; }
static int g_pres, g_presDst[4], g_presNull;
static HRESULT WINAPI dev_present(void *s, void *a, int *b, HWND w, void *r) {
    (void)s; (void)a; (void)w; (void)r; g_pres++;
    if (b) { g_presDst[0] = b[0]; g_presDst[1] = b[1]; g_presDst[2] = b[2]; g_presDst[3] = b[3]; } else g_presNull++;
    return 0;
}
typedef HRESULT (WINAPI *PresentFn)(void*, void*, void*, HWND, void*);
static HRESULT WINAPI dev_gbb(void *s, unsigned a, unsigned b, unsigned t, void **o) { (void)s; (void)a; (void)b; (void)t; *o = 0; return 0x80004005; }
typedef HRESULT (WINAPI *CreateDev)(void*, unsigned, unsigned, HWND, DWORD, unsigned char*, void**);

typedef HRESULT (WINAPI *SetMode5)(void*, DWORD, DWORD, DWORD, DWORD, DWORD);
typedef HRESULT (WINAPI *Create)(void*, void*, void**, void*);
typedef HRESULT (WINAPI *Fn1)(void*);
typedef HRESULT (WINAPI *Fn2)(void*, void*);
typedef HRESULT (WINAPI *Flip)(void*, void*, DWORD);
typedef HRESULT (WINAPI *Lock)(void*, int*, void*, DWORD, void*);

void start(void) {
    HMODULE m;
    void (__cdecl *init)(void);
    void (__cdecl *hook)(void*, int);
    HWND w;
    unsigned char dm[220], desc[124];
    void *surf = 0;
    int i;
    g_run = GetPrivateProfileIntA("Smoke", "Run", 0, ".\\SoulbringerModern.ini");
    if (g_run == 3 || g_run == 4) {                 /* [Display] Monitor = the main monitor's name, before the module reads the ini */
        struct { DWORD cb; int mon[4]; int work[4]; DWORD fl; char dev[32]; } mi;
        mi.cb = sizeof mi;
        g_mainMon = MonitorFromWindow(0, 1 /* PRIMARY */);
        if (!g_mainMon || !GetMonitorInfoA(g_mainMon, &mi) || !WritePrivateProfileStringA("Display", "Monitor", mi.dev, ".\\SoulbringerModern.ini")) ExitProcess(16);
    }
    m = LoadLibraryA("sbm_display.asi");
    if (!m) ExitProcess(10);
    init = (void (__cdecl*)(void))GetProcAddress(m, "InitializeASI");
    hook = (void (__cdecl*)(void*, int))GetProcAddress(m, "SbmDisplayTestHook");
    if (!init || !hook) ExitProcess(11);
    g_win = GetPrivateProfileIntA("Smoke", "Run", 0, ".\\SoulbringerModern.ini") == 1;    /* which run, for the test program only ([Display] Mode for the module) */
    g_excl = GetPrivateProfileIntA("Smoke", "Run", 0, ".\\SoulbringerModern.ini") == 2;
    init();

    if (g_run == 5) {                               /* the module only logs language files (the redirect is the renderer DLL's): every file stays English */
        static const char *const f[4] = { "data\\lang\\english\\e_obj.uni", "data\\lang\\english\\e_panel.uni",
                                          "data\\lang\\english\\e_remap.dat", "data\\lang\\english\\english_wavs_stage1.uni" };
        static const char want[4] = { 'E', 'E', 'E', 'E' };    /* nothing redirected, even with Subtitles=French */
        for (i = 0; i < 4; i++) {
            char c = 0; DWORD got = 0;
            HANDLE h = CreateFileA(f[i], 0x80000000, 1, 0, 3, 0x80, 0);
            if (h == (HANDLE)-1) { g_fail |= 1 << i; continue; }
            if (!ReadFile(h, &c, 1, &got, 0) || got != 1 || c != want[i]) g_fail |= 1 << i;
            CloseHandle(h);
        }
        ExitProcess(g_fail);
    }

    if (g_run == 4) {                               /* exclusive + Monitor, no log: only the adapter changes */
        unsigned char pp[56];
        void *dev = 0;
        HWND gw = CreateWindowExA(0, "STATIC", "game", 0x90C00000, 10, 20, 300, 200, 0, 0, 0, 0);
        long st0 = GetWindowLongA(gw, -16);
        for (i = 0; i < 21; i++) g_d3vt[i] = (void*)s_ok;
        g_d3vt[4] = (void*)d3_gac; g_d3vt[15] = (void*)d3_gam; g_d3vt[16] = (void*)d3_cd;
        for (i = 0; i < 19; i++) g_devvt[i] = (void*)s_ok;
        g_devvt[16] = (void*)dev_reset;
        hook(&g_d3, 300);
        if (g_d3vt[16] == (void*)d3_cd) g_fail |= 1;                                /* CreateDevice is hooked */
        memset(pp, 0, sizeof pp);
        *(DWORD*)pp = 1920; *(DWORD*)(pp + 4) = 1080; *(DWORD*)(pp + 8) = 22; *(DWORD*)(pp + 12) = 1; *(DWORD*)(pp + 24) = 1;
        *(HWND*)(pp + 28) = gw; *(DWORD*)(pp + 48) = 144;
        if (((CreateDev)g_d3vt[16])(&g_d3, 0, 1, gw, 0x40, pp, &dev) != 0 || g_cdCalls != 1 || g_cdAd[0] != 1 || g_cdWin[0] != 0 || g_cdHz[0] != 144) g_fail |= 2;   /* adapter 1, still exclusive at 144 Hz */
        if (g_devvt[16] != (void*)dev_reset) g_fail |= 4;                          /* the device is left alone */
        if (GetWindowLongA(gw, -16) != st0) g_fail |= 8;                /* the window too */
        g_refuseAd1 = 1; g_cdCalls = 0;                                            /* refused: the default rate, then the adapter asked */
        if (((CreateDev)g_d3vt[16])(&g_d3, 0, 1, gw, 0x40, pp, &dev) != 0 || g_cdCalls != 3 || g_cdAd[0] != 1 || g_cdHz[0] != 144 ||
            g_cdAd[1] != 1 || g_cdHz[1] != 0 || g_cdAd[2] != 0 || g_cdHz[2] != 144) g_fail |= 16;
        ExitProcess(g_fail);
    }

    w = CreateWindowExA(0, "STATIC", "smoke", 0x10000000, 10, 20, 300, 200, 0, 0, 0, 0);
    if (!w) ExitProcess(12);
    if (!SetWindowPos(w, 0, 30, 40, 320, 240, 0x14)) g_fail |= 1;
    ShowWindow(w, 5);
    SetWindowLongA(w, -16, 0x10C00000);
    if (!DestroyWindow(w)) g_fail |= 2;

    memset(dm, 0, sizeof dm);
    *(unsigned short*)(dm + 36) = 156;
    if (EnumDisplaySettingsA(0, (DWORD)-1, dm))
        if (ChangeDisplaySettingsExA(0, dm, 0, 2 /* CDS_TEST */, 0) != 0) g_fail |= 4;
    memset(dm, 0, sizeof dm);
    *(unsigned short*)(dm + 36) = 156;
    if (!EnumDisplaySettingsA(0, (DWORD)-2, dm)) ExitProcess(13);           /* the target: the saved mode */
    g_tw = *(DWORD*)(dm + 108); g_th = *(DWORD*)(dm + 112);
    if (g_tw == 640 && g_th == 480) ExitProcess(14);                       /* nothing to emulate on this PC */

    for (i = 0; i < 40; i++) g_svt[i] = (void*)s_ok;
    g_svt[2] = (void*)s_release; g_svt[12] = (void*)s_getattached; g_svt[5] = (void*)s_blt; g_svt[11] = (void*)s_flip; g_svt[22] = (void*)s_desc;
    g_svt[25] = (void*)s_lock; g_svt[32] = (void*)s_unlock;
    for (i = 0; i < 30; i++) g_dvt[i] = (void*)s_ok;
    g_dvt[0] = (void*)d_3; g_dvt[20] = (void*)d_3; g_dvt[21] = (void*)d_setmode; g_dvt[6] = (void*)d_create; g_dvt[12] = (void*)d_getmode;
    hook(&g_dobj, 7);
    if (g_dvt[21] == (void*)d_setmode) g_fail |= 8;                       /* entry must now be the module's */

    if (g_excl) {                                   /* Mode=exclusive: exclusive fullscreen is DXWrapper's own; the module only logs */
        if (((SetMode5)g_dvt[21])(&g_dobj, 640, 480, 16, 0, 0) != 0 || g_askW != 640 || g_askH != 480) g_fail |= 16;   /* not emulated */
        ExitProcess(g_fail);
    }
    /* the video asks for 640x480x16: DXWrapper must get the target, the game must see 640x480 */
    if (((SetMode5)g_dvt[21])(&g_dobj, 640, 480, 16, 0, 0) != 0 || g_askW != g_tw || g_askH != g_th) g_fail |= 16;
    memset(desc, 0, sizeof desc); *(DWORD*)desc = 124;
    ((Fn2)g_dvt[12])(&g_dobj, desc);
    if (*(DWORD*)(desc + 12) != 640 || *(DWORD*)(desc + 8) != 480 || *(int*)(desc + 16) != 1280) g_fail |= 32;

    /* primary: the real one is created, plus the private 640x480 surface */
    memset(desc, 0, sizeof desc); *(DWORD*)desc = 124; *(DWORD*)(desc + 4) = 0x21; *(DWORD*)(desc + 104) = 0x218; *(DWORD*)(desc + 20) = 1;
    if (((Create)g_dvt[6])(&g_dobj, desc, &surf, 0) != 0 || surf != &g_prim || g_createdS != 1) g_fail |= 64;
    memset(desc, 0, sizeof desc); *(DWORD*)desc = 124;
    ((Fn2)g_svt[22])(&g_prim, desc);
    if (*(DWORD*)(desc + 12) != 640 || *(DWORD*)(desc + 8) != 480) g_fail |= 128;

    /* 10 video frames: Lock/Unlock of the primary */
    for (i = 0; i < 10; i++) {
        memset(desc, 0, sizeof desc); *(DWORD*)desc = 124;
        if (((Lock)g_svt[25])(&g_prim, 0, desc, 1, 0) != 0 || *(DWORD*)(desc + 12) != 640) g_fail |= 256;
        ((Fn2)g_svt[32])(&g_prim, 0);
    }
    if (g_lockS != 10 || g_lockP != 0 || g_unlockS != 10) g_fail |= 512;
    {   /* the 4:3 rectangle, as dc_fit43 */
        unsigned rw, rh, rx, ry;
        if (g_win) { rw = g_tw; rh = g_th; }                               /* windowed: the 800x600 client is 4:3, so the whole primary */
        else if (g_tw * 3 >= g_th * 4) { rh = g_th; rw = (g_th * 4 / 3) & ~1u; } else { rw = g_tw & ~1u; rh = (rw * 3 / 4) & ~1u; }
        rx = ((g_tw - rw) / 2) & ~1u; ry = ((g_th - rh) / 2) & ~1u;
        if (g_stretch != 10 || g_fills != 1 || g_badBlt || g_dr[0] != (int)rx || g_dr[1] != (int)ry || g_dr[2] != (int)(rx + rw) || g_dr[3] != (int)(ry + rh)) g_fail |= 1024;
    }
    for (i = 0; i < 10; i++) ((Flip)g_svt[11])(&g_prim, 0, 0x1234);         /* Flip passes through */
    if (g_flip != 10) g_fail |= 2048;
    ((Fn1)g_svt[2])(&g_prim);                                              /* release: the private surface goes too */
    if (g_relS != 1) g_fail |= 4096;

    /* phase 1b: DXWrapper's fullscreen device becomes windowed on a borderless window covering the monitor */
    {
        unsigned char pp[56];
        void *dev = 0;
        int rc[4], mi[10];
        HWND gw = CreateWindowExA(0, "STATIC", "game", 0x90C00000 /* popup, visible, caption */, 10, 20, 300, 200, 0, 0, 0, 0);
        if (!gw) ExitProcess(15);
        g_fakeOld = (void*)GetWindowLongA(gw, -4);
        SetWindowLongA(gw, -4, (long)fake_dxw_proc);
        for (i = 0; i < 21; i++) g_d3vt[i] = (void*)s_ok;
        g_d3vt[4] = (void*)d3_gac; g_d3vt[15] = (void*)d3_gam; g_d3vt[16] = (void*)d3_cd;
        for (i = 0; i < 19; i++) g_devvt[i] = (void*)s_ok;
        g_devvt[16] = (void*)dev_reset; g_devvt[17] = (void*)dev_present; g_devvt[18] = (void*)dev_gbb;
        hook(&g_d3, 300);
        if (g_d3vt[16] == (void*)d3_cd) g_fail |= 8192;
        memset(pp, 0, sizeof pp);
        *(DWORD*)pp = g_tw; *(DWORD*)(pp + 4) = g_th; *(DWORD*)(pp + 8) = 22; *(DWORD*)(pp + 12) = 1; *(DWORD*)(pp + 24) = 1;
        *(HWND*)(pp + 28) = gw; *(DWORD*)(pp + 48) = 144; *(DWORD*)(pp + 52) = 1;
        if (((CreateDev)g_d3vt[16])(&g_d3, 0, 1, gw, 0x40, pp, &dev) != 0 || dev != &g_dev || g_cdCalls != 1 || g_cdWin[0] != 1 || g_cdHz[0] != 0) g_fail |= 16384;
        if (g_cdAd[0] != (g_run == 3 ? 1 : 0)) g_fail |= 16384;                    /* run 3: the adapter on [Display] Monitor */
        if (g_run == 3) {                               /* the exe's own move (its logo: 0,0 at another size) is kept over the chosen monitor */
            int wr[4], mm[10];
            mm[0] = 40;
            SetWindowPos(gw, (HWND)-1, 5, 6, 700, 500, 0x40);
            if (!GetWindowRect(gw, wr) || !GetMonitorInfoA(g_mainMon, mm) || wr[0] != mm[1] || wr[1] != mm[2] || wr[2] != mm[3] || wr[3] != mm[4]) g_fail |= 16384;
            {   int pt[2], o[2] = {0, 0};             /* the exe's SetCursorPos lands at the window's client origin + its position */
                ClientToScreen(gw, o);
                /* the exe reads its own coordinates back (the game keeps the pointer in its picture by read and put back) */
                if (GetForegroundWindow() == gw && SetCursorPos(7, 9) && GetCursorPos(pt) && (pt[0] != 7 || pt[1] != 9)) g_fail |= 16384;
                if (GetForegroundWindow() == gw && GetCursorPos(pt) && SetCursorPos(pt[0], pt[1]) && GetCursorPos(pt) && (pt[0] != 7 || pt[1] != 9)) g_fail |= 16384;
            }
        }
        if (g_devvt[16] == (void*)dev_reset) g_fail |= 32768;                       /* the device's Reset is hooked */
        mi[0] = 40;
        if (!g_win) {
            if (GetWindowLongA(gw, -16) & 0x00C00000) g_fail |= 65536;              /* caption gone */
            if (!GetWindowRect(gw, rc) || !GetMonitorInfoA(MonitorFromWindow(gw, 2), mi) ||
                rc[0] != mi[1] || rc[1] != mi[2] || rc[2] != mi[3] || rc[3] != mi[4]) g_fail |= 131072;   /* covers the monitor */
        } else {
            long st = GetWindowLongA(gw, -16);
            int cr[4];
            if ((st & 0x00C00000) != 0x00C00000 || (st & 0x80050000)) g_fail |= 65536;   /* caption; no popup, sizing frame, maximise box */
            if (!GetClientRect(gw, cr) || cr[2] != 800 || cr[3] != 600) g_fail |= 131072;   /* client = the remembered picture */
            SetWindowLongA(gw, -16, (long)0x80000000);                             /* as the exe does for its logo */
            st = GetWindowLongA(gw, -16);
            if ((st & 0x00C00000) != 0x00C00000 || (st & 0x80000000)) g_fail |= 65536;   /* kept windowed */
        }
        /* a windowed request (DXWrapper's probes) passes as it is */
        *(int*)(pp + 32) = 1; *(DWORD*)(pp + 48) = 0;
        ((CreateDev)g_d3vt[16])(&g_d3, 0, 1, gw, 0x40, pp, &dev);
        if (g_cdCalls != 2 || g_cdWin[1] != 1) g_fail |= 262144;
        /* refused: asked again exactly as DXWrapper asked (fullscreen, 144 Hz) */
        g_refuse = 1; *(int*)(pp + 32) = 0; *(DWORD*)(pp + 48) = 144;
        if (((CreateDev)g_d3vt[16])(&g_d3, 0, 1, gw, 0x40, pp, &dev) != 0 || g_cdCalls != 4 || g_cdWin[2] != 1 || g_cdWin[3] != 0 || g_cdHz[3] != 144) g_fail |= 524288;
        g_refuse = 0;
        /* Reset to fullscreen becomes windowed too */
        *(int*)(pp + 32) = 0; *(DWORD*)(pp + 48) = 144;
        if (((Fn2)g_devvt[16])(&g_dev, pp) != 0 || g_resetWin != 1) g_fail |= 1048576;
        /* the logo screen: the exe's StretchBlt at the video's 640x480 is redrawn 4:3 in the window */
        {   void *wdc = GetDC(gw), *mdc = CreateCompatibleDC(wdc), *bm = CreateCompatibleBitmap(wdc, 640, 480);
            SelectObject(mdc, bm);
            PatBlt(mdc, 0, 0, 640, 480, 0x00FF0062 /* WHITENESS: the logo */);
            if (!StretchBlt(wdc, 0, 0, 640, 480, mdc, 0, 0, 640, 480, 0x00CC0020)) g_fail |= 8388608;
            ReleaseDC(gw, wdc);
        }
        /* the renderer's frames: black at first, so the logo is written into them; the 7th shows the game */
        g_bbOn = 1;
        for (i = 0; i < 7; i++) {
            ((Flip)g_svt[11])(&g_prim, 0, 0x1234);
            if (i == 0 && (g_bbuf[24 * 64 + 32] & 0xFFFFFF) != 0xFFFFFF) g_fail |= 2097152;   /* white logo in the middle */
        }
        /* the overlay's WM_CLOSE is handled (as by the game's message loop), then the next Flip frees our copies */
        { unsigned char msg[28]; while (PeekMessageA(msg, 0, 0, 0, 1 /* PM_REMOVE */)) DispatchMessageA(msg); }
        ((Flip)g_svt[11])(&g_prim, 0, 0x1234);
        g_bbOn = 0;

        /* phase 2b: the renderer asks for 1024x768 (below the monitor, another aspect); windowed (2c): the window follows it */
        if (g_devvt[17] == (void*)dev_present) g_fail |= 16777216;                  /* the device's Present is hooked */
        if (g_win) {
            int cr[4];
            for (i = 0; i < 30; i++) g_rvt[i] = g_dvt[i];
            g_rvt[21] = (void*)d_setmode;
            hook(&g_robj, 207);
            if (((SetMode5)g_rvt[21])(&g_robj, 1024, 768, 32, 0, 0) != 0 || g_rW != 1024 || g_rH != 768) g_fail |= 33554432;
            SetWindowPos(gw, 0, 0, 0, 1024, 768, 0x14);                              /* as DXWrapper sizes it to the mode */
            if (!GetClientRect(gw, cr) || cr[2] != 1024 || cr[3] != 768 || !GetWindowRect(gw, rc) || (rc[0] == 0 && rc[1] == 0)) g_fail |= 134217728;   /* client 1024x768, centred */
            {   int x0 = rc[0], y0 = rc[1], ww = rc[2] - rc[0], wh = rc[3] - rc[1];
                SetWindowPos(gw, 0, x0 + 10, y0 + 10, ww, wh, 0x14);                 /* a move by a program: put back */
                if (!GetWindowRect(gw, rc) || rc[0] != x0 || rc[1] != y0) g_fail |= 268435456;
                SendMessageA(gw, 0x0231, 0, 0);                                      /* the player drags it: kept, */
                g_snap = 1;                                                          /* also against DXWrapper's snap */
                SetWindowPos(gw, 0, x0 + 10, y0 + 10, ww, wh, 0x14);
                g_snap = 0;
                SendMessageA(gw, 0x0232, 0, 0);
                if (!GetWindowRect(gw, rc) || rc[0] != x0 + 10 || rc[1] != y0 + 10) g_fail |= 1073741824;
                SetWindowPos(gw, 0, 0, 0, ww, wh, 0x14);                             /* later moves go back to the player's place */
                if (!GetWindowRect(gw, rc) || rc[0] != x0 + 10 || rc[1] != y0 + 10) g_fail |= 1073741824;
                {   int c0 = ShowCursor(0);                                          /* the game hides the pointer */
                    SendMessageA(gw, 0x0020, (unsigned)gw, 2 /* HTCAPTION */ | (0x0200 << 16));   /* over the title bar: shown */
                    if (ShowCursor(1) != 1) g_fail |= 1073741824;
                    ShowCursor(0);
                    SendMessageA(gw, 0x0020, (unsigned)gw, 1 /* HTCLIENT */ | (0x0200 << 16));    /* back over the picture: hidden as before */
                    if (ShowCursor(1) != c0) g_fail |= 1073741824;
                }
                ShowWindow(gw, 6 /* SW_MINIMIZE */);                                 /* minimised and restored: the same place */
                ShowWindow(gw, 9 /* SW_RESTORE */);
                if (!GetWindowRect(gw, rc) || rc[0] != x0 + 10 || rc[1] != y0 + 10) g_fail |= 1073741824; }
            ((PresentFn)g_devvt[17])(&g_dev, 0, 0, 0, 0);
            if (g_presNull != 1) g_fail |= 536870912;                                /* no rectangle: the client area is the picture */
            DestroyWindow(gw);
            goto after_2b;
        }
        for (i = 0; i < 30; i++) g_rvt[i] = g_dvt[i];
        g_rvt[21] = (void*)d_setmode;
        hook(&g_robj, 207);
        if (((SetMode5)g_rvt[21])(&g_robj, 1024, 768, 32, 0, 0) != 0 || g_rW != 1024 || g_rH != 768) g_fail |= 33554432;   /* not emulated */
        memset(dm, 0, sizeof dm);
        *(unsigned short*)(dm + 36) = 156;
        if (EnumDisplaySettingsA(0, (DWORD)-1, dm)) {
            *(DWORD*)(dm + 40) |= 0x00180000; *(DWORD*)(dm + 108) = 1024; *(DWORD*)(dm + 112) = 768;
            if (ChangeDisplaySettingsExA(0, dm, 0, 4 | 2 /* FULLSCREEN | TEST: harmless if not held */, 0) != 0) g_fail |= 67108864;
        }
        SetWindowPos(gw, 0, 0, 0, 1024, 768, 0x14);                                  /* as DXWrapper sizes it to the mode */
        if (!GetWindowRect(gw, rc) || !GetMonitorInfoA(MonitorFromWindow(gw, 2), mi) ||
            rc[0] != mi[1] || rc[1] != mi[2] || rc[2] != mi[3] || rc[3] != mi[4]) g_fail |= 134217728;  /* still over the monitor */
        {   int cr[4], ex[4];
            unsigned cw, ch;
            GetClientRect(gw, cr); cw = (unsigned)cr[2]; ch = (unsigned)cr[3];
            if (cw * 768u >= ch * 1024u) { ex[3] = (int)ch; ex[2] = (int)(ch * 1024u / 768u); } else { ex[2] = (int)cw; ex[3] = (int)(cw * 768u / 1024u); }
            ex[0] = ((int)cw - ex[2]) / 2; ex[1] = ((int)ch - ex[3]) / 2;
            ((PresentFn)g_devvt[17])(&g_dev, 0, 0, 0, 0);
            if (ex[2] == (int)cw && ex[3] == (int)ch) { if (g_presNull != 1) g_fail |= 268435456; }       /* same aspect: whole window */
            else if (g_pres != 1 || g_presDst[0] != ex[0] || g_presDst[1] != ex[1] || g_presDst[2] != ex[0] + ex[2] || g_presDst[3] != ex[1] + ex[3]) g_fail |= 268435456;
        }
        ((SetMode5)g_rvt[21])(&g_robj, g_tw, g_th, 32, 0, 0);                       /* back to the monitor's size */
        ((PresentFn)g_devvt[17])(&g_dev, 0, 0, 0, 0);
        if (g_rW != g_tw || g_pres != 2 || g_presNull < 1) g_fail |= 536870912;
        DestroyWindow(gw);
    after_2b: ;
    }

    Sleep(10500);                                                          /* one counts dump from the watcher */
    ExitProcess(g_fail);
}
