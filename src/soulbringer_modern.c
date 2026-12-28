/*
 * Soulbringer Modern - D3d7Lib.dll proxy
 *
 * Soulbringer (1999/2000) draws through a swappable renderer plug-in,
 * D3d7Lib.dll. This DLL takes its place: every one of the 76 exports is
 * forwarded unchanged to the original renderer, renamed D3d7Lib_orig.dll and
 * kept in the same folder. On load, it patches the game in memory:
 *
 *   - Hor+ widescreen: the world is projected with square pixels at any
 *     aspect ratio instead of being stretched (see docs/DEVLOG.md).
 *
 * Settings: SoulbringerModern.ini next to this DLL (optional).
 *   [Display] Widescreen=1   0 = original stretched projection
 *   [Debug]   Log=0          1 = write SoulbringerModern\logs\<start time>_<exe>_<pid>.log with
 *                                per-call renderer statistics (slow, large)
 *
 * No game files are modified on disk. Only memory of the running game is
 * patched, and only after the original bytes have been verified.
 */

#define SBM_VERSION "0.3.3"

typedef unsigned int   DWORD;
typedef int            BOOL;
typedef void*          HANDLE;
typedef void*          HMODULE;
typedef void*          FARPROC;

#define WINAPI __stdcall
__declspec(dllimport) HMODULE WINAPI LoadLibraryA(const char*);
__declspec(dllimport) FARPROC WINAPI GetProcAddress(HMODULE, const char*);
__declspec(dllimport) DWORD   WINAPI GetModuleFileNameA(HMODULE, char*, DWORD);
__declspec(dllimport) HMODULE WINAPI GetModuleHandleA(const char*);
__declspec(dllimport) HANDLE  WINAPI CreateFileA(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL    WINAPI WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
__declspec(dllimport) BOOL    WINAPI ReadFile(HANDLE, void*, DWORD, DWORD*, void*);
__declspec(dllimport) DWORD   WINAPI SetFilePointer(HANDLE, int, int*, DWORD);
__declspec(dllimport) BOOL    WINAPI FlushFileBuffers(HANDLE);
__declspec(dllimport) BOOL    WINAPI CloseHandle(HANDLE);
__declspec(dllimport) BOOL    WINAPI VirtualProtect(void*, DWORD, DWORD, DWORD*);
__declspec(dllimport) DWORD   WINAPI GetFileAttributesA(const char*);
__declspec(dllimport) void*   WINAPI VirtualAlloc(void*, DWORD, DWORD, DWORD);
__declspec(dllimport) BOOL    WINAPI FlushInstructionCache(HANDLE, const void*, DWORD);
__declspec(dllimport) HANDLE  WINAPI GetCurrentProcess(void);
__declspec(dllimport) unsigned WINAPI GetPrivateProfileIntA(const char*, const char*, int, const char*);
__declspec(dllimport) DWORD   WINAPI GetPrivateProfileStringA(const char*, const char*, const char*, char*, DWORD, const char*);
__declspec(dllimport) DWORD   WINAPI GetTickCount(void);
__declspec(dllimport) DWORD   WINAPI GetCurrentThreadId(void);
__declspec(dllimport) BOOL    WINAPI IsBadReadPtr(const void*, DWORD);
__declspec(dllimport) void    WINAPI ExitProcess(DWORD);
__declspec(dllimport) short   WINAPI GetAsyncKeyState(int);
typedef struct { int x, y; } POINT_;
typedef struct { unsigned short y, mo, dow, d, h, mi, s, ms; } SYSTIME_;
__declspec(dllimport) BOOL    WINAPI GetCursorPos(POINT_*);
__declspec(dllimport) DWORD   WINAPI GetCurrentProcessId(void);
__declspec(dllimport) void    WINAPI GetLocalTime(SYSTIME_*);
typedef struct { DWORD lo, hi; } FILETIME_;
__declspec(dllimport) void*   WINAPI GetCurrentProcess(void);
__declspec(dllimport) BOOL    WINAPI GetProcessTimes(void*, FILETIME_*, FILETIME_*, FILETIME_*, FILETIME_*);
__declspec(dllimport) BOOL    WINAPI FileTimeToLocalFileTime(const FILETIME_*, FILETIME_*);
__declspec(dllimport) BOOL    WINAPI FileTimeToSystemTime(const FILETIME_*, SYSTIME_*);
__declspec(dllimport) BOOL    WINAPI CreateDirectoryA(const char*, void*);
__declspec(dllimport) int     WINAPI MessageBoxA(void*, const char*, const char*, DWORD);
__declspec(dllimport) int __cdecl wsprintfA(char*, const char*, ...);

int _fltused = 0;

void* memset(void* d, int c, unsigned n) { unsigned char* p = d; while (n--) *p++ = (unsigned char)c; return d; }
void* memcpy(void* d, const void* s, unsigned n) { unsigned char* p = d; const unsigned char* q = s; while (n--) *p++ = *q++; return d; }

#include "stubs.h"

/* ---------------------------------------------------------------- state */

static HMODULE g_self;
static HMODULE g_orig;
static void*   g_fn[NFUNC];
static HANDLE  g_log = (HANDLE)-1;
static int     g_inited;
static DWORD   g_mainThread;
static int     g_cfgLog;        /* [Debug] Log */
static int     g_cfgDeviceLog;  /* [Debug] DeviceLog: Detect's arguments and results (device_log.inc) */
static int     g_cfgWide = 1;   /* [Display] Widescreen */
static int     g_cfgLayout = 1; /* [Interface] Layout */
static int     g_cfgCursor = 100; /* [Interface] CursorSize, percent (100 = the game's own cursor, the default since 2026-12-05) */
static int     g_cfgMouseSpeed = 100;  /* [Interface] MouseSpeed, percent of the game's cursor movement (mouse_speed.inc) */
static int     g_cfgMouseFollow = 0;   /* [Interface] MouseSpeedFollowsScreen: the speed x screen height / 1080 */
static int     g_cfgCameraSpeed = 100; /* [Interface] CameraSpeed: the right-drag camera, percent (10-800) */
static int     g_cfgHud = 1;    /* [Interface] Hud, see ui_layout.inc */
static int     g_cfgWideBar;    /* [Interface] Hud=extended: Hud=right with the native 16:9 bar running to the left edge (wide_hud.inc) */
static float   g_cfgMaxAspect;  /* [Display] MaxAspect, width/height; 0 = no cap */
static int     g_uiOn;          /* UI layout active in this process */
static int     g_cfgAuto = 0;   /* [Debug] AutoCapture: capture each new screen automatically (only with FrameCapture) */
static int     g_cfgFontDump = 0; /* [Debug] FontDump: font_probe.inc's .raw dumps in SoulbringerModern\font_dump\ */
static int     g_cfgCapture = 0; /* [Debug] FrameCapture: frame captures in the log (F9, the screenshot key, AutoCapture); 0 = none */
static int     g_cfgHudMouse = 1; /* [Debug] HudMouse (default 1): HUD clicks and tooltips follow the moved HUD */
static int     g_cfgText = 200;  /* the proxy's tooltip stretch, percent (only without the text hook: the Tooltips size; else 100) */
static int     g_cfgStock;      /* [Debug] Stock: every enhancement off (the game as shipped); Log and the screenshot key still work */
static int     g_cfgTextHook;   /* [Debug] TextHook (default 1): the game lays out its text at the [Text] sizes itself (text_scale.inc); 0 = troubleshooting only */
static int     g_cfgFontPlaces; /* [Debug] FontPlaces: each place of a shared font gets its own copy of the font (font_places.inc) */
static int     fp_config(const char* ini, int places); /* text sizes ([Text] ...): the kinds' sizes into g_cfgTextKind, and with places != 0 the items' own sizes (+ [PlaceTextScale]); returns the largest place size (0 = none) */
static int     g_cfgFontPages;  /* font slots 0x4E-0x51 created larger in A8R8G8B8 (font_hd.inc): on whenever [Fonts] redraws a font (was [Debug] FontPages) */
static int     g_cfgMenuFont;   /* [Fonts] Menu: menu font magc redrawn: 1 Soulbringer Uncial (Eagle Lake), 2 MedievalSharp, 3 a file of your own; 0 = the game's (needs TextHook) */
static char    g_cfgMenuFile[260], g_cfgMenuFace[64]; static int g_cfgMenuWeight = 400;   /* [Fonts] Menu=<file>: the file, the face and weight read from it */
static char    g_cfgNameFile[260], g_cfgNameFace[64]; static int g_cfgNameWeight = 400;   /* [Fonts] Names=<file> */
static int     g_cfgMenuWanted; /* the setting before the TextHook check (for the log) */
static int     g_cfgMenuQTail;  /* [FontFixes] MenuQTail: 1 = the next letter starts under the menu font Q's tail (no gap in "Quit"), 0 = after it (font_hd.inc g_fpgMenuQTail) */
static int     g_cfgNameFont;   /* [Fonts] Names: name/message fonts mgrn/mred redrawn: 1 = the bundled Soulbringer Text, 2 = a file of your own; 0 = the game's (needs TextHook) */
static int     g_cfgNameWanted;
static int     g_cfgJournalFont; /* [Fonts] Journal: journal font phil: 1 Soulbringer Text (the same typeface, one pixel larger), 2 Cardo, 3 the game's */
static int     g_cfgTipFont;    /* [Fonts] Tooltips: tooltip font hbut: 1 Soulbringer Text (hbut has mgrn's letters), 2 Cardo, 3 the game's */
static int     g_cfgCredFont;   /* [Fonts] Credits: 1 = cred (credits, GAME OVER) from the bundled Soulbringer Credits, 0 = the game's */
static int     g_cfgNumFont;    /* [Fonts] Numbers: 1 = combat numbers numr/numg redrawn (Montserrat ExtraBold), 0 = the game's digits */
static int     g_cfgUiFont;     /* [Fonts] Interface: 1 = interface fonts 16xY/16xB/16xX redrawn (Montserrat ExtraBold), 0 = the game's pixel font */
static int     g_cfgChoiceHighlight = 1;   /* [Interface] ChoiceHighlight (experimental): the hovered conversation choice underlined (choice_highlight.inc) */
static int     g_cfgMenuButtons = 1;    /* [Fixes] MenuButtons (experimental): the character screen's - and + centred in their sockets (menu_buttons.inc) */
static int     g_cfgItemNumbers = 1;    /* [Fixes] ItemNumbers (experimental): prices and counts in front of the 3D items (item_numbers.inc) */
static int     g_cfgMenuHudOrbs = 1;    /* [Fixes] MenuHudOrbs (experimental): the bottom bar's orbs on menu screens unsmoothed (menu_orbs.inc) */
static int     g_cfgTextBufferFlush = 1; /* [Fixes] LongText (experimental, 2026-12-07): the layout flushed before the renderer draws a full vertex buffer early, so long text (item descriptions at 4K) is placed whole (text_buffer.inc) */
static int     g_cfgCompassSize = 100;  /* [Interface] CompassSize (live; 2026-12-25, user): the compass in percent of its 4:3 size (ui_compass_size in ui_layout.inc) */
static int     g_cfgHudFadeTime = 100;  /* [Interface] HudFadeTime (experimental, live; 2026-12-24, HUD fade phase 3): the fade's delay and length in percent of 0.3 s + 0.4 s (hud_fade.inc) */
static int     g_cfgHudOpacity = 100;      /* [Interface] HudOpacity (experimental, live; 2026-12-24, HUD fade phase 2H; named HudFade until 2026-12-24, never released): the HUD's opacity while the mouse is away (hud_fade.inc): 100 = always solid, 0 = hidden, 1-99 = see-through */
static int     g_cfgHudFadeLayers = 1;  /* [Debug] HudFadeLayers (developer only, not in the shipped ini; 2026-12-24, plan U4/4c (a)): 1 = the see-through HUD's overlapping layers blended once (depth pre-pass, hud_fade.inc); 0 = each layer on its own */
static int     g_cfgHudFadeTest = 100;  /* [Debug] HudFadeTest (developer only, not in the shipped ini; 2026-12-24, HUD fade phase 1H): 0 = the HUD hidden in gameplay (hud_fade.inc); 100 = off */
static int     g_cfgHudCompass = 0;     /* [Fixes] HudCompass (experimental, off by default: user 2026-12-07, the original look until all smoothing can go; docs/OPTIONS_SCREEN_SHARPNESS.md): the compass unsmoothed (hud_compass.inc) */
static int     g_cfgThumbOnTop = 1;     /* [Fixes] ScrollThumbOnTop (experimental): the description's scroll thumb drawn over the game's black cover (thumb_cover.inc) */
static int     g_cfgSharpNPCs = 0;
static int     g_cfgSharpMovementTrail = 0;
static int     g_cfgTextureEdges = 0;  /* [Fixes] TextureEdges (experimental): wrapped textures clamped at the page edge (texture_edges.inc) */
static int     g_cfgSharpPlayer = 0;
static int     g_cfgSharpCursor = 0;  /* [Fixes] SharpCursor: point-sampled cursor frames */
static int     g_cfgOptionsScreen = 0;  /* [Fixes] OptionsScreen: sharp original Options controls */
static int     g_cfgDialogBoxes = 1;    /* [Fixes] DialogBoxes (experimental): sharp quit/load boxes and button feedback */
static int     g_cfgMenuTexels = 1;    /* [Fixes] MenuTexels (experimental): the menu screens' background tiles sample all their texels (hud_texels.inc) */
static int     g_cfgFullColor = 0;    /* [Textures] FullColor (experimental): no DXT1 copies of the textures (texture_color.inc) */
static int     g_cfgWideMenus = 1;     /* [Interface] WideMenus (experimental): full-screen menus in 16:9 where the art is there (wide_menus.inc) */
static int     g_cfgHudTexels = 1;     /* [Fixes] HudTexels (experimental): HUD tiles sample all their texels (hud_texels.inc) */
static int     g_cfgUiSpacing = 1;     /* [FontFixes] InterfaceSpacing (experimental): even gaps in the redrawn interface fonts 16xY/16xB/16xX (ui_font_spacing.inc) */
static int     g_cfgTextFontSpacing = 1; /* [FontFixes] NamesTooltipsSpacing (experimental): even gaps in the text fonts hbut/mgrn/mred, letter pairs spaced by their ink (text_font_spacing.inc) */
static int     g_cfgTextBaseline = 1;  /* [FontFixes] EvenLetterHeights (experimental): every glyph of a scaled font drawn at its exact scaled height, one baseline (text_baseline.inc) */
static int     g_cfgMenuOverhang = 1;  /* [FontFixes] MenuSpacing (experimental): menu-font letters whose ink reaches past their advance (f, j, R, h, r, x) keep the face's spacing (font_overhang.inc) */
static int     g_cfgDragMargin = 8;    /* [Interface] DragGrabMargin: px above/below the thumb that still grab it, at 1080p (scroll_drag.inc) */
static int     g_cfgDragScroll = 1;    /* [Interface] DragScrollBar (experimental): the item description's scroll bar dragged with the mouse (scroll_drag.inc) */
static int     g_cfgDescSpacing = 1;   /* [FontFixes] DescriptionSpacing (experimental): item descriptions wrapped at the box's width on screen, lines moved by its left edge (text_box.inc, text_box_hook.inc) */
static int     g_cfgJournalSpacing = 1;   /* [FontFixes] JournalSpacing (experimental): journal text wrapped at its page's width on screen, the game's letter spacing kept (journal_text.inc) */
static int     g_cfgTextSpacing = 1;   /* [FontFixes] WideTextLines (experimental): one-line text moved as one line, the game's letter pitch kept (text_spacing.inc) */
static int     g_cfgHudOrbTops = 1;     /* [Fixes] HudOrbTops (experimental): the orb tops 1:1 on the bar's texels; with Hud=extended from the wide bar's art (orb_tops.inc) */
static int     g_cfgHideSpaceQuads = 1; /* [FontFixes] HideSpaceQuads: collapse the game's space quads (material-0 text, 1 px lines; docs/TEXT_SPACE_LINES.md) */
static int     g_cfgMenuKey = 0x79; /* [Interface] MenuKey: the in-game settings menu (settings_menu.inc), VK code, default F10, 0 = off */
static int     g_cfgBrightness = 100; /* [Display] Brightness: the game's F2/F3 level, 10-300 % (0 = off: Stock; brightness.inc) */
static int     g_cfgEaxNotice = 5; /* [Sound] EaxNotice: seconds the message whether EAX is on stays (1-60, 0 = off; eax_notice.inc) */
static int     g_cfgTexLog, g_cfgTexDump; /* [Debug] TextureLog, TextureDump: HD textures phase 0 (texture_log.inc) */
static void    tl_config(const char* ini);   /* texture_log.inc */
static int     g_cfgFontPageScale; /* [Debug] FontPageScale: 0 = the largest text size /100 rounded up (always 4 with redrawn fonts) */
static int     g_fpgK;          /* font page scale while the larger font pages are on, 0 = off (font_hd.inc) */
static void    fpg_config(void);   /* font_hd.inc: the redraw choices from the [Fonts] settings */
static void    bh_install(void);              /* text_box_hook.inc: [FontFixes] DescriptionSpacing */
static void    bh_uninstall(void);
static void    us_install(void);              /* ui_font_spacing.inc: [FontFixes] InterfaceSpacing, from tx_install() */
static void    fpg_own_install(void);         /* font_hd.inc: own metrics for phil/hbut (step 5), from tx_install() */
static void    el_install(void);              /* font_ellipsis.inc: the ellipsis in 16xY/16xB/16xX, from tx_install() */
static int     g_txPct = 100;   /* game-side text scale in percent while the text hook is in */
/* the size of each kind of text (from the [Text] settings, ts_kinds in font_places.inc), by the game font each kind is drawn with
   (font map from the decoded text of all sessions, DEVLOG 2026-11-23 "text kinds checked"):
     0 Journal   phil                journal titles and entries
     1 Tooltip   hbut                every cursor tooltip, place names
     2 Menu      magc                main menu, save/load list, quit dialog, conversations
     3 Interface 16xY/B/X, 5px*      options menu, character stats, inventory numbers, HUD column labels
                                     (5px* = the same texts below 1000 px screen width)
     4 Name      mgrn, mred          names over characters, pick-up / "Empty." / "Locked." messages
     5 Number    numg, numr          not seen on screen in any session yet
     6 Credits   cred                credits */
#define TEXT_KINDS 7
static int     g_cfgTextKind[TEXT_KINDS];
/* td_file[] order: 5PxB 5PxG 5PxR 5PxX 5PxY 16xB 16xX 16xY phil hbut magc mgrn mred cred numg numr */
static const unsigned char g_fontKind[16] = { 3, 3, 3, 3, 3, 3, 3, 3, 0, 1, 2, 4, 4, 6, 5, 5 };
static int     g_txPctFile[16];   /* scale per font file while the text hook is in */
static float   g_gts = 1.0f;    /* the same as a factor, for the tooltip rules in ui_layout.inc */
static int     g_shotKey = 0x7A; /* [Debug] ScreenshotKey (VK code, default F11; 0 = off), see screenshot.inc */
static char    g_dir[600];      /* folder of this DLL (the game folder), with trailing backslash */
/* "F11", "f5", "0"/"off"/"" -> VK code */
static int shot_parse_key(const char* s) {
    int n = 0;
    if ((s[0] | 0x20) != 'f') return 0;
    for (s++; *s >= '0' && *s <= '9'; s++) n = n * 10 + (*s - '0');
    return n >= 1 && n <= 24 ? 0x6F + n : 0;
}

/* exe globals found by static analysis of SoulbringeVCnoeax.exe */
#define EXE_CURSOR     ((volatile int*)0x3559114)          /* game cursor {x, y, z, buttons}: DirectInput reads into it */
#define EXE_RDRAG      ((volatile unsigned char*)0x6B840C) /* right-button camera drag holds the cursor in place */
#define EXE_SCREEN_W   ((volatile int*)0x367370C)
#define EXE_SCREEN_H   ((volatile int*)0x3673708)
#define EXE_RENDERER   ((volatile DWORD*)0x35767D4)

/* ---------------------------------------------------------------- log */

static char g_buf[16384];
static int  g_blen;

static void flush(void) {
    DWORD w;
    if (g_log != (HANDLE)-1 && g_blen) { WriteFile(g_log, g_buf, g_blen, &w, 0); FlushFileBuffers(g_log); }
    g_blen = 0;
}
static int si_mask(const char* in, char* out, int cap);   /* sysinfo.inc: user/computer names hidden */
static char g_mline[1400];
/* every log line goes through here: user and computer names are hidden (sysinfo.inc) */
static __attribute__((noinline)) void put(const char* s) {
    si_mask(s, g_mline, sizeof g_mline);
    for (s = g_mline; *s; s++) { if (g_blen >= (int)sizeof(g_buf) - 1) flush(); g_buf[g_blen++] = *s; }
}
static char g_line[1024];
#define LOG(...) do { wsprintfA(g_line, __VA_ARGS__); put(g_line); } while (0)
#include "sysinfo.inc"

/* float -> "%.2f" style text (wsprintf has no float support) */
static char* ftoa(float f, char* out) {
    char* p = out;
    if (f != f) { out[0]='n'; out[1]='a'; out[2]='n'; out[3]=0; return out; }
    if (f < 0) { *p++ = '-'; f = -f; }
    if (f > 2e9f) { *p++='b'; *p++='i'; *p++='g'; *p=0; return out; }
    unsigned ip = (unsigned)f;
    unsigned fr = (unsigned)((f - (float)ip) * 1000.0f + 0.5f);
    if (fr >= 1000) { ip++; fr -= 1000; }
    wsprintfA(p, "%u.%03u", ip, fr);
    return out;
}

static BOOL readable(const void* p, DWORD n) { return p && !IsBadReadPtr(p, n); }


/* ---------------------------------------------------------------- widescreen patch
 * SoulbringeVCnoeax.exe 0x4DC540 computes the projection scales:
 *   yscale = -0.8 * (4*H)/(3*W)   (already follows the screen shape)
 *   xscale =  0.8 * zoom          (fixed -> image stretched sideways on non-4:3)
 * At 0x4DC5CD the 12 bytes  "fld [0.8]; fmul [zoom]"  are replaced with
 * "call ws_xscale; nop x7". ws_xscale pushes 0.8*(4*H)/(3*W)*zoom, giving square
 * pixels and a wider horizontal view (Hor+) at any aspect ratio.
 */
#define WS_ADDR 0x4DC5CD
static const unsigned char ws_orig[12] = { 0xD9,0x05,0xA8,0x66,0x68,0x03, 0xD8,0x0D,0xFC,0x83,0x6B,0x00 };
float ws_k = 0.8f * 4.0f / 3.0f;
extern void ws_xscale(void);
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _ws_xscale\n"
    "_ws_xscale:\n"
    "  fild DWORD PTR ds:0x3673708\n"     /* H */
    "  fmul DWORD PTR [_ws_k]\n"          /* * 0.8*4/3 */
    "  fidiv DWORD PTR ds:0x367370C\n"    /* / W */
    "  fmul DWORD PTR ds:0x6B83FC\n"      /* * zoom (as the original did) */
    "  ret\n"
    ".att_syntax prefix\n");

static int g_wsApplied;

static void restore_widescreen(void) {
    unsigned char* p = (unsigned char*)WS_ADDR;
    DWORD old, i;
    if (!g_wsApplied) return;
    if (!VirtualProtect(p, 12, 0x40, &old)) return;
    for (i = 0; i < 12; i++) p[i] = ws_orig[i];
    VirtualProtect(p, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 12);
    g_wsApplied = 0;
}

static void apply_widescreen(void) {
    unsigned char* p = (unsigned char*)WS_ADDR;
    DWORD old, i;
    if (!g_cfgWide) { LOG("widescreen: disabled in SoulbringerModern.ini\r\n"); return; }
    if (!readable(p, 12)) { LOG("widescreen: target not readable - not this exe?\r\n"); return; }
    {
        /* A previous instance of this DLL may have patched the exe and been
           unloaded without restoring (the game loads the renderer twice).
           Our patch is "E8 rel32" followed by 7 NOPs: accept it and re-point. */
        int ours = p[0] == 0xE8;
        for (i = 5; i < 12; i++) if (p[i] != 0x90) ours = 0;
        if (!ours) {
            for (i = 0; i < 12; i++) if (p[i] != ws_orig[i]) {
                LOG("widescreen: original bytes did not match at %08X (byte %u = %02X) - patch NOT applied\r\n", WS_ADDR, i, p[i]);
                return;
            }
        } else {
            LOG("widescreen: found an earlier copy of our patch, re-pointing it\r\n");
        }
    }
    if (!VirtualProtect(p, 12, 0x40 /*PAGE_EXECUTE_READWRITE*/, &old)) { LOG("widescreen: VirtualProtect failed\r\n"); return; }
    {
        DWORD rel = (DWORD)ws_xscale - (WS_ADDR + 5);
        p[0] = 0xE8;
        p[1] = (unsigned char)rel; p[2] = (unsigned char)(rel >> 8); p[3] = (unsigned char)(rel >> 16); p[4] = (unsigned char)(rel >> 24);
        for (i = 5; i < 12; i++) p[i] = 0x90;
    }
    VirtualProtect(p, 12, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 12);
    g_wsApplied = 1;
    LOG("widescreen: Hor+ patch applied at %08X\r\n", WS_ADDR);
}

static void tx_install(void);
static int tx_live(int (*ri)(const char* sec, const char* key, int def), void (*rs)(const char* sec, const char* key, const char* def, char* out, int cap));   /* [Text] sizes changed while the game runs (live_settings.inc) */
static void tx_uninstall(void);

#include "subtitles.inc"  /* [Interface] Subtitles: the game's text in another language */
#include "voices.inc"     /* [Interface] Voices: the spoken lines from another language's folder (VOICE_LANGUAGE_PLAN) */
#include "ai_fix.inc"     /* [Fixes] PathfindingFix: GOG's pathfinding hooks in ai.dll undone (experimental) */
#include "live_settings.inc"   /* the ini read again while the game runs: per-frame settings change live (LAUNCHER_PLAN 12.3) */

/* ---------------------------------------------------------------- init */

static int lstrcmp_(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a != *b; }
/* ---- ini helpers ---- */
/* settings that could not be used, logged once the log is open (cfg_bad) */
static char g_cfgWarn[600]; static int g_cfgWarnLen;
static int  g_cfgOldIni;        /* the ini still has a [UI] section (0.2-dev format before 2026-11-28) */
static void cfg_bad(const char* sec, const char* key, const char* val) {
    if (g_cfgWarnLen < (int)sizeof g_cfgWarn - 120)
        g_cfgWarnLen += wsprintfA(g_cfgWarn + g_cfgWarnLen, " [%s] %s=%s;", sec, key, val);
}
/* the value as one lower-case word, without spaces, up to a ';' comment on the same line
   (GetPrivateProfileString keeps those) */
static void ini_word(const char* t, char* w, int cap) {
    int i, n = 0;
    for (i = 0; t[i] && t[i] != ';' && n < cap - 1; i++) if (t[i] != ' ' && t[i] != '\t') w[n++] = (char)(t[i] >= 'A' && t[i] <= 'Z' ? t[i] + 32 : t[i]);
    w[n] = 0;
}
static int ini_word_is(const char* t, const char* a, const char* b, const char* c) {
    char w[40];
    ini_word(t, w, sizeof w);
    return (a && !lstrcmp_(w, a)) || (b && !lstrcmp_(w, b)) || (c && !lstrcmp_(w, c));
}
/* a font choice ([Fonts] ...): names = "word:value word:value ..." (lower case). Empty = follow
   All (sharp: 1, else 0); Original / Off / 0 = 0; Sharp / On / 1 = 1; a listed word = its value;
   anything else is logged and treated as empty. */
static int ini_pick(const char* t, int sharp, const char* sec, const char* key, const char* names) {
    char w[40]; const char* p = names;
    ini_word(t, w, sizeof w);
    if (!w[0]) return sharp ? 1 : 0;
    if (!lstrcmp_(w, "original") || !lstrcmp_(w, "off") || !lstrcmp_(w, "0")) return 0;
    if (!lstrcmp_(w, "sharp") || !lstrcmp_(w, "on") || !lstrcmp_(w, "1")) return 1;
    while (*p) {
        int i = 0;
        while (p[i] && p[i] != ':' && w[i] == p[i]) i++;
        if (p[i] == ':' && !w[i]) return p[i + 1] - '0';
        while (*p && *p != ' ') p++;
        while (*p == ' ') p++;
    }
    cfg_bad(sec, key, t);
    return sharp ? 1 : 0;
}
/* a value naming a font file: ends in .ttf or .otf (before any ';' comment) */
static int ini_is_font_file(const char* t) {
    int n = 0;
    while (t[n] && t[n] != ';') n++;
    while (n > 0 && (t[n - 1] == ' ' || t[n - 1] == '\t')) n--;
    return n > 4 && t[n - 4] == '.' && ((t[n - 3] | 0x20) == 't' || (t[n - 3] | 0x20) == 'o') && (t[n - 2] | 0x20) == 't' && (t[n - 1] | 0x20) == 'f';
}
#include "ttf_name.inc"
/* [Fonts] Menu / Names = <file>: keep the path (relative to the game folder, or absolute), and
   read the face name and weight GDI will know it by from the file. 0 if it cannot be read. */
static int cfg_font_file(const char* t, char* file, char* face, int* weight) {
    static unsigned char head[12 + 16 * 64], tab[65536];
    char path[700]; HANDLE h; DWORD got, hlen = 0; unsigned off, len; int i, n = 0, ok = 0;
    while (*t == ' ' || *t == '\t') t++;
    for (i = 0; t[i] && t[i] != ';' && n < 259; i++) file[n++] = t[i];
    while (n > 0 && (file[n - 1] == ' ' || file[n - 1] == '\t')) n--;
    file[n] = 0;
    if (file[0] == '\\' || (file[0] && file[1] == ':')) wsprintfA(path, "%s", file); else wsprintfA(path, "%s%s", g_dir, file);
    h = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 1 /*FILE_SHARE_READ*/, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (h == (HANDLE)-1) { cfg_bad("Fonts", "file not found", file); return 0; }
    if (ReadFile(h, head, sizeof head, &hlen, 0) && ttf_table(head, hlen, "name", &off, &len)) {
        unsigned w = len < sizeof tab ? len : sizeof tab;
        if (SetFilePointer(h, (int)off, 0, 0) == off && ReadFile(h, tab, w, &got, 0) && ttf_family(tab, got, face, 64)) ok = 1;
        *weight = 400;
        if (ok && ttf_table(head, hlen, "OS/2", &off, &len) && SetFilePointer(h, (int)off, 0, 0) == off && ReadFile(h, tab, 8, &got, 0))
            *weight = ttf_weight(tab, got);
    }
    CloseHandle(h);
    if (!ok) cfg_bad("Fonts", "not a font file", file);
    return ok;
}
static void init(void) {
    char path[600], dir[600], exe[300], tmp[700];
    int i, n, slash = -1;
    g_inited = 1;
    g_mainThread = GetCurrentThreadId();

    n = (int)GetModuleFileNameA(g_self, path, sizeof(path));
    for (i = 0; i < n; i++) if (path[i] == '\\' || path[i] == '/') slash = i;
    for (i = 0; i <= slash; i++) dir[i] = path[i];
    dir[slash + 1] = 0;
    for (i = 0; i <= slash + 1 && i < (int)sizeof(g_dir) - 1; i++) g_dir[i] = dir[i];

    n = (int)GetModuleFileNameA(0, exe, sizeof(exe));
    {
        int s = -1, e = n;
        for (i = 0; i < n; i++) { if (exe[i] == '\\' || exe[i] == '/') s = i; if (exe[i] == '.') e = i; }
        for (i = s + 1; i < e; i++) tmp[i - s - 1] = exe[i];
        tmp[e - s - 1] = 0;
    }
    {
        char ini[700];
        wsprintfA(ini, "%sSoulbringerModern.ini", dir);
        /* The settings (layout of the ini, 2026-11-28: one section per area, text sizes by
           category, one switch for the fonts; the 0.2-dev keys of before are not read any more).
           [Display]   Widescreen (MaxAspect: hidden since 2026-12-26, read only with -DSBM_MAXASPECT)
           [Interface] Layout, Hud, CursorSize, MouseSpeed, MouseSpeedFollowsScreen, CameraSpeed
           [Text]: text sizes (ts_key in font_places.inc)
           [Fonts]     All = Sharp | Original, and per font: Names, Tooltips, Journal, Menu,
                       Interface, Numbers, Credits (empty = follow All)
           [Debug]     Log, FrameCapture, AutoCapture, ScreenshotKey, Stock, and the troubleshooting switches
                       TextHook, HudMouse, FontPlaces, FontPageScale
           [FontFixes] (with HideSpaceQuads), [Sound] EaxNotice, [Fixes] (PathfindingFix, the HUD fixes) */
        char t[300];
        int sharp;
        g_cfgWide = (int)GetPrivateProfileIntA("Display", "Widescreen", 1, ini);
        GetPrivateProfileStringA("UI", 0, "", t, sizeof t, ini);   /* the key names of an old [UI] section, if any */
        g_cfgOldIni = t[0] != 0;
        g_cfgLayout = (int)GetPrivateProfileIntA("Interface", "Layout", 1, ini);
        g_cfgCursor = (int)GetPrivateProfileIntA("Interface", "CursorSize", 100, ini);
        g_cfgCompassSize = (int)GetPrivateProfileIntA("Interface", "CompassSize", 100, ini);
        g_cfgMouseSpeed = (int)GetPrivateProfileIntA("Interface", "MouseSpeed", 100, ini);
        g_cfgMouseFollow = (int)GetPrivateProfileIntA("Interface", "MouseSpeedFollowsScreen", 0, ini) != 0;
        g_cfgCameraSpeed = (int)GetPrivateProfileIntA("Interface", "CameraSpeed", 100, ini);
        g_cfgDragScroll = (int)GetPrivateProfileIntA("Interface", "DragScrollBar", 1, ini);   /* experimental, on */
        g_cfgDragMargin = (int)GetPrivateProfileIntA("Interface", "DragGrabMargin", 8, ini);  /* only with DragScrollBar */
        g_cfgFullColor = (int)GetPrivateProfileIntA("Textures", "FullColor", 0, ini) == 1;   /* experimental, off */
        g_cfgWideMenus = (int)GetPrivateProfileIntA("Interface", "WideMenus", 1, ini);   /* experimental, on */
        GetPrivateProfileStringA("Interface", "Hud", "extended", t, sizeof t, ini);   /* default extended since 2026-12-08 (user) */
        cfg_hud_parse(t, &g_cfgHud, &g_cfgWideBar);   /* extended = right + the native 16:9 bar (falls back to right) */
        g_cfgLog  = (int)GetPrivateProfileIntA("Debug", "Log", 0, ini);
        g_cfgAuto = (int)GetPrivateProfileIntA("Debug", "AutoCapture", 0, ini);
        g_cfgCapture = (int)GetPrivateProfileIntA("Debug", "FrameCapture", 0, ini);
        g_cfgFontDump = (int)GetPrivateProfileIntA("Debug", "FontDump", 0, ini);
        g_cfgDeviceLog = (int)GetPrivateProfileIntA("Debug", "DeviceLog", 0, ini);   /* device_log.inc: recording only */
        if (!g_cfgCapture) g_cfgAuto = 0;     /* no captures at all: F9 and the screenshot key only mark the log */
        GetPrivateProfileStringA("Debug", "ScreenshotKey", "F11", t, 16, ini);
        g_shotKey = shot_parse_key(t);
        GetPrivateProfileStringA("Interface", "MenuKey", "F10", t, 16, ini);   /* the in-game settings menu (LAUNCHER_PLAN 12.5) */
        g_cfgMenuKey = shot_parse_key(t);
        GetPrivateProfileStringA("Interface", "Subtitles", "english", t, 16, ini);   /* subtitles.inc (LAUNCHER_PLAN 13) */
        g_cfgSubtitles = sub_lang_find(t);
        if (g_cfgSubtitles < 0) { LOG("subtitles: [Interface] Subtitles=%s unknown: the game's own language\r\n", t); g_cfgSubtitles = 0; }
        GetPrivateProfileStringA("Interface", "Voices", "english", t, 16, ini);   /* voices.inc (VOICE_LANGUAGE_PLAN) */
        g_cfgVoices = sub_lang_find(t);
        if (g_cfgVoices < 0) { LOG("voices: [Interface] Voices=%s unknown: English voices\r\n", t); g_cfgVoices = 0; }
        g_cfgStock = (int)GetPrivateProfileIntA("Debug", "Stock", 0, ini);
        /* troubleshooting switches, on by default (not in the shipped ini's main sections) */
        g_cfgTextHook = (int)GetPrivateProfileIntA("Debug", "TextHook", 1, ini);
        g_cfgHudMouse = (int)GetPrivateProfileIntA("Debug", "HudMouse", 1, ini);
        g_cfgHudFadeTest = (int)GetPrivateProfileIntA("Debug", "HudFadeTest", 100, ini);   /* developer: 0 hides the HUD (docs/HUD_FADE_PLAN.md phase 1H) */
        g_cfgHudFadeLayers = (int)GetPrivateProfileIntA("Debug", "HudFadeLayers", 1, ini);   /* developer: 0 = see-through layers blended one by one (plan 4c) */
        g_cfgFontPlaces = (int)GetPrivateProfileIntA("Debug", "FontPlaces", 0, ini);
        g_cfgHideSpaceQuads = (int)GetPrivateProfileIntA("FontFixes", "HideSpaceQuads", 1, ini);   /* [FontFixes] since 2026-12-07 (before: [Fixes], from 2026-12-05 [Debug]; old places not read) */
        g_cfgHudOrbTops = (int)GetPrivateProfileIntA("Fixes", "HudOrbTops", 1, ini);   /* experimental, on */
        g_cfgHudTexels = (int)GetPrivateProfileIntA("Fixes", "HudTexels", 1, ini);     /* experimental, on */
        g_cfgMenuTexels = (int)GetPrivateProfileIntA("Fixes", "MenuTexels", 1, ini);   /* experimental, on */
        g_cfgMenuButtons = (int)GetPrivateProfileIntA("Fixes", "MenuButtons", 1, ini); /* experimental, on */
        g_cfgChoiceHighlight = (int)GetPrivateProfileIntA("Interface", "ChoiceHighlight", 1, ini); /* experimental, on */
        g_cfgHudOpacity = (int)GetPrivateProfileIntA("Interface", "HudOpacity", 100, ini);   /* experimental, off (100) */
        g_cfgHudFadeTime = (int)GetPrivateProfileIntA("Interface", "HudFadeTime", 100, ini);   /* percent of the fade's times */
        g_cfgItemNumbers = (int)GetPrivateProfileIntA("Fixes", "ItemNumbers", 1, ini); /* experimental, on */
        g_cfgMenuHudOrbs = (int)GetPrivateProfileIntA("Fixes", "MenuHudOrbs", 1, ini); /* experimental, on */
        g_cfgHudCompass = (int)GetPrivateProfileIntA("Fixes", "HudCompass", 0, ini);   /* experimental, off */
        g_cfgTextBufferFlush = (int)GetPrivateProfileIntA("Fixes", "LongText", 1, ini);   /* experimental, on */
        g_cfgSharpNPCs = (int)GetPrivateProfileIntA("Fixes", "SharpNPCs", 0, ini);
        g_cfgSharpMovementTrail = (int)GetPrivateProfileIntA("Fixes", "SharpMovementTrail", 0, ini);
        g_cfgTextureEdges = (int)GetPrivateProfileIntA("Fixes", "TextureEdges", 0, ini);   /* experimental, off */
        g_cfgSharpPlayer = (int)GetPrivateProfileIntA("Fixes", "SharpPlayer", 0, ini);
        g_cfgSharpCursor = (int)GetPrivateProfileIntA("Fixes", "SharpCursor", 0, ini);
        g_cfgOptionsScreen = (int)GetPrivateProfileIntA("Fixes", "OptionsScreen", 0, ini);
        g_cfgDialogBoxes = (int)GetPrivateProfileIntA("Fixes", "DialogBoxes", 1, ini); /* experimental, on */
        g_cfgThumbOnTop = (int)GetPrivateProfileIntA("Fixes", "ScrollThumbOnTop", 1, ini); /* experimental, on */
        g_cfgTextSpacing = (int)GetPrivateProfileIntA("FontFixes", "WideTextLines", 1, ini); /* experimental, on */
        g_cfgDescSpacing = (int)GetPrivateProfileIntA("FontFixes", "DescriptionSpacing", 1, ini); /* experimental, on */
        g_cfgJournalSpacing = (int)GetPrivateProfileIntA("FontFixes", "JournalSpacing", 1, ini) != 0; /* experimental, on */
        g_cfgMenuOverhang = (int)GetPrivateProfileIntA("FontFixes", "MenuSpacing", 1, ini); /* experimental, on */
        g_cfgUiSpacing = (int)GetPrivateProfileIntA("FontFixes", "InterfaceSpacing", 1, ini); /* experimental, on */
        g_cfgTextBaseline = (int)GetPrivateProfileIntA("FontFixes", "EvenLetterHeights", 1, ini); /* experimental, on */
        g_cfgTextFontSpacing = (int)GetPrivateProfileIntA("FontFixes", "NamesTooltipsSpacing", 1, ini); /* experimental, on */
        g_cfgFontPageScale = (int)GetPrivateProfileIntA("Debug", "FontPageScale", 0, ini);
        g_cfgBrightness = (int)GetPrivateProfileIntA("Display", "Brightness", 100, ini);   /* brightness.inc: live, written by the F2/F3 keys */
        if (g_cfgBrightness < 10) g_cfgBrightness = 10; if (g_cfgBrightness > 300) g_cfgBrightness = 300;   /* as live_settings.inc (0 only from Stock) */
        g_cfgEaxNotice = (int)GetPrivateProfileIntA("Sound", "EaxNotice", 5, ini);   /* seconds, 0 = off; 2026-12-08 (user): was 1 = 10 s */
        g_cfgPathFix = (int)GetPrivateProfileIntA("Fixes", "PathfindingFix", 1, ini);   /* experimental: on by default since 2026-12-08 (user); [Fixes] since 2026-12-05 ([Debug] no longer read since 2026-12-07) */
        tl_config(ini);            /* TextureLog, TextureDump */
#ifdef SBM_MAXASPECT                   /* hidden since 2026-12-26 (user): read only in a build with -DSBM_MAXASPECT (live_settings.inc) */
        GetPrivateProfileStringA("Display", "MaxAspect", "0", t, 32, ini);   /* "0"/"off"/"none", "16:9", "21:9", "64/27", "2.39" ... */
        g_cfgMaxAspect = cfg_aspect_parse(t);   /* never below 4:3 */
#endif

        /* [Fonts]: All = Sharp (default) or Original; each font: empty = follow All, a name, or
           (Names, Menu) the path of a .ttf / .otf file of your own, relative to the game folder */
        GetPrivateProfileStringA("Fonts", "All", "Sharp", t, 32, ini);
        sharp = !ini_word_is(t, "original", "off", "0");
        if (sharp && !ini_word_is(t, "sharp", "on", "1")) cfg_bad("Fonts", "All", t);
        GetPrivateProfileStringA("Fonts", "Interface", "", t, 32, ini);
        g_cfgUiFont = ini_pick(t, sharp, "Fonts", "Interface", "montserrat:1");
        GetPrivateProfileStringA("Fonts", "Numbers", "", t, 32, ini);
        g_cfgNumFont = ini_pick(t, sharp, "Fonts", "Numbers", "montserrat:1");
        GetPrivateProfileStringA("Fonts", "Credits", "", t, 32, ini);
        g_cfgCredFont = ini_pick(t, sharp, "Fonts", "Credits", "soulbringercredits:1 credits:1");
        GetPrivateProfileStringA("Fonts", "Tooltips", "", t, 32, ini);   /* 1 Soulbringer Text, 2 Cardo, 3 the game's */
        g_cfgTipFont = ini_pick(t, sharp, "Fonts", "Tooltips", "soulbringertext:1 text:1 cardo:2");
        g_cfgTipFont = g_cfgTipFont ? g_cfgTipFont : 3;
        GetPrivateProfileStringA("Fonts", "Journal", "", t, 32, ini);
        g_cfgJournalFont = ini_pick(t, sharp, "Fonts", "Journal", "soulbringertext:1 text:1 cardo:2");
        g_cfgJournalFont = g_cfgJournalFont ? g_cfgJournalFont : 3;
        GetPrivateProfileStringA("Fonts", "Menu", "", t, sizeof t, ini);   /* 1 Soulbringer Uncial, 2 MedievalSharp, 3 a file */
        if (ini_is_font_file(t)) g_cfgMenuFont = cfg_font_file(t, g_cfgMenuFile, g_cfgMenuFace, &g_cfgMenuWeight) ? 3 : 1;
        else g_cfgMenuFont = ini_pick(t, sharp, "Fonts", "Menu", "soulbringeruncial:1 uncial:1 eaglelake:1 medievalsharp:2");
        GetPrivateProfileStringA("Fonts", "Names", "", t, sizeof t, ini);  /* 1 Soulbringer Text, 2 a file */
        if (ini_is_font_file(t)) g_cfgNameFont = cfg_font_file(t, g_cfgNameFile, g_cfgNameFace, &g_cfgNameWeight) ? 2 : 1;
        else g_cfgNameFont = ini_pick(t, sharp, "Fonts", "Names", "soulbringertext:1 text:1");
        g_cfgMenuQTail = (int)GetPrivateProfileIntA("FontFixes", "MenuQTail", 1, ini);   /* only matters with the menu font redrawn; on by default (user, 2026-12-05) */
        g_cfgMenuWanted = g_cfgMenuFont;
        g_cfgNameWanted = g_cfgNameFont;
        if (!g_cfgTextHook) { g_cfgMenuFont = 0; g_cfgNameFont = 0; }      /* their new cells are described to the game by the text hook */

        if (g_cfgStock) {          /* reference screenshots of the unmodified game: override every enhancement */
            /* Every setting that changes what the game shows is switched off here (or, for the HD
               textures, th_config(ini, g_cfgStock) and td_config: texture_*.inc). Only recording and
               measuring stays: Log, AutoCapture, ScreenshotKey, TextureLog, TextureDump. The replay
               test "stock" fails when a setting is added without being listed as one or the other. */
            g_cfgWide = 0; g_cfgLayout = 0; g_cfgMaxAspect = 0; g_cfgCursor = 100;
            g_cfgCompassSize = 100;    /* the compass as the game sizes it (with Layout=0 nothing re-sizes it anyway) */
            g_cfgMouseSpeed = 100; g_cfgMouseFollow = 0; g_cfgCameraSpeed = 100;   /* the cursor and camera move by the mouse counts, as shipped */
            g_cfgWideBar = 0;          /* the widescreen bar is drawn from a texture of our own */
            g_cfgHudFadeTest = 100;    /* the HUD as the game draws it */
            g_cfgHudOpacity = 100;        /* ... always shown */
            g_cfgFullColor = 0;        /* the game's own compressed textures */
            g_cfgWideMenus = 0;        /* the menus' side strips too */
            g_cfgHudMouse = 0; g_cfgTextHook = 0; g_cfgFontPlaces = 0; g_cfgHideSpaceQuads = 0; g_cfgUiFont = 0; g_cfgNumFont = 0; g_cfgCredFont = 0; g_cfgMenuFont = 0; g_cfgNameFont = 0; g_cfgTipFont = 3; g_cfgJournalFont = 3;
            g_cfgEaxNotice = 0;        /* the EAX message is drawn from a texture of our own */
            g_cfgBrightness = 0;       /* the game's own F2/F3 (fast, no limits, nothing shown) */
            g_cfgMenuKey = 0;          /* the settings menu: drawn over the game, it writes the ini */
            g_cfgSubtitles = 0;        /* the game's text in its own language */
            g_cfgVoices = 0;           /* the game's own voices */
            g_cfgPathFix = 0;          /* GOG's pathfinding hooks are part of the game as shipped */
            g_cfgHudOrbTops = 0;       /* the orb tops as the game draws them */
            g_cfgHudTexels = 0;        /* the HUD tiles' texture coordinates as the game sets them */
            g_cfgMenuTexels = 0;       /* the menu backgrounds' texture coordinates as the game sets them */
            g_cfgMenuButtons = 0;      /* the character screen's - and + where the game draws them */
            g_cfgChoiceHighlight = 0;  /* the conversation choices as the game draws them */
            g_cfgItemNumbers = 0;      /* the items over their prices and counts, as the game draws them */
            g_cfgMenuHudOrbs = 0;      /* the menu screens' bar orbs as the game draws them */
            g_cfgHudCompass = 0;       /* the compass as the game draws it */
            g_cfgTextBufferFlush = 0;  /* the layout flushed only at the game's own RenderAllBuffers */
            g_cfgThumbOnTop = 0;       /* the scroll thumb under the game's black cover, as shipped */
            g_cfgSharpNPCs = 0;
            g_cfgSharpMovementTrail = 0;
            g_cfgTextureEdges = 0;     /* textures wrap where the game asks, as shipped */
            g_cfgSharpPlayer = 0;
            g_cfgSharpCursor = 0;
            g_cfgOptionsScreen = 0;
            g_cfgDialogBoxes = 0;      /* the quit/load dialog box as the game draws it */
            g_cfgTextSpacing = 0;      /* text letters each moved by their own centre, as the layout did before */
            g_cfgDragScroll = 0;       /* the description's scroll bar moves by the game's clicks only */
            g_cfgDescSpacing = 0;      /* item descriptions wrapped at the game's width, letters moved by their own centre */
            g_cfgJournalSpacing = 0;   /* journal text wrapped at the game's width, letters moved by their own centre */
            g_cfgMenuOverhang = 0;     /* (the menu font is the game's under Stock anyway) */
            g_cfgUiSpacing = 0;        /* (so is the interface font) */
            g_cfgTextBaseline = 0;     /* glyph boxes rounded one by one, as the text hook did before */
            g_cfgTextFontSpacing = 0;  /* (so are the text fonts' own cells) */
        }
        g_cfgFontPages = g_cfgUiFont || g_cfgNumFont || g_cfgCredFont || g_cfgMenuFont || g_cfgNameFont || g_cfgTipFont < 3 || g_cfgJournalFont < 3;
        if (g_cfgCursor < 50) g_cfgCursor = 50; if (g_cfgCursor > 600) g_cfgCursor = 600;
        if (g_cfgCompassSize < 50) g_cfgCompassSize = 50; if (g_cfgCompassSize > 200) g_cfgCompassSize = 200;
        if (g_cfgMouseSpeed < 10) g_cfgMouseSpeed = 10; if (g_cfgMouseSpeed > 800) g_cfgMouseSpeed = 800;
        {   /* text sizes: every font kind's size, and (text hook) the items' own sizes; any item that
               differs from its kind turns the font copies on */
            int pm, k, i, mx;
            pm = fp_config(ini, g_cfgTextHook && !g_cfgStock);
            if (g_cfgStock) for (i = 0; i < TEXT_KINDS; i++) g_cfgTextKind[i] = 100;
            g_cfgText = g_cfgStock ? 100 : g_cfgTextKind[1];   /* without the text hook only cursor tooltips are stretched by the proxy */
            if (pm && !g_cfgFontPlaces) g_cfgFontPlaces = 2;     /* 2 = on because sizes are set (1 = [Debug] FontPlaces) */
            if (g_cfgFontPages) {      /* page scale k: FontPageScale, else the largest text scale /100 rounded up; then up to 1, 2 or 4 */
                mx = g_cfgText;
                for (i = 0; i < TEXT_KINDS; i++) if (g_cfgTextKind[i] > mx) mx = g_cfgTextKind[i];   /* the pages hold every font: the largest scale */
                if (pm > mx) mx = pm;                                                               /* ... including a place's own size */
                k = g_cfgFontPageScale > 0 ? g_cfgFontPageScale : (mx + 99) / 100;
                /* the renderer gives power-of-two surfaces: a 768 page would get a 1024 surface
                   (and a resampled upload), so only 256 x 1, 2 or 4; redrawn letters: always the 4x pages */
                if (g_cfgFontPageScale <= 0 && k < 4) k = 4;
                g_fpgK = k <= 1 ? 1 : k <= 2 ? 2 : 4;
                fpg_config();
            }
        }
    }
    if (g_cfgLog) {
        char lp[800];
        FILETIME_ c, x, k, u, lc; SYSTIME_ st;
        /* one file per game session in SoulbringerModern\logs\, named by the process's start time
           (so both renderer loads in a session share it, and the names sort by session) */
        si_init_names();   /* the names every log line hides */
        wsprintfA(lp, "%sSoulbringerModern", dir); CreateDirectoryA(lp, 0);
        wsprintfA(lp, "%sSoulbringerModern\\logs", dir); CreateDirectoryA(lp, 0);   /* fail harmlessly if they exist */
        if (GetProcessTimes(GetCurrentProcess(), &c, &x, &k, &u) && FileTimeToLocalFileTime(&c, &lc) && FileTimeToSystemTime(&lc, &st))
            wsprintfA(lp, "%sSoulbringerModern\\logs\\%04u-%02u-%02u_%02u-%02u-%02u_%s_%u.log", dir,
                      st.y, st.mo, st.d, st.h, st.mi, st.s, tmp, GetCurrentProcessId());
        else
            wsprintfA(lp, "%sSoulbringerModern\\logs\\%s_%u.log", dir, tmp, GetCurrentProcessId());
        /* append: the game loads and unloads the renderer more than once per run */
        g_log = CreateFileA(lp, 0x4 /*FILE_APPEND_DATA*/, 3 /*SHARE_READ|WRITE*/, 0, 4 /*OPEN_ALWAYS*/, 0x80, 0);
    }

    LOG("\r\n******** Soulbringer Modern " SBM_VERSION " - DLL load, tick %u ********\r\n", GetTickCount());
    {
        SYSTIME_ t; GetLocalTime(&t);
        LOG("time:    %04u-%02u-%02u %02u:%02u:%02u\r\n", t.y, t.mo, t.d, t.h, t.mi, t.s);
    }
    LOG("proxy:   %s\r\n", path);
    LOG("process: %s\r\n", exe);
    if (g_log != (HANDLE)-1 && SetFilePointer(g_log, 0, 0, 2 /*FILE_END*/) < 600) si_log_specs();   /* PC specs once per log: at its first load */
    if (g_cfgWarnLen) LOG("settings: not understood, the default is used instead:%s\r\n", g_cfgWarn);
    if (g_cfgHudFadeTest == 0) LOG("hud fade: [Debug] HudFadeTest=0: the HUD is hidden in gameplay (test switch, docs/HUD_FADE_PLAN.md phase 1H; capture code H)\r\n");
    if (g_cfgOldIni) LOG("settings: this SoulbringerModern.ini is from an earlier development build ([UI] section): its [UI] keys are not read any more, defaults are used; replace it with the shipped one (DEVLOG 2026-11-28 maps the old keys)\r\n");

    wsprintfA(tmp, "%sD3d7Lib_orig.dll", dir);
    g_orig = LoadLibraryA(tmp);
    if (!g_orig) {
        LOG("FATAL: could not load %s\r\n", tmp);
        flush();
        MessageBoxA(0, "Soulbringer Modern: D3d7Lib_orig.dll was not found next to D3d7Lib.dll.\nRun install.bat again, or uninstall.bat to restore the original renderer.", "Soulbringer Modern", 0x10);
        ExitProcess(1);
    }
    LOG("original: %s\r\n", tmp);
    for (i = 0; i < NFUNC; i++) {
        g_fn[i] = GetProcAddress(g_orig, g_names[i]);
        if (!g_fn[i]) LOG("WARNING: original lacks %s\r\n", g_names[i]);
    }
    {
        char exename[300]; int k, m = 0, ln = (int)GetModuleFileNameA(0, exename, sizeof(exename));
        for (k = 0; k < ln; k++) if (exename[k] == '\\') m = k + 1;
        /* only the game exes, never the launcher */
        if (exename[m] == 'S' && exename[m+10] == 'V' && exename[m+11] == 'C') {
            if (g_cfgStock) LOG("STOCK mode ([Debug] Stock=1): all enhancements off, the game runs as shipped (HD textures, the EAX message and the experimental switches too; logging and texture measuring stay on)\r\n");
            apply_widescreen();
            af_apply();
            sub_install(dir);         /* subtitles.inc: [Interface] Subtitles */
            vo_install(dir);          /* voices.inc: [Interface] Voices (after the subtitles: it shares their hooks) */
            tx_install();
            g_uiOn = g_cfgLayout || g_cfgMaxAspect > 0;
            if (g_uiOn) bh_install(); /* text_box_hook.inc: [FontFixes] DescriptionSpacing (needs the layout or the aspect cap) */
            wsprintfA(tmp, "%sSoulbringerModern.ini", dir);
            ls_watch(tmp);            /* live_settings.inc: the ini read again when it changes */
            ls_text_hook = tx_live;   /* ... and the [Text] sizes with it (LAUNCHER_PLAN 12.4) */
            if (g_cfgMaxAspect > 0) { char fa[16]; LOG("aspect cap: %s (wider screens are pillarboxed)\r\n", ftoa(g_cfgMaxAspect, fa)); }
            else LOG("aspect cap: none\r\n");
            LOG("ui layout: %s (cursor scale %d%%, text scale %d%%, HUD mouse %s, HUD %s)\r\n", g_uiOn ? "on" : "off", g_cfgCursor, g_cfgText, g_cfgHudMouse ? "on" : "off",
                g_cfgHud == 0 ? "stretched" : g_cfgHud == 2 ? (g_cfgWideBar ? "extended" : "right") : g_cfgHud == 3 ? "center" : "split");
            if (g_cfgWideBar) LOG("widehud: on ([Interface] Hud=extended)%s\r\n", g_cfgLayout ? "" : " - but it needs Layout=1: not drawn");
            if (g_cfgMenuWanted && !g_cfgMenuFont && !g_cfgStock) LOG("menu font: [Fonts] Menu needs the text hook ([Debug] TextHook=0 is set) - the game's menu letters stay\r\n");
            else if (g_cfgMenuFont) LOG("menu font: %s (magc redrawn into its own cells)\r\n", g_cfgMenuFont == 1 ? "Eagle Lake with lining figures (Soulbringer Uncial)" : g_cfgMenuFont == 2 ? "MedievalSharp" : g_cfgMenuFace);
            if (g_cfgMenuFont == 3) LOG("menu font: from %s (face \"%s\", weight %d)\r\n", g_cfgMenuFile, g_cfgMenuFace, g_cfgMenuWeight);
            if (g_cfgNameWanted && !g_cfgNameFont && !g_cfgStock) LOG("name font: [Fonts] Names needs the text hook ([Debug] TextHook=0 is set) - the game's name letters stay\r\n");
            LOG("journal font: %s%s\r\n", g_cfgJournalFont == 1 ? "Soulbringer Text" : g_cfgJournalFont == 2 ? "Cardo" : "the game's letters",
                                      g_cfgJournalFont < 3 ? (g_cfgTextHook ? " (phil redrawn into its own cells)" : " (phil redrawn in its original rectangles: TextHook is off)") : "");
            LOG("tooltip font: %s%s\r\n", g_cfgTipFont == 1 ? "Soulbringer Text" : g_cfgTipFont == 2 ? "Cardo" : "the game's letters",
                                  g_cfgTipFont < 3 ? (g_cfgTextHook ? " (hbut redrawn into its own cells)" : " (hbut redrawn in its original rectangles: TextHook is off)") : "");
            if (g_cfgNameFont) LOG("name font: %s (mgrn/mred redrawn into their own cells)\r\n", g_cfgNameFont == 1 ? "Soulbringer Text" : g_cfgNameFace);
            if (g_cfgNameFont == 2) LOG("name font: from %s (face \"%s\", weight %d)\r\n", g_cfgNameFile, g_cfgNameFace, g_cfgNameWeight);
            if (g_cfgTexLog || g_cfgTexDump)
                LOG("textures: measuring (HD textures phase 0):%s%s\r\n", g_cfgTexLog ? (g_cfgLog ? " TextureLog" : " TextureLog (needs Log=1 for its lines)") : "",
                    g_cfgTexDump ? " TextureDump" : "");
        }
        else LOG("widescreen: skipped for this process\r\n");
    }
    LOG("\r\n");
    flush();
}

/* ---------------------------------------------------------------- stats */

typedef struct {
    DWORD caller;
    int   idx;
    DWORD calls;
    DWORD verts;
    float minx, maxx, miny, maxy, minz, maxz, minw, maxw;
    float sample[6];           /* x,y of first 3 vertices seen */
    int   hasSample;
    DWORD a0, a1;              /* first two args of the first call */
} Stat;

#define MAXSTAT 1024
static Stat  g_stat[MAXSTAT];
static int   g_nstat;
static DWORD g_firstCalls[NFUNC];
static DWORD g_totalCalls[NFUNC];
static DWORD g_frames, g_windowStart, g_windowFrames;
static int   g_marker;
static int   g_f9down;
static int   g_modesDumped;

static Stat* stat_for(int idx, DWORD caller) {
    int i;
    for (i = 0; i < g_nstat; i++) if (g_stat[i].caller == caller && g_stat[i].idx == idx) return &g_stat[i];
    if (g_nstat >= MAXSTAT) return 0;
    {
        Stat* s = &g_stat[g_nstat++];
        memset(s, 0, sizeof(*s));
        s->caller = caller; s->idx = idx;
        s->minx = s->miny = s->minz = s->minw = 1e30f;
        s->maxx = s->maxy = s->maxz = s->maxw = -1e30f;
        return s;
    }
}

/* vertex buffers handed out by Add* calls, read at the next renderer call
   (by then the game has finished writing them) */
typedef struct { const float* v; int n; Stat* s; DWORD caller; int idx; DWORD a0, a1, a2, a3; int td; DWORD sprite, parent; } Pending;   /* td: decoded text batch or -1 */
#include "text_decode.inc"
#include "text_scale.inc"
#include "text_baseline.inc"  /* [FontFixes] EvenLetterHeights (experimental): one baseline and one scale for every glyph of a scaled font */
/* font copies live for the whole process (text objects may point at one after this DLL unloads) */
#define FP_ALLOC(n) ((DWORD)VirtualAlloc(0, (n), 0x3000 /*MEM_COMMIT|MEM_RESERVE*/, 4 /*PAGE_READWRITE*/))
#include "font_places.inc"
static float jr_title_ratio(void) { return (float)ts_pct(8) / (float)ts_pct(TS_JTITLES); }   /* journal_text.inc: Journal / JournalTitles */
/* choice_highlight.inc: the menu font's hyphen (the game's magc font object at 0x213F3D8, the global its places are
   copied from; the copies keep the texels): its slot and texels, w and h in texels (the draw code pairs them crosswise) */
static int cu_rule(DWORD* mat, float* u, float* v, float* w, float* h) {
    const unsigned char *font, *r = 0;
    int n, i, a, b;
    if (!readable((const void*)0x213F3D8, 4) || !(font = (const unsigned char*)*(const DWORD*)0x213F3D8) || !readable(font, 0x20)) return 0;
    if (*(const int*)(font + 8) && readable((const void*)*(const DWORD*)(font + 0xC), 256 * 32)) r = (const unsigned char*)*(const DWORD*)(font + 0xC) + '-' * 32;
    if (!r || *(const int*)(r + 4) <= 0) {
        const unsigned char* recs = (const unsigned char*)*(const DWORD*)(font + 4);
        n = *(const int*)(font + 0x14); r = 0;
        if (n <= 0 || n > 4096 || !readable(recs, (DWORD)n * 32)) return 0;
        for (i = 0; i < n; i++) if ((recs[i * 32] | (recs[i * 32 + 1] << 8)) == '-') { r = recs + i * 32; break; }
    }
    if (!r || *(const int*)(r + 4) <= 0) return 0;
    a = *(const int*)(r + 0x10); b = *(const int*)(r + 0x14);
    if (a <= 0 || b <= 0) return 0;
    {   /* the text hook scales a record's w and h to the drawn size (300 % menus: 3x), its texels stay: at that size the
           underline took three times the hyphen's rows, its outline and what lies below it on the page (a white bar),
           three times too thick (user, 2026-12-28, session 7956: "a white line instead of the solid yellow line") */
        int e = tx_entry(font), pct = e >= 0 && g_txFont[e].pct ? g_txFont[e].pct : 100;
        a = tx_unmul(a, pct); b = tx_unmul(b, pct);
    }
    *mat = (DWORD)*(const int*)(r + 4); *u = (float)*(const int*)(r + 8); *v = (float)*(const int*)(r + 0xC);
    *w = (float)(a > b ? a : b); *h = (float)(a > b ? b : a);   /* a hyphen is wider than tall */
    return 1;
}
/* choice_highlight.inc: the game's conversation replies (0x549E40): shown while [0x213F444]; [0x213F448] text
   objects in the table at 0x213F3F0 (16 slots); each one's rectangle at +0x2C..+0x38 (screen pixels) and its x
   offset at +0x60: 30 = the hovered one, 10 the others, 20 each when none is hovered */
static int cu_game(int* hov, float* r) {
    int n, i;
    *hov = -1;
    if (!readable((const void*)0x213F444, 1) || !*(const unsigned char*)0x213F444 || !readable((const void*)0x213F3F0, 16 * 4 + 0x5C)) return 0;
    n = *(const int*)0x213F448;
    if (n <= 0 || n > 16) return 0;
    for (i = 0; i < n; i++) {
        const unsigned char* o = (const unsigned char*)*(const DWORD*)(0x213F3F0 + 4 * i);
        if (!o || !readable(o, 0x68)) return 0;
        r[i*4] = (float)*(const int*)(o + 0x2C); r[i*4+1] = (float)*(const int*)(o + 0x30);
        r[i*4+2] = (float)*(const int*)(o + 0x34); r[i*4+3] = (float)*(const int*)(o + 0x38);
        if (*(const int*)(o + 0x60) == 30) *hov = i;
    }
    return n;
}

/* ---------------------------------------------------------------- text hook (step 3, phase 3)
 * Three code patches, each applied only after its original bytes are
 * verified, all removed when the DLL unloads (see text_scale.inc):
 *   0x681F5E  call 0x628394 (font file read)  -> tx_load_thunk: read, then scale the font
 *   0x626480  add glyph entry (6 bytes)       -> tx_glyph_thunk: rewrite the texels, then the original
 *   0x691F50  letter-spacing setter (5 bytes) -> tx_spacing_thunk
 * The add-glyph patch goes in first: a scaled font without it would show the
 * wrong part of the font texture. Fonts stay scaled after unload (the game
 * draws nothing without its renderer); the next load finds them scaled.
 */
#define TX_LOAD_CALL 0x681F5E
#define TX_ADD_GLYPH 0x626480
#define TX_SPACING   0x691F50
#define TX_GLYPH_LO  0x433714          /* draw glyph: the only caller of add glyph */
#define TX_GLYPH_HI  0x434280
static const unsigned char tx_origLoad[5] = { 0xE8, 0x31, 0x64, 0xFA, 0xFF };   /* call 0x628394 */
static const unsigned char tx_origAdd[6]  = { 0x53, 0x8B, 0xDC, 0x83, 0xEC, 0x08 }; /* push ebx; mov ebx,esp; sub esp,8 */
static const unsigned char tx_origSp[9]   = { 0x56, 0x8B, 0x44, 0x24, 0x08, 0x89, 0x41, 0x2C, 0x83 };
/* auto-fit fix (text_scale.inc tx_autofit_choice): 0x411634 entry, 9 bytes: push ebp; mov ebp,esp; sub esp,0xA0 */
#define TX_AUTOFIT   0x411634
#define TX_LAYOUT    0x413A64          /* thiscall(text, width, int* outW) -> height, ret 8 */
#define TX_BOXPOS    0x621774          /* thiscall(text): what the auto-fit calls after setting the box */
#define TX_BOXDONE   0x585050          /* thiscall(text): ... and last */
static const unsigned char tx_origFit[9] = { 0x55, 0x8B, 0xEC, 0x81, 0xEC, 0xA0, 0x00, 0x00, 0x00 };
DWORD tx_fitBack = TX_AUTOFIT + 9;
/* main-menu copyright and save-list date (text_scale.inc tx_copyright_xy / tx_date_limit) */
#define TX_COPYPOS   0x666143          /* mov [edi+0x64],eax; mov edx,[ebp-0x12C]; add esp,-8; mov [edi+0x60],edx */
#define TX_DATEMAX   0x645ED4          /* mov dword [esp+0xC],200: the date's "..." width limit */
#define TX_QUESTMAX  0x64E68C          /* mov dword [esp+4],0x118: the quest list titles' "..." width limit */
static const unsigned char tx_origCopy[15] = { 0x89, 0x47, 0x64, 0x8B, 0x95, 0xD4, 0xFE, 0xFF, 0xFF, 0x83, 0xC4, 0xF8, 0x89, 0x57, 0x60 };
static const unsigned char tx_origDate[8] = { 0xC7, 0x44, 0x24, 0x0C, 0xC8, 0x00, 0x00, 0x00 };
static const unsigned char tx_origQuest[8] = { 0xC7, 0x44, 0x24, 0x04, 0x18, 0x01, 0x00, 0x00 };
/* the spell page's element (2026-12-27, user's screenshots session 14780): Air is put at x 280/768 of the screen's width
   (0x649ECD), Water, Fire, Earth and Spirit at (esi + 290)/768 (esi = what is already on that row, 0 for the first):
   10 units right of the other values ("Water" at 1450 px at 4K, "Air", "1", "Yes" at 1400). 290 -> 280 at the four
   sites: lea eax,[esi+0x122] (8D 86) x3, add esi,0x122 (81 C6) */
#define TX_NELEM 4
static const DWORD tx_elemSites[TX_NELEM] = { 0x649FF4, 0x64A154, 0x64A2B4, 0x64A414 };
DWORD tx_copyBack = TX_COPYPOS + 15;
static int g_cpIn, g_dateIn, g_questIn, g_elemIn;
extern void tx_copy_thunk(void);
/* called by tx_copy_thunk: r = the text rectangle (left, top, right, bottom) from 0x549FC4,
   yx = the game's y and x, replaced */
void __cdecl tx_copy_pos(const int* r, int* yx) {
    int W = *(const int*)0x367370C, H = *(const int*)0x3673708, x, y;
    tx_copyright_xy(W, H, r[2] - r[0], r[3] - r[1], &x, &y);
    if (g_cfgLog && g_cpIn == 1) { LOG("copyright: game put it at %d,%d (%dx%d), moved to %d,%d\r\n", yx[1], yx[0], r[2] - r[0], r[3] - r[1], x, y); g_cpIn = 2; }
    yx[0] = y; yx[1] = x;
    g_txCopy[0] = x; g_txCopy[1] = y; g_txCopy[2] = x + r[2] - r[0]; g_txCopy[3] = y + r[3] - r[1]; g_txCopySet = 1;   /* text_spacing.inc ts_copyright */
}
static int g_afIn, g_afFixed, g_afBusy;
extern void tx_fit_thunk(void);
/* word measure fix: 0x4345A4 (thiscall(text, index) -> width, ret 4) counts a word's
   last letter as width + spacing + 1, but the draw 0x432820 leaves out a letter whose
   right edge passes the text rectangle. Exact for the game's spacing -1; scaled spacing
   (-2, -3) measures words short. These calls (box size, line breaks, line widths) get
   the difference added; the pen advance (0x432300, 0x432442) keeps the game's measure. */
#define TX_MEASURE   0x4345A4
static const DWORD tx_measSites[] = { 0x413AF7, 0x4322A3, 0x434335, 0x434383, 0x434455, 0x4344B1 };
#define TX_NMEAS (int)(sizeof tx_measSites / sizeof tx_measSites[0])
static int g_measIn[6], g_measLog;
DWORD tx_measFn = TX_MEASURE;
extern void tx_meas_thunk(void);
static const char* tx_name(const unsigned char* font);
int __cdecl tx_meas_extra(const unsigned char* text) {
    const unsigned char* font; int d;
    if (!text || !readable(text + 0x208, 4)) return 0;
    font = (const unsigned char*)*(const DWORD*)(text + 0x208);
    if (!font || !readable(font + 0x2C, 4)) return 0;
    d = -(*(const int*)(font + 0x2C) + 1);
    if (d <= 0) return 0;
    if (g_cfgLog && g_measLog < 3) { g_measLog++; LOG("word measure: %s spacing %d, words measured %d px wider (to the last letter's edge)\r\n", tx_name(font), *(const int*)(font + 0x2C), d); }
    return d;
}
DWORD tx_addBack = TX_ADD_GLYPH + 6;
DWORD tx_readFn = 0x628394;
static int g_txIn, g_txFix, g_txFixed, g_txFonts;
extern void tx_load_thunk(void);
extern void tx_glyph_thunk(void);
extern void tx_spacing_thunk(void);

static const char* tx_name(const unsigned char* font) {
    const char* n = readable(font, 4) ? (const char*)*(const DWORD*)font : 0;
    return n && readable(n, 1) ? n : "?";
}
/* scale a font object at its kind's size; place >= 0: it is the copy of that place (font_places.inc),
   scaled at the place's own size if one is set; else loadSite: where the game loaded it (a place of its
   own if listed in fp_load), 0 if not known */
static void tx_do_font_at(unsigned char* font, const char* where, int place, DWORD loadSite) {
    const char* why; int lh = readable(font, 0x30) ? *(int*)(font + 0x18) : 0;
    int f = tx_font_file(font), kind = f >= 0 ? g_txPctFile[f] : g_txPct;
    int pct = place >= 0 ? fp_pct(place, kind) : g_cfgFontPlaces ? fp_load_pct(loadSite, kind) : kind;
    int r = tx_scale_font(font, pct, &why);
    if (r == 1) g_txFonts++;
    LOG("text hook: %s font %s %08X at %d%%%s: %s%s%s (line height %d -> %d)\r\n", where, tx_name(font), (DWORD)font, pct,
        pct != kind ? " (place size)" : "",
        r == 1 ? "scaled" : r == 2 ? "kept" : "not scaled", *why ? ", " : "", why, lh, readable(font, 0x30) ? *(int*)(font + 0x18) : 0);
}
static void tx_do_font(unsigned char* font, const char* where) { tx_do_font_at(font, where, -1, 0); }
/* ---- per-place fonts ([Debug] FontPlaces=1, font_places.inc; TEXT_SCALING_PLAN phase 5b)
 * The redirects go in the first time a font with sites is loaded (the copies
 * exist from then on; before, every site reads the original). Each changes
 * only the imm32 of its `mov reg,[global]` to the address of its slot below,
 * after the opcode and the original imm32 are checked; all restored on unload. */
static DWORD g_fpSlot[FP_NSITE];          /* what each redirected instruction reads: its copy */
static unsigned char g_fpOn[FP_NSITE];
static int g_fpRedirects, g_fpSkipped;
static DWORD fp_gv(DWORD global) { return readable((const void*)global, 4) ? *(const DWORD*)global : 0; }
static void fp_imm(DWORD addr, DWORD v) {
    unsigned char* p = (unsigned char*)addr; DWORD old;
    if (!VirtualProtect(p, 4, 0x40, &old)) return;
    *(DWORD*)p = v;
    VirtualProtect(p, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 4);
}
static void fp_redirect_on(void) {
    int i, now = 0;
    for (i = 0; i < FP_NSITE; i++) {
        const unsigned char* p = (const unsigned char*)fp_site[i].site; DWORD imm;
        if (g_fpOn[i] || !g_fpCopy[i].obj) continue;
        if (!readable(p, 6)) { g_fpSkipped++; g_fpOn[i] = 2; LOG("font places: %06X not readable - skipped\r\n", fp_site[i].site); continue; }
        imm = *(const DWORD*)(p + fp_site[i].immAt);
        /* original: opcode + the global; or left by an earlier copy of this DLL: opcode + an address outside
           the exe image (0x400000-0x36DE000; the font globals are inside it) */
        if (!fp_opcode_ok(p, fp_site[i].immAt) || (imm != fp_site[i].global && imm >= 0x400000 && imm < 0x36DE000)) {
            g_fpSkipped++; g_fpOn[i] = 2;
            LOG("font places: bytes at %06X did not match (%02X %02X, %08X) - this place keeps the shared font\r\n", fp_site[i].site, p[0], p[1], imm);
            continue;
        }
        g_fpSlot[i] = g_fpCopy[i].obj;
        fp_imm(fp_site[i].site + fp_site[i].immAt, (DWORD)&g_fpSlot[i]);
        g_fpOn[i] = 1; g_fpRedirects++; now++;
    }
    if (now) LOG("font places: %d place(s) now read their own copy (%d in all, %d skipped)\r\n", now, g_fpRedirects, g_fpSkipped);
}
static void fp_redirect_off(void) {
    int i;
    for (i = 0; i < FP_NSITE; i++)
        if (g_fpOn[i] == 1) { fp_imm(fp_site[i].site + fp_site[i].immAt, fp_site[i].global); g_fpOn[i] = 0; }
    g_fpRedirects = 0;
}

/* Text sizes from the ini, read once at load (before the log is open; fp_config_log logs them):
   1. [Text] Preset (text_presets.inc) or, when it is Custom, every [Text] setting (ts_key in font_places.inc),
      percent, 0 / missing = its parent's; the font kinds' sizes go to g_cfgTextKind;
   2. with places (the text hook is in): the items whose size differs from their places' kind
      give those places that size (ts_groups);
   3. [PlaceTextScale] <site>=<pct>: developer override for one place by its address in the log
      ("copy@4471BB" -> 4471BB=150; load sites too), applied after the items. Not in the shipped ini. */
static int g_fpOverrides;
static int fp_config(const char* ini, int places) {
    int g, i; char t[32];
    GetPrivateProfileStringA("Text", "Preset", "Custom", t, sizeof t, ini);
    g_tsPreset = tp_find(t);
    for (g = 0; g < TS_N; g++) g_tsVal[g] = tp_size(g_tsPreset, g, (int)GetPrivateProfileIntA(ts_key[g].section, ts_key[g].key, 0, ini));
    ts_kinds(g_cfgTextKind);
    if (!places) return 0;
    ts_groups(g_cfgTextKind);
    for (i = 0; i < FP_NSITE + FP_NLOAD; i++) {
        char key[12]; DWORD a = i < FP_NSITE ? fp_site[i].site : fp_load[i - FP_NSITE]; int v;
        wsprintfA(key, "%06X", a);
        v = (int)GetPrivateProfileIntA("PlaceTextScale", key, 0, ini);
        if (v > 0) { fp_set_pct(a, v); g_fpOverrides++; }
    }
    if (g_tsPreset != TP_CUSTOM && !fp_max_pct()) return 100;   /* a preset (Original too): the font copies on, so another preset applies live */
    return fp_max_pct();
}
static void fp_config_log(void) {
    char line[900]; int g, i, n = 0, cnt = 0, measSet = 0, magcSet = 0;
    LOG("text sizes: [Text] Preset=%s\r\n", tp_name[g_tsPreset]);
    for (g = 0; g < TS_N; g++)
        if (g_tsSet[g] && n < (int)sizeof line - 48) { n += wsprintfA(line + n, " %s/%s=%d", ts_key[g].section, ts_key[g].key, ts_pct(g)); cnt++; }
    line[n] = 0;
    if (cnt) LOG("text sizes by place (own font copies):%s\r\n", line);
    else LOG("text sizes by place: every item at its font kind's size (no own copies needed)\r\n");
    if (g_fpOverrides) {
        n = 0;
        for (i = 0; i < FP_NSITE; i++) if (g_fpPct[i] && n < (int)sizeof line - 24) n += wsprintfA(line + n, " %06X=%d", fp_site[i].site, g_fpPct[i]);
        for (i = 0; i < FP_NLOAD; i++) if (g_fpLoadPct[i] && n < (int)sizeof line - 24) n += wsprintfA(line + n, " %06X=%d", fp_load[i], g_fpLoadPct[i]);
        line[n] = 0;
        LOG("text sizes by place: %d [PlaceTextScale] override(s); every place now:%s\r\n", g_fpOverrides, line);
    }
    for (i = 0; i < FP_NSITE; i++) if (g_fpPct[i]) { if (fp_site[i].how == 2) measSet++; else if (fp_site[i].global == 0x213F3D8) magcSet++; }
    /* 549F7B / 54A524 measure a magc list with the font itself: they must have the size of the place drawing that list */
    if (magcSet && !measSet)
        LOG("font places: note: menu font places are sized but the two measuring places (549F7B, 54A524) are not; if a list they measure is drawn larger, give them the same size\r\n");
}

/* load sites of the original font objects, for the place log */
#define PL_MAXOBJ 96
static DWORD g_plObj[PL_MAXOBJ], g_plSite[PL_MAXOBJ]; static int g_plNObj;
static void pl_note_obj(DWORD obj, DWORD site) {
    int i;
    for (i = 0; i < g_plNObj; i++) if (g_plObj[i] == obj) { g_plSite[i] = site; return; }
    if (g_plNObj < PL_MAXOBJ) { g_plObj[g_plNObj] = obj; g_plSite[g_plNObj++] = site; }
}
static DWORD pl_site_of(DWORD obj) {
    int i;
    for (i = 0; i < g_plNObj; i++) if (g_plObj[i] == obj) return g_plSite[i];
    return 0;
}

void __cdecl tx_after_load(unsigned char* font, DWORD loaderEbp) {
    /* 0x681ED0 keeps a standard frame: [ebp+4] returns into the place that loaded this font */
    DWORD site = readable((const void*)(loaderEbp + 4), 4) ? *(const DWORD*)(loaderEbp + 4) - 5 : 0;
    char where[48]; int made = 0, i;
    pl_note_obj((DWORD)font, site);
    if (g_cfgFontPlaces) made = fp_refresh((DWORD)font, fp_gv);    /* before the original is scaled: copy it fresh */
    wsprintfA(where, "loaded (by %06X)", site);
    tx_do_font_at(font, where, -1, site);
    if (made) {
        for (i = 0; i < FP_NSITE; i++)
            if (g_fpCopy[i].src == (DWORD)font && g_fpCopy[i].obj) {
                wsprintfA(where, "copy for place %06X", fp_site[i].site);
                tx_do_font_at((unsigned char*)g_fpCopy[i].obj, where, i, 0);
            }
        LOG("font places: %s %08X copied for %d place(s)\r\n", tx_name(font), (DWORD)font, made);
        fp_redirect_on();
    }
    flush();
}

/* debug log (2026-12-06, user: effects much louder in game than set in the main menu): the sound levels.
   soul.opt (32 bytes, read into 0x6B80EC by 0x631B80, written by 0x637D40) holds the options' percents
   music 0x6B8100, effects 0x6B8104, speech 0x6B8108 (floats, 0-100); 0x631B80 turns them into the
   multipliers the sound code reads, music 0x6B86C0, effects 0x6B86BC (0x5A17C3, 0x5A72DD), speech
   0x6B86B8 (percent x 0.1). Logged once at the first frame and whenever one of the six changes. */
/* frames counted at EndFrame (this game never calls FlipScene, so g_frames stays 0) */
static DWORD g_endFrames;
static DWORD g_sndLast[6]; static int g_sndHave, g_sndLogged;
static int snd_tenths(DWORD bits) { float f = *(float*)&bits; return (int)(f * 10.0f + (f >= 0 ? 0.5f : -0.5f)); }
static void snd_watch(void) {
    static const DWORD at[6] = { 0x6B8100, 0x6B8104, 0x6B8108, 0x6B86C0, 0x6B86BC, 0x6B86B8 };
    DWORD v[6]; int i, diff = !g_sndHave;
    if (!readable((const void*)0x6B8100, 12) || !readable((const void*)0x6B86B8, 12)) return;
    for (i = 0; i < 6; i++) { v[i] = *(const DWORD*)at[i]; if (v[i] != g_sndLast[i]) diff = 1; }
    if (!diff || g_sndLogged >= 400) return;
    g_sndLogged++;
    for (i = 0; i < 6; i++) g_sndLast[i] = v[i];
    g_sndHave = 1;
    {   int t[6];
        for (i = 0; i < 6; i++) t[i] = snd_tenths(v[i]);
        LOG("sound levels (frame %u): music %d.%d%% x%d.%d, effects %d.%d%% x%d.%d, speech %d.%d%% x%d.%d%s\r\n", g_endFrames,
            t[0] / 10, t[0] % 10 < 0 ? -(t[0] % 10) : t[0] % 10, t[3] / 10, t[3] % 10 < 0 ? -(t[3] % 10) : t[3] % 10,
            t[1] / 10, t[1] % 10 < 0 ? -(t[1] % 10) : t[1] % 10, t[4] / 10, t[4] % 10 < 0 ? -(t[4] % 10) : t[4] % 10,
            t[2] / 10, t[2] % 10 < 0 ? -(t[2] % 10) : t[2] % 10, t[5] / 10, t[5] % 10 < 0 ? -(t[5] % 10) : t[5] % 10,
            (t[3] * 10 + 5) / 10 != (t[0] + 5) / 10 || (t[4] * 10 + 5) / 10 != (t[1] + 5) / 10 || (t[5] * 10 + 5) / 10 != (t[2] + 5) / 10
                ? " (a multiplier is not percent x 0.1)" : "");
    }
}

/* debug log: the text each font object draws, one "place:" line per new string.
   Glyphs of one object on one pen line join into a string; a gap wider than
   the line height / 6 is a space (spaces are not drawn; /3 lost the spaces of hbut and magc).
   A glyph at or left of the previous one starts a new string; one that only overlaps the previous
   glyph's right edge does not (the menu font's Q tail, [FontFixes] MenuQTail, logged "Q" and "uit"). */
static DWORD g_plFont, g_plText; static int g_plX1, g_plXp, g_plY, g_plX0, g_plGap, g_plN; static char g_plBuf[100];
/* the text-object pool built by 0x66B400 (64 objects at 0x1E4AF64, shared by several screens:
   inventory labels and stack counts, character screen values...): index of obj in it, or -1 */
#define PL_POOL 0x1E4AF64
static int pl_pool_index(DWORD obj) {
    int i;
    if (!obj || !readable((const void*)PL_POOL, 64 * 4)) return -1;
    for (i = 0; i < 64; i++) if (((const DWORD*)PL_POOL)[i] == obj) return i;
    return -1;
}
static DWORD g_plSeen[8192]; static int g_plSeenN, g_plFull;
static void pl_label(DWORD font, char* out) {
    int p = fp_place(font), k = pl_pool_index(g_plText), n;
    if (p >= 0) n = wsprintfA(out, "%s copy@%06X", tx_name((const unsigned char*)font), fp_site[p].site);
    else n = wsprintfA(out, "%s obj %08X by %06X", tx_name((const unsigned char*)font), font, pl_site_of(font));
    /* the text object that drew it (when known) and its pool entry; pen position of the first glyph */
    if (g_plText) n += wsprintfA(out + n, " text %08X", g_plText);
    if (k >= 0) n += wsprintfA(out + n, " pool#%d", k);
    wsprintfA(out + n, " at %d,%d", g_plX0, g_plY);
}
/* debug (options-menu text boxes, 2026-11-26): the layout fields of the text object behind a new
   string, as raw dwords (ints; floats show as 10-digit numbers): clip +0x0C..+0x18, box +0x1C..+0x28,
   text rect +0x2C..+0x38, sizing mode +0x58 and fixed width +0x5C, position +0x60/+0x64, offset
   +0x68/+0x6C, +0x70, kerning +0x1B8, alignment +0x1C0, auto-fit tries +0x1C8, draw mode +0x1D0,
   keep inside +0x1D8, extra leading +0x1DC */
/* "place: CUT" (2026-12-06): the drawn run of letters ends or starts inside a word of its text object's
   string. The game wraps only at spaces, and draw word 0x432820 leaves out a letter whose right edge
   passes the text rectangle (the pen still moves), so a run that stops mid-word lost letters: what the
   options menu showed as "Bloo" while the word measure was short (see tx_meas_extra). */
static int g_plCuts;
/* a run the place log split itself because its buffer was full: its end (g_plEndFull) and the next
   run's start (g_plStartCont) are not cuts (journal lines longer than the buffer, session 16480) */
static int g_plEndFull, g_plStartCont;
static void pl_cut_check(const char* lab) {
    const unsigned short* s; char t[200]; short at[200]; char d[100]; int nt = 0, nd = 0, i, k, end, start;
    if (!g_plText || !readable((const void*)g_plText, 4)) return;
    s = (const unsigned short*)*(const DWORD*)g_plText;
    if (!s || !readable(s, 2)) return;
    for (i = 0; i < 400 && nt < 200 && readable(s + i, 2) && s[i]; i++) {
        char c = s[i] > 32 ? td_ascii(s[i]) : 0;
        if (c && c != ' ') { t[nt] = c; at[nt] = (short)i; nt++; }
    }
    for (i = 0; i < g_plN; i++) if (g_plBuf[i] != ' ') d[nd++] = g_plBuf[i];
    if (!nd || !nt) return;
    for (k = 0; k + nd <= nt; k++) {
        for (i = 0; i < nd && t[k + i] == d[i]; i++) ;
        if (i == nd) break;
    }
    if (k + nd > nt) return;                                  /* not in the string (the save list's "..." dates) */
    end = at[k + nd - 1] + 1; start = at[k];
    if ((!g_plEndFull && readable(s + end, 2) && s[end] > 32 && td_ascii(s[end])) ||
        (!g_plStartCont && start > 0 && s[start - 1] > 32 && td_ascii(s[start - 1]))) {
        char full[66]; int n = 0;
        for (i = 0; i < 62 && readable(s + i, 2) && s[i]; i++) full[n++] = s[i] >= 32 && s[i] < 128 ? (char)s[i] : '?';
        full[n] = 0;
        g_plCuts++;
        LOG("place: CUT %s: drew \"%s\" of \"%s\" (letters past the text rectangle left out; %d cut string(s) so far)\r\n", lab, g_plBuf, full, g_plCuts);
    }
}
static __attribute__((noinline)) void pl_textobj(DWORD obj) {
    static const unsigned short off[] = { 0x0C, 0x10, 0x14, 0x18, 0x1C, 0x20, 0x24, 0x28, 0x2C, 0x30, 0x34, 0x38,
        0x58, 0x5C, 0x60, 0x64, 0x68, 0x6C, 0x70, 0x1B8, 0x1C0, 0x1C8, 0x1D0, 0x1D8, 0x1DC };
    char line[600]; int n = 0, i;
    if (!obj || !readable((const void*)obj, 0x1E0)) return;
    n += wsprintfA(line + n, "  textobj %08X:", obj);
    for (i = 0; i < (int)(sizeof off / sizeof off[0]); i++)
        n += wsprintfA(line + n, " %X=%d", off[i], *(const int*)(obj + off[i]));
    LOG("%s\r\n", line);
}
static void pl_flush(void) {
    DWORD h = 2166136261u; int i;
    if (!g_plN) return;
    g_plBuf[g_plN] = 0;
    h = (h ^ g_plFont) * 16777619u;
    h = (h ^ g_plText) * 16777619u;                  /* the same string from another text object is logged again */
    for (i = 0; i < g_plN; i++) h = (h ^ (unsigned char)g_plBuf[i]) * 16777619u;
    if (!h) h = 1;
    for (i = (int)(h & 8191); g_plSeen[i]; i = (i + 1) & 8191) if (g_plSeen[i] == h) { g_plN = 0; return; }
    if (g_plSeenN < 7000) {
        char lab[160];
        g_plSeen[i] = h; g_plSeenN++;
        pl_label(g_plFont, lab);
        LOG("place: %s \"%s\"\r\n", lab, g_plBuf);
        pl_cut_check(lab);
        pl_textobj(g_plText);
    } else if (!g_plFull) { g_plFull = 1; LOG("place: 7000 strings logged, no more\r\n"); }
    g_plN = 0;
}
/* "place: MIXED" (2026-12-06): text objects of the shared pool (200 objects, table 0x3576878, stride 0x94,
   made at 0x6708A0) carry whatever font the last of the game's 22 pool-clear loops gave them (one per
   screen, each `mov edx,[0x35565DC]`: 424CE8, 664658, ...). A screen that reuses them without setting a
   font draws with another screen's size: after Quit -> No the options menu drew "Always Run" with the
   main menu's clear (664658) at 200% next to its own 300% (session 21796). Logged when pool text of one
   font file is drawn at two sizes in one frame; a place behind the smaller or larger size may belong in
   the screen's [Text] item. */
#define PL_POOL2 0x3576878
static DWORD g_mixFrame; static int g_mixN, g_mixLogged;
static struct { int pct; DWORD site; char str[24]; const char* font; } g_mix[4];
static DWORD g_mixSeen[64]; static int g_mixSeenN;
/* font file names compared as text: a copy may hold its own name pointer */
static int pl_same_name(const char* a, const char* b) {
    if (!a || !b) return a == b;
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
static int pl_in_pool2(DWORD obj) {
    int i;
    if (!obj || !readable((const void*)PL_POOL2, 200 * 0x94)) return 0;
    for (i = 0; i < 200; i++) if (*(const DWORD*)(PL_POOL2 + i * 0x94) == obj) return 1;
    return 0;
}
static void pl_mix_end(void) {
    int i, j;
    for (i = 0; i < g_mixN; i++) for (j = i + 1; j < g_mixN; j++)
        if (pl_same_name(g_mix[i].font, g_mix[j].font) && g_mix[i].pct != g_mix[j].pct) {
            DWORD h = (g_mix[i].site * 31u + g_mix[j].site) * 31u + (DWORD)(g_mix[i].pct * 1000 + g_mix[j].pct); int k, seen = 0;
            for (k = 0; k < g_mixSeenN; k++) if (g_mixSeen[k] == h) seen = 1;
            if (seen || g_mixLogged >= 40) continue;
            if (g_mixSeenN < 64) g_mixSeen[g_mixSeenN++] = h;
            g_mixLogged++;
            LOG("place: MIXED pool text of %s in frame %u: \"%s\" at %d%% (place %06X) and \"%s\" at %d%% (place %06X); the pool keeps the font of the last screen that cleared it\r\n",
                g_mix[i].font, g_mixFrame, g_mix[i].str, g_mix[i].pct, g_mix[i].site, g_mix[j].str, g_mix[j].pct, g_mix[j].site);
        }
    g_mixN = 0;
}
/* a run of glyphs starts: font, its text object, the run's first letter */
static void pl_mix_run(DWORD font, DWORD obj, char ch) {
    int reg, pct, p, i;
    if (g_endFrames != g_mixFrame) { pl_mix_end(); g_mixFrame = g_endFrames; }
    if (!pl_in_pool2(obj)) return;
    reg = tx_registered((const unsigned char*)font);
    pct = reg ? g_txFont[reg - 1].pct : 100;
    p = fp_place(font);
    for (i = 0; i < g_mixN; i++) if (g_mix[i].pct == pct && pl_same_name(g_mix[i].font, tx_name((const unsigned char*)font))) return;
    if (g_mixN >= 4) return;
    g_mix[g_mixN].pct = pct; g_mix[g_mixN].site = p >= 0 ? fp_site[p].site : 0;
    g_mix[g_mixN].font = tx_name((const unsigned char*)font);
    {   const unsigned short* u = readable((const void*)*(const DWORD*)obj, 2) ? (const unsigned short*)*(const DWORD*)obj : 0; int n = 0;
        for (i = 0; u && n < 23 && readable(u + i, 2) && u[i]; i++) g_mix[g_mixN].str[n++] = u[i] >= 32 && u[i] < 127 && u[i] != '"' ? (char)u[i] : '?';
        if (!n) g_mix[g_mixN].str[n++] = ch;
        g_mix[g_mixN].str[n] = 0; }
    g_mixN++;
}
static void pl_glyph(DWORD font, DWORD obj, int code, int x, int y, int x1) {
    char ch = td_ascii((unsigned short)code);
    if (!ch) return;
    if (font != g_plFont || obj != g_plText || y != g_plY || x <= g_plXp || g_plN >= (int)sizeof g_plBuf - 2) {
        int cont = font == g_plFont && obj == g_plText && y == g_plY && x > g_plXp;   /* only the buffer was full */
        g_plEndFull = cont;
        pl_flush();
        g_plStartCont = cont;
        if (!cont) pl_mix_run(font, obj, ch);
        g_plFont = font; g_plText = obj; g_plY = y; g_plX0 = x;
        g_plGap = readable((const void*)font, 0x30) ? *(const int*)(font + 0x18) / 6 : 4;
        if (g_plGap < 2) g_plGap = 2;
    } else if (x - g_plX1 > g_plGap) g_plBuf[g_plN++] = ' ';
    g_plBuf[g_plN++] = ch;
    g_plX1 = x1; g_plXp = x;
}

#include "text_box_log.inc"     /* item description spacing, phase 0: the description box's glyphs ([Debug] Log=1 only) */
#include "device_log.inc"       /* [Debug] DeviceLog: Detect's arguments and results (phase 0 of the launcher plan; recording only) */
#include "device_list.inc"      /* the renderer's devices and modes for SoulbringerModern.exe (devices.txt; launcher plan E2) */
static void ts_note(DWORD obj, int l, int t, int r, int b, int align, const char* str, int x, int y, int h);   /* text_spacing.inc */
/* [FontFixes] JournalSpacing (journal_text.inc): what a text object is in the journal, 0 = not the journal's */
static int g_jrKind, g_jrFits;
static int g_tsEdit, g_tsRight;  /* text_spacing.inc: the glyph being noted comes from a text entry box; its right edge */
static float g_tsRoom;           /* text_spacing.inc: a HUD column label's slot width (canvas units) */
static int g_tsSlot;             /* text_spacing.inc: 1 a move label, 2 a combo's name */
static int jr_wrap_width(int kind, int w, int lines);
static int jr_kind(DWORD obj, DWORD font) {
    static int site = -2; DWORD phil;
    if (!readable((const void*)0x1E4B06C, 4) || !(phil = *(const DWORD*)0x1E4B06C) || !font) return 0;
    if (site == -2) for (site = FP_NSITE - 1; site >= 0 && fp_site[site].site != 0x64E292; site--) ;
    if (font != phil && (site < 0 || font != g_fpCopy[site].obj)) return 0;
    if (readable((const void*)0x1E48410, 4) && obj == *(const DWORD*)0x1E48410) return 3;      /* JR_ENTRY */
    if (readable((const void*)0x1E4AF64, 4) && obj == *(const DWORD*)0x1E4AF64) return 2;      /* JR_TITLE */
    return font == phil;                                                                       /* JR_ROW */
}
/* text_spacing.inc ([FontFixes] WideTextLines and its log): the glyph's text object, its text rectangle (+0x2C..+0x38),
   alignment (+0x1C0) and string, with the glyph's unclipped top-left corner and height; dy = rows its top
   was moved by [FontFixes] EvenLetterHeights (text_baseline.inc tb_glyph) */
static void ts_glyph(DWORD ebp, int dy) {
    DWORD obj = 0, up = *(DWORD*)ebp, ret = *(DWORD*)(ebp + 4); char str[44]; int i = 0;
    if (ret == 0x442FD0 || ret == 0x44369F) {
        /* a text entry box (made by 0x674ED0; the combo's name while it is renamed, 2026-12-17), drawn by
           0x442E90 (box at its [ebp-0x34]) one letter at a time (call at 0x442FCB) and the cursor '|' (0x44369A).
           Box: +0 the text (u16, up to 0x400), +0x800 its font, +0x824..+0x830 its rect (left, top, right, bottom;
           the first letter's pen at left, top). Without this the letters were moved each by its own centre (75 %
           of their pitch at 16:9, so they touched) and the cursor with them. */
        DWORD box = readable((const void*)(up - 0x34), 4) ? *(DWORD*)(up - 0x34) : 0;
        const int* rc;
        if (!box || !readable((const void*)box, 0x870)) return;
        { const unsigned short* u = (const unsigned short*)box;
          for (; i < 40 && u[i]; i++) str[i] = u[i] >= 32 && u[i] < 127 && u[i] != '"' ? (char)u[i] : '?'; }
        str[i] = 0;
        rc = (const int*)(box + 0x824);
        g_jrKind = 0; g_tsEdit = 1; g_tsRight = ret == 0x442FD0 ? *(int*)(ebp - 0x4C) : 0;   /* draw glyph's [ebp-0x4C]: a letter's right edge (not the cursor's) */
        ts_note(box, rc[0], rc[1], rc[2], rc[3], 0, str, *(int*)(ebp + 0xC), *(int*)(ebp - 0x3C) + dy, *(int*)(ebp - 0x48) - *(int*)(ebp - 0x3C));
        g_tsEdit = 0; g_tsRight = 0;
        return;
    }
    if (ret == 0x432D44 && readable((const void*)(up - 0x10), 4)) obj = *(DWORD*)(up - 0x10);   /* draw word 0x432820 */
    if (!obj || !readable((const void*)obj, 0x1E0)) return;
    {   const unsigned short* u = readable((const void*)*(const DWORD*)obj, 2) ? (const unsigned short*)*(const DWORD*)obj : 0;
        for (; u && i < 40 && readable(u + i, 2) && u[i]; i++) str[i] = u[i] >= 32 && u[i] < 127 && u[i] != '"' ? (char)u[i] : '?'; }
    str[i] = 0;
    g_jrKind = readable((const void*)(obj + 0x208), 4) ? jr_kind(obj, *(const DWORD*)(obj + 0x208)) : 0;
    {   /* a HUD column label (the font copies of HudLabels' places): a player's combo name can be wider than its slot
           (16 x "M" ran past both sides, session 18944); fitted to the slot's inner width, about 80 canvas units
           (the column is 103.3, its slots' black insides 85.5) */
        static const DWORD hud[] = { 0x41E939, 0x41E9D0, 0x41E960, 0x41E9A8, 0x41EA06 };
        static const int table[] = { 1, 2, 1, 2, 2 };   /* the moves' table (Cut, Cut Low), the combos' (their names, "-");
                                                           41EA06 never seen in a log, next to the combos' code */
        DWORD font = readable((const void*)(obj + 0x208), 4) ? *(const DWORD*)(obj + 0x208) : 0;
        int k, n;
        g_tsRoom = 0;
        for (k = 0; font && k < (int)(sizeof hud / sizeof hud[0]) && !g_tsRoom; k++)
            for (n = 0; n < FP_NSITE; n++) if (fp_site[n].site == hud[k]) { if (g_fpCopy[n].obj == font) { g_tsRoom = 80.0f; g_tsSlot = table[k]; } break; }
        g_tsRight = g_tsRoom > 0 ? *(int*)(ebp - 0x4C) : 0;
    }
    ts_note(obj, *(const int*)(obj + 0x2C), *(const int*)(obj + 0x30), *(const int*)(obj + 0x34), *(const int*)(obj + 0x38),
            *(const int*)(obj + 0x1C0), str, *(int*)(ebp + 0xC), *(int*)(ebp - 0x3C) + dy, *(int*)(ebp - 0x48) - *(int*)(ebp - 0x3C));
    g_tsRoom = 0; g_tsSlot = 0; g_tsRight = 0;
}
void __cdecl tx_glyph(DWORD ret, unsigned char* blk, int mat, DWORD ebp) {
    if (ret < TX_GLYPH_LO || ret >= TX_GLYPH_HI) return;    /* called from 0x433714: ebp is its frame, blk its locals */
    g_txFix++;
    g_txFixed += tx_fix_block(blk, mat, *(int*)(ebp + 0xC), *(int*)(ebp - 0x3C), *(int*)(ebp - 0x4C), *(int*)(ebp - 0x48));
    {   int dy = g_cfgTextBaseline ? tb_glyph(blk, mat, ebp) : 0;   /* after the texel rewrite, before anything reads the corners */
        if (g_cfgLog || g_cfgTextSpacing || g_cfgJournalSpacing) ts_glyph(ebp, dy);      /* noted where tb_glyph put the glyph's top */
        if (g_cfgLog) tbx_glyph(ebp);                            /* text_box_log.inc: the description box's glyphs */
    }
    /* 0x433714: [ebp+8] character code (u16), [ebp+0xC] pen x, [ebp+0x10] pen y, [ebp-0x20] font, [ebp-0x4C] right edge */
    if (g_cfgLog && g_cfgFontPlaces) {
        /* called by draw word 0x432820 (returns to 0x432D44): it keeps its text object at [its ebp-0x10] */
        DWORD obj = 0, up = *(DWORD*)ebp;
        if (*(DWORD*)(ebp + 4) == 0x432D44 && readable((const void*)(up - 0x10), 4)) obj = *(DWORD*)(up - 0x10);
        pl_glyph(*(DWORD*)(ebp - 0x20), obj, *(unsigned short*)(ebp + 8), *(int*)(ebp + 0xC), *(int*)(ebp + 0x10), *(int*)(ebp - 0x4C));
    }
}
/* after the game's auto-fit 0x411634 (text in ecx): keep an enlarged mode-2 label on one line */
static int tx_lay_game(void* text, int width, int* outW) {
    typedef int (__thiscall *Lay)(void*, int, int*);
    return ((Lay)TX_LAYOUT)(text, width, outW);
}
/* boxes the game sized to their text (live text sizes, LAUNCHER_PLAN 12.4): a box is sized once, when its
   text is set, and lines taller than the box are not drawn, so after a live size change the boxes sized at
   the old size are emptied (tx_refit) and the game sizes them again at the next draw. 256 x 24 bytes. */
typedef struct { DWORD text, str, font; int pct, w, h; } TxFit;
#define TX_NFIT 256
static TxFit g_txFit[TX_NFIT]; static int g_txFitNext;
static void tx_fit_note(unsigned char* text, unsigned char* font, int pct) {
    int i; TxFit* r = 0;
    for (i = 0; i < TX_NFIT; i++) if (g_txFit[i].text == (DWORD)text) { r = &g_txFit[i]; break; }
    if (!r) { r = &g_txFit[g_txFitNext]; g_txFitNext = (g_txFitNext + 1) % TX_NFIT; }
    r->text = (DWORD)text; r->str = *(const DWORD*)text; r->font = (DWORD)font; r->pct = pct;
    r->w = *(int*)(text + 0x24) - *(int*)(text + 0x1C); r->h = *(int*)(text + 0x28) - *(int*)(text + 0x20);
}
/* after a live size change: every noted box still as the game sized it (same string, font and size), whose
   font is now at another size, emptied so the game sizes it again. Returns the number emptied. */
static int tx_refit(void) {
    int i, n = 0;
    for (i = 0; i < TX_NFIT; i++) {
        TxFit* r = &g_txFit[i]; unsigned char* t = (unsigned char*)r->text; int e, pct;
        if (!t || !readable(t, 0x20C)) { r->text = 0; continue; }
        if (*(const DWORD*)t != r->str || *(const DWORD*)(t + 0x208) != r->font
            || *(int*)(t + 0x24) - *(int*)(t + 0x1C) != r->w || *(int*)(t + 0x28) - *(int*)(t + 0x20) != r->h) { r->text = 0; continue; }
        e = tx_entry((const unsigned char*)r->font); pct = e >= 0 && g_txFont[e].pct ? g_txFont[e].pct : 100;
        if (pct == r->pct) continue;
        *(int*)(t + 0x1C) = 0; *(int*)(t + 0x20) = 0; *(int*)(t + 0x24) = 0; *(int*)(t + 0x28) = 0;
        r->text = 0; n++;
    }
    return n;
}
void __cdecl tx_after_fit(unsigned char* text) {
    unsigned char* font; int reg, pct, step, nw, nh, bw, bh;
    if (g_afBusy || !text || !readable(text, 0x1E0)) return;
    font = (unsigned char*)*(DWORD*)(text + 0x208);
    if (!font || !readable(font, 0x30)) return;
    reg = tx_registered(font);
    pct = reg ? g_txFont[reg - 1].pct : 100;
    step = *(int*)(font + 0x18) + *(int*)(font + 0x20) + *(int*)(text + 0x1DC);
    bw = *(int*)(text + 0x24) - *(int*)(text + 0x1C); bh = *(int*)(text + 0x28) - *(int*)(text + 0x20);
    g_afBusy = 1;
    if (tx_autofit_choice(*(int*)(text + 0x58), *(int*)(text + 0x5C), *(int*)(text + 0x14) - *(int*)(text + 0x0C), bw, bh,
                          pct, step, tx_lay_game, text, &nw, &nh)) {
        typedef void (__thiscall *Fn)(void*);
        *(int*)(text + 0x1C) = 0; *(int*)(text + 0x20) = 0; *(int*)(text + 0x24) = nw; *(int*)(text + 0x28) = nh;
        ((Fn)TX_BOXPOS)(text);                     /* as the auto-fit does after setting a box */
        ((Fn)TX_BOXDONE)(text);
        if (g_cfgLog && g_afFixed < 200) {
            char str[48]; int i; const unsigned short* u = readable((const void*)*(DWORD*)text, 2) ? (const unsigned short*)*(DWORD*)text : 0;
            for (i = 0; u && i < 40 && u[i] && readable(u + i, 2); i++) str[i] = u[i] < 128 && u[i] >= 32 ? (char)u[i] : '?';
            str[i] = 0;
            LOG("autofit: text %08X \"%s\" (%s at %d%%) box %dx%d -> %dx%d (one line)\r\n", (DWORD)text, str, tx_name(font), pct, bw, bh, nw, nh);
        }
        g_afFixed++;
    }
    /* [FontFixes] JournalSpacing: an entry, a title or a wrapped row (a spell's description) wider than the journal's page
       on screen, laid out again at the page's width */
    {   int h = *(int*)(text + 0x28) - *(int*)(text + 0x20), lines = step > 0 ? (h + step / 2) / step : 1;
        int jw = jr_wrap_width(jr_kind((DWORD)text, (DWORD)font), *(int*)(text + 0x24) - *(int*)(text + 0x1C), lines), ow = 0, oh;
        if (jw > 0 && (oh = tx_lay_game(text, jw, &ow)) > 0 && ow > 0 && ow <= jw) {
            typedef void (__thiscall *Fn)(void*);
            if (g_cfgLog && g_jrFits < 200)
                LOG("journal text: text %08X box %dx%d -> %dx%d (page %d px wide)\r\n", (DWORD)text,
                    *(int*)(text + 0x24) - *(int*)(text + 0x1C), *(int*)(text + 0x28) - *(int*)(text + 0x20), ow, oh, jw);
            *(int*)(text + 0x1C) = 0; *(int*)(text + 0x20) = 0; *(int*)(text + 0x24) = ow; *(int*)(text + 0x28) = oh;
            ((Fn)TX_BOXPOS)(text);
            ((Fn)TX_BOXDONE)(text);
            g_jrFits++;
        }
    }
    g_afBusy = 0;
    if (readable(text, 0x20C)) tx_fit_note(text, font, pct);
}
void __cdecl tx_set_spacing(unsigned char* font, int v) {
    *(int*)(font + 0x2C) = tx_spacing(font, v);
    if (g_cfgFontPlaces) fp_spacing((DWORD)font, v);         /* the copies of this font follow the setter */
}
__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _tx_load_thunk\n"
    "_tx_load_thunk:\n"              /* ecx = font, as for the original call */
    "  push ecx\n"
    "  call DWORD PTR [_tx_readFn]\n"
    "  pop ecx\n"
    "  pushad\n"
    "  push ebp\n"                    /* 0x681ED0's frame: [ebp+4] is the load site */
    "  push ecx\n"
    "  call _tx_after_load\n"
    "  add esp, 8\n"
    "  popad\n"                       /* eax = the read's result */
    "  ret\n"
    ".globl _tx_glyph_thunk\n"
    "_tx_glyph_thunk:\n"             /* [esp] = return into 0x433714, [esp+4] = corner block, [esp+8] = material */
    "  pushfd\n"
    "  pushad\n"
    "  push ebp\n"                    /* 0x433714's frame */
    "  push DWORD PTR [esp+48]\n"     /* material */
    "  push DWORD PTR [esp+48]\n"     /* block */
    "  push DWORD PTR [esp+48]\n"     /* return address */
    "  call _tx_glyph\n"
    "  add esp, 16\n"
    "  popad\n"
    "  popfd\n"
    "  push ebx\n"                    /* the 6 bytes replaced at 0x626480 */
    "  mov ebx, esp\n"
    "  sub esp, 8\n"
    "  jmp DWORD PTR [_tx_addBack]\n"
    ".globl _tx_fit_thunk\n"
    "_tx_fit_thunk:\n"               /* replaces 0x411634's first 9 bytes: thiscall(text), plain ret */
    "  push ecx\n"
    "  call _tx_fit_orig\n"            /* the original auto-fit, ecx = text */
    "  pop ecx\n"
    "  pushad\n"
    "  push ecx\n"
    "  call _tx_after_fit\n"
    "  add esp, 4\n"
    "  popad\n"
    "  ret\n"
    "_tx_fit_orig:\n"                /* the 9 replaced bytes, then the rest of 0x411634 */
    "  push ebp\n"
    "  mov ebp, esp\n"
    "  sub esp, 0xA0\n"
    "  jmp DWORD PTR [_tx_fitBack]\n"
    ".globl _tx_meas_thunk\n"
    "_tx_meas_thunk:\n"              /* called in place of 0x4345A4: ecx = text, [esp+4] = word start, ret 4 */
    "  push ecx\n"
    "  push DWORD PTR [esp+8]\n"
    "  call DWORD PTR [_tx_measFn]\n"  /* the game's measure, pops its argument */
    "  pop ecx\n"
    "  test eax, eax\n"
    "  jle 1f\n"
    "  push eax\n"
    "  push ecx\n"
    "  call _tx_meas_extra\n"
    "  add esp, 4\n"
    "  pop edx\n"
    "  add eax, edx\n"
    "1:\n"
    "  ret 4\n"
    ".globl _tx_copy_thunk\n"
    "_tx_copy_thunk:\n"              /* replaces 15 bytes at 0x666143 (main menu, the copyright line's position) */
    "  push DWORD PTR [ebp-0x12C]\n"  /* the game's x */
    "  push eax\n"                    /* the game's y */
    "  mov ecx, esp\n"
    "  pushad\n"
    "  lea edx, [ebp-0x49C]\n"        /* its rectangle: left, top, right, bottom */
    "  push ecx\n"
    "  push edx\n"
    "  call _tx_copy_pos\n"
    "  add esp, 8\n"
    "  popad\n"
    "  pop eax\n"
    "  pop edx\n"
    "  mov DWORD PTR [edi+0x64], eax\n"
    "  add esp, -8\n"
    "  mov DWORD PTR [edi+0x60], edx\n"
    "  jmp DWORD PTR [_tx_copyBack]\n"
    ".globl _tx_spacing_thunk\n"
    "_tx_spacing_thunk:\n"           /* thiscall(font, value), ret 4: replaces the whole setter */
    "  pushad\n"
    "  push DWORD PTR [esp+36]\n"
    "  push ecx\n"
    "  call _tx_set_spacing\n"
    "  add esp, 8\n"
    "  popad\n"
    "  mov eax, [esp+4]\n"
    "  ret 4\n"
    ".att_syntax prefix\n");

/* write op (E8 call / E9 jmp) + rel32 to target at addr, nops up to len */
static int tx_write(DWORD addr, unsigned char op, void* target, int len) {
    unsigned char* p = (unsigned char*)addr; DWORD old, rel = (DWORD)target - (addr + 5); int i;
    if (!VirtualProtect(p, (DWORD)len, 0x40, &old)) return 0;
    p[0] = op; p[1] = (unsigned char)rel; p[2] = (unsigned char)(rel >> 8); p[3] = (unsigned char)(rel >> 16); p[4] = (unsigned char)(rel >> 24);
    for (i = 5; i < len; i++) p[i] = 0x90;
    VirtualProtect(p, (DWORD)len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, (DWORD)len);
    return 1;
}
static void tx_restore(DWORD addr, const unsigned char* orig, int len) {
    unsigned char* p = (unsigned char*)addr; DWORD old; int i;
    if (!VirtualProtect(p, (DWORD)len, 0x40, &old)) return;
    for (i = 0; i < len; i++) p[i] = orig[i];
    VirtualProtect(p, (DWORD)len, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, (DWORD)len);
}
/* original bytes, or our own patch left by an earlier copy of this DLL (op + rel32, then nops) */
static int tx_check(DWORD addr, const unsigned char* orig, int len, int cmp, unsigned char op, const char* what) {
    const unsigned char* p = (const unsigned char*)addr; int i, same = 1, ours = p[0] == op;
    if (!readable(p, (DWORD)len)) { LOG("text hook: %s not readable - not this exe?\r\n", what); return 0; }
    for (i = 0; i < cmp; i++) if (p[i] != orig[i]) same = 0;
    for (i = 5; i < len; i++) if (p[i] != 0x90) ours = 0;
    if (op == 0xE8 && same) ours = 0;
    if (same || ours) { if (ours) LOG("text hook: %s: found an earlier copy of our patch, re-pointing it\r\n", what); return 1; }
    LOG("text hook: original bytes did not match at %08X (%s) - text hook NOT installed\r\n", addr, what);
    return 0;
}

/* font objects the game keeps in globals (stored right after the font constructor
   0x4D9160); fonts loaded before this DLL are found here and scaled in place */
static const DWORD tx_globals[] = { 0x1E4B06C, 0x1E4EF84, 0x1E78684, 0x213ACF0, 0x213ACF4, 0x213ACF8, 0x213F3D8,
    0x213F3DC, 0x213F3E0, 0x213F3E4, 0x213F3E8, 0x213F3EC, 0x35565DC, 0x35565E0, 0x35590FC, 0x3559100, 0x3559104, 0x6F1774 };

/* the largest text size of the font kinds */
static int g_txMaxKind(void) {
    int f, m = 100;
    for (f = 0; f < 16; f++) if (g_txPctFile[f] > m) m = g_txPctFile[f];
    return m;
}
/* the save list's date limit for the largest text size now (at start, and when the sizes change live); 0 = not the game's bytes */
static int tx_date_apply(int* lim) {
    unsigned char* p = (unsigned char*)TX_DATEMAX; DWORD old;
    *lim = tx_date_limit(fp_max_pct() > g_txMaxKind() ? fp_max_pct() : g_txMaxKind());
    if (!readable(p, 8) || p[0] != 0xC7 || p[1] != 0x44 || p[2] != 0x24 || p[3] != 0x0C || !VirtualProtect(p + 4, 4, 0x40, &old)) return 0;
    *(int*)(p + 4) = *lim;
    VirtualProtect(p + 4, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 8);
    return 1;
}
/* the quest journal list's title limit for the largest text size now (at start and live); 0 = not the game's bytes.
   The limit's own bytes may already be ours (the DLL loads twice), so only the opcode is checked. */
static int tx_quest_apply(int* lim) {
    unsigned char* p = (unsigned char*)TX_QUESTMAX; DWORD old;
    *lim = tx_quest_limit(fp_max_pct() > g_txMaxKind() ? fp_max_pct() : g_txMaxKind());
    if (!readable(p, 8) || p[0] != 0xC7 || p[1] != 0x44 || p[2] != 0x24 || p[3] != 0x04 || !VirtualProtect(p + 4, 4, 0x40, &old)) return 0;
    *(int*)(p + 4) = *lim;
    VirtualProtect(p + 4, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 8);
    return 1;
}
/* the element's column: v = 0x118 (ours) or 0x122 (the game's) at the four sites; the number of sites set (all or none:
   the opcodes and either value are checked first; the DLL loads twice, so ours may already be there) */
static int tx_elem_set(int v) {
    int i; DWORD old;
    for (i = 0; i < TX_NELEM; i++) {
        const unsigned char* p = (const unsigned char*)tx_elemSites[i]; int c;
        if (!readable(p, 6)) return 0;
        if (!((p[0] == 0x8D && p[1] == 0x86) || (p[0] == 0x81 && p[1] == 0xC6))) return 0;
        c = *(const int*)(p + 2);
        if (c != 0x122 && c != 0x118) return 0;
    }
    for (i = 0; i < TX_NELEM; i++) {
        unsigned char* p = (unsigned char*)tx_elemSites[i];
        if (!VirtualProtect(p + 2, 4, 0x40, &old)) return i;
        *(int*)(p + 2) = v;
        VirtualProtect(p + 2, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), p, 6);
    }
    return TX_NELEM;
}
static void tx_install(void) {
    int i;
    if (!g_cfgTextHook) return;
    {
        int f, any = 0;
        for (f = 0; f < 16; f++) { g_txPctFile[f] = g_cfgTextKind[g_fontKind[f]]; if (g_txPctFile[f] != 100) any = 1; }
        if (g_cfgFontPlaces) { for (f = 0; f < FP_NSITE; f++) if (g_fpPct[f] && g_fpPct[f] != 100) any = 1;
                               for (f = 0; f < FP_NLOAD; f++) if (g_fpLoadPct[f] && g_fpLoadPct[f] != 100) any = 1; }
        if (!any && g_tsPreset == TP_CUSTOM) { LOG("text hook: every text scale is 100%%, nothing to do\r\n"); return; }
    }
    if (!tx_check(TX_ADD_GLYPH, tx_origAdd, 6, 6, 0xE9, "add glyph 0x626480")) return;
    if (!tx_check(TX_SPACING, tx_origSp, 5, 9, 0xE9, "spacing setter 0x691F50")) return;
    if (!tx_check(TX_LOAD_CALL, tx_origLoad, 5, 5, 0xE8, "font load 0x681F5E")) return;
    tx_load(g_dir);
    if (!g_txKeys) { LOG("text hook: no font files read - text hook NOT installed\r\n"); return; }
    fpg_own_install();             /* HD fonts: new cells for phil/hbut before any font is scaled */
    el_install();                  /* the ellipsis U+2026 in the redrawn interface fonts (font_ellipsis.inc) */
    us_install();                  /* [FontFixes] InterfaceSpacing: narrower 16x widths, kerned pairs (ui_font_spacing.inc) */
    g_txPct = g_cfgText;
    if (!tx_write(TX_ADD_GLYPH, 0xE9, (void*)tx_glyph_thunk, 6)) { LOG("text hook: VirtualProtect failed\r\n"); return; }
    g_txIn = 1;
    tx_write(TX_SPACING, 0xE9, (void*)tx_spacing_thunk, 5);
    g_txIn = 2;
    for (i = 0; i < (int)(sizeof tx_globals / sizeof tx_globals[0]); i++) {
        DWORD f = readable((const void*)tx_globals[i], 4) ? *(const DWORD*)tx_globals[i] : 0;
        if (f && readable((const void*)f, 0x30) && *(const int*)(f + 0x1C)) tx_do_font((unsigned char*)f, "already loaded");
    }
    tx_write(TX_LOAD_CALL, 0xE8, (void*)tx_load_thunk, 5);
    g_txIn = 3;
    /* auto-fit fix: optional, the text hook works without it */
    if (tx_check(TX_AUTOFIT, tx_origFit, 9, 9, 0xE9, "auto-fit 0x411634") && tx_write(TX_AUTOFIT, 0xE9, (void*)tx_fit_thunk, 9)) {
        g_afIn = 1;
        LOG("text hook: auto-fit fix in (enlarged mode-2 labels kept on one line)\r\n");
    }
    /* word measure fix: each call checked (E8 to 0x4345A4) before it is pointed at the wrapper */
    {   int n = 0;
        for (i = 0; i < TX_NMEAS; i++) {
            unsigned char orig[5]; DWORD rel = TX_MEASURE - (tx_measSites[i] + 5); char what[40];
            orig[0] = 0xE8; orig[1] = (unsigned char)rel; orig[2] = (unsigned char)(rel >> 8); orig[3] = (unsigned char)(rel >> 16); orig[4] = (unsigned char)(rel >> 24);
            wsprintfA(what, "word measure call %06X", tx_measSites[i]);
            if (tx_check(tx_measSites[i], orig, 5, 5, 0xE8, what) && tx_write(tx_measSites[i], 0xE8, (void*)tx_meas_thunk, 5)) { g_measIn[i] = 1; n++; }
        }
        LOG("text hook: word measure fix in at %d of %d calls (the last letter of an enlarged word stays in its box)\r\n", n, TX_NMEAS);
    }
    /* main menu: the copyright line back at the bottom right */
    if (tx_check(TX_COPYPOS, tx_origCopy, 15, 15, 0xE9, "copyright position 0x666143") && tx_write(TX_COPYPOS, 0xE9, (void*)tx_copy_thunk, 15)) {
        g_cpIn = 1;
        LOG("text hook: copyright line kept at the bottom right of the main menu\r\n");
    }
    /* save list: the date's "..." limit grows with the text */
    {   int lim;
        if (tx_date_apply(&lim)) {
            g_dateIn = 1;
            LOG("text hook: save-list date cut at %d px instead of 200\r\n", lim);
        } else LOG("text hook: save-list date limit: bytes did not match at %08X - not changed\r\n", TX_DATEMAX);
    }
    /* quest journal: the list's titles get the same room */
    {   int lim;
        if (tx_quest_apply(&lim)) {
            g_questIn = 1;
            LOG("text hook: quest list titles cut at %d px instead of 280\r\n", lim);
        } else LOG("text hook: quest list title limit: bytes did not match at %08X - not changed\r\n", TX_QUESTMAX);
    }
    /* spell page: the element lined up with the other values */
    if (g_cfgJournalSpacing) {
        int n = tx_elem_set(0x118);
        if (n == TX_NELEM) { g_elemIn = 1; LOG("text hook: spell page element at x 280/768 like the other values, instead of 290 (%d sites)\r\n", n); }
        else { if (n > 0) tx_elem_set(0x122); LOG("text hook: spell page element: bytes did not match at %08X - not changed\r\n", tx_elemSites[n]); }
    }
    /* the tooltip rules in ui_layout.inc follow the tooltip font (hbut), or the largest size of the cursor-tooltip places */
    g_gts = (g_cfgFontPlaces ? fp_tip_pct(g_cfgTextKind[1]) : g_cfgTextKind[1]) / 100.0f;
    g_cfgText = 100;               /* the proxy no longer stretches tooltips: the game draws them larger */
    LOG("text hook: installed (proxy tooltip stretching off); the game draws text at: journal %d%%, tooltips %d%%, menus %d%%, interface %d%%, names %d%%, numbers %d%%, credits %d%%\r\n",
        g_cfgTextKind[0], g_cfgTextKind[1], g_cfgTextKind[2], g_cfgTextKind[3], g_cfgTextKind[4], g_cfgTextKind[5], g_cfgTextKind[6]);
    if (g_cfgFontPlaces) LOG("font places: on%s, %d places of shared fonts (16xy, 16xb, 16xx, magc, hbut, mgrn, mred) get their own copy when the font loads%s\r\n", g_cfgFontPlaces == 2 ? " (text sizes by place are set)" : "", FP_NSITE,
        g_cfgLog ? "; \"place:\" lines name the font object of every new string drawn" : "");
    if (g_cfgFontPlaces) fp_config_log();
}

/* ---- live text sizes (LAUNCHER_PLAN 12.4, phase M1; 2026-12-09) ----
   The [Text] sizes read again (live_settings.inc, at EndFrame on the game's thread, so no text is being
   drawn): the kinds' and the items' sizes are worked out as at start (fp_config), then every font object
   the game holds now (the font globals and the places' copies) whose size changed is put back to 100 %
   (tx_unscale_font) and scaled again at its new size by the same code as a font the game loads; fonts the
   game loads later get the new size anyway (g_txPctFile, g_fpPct). Text the game laid out before (an
   open journal page, a description) keeps its line breaks until the game lays it out again.
   Waits for the next start when the text hook is not in (every size was 100 at start), and an item's
   own size when the font copies are off (every item followed its kind at start). */
static int tx_live(int (*ri)(const char* sec, const char* key, int def), void (*rs)(const char* sec, const char* key, const char* def, char* out, int cap)) {
    int old[TS_N], g, p, i, f, changed = 0, later = 0, fonts = 0, k;
    DWORD seen[128]; int nseen = 0; char t[32];
    for (g = 0; g < TS_N; g++) old[g] = ts_pct(g);
    rs("Text", "Preset", "Custom", t, sizeof t);
    p = tp_find(t);
    if (p != g_tsPreset) LOG("settings: [Text] Preset %s -> %s\r\n", tp_name[g_tsPreset], tp_name[p]);
    g_tsPreset = p;
    for (g = 0; g < TS_N; g++) g_tsVal[g] = tp_size(p, g, ri(ts_key[g].section, ts_key[g].key, 0));
    for (g = 0; g < TS_N; g++) if (ts_pct(g) != old[g]) {
        changed++;
        LOG("settings: [Text] %s %d -> %d%s\r\n", ts_key[g].key, old[g], ts_pct(g), g_txIn >= 3 ? " (live)" : " applies at the next start (every text size was 100 at start: the text hook is not in)");
    }
    if (!changed) return 0;
    if (g_txIn < 3) { g_lsLater += changed; return 0; }
    ts_kinds(g_cfgTextKind);
    if (g_cfgFontPlaces) {                          /* items: back to their kinds, then the ones that differ */
        for (g = 0; g < TS_N; g++) fp_group_set(g, 0);
        ts_groups(g_cfgTextKind);
        for (i = 0; i < FP_NSITE + FP_NLOAD; i++) {   /* [PlaceTextScale] (developer) after the items, as fp_config */
            char key[12]; DWORD a = i < FP_NSITE ? fp_site[i].site : fp_load[i - FP_NSITE]; int v;
            wsprintfA(key, "%06X", a);
            v = ri("PlaceTextScale", key, 0);
            if (v > 0) fp_set_pct(a, v);
        }
    } else {
        int any = 0;
        for (g = 0; g < TS_N; g++) {
            int q;
            if (ts_key[g].pk < 0) continue;
            for (q = 0; q < FP_GMAX && ts_key[g].place[q]; q++)
                if (ts_pct(g) != g_cfgTextKind[fp_site_kind(ts_key[g].place[q], ts_key[g].pk)]) { any = 1; later++; break; }
        }
        if (any) LOG("settings: [Text] an item's own size (other than its category's) applies at the next start: every item followed its category at start, so the game holds no font copies for them\r\n");
    }
    for (f = 0; f < 16; f++) g_txPctFile[f] = g_cfgTextKind[g_fontKind[f]];
    g_txPct = g_cfgTextKind[1];
    /* the font globals, then every font object loaded in this process (pl_note_obj: e.g. the message
       code's own mgrn/mred objects, loaded at 0x674891 / 0x674823, are in no global); an object that no
       longer holds its font's records (freed) is left alone by tx_unscale_font / tx_scale_font */
    for (i = 0; i < (int)(sizeof tx_globals / sizeof tx_globals[0]) + g_plNObj; i++) {
        int ng = (int)(sizeof tx_globals / sizeof tx_globals[0]);
        DWORD a = i >= ng ? g_plObj[i - ng] : readable((const void*)tx_globals[i], 4) ? *(const DWORD*)tx_globals[i] : 0;
        unsigned char* font = (unsigned char*)a;
        int e, cur, want, ff, j;
        if (!a || !readable(font, 0x30) || !*(const int*)(font + 0x1C)) continue;
        for (j = 0; j < nseen && seen[j] != a; j++) ;
        if (j < nseen) continue;
        if (nseen < (int)(sizeof seen / sizeof seen[0])) seen[nseen++] = a;
        if (fp_place(a) >= 0) continue;                 /* a place's copy: done below */
        e = tx_entry(font); cur = e >= 0 && g_txFont[e].pct ? g_txFont[e].pct : 100;
        ff = tx_font_file(font);
        if (ff < 0) continue;
        want = g_txPctFile[ff];
        if (g_cfgFontPlaces) want = fp_load_pct(pl_site_of(a), want);
        if (want == cur) continue;
        if (cur != 100 && !tx_unscale_font(font)) continue;
        tx_do_font_at(font, "live size:", -1, pl_site_of(a));
        fonts++;
    }
    for (i = 0; i < FP_NSITE; i++) {
        unsigned char* font = (unsigned char*)g_fpCopy[i].obj;
        int e, cur, ff, want;
        if (g_fpOn[i] != 1 || !font || !readable(font, 0x30)) continue;
        e = tx_entry(font); cur = e >= 0 && g_txFont[e].pct ? g_txFont[e].pct : 100;
        ff = tx_font_file(font);
        want = fp_pct(i, ff >= 0 ? g_txPctFile[ff] : g_txPct);
        if (want == cur) continue;
        tx_unscale_font(font);
        {   char where[40]; wsprintfA(where, "live size: copy for place %06X", fp_site[i].site); tx_do_font_at(font, where, i, 0); }
        fonts++;
    }
    g_gts = (g_cfgFontPlaces ? fp_tip_pct(g_cfgTextKind[1]) : g_cfgTextKind[1]) / 100.0f;
    if (g_dateIn) tx_date_apply(&i);
    if (g_questIn) tx_quest_apply(&i);
    i = g_afIn ? tx_refit() : 0;
    if (i) LOG("settings: %d text box(es) the game sized at the old size emptied: the game sizes them again\r\n", i);
    k = g_fpgK ? g_fpgK * 100 : 0;
    for (i = 0; i < TEXT_KINDS; i++) if (k && g_cfgTextKind[i] > k) {
        LOG("settings: [Text] a size above %d%% draws the redrawn letters larger than their font pages hold (less sharp) until the next start\r\n", k);
        break;
    }
    g_lsLater += later;
    LOG("settings: text sizes now: journal %d%%, tooltips %d%%, menus %d%%, interface %d%%, names %d%%, numbers %d%%, credits %d%%; %d font object(s) scaled again\r\n",
        g_cfgTextKind[0], g_cfgTextKind[1], g_cfgTextKind[2], g_cfgTextKind[3], g_cfgTextKind[4], g_cfgTextKind[5], g_cfgTextKind[6], fonts);
    return changed - later;
}
static void tx_uninstall(void) {
    if (g_cfgTextBaseline && g_txIn) LOG("text baseline: %d glyph(s) drawn at their exact scaled height ([FontFixes] EvenLetterHeights=1)\r\n", g_tbMoved);
    fp_redirect_off();             /* before anything else: the slots live in this DLL */
    if (g_afIn) { tx_restore(TX_AUTOFIT, tx_origFit, 9); g_afIn = 0; }
    {   int i;
        for (i = 0; i < TX_NMEAS; i++) if (g_measIn[i]) {
            unsigned char orig[5]; DWORD rel = TX_MEASURE - (tx_measSites[i] + 5);
            orig[0] = 0xE8; orig[1] = (unsigned char)rel; orig[2] = (unsigned char)(rel >> 8); orig[3] = (unsigned char)(rel >> 16); orig[4] = (unsigned char)(rel >> 24);
            tx_restore(tx_measSites[i], orig, 5); g_measIn[i] = 0;
        }
    }
    if (g_cpIn) { tx_restore(TX_COPYPOS, tx_origCopy, 15); g_cpIn = 0; }
    if (g_dateIn) { tx_restore(TX_DATEMAX, tx_origDate, 8); g_dateIn = 0; }
    if (g_questIn) { tx_restore(TX_QUESTMAX, tx_origQuest, 8); g_questIn = 0; }
    if (g_elemIn) { tx_elem_set(0x122); g_elemIn = 0; }
    if (g_txIn >= 3) tx_restore(TX_LOAD_CALL, tx_origLoad, 5);
    if (g_txIn >= 2) tx_restore(TX_SPACING, tx_origSp, 5);
    if (g_txIn >= 1) tx_restore(TX_ADD_GLYPH, tx_origAdd, 6);
    g_txIn = 0;
}

/* ---- F9 frame capture: every renderer call of one whole frame ---- */
#define TEXT_CALLER 0x0042B0BC
#define MAXCAP   6000
#define MAXGLYPH 40
#define MAXTEXT  1500
typedef struct {
    DWORD caller; int idx; DWORD a0, a1, a2; int n;
    float minx, maxx, miny, maxy, minz, maxz, minw, maxw;
    float minu, maxu, minv, maxv;   /* texture coordinates over all vertices (0..1 of the slot) */
    DWORD col;                      /* first vertex's diffuse colour (ARGB) */
    int text;                      /* index into g_glyph, or -1 */
    const float* vp;                /* vertex pointer, to link UI decisions */
    float ax0, ax1, ay0, ay1;       /* bounds after the UI layout */
    char how, kind;                 /* layout decision, see dump_capture */
    DWORD parent, batch, firstQuad, quads;
} Cap;
static Cap   g_cap[MAXCAP];
static int   g_ncap, g_capturing, g_capReq, g_capDropped;
static float g_glyph[MAXTEXT][MAXGLYPH][4];
static int   g_nglyph[MAXTEXT];
static char  g_gchar[MAXTEXT][MAXGLYPH + 1];     /* decoded characters ('?' unknown), "" if not decoded */
static unsigned char g_gfont[MAXTEXT];           /* font of the first decoded glyph, 255 = none */
static int   g_ntext;

static void cap_call(DWORD caller, int idx, DWORD a0, DWORD a1, DWORD a2) {
    Cap* c;
    if (!g_capturing) return;
    if (g_ncap >= MAXCAP) { g_capDropped++; return; }
    c = &g_cap[g_ncap++];
    memset(c, 0, sizeof(*c));
    c->caller = caller; c->idx = idx; c->a0 = a0; c->a1 = a1; c->a2 = a2; c->text = -1;
}

static void cap_bounds(Cap* c, const float* v, int n) {
    int k;
    c->minx = c->miny = c->minz = c->minw = 1e30f;
    c->maxx = c->maxy = c->maxz = c->maxw = -1e30f;
    c->minu = c->minv = 1e30f; c->maxu = c->maxv = -1e30f;
    c->col = n > 0 ? ((const DWORD*)v)[4] : 0;
    for (k = 0; k < n; k++) {
        float x = v[k*8], y = v[k*8+1], z = v[k*8+2], w = v[k*8+3], tu = v[k*8+6], tv = v[k*8+7];
        if (tu == tu && tv == tv && tu < 1e6f && tu > -1e6f && tv < 1e6f && tv > -1e6f) {
            if (tu < c->minu) c->minu = tu; if (tu > c->maxu) c->maxu = tu;
            if (tv < c->minv) c->minv = tv; if (tv > c->maxv) c->maxv = tv;
        }
        if (!(x == x) || !(y == y) || x > 1e6f || x < -1e6f || y > 1e6f || y < -1e6f) continue;
        if (x < c->minx) c->minx = x; if (x > c->maxx) c->maxx = x;
        if (y < c->miny) c->miny = y; if (y > c->maxy) c->maxy = y;
        if (z == z) { if (z < c->minz) c->minz = z; if (z > c->maxz) c->maxz = z; }
        if (w == w) { if (w < c->minw) c->minw = w; if (w > c->maxw) c->maxw = w; }
    }
}

#include "world_capture.inc"
#include "texture_edges.inc"  /* [Fixes] TextureEdges */

static void cap_verts(const Pending* p) {
    Cap* c; int k;
    const float* v = p->v;
    if (!g_capturing) return;
    if (g_ncap >= MAXCAP) { g_capDropped++; return; }
    c = &g_cap[g_ncap++];
    memset(c, 0, sizeof(*c));
    c->caller = p->caller; c->idx = p->idx; c->a0 = p->a0; c->a1 = p->a1; c->a2 = p->a2; c->n = p->n; c->text = -1;
    c->vp = p->v; c->how = 0; c->kind = 0;
    c->parent = p->parent;
    cap_bounds(c, v, p->n);
    if (p->caller == TEXT_CALLER && g_ntext < MAXTEXT) {
        int q, nq = p->n / 6;
        c->text = g_ntext;
        if (nq > MAXGLYPH) nq = MAXGLYPH;
        for (q = 0; q < nq; q++) {
            float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
            for (k = q * 6; k < q * 6 + 6; k++) {
                float x = v[k*8], y = v[k*8+1];
                if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
            }
            g_glyph[g_ntext][q][0] = x0; g_glyph[g_ntext][q][1] = y0;
            g_glyph[g_ntext][q][2] = x1; g_glyph[g_ntext][q][3] = y1;
        }
        g_gchar[g_ntext][0] = 0; g_gfont[g_ntext] = 255;
        if (p->td >= 0 && g_tdRing[p->td].n == nq) {
            for (q = 0; q < nq; q++) { char ch = td_ascii(g_tdRing[p->td].ch[q]); g_gchar[g_ntext][q] = ch == '"' ? '\'' : ch; }
            g_gchar[g_ntext][nq] = 0; g_gfont[g_ntext] = g_tdRing[p->td].font[0];
        }
        g_nglyph[g_ntext++] = nq;
    }
}

#define MAXPEND 64
static Pending g_pend[MAXPEND];
static int     g_npend;


/* Draw two opaque black rectangles (x0..x1, x2..x3, full height) through the
   original renderer. bucket/material/arg4 are copied from a HUD tile the game
   itself drew this frame, so the renderer sees an ordinary call; the black
   vertex colour hides the texture (texture x diffuse). */
typedef float* (__cdecl *AddTriFn)(DWORD, DWORD, DWORD, DWORD);
typedef void   (__cdecl *CommitTriFn)(DWORD, DWORD, DWORD);
static void ui_draw_bars(float x0, float x1, float x2, float x3, float h, DWORD bucket, DWORD mat, DWORD a3, float u, float v);
static void ui_draw_quad(DWORD bucket, DWORD mat, DWORD a3, const float* v6);
#include "mouse_speed.inc"      /* [Interface] MouseSpeed: the cursor's movement scaled in di_get_state */
#include "dinput_mouse.inc"
#define UI_LIVE_CURSOR readable((const void*)EXE_CURSOR, 8)   /* tooltip anchor: the game's cursor this frame */
/* hud_fade.inc's depth pre-pass (plan 4c (a)) needs the device's depth test on and LESS or LESSEQUAL: read now with
   IDirect3DDevice7::GetRenderState (vtable 21; device at D3d7Lib_orig + 0x21FC8, as world_capture.inc). With Log=1
   the states the pre-pass relies on are logged once, and again when the answer changes. */
static int g_hfDevLogged = -1;
static int hf_depth_ok(void) {
    typedef long (WINAPI *GetRs)(void*, DWORD, DWORD*);
    static const DWORD st[] = { 7, 14, 23, 15, 25, 24, 27, 19, 20, 52 };   /* ZENABLE ZWRITEENABLE ZFUNC ALPHATESTENABLE ALPHAFUNC ALPHAREF ALPHABLENDENABLE SRCBLEND DESTBLEND STENCILENABLE */
    DWORD v[10]; long hr = -1; int k, ok;
    void* dev = g_orig ? (void*)fp_gv((DWORD)g_orig + 0x21fc8) : 0;
    GetRs get = readable(dev, 4) && readable(*(void**)dev, 0x58) ? (GetRs)(*(void***)dev)[21] : 0;
    for (k = 0; k < 10; k++) { v[k] = 0xFFFFFFFFu; if (get) hr = get(dev, st[k], &v[k]); if (hr < 0) break; }
    ok = get && hr >= 0 && v[0] == 1 && (v[2] == 2 || v[2] == 4);
    if (g_cfgLog && ok != g_hfDevLogged) {
        g_hfDevLogged = ok;
        LOG("hud fade: device state before the pre-pass: ZENABLE=%u ZWRITEENABLE=%u ZFUNC=%u ALPHATESTENABLE=%u ALPHAFUNC=%u ALPHAREF=%u ALPHABLENDENABLE=%u SRCBLEND=%u DESTBLEND=%u STENCILENABLE=%u (hr %08X): %s\r\n",
            v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], (unsigned)hr,
            ok ? "overlapping layers blended once (depth pre-pass)" : "no depth pre-pass, layers blended one by one (needs ZENABLE=1 and ZFUNC 2 LESS or 4 LESSEQUAL)");
    }
    return ok;
}
#define HF_DEPTH_OK() hf_depth_ok()
#define HF_COMBAT_LOG(on, why) do { if (g_cfgLog) LOG("hud fade: %s\r\n", (on) ? ((why) == 1 ? "combat: the enemy's gauge is shown (HUD solid)" : (why) == 2 ? "combat: health went down (HUD solid)" : "combat: mana went down (HUD solid)") : "combat over (3 s without the enemy's gauge or a loss of health or mana)"); } while (0)   /* hud_fade.inc */
#define HF_LOW_LOG(on) do { if (g_cfgLog) LOG("hud fade: %s\r\n", (on) ? "health below 30 % (HUD solid)" : "health at 30 % or more"); } while (0)   /* hud_fade.inc */
#define HF_PRE_CALLER 0x005EF44Cu      /* RenderAllBuffers of the empty pass between the last world pass and the late one (session 22212 capture 1) */
#define HF_LOG(over) do { if (g_cfgLog) LOG("hud fade: mouse %s the HUD\r\n", (over) ? "over" : "away from"); } while (0)   /* hud_fade.inc, HudOpacity below 100 */
static void sm_cursor(const float* e, DWORD bucket, DWORD mat, DWORD a3);   /* settings_menu.inc: the placed cursor, drawn again over the menu */
#define UI_CURSOR_HOOK sm_cursor
#define SC_AVAILABLE (g_fn[IDX_RenderAllBuffers] != 0)
#define UI_MOUSE_SPEED ms_wanted()   /* mouse_speed.inc: the mouse hook is wanted for the speed too */
/* Options value buttons are text-only controls (0x62C1DC). The text draw at
 * 0x42636E lowers either selected index by one pixel unless flag 0x40 is set.
 * Read only the selected records' original pixel bounds, never the text pointer. */
static int os_value_rect(int which, int* rect) {
    const int* ids = (const int*)0x6B8884;
    const int* count = (const int*)0x357DBA0;
    const DWORD* control;
    int i, k;
    if (!readable(ids, 8) || !readable(count, 4)) return 0;
    i = ids[which];
    if (i < 0 || i >= *count || i >= 128) return 0;
    control = (const DWORD*)(0x3576864 + i * 0x94);
    if (!readable(control, 20) || (control[0] & 0x47) != 3) return 0;
    for (k = 0; k < 4; k++) rect[k] = (int)control[1+k];
    return 1;
}
#include "ui_layout.inc"
#include "text_box_hook.inc"    /* [FontFixes] DescriptionSpacing: the two line breakers and the box's per-line calls */
/* live_settings.inc: is the part a live setting needs set up in this process? */
static int ls_need(int need) { return need == LS_UI ? g_uiOn : need == LS_WRAP ? bh_in[0] : need == LS_LINES ? bh_in[2] : 1; }
#include "screenshot.inc"
static void ui_draw_bars(float x0, float x1, float x2, float x3, float h, DWORD bucket, DWORD mat, DWORD a3, float u, float v) {
    float* p = ((AddTriFn)g_fn[IDX_AddTri])(bucket, mat, 4, a3);
    tbf_add(bucket, mat, 12);   /* text_buffer.inc: the renderer's count of this buffer */
    float r[2][2] = { { x0, x1 }, { x2, x3 } };
    int q, k;
    static const int cx[6] = { 0, 1, 1, 0, 1, 0 }, cy[6] = { 0, 0, 1, 0, 1, 1 };
    if (!p) return;
    for (q = 0; q < 2; q++)
        for (k = 0; k < 6; k++) {
            float* e = p + (q * 6 + k) * 8;
            e[0] = r[q][cx[k]]; e[1] = cy[k] ? h : 0.0f; e[2] = 0.0001f; e[3] = 1.0f;
            ((DWORD*)e)[4] = 0xFF000000; ((DWORD*)e)[5] = 0; e[6] = u; e[7] = v;
        }
    ((CommitTriFn)g_fn[IDX_CommitTri])(bucket, mat, 4);
}

/* one more quad (6 vertices of 8 floats, as the game wrote them) into the game's buffers */
static void ui_draw_quad(DWORD bucket, DWORD mat, DWORD a3, const float* v6) {
    float* p = ((AddTriFn)g_fn[IDX_AddTri])(bucket, mat, 2, a3);
    tbf_add(bucket, mat, 6);    /* text_buffer.inc: the renderer's count of this buffer */
    int k;
    if (!p) return;
    for (k = 0; k < 48; k++) ((DWORD*)p)[k] = ((const DWORD*)v6)[k];   /* as words: an x87 float copy turns the colour FF808080 (a signalling NaN) into FFC08080 */
    ((CommitTriFn)g_fn[IDX_CommitTri])(bucket, mat, 2);
}

static void tl_draw(const Pending* p);   /* texture_log.inc */
static int  g_tlOn;
#include "text_buffer_log.inc"   /* text buffer overflow: vertices per pass and the renderer's buffers ([Debug] Log=1 only) */
static void process_pending(void) {
    int i, k;
    for (i = 0; i < g_npend; i++) {
        const float* v = g_pend[i].v;
        int n = g_pend[i].n;
        Stat* s = g_pend[i].s;
        if (n <= 0 || n > 100000 || !readable(v, (DWORD)n * 32)) continue;
        cap_verts(&g_pend[i]);
        if (g_tlOn) tl_draw(&g_pend[i]);
        tb_note(&g_pend[i]);
        if (g_cfgLog && g_pend[i].idx == IDX_AddTri) tbx_sprite(&g_pend[i]);   /* text_box_log.inc: the scroll bar's thumb (before the layout moves it) */
        if ((g_uiOn || g_cfgLog) && g_pend[i].idx == IDX_AddTri) ui_record(&g_pend[i]);
        if (!s) continue;
        s->verts += n;
        for (k = 0; k < n; k++) {
            float x = v[k * 8 + 0], y = v[k * 8 + 1], z = v[k * 8 + 2], w = v[k * 8 + 3];
            if (!(x == x) || !(y == y) || x > 1e6f || x < -1e6f || y > 1e6f || y < -1e6f) continue;
            if (x < s->minx) s->minx = x; if (x > s->maxx) s->maxx = x;
            if (y < s->miny) s->miny = y; if (y > s->maxy) s->maxy = y;
            if (z == z) { if (z < s->minz) s->minz = z; if (z > s->maxz) s->maxz = z; }
            if (w == w) { if (w < s->minw) s->minw = w; if (w > s->maxw) s->maxw = w; }
            if (!s->hasSample && k < 3) { s->sample[k * 2] = x; s->sample[k * 2 + 1] = y; if (k == 2 || k == n - 1) s->hasSample = 1; }
        }
    }
    g_npend = 0;
}

static void dump_modes(void) {
    DWORD r, dev, tab;
    int cnt, i;
    if (!readable((void*)EXE_RENDERER, 4)) return;
    r = *EXE_RENDERER;
    if (!readable((void*)r, 0x10)) return;
    dev = *(DWORD*)(r + 0xC);
    if (!readable((void*)dev, 0xB0)) return;
    cnt = *(int*)(dev + 0x9C);
    tab = *(DWORD*)(dev + 0xAC);
    LOG("--- renderer mode table: %d modes at %08X ---\r\n", cnt, tab);
    if (cnt < 0 || cnt > 400 || !readable((void*)tab, (DWORD)cnt * 0x3C)) return;
    for (i = 0; i < cnt; i++) {
        const unsigned char* m = (const unsigned char*)(tab + i * 0x3C);
        LOG("  mode %2d: %4d x %4d  bpp %2d   raw:", i, *(int*)m, *(int*)(m + 4), m[0x39]);
        { int b; for (b = 8; b < 0x3C; b += 4) LOG(" %08X", *(DWORD*)(m + b)); }
        LOG("\r\n");
    }
    g_modesDumped = 1;
}

static int cmp_stat(const Stat* a, const Stat* b) {
    if (a->idx != b->idx) return a->idx - b->idx;
    return a->caller < b->caller ? -1 : a->caller > b->caller;
}

__attribute__((noinline)) static void dump_window(const char* why) {
    DWORD now = GetTickCount();
    int i, j;
    char f[8][32];
    process_pending();
    LOG("\r\n===== window end (%s)  t=%u ms  frames=%u  total frames=%u  marker=%d =====\r\n",
        why, now - g_windowStart, g_windowFrames, g_frames, g_marker);
    if (readable((void*)EXE_SCREEN_W, 4))
        LOG("exe screen globals: width=%d height=%d\r\n", *EXE_SCREEN_W, *EXE_SCREEN_H);
    if (!g_modesDumped) dump_modes();
    if (g_uiOn) {
        LOG("ui: recorded %u (world %u), flushes %u, quads placed %u (cursor %u), menu frames %u, game frames %u, flags menu %d col %d bar %d\r\n",
            g_dRec, g_dWorld, g_dFlush, g_dMoved, g_dCursor, g_dMenuFrames, g_dGameFrames, g_pMenu, g_pCol, g_pBar);
        if (g_dHave == 2) {
            LOG("ui: first menu tile x before %s %s %s y %s -> after %s %s %s y %s\r\n",
                ftoa(g_dBefore[0], f[0]), ftoa(g_dBefore[1], f[1]), ftoa(g_dBefore[2], f[2]), ftoa(g_dBefore[3], f[3]),
                ftoa(g_dAfter[0], f[4]), ftoa(g_dAfter[1], f[5]), ftoa(g_dAfter[2], f[6]), ftoa(g_dAfter[3], f[7]));
            g_dHave = 0;
        }
        g_dRec = g_dWorld = g_dFlush = g_dMoved = g_dCursor = g_dMenuFrames = g_dGameFrames = 0;
    }

    /* insertion sort, n is small */
    for (i = 1; i < g_nstat; i++) {
        Stat t = g_stat[i];
        j = i - 1;
        while (j >= 0 && cmp_stat(&g_stat[j], &t) > 0) { g_stat[j + 1] = g_stat[j]; j--; }
        g_stat[j + 1] = t;
    }
    LOG("%-26s %-8s %7s %8s  %-23s %-23s %-19s %-19s  args\r\n",
        "function", "caller", "calls", "verts", "x range", "y range", "z range", "rhw range");
    for (i = 0; i < g_nstat; i++) {
        Stat* s = &g_stat[i];
        if (s->verts) {
            LOG("%-26s %08X %7u %8u  %9s..%-9s %9s..%-9s %8s..%-8s %8s..%-8s  %08X %08X\r\n",
                g_names[s->idx], s->caller, s->calls, s->verts,
                ftoa(s->minx, f[0]), ftoa(s->maxx, f[1]), ftoa(s->miny, f[2]), ftoa(s->maxy, f[3]),
                ftoa(s->minz, f[4]), ftoa(s->maxz, f[5]), ftoa(s->minw, f[6]), ftoa(s->maxw, f[7]), s->a0, s->a1);
            if (s->hasSample)
                LOG("      first verts: (%s,%s) (%s,%s) (%s,%s)\r\n",
                    ftoa(s->sample[0], f[0]), ftoa(s->sample[1], f[1]), ftoa(s->sample[2], f[2]),
                    ftoa(s->sample[3], f[3]), ftoa(s->sample[4], f[4]), ftoa(s->sample[5], f[5]));
        } else {
            LOG("%-26s %08X %7u\r\n", g_names[s->idx], s->caller, s->calls);
        }
    }
    flush();
    g_nstat = 0;
    g_windowStart = now;
    g_windowFrames = 0;
}

__attribute__((noinline)) static void dump_capture(void) {
    int i, q;
    char f[16][32];
    float W = (float)*EXE_SCREEN_W, H = (float)*EXE_SCREEN_H;
    float sx = 640.0f / (W > 0 ? W : 640.0f), sy = 480.0f / (H > 0 ? H : 480.0f);
    LOG("\r\n%%%%%%%%%%%%%%%% FRAME CAPTURE %d: %d calls%s, screen %d x %d, fingerprint %08X, %s. Units: screen px, [canvas 640x480] %%%%%%%%%%%%%%%%\r\n",
        g_marker, g_ncap, g_capDropped ? " (TRUNCATED)" : "", *EXE_SCREEN_W, *EXE_SCREEN_H, g_curSig, g_mode == 1 ? "menu" : "game");
    LOG("layout codes: M menu pillarbox, B bottom-center HUD, R right-edge HUD, - untouched, * mixed;  S stretched, G rigid, C cursor, D 3D model, Z space quad hidden, H HUD hidden (HudFadeTest), W widescreen bar (taken out, drawn again from slot F3)\r\n");
    for (i = 0; i < g_ncap; i++) {
        Cap* c = &g_cap[i];
        if (!c->n) {
            LOG("%4d %-22s %08X  %08X %08X %08X\r\n", i, g_names[c->idx], c->caller, c->a0, c->a1, c->a2);
            if (c->batch) wd_detail(c);
            continue;
        }
        LOG("%4d %-22s %08X  b=%X m=%-4X n=%-5d x %s..%s y %s..%s [%s..%s, %s..%s] z %s..%s rhw %s..%s uv %s..%s, %s..%s col %08X\r\n",
            i, g_names[c->idx], c->caller, c->a0, c->a1, c->n,
            ftoa(c->minx, f[0]), ftoa(c->maxx, f[1]), ftoa(c->miny, f[2]), ftoa(c->maxy, f[3]),
            ftoa(c->minx * sx, f[4]), ftoa(c->maxx * sx, f[5]), ftoa(c->miny * sy, f[6]), ftoa(c->maxy * sy, f[7]),
            ftoa(c->minz, f[8]), ftoa(c->maxz, f[9]), ftoa(c->minw, f[10]), ftoa(c->maxw, f[11]),
            ftoa(c->minu, f[12]), ftoa(c->maxu, f[13]), ftoa(c->minv, f[14]), ftoa(c->maxv, f[15]), c->col);
        if (c->caller == 0x42c76b) wd_detail(c);
        if (c->how)
            LOG("        layout %c%c -> x %s..%s y %s..%s [%s..%s, %s..%s]\r\n", c->how, c->kind,
                ftoa(c->ax0, f[0]), ftoa(c->ax1, f[1]), ftoa(c->ay0, f[2]), ftoa(c->ay1, f[3]),
                ftoa(c->ax0 * sx, f[4]), ftoa(c->ax1 * sx, f[5]), ftoa(c->ay0 * sy, f[6]), ftoa(c->ay1 * sy, f[7]));
        if (c->text >= 0) {
            if (g_gchar[c->text][0])
                LOG("        chars \"%s\" font %s\r\n", g_gchar[c->text], g_gfont[c->text] < TD_NFONT ? td_file[g_gfont[c->text]] : "?");
            LOG("        glyphs:");
            for (q = 0; q < g_nglyph[c->text]; q++) {
                float* g = g_glyph[c->text][q];
                LOG(" (%s,%s %sx%s)", ftoa(g[0], f[0]), ftoa(g[1], f[1]), ftoa(g[2] - g[0], f[2]), ftoa(g[3] - g[1], f[3]));
            }
            LOG("\r\n");
        }
        if ((i & 63) == 63) flush();
    }
    wd_dump();
    LOG("%%%%%%%%%%%%%%%% END FRAME CAPTURE %d %%%%%%%%%%%%%%%%\r\n\r\n", g_marker);
    flush();
    g_ncap = 0; g_ntext = 0; g_capDropped = 0;
}

/* ---------------------------------------------------------------- hooks */

typedef struct { DWORD ret; int idx; DWORD args[4]; Stat* s; int td; DWORD sprite, parent; } Frame;
#define MAXDEPTH 32
static Frame g_stack[MAXDEPTH];
static int   g_depth;

extern void post_thunk(void);

/* Debug log: text batches are decoded back into characters from their glyph
   texture rectangles (text_decode.inc). This replaced a stack walk that
   guessed strings from stack values (it mostly found unrelated strings). */
static int g_tdCur = -1;     /* decoded batch of the AddTri being called */

/* frame[0] = function index (replaced with target), frame[1] = return address, frame[2..] = args */
/* ---------------------------------------------------------------- font page and surface probe (HD fonts, debug only) */
#include "font_probe.inc"
#include "font_pages.inc"
#include "font_overhang.inc"   /* [FontFixes] MenuSpacing (experimental): menu-font letters keep the face's spacing */
#include "font_hd.inc"
#include "ui_font_spacing.inc"  /* [FontFixes] InterfaceSpacing (experimental): even gaps in the interface fonts */
#include "font_ellipsis.inc"    /* the ellipsis U+2026 in the redrawn interface fonts (in place of their unused currency sign) */
#include "text_font_spacing.inc" /* [FontFixes] NamesTooltipsSpacing (experimental): even gaps in the text fonts */
#include "eax_notice.inc"
#include "settings_menu.inc"   /* the in-game settings menu ([Interface] MenuKey, LAUNCHER_PLAN 12.5): EN_SLOT, g_enPix */
#include "brightness.inc"      /* [Display] Brightness: the F2/F3 keys with a band (EN_SLOT, the menu's slider art) */
#include "wide_hud_dll.inc"
#include "wide_menus_dll.inc"  /* [Interface] WideMenus */
#include "texture_log.inc"
#include "wide_hud_hd.inc"    /* [Textures] Hud: the extended bar in HD (needs texture_hd.inc) */
#include "texture_color.inc"  /* [Textures] FullColor */

void __cdecl hook_pre(DWORD* frame) {
    int idx = (int)frame[0];
    DWORD caller = frame[1];
    const DWORD* a = frame + 2;
    Stat* s;

    if (!g_inited) init();
    frame[0] = (DWORD)g_fn[idx];
    if (!g_cfgLog && !g_uiOn && !g_fpgK && !g_tlOn && !g_cfgDeviceLog && !g_cfgFullColor && idx != IDX_Detect &&
        !mt_active && !g_cfgSharpMovementTrail && !ch_active && !g_cfgSharpPlayer && !g_cfgSharpNPCs &&
        !te_active && !g_cfgTextureEdges) {
        if (idx == IDX_EndFrame && GetCurrentThreadId() == g_mainThread) ls_poll();
        return;
    }
    if (GetCurrentThreadId() != g_mainThread) return;   /* pass through untouched */
    if (idx == IDX_StartScene && g_lsIni[0]) { ch_scene(); mt_scene(); te_scene(); }
    if (mt_active && idx == IDX_CommitTri && caller == 0x42cb02) mt_commit(frame);
    if (ch_active && idx == IDX_CommitTriToOrderTable && caller == 0x553283) ch_commit(frame);
    if (idx == IDX_Detect && g_depth < MAXDEPTH) {      /* device_list.inc (always) and device_log.inc: Detect's results after the call */
        Frame* f = &g_stack[g_depth++];
        f->ret = caller; f->idx = idx; f->s = 0; f->td = -1;
        dv_begin(a);
        if (g_cfgDeviceLog) dl_begin(a);
        frame[1] = (DWORD)post_thunk;
        return;                                         /* Detect is a setup call: nothing else of ours applies */
    }
    fc_hook(idx, frame);                                /* FullColor: first, so every slot made from this description follows */
    if (g_fpgK) {                                       /* HD font pages: redraws of the previous upload, argument swaps */
        fpg_tick();
        if (idx == IDX_CreateTexture || idx == IDX_OverWriteTexture) fpg_hook(idx, frame);
    }
    wm_hook(idx, a);                                    /* widescreen menus: which screen is uploaded (the game's own pixels), texture of its own */
    tl_hook(idx, frame);                                /* HD textures phase 0: measuring and dump (font slots and 0xF0 left alone) */

    en_hook(idx, a, caller);                            /* EAX notice: texture of its own, state of the game's EAX */
    if (idx == IDX_EndFrame) { en_frame(); br_frame(); sm_frame(); }   /* the brightness band after the EAX message (ends it), the settings menu over both */
    wh_hook(idx, a);                                    /* widescreen bar: texture of its own */
    if (idx == IDX_EndFrame) { wh_frame(); wm_frame(); }
    process_pending();
    if (idx == IDX_Initialise && readable((const void*)a[0], 0x2C)) tbf_size(*(const DWORD*)(a[0] + 0x28));   /* text_buffer.inc: vertices per renderer buffer */
    if (idx == IDX_AddTri && (g_uiOn || g_cfgLog)) tbf_before(caller, a[0], a[1], a[2]);
    if (idx == IDX_AddTri && g_uiOn) mo_before(a[0], a[1]);   /* menu_orbs.inc: on a 4:3 menu the gameplay bar, before the gauge fills' slot is first used */   /* text_buffer.inc: flush the layout before the renderer draws a full buffer early */
    if (idx == IDX_DestroyAllTextures) g_barHave = 0;    /* remembered HUD material is gone */
    if (g_cfgLog) fp_probe(idx, a);
    if (g_cfgLog && idx == IDX_AddTri) tbx_trace(frame, caller, a);   /* text_box_log.inc: the scroll bar's sprites traced */
    if (idx == IDX_EndFrame) { g_endFrames++; ls_poll(); }   /* live_settings.inc: the ini checked once a second */
    if (g_cfgLog && idx == IDX_EndFrame) { tbx_frame(); tbx_bar_frame(); }   /* text_box_log.inc: one line per changed description box */
    if (g_cfgLog && idx == IDX_EndFrame) snd_watch();
    if (g_cfgLog && !g_tdLoaded) td_load(g_dir);
    g_tdCur = (g_cfgLog && idx == IDX_AddTri && caller == TEXT_CALLER) ? td_decode((const unsigned char*)frame[-9]) : -1;   /* frame[-9] = the game's edi = glyph batch */
    if (idx == IDX_StartScene && !g_uiOn && !g_cfgLog && ms_wanted() && !g_diDev && (g_endFrames % 30) == 0) di_try_hook();   /* mouse speed without the layout */
    if (g_uiOn || g_cfgLog) {
        if (idx == IDX_StartScene) ui_frame_start();
        else if (idx == IDX_RenderAllBuffers || idx == IDX_EndFrame || idx == IDX_EndScene) {
            int late = (idx == IDX_RenderAllBuffers && caller == HF_LATE_CALLER) || (idx == IDX_EndFrame && g_hfN);   /* hud_fade.inc: the pass after the world (EndFrame if it was not seen) */
            if (late) hf_late_begin();
            ui_flush();
            if (idx == IDX_RenderAllBuffers && caller == HF_PRE_CALLER && hf_pre_wanted()) {   /* hud_fade.inc: the depth pre-pass in a pass of its own */
                typedef void (__cdecl *PrePassFn)(void);
                ((PrePassFn)g_fn[IDX_RenderAllBuffers])();   /* whatever the game queued for this pass is drawn first */
                tbf_pass_end();
                hf_prepass();                                 /* drawn by the game's own call, after this hook */
            }
            if (late) hf_late_emit();           /* hud_fade.inc: the see-through HUD's copies, drawn in this pass */
            if (late && g_cfgLog && g_hfPct && !(g_hfLogged & (idx == IDX_EndFrame ? 2 : 1))) {
                g_hfLogged |= idx == IDX_EndFrame ? 2 : 1;
                LOG("hud fade: see-through HUD at %d%%, drawn again %s, %s\r\n", g_hfPct, idx == IDX_EndFrame ? "at EndFrame (the late pass was not seen)" : "in the late pass (RenderAllBuffers from 005EFB36)",
                    g_hfPre ? "overlapping layers blended once (depth pre-pass after RenderAllBuffers from 005EF44C)" : g_cfgHudFadeLayers ? "each layer on its own (no depth pre-pass this frame)" : "each layer on its own ([Debug] HudFadeLayers=0)");
            }
            /* Only at a real draw boundary, never during an early text flush.
             * Finish the other buckets before submitting the sharp pointer. */
            if (g_scHave) {
                typedef void (__cdecl *CursorPassFn)(void);
                ((CursorPassFn)g_fn[IDX_RenderAllBuffers])();
                tbf_pass_end();
                sc_emit();
            }
            tbf_pass_end();   /* text_buffer.inc: the renderer draws every buffer now */
            tb_pass_end();
            if (idx == IDX_EndFrame) ui_conv_end();
        }
    }
    if (idx == IDX_EndFrame) sm_end_frame();             /* settings_menu.inc: the game's buffers drawn, then the panel on top (at depth 0) */
    if (idx == IDX_EndScene) { ts_frame_end(); bx_frame_end(); sd_frame_end(); }   /* text_spacing.inc: this frame's glyph notes are gone (also with the layout off) */
    if (!g_cfgLog) {                                    /* release mode: only track AddTri buffers */
        if (g_uiOn && idx == IDX_AddTri && g_depth < MAXDEPTH) {
            Frame* f = &g_stack[g_depth++];
            f->ret = caller; f->idx = idx; f->s = 0; f->td = -1; f->parent = 0;
            f->sprite = caller == C_SPRITE && g_cfgDialogBoxes ? frame[-5] : 0;   /* saved EBX, see dialog_boxes.inc */
            f->args[0] = a[0]; f->args[1] = a[1]; f->args[2] = a[2]; f->args[3] = a[3];
            frame[1] = (DWORD)post_thunk;
        }
        return;
    }
    g_totalCalls[idx]++;

    /* frame capture: starts at the StartScene after F9, ends at EndScene */
    if (idx == IDX_StartScene) shot_frame();           /* the previous frame is on screen now */
    if (idx == IDX_StartScene && g_capReq) {
        g_capReq = 0;
        if (g_cfgCapture) { g_capturing = 1; g_ncap = 0; g_ntext = 0; g_capDropped = 0; wd_start(); }
        else shot_capture_done();                       /* FrameCapture=0: no capture; a screenshot is taken at the next frame */
    }
    if (idx == IDX_EndScene && g_capturing) { cap_call(caller, idx, a[0], a[1], a[2]); g_capturing = 0; wd_stop(); dump_capture(); shot_capture_done(); }
    if (g_capturing && (!g_post[idx] || vcount(idx, a) == 0)) cap_call(caller, idx, a[0], a[1], a[2]);
    if (g_capturing && (idx == IDX_AddTriToOrderTable || idx == IDX_CommitTriToOrderTable))
        wd_character(idx, caller, frame);

    if (g_firstCalls[idx] < 6 || idx == IDX_OpenMode || idx == IDX_SelectDevice || idx == IDX_Initialise || idx == IDX_CloseMode) {
        g_firstCalls[idx]++;
        LOG("call %-24s from %08X  args %08X %08X %08X %08X %08X %08X\r\n",
            g_names[idx], caller, a[0], a[1], a[2], a[3], a[4], a[5]);
        if (idx == IDX_OpenMode && readable((void*)a[0], 0x40)) {
            int b;
            LOG("     OpenMode struct:");
            for (b = 0; b < 0x40; b += 4) LOG(" %08X", *(DWORD*)(a[0] + b));
            LOG("\r\n");
            g_modesDumped = 0;
        }
        if (idx == IDX_Initialise) tb_init_args(a);
        flush();
    }

    s = stat_for(idx, caller);
    if (s) { if (!s->calls) { s->a0 = a[0]; s->a1 = a[1]; } s->calls++; }

    if (idx == IDX_FlipScene) { g_frames++; g_windowFrames++; }
    if (idx == IDX_FlipScene || idx == IDX_EndFrame || idx == IDX_EndScene || idx == IDX_StartFrame) {
        int down = (GetAsyncKeyState(0x78 /*F9*/) & 0x8000) != 0;
        if (down && !g_f9down) {
            dump_window("F9 pressed");
            g_marker++;
            LOG("\r\n######## MARKER %d (F9) ########\r\n", g_marker);
            flush();
            g_capReq = 1;
        } else if (GetTickCount() - g_windowStart > 30000) {
            dump_window("timer");
        }
        g_f9down = down;
        shot_poll();
    }

    if (g_post[idx] && g_depth < MAXDEPTH) {
        Frame* f = &g_stack[g_depth++];
        f->ret = caller; f->idx = idx; f->s = s; f->td = g_tdCur;
        f->parent = g_capturing && idx == IDX_AddTri && caller == 0x42c76b ? wd_parent(frame, 0x34, 0x42c730) : 0;
        f->sprite = idx == IDX_AddTri && caller == C_SPRITE && g_cfgDialogBoxes ? frame[-5] : 0;
        f->args[0] = a[0]; f->args[1] = a[1]; f->args[2] = a[2]; f->args[3] = a[3];
        frame[1] = (DWORD)post_thunk;
    }
}

DWORD __cdecl hook_post(DWORD retval) {
    Frame* f = &g_stack[--g_depth];
    if (f->idx == IDX_Detect) { if (g_cfgDeviceLog) dl_end(retval); dv_end(); }   /* device_log.inc, device_list.inc */
    if (g_capturing && f->idx == IDX_AddTriToOrderTable && f->ret == 0x552d40 &&
        f->args[0] == 2 && f->args[1] < 60 && wd_add[f->args[1]])
        wd_buffer[f->args[1]] = (const float*)retval;
    int n = vcount(f->idx, f->args);
    if (n > 0 && g_npend < MAXPEND) {
        g_pend[g_npend].v = (const float*)retval;
        g_pend[g_npend].n = n;
        g_pend[g_npend].s = f->s;
        g_pend[g_npend].caller = f->ret; g_pend[g_npend].idx = f->idx;
        g_pend[g_npend].a0 = f->args[0]; g_pend[g_npend].a1 = f->args[1]; g_pend[g_npend].a2 = f->args[2]; g_pend[g_npend].a3 = f->args[3];
        g_pend[g_npend].td = f->td;
        g_pend[g_npend].sprite = f->sprite;
        g_pend[g_npend].parent = g_cfgLog ? f->parent : 0;
        g_npend++;
    }
    return f->ret;
}

__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _common_stub\n"
    "_common_stub:\n"
    "  pushfd\n"
    "  pushad\n"
    "  lea eax, [esp+36]\n"
    "  push eax\n"
    "  call _hook_pre\n"
    "  add esp, 4\n"
    "  popad\n"
    "  popfd\n"
    "  ret\n"
    ".globl _post_thunk\n"
    "_post_thunk:\n"
    "  push 0\n"
    "  pushfd\n"
    "  pushad\n"
    "  push eax\n"
    "  call _hook_post\n"
    "  add esp, 4\n"
    "  mov [esp+36], eax\n"
    "  popad\n"
    "  popfd\n"
    "  ret\n"
    ".att_syntax prefix\n");

/* ---------------------------------------------------------------- entry */

BOOL WINAPI DllMain(HMODULE h, DWORD reason, void* r) {
    if (reason == 1) { g_self = h; g_windowStart = GetTickCount(); }
    /* FreeLibrary (r == NULL): the exe stays alive, so it must not keep
       calling into this DLL after it's unloaded. At process exit (r != NULL)
       nothing runs any more and memory may already be gone: leave it. */
    if (reason == 0) di_unhook();   /* the vtable lives in dinput.dll: never leave it pointing at this DLL */
    if (reason == 0 && r == 0) { mt_stop(); ch_stop(); te_stop_ex(0); wd_stop(); restore_widescreen(); af_restore(); vo_uninstall(); sub_uninstall(); tx_uninstall(); bh_uninstall(); br_unhook(); }
    if (reason == 0 && g_inited) tl_unload();       /* texture counts, classes and memory; closes the dump index */
    if (reason == 0) { if (g_inited && g_cfgLog) { fp_summary(); tb_summary(); dump_window("unload"); LOG("\r\nunloading\r\n"); flush(); if (g_log != (HANDLE)-1) { CloseHandle(g_log); g_log = (HANDLE)-1; } } }
    return 1;
}
