/* [FontFixes] EvenLetterHeights (experimental, 2026-12-07, user: "CUT" and "ENCUMBRANCE" look uneven, the C
 * sitting above the other letters).
 *
 * The text hook scales each glyph record's y offset and height separately and rounds both
 * (text_scale.inc tx_scale_rec). The game's fonts give glyphs boxes of different heights (16xY: C, E, B
 * start at row 3 and are 11 rows tall, N, U, R start at row 4 and are 10 tall), so at a size that is not
 * a whole multiple (250 %) an 11-row box becomes 28 px (x2.545) and a 10-row box 25 px (x2.5): those
 * letters come out a little larger and shifted (session 21264, "ENCUMBRANCE": E, C, B a pixel taller,
 * bottoms 1763-1765). Records cannot be changed after scaling (the text hook recognises its own scaled
 * fonts by exact values), so the fix is made where each glyph is drawn (tx_glyph, after the texel
 * rewrite): the quad's top and bottom are moved to their exact scaled places, line top + yoff * s and
 * + (yoff + h) * s (fractional), so every glyph of the line is enlarged by the same s and shares the
 * baseline. The texel rows are left as the text hook mapped them. Only fonts the text hook scaled.
 *
 * To remove: this file, its #include and the tb_glyph() call in tx_glyph (soulbringer_modern.c),
 * g_cfgTextBaseline, the ini/SETTINGS entries and the replay test's key. */

/* plain C: the exact top and bottom of a glyph box (yoff, h in the font file) whose rounded quad
   starts at y0, for a font scaled by pct percent; myoff = the record's scaled (rounded) y offset */
static void tb_exact(int y0, int myoff, int yoff, int h, int pct, float* top, float* bottom) {
    float line = (float)(y0 - myoff), s = (float)pct / 100.0f;
    *top = line + (float)yoff * s;
    *bottom = line + (float)(yoff + h) * s;
}

/* the row text_spacing.inc's lookup (tsp_find) rounds a vertex y to: half up, also below 0. The quad's
   top is TB_FLUSH_DY lower at add glyph than at the flush, where the game puts its corners 1/32 px out
   (ui_layout.inc, space quads): rows are taken at the flush's y */
#define TB_FLUSH_DY (-0.03125f)
static int tb_row(float y) { return (int)(y + 0.5f) - (y + 0.5f < 0.0f); }

#ifndef TB_CORE_ONLY
static int g_tbMoved;

/* tx_glyph (0x433714's frame): [ebp+8] code, [ebp-0x20] font, [ebp-0x3C] top, [ebp-0x48] bottom of the unclipped quad.
   Returns how many rows the quad's top moved as text_spacing.inc rounds it (its glyph note must move as
   much, or WideTextLines no longer finds the glyph and places it on its own: session 7388, ENCUMBRANCE jumbled). */
static int tb_glyph(unsigned char* blk, int mat, DWORD ebp) {
    DWORD font = *(DWORD*)(ebp - 0x20);
    int code = *(unsigned short*)(ebp + 8), y0 = *(int*)(ebp - 0x3C), y1 = *(int*)(ebp - 0x48), e, f, i, pct, k;
    const TxRec* t = 0;
    float top, bottom, was = 1e30f, now = 1e30f;
    if (y1 - y0 < 2 || !font || !readable((const void*)font, 0x30)) return 0;
    e = tx_registered((const unsigned char*)font);
    if (!e || (pct = g_txFont[e - 1].pct) == 100 || pct <= 0) return 0;
    f = tx_font_file((const unsigned char*)font);
    if (f < 0 || f >= TD_NFONT) return 0;
    for (i = 0; i < g_txFileN[f]; i++)
        if (g_txFile[f][i].code == code && g_txFile[f][i].mat == mat && g_txFile[f][i].h > 0) { t = &g_txFile[f][i]; break; }
    if (!t || y1 - y0 != tx_mul(t->h, pct)) return 0;         /* not the scaled box we know */
    tb_exact(y0, tx_mul(t->yoff, pct), t->yoff, t->h, pct, &top, &bottom);
    for (k = 0; k < 4; k++) {                                /* each corner moved proportionally (clipped ones too) */
        float* py = (float*)(blk + k * 24 + 4);
        if (*py < was) was = *py;
        *py = top + (*py - (float)y0) * (bottom - top) / (float)(y1 - y0);
        if (*py < now) now = *py;
    }
    g_tbMoved++;
    return tb_row(now + TB_FLUSH_DY) - tb_row(was + TB_FLUSH_DY);   /* session 12932: rounded at add glyph, 0 rows, still lost */
}
#endif
