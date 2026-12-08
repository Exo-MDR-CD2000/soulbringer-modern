/* dialog_boxes.inc - [Fixes] DialogBoxes (experimental, default off).
 *
 * The yes/no dialog box ("Quit the game?" from the main menu and from the in-game options, "Load this
 * game?" on the save list) is three sprites (caller 4A9195, bucket 2): the frame (slot B, canvas
 * 213.333-426.667 x 120-300) and the two halves of its lower part (slot C, x 213.333-319.167 and
 * 320.833-426.667, y 232.444-300). The game draws sprites smoothed, so at 4K the box looks blurry next to
 * the sharp screen behind it (user, 2026-12-07; sessions 872 and 16796: 0.91-0.94 short colour runs on
 * the box, 0.00-0.03 on the background). Each also samples one texel less than the space it fills, like
 * the HUD tiles (frame 255 x 191 in 256 x 192, halves 126 x 71 in 127 x 72), which puts the box half a
 * texel off its own grid. The box is drawn in a pass of its own after the screen behind it, with its text.
 *
 * Off by default (user, 2026-12-07; see hud_compass.inc).
 * With the fix on, in menu frames only:
 *  - db_fix (every quad, before it is placed): notes the bucket and draw argument of the menu
 *    background's tiles (kept from the last flush that had them: the dialog's own pass has none); the
 *    frame is recognised by its place and texture rectangle, the halves as one-quad sprites inside it,
 *    in a flush where the frame came first; each gets the far edge of its texture rectangle moved one
 *    texel on where it is exactly one short. When other sprites were drawn before the frame in the same
 *    pass (the in-game options screen: its rows, sliders and buttons are sprites too; session 6180
 *    capture 14), the box is left as the game draws it: moved to the tiles' bucket it would end up under
 *    them. The main menu's quit box and the save list's load box come first in their pass;
 *  - db_keep (after placement): copied and collapsed;
 *  - db_emit (end of the flush): drawn again with their own materials in the tiles' bucket, frame
 *    first, so they are sampled like the background. The box's text (bucket 3) stays on top.
 *
 * Self-contained so it can be removed: delete this file, its #include and the three db_ calls in
 * ui_layout.inc, and g_cfgDialogBoxes (soulbringer_modern.c: declared, read, Stock; tests/replay/harness.c).
 * Plain C (shared with tests/replay/harness.c).
 */
#define DB_MAX 4
static float g_dbV[DB_MAX][48];
static DWORD g_dbM[DB_MAX];
static int   g_dbN;
static DWORD g_dbB, g_dbA3;            /* the menu background tiles' bucket and draw argument (kept across flushes) */
static int   g_dbTile;                 /* ... seen once */
static int   g_dbFrame;                /* the frame was seen in this flush */
static int   g_dbOther;                /* another sprite came before the frame in this flush */
static int   g_dbLast;                 /* the quad just given to db_fix is part of the box */
static int   g_dbLogged;

static int db_near(float a, float b) { return a - b < 0.5f && b - a < 0.5f; }

static void db_fix(const UiBuf* b, float* e, float ax, float bx, float ay, float by, int menu) {
    float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f, sw, sh;
    float x0 = ax / g_sx, x1 = bx / g_sx, y0 = ay / g_s, y1 = by / g_s;
    int k, frame, fu, fv;
    g_dbLast = 0;
    if (!g_cfgDialogBoxes || !menu) return;
    if (b->caller == C_TILES && b->n == 6) { g_dbB = b->bucket; g_dbA3 = b->a3; g_dbTile = 1; return; }
    if (b->caller != C_SPRITE || b->n != 6 || !g_dbTile || g_dbN >= DB_MAX) return;
    frame = db_near(x0, 213.333f) && db_near(x1, 426.667f) && db_near(y0, 120.0f) && db_near(y1, 300.0f);
    if (!frame && !g_dbFrame) { g_dbOther = 1; return; }   /* a sprite before the box (or a pass without one) */
    if (frame && g_dbOther) {                               /* moved to the tiles' bucket it would go under them */
        if (g_cfgLog && !(g_dbLogged & 2)) { LOG("dialog boxes: left as drawn where other sprites come first in its pass (in-game options)\r\n"); g_dbLogged |= 2; }
        return;
    }
    if (!frame && !(x0 > 213.0f && x1 < 427.0f && y0 > 119.5f && y1 < 300.5f)) return;
    for (k = 0; k < 6; k++) {
        float u = e[k*8+6] * 256.0f, v = e[k*8+7] * 256.0f;
        if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v;
    }
    sw = (bx - ax) / g_sx * (768.0f / 640.0f);        /* space in texels (213.333 units = 256 texels) */
    sh = (by - ay) / g_s  * (64.0f / 60.0f);          /* (60 units = 64 texels) */
    fu = sw - (u1 - u0) > 0.9f && sw - (u1 - u0) < 1.1f;   /* 0.1: the halves' top is at 1046 px of 2160 in the */
    fv = sh - (v1 - v0) > 0.9f && sh - (v1 - v0) < 1.1f;   /* game's own numbers (72.06 texels of space for 71) */
    if (!fu || !fv) return;                           /* the box's pieces are one texel short in both axes */
    if (frame && (u0 > 0.5f || v0 > 0.5f)) return;    /* the frame samples its page from the corner */
    for (k = 0; k < 6; k++) {
        if (e[k*8+6] * 256.0f > u1 - 0.01f) e[k*8+6] = (u1 + 1.0f) / 256.0f;
        if (e[k*8+7] * 256.0f > v1 - 0.01f) e[k*8+7] = (v1 + 1.0f) / 256.0f;
    }
    if (frame) g_dbFrame = 1;
    g_dbLast = 1;
}

static int db_keep(float* e, const UiBuf* b) {
    int k;
    if (!g_dbLast || g_dbN >= DB_MAX) return 0;
    for (k = 0; k < 48; k++) ((DWORD*)g_dbV[g_dbN])[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
    g_dbM[g_dbN] = b->mat; g_dbN++;
    if (g_cfgLog && !(g_dbLogged & 1)) { LOG("dialog boxes: drawn in the background's bucket %u, unsmoothed, full texels (DialogBoxes=1)\r\n", (unsigned)g_dbB); g_dbLogged |= 1; }
    wh_collapse(e);
    g_dbLast = 0;
    return 1;
}

static void db_emit(void) {
    int i;
    for (i = 0; i < g_dbN; i++) ui_draw_quad(g_dbB, g_dbM[i], g_dbA3, g_dbV[i]);
    g_dbN = 0; g_dbFrame = 0; g_dbOther = 0;
}
