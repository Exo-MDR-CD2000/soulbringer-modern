/* [FontFixes] WideTextLines (experimental; 2026-12-06, user; branch text-spacing; docs/TEXT_SPACING_PLAN.md).
 *
 * The problem: ui_flush moves every text glyph rigidly by the mapping of its own centre. On the
 * pillarboxed menu screens (map_center), on the moved HUD (map_right) and in the aspect cap
 * (map_capfit) that mapping has the slope g_s / g_sx (0.75 at 16:9), so the distance between letters
 * and between words shrinks to 75 % while each letter keeps its size: letters overlap by a quarter of
 * their width (character screen "STRENGTH" at 250 %: cells 18-23 px, pitch 17.25 px; session 14076).
 *
 * Phase 1 (this file): one-line text keeps the game's own pitch and is moved as one piece, by the
 * mapping of an anchor A on its text rectangle (+0x2C..+0x38): X = x + map(A) - A. The rect's own
 * alignment field (+0x1C0) is not used: in game the labels' rects are exactly as wide as their letters
 * and the screen code places the rect itself (session 8392, plan section 4a). So A = the rect's centre,
 * which keeps every label where the game centred it; but a list whose texts share their left edge (the
 * save list's names: another text object in the frame with the same left and another right) is
 * anchored at that left edge, and one sharing a right edge at that right edge, so the list stays lined
 * up (session 12208). One line = the vertical extents of the full-size glyphs overlap (a full stop sits
 * low and a (c) sign high, so small glyphs are left out; sessions 12208/13816, the copyright line). Kept as today: wrapped text (the game wraps
 * it at its own width, a third wider than the mapped box: phase 1b), one line longer than a third of
 * the screen (a paragraph of one line, e.g. a journal entry: at the game's pitch it would run past its
 * page), and glyphs not linked to a text object (drawn by other code than draw word 0x432820, e.g. the
 * item description panel).
 *
 * How: the DLL's add-glyph hook (tx_glyph -> ts_glyph) notes each glyph's text object, its rect, its
 * string and the glyph's unclipped top-left corner and height (ts_note), in a hash by corner. ui_flush
 * looks each text quad up by its corner (the glyph flush puts corners 1/32 px outside the integer
 * position) and, when its object is one line, moves it (ts_place) instead of ui_place. The notes are
 * cleared at the end of the frame (ts_frame_end, EndScene). With Log=1, "text spacing:" lines (ts_quad,
 * ts_report) give each text object's extents as the game laid it out, as drawn before this fix (each
 * glyph by its centre) and with it, and whether it was moved.
 *
 * Plain C, shared with tests/replay/harness.c. Needs from the includer: g_cfgTextSpacing, g_cfgLog,
 * LOG(), ftoa(), ui_map(). Removable: this file, its #include in ui_layout.inc, the ts_* calls in
 * ui_layout.inc and soulbringer_modern.c (ts_glyph, ts_frame_end), g_cfgTextSpacing (DLL, ini, Stock,
 * harness) and the replay test "text spacing".
 */
#define TS_MAXG 4096                   /* glyphs noted per frame */
#define TS_MAXO 512                    /* text objects per frame */
#define TS_HASH 8192                   /* glyph lookup by corner (power of two, 2x TS_MAXG) */
typedef struct { int x, y; short o, h; } TsGlyph;
typedef struct {
    DWORD obj; int l, t, r, b, align; char str[44];
    float ymin, ymax, hmax;            /* from the notes: glyph tops (spaces left out), tallest glyph */
    int line;                          /* this flush's line test: 0 not yet made, 1 one line, 2 wrapped */
    int kind;                          /* journal text: JR_* (journal_text.inc), 0 = other text */
    int anch;                          /* this flush's anchor: 0 not yet chosen, 'c' centre, 'l' left, 'r' right edge */
    int n, how, moved;                 /* log: quads matched in this flush, the mapping, quads moved */
    float gx0, gx1, y0;                /* log: the game's quads, x extent, top */
    float tx0, tx1;                    /* log: drawn before this fix (each glyph moved by its centre) */
    float fx0, fx1;                    /* log: with this fix (the line moved by its anchor) */
} TsObj;
static TsGlyph g_tsG[TS_MAXG]; static int g_tsNG;
static TsObj   g_tsO[TS_MAXO]; static int g_tsNO;
static short   g_tsHash[TS_HASH];      /* glyph index + 1, 0 = empty */
static int     g_tsMatched, g_tsMissed, g_tsLines, g_tsFull, g_tsMovedN;
#define TS_SEEN 2048
static DWORD   g_tsSeen[TS_SEEN]; static int g_tsSeenN;

static unsigned tsp_key(int x, int y) { return ((unsigned)x * 73856093u ^ (unsigned)y * 19349663u) & (TS_HASH - 1); }

/* end of the frame (EndScene): this frame's notes are gone */
static void ts_frame_end(void) {
    int i;
    for (i = 0; i < g_tsNG; i++) {                              /* clear only the slots in use */
        unsigned k = tsp_key(g_tsG[i].x, g_tsG[i].y);
        while (g_tsHash[k]) { g_tsHash[k] = 0; k = (k + 1) & (TS_HASH - 1); }
    }
    g_tsNG = 0; g_tsNO = 0;
}

/* one glyph laid out by the game (from the add-glyph hook): obj = its text object, l..b its text
   rectangle, align its alignment field (logged only), str up to 40 characters of its string (ASCII,
   may be 0), x/y the glyph's unclipped top-left corner (pen x, pen y + y offset), h its height
   (0 for a space) */
static void ts_note(DWORD obj, int l, int t, int r, int b, int align, const char* str, int x, int y, int h) {
    int i; unsigned k; TsObj* o;
    for (i = g_tsNO - 1; i >= 0; i--) if (g_tsO[i].obj == obj && g_tsO[i].l == l && g_tsO[i].t == t && g_tsO[i].r == r && g_tsO[i].b == b) break;
    if (i < 0) {
        if (g_tsNO >= TS_MAXO) { g_tsFull = 1; return; }
        i = g_tsNO++; o = &g_tsO[i];
        o->obj = obj; o->l = l; o->t = t; o->r = r; o->b = b; o->align = align; o->n = 0; o->moved = 0;
        o->ymin = 1e30f; o->ymax = -1e30f; o->hmax = 0; o->line = 0; o->anch = 0; o->kind = g_jrKind;
        { int c = 0; if (str) for (; c < 43 && str[c]; c++) o->str[c] = str[c]; o->str[c] = 0; }
    }
    o = &g_tsO[i];
    if (h > 0) {
        if ((float)y < o->ymin) o->ymin = (float)y;
        if ((float)y > o->ymax) o->ymax = (float)y;
        if ((float)h > o->hmax) o->hmax = (float)h;
        o->line = 0;                                            /* a new glyph: test again */
    }
    if (g_tsNG >= TS_MAXG) { g_tsFull = 1; return; }
    g_tsG[g_tsNG].x = x; g_tsG[g_tsNG].y = y; g_tsG[g_tsNG].o = (short)i; g_tsG[g_tsNG].h = (short)(h > 0 ? h : 0);
    for (k = tsp_key(x, y); g_tsHash[k]; k = (k + 1) & (TS_HASH - 1)) ;
    g_tsHash[k] = (short)(g_tsNG + 1);
    g_tsNG++;
}

/* the noted glyph whose corner is this quad's top-left (ax, ay), or -1 */
static int tsp_find(float ax, float ay) {
    int x = (int)(ax + 0.5f) - (ax + 0.5f < 0.0f), y = (int)(ay + 0.5f) - (ay + 0.5f < 0.0f);   /* round half up, also below 0 */
    unsigned k;
    for (k = tsp_key(x, y); g_tsHash[k]; k = (k + 1) & (TS_HASH - 1)) {
        const TsGlyph* g = &g_tsG[g_tsHash[k] - 1];
        if (g->x == x && g->y == y) return g_tsHash[k] - 1;
    }
    return -1;
}

/* one line: the vertical extents of all full-size glyphs (at least half the tallest) overlap: the lowest
   top lies above the highest bottom; on the next line every letter starts below the previous line's
   letters. Small glyphs are left out: a full stop or comma sits low, a (c) sign high (session 13816's
   copyright line: the stop's top below the sign's bottom). Plus a sane rectangle. Made once per flush. */
static int ts_one_line(TsObj* o) {
    int i, oi = (int)(o - g_tsO); float top = -1e30f, bot = 1e30f;
    if (o->line) return o->line == 1;
    o->line = 2;
    if (o->hmax <= 0.0f || o->r <= o->l || o->r - o->l >= 20000 || o->l <= -20000) return 0;
    for (i = 0; i < g_tsNG; i++) {
        const TsGlyph* g = &g_tsG[i];
        if (g->o != oi || (float)g->h * 2.0f < o->hmax) continue;
        if ((float)g->y > top) top = (float)g->y;
        if ((float)(g->y + g->h) < bot) bot = (float)(g->y + g->h);
    }
    if (top < bot) o->line = 1;
    return o->line == 1;
}
/* a one-line paragraph: wider than a third of the screen (labels are at most about an eighth) */
static int ts_long(const TsObj* o) { return (float)(o->r - o->l) * 3.0f > g_W; }
/* a journal text inside its page moves as one block, wrapped or long too ([FontFixes] JournalSpacing) */
static int ts_journal(const TsObj* o) { return jr_block(o->kind, o->r - o->l); }
static int ts_movable(TsObj* o) { return ts_journal(o) || (ts_one_line(o) && !ts_long(o)); }
/* the anchor: the rect's left (right) edge when another text object of this frame shares it (a list
   lined up on that edge), else its centre; chosen once per flush */
static int ts_anchor_kind(TsObj* o) {
    int i;
    if (o->anch) return o->anch;
    o->anch = 'c';
    if (ts_journal(o)) return o->anch = o->kind == JR_ENTRY ? 'l' : 'c';
    for (i = 0; i < g_tsNO; i++) {
        const TsObj* q = &g_tsO[i];
        if (q == o) continue;
        if (q->l == o->l && q->r != o->r) { o->anch = 'l'; break; }
        if (q->r == o->r && q->l != o->l) o->anch = 'r';
    }
    return o->anch;
}
static float ts_anchor(TsObj* o) {
    int k = ts_anchor_kind(o);
    return k == 'l' ? (float)o->l : k == 'r' ? (float)o->r : (o->l + o->r) * 0.5f;
}

/* ui_flush, for a text quad about to be moved rigidly (how = ui_how's mapping): if it belongs to
   one-line text, move it with its line (the game's pitch kept) and return 1; else 0 (ui_place as before) */
static int ts_place(float* e, float ax, float ay, int how) {
    int g, k; TsObj* o; float A, dx;
    if ((!g_cfgTextSpacing && !g_cfgJournalSpacing) || how < 1 || how > 3) return 0;
    if ((g = tsp_find(ax, ay)) < 0) return 0;
    o = &g_tsO[g_tsG[g].o];
    if (!g_cfgTextSpacing && !ts_journal(o)) return 0;
    if (!ts_movable(o)) return 0;
    A = ts_anchor(o); dx = ui_map(how, A) - A;
    if (ts_journal(o)) dx += wm_page_dx(A + dx);   /* wide_menus.inc: with its part of the 16:9 journal's page */
    for (k = 0; k < 6; k++) e[k*8] += dx;
    g_tsO[g_tsG[g].o].moved++; g_tsMovedN++;
    return 1;
}

/* log (Log=1): before ts_place, the quad's corners ax..bx, ay..by as the game drew them and its mapping */
static void ts_quad(float ax, float bx, float ay, float by, int how) {
    int g; float cx, A, X0, T0, w; TsObj* o;
    if (!g_cfgLog || how < 1 || how > 3) return;
    if (by - ay < 0.5f) return;                                 /* a space quad (zero height) */
    if ((g = tsp_find(ax, ay)) < 0) { g_tsMissed++; return; }
    g_tsMatched++;
    o = &g_tsO[g_tsG[g].o];
    w = bx - ax; cx = (ax + bx) * 0.5f; A = ts_anchor(o);
    T0 = ui_map(how, cx) - w * 0.5f;                            /* before this fix: the glyph's centre mapped */
    X0 = ts_movable(o) ? ax + ui_map(how, A) - A : T0;          /* with it: the line moved by its anchor */
    if (!o->n) {
        o->how = how; o->gx0 = ax; o->gx1 = bx; o->y0 = ay; o->tx0 = T0; o->tx1 = T0 + w; o->fx0 = X0; o->fx1 = X0 + w;
    } else {
        if (ax < o->gx0) o->gx0 = ax; if (bx > o->gx1) o->gx1 = bx; if (ay < o->y0) o->y0 = ay;
        if (T0 < o->tx0) o->tx0 = T0; if (T0 + w > o->tx1) o->tx1 = T0 + w;
        if (X0 < o->fx0) o->fx0 = X0; if (X0 + w > o->fx1) o->fx1 = X0 + w;
    }
    o->n++;
}

/* log, end of ui_flush: one line per text object matched in this flush, new ones (or all, in a frame capture) */
static void ts_report(int capturing) {
    int i;
    if (!g_cfgLog) { for (i = 0; i < g_tsNO; i++) g_tsO[i].anch = 0; g_tsMovedN = 0; return; }   /* the next flush chooses the anchors again (more text may come) */
    for (i = 0; i < g_tsNO; i++) {
        TsObj* o = &g_tsO[i]; DWORD h = 2166136261u; int k, seen = 0; const char* s;
        char f[10][32];
        if (!o->n) continue;
        h = (h ^ (DWORD)o->l) * 16777619u; h = (h ^ (DWORD)o->r) * 16777619u; h = (h ^ (DWORD)o->align) * 16777619u;
        h = (h ^ (DWORD)o->how) * 16777619u; h = (h ^ (DWORD)(o->moved != 0)) * 16777619u; h = (h ^ (DWORD)ts_anchor_kind(o)) * 16777619u;
        for (s = o->str; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
        if (!h) h = 1;
        for (k = 0; k < g_tsSeenN; k++) if (g_tsSeen[k] == h) { seen = 1; break; }
        if (!seen && g_tsSeenN < TS_SEEN) g_tsSeen[g_tsSeenN++] = h;
        if ((seen && !capturing) || (!seen && g_tsLines >= 1500)) { o->n = 0; o->moved = 0; continue; }
        g_tsLines++;
        LOG("text spacing: \"%s\" text %08X rect x %d..%d y %d..%d align %s, %s, %s, %d glyph(s) at y %s: game x %s..%s, each glyph by its centre x %s..%s (letter pitch x%s), the line by its anchor x %s..%s (anchor %s %s -> %s); %s\r\n",
            o->str, o->obj, o->l, o->r, o->t, o->b, o->align == 0 ? "left" : o->align == 1 ? "right" : o->align == 2 ? "centre" : "?",
            o->how == 1 ? "menu" : o->how == 2 ? "HUD" : "capped", ts_one_line(o) ? "one line" : "wrapped", o->n,
            ftoa(o->y0, f[0]), ftoa(o->gx0, f[1]), ftoa(o->gx1, f[2]), ftoa(o->tx0, f[3]), ftoa(o->tx1, f[4]),
            ftoa((ui_map(o->how, 1000.0f) - ui_map(o->how, 0.0f)) / 1000.0f, f[5]), ftoa(o->fx0, f[6]), ftoa(o->fx1, f[7]),
            ts_journal(o) && o->kind == JR_ENTRY ? "left edge (the journal's page)" : ts_anchor_kind(o) == 'l' ? "left edge (a list)" : ts_anchor_kind(o) == 'r' ? "right edge (a list)" : "centre",
            ftoa(ts_anchor(o), f[8]), ftoa(ui_map(o->how, ts_anchor(o)), f[9]),
            o->moved && ts_journal(o) ? "moved as one block (JournalSpacing=1)" : o->moved ? "moved as one line (WideTextLines=1)" : !ts_one_line(o) ? "kept: wrapped text" : ts_long(o) ? "kept: one long line (a paragraph)"
            : !g_cfgTextSpacing ? "kept: WideTextLines=0" : "kept");
        o->n = 0; o->moved = 0;
    }
    for (i = 0; i < g_tsNO; i++) g_tsO[i].anch = 0;              /* the next flush chooses the anchors again */
    if (capturing) {
        LOG("text spacing: this flush: %d text quad(s) linked to their text object, %d not (drawn by other code, or clipped), %d moved as one line%s\r\n",
            g_tsMatched, g_tsMissed, g_tsMovedN, g_tsFull ? "; the per-frame table was full" : "");
    }
    g_tsMatched = g_tsMissed = g_tsMovedN = 0;
}
