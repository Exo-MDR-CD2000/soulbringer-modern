/* [Fixes] InterfaceFontSpacing (experimental, 2026-12-07, user): even gaps between the letters of the
 * redrawn interface fonts 16xY / 16xB / 16xX ([Fonts] Interface: Montserrat ExtraBold in layers).
 *
 * The interface letters are drawn centred into the old pixel font's rectangles (font_hd.inc
 * fpg_redraw_ui, fpg_glyph_layers: condensed when letter + rings is wider) and spaced as the old font
 * was: x += width + letter spacing + kerning adjust (1 for letter pairs) or + 1 (digits, marks: not in
 * the kerning table). Two things made the gaps uneven (screenshots SBM_19840_001-003, 4K, text at 250%):
 *   - a glyph narrower than its rectangle leaves the rest as gap: '0' is 10 texels wide (other digits 8),
 *     Montserrat's 0 needs 9, so "100/100", "84/100", "33/200" had 7-8 px after each 0 (4-5 elsewhere);
 *   - the game sets 16xY's letter spacing to -1 and leaves 16xB/16xX at 0, so the lilac HUD move labels
 *     ("CUT LOW", 16xB) sat one texel (2.5 px at 250%) looser than the yellow ones ("CUT", 16xY).
 * Here every glyph is spaced by what is drawn: its letter plus the rings (vis = min(ink, w*k - 2*R2) +
 * 2*R2 page pixels). Its record gets the narrowest width that holds that (never wider than the old
 * rectangle: the page around it belongs to other glyphs), the letter is redrawn centred in it, the
 * three fonts get 16xY's letter spacing (-1, written into the loaded font; the game's setter only
 * gives it to 16xY), and each letter pair's kerning adjust is 1 (as in the files) minus half of both
 * letters' slack, so the rings of neighbours touch (the yellow labels' look). Digits and marks have no
 * kerning pairs (advance = width - 1 + the game's constant 1 px): they keep less than one texel of
 * slack, as tight as 16xY's digits were.
 * Only with the text hook installed (some text size not 100 %), as the other own-metrics fonts.
 *
 * To remove: this file, its #include and the us_install() call (soulbringer_modern.c), us_cell() in
 * fpg_redraw_ui and the fpg_ui_read_recs split (font_hd.inc), g_cfgUiSpacing, the ini/SETTINGS entries
 * and the replay test's key. */

/* ---- plain C (tests/fonts/test_font_pages.c defines US_CORE_ONLY) ---- */

/* new width (texels) of a glyph w texels wide whose letter is ink page pixels wide, drawn with rings of
   r2 pixels at page scale k; *slack2 = page pixels of the new width not covered by letter + rings */
static int us_width(int w, int k, int ink, int r2, int* slack2) {
    int vis, nw, rw;
    if (w < 1 || k < 1) { *slack2 = 0; return w; }
    rw = ink; if (rw > w * k - 2 * r2) rw = w * k - 2 * r2; if (rw < 1) rw = 1;
    vis = rw + 2 * r2;
    nw = (vis + k - 1) / k;
    if (nw > w) nw = w;
    if (nw < 1) nw = 1;
    rw = ink; if (rw > nw * k - 2 * r2) rw = nw * k - 2 * r2; if (rw < 1) rw = 1;
    *slack2 = nw * k - (rw + 2 * r2);
    if (*slack2 < 0) *slack2 = 0;
    return nw;
}
/* kerning adjust (texels) for a pair whose glyphs leave slack2 a and b: closes half of each, rounded */
static int us_adjust(int s2a, int s2b, int k) {
    int s = s2a + s2b;
    if (k < 1 || s <= 0) return 0;
    return -((s + k) / (2 * k));
}

#ifndef US_CORE_ONLY
/* ---- the DLL ---- */
#define US_N 3
static const int g_usFile[US_N] = { 7, 5, 6 };             /* td_file: 16xY, 16xB, 16xX (fpg_redraw_ui's order) */
static short g_usOrigW[US_N][TX_MAXR];                     /* g_txFile widths before (0 = record untouched) */
static unsigned char g_usSlack[US_N][256];                 /* slack2 by code */
static int   g_usOn;
static void (*us_prevConvert)(unsigned char* font, int f);
#define US_SPACING (-1)                                     /* 16xY's letter spacing, for all three */

static int us_font(int ff) { int i; for (i = 0; i < US_N; i++) if (g_usFile[i] == ff) return i; return -1; }

/* the cell fpg_redraw_ui draws a record of interface font f into: the new width */
static void us_cell(int f, int code, int mat, FpgCell* c) {
    int ff, i;
    if (!g_usOn || f < 0 || f >= US_N) return;
    ff = g_usFile[f];
    for (i = 0; i < g_txFileN[ff]; i++) {
        const TxRec* t = &g_txFile[ff][i];
        if (g_usOrigW[f][i] && t->code == code && t->mat == mat && t->u == c->u && t->v == c->v) { c->w = t->w; return; }
    }
}

/* a loaded 16x font: records to the new widths (sorted and direct table), letter spacing, kerning adjusts per pair */
static void us_rec(int f, unsigned char* r) {
    int ff = g_usFile[f], i, code = *(unsigned short*)r, mat = *(int*)(r + 4), u = *(int*)(r + 8), v = *(int*)(r + 0xC), w = *(int*)(r + 0x10);
    for (i = 0; i < g_txFileN[ff]; i++) {
        const TxRec* t = &g_txFile[ff][i];
        if (!g_usOrigW[f][i] || t->code != code || t->mat != mat || t->u != u || t->v != v) continue;
        if (w == g_usOrigW[f][i]) *(int*)(r + 0x10) = t->w;
        return;
    }
}
static void us_convert(unsigned char* font, int ff) {
    int f = us_font(ff), n, i, j;
    unsigned char* recs;
    if (us_prevConvert) us_prevConvert(font, ff);
    if (!g_usOn || f < 0) return;
    n = *(int*)(font + 0x14);
    recs = (unsigned char*)*(DWORD*)(font + 4);
    if (n <= 0 || n > TX_MAXR || !readable(recs, (DWORD)n * 32)) return;
    for (i = 0; i < n; i++) us_rec(f, recs + i * 32);
    if (*(int*)(font + 8)) {
        unsigned char* d = (unsigned char*)*(DWORD*)(font + 0xC);
        if (d && readable(d, 256 * 32))
            for (i = 0; i < 256; i++) if (*(int*)(d + i * 32 + 4) != -1) us_rec(f, d + i * 32);
    }
    {   unsigned char* k = (unsigned char*)*(DWORD*)(font + 0x24);
        int nk = *(int*)(font + 0x28);
        if (k && nk > 0 && nk <= 1024 && readable(k, (DWORD)nk * 12))
            for (i = 0; i < nk; i++) {
                unsigned char* p = (unsigned char*)*(DWORD*)(k + i * 12 + 4);
                int np = *(int*)(k + i * 12 + 8);
                unsigned short a = *(unsigned short*)(k + i * 12);
                if (p && np > 0 && np <= 1024 && readable(p, (DWORD)np * 8))
                    for (j = 0; j < np; j++) {
                        unsigned short b = *(unsigned short*)(p + j * 8);
                        *(int*)(p + j * 8 + 4) = 1 + us_adjust(a < 256 ? g_usSlack[f][a] : 0, b < 256 ? g_usSlack[f][b] : 0, g_fpgK);
                    }
            }
    }
    *(int*)(font + 0x2C) = US_SPACING;     /* before scaling: text_scale.inc takes it as the font's raw spacing */
}

/* from tx_install(), after fpg_own_install(): new widths from the face at the em fpg_redraw_ui uses */
static void us_install(void) {
    char path[700];
    FrCtx c;
    int f, i, added, px, r2, changed = 0;
    g_usOn = 0;
    if (!g_cfgUiSpacing || !g_cfgUiFont || !g_fpgK || !fr_load()) return;
    px = g_fpgK > 1 ? (g_fpgK + 1) / 2 : 1;
    r2 = 2 * px;                                           /* line + outer ring, as fpg_redraw_ui */
    fpg_ui_read_recs();
    if (g_fpgUiNRec[0] <= 0) { LOG("interface font spacing: 16xY.fnt not read - off\r\n"); return; }
    wsprintfA(path, "%s%s", g_dir, g_fpgUiFile);
    added = fr_AddFontResourceExA(path, 0x10 /*FR_PRIVATE*/, 0);
    if (fr_open_face(&c, g_fpgUiFace, g_fpgUiWeight, fr_sans, 3)) {
        if (!g_fpgUiEm) g_fpgUiEm = fpg_ui_em(g_fpgUiRec[0], g_fpgUiNRec[0], g_fpgK, fr_metrics, &c, 2 * px);
        if (g_fpgUiEm)
            for (f = 0; f < US_N; f++) {
                int ff = g_usFile[f];
                for (i = 0; i < g_txFileN[ff] && i < TX_MAXR; i++) {
                    TxRec* t = &g_txFile[ff][i];
                    FpgMet m; int s2, nw;
                    g_usOrigW[f][i] = 0;
                    if (t->code < 33 || t->w <= 0 || t->h <= 0) continue;
                    if (!fr_met(&c, g_fpgUiEm, fpg_ui_code(t->code), &m) || m.bbx <= 0) continue;
                    nw = us_width(t->w, g_fpgK, m.bbx, r2, &s2);
                    if (t->code < 256) g_usSlack[f][t->code] = (unsigned char)(s2 > 255 ? 255 : s2);
                    g_usOrigW[f][i] = (short)t->w;
                    if (nw != t->w) changed++;
                    t->w = nw;
                }
            }
        g_usOn = g_fpgUiEm != 0;
    }
    fr_close(&c);
    if (added) fr_RemoveFontResourceExA(path, 0x10, 0);
    if (!g_usOn) { LOG("interface font spacing: no usable face - off\r\n"); return; }
    us_prevConvert = tx_convert_hook;
    tx_convert_hook = us_convert;
    {   int z = -1, e = -1;
        for (i = 0; i < g_txFileN[7]; i++) { if (g_txFile[7][i].code == '0') z = i; if (g_txFile[7][i].code == '8') e = i; }
        LOG("interface font spacing: on (letters at %d px em, rings %d px): %d glyph widths narrowed in 16xY/16xB/16xX ('0' %d -> %d, '8' %d -> %d texels), letter spacing -1 in all three (as 16xY), letter pairs kerned by their slack ([Fixes] InterfaceFontSpacing=1)\r\n",
            g_fpgUiEm, r2, changed, z >= 0 ? g_usOrigW[0][z] : 0, z >= 0 ? g_txFile[7][z].w : 0, e >= 0 ? g_usOrigW[0][e] : 0, e >= 0 ? g_txFile[7][e].w : 0);
    }
}
#endif
