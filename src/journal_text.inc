/* [FontFixes] JournalSpacing (experimental; 2026-12-16, user; docs/TEXT_SPACING_PLAN.md phase 1b, the journal).
 *
 * The journal's text was the last still squeezed: the game wraps an entry at 460/768 of the screen's width
 * (2300 px at 4K, text +0x5C; its auto-fit even took 2565 for "Find Andrus"), and the pillarbox mapping then
 * moves each letter by its own centre (slope 0.75 at 16:9), so letters and words crowd together.
 *
 *  1. Wrap (jr_after_fit, DLL): after the game's auto-fit 0x411634 an entry's text or a title wider than the
 *     page on screen (jr_page) is laid out again at that width with the game's own layout 0x413A64, and the
 *     result becomes its box. More lines, none past the page. So is a row the game already wrapped (two lines or
 *     more): a spell's description, drawn on the same page (2026-12-27, user's screenshots session 19212: "Minor
 *     Heal" 2524 px and "Flare" 2563 px wide on the 2340 px page were kept, so each letter was squeezed by its own
 *     centre and each of the page's pieces moved its part, leaving gaps mid-word; "Death's Recollection", 2177 px,
 *     fit and was fine). One-line rows (the quest list's) are never wrapped: they have room for one line.
 *  2. Place: text_spacing.inc moves such a text as one block, at the game's own letter spacing: the entry by its
 *     left edge, titles and the quest list's rows by their centre. A text wider than the page (a long quest
 *     name in the list at a large size: its rows have room for one line) is kept as before.
 *
 * Which text is which (the DLL's jr_kind): the entry's text object is at 0x1E48410 (made at 0x64D324), the
 * heading ("Journal", an entry's title) is the shared pool's entry 0 (0x1E4AF64) with the journal's font, the
 * rows are the other texts drawn with the journal's font (0x1E4B06C). The heading's font is read at 0x64E292:
 * a place of its own (font_places.inc), sized by [Text] JournalTitles.
 *
 * Entries do not scroll (only the quest list does). The longest is 378 letters (Dutch): 5 lines at 300 % at 4K,
 * the page has room for about 21.
 *
 * Needs the text hook (a text size other than 100). Plain C, shared with tests/replay/harness.c. Needs from the
 * includer: g_cfgJournalSpacing, bx's layout values (g_uiOn, g_cfgLayout, ui_geom ...). Removable: this file, its
 * #include in ui_layout.inc, jr_* in text_spacing.inc and soulbringer_modern.c, the setting (DLL, ini, live
 * settings, settings table, Stock) and the replay test "journal text". */
enum { JR_NONE, JR_ROW, JR_TITLE, JR_ENTRY };
static int   g_jrKind;             /* the text object of the glyph being noted (set by the DLL before ts_note) */
static int   g_jrFits;             /* log: boxes laid out again */

/* the x slope of menu text: 1 = nothing mapped (as bx_slope, text_box.inc, without its setting) */
static float jr_slope(void) {
    if (!g_uiOn) return 1.0f;
    ui_geom();
    if (g_W * 3.0f <= g_H * 4.0f + 1.0f) return 1.0f;            /* 4:3 or narrower: the layout moves nothing */
    if (!g_cfgLayout) return g_capped ? (g_capR - g_capL) / g_W : 1.0f;
    return g_s / g_sx;
}
static float jr_title_ratio(void); /* the journal's text size / its headings' ([Text] Journal / JournalTitles; DLL: font_places.inc's ts_pct) */
static int wm_journal(void);       /* wide_menus.inc: the quest journal is drawn 16:9, its page's frame 164 texels wider */
static float wm_page_dx(float X, float Y);   /* ... how far the part of a 16:9 menu drawn in pieces at screen x X, y Y is moved (text_spacing.inc) */
/* the page's width on screen: the game's 460/768 of the width, as the page is drawn (+164 texels in the wide journal); 0 = nothing to do */
static int jr_page(void) {
    float s;
    if (!g_cfgJournalSpacing) return 0;
    s = jr_slope();
    if (s >= 0.999f) {
        /* 4:3 (2026-12-25, user's screenshots session 9748 at 2880x2160): nothing is squeezed, but the game's auto-fit
           widened an entry's box to 1901 px (525..2426), past the page's frame (its inside ends near 2400); laid out at
           the game's own 460/768 instead, as at 16:9 */
        if (g_uiOn && g_W * 3.0f <= g_H * 4.0f + 1.0f) return (int)(g_W * (460.0f / 768.0f));
        return 0;
    }
    return (int)(g_W * ((wm_journal() ? 460.0f + 164.0f : 460.0f) / 768.0f) * s);
}
/* the width to lay this text out at again, 0 = its box is fine (w = the game's box, lines = its lines) */
static int jr_wrap_width(int kind, int w, int lines) {
    int p = kind == JR_ENTRY || kind == JR_TITLE || (kind == JR_ROW && lines >= 2) ? jr_page() : 0;
    return p > 0 && w > p ? p : 0;
}
/* is a text of this kind and width moved as one block? */
static int jr_block(int kind, int w) {
    int p = kind ? jr_page() : 0;
    return p > 0 && w > 0 && w <= p + 1;
}
