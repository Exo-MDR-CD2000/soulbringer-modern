/* hud_texels.inc - [Fixes] HudTexels and MenuTexels (experimental, default on; every HUD layout).
 *
 * The game's HUD tiles (caller 4B686A: the action column, the bottom bar, the column's selector piece)
 * sample one texel too few in each direction: their texture coordinates stop at 255/256 of the last
 * texel instead of its far edge. Measured in session 8816 (user, 2026-12-06, screenshot SBM_8816_001):
 *     column upper tile  fills 124 x 256 texels of space, samples 123 x 255
 *     column lower tile  fills 124 x 192,                samples 123 x 191
 *     bar tiles (three)  fill  256 x 64,                 sample  255 x 63
 *     selector piece     fills  33 x 22,                 samples  32 x 21
 * (space in texels of the bar's scale: 640/768 = 0.8333 canvas units across, 60/64 = 0.9375 down).
 * So the last column and row of each tile's art are never shown and the rest is stretched to fill the
 * gap; the column's and the bar's texel grids are then up to half a texel (about 2 px at 4K) apart
 * where they meet (measured in the screenshot along the seam, y 1886 vs 1894).
 *
 * With the fix on, every gameplay tile quad whose space is exactly one texel more than it samples, in
 * an axis, gets the far edge of its texture rectangle moved one texel on in that axis (1/256 of the
 * page; texture coordinates are fractions, so this holds for HD packs too). Positions never change.
 * The gauge fills (their width follows the value) and anything else that does not fit are left alone.
 *
 * MenuTexels (user, 2026-12-16): the same for menu frames. The six 256 x 256 background tiles of every
 * full-screen menu sample 255 x 255 in 256 x 256 of space, so each is stretched by one texel. The bottom
 * bar is part of that picture; the game draws the orbs and the gauge fills over it 1:1, so the bar sat up
 * to a texel too low and to the right of them (session 5100, SBM_5100_002: 3-4 px down, 1-3 px right at 4K;
 * under a pixel at the game's own 640 x 480). The tiles' last rows and columns hold real art that runs on
 * into the next tile.
 * The loading screen's six lights (progress) are placed for the stretched picture: with the fix their sockets
 * moved up and left. lt_fix puts them in the middle again (measured in session 5988, SBM_5988_001: the lights
 * 0.7 texels too far right, the middle pair also 1.15 too low, the others' height right).
 *
 * Self-contained so it can be removed: delete this file, its #include and the ht_fix and lt_fix calls in
 * ui_layout.inc, and g_cfgHudTexels / g_cfgMenuTexels (soulbringer_modern.c: declared, read, Stock; tests/replay/harness.c).
 * Plain C (shared with tests/replay/harness.c).
 */
static int g_htLogged[2];             /* Log=1: first use logged once; [0] gameplay, [1] menu */

/* one quad as the game drew it (game coordinates, before ui_place); returns 1 if changed */
static int ht_fix(const UiBuf* b, float* e, float ax, float bx, float ay, float by, int menu) {
    float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f, sw, sh, tw, th;
    int k, fu, fv;
    if (b->caller != C_TILES || !(menu ? g_cfgMenuTexels : g_cfgHudTexels)) return 0;
    for (k = 0; k < 6; k++) {
        float u = e[k*8+6] * 256.0f, v = e[k*8+7] * 256.0f;
        if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v;
    }
    sw = (bx - ax) / g_sx * (768.0f / 640.0f);      /* the quad's space in texels of the bar's scale */
    sh = (by - ay) / g_s  * (64.0f / 60.0f);
    tw = u1 - u0; th = v1 - v0;                     /* what it samples */
    fu = tw >= 4.0f && sw - tw > 0.97f && sw - tw < 1.03f;
    fv = th >= 4.0f && sh - th > 0.97f && sh - th < 1.03f;
    if (!fu && !fv) return 0;
    if ((!fu && (sw - tw > 0.03f || tw - sw > 0.03f)) || (!fv && (sh - th > 0.03f || th - sh > 0.03f))) return 0;   /* the other axis must be 1:1 */
    for (k = 0; k < 6; k++) {                       /* only the texture coordinates (floats 6, 7) */
        if (fu && e[k*8+6] * 256.0f > u1 - 0.01f) e[k*8+6] = (u1 + 1.0f) / 256.0f;
        if (fv && e[k*8+7] * 256.0f > v1 - 0.01f) e[k*8+7] = (v1 + 1.0f) / 256.0f;
    }
    if (g_cfgLog && !g_htLogged[menu != 0]) {
        char f[4][32];
        LOG("%s texels: tile m=%X samples one more texel (%s=1): %s x %s texels in %s x %s of space\r\n",
            menu ? "menu" : "hud", (unsigned)b->mat, menu ? "MenuTexels" : "HudTexels",
            ftoa(tw + (fu ? 1.0f : 0.0f), f[0]), ftoa(th + (fv ? 1.0f : 0.0f), f[1]), ftoa(sw, f[2]), ftoa(sh, f[3]));
        g_htLogged[menu != 0] = 1;
    }
    return 1;
}

/* a light of the loading screen (the only use of this caller, 0x424080 from 0x423B9B), as the game drew it */
#define C_LIGHT 0x004240DD
static void lt_fix(const UiBuf* b, float* e, float ay, float by, int menu) {
    float dx = -0.7f * g_sx * (640.0f / 768.0f), dy = 0.0f, m = (ay + by) * 0.5f / g_s;
    int k;
    if (b->caller != C_LIGHT || b->n != 6 || !menu || !g_cfgMenuTexels) return;
    if (m > 200.0f && m < 280.0f) dy = -1.15f * g_s * (60.0f / 64.0f);      /* the middle pair */
    for (k = 0; k < 6; k++) { e[k*8] += dx; e[k*8+1] += dy; }
}
