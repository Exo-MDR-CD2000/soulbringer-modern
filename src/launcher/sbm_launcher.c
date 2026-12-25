/* SoulbringerModern.exe: Soulbringer Modern's own launcher (docs/LAUNCHER_PLAN.md, phase 1, step E).
 *
 * A separate exe next to GOG's Soulbringer.exe (never replaced). Standard Windows controls with the
 * launcher banner (docs/branding/launcher_banner.svg) across the top (6.1, D1). Phase 1: the Play
 * page (monitor, resolution, display mode, the checks of 6.2) and Play, which writes
 *   - SoulbringerModern.ini [Display] Mode, and [Display] Monitor when the display module is
 *     installed (D2 (b): the module puts the game on that monitor, step E5), in place (6.3);
 *   - %APPDATA%\GOG\SoulBringer\LauncherConfig.ini as GOG's patch.dll writes it (E3), EAX=0;
 *   - data\devopt.ini only if missing (20 bytes; the game only needs it to exist, step A);
 * and starts <its folder>\SoulbringeVCnoeax.exe in its folder with an empty command line, as
 * patch.dll does (E4), then closes.
 * Not yet (step E2): the resolution list from the renderer's mode list; Device and GraphicsMode are
 * kept as the last start wrote them.
 *
 * Saves page (2026-12-25, the user's request; the game itself cannot delete a save): the five rows of
 * data\save\save.dat; Delete makes a row the game's own empty row and moves its slot's three files into
 * SoulbringerModern\deleted_saves\<date> slot<N> <name>\ (with the record and save.dat as they were), only
 * while the game is closed; the slot folder itself stays (the game cannot make it again). launcher_saves.inc.
 *
 * --write-config: does Play's writes without starting the game, then exits (smoke test).
 * --detect: builds the renderers' device list as the game does at start, so that D3d7Lib.dll writes
 *   SoulbringerModern\devices.txt (run by the launcher itself in a child process when that file is missing).
 *
 * Rules (6.5, 6.7): no C runtime, ordinary imports only (kernel32, user32, gdi32, comctl32, ole32),
 * no packing, no hooks, nothing loaded into other processes, no admin rights, no network. */

#define WINAPI __stdcall
#define CALLBACK __stdcall
typedef unsigned int   DWORD, UINT;
typedef unsigned short WORD;
typedef unsigned char  BYTE;
typedef int            BOOL;
typedef long           LONG, HRESULT;
typedef void          *HANDLE, *HWND, *HINSTANCE, *HMODULE, *HDC, *HFONT, *HBRUSH, *HBITMAP, *HGDIOBJ,
                      *HICON, *HCURSOR, *HMONITOR, *HMENU, *FARPROC;
typedef unsigned int   WPARAM;
typedef long           LPARAM, LRESULT;
typedef LRESULT (CALLBACK *WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct { LONG left, top, right, bottom; } RECT;
typedef struct { LONG x, y; } POINT;
typedef struct { HWND hwnd; UINT message; WPARAM wParam; LPARAM lParam; DWORD time; POINT pt; DWORD priv; } MSG;
typedef struct { UINT cbSize, style; WNDPROC proc; int cls, wnd; HINSTANCE inst; HICON icon; HCURSOR cur;
                 HBRUSH bg; const char *menu, *name; HICON iconSm; } WNDCLASSEXA;
typedef struct { HDC hdc; BOOL erase; RECT rc; BOOL restore, incUpdate; BYTE res[32]; } PAINTSTRUCT;
typedef struct { DWORD cbSize; RECT rcMonitor, rcWork; DWORD flags; char device[32]; } MONITORINFOEXA;
typedef struct { DWORD cb; char name[32], string[128]; DWORD flags; char id[128], key[128]; } DISPLAY_DEVICEA;
typedef struct { LONG height, width, esc, orient, weight; BYTE italic, underline, strike, charset, outPrec,
                 clipPrec, quality, pitch; char face[32]; } LOGFONTA;
typedef struct { UINT cbSize; int border, scrollW, scrollH, capW, capH; LOGFONTA capFont; int smCapW, smCapH;
                 LOGFONTA smCapFont; int menuW, menuH; LOGFONTA menuFont, statusFont, msgFont; int padded; } NONCLIENTMETRICSA;
typedef struct { DWORD size; LONG w, h; WORD planes, bpp; DWORD compr, imgSize; LONG xppm, yppm; DWORD clrUsed, clrImp; } BITMAPINFOHEADER;
typedef struct { DWORD size, usage, pid; void *heap; DWORD mod, threads, parent; LONG pri; DWORD flags; char exe[260]; } PROCESSENTRY32;
typedef struct { DWORD cb; char *res, *desk, *title; DWORD x, y, w, h, cx, cy, fill, flags; WORD show, res2;
                 BYTE *res3; HANDLE in, out, err; } STARTUPINFOA;
typedef struct { HANDLE proc, thread; DWORD pid, tid; } PROCESS_INFORMATION;
typedef struct { POINT res, maxSize, maxPos, minTrack, maxTrack; } MINMAXINFO;
typedef struct { DWORD d1; WORD d2, d3; BYTE d4[8]; } GUID;
typedef struct { int x, y, w, h; } WICRect;
typedef unsigned short WCHAR;
typedef struct { UINT type, id, item, action, state; HWND wnd; HDC dc; RECT rc; DWORD data; } DRAWITEMSTRUCT;
typedef struct { UINT type, id, item, width, height; DWORD data; } MEASUREITEMSTRUCT;

#define IMP __declspec(dllimport)
IMP HMODULE WINAPI GetModuleHandleA(const char*);
IMP DWORD   WINAPI GetModuleFileNameA(HMODULE, char*, DWORD);
IMP FARPROC WINAPI GetProcAddress(HMODULE, const char*);
IMP HMODULE WINAPI LoadLibraryA(const char*);
IMP BOOL    WINAPI FreeLibrary(HMODULE);
IMP BOOL    WINAPI SetCurrentDirectoryA(const char*);
IMP DWORD   WINAPI WaitForSingleObject(HANDLE, DWORD);
IMP BOOL    WINAPI GetExitCodeProcess(HANDLE, DWORD*);
IMP BOOL    WINAPI TerminateProcess(HANDLE, UINT);
IMP void    WINAPI ExitProcess(UINT);
IMP const char* WINAPI GetCommandLineA(void);
IMP HANDLE  WINAPI CreateFileA(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
IMP BOOL    WINAPI ReadFile(HANDLE, void*, DWORD, DWORD*, void*);
IMP BOOL    WINAPI WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
IMP BOOL    WINAPI CloseHandle(HANDLE);
IMP DWORD   WINAPI GetFileSize(HANDLE, DWORD*);
IMP DWORD   WINAPI GetFileAttributesA(const char*);
IMP BOOL    WINAPI CreateDirectoryA(const char*, void*);
IMP BOOL    WINAPI CopyFileA(const char*, const char*, BOOL);
IMP BOOL    WINAPI MoveFileExA(const char*, const char*, DWORD);
IMP BOOL    WINAPI DeleteFileA(const char*);
IMP DWORD   WINAPI GetEnvironmentVariableA(const char*, char*, DWORD);
IMP BOOL    WINAPI CreateProcessA(const char*, char*, void*, void*, BOOL, DWORD, void*, const char*, STARTUPINFOA*, PROCESS_INFORMATION*);
IMP HANDLE  WINAPI GetProcessHeap(void);
IMP void*   WINAPI HeapAlloc(HANDLE, DWORD, DWORD);
IMP BOOL    WINAPI HeapFree(HANDLE, DWORD, void*);
IMP HANDLE  WINAPI FindResourceA(HMODULE, const char*, const char*);
IMP HANDLE  WINAPI LoadResource(HMODULE, HANDLE);
IMP void*   WINAPI LockResource(HANDLE);
IMP DWORD   WINAPI SizeofResource(HMODULE, HANDLE);
IMP HANDLE  WINAPI CreateToolhelp32Snapshot(DWORD, DWORD);
IMP BOOL    WINAPI Process32First(HANDLE, PROCESSENTRY32*);
IMP BOOL    WINAPI Process32Next(HANDLE, PROCESSENTRY32*);
IMP int     WINAPI lstrcmpiA(const char*, const char*);
IMP int     WINAPI MulDiv(int, int, int);
IMP DWORD   WINAPI GetLastError(void);
IMP DWORD   WINAPI GetTimeZoneInformation(void*);   /* TIME_ZONE_INFORMATION: 172 bytes, Bias (minutes) at 0, DaylightBias at 168 */

IMP int     __cdecl wsprintfA(char*, const char*, ...);
IMP WORD    WINAPI RegisterClassExA(const WNDCLASSEXA*);
IMP HWND    WINAPI CreateWindowExA(DWORD, const char*, const char*, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, void*);
IMP LRESULT WINAPI DefWindowProcA(HWND, UINT, WPARAM, LPARAM);
IMP BOOL    WINAPI GetMessageA(MSG*, HWND, UINT, UINT);
IMP BOOL    WINAPI TranslateMessage(const MSG*);
IMP LRESULT WINAPI DispatchMessageA(const MSG*);
IMP BOOL    WINAPI IsDialogMessageA(HWND, MSG*);
IMP void    WINAPI PostQuitMessage(int);
IMP BOOL    WINAPI ShowWindow(HWND, int);
IMP BOOL    WINAPI UpdateWindow(HWND);
IMP BOOL    WINAPI DestroyWindow(HWND);
IMP HCURSOR WINAPI LoadCursorA(HINSTANCE, const char*);
IMP HANDLE  WINAPI LoadImageA(HINSTANCE, const char*, UINT, int, int, UINT);
IMP LRESULT WINAPI SendMessageA(HWND, UINT, WPARAM, LPARAM);
IMP BOOL    WINAPI SetWindowPos(HWND, HWND, int, int, int, int, UINT);
IMP BOOL    WINAPI GetClientRect(HWND, RECT*);
IMP BOOL    WINAPI GetWindowRect(HWND, RECT*);
IMP HDC     WINAPI BeginPaint(HWND, PAINTSTRUCT*);
IMP BOOL    WINAPI EndPaint(HWND, const PAINTSTRUCT*);
IMP BOOL    WINAPI InvalidateRect(HWND, const RECT*, BOOL);
IMP int     WINAPI MessageBoxA(HWND, const char*, const char*, UINT);
IMP int     WINAPI MessageBoxW(HWND, const WCHAR*, const WCHAR*, UINT);
IMP BOOL    WINAPI EnumDisplayMonitors(HDC, const RECT*, BOOL (CALLBACK*)(HMONITOR, HDC, RECT*, LPARAM), LPARAM);
IMP BOOL    WINAPI GetMonitorInfoA(HMONITOR, MONITORINFOEXA*);
IMP HMONITOR WINAPI MonitorFromPoint(POINT, DWORD);
IMP BOOL    WINAPI EnumDisplayDevicesA(const char*, DWORD, DISPLAY_DEVICEA*, DWORD);
IMP BOOL    WINAPI EnumDisplaySettingsA(const char*, DWORD, void*);   /* DEVMODEA: 156 bytes, dmSize at 36, width at 108, height at 112 */
IMP BOOL    WINAPI SystemParametersInfoA(UINT, UINT, void*, UINT);
IMP BOOL    WINAPI SetWindowTextA(HWND, const char*);
IMP BOOL    WINAPI SetWindowTextW(HWND, const WCHAR*);
IMP BOOL    WINAPI EnableWindow(HWND, BOOL);
IMP HBRUSH  WINAPI GetSysColorBrush(int);
IMP DWORD   WINAPI GetSysColor(int);
IMP int     WINAPI FillRect(HDC, const RECT*, HBRUSH);
IMP HWND    WINAPI GetDlgItem(HWND, int);
IMP BOOL    WINAPI AdjustWindowRectEx(RECT*, DWORD, BOOL, DWORD);
IMP HWND    WINAPI SetFocus(HWND);
IMP BOOL    WINAPI IsWindowEnabled(HWND);
IMP int     WINAPI DrawTextA(HDC, const char*, int, RECT*, UINT);
IMP BOOL    WINAPI DrawFocusRect(HDC, const RECT*);

IMP HFONT   WINAPI CreateFontIndirectA(const LOGFONTA*);
IMP BOOL    WINAPI DeleteObject(HGDIOBJ);
IMP HGDIOBJ WINAPI SelectObject(HDC, HGDIOBJ);
IMP HDC     WINAPI CreateCompatibleDC(HDC);
IMP BOOL    WINAPI DeleteDC(HDC);
IMP HBITMAP WINAPI CreateDIBSection(HDC, const void*, UINT, void**, HANDLE, DWORD);
IMP BOOL    WINAPI BitBlt(HDC, int, int, int, int, HDC, int, int, DWORD);
IMP BOOL    WINAPI StretchBlt(HDC, int, int, int, int, HDC, int, int, int, int, DWORD);
IMP int     WINAPI SetStretchBltMode(HDC, int);
IMP DWORD   WINAPI SetBkColor(HDC, DWORD);
IMP DWORD   WINAPI SetTextColor(HDC, DWORD);
IMP int     WINAPI SetBkMode(HDC, int);

typedef struct { DWORD size, icc; } INITCOMMONCONTROLSEX;
IMP BOOL    WINAPI InitCommonControlsEx(const INITCOMMONCONTROLSEX*);
IMP HRESULT WINAPI CoInitializeEx(void*, DWORD);
IMP HRESULT WINAPI CoCreateInstance(const GUID*, void*, DWORD, const GUID*, void**);

/* no C runtime: the compiler may still emit these for struct copies and zeroing */
void *memset(void *d, int c, unsigned n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
int _fltused;   /* the one floating-point argument (WIC's alpha threshold, 0.0) makes the compiler ask for it */

#include "launcher_core.inc"
#include "launcher_saves.inc"  /* the game's save list (the Saves page) */

#ifndef SBM_VERSION
#define SBM_VERSION "?"
#endif
#include "../settings_table.inc"   /* the in-game menu's settings table: the settings tabs (phase 2) */
#include "launcher_rows.inc"

/* ===================================================================== state */

#define IDC_NAV      100
#define IDC_HSCREEN  101
#define IDC_LMON     102
#define IDC_MON      103
#define IDC_LRES     104
#define IDC_RES      105
#define IDC_LMODE    106
#define IDC_BORDERLESS 107
#define IDC_WINDOWED 108
#define IDC_EXCLUSIVE 109
#define IDC_MODENOTE 110
#define IDC_HCHECKS  111
#define IDC_CHECKS   112
#define IDC_ABOUT    113
#define IDC_VERSION  114
#define IDC_DMON     115   /* the monitor row's description */
#define IDC_DRES     116
#define IDC_SHEAD    190   /* the Saves page: heading, list, note, Delete */
#define IDC_SLIST    191
#define IDC_SNOTE    192
#define IDC_SDEL     193
#define IDOK_PLAY    1     /* IDOK: Enter plays */
#define IDCANCEL_CLOSE 2   /* IDCANCEL: Esc closes */

#define BANNER_W 900       /* the banner's size at 100 % scaling (docs/branding/launcher_banner.svg) */
#define BANNER_H 96
#define NAV_W    170
#define BAR_H    56        /* the bottom bar with Play and Close */

#define MAXMON 16
typedef struct { char dev[32]; RECT rc; int primary; char model[64]; } Mon;

static HINSTANCE g_inst;
static HWND  g_wnd;
static char  g_dir[300];          /* the launcher's (= the game's) folder, ending in '\' */
static char  g_ini[320];          /* <folder>\SoulbringerModern.ini */
static char  g_cfgPath[300];      /* %APPDATA%\GOG\SoulBringer\LauncherConfig.ini */
static Mon   g_mon[MAXMON];
static int   g_nmon;
static int   g_dpi = 96;
static HFONT g_font, g_head;
static int   g_page;              /* 0 Play, 1..g_ntabs the settings tabs, g_ntabs + 1 Saves, g_ntabs + 2 About */
static int   g_module;            /* the display module is installed (0f): scripts\sbm_display.asi + LoadPlugins = 1 */
static int   g_hasMod;            /* Soulbringer Modern is installed (data\Stealth\Render\D3d7Lib_orig.dll) */
static int   g_hasGame;           /* SoulbringeVCnoeax.exe is in the folder */
static int   g_running;           /* the game is running */
static int   g_haveCfg;           /* LauncherConfig.ini has Device and GraphicsMode */
static LcCfg g_cfg;
static int   g_mode;              /* 0 borderless, 1 windowed, 2 exclusive */
static char  g_monWant[64];       /* [Display] Monitor as read */
static LcDevs g_devs;             /* SoulbringerModern\devices.txt, written by D3d7Lib.dll after the renderer's Detect (E2) */
static int   g_haveDevs;          /* it was read and has a T&L device to start with */
static int   g_devRec = -1;       /* that device: LauncherConfig.ini Device (lc_pick_device) */
static int   g_detectRun, g_detectCode;   /* ensure_devices ran --detect at this start; its exit code (records) */
static int   g_resW, g_resH;      /* the resolution wanted: the last start's, then the player's choice; 0 = the monitor's */
static unsigned g_sizes[64];      /* the resolution list shown (w << 16 | h) */
static int   g_nsizes;

/* the banner: the PNG resource decoded by WIC once, scaled for the DPI into a DIB */
static void *g_wicSrc;            /* IWICBitmapSource* (the decoded frame converted to 32bpp BGR) */
static void *g_wicFactory;
static HBITMAP g_bmp;
static int   g_bmpW, g_bmpH;

static int S(int v) { return MulDiv(v, g_dpi, 96); }

/* ===================================================================== files */

static char *file_read(const char *p, int *n, int extra) {
    HANDLE f = CreateFileA(p, 0x80000000 /*GENERIC_READ*/, 1 | 2, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    DWORD sz, got = 0;
    char *b;
    *n = 0;
    if (f == (HANDLE)-1) return 0;
    sz = GetFileSize(f, 0);
    if (sz == (DWORD)-1 || sz > 4 * 1024 * 1024) { CloseHandle(f); return 0; }
    b = HeapAlloc(GetProcessHeap(), 0, sz + extra + 1);
    if (b && !ReadFile(f, b, sz, &got, 0)) got = 0;
    CloseHandle(f);
    if (!b) return 0;
    b[got] = 0;
    *n = (int)got;
    return b;
}
static void heap_free(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
static void *heap_alloc(DWORD n) { return HeapAlloc(GetProcessHeap(), 8 /*HEAP_ZERO_MEMORY*/, n); }

/* writes through a temporary file and replaces the target, so a failed write never leaves half a file */
static int file_write(const char *p, const char *b, int n) {
    char tmp[340];
    HANDLE f;
    DWORD w = 0;
    wsprintfA(tmp, "%s.sbmtmp", p);
    f = CreateFileA(tmp, 0x40000000 /*GENERIC_WRITE*/, 0, 0, 2 /*CREATE_ALWAYS*/, 0x80, 0);
    if (f == (HANDLE)-1) return 0;
    if (!WriteFile(f, b, (DWORD)n, &w, 0) || (int)w != n) { CloseHandle(f); DeleteFileA(tmp); return 0; }
    CloseHandle(f);
    if (!MoveFileExA(tmp, p, 1 | 2 /*REPLACE_EXISTING | COPY_ALLOWED*/)) { DeleteFileA(tmp); return 0; }
    return 1;
}
static int exists(const char *p) { return GetFileAttributesA(p) != (DWORD)-1; }

/* a copy of the player's file before the launcher's first change, once (never overwritten) */
static void backup_once(const char *p) {
    char b[340];
    wsprintfA(b, "%s.before-launcher", p);
    if (exists(p) && !exists(b)) CopyFileA(p, b, 1);
}

/* ===================================================================== what is installed */

static int game_running(void) {
    PROCESSENTRY32 e;
    HANDLE s = CreateToolhelp32Snapshot(2 /*TH32CS_SNAPPROCESS*/, 0);
    int r = 0;
    if (s == (HANDLE)-1) return 0;
    memset(&e, 0, sizeof e);
    e.size = sizeof e;
    if (Process32First(s, &e)) do {
        if (!lstrcmpiA(e.exe, "SoulbringeVCnoeax.exe") || !lstrcmpiA(e.exe, "SoulbringeVC.exe")) r = 1;
    } while (!r && Process32Next(s, &e));
    CloseHandle(s);
    return r;
}

/* one check line: ok, its text */
typedef struct { int ok; char text[160]; } Check;
static Check g_chk[8];
static int   g_nchk;
static void check(int ok, const char *t) {
    if (g_nchk < 8) { g_chk[g_nchk].ok = ok; lc_strcpy_n(g_chk[g_nchk].text, t, sizeof g_chk[0].text); g_nchk++; }
}

static void read_state(void) {
    char p[340], v[64], *t;
    int n, dd7 = 0, spa = 0, plug = 0, haveDxw;
    g_nchk = 0;
    wsprintfA(p, "%sSoulbringeVCnoeax.exe", g_dir);
    g_hasGame = exists(p);
    wsprintfA(p, "%sdata\\Stealth\\Render\\D3d7Lib_orig.dll", g_dir);
    g_hasMod = exists(p) && exists(g_ini);
    g_running = game_running();
    /* dxwrapper.ini: the settings the game needs (6.2); keys looked up in any section */
    wsprintfA(p, "%sdxwrapper.ini", g_dir);
    t = file_read(p, &n, 0);
    haveDxw = t != 0;
    if (t) {
        if (lc_ini_any(t, n, "Dd7to9", v, sizeof v)) dd7 = lc_atoi(v, 0) == 1;
        if (lc_ini_any(t, n, "SingleProcAffinity", v, sizeof v)) spa = lc_atoi(v, 0) == 1;
        if (lc_ini_any(t, n, "LoadPlugins", v, sizeof v)) plug = lc_atoi(v, 0) == 1;
        heap_free(t);
    }
    wsprintfA(p, "%sscripts\\sbm_display.asi", g_dir);
    g_module = exists(p) && plug;
    /* our settings */
    g_mode = 0; g_monWant[0] = 0;
    t = file_read(g_ini, &n, 0);
    if (t) {
        if (lc_ini_get(t, n, "Display", "Mode", v, sizeof v)) g_mode = lc_mode_index(v);
        lc_ini_get(t, n, "Display", "Monitor", g_monWant, sizeof g_monWant);
        heap_free(t);
    }
    if (!g_module) g_mode = 2;     /* without the module only exclusive fullscreen exists (0f) */
    /* the last start's device and mode */
    t = file_read(g_cfgPath, &n, 0);
    g_haveCfg = t && lc_launcher_read(t, n, &g_cfg);
    if (!t) { g_cfg.texel = g_cfg.spin = 0; }
    heap_free(t);
    g_cfg.eax = 0;                 /* the EAX exe cannot start (6.2): always the no-EAX game */
    /* the renderer's devices and modes (E2) */
    wsprintfA(p, "%sSoulbringerModern\\devices.txt", g_dir);
    t = file_read(p, &n, 0);
    g_haveDevs = t && lc_devices_parse(t, n, &g_devs) && (g_devRec = lc_pick_device(&g_devs)) >= 0;
    heap_free(t);
    g_resW = g_resH = 0;
    if (g_haveDevs && g_haveCfg) {  /* the last start's size, when it was a 32-bit mode (of any record: the size is what counts) */
        int w, h, b;
        if (lc_mode_size(&g_devs, g_cfg.dev, g_cfg.mode, &w, &h, &b) && b == 32) { g_resW = w; g_resH = h; }
    }

    check(g_hasGame, g_hasGame ? "Game found: SoulbringeVCnoeax.exe" : "SoulbringeVCnoeax.exe is not in this folder: put SoulbringerModern.exe in the game folder");
    check(g_hasMod, g_hasMod ? "Soulbringer Modern is installed (DX7 renderer)" : "Soulbringer Modern is not installed here: run install.bat first");
    check(haveDxw && dd7 && spa, !haveDxw ? "DXWrapper is not installed (dxwrapper.ini missing)"
          : dd7 && spa ? "DXWrapper is set up (Dd7to9, SingleProcAffinity)"
          : "dxwrapper.ini needs Dd7to9 = 1 and SingleProcAffinity = 1");
    check(g_module, g_module ? "Display module installed: borderless, windowed and the monitor choice"
          : "Display module not installed (scripts\\sbm_display.asi with LoadPlugins = 1): exclusive fullscreen on the main monitor only");
    if (g_haveDevs && g_haveCfg && !lc_is_dx7(&g_devs, g_cfg.dev)) {   /* a Dx6: or software entry chosen in the game's own launcher */
        char m[160];
        wsprintfA(m, "The last start used a renderer the mod does not support (Device %d, not DX7): Play switches to the DX7 renderer", g_cfg.dev);
        check(0, m);
    }
    if (g_haveDevs) check(1, g_detectRun ? "Renderer devices and resolutions detected" : "Renderer devices and resolutions known");
    else check(g_haveCfg, g_haveCfg ? "Resolutions not known yet: they are listed after the game's next start (the last start's mode is kept)"
                                    : "The renderer's devices could not be detected: check that the DX7 renderer and DXWrapper are installed (install.bat)");
    if (g_running) check(0, "The game is already running");
}

/* ===================================================================== monitors */

static BOOL CALLBACK mon_cb(HMONITOR m, HDC dc, RECT *r, LPARAM lp) {
    MONITORINFOEXA mi;
    DISPLAY_DEVICEA dd;
    Mon *o;
    (void)dc; (void)r; (void)lp;
    if (g_nmon >= MAXMON) return 0;
    memset(&mi, 0, sizeof mi);
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoA(m, &mi)) return 1;
    o = &g_mon[g_nmon++];
    lc_strcpy_n(o->dev, mi.device, sizeof o->dev);
    o->rc = mi.rcMonitor;
    o->primary = (mi.flags & 1) != 0;
    o->model[0] = 0;
    memset(&dd, 0, sizeof dd);
    dd.cb = sizeof dd;
    if (EnumDisplayDevicesA(mi.device, 0, &dd, 0) && dd.string[0] && lstrcmpiA(dd.string, "Generic PnP Monitor"))
        lc_strcpy_n(o->model, dd.string, sizeof o->model);
    return 1;
}
static void list_monitors(void) {
    int i, j;
    Mon t;
    g_nmon = 0;
    EnumDisplayMonitors(0, 0, mon_cb, 0);
    for (i = 1; i < g_nmon; i++)                     /* by device name: DISPLAY1, DISPLAY2, ... */
        for (j = i; j > 0 && lstrcmpiA(g_mon[j - 1].dev, g_mon[j].dev) > 0; j--) { t = g_mon[j]; g_mon[j] = g_mon[j - 1]; g_mon[j - 1] = t; }
}
static const char *short_dev(const char *d) { return (d[0] == '\\' && d[1] == '\\' && d[2] == '.' && d[3] == '\\') ? d + 4 : d; }

/* ===================================================================== banner (WIC) */

static const GUID CLSID_WICImagingFactory = { 0xcacaf262, 0x9370, 0x4615, { 0xa1, 0x3b, 0x9f, 0x55, 0x39, 0xda, 0x4c, 0x0a } };
static const GUID IID_IWICImagingFactory  = { 0xec5ec8a9, 0xc395, 0x4314, { 0x9c, 0x77, 0x54, 0xd7, 0xa9, 0x35, 0xff, 0x70 } };
static const GUID WICPixelFormat32bppBGR  = { 0x6fddc324, 0x4e03, 0x4bfe, { 0xb1, 0x85, 0x3d, 0x77, 0x76, 0x8d, 0xc9, 0x0e } };
typedef HRESULT (WINAPI *ComFn)();
#define VT(o, i) (((ComFn*)*(void**)(o))[i])
static void com_release(void *o) { if (o) ((DWORD (WINAPI*)(void*))VT(o, 2))(o); }

/* decodes the PNG resource (101) once into g_wicSrc */
static void banner_load(void) {
    HANDLE r = FindResourceA(0, (const char*)101, (const char*)10 /*RT_RCDATA*/);
    void *data, *stream = 0, *dec = 0, *frame = 0, *conv = 0;
    DWORD size;
    if (!r || CoCreateInstance(&CLSID_WICImagingFactory, 0, 1 /*CLSCTX_INPROC_SERVER*/, &IID_IWICImagingFactory, &g_wicFactory) < 0) return;
    data = LockResource(LoadResource(0, r));
    size = SizeofResource(0, r);
    if (!data || ((HRESULT (WINAPI*)(void*, void**))VT(g_wicFactory, 14))(g_wicFactory, &stream) < 0) return;    /* CreateStream */
    if (((HRESULT (WINAPI*)(void*, void*, DWORD))VT(stream, 16))(stream, data, size) >= 0                         /* InitializeFromMemory */
        && ((HRESULT (WINAPI*)(void*, void*, const GUID*, DWORD, void**))VT(g_wicFactory, 4))(g_wicFactory, stream, 0, 0, &dec) >= 0   /* CreateDecoderFromStream */
        && ((HRESULT (WINAPI*)(void*, UINT, void**))VT(dec, 13))(dec, 0, &frame) >= 0                             /* GetFrame */
        && ((HRESULT (WINAPI*)(void*, void**))VT(g_wicFactory, 10))(g_wicFactory, &conv) >= 0                     /* CreateFormatConverter */
        && ((HRESULT (WINAPI*)(void*, void*, const GUID*, DWORD, void*, double, DWORD))VT(conv, 8))(conv, frame, &WICPixelFormat32bppBGR, 0, 0, 0.0, 0) >= 0)
        { g_wicSrc = conv; conv = 0; }
    com_release(conv); com_release(frame); com_release(dec);
    /* the stream reads the resource in place; the resource lives as long as the exe, so it is kept */
}

/* the banner scaled to w x h (Fant, WIC's averaging scaler) into g_bmp */
static void banner_scale(int w, int h) {
    void *sc = 0, *bits = 0;
    BITMAPINFOHEADER bi;
    WICRect all;
    if (g_bmp && g_bmpW == w && g_bmpH == h) return;
    if (g_bmp) { DeleteObject(g_bmp); g_bmp = 0; }
    if (!g_wicSrc || w <= 0 || h <= 0) return;
    memset(&bi, 0, sizeof bi);
    bi.size = sizeof bi; bi.w = w; bi.h = -h; bi.planes = 1; bi.bpp = 32;
    g_bmp = CreateDIBSection(0, &bi, 0, &bits, 0, 0);
    if (!g_bmp) return;
    all.x = 0; all.y = 0; all.w = w; all.h = h;
    if (((HRESULT (WINAPI*)(void*, void**))VT(g_wicFactory, 11))(g_wicFactory, &sc) >= 0                          /* CreateBitmapScaler */
        && ((HRESULT (WINAPI*)(void*, void*, UINT, UINT, DWORD))VT(sc, 8))(sc, g_wicSrc, (UINT)w, (UINT)h, 3 /*Fant*/) >= 0
        && ((HRESULT (WINAPI*)(void*, const WICRect*, UINT, UINT, void*))VT(sc, 7))(sc, &all, (UINT)w * 4, (UINT)(w * 4 * h), bits) >= 0)
        { g_bmpW = w; g_bmpH = h; }
    else { DeleteObject(g_bmp); g_bmp = 0; }
    com_release(sc);
}

/* the banner across the top: drawn at its own shape; a wider window gets its right edge (night sky)
   stretched to fill the rest */
static void banner_paint(HDC dc, int cw) {
    int h = S(BANNER_H), w = S(BANNER_W);
    HDC m;
    RECT r;
    banner_scale(w, h);
    if (!g_bmp) { r.left = 0; r.top = 0; r.right = cw; r.bottom = h; FillRect(dc, &r, GetSysColorBrush(21 /*COLOR_3DDKSHADOW*/)); return; }
    m = CreateCompatibleDC(dc);
    SelectObject(m, g_bmp);
    BitBlt(dc, 0, 0, w, h, m, 0, 0, 0x00CC0020 /*SRCCOPY*/);
    if (cw > w) { SetStretchBltMode(dc, 4 /*HALFTONE*/); StretchBlt(dc, w, 0, cw - w, h, m, w - 2, 0, 2, h, 0x00CC0020); }
    DeleteDC(m);
}

/* ===================================================================== window */

static HWND item(int id) { return GetDlgItem(g_wnd, id); }

static void make_fonts(void) {
    NONCLIENTMETRICSA nm;
    /* SystemParametersInfoForDpi exists only for the Unicode structure: the ANSI one is read at the
       system DPI and scaled to the window's */
    UINT (WINAPI *gds)(void) = (UINT (WINAPI*)(void))GetProcAddress(GetModuleHandleA("user32.dll"), "GetDpiForSystem");
    int sys = gds ? (int)gds() : 96;
    LOGFONTA lf;
    if (g_font) DeleteObject(g_font);
    if (g_head) DeleteObject(g_head);
    memset(&nm, 0, sizeof nm);
    nm.cbSize = sizeof nm;
    if (!SystemParametersInfoA(0x29 /*SPI_GETNONCLIENTMETRICS*/, sizeof nm, &nm, 0) || !nm.msgFont.height) {
        memset(&nm.msgFont, 0, sizeof nm.msgFont);
        nm.msgFont.height = -MulDiv(9, sys, 72);
        lc_strcpy_n(nm.msgFont.face, "Segoe UI", sizeof nm.msgFont.face);
    }
    lf = nm.msgFont;
    lf.height = MulDiv(lf.height, g_dpi, sys > 0 ? sys : 96);
    if (lf.height < 0) lf.height = lf.height * 9 / 8;   /* a little larger than dialogs: the launcher's rows are roomy */
    g_font = CreateFontIndirectA(&lf);
    lf.height = lf.height * 5 / 4;
    lf.weight = 600;
    g_head = CreateFontIndirectA(&lf);
}

static HWND add(const char *cls, const char *text, DWORD style, int id) {
    HWND h = CreateWindowExA(0, cls, text, 0x40000000 /*WS_CHILD*/ | style, 0, 0, 10, 10, g_wnd, (HMENU)id, g_inst, 0);
    return h;
}

#include "launcher_pages.inc"   /* the settings tabs (LAUNCHER_PLAN phase 2) */

static void set_fonts(void) {
    static const int ids[] = { IDC_NAV, IDC_LMON, IDC_MON, IDC_LRES, IDC_RES, IDC_LMODE, IDC_BORDERLESS, IDC_WINDOWED,
                               IDC_EXCLUSIVE, IDC_MODENOTE, IDC_CHECKS, IDC_ABOUT, IDC_VERSION, IDC_DMON, IDC_DRES, IDC_SDESC, IDC_SLIST, IDC_SNOTE, IDC_SDEL,
                               IDOK_PLAY, IDCANCEL_CLOSE };
    unsigned i;
    for (i = 0; i < sizeof ids / sizeof ids[0]; i++) SendMessageA(item(ids[i]), 0x30 /*WM_SETFONT*/, (WPARAM)g_font, 1);
    SendMessageA(item(IDC_HSCREEN), 0x30, (WPARAM)g_head, 1);
    SendMessageA(item(IDC_HCHECKS), 0x30, (WPARAM)g_head, 1);
    SendMessageA(item(IDC_SHEAD), 0x30, (WPARAM)g_head, 1);
    SendMessageA(item(IDC_NAV), 0x1A0 /*LB_SETITEMHEIGHT*/, 0, S(36));
    lp_refont();                                 /* the tabs' controls again in the new fonts */
}

static void show(int id, int on) { ShowWindow(item(id), on ? 5 : 0); }

/* A control that moved or changed size is drawn anew (SWP_NOCOPYBITS): Windows otherwise copies its old pixels,
 * which a neighbour moved just before may already cover (2026-12-16: Play's edge left on Close, About's text
 * garbled). The page list keeps its pixels: it never moves, and its rows hang from the top. */
static void place(int id, int x, int y, int w, int h) {
    static RECT at[128];
    RECT *r = &at[id & 127];
    UINT f = 0x14 /*NOZORDER|NOACTIVATE*/;
    if (id != IDC_NAV && (r->left != x || r->top != y || r->right != w || r->bottom != h)) f |= 0x100;
    r->left = x; r->top = y; r->right = w; r->bottom = h;
    SetWindowPos(item(id), 0, x, y, w, h, f);
}

static void saves_columns(int w);   /* the Saves page (below) */
static void saves_create(void);

static void layout(void) {
    RECT c;
    int top, cx, lx, vx, vw, mw, y, cw, ch, bar, play = g_page == 0, saves = g_page == g_ntabs + 1,
        about = g_page == g_ntabs + 2, sets = !play && !saves && !about;
    static const int playIds[] = { IDC_HSCREEN, IDC_LMON, IDC_MON, IDC_DMON, IDC_LRES, IDC_RES, IDC_DRES, IDC_LMODE,
                                   IDC_BORDERLESS, IDC_WINDOWED, IDC_EXCLUSIVE, IDC_MODENOTE, IDC_HCHECKS, IDC_CHECKS };
    unsigned i;
    GetClientRect(g_wnd, &c);
    cw = c.right; ch = c.bottom;
    top = S(BANNER_H);
    bar = S(BAR_H);
    place(IDC_NAV, S(8), top + S(12), S(NAV_W) - S(8), ch - top - bar - S(24));
    cx = S(NAV_W + 24);
    lx = cx;                               /* labels */
    vx = cx + S(230);                      /* controls */
    vw = cw - vx - S(24);
    if (vw < S(200)) vw = S(200);
    y = top + S(16);
    place(IDC_HSCREEN, lx, y, cw - lx - S(24), S(30));           y += S(40);
    place(IDC_LMON, lx, y, S(220), S(22));
    place(IDC_DMON, lx, y + S(22), S(225), S(20));
    place(IDC_MON, vx, y, vw, S(300));                           y += S(52);
    place(IDC_LRES, lx, y, S(220), S(22));
    place(IDC_DRES, lx, y + S(22), S(225), S(20));
    place(IDC_RES, vx, y, vw, S(300));                           y += S(52);
    place(IDC_LMODE, lx, y + S(3), S(220), S(22));
    mw = vw / 3 < S(140) ? vw / 3 : S(140);       /* closer together in a narrow window */
    place(IDC_BORDERLESS, vx, y, mw - S(4), S(28));
    place(IDC_WINDOWED, vx + mw, y, mw - S(4), S(28));
    place(IDC_EXCLUSIVE, vx + 2 * mw, y, mw - S(4), S(28));         y += S(32);
    place(IDC_MODENOTE, vx, y, vw, S(40));                       y += S(40);
    place(IDC_HCHECKS, lx, y, cw - lx - S(24), S(30));           y += S(38);
    place(IDC_CHECKS, lx, y, cw - lx - S(24), ch - bar - y - S(8));
    place(IDC_ABOUT, lx, top + S(16), cw - lx - S(24), ch - bar - top - S(24));
    place(IDC_SDESC, lx, ch - bar - S(112), cw - lx - S(24), S(104));
    place(IDC_SHEAD, lx, top + S(16), cw - lx - S(24), S(30));
    place(IDC_SLIST, lx, top + S(56), cw - lx - S(24), ch - bar - top - S(56 + 104));
    place(IDC_SNOTE, lx, ch - bar - S(96), cw - lx - S(24 + 150), S(88));
    place(IDC_SDEL, cw - S(24 + 140), ch - bar - S(94), S(140), S(32));
    saves_columns(cw - lx - S(24));
    lp_tab(sets ? g_tabPage[g_page - 1] : -1, lx, top + S(12), cw - lx - S(12), ch - bar - top - S(12 + 120));
    place(IDC_VERSION, S(16), ch - bar + S(18), S(300), S(22));
    place(IDOK_PLAY, cw - S(16 + 110 + 10 + 110), ch - bar + S(12), S(110), S(32));
    place(IDCANCEL_CLOSE, cw - S(16 + 110), ch - bar + S(12), S(110), S(32));
    for (i = 0; i < sizeof playIds / sizeof playIds[0]; i++) show(playIds[i], play);
    show(IDC_ABOUT, about);
    show(IDC_SHEAD, saves); show(IDC_SLIST, saves); show(IDC_SNOTE, saves); show(IDC_SDEL, saves);
    InvalidateRect(g_wnd, 0, 1);
}

/* the check lines as one text, with a tick or a cross (UTF-16: the symbols are not in the ANSI page) */
static void show_checks(void) {
    WCHAR w[1400];
    int i, n = 0, j;
    for (i = 0; i < g_nchk && n < 1300; i++) {
        w[n++] = g_chk[i].ok ? 0x2713 : 0x2717;
        w[n++] = ' '; w[n++] = ' ';
        for (j = 0; g_chk[i].text[j] && n < 1390; j++) w[n++] = (BYTE)g_chk[i].text[j];
        w[n++] = '\r'; w[n++] = '\n';
    }
    w[n] = 0;
    SetWindowTextW(item(IDC_CHECKS), w);
}

/* ===================================================================== resolutions (E2) */

static const char *g_exclDev;     /* exclusive on a monitor other than the main one: only sizes it has */
static int mon_has_size(int w, int h) {
    DWORD i;
    BYTE dm[220];
    for (i = 0; i < 400; i++) {
        memset(dm, 0, sizeof dm);
        *(WORD*)(dm + 36) = 156;
        if (!EnumDisplaySettingsA(g_exclDev, i, dm)) break;
        if (*(DWORD*)(dm + 108) == (DWORD)w && *(DWORD*)(dm + 112) == (DWORD)h) return 1;
    }
    return 0;
}

/* the monitor chosen in the list (or [Display] Monitor without a window); the main monitor without the module */
static int chosen_monitor(void) {
    int i, sel = g_wnd ? (int)SendMessageA(item(IDC_MON), 0x147 /*CB_GETCURSEL*/, 0, 0) : -1;
    if (g_module && sel >= 0 && sel < g_nmon) return sel;
    for (i = 0; i < g_nmon; i++) if (g_module && !g_wnd && g_monWant[0] ? !lstrcmpiA(g_monWant, g_mon[i].dev) : 0) return i;
    for (i = 0; i < g_nmon; i++) if (g_mon[i].primary) return i;
    return 0;
}

/* the sizes for the chosen monitor and mode; returns the index of the size to select (-1 if none) */
static int list_sizes(void) {
    int m = chosen_monitor(), mw = 1 << 15, mh = 1 << 15, i, pick = -1, native = -1;
    if (m < g_nmon) { mw = (int)(g_mon[m].rc.right - g_mon[m].rc.left); mh = (int)(g_mon[m].rc.bottom - g_mon[m].rc.top); }
    g_exclDev = (g_mode == 2 && m < g_nmon && !g_mon[m].primary) ? g_mon[m].dev : 0;
    g_nsizes = g_haveDevs ? lc_sizes(&g_devs, g_devRec, mw, mh, g_exclDev ? mon_has_size : 0, g_sizes, 64) : 0;
    for (i = 0; i < g_nsizes; i++) {
        int w = (int)(g_sizes[i] >> 16), h = (int)(g_sizes[i] & 0xFFFF);
        if (w == g_resW && h == g_resH) pick = i;
        if (w == mw && h == mh) native = i;
    }
    if (pick < 0) pick = native >= 0 ? native : g_nsizes ? 0 : -1;   /* the monitor's own size, else the largest */
    return pick;
}

static void fill_res(void) {
    char t[80], a[16];
    HWND r = item(IDC_RES);
    int i, sel = list_sizes(), m = chosen_monitor();
    SendMessageA(r, 0x14B /*CB_RESETCONTENT*/, 0, 0);
    if (!g_haveDevs || sel < 0) {
        if (g_haveCfg) wsprintfA(t, "As at the last start (renderer mode %d)", g_cfg.mode);
        else wsprintfA(t, "Not known yet");
        SendMessageA(r, 0x143, 0, (LPARAM)t);
        SendMessageA(r, 0x14E, 0, 0);
        EnableWindow(r, 0);
        SetWindowTextA(item(IDC_DRES), !g_haveDevs ? "Listed after the game's next start" : "No mode fits this monitor");
        return;
    }
    for (i = 0; i < g_nsizes; i++) {
        int w = (int)(g_sizes[i] >> 16), h = (int)(g_sizes[i] & 0xFFFF);
        lc_aspect(w, h, a);
        wsprintfA(t, "%d x %d  (%s)%s", w, h, a,
                  m < g_nmon && w == g_mon[m].rc.right - g_mon[m].rc.left && h == g_mon[m].rc.bottom - g_mon[m].rc.top ? "  native" : "");
        SendMessageA(r, 0x143 /*CB_ADDSTRING*/, 0, (LPARAM)t);
    }
    SendMessageA(r, 0x14E /*CB_SETCURSEL*/, (WPARAM)sel, 0);
    EnableWindow(r, 1);
    SetWindowTextA(item(IDC_DRES), g_mode == 2 ? "The monitor switches to it" : "Scaled to fit the screen");
}

/* the size Play uses: the list's choice, or without a window the one list_sizes picks */
static int chosen_size(int *w, int *h) {
    int sel = g_wnd ? (int)SendMessageA(item(IDC_RES), 0x147 /*CB_GETCURSEL*/, 0, 0) : list_sizes();
    if (!g_wnd) { if (sel < 0) return 0; }
    else if (sel < 0 || sel >= g_nsizes || list_sizes() < 0) return 0;
    *w = (int)(g_sizes[sel] >> 16); *h = (int)(g_sizes[sel] & 0xFFFF);
    return 1;
}

static void fill_controls(void) {
    char t[200];
    int i, sel = 0;
    HWND m = item(IDC_MON);
    SendMessageA(m, 0x14B /*CB_RESETCONTENT*/, 0, 0);
    for (i = 0; i < g_nmon; i++) {
        Mon *o = &g_mon[i];
        wsprintfA(t, "%s%s%s: %d x %d%s", short_dev(o->dev), o->model[0] ? " " : "", o->model,
                  (int)(o->rc.right - o->rc.left), (int)(o->rc.bottom - o->rc.top), o->primary ? " (main)" : "");
        SendMessageA(m, 0x143 /*CB_ADDSTRING*/, 0, (LPARAM)t);
        if (g_monWant[0] ? !lstrcmpiA(g_monWant, o->dev) : o->primary) sel = i;
        if (!g_module && o->primary) sel = i;
    }
    SendMessageA(m, 0x14E /*CB_SETCURSEL*/, (WPARAM)sel, 0);
    EnableWindow(m, g_module && g_nmon > 1);
    SetWindowTextA(item(IDC_DMON), g_module ? "Where the game opens" : "Main monitor only (no display module)");
    fill_res();
    SendMessageA(item(IDC_BORDERLESS), 0xF1 /*BM_SETCHECK*/, g_mode == 0, 0);
    SendMessageA(item(IDC_WINDOWED), 0xF1, g_mode == 1, 0);
    SendMessageA(item(IDC_EXCLUSIVE), 0xF1, g_mode == 2, 0);
    EnableWindow(item(IDC_BORDERLESS), g_module);
    EnableWindow(item(IDC_WINDOWED), g_module);
    SetWindowTextA(item(IDC_MODENOTE), g_module ? "Borderless is recommended: fast alt-tab, no display mode change"
                                                 : "Borderless and windowed need the display module");
    show_checks();
    EnableWindow(item(IDOK_PLAY), g_hasGame && (g_haveCfg || g_haveDevs) && !g_running);
}

static void create_controls(void) {
    const DWORD vis = 0x10000000 /*WS_VISIBLE*/, tab = 0x10000 /*WS_TABSTOP*/, grp = 0x20000 /*WS_GROUP*/;
    char v[80];
    add("LISTBOX", "", vis | tab | grp | 0x1 /*LBS_NOTIFY*/ | 0x100 /*LBS_NOINTEGRALHEIGHT*/ | 0x10 /*LBS_OWNERDRAWFIXED*/ | 0x40 /*LBS_HASSTRINGS*/, IDC_NAV);
    SendMessageA(item(IDC_NAV), 0x180 /*LB_ADDSTRING*/, 0, (LPARAM)"Play");
    lp_init();                                   /* the settings tabs, from the settings table */
    SendMessageA(item(IDC_NAV), 0x180, 0, (LPARAM)"Saves");
    SendMessageA(item(IDC_NAV), 0x180, 0, (LPARAM)"About");
    SetTimer(g_wnd, LP_TIMER, 150, 0);            /* the focused setting's description */
    SendMessageA(item(IDC_NAV), 0x186 /*LB_SETCURSEL*/, 0, 0);
    add("STATIC", "Screen", vis | 0x80 /*SS_NOPREFIX*/, IDC_HSCREEN);
    add("STATIC", "Monitor", vis | 0x80, IDC_LMON);
    add("STATIC", "", vis | 0x80, IDC_DMON);
    add("COMBOBOX", "", vis | tab | grp | 0x3 /*CBS_DROPDOWNLIST*/ | 0x200000 /*WS_VSCROLL*/, IDC_MON);
    add("STATIC", "Resolution", vis | 0x80, IDC_LRES);
    add("STATIC", "", vis | 0x80, IDC_DRES);
    add("COMBOBOX", "", vis | tab | grp | 0x3 | 0x200000, IDC_RES);
    add("STATIC", "Display mode", vis | 0x80, IDC_LMODE);
    add("BUTTON", "&Borderless", vis | tab | grp | 0x9 /*BS_AUTORADIOBUTTON*/, IDC_BORDERLESS);
    add("BUTTON", "&Windowed", vis | 0x9, IDC_WINDOWED);
    add("BUTTON", "&Exclusive", vis | 0x9, IDC_EXCLUSIVE);
    add("STATIC", "", vis | 0x80, IDC_MODENOTE);
    add("STATIC", "Checks", vis | 0x80, IDC_HCHECKS);
    add("STATIC", "", vis | 0x80, IDC_CHECKS);
    add("STATIC", "Soulbringer Modern " SBM_VERSION "\r\n\r\n"
        "Widescreen, sharp fonts, EAX audio and more for Soulbringer (2000).\r\n\r\n"
        "This launcher starts the game with Soulbringer Modern's settings. GOG's own launcher "
        "(Soulbringer.exe) is left as it is and still works.\r\n\r\n"
        "Bundled: DXWrapper (zlib licence), DSOAL and OpenAL Soft (LGPL), fonts under the SIL Open Font "
        "License. See README.txt for the full credits.", 0x80, IDC_ABOUT);
    wsprintfA(v, "Soulbringer Modern %s", SBM_VERSION);
    add("STATIC", v, vis | 0x80, IDC_VERSION);
    add("BUTTON", "&Play", vis | tab | grp | 0x1 /*BS_DEFPUSHBUTTON*/, IDOK_PLAY);
    add("BUTTON", "Close", vis | tab, IDCANCEL_CLOSE);
    saves_create();
}

/* ===================================================================== Saves */

typedef struct { UINT mask; int fmt, cx; WCHAR *text; int textMax, sub, image, order, minW, defW, idealW; } LVCOLUMNW;
typedef struct { UINT mask; int item, sub; UINT state, stateMask; WCHAR *text; int textMax, image; LPARAM param;
                 int indent, groupId; UINT columns; UINT *pColumns; int *pColFmt; int group; } LVITEMW;
typedef struct { HWND from; UINT id; UINT code; } NMHDR;
typedef struct { NMHDR hdr; WORD vkey; UINT flags; } NMLVKEYDOWN;

static LsSave g_saves[LS_N];      /* save.dat as last read */
static int    g_saveOk;           /* it was read (the game's 680 bytes) */
static int    g_saveRow[LS_N];    /* list row -> record */
static int    g_nsaveRows;
static int    g_tzBias;           /* seconds to add to UTC for local time */

static void saves_path(char *p) { wsprintfA(p, "%sdata\\save\\save.dat", g_dir); }

/* local time = UTC - Bias (minutes), the daylight part while it is in force */
static void saves_tz(void) {
    BYTE tz[172];
    DWORD r;
    memset(tz, 0, sizeof tz);
    r = GetTimeZoneInformation(tz);
    g_tzBias = -(*(LONG*)tz + (r == 2 /*TIME_ZONE_ID_DAYLIGHT*/ ? *(LONG*)(tz + 168) : 0)) * 60;
}

/* text into a WCHAR buffer: ANSI (ASCII) and UTF-16 pieces */
static void wput(WCHAR *o, int *k, int cap, const char *a) { while (*a && *k < cap - 1) o[(*k)++] = (BYTE)*a++; o[*k] = 0; }
static void wputw(WCHAR *o, int *k, int cap, const unsigned short *a) { while (*a && *k < cap - 1) o[(*k)++] = *a++; o[*k] = 0; }

static void saves_columns(int w) {
    HWND l = item(IDC_SLIST);
    int date = S(150), slot = S(60), name = w - date - slot - S(24);
    if (name < S(120)) name = S(120);
    SendMessageA(l, 0x101E /*LVM_SETCOLUMNWIDTH*/, 0, name);
    SendMessageA(l, 0x101E, 1, date);
    SendMessageA(l, 0x101E, 2, slot);
}

static int saves_sel(void) {
    int r = (int)SendMessageA(item(IDC_SLIST), 0x100C /*LVM_GETNEXTITEM*/, (WPARAM)-1, 2 /*LVNI_SELECTED*/);
    return r >= 0 && r < g_nsaveRows ? g_saveRow[r] : -1;
}

static void saves_buttons(void) {
    int run = game_running();
    EnableWindow(item(IDC_SDEL), !run && g_saveOk && saves_sel() >= 0);
    SetWindowTextA(item(IDC_SNOTE), run ? "Close the game to delete saves: it keeps the save list in memory and writes it back."
        : !g_saveOk ? "No save list yet (data\\save\\save.dat): the game makes it at its first save."
        : !g_nsaveRows ? "No saves."
        : "Delete empties the row in the game's load and save lists. The save's files are moved to "
          "SoulbringerModern\\deleted_saves\\, not erased. The autosave is not listed.");
}

/* save.dat read again and shown (each time the page is opened: the game may have saved meanwhile) */
static void saves_fill(void) {
    HWND l = item(IDC_SLIST);
    char p[340], d[24], n[8];
    WCHAR w[80];
    unsigned char *b;
    int len, i, k;
    LVITEMW it;
    saves_path(p);
    b = (unsigned char*)file_read(p, &len, 0);
    g_saveOk = ls_parse(b, len, g_saves);
    heap_free(b);
    SendMessageA(l, 0x1009 /*LVM_DELETEALLITEMS*/, 0, 0);
    g_nsaveRows = 0;
    for (i = 0; g_saveOk && i < LS_N; i++) {
        if (!ls_has(&g_saves[i])) continue;
        memset(&it, 0, sizeof it);
        it.mask = 1 /*LVIF_TEXT*/; it.item = g_nsaveRows;
        k = 0;
        if (g_saves[i].name[0]) wputw(w, &k, 80, g_saves[i].name); else wput(w, &k, 80, "(no name)");
        it.text = w;
        if ((int)SendMessageA(l, 0x104D /*LVM_INSERTITEMW*/, 0, (LPARAM)&it) < 0) continue;
        ls_date(g_saves[i].time, g_tzBias, 0, ':', d);
        k = 0; wput(w, &k, 80, d);
        it.sub = 1; it.text = w;
        SendMessageA(l, 0x1074 /*LVM_SETITEMTEXTW*/, (WPARAM)g_nsaveRows, (LPARAM)&it);
        wsprintfA(n, "%d", g_saves[i].slot);
        k = 0; wput(w, &k, 80, n);
        it.sub = 2; it.text = w;
        SendMessageA(l, 0x1074, (WPARAM)g_nsaveRows, (LPARAM)&it);
        g_saveRow[g_nsaveRows++] = i;
    }
    saves_buttons();
}

static const char *const g_slotFiles[3] = { "s_ai.sav", "s_main.sav", "s_script.sav" };

/* Delete: the record made empty and the slot's files moved out, all or nothing. 0 and a message on failure. */
static int saves_delete_row(int i, char *err) {
    char sd[340], dd[340], f[120], a[400], b[400];
    unsigned char *t;
    LsSave now[LS_N];
    int n, j, moved = 0, shared = 0, ok;
    if (game_running()) { wsprintfA(err, "Close the game first."); return 0; }
    saves_path(sd);
    t = (unsigned char*)file_read(sd, &n, 0);
    if (!ls_parse(t, n, now) || !ls_same(&now[i], &g_saves[i])) {
        heap_free(t); wsprintfA(err, "The save list changed since it was shown. Nothing was deleted: look at the list again."); return 0; }
    for (j = 0; j < LS_N; j++) if (j != i && ls_has(&now[j]) && now[j].slot == now[i].slot) shared = 1;
    /* SoulbringerModern\deleted_saves\<date> slot<N> <name>[ (2)]\ */
    wsprintfA(dd, "%sSoulbringerModern", g_dir); CreateDirectoryA(dd, 0);
    wsprintfA(dd, "%sSoulbringerModern\\deleted_saves", g_dir); CreateDirectoryA(dd, 0);
    ls_folder_name(&now[i], g_tzBias, f, sizeof f);
    wsprintfA(dd, "%sSoulbringerModern\\deleted_saves\\%s", g_dir, f);
    for (j = 2; exists(dd) && j < 100; j++) wsprintfA(dd, "%sSoulbringerModern\\deleted_saves\\%s (%d)", g_dir, f, j);
    if (!CreateDirectoryA(dd, 0)) { heap_free(t); wsprintfA(err, "Could not create %s", dd); return 0; }
    /* the list and the record as they were, for putting the save back */
    wsprintfA(a, "%s\\save.dat.before", dd);
    wsprintfA(b, "%s\\record.bin", dd);
    if (!file_write(a, (const char*)t, n) || !file_write(b, (const char*)t + i * LS_REC, LS_REC)) {
        heap_free(t); wsprintfA(err, "Could not write into %s", dd); return 0; }
    /* the slot's files (not when another row names the same slot) */
    for (j = 0; !shared && j < 3; j++) {
        wsprintfA(a, "%sdata\\save\\save%d\\%s", g_dir, now[i].slot, g_slotFiles[j]);
        wsprintfA(b, "%s\\%s", dd, g_slotFiles[j]);
        if (!exists(a)) continue;
        if (!MoveFileExA(a, b, 2 /*MOVEFILE_COPY_ALLOWED*/)) {
            wsprintfA(err, "Could not move %s (error %u). Nothing was deleted.", a, GetLastError());
            break;
        }
        moved |= 1 << j;
    }
    ok = shared || j == 3;
    if (ok) {
        ls_clear(t, i);
        if (!file_write(sd, (const char*)t, n)) { wsprintfA(err, "Could not write %s. Nothing was deleted.", sd); ok = 0; }
    }
    if (!ok)                                     /* the files moved so far go back */
        for (j = 0; j < 3; j++) if (moved & (1 << j)) {
            wsprintfA(a, "%sdata\\save\\save%d\\%s", g_dir, now[i].slot, g_slotFiles[j]);
            wsprintfA(b, "%s\\%s", dd, g_slotFiles[j]);
            MoveFileExA(b, a, 2);
        }
    heap_free(t);
    return ok;
}

static void saves_delete(void) {
    WCHAR m[400];
    char d[24], e[500];
    int i = saves_sel(), k = 0;
    if (i < 0 || !IsWindowEnabled(item(IDC_SDEL))) return;
    ls_date(g_saves[i].time, g_tzBias, 0, ':', d);
    wput(m, &k, 400, "Delete the save \"");
    if (g_saves[i].name[0]) wputw(m, &k, 400, g_saves[i].name); else wput(m, &k, 400, "(no name)");
    wput(m, &k, 400, "\", saved ");
    wput(m, &k, 400, d);
    wput(m, &k, 400, "?\r\n\r\nIts row in the game's lists becomes empty. Its files are moved to "
                     "SoulbringerModern\\deleted_saves\\.");
    {   WCHAR c[24]; int q = 0; wput(c, &q, 24, "Soulbringer Modern");
        if (MessageBoxW(g_wnd, m, c, 4 /*MB_YESNO*/ | 0x30 /*MB_ICONWARNING*/ | 0x100 /*MB_DEFBUTTON2*/) != 6 /*IDYES*/) return; }
    if (!saves_delete_row(i, e)) MessageBoxA(g_wnd, e, "Soulbringer Modern", 0x10);
    saves_fill();
    SetFocus(item(IDC_SLIST));
}

static void saves_create(void) {
    const DWORD vis = 0x10000000, tab = 0x10000, grp = 0x20000;
    LVCOLUMNW c;
    WCHAR w[16];
    static const char *const heads[3] = { "Name", "Saved", "Slot" };
    int i, k;
    HWND l;
    saves_tz();
    add("STATIC", "Saved games", 0x80, IDC_SHEAD);
    l = CreateWindowExA(0x200 /*WS_EX_CLIENTEDGE*/, "SysListView32", "", 0x40000000 | tab | grp | 0x1 /*LVS_REPORT*/
                        | 0x4 /*LVS_SINGLESEL*/ | 0x8 /*LVS_SHOWSELALWAYS*/, 0, 0, 10, 10, g_wnd, (HMENU)IDC_SLIST, g_inst, 0);
    SendMessageA(l, 0x1036 /*LVM_SETEXTENDEDLISTVIEWSTYLE*/, 0x20, 0x20 /*LVS_EX_FULLROWSELECT*/);
    for (i = 0; i < 3; i++) {
        memset(&c, 0, sizeof c);
        k = 0; wput(w, &k, 16, heads[i]);
        c.mask = 1 | 2 | 4 | 8; c.cx = 100; c.text = w; c.sub = i;
        SendMessageA(l, 0x1061 /*LVM_INSERTCOLUMNW*/, (WPARAM)i, (LPARAM)&c);
    }
    add("STATIC", "", 0x80, IDC_SNOTE);
    add("BUTTON", "&Delete save...", tab, IDC_SDEL);
    (void)vis;
}

/* ===================================================================== Play */

/* Play's writes. Returns 0 and a message on failure. */
static int write_config(char *err) {
    char *t, p[340], o[128], mon[40];
    int n, nn, ch, any = 0, sel;
    /* SoulbringerModern.ini: [Display] Mode, and Monitor with the module (in place, 6.3) */
    if (g_hasMod) {
        t = file_read(g_ini, &n, 512);
        if (!t) { wsprintfA(err, "Could not read %s", g_ini); return 0; }
        nn = n;
        if (g_module) {
            nn = lc_ini_set(t, nn, n + 512, "Display", "Mode", lc_mode_name(g_mode), &ch); any |= ch;
            sel = g_wnd ? (int)SendMessageA(item(IDC_MON), 0x147 /*CB_GETCURSEL*/, 0, 0) : -1;
            mon[0] = 0;
            if (sel >= 0 && sel < g_nmon && !g_mon[sel].primary) lc_strcpy_n(mon, g_mon[sel].dev, sizeof mon);
            if (!g_wnd) lc_strcpy_n(mon, g_monWant, sizeof mon);      /* --write-config: as read */
            /* the main monitor = an empty value; a missing key stays missing for it (no change to the file) */
            if (nn >= 0 && (mon[0] || lc_ini_get(t, nn, "Display", "Monitor", p, sizeof p))) {
                nn = lc_ini_set(t, nn, n + 512, "Display", "Monitor", mon, &ch); any |= ch; }
        }
        if (nn < 0) { heap_free(t); wsprintfA(err, "%s: no room for the change", g_ini); return 0; }
        if (any) {
            backup_once(g_ini);
            if (!file_write(g_ini, t, nn)) { heap_free(t); wsprintfA(err, "Could not write %s", g_ini); return 0; }
        }
        heap_free(t);
    }
    /* the renderer device and mode (E2): Device = the first T&L device of a real driver (the main
       monitor's), GraphicsMode = the chosen size's index in that device's list */
    if (g_haveDevs) {
        int w, h, idx;
        if (chosen_size(&w, &h) && (idx = lc_find_mode(&g_devs, g_devRec, w, h, 32)) >= 0) {
            if (!g_haveCfg) { g_cfg.texel = 0; g_cfg.spin = 0; g_cfg.eax = 0; }
            g_cfg.dev = g_devRec; g_cfg.mode = idx; g_haveCfg = 1;
        }
    }
    /* LauncherConfig.ini as patch.dll writes it (E3), only when it changes */
    if (g_haveCfg) {
        n = lc_launcher_cfg(&g_cfg, o);
        t = file_read(g_cfgPath, &nn, 0);
        if (!t || nn != n || !lc_mem_eq(t, o, n)) {
            backup_once(g_cfgPath);
            if (!file_write(g_cfgPath, o, n)) { heap_free(t); wsprintfA(err, "Could not write %s", g_cfgPath); return 0; }
        }
        heap_free(t);
    }
    /* data\devopt.ini must exist (the game opens it; its contents are not used under patch.dll) */
    wsprintfA(p, "%sdata\\devopt.ini", g_dir);
    if (!exists(p)) {
        DWORD d[5];
        d[0] = (DWORD)g_cfg.dev; d[1] = (DWORD)g_cfg.mode; d[2] = (DWORD)g_cfg.texel; d[3] = 0; d[4] = (DWORD)g_cfg.spin;
        if (!file_write(p, (const char*)d, 20)) { wsprintfA(err, "Could not create %s", p); return 0; }
    }
    return 1;
}

static void play(void) {
    char err[400], exe[340], cmd[4];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    if (game_running()) { MessageBoxA(g_wnd, "The game is already running.", "Soulbringer Modern", 0x30); return; }
    lp_flush();                                   /* the settings tabs' changes first */
    if (!write_config(err)) { MessageBoxA(g_wnd, err, "Soulbringer Modern", 0x10); return; }
    wsprintfA(exe, "%sSoulbringeVCnoeax.exe", g_dir);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    cmd[0] = 0;                                   /* an empty command line, as patch.dll starts it */
    if (!CreateProcessA(exe, cmd, 0, 0, 0, 0, 0, g_dir, &si, &pi)) {
        wsprintfA(err, "Could not start %s (error %u).", exe, GetLastError());
        MessageBoxA(g_wnd, err, "Soulbringer Modern", 0x10);
        return;
    }
    CloseHandle(pi.thread); CloseHandle(pi.proc);
    DestroyWindow(g_wnd);                          /* Q9 open: closes after Play for now */
}

/* ===================================================================== window procedure */

static void set_dpi(int dpi) {
    g_dpi = dpi > 0 ? dpi : 96;
    make_fonts();
    set_fonts();
}

static LRESULT CALLBACK wnd_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case 0x1: /* WM_CREATE */
        g_wnd = w;
        create_controls();
        return 0;
    case 0x5: /* WM_SIZE (the bar and its buttons drawn at once, they follow the corner being dragged) */
        layout();
        UpdateWindow(w); UpdateWindow(item(IDOK_PLAY)); UpdateWindow(item(IDCANCEL_CLOSE));
        return 0;
    case 0x24: { /* WM_GETMINMAXINFO */
        MINMAXINFO *mm = (MINMAXINFO*)lp;
        mm->minTrack.x = S(BANNER_W - 140); mm->minTrack.y = S(560);
        return 0; }
    case 0x2E0: { /* WM_DPICHANGED: the suggested rectangle, then fonts and banner at the new size */
        RECT *r = (RECT*)lp;
        set_dpi((int)(wp & 0xFFFF));
        SetWindowPos(w, 0, r->left, r->top, r->right - r->left, r->bottom - r->top, 0x14);
        layout();
        return 0; }
    case 0x14: /* WM_ERASEBKGND: the window colour below the banner, the bar's colour at the bottom */
    {   RECT c, r;
        HDC dc = (HDC)wp;
        GetClientRect(w, &c);
        r = c; r.top = S(BANNER_H); r.bottom = c.bottom - S(BAR_H);
        FillRect(dc, &r, GetSysColorBrush(5 /*COLOR_WINDOW*/));
        r.top = r.bottom; r.bottom = c.bottom;
        FillRect(dc, &r, GetSysColorBrush(15 /*COLOR_BTNFACE*/));
        return 1; }
    case 0xF: { /* WM_PAINT */
        PAINTSTRUCT ps;
        RECT c;
        HDC dc = BeginPaint(w, &ps);
        GetClientRect(w, &c);
        banner_paint(dc, c.right);
        EndPaint(w, &ps);
        return 0; }
    case 0x138: /* WM_CTLCOLORSTATIC: labels on the window colour, the version on the bar's */
    {   int bar = (HWND)lp == item(IDC_VERSION);
        int col = bar ? 15 : 5;
        SetBkColor((HDC)wp, GetSysColor(col));
        if ((HWND)lp == item(IDC_DMON) || (HWND)lp == item(IDC_DRES) || (HWND)lp == item(IDC_MODENOTE) || (HWND)lp == item(IDC_SDESC) || (HWND)lp == item(IDC_SNOTE) || bar)
            SetTextColor((HDC)wp, GetSysColor(17 /*COLOR_GRAYTEXT: descriptions*/));
        else SetTextColor((HDC)wp, GetSysColor(8 /*COLOR_WINDOWTEXT*/));
        return (LRESULT)GetSysColorBrush(col); }
    case 0x2B: { /* WM_DRAWITEM: the page list, as in the settings pages of Windows: a grey row and an accent bar */
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT*)lp;
        char tx[64];
        RECT r = d->rc;
        if (d->id != IDC_NAV || (int)d->item < 0) return 1;
        FillRect(d->dc, &r, GetSysColorBrush(5 /*COLOR_WINDOW*/));
        if (d->state & 1 /*ODS_SELECTED*/) {
            RECT b = r;
            r.left += S(2); r.right -= S(2); r.top += S(2); r.bottom -= S(2);
            FillRect(d->dc, &r, GetSysColorBrush(15 /*COLOR_BTNFACE*/));
            b.left = r.left; b.right = r.left + S(3); b.top = r.top + S(7); b.bottom = r.bottom - S(7);
            FillRect(d->dc, &b, GetSysColorBrush(13 /*COLOR_HIGHLIGHT*/));
            r = d->rc;
        }
        tx[0] = 0;
        SendMessageA(d->wnd, 0x189 /*LB_GETTEXT*/, d->item, (LPARAM)tx);
        SetBkMode(d->dc, 1 /*TRANSPARENT*/);
        SetTextColor(d->dc, GetSysColor(8 /*COLOR_WINDOWTEXT*/));
        r.left += S(16);
        DrawTextA(d->dc, tx, -1, &r, 0x20 /*DT_SINGLELINE*/ | 0x4 /*DT_VCENTER*/ | 0x800 /*DT_NOPREFIX*/);
        if (d->state & 0x10 /*ODS_FOCUS*/) { r = d->rc; DrawFocusRect(d->dc, &r); }
        return 1; }
    case 0x2C: { /* WM_MEASUREITEM: the page list's rows (set again for the DPI in set_fonts) */
        MEASUREITEMSTRUCT *m = (MEASUREITEMSTRUCT*)lp;
        m->height = (UINT)S(36);
        return 1; }
    case 0x111: { /* WM_COMMAND */
        int id = (int)(wp & 0xFFFF), code = (int)(wp >> 16);
        if (id == IDOK_PLAY && IsWindowEnabled(item(IDOK_PLAY))) play();
        else if (id == IDCANCEL_CLOSE) DestroyWindow(w);
        else if (id == IDC_SDEL) saves_delete();
        else if (id == IDC_NAV && code == 1 /*LBN_SELCHANGE*/) {
            int s = (int)SendMessageA(item(IDC_NAV), 0x188 /*LB_GETCURSEL*/, 0, 0);
            if (s >= 0 && s != g_page) { g_page = s; if (g_page == g_ntabs + 1) saves_fill(); layout(); }
        } else if (id == IDC_BORDERLESS || id == IDC_WINDOWED || id == IDC_EXCLUSIVE) {
            g_mode = id - IDC_BORDERLESS;
            fill_res();                                /* exclusive on another monitor: only its sizes */
        } else if (id == IDC_MON && code == 1 /*CBN_SELCHANGE*/) {
            g_resW = g_resH = 0;                       /* another monitor: its native size (2026-12-13: a smaller monitor's size stayed, stretched) */
            fill_res();
        }
        else if (id == IDC_RES && code == 1) {         /* remembered across mode changes; a monitor change picks its native size */
            int s = (int)SendMessageA(item(IDC_RES), 0x147, 0, 0);
            if (s >= 0 && s < g_nsizes) { g_resW = (int)(g_sizes[s] >> 16); g_resH = (int)(g_sizes[s] & 0xFFFF); }
        }
        return 0; }
    case 0x4E: { /* WM_NOTIFY: the save list's selection and its Delete key */
        NMHDR *h = (NMHDR*)lp;
        if (h->id == IDC_SLIST && h->code == (UINT)-101 /*LVN_ITEMCHANGED*/) saves_buttons();
        else if (h->id == IDC_SLIST && h->code == (UINT)-155 /*LVN_KEYDOWN*/ && ((NMLVKEYDOWN*)lp)->vkey == 0x2E /*VK_DELETE*/) saves_delete();
        return 0; }
    case 0x113: /* WM_TIMER: the settings tabs (focus, saving, building) */
        if (wp == LP_TIMER) lp_tick(g_page > 0 && g_page <= g_ntabs);
        return 0;
    case 0x2: /* WM_DESTROY */
        lp_flush();                                  /* changes not yet written */
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(w, msg, wp, lp);
}

/* ===================================================================== start */

static void paths(void) {
    char ad[260];
    int i, s = 0;
    DWORD n;
    GetModuleFileNameA(0, g_dir, sizeof g_dir - 1);
    for (i = 0; g_dir[i]; i++) if (g_dir[i] == '\\' || g_dir[i] == '/') s = i + 1;
    g_dir[s] = 0;
    wsprintfA(g_ini, "%sSoulbringerModern.ini", g_dir);
    n = GetEnvironmentVariableA("APPDATA", ad, sizeof ad);
    if (n && n < sizeof ad) {
        wsprintfA(g_cfgPath, "%s\\GOG", ad); CreateDirectoryA(g_cfgPath, 0);
        wsprintfA(g_cfgPath, "%s\\GOG\\SoulBringer", ad); CreateDirectoryA(g_cfgPath, 0);
        wsprintfA(g_cfgPath, "%s\\GOG\\SoulBringer\\LauncherConfig.ini", ad);
    }
}

/* ===================================================================== the renderers' devices (route A)

   LAUNCHER_PLAN section 4, route A (reverse-engineered 2026-12-19, DEVLOG): the game builds its renderer
   list at every start with DetectAll(0x31) (SoulbringeVCnoeax.exe 0x679541 -> 0x694390), the original
   launcher the same way (Soulbringer.exe 0x40267E -> 0x403931): Sft8Lib (mask bit 0x1), D3d6Lib (0x10),
   D3d7Lib (0x20), in that order; each loaded by its plain name, else as "Stealth\Render\<name>" from the
   data folder (0x4044E1: LoadLibrary, then GetProcAddress of Detect, Initialise, SelectDevice, OpenMode...),
   its Detect called with one argument, the list (cdecl; 0x403D33 `call [ecx+0x14]`, `add esp,4`), the DLL
   freed. The list (0x403410) = { records, count }, count set to 0 first; 20 records of 0xB4 bytes, each left
   by the constructor with +0x3C (its renderer device) -1, +0x9C -1, +0xA0 0xFF, +0xAC a table of 100 display
   modes of 0x3C bytes, the rest 0. Each Detect appends its devices; LauncherConfig.ini's Device is a record
   number in this list. Our D3d7Lib.dll writes the DX7 records and their modes to devices.txt after its
   Detect (src/device_list.inc), exactly as at a game start. Run in a child process (6.7): the renderers,
   GOG's patch.dll and DXWrapper never load into the window's process. */
typedef void (__cdecl *DetectFn)(void *list);
static int detect_renderers(void) {
    static const char *const names[3] = { "Sft8Lib.dll", "D3d6Lib.dll", "D3d7Lib.dll" };
    struct { unsigned char *rec; int count; } list;
    char p[340];
    int i;
    wsprintfA(p, "%sdata", g_dir);
    SetCurrentDirectoryA(p);                      /* where "Stealth\Render\..." is found, as for the game */
    list.rec = (unsigned char*)heap_alloc(20 * 0xB4);
    if (!list.rec) return 0x100;
    memset(list.rec, 0, 20 * 0xB4);
    for (i = 0; i < 20; i++) {
        unsigned char *r = list.rec + i * 0xB4;
        *(int*)(r + 0x3C) = -1; *(int*)(r + 0x9C) = -1; r[0xA0] = 0xFF;
        if (!(*(void**)(r + 0xAC) = heap_alloc(100 * 0x3C))) return 0x100;
        memset(*(void**)(r + 0xAC), 0, 100 * 0x3C);
    }
    list.count = 0;
    for (i = 0; i < 3; i++) {
        HMODULE m = LoadLibraryA(names[i]);
        DetectFn d;
        if (!m) { wsprintfA(p, "Stealth\\Render\\%s", names[i]); m = LoadLibraryA(p); }
        if (!m) continue;
        d = (DetectFn)GetProcAddress(m, "Detect");
        if (d) d(&list);
        FreeLibrary(m);
    }
    return list.count;
}
/* the launcher at start: devices.txt missing (a new install, or deleted) -> --detect in a child process,
   at most 30 s. 1 = devices.txt is there now. */
static int devices_known(void) {
    char p[340];
    int n, ok;
    LcDevs *d;
    char *t;
    wsprintfA(p, "%sSoulbringerModern\\devices.txt", g_dir);
    t = file_read(p, &n, 0);
    d = (LcDevs*)heap_alloc(sizeof *d);
    ok = t && d && lc_devices_parse(t, n, d) && lc_pick_device(d) >= 0;
    heap_free(t); heap_free(d);
    return ok;
}
static void ensure_devices(void) {
    char exe[340], cmd[400], dir[340];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD code = 0;
    wsprintfA(exe, "%sdata\\Stealth\\Render\\D3d7Lib_orig.dll", g_dir);
    if (!exists(exe) || game_running() || devices_known()) return;   /* no mod (D3d7Lib.dll would not write it), or nothing to do */
    GetModuleFileNameA(0, exe, sizeof exe);
    wsprintfA(cmd, "\"%s\" --detect", exe);
    wsprintfA(dir, "%sdata", g_dir);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(exe, cmd, 0, 0, 0, 0, 0, dir, &si, &pi)) return;
    if (WaitForSingleObject(pi.proc, 30000) != 0) TerminateProcess(pi.proc, 0x200);
    GetExitCodeProcess(pi.proc, &code);
    g_detectRun = 1; g_detectCode = (int)code;
    CloseHandle(pi.thread); CloseHandle(pi.proc);
}

static int has_arg(const char *a) {
    const char *c = GetCommandLineA();
    int i, j;
    for (i = 0; c[i]; i++) {
        for (j = 0; a[j] && c[i + j] == a[j]; j++) ;
        if (!a[j] && (c[i + j] == 0 || c[i + j] == ' ')) return 1;
    }
    return 0;
}

static int run(void) {
    WNDCLASSEXA wc;
    MSG m;
    RECT r;
    INITCOMMONCONTROLSEX icc;
    HMONITOR pm;
    MONITORINFOEXA mi;
    POINT o;
    UINT (WINAPI *gdw)(HWND);
    BOOL (WINAPI *awr)(RECT*, DWORD, BOOL, DWORD, UINT);
    const DWORD style = 0x00CF0000 /*WS_OVERLAPPEDWINDOW*/ | 0x02000000 /*WS_CLIPCHILDREN*/;
    int dpi;
    g_inst = GetModuleHandleA(0);
    paths();
    if (has_arg("--detect")) return detect_renderers();   /* the child process of ensure_devices */
    if (!has_arg("--write-config")) ensure_devices();
    list_monitors();
    read_state();
    if (has_arg("--write-config")) {             /* smoke test: Play's writes, no window, no game */
        char err[400];
        return write_config(err) ? 0 : 1;
    }
    icc.size = sizeof icc; icc.icc = 0x4000 /*ICC_STANDARD_CLASSES*/ | 0x1 /*ICC_LISTVIEW*/ | 0x4 /*ICC_BAR_CLASSES: the sliders*/;
    InitCommonControlsEx(&icc);
    CoInitializeEx(0, 2 /*COINIT_APARTMENTTHREADED*/);
    banner_load();
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.proc = wnd_proc;
    wc.inst = g_inst;
    wc.icon = LoadImageA(g_inst, (const char*)1, 1 /*IMAGE_ICON*/, 0, 0, 0x40 /*LR_DEFAULTSIZE*/);
    wc.iconSm = LoadImageA(g_inst, (const char*)1, 1, 16, 16, 0);
    wc.cur = LoadCursorA(0, (const char*)32512 /*IDC_ARROW*/);
    wc.name = "SoulbringerModernLauncher";
    RegisterClassExA(&wc);
    if (!CreateWindowExA(0, wc.name, "Soulbringer Modern", style, (int)0x80000000, 0, 100, 100, 0, 0, g_inst, 0)) return 1;
    /* size and place: 900 x 640 at the window's DPI, centred on the main monitor's work area */
    gdw = (UINT (WINAPI*)(HWND))GetProcAddress(GetModuleHandleA("user32.dll"), "GetDpiForWindow");
    awr = (BOOL (WINAPI*)(RECT*, DWORD, BOOL, DWORD, UINT))GetProcAddress(GetModuleHandleA("user32.dll"), "AdjustWindowRectExForDpi");
    o.x = 0; o.y = 0;
    pm = MonitorFromPoint(o, 1 /*MONITOR_DEFAULTTOPRIMARY*/);
    memset(&mi, 0, sizeof mi); mi.cbSize = sizeof mi;
    GetMonitorInfoA(pm, &mi);
    dpi = gdw ? (int)gdw(g_wnd) : 96;
    set_dpi(dpi);
    fill_controls();
    r.left = 0; r.top = 0; r.right = S(BANNER_W); r.bottom = S(640);
    if (awr) awr(&r, style, 0, 0, (UINT)g_dpi); else AdjustWindowRectEx(&r, style, 0, 0);
    {   int w = r.right - r.left, h = r.bottom - r.top;
        int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
        int y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h) / 2;
        SetWindowPos(g_wnd, 0, x, y, w, h, 0x14); }
    layout();
    ShowWindow(g_wnd, 1 /*SW_SHOWNORMAL*/);
    UpdateWindow(g_wnd);
    SetFocus(item(IsWindowEnabled(item(IDOK_PLAY)) ? IDOK_PLAY : IDCANCEL_CLOSE));
    while (GetMessageA(&m, 0, 0, 0) > 0) {
        if (m.message == 0x20A /*WM_MOUSEWHEEL*/ && !SendMessageA(item(IDC_MON), 0x157 /*CB_GETDROPPEDSTATE*/, 0, 0)
            && !SendMessageA(item(IDC_RES), 0x157, 0, 0) && lp_wheel((short)(m.wParam >> 16))) continue;
        if (IsDialogMessageA(g_wnd, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    return 0;
}

void WINAPI start(void) { ExitProcess((UINT)run()); }
