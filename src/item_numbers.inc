/* item_numbers.inc - [Fixes] ItemNumbers (experimental, default on; user, 2026-12-16).
 *
 * The trade window writes each item's price above it and its count below it, the inventory a count in the slot's
 * corner. The game puts its 2D things at depth 1.526e-5 * d with d counting down from 9.9 (background, texts), its
 * 3D items at d = 3 and its tooltips from d = 2 (0x6B8144; vertex writes at 0x42B020 text, 0x48EA00 models), and
 * the depth test hides a text wherever an item reaches over it. At the game's own text size they hardly meet; at
 * 300 % an item hides part of its price and count (session 23612, SBM_23612_001).
 *
 * With the fix on, in menu frames only, a glyph that meets an item's rectangle on screen is moved to d = 2.5:
 * in front of the items, behind tooltips and the cursor. Place, size and texels stay. Glyphs that meet no item
 * keep their depth. The items' rectangles of the last frame count too, should a screen write its texts first.
 *
 * Self-contained so it can be removed: delete this file, its #include and the three in_ calls in ui_layout.inc,
 * and g_cfgItemNumbers (soulbringer_modern.c: declared, read, Stock; live_settings.inc, settings_table.inc;
 * tests/replay/harness.c). Plain C (shared with tests/replay/harness.c).
 */
#define IN_MAX 64
#define IN_Z   (1.526e-5f * 2.5f)
static float g_inBox[2][IN_MAX][4];    /* x0 y0 x1 y1 of every item, as drawn; [0] this frame, [1] the last */
static int   g_inN[2], g_inLogged;

static void in_item(float x0, float y0, float x1, float y1) {
    float* r;
    if (g_inN[0] >= IN_MAX) return;
    r = g_inBox[0][g_inN[0]++];
    r[0] = x0; r[1] = y0; r[2] = x1; r[3] = y1;
}

/* a text quad of a menu screen, as placed */
static void in_text(float* e) {
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
    int k, s, i;
    if (!g_cfgItemNumbers || !(e[2] > IN_Z)) return;
    for (k = 0; k < 6; k++) {
        float x = e[k*8], y = e[k*8+1];
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    for (s = 0; s < 2; s++) for (i = 0; i < g_inN[s]; i++) {
        const float* r = g_inBox[s][i];
        if (x0 >= r[2] || x1 <= r[0] || y0 >= r[3] || y1 <= r[1]) continue;
        for (k = 0; k < 6; k++) e[k*8+2] = IN_Z;
        if (!g_inLogged) { g_inLogged = 1; LOG("item numbers: text over an item drawn in front of it (ItemNumbers=1)\r\n"); }
        return;
    }
}

static void in_frame_end(void) {
    int i, k;
    for (i = 0; i < g_inN[0]; i++) for (k = 0; k < 4; k++) g_inBox[1][i][k] = g_inBox[0][i][k];
    g_inN[1] = g_inN[0]; g_inN[0] = 0;
}
