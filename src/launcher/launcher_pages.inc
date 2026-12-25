/* launcher_pages.inc - the launcher's settings tabs, window part (LAUNCHER_PLAN phase 2, 2026-12-13).
 * Included by sbm_launcher.c after its window helpers. Each tab is its own child window (class
 * SbmSettingsPage, scrolling), built once and then only shown or hidden: its rows come from the
 * settings table (launcher_rows.inc): a heading, or a label with a slider (trackbar, its value beside
 * it), a switch (checkbox) or a choice (drop-down). The tabs not yet opened are built one per timer tick
 * after the window shows, so the first visit is quick too.
 * Changes are kept and written together once they rest (LP_SAVE_TICKS timer ticks), before Play and when
 * the launcher closes: the file is read again then and only the changed rows' values are set in it
 * (lc_ini_set: only the value's bytes change, comments and spacing stay; a backup of the player's file
 * once), so an edit made meanwhile elsewhere (the in-game menu) is kept. Below the page, the focused row's
 * description: the comments above its key in the player's SoulbringerModern.ini (read once, sm_desc_*),
 * or the table's own text for DXWrapper's rows.
 * Speed (2026-12-13, user: "slow and sluggish"): no controls made on a tab change, no file written per
 * step, a value's text set only when it changes, scrolling by ScrollWindowEx (children moved with it). */

#define IDC_PAGE0  120     /* page windows: IDC_PAGE0 + sm_pages index */
#define IDC_SDESC  118     /* the description under them */
#define LP_ID0     2000    /* row i: label LP_ID0 + 3i, control + 1, value + 2 */
#define LP_TIMER   1       /* 150 ms: focus, saving, building the other tabs */
#define LP_SAVE_TICKS 2    /* written after 2 quiet ticks (0.3-0.45 s) */

typedef struct {
    HWND   wnd;                         /* 0 = not built */
    int    n, scroll, h;                /* rows, scrolled pixels, total height */
    LpRow  r[LP_MAXROWS];
    int    val[LP_MAXROWS];
    int    shV[LP_MAXROWS], shE[LP_MAXROWS];   /* the value and size last shown (text set only on change) */
    char   dirty[LP_MAXROWS];
    HWND   lab[LP_MAXROWS], ctl[LP_MAXROWS], show[LP_MAXROWS];
} LpPage;

static int     g_ntabs;                 /* settings tabs in the list (between Play and About) */
static int     g_tabPage[SM_NPAGES];    /* tab -> sm_pages index */
static LpPage  g_pg[SM_NPAGES];
static int     g_cur = -1;              /* the sm_pages index shown */
static int     g_lpFocus = -1;          /* the row whose description is shown (of g_cur) */
static int     g_dirty, g_quiet;        /* changes not yet written; timer ticks since the last change */
static char    g_dxw[320];              /* <folder>\dxwrapper.ini */
static char   *g_descT;                 /* SoulbringerModern.ini as read at start: the descriptions */
static int     g_descN;
static char   *g_descD;                 /* SoulbringerModern\default_settings.ini (the shipped ini): the
                                           descriptions an older ini lacks (2026-12-24) */
static int     g_descDN;
static RECT    g_at;                    /* where the tabs go (layout() tells lp_tab, also on Play) */
static int     g_hasF[2];               /* the files exist (SoulbringerModern.ini, dxwrapper.ini) */

typedef struct { UINT cbSize, fMask; int nMin, nMax; UINT nPage; int nPos, nTrackPos; } SCROLLINFO;
IMP int     WINAPI SetScrollInfo(HWND, int, const SCROLLINFO*, BOOL);
IMP HWND    WINAPI GetFocus(void);
IMP UINT    WINAPI SetTimer(HWND, UINT, UINT, void*);
IMP int     WINAPI ScrollWindowEx(HWND, int, int, const RECT*, const RECT*, HANDLE, RECT*, UINT);

static const char *lp_path(int file) { return file == SM_DXW ? g_dxw : g_ini; }
static int lp_fi(int file) { return file == SM_DXW; }
static int lp_row_h(const LpRow *r) { return r->kind == 'h' ? S(44) : S(36); }
static LpPage *lp_of(HWND w) { int p; for (p = 0; p < SM_NPAGES; p++) if (g_pg[p].wnd && g_pg[p].wnd == w) return &g_pg[p]; return 0; }

/* a row's value in use: its own, or a [Text] size's under the preset chosen */
static int lp_now(const LpPage *g, int i) { return g->r[i].kind == 't' ? lp_text_val(g->val, i) : g->val[i]; }
static void lp_show_value(LpPage *g, int i) {
    char o[48];
    int e, v = lp_now(g, i);
    if (!g->show[i]) return;
    e = g->r[i].kind == 't' && v <= 0 ? lp_text_eff(g->val, i) : 0;
    if (g->shV[i] == v && g->shE[i] == e) return;
    g->shV[i] = v; g->shE[i] = e;
    lp_show(&g->r[i], v, e, o);
    SetWindowTextA(g->show[i], o);
}

static void lp_scrollbar(LpPage *g) {
    RECT c;
    SCROLLINFO si;
    GetClientRect(g->wnd, &c);
    memset(&si, 0, sizeof si);
    si.cbSize = sizeof si; si.fMask = 7 /*SIF_RANGE|SIF_PAGE|SIF_POS*/;
    si.nMax = g->h - 1; si.nPage = (UINT)c.bottom; si.nPos = g->scroll;
    SetScrollInfo(g->wnd, 1 /*SB_VERT*/, &si, 1);
}
static int lp_clamp(LpPage *g, int s) {
    RECT c;
    GetClientRect(g->wnd, &c);
    if (s > g->h - c.bottom) s = g->h - c.bottom;
    return s < 0 ? 0 : s;
}

/* rows placed for the scroll position (on build and on a size change) */
static void lp_layout(LpPage *g) {
    RECT c;
    int i, y, w, lx, cx, cw, vw;
    GetClientRect(g->wnd, &c);
    w = c.right;
    g->h = S(8);
    for (i = 0; i < g->n; i++) g->h += lp_row_h(&g->r[i]);
    g->h += S(8);
    g->scroll = lp_clamp(g, g->scroll);
    lp_scrollbar(g);
    lx = S(4);
    cx = S(250);                               /* the controls' column */
    cw = w - cx - S(12);
    if (cw > S(420)) cw = S(420);
    vw = S(130);                               /* a slider's value beside it */
    y = S(8) - g->scroll;
    for (i = 0; i < g->n; i++) {
        const LpRow *r = &g->r[i];
        int ind = r->kind == 't' ? S(16) * r->depth : 0;
        if (r->kind == 'h') SetWindowPos(g->lab[i], 0, lx, y + S(14), w - lx - S(8), S(26), 0x14);
        else {
            SetWindowPos(g->lab[i], 0, lx + ind, y + S(7), cx - lx - ind - S(8), S(22), 0x14);
            if (r->kind == 's' || r->kind == 't') {
                SetWindowPos(g->ctl[i], 0, cx, y + S(8), cw - vw - S(8), S(27), 0x14);
                SetWindowPos(g->show[i], 0, cx + cw - vw, y + S(7), vw, S(22), 0x14);
            } else if (r->kind == 'w') SetWindowPos(g->ctl[i], 0, cx, y + S(5), S(120), S(26), 0x14);
            else SetWindowPos(g->ctl[i], 0, cx, y + S(3), cw < S(240) ? cw : S(240), S(300), 0x14);
        }
        y += lp_row_h(r);
    }
    InvalidateRect(g->wnd, 0, 1);
}

/* scrolled to s: the page's picture and children moved together, only the uncovered strip painted */
static void lp_scroll_to(LpPage *g, int s) {
    s = lp_clamp(g, s);
    if (s == g->scroll) return;
    ScrollWindowEx(g->wnd, 0, g->scroll - s, 0, 0, 0, 0, 1 | 2 | 4 /*SW_SCROLLCHILDREN|SW_INVALIDATE|SW_ERASE*/);
    g->scroll = s;
    lp_scrollbar(g);
    UpdateWindow(g->wnd);
}

static HWND lp_child(HWND parent, const char *cls, const char *text, DWORD style, int id) {
    HWND h = CreateWindowExA(0, cls, text, 0x40000000 /*WS_CHILD*/ | 0x10000000 /*WS_VISIBLE*/ | style, 0, 0, 10, 10,
                             parent, (HMENU)id, g_inst, 0);
    SendMessageA(h, 0x30 /*WM_SETFONT*/, (WPARAM)g_font, 0);
    return h;
}

/* the page of sm_pages[p], built hidden, values from the files (read once for all its rows) */
static void lp_build(int p, const RECT *at) {
    LpPage *g = &g_pg[p];
    char *t[2] = { 0, 0 }, lab[64];
    int n[2] = { 0, 0 }, i, k;
    HWND pw;
    if (g->wnd) return;
    pw = CreateWindowExA(0x10000 /*WS_EX_CONTROLPARENT*/, "SbmSettingsPage", "",
                         0x40000000 /*WS_CHILD*/ | 0x200000 /*WS_VSCROLL*/ | 0x2000000 /*WS_CLIPCHILDREN*/,
                         at->left, at->top, at->right - at->left, at->bottom - at->top, g_wnd, (HMENU)(IDC_PAGE0 + p), g_inst, 0);
    if (!pw) return;
    g->n = lp_rows(p, g->r, LP_MAXROWS);
    g->scroll = 0;
    if (g_hasF[0]) t[0] = file_read(g_ini, &n[0], 0);
    if (g_hasF[1]) t[1] = file_read(g_dxw, &n[1], 0);
    for (i = 0; i < g->n; i++) {
        const LpRow *r = &g->r[i];
        int f = lp_fi(r->file), id = LP_ID0 + 3 * i;
        g->val[i] = lp_value(r, t[f], n[f]);
        g->shV[i] = g->shE[i] = -9999; g->dirty[i] = 0;
        g->ctl[i] = g->show[i] = 0;
        lp_label(r, lab, sizeof lab);
        g->lab[i] = lp_child(pw, "STATIC", lab, 0x80 /*SS_NOPREFIX*/, id);
        if (r->kind == 'h') { SendMessageA(g->lab[i], 0x30, (WPARAM)g_head, 0); continue; }
        if (r->kind == 's' || r->kind == 't') {
            int m = lp_spos_max(r);
            g->ctl[i] = lp_child(pw, "msctls_trackbar32", "", 0x10000 /*WS_TABSTOP*/ | 0x10 /*TBS_NOTICKS*/, id + 1);
            SendMessageA(g->ctl[i], 0x406 /*TBM_SETRANGE*/, 0, (LPARAM)(m << 16));
            SendMessageA(g->ctl[i], 0x417 /*TBM_SETLINESIZE*/, 0, 1);
            SendMessageA(g->ctl[i], 0x415 /*TBM_SETPAGESIZE*/, 0, r->kind == 't' ? 5 : (m / 10 > 1 ? m / 10 : 1));
            SendMessageA(g->ctl[i], 0x405 /*TBM_SETPOS*/, 1, lp_spos(r, lp_now(g, i)));   /* (the presets' row is read first) */
            g->show[i] = lp_child(pw, "STATIC", "", 0x80, id + 2);
        } else if (r->kind == 'w') {
            g->ctl[i] = lp_child(pw, "BUTTON", "On", 0x10000 | 0x3 /*BS_AUTOCHECKBOX*/, id + 1);
            SendMessageA(g->ctl[i], 0xF1 /*BM_SETCHECK*/, g->val[i] ? 1 : 0, 0);
        } else {
            char v[32], d[48];
            g->ctl[i] = lp_child(pw, "COMBOBOX", "", 0x10000 | 0x3 /*CBS_DROPDOWNLIST*/ | 0x200000 /*WS_VSCROLL*/, id + 1);
            for (k = 0; sm_opt(r->opts, k, v, sizeof v, d, sizeof d); k++) SendMessageA(g->ctl[i], 0x143 /*CB_ADDSTRING*/, 0, (LPARAM)d);
            SendMessageA(g->ctl[i], 0x14E /*CB_SETCURSEL*/, g->val[i], 0);
        }
        if (!t[f]) EnableWindow(g->ctl[i], 0);  /* no such file: shown at its default, nothing changes */
    }
    heap_free(t[0]); heap_free(t[1]);
    g->wnd = pw;
    for (i = 0; i < g->n; i++) lp_show_value(g, i);
    lp_layout(g);
}

/* every changed row written: per file, read once, the values set, written once */
static void lp_flush(void) {
    int f, p, i;
    if (!g_dirty) return;
    g_dirty = 0;
    for (f = 0; f < 2; f++) {
        int n, nn, ch = 0, any = 0, failed = 0;
        const char *path = lp_path(f ? SM_DXW : 0);
        char *t, v[64];
        for (p = 0; p < SM_NPAGES; p++) for (i = 0; i < g_pg[p].n; i++) if (g_pg[p].dirty[i] && lp_fi(g_pg[p].r[i].file) == f) any = 1;
        if (!any) continue;
        t = file_read(path, &n, 8192);
        nn = n;
        for (p = 0; p < SM_NPAGES; p++) for (i = 0; i < g_pg[p].n; i++) {
            LpPage *g = &g_pg[p];
            int c = 0;
            if (!g->dirty[i] || lp_fi(g->r[i].file) != f) continue;
            g->dirty[i] = 0;
            if (!t || failed) continue;
            lp_write_text(&g->r[i], g->val[i], v, sizeof v);
            nn = lc_ini_set(t, nn, n + 8192, g->r[i].sec, g->r[i].key, v, &c);
            if (nn < 0) failed = 1; else if (c) ch = 1;
        }
        if (t && !failed && ch) {
            backup_once(path);
            if (!file_write(path, t, nn)) failed = 1;
        }
        if (!t || failed) {
            char err[400];
            wsprintfA(err, "Could not write %s", path);
            MessageBoxA(g_wnd, err, "Soulbringer Modern", 0x30 /*MB_ICONWARNING*/);
        }
        heap_free(t);
    }
}

static int lp_row_of(const LpPage *g, HWND h) {
    int i;
    if (!g || !h) return -1;
    for (i = 0; i < g->n; i++) if (h == g->ctl[i]) return i;
    return -1;
}

/* the focused row's description under the page */
static void lp_describe(int i) {
    static SmDesc d;
    char out[1200], txt[1500], lab[64], v[32], sh[48];
    const LpRow *r;
    const LpPage *g = g_cur >= 0 ? &g_pg[g_cur] : 0;
    int o = 0, k;
    if (i == g_lpFocus) return;
    g_lpFocus = i;
    if (!g || i < 0 || i >= g->n) { SetWindowTextA(item(IDC_SDESC), ""); return; }
    r = &g->r[i];
    out[0] = 0;
    if (r->desc) {
        if (r->kind == 'c' && sm_opt(r->opts, g->val[i], v, sizeof v, sh, sizeof sh)) sm_desc_text(r->desc, r->key, v, sh, out, sizeof out);
        else sm_desc_text(r->desc, r->key, 0, 0, out, sizeof out);
    } else {
        int f, a, b;
        for (f = 0; f < 2; f++) {          /* the player's ini, then the shipped one */
            const char *t = f ? g_descD : g_descT; int tn = f ? g_descDN : g_descN;
            if (!t) continue;
            sm_desc_begin(&d, r->sec, r->key);
            for (a = 0, b = 0; b <= tn && !d.found; b++)
                if (b == tn || t[b] == '\n') { sm_desc_line(&d, t + a, b - a); a = b + 1; }
            if (d.found && d.cur[0]) break;
        }
        if (f < 2) {
            if (r->kind == 'c' && sm_opt(r->opts, g->val[i], v, sizeof v, sh, sizeof sh)) sm_desc_text(d.cur, r->key, v, sh, out, sizeof out);
            else sm_desc_text(d.cur, r->key, 0, 0, out, sizeof out);
        }
    }
    lp_label(r, lab, sizeof lab);
    for (k = 0; lab[k] && o < 80; k++) txt[o++] = lab[k];
    if (r->flags & SM_EXP) { const char *e = " (experimental)"; for (k = 0; e[k]; k++) txt[o++] = e[k]; }
    if (r->file == SM_DXW) { const char *e = " - dxwrapper.ini"; for (k = 0; e[k]; k++) txt[o++] = e[k]; }
    txt[o++] = '\r'; txt[o++] = '\n';
    for (k = 0; out[k] && o < (int)sizeof txt - 3; k++) {
        if (out[k] == '\n') { txt[o++] = '\r'; txt[o++] = '\n'; }
        else txt[o++] = out[k];
    }
    if (!out[0] && !g_hasF[lp_fi(r->file)]) {
        const char *e = r->file == SM_DXW ? "DXWrapper is not installed (no dxwrapper.ini in the game folder)."
                                          : "Soulbringer Modern is not installed in this folder.";
        for (k = 0; e[k] && o < (int)sizeof txt - 1; k++) txt[o++] = e[k];
    }
    txt[o] = 0;
    SetWindowTextA(item(IDC_SDESC), txt);
}

/* a drop-down list of the page is open */
static int lp_dropped(const LpPage *g) {
    int i;
    for (i = 0; i < g->n; i++) if (g->r[i].kind == 'c' && SendMessageA(g->ctl[i], 0x157 /*CB_GETDROPPEDSTATE*/, 0, 0)) return 1;
    return 0;
}

/* the focused control's row: described, and scrolled into view once, when the focus comes to it (Tab, a click)
 * or a key moves its slider; the page then scrolls freely (2026-12-16: every tick pulled it back) */
static HWND g_lpSeen;
static void lp_follow_focus(void) {
    LpPage *g = g_cur >= 0 ? &g_pg[g_cur] : 0;
    int i = lp_row_of(g, GetFocus()), y, k;
    RECT c;
    if (i < 0) { g_lpSeen = 0; return; }
    lp_describe(i);
    if (g->ctl[i] == g_lpSeen || lp_dropped(g)) return;
    g_lpSeen = g->ctl[i];
    for (y = S(8), k = 0; k < i; k++) y += lp_row_h(&g->r[k]);
    GetClientRect(g->wnd, &c);
    if (y - S(44) < g->scroll) lp_scroll_to(g, y - S(44));      /* its heading too, when it has one */
    else if (y + lp_row_h(&g->r[i]) > g->scroll + c.bottom) lp_scroll_to(g, y + lp_row_h(&g->r[i]) - c.bottom);
}

static void lp_changed(LpPage *g, int i, int v) {
    int k;
    if (i < 0 || i >= g->n || v == lp_now(g, i)) return;
    if (g->r[i].kind == 't' && lp_text_unpreset(g->val, g->dirty)) SendMessageA(g->ctl[LP_PRESET], 0x14E /*CB_SETCURSEL*/, TP_CUSTOM, 0);
    g->val[i] = v;
    g->dirty[i] = 1; g_dirty = 1; g_quiet = 0;
    if (i == LP_PRESET && g->n > LP_SIZE0 && g->r[LP_SIZE0].kind == 't')   /* a preset: every slider where it puts it */
        for (k = LP_SIZE0; k < g->n; k++) { SendMessageA(g->ctl[k], 0x405 /*TBM_SETPOS*/, 1, lp_spos(&g->r[k], lp_now(g, k))); lp_show_value(g, k); }
    if (g->r[i].kind == 't') { for (k = 0; k < g->n; k++) lp_show_value(g, k); }   /* the sizes that follow it */
    else lp_show_value(g, i);
    if (g->r[i].kind == 'c' && g_cur >= 0 && g == &g_pg[g_cur]) { g_lpFocus = -2; lp_describe(i); }   /* the chosen option's line */
}

/* the mouse wheel anywhere over the window scrolls the shown page; it never changes a slider or a closed
 * drop-down list (2026-12-16: Windows gives the wheel to the control under the pointer). 0 = an open list's own */
static int lp_wheel(int delta) {
    LpPage *g = g_cur >= 0 ? &g_pg[g_cur] : 0;
    if (!g || !g->wnd) return 1;
    if (lp_dropped(g)) return 0;
    lp_scroll_to(g, g->scroll - delta * S(36) * 3 / 120);      /* three rows a notch */
    return 1;
}

static LRESULT CALLBACK lp_proc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
    LpPage *g = lp_of(w);
    switch (msg) {
    case 0x5: /* WM_SIZE */
        if (g) lp_layout(g);
        return 0;
    case 0x115: { /* WM_VSCROLL */
        RECT c;
        int code = (int)(wp & 0xFFFF), s;
        if (!g) return 0;
        s = g->scroll;
        GetClientRect(w, &c);
        if (code == 0) s -= S(36); else if (code == 1) s += S(36);
        else if (code == 2) s -= c.bottom; else if (code == 3) s += c.bottom;
        else if (code == 4 || code == 5) s = (int)(wp >> 16);
        else if (code == 6) s = 0; else if (code == 7) s = g->h;
        lp_scroll_to(g, s);
        return 0; }
    case 0x114: { /* WM_HSCROLL from a slider: shown at once, written once it rests */
        int i = lp_row_of(g, (HWND)lp);
        if (i >= 0) {
            int code = (int)(wp & 0xFFFF);
            if (code <= 3 || code == 6 || code == 7) g_lpSeen = 0;      /* moved by a key: back in view */
            lp_changed(g, i, lp_sval(&g->r[i], (int)SendMessageA((HWND)lp, 0x400 /*TBM_GETPOS*/, 0, 0)));
            lp_describe(i);
        }
        return 0; }
    case 0x111: { /* WM_COMMAND: a switch or a choice */
        int id = (int)(wp & 0xFFFF), code = (int)(wp >> 16), i = (id - LP_ID0) / 3;
        if (g && id >= LP_ID0 && i < g->n && (HWND)lp == g->ctl[i]) {
            if (g->r[i].kind == 'w' && code == 0 /*BN_CLICKED*/) lp_changed(g, i, (int)SendMessageA(g->ctl[i], 0xF0 /*BM_GETCHECK*/, 0, 0) == 1);
            else if (g->r[i].kind == 'c' && code == 1 /*CBN_SELCHANGE*/) {
                int s = (int)SendMessageA(g->ctl[i], 0x147 /*CB_GETCURSEL*/, 0, 0);
                if (s >= 0) lp_changed(g, i, s);
            }
            lp_describe(i);
        }
        return 0; }
    case 0x138: /* WM_CTLCOLORSTATIC: labels, headings, checkboxes and sliders on the window colour */
    {   int gray = 0, i;
        if (g) for (i = 0; i < g->n; i++) if ((HWND)lp == g->show[i]) gray = 1;
        SetBkColor((HDC)wp, GetSysColor(5));
        SetTextColor((HDC)wp, GetSysColor(gray ? 17 : 8));
        return (LRESULT)GetSysColorBrush(5); }
    }
    return DefWindowProcA(w, msg, wp, lp);
}

/* the shown tab: sm_pages index p (-1 none) placed at x, y, w, h; the others hidden */
static void lp_tab(int p, int x, int y, int w, int h) {
    RECT at;
    int q;
    at.left = x; at.top = y; at.right = x + w; at.bottom = y + h;
    g_at = at;
    if (p >= 0) lp_build(p, &at);
    for (q = 0; q < SM_NPAGES; q++) if (g_pg[q].wnd && q != p) ShowWindow(g_pg[q].wnd, 0);
    if (p >= 0 && g_pg[p].wnd) {
        SetWindowPos(g_pg[p].wnd, 0, x, y, w, h, 0x14);     /* WM_SIZE (layout) only when its size changed */
        ShowWindow(g_pg[p].wnd, 8 /*SW_SHOWNA*/);
    }
    if (p != g_cur) { g_cur = p; g_lpFocus = -2; lp_describe(-1); }
    ShowWindow(item(IDC_SDESC), p >= 0 ? 8 : 0);
}

/* every 150 ms: the focus followed, changes written once they rest, one more tab built in the background */
static void lp_tick(int onTab) {
    int q;
    if (onTab) lp_follow_focus();
    if (g_dirty && ++g_quiet >= LP_SAVE_TICKS) lp_flush();
    for (q = 0; q < g_ntabs; q++) {
        int p = g_tabPage[q];
        if (!g_pg[p].wnd) {
            lp_build(p, &g_at);                   /* at its place and size: no layout again when shown */
            break;
        }
    }
}

/* new fonts (a DPI change): the built tabs made again */
static void lp_refont(void) {
    int p;
    lp_flush();
    for (p = 0; p < SM_NPAGES; p++) if (g_pg[p].wnd) { DestroyWindow(g_pg[p].wnd); g_pg[p].wnd = 0; g_pg[p].n = 0; }
    g_cur = -1;
}

/* the tabs: in the page list after Play, in the menu's order (About stays the launcher's own) */
static void lp_init(void) {
    WNDCLASSEXA wc;
    int p;
    wsprintfA(g_dxw, "%sdxwrapper.ini", g_dir);
    g_hasF[0] = exists(g_ini); g_hasF[1] = exists(g_dxw);
    if (g_hasF[0]) g_descT = file_read(g_ini, &g_descN, 0);
    {
        char p[340];
        wsprintfA(p, "%sSoulbringerModern\\default_settings.ini", g_dir);
        if (exists(p)) g_descD = file_read(p, &g_descDN, 0);
    }
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.proc = lp_proc;
    wc.inst = g_inst;
    wc.cur = LoadCursorA(0, (const char*)32512);
    wc.bg = GetSysColorBrush(5 /*COLOR_WINDOW*/);
    wc.name = "SbmSettingsPage";
    RegisterClassExA(&wc);
    add("STATIC", "", 0x80, IDC_SDESC);
    g_ntabs = 0;
    for (p = 0; p < SM_NPAGES; p++) if (lp_page_shown(p)) {
        g_tabPage[g_ntabs++] = p;
        SendMessageA(item(IDC_NAV), 0x180 /*LB_ADDSTRING*/, 0, (LPARAM)sm_pages[p].name);
    }
}
