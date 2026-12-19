/* spell_orbs.inc - the spell book's selected orb drawn sharp; part of [Fixes] MenuHudOrbs (experimental, default on).
 *
 * The spell book (screen 007710A1) has two pictures of six 256 x 256 tiles: the blue one the game draws
 * as its background (top tiles slots 66/67/68 in session 16852) and the red one (60-65; it differs from
 * the blue one inside the ten orbs' lenses and in the list's slots' inner lines and lamps). The selected orb of the band at the top is one sprite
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
 * The combo's name box (2026-12-18): the background's middle tile already holds it, sharp, at texels
 * 13-129 x 80-99 (the red picture's is the same), but every frame the game also draws a copy of it
 * as a sprite from that tile (u 12..137, v 80..99) squeezed into canvas x 224-320, y 74.9-93.6: 125
 * texels in 114.75, smoothed, its right end about 8 canvas units short of the real one (a second
 * right edge). While the name is being edited (screen DF7A3F9F, session 21760) the copy comes from the
 * red middle tile instead (61; the same art there). so_fix recognises it (either middle tile's
 * material, that rectangle and place) and so_keep collapses it, so the background's own box shows; its dark inside
 * (texels 19-122) is handed to text_spacing.inc, which centres the name in it (g_tsBox*; user: "properly center the
 * text").
 *
 * The combo's filled move slots (2026-12-18): each is one sprite (caller 4A9195, bucket 2, smoothed) from the red
 * middle tile (61), always its first slot (u 13..127, v 107..126), at canvas x 224-320, 18.667 high, at y 100.222,
 * 120, 139.556 (session 16872): about 1:1 across but 4.4 % taller and 0.5-0.7 texel above the slot it covers, and all
 * reuse slot 1's rows. Both pictures hold a slot every 21 texels from row 107 (the red one differs only in its inner
 * lines, rows 110-111 and 125, dimmer: the filled look). so_fix recognises the sprite (either middle tile's material,
 * that rectangle, that place across, 18.667 high), so_keep takes the slot of the background nearest the sprite's
 * top (row 107 + 21 k through the middle tile's placed mapping), draws the sprite's own tile's rows 107+21k..126+21k
 * there texel for texel (so_emit, the background's bucket) and collapses the sprite. A slot past the tile's bottom
 * is left as the game drew it.
 *
 * The 16:9 spell book (wide_menus.inc, 2026-12-19) draws the list and its title box 128 texels right; the move slots
 * follow it (wm_page_dx), the name follows its box in text_spacing.inc (g_tsBox* stay the game's places); the orb band
 * does not move.
 *
 * Self-contained so it can be removed: delete this file, its #include and the three so_ calls in
 * ui_layout.inc, g_tsBox*, ts_in_box and its uses in text_spacing.inc (ts_fit, ts_dx), and "spell orb" (also the
 * move slots) and "name box centring" in tests/replay/replay.py. Plain C (shared with tests/replay/harness.c).
 */
#define SO_MAX 9                        /* the orb (up to 2 parts) and up to 7 move slots */
static float g_soV[SO_MAX][48];
static DWORD g_soM[SO_MAX];
static int   g_soN;
static DWORD g_soB, g_soA3;             /* the background's top tiles: bucket and draw argument */
static DWORD g_soTileMat[3];            /* ... their materials, by tile (left, middle, right) */
static float g_soTile[3][8];            /* ... placed: x0 x1 y0 y1 u0 u1 v0 v1 */
static int   g_soHave;                  /* bit t: tile t seen this flush (1-3 fix phase, 8-0x38 placed) */
static int   g_soNext;                  /* the quad just given to so_fix: 1-3 a top tile, 4 the selected orb, 5 the name box's copy, 6 a filled move slot */
static int   g_soOrb;                   /* the selected orb handled this flush */
static int   g_soLogged, g_soBoxLogged, g_soSlotLogged;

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
    if (b->caller != C_SPRITE || (g_soHave & 7) != 7) return;
    if (g_soTileMat[1] != g_soTileMat[0] + 1 || g_soTileMat[2] != g_soTileMat[0] + 2) return;
    if (b->mat == g_soTileMat[1] || b->mat + 6 == g_soTileMat[1]) {   /* the name box's copy? (blue middle tile; the red one while it is being edited) */
        float c0 = ax / g_sx, c1 = bx / g_sx, h = (by - ay) / g_s;
        if (c0 > 223.5f && c0 < 224.5f && c1 > 319.5f && c1 < 320.5f && h > 18.4f && h < 18.9f && ay / g_s > 95.0f && ay / g_s < 240.0f) {   /* a filled move slot? */
            so_box(e, r);
            if (r[4] * 256.0f > 12.9f && r[4] * 256.0f < 13.1f && r[5] * 256.0f > 126.9f && r[5] * 256.0f < 127.1f &&
                r[6] * 256.0f > 106.9f && r[6] * 256.0f < 107.1f && r[7] * 256.0f > 125.9f && r[7] * 256.0f < 126.1f) g_soNext = 6;   /* u 13..127, v 107..126 */
            return;
        }
        if (c0 < 223.5f || c0 > 224.5f || c1 < 319.5f || c1 > 320.5f || ay / g_s < 74.4f || ay / g_s > 75.4f || by / g_s < 93.1f || by / g_s > 94.1f) return;
        so_box(e, r);
        if (r[4] * 256.0f < 11.9f || r[4] * 256.0f > 12.1f || r[5] * 256.0f < 136.9f || r[5] * 256.0f > 137.1f ||
            r[6] * 256.0f < 79.9f || r[6] * 256.0f > 80.1f || r[7] * 256.0f < 98.9f || r[7] * 256.0f > 99.1f) return;   /* u 12..137, v 80..99 */
        g_soNext = 5;
        return;
    }
    if (g_soOrb || b->mat + 6 != g_soTileMat[0]) return;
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
    if (g_soNext == 5) {                        /* the background's own box shows instead */
        g_soNext = 0;
        if (g_soHave & 0x10) {                  /* its dark inside, texels 19-122 of the middle tile, on screen: a name in it is
                                                   centred on it (text_spacing.inc) */
            const float* T = g_soTile[1];
            if (T[5] - T[4] > 0.0001f) {
                g_tsBoxL = T[0] + (19.0f / 256.0f - T[4]) / (T[5] - T[4]) * (T[1] - T[0]);
                g_tsBoxR = T[0] + (123.0f / 256.0f - T[4]) / (T[5] - T[4]) * (T[1] - T[0]);
                g_tsBoxOn = 1;
            }
        }
        if (g_cfgLog && !g_soBoxLogged) { LOG("spell orb: the name box's smoothed, squeezed copy taken out; the background's own box shows (MenuHudOrbs=1)\r\n"); g_soBoxLogged = 1; }
        wh_collapse(e);
        return 1;
    }
    if (g_soNext == 6) {                        /* a filled move slot: the background's slot under it, from the sprite's tile */
        const float* T = g_soTile[1];
        float vt, xa, xb, ya, yb, uv[4]; int s;
        g_soNext = 0;
        if (!(g_soHave & 0x10) || g_soN >= SO_MAX || T[1] - T[0] < 1.0f || T[3] - T[2] < 1.0f || T[5] - T[4] < 0.0001f || T[7] - T[6] < 0.0001f) return 0;
        so_box(e, o);
        vt = (T[6] + (o[2] - T[2]) / (T[3] - T[2]) * (T[7] - T[6])) * 256.0f;   /* the sprite's top, in the tile's rows */
        vt = (vt - 107.0f) / 21.0f + 0.5f;     /* the nearest slot */
        s = vt < 0.0f ? 0 : (int)vt;
        uv[0] = 13.0f / 256.0f; uv[1] = 127.0f / 256.0f; uv[2] = (107.0f + 21.0f * s) / 256.0f; uv[3] = (126.0f + 21.0f * s) / 256.0f;
        if (uv[3] > T[7] + 0.00001f) return 0;
        xa = T[0] + (uv[0] - T[4]) / (T[5] - T[4]) * (T[1] - T[0]); xb = T[0] + (uv[1] - T[4]) / (T[5] - T[4]) * (T[1] - T[0]);
        ya = T[2] + (uv[2] - T[6]) / (T[7] - T[6]) * (T[3] - T[2]); yb = T[2] + (uv[3] - T[6]) / (T[7] - T[6]) * (T[3] - T[2]);
        {   float d = wm_page_dx((xa + xb) * 0.5f, (ya + yb) * 0.5f);   /* the 16:9 spell book (wide_menus.inc): with the list, 128 texels right */
            xa += d; xb += d; }
        {
            float* q = g_soV[g_soN];
            for (k = 0; k < 48; k++) ((DWORD*)q)[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
            for (k = 0; k < 6; k++) {
                int r = e[k*8] >= (o[0] + o[1]) * 0.5f, d = e[k*8+1] >= (o[2] + o[3]) * 0.5f;
                q[k*8] = r ? xb : xa; q[k*8+1] = d ? yb : ya; q[k*8+6] = uv[r]; q[k*8+7] = uv[2 + d];
            }
            g_soM[g_soN++] = b->mat;
        }
        if (g_cfgLog && !g_soSlotLogged) { LOG("spell orb: a filled move slot drawn from tile %X's own slot rows in the background's bucket %u, texel for texel (MenuHudOrbs=1)\r\n", (unsigned)b->mat, (unsigned)g_soB); g_soSlotLogged = 1; }
        wh_collapse(e);
        return 1;
    }
    g_soNext = 0;
    if ((g_soHave & 0x38) != 0x38) return 0;
    g_soOrb = 1;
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
    g_soN = 0; g_soHave = 0; g_soNext = 0; g_soOrb = 0; g_tsBoxOn = 0;
}
