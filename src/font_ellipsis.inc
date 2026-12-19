/* The ellipsis "..." (U+2026) in the redrawn interface fonts (2026-12-18, user: "Build"; DEVLOG
 * "the missing ellipsis" and "how the game handles a character its font lacks").
 *
 * The game's text uses "..." four times (the Letter to Gargos in French, Spanish and Italian, Mortan's
 * Journal in Italian), all in item descriptions (16xY). None of the game's fonts has it, and the
 * game drops a code its font lacks without a trace (no width, no stand-in: "continue...Moving" reads
 * "continueMoving"). Montserrat ExtraBold, which [Fonts] Interface draws 16xY/16xB/16xX from, has it.
 *
 * Each of the three fonts gives up its currency sign (U+00A4; no language's text uses it): that record answers
 * to U+2026 and gets a cell of its own in free page space, as wide as the face's "..." with its rings
 * (at most three of the font's full stops) and as tall as the font's full stop, on the same line.
 * font_hd.inc's interface redraw draws Montserrat's "..." into it (fpg_ui_code: U+2026 -> ANSI 0x85).
 * In every loaded font object (and its per-place copies) the record is moved to its place in code order
 * (the game finds codes from 0x100 up by a binary search of the sorted records) and the direct
 * table's currency sign entry says "no letter". The text keeps its one character; wrapping, spacing and
 * centring treat it like any other letter.
 * Only while the interface fonts are redrawn and the text hook is installed (as InterfaceSpacing):
 * with [Fonts] Interface=Original or Stock=1 the game's fonts are left as they are.
 *
 * To remove: this file, its #include and the el_install() call (soulbringer_modern.c), the U+2026
 * line in fpg_ui_code (font_pages.inc) and its selftest checks (tests/fonts/test_font_pages.c). */

#define EL_CODE  0x2026     /* the ellipsis */
#define EL_SPARE 0x00A4     /* the general currency sign: in every text font, in no language's text */
#define EL_ANSI  0x85       /* the ellipsis in the Windows ANSI code page, for GDI */

/* ---- plain C (tests/fonts/test_font_pages.c defines EL_CORE_ONLY) ---- */
typedef struct { int mat, u, v, w, h, yoff; } ElCell;

/* the new cell's width in texels: the face's "..." (ink page pixels) and its rings (r2 pixels a side) at page
   scale k, no narrower than one full stop and no wider than three */
static int el_width(int dotW, int k, int ink, int r2) {
    int w = k > 0 ? (ink + 2 * r2 + k - 1) / k : dotW;
    if (w > 3 * dotW) w = 3 * dotW;
    if (w < dotW) w = dotW;
    return w;
}

static int el_rec_is(const unsigned char* r, int code, const ElCell* c) {
    return (r[0] | (r[1] << 8)) == code && *(const int*)(r + 4) == c->mat && *(const int*)(r + 8) == c->u && *(const int*)(r + 0xC) == c->v
        && *(const int*)(r + 0x10) == c->w && *(const int*)(r + 0x14) == c->h && *(const short*)(r + 0x1C) == c->yoff;
}
static void el_rec_set(unsigned char* r, const ElCell* c) {
    r[0] = (unsigned char)(EL_CODE & 0xFF); r[1] = (unsigned char)(EL_CODE >> 8);
    *(int*)(r + 4) = c->mat; *(int*)(r + 8) = c->u; *(int*)(r + 0xC) = c->v;
    *(int*)(r + 0x10) = c->w; *(int*)(r + 0x14) = c->h; *(short*)(r + 0x1C) = (short)c->yoff;
}
/* a loaded font object: records (n x 32 bytes; sorted by code when sorted != 0, as the game's binary search needs)
   and its direct table for codes < 256 (256 x 32 bytes, or 0). The currency sign record as the file has it (o) becomes
   U+2026 in the new cell (nw), moved to its place in code order; the direct table's currency sign entry gets
   material -1 (no letter). Returns 1 if the record was changed, 0 if there was none (already done, or not this font). */
static int el_records(unsigned char* recs, int n, int sorted, unsigned char* direct, const ElCell* o, const ElCell* nw) {
    unsigned char tmp[32];
    int i, j;
    if (direct) {
        unsigned char* d = direct + EL_SPARE * 32;
        if (*(const int*)(d + 4) == o->mat && *(const int*)(d + 8) == o->u && *(const int*)(d + 0xC) == o->v) *(int*)(d + 4) = -1;
    }
    for (i = 0; i < n; i++) if (el_rec_is(recs + i * 32, EL_SPARE, o)) break;
    if (i == n) return 0;
    memcpy(tmp, recs + i * 32, 32);
    el_rec_set(tmp, nw);
    j = i;
    if (sorted)
        while (j + 1 < n && (recs[(j + 1) * 32] | (recs[(j + 1) * 32 + 1] << 8)) <= EL_CODE) { memcpy(recs + j * 32, recs + (j + 1) * 32, 32); j++; }
    memcpy(recs + j * 32, tmp, 32);
    return 1;
}

#ifndef EL_CORE_ONLY
/* ---- the DLL ---- */
#define EL_N 3
static const int g_elFile[EL_N] = { 7, 5, 6 };             /* td_file: 16xY, 16xB, 16xX (fpg_redraw_ui's order) */
static ElCell g_elOld[EL_N], g_elNew[EL_N];
static int    g_elHave[EL_N], g_elLogged[EL_N];
static void (*el_prevConvert)(unsigned char* font, int f);

static void el_convert(unsigned char* font, int ff) {
    int f, n;
    unsigned char *recs, *direct = 0;
    if (el_prevConvert) el_prevConvert(font, ff);
    for (f = 0; f < EL_N; f++) if (g_elFile[f] == ff) break;
    if (f == EL_N || !g_elHave[f]) return;
    n = *(int*)(font + 0x14);
    recs = (unsigned char*)*(DWORD*)(font + 4);
    if (n <= 0 || n > TX_MAXR || !recs || !readable(recs, (DWORD)n * 32)) return;
    if (*(int*)(font + 8)) {
        direct = (unsigned char*)*(DWORD*)(font + 0xC);
        if (!direct || !readable(direct, 256 * 32)) direct = 0;
    }
    if (el_records(recs, n, *(int*)(font + 0x1C), direct, &g_elOld[f], &g_elNew[f]) && g_elLogged[f] < 2) {
        g_elLogged[f]++;
        LOG("ellipsis: %s %08X: its currency-sign record answers to U+2026 (\"...\"), %s\r\n", tx_name(font), (DWORD)font,
            *(int*)(font + 0x1C) ? "moved to its place in the sorted records" : "records not sorted (linear search)");
    }
}

/* from tx_install(), after fpg_own_install() (its cells are in g_txFile, so the free space is known) and
   before us_install() (which narrows the new cell like every other interface glyph) */
static void el_install(void) {
    static unsigned char occ[4 * FPG_SIDE * FPG_SIDE];
    char path[700];
    FrCtx c;
    FpgMet m;
    int f, i, ink = 0, px, r2, added, made = 0;
    if (!g_cfgUiFont || !g_fpgK || !fr_load()) return;
    px = g_fpgK > 1 ? (g_fpgK + 1) / 2 : 1;
    r2 = 2 * px;                                           /* line + outer ring, as fpg_redraw_ui */
    fpg_ui_read_recs();
    if (g_fpgUiNRec[0] <= 0) { LOG("ellipsis: 16xY.fnt not read - off\r\n"); return; }
    wsprintfA(path, "%s%s", g_dir, g_fpgUiFile);
    added = fr_AddFontResourceExA(path, 0x10 /*FR_PRIVATE*/, 0);
    if (fr_open_face(&c, g_fpgUiFace, g_fpgUiWeight, fr_sans, 3)) {
        if (!g_fpgUiEm) g_fpgUiEm = fpg_ui_em(g_fpgUiRec[0], g_fpgUiNRec[0], g_fpgK, fr_metrics, &c, 2 * px);
        if (g_fpgUiEm && fr_met(&c, g_fpgUiEm, EL_ANSI, &m) && m.bbx > 0) ink = m.bbx;
    }
    fr_close(&c);
    if (added) fr_RemoveFontResourceExA(path, 0x10, 0);
    if (!ink) { LOG("ellipsis: the interface face has no \"...\" (or no face) - off\r\n"); return; }
    memset(occ, 0, sizeof occ);                            /* every glyph's rectangle (and a 1-texel gutter) is taken */
    for (f = 0; f < TD_NFONT; f++)
        for (i = 0; i < g_txFileN[f]; i++) {
            const TxRec* t = &g_txFile[f][i];
            if (t->w > 0 && t->h > 0) fpg_occupy(occ, t->mat, t->u, t->v, t->w, t->h);
        }
    if (g_cfgLog && !g_tdLoaded) td_load(g_dir);
    for (f = 0; f < EL_N; f++) {
        int ff = g_elFile[f], a = -1, d = -1, has = 0, rd = -1;
        FpgNewCell cell; TxKey* key; TxRec* t;
        g_elHave[f] = 0;
        for (i = 0; i < g_txFileN[ff]; i++) {
            const TxRec* q = &g_txFile[ff][i];
            if (q->code == EL_SPARE && q->w > 0 && q->h > 0 && a < 0) a = i;
            if (q->code == '.' && q->w > 0 && q->h > 0 && d < 0) d = i;
            if (q->code == EL_CODE) has = 1;
        }
        if (a < 0 || d < 0 || has || g_txFileN[ff] >= TX_MAXR) {
            LOG("ellipsis: %s.fnt: %s - left as it is\r\n", td_file[ff], has ? "already has U+2026" : a < 0 ? "no currency sign" : d < 0 ? "no full stop" : "too many records");
            continue;
        }
        for (i = 0; i < g_fpgUiNRec[f]; i++) if (g_fpgUiRec[f][i].code == '.') { rd = i; break; }
        memset(&cell, 0, sizeof cell);
        cell.code = EL_CODE;
        cell.w = el_width(g_txFile[ff][d].w, g_fpgK, ink, r2);
        cell.h = g_txFile[ff][d].h;
        cell.yoff = g_txFile[ff][d].yoff;
        if (rd < 0 || fpg_pack(occ, &cell, 1, fpg_veto, 0) != 1) { LOG("ellipsis: %s.fnt: no free page space for a %dx%d cell - left as it is\r\n", td_file[ff], cell.w, cell.h); continue; }
        t = &g_txFile[ff][a];
        g_elOld[f].mat = t->mat; g_elOld[f].u = t->u; g_elOld[f].v = t->v; g_elOld[f].w = t->w; g_elOld[f].h = t->h; g_elOld[f].yoff = t->yoff;
        g_elNew[f].mat = cell.slot; g_elNew[f].u = cell.u; g_elNew[f].v = cell.v; g_elNew[f].w = cell.w; g_elNew[f].h = cell.h; g_elNew[f].yoff = cell.yoff;
        g_txFile[ff][g_txFileN[ff]++] = *t;                /* the original currency sign stays known: a font object left unconverted still matches its file */
        t->code = EL_CODE; t->mat = cell.slot; t->u = cell.u; t->v = cell.v; t->w = cell.w; t->h = cell.h; t->yoff = (short)cell.yoff;
        key = tx_slot(cell.slot, cell.u, cell.v, 1);
        if (key) { key->w = (short)cell.w; key->h = (short)cell.h; key->font = (signed char)ff; }
        td_add(EL_CODE, ff, cell.slot, cell.u, cell.v, cell.w, cell.h);
        for (i = 0; i < g_fpgUiNRec[f]; i++) {             /* what fpg_redraw_ui draws */
            FpgRec* r = &g_fpgUiRec[f][i];
            if (r->code != EL_SPARE || r->slot != g_elOld[f].mat || r->c.u != g_elOld[f].u || r->c.v != g_elOld[f].v) continue;
            r->code = EL_CODE; r->slot = (unsigned char)cell.slot;
            r->c.u = cell.u; r->c.v = cell.v; r->c.w = cell.w; r->c.h = cell.h; r->c.base = g_fpgUiRec[f][rd].c.base; r->yoff = cell.yoff;
            break;
        }
        g_elHave[f] = 1; made++;
        LOG("ellipsis: %s: U+2026 in the currency sign's place, its own cell %dx%d texels at page %02X %d,%d (full stop %d wide; face \"...\" %d px + rings, page scale %d)\r\n",
            td_file[ff], cell.w, cell.h, cell.slot, cell.u, cell.v, g_txFile[ff][d].w, ink, g_fpgK);
    }
    if (!made) return;
    el_prevConvert = tx_convert_hook;
    tx_convert_hook = el_convert;
}
#endif
