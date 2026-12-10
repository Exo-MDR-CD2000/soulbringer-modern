/* settings_menu.inc - the in-game settings menu (docs/LAUNCHER_PLAN.md section 12.5, phase M2;
 * 2026-12-09, user: F10, the text sizes first; first look a plain dark panel, then (same day, user:
 * "style it like the game") the game-styled panel of the mockup).
 *
 * [Interface] MenuKey (default F10, 0 = off; off under [Debug] Stock) opens and closes a panel
 * over the game. Its pages (categories) come from one table, sm_pages (LAUNCHER_PLAN 12.10, phase
 * M2c step C0, 2026-12-10: modular, no hard-coded tabs): each page a name and its rows (ini section,
 * key, label, range, default, step, unit); the "Text" page's rows are the [Text] sizes (ts_key,
 * font_places.inc). The pages sit in a sliding tab strip (at most SM_TABS_SHOWN in view, Q / E
 * prompts at its ends when more lie that way, a dot per page under it). Rows (step C1, 2026-12-10):
 * headings, sliders, switches (Off | On) and choices (◀ value ▶); a row whose key the DLL does not
 * apply while the game runs (live_settings.inc ls_is_live) is saved at once and tagged "next start".
 * Pages: Interface, Text, Font fixes, Fixes. Keys while it is open:
 *   Q / E, PageUp / PageDown, Ctrl+(Shift+)Tab   previous / next page
 *   Up / Down          select a row (headings skipped)
 *   Left / Right       slider: one step down / up (the row's step, Shift: 1; a size that "follows"
 *                      starts at the size it follows); switch: Off / On; choice: previous / next
 *                      option (wraps); switches and choices take presses only, no repeat
 *   Enter              switch: toggle; choice: next option
 *   Delete             a text size back to "follows" (0: the size of its category, then Size)
 *   Backspace          undo every change since the menu opened (on every page)
 *   F10 / Escape       close
 * Every change is written to SoulbringerModern.ini at once (WritePrivateProfileStringA: only that
 * line changes, comments stay) and applied through the live settings (ls_now -> tx_live), so the
 * text behind the panel changes while it is open. While open (and until the keys that closed it
 * are let go) the game gets no keyboard and no mouse buttons (dinput_mouse.inc); the game keeps
 * running (it is not paused). The menu key itself is always hidden from the game.
 *
 * Look: the frame is the quit box's brass pipes (the player's data\qu.b16), the sliders the options
 * screen's caps and rails (data\optblu.b16), read from the game folder at the first opening (no game
 * art ships); the text Soulbringer Uncial (labels, title) and Soulbringer Text (numbers, keys), the
 * mod's bundled faces. Nothing of its own is allocated: everything lives in the EAX message's texture
 * slot EN_SLOT and its buffer g_enPix (1024 x 1024 A8R8G8B8; the message uses rows 0-95):
 *   rows 128-233   the art: qu.b16 texels 0-127 x 0-105 at x 0; optblu.b16 texels 98-255 x 20-57 at
 *                  x 128; a white block at x 300 (solid fills)
 *   rows 240-1023  text strips, rendered at screen size (sharp) and packed in shelves
 * The panel is put together every frame from quads (frame pieces scaled like the game's own art,
 * strips 1:1) in the text bucket at EndFrame, laid out on a 4K design (SM_* below) scaled with the
 * screen height. The renderer doubles vertex colours: 0x80 = the texture's own colour (sm_col).
 *
 * The first part (sm_*) is plain C, shared with tests/menu/test_settings_menu.c (SM_TEST). */

#define SM_MIN   50              /* text sizes, as ts_clamp */
#define SM_MAX   600
#define SM_REPEAT_MS 400         /* held arrow keys: first repeat after 0.4 s ... */
#define SM_RATE_MS   60          /* ... then every 60 ms */
/* the atlas in the slot (texels) */
#define SM_SIDE    1024
#define SM_ART_Y   128           /* qu.b16 0-127 x 0-105 at (0, SM_ART_Y) */
#define SM_QU_W    128
#define SM_QU_H    106
#define SM_SL_X    128           /* optblu.b16 98-255 x 20-57 at (SM_SL_X, SM_ART_Y) */
#define SM_SL_SX   98
#define SM_SL_SY   20
#define SM_SL_W    158
#define SM_SL_H    38
#define SM_WHITE_X 300           /* 8 x 8 white block at (SM_WHITE_X, SM_ART_Y) */
#define SM_TXT_Y   240           /* text strips from here down */
/* the layout at 2160 lines (scaled with the screen height) */
#define SM_PW      1560          /* panel width */
#define SM_RH      74            /* row height */
#define SM_TOP     250           /* first row */
#define SM_BOT     200           /* below the last row */
#define SM_FS      3.0f          /* frame art: screen pixels per texel */
#define SM_SS      1.55f         /* slider art */
#define SM_SX0     760           /* the controls' column (slider span, choice box, switch); C1 test 2026-12-10: */
#define SM_SX1     1160          /* at 640 long labels ran under the switches (session 13004) */
#define SM_LGAP    24            /* at least this between a label's end and the controls */

/* the size a row stands for: its own value if set, else its parent's, ...; 100 if none (ts_pct) */
static int sm_eff(const int* val, const signed char* par, int i) {
    for (; i >= 0; i = par[i]) if (val[i] > 0) return val[i] < SM_MIN ? SM_MIN : val[i] > SM_MAX ? SM_MAX : val[i];
    return 100;
}
/* depth of row i in the tree (0 = Size) */
static int sm_depth(const signed char* par, int i) {
    int d = 0;
    for (i = par[i]; i >= 0 && d < 8; i = par[i]) d++;
    return d;
}
/* a key: fires when pressed, then after SM_REPEAT_MS every SM_RATE_MS while held. k[0] = down,
   k[1] = tick of the next repeat. Returns 1 when it fires. */
static int sm_key(DWORD* k, int down, DWORD now) {
    if (!down) { k[0] = 0; return 0; }
    if (!k[0]) { k[0] = 1; k[1] = now + SM_REPEAT_MS; return 1; }
    if ((long)(now - k[1]) >= 0) { k[1] = now + SM_RATE_MS; return 1; }
    return 0;
}
/* a settings key as a label: "MainMenu" -> "Main menu", "HudLabels" -> "HUD labels" */
static void sm_pretty(const char* k, char* out, int n) {
    int i, o = 0;
    for (i = 0; k[i] && o < n - 2; i++) {
        char c = k[i];
        if (i && c >= 'A' && c <= 'Z' && k[i - 1] >= 'a' && k[i - 1] <= 'z') { out[o++] = ' '; c = (char)(c + 32); }
        out[o++] = c;
    }
    out[o] = 0;
    if (out[0] == 'H' && out[1] == 'u' && out[2] == 'd' && (out[3] == ' ' || !out[3])) { out[1] = 'U'; out[2] = 'D'; }
}
/* shelf packing of w x h strips into the atlas below SM_TXT_Y; p[0] x, p[1] y, p[2] shelf height */
static int sm_pack(int* p, int w, int h, int* x, int* y) {
    if (w > SM_SIDE || h > SM_SIDE - SM_TXT_Y) return 0;
    if (p[0] + w > SM_SIDE) { p[0] = 0; p[1] += p[2] + 2; p[2] = 0; }
    if (p[1] + h > SM_SIDE) return 0;
    *x = p[0]; *y = p[1];
    p[0] += w + 2; if (h > p[2]) p[2] = h;
    return 1;
}
/* the renderer doubles vertex colours: a colour as it should look -> the vertex colour */
static DWORD sm_col(int a, DWORD rgb) {
    return ((DWORD)a << 24) | ((rgb >> 1) & 0x7F7F7Fu);
}
/* a step of d from v within lo..hi; v 0 = follows (text sizes): start from eff */
static int sm_stepr(int v, int eff, int d, int lo, int hi) {
    int n = (v > 0 ? v : eff) + d;
    return n < lo ? lo : n > hi ? hi : n;
}
/* where a slider's knob is: x from the value (lo..hi) in the span x0..x1 (caps cw, knob kw wide) */
static float sm_knob_xr(int v, int lo, int hi, float x0, float x1, float cw, float kw) {
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return x0 + cw + (v - lo) * (x1 - x0 - 2 * cw - kw) / (float)(hi > lo ? hi - lo : 1);
}
/* a label's size: the largest em from want down to lo (steps of 2) whose width (wf(em), in layout
   pixels) fits room; lo if none does (C1, 2026-12-10: a long label never runs under the controls) */
static int sm_fit_em(int want, int lo, float room, float (*wf)(int em, void* ctx), void* ctx) {
    int em;
    for (em = want; em > lo; em -= 2) if (wf(em, ctx) <= room) return em;
    return lo;
}
/* the sliding tab strip: the first page in view, so that page act shows (n pages, shown in view) */
static int sm_tab_win(int act, int win, int n, int shown) {
    if (shown > n) shown = n;
    if (act < win) win = act;
    if (act >= win + shown) win = act - shown + 1;
    if (win > n - shown) win = n - shown;
    return win < 0 ? 0 : win;
}

/* choice rows' option lists: "value=Shown|value=Shown|value" ('=' and the name may be left out: the
   value is shown). Option i: its value and shown name; 0 when there is no option i. */
static int sm_opt(const char* o, int i, char* val, int vn, char* disp, int dn) {
    const char* s;
    int v = 0, d = 0;
    if (!o) return 0;
    for (; i > 0 && *o; o++) if (*o == '|') i--;
    if (i > 0 || !*o) return 0;
    for (s = o; *o && *o != '|' && *o != '='; o++) if (v < vn - 1) val[v++] = *o;
    val[v] = 0;
    if (*o == '=') s = o + 1;                        /* the shown name follows '=' */
    for (; *s && *s != '|' && (*s != '=' || s > o); s++) if (d < dn - 1) disp[d++] = *s;
    disp[d] = 0;
    return 1;
}
static int sm_opt_count(const char* o) {
    int n = 1;
    if (!o || !*o) return 0;
    for (; *o; o++) if (*o == '|') n++;
    return n;
}
/* the option whose value is s (case and spaces around it ignored); -1 none */
static int sm_opt_find(const char* o, const char* s) {
    char v[24], d[40]; int i, a, b, k;
    for (a = 0; s[a] == ' '; a++) ;
    for (b = a; s[b]; b++) ;
    while (b > a && s[b - 1] == ' ') b--;
    for (i = 0; sm_opt(o, i, v, sizeof v, d, sizeof d); i++) {
        for (k = 0; a + k < b && v[k] && ((s[a + k] | 0x20) == (v[k] | 0x20)); k++) ;
        if (a + k == b && !v[k]) return i;
    }
    return -1;
}
/* the next row Up / Down lands on: headings are skipped (kind 'h'); wraps around */
static int sm_next_sel(const char* kind, int n, int sel, int dir) {
    int k;
    for (k = 0; k < n; k++) {
        sel = (sel + dir + n) % n;
        if (kind[sel] != 'h') return sel;
    }
    return sel;
}

/* ---- the pages (LAUNCHER_PLAN 12.10). A new page or setting is an entry here; the strip, keys,
   saving and drawing work from the table. Kinds (12.10, step C1): 'h' a heading, 's' a slider
   (lo..hi, step, unit '%' / 'p' px / 's' seconds), 'w' a switch (0 / 1), 'c' a choice (opts; def =
   the default's index). Whether a row applies live or at the next start is not in the table: it
   comes from live_settings.inc (ls_is_live), so the two can never disagree. */
typedef struct { const char* section; const char* key; const char* label; char kind; short lo, hi, def, step; char unit; const char* opts; } SmRowDef;
typedef struct { const char* name; const SmRowDef* rows; int n; } SmPage;      /* rows 0: the [Text] sizes */
#define SM_HEAD(l)                         { 0, 0, l, 'h', 0, 0, 0, 0, 0, 0 }
#define SM_SL(sec, key, l, lo, hi, def, step, unit) { sec, key, l, 's', lo, hi, def, step, unit, 0 }
#define SM_SW(sec, key, l, def)            { sec, key, l, 'w', 0, 1, def, 1, 0, 0 }
#define SM_CH(sec, key, l, def, opts)      { sec, key, l, 'c', 0, 0, def, 1, 0, opts }
static const SmRowDef sm_rows_interface[] = {
    SM_HEAD("Screens"),
    SM_SW("Interface", "Layout",         "Menus at 4:3", 1),
    SM_CH("Interface", "Hud",            "HUD layout", 2, "split=Split|right=Right|extended=Extended|center=Center|stretched=Stretched"),
    SM_CH("Display",   "MaxAspect",      "Widest shape", 0, "0=No limit|16:9|16:10|21:9|32:9"),
    SM_HEAD("Mouse"),
    SM_SL("Interface", "CursorSize",     "Cursor size", 50, 600, 100, 10, '%'),
    SM_SW("Interface", "DragScrollBar",  "Drag scroll bars", 1),
    SM_SL("Interface", "DragGrabMargin", "Grab margin",  0,  40,   8,  2, 'p'),
    SM_HEAD("Settings menu"),
    SM_CH("Interface", "MenuKey",        "Menu key", 10, "0=Off|F1|F2|F3|F4|F5|F6|F7|F8|F9|F10|F11|F12"),
};
static const SmRowDef sm_rows_fontfixes[] = {
    SM_HEAD("All fonts"),
    SM_SW("FontFixes", "WideTextLines",        "Wide text lines", 1),
    SM_SW("FontFixes", "DescriptionSpacing",   "Description spacing", 1),
    SM_SW("FontFixes", "EvenLetterHeights",    "Even letter heights", 1),
    SM_SW("FontFixes", "HideSpaceQuads",       "Hide space lines", 1),
    SM_HEAD("Menu font"),
    SM_SW("FontFixes", "MenuQTail",            "Q tail", 1),
    SM_SW("FontFixes", "MenuSpacing",          "Menu spacing", 1),
    SM_HEAD("Interface font"),
    SM_SW("FontFixes", "InterfaceSpacing",     "Interface spacing", 1),
    SM_HEAD("Names and tooltips"),
    SM_SW("FontFixes", "NamesTooltipsSpacing", "Names spacing", 1),
};
static const SmRowDef sm_rows_fixes[] = {
    SM_HEAD("Game"),
    SM_SW("Fixes", "PathfindingFix",   "Pathfinding fix", 1),
    SM_SW("Fixes", "LongText",         "Long text", 1),
    SM_SW("Fixes", "ScrollThumbOnTop", "Scroll thumb on top", 1),
    SM_HEAD("HUD"),
    SM_SW("Fixes", "HudOrbTops",       "Sharp orb tops", 1),
    SM_SW("Fixes", "HudTexels",        "HUD pixels lined up", 1),
    SM_SW("Fixes", "MenuHudOrbs",      "Sharp menu orbs", 1),
    SM_SW("Fixes", "HudCompass",       "Sharp compass", 0),
    SM_SW("Fixes", "DialogBoxes",      "Sharp dialog boxes", 0),
};
#define SM_PAGE(name, rows) { name, rows, (int)(sizeof rows / sizeof rows[0]) }
static const SmPage sm_pages[] = {
    SM_PAGE("Interface", sm_rows_interface),
    { "Text", 0, 0 },
    SM_PAGE("Font fixes", sm_rows_fontfixes),
    SM_PAGE("Fixes", sm_rows_fixes),
};
#define SM_NPAGES     ((int)(sizeof sm_pages / sizeof sm_pages[0]))
#define SM_TABS_SHOWN 5          /* tabs in view at most */
#define SM_ROWS       32         /* rows on a page at most */

#ifndef SM_TEST
/* ---------------------------------------------------------------- in the game */
__declspec(dllimport) BOOL  WINAPI WritePrivateProfileStringA(const char*, const char*, const char*, const char*);
__declspec(dllimport) void* WINAPI GetForegroundWindow(void);
__declspec(dllimport) DWORD WINAPI GetWindowThreadProcessId(void*, DWORD*);
static int   g_smOpen, g_smSel, g_smRendered, g_smUploaded, g_smSaved;   /* g_smBlock: dinput_mouse.inc */
static int   g_smPage = 1, g_smWin, g_smSelP[SM_NPAGES];   /* open page (first time: Text), first tab in view, each page's row */
/* the open page's rows (sm_load_page) */
static int   g_smN, g_smVal[SM_ROWS], g_smLo[SM_ROWS], g_smHi[SM_ROWS], g_smDef[SM_ROWS], g_smStep[SM_ROWS];
static signed char g_smPar[SM_ROWS];
static char  g_smUnit[SM_ROWS], g_smFollow[SM_ROWS];       /* g_smFollow: a text size (0 = follows its parent) */
static char  g_smKind[SM_ROWS], g_smNext[SM_ROWS];         /* kind ('h' 's' 'w' 'c'); applies at the next start only */
static char  g_smRaw[SM_ROWS][16];                         /* a choice's ini text when it is none of its options (g_smVal -1) */
static const char* g_smSec[SM_ROWS];
static const char* g_smKey[SM_ROWS];
static const char* g_smLab[SM_ROWS];                       /* 0: the key made readable (sm_pretty) */
static const char* g_smOpts[SM_ROWS];
/* undo: each key's text in the ini before its first change since the menu opened, on any page */
typedef struct { const char* sec; const char* key; char old[16]; } SmUndo;
#define SM_UNDO 64
static SmUndo g_smUndo[SM_UNDO];
static int   g_smNUndo;
static DWORD g_smKeys[11][2];    /* up, down, left, right, delete, backspace, menu key, escape, previous page, next page, enter */
static int   g_smWasDown;        /* the menu key / Escape held at the last frame */
static int   g_smArt;            /* 0 not read, 1 the game's pages copied in, -1 missing (plain panel) */
static int   g_smScrH;           /* screen height the strips were rendered for */
static float g_smR = 1.0f;       /* strips rendered at r x their screen size (r < 1 only when they do not fit) */
typedef struct { short x, y, w, h; } SmStrip;
#define SM_HELP 7
static SmStrip g_smTab[SM_NPAGES], g_smQ, g_smE, g_smLabel[SM_ROWS], g_smValue[SM_ROWS], g_smFollows, g_smHelp[SM_HELP];
static SmStrip g_smOff, g_smOn, g_smNextS;                 /* a switch's halves; the "next start" tag */

/* DirectInput scan code of an F key (VK_F1 0x70 ...), for hiding it from the game's keyboard */
static int sm_dik(int vk) {
    if (vk >= 0x70 && vk <= 0x79) return 0x3B + (vk - 0x70);   /* F1-F10 */
    if (vk == 0x7A) return 0x57;                                /* F11 */
    if (vk == 0x7B) return 0x58;                                /* F12 */
    return -1;
}
static int sm_down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static int sm_foreground(void) {
    DWORD pid = 0; void* w = GetForegroundWindow();
    if (!w) return 0;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

/* rows y0..y0+h-1, columns x0..x0+w-1 of a game page <game>\data\<name> into the atlas at (ax, ay);
   read a row at a time (nothing allocated); colour-keyed texels (alpha bit 0) transparent black */
static int sm_read_art(const char* name, int x0, int y0, int w, int h, int ax, int ay) {
    char path[700]; unsigned short row[256]; HANDLE f; DWORD got; int y, x, ok = 1;
    wsprintfA(path, "%sdata\\%s", g_dir, name);
    f = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (f == (HANDLE)-1) { LOG("settings menu: %s not found - plain panel\r\n", path); return 0; }
    for (y = 0; y < y0 + h && ok; y++) {
        ok = ReadFile(f, row, 512, &got, 0) && got == 512;
        if (!ok || y < y0) continue;
        for (x = 0; x < w; x++) {
            unsigned v = row[x0 + x];
            DWORD r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31;
            g_enPix[(ay + y - y0) * SM_SIDE + ax + x] = (v & 0x8000) ? 0xFF000000u | ((r * 255 / 31) << 16) | ((g * 255 / 31) << 8) | (b * 255 / 31) : 0;
        }
    }
    CloseHandle(f);
    if (!ok) LOG("settings menu: %s is not a 256 x 256 16-bit page - plain panel\r\n", path);
    return ok;
}
static void sm_load_art(void) {
    int x, y;
    for (y = SM_ART_Y; y < SM_TXT_Y; y++) for (x = 0; x < SM_SIDE; x++) g_enPix[y * SM_SIDE + x] = 0;
    for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) g_enPix[(SM_ART_Y + y) * SM_SIDE + SM_WHITE_X + x] = 0xFFFFFFFFu;
    g_smArt = sm_read_art("qu.b16", 0, 0, SM_QU_W, SM_QU_H, 0, SM_ART_Y) &&
              sm_read_art("optblu.b16", SM_SL_SX, SM_SL_SY, SM_SL_W, SM_SL_H, SM_SL_X, SM_ART_Y) ? 1 : -1;
    LOG("settings menu: %s\r\n", g_smArt > 0 ? "frame and sliders from the game's qu.b16 and optblu.b16" : "plain panel (game pages missing)");
}

/* glyph coverage composited over the atlas: colour rgb, at most amax (0-255), clipped to the strip */
static void sm_put(int x0, int y0, const unsigned char* cov, int cw, int ch, DWORD rgb, int amax, int cx0, int cy0, int cx1, int cy1) {
    int x, y;
    for (y = 0; y < ch; y++)
        for (x = 0; x < cw; x++) {
            int X = x0 + x, Y = y0 + y, sa = cov[y * cw + x] * amax / 255, da, oa, k;
            DWORD d, o = 0;
            if (!sa || X < cx0 || Y < cy0 || X >= cx1 || Y >= cy1) continue;
            d = g_enPix[Y * SM_SIDE + X]; da = (int)(d >> 24);
            oa = sa + da * (255 - sa) / 255;
            for (k = 0; k < 24; k += 8) {
                int s = (int)((rgb >> k) & 0xFF), t = (int)((d >> k) & 0xFF);
                o |= (DWORD)((s * sa + t * da * (255 - sa) / 255) / (oa ? oa : 1)) << k;
            }
            g_enPix[Y * SM_SIDE + X] = ((DWORD)oa << 24) | o;
        }
}
/* one strip of text (white with a dark shadow; tinted by the vertex colour) packed into the atlas */
static int sm_strip(FrCtx* c, int em, const char* s, int* pk, SmStrip* st) {
    static unsigned char cov[FPG_MAXW * FPG_MAXW];
    int i, w = 0, h = em * 3 / 2, base = em * 11 / 10, d = em / 16 + 1, x, y, pen;
    st->w = 0; st->h = 0;
    if (!s[0]) return 1;
    for (i = 0; s[i]; i++) { FpgMet m; if (fr_met(c, em, (unsigned char)s[i], &m)) w += m.adv; }
    w += d + 2;
    if (!sm_pack(pk, w, h + d, &x, &y)) return 0;
    st->x = (short)x; st->y = (short)y; st->w = (short)w; st->h = (short)(h + d);
    for (pen = 1, i = 0; s[i]; i++) {
        FpgMet m; int cw, ch, top;
        if (!fr_met(c, em, (unsigned char)s[i], &m)) continue;
        if (s[i] != ' ' && fr_glyph(c, (unsigned char)s[i], cov, &cw, &ch, &top)) {
            sm_put(x + pen + m.ox + d, y + base - top + d, cov, cw, ch, 0x000000u, 220, x, y, x + w, y + h + d);
            sm_put(x + pen + m.ox, y + base - top, cov, cw, ch, 0xFFFFFFu, 255, x, y, x + w, y + h + d);
        }
        pen += m.adv;
    }
    return 1;
}

/* a strip's width in layout pixels at em (screen pixels; s = screen pixels per layout pixel), as sm_strip makes it */
typedef struct { FrCtx* c; const char* s; float sc; } SmWCtx;
static float sm_strip_w(int em, void* p) {
    SmWCtx* x = (SmWCtx*)p; int i, w = 0;
    for (i = 0; x->s[i]; i++) { FpgMet m; if (fr_met(x->c, em, (unsigned char)x->s[i], &m)) w += m.adv; }
    return (w + em / 16 + 3) / x->sc;
}
static const char* const sm_uncial_fb[2] = { "Palatino Linotype", "Book Antiqua" };
static const char* const sm_text_fb[2] = { "Constantia", "Georgia" };
/* where a row's label starts (layout pixels): headings at 110, rows indented by their depth */
static float sm_label_x(int i) {
    return g_smKind[i] == 'h' ? 110.0f : 110.0f + (g_smFollow[i] ? 46 * sm_depth(g_smPar, i) : 46);
}
/* the value a row shows: a text size its own or what it follows, anything else its value in range */
static int sm_row_eff(int i) {
    if (g_smFollow[i]) return sm_eff(g_smVal, g_smPar, i);
    return g_smVal[i] < g_smLo[i] ? g_smLo[i] : g_smVal[i] > g_smHi[i] ? g_smHi[i] : g_smVal[i];
}
/* every text strip into the atlas at the screen's size (r < 1 if they would not fit) */
static __attribute__((noinline)) int sm_render(void) {
    char up[700], tp[700], t[64], k5[32], key[8];
    FrCtx cu, ct; int au, at, i, y, x, ok = 0, pk[3];
    float s;
    if (!fr_load()) return 0;
    if (!g_smArt) sm_load_art();
    wsprintfA(up, "%sSoulbringerModern\\fonts\\SoulbringerUncial-Regular.ttf", g_dir);
    wsprintfA(tp, "%s%s", g_dir, FR_MGRN_FILE);
    au = fr_AddFontResourceExA(up, 0x10 /*FR_PRIVATE*/, 0);
    at = fr_AddFontResourceExA(tp, 0x10, 0);
    fr_open_face(&cu, "Soulbringer Uncial", 400, sm_uncial_fb, 2);
    fr_open_face(&ct, FR_MGRN_FACE, 400, sm_text_fb, 2);
    g_smScrH = *EXE_SCREEN_H > 0 ? *EXE_SCREEN_H : 2160;
    wsprintfA(key, "F%d", g_cfgMenuKey - 0x6F);
    wsprintfA(k5, "%s / Esc  close", key);
    for (g_smR = 1.0f; g_smR > 0.3f; g_smR -= 0.1f) {
        s = g_smScrH / 2160.0f * g_smR;
        for (y = SM_TXT_Y; y < SM_SIDE; y++) for (x = 0; x < SM_SIDE; x++) g_enPix[y * SM_SIDE + x] = 0;
        pk[0] = 0; pk[1] = SM_TXT_Y; pk[2] = 0;
        ok = cu.dc && ct.dc && sm_strip(&ct, (int)(30 * s + 0.5f), "follows", pk, &g_smFollows) &&
             sm_strip(&ct, (int)(34 * s + 0.5f), "Q", pk, &g_smQ) && sm_strip(&ct, (int)(34 * s + 0.5f), "E", pk, &g_smE) &&
             sm_strip(&ct, (int)(34 * s + 0.5f), "Off", pk, &g_smOff) && sm_strip(&ct, (int)(34 * s + 0.5f), "On", pk, &g_smOn) &&
             sm_strip(&ct, (int)(30 * s + 0.5f), "next start", pk, &g_smNextS);
        for (i = 0; ok && i < SM_NPAGES; i++) ok = sm_strip(&cu, (int)((i == g_smPage ? 42 : 38) * s + 0.5f), sm_pages[i].name, pk, &g_smTab[i]);
        for (i = 0; ok && i < g_smN; i++) {
            char kd = g_smKind[i];
            if (g_smLab[i]) { int k; for (k = 0; g_smLab[i][k] && k < (int)sizeof t - 1; k++) t[k] = g_smLab[i][k]; t[k] = 0; }
            else sm_pretty(g_smKey[i], t, sizeof t);
            {
                int want = (int)((kd == 'h' ? 46 : !g_smFollow[i] || sm_depth(g_smPar, i) < 2 ? 44 : 38) * s + 0.5f);
                float room = kd == 'h' ? SM_PW - 110 - 110 : SM_SX0 - SM_LGAP - sm_label_x(i);
                SmWCtx wc; wc.c = &cu; wc.s = t; wc.sc = s;
                ok = sm_strip(&cu, sm_fit_em(want, want * 2 / 3, room, sm_strip_w, &wc), t, pk, &g_smLabel[i]);
            }
            g_smValue[i].w = 0;
            if (!ok || kd == 'h' || kd == 'w') continue;
            if (kd == 'c') {
                char v[24];
                if (g_smVal[i] < 0 || !sm_opt(g_smOpts[i], g_smVal[i], v, sizeof v, t, sizeof t)) { int k; for (k = 0; g_smRaw[i][k]; k++) t[k] = g_smRaw[i][k]; t[k] = 0; }
                ok = sm_strip(&cu, (int)(40 * s + 0.5f), t, pk, &g_smValue[i]);
            } else {
                wsprintfA(t, g_smUnit[i] == 'p' ? "%d px" : g_smUnit[i] == 's' ? "%d s" : "%d %%", sm_row_eff(i));
                ok = sm_strip(&ct, (int)(42 * s + 0.5f), t, pk, &g_smValue[i]);
            }
        }
        for (i = 0; ok && i < SM_HELP; i++) {
            const char* h = i == 0 ? "Up/Down  choose" : i == 1 ? "Left/Right  change  (Shift: fine)" : i == 2 ? (g_smN && g_smFollow[0] ? "Delete  follow" : "") : i == 3 ? "Q / E  category" :
                            i == 4 ? (g_txIn >= 3 ? "Backspace  undo" : "Sizes apply at the next start") : i == 5 ? k5 : (g_txIn >= 3 ? "saved at once" : "");
            ok = sm_strip(&ct, (int)(32 * s + 0.5f), h, pk, &g_smHelp[i]);
        }
        if (ok) break;
    }
    fr_close(&cu); fr_close(&ct);
    if (au) fr_RemoveFontResourceExA(up, 0x10, 0);
    if (at) fr_RemoveFontResourceExA(tp, 0x10, 0);
    if (!ok) { LOG("settings menu: text could not be drawn\r\n"); return 0; }
    if (g_smR < 0.99f) LOG("settings menu: text drawn at %d %% of its size (does not fit the texture)\r\n", (int)(g_smR * 100 + 0.5f));
    g_smRendered = 1; g_smUploaded = 0;
    return 1;
}

/* ---- the panel, quad by quad (layout pixels at 2160 lines) */
static float g_smS, g_smX0, g_smY0;      /* scale and the panel's top-left corner on screen */
static void sm_quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, DWORD col) {
    static const int cx[6] = { 0, 1, 1, 0, 1, 0 }, cy[6] = { 0, 0, 1, 0, 1, 1 };
    float v6[48]; int k;
    x0 = g_smX0 + x0 * g_smS; x1 = g_smX0 + x1 * g_smS; y0 = g_smY0 + y0 * g_smS; y1 = g_smY0 + y1 * g_smS;
    for (k = 0; k < 6; k++) {
        float* e = v6 + k * 8;
        e[0] = cx[k] ? x1 : x0; e[1] = cy[k] ? y1 : y0; e[2] = 0.0f; e[3] = 1.0f;   /* depth 0: in front of the game's 2D (it writes depth) */
        ((DWORD*)e)[4] = col; ((DWORD*)e)[5] = 0;
        e[6] = (cx[k] ? u1 : u0) / SM_SIDE; e[7] = (cy[k] ? v1 : v0) / SM_SIDE;
    }
    ui_draw_quad(g_enBucket, EN_SLOT, g_enA3, v6);
}
/* a piece of the game's art: texel rectangle (tx0, ty0)-(tx1, ty1) of qu.b16 (sl = 0) or optblu.b16
   (sl = 1), drawn at (x, y) w x h layout pixels; fx/fy flip */
static void sm_art(int sl, float tx0, float ty0, float tx1, float ty1, float x, float y, float w, float h, int fx, int fy, DWORD col) {
    float ox = sl ? SM_SL_X - SM_SL_SX : 0, oy = sl ? SM_ART_Y - SM_SL_SY : SM_ART_Y;
    float u0 = tx0 + ox, u1 = tx1 + ox, v0 = ty0 + oy, v1 = ty1 + oy, t;
    if (g_smArt <= 0 || w <= 0 || h <= 0) return;
    if (fx) { t = u0; u0 = u1; u1 = t; }
    if (fy) { t = v0; v0 = v1; v1 = t; }
    sm_quad(x, y, x + w, y + h, u0, v0, u1, v1, col);
}
static void sm_fill(float x0, float y0, float x1, float y1, DWORD col) {
    sm_quad(x0, y0, x1, y1, SM_WHITE_X + 2, SM_ART_Y + 2, SM_WHITE_X + 6, SM_ART_Y + 6, col);
}
/* an outline t layout pixels thick */
static void sm_box(float x0, float y0, float x1, float y1, float t, DWORD col) {
    sm_fill(x0, y0, x1, y0 + t, col); sm_fill(x0, y1 - t, x1, y1, col);
    sm_fill(x0, y0 + t, x0 + t, y1 - t, col); sm_fill(x1 - t, y0 + t, x1, y1 - t, col);
}
/* a text strip: left (al 0), centred (1) or right (2) at x, centred on y; its top-left on a whole
   screen pixel so the texels land 1:1 */
static void sm_text(const SmStrip* st, float x, float y, int al, DWORD col) {
    float w = st->w / (g_smS * g_smR), h = st->h / (g_smS * g_smR);   /* in layout pixels */
    float x0 = al == 0 ? x : al == 1 ? x - w * 0.5f : x - w, y0 = y - h * 0.5f, sx, sy;
    if (!st->w) return;
    sx = (float)(int)(g_smX0 + x0 * g_smS + 0.5f); sy = (float)(int)(g_smY0 + y0 * g_smS + 0.5f);
    x0 = (sx - g_smX0) / g_smS; y0 = (sy - g_smY0) / g_smS;
    sm_quad(x0, y0, x0 + w, y0 + h, st->x, st->y, st->x + st->w, st->y + st->h, col);
}
static float sm_tw(const SmStrip* st) { return st->w / (g_smS * g_smR); }

#define SM_GOLD 0xECC46Eu
#define SM_PALE 0xFAE8B4u
#define SM_DIM  0x968058u
#define SM_ARTC 0x808080u        /* vertex colour for the art as it is (the renderer doubles it) */
/* a filled triangle (layout pixels), drawn as a quad with one corner twice */
static void sm_tri(float ax, float ay, float bx, float by, float qx, float qy, DWORD col) {
    float v6[48], px[6], py[6]; int k;
    px[0] = ax; py[0] = ay; px[1] = bx; py[1] = by; px[2] = qx; py[2] = qy;
    px[3] = ax; py[3] = ay; px[4] = qx; py[4] = qy; px[5] = qx; py[5] = qy;
    for (k = 0; k < 6; k++) {
        float* e = v6 + k * 8;
        e[0] = g_smX0 + px[k] * g_smS; e[1] = g_smY0 + py[k] * g_smS; e[2] = 0.0f; e[3] = 1.0f;
        ((DWORD*)e)[4] = col; ((DWORD*)e)[5] = 0;
        e[6] = (SM_WHITE_X + 4) / (float)SM_SIDE; e[7] = (SM_ART_Y + 4) / (float)SM_SIDE;
    }
    ui_draw_quad(g_enBucket, EN_SLOT, g_enA3, v6);
}
/* a key prompt at the end of the tab strip: a key cap (letter st) at x and an arrow beside it */
static void sm_prompt(float x, float y, const SmStrip* st, int left) {
    DWORD gold = sm_col(255, 0xC8963Cu), ar = sm_col(255, SM_GOLD);
    float a = 15, ax = x + (left ? -52 : 52);
    sm_fill(x - 26, y - 24, x + 26, y + 24, sm_col(255, 0x140E08u));
    sm_fill(x - 26, y - 24, x + 26, y - 21, gold); sm_fill(x - 26, y + 21, x + 26, y + 24, gold);
    sm_fill(x - 26, y - 24, x - 23, y + 24, gold); sm_fill(x + 23, y - 24, x + 26, y + 24, gold);
    sm_text(st, x, y + 2, 1, sm_col(255, SM_PALE));
    if (left) sm_tri(ax - a + 4, y, ax + a, y - a, ax + a, y + a, ar);
    else      sm_tri(ax + a - 4, y, ax - a, y + a, ax - a, y - a, ar);
}
/* the sliding tab strip (LAUNCHER_PLAN 12.10): the pages in view, the open one lit, prompts at the
   ends when more lie that way, a dot per page */
static void sm_tabs(float W) {
    int n = SM_NPAGES, shown = n < SM_TABS_SHOWN ? n : SM_TABS_SHOWN, j;
    float aw = 130, y0 = 96, y1 = 196, my = 146, sum = 0, pad, x = 80 + aw, a0 = 0, a1 = 0;
    DWORD gold = sm_col(230, 0xC8963Cu);
    g_smWin = sm_tab_win(g_smPage, g_smWin, n, shown);
    for (j = 0; j < shown; j++) sum += sm_tw(&g_smTab[g_smWin + j]);
    pad = ((W - 160 - 2 * aw) - sum) / shown;
    for (j = 0; j < shown; j++) {
        int p = g_smWin + j; float w = sm_tw(&g_smTab[p]) + pad;
        if (p == g_smPage) {
            a0 = x + 6; a1 = x + w - 6;
            sm_art(0, 24, 60, 84, 106, a0, y0, a1 - a0, y1 - y0, 0, 0, 0xE6000000u | SM_ARTC);
            sm_fill(a0, y0, a1, y0 + 3, gold); sm_fill(a0, y0, a0 + 3, y1, gold); sm_fill(a1 - 3, y0, a1, y1, gold);
        } else if (j && p != g_smPage + 1) sm_fill(x - 1, y0 + 26, x + 1, y1 - 20, sm_col(200, 0x6E5428u));
        sm_text(&g_smTab[p], x + w * 0.5f, my - 6, 1, sm_col(255, p == g_smPage ? SM_PALE : SM_DIM));
        x += w;
    }
    sm_fill(60, y1 - 3, a0, y1, gold); sm_fill(a1, y1 - 3, W - 60, y1, gold);
    if (g_smWin > 0) sm_prompt(80 + 76, my, &g_smQ, 1);
    if (g_smWin + shown < n) sm_prompt(W - 80 - 76, my, &g_smE, 0);
    for (j = 0; j < n; j++) {
        float dx = W * 0.5f + (j - (n - 1) * 0.5f) * 26, dy = y1 + 16;   /* under the strip's line: never over a tab */
        DWORD c = j == g_smPage ? SM_PALE : (j >= g_smWin && j < g_smWin + shown) ? SM_GOLD : 0x5A4628u;
        sm_fill(dx - 5, dy - 5, dx + 5, dy + 5, sm_col(255, c));
    }
}
/* rows the panel has room for: the longest page (one height for every page: no jumping) */
static int sm_max_rows(void) {
    int i, m = TS_N;
    for (i = 0; i < SM_NPAGES; i++) if (sm_pages[i].rows && sm_pages[i].n > m) m = sm_pages[i].n;
    return m > SM_ROWS ? SM_ROWS : m;
}
static __attribute__((noinline)) void sm_draw(void) {
    float W = SM_PW, H = SM_TOP + sm_max_rows() * SM_RH + SM_BOT, cx = W * 0.5f, F = SM_FS, SS = SM_SS;
    float cw = 23 * SS, ch = 38 * SS, kw = 23 * SS;
    DWORD art = 0xFF000000u | SM_ARTC;
    int i;
    g_smS = *EXE_SCREEN_H / 2160.0f;
    g_smX0 = (float)(int)((*EXE_SCREEN_W - W * g_smS) * 0.5f);
    g_smY0 = (float)(int)((*EXE_SCREEN_H - H * g_smS) * 0.5f);
    /* inside: near black; the quit box's amber glow behind the title */
    sm_fill(60, 60, W - 60, H - 60, sm_col(238, 0x060504u));
    if (g_smArt <= 0) {          /* no game pages: a thin gold frame */
        sm_fill(56, 56, W - 56, 60, sm_col(255, SM_GOLD)); sm_fill(56, H - 60, W - 56, H - 56, sm_col(255, SM_GOLD));
        sm_fill(56, 56, 60, H - 56, sm_col(255, SM_GOLD)); sm_fill(W - 60, 56, W - 56, H - 56, sm_col(255, SM_GOLD));
    }
    sm_art(0, 24, 60, 84, 106, 60, 70, W - 120, 150, 0, 0, 0xC8000000u | SM_ARTC);
    /* frame: top and bottom bands (stretched pipe), centre ornament, side pipes (tiled), clamps, corners */
    sm_art(0, 34, 0, 60, 30, 34 * F, 0, W - 68 * F, 30 * F, 0, 0, art);
    sm_art(0, 34, 0, 60, 30, 34 * F, H - 30 * F, W - 68 * F, 30 * F, 0, 1, art);
    sm_art(0, 60, 0, 128, 30, cx - 68 * F, 0, 68 * F, 30 * F, 0, 0, art);
    sm_art(0, 60, 0, 128, 30, cx, 0, 68 * F, 30 * F, 1, 0, art);
    sm_art(0, 60, 0, 128, 30, cx - 68 * F, H - 30 * F, 68 * F, 30 * F, 0, 1, art);
    sm_art(0, 60, 0, 128, 30, cx, H - 30 * F, 68 * F, 30 * F, 1, 1, art);
    {
        float y, th = 34 * F;
        for (y = 30 * F; y < H - 30 * F; y += th) {
            float h = y + th > H - 30 * F ? H - 30 * F - y : th;
            sm_art(0, 0, 30, 24, 30 + h / F, 0, y, 24 * F, h, 0, 0, art);
            sm_art(0, 0, 30, 24, 30 + h / F, W - 24 * F, y, 24 * F, h, 1, 0, art);
        }
        for (i = 1; i <= 2; i++) {
            float cy = (float)(int)(H * i / 3);
            sm_art(0, 0, 64, 24, 84, 0, cy, 24 * F, 20 * F, 0, 0, art);
            sm_art(0, 0, 64, 24, 84, W - 24 * F, cy, 24 * F, 20 * F, 1, 0, art);
        }
    }
    sm_art(0, 0, 0, 34, 30, 0, 0, 34 * F, 30 * F, 0, 0, art);
    sm_art(0, 0, 0, 34, 30, W - 34 * F, 0, 34 * F, 30 * F, 1, 0, art);
    sm_art(0, 0, 0, 34, 30, 0, H - 30 * F, 34 * F, 30 * F, 0, 1, art);
    sm_art(0, 0, 0, 34, 30, W - 34 * F, H - 30 * F, 34 * F, 30 * F, 1, 1, art);
    sm_tabs(W);
    for (i = 0; i < g_smN; i++) {
        float y = SM_TOP + i * SM_RH, my = y + SM_RH * 0.5f, ry = y + (SM_RH - ch) * 0.5f;
        char kd = g_smKind[i];
        int own = !g_smFollow[i] || g_smVal[i] > 0;
        DWORD tc = sm_col(255, own ? (i == g_smSel ? SM_PALE : SM_GOLD) : SM_DIM);
        DWORD lit = (own ? 0xFF000000u : 0x8C000000u) | SM_ARTC, dim = 0x5A000000u | SM_ARTC;
        if (kd == 'h') {         /* a heading: gold, a thin rule after it */
            float x1 = 110 + sm_tw(&g_smLabel[i]) + 30;
            sm_text(&g_smLabel[i], 110, my + 8, 0, sm_col(255, SM_GOLD));
            if (x1 < W - 110) sm_fill(x1, my + 7, W - 110, my + 9, sm_col(160, 0x6E5428u));
            continue;
        }
        if (i == g_smSel) {
            sm_art(0, 24, 72, 84, 104, 70, y, W - 140, SM_RH, 0, 0, 0x96000000u | SM_ARTC);
            sm_fill(80, y, W - 80, y + 2, sm_col(200, 0xC8963Cu));
            sm_fill(80, y + SM_RH - 2, W - 80, y + SM_RH, sm_col(200, 0xC8963Cu));
        }
        sm_text(&g_smLabel[i], sm_label_x(i), my + 2, 0, tc);
        if (kd == 'c') {         /* choice: ◀ value ▶ in a dark box with a thin bronze border */
            DWORD ar = sm_col(255, SM_GOLD), sh = sm_col(200, 0x000000u);
            float a = 16, lx = SM_SX0 + 34, rx = SM_SX1 - 34;
            sm_fill(SM_SX0, y + 10, SM_SX1, y + SM_RH - 10, sm_col(255, 0x100B06u));
            sm_box(SM_SX0, y + 10, SM_SX1, y + SM_RH - 10, 2, sm_col(255, 0x785A28u));
            sm_tri(lx - a + 4 + 3, my + 3, lx + a + 3, my - a + 3, lx + a + 3, my + a + 3, sh);
            sm_tri(lx - a + 4, my, lx + a, my - a, lx + a, my + a, ar);
            sm_tri(rx + a - 4 + 3, my + 3, rx - a + 3, my + a + 3, rx - a + 3, my - a + 3, sh);
            sm_tri(rx + a - 4, my, rx - a, my + a, rx - a, my - a, ar);
            sm_text(&g_smValue[i], (SM_SX0 + SM_SX1) * 0.5f, my + 2, 1, sm_col(255, i == g_smSel ? SM_PALE : SM_GOLD));
        } else if (kd == 'w') {  /* switch: Off | On, the active half lit with the glow and a gold border */
            float x0 = SM_SX0, hw = 110, lx = g_smVal[i] ? x0 + hw : x0;
            sm_fill(x0, y + 12, x0 + 2 * hw, y + SM_RH - 12, sm_col(255, 0x100B06u));
            sm_box(x0, y + 12, x0 + 2 * hw, y + SM_RH - 12, 2, sm_col(255, 0x785A28u));
            sm_art(0, 24, 72, 84, 104, lx + 3, y + 15, hw - 6, SM_RH - 30, 0, 0, 0xFF000000u | SM_ARTC);
            sm_box(lx + 3, y + 15, lx + hw - 3, y + SM_RH - 15, 2, sm_col(255, 0xC8963Cu));
            sm_text(&g_smOff, x0 + hw * 0.5f, my + 2, 1, sm_col(255, g_smVal[i] ? SM_DIM : SM_PALE));
            sm_text(&g_smOn, x0 + hw * 1.5f, my + 2, 1, sm_col(255, g_smVal[i] ? SM_PALE : SM_DIM));
        } else {                 /* slider: rail lit up to the knob, dim after; caps; knob */
            float k = sm_knob_xr(sm_row_eff(i), g_smLo[i], g_smHi[i], SM_SX0, SM_SX1, cw, kw);
            sm_art(1, 212, 20, 256, 58, SM_SX0 + cw, ry, k - SM_SX0 - cw, ch, 0, 0, own ? lit : dim);
            sm_art(1, 212, 20, 256, 58, k, ry, SM_SX1 - cw - k, ch, 0, 0, dim);
            sm_art(1, 186, 20, 209, 58, SM_SX0, ry, cw, ch, 1, 0, art);
            sm_art(1, 186, 20, 209, 58, SM_SX1 - cw, ry, cw, ch, 0, 0, art);
            sm_art(1, 98, 20, 121, 58, k, ry, kw, ch, 0, 0, lit);
            sm_text(&g_smValue[i], W - 110, my + 2, 2, tc);
            if (!own) sm_text(&g_smFollows, W - 270, my + 4, 2, sm_col(255, SM_DIM));
        }
        /* applies at the next start: an orange tag in the value column (left of a slider's number) */
        if (g_smNext[i]) sm_text(&g_smNextS, kd == 's' ? W - 270 : W - 110, my + 4, 2, sm_col(255, 0xD2783Cu));
    }
    {
        float hy = SM_TOP + sm_max_rows() * SM_RH + 40, gap = 60, w0 = 0, w1 = 0, x;
        /* two lines (0-3, 4-6), centred; an empty item (no "follow" on this page) takes no room */
        for (i = 0; i < 7; i++) if (g_smHelp[i].w) { float* w = i < 4 ? &w0 : &w1; *w += (*w > 0 ? gap : 0) + sm_tw(&g_smHelp[i]); }
        for (i = 0, x = cx - w0 * 0.5f; i < 4; i++) if (g_smHelp[i].w) { sm_text(&g_smHelp[i], x, hy + 20, 0, sm_col(255, SM_DIM)); x += sm_tw(&g_smHelp[i]) + gap; }
        for (i = 4, x = cx - w1 * 0.5f; i < 7; i++) if (g_smHelp[i].w) { sm_text(&g_smHelp[i], x, hy + 66, 0, sm_col(255, SM_DIM)); x += sm_tw(&g_smHelp[i]) + gap; }
    }
}

/* the rows of page p from the table (the Text page: the [Text] sizes), values from the ini */
static void sm_load_page(int p) {
    const SmPage* pg = &sm_pages[p];
    int i;
    g_smN = pg->rows ? pg->n : TS_N;
    if (g_smN > SM_ROWS) g_smN = SM_ROWS;
    for (i = 0; i < g_smN; i++) {
        g_smOpts[i] = 0; g_smRaw[i][0] = 0; g_smNext[i] = 0;
        if (pg->rows) {
            const SmRowDef* r = &pg->rows[i];
            int live;
            g_smSec[i] = r->section; g_smKey[i] = r->key; g_smLab[i] = r->label; g_smKind[i] = r->kind;
            g_smLo[i] = r->lo; g_smHi[i] = r->hi; g_smDef[i] = r->def; g_smStep[i] = r->step; g_smUnit[i] = r->unit;
            g_smPar[i] = -1; g_smFollow[i] = 0;
            if (r->kind == 'c') { g_smOpts[i] = r->opts; g_smHi[i] = sm_opt_count(r->opts) - 1; }
            live = ls_is_live(r->section, r->key);   /* live_settings.inc */
            g_smNext[i] = r->kind != 'h' && (!live || !ls_need(live - 1));
        } else {
            g_smSec[i] = ts_key[i].section; g_smKey[i] = ts_key[i].key; g_smLab[i] = 0; g_smKind[i] = 's';
            g_smLo[i] = SM_MIN; g_smHi[i] = SM_MAX; g_smDef[i] = 0; g_smStep[i] = 10; g_smUnit[i] = '%';
            g_smPar[i] = ts_key[i].parent; g_smFollow[i] = 1;
        }
        if (g_smKind[i] == 'h') g_smVal[i] = 0;
        else if (g_smKind[i] == 'c') {
            char dv[24], dd[8];
            sm_opt(g_smOpts[i], g_smDef[i], dv, sizeof dv, dd, sizeof dd);
            GetPrivateProfileStringA(g_smSec[i], g_smKey[i], dv, g_smRaw[i], sizeof g_smRaw[i], g_lsIni);
            g_smVal[i] = sm_opt_find(g_smOpts[i], g_smRaw[i]);
        } else {
            g_smVal[i] = (int)GetPrivateProfileIntA(g_smSec[i], g_smKey[i], g_smDef[i], g_lsIni);
            if (g_smKind[i] == 'w') g_smVal[i] = g_smVal[i] != 0;
        }
    }
    if (g_smSel < 0 || g_smSel >= g_smN) g_smSel = 0;
    if (g_smN && g_smKind[g_smSel] == 'h') g_smSel = sm_next_sel(g_smKind, g_smN, g_smSel, 1);
}
static void sm_open(void) {
    g_smOpen = 1; g_smSaved = 0; g_smNUndo = 0;
    if (g_smPage < 0 || g_smPage >= SM_NPAGES) g_smPage = 0;
    g_smSel = g_smSelP[g_smPage];
    sm_load_page(g_smPage);
    LOG("settings menu: opened (%s)\r\n", sm_pages[g_smPage].name);
    sm_render();
}
static void sm_page(int p) {
    if (p < 0 || p >= SM_NPAGES || p == g_smPage) return;
    g_smSelP[g_smPage] = g_smSel;
    g_smPage = p; g_smSel = g_smSelP[p];
    sm_load_page(p);
    LOG("settings menu: page %s\r\n", sm_pages[p].name);
    sm_render();
}
static int sm_write(const char* sec, const char* key, const char* t) {
    if (WritePrivateProfileStringA(sec, key, t, g_lsIni)) return 1;
    LOG("settings menu: could not write [%s] %s to %s\r\n", sec, key, g_lsIni);
    return 0;
}
/* row i's value v as the ini writes it: a number, or a choice's option (its ini text if none) */
static void sm_text_of(int i, int v, char* t, int n) {
    char d[40];
    if (g_smKind[i] != 'c') { wsprintfA(t, "%d", v); return; }
    if (v >= 0 && sm_opt(g_smOpts[i], v, t, n, d, sizeof d)) return;
    { int k; for (k = 0; g_smRaw[i][k] && k < n - 1; k++) t[k] = g_smRaw[i][k]; t[k] = 0; }
}
static void sm_set(int i, int v) {
    char t[24];
    int u;
    if (v == g_smVal[i]) return;
    for (u = 0; u < g_smNUndo && !(g_smUndo[u].sec == g_smSec[i] && g_smUndo[u].key == g_smKey[i]); u++) ;
    if (u == g_smNUndo && u < SM_UNDO) {
        g_smUndo[u].sec = g_smSec[i]; g_smUndo[u].key = g_smKey[i];
        sm_text_of(i, g_smVal[i], g_smUndo[u].old, sizeof g_smUndo[u].old);
        g_smNUndo++;
    }
    g_smVal[i] = v;
    sm_text_of(i, v, t, sizeof t);
    sm_write(g_smSec[i], g_smKey[i], t);
    if (g_smNext[i]) LOG("settings menu: [%s] %s=%s saved, applies at the next start\r\n", g_smSec[i], g_smKey[i], t);
    g_smSaved++;
    ls_now();                    /* live_settings.inc: applied at once, not at the next file check */
    sm_render();
}
/* Backspace: every key changed since the menu opened back to its value then, on every page */
static void sm_undo(void) {
    int u;
    if (!g_smNUndo) return;
    for (u = 0; u < g_smNUndo; u++) sm_write(g_smUndo[u].sec, g_smUndo[u].key, g_smUndo[u].old);   /* the text it had */
    LOG("settings menu: undone (%d setting(s))\r\n", g_smNUndo);
    g_smNUndo = 0; g_smSaved++;
    ls_now();
    sm_load_page(g_smPage);
    sm_render();
}

/* once per frame (EndFrame, main thread) */
static __attribute__((noinline)) void sm_frame(void) {
    DWORD now = GetTickCount();
    int fg, menu, esc;
    if (!g_cfgMenuKey || !g_lsIni[0]) return;
    fg = sm_foreground();
    menu = fg && sm_down(g_cfgMenuKey);
    esc = fg && sm_down(0x1B) && (g_smOpen || g_smKeys[7][0]);   /* Escape is the menu's only while it is open (and until let go after closing it) */
    if (sm_key(g_smKeys[6], menu, now) && g_smKeys[6][1] == now + SM_REPEAT_MS) {   /* pressed now (not a repeat) */
        if (g_smOpen) { g_smOpen = 0; LOG("settings menu: closed (%d change(s) saved)\r\n", g_smSaved); }
        else if (g_enCreated) sm_open();
        else LOG("settings menu: no texture slot yet\r\n");
    }
    if (g_smOpen && sm_key(g_smKeys[7], esc, now) && g_smKeys[7][1] == now + SM_REPEAT_MS) { g_smOpen = 0; LOG("settings menu: closed (%d change(s) saved)\r\n", g_smSaved); }
    if (!esc) g_smKeys[7][0] = 0;
    g_smWasDown = menu || esc;
    g_smBlock = g_smOpen || g_smWasDown;     /* the keys that closed it stay hidden until let go */
    if (!g_smOpen) return;
    if (fg) {
        int shift = sm_down(0x10), ctrl = sm_down(0x11), tab = sm_down(0x09);
        int prev = sm_down(0x51) || sm_down(0x21) || (ctrl && shift && tab);    /* Q, PageUp, Ctrl+Shift+Tab */
        int next = sm_down(0x45) || sm_down(0x22) || (ctrl && !shift && tab);   /* E, PageDown, Ctrl+Tab */
        if (sm_key(g_smKeys[8], prev, now) && g_smKeys[8][1] == now + SM_REPEAT_MS) sm_page(g_smPage - 1);
        if (sm_key(g_smKeys[9], next, now) && g_smKeys[9][1] == now + SM_REPEAT_MS) sm_page(g_smPage + 1);
        if (g_smN > 0) {
            int s = g_smSel, d = shift ? 1 : g_smStep[s], e = sm_row_eff(s), lo = g_smLo[s], hi = g_smHi[s];
            int left = sm_key(g_smKeys[2], sm_down(0x25), now), right = sm_key(g_smKeys[3], sm_down(0x27), now);
            int enter = sm_key(g_smKeys[10], sm_down(0x0D), now) && g_smKeys[10][1] == now + SM_REPEAT_MS;
            if (sm_key(g_smKeys[0], sm_down(0x26), now)) g_smSel = sm_next_sel(g_smKind, g_smN, g_smSel, -1);
            if (sm_key(g_smKeys[1], sm_down(0x28), now)) g_smSel = sm_next_sel(g_smKind, g_smN, g_smSel, 1);
            if (g_smKind[s] == 's') {
                if (left)  sm_set(s, sm_stepr(g_smFollow[s] ? g_smVal[s] : e, e, -d, lo, hi));
                if (right) sm_set(s, sm_stepr(g_smFollow[s] ? g_smVal[s] : e, e, d, lo, hi));
            } else {             /* switch / choice: presses only, no repeat while held */
                int fresh = 0;
                if (left  && g_smKeys[2][1] == now + SM_REPEAT_MS) fresh = -1;
                if (right && g_smKeys[3][1] == now + SM_REPEAT_MS) fresh = 1;
                if (enter) fresh = 2;
                if (g_smKind[s] == 'w' && fresh) sm_set(s, fresh == 2 ? !g_smVal[s] : fresh > 0);   /* Left = Off, Right = On, Enter toggles */
                if (g_smKind[s] == 'c' && fresh && hi >= 0) {
                    int n = hi + 1, v = g_smVal[s] < 0 ? (fresh < 0 ? 0 : -1) : g_smVal[s];
                    sm_set(s, (v + (fresh < 0 ? -1 : 1) + n) % n);   /* wraps around; Enter = next */
                }
            }
            if (sm_key(g_smKeys[4], sm_down(0x2E), now) && g_smFollow[s]) sm_set(s, 0);
        }
        if (sm_key(g_smKeys[5], sm_down(0x08), now) && g_smKeys[5][1] == now + SM_REPEAT_MS) sm_undo();
    }
    if (!g_smRendered || g_smScrH != *EXE_SCREEN_H) sm_render();
    if (!g_smRendered || !en_base()) return;           /* the slot has no cached copy yet */
    if (!g_smUploaded) { g_fpgQuiet = 1; fpg_write_pixels(EN_SLOT, g_enPix, EN_SIDE); g_fpgQuiet = 0; g_smUploaded = 1; }
}
/* at EndFrame, after the layout has placed this pass (hook_pre): the panel goes on top of everything.
   Added to a bucket, it would be drawn before the game's text and its menu 3D models (later
   materials / bucket 4; session 6052: menu words, options labels and an inventory item showed
   through). So the renderer draws everything the game queued first (RenderAllBuffers takes no
   arguments, the game calls it the same way before EndFrame), then the panel is the only thing
   left for EndFrame. The game's cursor is drawn with the rest, under the panel (the menu is
   keyboard-only). Session 8444: with the flush alone the game's text, cursor and models still showed
   through: they write depth (z 0.000 in the draw statistics) and the panel at z 0.0001 failed the
   depth test there; the panel is now drawn at z 0 (sm_quad), as near as the game's own 2D. */
static void sm_end_frame(void) {
    typedef void (__cdecl *RabFn)(void);
    if (!g_smOpen || !g_smUploaded || !g_enHaveText || !g_fn[IDX_RenderAllBuffers]) return;
    ((RabFn)g_fn[IDX_RenderAllBuffers])();
    tbf_pass_end();              /* text_buffer.inc: the renderer's buffers start again */
    sm_draw();
}
#endif
