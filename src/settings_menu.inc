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
 * The Text page has its own look (groups at the left, presets: sm_draw_text, "the Text page" below).
 * Keys while the menu is open:
 *   Q / E, PageUp / PageDown, Ctrl+(Shift+)Tab   previous / next page
 *   Up / Down          select a row (headings skipped)
 *   Left / Right       slider: one step down / up (the row's step, Shift: 1; a size that "follows"
 *                      starts at the size it follows); switch: Off / On; choice: previous / next
 *                      option (wraps); switches and choices take presses only, no repeat
 *   Enter              switch: toggle; choice: next option
 *   Delete             a text size back to "follows" (0: the size of its category, then Size)
 *                      (Up / Down go through every group of the Text page, the group opens by itself)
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
 *   rows 240-1023  text strips, rendered at screen size (sharp) and packed in shelves (first fit,
 *                  C2; two more shelves beside the art: x 310 on, rows 96-233); slider numbers
 *                  glyph by glyph from one digits strip (SM_DIGITS)
 * Under the rows, the info area (C2): the selected row's name, tags (default, changed, experimental,
 * next start), its description from the comments above its key in the player's ini (sm_desc_*),
 * and key caps fitted to the row's kind.
 * The panel is put together every frame from quads (frame pieces scaled like the game's own art,
 * strips 1:1) in the text bucket at EndFrame, laid out on a 4K design (SM_* below) scaled with the
 * screen height. The renderer doubles vertex colours: 0x80 = the texture's own colour (sm_col).
 *
 * The first part (sm_*) is plain C, shared with tests/menu/test_settings_menu.c (SM_TEST). */

#include "settings_table.inc"   /* the settings table and its plain-C helpers, shared with the launcher (LAUNCHER_PLAN phase 2) */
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
#define SM_SB_X    128           /* exatru.b16 174-188 x 125-157 at (SM_SB_X, SM_SB_Y): the item description's scroll bar */
#define SM_SB_Y    168
#define SM_SB_SX   174
#define SM_SB_SY   125
#define SM_SB_W    15
#define SM_SB_H    33
#define SM_WHITE_X 300           /* 8 x 8 white block at (SM_WHITE_X, SM_ART_Y) */
#define SM_TXT_Y   240           /* text strips from here down */
/* the layout at 2160 lines (scaled with the screen height) */
#define SM_PW      1560          /* panel width */
#define SM_H       1900          /* panel height: 88 % of the screen, the same on every page (C3, LAUNCHER_PLAN 12.10) */
#define SM_BY      86            /* the title bar's top, just below the frame's top rail */
#define SM_BARH    84            /* title bar */
#define SM_TABH    92            /* tab strip, under the title bar */
#define SM_RH      68            /* row height */
#define SM_TOP     (SM_BY + SM_BARH + SM_TABH + 40)   /* first row (under the strip's dots) */
#define SM_INFO_H  250           /* the info area (C2), anchored above the bottom rail */
#define SM_INFO_Y  (SM_H - SM_BY - SM_INFO_H)
#define SM_VIS     ((SM_INFO_Y - 20 - SM_TOP) / SM_RH)   /* rows in view: 18 (more scroll, the bar below) */
#define SM_FS      3.0f          /* frame art: screen pixels per texel */
#define SM_SS      1.55f         /* slider art */
#define SM_SX0     760           /* the controls' column (slider span, choice box, switch); C1 test 2026-12-10: */
#define SM_SX1     1160          /* at 640 long labels ran under the switches (session 13004) */
#define SM_LGAP    24            /* at least this between a label's end and the controls */

/* a key: fires when pressed, then after SM_REPEAT_MS every SM_RATE_MS while held. k[0] = down,
   k[1] = tick of the next repeat. Returns 1 when it fires. */
static int sm_key(DWORD* k, int down, DWORD now) {
    if (!down) { k[0] = 0; return 0; }
    if (!k[0]) { k[0] = 1; k[1] = now + SM_REPEAT_MS; return 1; }
    if ((long)(now - k[1]) >= 0) { k[1] = now + SM_RATE_MS; return 1; }
    return 0;
}
/* first-fit shelf packing of w x h strips (C2, 2026-12-10: the info area did not fit the plain shelf
   packer at 4K). A strip goes on the first shelf tall enough with room left, else on a new shelf
   below SM_TXT_Y. Two shelves start beside the frame art (x SM_PRE_X on, rows 96-165 and 168-233:
   the EAX message keeps rows 0-95, the art x 0-307 of rows 128-233). */
#define SM_SHELVES 32
#define SM_PRE_X   310
typedef struct { int n, bottom; short y[SM_SHELVES], h[SM_SHELVES], x[SM_SHELVES]; } SmPack;
static void sm_pack_init(SmPack* p) {
    p->n = 2; p->bottom = SM_TXT_Y;
    p->y[0] = 96;  p->h[0] = 70; p->x[0] = SM_PRE_X;
    p->y[1] = 168; p->h[1] = 66; p->x[1] = SM_PRE_X;
}
static int g_smShelfH;            /* the height of the shelf sm_pack used last (sm_clear_strip) */
static int sm_pack(SmPack* p, int w, int h, int* x, int* y) {
    int i;
    if (w > SM_SIDE || h <= 0) return 0;
    for (i = 0; i < p->n; i++)
        if (h <= p->h[i] && p->x[i] + w <= SM_SIDE) { *x = p->x[i]; *y = p->y[i]; g_smShelfH = p->h[i]; p->x[i] = (short)(p->x[i] + w + 2); return 1; }
    if (p->n >= SM_SHELVES || p->bottom + h > SM_SIDE) return 0;
    p->y[i] = (short)p->bottom; p->h[i] = (short)h; p->x[i] = (short)(w + 2); p->n++;
    *x = 0; *y = p->bottom; g_smShelfH = h; p->bottom += h + 2;
    return 1;
}

/* word wrap of s into at most nl lines no wider than maxw (wf(s, len) = width of s[0..len)); the last
   line ends in "..." when the text does not fit. starts/lens: each line's part of s; *dots: 1 = add
   "..." to the last line. Returns the lines. */
static int sm_wrap(const char* s, float maxw, float (*wf)(const char* s, int n, void* ctx), void* ctx, int nl, int* starts, int* lens, int* dots) {
    int at = 0, l = 0;
    *dots = 0;
    while (s[at] == ' ') at++;
    while (s[at] && l < nl) {
        int e = at, best = -1;
        while (1) {              /* the longest run of whole words from at that fits */
            int w = e;
            while (s[w] && s[w] != ' ') w++;
            if (wf(s + at, w - at, ctx) > maxw && best >= 0) break;
            best = w;
            if (!s[w]) break;
            e = w + 1;
        }
        starts[l] = at; lens[l] = best - at; l++;
        at = best;
        while (s[at] == ' ') at++;
    }
    if (s[at] && l) {            /* more text: the last line shortened until it fits with "..." */
        int k = l - 1, len = lens[k];
        *dots = 1;
        while (len > 0) {
            char tmp[4] = { '.', '.', '.', 0 };
            float w = wf(s + starts[k], len, ctx) + wf(tmp, 3, ctx);
            if (w <= maxw) break;
            while (len > 0 && s[starts[k] + len - 1] != ' ') len--;
            while (len > 0 && s[starts[k] + len - 1] == ' ') len--;
        }
        lens[k] = len;
    }
    return l;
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
/* a knob's value from its left edge kx (the inverse of sm_knob_xr), snapped to the row's step
   (MQ-1: text sizes in tens) and kept in lo..hi (C4: dragging) */
static int sm_knob_val(float kx, int lo, int hi, int step, float x0, float x1, float cw, float kw) {
    float span = x1 - x0 - 2 * cw - kw, f = span > 0 ? (kx - x0 - cw) / span : 0;
    int v;
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    v = lo + (int)(f * (hi - lo) + 0.5f);
    if (step > 1) v = lo + (v - lo + step / 2) / step * step;
    return v < lo ? lo : v > hi ? hi : v;
}
/* the scroll bar (2026-12-16, user; LAUNCHER_PLAN 12.9): only on a page with more rows than SM_VIS. It stands in a
   lane at the right (SM_SBLANE), so the numbers of that page move in by SM_SBIN. The list moves by whole rows;
   top = the first row in view. */
#define SM_SBX     (SM_PW - 132) /* the track's left edge */
#define SM_SBW     48            /* line 6, gap 6, thumb 24, gap 6, line 6: whole pixels at 1080p and 1440p too */
#define SM_SBLANE  (SM_PW - 142) /* from here to the frame a click is the bar's */
#define SM_SBIN    80
#define SM_SBTAG   61            /* ... and the "next start" tag by this much (beside the number) */
#define SM_SBLEN   (SM_VIS * SM_RH)
static int sm_top_max(int n) { return n > SM_VIS ? n - SM_VIS : 0; }
static int sm_top_clamp(int top, int n) { int m = sm_top_max(n); return top < 0 ? 0 : top > m ? m : top; }
/* the first row in view so that row sel shows (with the heading just above it) */
static int sm_top_for(int top, const char* kind, int n, int sel) {
    int a = sel > 0 && kind[sel - 1] == 'h' ? sel - 1 : sel;
    if (a < top) top = a;
    if (sel >= top + SM_VIS) top = sel - SM_VIS + 1;
    return sm_top_clamp(top, n);
}
/* the thumb: as long as the part of the list in view; its top for a first row, and the row for a top */
static float sm_sb_len(int n) { float h = n > SM_VIS ? (float)SM_SBLEN * SM_VIS / n : SM_SBLEN; return h < 90 ? 90 : h; }
static float sm_sb_y(int top, int n) { int m = sm_top_max(n); return SM_TOP + (m ? (SM_SBLEN - sm_sb_len(n)) * sm_top_clamp(top, n) / m : 0); }
static int sm_sb_row(float y, int n) {
    float f = (y - SM_TOP) / (SM_SBLEN - sm_sb_len(n) > 1 ? SM_SBLEN - sm_sb_len(n) : 1);
    return f <= 0 ? 0 : sm_top_clamp((int)(f * sm_top_max(n) + 0.5f), n);
}
/* what the pointer is on (C4, LAUNCHER_PLAN 12.9 design 2), in layout pixels of a panel w x h:
   *idx gets the row or the page of a tab. tabs: the tab strip's spans in view (x0, x1 pairs) for the
   pages from tab0; prev/next: the end prompts shown; kind/knob: the rows (knob: a slider's knob's
   left edge); top: the first row in view (the scroll bar: SMH_THUMB, SMH_PGUP / SMH_PGDN = the track over / under it) */
enum { SMH_OUT, SMH_IN, SMH_CLOSE, SMH_TAB, SMH_PREV, SMH_NEXT, SMH_ROW, SMH_KNOB, SMH_LEFT, SMH_RIGHT, SMH_OFF, SMH_ON, SMH_THUMB, SMH_PGUP, SMH_PGDN, SMH_GROUP, SMH_CARD };
#define SM_KNOB_W (23 * 1.55f)   /* SM_SS (the slider art's scale) x the knob's 23 texels */
#define SM_GRAB   10             /* a press this close to the knob takes it */
static int sm_hit(float x, float y, float w, float h, const float* tabs, int ntabs, int tab0, int prev, int next,
                  int n, const char* kind, const float* knob, int top, int* idx) {
    float ty0 = SM_BY + SM_BARH, ty1 = ty0 + SM_TABH, bs = SM_BARH - 28;
    int j;
    *idx = -1;
    if (x < 0 || y < 0 || x >= w || y >= h) return SMH_OUT;
    if (x >= w - 100 - bs && x < w - 100 && y >= SM_BY + 14 && y < SM_BY + 14 + bs) return SMH_CLOSE;
    if (y >= ty0 && y < ty1) {
        if (prev && x >= 80 && x < 190) return SMH_PREV;
        if (next && x >= w - 190 && x < w - 80) return SMH_NEXT;
        for (j = 0; j < ntabs; j++) if (x >= tabs[2 * j] && x < tabs[2 * j + 1]) { *idx = tab0 + j; return SMH_TAB; }
        return SMH_IN;
    }
    if (n > SM_VIS && x >= SM_SBLANE && x < w - 70 && y >= SM_TOP && y < SM_TOP + SM_SBLEN) {
        float ty = sm_sb_y(top, n);
        return y < ty ? SMH_PGUP : y < ty + sm_sb_len(n) ? SMH_THUMB : SMH_PGDN;
    }
    if (y >= SM_TOP && y < SM_TOP + (n < SM_VIS ? n : SM_VIS) * SM_RH && x >= 70 && x < w - 70) {
        int i = (int)((y - SM_TOP) / SM_RH) + top;
        if (i >= n) return SMH_IN;
        *idx = i;
        if (kind[i] == 'h') return SMH_IN;
        if (kind[i] == 's' && x >= knob[i] - SM_GRAB && x < knob[i] + SM_KNOB_W + SM_GRAB) return SMH_KNOB;
        if (kind[i] == 'c' && x >= SM_SX0 && x < SM_SX0 + 70) return SMH_LEFT;
        if (kind[i] == 'c' && x >= SM_SX1 - 70 && x < SM_SX1) return SMH_RIGHT;
        if (kind[i] == 'w' && x >= SM_SX0 && x < SM_SX0 + 110) return SMH_OFF;
        if (kind[i] == 'w' && x >= SM_SX0 + 110 && x < SM_SX0 + 220) return SMH_ON;
        return SMH_ROW;
    }
    return SMH_IN;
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

/* the next row Up / Down lands on: headings are skipped (kind 'h'); wraps around */
static int sm_next_sel(const char* kind, int n, int sel, int dir) {
    int k;
    for (k = 0; k < n; k++) {
        sel = (sel + dir + n) % n;
        if (kind[sel] != 'h') return sel;
    }
    return sel;
}

/* ---- the Text page (2026-12-16, user: groups at the left, presets; LAUNCHER_PLAN 12.13). Its rows are the sizes
   (0 .. ST_NTEXT - 1, in ts_key's order) and ST_PRESET after them. At the left the groups: "All text" (the presets,
   and under Custom the base size), then every size that follows Size directly; at the right the rows of the group the
   selected row is in: the group's own size as a heading, under it the sizes that follow it. Up / Down walk through
   all of them in that order, so the group changes by itself. Nothing is redrawn for another group: every label is
   in the texture. */
#define ST_PRESET  ST_NTEXT
#define SM_GX0     80            /* the groups' column */
#define SM_GX1     400
#define SM_GY      (SM_TOP + 10)
#define SM_GP      120           /* pitch and height of a group */
#define SM_GH      110
#define SM_TLX     450           /* the rows' labels */
#define SM_TX0     900           /* their sliders */
#define SM_TX1     1290
#define SM_TRP     96            /* the rows' pitch */
#define SM_CARDY   (SM_TOP + 130)
#define SM_CARDW   184           /* the presets' buttons */
#define SM_CARDH   170
#define SM_CARDP   204
/* the group size i is in (0 = All text) */
static int sm_tgrp(int i) {
    int k, g = 0;
    if (i <= 0 || i >= ST_NTEXT) return 0;
    while (st_text[i].parent > 0) i = st_text[i].parent;
    for (k = 1; k <= i; k++) if (st_text[k].parent == 0) g++;
    return g;
}
static int sm_tgrps(void) { return sm_tgrp(ST_NTEXT - 1) + 1; }
/* group g's k-th row (0 = its heading); -1 none. The base size only with Custom: a preset has its own */
static int sm_tgrp_row(int g, int k, int custom) {
    int i;
    if (!g) return k == 0 ? ST_PRESET : k == 1 && custom ? 0 : -1;
    for (i = 1; i < ST_NTEXT; i++) if (sm_tgrp(i) == g && k-- == 0) return i;
    return -1;
}
/* the middle of a group's k-th row */
static float sm_trow_y(int g, int k) { return k == 0 ? SM_TOP + 50 : !g ? SM_CARDY + SM_CARDH + 80 : SM_TOP + 160 + (k - 1) * SM_TRP; }
/* the next row Up / Down lands on: the presets, the base size (Custom), then the sizes; wraps around */
static int sm_tnext(int sel, int dir, int custom) {
    int n = ST_NTEXT + 1, at = sel == ST_PRESET ? 0 : sel + 1;
    do at = (at + dir + n) % n; while (at == 1 && !custom);
    return at ? at - 1 : ST_PRESET;
}
/* what the pointer is on there (layout pixels): a group, a preset's button (*idx = which), a row or its knob */
static int sm_text_hit(float x, float y, int g, int custom, const float* knob, int* idx) {
    int k, i;
    *idx = -1;
    if (y < SM_TOP || y >= SM_INFO_Y) return SMH_IN;
    if (x >= SM_GX0 && x < SM_GX1) {
        k = y < SM_GY ? -1 : (int)((y - SM_GY) / SM_GP);
        if (k >= 0 && k < sm_tgrps() && y - SM_GY - k * SM_GP < SM_GH) { *idx = k; return SMH_GROUP; }
        return SMH_IN;
    }
    if (x < SM_TLX - 30 || x >= SM_PW - 70) return SMH_IN;
    if (!g && y >= SM_CARDY && y < SM_CARDY + SM_CARDH) {
        k = x < SM_TLX ? -1 : (int)((x - SM_TLX) / SM_CARDP);
        if (k >= 0 && k < TP_N && x - SM_TLX - k * SM_CARDP < SM_CARDW) { *idx = k; return SMH_CARD; }
        return SMH_IN;
    }
    for (k = 0; (i = sm_tgrp_row(g, k, custom)) >= 0; k++) {
        float d = y - sm_trow_y(g, k);
        if (d < -44 || d >= 44) continue;
        *idx = i;
        return i != ST_PRESET && x >= knob[i] - SM_GRAB && x < knob[i] + SM_KNOB_W + SM_GRAB ? SMH_KNOB : SMH_ROW;
    }
    return SMH_IN;
}
/* the sizes group g shows under its name: the smallest and the largest (its heading only when it is alone) */
static void sm_trange(const int* val, const signed char* par, int g, int* lo, int* hi) {
    int k, i, v;
    *lo = 99999; *hi = 0;
    for (k = sm_tgrp_row(g, 1, 1) >= 0 ? 1 : 0; (i = sm_tgrp_row(g, k, 1)) >= 0; k++) {
        v = sm_eff(val, par, i);
        if (v < *lo) *lo = v;
        if (v > *hi) *hi = v;
    }
}

#define SM_TABS_SHOWN 5          /* tabs in view at most */
#define SM_ROWS       32         /* rows on a page at most */

/* the panel on a screen sw x sh: s screen pixels per layout pixel (the layout is made for 2160
   lines), its top-left corner centred and on whole pixels (C5: tested at 1080p, 1440p, 4K, 16:10, 4:3) */
static void sm_place(int sw, int sh, float* s, float* x0, float* y0) {
    *s = sh / 2160.0f;
    *x0 = (float)(int)((sw - SM_PW * *s) * 0.5f);
    *y0 = (float)(int)((sh - SM_H * *s) * 0.5f);
}
#ifndef SM_TEST
/* ---------------------------------------------------------------- in the game */
__declspec(dllimport) BOOL  WINAPI WritePrivateProfileStringA(const char*, const char*, const char*, const char*);
__declspec(dllimport) void* WINAPI GetForegroundWindow(void);
__declspec(dllimport) DWORD WINAPI GetWindowThreadProcessId(void*, DWORD*);
static int   g_smOpen, g_smSel, g_smRendered, g_smUploaded, g_smSaved;   /* g_smBlock: dinput_mouse.inc */
static int   g_smPage = -1, g_smWin, g_smSelP[SM_NPAGES];  /* open page (first time: Text), first tab in view, each page's row */
/* the open page's rows (sm_load_page) */
static int   g_smN, g_smVal[SM_ROWS], g_smLo[SM_ROWS], g_smHi[SM_ROWS], g_smDef[SM_ROWS], g_smStep[SM_ROWS];
static signed char g_smPar[SM_ROWS];
static char  g_smUnit[SM_ROWS], g_smFollow[SM_ROWS];       /* g_smFollow: a text size (0 = follows its parent) */
static char  g_smKind[SM_ROWS], g_smNext[SM_ROWS], g_smFlags[SM_ROWS];   /* kind ('h' 's' 'w' 'c'); applies at the next start only; SM_EXP */
static char  g_smFile[SM_ROWS];                            /* 0 or SM_DXW: the row's file (M2d D2) */
static const char* g_smDesc[SM_ROWS];                      /* a row's own description (DXWrapper's rows), else 0 */
static char  g_smDxw[700];                                 /* dxwrapper.ini next to SoulbringerModern.ini; empty = none there */
static char  g_smRaw[SM_ROWS][16];                         /* a choice's ini text when it is none of its options (g_smVal -1) */
static const char* g_smSec[SM_ROWS];
static const char* g_smKey[SM_ROWS];
static const char* g_smLab[SM_ROWS];                       /* 0: the key made readable (sm_pretty) */
static const char* g_smOpts[SM_ROWS];
/* undo: each key's text in the ini before its first change since the menu opened, on any page */
typedef struct { const char* sec; const char* key; char old[16]; char file; } SmUndo;
#define SM_UNDO 96
static SmUndo g_smUndo[SM_UNDO];
static int   g_smNUndo;
static DWORD g_smKeys[11][2];    /* up, down, left, right, delete, backspace, menu key, escape, previous page, next page, enter */
static int   g_smWasDown;        /* the menu key / Escape held at the last frame */
/* the mouse (C4, LAUNCHER_PLAN 12.9): the game's cursor as placed this frame (drawn again over the
   panel), the tab strip's spans as drawn, a knob being dragged */
static float g_smCurV[48];
static DWORD g_smCurB, g_smCurM, g_smCurA3;
static int   g_smCurHave, g_smCurNew, g_smCurLogged;   /* a cursor seen since the menu opened; one this frame (to draw); its depth logged */
static float g_smTabSpan[2 * SM_TABS_SHOWN];
static int   g_smTabN, g_smTabPrev, g_smTabNext;
static int   g_smCloseDown, g_smCloseHot;   /* the close button pressed (and the pointer still on it): drawn pressed, closes on release */
static int   g_smDrag = -1, g_smDragV, g_smDragA, g_smLastL, g_smMouseHeld, g_smLastHit = -1, g_smLastIdx;
static float g_smGrab, g_smPX = -1, g_smPY = -1;
static DWORD g_smDragT;
static int   g_smText;           /* the open page is the Text page */
static int   g_smCust[SM_ROWS];  /* its sizes as the ini's own keys have them (Custom); g_smVal: the ones in use (the preset's) */
static int   g_smHotG = -1, g_smHotC = -1;   /* the group / the preset under the pointer */
static int   g_smTop;            /* the first row in view (the scroll bar) */
static int   g_smBar, g_smBarLit; /* the thumb held; the pointer on it */
static float g_smBarY, g_smBarGrab;   /* while held: its top, where it was taken */
static int   g_smBarArt;         /* the scroll bar's art is in (else plain) */
static int   g_smArt;            /* 0 not read, 1 the game's pages copied in, -1 missing (plain panel) */
static int   g_smScrH;           /* screen height the strips were rendered for */
static float g_smR = 1.0f;       /* strips rendered at r x their screen size (r < 1 only when they do not fit) */
typedef struct { short x, y, w, h; } SmStrip;
static SmStrip g_smTab[SM_NPAGES], g_smQ, g_smE, g_smLabel[SM_ROWS], g_smValue[SM_ROWS];
static SmStrip g_smAllT, g_smYours, g_smYourSz, g_smRel, g_smCard[TP_N], g_smPSub[TP_N];   /* the Text page: "All text", "your screen", the presets' names (on the buttons, under "All text") and their notes */
static SmStrip g_smNotInst;      /* "not installed" (D3): only drawn on a page with DXWrapper rows and no dxwrapper.ini */
static SmStrip g_smOff, g_smOn, g_smNextS, g_smTitle, g_smTitle2;   /* C3: "Soulbringer Modern" "settings" */                 /* a switch's halves; the "next start" tag */
/* numbers (C2: one strip of digits instead of a strip per row, so the info area fits): the glyphs
   of SM_DIGITS at gaps, each one's x in the strip and advance (screen pixels) */
#define SM_DIGITS "0123456789% pxsMB-"   /* M2d D1: "MB" for the Textures page; "-": the Text page's ranges */
typedef struct { SmStrip st; short x[sizeof SM_DIGITS], a[sizeof SM_DIGITS]; int d; } SmDigs;   /* d: the strip's shadow offset (texels) */
static SmDigs  g_smDig, g_smDigS;   /* every page's numbers; the Text page's small ones (its own strip) */
/* the info area (C2): the selected row's name, tags, up to three description lines (each one or two
   strips: a strip is at most the atlas wide), key prompts */
#define SM_TAGS 4
#define SM_KP   8
typedef struct { char arr[2]; SmStrip cap[2]; int ncap; SmStrip lab; } SmKeyP;   /* arr: 'L' 'R' 'U' 'D' a drawn arrow, 0 = cap[k] text */
/* the info area's strips as one set (LAUNCHER_PLAN 12.11, 2026-12-11): the set on screen (g_smI) and, after a
   part redraw whose upload waits for the next frame, the new set (g_smHeld) that replaces it at that upload:
   until then the texture still holds the old strips' pixels, so the screen draws the old set */
typedef struct {
    SmStrip name, tag[SM_TAGS], desc[3][2], def;   /* def: the "default: ..." tag (w 0: none) */
    DWORD   tagc[SM_TAGS];
    int     ntag, ndesc, descd, nkp, row;          /* descd: a description strip's padding after its last pen (texels); row: the row drawn */
    SmKeyP  kp[SM_KP];
} SmInfo;
static SmInfo  g_smI, g_smHeld;
static int     g_smHeldOn;       /* g_smHeld (and g_smHeldVal, the choices' value strips) wait for the upload */
static int     g_smUpWait;       /* a part redraw this frame: its upload in the next frame (two shorter frames, not one long one) */
static int     g_smInfoRow = -1; /* the row the newest info strips were drawn for (g_smHeld's while it waits, else g_smI's) */
static int     g_smSelNow;       /* the selected row changed by a key or a click: its info area at once (the pointer: after SM_HOVER_MS) */
#define SM_HOVER_MS 100
#define g_smIName  g_smI.name
#define g_smITag   g_smI.tag
#define g_smITagC  g_smI.tagc
#define g_smIDesc  g_smI.desc
#define g_smNTag   g_smI.ntag
#define g_smNDesc  g_smI.ndesc
#define g_smIDescD g_smI.descd
#define g_smKP     g_smI.kp
#define g_smNKP    g_smI.nkp
/* the tag words every row may show, drawn once with the strips every page shares: a value change of the row
   on screen then only picks tags (sm_info_tags), it draws nothing */
static SmStrip g_smTagS[4];      /* "changed", "experimental", "next start", "DXWrapper not installed" */
static SmStrip g_smHeldVal[SM_ROWS];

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
    g_smBarArt = g_smArt > 0 && sm_read_art("exatru.b16", SM_SB_SX, SM_SB_SY, SM_SB_W, SM_SB_H, SM_SB_X, SM_SB_Y);
    LOG("settings menu: %s\r\n", g_smArt > 0 ? "frame and sliders from the game's qu.b16 and optblu.b16" : "plain panel (game pages missing)");
}

/* letter widths remembered per face and size while the menu is open (session 15352: 1662 GDI
   measurements, about 18 us each, were 48 of a redraw's 59 ms; the same letters measured again and
   again by the wrap). Only what the menu uses: the advance and the left offset. 8 sizes, 10 KB. */
#define SM_MC 8
typedef struct { const FrCtx* c; int em; short adv[256], ox[256]; unsigned char st[256]; } SmMetC;   /* st: 0 unknown, 1 known, 2 not in the face */
static SmMetC g_smMc[SM_MC];
static int    g_smMcNext;
static void sm_met_clear(void) { int k; for (k = 0; k < SM_MC; k++) g_smMc[k].c = 0; g_smMcNext = 0; }
static int sm_met(FrCtx* c, int em, int code, FpgMet* m) {
    SmMetC* e = 0; int k;
    code &= 0xFF;
    for (k = 0; k < SM_MC; k++) if (g_smMc[k].c == c && g_smMc[k].em == em) { e = &g_smMc[k]; break; }
    if (!e) {
        e = &g_smMc[g_smMcNext]; g_smMcNext = (g_smMcNext + 1) % SM_MC;
        e->c = c; e->em = em;
        for (k = 0; k < 256; k++) e->st[k] = 0;
    }
    if (!e->st[code]) {
        FpgMet g;
        if (fr_met(c, em, code, &g)) { e->adv[code] = (short)g.adv; e->ox[code] = (short)g.ox; e->st[code] = 1; }
        else e->st[code] = 2;
    }
    if (e->st[code] != 1) return 0;
    m->adv = e->adv[code]; m->ox = e->ox[code]; m->bbx = m->bby = m->oy = 0;
    return 1;
}
/* glyph coverage composited over the atlas: colour rgb, at most amax (0-255), clipped to the strip */
static void sm_put(int x0, int y0, const unsigned char* cov, int cw, int ch, DWORD rgb, int amax, int cx0, int cy0, int cx1, int cy1) {
    int x, y;
    for (y = 0; y < ch; y++)
        for (x = 0; x < cw; x++) {
            int X = x0 + x, Y = y0 + y, c = cov[y * cw + x], sa, da, oa, k;
            DWORD d, o = 0;
            if (!c || X < cx0 || Y < cy0 || X >= cx1 || Y >= cy1) continue;
            sa = c == 255 ? amax : c * amax / 255;
            d = g_enPix[Y * SM_SIDE + X]; da = (int)(d >> 24);
            /* the common cases without divisions (session 11632: about 50 us a glyph): an opaque
               pixel, or one over an empty texel */
            if (sa == 255 || !da) { g_enPix[Y * SM_SIDE + X] = ((DWORD)sa << 24) | (rgb & 0xFFFFFFu); continue; }
            oa = sa + da * (255 - sa) / 255;
            for (k = 0; k < 24; k += 8) {
                int s = (int)((rgb >> k) & 0xFF), t = (int)((d >> k) & 0xFF);
                o |= (DWORD)((s * sa + t * da * (255 - sa) / 255) / (oa ? oa : 1)) << k;
            }
            g_enPix[Y * SM_SIDE + X] = ((DWORD)oa << 24) | o;
        }
}
/* one strip of text (white with a dark shadow; tinted by the vertex colour) packed into the atlas */
/* rows of the texture written since the last upload (only they are uploaded: a changed row of the
   menu redraws its strips, not the page) */
static int g_smDirty0 = SM_SIDE, g_smDirty1;
static void sm_dirty(int x, int y, int w, int h) {
    int yy, xx;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    for (yy = y; yy < y + h && yy < SM_SIDE; yy++) for (xx = x; xx < x + w && xx < SM_SIDE; xx++) g_enPix[yy * SM_SIDE + xx] = 0;   /* an earlier strip's pixels */
    if (y < g_smDirty0) g_smDirty0 = y;
    if (y + h > g_smDirty1) g_smDirty1 = y + h;
}
/* a strip's place cleared with what no live strip uses around it (session 14564: dots before small
   strips, an earlier larger strip's pixels picked up by the texture filter): the 2-pixel gaps left and
   right (not left of a shelf's start: the art is there), the shelf's rows below the strip and the
   gap under it, and the row above (not above the first text row: the EAX message) */
static void sm_clear_strip(int x, int y, int w, int h) {
    int l = x != 0 && x != SM_PRE_X ? 2 : 0, u = y > SM_TXT_Y ? 1 : 0, hh = g_smShelfH + 2 > h ? g_smShelfH + 2 : h;
    if (x + w + 2 <= SM_SIDE) w += 2;
    sm_dirty(x - l, y - u, w + l, hh + u);
}
static int sm_strip(FrCtx* c, int em, const char* s, SmPack* pk, SmStrip* st) {
    static unsigned char cov[FPG_MAXW * FPG_MAXW];
    int i, w = 0, h = em * 3 / 2, base = em * 11 / 10, d = em / 16 + 1, x, y, pen;
    st->w = 0; st->h = 0;
    if (!s[0]) return 1;
    for (i = 0; s[i]; i++) { FpgMet m; if (sm_met(c, em, (unsigned char)s[i], &m)) w += m.adv; }
    w += d + 2;
    if (!sm_pack(pk, w, h + d, &x, &y)) return 0;
    st->x = (short)x; st->y = (short)y; st->w = (short)w; st->h = (short)(h + d);
    sm_clear_strip(x, y, w, h + d);
    if (!fr_size(c, em)) return 0;   /* the bitmaps below are drawn at the selected size (sm_met may not have selected it) */
    for (pen = 1, i = 0; s[i]; i++) {
        FpgMet m; int cw, ch, top;
        if (!sm_met(c, em, (unsigned char)s[i], &m)) continue;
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
    for (i = 0; x->s[i]; i++) { FpgMet m; if (sm_met(x->c, em, (unsigned char)x->s[i], &m)) w += m.adv; }
    return (w + em / 16 + 3) / x->sc;
}
static const char* const sm_uncial_fb[2] = { "Palatino Linotype", "Book Antiqua" };
static const char* const sm_text_fb[2] = { "Constantia", "Georgia" };
/* where a row's label starts (layout pixels): headings at 110, rows indented by their depth */
static float sm_sx0(int i) { (void)i; return g_smText ? SM_TX0 : SM_SX0; }   /* a slider's ends */
static float sm_sx1(int i) { (void)i; return g_smText ? SM_TX1 : SM_SX1; }
static float sm_label_x(int i) {
    if (g_smText) return SM_TLX + (i < ST_NTEXT && sm_depth(g_smPar, i) > 2 ? 34.0f : 0.0f);
    return g_smKind[i] == 'h' ? 110.0f : 156.0f;
}
static int sm_custom(void) { return g_smVal[ST_PRESET] < 0 || g_smVal[ST_PRESET] == TP_CUSTOM; }   /* the Text page: no preset */
static int sm_list_n(void) { return g_smText ? 0 : g_smN; }   /* the rows the scrolling list has (the Text page is none) */
/* the value a row shows: a text size its own or what it follows, anything else its value in range */
static int sm_row_eff(int i) {
    if (g_smFollow[i]) return sm_eff(g_smVal, g_smPar, i);
    return g_smVal[i] < g_smLo[i] ? g_smLo[i] : g_smVal[i] > g_smHi[i] ? g_smHi[i] : g_smVal[i];
}
/* the digits strip: SM_DIGITS with a gap after each glyph, so a glyph and its shadow can be cut out alone */
static int sm_digits(FrCtx* c, int em, SmPack* pk, SmDigs* q) {
    static unsigned char cov[FPG_MAXW * FPG_MAXW];
    int i, w = 1, h = em * 3 / 2, base = em * 11 / 10, d = em / 16 + 1, gap = em / 4 + d, x, y, pen;
    const char* s = SM_DIGITS;
    for (i = 0; s[i]; i++) { FpgMet m; if (sm_met(c, em, (unsigned char)s[i], &m)) w += m.adv + gap; }
    if (!sm_pack(pk, w, h + d, &x, &y)) return 0;
    q->st.x = (short)x; q->st.y = (short)y; q->st.w = (short)w; q->st.h = (short)(h + d); q->d = d;
    sm_clear_strip(x, y, w, h + d);
    if (!fr_size(c, em)) return 0;
    for (pen = 1, i = 0; s[i]; i++) {
        FpgMet m; int cw, ch, top;
        q->x[i] = (short)pen; q->a[i] = 0;
        if (!sm_met(c, em, (unsigned char)s[i], &m)) continue;
        q->a[i] = (short)m.adv;
        if (s[i] != ' ' && fr_glyph(c, (unsigned char)s[i], cov, &cw, &ch, &top)) {
            sm_put(x + pen + m.ox + d, y + base - top + d, cov, cw, ch, 0x000000u, 220, x + pen - gap / 2, y, x + pen + m.adv + gap / 2, y + h + d);
            sm_put(x + pen + m.ox, y + base - top, cov, cw, ch, 0xFFFFFFu, 255, x + pen - gap / 2, y, x + pen + m.adv + gap / 2, y + h + d);
        }
        pen += m.adv + gap;
    }
    return 1;
}
/* the file a row lives in (M2d D2); dxwrapper.ini only when it is there (sm_dxw_path), else an
   empty name: nothing read from it (the defaults shown) and nothing written, so the menu never
   makes a dxwrapper.ini of its own (a player's own ddraw.dll, DXWrapper not installed) */
static const char* sm_ini(char file) { return file == SM_DXW ? g_smDxw : g_lsIni; }
/* a row whose file is not there (D3, LAUNCHER_PLAN 12.12: DXWrapper not installed, a player's own ddraw.dll):
   drawn dimmed with "not installed", its value DXWrapper's default, keys and clicks change nothing */
static int sm_row_off(int i) { return g_smFile[i] && !sm_ini(g_smFile[i])[0]; }
static void sm_dxw_path(void) {
    int i, d = -1;
    HANDLE f;
    for (i = 0; g_lsIni[i]; i++) if (g_lsIni[i] == '\\' || g_lsIni[i] == '/') d = i;
    g_smDxw[0] = 0;
    if (d < 0 || d + 15 >= (int)sizeof g_smDxw) return;
    for (i = 0; i <= d; i++) g_smDxw[i] = g_lsIni[i];
    wsprintfA(g_smDxw + d + 1, "dxwrapper.ini");
    f = CreateFileA(g_smDxw, 0x80000000 /*GENERIC_READ*/, 3, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (f == (HANDLE)-1) { LOG("settings menu: no dxwrapper.ini in the game folder - the DXWrapper rows change nothing\r\n"); g_smDxw[0] = 0; return; }
    CloseHandle(f);
}
/* the comment block above [sec] key in the ini file at path (sm_desc_line); 0 when the file has no
   such key or nothing above it */
static int sm_desc_file(const char* path, SmDesc* d, const char* sec, const char* key) {
    char buf[512], line[400];
    HANDLE f; DWORD got; int ln = 0, k;
    sm_desc_begin(d, sec, key);
    f = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 3, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (f == (HANDLE)-1) return 0;
    while (!d->found && ReadFile(f, buf, sizeof buf, &got, 0) && got) {
        for (k = 0; k < (int)got && !d->found; k++) {
            if (buf[k] == '\n') { sm_desc_line(d, line, ln); ln = 0; }
            else if (ln < (int)sizeof line) line[ln++] = buf[k];
        }
    }
    if (!d->found && ln) sm_desc_line(d, line, ln);
    CloseHandle(f);
    return d->found && d->cur[0];
}
/* the description of [sec] key from the comments in the player's ini, shown as text (sm_desc_text; a
   choice: the line of its value). An ini from an older version lacks newer keys, and a key the menu
   added has no comment (2026-12-24): then SoulbringerModern\default_settings.ini, the shipped ini as
   it came in the zip. Empty when neither has one. */
static __attribute__((noinline)) void sm_info_desc(int i, char* out, int n) {
    static SmDesc d;
    char v[24], sh[40], def[640];
    out[0] = 0;
    if (g_smDesc[i]) {           /* a row with its own description (DXWrapper's: its file has none) */
        if (g_smKind[i] == 'c' && g_smVal[i] >= 0 && sm_opt(g_smOpts[i], g_smVal[i], v, sizeof v, sh, sizeof sh)) sm_desc_text(g_smDesc[i], g_smKey[i], v, sh, out, n);
        else sm_desc_text(g_smDesc[i], g_smKey[i], 0, 0, out, n);
        return;
    }
    if (!sm_desc_file(g_lsIni, &d, g_smSec[i], g_smKey[i])) {
        wsprintfA(def, "%sSoulbringerModern\\default_settings.ini", g_dir);
        if (!sm_desc_file(def, &d, g_smSec[i], g_smKey[i])) return;
    }
    if (g_smKind[i] == 'c' && g_smVal[i] >= 0 && sm_opt(g_smOpts[i], g_smVal[i], v, sizeof v, sh, sizeof sh)) sm_desc_text(d.cur, g_smKey[i], v, sh, out, n);
    else sm_desc_text(d.cur, g_smKey[i], 0, 0, out, n);
}
/* a substring's width in layout pixels (sm_wrap) */
typedef struct { FrCtx* c; int em; float sc; } SmSubW;
static float sm_sub_w(const char* s, int n, void* p) {
    SmSubW* x = (SmSubW*)p; int i, w = 0;
    for (i = 0; i < n; i++) { FpgMet m; if (sm_met(x->c, x->em, (unsigned char)s[i], &m)) w += m.adv; }
    return w / x->sc;
}
static void sm_copy(char* o, const char* s, int n, int cap) { int k; for (k = 0; k < n && k < cap - 1 && s[k]; k++) o[k] = s[k]; o[k] = 0; }
/* the pieces of a redraw, timed (Log=1): one `redraw` line each (sm_ph_line) */
enum { SMP_VALUES, SMP_NAME, SMP_READ, SMP_WRAP, SMP_DESC, SMP_KEYS, SMP_N };
static unsigned g_smPh[SMP_N];
static unsigned sm_t0(void);
static unsigned sm_us_since(unsigned t0);
#define SM_PH(k, t) do { unsigned t1_ = sm_t0(); g_smPh[k] += sm_us_since(t); t = t1_; } while (0)
/* the info area's strips for the selected row (s: screen pixels per layout pixel) */
/* row i's tags from its "default: ..." strip and the shared tag words (no drawing): default, changed,
   experimental, then DXWrapper not installed or next start */
static void sm_info_tags(SmInfo* f, int i) {
    int n = 0;
    if (f->def.w) { f->tag[n] = f->def; f->tagc[n++] = 0xC8AE78u; }
    if (g_smFollow[i] ? g_smVal[i] != 0 && sm_custom() : g_smVal[i] != g_smDef[i]) { f->tag[n] = g_smTagS[0]; f->tagc[n++] = 0xECC46Eu; }
    if (g_smFlags[i] & SM_EXP) { f->tag[n] = g_smTagS[1]; f->tagc[n++] = 0xD2783Cu; }
    if (sm_row_off(i)) { f->tag[n] = g_smTagS[3]; f->tagc[n++] = 0xD2783Cu; }
    else if (g_smNext[i]) { f->tag[n] = g_smTagS[2]; f->tagc[n++] = 0xD2783Cu; }
    f->ntag = n;
}
static __attribute__((noinline)) int sm_render_info(FrCtx* cu, FrCtx* ct, float s, SmPack* pk) {
    static char desc[600];
    char t[96], v[24];
    int i = g_smSel, ok, k, em;
    unsigned tp = sm_t0();
    g_smNTag = g_smNDesc = g_smNKP = 0; g_smIName.w = 0; g_smI.def.w = 0;
    g_smI.row = g_smInfoRow = i;
    if (i < 0 || i >= g_smN || g_smKind[i] == 'h') return 1;
    /* name */
    if (g_smLab[i]) sm_copy(t, g_smLab[i], 64, sizeof t); else sm_pretty(g_smKey[i], t, sizeof t);
    if ((g_smFlags[i] & SM_NAMEV) && g_smOpts[i]) { int k0 = 0; while (t[k0]) k0++; t[k0++] = ':'; t[k0++] = ' '; sm_copy(t + k0, g_smOpts[i], 24, sizeof t - k0); }
    ok = sm_strip(cu, (int)(46 * s + 0.5f), t, pk, &g_smIName);
    /* tags: default, changed, experimental, next start */
    if (g_smFollow[i]) {
        if (g_smPar[i] >= 0) { char pn[40]; if (g_smLab[g_smPar[i]]) sm_copy(pn, g_smLab[g_smPar[i]], 32, sizeof pn); else sm_pretty(g_smKey[g_smPar[i]], pn, sizeof pn); wsprintfA(t, i == ST_JTITLES ? "default: 1.5 x %s" : "default: follows %s", pn); }
        else wsprintfA(t, "default: 100 %%");
    } else if (g_smKind[i] == 'w') wsprintfA(t, "default: %s", g_smDef[i] ? "On" : "Off");
    else if (g_smKind[i] == 'c') { char sh[40]; sh[0] = 0; sm_opt(g_smOpts[i], g_smDef[i], v, sizeof v, sh, sizeof sh); wsprintfA(t, "default: %s", sh); }
    else { char nb[16]; wsprintfA(nb, sm_ufmt(g_smUnit[i]), g_smDef[i]); wsprintfA(t, "default: %s", nb); }
    if (ok && g_smKind[i] != 'a') ok = sm_strip(ct, (int)(28 * s + 0.5f), t, pk, &g_smI.def);
    if (ok) sm_info_tags(&g_smI, i);   /* the other tags: shared strips */
    /* description: up to three lines; a line wider than the atlas in two strips */
    if (ok) {
        int st[3], le[3], dots, nl;
        SmSubW sw;
        SM_PH(SMP_NAME, tp);
        sm_info_desc(i, desc, sizeof desc);
        SM_PH(SMP_READ, tp);
        em = (int)(33 * s + 0.5f); sw.c = ct; sw.em = em; sw.sc = s; g_smIDescD = em / 16 + 3;   /* sm_strip: d + 2, d = em / 16 + 1 */
        nl = desc[0] ? sm_wrap(desc, SM_PW - 220, sm_sub_w, &sw, 3, st, le, &dots) : 0;
        SM_PH(SMP_WRAP, tp);
        for (k = 0; ok && k < nl; k++) {
            char lb[300]; int n = le[k], cut = -1, j;
            sm_copy(lb, desc + st[k], n, sizeof lb - 4);
            n = 0; while (lb[n]) n++;
            if (k == nl - 1 && dots) { lb[n++] = '.'; lb[n++] = '.'; lb[n++] = '.'; lb[n] = 0; }
            g_smIDesc[k][1].w = 0;
            if (sm_sub_w(lb, n, &sw) * s > SM_SIDE - 8) {   /* too wide for one strip: split at the last space that keeps the first
                   part within a texture row (M2d, 2026-12-11; split in the middle, two ~670-texel halves could never share a shelf,
                   and a long description no longer fit with 7 tabs: text drawn at 90 %); the short rest shares a shelf */
                int w = 0;
                for (j = 0; j < n; j++) {
                    FpgMet m;
                    if (sm_met(ct, em, (unsigned char)lb[j], &m)) w += m.adv;
                    if (lb[j] == ' ' && w + g_smIDescD + 8 <= SM_SIDE) cut = j;   /* the first part keeps its space */
                }
            }
            if (cut > 0) {
                char a[300];
                sm_copy(a, lb, cut + 1, sizeof a);   /* the first part keeps its space */
                ok = sm_strip(ct, em, a, pk, &g_smIDesc[k][0]) && sm_strip(ct, em, lb + cut + 1, pk, &g_smIDesc[k][1]);
            } else ok = sm_strip(ct, em, lb, pk, &g_smIDesc[k][0]);
        }
        g_smNDesc = nl;
        SM_PH(SMP_DESC, tp);
    }
    /* key prompts, fitted to the row's kind */
    if (ok) {
        static const char* const lab[8] = { 0, "fine", "follow", "change", "switch", "choose", "category", "undo" };
        int item[8], ni = 0;
        char kn[8];
        if (g_smKind[i] == 's') { item[ni++] = 0; item[ni++] = 1; if (g_smFollow[i]) item[ni++] = 2; }
        else if (g_smKind[i] != 'a') item[ni++] = g_smKind[i] == 'c' ? 3 : 4;
        item[ni++] = 5; item[ni++] = 6; if (g_smKind[i] != 'a') item[ni++] = 7; item[ni++] = 8;
        wsprintfA(kn, "F%d", g_cfgMenuKey - 0x6F);
        for (k = 0; ok && k < ni && k < SM_KP; k++) {
            SmKeyP* q = &g_smKP[k]; int c = item[k];
            const char* l = c == 8 ? "close" : lab[c];
            q->ncap = 1; q->arr[0] = q->arr[1] = 0; q->cap[0].w = q->cap[1].w = 0;
            if (c == 0 || c == 3 || c == 4) { q->ncap = 2; q->arr[0] = 'L'; q->arr[1] = 'R'; }
            else if (c == 5) { q->ncap = 2; q->arr[0] = 'U'; q->arr[1] = 'D'; }
            else if (c == 6) { q->ncap = 2; q->cap[0] = g_smQ; q->cap[1] = g_smE; }
            else ok = sm_strip(ct, (int)(28 * s + 0.5f), c == 1 ? "Shift" : c == 2 ? "Del" : c == 7 ? "Backspace" : kn, pk, &q->cap[0]);
            if (c == 0) { wsprintfA(t, "-%d / +%d", g_smStep[i], g_smStep[i]); l = t; }
            if (ok) ok = sm_strip(ct, (int)(28 * s + 0.5f), l, pk, &q->lab);
        }
        g_smNKP = k;
        SM_PH(SMP_KEYS, tp);
    }
    return ok;
}
/* every text strip into the atlas at the screen's size (r < 1 if they would not fit) */
/* the two faces, opened at the first render and kept until the menu closes (each render used to add
   the font files and open the faces again: a part of the delay at each change) */
/* timing (Log=1 only; measuring the menu's cost, session 22040): where a frame's time goes while the
   menu is open, one line a second. Microseconds from QueryPerformanceCounter. */
__declspec(dllimport) BOOL WINAPI QueryPerformanceCounter(void*);
__declspec(dllimport) BOOL WINAPI QueryPerformanceFrequency(void*);
typedef struct { unsigned n, sum, max; } SmTm;
enum { SMT_FRAME, SMT_GAP, SMT_DRAW, SMT_RENDER, SMT_PART, SMT_WRITE, SMT_APPLY, SMT_UPLOAD, SMT_N };
static SmTm     g_smTm[SMT_N];
static unsigned g_smTmDiv, g_smTmRows, g_smTmLast, g_smTmPrev;
static unsigned sm_t0(void) {
    unsigned q[2] = { 0, 0 };
    if (!g_cfgLog) return 0;
    if (!g_smTmDiv) { unsigned f[2] = { 0, 0 }; QueryPerformanceFrequency(f); g_smTmDiv = f[1] ? 0xFFFFFFFFu / 1000000u : f[0] / 1000000u; if (!g_smTmDiv) g_smTmDiv = 1; }
    QueryPerformanceCounter(q);
    return q[0];
}
static unsigned sm_us_since(unsigned t0) { return g_cfgLog && g_smTmDiv ? (sm_t0() - t0) / g_smTmDiv : 0; }
/* one line per redraw: its pieces in microseconds and the GDI work (font objects, metrics, bitmaps) */
static unsigned g_smGdi0[3];
static void sm_ph_begin(void) {
    int k;
    for (k = 0; k < SMP_N; k++) g_smPh[k] = 0;
    g_smGdi0[0] = g_frNSize; g_smGdi0[1] = g_frNMet; g_smGdi0[2] = g_frNGlyph;
}
static void sm_ph_line(const char* what, unsigned t0) {
    if (!g_cfgLog) return;
    LOG("settings menu: %s %u us: values %u, name and tags %u, ini read %u, wrap %u, description %u, key prompts %u; GDI %u font(s) made, %u metrics, %u bitmaps\r\n",
        what, sm_us_since(t0), g_smPh[SMP_VALUES], g_smPh[SMP_NAME], g_smPh[SMP_READ], g_smPh[SMP_WRAP], g_smPh[SMP_DESC], g_smPh[SMP_KEYS],
        g_frNSize - g_smGdi0[0], g_frNMet - g_smGdi0[1], g_frNGlyph - g_smGdi0[2]);
}
static void sm_tm(int k, unsigned t0) {          /* one measurement since t0 */
    unsigned us;
    if (!g_cfgLog) return;
    us = (sm_t0() - t0) / g_smTmDiv;
    g_smTm[k].n++; g_smTm[k].sum += us; if (us > g_smTm[k].max) g_smTm[k].max = us;
}
static void sm_tm_line(DWORD now) {             /* once a second while open */
    static const char* nm[SMT_N] = { "menu work", "frame gap", "panel draw", "full redraw", "part redraw", "ini write", "apply", "upload" };
    char b[600]; int k, o;
    if (!g_cfgLog || now - g_smTmLast < 1000) return;
    g_smTmLast = now;
    if (!g_smTm[SMT_FRAME].n) return;
    o = wsprintfA(b, "settings menu: timing %u frames", g_smTm[SMT_FRAME].n);
    for (k = 0; k < SMT_N; k++) {
        if (!g_smTm[k].n) continue;
        o += wsprintfA(b + o, "; %s %ux avg %u max %u us", nm[k], g_smTm[k].n, g_smTm[k].sum / g_smTm[k].n, g_smTm[k].max);
    }
    if (g_smTm[SMT_UPLOAD].n) o += wsprintfA(b + o, " (%u rows)", g_smTmRows);
    LOG("%s\r\n", b);
    for (k = 0; k < SMT_N; k++) g_smTm[k].n = g_smTm[k].sum = g_smTm[k].max = 0;
    g_smTmRows = 0;
}
static void sm_commit(void);     /* below: a slider value waiting to be written */
static FrCtx g_smCu, g_smCt;
static int   g_smFonts, g_smAu, g_smAt;
static char  g_smUp[700], g_smTp[700];
static int sm_fonts(void) {
    if (g_smFonts) return g_smCu.dc && g_smCt.dc;
    if (!fr_load()) return 0;
    wsprintfA(g_smUp, "%sSoulbringerModern\\fonts\\SoulbringerUncial-Regular.ttf", g_dir);
    wsprintfA(g_smTp, "%s%s", g_dir, FR_MGRN_FILE);
    g_smAu = fr_AddFontResourceExA(g_smUp, 0x10 /*FR_PRIVATE*/, 0);
    g_smAt = fr_AddFontResourceExA(g_smTp, 0x10, 0);
    fr_open_face(&g_smCu, "Soulbringer Uncial", 400, sm_uncial_fb, 2);
    fr_open_face(&g_smCt, FR_MGRN_FACE, 400, sm_text_fb, 2);
    g_smFonts = 1;
    return g_smCu.dc && g_smCt.dc;
}
static void sm_fonts_close(void) {
    if (!g_smFonts) return;
    sm_met_clear();
    fr_close(&g_smCu); fr_close(&g_smCt);
    if (g_smAu) fr_RemoveFontResourceExA(g_smUp, 0x10, 0);
    if (g_smAt) fr_RemoveFontResourceExA(g_smTp, 0x10, 0);
    g_smFonts = g_smAu = g_smAt = 0;
}
/* the strips that change with the selected row or a value: the choices' values and the info area */
static SmPack g_smPackS;          /* the packer after the page's fixed strips */
static int sm_render_dyn(float s, SmPack* pk) {
    char t[64];
    int i, ok = 1;
    unsigned tv = sm_t0();
    for (i = 0; ok && i < g_smN; i++) {
        if (g_smKind[i] != 'c' || g_smText) continue;   /* (the presets are buttons) */
        {
            char v[24];
            if (g_smVal[i] < 0 || !sm_opt(g_smOpts[i], g_smVal[i], v, sizeof v, t, sizeof t)) { int k; for (k = 0; g_smRaw[i][k]; k++) t[k] = g_smRaw[i][k]; t[k] = 0; }
            ok = sm_strip(&g_smCu, (int)(40 * s + 0.5f), t, pk, &g_smValue[i]);
        }
    }
    g_smPh[SMP_VALUES] += sm_us_since(tv);
    return ok && sm_render_info(&g_smCu, &g_smCt, s, pk);
}
static void sm_rows_used(const SmPack* pk) {   /* how much room is left: logged at each new high */
    static int most;
    if (pk->bottom > most) { most = pk->bottom; LOG("settings menu: texture rows used %d of %d (%s)\r\n", most - SM_TXT_Y, SM_SIDE - SM_TXT_Y, sm_pages[g_smPage].name); }
}
/* the strips of the page: tab names (the selected one larger), row labels; then the changing ones
   (sm_render_dyn). pk continues after the strips every page shares (g_smPackG). */
static SmPack g_smPackG;
static int sm_render_page_strips(float s, SmPack* pk) {
    char t[64];
    int i, ok = 1;
    {   /* only the tabs in view (2026-12-24: all nine names took the room of a page's row); the window
           moves only with the page, and every page change draws the page's strips again */
        int shown = SM_NPAGES < SM_TABS_SHOWN ? SM_NPAGES : SM_TABS_SHOWN, w = sm_tab_win(g_smPage, g_smWin, SM_NPAGES, shown);
        for (i = 0; i < SM_NPAGES; i++) g_smTab[i].w = 0;
        for (i = w; ok && i < w + shown; i++) ok = sm_strip(&g_smCu, (int)((i == g_smPage ? 42 : 38) * s + 0.5f), sm_pages[i].name, pk, &g_smTab[i]);
    }
    for (i = 0; ok && i < g_smN; i++) {
        char kd = g_smKind[i];
        if (g_smLab[i]) { int k; for (k = 0; g_smLab[i][k] && k < (int)sizeof t - 1; k++) t[k] = g_smLab[i][k]; t[k] = 0; }
        else sm_pretty(g_smKey[i], t, sizeof t);
        {
            int dp = g_smText && i < ST_NTEXT ? sm_depth(g_smPar, i) : 0;
            int head = g_smText && i && dp < 2;   /* a group's name, also at the left; the presets */
            int want = (int)((head ? 46 : kd == 'h' ? 46 : kd == 'a' ? 38 : !g_smText ? 44 : dp > 2 ? 34 : 38) * s + 0.5f);
            float room = head ? SM_GX1 - SM_GX0 - 50 : kd == 'h' ? SM_PW - 110 - 110 : sm_sx0(i) - SM_LGAP - sm_label_x(i);
            SmWCtx wc; wc.c = &g_smCu; wc.s = t; wc.sc = s;
            ok = sm_strip(&g_smCu, sm_fit_em(want, want * 2 / 3, room, sm_strip_w, &wc), t, pk, &g_smLabel[i]);
        }
        g_smValue[i].w = 0;
    }
    /* About: the texts on the right, after all the labels: shorter than a label, they fill the labels' shelves; made
       between the labels each long one opened a low shelf no label fits in. With the labels at 38 and these at 28
       (session 23600: at 44 and 32 the page was drawn at 90 %) a packing simulation leaves about 80 rows free at 4K */
    for (i = 0; ok && i < g_smN; i++) {
        SmWCtx wc;
        if (g_smKind[i] != 'a' || !g_smOpts[i]) continue;
        wc.c = &g_smCt; wc.s = g_smOpts[i]; wc.sc = s;
        ok = sm_strip(&g_smCt, sm_fit_em((int)(28 * s + 0.5f), (int)(22 * s + 0.5f), SM_PW - 110 - SM_SX0, sm_strip_w, &wc), g_smOpts[i], pk, &g_smValue[i]);
    }
    if (g_smText) {              /* the Text page's own */
        int em = (int)(28 * s + 0.5f);
        ok = ok && sm_strip(&g_smCu, (int)(46 * s + 0.5f), "All text", pk, &g_smAllT);
        for (i = 0; ok && i < TP_N; i++) {
            SmWCtx wc; int want = (int)((tp_name[i][3] ? 38 : 46) * s + 0.5f);
            wc.c = &g_smCu; wc.s = tp_name[i]; wc.sc = s;
            ok = sm_strip(&g_smCu, sm_fit_em(want, want / 2, SM_CARDW - 16, sm_strip_w, &wc), tp_name[i], pk, &g_smCard[i]);
        }
        for (i = 0; ok && i < TP_N; i++) ok = sm_strip(&g_smCt, em, tp_name[i], pk, &g_smPSub[i]);
        ok = ok && sm_strip(&g_smCt, em, "your screen:", pk, &g_smYours) && sm_strip(&g_smCt, em, "as released", pk, &g_smRel) &&
             sm_strip(&g_smCt, em, "your sizes", pk, &g_smYourSz) && sm_digits(&g_smCt, em, pk, &g_smDigS);
    }
    g_smNotInst.w = 0;
    for (i = 0; ok && i < g_smN; i++)
        if (sm_row_off(i)) { ok = sm_strip(&g_smCt, (int)(30 * s + 0.5f), "not installed", pk, &g_smNotInst); break; }
    g_smPackS = *pk;
    return ok && sm_render_dyn(s, pk);
}
static __attribute__((noinline)) int sm_render_do(void);
static int sm_render(void) { unsigned t0 = sm_t0(); int r; sm_ph_begin(); r = sm_render_do(); sm_tm(SMT_RENDER, t0); sm_ph_line("full redraw", t0); return r; }
static __attribute__((noinline)) int sm_render_do(void) {
    int y, x, ok = 0;
    SmPack pk[1];
    float s;
    if (!sm_fonts()) { LOG("settings menu: text could not be drawn\r\n"); return 0; }
    g_smHeldOn = g_smUpWait = 0;   /* everything drawn again and uploaded in this frame */
    if (!g_smArt) sm_load_art();
    g_smScrH = *EXE_SCREEN_H > 0 ? *EXE_SCREEN_H : 2160;
    for (g_smR = 1.0f; g_smR > 0.3f; g_smR -= 0.1f) {
        s = g_smScrH / 2160.0f * g_smR;
        for (y = SM_TXT_Y; y < SM_SIDE; y++) for (x = 0; x < SM_SIDE; x++) g_enPix[y * SM_SIDE + x] = 0;
        for (y = 96; y < SM_TXT_Y; y++) for (x = SM_PRE_X; x < SM_SIDE; x++) g_enPix[y * SM_SIDE + x] = 0;   /* the shelves beside the art */
        sm_pack_init(pk);
        ok = sm_strip(&g_smCu, (int)(42 * s + 0.5f), "Soulbringer Modern", pk, &g_smTitle) &&
             sm_strip(&g_smCt, (int)(32 * s + 0.5f), "settings", pk, &g_smTitle2) &&
             sm_strip(&g_smCt, (int)(34 * s + 0.5f), "Q", pk, &g_smQ) && sm_strip(&g_smCt, (int)(34 * s + 0.5f), "E", pk, &g_smE) &&
             sm_strip(&g_smCt, (int)(34 * s + 0.5f), "Off", pk, &g_smOff) && sm_strip(&g_smCt, (int)(34 * s + 0.5f), "On", pk, &g_smOn) &&
             sm_strip(&g_smCt, (int)(30 * s + 0.5f), "next start", pk, &g_smNextS) && sm_digits(&g_smCt, (int)(42 * s + 0.5f), pk, &g_smDig) &&
             sm_strip(&g_smCt, (int)(28 * s + 0.5f), "changed", pk, &g_smTagS[0]) && sm_strip(&g_smCt, (int)(28 * s + 0.5f), "experimental", pk, &g_smTagS[1]) &&
             sm_strip(&g_smCt, (int)(28 * s + 0.5f), "next start", pk, &g_smTagS[2]) && sm_strip(&g_smCt, (int)(28 * s + 0.5f), "DXWrapper not installed", pk, &g_smTagS[3]);
        g_smPackG = *pk;                       /* the strips every page shares end here */
        if (ok) ok = sm_render_page_strips(s, pk);
        if (ok) break;
    }
    if (!ok) { LOG("settings menu: text could not be drawn\r\n"); return 0; }
    if (g_smR < 0.99f) LOG("settings menu: text drawn at %d %% of its size (does not fit the texture)\r\n", (int)(g_smR * 100 + 0.5f));
    sm_rows_used(pk);
    g_smDirty0 = 0; g_smDirty1 = SM_SIDE;      /* the whole texture (the art too, the first time) */
    g_smRendered = 1; g_smUploaded = 0;
    return 1;
}
/* another page: the strips every page shares (title, Off/On, digits ...) and the art kept; only the
   page's strips drawn and uploaded (session 21888: a page change redrew everything and uploaded all
   1024 rows, about 60 ms); everything again when they no longer fit */
static __attribute__((noinline)) int sm_render_page(void) {
    SmPack pk[1];
    unsigned t0;
    int ok;
    if (!g_smRendered || !g_smFonts || g_smScrH != *EXE_SCREEN_H) return sm_render();
    if (g_smR < 0.99f) return sm_render();   /* drawn smaller for a page that did not fit: the next page tries its full size again
                                                (session 20180: the About page at 80 % left every page after it blurry) */
    t0 = sm_t0();
    sm_ph_begin();
    g_smHeldOn = g_smUpWait = 0;   /* the page's strips drawn and uploaded in this frame (the set on screen is the new one) */
    *pk = g_smPackG;
    if (g_smUploaded) { g_smDirty0 = SM_SIDE; g_smDirty1 = 0; }   /* else what still waits for its upload is kept */
    ok = sm_render_page_strips(g_smScrH / 2160.0f * g_smR, pk);
    if (!ok) return sm_render();
    sm_rows_used(pk);
    g_smUploaded = 0;
    sm_tm(SMT_RENDER, t0);
    sm_ph_line("page redraw", t0);
    return 1;
}
/* after the selected row or a value changed: only the changing strips again, where the page's fixed
   ones end; the whole page when they no longer fit there */
static SmInfo  g_smOldI;         /* sm_render_part: the set on screen while the new one is drawn */
static SmStrip g_smOldVal[SM_ROWS];
static __attribute__((noinline)) int sm_render_part(void) {
    SmPack pk[1];
    int keep0 = g_smDirty0, keep1 = g_smDirty1, wasUp = g_smUploaded, hold = g_smUploaded || g_smHeldOn;
    if (!g_smRendered || !g_smFonts || g_smScrH != *EXE_SCREEN_H) return sm_render();
    *pk = g_smPackS;
    if (hold) { g_smOldI = g_smI; memcpy(g_smOldVal, g_smValue, sizeof g_smValue); }   /* still on screen until the upload */
    {
    unsigned t0 = sm_t0();
    sm_ph_begin();
    if (g_smUploaded) { g_smDirty0 = SM_SIDE; g_smDirty1 = 0; }   /* else keep what still waits for its upload */
    else { if (keep0 < g_smDirty0) g_smDirty0 = keep0; if (keep1 > g_smDirty1) g_smDirty1 = keep1; }
    if (!sm_render_dyn(g_smScrH / 2160.0f * g_smR, pk)) return sm_render();
    sm_rows_used(pk);
    g_smUploaded = 0;
    if (hold) {   /* the new set waits for its upload, the old one stays on screen; the upload in the next frame if none was waiting */
        g_smHeld = g_smI; memcpy(g_smHeldVal, g_smValue, sizeof g_smValue);
        g_smI = g_smOldI; memcpy(g_smValue, g_smOldVal, sizeof g_smValue);
        g_smHeldOn = 1;
        if (wasUp) g_smUpWait = 1;
    }
    sm_tm(SMT_PART, t0);
    sm_ph_line("part redraw", t0);
    }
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
/* a piece of the game's art: texel rectangle (tx0, ty0)-(tx1, ty1) of qu.b16 (sl = 0), optblu.b16
   (sl = 1) or exatru.b16 (sl = 2), drawn at (x, y) w x h layout pixels; fx/fy flip */
static void sm_art(int sl, float tx0, float ty0, float tx1, float ty1, float x, float y, float w, float h, int fx, int fy, DWORD col) {
    float ox = sl == 2 ? SM_SB_X - SM_SB_SX : sl ? SM_SL_X - SM_SL_SX : 0, oy = sl == 2 ? SM_SB_Y - SM_SB_SY : sl ? SM_ART_Y - SM_SL_SY : SM_ART_Y;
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
/* a number ("300 %", "8 px") from a digits strip: left (al 0), centred (1) or right (2) at xr, centred on y; glyph by
   glyph, each on whole screen pixels. Returns its width */
static float sm_num(const SmDigs* q, const char* t, float xr, float y, int al, DWORD col) {
    float sc = g_smS * g_smR, h = q->st.h / sc, sx, sy;
    int i, w = 0, d = q->d, tw;
    for (i = 0; t[i]; i++) { const char* p = SM_DIGITS; int k = 0; while (p[k] && p[k] != t[i]) k++; if (p[k]) w += q->a[k]; }
    if (!q->st.w) return 0;
    tw = w + d + 2;
    sx = (float)(int)(g_smX0 + xr * g_smS - (al == 0 ? 0 : al == 1 ? tw * 0.5f : tw) * g_smS / sc + 0.5f); sy = (float)(int)(g_smY0 + (y - h * 0.5f) * g_smS + 0.5f);
    for (i = 0; t[i]; i++) {
        const char* p = SM_DIGITS; int k = 0; float cw, x0, y0;
        while (p[k] && p[k] != t[i]) k++;
        if (!p[k]) continue;
        cw = (float)(q->a[k] + d + 1);
        x0 = (sx - g_smX0) / g_smS; y0 = (sy - g_smY0) / g_smS;
        if (t[i] != ' ') sm_quad(x0, y0, x0 + cw / sc, y0 + h, q->st.x + q->x[k], q->st.y, q->st.x + q->x[k] + cw, q->st.y + q->st.h, col);
        sx += q->a[k] * g_smS / sc;
    }
    return tw / sc;
}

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
    float aw = 130, y0 = SM_BY + SM_BARH + 6, y1 = SM_BY + SM_BARH + SM_TABH, my = SM_BY + SM_BARH + SM_TABH * 0.5f + 2, sum = 0, pad, x = 80 + aw, a0 = 0, a1 = 0;
    DWORD gold = sm_col(230, 0xC8963Cu);
    sm_fill(60, y0 - 3, W - 60, y1, sm_col(245, 0x0A0704u));
    g_smWin = sm_tab_win(g_smPage, g_smWin, n, shown);
    for (j = 0; j < shown; j++) sum += sm_tw(&g_smTab[g_smWin + j]);
    pad = ((W - 160 - 2 * aw) - sum) / shown;
    g_smTabN = shown; g_smTabPrev = g_smWin > 0; g_smTabNext = g_smWin + shown < n;
    for (j = 0; j < shown; j++) {
        int p = g_smWin + j; float w = sm_tw(&g_smTab[p]) + pad;
        g_smTabSpan[2 * j] = x; g_smTabSpan[2 * j + 1] = x + w;   /* for the mouse (C4) */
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
/* a key cap: a dark box with a gold border, a drawn arrow ('L' 'R' 'U' 'D') or a text strip; returns its width */
static float sm_cap(float x, float y, char arr, const SmStrip* st) {
    float w = arr ? 48 : (sm_tw(st) + 24 < 48 ? 48 : sm_tw(st) + 24), cx = x + w * 0.5f, a = 11;
    DWORD pale = sm_col(255, SM_PALE);
    sm_fill(x, y - 22, x + w, y + 22, sm_col(255, 0x140E08u));
    sm_box(x, y - 22, x + w, y + 22, 2, sm_col(255, 0xC8963Cu));
    if (arr == 'L') sm_tri(cx - a, y, cx + a - 2, y - a, cx + a - 2, y + a, pale);
    else if (arr == 'R') sm_tri(cx + a, y, cx - a + 2, y + a, cx - a + 2, y - a, pale);
    else if (arr == 'U') sm_tri(cx, y - a, cx + a, y + a - 2, cx - a, y + a - 2, pale);
    else if (arr == 'D') sm_tri(cx, y + a, cx - a, y - a + 2, cx + a, y - a + 2, pale);
    else sm_text(st, cx, y + 2, 1, pale);
    return w;
}
/* the info area (LAUNCHER_PLAN 12.10, step C2) from y0 down: a gold rule; the selected row's name and
   tags; its description; a divider; the key prompts, centred */
static void sm_info(float W, float y0) {
    float x = 110, ny = y0 + 38, ky = y0 + SM_INFO_H - 34, tot = 0;
    int k, j;
    DWORD help = sm_col(255, 0xC8AE78u);
    /* the band: the title bar's gradient mirrored, from the gold rule down to the bottom rail (C3) */
    /* inside the side pipes (24 texels x SM_FS): the band is drawn after the frame (session 10152: at 40 it covered their inner half) */
    sm_fill(72, y0, W - 72, y0 + SM_INFO_H, sm_col(250, 0x0E0A06u));
    sm_art(0, 54.25f, 72, 54.75f, 104, 72, y0, W - 144, SM_INFO_H, 0, 1, 0x78000000u | SM_ARTC);
    sm_fill(72, y0, W - 72, y0 + 3, sm_col(230, 0xC8963Cu));
    if (g_smIName.w) {
        sm_text(&g_smIName, x, ny, 0, sm_col(255, SM_PALE));
        x += sm_tw(&g_smIName) + 30;
        for (k = 0; k < g_smNTag; k++) {
            float w = sm_tw(&g_smITag[k]) + 28;
            sm_fill(x, ny - 20, x + w, ny + 20, sm_col(200, 0x140E08u));
            sm_box(x, ny - 20, x + w, ny + 20, 2, sm_col(200, g_smITagC[k]));
            sm_text(&g_smITag[k], x + w * 0.5f, ny + 2, 1, sm_col(255, g_smITagC[k]));
            x += w + 14;
        }
        for (k = 0; k < g_smNDesc; k++) {
            float dy = ny + 44 + k * 38;
            sm_text(&g_smIDesc[k][0], 110, dy, 0, help);
            if (g_smIDesc[k][1].w) sm_text(&g_smIDesc[k][1], 110 + sm_tw(&g_smIDesc[k][0]) - g_smIDescD / (g_smS * g_smR), dy, 0, help);   /* joined where the first part's pen stopped */
        }
    }
    sm_fill(110, ky - 31, W - 110, ky - 30, sm_col(140, 0x6E5428u));   /* clear of a third description line's descenders */
    float gap = 40, room = W - 220;
    for (k = 0; k < g_smNKP; k++) {   /* centred: measure first (without the gaps between prompts) */
        for (j = 0; j < g_smKP[k].ncap; j++) tot += (g_smKP[k].arr[j] ? 48 : (sm_tw(&g_smKP[k].cap[j]) + 24 < 48 ? 48 : sm_tw(&g_smKP[k].cap[j]) + 24)) + 6;
        tot += 8 + sm_tw(&g_smKP[k].lab);
    }
    if (g_smNKP > 1 && tot + gap * (g_smNKP - 1) > room) {   /* too wide for the frame (a slider's seven prompts): narrower gaps */
        gap = (room - tot) / (g_smNKP - 1);
        if (gap < 14) gap = 14;
    }
    tot += gap * (g_smNKP > 1 ? g_smNKP - 1 : 0);
    x = W * 0.5f - tot * 0.5f;
    for (k = 0; k < g_smNKP; k++) {
        for (j = 0; j < g_smKP[k].ncap; j++) x += sm_cap(x, ky, g_smKP[k].arr[j], &g_smKP[k].cap[j]) + 6;
        sm_text(&g_smKP[k].lab, x + 8, ky + 2, 0, help);
        x += 8 + sm_tw(&g_smKP[k].lab) + gap;
    }
}
/* a gold line at 45 degrees, t thick, with a shadow (the close button's X) */
static void sm_diag(float ax, float ay, float bx, float by, float t, DWORD col) {
    float o = t * 0.3536f, nx = by > ay ? -o : o, ny = bx > ax ? o : -o;   /* the left normal of a -> b */
    /* the same turning as the arrows (sm_tri's corners clockwise on screen) */
    sm_tri(ax + nx, ay + ny, bx - nx, by - ny, bx + nx, by + ny, col);
    sm_tri(ax + nx, ay + ny, ax - nx, ay - ny, bx - nx, by - ny, col);
}
/* the title bar (C3): a dark bar with one column of the quit box's glow stretched from border to
   border, a gold rule under it, the name left, a close button right */
static void sm_title(float W) {
    float y0 = SM_BY, y1 = SM_BY + SM_BARH, bs = SM_BARH - 28, bx = W - 100 - bs, by = y0 + 14, m = bs * 0.28f;
    DWORD rule = sm_col(255, 0xC8963Cu), sh = sm_col(220, 0), gold = sm_col(255, SM_GOLD);
    sm_fill(40, y0, W - 40, y1, sm_col(250, 0x0E0A06u));
    sm_art(0, 54.25f, 72, 54.75f, 104, 40, y0, W - 80, SM_BARH, 0, 0, 0x78000000u | SM_ARTC);
    sm_fill(40, y1 - 1, W - 40, y1 + 2, sm_col(230, 0xC8963Cu));
    sm_text(&g_smTitle, 100, y0 + SM_BARH * 0.5f + 2, 0, sm_col(255, SM_PALE));
    sm_text(&g_smTitle2, 100 + sm_tw(&g_smTitle) + 24, y0 + SM_BARH * 0.5f + 6, 0, sm_col(255, SM_DIM));
    if (g_smCloseDown && g_smCloseHot) {   /* pressed (user, 2026-12-11): orange, the X pushed in, no shadow; closes on release */
        DWORD x = sm_col(255, 0xFFE6C0u);
        sm_fill(bx, by, bx + bs, by + bs, sm_col(255, 0x8A4214u));
        sm_box(bx, by, bx + bs, by + bs, 3, sm_col(255, 0xF09040u));
        sm_box(bx + 5, by + 5, bx + bs - 5, by + bs - 5, 2, sm_col(255, 0x5A2A0Cu));
        sm_diag(bx + m + 2, by + m + 2, bx + bs - m + 2, by + bs - m + 2, 6, x);
        sm_diag(bx + bs - m + 2, by + m + 2, bx + m + 2, by + bs - m + 2, 6, x);
        return;
    }
    sm_fill(bx, by, bx + bs, by + bs, sm_col(255, 0x140E08u));
    sm_box(bx, by, bx + bs, by + bs, 3, rule);
    sm_box(bx + 5, by + 5, bx + bs - 5, by + bs - 5, 2, sm_col(255, 0x5A401Eu));
    sm_diag(bx + m + 2, by + m + 3, bx + bs - m + 2, by + bs - m + 3, 7, sh);
    sm_diag(bx + bs - m + 2, by + m + 3, bx + m + 2, by + bs - m + 3, 7, sh);
    sm_diag(bx + m, by + m, bx + bs - m, by + bs - m, 6, gold);
    sm_diag(bx + bs - m, by + m, bx + m, by + bs - m, 6, gold);
}
/* the scroll bar, from the item description's own (exatru.b16): the track's cream line, mirrored for the right
   side (the game's right line changes colour on the way down: user, 2026-12-16, SBM_5124_003), one texel row of it for
   the whole length; the thumb from one texel column, its lit edge at both ends, its brass row stretched between */
static void sm_bar(void) {
    float x = SM_SBX, y = SM_TOP, h = SM_SBLEN, F = SM_FS, th, ty, tx = x + 12, tw = SM_SBW - 24;
    DWORD art = 0xFF000000u | SM_ARTC;
    if (sm_list_n() <= SM_VIS) return;
    th = sm_sb_len(g_smN); ty = g_smBar ? g_smBarY : sm_sb_y(g_smTop, g_smN);
    sm_fill(x + 6, y, x + SM_SBW - 6, y + h, sm_col(255, 0x000000u));
    if (!g_smBarArt) {
        sm_box(x, y, x + SM_SBW, y + h, 3, sm_col(255, 0x947310u));
        sm_fill(tx, ty, tx + tw, ty + th, sm_col(255, g_smBar || g_smBarLit ? SM_PALE : SM_GOLD));
        return;
    }
    sm_art(2, 174, 148.25f, 176, 148.75f, x, y, 6, h, 0, 0, art);
    sm_art(2, 174, 148.25f, 176, 148.75f, x + SM_SBW - 6, y, 6, h, 1, 0, art);
    sm_art(2, 181.25f, 125, 181.75f, 128, tx, ty, tw, 3 * F, 0, 0, art);
    sm_art(2, 181.25f, 128.25f, 181.75f, 128.75f, tx, ty + 3 * F, tw, th - 6 * F, 0, 0, art);
    sm_art(2, 181.25f, 125, 181.75f, 128, tx, ty + th - 3 * F, tw, 3 * F, 0, 1, art);
    if (g_smBar || g_smBarLit) sm_fill(tx, ty, tx + tw, ty + th, sm_col(60, SM_PALE));
}
/* a slider: rail lit up to the knob, dim after; caps; knob (my: its middle; own 0 = dim, a size that follows) */
static void sm_slider(int i, int ev, float my, int own) {
    float cw = 23 * SM_SS, ch = 38 * SM_SS, kw = 23 * SM_SS, ry = my - ch * 0.5f;
    float sx0 = sm_sx0(i), sx1 = sm_sx1(i), k = sm_knob_xr(ev, g_smLo[i], g_smHi[i], sx0, sx1, cw, kw);
    DWORD art = 0xFF000000u | SM_ARTC, lit = (own ? 0xFF000000u : 0x8C000000u) | SM_ARTC, dim = 0x5A000000u | SM_ARTC;
    sm_art(1, 212, 20, 256, 58, sx0 + cw, ry, k - sx0 - cw, ch, 0, 0, own ? lit : dim);
    sm_art(1, 212, 20, 256, 58, k, ry, sx1 - cw - k, ch, 0, 0, dim);
    sm_art(1, 186, 20, 209, 58, sx0, ry, cw, ch, 1, 0, art);
    sm_art(1, 186, 20, 209, 58, sx1 - cw, ry, cw, ch, 0, 0, art);
    sm_art(1, 98, 20, 121, 58, k, ry, kw, ch, 0, 0, lit);
}
/* the glow behind what is selected, a gold line over and under it */
static void sm_glow(float x0, float y0, float x1, float y1) {
    sm_art(0, 24, 72, 84, 104, x0, y0, x1 - x0, y1 - y0, 0, 0, 0x96000000u | SM_ARTC);
    sm_fill(x0, y0, x1, y0 + 2, sm_col(200, 0xC8963Cu));
    sm_fill(x0, y1 - 2, x1, y1, sm_col(200, 0xC8963Cu));
}
/* the Text page: the groups, a line, the open group's rows; only the selected row has the game's slider, the others
   a thin line with a mark (dim: a size that follows) */
static __attribute__((noinline)) void sm_draw_text(void) {
    int g, k, i, cur = sm_tgrp(g_smSel), custom = sm_custom(), p = custom ? TP_CUSTOM : g_smVal[ST_PRESET];
    float W = SM_PW, cw = 23 * SM_SS, kw = 23 * SM_SS;
    DWORD gold = sm_col(255, SM_GOLD), pale = sm_col(255, SM_PALE), dim = sm_col(255, SM_DIM);
    char t[32];
    for (g = 0; g < sm_tgrps(); g++) {
        float y = SM_GY + g * SM_GP;
        const SmStrip* nm = g ? &g_smLabel[sm_tgrp_row(g, 0, 1)] : &g_smAllT;
        DWORD c = g == cur || g == g_smHotG ? pale : gold;
        if (g == cur) sm_glow(SM_GX0, y, SM_GX1, y + SM_GH);
        sm_text(nm, SM_GX0 + 30, y + 40, 0, c);
        c = g == cur ? gold : dim;
        if (!g) sm_text(&g_smPSub[p], SM_GX0 + 30, y + 84, 0, c);
        else {
            int lo, hi;
            sm_trange(g_smVal, g_smPar, g, &lo, &hi);
            if (lo == hi) wsprintfA(t, "%d %%", lo); else wsprintfA(t, "%d - %d %%", lo, hi);
            sm_num(&g_smDigS, t, SM_GX0 + 30, y + 84, 0, c);
        }
    }
    sm_fill(SM_GX1 + 8, SM_TOP, SM_GX1 + 10, SM_INFO_Y - 20, sm_col(160, 0x6E5428u));
    for (k = 0; (i = sm_tgrp_row(cur, k, custom)) >= 0; k++) {
        float my = sm_trow_y(cur, k);
        int sel = i == g_smSel, ev, own;
        if (sel) sm_glow(SM_TLX - 30, my - 46, W - 80, my + 42);
        if (!k) sm_fill(SM_TLX, my + 44, W - 110, my + 46, sm_col(160, 0x6E5428u));
        if (i == ST_PRESET) {
            float w;
            sm_text(&g_smLabel[i], SM_TLX, my, 0, sel ? pale : gold);
            wsprintfA(t, "%d x %d", *EXE_SCREEN_W, *EXE_SCREEN_H);
            w = sm_num(&g_smDigS, t, W - 110, my + 4, 2, dim);
            sm_text(&g_smYours, W - 110 - w - 8, my + 4, 2, dim);
            continue;
        }
        ev = i == g_smDrag ? g_smDragV : sm_row_eff(i);
        own = g_smVal[i] > 0 || i == g_smDrag;
        {
            DWORD tc = !own ? dim : sel ? pale : gold;
            sm_text(&g_smLabel[i], sm_label_x(i), my, 0, sel ? pale : !k ? gold : tc);
            if (sel) sm_slider(i, ev, my, own);
            else {
                float x = sm_knob_xr(ev, g_smLo[i], g_smHi[i], SM_TX0, SM_TX1, cw, kw) + kw * 0.5f, a = SM_TX0 + cw, b = SM_TX1 - cw;
                sm_fill(a, my - 2, b, my + 2, sm_col(255, 0x4A381Cu));
                sm_fill(a, my - 2, x, my + 2, own ? sm_col(255, 0xC8963Cu) : sm_col(255, 0x6E5428u));
                sm_fill(x - 6, my - 14, x + 6, my + 14, tc);
            }
            wsprintfA(t, "%d %%", ev);
            sm_num(&g_smDig, t, W - 110, my, 2, tc);
        }
    }
    for (i = 0; !cur && i < TP_N; i++) {   /* the presets' buttons */
        float x = SM_TLX + i * SM_CARDP, y = SM_CARDY, xm = x + SM_CARDW * 0.5f, x1 = x + SM_CARDW, y1 = y + SM_CARDH;
        int on = i == p, hot = i == g_smHotC;
        DWORD c = on || hot ? pale : gold, n = on ? gold : dim;
        sm_fill(x, y, x1, y1, sm_col(255, 0x100B06u));
        if (on) sm_art(0, 24, 72, 84, 104, x, y, SM_CARDW, SM_CARDH, 0, 0, 0xE6000000u | SM_ARTC);
        sm_box(x, y, x1, y1, on ? 4 : 2, sm_col(255, on || hot ? 0xC8963Cu : 0x785A28u));
        sm_text(&g_smCard[i], xm, y + 72, 1, c);
        if (i == TP_ORIGINAL || i == TP_CUSTOM) sm_text(i ? &g_smYourSz : &g_smRel, xm, y + 130, 1, n);
        else sm_num(&g_smDigS, i == TP_FHD ? "1920 x 1080" : i == TP_QHD ? "2560 x 1440" : "3840 x 2160", xm, y + 130, 1, n);
    }
}
static __attribute__((noinline)) void sm_draw(void) {
    float W = SM_PW, H = SM_H, cx = W * 0.5f, F = SM_FS;
    DWORD art = 0xFF000000u | SM_ARTC;
    int i, in = sm_list_n() > SM_VIS ? SM_SBIN : 0, it = in ? SM_SBTAG : 0;   /* a page with the scroll bar: its right column moved in */
    float re = in ? SM_SBLANE : W - 70;             /* the rows' right end */
    sm_place(*EXE_SCREEN_W, *EXE_SCREEN_H, &g_smS, &g_smX0, &g_smY0);
    /* inside: near black; the quit box's amber glow behind the title */
    sm_fill(60, 60, W - 60, H - 60, sm_col(238, 0x060504u));
    if (g_smArt <= 0) {          /* no game pages: a thin gold frame */
        sm_fill(56, 56, W - 56, 60, sm_col(255, SM_GOLD)); sm_fill(56, H - 60, W - 56, H - 56, sm_col(255, SM_GOLD));
        sm_fill(56, 56, 60, H - 56, sm_col(255, SM_GOLD)); sm_fill(W - 60, 56, W - 56, H - 56, sm_col(255, SM_GOLD));
    }
    sm_title(W);
    /* frame: top and bottom rails, one stretched piece per half with the left half mirrored (both
       halves meet the ornament alike; the user chose this smooth pipe over tiled bumps, C3 mockup
       2026-12-10), centre ornament, side pipes (tiled), clamps, corners */
    sm_art(0, 34, 0, 60, 30, cx, 0, cx - 34 * F, 30 * F, 0, 0, art);
    sm_art(0, 34, 0, 60, 30, 34 * F, 0, cx - 34 * F, 30 * F, 1, 0, art);
    sm_art(0, 34, 0, 60, 30, cx, H - 30 * F, cx - 34 * F, 30 * F, 0, 1, art);
    sm_art(0, 34, 0, 60, 30, 34 * F, H - 30 * F, cx - 34 * F, 30 * F, 1, 1, art);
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
    sm_bar();
    if (g_smText) sm_draw_text();
    for (i = g_smTop; i < sm_list_n() && i < g_smTop + SM_VIS; i++) {   /* the rows in view */
        float y = SM_TOP + (i - g_smTop) * SM_RH, my = y + SM_RH * 0.5f;
        char kd = g_smKind[i];
        DWORD tc = sm_col(255, !sm_row_off(i) ? (i == g_smSel ? SM_PALE : SM_GOLD) : SM_DIM);
        if (kd == 'h') {         /* a heading: gold, a thin rule after it */
            float x1 = 110 + sm_tw(&g_smLabel[i]) + 30;
            sm_text(&g_smLabel[i], 110, my + 8, 0, sm_col(255, SM_GOLD));
            if (x1 < W - 110 - in) sm_fill(x1, my + 7, W - 110 - in, my + 9, sm_col(160, 0x6E5428u));
            continue;
        }
        if (i == g_smSel) {
            sm_art(0, 24, 72, 84, 104, 70, y, re - 70, SM_RH, 0, 0, 0x96000000u | SM_ARTC);
            sm_fill(80, y, re - 10, y + 2, sm_col(200, 0xC8963Cu));
            sm_fill(80, y + SM_RH - 2, re - 10, y + SM_RH, sm_col(200, 0xC8963Cu));
        }
        sm_text(&g_smLabel[i], sm_label_x(i), my + 2, 0, tc);
        if (kd == 'a') {         /* About: the text on the right, from the controls' column */
            if (g_smValue[i].w) sm_text(&g_smValue[i], SM_SX0, my + 2, 0, sm_col(255, i == g_smSel ? SM_PALE : 0xC8AE78u));
            continue;
        } else if (kd == 'c') {         /* choice: ◀ value ▶ in a dark box with a thin bronze border */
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
        } else {                 /* slider */
            int ev = i == g_smDrag ? g_smDragV : sm_row_eff(i);   /* while dragged: where the pointer has it */
            char nb[16];
            sm_slider(i, ev, my, 1);
            wsprintfA(nb, sm_ufmt(g_smUnit[i]), ev);
            sm_num(&g_smDig, nb, W - 110 - in, my + 2, 2, tc);
        }
        if (sm_row_off(i)) {     /* its file is not there (D3): the controls veiled, "not installed" in the value column */
            sm_fill(SM_SX0 - 4, y + 6, SM_SX1 + 4, y + SM_RH - 6, sm_col(170, 0x0A0705u));
            if (g_smNotInst.w) sm_text(&g_smNotInst, W - 110 - in, my + 4, 2, sm_col(255, SM_DIM));
            continue;
        }
        /* applies at the next start: an orange tag in the value column (left of a slider's number; the info area names it too) */
        if (g_smNext[i]) sm_text(&g_smNextS, kd == 's' ? W - 270 - it : W - 110 - in, my + 4, 2, sm_col(255, 0xD2783Cu));
    }
    sm_info(W, SM_INFO_Y);
}

/* the Text page's sizes in use: the preset's, or the player's own (Custom) */
static void sm_preset_vals(void) {
    int i;
    for (i = 0; i < TS_N; i++) g_smVal[i] = sm_custom() ? g_smCust[i] : tp_size(g_smVal[ST_PRESET], i, 0);
}
/* the rows of page p from the table (the Text page: the [Text] sizes), values from the ini */
static void sm_load_page(int p) {
    const SmPage* pg = &sm_pages[p];
    int i;
    g_smText = !pg->rows; g_smHotG = g_smHotC = -1;
    g_smN = pg->rows ? pg->n : TS_N + 1;   /* the sizes and ST_PRESET */
    if (g_smN > SM_ROWS) g_smN = SM_ROWS;
    for (i = 0; i < g_smN; i++) {
        g_smOpts[i] = 0; g_smRaw[i][0] = 0; g_smNext[i] = 0; g_smFile[i] = 0; g_smDesc[i] = 0;
        if (pg->rows || i == ST_PRESET) {
            const SmRowDef* r = pg->rows ? &pg->rows[i] : &st_preset_row;
            int live;
            g_smSec[i] = r->section; g_smKey[i] = r->key; g_smLab[i] = r->label; g_smKind[i] = r->kind; g_smFlags[i] = r->flags;
            g_smLo[i] = r->lo; g_smHi[i] = r->hi; g_smDef[i] = r->def; g_smStep[i] = r->step; g_smUnit[i] = r->unit;
            g_smPar[i] = -1; g_smFollow[i] = 0; g_smFile[i] = r->file; g_smDesc[i] = r->desc;
            if (r->kind == 'c') { g_smOpts[i] = r->opts; g_smHi[i] = sm_opt_count(r->opts) - 1; }
            live = ls_is_live(r->section, r->key);   /* live_settings.inc */
            g_smNext[i] = r->kind != 'h' && r->kind != 'a' && (r->file || !live || !ls_need(live - 1));
            if (r->kind == 'a') g_smOpts[i] = r->opts;   /* the text on the right */
            if (g_smText) g_smNext[i] = g_txIn < 3;
        } else {
            g_smSec[i] = ts_key[i].section; g_smKey[i] = ts_key[i].key; g_smLab[i] = i ? st_text[i].label : "Base size"; g_smKind[i] = 's'; g_smFlags[i] = 0;
            g_smNext[i] = g_txIn < 3;   /* the text hook is off: sizes apply at the next start */
            g_smLo[i] = SM_MIN; g_smHi[i] = SM_MAX; g_smDef[i] = 0; g_smStep[i] = 10; g_smUnit[i] = '%';
            g_smPar[i] = ts_key[i].parent; g_smFollow[i] = 1;
        }
        if (g_smKind[i] == 'h' || g_smKind[i] == 'a') g_smVal[i] = 0;
        else if (g_smFile[i] && !sm_ini(g_smFile[i])[0]) g_smVal[i] = g_smDef[i];   /* no dxwrapper.ini: the default shown */
        else if (g_smKind[i] == 'c') {
            char dv[24], dd[8];
            sm_opt(g_smOpts[i], g_smDef[i], dv, sizeof dv, dd, sizeof dd);
            GetPrivateProfileStringA(g_smSec[i], g_smKey[i], dv, g_smRaw[i], sizeof g_smRaw[i], sm_ini(g_smFile[i]));
            g_smVal[i] = sm_opt_find(g_smOpts[i], g_smRaw[i]);
        } else {
            g_smVal[i] = (int)GetPrivateProfileIntA(g_smSec[i], g_smKey[i], g_smDef[i], sm_ini(g_smFile[i]));
            if (g_smKind[i] == 'w') g_smVal[i] = g_smVal[i] != 0;
        }
    }
    if (g_smSel < 0 || g_smSel >= g_smN) g_smSel = 0;
    if (g_smText) {
        static int seen;
        for (i = 0; i < TS_N; i++) g_smCust[i] = g_smVal[i];
        sm_preset_vals();
        if (!g_smSel && (!seen || !sm_custom())) g_smSel = ST_PRESET;   /* the first time: the presets; the base size is there with Custom only */
        seen = 1;
    }
    if (g_smN && g_smKind[g_smSel] == 'h') g_smSel = sm_next_sel(g_smKind, g_smN, g_smSel, 1);
    g_smBar = 0; g_smTop = sm_top_for(g_smTop, g_smKind, sm_list_n(), g_smSel);
}
static void sm_open(void) {
    g_smOpen = 1; g_smSaved = 0; g_smNUndo = 0;
    if (g_smPage < 0 || g_smPage >= SM_NPAGES) for (g_smPage = 0; g_smPage < SM_NPAGES - 1 && sm_pages[g_smPage].rows; g_smPage++) ;   /* first time: Text */
    sm_dxw_path();
    g_smTop = 0; g_smSel = g_smSelP[g_smPage];
    sm_load_page(g_smPage);
    LOG("settings menu: opened (%s)\r\n", sm_pages[g_smPage].name);
    sm_render();
}
static void sm_page(int p) {
    if (p < 0 || p >= SM_NPAGES || p == g_smPage) return;
    sm_commit();
    g_smSelP[g_smPage] = g_smSel;
    g_smPage = p; g_smTop = 0; g_smSel = g_smSelP[p];
    sm_load_page(p);
    LOG("settings menu: page %s\r\n", sm_pages[p].name);
    sm_render_page();
}
static int sm_write(char file, const char* sec, const char* key, const char* t) {
    const char* ini = sm_ini(file);
    if (!ini[0]) { LOG("settings menu: [%s] %s not written (no dxwrapper.ini)\r\n", sec, key); return 0; }
    if (WritePrivateProfileStringA(sec, key, t, ini)) return 1;
    LOG("settings menu: could not write [%s] %s to %s\r\n", sec, key, ini);
    return 0;
}
/* row i's value v as the ini writes it: a number, or a choice's option (its ini text if none) */
static void sm_text_of(int i, int v, char* t, int n) {
    char d[40];
    if (g_smKind[i] != 'c') { wsprintfA(t, "%d", v); return; }
    if (v >= 0 && sm_opt(g_smOpts[i], v, t, n, d, sizeof d)) return;
    { int k; for (k = 0; g_smRaw[i][k] && k < n - 1; k++) t[k] = g_smRaw[i][k]; t[k] = 0; }
}
/* a slider's value is shown at once but written and applied once it has rested (SM_SETTLE_MS) or the
   key / mouse button is let go: each step reapplied the settings (a text size reloads the game's
   fonts) and the menu was sluggish while a key repeated (session 9304) */
#define SM_SETTLE_MS 200
static int   g_smPend = -1;       /* the row waiting to be written */
static DWORD g_smPendT;
static void sm_commit(void) {
    char t[24];
    unsigned t0;
    int i = g_smPend;
    if (i < 0) return;
    g_smPend = -1;
    t0 = sm_t0();
    sm_text_of(i, g_smVal[i], t, sizeof t);
    sm_write(g_smFile[i], g_smSec[i], g_smKey[i], t);
    sm_tm(SMT_WRITE, t0);
    if (g_smNext[i]) LOG("settings menu: [%s] %s=%s saved%s, applies at the next start\r\n", g_smSec[i], g_smKey[i], t, g_smFile[i] ? " to dxwrapper.ini" : "");
    g_smSaved++;
    t0 = sm_t0();
    ls_now();                    /* live_settings.inc: applied at once, not at the next file check */
    sm_tm(SMT_APPLY, t0);
}
/* row i is about to change from v: the text it had, for Backspace (its first change only) */
static void sm_undo_note(int i, int v) {
    int u;
    for (u = 0; u < g_smNUndo && !(g_smUndo[u].sec == g_smSec[i] && g_smUndo[u].key == g_smKey[i]); u++) ;
    if (u == g_smNUndo && u < SM_UNDO) {
        g_smUndo[u].sec = g_smSec[i]; g_smUndo[u].key = g_smKey[i]; g_smUndo[u].file = g_smFile[i];
        sm_text_of(i, v, g_smUndo[u].old, sizeof g_smUndo[u].old);
        g_smNUndo++;
    }
}
/* one size changed under a preset: the preset's sizes become the player's own, and the page is at Custom */
static void sm_unpreset(void) {
    int i; char t[24];
    if (sm_custom()) return;
    sm_commit();
    for (i = 0; i < TS_N; i++) if (g_smCust[i] != g_smVal[i]) {
        sm_undo_note(i, g_smCust[i]);
        g_smCust[i] = g_smVal[i];
        wsprintfA(t, "%d", g_smVal[i]);
        sm_write(0, g_smSec[i], g_smKey[i], t);
    }
    sm_undo_note(ST_PRESET, g_smVal[ST_PRESET]);
    LOG("settings menu: preset %s made the player's own sizes\r\n", tp_name[g_smVal[ST_PRESET]]);
    g_smVal[ST_PRESET] = TP_CUSTOM;
    sm_write(0, g_smSec[ST_PRESET], g_smKey[ST_PRESET], tp_name[TP_CUSTOM]);
}
static void sm_set_ex(int i, int v, int later) {
    if (v == g_smVal[i] || sm_row_off(i)) return;
    if (g_smPend >= 0 && g_smPend != i) sm_commit();
    if (g_smText && i < TS_N) sm_unpreset();
    sm_undo_note(i, g_smVal[i]);
    g_smVal[i] = v;
    if (g_smText) { if (i == ST_PRESET) sm_preset_vals(); else g_smCust[i] = v; }
    g_smPend = i; g_smPendT = GetTickCount();
    if (!later) sm_commit();
    if ((g_smKind[i] == 's' || g_smKind[i] == 'w') && g_smInfoRow == i) {   /* the row on screen: a slider's number and a switch's
               halves are shared strips, so only its tags change: nothing drawn, nothing uploaded (LAUNCHER_PLAN 12.11 idea 1) */
        if (g_smI.row == i) sm_info_tags(&g_smI, i);
        if (g_smHeldOn && g_smHeld.row == i) sm_info_tags(&g_smHeld, i);
    } else sm_render_part();     /* a choice's value (and its description), or another row's info area */
}
static void sm_set(int i, int v) { sm_set_ex(i, v, 0); }
/* a choice one option on (dir 1) or back (-1), wrapping around */
static void sm_choice(int s, int dir) {
    int n = g_smHi[s] + 1, v;
    if (n < 1) return;
    v = g_smVal[s] < 0 ? (dir < 0 ? 0 : -1) : g_smVal[s];
    sm_set(s, (v + dir + n) % n);
}
/* the game's cursor as placed this frame (ui_flush, UI_CURSOR_HOOK): drawn again over the panel */
/* where in the cursor sprite the game's cursor point is, 0-1 across and down (the gameplay arrow: its
   top-left corner; the main menu's pentagram: its centre). Taken from the game's cursor (EXE_CURSOR)
   and the sprite's top-left in the game's coordinates (g_curGX/GY, ui_layout.inc; 32 x 32), so the
   pointer is the point the player aims with (main menu, 2026-12-11: the top-left corner of the
   pentagram made tabs, knobs and the close button hard to hit). */
static float g_smHotX, g_smHotY;
static void sm_cursor(const float* e, DWORD bucket, DWORD mat, DWORD a3) {
    int k;
    if (!g_smOpen) return;
    if (g_curSeen) {
        float hx = (EXE_CURSOR[0] - g_curGX) / 32.0f, hy = (EXE_CURSOR[1] - g_curGY) / 32.0f;
        g_smHotX = hx < 0 ? 0 : hx > 1 ? 1 : hx; g_smHotY = hy < 0 ? 0 : hy > 1 ? 1 : hy;
    }
    for (k = 0; k < 48; k++) ((DWORD*)g_smCurV)[k] = ((const DWORD*)e)[k];   /* as words (the colour is a NaN as a float) */
    if (g_cfgLog && !g_smCurLogged) { char z[32]; ftoa(e[2], z); char hx[32], hy[32]; ftoa(g_smHotX, hx); ftoa(g_smHotY, hy);
        LOG("settings menu: cursor seen (material %X, depth %s, game cursor at %s,%s of the sprite)\r\n", (unsigned)mat, z, hx, hy); g_smCurLogged = 1; }
    for (k = 0; k < 6; k++) g_smCurV[k * 8 + 2] = 0.0f;   /* at depth 0 like the panel (session 17184: at the game's depth it was hidden behind it) */
    g_smCurB = bucket; g_smCurM = mat; g_smCurA3 = a3; g_smCurHave = g_smCurNew = 1;
}
static void sm_close(const char* how) {
    sm_commit(); sm_fonts_close();
    g_smHeldOn = g_smUpWait = 0; g_smInfoRow = -1;
    g_smOpen = 0; g_smDrag = -1; g_smBar = g_smBarLit = 0; g_smCloseDown = 0; g_smCurHave = g_smCurNew = g_smCurLogged = 0;
    LOG("settings menu: closed%s (%d change(s) saved)\r\n", how, g_smSaved);
}
/* the list moved by the wheel or the bar: the row now under a resting pointer is picked as if it had moved */
static void sm_scroll(int top) {
    top = sm_top_clamp(top, sm_list_n());
    if (top == g_smTop) return;
    g_smTop = top; g_smPX = -1;
}
/* the mouse (C4; LAUNCHER_PLAN 12.9 as decided: hover highlights, values change only by dragging a
   knob (snapped to the row's step), clicking a tab, an end arrow, a choice's arrow, a switch's half,
   the close button; a click outside the panel does nothing). The pointer is the cursor as drawn. */
static __attribute__((noinline)) void sm_mouse(DWORD now) {
    float px = 1e30f, py = 1e30f, lx, ly, knob[SM_ROWS], cw = 23 * SM_SS;
    int k, i, hit, idx, left = sm_down(0x01) || (g_smMB & 1), press = left && !g_smLastL;
    g_smLastL = left;
    if (g_smDrag >= 0 && !left) {                /* let go: the value saved once (if the pauses did not already) */
        i = g_smDrag; g_smDrag = -1;
        if (g_smDragV != sm_row_eff(i) || (g_smFollow[i] && !g_smVal[i] && sm_custom())) sm_set_ex(i, g_smDragV, 1);
        sm_commit();
        LOG("settings menu: [%s] %s dragged to %d\r\n", g_smSec[i], g_smKey[i], g_smDragV);
    }
    if (!left) g_smBar = 0;
    if (!g_smCurHave || g_smS <= 0) { if (!left) g_smCloseDown = 0; return; }
    {   /* the drawn sprite's box, and the game's cursor point in it */
        float qx = -1e9f, qy = -1e9f;
        for (k = 0; k < 6; k++) {
            if (g_smCurV[k * 8] < px) px = g_smCurV[k * 8]; if (g_smCurV[k * 8 + 1] < py) py = g_smCurV[k * 8 + 1];
            if (g_smCurV[k * 8] > qx) qx = g_smCurV[k * 8]; if (g_smCurV[k * 8 + 1] > qy) qy = g_smCurV[k * 8 + 1];
        }
        px += (qx - px) * g_smHotX; py += (qy - py) * g_smHotY;
    }
    lx = (px - g_smX0) / g_smS; ly = (py - g_smY0) / g_smS;
    for (i = 0; i < g_smN; i++) knob[i] = g_smKind[i] == 's' ? sm_knob_xr(sm_row_eff(i), g_smLo[i], g_smHi[i], sm_sx0(i), sm_sx1(i), cw, SM_KNOB_W) : 0;
    hit = sm_hit(lx, ly, SM_PW, SM_H, g_smTabSpan, g_smTabN, g_smWin, g_smTabPrev, g_smTabNext, sm_list_n(), g_smKind, knob, g_smTop, &idx);
    if (g_smText && hit == SMH_IN) hit = sm_text_hit(lx, ly, sm_tgrp(g_smSel), sm_custom(), knob, &idx);
    g_smHotG = hit == SMH_GROUP && g_smDrag < 0 ? idx : -1; g_smHotC = hit == SMH_CARD && g_smDrag < 0 ? idx : -1;
    g_smBarLit = hit == SMH_THUMB && g_smDrag < 0;
    if (g_cfgLog && (hit != g_smLastHit || idx != g_smLastIdx)) {   /* B0: the piece under the pointer */
        static const char* const nm[] = { "outside", "panel", "close", "tab", "prev", "next", "row", "knob", "left arrow", "right arrow", "off", "on", "scroll thumb", "track above", "track below", "group", "preset" };
        char a[32], b[32];
        ftoa(lx, a); ftoa(ly, b);
        LOG("settings menu: pointer %s %d at %d,%d (layout %s,%s)\r\n", nm[hit], idx, (int)px, (int)py, a, b);
        g_smLastHit = hit; g_smLastIdx = idx;
    }
    if (g_smCloseDown) {                         /* the close button held: pressed while the pointer is on it, closes when let go there */
        g_smCloseHot = hit == SMH_CLOSE;
        if (!left) { g_smCloseDown = 0; if (g_smCloseHot) sm_close(" (close button)"); }
        return;
    }
    if (g_smDrag >= 0) {                         /* dragging: the knob follows; applied when the pointer rests 0.15 s */
        int v;
        i = g_smDrag;
        v = sm_knob_val(lx - g_smGrab, g_smLo[i], g_smHi[i], g_smStep[i], sm_sx0(i), sm_sx1(i), cw, SM_KNOB_W);
        if (v != g_smDragV) { g_smDragV = v; g_smDragT = now; sm_set_ex(i, v, 1); }   /* applied once it rests (sm_frame) */
        g_smPX = lx; g_smPY = ly;
        return;
    }
    if (g_smBar) {                               /* the scroll thumb held: it follows the pointer on its track, the list by whole rows */
        float y = ly - g_smBarGrab, hi = SM_TOP + SM_SBLEN - sm_sb_len(g_smN);
        g_smBarY = y < SM_TOP ? SM_TOP : y > hi ? hi : y;
        g_smTop = sm_sb_row(g_smBarY, g_smN);
        g_smPX = lx; g_smPY = ly;
        return;
    }
    if ((lx != g_smPX || ly != g_smPY) && hit == SMH_CARD) g_smSel = ST_PRESET;
    else if ((lx != g_smPX || ly != g_smPY) && idx >= 0 && hit >= SMH_ROW && hit < SMH_THUMB && g_smKind[idx] != 'h') g_smSel = idx;   /* hover: highlight only */
    g_smPX = lx; g_smPY = ly;
    if (!press) return;
    if (hit == SMH_THUMB) { g_smBar = 1; g_smBarY = sm_sb_y(g_smTop, g_smN); g_smBarGrab = ly - g_smBarY; return; }
    if (hit == SMH_PGUP || hit == SMH_PGDN) { sm_scroll(g_smTop + (hit == SMH_PGUP ? -SM_VIS : SM_VIS)); return; }   /* the track: a page that way */
    g_smSelNow = 1;              /* a click: the info area follows at once */
    if (hit == SMH_CLOSE) { g_smCloseDown = g_smCloseHot = 1; return; }   /* closes on release (above) */
    if (hit == SMH_TAB && idx != g_smPage) sm_page(idx);
    else if (hit == SMH_PREV) sm_page(g_smPage - 1);
    else if (hit == SMH_GROUP) { if (idx != sm_tgrp(g_smSel)) g_smSel = sm_tgrp_row(idx, 0, 1); }
    else if (hit == SMH_CARD) { g_smSel = ST_PRESET; sm_set(ST_PRESET, idx); }
    else if (hit == SMH_NEXT) sm_page(g_smPage + 1);
    else if (hit == SMH_LEFT || hit == SMH_RIGHT) { g_smSel = idx; sm_choice(idx, hit == SMH_LEFT ? -1 : 1); }
    else if (hit == SMH_OFF || hit == SMH_ON) { g_smSel = idx; sm_set(idx, hit == SMH_ON); }
    else if (hit == SMH_KNOB) {
        g_smSel = idx; g_smDrag = idx; g_smGrab = lx - knob[idx];
        g_smDragV = g_smDragA = sm_row_eff(idx); g_smDragT = now;
    }
}
/* Backspace: every key changed since the menu opened back to its value then, on every page */
static void sm_undo(void) {
    int u;
    sm_commit();
    if (!g_smNUndo) return;
    for (u = 0; u < g_smNUndo; u++) sm_write(g_smUndo[u].file, g_smUndo[u].sec, g_smUndo[u].key, g_smUndo[u].old);   /* the text it had */
    LOG("settings menu: undone (%d setting(s))\r\n", g_smNUndo);
    g_smNUndo = 0; g_smSaved++;
    ls_now();
    sm_load_page(g_smPage);
    sm_render();
}

/* once per frame (EndFrame, main thread) */
static __attribute__((noinline)) void sm_frame_do(void);
static void sm_updown(int dir) {
    g_smSel = g_smText ? sm_tnext(g_smSel, dir, sm_custom()) : sm_next_sel(g_smKind, g_smN, g_smSel, dir);
    g_smSelNow = 1; g_smTop = sm_top_for(g_smTop, g_smKind, sm_list_n(), g_smSel);
}
static void sm_frame(void) {
    unsigned t0 = sm_t0();
    if (g_smOpen && g_smTmPrev) sm_tm(SMT_GAP, g_smTmPrev);   /* EndFrame to EndFrame */
    g_smTmPrev = g_smOpen ? t0 : 0;
    sm_frame_do();
    if (g_smOpen) { sm_tm(SMT_FRAME, t0); sm_tm_line(GetTickCount()); }
}
static __attribute__((noinline)) void sm_frame_do(void) {
    DWORD now = GetTickCount();
    int fg, menu, esc;
    if (!g_cfgMenuKey || !g_lsIni[0]) return;
    fg = sm_foreground();
    menu = fg && sm_down(g_cfgMenuKey);
    esc = fg && sm_down(0x1B) && (g_smOpen || g_smKeys[7][0]);   /* Escape is the menu's only while it is open (and until let go after closing it) */
    if (sm_key(g_smKeys[6], menu, now) && g_smKeys[6][1] == now + SM_REPEAT_MS) {   /* pressed now (not a repeat) */
        if (g_smOpen) sm_close("");
        else if (g_enCreated) sm_open();
        else LOG("settings menu: no texture slot yet\r\n");
    }
    if (g_smOpen && sm_key(g_smKeys[7], esc, now) && g_smKeys[7][1] == now + SM_REPEAT_MS) sm_close("");
    if (!esc) g_smKeys[7][0] = 0;
    g_smWasDown = menu || esc;
    if (g_smMouseHeld && !sm_down(0x01) && !(g_smMB & 1)) g_smMouseHeld = 0;
    g_hmPark = g_smOpen;         /* ui_layout.inc: the game's cursor rests off the world while the menu is open */
    g_smBlock = g_smOpen || g_smWasDown || g_smMouseHeld;   /* the keys (or the click) that closed it stay hidden until let go */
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
            if (sm_key(g_smKeys[0], sm_down(0x26), now)) sm_updown(-1);
            if (sm_key(g_smKeys[1], sm_down(0x28), now)) sm_updown(1);
            if (g_smKind[s] == 's') {
                if (left)  sm_set_ex(s, sm_stepr(g_smFollow[s] ? g_smVal[s] : e, e, -d, lo, hi), 1);
                if (right) sm_set_ex(s, sm_stepr(g_smFollow[s] ? g_smVal[s] : e, e, d, lo, hi), 1);
            } else {             /* switch / choice: presses only, no repeat while held */
                int fresh = 0;
                if (left  && g_smKeys[2][1] == now + SM_REPEAT_MS) fresh = -1;
                if (right && g_smKeys[3][1] == now + SM_REPEAT_MS) fresh = 1;
                if (enter) fresh = 2;
                if (g_smKind[s] == 'w' && fresh) sm_set(s, fresh == 2 ? !g_smVal[s] : fresh > 0);   /* Left = Off, Right = On, Enter toggles */
                if (g_smKind[s] == 'c' && fresh) sm_choice(s, fresh < 0 ? -1 : 1);   /* Enter = next */
            }
            if (sm_key(g_smKeys[4], sm_down(0x2E), now) && g_smFollow[s]) sm_set(s, 0);
        }
        if (sm_key(g_smKeys[5], sm_down(0x08), now) && g_smKeys[5][1] == now + SM_REPEAT_MS) sm_undo();
        {   /* the wheel: three rows a notch (120), not while a knob or the thumb is held */
            static int acc; int w = g_smWheel, k;
            acc = sm_list_n() > SM_VIS && g_smDrag < 0 && !g_smBar ? acc + w : 0;
            k = acc / 120; acc -= k * 120;
            if (k) sm_scroll(g_smTop - 3 * k);
        }
        sm_mouse(now);
        if (!g_smOpen) return;               /* closed by its button */
    }
    g_smWheel = 0;                           /* hidden from the game */
    {   /* the info area follows the selected row (C2): at once after a key or a click; under the pointer once it has rested
           SM_HOVER_MS on a row (sweeping over the rows redrew it at every row crossed, up to 13 times a second: LAUNCHER_PLAN 12.11 idea 2) */
        static int last = -1;
        static DWORD lastT;
        if (g_smSel != last) { last = g_smSel; lastT = now; }
        if (g_smRendered && g_smSel != g_smInfoRow && (g_smSelNow || now - lastT >= SM_HOVER_MS)) sm_render_part();
        g_smSelNow = 0;
    }
    if (g_smPend >= 0 && now - g_smPendT >= SM_SETTLE_MS && !(g_smKind[g_smPend] == 's' && (sm_down(0x25) || sm_down(0x27)))) sm_commit();   /* rested, or the arrow let go */
    if (!g_smRendered || g_smScrH != *EXE_SCREEN_H) sm_render();
    if (!g_smRendered || !en_base()) return;           /* the slot has no cached copy yet */
    if (g_smUpWait) g_smUpWait = 0;   /* a part redraw this frame: uploaded in the next one (LAUNCHER_PLAN 12.11 idea 3) */
    else if (!g_smUploaded) {   /* only the rows written since the last upload */
        unsigned t0 = sm_t0();
        g_fpgQuiet = 1; fpg_write_rows(EN_SLOT, g_enPix, EN_SIDE, g_smDirty0, g_smDirty1); g_fpgQuiet = 0;
        sm_tm(SMT_UPLOAD, t0); if (g_smDirty1 > g_smDirty0) g_smTmRows += g_smDirty1 - g_smDirty0;
        g_smUploaded = 1; g_smDirty0 = SM_SIDE; g_smDirty1 = 0;
        if (g_smHeldOn) { g_smI = g_smHeld; memcpy(g_smValue, g_smHeldVal, sizeof g_smValue); g_smHeldOn = 0; }   /* the texture now holds the new set */
    }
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
    unsigned t0;
    if (!g_smOpen || (!g_smUploaded && !g_smHeldOn) || !g_enHaveText || !g_fn[IDX_RenderAllBuffers]) return;
    t0 = sm_t0();
    ((RabFn)g_fn[IDX_RenderAllBuffers])();
    tbf_pass_end();              /* text_buffer.inc: the renderer's buffers start again */
    sm_draw();
    if (g_smCurNew) {            /* the game's cursor again, over the panel (C4): the panel drawn first, then the cursor */
        ((RabFn)g_fn[IDX_RenderAllBuffers])();
        tbf_pass_end();
        ui_draw_quad(g_smCurB, g_smCurM, g_smCurA3, g_smCurV);
    }
    sm_tm(SMT_DRAW, t0);         /* the game's buffers drawn early, the panel and the cursor */
    g_smCurNew = 0;              /* kept for the pointer: sm_frame runs before EndFrame's flush, where the cursor usually comes (session 17184) */
}
#endif
