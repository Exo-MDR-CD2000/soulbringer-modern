/* Live settings (docs/LAUNCHER_PLAN.md section 12.3, phase M0; 2026-12-09, user's request):
 * SoulbringerModern.ini is read again while the game runs, and the settings the DLL checks every
 * frame take their new values at once, so they can be tried without restarting the game (from the
 * planned launcher, the planned in-game menu, or a text editor).
 *
 * Which settings are live: only those whose g_cfg variable is read per frame (or per glyph / per
 * quad) and needs nothing set up at start beyond what was set up, and (phase M1) the [Text] sizes,
 * through ls_text_hook. Everything else (the widescreen patch, Layout, fonts, textures, PathfindingFix, EaxNotice, Stock, the debug
 * switches) still applies at the next start; a change to them is reported as such.
 * Some live settings need a part that is only set up when it was on at start (the UI layout, the
 * description box hooks): ls_need() says whether it is there; if not, the change waits for the next
 * start too. Under [Debug] Stock=1 nothing is live (Stock gives the game as shipped).
 *
 * Plain C: the table, the parsing helpers and ls_apply are shared with tests/live/test_live_settings.c
 * (LS_TEST); ls_poll (the file check) is the DLL's. Needs from the includer: the g_cfg variables of
 * the table, g_cfgStock, ls_need() (defined after the includes it looks at), LOG, ftoa. */

#define LS_ANY   0   /* nothing else needed */
#define LS_UI    1   /* the UI layout runs in this process (g_uiOn: Layout or MaxAspect on at start) */
#define LS_WRAP  2   /* the description box's wrap hooks are in (DescriptionSpacing on at start) */
#define LS_LINES 3   /* the box's line hooks are in (DescriptionSpacing or DragScrollBar on at start) */
static int ls_need(int need);

typedef struct { const char* sec; const char* key; int def, lo, hi; int* var; int need; } LsInt;
static const LsInt ls_ints[] = {
    { "Interface", "CursorSize",           100, 50, 600, &g_cfgCursor,          LS_UI    },
    { "Interface", "CompassSize",          100, 50, 200, &g_cfgCompassSize,     LS_UI    },
    { "Interface", "MouseSpeed",           100, 10, 800, &g_cfgMouseSpeed,      LS_ANY   },
    { "Interface", "MouseSpeedFollowsScreen", 0, 0,   1, &g_cfgMouseFollow,     LS_ANY   },
    { "Interface", "CameraSpeed",     100, 10, 800, &g_cfgCameraSpeed,     LS_ANY   },
    { "Interface", "WideMenus",              1,  0,   1, &g_cfgWideMenus,       LS_UI    },
    { "Interface", "DragScrollBar",          1,  0,   1, &g_cfgDragScroll,      LS_LINES },
    { "Interface", "DragGrabMargin",         8,  0,  40, &g_cfgDragMargin,      LS_LINES },
    { "Interface", "ChoiceHighlight",        1,  0,   1, &g_cfgChoiceHighlight, LS_UI    },
    { "Interface", "HudOpacity",           100,  0, 100, &g_cfgHudOpacity,      LS_UI    },
    { "Interface", "HudFadeTime",          100, 25, 400, &g_cfgHudFadeTime,     LS_UI    },
    { "Display",   "Brightness",           100, 10, 300, &g_cfgBrightness,      LS_ANY   },
    { "FontFixes", "HideSpaceQuads",         1,  0,   1, &g_cfgHideSpaceQuads,  LS_UI    },
    { "FontFixes", "WideTextLines",          1,  0,   1, &g_cfgTextSpacing,     LS_UI    },
    { "FontFixes", "DescriptionSpacing",     1,  0,   1, &g_cfgDescSpacing,     LS_WRAP  },
    { "FontFixes", "JournalSpacing",         1,  0,   1, &g_cfgJournalSpacing,  LS_UI    },
    { "Fixes",     "HudOrbTops",             1,  0,   1, &g_cfgHudOrbTops,      LS_UI    },
    { "Fixes",     "HudTexels",              1,  0,   1, &g_cfgHudTexels,       LS_UI    },
    { "Fixes",     "MenuTexels",             1,  0,   1, &g_cfgMenuTexels,      LS_UI    },
    { "Fixes",     "MenuHudOrbs",            1,  0,   1, &g_cfgMenuHudOrbs,     LS_UI    },
    { "Fixes",     "MenuButtons",            1,  0,   1, &g_cfgMenuButtons,     LS_UI    },
    { "Fixes",     "ItemNumbers",            1,  0,   1, &g_cfgItemNumbers,     LS_UI    },
    { "Fixes",     "HudCompass",             0,  0,   1, &g_cfgHudCompass,      LS_UI    },
    { "Fixes",     "LongText",               1,  0,   1, &g_cfgTextBufferFlush, LS_UI    },
    { "Fixes",     "SharpMovementTrail",   0,  0,   1, &g_cfgSharpMovementTrail, LS_ANY },
    { "Fixes",     "TextureEdges",         0,  0,   1, &g_cfgTextureEdges,  LS_ANY   },
    { "Fixes",     "SharpPlayer",          0,  0,   1, &g_cfgSharpPlayer,   LS_ANY   },
    { "Fixes",     "SharpNPCs",            0,  0,   1, &g_cfgSharpNPCs,     LS_ANY   },
    { "Fixes",     "SharpCursor",          0,  0,   1, &g_cfgSharpCursor,   LS_UI    },
    { "Fixes",     "OptionsScreen",          0,  0,   1, &g_cfgOptionsScreen,   LS_UI    },
    { "Fixes",     "DialogBoxes",            1,  0,   1, &g_cfgDialogBoxes,     LS_UI    },
    { "Fixes",     "ScrollThumbOnTop",       1,  0,   1, &g_cfgThumbOnTop,      LS_UI    },
    { "Debug",     "HudMouse",               1,  0,   1, &g_cfgHudMouse,        LS_UI    },
};
#define LS_N ((int)(sizeof ls_ints / sizeof ls_ints[0]))

static int ls_eq(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
/* is [sec] key applied while the game runs (the settings menu's "next start" tag, LAUNCHER_PLAN
   12.10 C1)? Returns its need + 1 (ls_need() says whether that part is there), 0 = next start only.
   The [Text] sizes are live through ls_text_hook and are not asked here. */
static int ls_is_live(const char* sec, const char* key) {
    int i;
    if (!sec || !key) return 0;
    for (i = 0; i < LS_N; i++) if (ls_eq(ls_ints[i].sec, sec) && ls_eq(ls_ints[i].key, key)) return ls_ints[i].need + 1;
    if (ls_eq(sec, "Interface") && ls_eq(key, "Hud")) return LS_UI + 1;
#ifdef SBM_MAXASPECT
    if (ls_eq(sec, "Display") && ls_eq(key, "MaxAspect")) return LS_UI + 1;
#endif
    return 0;
}

/* [Interface] Hud: stretched / split / right / center / extended (= right + the native 16:9 bar) */
static void cfg_hud_parse(const char* t, int* hud, int* wide) {
    char c0 = (char)(t[0] | 0x20);                  /* lower case first letter */
    *wide = c0 == 'e';
    *hud = c0 == 'r' || c0 == 'e' ? 2 : c0 == 'c' ? 3 : (c0 == 's' && (t[1] | 0x20) == 't') ? 0 : 1;
}
/* [Display] MaxAspect: "0"/"off"/"none", "16:9", "21:9", "64/27", "2.39" ...; never below 4:3, 0 = no cap.
   Hidden since 2026-12-26 (user: the mod supports 4:3 and 16:9 by resolution; kept to revisit later):
   the ini key is read only in a build with -DSBM_MAXASPECT. The cap itself (ui_geom) stays and the
   replay harness still tests it by setting g_cfgMaxAspect directly. */
static __attribute__((unused)) float cfg_aspect_parse(const char* t) {
    float a = 0, b = 0, frac = 0, r; int i, part = 0;
    for (i = 0; t[i]; i++) {
        char ch = t[i];
        if (ch >= '0' && ch <= '9') {
            float* q = part ? &b : &a;
            if (frac > 0) { *q += (ch - '0') * frac; frac *= 0.1f; } else *q = *q * 10 + (ch - '0');
        } else if (ch == '.') frac = 0.1f;
        else if (ch == ':' || ch == '/' || ch == 'x' || ch == 'X') { part = 1; frac = 0; }
        else if (ch != ' ') break;
    }
    r = part ? (b > 0 ? a / b : 0) : a;
    if (r < 1.3333f) r = r > 0 ? 1.3333334f : 0;
    return r;
}

/* the ini as the reader sees it: the DLL passes GetPrivateProfile*A on the file, the test an array */
typedef int  (*LsReadInt)(const char* sec, const char* key, int def);
typedef void (*LsReadStr)(const char* sec, const char* key, const char* def, char* out, int cap);
/* [Text] sizes (phase M1, LAUNCHER_PLAN 12.4): the DLL's tx_live (soulbringer_modern.c) re-reads them and
   scales the loaded fonts again; returns the sizes applied now and adds the waiting ones to g_lsLater */
static int (*ls_text_hook)(LsReadInt ri, LsReadStr rs);

static int ls_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static int g_lsLater;   /* changes seen in the last ls_apply that wait for the next start (live settings whose part is missing) */

/* Reads every live setting again; the ones that changed and whose part is there take their new
   value. Returns how many changed now; g_lsLater counts the ones left for the next start. */
static int ls_apply(LsReadInt ri, LsReadStr rs) {
    char t[64];
    int i, n = 0, hud, wide;
#ifdef SBM_MAXASPECT
    char fa[16], fb[16];
    volatile float asp;   /* stored, not kept in an x87 register: else 16:10 never compared equal (session 13004: "1.600 -> 1.600" every reload) */
#endif
    g_lsLater = 0;
    if (g_cfgStock) return 0;
    if (ls_text_hook) n += ls_text_hook(ri, rs);
    for (i = 0; i < LS_N; i++) {
        const LsInt* s = &ls_ints[i];
        int v = ls_clamp(ri(s->sec, s->key, s->def), s->lo, s->hi);
        if (v == *s->var) continue;
        if (!ls_need(s->need)) { g_lsLater++; LOG("settings: [%s] %s=%d applies at the next start (%s)\r\n", s->sec, s->key, v,
            s->need == LS_UI ? "the layout was off at start" : "the description box hooks were not installed at start"); continue; }
        LOG("settings: [%s] %s %d -> %d (live)\r\n", s->sec, s->key, *s->var, v);
        *s->var = v; n++;
    }
    rs("Interface", "Hud", "extended", t, sizeof t);
    cfg_hud_parse(t, &hud, &wide);
    if (hud != g_cfgHud || wide != g_cfgWideBar) {
        if (!ls_need(LS_UI)) { g_lsLater++; LOG("settings: [Interface] Hud=%s applies at the next start (the layout was off at start)\r\n", t); }
        else { LOG("settings: [Interface] Hud -> %s (live)\r\n", t); g_cfgHud = hud; g_cfgWideBar = wide; n++; }
    }
#ifdef SBM_MAXASPECT
    rs("Display", "MaxAspect", "0", t, sizeof t);
    asp = cfg_aspect_parse(t);
    if (asp != g_cfgMaxAspect) {
        if (!ls_need(LS_UI)) { g_lsLater++; LOG("settings: [Display] MaxAspect=%s applies at the next start (the layout was off at start)\r\n", t); }
        else { LOG("settings: [Display] MaxAspect %s -> %s (live)\r\n", ftoa(g_cfgMaxAspect, fa), ftoa(asp, fb)); g_cfgMaxAspect = asp; n++; }
    }
#endif
    return n;
}

#ifndef LS_TEST
/* ---- DLL: watch the file (once a second, at EndFrame on the game's thread) ---- */
__declspec(dllimport) HANDLE WINAPI FindFirstFileA(const char*, void*);
__declspec(dllimport) BOOL   WINAPI FindClose(HANDLE);
typedef struct { DWORD attr; FILETIME_ c, a, w; DWORD sizeHi, sizeLo, r0, r1; char name[260], alt[14]; } LsFind;
static char  g_lsIni[700];       /* the ini init() read; empty = not watched (not the game) */
static DWORD g_lsTick, g_lsW0, g_lsW1, g_lsSize;
static int   g_lsHave, g_lsReloads;
static int ls_ri(const char* sec, const char* key, int def) { return (int)GetPrivateProfileIntA(sec, key, def, g_lsIni); }
static void ls_rs(const char* sec, const char* key, const char* def, char* out, int cap) { GetPrivateProfileStringA(sec, key, def, out, (DWORD)cap, g_lsIni); }
static int ls_stat(DWORD* w0, DWORD* w1, DWORD* size) {
    LsFind f; HANDLE h = FindFirstFileA(g_lsIni, &f);
    if (h == (HANDLE)-1) return 0;
    FindClose(h);
    *w0 = f.w.lo; *w1 = f.w.hi; *size = f.sizeLo;
    return 1;
}
static void ls_watch(const char* ini) {   /* from init(), in the game only */
    int i = 0;
    while (ini[i] && i < (int)sizeof g_lsIni - 1) { g_lsIni[i] = ini[i]; i++; }
    g_lsIni[i] = 0;
    g_lsHave = ls_stat(&g_lsW0, &g_lsW1, &g_lsSize);
    g_lsTick = GetTickCount();
}
static void ls_reload(void);
static void ls_poll(void) {
    DWORD now = GetTickCount(), w0, w1, size;
    if (!g_lsIni[0] || now - g_lsTick < 1000) return;
    g_lsTick = now;
    if (!ls_stat(&w0, &w1, &size)) return;                    /* being replaced by an editor: next second */
    if (g_lsHave && w0 == g_lsW0 && w1 == g_lsW1 && size == g_lsSize) return;
    g_lsW0 = w0; g_lsW1 = w1; g_lsSize = size; g_lsHave = 1;
    ls_reload();
}
/* the settings menu wrote the file: apply now, and take its new time and size so ls_poll does not again */
static void ls_now(void) {
    if (!g_lsIni[0]) return;
    g_lsHave = ls_stat(&g_lsW0, &g_lsW1, &g_lsSize);
    g_lsTick = GetTickCount();
    ls_reload();
}
static void ls_reload(void) {
    int n = ls_apply(ls_ri, ls_rs);
    g_lsReloads++;
    if (g_cfgStock) LOG("settings: SoulbringerModern.ini changed; [Debug] Stock=1 at start: nothing applied live (restart)\r\n");
    else LOG("settings: SoulbringerModern.ini changed (reload %d): %d setting(s) applied now, %d at the next start; other settings (fonts, textures, display) apply at the next start\r\n", g_lsReloads, n, g_lsLater);
    flush();
}
#endif
