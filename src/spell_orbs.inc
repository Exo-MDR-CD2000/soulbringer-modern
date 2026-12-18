/* spell_orbs.inc - the spell book's selected orb drawn sharp; part of [Fixes] MenuHudOrbs (experimental, default on).
 *
 * The spell book (screen 007710A1) has two pictures of six 256 x 256 tiles: the blue one the game draws
 * as its background (top tiles slots 66/67/68 in session 16852) and the red one (60-65; it differs from
 * the blue one only inside the ten orbs' lenses). The selected orb of the band at the top is one sprite
 * (caller 4A9195, bucket 2, smoothed) from the red top-left tile, always its first orb, texels u 3..63,
 * v 0..60, placed at canvas x 2.5 + 53.333 i, 51.667 x 57.188 units: 61.8 x 60.8 texels of the picture.
 * So it is blurred, stretched and about one texel (3-4 px at 4K) right of the orb's own art, and its
 * smoothed bottom edge meets the sharp gold trim in a hard step (DEVLOG 2026-12-18, frame captures of
 * session 16852).
 *
 * With the fix on, in menu frames only:
 *  - so_fix (every quad, before it is placed): notes the background's three top tiles (bucket, draw
 *    argument, material); a one-quad sprite with that texture rectangle, at canvas y 0-57.2, from the
 *    material 6 below the top-left tile's is the selected orb;
 *  - so_keep (after placement): the top tiles' placed rectangles and texture rectangles are noted; the
 *    orb's placed rectangle is cut where it crosses a tile edge and each part is given the texture
 *    coordinates the blue tile has there, on the red tile (top-left tile + 0..2 of the red picture),
 *    so the red picture shows texel for texel where the blue one was; the game's sprite is collapsed;
 *  - so_emit (end of the flush): the parts drawn in the background tiles' bucket (unsmoothed).
 * Outside the lens the red picture equals the blue one, so only the lens changes colour.
 *
 * Self-contained so it can be removed: delete this file, its #include and the three so_ calls in
 * ui_layout.inc, and "spell orb" in tests/replay/replay.py. Plain C (shared with tests/replay/harness.c).
 */
#define SO_MAX 2
static float g_soV[SO_MAX][48];
static DWORD g_soM[SO_MAX];
static int   g_soN;
static DWORD g_soB, g_soA3;             /* the background's top tiles: bucket and draw argument */
static DWORD g_soTileMat[3];            /* ... their materials, by tile (left, middle, right) */
static float g_soTile[3][8];            /* ... placed: x0 x1 y0 y1 u0 u1 v0 v1 */
static int   g_soHave;                  /* bit t: tile t seen this flush (1-3 fix phase, 8-0x38 placed) */
static int   g_soNext;                  /* the quad just given to so_fix: 1-3 a top tile, 4 the selected orb */
static int   g_soLogged;

static void so_box(const float* e, float* r) {   /* x0 x1 y0 y1 u0 u1 v0 v1 of a quad */
    int k;
    r[0] = r[2] = r[4] = r[6] = 1e30f; r[1] = r[3] = r[5] = r[7] = -1e30f;
    for (k = 0; k < 6; k++) {
        float x = e[k*8], y = e[k*8+1], u = e[k*8+6], v = e[k*8+7];
        if (x < r[0]) r[0] = x; if (x > r[1]) r[1] = x; if (y < r[2]) r[2] = y; if (y > r[3]) r[3] = y;
        if (u < r[4]) r[4] = u; if (u > r[5]) r[5] = u; if (v < r[6]) r[6] = v; if (v > r[7]) r[7] = v;
    }
}

static void so_fix(const UiBuf* b, const float* e, float ax, float bx, float ay, float by, int menu) {
    float r[8];
    g_soNext = 0;
    if (!g_cfgMenuHudOrbs || !menu || b->n != 6) return;
    if (b->caller == C_TILES && ay / g_s > -1.0f && ay / g_s < 1.0f && by / g_s > 239.0f && by / g_s < 241.0f) {   /* a top background tile */
        float c0 = ax / g_sx; int t = c0 < 100.0f ? 0 : c0 < 320.0f ? 1 : 2;
        if (!(g_soHave & 7)) { g_soB = b->bucket; g_soA3 = b->a3; }
        g_soTileMat[t] = b->mat; g_soHave |= 1 << t; g_soNext = 1 + t;
        return;
    }
    if (b->caller != C_SPRITE || (g_soHave & 7) != 7 || g_soN) return;
    if (b->mat + 6 != g_soTileMat[0] || g_soTileMat[1] != g_soTileMat[0] + 1 || g_soTileMat[2] != g_soTileMat[0] + 2) return;
    if (!(ay / g_s > -0.5f && ay / g_s < 0.5f && by / g_s > 56.7f && by / g_s < 57.7f)) return;
    so_box(e, r);
    if (r[4] * 256.0f < 2.9f || r[4] * 256.0f > 3.1f || r[5] * 256.0f < 62.9f || r[5] * 256.0f > 63.1f ||
        r[6] * 256.0f > 0.1f || r[7] * 256.0f < 59.9f || r[7] * 256.0f > 60.1f) return;   /* u 3..63, v 0..60 */
    g_soNext = 4;
}

static int so_keep(float* e, const UiBuf* b) {
    float o[8]; int t, k;
    if (!g_soNext) return 0;
    if (g_soNext <= 3) { so_box(e, g_soTile[g_soNext - 1]); g_soHave |= 8 << (g_soNext - 1); g_soNext = 0; return 0; }
    g_soNext = 0;
    if ((g_soHave & 0x38) != 0x38) return 0;
    so_box(e, o);
    for (t = 0; t < 3 && g_soN < SO_MAX; t++) {
        const float* T = g_soTile[t];
        float x0 = o[0] > T[0] ? o[0] : T[0], x1 = o[1] < T[1] ? o[1] : T[1];
        float y0 = o[2] > T[2] ? o[2] : T[2], y1 = o[3] < T[3] ? o[3] : T[3];
        float* q = g_soV[g_soN];
        if (x1 - x0 < 0.01f || y1 - y0 < 0.01f || T[1] - T[0] < 1.0f || T[3] - T[2] < 1.0f) continue;
        for (k = 0; k < 48; k++) ((DWORD*)q)[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
        for (k = 0; k < 6; k++) {
            float x = e[k*8] < (o[0] + o[1]) * 0.5f ? x0 : x1, y = e[k*8+1] < (o[2] + o[3]) * 0.5f ? y0 : y1;
            q[k*8] = x; q[k*8+1] = y;
            q[k*8+6] = T[4] + (x - T[0]) / (T[1] - T[0]) * (T[5] - T[4]);   /* as the blue tile samples there */
            q[k*8+7] = T[6] + (y - T[2]) / (T[3] - T[2]) * (T[7] - T[6]);
        }
        g_soM[g_soN++] = b->mat + t;                /* the red picture's tile t */
    }
    if (!g_soN) return 0;
    if (g_cfgLog && !g_soLogged) { LOG("spell orb: the selected orb drawn from the red tiles %X-%X in the background's bucket %u, texel for texel (MenuHudOrbs=1)\r\n", (unsigned)b->mat, (unsigned)b->mat + 2, (unsigned)g_soB); g_soLogged = 1; }
    wh_collapse(e);
    return 1;
}

static void so_emit(void) {
    int i;
    for (i = 0; i < g_soN; i++) ui_draw_quad(g_soB, g_soM[i], g_soA3, g_soV[i]);
    g_soN = 0; g_soHave = 0; g_soNext = 0;
}
