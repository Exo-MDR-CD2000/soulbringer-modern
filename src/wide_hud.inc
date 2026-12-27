/* wide_hud.inc - widescreen HUD ([Interface] Hud=extended: Hud=right with a native 16:9 bar; docs/WIDESCREEN_HUD_PLAN.md).
 *
 * With Hud=right the game's bottom bar (768 x 80 texels of tpage74, drawn as three 256-texel tiles,
 * 3.75 px per texel at 4K) ends 960 px from the left edge of a 16:9 screen. The wide bar is the user's
 * prototype (Prototype V4): 1024 texels, the compass and inventory at the left screen edge, the player
 * and enemy gauges lengthened to equal lengths, the centre orb at the screen centre, the right part
 * (portrait, big orb, the column's foot) where Hud=right already has it.
 *
 * The art is rebuilt from the player's own tpage74 / tpage77 with the copy runs of wide_hud_map.inc
 * (tools/widehud_map.py; no game pixels ship) into one texture of our own (WH_SLOT, 1024 x 1024
 * A8R8G8B8):
 *   rows   0- 79  the wide bar (rows 0-15 the orb tops, unused for drawing: the game's own orb-top
 *                 sprites stay; rows 16-79 the bar body = the game's three tiles)
 *   rows  96-127  the fill strips, laid out like tpage77 rows 0-31 (health 0-14, mana 17-31), 265
 *                 texels long instead of 148
 * In each gameplay flush (ui_flush, ui_layout.inc) the game's three bar tiles and its gauge-fill quads
 * are collapsed and drawn again from WH_SLOT: first the bar, then the fills, in one material buffer,
 * so the fills always land on the bar. Everything else the game draws over the bar (orb tops, compass,
 * the enemy's name, UI 3D models) is moved by the bar map (wh_o2n); HudMouse uses its inverse.
 *
 * Plain C (shared with tests/replay/harness.c). The DLL part (file reading, the texture slot) is in
 * wide_hud_dll.inc.
 */
#include "wide_hud_map.inc"

#define WH_SLOT    0xF3          /* renderer texture slot of the wide bar (0xF0 EAX notice, 0xF1/0xF2 DXT test) */
#define WH_SIDE    1024          /* texture side: square, power of two */
#define WH_BAR_TEX_ROW0  0       /* atlas row of the wide bar's row 0 */
#define WH_FILL_TEX_ROW0 96      /* atlas row of tpage77's row 0 (fill strips) */
#define WH_FILL_W  265           /* wide fill strip length (texels); tpage77's is 147 drawn (148 stored) */
#define WH_GAME_FILL_W 147.0f    /* texels of a full gauge fill as the game draws it (u 0 .. 147/256) */

static int g_whReady;            /* WH_SLOT holds the wide bar (DLL: built and uploaded; harness: "w 1") */

/* The HD extended bar ([Textures] Hud=1 with an HD pack, 2026-12-26; DLL part in wide_hud_hd.inc).
   g_whK = 1: WH_SLOT is the 1024 x 1024 atlas above. g_whK = 2, 4 or 8: WH_SLOT is a square of
   WH_HALF * g_whK texels (the renderer makes every surface square: a 4x copy of the 1024-wide atlas
   would be 4096 x 4096, 64 MB), the art g_whK times larger and laid out in halves:
     rows   0- 79  the bar's columns   0-511
     rows  80-159  the bar's columns 512-1023
     rows 160-191  the fill strips (tpage77 rows 0-31), 265 texels long
   (rows in the art's own texels; times g_whK in the texture). Drawing code keeps the 1024-wide atlas's
   texel coordinates and maps them with wh_uv; a bar quad that crosses column 512 is drawn as two. */
static int g_whK = 1;
static DWORD wh_argb(unsigned t);
#define WH_HALF        512       /* the HD layout's side in the art's texels */
#define WH_HD_FILL_ROW 160       /* the HD layout's row of the fill strips */
/* the atlas texel (col, row) -> texture coordinates; right = the bar's right half (columns >= 512) */
static void wh_uv(float col, float row, int right, float* u, float* v) {
    if (g_whK <= 1) { *u = col / WH_SIDE; *v = row / WH_SIDE; return; }
    if (row < WH_FILL_TEX_ROW0 - 0.5f) {
        if (right) { *u = (col - WH_HALF) / WH_HALF; *v = (row + 80.0f) / WH_HALF; }
        else       { *u = col / WH_HALF;             *v = row / WH_HALF; }
    } else { *u = col / WH_HALF; *v = (row - WH_FILL_TEX_ROW0 + WH_HD_FILL_ROW) / WH_HALF; }
}
/* where the art's bar texel (col 0-1023, row 0-79) / fill texel (col 0-264, tpage77 row 0-31) starts in
   the HD texture (k texels per art texel, side WH_HALF * k): the index of its top-left texture texel */
static unsigned wh_hd_bar_at(int col, int row, int k) {
    unsigned side = WH_HALF * (unsigned)k;
    return col < WH_HALF ? (unsigned)row * k * side + (unsigned)col * k : (unsigned)(row + 80) * k * side + (unsigned)(col - WH_HALF) * k;
}
static unsigned wh_hd_fill_at(int col, int row, int k) {
    unsigned side = WH_HALF * (unsigned)k;
    return (unsigned)(WH_HD_FILL_ROW + row) * k * side + (unsigned)col * k;
}
/* one k x k block of the HD texture from a k x k block of a source of sw texels a row (A1R5G5B5 or ARGB) */
static void wh_hd_block16(DWORD* dst, unsigned side, const unsigned short* src, unsigned sw, int k) {
    int y, x;
    for (y = 0; y < k; y++) for (x = 0; x < k; x++) dst[y * side + x] = wh_argb(src[y * sw + x]);
}
static void wh_hd_block32(DWORD* dst, unsigned side, const DWORD* src, unsigned sw, int k) {   /* alpha cut at half: the HUD is opaque or clear */
    int y, x;
    for (y = 0; y < k; y++) for (x = 0; x < k; x++) { DWORD p = src[y * sw + x]; dst[y * side + x] = (p >> 24) >= 128 ? (p | 0xFF000000u) : 0u; }
}

/* HD atlas (side WH_HALF*k, cleared) from HD copies of the game's pages (t74, t77: 256k x 256k A1R5G5B5,
   e.g. the HD pack's), with the copy runs of wh_build at k x k texels each (no checksums: any pack) */
static void wh_build_hd_pages(const unsigned short* t74, const unsigned short* t77, int k, DWORD* out) {
    static const int row0[3] = { 176, 80, 0 };
    unsigned side = WH_HALF * (unsigned)k, sw = 256u * (unsigned)k, i;
    int j;
    for (i = 0; i < side * side; i++) out[i] = 0;
    for (i = 0; i < WH_BAR_RUNS_N; i++) {
        const unsigned short* q = wh_bar_runs[i];
        for (j = 0; j < q[2]; j++) {
            int c = q[3] + j;
            wh_hd_block16(out + wh_hd_bar_at(q[1] + j, q[0], k), side, t74 + ((unsigned)(row0[c >> 8] + q[0]) * k) * sw + (unsigned)(c & 255) * k, sw, k);
        }
    }
    for (i = 0; i < WH_FILL_RUNS_N; i++) {
        const unsigned short* q = wh_fill_runs[i];
        if (q[0] == 15 || q[0] == 16) continue;
        for (j = 0; j < q[2]; j++)
            wh_hd_block16(out + wh_hd_fill_at(q[1] + j, q[0], k), side, t77 + ((unsigned)q[0] * k) * sw + (unsigned)(q[3] + j) * k, sw, k);
    }
}
/* HD atlas from a creator's HD art (2026-12-26, tools/hud_art.py): bar = 1024k x 80k ARGB, fills = 265k x 30k
   ARGB (health = tpage77 rows 0-14, then mana = rows 17-31) */
static void wh_build_hd_art(const DWORD* bar, const DWORD* fills, int k, DWORD* out) {
    unsigned side = WH_HALF * (unsigned)k, bw = 1024u * (unsigned)k, fw = (unsigned)WH_FILL_W * (unsigned)k, i;
    int r, c;
    for (i = 0; i < side * side; i++) out[i] = 0;
    for (r = 0; r < 80; r++) for (c = 0; c < 1024; c++)
        wh_hd_block32(out + wh_hd_bar_at(c, r, k), side, bar + (unsigned)r * k * bw + (unsigned)c * k, bw, k);
    for (r = 0; r < 30; r++) for (c = 0; c < WH_FILL_W; c++)
        wh_hd_block32(out + wh_hd_fill_at(c, r < 15 ? r : r + 2, k), side, fills + (unsigned)r * k * fw + (unsigned)c * k, fw, k);
}

/* Bar map: original bar texel (0..768, Hud=right) -> wide bar texel (0..1024). Knots (tools: the
   prototype's copy runs and its fill strips): left part (compass, inventory) unchanged 0-173; left
   joint 173-195 -> 173-206 (longer pipe); player fill 195-342 -> 206-471 (147 -> 265); the centre orb
   moves by +128 (its centre 384 -> 512 = the screen centre); enemy fill 426-573 -> 553-818; right joint
   573-594 -> 818-850; the right part +256 (unchanged on screen). */
#define WH_NK 8
static const float wh_ko[WH_NK] = { 0.0f, 173.0f, 195.0f, 342.0f, 426.0f, 573.0f, 594.0f, 768.0f };
static const float wh_kn[WH_NK] = { 0.0f, 173.0f, 206.0f, 471.0f, 553.0f, 818.0f, 850.0f, 1024.0f };

static float wh_pl(const float* a, const float* b, float x) {   /* piecewise linear a -> b, slope 1 outside */
    int i;
    if (x <= a[0]) return b[0] + (x - a[0]);
    for (i = 1; i < WH_NK; i++) if (x <= a[i]) return b[i - 1] + (x - a[i - 1]) * (b[i] - b[i - 1]) / (a[i] - a[i - 1]);
    return b[WH_NK - 1] + (x - a[WH_NK - 1]);
}
static float wh_o2n(float o) { return wh_pl(wh_ko, wh_kn, o); }
static float wh_n2o(float n) { return wh_pl(wh_kn, wh_ko, n); }

/* A1R5G5B5 -> A8R8G8B8 (5-bit colours spread over 8 bits, as the renderer converts them) */
static DWORD wh_argb(unsigned t) {
    DWORD r = (t >> 10) & 31, g = (t >> 5) & 31, b = t & 31;
    r = (r << 3) | (r >> 2); g = (g << 3) | (g >> 2); b = (b << 3) | (b >> 2);
    return ((t & 0x8000) ? 0xFF000000u : 0u) | (r << 16) | (g << 8) | b;
}
static DWORD wh_fnv_step(DWORD h, unsigned t) { h = (h ^ (t & 0xFF)) * 16777619u; return (h ^ (t >> 8)) * 16777619u; }
static DWORD wh_fnv_page(const unsigned short* p, int n) { DWORD h = 2166136261u; int i; for (i = 0; i < n; i++) h = wh_fnv_step(h, p[i]); return h; }

/* the original bar's texel (row r 0-79, column c 0-767) in tpage74 */
static unsigned wh_t74(const unsigned short* t74, int r, int c) {
    static const int row0[3] = { 176, 80, 0 };
    return t74[(row0[c >> 8] + r) * 256 + (c & 255)];
}

/* Build the atlas (WH_SIDE x WH_SIDE A8R8G8B8, cleared to transparent) from the player's pages.
   Returns 0 = ok, 1 = the rebuilt bar does not match the prototype, 2 = the fill strips do not
   (another version of the game's pages); *barF / *fillF get the checksums of what was built. */
static int wh_build(const unsigned short* t74, const unsigned short* t77, DWORD* atlas, DWORD* barF, DWORD* fillF) {
    static unsigned short row[WH_SIDE];
    DWORD hb = 2166136261u, hf = 2166136261u;
    int i, r, k;
    for (i = 0; i < WH_SIDE * WH_SIDE; i++) atlas[i] = 0;
    for (r = 0; r < 80; r++) {
        for (k = 0; k < 1024; k++) row[k] = 0;
        for (i = 0; i < WH_BAR_RUNS_N; i++) {
            const unsigned short* q = wh_bar_runs[i];
            if (q[0] != r) continue;
            for (k = 0; k < q[2]; k++) row[q[1] + k] = (unsigned short)wh_t74(t74, r, q[3] + k);
        }
        for (k = 0; k < 1024; k++) { hb = wh_fnv_step(hb, row[k]); atlas[(WH_BAR_TEX_ROW0 + r) * WH_SIDE + k] = wh_argb(row[k]); }
    }
    for (r = 0; r < 32; r++) {
        if (r == 15 || r == 16) continue;
        for (k = 0; k < WH_FILL_W; k++) row[k] = 0;
        for (i = 0; i < WH_FILL_RUNS_N; i++) {
            const unsigned short* q = wh_fill_runs[i];
            if (q[0] != r) continue;
            for (k = 0; k < q[2]; k++) row[q[1] + k] = t77[r * 256 + q[3] + k];
        }
        for (k = 0; k < WH_FILL_W; k++) { hf = wh_fnv_step(hf, row[k]); atlas[(WH_FILL_TEX_ROW0 + r) * WH_SIDE + k] = wh_argb(row[k]); }
    }
    *barF = hb; *fillF = hf;
    return hb != WH_BAR_FNV ? 1 : hf != WH_FILL_FNV ? 2 : 0;
}

/* Build the atlas from the shipped art (SoulbringerModern\hud\, user 2026-12-06): the prototype's own
   pages, laid out as its hud_b16_tool.py writes them: tpage_wide_A holds the bar's first three
   quarters at page rows 176 / 80 / 0, tpage_wide_B the last quarter at row 0; tpage77_wide holds the
   fill strips, the first 256 texels of fill row r in row r and the last 9 in row 34 + r (health) or
   51 + r - 17 (mana). Any content is taken (the art may be retouched); *barF / *fillF get the
   checksums, which equal WH_BAR_FNV / WH_FILL_FNV for the art as shipped. */
static void wh_build_art(const unsigned short* pa, const unsigned short* pb, const unsigned short* p77,
                         DWORD* atlas, DWORD* barF, DWORD* fillF) {
    static const int row0[4] = { 176, 80, 0, 0 };
    DWORD hb = 2166136261u, hf = 2166136261u;
    int i, r, k;
    for (i = 0; i < WH_SIDE * WH_SIDE; i++) atlas[i] = 0;
    for (r = 0; r < 80; r++)
        for (k = 0; k < 1024; k++) {
            int q = k >> 8;
            unsigned t = (q < 3 ? pa : pb)[(row0[q] + r) * 256 + (k & 255)];
            hb = wh_fnv_step(hb, t);
            atlas[(WH_BAR_TEX_ROW0 + r) * WH_SIDE + k] = wh_argb(t);
        }
    for (r = 0; r < 32; r++) {
        int tail = r < 15 ? 34 + r : 51 + (r - 17);
        if (r == 15 || r == 16) continue;
        for (k = 0; k < WH_FILL_W; k++) {
            unsigned t = k < 256 ? p77[r * 256 + k] : p77[tail * 256 + k - 256];
            hf = wh_fnv_step(hf, t);
            atlas[(WH_FILL_TEX_ROW0 + r) * WH_SIDE + k] = wh_argb(t);
        }
    }
    *barF = hb; *fillF = hf;
}
