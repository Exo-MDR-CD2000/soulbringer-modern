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
typedef struct { int x, y; short o, h, clip; } TsGlyph;   /* clip: px the game cut off its left (an entry's cursor left of its rect) */
typedef struct {
    DWORD obj; int l, t, r, b, align; char str[44];
    float ymin, ymax, hmax;            /* from the notes: glyph tops (spaces left out), tallest glyph */
    int line;                          /* this flush's line test: 0 not yet made, 1 one line, 2 wrapped */
    int kind;                          /* journal text: JR_* (journal_text.inc), 0 = other text */
    int anch;                          /* this flush's anchor: 0 not yet chosen, 'c' centre, 'l' left, 'r' right edge */
    int edit;                          /* a text entry box (g_tsEdit): anchored at its left edge, where typing starts */
    float xr;                          /* the right edge of its letters (g_tsRight; game x), -1e30 if not known */
    float hw;                          /* half the width of the letter that ends there */
    float lymin, lymax, lhmax;         /* the same as ymin, ymax, hmax for its letters only (an entry's cursor left out) */
    int slot;                          /* a HUD column label (g_tsSlot): 1 a move ("Cut"), 2 a combo's name */
    float room;                        /* a label in a slot of this width (canvas units, g_tsRoom): fitted to it about its centre; 0 = none */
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

/* set by the DLL before ts_note: the glyph comes from a text entry box (the combo's name while it is renamed,
   2026-12-17), not a text object; its rect is the box's and the text starts at its left edge */
static int g_tsEdit;
static int g_tsRight;                  /* set with g_tsEdit: the glyph's right edge (game x), 0 = not known */
static int g_tsSlot;                   /* set with g_tsRoom: 1 a move label, 2 a combo's name (their slots are centred differently) */
/* the combo's name box as drawn sharp by spell_orbs.inc (MenuHudOrbs): its dark inside on screen this flush (set by so_keep,
   cleared by so_emit); a text entry inside it is centred on it (user, 2026-12-18: "properly center the text") */
static float g_tsBoxL, g_tsBoxR;
static int   g_tsBoxOn;
static float g_tsRoom;                 /* set by the DLL before ts_note: the glyph is a HUD column label, in a slot this wide
                                          (canvas units, 640 = the screen); 0 = not one (2026-12-18: player-made combo names) */
static int g_tsHud;                    /* set by ui_flush: this flush is gameplay with the bottom bar (not a menu) */
static int g_tsChar;                   /* set by ui_flush: this flush is the character screen (a menu frame, its tiles' screen) */
static float g_tsLineX;                /* set by ts_place: screen x of the anchor of the line it last moved (before the wide bar) */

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
    int i, clip = 0; unsigned k; TsObj* o;
    if (g_tsEdit && x < l && h > 0) { clip = l - x; x = l; }   /* an empty entry's cursor starts half its width left of the rect
                                                                 (0x4435FB); the game cuts that part off: drawn from the rect's
                                                                 left edge (session 15308: pen 1384, quad 1388.969, 7 of 12 px) */
    for (i = g_tsNO - 1; i >= 0; i--) if (g_tsO[i].obj == obj && g_tsO[i].l == l && g_tsO[i].t == t && g_tsO[i].r == r && g_tsO[i].b == b) break;
    if (i < 0) {
        if (g_tsNO >= TS_MAXO) { g_tsFull = 1; return; }
        i = g_tsNO++; o = &g_tsO[i];
        o->obj = obj; o->l = l; o->t = t; o->r = r; o->b = b; o->align = align; o->n = 0; o->moved = 0;
        o->ymin = 1e30f; o->ymax = -1e30f; o->hmax = 0; o->line = 0; o->anch = 0; o->kind = g_jrKind; o->edit = g_tsEdit; o->xr = -1e30f; o->hw = 0; o->room = g_tsRoom; o->slot = g_tsSlot;
        o->lymin = 1e30f; o->lymax = -1e30f; o->lhmax = 0;
        { int c = 0; if (str) for (; c < 43 && str[c]; c++) o->str[c] = str[c]; o->str[c] = 0; }
    }
    o = &g_tsO[i];
    if (g_tsRight > x && (float)g_tsRight > o->xr) { o->xr = (float)g_tsRight; o->hw = (float)(g_tsRight - x) * 0.5f; }
    if (h > 0 && !(o->edit && g_tsRight <= 0)) {                /* a letter (an entry's cursor has no right edge) */
        if ((float)y < o->lymin) o->lymin = (float)y;
        if ((float)y > o->lymax) o->lymax = (float)y;
        if ((float)h > o->lhmax) o->lhmax = (float)h;
    }
    if (h > 0) {
        if ((float)y < o->ymin) o->ymin = (float)y;
        if ((float)y > o->ymax) o->ymax = (float)y;
        if ((float)h > o->hmax) o->hmax = (float)h;
        o->line = 0;                                            /* a new glyph: test again */
    }
    if (g_tsNG >= TS_MAXG) { g_tsFull = 1; return; }
    g_tsG[g_tsNG].x = x; g_tsG[g_tsNG].y = y; g_tsG[g_tsNG].o = (short)i; g_tsG[g_tsNG].h = (short)(h > 0 ? h : 0); g_tsG[g_tsNG].clip = (short)clip;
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
/* a one-line paragraph: wider than a third of the screen (labels are at most about an eighth). Never a text entry:
   the save name's box is 1911 px wide at 4K, and kept as a paragraph its letters were squeezed to x0.75 while
   typed (session 20908, 2026-12-24); an entry grows from its left edge and ts_fit keeps it inside its box */
static int ts_copyright(const TsObj* o);
static int ts_long(const TsObj* o) { return !o->edit && !ts_copyright(o) && (float)(o->r - o->l) * 3.0f > g_W; }
/* the main menu's copyright line (its rect where tx_copy_pos put it, text_scale.inc g_txCopy): one line however wide
   (another language's notice, Spanish 1490 px at 4K), anchored at its right edge, where the 1024x768 game ends it, so a
   longer line grows to the left (user, 2026-12-25) */
static int ts_copyright(const TsObj* o) {
    return g_txCopySet && !o->edit && o->l - g_txCopy[0] <= 1 && g_txCopy[0] - o->l <= 1 && o->r - g_txCopy[2] <= 1 && g_txCopy[2] - o->r <= 1
        && o->b - g_txCopy[3] <= 1 && g_txCopy[3] - o->b <= 1;
}
/* a journal text inside its page moves as one block, wrapped or long too ([FontFixes] JournalSpacing) */
static int ts_journal(const TsObj* o) { return jr_block(o->kind, o->r - o->l); }
static int ts_enemy(const TsObj* o);
static int ts_char(const TsObj* o, float* c);
static int ts_movable(TsObj* o) { return ts_journal(o) || (ts_one_line(o) && !ts_long(o)); }
/* the anchor: the rect's left (right) edge when another text object of this frame shares it (a list
   lined up on that edge), else its centre; chosen once per flush */
static int ts_anchor_kind(TsObj* o) {
    int i;
    if (o->anch) return o->anch;
    o->anch = 'c';
    if (ts_enemy(o)) return o->anch;                            /* the enemy's name: centred on its box */
    { float c; if (ts_char(o, &c)) return o->anch; }            /* a character screen stat column's text: centred on its box */
    if (o->edit) return o->anch = 'l';                          /* a text entry: it grows to the right from the box's left edge */
    if (ts_copyright(o)) return o->anch = 'r';                  /* the copyright line: it grows to the left from its right edge */
    if (ts_journal(o)) {
        /* a left-aligned journal row lined up with another on its left edge (the spell page's labels at 750 px at 4K
           and its values at 1400), or a paragraph (a spell's description): by that edge, so the column stays lined up
           (by its centre, at slope 0.75 a wider text started further left: "Mana Points" 20 px left of "Level", the
           description 18 px from one spell to the next; user, 2026-12-27, session 14780); else by its centre (titles,
           the quest list's rows) */
        if (o->kind == JR_ENTRY) return o->anch = 'l';
        if (o->kind == JR_ROW && o->align == 0) {
            if (ts_long(o) || !ts_one_line(o)) return o->anch = 'l';
            for (i = 0; i < g_tsNO; i++)
                if (&g_tsO[i] != o && g_tsO[i].kind == JR_ROW && g_tsO[i].align == 0 && g_tsO[i].l == o->l) return o->anch = 'l';
        }
        return o->anch = 'c';
    }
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

/* the enemy's name on the bottom bar ("Brigand", the upper row of the enemy gauge; HudLabels size): centred on its box,
   across and up and down (user, 2026-12-24: "spacing and centering"). The game puts it about 1 canvas unit left of the box's
   centre and 1.7 low (session 28528 at 4K: 4 px left with Hud=right, 10 px with Hud=extended, 8 px low in both). The box is
   the enemy fill's frame: bar texels 426-573 (canvas 355.0-477.5), centre texel 499.5 = canvas 416.25 (measured 499.2 and
   499.6); its black inside y 1937-2008 at 4K (middle 1973). Up and down by its glyph cells' middle (ts_mid): for "Brigand"
   (16xY, 300 %) 1.5 px below its letters' middle (ts_mid 1981, letters 1969-1989: 1979.5), so ts_mid goes to 1974.5 */
#define TS_ENEMY_CX 416.25f            /* canvas x of the name box's centre */
#define TS_ENEMY_CY 438.78f            /* canvas y for its ts_mid (1974.5 at 4K) */
static float ts_mid(const TsObj* o);
static int ts_enemy(const TsObj* o) {
    float cx, cy;
    if (!g_tsHud || o->edit || o->room > 0.0f || o->kind) return 0;
    cx = (o->l + o->r) * 0.5f * 640.0f / g_W; cy = ts_mid(o) * 480.0f / g_H;
    return cx > 355.0f && cx < 477.5f && cy > 428.0f && cy < 448.0f;
}
/* the character screen's five stat columns (Strength ... Magic above, Hit Points ... Next Experience below; user,
   2026-12-25: "centre them"): the game centres their labels and values about 1 canvas unit left of their boxes' centres,
   the top labels 1.3 high, the bottom labels 0.3 high (session 4896 at 2880x2160, every one: 4-6.5 px left, 6 and 1.5 px
   high; the same game x at 16:9, session 10312). Boxes' insides at 2880x2160: x 46-540 + 573.75 per column = canvas
   65.111 + 127.5 per column; top labels y 81-151 (middle canvas 25.78), bottom labels y 1743-1814 (395.22). A text is
   one of them when its centre is within 3 canvas units of a column's centre - 1 and its glyph cells' middle in a row:
   1 = top label, 2 = bottom label (both centred across and up and down), 3 = a value (9/9 between the - and +, the
   numbers above the bottom labels: across only). *c = the column's centre (canvas x) */
#define TS_CHAR_C0   65.111f
#define TS_CHAR_STEP 127.5f
#define TS_CHAR_TOP  25.78f
#define TS_CHAR_BOT  395.22f
static int ts_char(const TsObj* o, float* c) {
    float cx, cy, d; int k;
    if (!g_tsChar || o->edit || o->room > 0.0f || o->kind) return 0;
    cx = (o->l + o->r) * 0.5f * 640.0f / g_W; cy = ts_mid(o) * 480.0f / g_H;
    k = (int)((cx - TS_CHAR_C0) / TS_CHAR_STEP + 0.5f + 8.0f) - 8;
    if (k < 0 || k > 4) return 0;
    *c = TS_CHAR_C0 + (float)k * TS_CHAR_STEP;
    d = cx - (*c - 1.0f);
    if (d < -3.0f || d > 3.0f) return 0;
    if (cy > 18.0f && cy < 31.0f) return 1;
    if (cy > 388.0f && cy < 401.0f) return 2;
    if ((cy > 34.0f && cy < 48.0f) || (cy > 366.0f && cy < 384.0f)) return 3;
    return 0;
}
/* the line's vertical middle (game y): an entry shrinks about it, so it stays in the middle of its box */
static float ts_mid(const TsObj* o) {
    /* of the letters only: the cursor is taller, so with it the middle moved 1 px each time it blinked (session 20792) */
    return o->lhmax > 0.0f ? (o->lymin + o->lymax + o->lhmax) * 0.5f : (o->ymin + o->ymax + o->hmax) * 0.5f;
}
/* a nudge on screen (px, scaled from 4K by the height): an entry starts near its box's inner left edge (it began 10 px
   inside, session 20792: "as close as you can to the far left"); a HUD column label sits on its slot's centre: the
   game puts both 8 px left of it, a combo's name 2 px high, a move ("Cut") 7 px high (session 23348, the gameplay HUD
   and the combo screen's column alike; user: "centre them"; the names' 8 px measured again in session 9348: their
   slots' insides are the moves', 3409..3807) */
static float ts_nudge(const TsObj* o) {
    return (o->edit ? -7.0f : o->room <= 0.0f ? 0.0f : 8.0f) * g_H / 2160.0f;
}
/* a text entry in the combo's sharp name box (g_tsBox*): its mapped rect's middle inside the box's inside */
static int ts_in_box(const TsObj* o, int how) {
    float m;
    if (!o->edit || !g_tsBoxOn) return 0;
    m = (ui_map(how, (float)o->l) + ui_map(how, (float)o->r)) * 0.5f;
    return m > g_tsBoxL && m < g_tsBoxR;
}
#define TS_BOX_MARGIN 6.0f             /* px at 4K, each side of a name in the sharp box (by its letters' quads) */
/* the journal's heading ("Journal", an entry's title) is drawn larger than the text under it ([Text] JournalTitles,
   1.5 times by default) from the game's top: it grew down towards the first quest (user, session 9032: "a bit too
   close"). Raised by what it grew: its letters' height times 1 - Journal / JournalTitles (from the sizes: the
   letters last drawn were no measure, session 2044: raised far at first, not at all after an entry) */
static float ts_nudge_y(const TsObj* o) {
    if (o->kind == JR_TITLE && g_cfgJournalSpacing) {   /* with [FontFixes] JournalSpacing */
        float r = jr_title_ratio(), dy = r > 0.0f && r < 1.0f ? -o->hmax * (1.0f - r) : 0.0f;
        /* the game puts "Journal" in two places: left-aligned at canvas y 59.1 when the journal opens, at an entry's
           title's (centred, 70.2) when you come back from an entry (its text object reused; session 23312: rect y 266
           and 316 at 4K, the list at 396 both times). The first sat 50 px higher at 4K (user: "off way at the top");
           both now at the entry title's place (the one the user called right) */
        if (o->align == 0) dy += 100.0f / 9.0f * g_H / 480.0f;
        return dy;
    }
    if (ts_enemy(o)) return TS_ENEMY_CY * g_H / 480.0f - ts_mid(o);
    { float c; int r = ts_char(o, &c); if (r == 1 || r == 2) return (r == 1 ? TS_CHAR_TOP : TS_CHAR_BOT) * g_H / 480.0f - ts_mid(o); }
    return (o->room <= 0.0f ? 0.0f : o->slot == 1 ? 7.0f : 2.0f) * g_H / 2160.0f;
}
/* a glyph of a combo name in the name box or a HUD column slot is never a tooltip's own text: under the name's tooltip
   it was moved and enlarged with the tooltip (its font is a copy, unknown to tip_has; session 20792) */
static int ts_not_tip(float ax, float ay) {
    int g = tsp_find(ax, ay);
    return g >= 0 && (g_tsO[g_tsG[g].o].edit || g_tsO[g_tsG[g].o].room > 0.0f);
}
/* the letters' own size for a fit s (user, 2026-12-17, session 25988: the letters at 0.75 looked too small; "not
   only shrink the text but also squish the text spacing"): the square root of s, the gaps take the rest (16 x "M":
   letters at 0.866, the line at 0.75); 2026-12-18: s^0.75 instead. Newton's method; s in (0, 1] */
static float ts_glyph_scale(float s) {
    float r = 1.0f, q = 1.0f; int i;
    if (s >= 1.0f) return 1.0f;
    if (s <= 0.0f) return 0.0f;
    for (i = 0; i < 8; i++) r = 0.5f * (r + s / r);              /* s^0.5 */
    for (i = 0; i < 8; i++) q = 0.5f * (q + r / q);              /* s^0.25 */
    return r * q;                                                /* s^0.75 (2026-12-18, session 18944: at s^0.5 the ink gaps
                                                                    were 3-5 px and the letters ran together) */
}
/* a text entry's line wider than its box on screen (the box is mapped, the letters keep the game's pitch: a
   16 x "M" name ran 111 px past its box at 4K, session 22348): the scale of its letters' places from its left edge,
   so its last letter ends at the box's right edge (user, 2026-12-17: shrink to fit; the letters themselves by
   ts_glyph_scale, so the gaps close too); 1 = it fits, or not an entry */
static float ts_fit(const TsObj* o, int how) {
    float A = ts_anchor((TsObj*)o), need, room, s, c;
    int i;
    if (o->xr <= (float)o->l) return 1.0f;
    if (ts_in_box(o, how))                     /* the sharp box's inside, less a margin each side */
        room = g_tsBoxR - g_tsBoxL - 2.0f * TS_BOX_MARGIN * g_H / 2160.0f;
    else if (o->edit)                          /* from the box's left edge to its right edge, less a margin like the one on
                                                  the left (2026-12-18: the last letter touched the box's frame) */
        room = ui_map(how, (float)o->r) - ui_map(how, (float)o->l) - 12.0f * g_H / 2160.0f - ts_nudge(o);   /* it starts further left */
    else if (o->room > 0.0f) {                 /* a HUD column label: half the slot, from its centre */
        float h = o->room * g_W / 640.0f * 0.5f;
        room = (ui_map(how, A + h) - ui_map(how, A - h)) * 0.5f;
    } else return 1.0f;
    need = o->xr - A; c = o->xr - o->hw - A;   /* the right end and the last letter's centre, from the anchor */
    if (need <= 0.0f || room <= 0.0f || need <= room) return 1.0f;
    /* its right end after the fit: c * s + hw * ts_glyph_scale(s) = room (the letter shrinks less than its place
       moves in); a few steps from room / need */
    for (s = room / need, i = 0; i < 6 && c > 0.0f; i++) s = (room - o->hw * ts_glyph_scale(s)) / c;
    return s > 0.0f && s < 1.0f ? s : room / need;
}
/* the cursor is left out of xr (DLL: g_tsRight 0 for it), so a long name keeps one size while the cursor blinks */

/* how far a movable line moves on screen from where the game put it (game x of its anchor A): by its anchor mapped, plus
   the nudge; an entry in the sharp name box: centred on the box's inside (its width after any fit: the room) */
static float ts_dx(const TsObj* o, int how, float A) {
    if (ts_in_box(o, how)) {
        float need = o->xr - A, room = g_tsBoxR - g_tsBoxL - 2.0f * TS_BOX_MARGIN * g_H / 2160.0f;
        float w = need > room ? room : need;
        if (o->xr <= A) return (g_tsBoxL + g_tsBoxR) * 0.5f - A;   /* no letters, only the cursor: see ts_dxq */
        return (g_tsBoxL + g_tsBoxR) * 0.5f - w * 0.5f - A;
    }
    if (ts_enemy(o)) return ui_map(how, TS_ENEMY_CX * g_W / 640.0f) - A;   /* its centre (its anchor, ts_anchor_kind) on the box's centre */
    { float c; if (ts_char(o, &c)) return ui_map(how, c * g_W / 640.0f) - A; }   /* a character screen stat column's text: on its box's centre */
    return ui_map(how, A) - A + ts_nudge(o);
}
/* an empty name in the sharp box (only the cursor, no letters to measure; it stayed at the box's left edge, session 15308
   shots 2 and 4; user, 2026-12-18: centre it): its cursor whole (the part the game cut off, gl->clip, put back) and
   centred on the box's inside. ts_cursor_un: the px to put back on its left, -1 if not such a cursor; ts_dxq: ts_dx for
   one quad w wide (with that part) */
static float ts_cursor_un(const TsGlyph* gl, const TsObj* o, int how, float A) {
    return ts_in_box(o, how) && o->xr <= A ? (float)gl->clip : -1.0f;
}
static float ts_dxq(const TsObj* o, int how, float A, float w, float un) {
    return un < 0.0f ? ts_dx(o, how, A) : ts_dx(o, how, A) - w * 0.5f + un;   /* its whole left edge at the middle less half */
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
    {   float q0 = e[0], q1 = e[0], u0 = e[6], u1 = e[6], un;   /* the quad's width; its u at the left and right */
        for (k = 1; k < 6; k++) { if (e[k*8] < q0) { q0 = e[k*8]; u0 = e[k*8+6]; } if (e[k*8] > q1) { q1 = e[k*8]; u1 = e[k*8+6]; } }
        A = ts_anchor(o); un = ts_cursor_un(&g_tsG[g], o, how, A);
        dx = ts_dxq(o, how, A, q1 - q0 + (un > 0.0f ? un : 0.0f), un);
        if (un > 0.0f && q1 - q0 > 0.01f)          /* the cut-off part back: its left edge and texture further left */
            for (k = 0; k < 6; k++) if (e[k*8] < q0 + 0.01f) { e[k*8] -= un; e[k*8+6] -= un * (u1 - u0) / (q1 - q0); }
    }
    dx += wm_page_dx(A + dx, ts_mid(o));           /* wide_menus.inc: with its part of a 16:9 menu drawn in pieces (journal, spell book) */
    {   float s = ts_fit(o, how), ym = ts_mid(o);
        if (s < 1.0f) {                            /* letters' places by s from its anchor, each letter by the square root of s
                                                      about its own centre and the line's middle: the gaps close the rest */
            float x0 = e[0], x1 = e[0], c, gs = ts_glyph_scale(s);
            for (k = 1; k < 6; k++) { if (e[k*8] < x0) x0 = e[k*8]; if (e[k*8] > x1) x1 = e[k*8]; }
            c = (x0 + x1) * 0.5f;
            for (k = 0; k < 6; k++) { e[k*8] = A + dx + (c - A) * s + (e[k*8] - c) * gs; e[k*8+1] = ym + (e[k*8+1] - ym) * gs + ts_nudge_y(o); }
            g_tsO[g_tsG[g].o].moved++; g_tsMovedN++;
            g_tsLineX = A + dx;
            return 1;
        }
    }
    for (k = 0; k < 6; k++) { e[k*8] += dx; e[k*8+1] += ts_nudge_y(o); }
    g_tsO[g_tsG[g].o].moved++; g_tsMovedN++;
    g_tsLineX = A + dx;
    return 1;
}

/* log (Log=1): before ts_place, the quad's corners ax..bx, ay..by as the game drew them and its mapping */
static void ts_quad(float ax, float bx, float ay, float by, int how) {
    int g; float cx, A, X0, T0, w, un; TsObj* o;
    if (!g_cfgLog || how < 1 || how > 3) return;
    if (by - ay < 0.5f) return;                                 /* a space quad (zero height) */
    if ((g = tsp_find(ax, ay)) < 0) { g_tsMissed++; return; }
    g_tsMatched++;
    o = &g_tsO[g_tsG[g].o];
    w = bx - ax; cx = (ax + bx) * 0.5f; A = ts_anchor(o);
    T0 = ui_map(how, cx) - w * 0.5f;                            /* before this fix: the glyph's centre mapped */
    un = ts_cursor_un(&g_tsG[g], o, how, A);
    X0 = ts_movable(o) ? A + ts_dxq(o, how, A, w + (un > 0.0f ? un : 0.0f), un) - (un > 0.0f ? un : 0.0f) + (cx - A) * ts_fit(o, how) - w * 0.5f * ts_glyph_scale(ts_fit(o, how)) : T0;   /* with it: the line moved by its anchor (an entry fitted to its box) */
    if (ts_movable(o)) w *= ts_glyph_scale(ts_fit(o, how));
    if (!o->n) {
        o->how = how; o->gx0 = ax; o->gx1 = bx; o->y0 = ay; o->tx0 = T0; o->tx1 = T0 + (bx - ax); o->fx0 = X0; o->fx1 = X0 + w;
    } else {
        if (ax < o->gx0) o->gx0 = ax; if (bx > o->gx1) o->gx1 = bx; if (ay < o->y0) o->y0 = ay;
        if (T0 < o->tx0) o->tx0 = T0; if (T0 + (bx - ax) > o->tx1) o->tx1 = T0 + (bx - ax);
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
            ts_journal(o) && o->kind == JR_ENTRY ? "left edge (the journal's page)" : o->edit ? "left edge (a text entry)" : ts_anchor_kind(o) == 'l' ? "left edge (a list)" : ts_copyright(o) ? "right edge (the copyright line)" : ts_anchor_kind(o) == 'r' ? "right edge (a list)" : "centre",
            ftoa(ts_anchor(o), f[8]), ftoa(ui_map(o->how, ts_anchor(o)), f[9]),
            o->moved && ts_journal(o) ? "moved as one block (JournalSpacing=1)" : o->moved && ts_fit(o, o->how) < 1.0f ? "moved as one line, letters and gaps made smaller to fit its box (WideTextLines=1)" : o->moved ? "moved as one line (WideTextLines=1)" : !ts_one_line(o) ? "kept: wrapped text" : ts_long(o) ? "kept: one long line (a paragraph)"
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
