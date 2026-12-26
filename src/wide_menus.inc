/* wide_menus.inc - [Interface] WideMenus (experimental): full-screen menus in 16:9 (docs/WIDESCREEN_MENUS_PLAN.md).
 *
 * The game's menu pictures are 4:3 (six 256 x 256 tiles, 768 x 512 texels with [Fixes] MenuTexels=1) and
 * [Interface] Layout=1 shows them between black bars. Here the space beside the picture is filled with two
 * strips of 128 texels each from a texture of our own (WM_SLOT), and patches cover what the picture shows
 * only because it ended there. Nothing of the game's moves: buttons, texts and click areas stay.
 *
 * Built so far (wm_screen): the main menu (the strips, and two patches over the old ends of the handle bar) and
 * the options screen (strips only; from the main menu and in the game), the load/save list (its gold frame moves
 * out to the screen's edges: the strips hold the frame's sides, two patches cover the old ones), the loading
 * screen (strips, and thin patches over a bright line down the picture's first and last columns), the inventory
 * (strips, and the extended HUD bar of wide_hud.inc over the picture's own 4:3 bar), the character screen (the same;
 * ncof is the background, ncon holds its -/+ button sprites; both are recognised, they differ only inside), the item
 * description (the same, and the rings at its lower right, which the game painted lighter than the left ones), the
 * trade screen (the same), the quest journal (the same bar; its page's frame, the box the text is written in, is
 * wider) and the spell book (the same bar; its middle and panel moved 128 texels right): see "screens drawn in pieces" below.
 *
 * Every menu uses the same texture slots (0x66-0x6B), so a screen is recognised by the picture the game
 * uploads into them (wm_upload: checksum of the top left tile), not by its tiles' places. The one texture holds one
 * screen's art at a time (g_wmArt); the DLL part rewrites it as the game uploads another screen.
 *
 * Two things the 4:3 layout does to every menu are undone while such a screen shows (user, session 15512):
 *   - the game fades out with one black quad over the whole screen (C_FADE, "Quit the game?" Yes). Squeezed
 *     to 4:3 like the rest of a menu it left the strips lit: it keeps the whole screen (wm_fade);
 *   - the game's cursor runs over the 4:3 picture only. The real mouse is kept here (wm_mouse) and may go
 *     into the strips; the game's cursor then waits at its screen edge, and the sprite is drawn at the real
 *     place (wm_cursor). Over the picture the game gets the point that is drawn there, as before.
 *
 * Drawn after the six tiles, in their bucket, so the game's texts, dialogs and cursor stay on top. A screen
 * wider than 16:9 (or than MaxAspect allows) keeps black beyond the strips; on a narrower one (16:10) the
 * strips are cut at the screen's edge, and a screen with a frame stays 4:3 (its sides would be cut off). Without the art, with MenuTexels=0, Layout=0 or Stock=1: 4:3 as before.
 *
 * Plain C, shared with tests/replay/harness.c; the DLL part (files, texture slot) is wide_menus_dll.inc.
 */
#define WM_SLOT     0xF4
#define WM_SIDE     512           /* texture: 512 x 512 A1R5G5B5; the strips' pages in columns 0-255, patches from column 256 */
#define WM_STRIP    128           /* a strip's width: left = texture columns 0-127, right = 128-255; rows = the picture's */
#define WM_TILE0    0x66
#define WM_TILES    6

typedef struct { short u, v, w, h, x, y; } WmPatch;      /* texture texel u,v, size, picture texel x,y */
static const WmPatch wm_main_patch[] = { { 256, 0, 32, 45, 0, 234 }, { 288, 0, 32, 45, 736, 234 } };   /* the handle bar's old ends */
static const WmPatch wm_ls_patch[]   = { { 256, 0, 90, 512, 0, 0 }, { 346, 0, 90, 512, 678, 0 } };       /* the old frame's sides */
static const WmPatch wm_load_patch[] = { { 256, 0, 4, 150, 0, 106 }, { 260, 0, 4, 150, 764, 106 }, { 264, 0, 4, 136, 0, 256 }, { 268, 0, 4, 136, 764, 256 } };   /* the bright edge columns, upper and lower half */

static const WmPatch wm_inv_patch[]  = { { 256, 0, 256, 80, 0, 432 }, { 256, 80, 256, 80, 256, 432 }, { 256, 160, 256, 80, 512, 432 },   /* the extended bar between the strips */
    { 256, 240, 74, 5, 27, 427 }, { 330, 240, 74, 5, 667, 427 },                   /* the old bar's two bumps above it */
    { 404, 240, 6, 11, 0, 243 }, { 410, 240, 6, 10, 0, 254 } };                    /* the fifth left dash's end */
static const WmPatch wm_char_patch[] = { { 256, 0, 256, 80, 0, 432 }, { 256, 80, 256, 80, 256, 432 }, { 256, 160, 256, 80, 512, 432 },   /* the extended bar */
    { 256, 240, 210, 7, 0, 425 }, { 256, 248, 210, 7, 558, 425 },                  /* the trim above the old bar's two bumps */
    { 128, 0, 1, 432, 0, 0 }, { 128, 0, 1, 432, 767, 0 } };                        /* the dim edge columns: the right strip's first column (the picture is mirrored) */
static const WmPatch wm_item_patch[] = { { 256, 0, 256, 80, 0, 432 }, { 256, 80, 256, 80, 256, 432 }, { 256, 160, 256, 80, 512, 432 },   /* the extended bar */
    { 256, 240, 74, 5, 27, 427 },                                                  /* the old bar's left bump above it */
    { 256, 328, 180, 96, 588, 336 }, { 256, 424, 53, 80, 715, 256 }, { 440, 328, 53, 138, 715, 118 } };   /* the lower right rings, matched to the left; under the fills' rows */
static const WmPatch wm_trade_patch[] = { { 256, 0, 256, 80, 0, 432 }, { 256, 80, 256, 80, 256, 432 }, { 256, 160, 256, 80, 512, 432 },   /* the extended bar */
    { 256, 240, 70, 3, 31, 429 }, { 326, 240, 1, 8, 0, 199 },                      /* the old bar's left bump above it; a smudge on the ring */
    { 256, 328, 22, 140, 58, 80 }, { 278, 328, 22, 140, 58, 220 }, { 300, 328, 22, 140, 302, 80 }, { 322, 328, 22, 140, 302, 220 } };   /* two hard-edged bright bands of the game's background, levelled */

/* Our screens, numbered from 1 (0 = not one of ours). fnv: the 256 x 256 words of the top left tile; no other .b16 in
   data has the same picture, except where noted. fnv2: a second picture of the same screen (0 = none). page: the art, dist/menus (files and places in the texture).
   frame: 1 = only with both strips whole; WM_BAR = that too, and its picture holds the extended HUD bar (wm_bar). */
#define WM_PAGES    5
typedef struct { const char* name; DWORD fnv; const WmPatch* patch; int patches, frame; struct { const char* file; short x, y; } page[WM_PAGES]; DWORD fnv2; } WmScreen;
#define WM_MAIN     1
#define WM_OPTIONS  2
#define WM_LOADSAVE 3
#define WM_LOADING  4
#define WM_INVENTORY 5
#define WM_CHARACTER 6
#define WM_ITEM      7
#define WM_TRADE     8
#define WM_JOURNAL   9
#define WM_SPELL    10
#define WM_SCREENS  10
#define WM_BAR      2
#define WM_FILLS "..\\hud\\tpage77_wide.b16"   /* the extended bar's gauge fills (wide_hud.inc), behind it in the texture */
#define WM_FILL_ROWS 72       /* ... in its first 66 rows: only these are taken, so a page before it in the list keeps the rest */
static const WmScreen wm_screen[WM_SCREENS + 1] = {
    { 0, 0, 0, 0, 0, { { 0, 0, 0 } } },
    { "main menu", 0xD465D2B9u, wm_main_patch, 2, 0, { { "fe_wide_top.b16", 0, 0 }, { "fe_wide_bottom.b16", 0, 256 }, { "fe_wide_rod.b16", 256, 0 } } },   /* fetlu */
    { "options", 0x6770F9D2u, 0, 0, 0, { { "opt_wide_top.b16", 0, 0 }, { "opt_wide_bottom.b16", 0, 256 } } },   /* opttlu = opttld: both states have the same edges */
    { "load/save list", 0x49D5F26Fu, wm_ls_patch, 2, 1, { { "ls_wide_top.b16", 0, 0 }, { "ls_wide_bottom.b16", 0, 256 }, { "ls_patch_top.b16", 256, 0 }, { "ls_patch_bottom.b16", 256, 256 } } },   /* lstlu = lstld */
    { "loading screen", 0x06D78253u, wm_load_patch, 4, 0, { { "load_wide_top.b16", 0, 0 }, { "load_wide_bottom.b16", 0, 256 }, { "load_wide_edge.b16", 256, 0 } } },   /* load1 */
    { "inventory", 0xC6742A76u, wm_inv_patch, 7, WM_BAR, { { "inv_wide_top.b16", 0, 0 }, { "inv_wide_bottom.b16", 0, 256 }, { "inv_wide_bar.b16", 256, 0 }, { WM_FILLS, 256, 256 } } },   /* invtlu */
    { "character screen", 0xA66A7744u, wm_char_patch, 7, WM_BAR, { { "char_wide_top.b16", 0, 0 }, { "char_wide_bottom.b16", 0, 256 }, { "char_wide_bar.b16", 256, 0 }, { WM_FILLS, 256, 256 } }, 0xD14C8D94u },   /* ncontl, ncoftl */
    { "item description", 0x86EEF331u, wm_item_patch, 7, WM_BAR, { { "item_wide_top.b16", 0, 0 }, { "item_wide_bottom.b16", 0, 256 }, { "item_wide_bar.b16", 256, 0 }, { "item_wide_rings.b16", 256, 256 }, { WM_FILLS, 256, 256 } } },   /* exatlu = exatld */
    { "trade", 0x8F83FA7Fu, wm_trade_patch, 9, WM_BAR, { { "trade_wide_top.b16", 0, 0 }, { "trade_wide_bottom.b16", 0, 256 }, { "trade_wide_bar.b16", 256, 0 }, { "trade_wide_bands.b16", 256, 256 }, { WM_FILLS, 256, 256 } } },   /* trdtlu = trdtld */
    { "quest journal", 0x281A8896u, 0, 0, WM_BAR, { { "qst_wide_top.b16", 0, 0 }, { "qst_wide_bottom.b16", 0, 256 }, { "qst_wide_bar.b16", 256, 0 }, { WM_FILLS, 256, 256 } }, 0xA0ECD061u },   /* qsttlu, qsttld: no strips, see wm_pieces_emit */
    { "spell book", 0xA7F8E798u, 0, 0, WM_BAR, { { "mac_wide_top.b16", 0, 0 }, { "mac_wide_bottom.b16", 0, 256 }, { "mac_wide_bar.b16", 256, 0 }, { WM_FILLS, 256, 256 } }, 0x9B26BA6Au },   /* mactlu (the background), mactld (normally the red parts' source, 60-65): drawn in pieces */
};

static int   g_wmReady;           /* the texture can be drawn (DLL) */
static int   g_wmArt;             /* the screen whose art it holds (DLL) */
static int   g_wmScreen[WM_TILES];/* per slot 0x66-0x6B: the screen whose top left tile it holds */
static int   g_wmWant;            /* a screen of ours was drawn while the texture held another one's art: for the DLL to write */
static int   g_wmSeen;            /* tiles of one of our screens drawn so far in this pass */
static float g_wmV[48];           /* the top left tile as placed: rhw, colour for our quads */
static float g_wmL, g_wmT, g_wmY, g_wmTY;   /* the picture's left edge, texel width, top, texel height (px) */
static DWORD g_wmB, g_wmA3;
static int   g_wmLogged;          /* bit per screen */
static DWORD g_wmTileMat[WM_TILES];          /* the slot of each tile drawn in this pass ... */
static float g_wmTileX[WM_TILES], g_wmTileY[WM_TILES];   /* ... and its top left corner (px) */
static float* g_wmTileE[WM_TILES];             /* ... and its vertices (a screen drawn in pieces hides them) */
static int   g_wmDrawn, g_wmOn;   /* one of our screens drawn in this frame; in the last one */

/* the game uploads a 256 x 256 16-bit picture into a menu tile slot */
static void wm_upload(unsigned slot, const unsigned short* px) {
    DWORD h; int i, s = 0;
    if (slot < WM_TILE0 || slot >= WM_TILE0 + WM_TILES) return;
    h = px ? wh_fnv_page(px, 65536) : 0;
    for (i = 1; px && i <= WM_SCREENS; i++) if (h == wm_screen[i].fnv || (wm_screen[i].fnv2 && h == wm_screen[i].fnv2)) s = i;
    g_wmScreen[slot - WM_TILE0] = s;
}

/* a menu frame's quad after ui_place: the background tiles are counted, the first one remembered */
static void wm_note(const UiBuf* b, const float* e) {
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
    int k;
    if (b->caller != C_TILES || b->n != 6 || b->mat < WM_TILE0 || b->mat >= WM_TILE0 + WM_TILES) return;
    if (g_wmSeen) {
        if (g_wmSeen < WM_TILES) {                 /* where each tile is (the quest journal draws them again in pieces) */
            float tx = 1e30f, ty = 1e30f;
            for (k = 0; k < 6; k++) { if (e[k*8] < tx) tx = e[k*8]; if (e[k*8+1] < ty) ty = e[k*8+1]; }
            g_wmTileMat[g_wmSeen] = b->mat; g_wmTileX[g_wmSeen] = tx; g_wmTileY[g_wmSeen] = ty; g_wmTileE[g_wmSeen] = (float*)e;
        }
        g_wmSeen++; return;
    }
    if (!g_cfgWideMenus || !g_wmReady || !g_cfgMenuTexels || !g_cfgLayout || !g_wmScreen[b->mat - WM_TILE0]) return;
    if (g_W * 3.0f <= g_H * 4.0f + 1.0f) return;   /* a 4:3 screen: the game's own menu (the flush also runs at 4:3 since 2026-12-25) */
    if (g_wmScreen[b->mat - WM_TILE0] != g_wmArt) { g_wmWant = g_wmScreen[b->mat - WM_TILE0]; return; }   /* normally written at its upload */
    for (k = 0; k < 6; k++) {
        float x = e[k*8], y = e[k*8+1];
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    if (y0 > 1.0f || x1 - x0 < 1.0f || y1 - y0 < 1.0f) return;
    if (wm_screen[g_wmArt].frame && (x0 - g_capL) * 256.0f / (x1 - x0) < WM_STRIP - 0.5f) return;   /* narrower than 16:9 */
    for (k = 0; k < 48; k++) ((DWORD*)g_wmV)[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
    g_wmL = x0; g_wmT = (x1 - x0) / 256.0f; g_wmY = y0; g_wmTY = (y1 - y0) / 256.0f;
    g_wmB = b->bucket; g_wmA3 = b->a3; g_wmSeen = 1;
    g_wmTileMat[0] = b->mat; g_wmTileX[0] = x0; g_wmTileY[0] = y0; g_wmTileE[0] = (float*)e;
}

/* Our quads sample this far (texels) inside their texels. A pixel centre exactly on a quad's left edge (x 480 and
   3360 at 4K) is also exactly on a texel border, and the rounding took the texel before it: another part of our
   texture, a thin dark line down both old 4:3 edges (user, session 2920). Too small to change any other pixel. */
#define WM_NUDGE (1.0f / 32.0f)
/* picture texels x0..x1, y0..y1 from texture texel u,v on (of texture slot, side texels wide); cut at the visible area's sides */
static void wm_quad_of(float x0, float x1, float y0, float y1, float u, float v, DWORD slot, float side) {
    float v6[48], q0 = g_wmV[0], q1 = q0, r0 = g_wmV[1], r1 = r0, xm, ym, lo = (g_capL - g_wmL) / g_wmT, hi = (g_capR - g_wmL) / g_wmT;
    int k;
    u -= x0;
    if (x0 < lo) x0 = lo;
    if (x1 > hi) x1 = hi;
    if (x1 - x0 < 0.01f) return;
    for (k = 1; k < 6; k++) {
        if (g_wmV[k*8] < q0) q0 = g_wmV[k*8]; if (g_wmV[k*8] > q1) q1 = g_wmV[k*8];
        if (g_wmV[k*8+1] < r0) r0 = g_wmV[k*8+1]; if (g_wmV[k*8+1] > r1) r1 = g_wmV[k*8+1];
    }
    xm = (q0 + q1) * 0.5f; ym = (r0 + r1) * 0.5f;
    for (k = 0; k < 48; k++) ((DWORD*)v6)[k] = ((const DWORD*)g_wmV)[k];
    for (k = 0; k < 6; k++) {
        float x = g_wmV[k*8] > xm ? x1 : x0, y = g_wmV[k*8+1] > ym ? y1 : y0;
        v6[k*8]   = g_wmL + x * g_wmT;
        v6[k*8+1] = g_wmY + y * g_wmTY;
        v6[k*8+6] = (u + x + WM_NUDGE) / side;
        v6[k*8+7] = (v + y - y0 + WM_NUDGE) / side;
    }
    ui_draw_quad(g_wmB, slot, g_wmA3, v6);
}
static void wm_quad(float x0, float x1, float y0, float y1, float u, float v) { wm_quad_of(x0, x1, y0, y1, u, v, WM_SLOT, (float)WM_SIDE); }

/* ---- the extended HUD bar on a menu screen (WM_BAR). The game's own bar is the picture's rows 432-511, its 768
   columns the bar map's (wide_hud.inc), and ours reaches over both strips (its texel n at picture column n - 128).
   What the game draws on its bar (compass, orbs, gauge fills, an item), the tooltips there and the mouse follow the
   same map as in gameplay. Our art is the bar already, orbs included, pixel for pixel; the fills are drawn again
   from the same texture, so they are always over it. */
#define WM_BAR_Y 420.0f           /* canvas y: the bar's body; its big orbs' tops reach up to 405 */
static float g_wmBT, g_wmBL;      /* px per texel, the picture's left edge */
static int wm_bar(void) {         /* such a screen is in the menu tiles and is drawn wide; needs ui_geom() */
    if (!g_cfgWideMenus || !g_wmReady || !g_cfgMenuTexels || !g_cfgLayout || !g_uiOn || !g_wmArt) return 0;
    if (wm_screen[g_wmArt].frame != WM_BAR || g_wmScreen[0] != g_wmArt || g_W * 3.0f <= g_H * 4.0f + 1.0f) return 0;
    g_wmBT = 640.0f * g_s / 768.0f; g_wmBL = map_center(0.0f);
    return g_wmBL - g_capL >= (WM_STRIP - 0.5f) * g_wmBT;
}
static float wm_bar_fwd(float X) { return g_wmBL + (wh_o2n((X - g_wmBL) / g_wmBT) - WM_STRIP) * g_wmBT; }
static float wm_bar_inv(float X) { return g_wmBL + wh_n2o((X - g_wmBL) / g_wmBT + WM_STRIP) * g_wmBT; }
static int wm_over_bar(float X, float Y) {        /* is our bar drawn at this screen point? */
    float n, y = Y / g_s;
    if (!wm_bar()) return 0;
    n = (X - g_wmBL) / g_wmBT + WM_STRIP;
    return n >= 0.0f && n <= 1024.0f && (y >= WM_BAR_Y || (y >= 405.0f && ((n > 33.0f && n < 95.0f) || (n > 929.0f && n < 991.0f))));
}
/* an element as ui_place put it: along the longer bar */
static void wm_bar_shift(DWORD caller, float* e, int n) {
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f, dx;
    int k;
    if (caller == C_TILES || !wm_bar()) return;
    for (k = 0; k < n; k++) {
        float x = e[k*8], y = e[k*8+1];
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    if ((y0 + y1) * 0.5f < WM_BAR_Y * g_s || x1 - x0 >= 700.0f * g_wmBT) return;
    dx = wm_bar_fwd((x0 + x1) * 0.5f) - (x0 + x1) * 0.5f;
    for (k = 0; k < n; k++) e[k*8] += dx;
}
/* the gauge fills of this pass (kept by wm_take_fill as the game drew them) */
static int wm_take_fill(const UiBuf* b, float* e, float ax, float bx, float ay, float by) {
    if (!wh_is_fill(b, ax, bx, ay, by) || !wm_bar()) return 0;
    wh_keep_fill(b, e);
    return 1;
}
static void wm_fills(void) {
    float v6[48];
    int f, k, part;
    for (f = 0; f < g_whNFill; f++) {
        const float* g = g_whFillV[f];
        float x0 = 1e30f, x1 = -1e30f, u0 = 1e30f, u1 = -1e30f, xm, frac, len, n0;
        for (k = 0; k < 6; k++) {
            if (g[k*8] < x0) x0 = g[k*8]; if (g[k*8] > x1) x1 = g[k*8];
            if (g[k*8+6] < u0) u0 = g[k*8+6]; if (g[k*8+6] > u1) u1 = g[k*8+6];
        }
        xm = (x0 + x1) * 0.5f;
        frac = (u1 - u0) * 256.0f / WH_GAME_FILL_W;
        if (frac < 0.0f) frac = 0.0f; if (frac > 1.0f) frac = 1.0f;
        len = WH_FILL_W * frac;
        n0 = wh_o2n(x0 / g_sx * (768.0f / 640.0f)) - WM_STRIP;
        for (part = 0; part < 2; part++) {           /* the page holds texels 0-255 in the game's rows, the last 9 34 rows below */
            float a = part ? 256.0f : 0.0f, z = part || len < 256.0f ? len : 256.0f;
            if (z - a < 0.01f) break;
            for (k = 0; k < 48; k++) ((DWORD*)v6)[k] = ((const DWORD*)g)[k];
            for (k = 0; k < 6; k++) {
                float x = g[k*8] > xm ? z : a;
                v6[k*8]   = g_wmBL + (n0 + x) * g_wmBT;
                v6[k*8+6] = (256.0f + x - a + WM_NUDGE) / WM_SIDE;
                v6[k*8+7] = (256.0f + g[k*8+7] * 256.0f + (part ? 34.0f : 0.0f) + WM_NUDGE) / WM_SIDE;
            }
            ui_draw_quad(g_whFillB[f], WM_SLOT, g_whFillA3[f], v6);
        }
    }
    g_whNFill = 0;
}

/* ---- screens drawn in pieces (WM_P_*): the game's own picture (whichever of its states it shows) is drawn again in
   pieces at new places, from the game's tile slots, and our art fills what is new; what the game draws on a piece
   moves with it (wm_page_shift, and wm_page_dx for text: text_spacing.inc), and the mouse gives the game the point
   where its own picture has that part (wm_page_inv). Columns: picture = the game's 768, wide = our 1024 (wide =
   picture + 128 where nothing moves); rows: the picture's 512, the bar's rows (432-511) are wm_bar's.
   The quest journal (Prototype V3, chosen by the user 2026-12-17): the book's edges move 128 texels out as on the
   other screens, and the page's embossed frame, the box the quest text is written in, gets wider: its left and
   right parts move 82 texels out (two repeats of its rails' 41-texel pattern), so the text box is 679 texels wide
   instead of 515; the entry's text starts 82 texels further left and wraps 164 wider (journal_text.inc,
   text_spacing.inc).
   The spell book (Prototype V16, chosen by the user 2026-12-16; its pages from V17, the same look on the 768 x 512
   picture): the orb band stays; the right panel, the spell grid, the combo's move list, the red art beside it and
   the list's title box (the combo's name box) move 128 texels right, centring the middle; the box's old place gets
   the band's plain plate from 128 texels to its left; our art: the band's gold-drum ends, the red art flipped on the
   left, black over the old bar's compass arc. */
#define WM_P_DRAW 1               /* drawn by us at its wide place (the game's six tiles are hidden: every part of the picture needs it) */
#define WM_P_FWD  2               /* what the game draws in its picture rectangle moves with it */
#define WM_P_INV  4               /* the mouse over its wide rectangle gives the game its picture point */
typedef struct { short w, n, p, pn, y0, y1, fl; } WmPiece;   /* wide column, width; picture column, width (the mouse's clamp); rows */
typedef struct { short x0, x1, y0, y1, u, v; } WmArt;        /* wide columns, rows; texture texel */
#define WM_JR_GAP 82
static const WmPiece wm_jr_piece[] = { { 0, 96, 0, 96, 0, 432, 7 }, { 142, 153, 96, 153, 0, 432, 7 }, { 377, 300, 249, 300, 0, 432, 7 },
    { 759, 117, 549, 117, 0, 432, 7 }, { 922, 102, 666, 102, 0, 432, 7 } };
static const WmArt wm_jr_art[] = { { 96, 142, 0, 432, 0, 0 }, { 295, 377, 0, 432, 46, 0 }, { 677, 759, 0, 432, 128, 0 }, { 876, 922, 0, 432, 210, 0 } };
static const WmPiece wm_mac_piece[] = {
    { 128, 642, 0, 642, 0, 100, 7 },          /* the orb band: where the game draws it (drawn by us: the game's tiles are hidden) */
    { 898, 126, 642, 126, 0, 100, 7 },        /* the right panel's top */
    { 397, 120, 141, 120, 80, 100, 5 },       /* plain plate where the title box was (nothing of the game's moves with it) */
    { 525, 120, 269, 120, 80, 100, 7 },       /* the list's title box (the combo's name box) */
    { 278, 746, 22, 746, 100, 432, 7 },       /* below the band from the grid on: grid, list, red art, panel */
    { 0, 278, 0, 22, 100, 432, 4 },           /* the left art: the mouse gets the picture's dark margin */
    { 0, 128, 0, 1, 0, 100, 4 }, { 770, 128, 641, 1, 0, 100, 4 } };   /* the drum ends: the band's end pillars */
static const WmArt wm_mac_art[] = { { 0, 128, 0, 100, 0, 0 }, { 770, 898, 0, 100, 128, 0 }, { 0, 256, 100, 432, 0, 100 },
    { 256, 278, 100, 432, 230, 100 },         /* black (the left art's own black texels) */
    { 278, 308, 427, 432, 224, 300 }, { 308, 338, 427, 432, 224, 300 }, { 338, 368, 427, 432, 224, 300 } };   /* black over the old bar's compass arc */
/* the screen's pieces and art; 0 = not drawn in pieces */
static int wm_layout(int s, const WmPiece** P, const WmArt** A, int* na) {
    if (s == WM_JOURNAL) { *P = wm_jr_piece; *A = wm_jr_art; *na = sizeof wm_jr_art / sizeof *wm_jr_art; return sizeof wm_jr_piece / sizeof *wm_jr_piece; }
    if (s == WM_SPELL)   { *P = wm_mac_piece; *A = wm_mac_art; *na = sizeof wm_mac_art / sizeof *wm_mac_art; return sizeof wm_mac_piece / sizeof *wm_mac_piece; }
    return 0;
}
static int wm_has_pieces(int s) { const WmPiece* P; const WmArt* A; int na; return wm_layout(s, &P, &A, &na); }
static int wm_journal(void) { return g_wmArt == WM_JOURNAL && wm_bar(); }   /* drawn wide now; sets g_wmBT, g_wmBL */
static int wm_pieces(void) { return wm_has_pieces(g_wmArt) && wm_bar(); }   /* such a screen drawn wide now */
/* how far (texels) the part of the game's picture at picture column p, row r is moved (the last piece holding it) */
static float wm_piece_off(float p, float r) {
    const WmPiece* P; const WmArt* A; int na, n = wm_layout(g_wmArt, &P, &A, &na), i;
    for (i = n - 1; i >= 0; i--)
        if ((P[i].fl & WM_P_FWD) && p >= P[i].p && p < P[i].p + P[i].pn && r >= P[i].y0 && r < P[i].y1) return (float)(P[i].w - P[i].p - WM_STRIP);
    return 0.0f;
}
/* ... at screen x X, y Y (as the 4:3 layout put them), in px; 0 unless such a screen is drawn wide in a menu frame */
static float wm_page_dx(float X, float Y) {
    float r = Y / g_s * (512.0f / 480.0f);
    if (g_mode != 1 || !wm_pieces()) return 0.0f;
    if (r >= 432.0f) r = 431.5f;   /* over the bar's top edge, above its body (WM_BAR_Y): with the picture above it
                                      (the spell list's orange bead at the chain's foot, user, session 5828) */
    return wm_piece_off((X - g_wmBL) / g_wmBT, r) * g_wmBT;
}
/* screen x where our picture shows it (y Y) -> where the game's own picture has that part (the last piece whose wide
   rectangle holds it, else the nearest piece's nearest point) */
static float wm_page_inv(float X, float Y) {
    const WmPiece* P; const WmArt* A; int na, n = wm_layout(g_wmArt, &P, &A, &na), i;
    float x = (X - g_wmBL) / g_wmBT + WM_STRIP, r = Y / g_s * (512.0f / 480.0f), best = 0.0f, d0 = 1e30f;
    for (i = 0; i < n; i++) {
        float a = P[i].w, b = a + P[i].n, dx = x < a ? a - x : x > b ? x - b : 0.0f, dy = r < P[i].y0 ? P[i].y0 - r : r > P[i].y1 ? r - P[i].y1 : 0.0f, k;
        if (!(P[i].fl & WM_P_INV) || dx + dy > d0) continue;
        k = x < a ? 0.0f : x > b ? P[i].n - 0.01f : x - a;
        if (k > P[i].pn - 0.01f) k = P[i].pn - 0.01f;
        d0 = dx + dy; best = P[i].p + k;
    }
    return g_wmBL + best * g_wmBT;
}
/* something the game draws on the picture (a sprite: the journal's scroll marks, the spell book's icons and slots;
   text the text code did not place): with its piece. Not the background tiles or the fade (wider than 200 texels),
   not the bar's parts (wm_bar_shift) */
static void wm_page_shift(float* e, int n) {
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f, dx;
    int k;
    if (!wm_pieces()) return;
    for (k = 0; k < n; k++) {
        float x = e[k*8], y = e[k*8+1];
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    if ((y0 + y1) * 0.5f >= WM_BAR_Y * g_s || x1 - x0 >= 200.0f * g_wmBT) return;
    dx = wm_page_dx((x0 + x1) * 0.5f, (y0 + y1) * 0.5f);
    for (k = 0; k < n; k++) e[k*8] += dx;
}
/* rectangles (wide columns x0..x1, rows y0..y1) less the parts drawn by later pieces or the art: every texel of the
   picture is drawn once, so the order the renderer draws the tile slots in does not matter (user, session 28028: the
   game's next tile, drawn after a piece moved onto it, hid it) */
#define WM_RMAX 48
typedef struct { short x0, x1, y0, y1; } WmRect;
static int wm_cut(WmRect* r, int n, int x0, int x1, int y0, int y1) {
    WmRect o[WM_RMAX]; int m = 0, i;
    for (i = 0; i < n; i++) {
        WmRect a = r[i];
        if (a.x1 <= x0 || a.x0 >= x1 || a.y1 <= y0 || a.y0 >= y1) { if (m < WM_RMAX) o[m++] = a; continue; }
        if (a.y0 < y0 && m < WM_RMAX) { o[m] = a; o[m].y1 = (short)y0; m++; }
        if (a.y1 > y1 && m < WM_RMAX) { o[m] = a; o[m].y0 = (short)y1; m++; }
        if (a.x0 < x0 && m < WM_RMAX) { o[m] = a; o[m].x1 = (short)x0; if (o[m].y0 < y0) o[m].y0 = (short)y0; if (o[m].y1 > y1) o[m].y1 = (short)y1; m++; }
        if (a.x1 > x1 && m < WM_RMAX) { o[m] = a; o[m].x0 = (short)x1; if (o[m].y0 < y0) o[m].y0 = (short)y0; if (o[m].y1 > y1) o[m].y1 = (short)y1; m++; }
    }
    for (i = 0; i < m; i++) r[i] = o[i];
    return m;
}
/* the picture: the game's six tiles hidden and drawn again by us in pieces (cut at the tiles' edges, each texel once),
   then our art and bar */
static void wm_pieces_emit(void) {
    const WmPiece* P; const WmArt* A; int na, np = wm_layout(g_wmArt, &P, &A, &na);
    DWORD mat[WM_TILES];
    int i, k;
    for (k = 0; k < WM_TILES; k++) mat[k] = 0;
    for (k = 0; k < WM_TILES; k++) {               /* which slot holds which tile: by where it was drawn */
        int tx = (int)((g_wmTileX[k] - g_wmL) / (256.0f * g_wmT) + 0.5f), ty = (int)((g_wmTileY[k] - g_wmY) / (256.0f * g_wmTY) + 0.5f);
        if (tx >= 0 && tx < 3 && ty >= 0 && ty < 2) mat[ty * 3 + tx] = g_wmTileMat[k];
    }
    for (k = 0; k < WM_TILES; k++) if (!mat[k] || !g_wmTileE[k]) return;   /* not all six seen where expected: the screen stays as the game drew it */
    for (k = 0; k < WM_TILES; k++) {               /* the game's tiles hidden (as words: x only) */
        float* e = g_wmTileE[k]; int j;
        for (j = 1; j < 6; j++) ((DWORD*)e)[j*8] = ((DWORD*)e)[0];
        for (j = 1; j < 6; j++) ((DWORD*)e)[j*8+1] = ((DWORD*)e)[1];
    }
    for (i = 0; i < np; i++) {
        WmRect r[WM_RMAX]; int nr = 1, j, q;
        int w = P[i].w, p = P[i].p, n = P[i].n, d = w - p - WM_STRIP;
        if (!(P[i].fl & WM_P_DRAW)) continue;
        r[0].x0 = (short)w; r[0].x1 = (short)(w + n); r[0].y0 = P[i].y0; r[0].y1 = P[i].y1;
        for (j = i + 1; j < np; j++) if (P[j].fl & WM_P_DRAW) nr = wm_cut(r, nr, P[j].w, P[j].w + P[j].n, P[j].y0, P[j].y1);
        for (j = 0; j < na; j++) nr = wm_cut(r, nr, A[j].x0, A[j].x1, A[j].y0, A[j].y1);
        for (q = 0; q < nr; q++) {
            int a, ty, e1 = r[q].x1 - WM_STRIP - d;   /* picture columns a..e1 */
            for (a = r[q].x0 - WM_STRIP - d; a < e1; a = (a / 256 + 1) * 256) {
                int b = (a / 256 + 1) * 256 < e1 ? (a / 256 + 1) * 256 : e1;
                for (ty = 0; ty < 2; ty++) {
                    int ya = r[q].y0 > 256 * ty ? r[q].y0 : 256 * ty, yb = r[q].y1 < 256 * ty + 256 ? r[q].y1 : 256 * ty + 256;
                    if (yb > ya)
                        wm_quad_of((float)(a + d), (float)(b + d), (float)ya, (float)yb,
                                   (float)(a % 256), (float)(ya - 256 * ty), mat[ty * 3 + a / 256], 256.0f);
                }
            }
        }
    }
    for (i = 0; i < na; i++)
        wm_quad((float)(A[i].x0 - WM_STRIP), (float)(A[i].x1 - WM_STRIP), A[i].y0, A[i].y1, A[i].u, A[i].v);
    wm_quad(-(float)WM_STRIP, 128.0f, 432.0f, 512.0f, 0.0f, 432.0f);           /* the bar: its first 256 columns below the art */
    for (k = 1; k < 4; k++) wm_quad((float)(256 * k - WM_STRIP), (float)(256 * k + 128), 432.0f, 512.0f, 256.0f, (float)(80 * (k - 1)));
}

/* new frame */
static void wm_frame_start(void) { g_wmOn = g_wmDrawn; g_wmDrawn = 0; }
static int wm_showing(void) { return g_wmDrawn || g_wmOn; }

/* the game's full-screen fade quad over one of our screens: left as it is */
#define C_FADE 0x00428253
static int wm_fade(DWORD caller, int n, float ax, float bx, float ay, float by) {
    return caller == C_FADE && n == 6 && wm_showing() && ax < 1.0f && bx > g_W - 1.0f && ay < 1.0f && by > g_H - 1.0f;
}

/* the mouse (from ui_hud_mouse, menus): st = the movement the game just read, which it adds to oldx.
   Up and down stay the game's own. Over the extended bar the game gets the point where its own bar has that part.
   Such a screen's bar is where gameplay's is, so the cursor stays where it is when the screen opens or closes. */
static int g_wmMHave, g_wmRX, g_wmCX;   /* the real x; the game's x we last produced */
static void wm_mouse(int* st, int oldx, int oldy) {
    int cx, lo, hi;
    if (!wm_showing() || !g_uiOn || !g_cfgWideMenus) {
        g_wmMHave = 0;
        if (g_hmLeft && oldx == g_hmCX) {        /* between gameplay and the screen's first frame: carried on */
            g_hmRX += st[0]; g_hmCX = oldx + st[0];
            if (g_hmCX < 0) g_hmCX = 0; if (g_hmCX > *EXE_SCREEN_W - 1) g_hmCX = *EXE_SCREEN_W - 1;
        }
        return;
    }
    ui_geom();
    if (!g_wmMHave || oldx != g_wmCX)            /* start, or the game moved its cursor itself */
        g_wmRX = g_hmLeft && oldx == g_hmCX && wm_bar() ? g_hmRX : (int)(map_center((float)oldx) + 0.5f);
    g_hmLeft = 0;
    g_wmRX += st[0];
    lo = (int)(g_capL + 0.5f); hi = (int)(g_capR - 0.5f);
    if (g_wmRX < lo) g_wmRX = lo; if (g_wmRX > hi) g_wmRX = hi;
    {   float y = (float)(oldy + st[1]), X = (float)g_wmRX, x;
        if (y > g_H - 1.0f) y = g_H - 1.0f;
        x = ui_unmap(1, wm_over_bar(X, y) ? wm_bar_inv(X) : y < WM_BAR_Y * g_s && wm_pieces() ? wm_page_inv(X, y) : X); cx = x <= 0.0f ? 0 : (int)(x + 0.5f); }
    if (cx > (int)g_W - 1) cx = (int)g_W - 1;
    st[0] = cx - oldx;
    g_wmCX = cx; g_wmMHave = 1; g_wmLeft = wm_bar();
}
/* how far the mouse is from where the 4:3 picture's mapping has the game's cursor (px) */
static float wm_mouse_off(void) { return g_wmMHave && wm_showing() ? (float)g_wmRX - (map_center((float)g_wmCX + 14.0f) - 14.0f) : 0.0f; }
/* ... and a tooltip at the cursor, over a screen with the bar */
static float wm_tip_off(void) { return g_wmMHave && wm_showing() && wm_bar() ? wm_mouse_off() : 0.0f; }
/* the cursor sprite (32 x 32, as ui_place moved it by its centre, 14 px right of the game's point): to the real mouse */
static void wm_cursor(float* e) {
    float d; int k;
    d = wm_mouse_off();
    if (d == 0.0f) return;
    for (k = 0; k < 6; k++) e[k*8] += d;
}

/* after the pass's own quads, before our other ones: once all six tiles are in */
static void wm_emit(void) {
    if (g_wmSeen >= WM_TILES) {
        const WmScreen* s = &wm_screen[g_wmArt];
        int i;
        g_wmDrawn = 1;
        if (wm_has_pieces(g_wmArt)) wm_pieces_emit();
        else {
            wm_quad(-(float)WM_STRIP, 0.0f, 0.0f, 512.0f, 0.0f, 0.0f);
            wm_quad(768.0f, 768.0f + WM_STRIP, 0.0f, 512.0f, (float)WM_STRIP, 0.0f);
        }
        for (i = 0; i < s->patches; i++) {
            const WmPatch* p = &s->patch[i];
            wm_quad(p->x, (float)(p->x + p->w), p->y, (float)(p->y + p->h), p->u, p->v);
        }
        if (g_cfgLog && !(g_wmLogged & (1 << g_wmArt))) {
            char f[3][32];
            LOG("wide menus: %s drawn in 16:9: picture from x %s, %s px per texel, visible to x %s\r\n", s->name, ftoa(g_wmL, f[0]), ftoa(g_wmT, f[1]), ftoa(g_capR, f[2]));
            g_wmLogged |= 1 << g_wmArt;
        }
    }
    wm_fills();
    g_wmSeen = 0;
    { int k; for (k = 0; k < WM_TILES; k++) g_wmTileE[k] = 0; }
}
