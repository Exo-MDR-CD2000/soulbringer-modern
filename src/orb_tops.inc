/* orb_tops.inc - [Fixes] HudOrbTops (experimental, default on; every HUD layout).
 *
 * The two orb tops (the arcs over the compass and the portrait orbs, docs/WIDESCREEN_HUD_PLAN.md 3.6
 * #7 and #8) are sprites (caller 4A9195, bucket 2) from tpage74 (slot 4A), while the bar under them is
 * drawn as tiles (4B686A, bucket 0). The game's sprites are drawn smoothed (bilinear) and its tiles
 * are not, so at 4K (3.75 x 4.2 px per texel) the orb tops look blurry next to the blocky bar, with or
 * without an HD pack (user, 2026-12-06: screenshots SBM_22296_001 with the pack and Hud=extended,
 * SBM_4292_001 with the pack off and Hud=right; the compass sprite is smoothed too). On top of that,
 * the game draws each orb top over 61 x 15 texels of the bar's scale (0.8333 x 0.9375 canvas units per
 * texel) but samples only 60 x 14 of tpage74 (left u 33-93, v 177-191; right u 161-221, v 1-15).
 *
 * With the fix on:
 *  - ot_fix_uv (every quad, before it is placed): an orb top with exactly the game's texture rectangle
 *    gets it widened by one texel each way (u 94 / 222, v 192 / 16), so it lands 1:1 on the bar's
 *    texels; it also notes the bar's bucket and draw argument from the bar tiles of this flush;
 *  - after placement, each orb top is taken out (collapsed) and drawn again in the bar's bucket with
 *    the bar's draw argument (so it is sampled like the bar), at the end of the flush:
 *      ot_take (Hud=extended): from WH_SLOT, the wide bar's own rows 0-15, texture coordinates from
 *        where it lands on screen on the wide bar's texel grid;
 *      ot_keep (every other layout): from slot 4A as the game drew it, with the widened coordinates.
 *    Bucket 0 is drawn before bucket 2, so the compass (which overlaps the left orb top's lower rows
 *    with opaque texels) stays on top, as in the game.
 *
 * Self-contained so it can be removed: delete this file, its #include and the ot_ calls in
 * ui_layout.inc, and g_cfgHudOrbTops (soulbringer_modern.c: declared, read, Stock; tests/replay/harness.c).
 * Plain C (shared with tests/replay/harness.c).
 */
#define OT_MAX 4
static float g_otV[OT_MAX][48];
static DWORD g_otM[OT_MAX];           /* material of each kept orb top: WH_SLOT or 4A */
static int   g_otN;
static DWORD g_otB, g_otA3;           /* the bar's bucket and draw argument, from this flush */
static int   g_otBarHave;             /* ... seen in this flush (bar tiles of tpage74) */
static int   g_otLast;                /* the quad just given to ot_fix_uv was an orb top */
static int   g_otLogged;              /* Log=1: first use logged once (1 wide bar's art, 2 coordinates widened, 4 bar's bucket) */

/* an orb-top sprite (already placed by ui_place and wh_shift)? Then keep a copy with WH_SLOT
   texture coordinates, collapse the game's quad and return 1. Needs the bar taken in this flush. */
static int ot_take(const UiBuf* b, float* e) {
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f, by0 = 1e30f, by1 = -1e30f, r0, r1, c0, c1;
    int k;
    if (!g_cfgHudOrbTops || !g_whBarHave || g_otN >= OT_MAX) return 0;
    if (b->caller != C_SPRITE || b->n != 6 || b->mat != 0x4A) return 0;
    for (k = 0; k < 6; k++) {
        float x = e[k*8], y = e[k*8+1];
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
        if (g_whBarV[k*8+1] < by0) by0 = g_whBarV[k*8+1]; if (g_whBarV[k*8+1] > by1) by1 = g_whBarV[k*8+1];
    }
    if (!(y0 / g_s > 404.5f && y0 / g_s < 407.0f && y1 / g_s > 419.0f && y1 / g_s < 421.0f)) return 0;   /* the orb tops' rows */
    if (by1 - by0 < 1.0f) return 0;
    /* on the wide bar's texel grid: columns as wh_emit places the bar, rows 16-80 = the bar's height */
    c0 = (x0 - g_whLn) / g_whT; c1 = (x1 - g_whLn) / g_whT;
    r0 = 16.0f + (y0 - by0) * 64.0f / (by1 - by0); r1 = 16.0f + (y1 - by0) * 64.0f / (by1 - by0);
    if (c0 < -0.5f || c1 > WH_SIDE + 0.5f || c1 - c0 < 8.0f || r0 < -0.5f || r1 > 16.5f) return 0;   /* not where the art has them */
    for (k = 0; k < 48; k++) ((DWORD*)g_otV[g_otN])[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
    for (k = 0; k < 6; k++) {
        float* d = g_otV[g_otN] + k*8;
        d[6] = (d[0] - g_whLn) / g_whT;                                     /* atlas texels: wh_draw maps them (ot_emit) */
        d[7] = WH_BAR_TEX_ROW0 + 16.0f + (d[1] - by0) * 64.0f / (by1 - by0);
    }
    g_otM[g_otN] = WH_SLOT; g_otB = g_whBarB; g_otA3 = g_whBarA3; g_otN++;
    if (g_cfgLog && !(g_otLogged & 1)) {
        char f[4][32];
        LOG("orb tops: drawn from the extended bar's art (HudOrbTops=1): columns %s..%s, rows %s..%s of slot %02X\r\n",
            ftoa(c0, f[0]), ftoa(c1, f[1]), ftoa(r0, f[2]), ftoa(r1, f[3]), WH_SLOT);
        g_otLogged |= 1;
    }
    wh_collapse(e);
    return 1;
}

/* every other layout: the orb top just fixed by ot_fix_uv, placed: keep a copy for the bar's bucket,
   collapse the game's quad and return 1 (needs the bar's tiles seen in this flush) */
static int ot_keep(float* e) {
    int k;
    if (!g_cfgHudOrbTops || !g_otLast || !g_otBarHave || g_otN >= OT_MAX) return 0;
    for (k = 0; k < 48; k++) ((DWORD*)g_otV[g_otN])[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
    g_otM[g_otN] = 0x4A; g_otN++;
    if (g_cfgLog && !(g_otLogged & 4)) { LOG("orb tops: drawn in the bar's bucket %u, unsmoothed like the bar (HudOrbTops=1)\r\n", (unsigned)g_otB); g_otLogged |= 4; }
    wh_collapse(e);
    return 1;
}

/* the orb tops of this flush, drawn in the bar's bucket */
static void ot_emit(void) {
    int i;
    for (i = 0; i < g_otN; i++)
        if (g_otM[i] == WH_SLOT) wh_draw(g_otB, g_otA3, g_otV[i]);              /* ui_layout.inc: texels -> texture coordinates, split in the HD layout */
        else hf_draw_quad(g_otB, g_otM[i], g_otA3, g_otV[i]);                   /* hud_fade.inc */
    g_otN = 0; g_otBarHave = 0;
}

/* every quad, in game coordinates before ui_place: note the bar's bucket from its tiles; an orb-top
   sprite as the game drew it? Widen its texture coordinates by one texel to the right and below
   (60 x 14 -> 61 x 15 texels, 1:1 on the bar) and return 1 */
static int ot_fix_uv(const UiBuf* b, float* e, float ay, float by) {
    static const float uv[2][4] = { { 33, 93, 177, 191 }, { 161, 221, 1, 15 } };   /* u0 u1 v0 v1 in texels */
    float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f;
    int k, o;
    g_otLast = 0;
    if (!g_cfgHudOrbTops) return 0;
    if (b->caller == C_TILES && b->mat == 0x4A && ay / g_s > 419.0f && ay / g_s < 421.0f && by / g_s > 479.0f) {   /* a bar tile */
        if (!g_otBarHave) { g_otB = b->bucket; g_otA3 = b->a3; g_otBarHave = 1; }
        return 0;
    }
    if (b->caller != C_SPRITE || b->n != 6 || b->mat != 0x4A) return 0;
    if (!(ay / g_s > 404.5f && ay / g_s < 407.0f && by / g_s > 419.0f && by / g_s < 421.0f)) return 0;
    for (k = 0; k < 6; k++) {
        float u = e[k*8+6] * 256.0f, v = e[k*8+7] * 256.0f;
        if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v;
    }
    for (o = 0; o < 2; o++)
        if (u0 > uv[o][0] - 0.01f && u0 < uv[o][0] + 0.01f && u1 > uv[o][1] - 0.01f && u1 < uv[o][1] + 0.01f &&
            v0 > uv[o][2] - 0.01f && v0 < uv[o][2] + 0.01f && v1 > uv[o][3] - 0.01f && v1 < uv[o][3] + 0.01f) break;
    if (o == 2) return 0;                                       /* not the game's orb-top rectangle: left as drawn */
    for (k = 0; k < 6; k++) {                                   /* only the texture coordinates (floats 6, 7) */
        if (e[k*8+6] * 256.0f > uv[o][1] - 0.01f) e[k*8+6] = (uv[o][1] + 1.0f) / 256.0f;
        if (e[k*8+7] * 256.0f > uv[o][3] - 0.01f) e[k*8+7] = (uv[o][3] + 1.0f) / 256.0f;
    }
    if (g_cfgLog && !(g_otLogged & 2)) {
        LOG("orb tops: texture coordinates widened to 61 x 15 texels (HudOrbTops=1, %s orb top seen first)\r\n", o ? "right" : "left");
        g_otLogged |= 2;
    }
    g_otLast = 1;
    return 1;
}
