/* [FontFixes] MenuSpacing (experimental, 2026-12-07, user): letters of the redrawn menu font whose
 * ink reaches past their advance (Soulbringer Uncial: f, j, R, h, r, x) keep the face's spacing.
 *
 * Own cells (fpg_new_cells, font_pages.inc) make a glyph's cell its advance; ink more than one unit
 * wider widens the cell and centres the advance in it. The game moves the pen by the record's width
 * (DEVLOG "Advance"), so such a letter took its ink's width: a gap on both sides ("Info grames"; the
 * f 9 units instead of 6, the j 8 instead of 4, at k = 4). The face means the f's hook to hang over the
 * next letter and the j's and x's left strokes under the previous one.
 *
 * Here those cells are made again: the cell starts `under` units left of the pen (the ink's own left
 * bearing) and reaches as far right as the ink (`over` units past the advance). The text hook gives
 * both back through the font's kerning table (font_hd.inc fpg_convert): the adjust of a pair (a, b) is
 * -over(a) - under(b), so each letter still moves the pen by its own advance. Same idea as the Q tail
 * ([FontFixes] MenuQTail, the overlap path of fpg_new_cells); a Q that already has its tail cell is left
 * alone. Only ASCII letters and marks (33-126): the .fnt kerning tables cover them, other characters
 * (accented letters) have no pairs and keep the widened cell.
 *
 * Plain C, shared with tests/fonts/test_font_pages.c. To remove the fix: this file, its #include in
 * font_hd.inc and the test, the fo_overhang() call in fpg_own_layout, the fo_under table in fpg_convert, the
 * FpgNewCell.under field (font_pages.inc), g_cfgMenuOverhang (soulbringer_modern.c), the ini/SETTINGS
 * entries and the replay test's key. */

/* the nc cells of one font, made by fpg_new_cells with the same k, em, m, ctx; returns the number
   of cells changed. A cell's src is not used. */
static int fo_overhang(int k, int em, FpgGlyphMetrics m, void* ctx, FpgNewCell* cells, int nc) {
    int i, changed = 0;
    for (i = 0; i < nc; i++) {
        FpgNewCell* c = &cells[i];
        FpgMet g; int w, base, under, left, wo;
        if (c->code < 33 || c->code > 126 || c->over || c->under) continue;
        if (!m(ctx, em, c->code, &g) || g.bbx <= 0) continue;
        w = (g.adv + k / 2) / k;                        /* the advance in units, as fpg_new_cells (spacing 0) */
        if (w < 1) w = 1;
        if (w * k + k >= g.bbx) continue;               /* condensed there, not widened: nothing to give back */
        base = g.ox + (w * k - g.adv) / 2;              /* ink start, pixels from the pen */
        under = base < 0 ? (-base + k - 1) / k : 0;
        left = base + under * k;
        wo = (left + g.bbx + k - 1) / k;
        if (wo < under + w) wo = under + w;
        c->w = wo; c->left = left; c->under = under; c->over = wo - under - w;
        changed++;
    }
    return changed;
}

/* units the letter `code` starts before the pen (0 = none), from a font's cells */
static int fo_under(const FpgNewCell* cells, int nc, unsigned code) {
    int i;
    for (i = 0; i < nc; i++) if (cells[i].code == code) return cells[i].under;
    return 0;
}

/* ---- pairs spaced by their ink (2026-12-07, user: the f's hook ran into the i's dot in "fighting") ----
 * Soulbringer Uncial joins f+i and f+l into ligatures; the game draws one letter per character and the
 * font has no f-i kerning, so the hook overlapped the dot. For every pair whose first letter reaches past
 * its advance or whose second starts before the pen, the overlap is given back only as far as the two
 * letters' ink stays `gap` pixels apart (the DLL: half a game pixel, k / 2; the face itself brings r-n and f-i within 0-1 px), row by row (one row up and down too, for diagonal touches);
 * a pair that needs more room keeps it ("fi", "fl", "fh"), the others overlap as before ("fo", "fa"). */
#define FO_ROWS 96 
#define FO_INK  128                     /* coverage from which a pixel counts as ink */
typedef struct {
    int top, rows;                      /* row 0 is `top` pixels above the baseline; rows <= FO_ROWS */
    short l[FO_ROWS], r[FO_ROWS];       /* first and last ink pixel of each row, from the bitmap's left; -1 = none */
} FoInk;

/* row extents of a coverage bitmap (cw x ch, row 0 `top` pixels above the baseline) */
static void fo_ink(FoInk* k, const unsigned char* cov, int cw, int ch, int top) {
    int x, y;
    k->top = top; k->rows = ch < FO_ROWS ? ch : FO_ROWS;
    for (y = 0; y < k->rows; y++) {
        k->l[y] = k->r[y] = -1;
        for (x = 0; x < cw; x++) if (cov[y * cw + x] >= FO_INK) { if (k->l[y] < 0) k->l[y] = (short)x; k->r[y] = (short)x; }
    }
}

/* the kerning adjust (units) of the pair a, b: -over(a) - under(b), raised as far as the ink of a
   (cell at 0, ink from a->left) and b (cell at (a->w + adjust) * k, ink from b->left) needs to stay
   `gap` pixels apart in every row; never more than 0 */
static int fo_pair(const FpgNewCell* a, const FoInk* ia, const FpgNewCell* b, const FoInk* ib, int k, int gap) {
    int adj = -a->over - b->under, i, d;
    for (i = 0; i < ia->rows; i++) {
        int y = ia->top - i;            /* pixels above the baseline */
        if (ia->r[i] < 0) continue;
        for (d = -1; d <= 1; d++) {
            int j = ib->top - (y + d), need;
            if (j < 0 || j >= ib->rows || ib->l[j] < 0) continue;
            /* (a->w + adj) * k + b->left + ib->l[j] - (a->left + ia->r[i]) >= gap + 1 */
            need = gap + 1 + a->left + ia->r[i] - b->left - ib->l[j] - a->w * k;
            need = need > 0 ? (need + k - 1) / k : -((-need) / k);
            if (need > adj) adj = need;
        }
    }
    return adj > 0 ? 0 : adj;
}

/* the kerning adjust of every ASCII pair (codes 33-126, adj[a - 33][b - 33], units) of one font's
   cells: 0 where neither letter overhangs; -over(Q) - under(b) after a Q tail cell ([FontFixes] MenuQTail,
   meant to reach under the next letter); fo_pair where the ink of both is known (ink[code - 33],
   rows 0 = unknown), else -over(a) - under(b). Returns the number of pairs fo_pair gave more room.
   FO_DOT_ROOM: units more between an f and a dotted i or j once their ink needed room (user, 2026-12-07:
   the hook ended about 1 px from the dot at 4K; one unit, about 4 px there, is the smallest step). */
#define FO_N 94
#define FO_DOT_ROOM 1
static int fo_table(const FpgNewCell* cells, int nc, const FoInk* ink, int k, int gap, signed char adj[FO_N][FO_N]) {
    const FpgNewCell* by[FO_N];
    int a, b, i, roomier = 0;
    for (a = 0; a < FO_N; a++) by[a] = 0;
    for (i = 0; i < nc; i++) if (cells[i].code >= 33 && cells[i].code <= 126) by[cells[i].code - 33] = &cells[i];
    for (a = 0; a < FO_N; a++)
        for (b = 0; b < FO_N; b++) {
            const FpgNewCell* ca = by[a]; const FpgNewCell* cb = by[b];
            int over = ca ? ca->over : 0, under = cb ? cb->under : 0, v = -over - under;
            if (v && ca && cb && !(ca->code == 'Q' && !ca->under && over && !under) && ink[a].rows && ink[b].rows) {
                int p = fo_pair(ca, &ink[a], cb, &ink[b], k, gap);
                if (p > v) {
                    v = p; roomier++;
                    if (ca->code == 'f' && (cb->code == 'i' || cb->code == 'j')) v += FO_DOT_ROOM;
                }
            }
            adj[a][b] = (signed char)v;
        }
    return roomier;
}
