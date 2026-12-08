/* [FontFixes] NamesTooltipsSpacing (experimental, 2026-12-07, user): even gaps between the letters of the text
 * fonts drawn from Soulbringer Text: hbut (tooltips, place names such as "North Forest Shack" on the
 * loading screen) and mgrn / mred (names under the cursor, messages). Option C of the mockup in
 * tools/text_spacing_mockup.py. Research, measurements, limits and tuning options: docs/TEXT_FONT_SPACING.md.
 *
 * Two things made the gaps uneven (session 13816, "North Forest Shack" at 350 %, 4K: N-o-r-t and c-k
 * touching, other pairs 1-3 px apart):
 *   - own cells (fpg_new_cells, font_pages.inc) round each letter's advance to whole original texels,
 *     and the text hook scales those widths: at 350 % one texel is 3.5 screen px, so each letter could
 *     land up to 1.75 px from where the face puts it;
 *   - the face itself sets its letters very close (-1 .. +0.5 px between ink boxes), so even its exact
 *     advances leave some pairs touching and others apart.
 * Here every ASCII letter pair (codes 33-126) is spaced by its ink, row by row (k rows up and down too,
 * for diagonal neighbours): the pen distance at which the two letters' nearest fill is tfs_gap page
 * pixels apart (TFS_GAP, and at least both letters' outlines, fpg_edge_px: 4 at k = 4, so the outlines
 * meet without merging; the first build used 3 and they merged, session 15544), never more than TFS_MAXD page pixels from the face's own advance (so open pairs such as
 * "T." or "LT" keep the face's spacing). Measured once at layout time (tfs_build, from fpg_own_layout,
 * with the same em, cells and GDI face as the redraw), in page pixels at the page scale k.
 *
 * The game moves the pen by width + letter spacing + the pair's kerning adjust (the word measure
 * 0x4345A4 and the draw 0x432820 read the same table, so wrapping, tooltip boxes and auto-fit agree).
 * Own fonts have letter spacing 0, so after the text hook has scaled a font object (tx_scaled_hook,
 * text_scale.inc) each pair's adjust is set to round(distance * scale / k) - the letter's scaled width:
 * exact to the screen pixel at every text size, written as absolute values (a reload or a second call
 * gives the same table). Spaces and characters outside 33-126 keep their adjust; magc keeps its own
 * pair table ([FontFixes] MenuSpacing) and phil (the journal) is not changed.
 * Only with the text hook installed (some text size not 100 %), as the other own-metrics fonts.
 *
 * To remove: this file, its #include (soulbringer_modern.c, the font test), the tfs_build() call in
 * fpg_own_layout and its forward declaration (font_hd.inc), tx_scaled_hook and its calls in
 * tx_scale_font (text_scale.inc), g_cfgTextFontSpacing, the ini/SETTINGS entries and the replay key. */

/* ---- plain C (tests/fonts/test_font_pages.c defines TFS_CORE_ONLY; needs font_pages.inc and font_overhang.inc) ---- */

#define TFS_NONE   (-32768)                 /* no distance: the pair keeps its adjust */
#define TFS_GAP(k)  ((7 * (k)) / 8)         /* page pixels between the nearest ink, at least (k = 4: 3, about 2.6 px at 350 %) */
#define TFS_MAXD(k) ((k) + (k) / 8)         /* page pixels the pen may move from the face's advance (k = 4: 4) */

/* room (page pixels) between the fills of two letters drawn with outlines of `edge` pixels: TFS_GAP, and at
   least both outlines, so they meet without overlapping (session 15544: hbut's 2 px outlines merged at 3) */
static int tfs_gap(int k, int edge) { int g = TFS_GAP(k); return 2 * edge > g ? 2 * edge : g; }

/* pen distance (page pixels) from letter a to letter b whose nearest ink is `gap` pixels apart; cells
   a and b with their ink rows ia, ib (ink starts at cell->left); face = the face's own pen distance
   (advance of a + its centring shift - b's), kept when no rows meet and limited to face +- maxd */
static int tfs_pair(const FpgNewCell* a, const FoInk* ia, const FpgNewCell* b, const FoInk* ib, int face, int k, int gap, int maxd) {
    int i, d, any = 0, need = 0;
    for (i = 0; i < ia->rows; i++) {
        int y = ia->top - i;                /* pixels above the baseline */
        if (ia->r[i] < 0) continue;
        for (d = -k; d <= k; d++) {
            int j = ib->top - (y + d), v;
            if (j < 0 || j >= ib->rows || ib->l[j] < 0) continue;
            /* D + b->left + ib->l[j] - (a->left + ia->r[i]) - 1 >= gap */
            v = gap + 1 + a->left + ia->r[i] - b->left - ib->l[j];
            if (!any || v > need) { need = v; any = 1; }
        }
    }
    if (!any) return face;
    if (need < face - maxd) need = face - maxd;
    if (need > face + maxd) need = face + maxd;
    return need;
}

/* kerning adjust (screen pixels) that puts the next pen `dist` page pixels on at page scale k and text
   scale pct, after a letter whose scaled width is w */
static int tfs_adjust(int dist, int w, int pct, int k) {
    long num = (long)dist * pct, den = 100L * k;
    long r = num >= 0 ? (2 * num + den) / (2 * den) : -((-2 * num + den) / (2 * den));
    return (int)r - w;
}

#ifndef TFS_CORE_ONLY
/* ---- the DLL ---- */
#define TFS_NF 3
static short g_tfsD[TFS_NF][FO_N][FO_N];   /* pen distance per ASCII pair, page pixels; TFS_NONE = keep */
static int   g_tfsReady;                   /* bit per entry: table made */
static int   g_tfsLogged[TFS_NF][8];       /* text scales logged already (0 = free) */

/* own-metrics font f (0 phil, 1 hbut, 2 magc, 3 mgrn, 4 mred) -> table, or -1 */
static int tfs_slot(int f) { return f == 1 ? 0 : f == 3 ? 1 : f == 4 ? 2 : -1; }

static void tfs_scaled(unsigned char* font, int ff, int pct);
/* from fpg_own_layout, right after the cells of font f were made (unpacked; left and w are final) */
static void tfs_build(int f, FrCtx* c, int em, const FpgNewCell* cells, int nc) {
    static unsigned char cov[FPG_MAXW * FPG_MAXW];
    const FpgNewCell* by[FO_N];
    short sh[FO_N], adv[FO_N];
    FoInk* ink;
    int t = tfs_slot(f), i, a, b, k = g_fpgK, pairs = 0, moved = 0, clamped = 0, gap = tfs_gap(g_fpgK, fpg_edge_px(f));
    if (t < 0) return;
    g_tfsReady &= ~(1 << t);
    memset(g_tfsLogged[t], 0, sizeof g_tfsLogged[t]);
    if (!g_cfgTextFontSpacing || k < 1) return;
    ink = (FoInk*)VirtualAlloc(0, sizeof(FoInk) * FO_N, 0x3000 /*MEM_COMMIT|MEM_RESERVE*/, 4 /*PAGE_READWRITE*/);
    if (!ink) { LOG("text font spacing: %s: no memory - off\r\n", g_fpgFontName[f]); return; }
    for (a = 0; a < FO_N; a++) { by[a] = 0; ink[a].rows = 0; sh[a] = adv[a] = 0; }
    for (i = 0; i < nc; i++) {
        const FpgNewCell* cl = &cells[i]; FpgMet m; int cw, ch, top;
        if (cl->code < 33 || cl->code > 126 || cl->over || cl->under) continue;
        if (!fr_met(c, em, cl->code, &m) || m.bbx <= 0) continue;
        if (!fr_glyph(c, cl->code, cov, &cw, &ch, &top)) continue;     /* fr_met left the face at em */
        fo_ink(&ink[cl->code - 33], cov, cw, ch, top);
        by[cl->code - 33] = cl; sh[cl->code - 33] = (short)(cl->left - m.ox); adv[cl->code - 33] = (short)m.adv;
    }
    for (a = 0; a < FO_N; a++)
        for (b = 0; b < FO_N; b++) {
            int face, dd;
            g_tfsD[t][a][b] = TFS_NONE;
            if (!by[a] || !by[b] || !ink[a].rows || !ink[b].rows) continue;
            face = adv[a] + sh[a] - sh[b];
            dd = tfs_pair(by[a], &ink[a], by[b], &ink[b], face, k, gap, TFS_MAXD(k));
            g_tfsD[t][a][b] = (short)dd;
            pairs++;
            if (dd != face) moved++;
            if (dd == face - TFS_MAXD(k) || dd == face + TFS_MAXD(k)) clamped++;
        }
    VirtualFree(ink, 0, 0x8000 /*MEM_RELEASE*/);
    if (pairs) { g_tfsReady |= 1 << t; tx_scaled_hook = tfs_scaled; }   /* checks fpg_own_font: harmless if own metrics end up off */
    LOG("text font spacing: %s: %d letter pair(s) spaced by their ink (fills %d page px apart at %dx, so outlines of %d px meet; at most %d px from the face's advance): %d moved, %d at the limit ([FontFixes] NamesTooltipsSpacing=1)\r\n",
        g_fpgFontName[f], pairs, gap, k, fpg_edge_px(f), TFS_MAXD(k), moved, clamped);
}

/* tx_scaled_hook (text_scale.inc): a font object at its final scale pct */
static void tfs_scaled(unsigned char* font, int ff, int pct) {
    int f = ff - FPG_FILE_PHIL, t = tfs_slot(f), i, j, set = 0, w[FO_N];
    unsigned char *d, *kt;
    int nk;
    if (t < 0 || !(g_tfsReady & (1 << t)) || !fpg_own_font(ff) || !readable(font, 0x30) || !*(int*)(font + 8)) return;
    d = (unsigned char*)*(DWORD*)(font + 0xC);
    if (!d || !readable(d, 256 * 32)) return;
    for (i = 0; i < FO_N; i++) {                      /* scaled widths, from the direct table (one entry per code) */
        unsigned char* r = d + (i + 33) * 32;
        w[i] = *(int*)(r + 4) != -1 && *(unsigned short*)r == i + 33 ? *(int*)(r + 0x10) : -1;
    }
    kt = (unsigned char*)*(DWORD*)(font + 0x24);
    nk = *(int*)(font + 0x28);
    if (!kt || nk <= 0 || nk > 1024 || !readable(kt, (DWORD)nk * 12)) return;
    for (i = 0; i < nk; i++) {
        unsigned short a = *(unsigned short*)(kt + i * 12);
        unsigned char* p = (unsigned char*)*(DWORD*)(kt + i * 12 + 4);
        int np = *(int*)(kt + i * 12 + 8);
        if (a < 33 || a > 126 || w[a - 33] < 0 || !p || np <= 0 || np > 1024 || !readable(p, (DWORD)np * 8)) continue;
        for (j = 0; j < np; j++) {
            unsigned short b = *(unsigned short*)(p + j * 8);
            int dist;
            if (b < 33 || b > 126) continue;
            dist = g_tfsD[t][a - 33][b - 33];
            if (dist == TFS_NONE) continue;
            *(int*)(p + j * 8 + 4) = tfs_adjust(dist, w[a - 33], pct, g_fpgK);
            set++;
        }
    }
    for (i = 0; i < 8 && g_tfsLogged[t][i] && g_tfsLogged[t][i] != pct; i++) ;
    if (i < 8 && !g_tfsLogged[t][i]) {                /* once per font and scale */
        g_tfsLogged[t][i] = pct;
        LOG("text font spacing: %s at %d%%: %d letter pair(s) kerned to the screen pixel\r\n", g_fpgFontName[f], pct, set);
    }
}
#endif
