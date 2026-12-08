/* thumb_cover.inc - [Fixes] ScrollThumbOnTop (experimental, default on; 2026-12-08).
 *
 * The original game's oversight (traced 2026-12-08, docs/DESCRIPTION_SPACING_PLAN.md section 7, DEVLOG):
 * the inventory's item description has a scroll thumb cut out of the background picture itself
 * (data\exatru.b16 = exatrd.b16, texels 176-185 x 124-135, loaded a second time as slot 0x62). The game
 * draws that thumb at the top of the track (0x667A8A) and then hides the painted original with its black
 * fill brush (record 0x3556360: one texel, u 250 v 1, of page 77, slot 0x4D; queued at 0x667C97, canvas
 * 574.167-581.667 x 114.375-127.5). Both are sprites in the same bucket, the cover after the thumb, so a
 * thumb passing over that place (scroll 1 of 16, partly 1 of 8) is hidden behind a black box.
 *
 * With the fix on, in menu frames only: the cover is recognised by its texel and its place (the brush has
 * 32 other uses, all left alone), copied after placement and collapsed (tc_fix / tc_keep), and drawn again
 * in the menu background tiles' bucket (tc_emit), after the tiles: it still hides the painted thumb, and
 * every sprite, the thumb included, is drawn over it. The cover's bottom edge is also moved from canvas
 * 127.5 to 128.25 (TC_BOTTOM): the background tile spreads 255 texel rows over 240 canvas units, so the
 * painted thumb's orange bottom row (exatru.b16 row 135) spans canvas 127.06-128.0 and the game's cover
 * left its lower half showing as a thin line (in game 2026-12-08, session 20132); row 136 is black.
 *
 * Memory: one quad (192 bytes). Self-contained so it can be removed: delete this file, its #include and
 * the three tc_ calls in ui_layout.inc, and g_cfgThumbOnTop (soulbringer_modern.c: declared, read, Stock;
 * tests/replay/harness.c). Plain C (shared with tests/replay/harness.c).
 */
static float g_tcV[48];
static int   g_tcHave, g_tcLast, g_tcTile, g_tcLogged;
static DWORD g_tcB, g_tcA3;            /* the menu background tiles' bucket and draw argument (kept across flushes) */

#define TC_BOTTOM 128.25f            /* canvas: past the painted thumb's last row (127.06-128.0), into black row 136 */

static int tc_near(float a, float b, float d) { return a - b < d && b - a < d; }

static void tc_fix(const UiBuf* b, const float* e, float ax, float bx, float ay, float by, int menu) {
    int k;
    g_tcLast = 0;
    if (!g_cfgThumbOnTop || !menu) return;
    if (b->caller == C_TILES && b->n == 6) { g_tcB = b->bucket; g_tcA3 = b->a3; g_tcTile = 1; return; }
    if (b->caller != C_SPRITE || b->mat != 0x4D || b->n != 6 || !g_tcTile || g_tcHave) return;
    for (k = 0; k < 6; k++)                                     /* the brush: one texel, u 250, v 1 */
        if (!tc_near(e[k*8+6] * 256.0f, 250.0f, 0.5f) || !tc_near(e[k*8+7] * 256.0f, 1.0f, 0.5f)) return;
    if (!tc_near(ax / g_sx, 574.167f, 0.5f) || !tc_near(bx / g_sx, 581.667f, 0.5f) ||
        !tc_near(ay / g_s, 114.375f, 0.5f) || !tc_near(by / g_s, 127.5f, 0.5f)) return;   /* only the cover in the scroll track */
    g_tcLast = 1;
}

static int tc_keep(float* e) {
    int k; float y1 = -1e30f;
    if (!g_tcLast) return 0;
    for (k = 0; k < 48; k++) ((DWORD*)g_tcV)[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
    for (k = 0; k < 6; k++) if (g_tcV[k*8+1] > y1) y1 = g_tcV[k*8+1];
    for (k = 0; k < 6; k++) if (g_tcV[k*8+1] > y1 - 0.01f) g_tcV[k*8+1] = TC_BOTTOM * g_s;   /* the bottom edge, half a texel lower */
    g_tcHave = 1; g_tcLast = 0;
    if (g_cfgLog && !g_tcLogged) { LOG("scroll thumb: the game's black cover drawn in the background's bucket %u, under the thumb (ScrollThumbOnTop=1)\r\n", (unsigned)g_tcB); g_tcLogged = 1; }
    wh_collapse(e);
    return 1;
}

static void tc_emit(void) {
    if (g_tcHave) ui_draw_quad(g_tcB, 0x4D, g_tcA3, g_tcV);
    g_tcHave = 0;
}
