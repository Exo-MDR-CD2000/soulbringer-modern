/* menu_orbs.inc - [Fixes] MenuHudOrbs (experimental, default on).
 *
 * On the inventory and character screens the bottom bar is part of the screen's own background (the
 * lower three of its six 256 x 256 tiles, caller 4B686A, bucket 0, drawn unsmoothed), and the game
 * draws three orbs over it as sprites (caller 4A9195, bucket 2) from the same background pages: the
 * inventory orb, the centre orb and the portrait orb. Sprites are drawn smoothed, so at 4K those three
 * look blurry next to the sharp bar (user, 2026-12-06, screenshot SBM_18644_001, frame capture 17:
 * canvas x 93.167-143.167 / 293.333-346.667 / 496.667-550, y 420-480). Each also samples one texel
 * less than the space it fills (59 x 63 in 60 x 64; 63 x 63 in 64 x 64).
 *
 * With the fix on, in menu frames only:
 *  - mo_fix (every quad, before it is placed): notes the bucket and draw argument of the background's
 *    bottom tiles (tiles at canvas y 240-480) and their materials; a one-quad sprite at canvas y
 *    420-480 drawn from one of those materials, or with the orbs' shape (the pressed picture while the
 *    mouse button is held, from another page), is an orb: if it samples exactly one texel less than
 *    its space in an axis, the far edge of its texture rectangle is moved one texel on;
 *  - mo_keep (after placement): the orb is copied and collapsed;
 *  - mo_emit (end of the flush): drawn again with its own material in the background tiles' bucket, so
 *    it is sampled like the bar. Nothing else in a menu frame is touched. The compass (another
 *    sprite, smoothed as in gameplay) is left as the game draws it.
 *
 * Self-contained so it can be removed: delete this file, its #include and the three mo_ calls in
 * ui_layout.inc, and g_cfgMenuHudOrbs (soulbringer_modern.c: declared, read, Stock; tests/replay/harness.c).
 * Plain C (shared with tests/replay/harness.c).
 */
#define MO_MAX 6
static float g_moV[MO_MAX][48];
static DWORD g_moM[MO_MAX];
static int   g_moN;
static DWORD g_moB, g_moA3;           /* the background's bottom tiles: bucket and draw argument */
static DWORD g_moTileMat[3]; static int g_moNTile;   /* ... and their materials, this flush */
static int   g_moLast;                /* the quad just given to mo_fix was an orb */
static int   g_moLogged;

static int mo_fix(const UiBuf* b, float* e, float ax, float bx, float ay, float by, int menu) {
    float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f, sw, sh;
    int k, ours = 0, fu, fv;
    g_moLast = 0;
    if (!g_cfgMenuHudOrbs || !menu) return 0;
    if (b->caller == C_TILES && b->n == 6 && ay / g_s > 239.0f && ay / g_s < 241.0f && by / g_s > 479.0f) {   /* a bottom background tile */
        if (g_moNTile == 0) { g_moB = b->bucket; g_moA3 = b->a3; }
        if (g_moNTile < 3) g_moTileMat[g_moNTile++] = b->mat;
        return 0;
    }
    if (b->caller != C_SPRITE || b->n != 6 || g_moN >= MO_MAX) return 0;
    if (!(ay / g_s > 419.0f && ay / g_s < 421.0f && by / g_s > 479.0f && by / g_s < 481.0f)) return 0;
    if (g_moNTile == 0) return 0;
    for (k = 0; k < g_moNTile; k++) if (g_moTileMat[k] == b->mat) ours = 1;
    for (k = 0; k < 6; k++) {
        float u = e[k*8+6] * 256.0f, v = e[k*8+7] * 256.0f;
        if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v;
    }
    sw = (bx - ax) / g_sx * (768.0f / 640.0f);        /* space in texels (the background: 256 texels = 213.333 units) */
    sh = (by - ay) / g_s  * (64.0f / 60.0f);
    fu = sw - (u1 - u0) > 0.97f && sw - (u1 - u0) < 1.03f;
    fv = sh - (v1 - v0) > 0.97f && sh - (v1 - v0) < 1.03f;
    /* While the mouse button is held on an orb the game draws its pressed picture from another page
     * (session 14076: inventory 69 -> 63, centre 6A -> 64, portrait 6B -> 65), same place, same texture
     * rectangle. Such a sprite is taken too when it has the orbs' shape: 60 units tall, at least 48
     * texels wide, and its height one texel short. */
    if (!ours && !(fv && sw >= 48.0f && v1 - v0 > 62.5f && v1 - v0 < 63.5f)) return 0;
    for (k = 0; k < 6; k++) {
        if (fu && e[k*8+6] * 256.0f > u1 - 0.01f) e[k*8+6] = (u1 + 1.0f) / 256.0f;
        if (fv && e[k*8+7] * 256.0f > v1 - 0.01f) e[k*8+7] = (v1 + 1.0f) / 256.0f;
    }
    g_moLast = 1;
    return 1;
}

static int mo_keep(float* e, const UiBuf* b) {
    int k;
    if (!g_moLast || g_moN >= MO_MAX) return 0;
    if (wm_bar()) { wh_collapse(e); g_moLast = 0; return 1; }   /* a 16:9 menu's extended bar has the same orbs, sharp (wide_menus.inc) */
    for (k = 0; k < 48; k++) ((DWORD*)g_moV[g_moN])[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
    g_moM[g_moN] = b->mat; g_moN++;
    if (g_cfgLog && !g_moLogged) { LOG("menu orbs: drawn in the background's bucket %u, unsmoothed like the bar (MenuHudOrbs=1)\r\n", (unsigned)g_moB); g_moLogged = 1; }
    wh_collapse(e);
    g_moLast = 0;
    return 1;
}

static void mo_emit(void) {
    int i;
    for (i = 0; i < g_moN; i++) ui_draw_quad(g_moB, g_moM[i], g_moA3, g_moV[i]);
    g_moN = 0; g_moNTile = 0;
}
