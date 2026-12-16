/* hud_compass.inc - [Fixes] HudCompass (experimental, default off).
 *
 * The compass at the bottom left of the HUD is a sprite (caller 4A9195, bucket 2, texture slot 59 =
 * tpage89, texels 12-51 square) over the bottom bar, and the game draws sprites smoothed: at 4K it looks
 * blurry next to the sharp bar, in gameplay and on the inventory and character screens (user,
 * 2026-12-07; session 16796, screenshot SBM_16796_003: 0.72 short colour runs on the compass, 0.00 on
 * the bar). At rest it fills canvas x 36.833-70, y 420.5-464.722; for a moment the game draws it larger
 * (an animation: sessions 21440, 23608, up to y 411.5-473.8).
 *
 * Off by default (user, 2026-12-07: the original look until all smoothing can be removed; docs/OPTIONS_SCREEN_SHARPNESS.md).
 * With the fix on:
 *  - hc_fix (every quad, before it is placed): notes the bucket and draw argument of the last one-quad
 *    tile reaching the bottom of the canvas (the bar in gameplay, the background's bottom tiles on menu
 *    screens), kept across passes: in gameplay the compass is drawn in a pass of its own after the HUD's
 *    (with the world, which lies behind it in depth; session 6180 capture 11); the compass sprite at its
 *    rest size is marked;
 *  - hc_keep (after placement): the compass is copied and collapsed;
 *  - hc_emit (end of the flush, after the orb tops and the menu orbs): drawn again with its own material
 *    in that tiles' bucket, so it is sampled like the bar. It stays over the left orb top it overlaps:
 *    in gameplay that is drawn in the earlier HUD pass, on menu screens there is none.
 * While it is larger than at rest it is left smoothed (point sampling would make its texels jump as it
 * grows; about 1 in 20 draws in the logs).
 *
 * Self-contained so it can be removed: delete this file, its #include and the three hc_ calls in
 * ui_layout.inc, and g_cfgHudCompass (soulbringer_modern.c: declared, read, Stock; tests/replay/harness.c).
 * Plain C (shared with tests/replay/harness.c).
 */
#define HC_MAT 0x59u                   /* tpage89, the compass page */
static float g_hcV[48];
static DWORD g_hcM;
static int   g_hcHave;                 /* a compass kept this flush */
static DWORD g_hcB, g_hcA3;            /* the bottom tiles' bucket and draw argument (kept across passes) */
static int   g_hcTile;                 /* ... seen once */
static int   g_hcLast;                 /* the quad just given to hc_fix was the compass */
static int   g_hcLogged;

static void hc_fix(const UiBuf* b, const float* e, float ay, float by, int menu) {
    float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f;
    int k;
    g_hcLast = 0;
    if (!g_cfgHudCompass) return;
    if (b->caller == C_TILES && b->n == 6 && by / g_s > 479.0f) {      /* the bar / the background's bottom tiles */
        g_hcB = b->bucket; g_hcA3 = b->a3; g_hcTile = 1;
        return;
    }
    if (menu && wm_bar()) return;                                      /* under the extended bar of a 16:9 menu (wide_menus.inc): left smoothed */
    if (b->caller != C_SPRITE || b->n != 6 || b->mat != HC_MAT || g_hcHave || !g_hcTile) return;
    if (!(ay / g_s > 420.0f && ay / g_s < 421.0f && by / g_s > 464.2f && by / g_s < 465.2f)) return;   /* at rest */
    for (k = 0; k < 6; k++) {
        float u = e[k*8+6] * 256.0f, v = e[k*8+7] * 256.0f;
        if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v;
    }
    if (u0 < 11.5f || u0 > 12.5f || u1 < 50.5f || u1 > 51.5f || v0 < 11.5f || v0 > 12.5f || v1 < 50.5f || v1 > 51.5f) return;
    g_hcLast = 1;
}

static int hc_keep(float* e, const UiBuf* b) {
    int k;
    if (!g_hcLast) return 0;
    for (k = 0; k < 48; k++) ((DWORD*)g_hcV)[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
    g_hcM = b->mat; g_hcHave = 1;
    if (g_cfgLog && !g_hcLogged) { LOG("hud compass: drawn in the bar's bucket %u, unsmoothed like the bar (HudCompass=1)\r\n", (unsigned)g_hcB); g_hcLogged = 1; }
    wh_collapse(e);
    g_hcLast = 0;
    return 1;
}

static void hc_emit(void) {
    if (g_hcHave) ui_draw_quad(g_hcB, g_hcM, g_hcA3, g_hcV);
    g_hcHave = 0;
}
