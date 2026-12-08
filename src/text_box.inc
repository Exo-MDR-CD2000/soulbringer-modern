/* text_box.inc: [FontFixes] DescriptionSpacing (experimental, 2026-12-07; docs/DESCRIPTION_SPACING_PLAN.md).
 *
 * Item descriptions are drawn by a scrolling text box (draw 0x445D34, one line per 0x446380 or
 * 0x446C70). The game wraps its lines at the box's full width, (right - left) - margin
 * (line breakers 0x5DD7B4 and 0x5E6DF4), and the layout then moves each glyph by its own
 * centre with the pillarbox mapping (slope 0.75 at 16:9): letters and words crowd together.
 *
 *  1. Wrap: the DLL patches the two breakers to ask bx_wrap_width, which gives the width the
 *     box has on screen: slope x (right - left) - margin. The game makes more lines; the box
 *     scrolls by line, so its scroll range follows.
 *  2. Place: the DLL notes every box drawn in a frame (bx_note, at the per-line draw calls);
 *     in ui_flush every text quad inside a noted box is moved by the box's left edge,
 *     X = map(left) + (x - left), so the game's letter and word spacing is kept and each line
 *     ends inside the box on screen.
 *
 * Both halves use the same slope (bx_slope): the layout's x slope for menus, 1 when nothing is
 * mapped (layout off without a cap, 4:3 or narrower).
 *
 * Memory: BX_N noted rectangles (64 bytes) and a few counters.
 * Needs from the includer: g_cfgDescSpacing (int), g_uiOn, g_cfgLayout, ui_geom/g_W/g_H/g_s/g_sx/
 * g_capped/g_capL/g_capR, ui_map.
 * Removal: this file, its #include in ui_layout.inc, the bx_place call in ui_flush, the
 * bx_frame_end call, the DLL's patches (text_box_hook.inc) and g_cfgDescSpacing, the ini /
 * SETTINGS / README lines, the stock mapping and the replay test "description spacing".
 */
#define BX_N 4

static float g_bx[BX_N][4];        /* this frame's boxes: left, top, right, bottom (game screen px) */
static int   g_nbx;
static DWORD g_bxPlaced, g_bxWraps;

/* the x slope the layout gives menu text: 1 = nothing mapped */
static float bx_slope(void) {
    if (!g_cfgDescSpacing || !g_uiOn) return 1.0f;
    ui_geom();
    if (g_W * 3.0f <= g_H * 4.0f + 1.0f) return 1.0f;            /* 4:3 or narrower: the layout moves nothing */
    if (!g_cfgLayout) return g_capped ? (g_capR - g_capL) / g_W : 1.0f;
    return g_s / g_sx;
}

/* the width a breaker wraps at: the game's (box width - margin) made the box's width on screen */
static int bx_wrap_width(int L, int R, int margin, int game) {
    float s = bx_slope();
    int w;
    if (s >= 0.999f || R <= L) return game;
    w = (int)((float)(R - L) * s) - margin;
    if (w < 1) w = 1;
    if (w > game) w = game;
    g_bxWraps++;
    return w;
}

/* a box draws a line this frame */
static void bx_note(int L, int T, int R, int B) {
    int i;
    if (!g_cfgDescSpacing || R <= L || B <= T) return;
    for (i = 0; i < g_nbx; i++)
        if (g_bx[i][0] == (float)L && g_bx[i][1] == (float)T && g_bx[i][2] == (float)R && g_bx[i][3] == (float)B) return;
    if (g_nbx >= BX_N) return;
    g_bx[g_nbx][0] = (float)L; g_bx[g_nbx][1] = (float)T; g_bx[g_nbx][2] = (float)R; g_bx[g_nbx][3] = (float)B;
    g_nbx++;
}

static void bx_frame_end(void) { g_nbx = 0; }

/* ui_flush, a text quad (6 vertices at e, extent ax..bx, ay..by) that the layout maps with `how`:
   inside a noted box -> moved by the box's left edge; returns 1 if placed */
static int bx_place(float* e, float ax, float bx, float ay, float by, int how) {
    float cx = (ax + bx) * 0.5f, cy = (ay + by) * 0.5f;
    int i, k;
    if (!g_cfgDescSpacing || !how || !g_nbx) return 0;
    for (i = 0; i < g_nbx; i++) {
        const float* r = g_bx[i];
        if (cx >= r[0] - 1.0f && cx <= r[2] + 1.0f && cy >= r[1] - 1.0f && cy <= r[3] + 1.0f) {
            float d = ui_map(how, r[0]) - r[0];
            for (k = 0; k < 6; k++) e[k*8] += d;
            g_bxPlaced++;
            return 1;
        }
    }
    return 0;
}
