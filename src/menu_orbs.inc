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
 * ui_layout.inc (and g_mbDone at the frame's end), mo_before in hook_pre (soulbringer_modern.c) and the harness, and g_cfgMenuHudOrbs (soulbringer_modern.c: declared, read, Stock; tests/replay/harness.c).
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

/* ---- The gameplay bar on menus drawn at the original shape (4:3; user, 2026-12-25: the inventory orb looked
   slightly different between a menu and the game). A menu's bar is a copy painted into its own background picture,
   a texel or two off the gameplay bar (slot 4A, tpage74) along its pipes, its big orbs' tops and its small orbs'
   rings. On screens with the bar (the WM_BAR screens of wide_menus.inc: inventory, character, item description,
   trade, journal, spell book) that are not drawn wide, the gameplay bar is drawn over the picture's bar: its three
   tiles (canvas y 420-480, their full 256 x 64 texels, as HudTexels) and the two big orbs' tops (61 x 15 texels, as
   HudOrbTops), in the background's bucket; the game's orb sprites are hidden, as on the 16:9 menus.
   Order: the renderer draws a bucket's materials in the order they were first used in the pass (D3d7Lib_orig
   0x10008390: list at bucket +0x53C, count +0x93C), and the gauge fills (slot 4D) are in the same bucket. So the bar
   is added from hook_pre at the game's first bucket-0 AddTri after the bottom tiles that is not a tile (mo_before):
   slot 4A is then first used before the fills. A pass without one gets it at the end of the flush (mo_emit). */
static int g_mbDone;                  /* drawn in this pass */
static int g_mbLogged;
static int mo_bar_screen(void) {      /* such a screen is in the menu tiles and not drawn wide */
    int s = g_wmScreen[0];
    return s > 0 && s <= WM_SCREENS && wm_screen[s].frame == WM_BAR && !wm_bar();
}
static const UiBuf* mo_bar_tile(void) {   /* this pass's bottom right background tile (the last of the six), else 0 */
    int i, k;
    for (i = 0; i < g_nui; i++) {
        const UiBuf* t = &g_ui[i];
        float x1 = -1e30f, y0 = 1e30f;
        if (t->caller != C_TILES || t->n != 6 || t->bucket != 0 || t->mat < WM_TILE0 || t->mat >= WM_TILE0 + WM_TILES) continue;
        for (k = 0; k < 6; k++) { if (t->v[k*8] > x1) x1 = t->v[k*8]; if (t->v[k*8+1] < y0) y0 = t->v[k*8+1]; }
        if (y0 / g_s > 239.0f && y0 / g_s < 241.0f && x1 >= map_center(639.0f * g_sx)) return t;
    }
    return 0;
}
static void mo_bar_quad(const UiBuf* t, float cx0, float cx1, float cy0, float cy1, float u0, float u1, float v0, float v1) {
    float v6[48], mx = 0.0f, my = 0.0f;
    int k;
    for (k = 0; k < 6; k++) { mx += t->v[k*8] / 6.0f; my += t->v[k*8+1] / 6.0f; }
    for (k = 0; k < 48; k++) ((DWORD*)v6)[k] = ((const DWORD*)t->v)[k];   /* as words: the colour is a NaN as a float */
    for (k = 0; k < 6; k++) {
        int r = t->v[k*8] > mx, d = t->v[k*8+1] > my;        /* the tile's corner this vertex is */
        v6[k*8]   = map_center((r ? cx1 : cx0) * g_sx);
        v6[k*8+1] = (d ? cy1 : cy0) * g_s;
        v6[k*8+6] = (r ? u1 : u0) / 256.0f;
        v6[k*8+7] = (d ? v1 : v0) / 256.0f;
    }
    ui_draw_quad(t->bucket, 0x4A, t->a3, v6);
}
static int mo_bar_draw(void) {
    static const float rows[3] = { 192.0f, 96.0f, 16.0f };   /* tpage74's rows of the bar's three tiles (WIDESCREEN_HUD_PLAN 3.6) */
    const UiBuf* t;
    int i;
    if (g_mbDone || !g_cfgMenuHudOrbs || !g_uiOn || !mo_bar_screen() || !(t = mo_bar_tile())) return 0;
    for (i = 0; i < 3; i++) mo_bar_quad(t, i * 640.0f / 3.0f, (i + 1) * 640.0f / 3.0f, 420.0f, 480.0f, 0.0f, 256.0f, rows[i], rows[i] + 64.0f);
    mo_bar_quad(t, 27.5f, 78.333f, 405.9375f, 420.0f, 33.0f, 94.0f, 177.0f, 192.0f);     /* the compass orb's top */
    mo_bar_quad(t, 560.833f, 611.667f, 405.9375f, 420.0f, 161.0f, 222.0f, 1.0f, 16.0f); /* the right orb's top */
    g_mbDone = 1;
    if (g_cfgLog && !g_mbLogged) { LOG("menu orbs: the gameplay bar drawn over the menu's own (%s)\r\n", wm_screen[g_wmScreen[0]].name); g_mbLogged = 1; }
    return 1;
}
/* hook_pre at every AddTri of the game (its earlier buffers recorded): before the first bucket-0 one that is not a tile */
static void mo_before(DWORD bucket, DWORD mat) {
    if (bucket != 0 || (mat >= WM_TILE0 && mat < WM_TILE0 + WM_TILES) || g_mbDone || !g_nui) return;
    ui_geom();                        /* the flush computes it; this runs before */
    mo_bar_draw();
}

static int mo_keep(float* e, const UiBuf* b) {
    int k;
    if (!g_moLast || g_moN >= MO_MAX) return 0;
    if (wm_bar() || mo_bar_screen()) { wh_collapse(e); g_moLast = 0; return 1; }   /* a 16:9 menu's extended bar has the same orbs, sharp (wide_menus.inc); on a 4:3 one the gameplay bar's */
    for (k = 0; k < 48; k++) ((DWORD*)g_moV[g_moN])[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
    g_moM[g_moN] = b->mat; g_moN++;
    if (g_cfgLog && !g_moLogged) { LOG("menu orbs: drawn in the background's bucket %u, unsmoothed like the bar (MenuHudOrbs=1)\r\n", (unsigned)g_moB); g_moLogged = 1; }
    wh_collapse(e);
    g_moLast = 0;
    return 1;
}

static void mo_emit(void) {
    int i;
    mo_bar_draw();                    /* a pass without gauge fills: nothing of the bucket after it */
    for (i = 0; i < g_moN; i++) ui_draw_quad(g_moB, g_moM[i], g_moA3, g_moV[i]);
    g_moN = 0; g_moNTile = 0; g_mbDone = 0;
}
