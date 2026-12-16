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
 * screen (strips, and thin patches over a bright line down the picture's first and last columns).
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

/* Our screens, numbered from 1 (0 = not one of ours). fnv: the 256 x 256 words of the top left tile; no other .b16 in
   data has the same picture, except where noted. page: the art, dist/menus (files and places in the texture).
   frame: only with both strips whole. */
typedef struct { const char* name; DWORD fnv; const WmPatch* patch; int patches, frame; struct { const char* file; short x, y; } page[4]; } WmScreen;
#define WM_MAIN     1
#define WM_OPTIONS  2
#define WM_LOADSAVE 3
#define WM_LOADING  4
#define WM_SCREENS  4
static const WmScreen wm_screen[WM_SCREENS + 1] = {
    { 0, 0, 0, 0, 0, { { 0, 0, 0 } } },
    { "main menu", 0xD465D2B9u, wm_main_patch, 2, 0, { { "fe_wide_top.b16", 0, 0 }, { "fe_wide_bottom.b16", 0, 256 }, { "fe_wide_rod.b16", 256, 0 } } },   /* fetlu */
    { "options", 0x6770F9D2u, 0, 0, 0, { { "opt_wide_top.b16", 0, 0 }, { "opt_wide_bottom.b16", 0, 256 } } },   /* opttlu = opttld: both states have the same edges */
    { "load/save list", 0x49D5F26Fu, wm_ls_patch, 2, 1, { { "ls_wide_top.b16", 0, 0 }, { "ls_wide_bottom.b16", 0, 256 }, { "ls_patch_top.b16", 256, 0 }, { "ls_patch_bottom.b16", 256, 256 } } },   /* lstlu = lstld */
    { "loading screen", 0x06D78253u, wm_load_patch, 4, 0, { { "load_wide_top.b16", 0, 0 }, { "load_wide_bottom.b16", 0, 256 }, { "load_wide_edge.b16", 256, 0 } } },   /* load1 */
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
static int   g_wmDrawn, g_wmOn;   /* one of our screens drawn in this frame; in the last one */

/* the game uploads a 256 x 256 16-bit picture into a menu tile slot */
static void wm_upload(unsigned slot, const unsigned short* px) {
    DWORD h; int i, s = 0;
    if (slot < WM_TILE0 || slot >= WM_TILE0 + WM_TILES) return;
    h = px ? wh_fnv_page(px, 65536) : 0;
    for (i = 1; px && i <= WM_SCREENS; i++) if (h == wm_screen[i].fnv) s = i;
    g_wmScreen[slot - WM_TILE0] = s;
}

/* a menu frame's quad after ui_place: the background tiles are counted, the first one remembered */
static void wm_note(const UiBuf* b, const float* e) {
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
    int k;
    if (b->caller != C_TILES || b->n != 6 || b->mat < WM_TILE0 || b->mat >= WM_TILE0 + WM_TILES) return;
    if (g_wmSeen) { g_wmSeen++; return; }
    if (!g_cfgWideMenus || !g_wmReady || !g_cfgMenuTexels || !g_cfgLayout || !g_wmScreen[b->mat - WM_TILE0]) return;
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
}

/* Our quads sample this far (texels) inside their texels. A pixel centre exactly on a quad's left edge (x 480 and
   3360 at 4K) is also exactly on a texel border, and the rounding took the texel before it: another part of our
   texture, a thin dark line down both old 4:3 edges (user, session 2920). Too small to change any other pixel. */
#define WM_NUDGE (1.0f / 32.0f)
/* picture texels x0..x1, y0..y1 from texture texel u,v on; cut at the visible area's sides */
static void wm_quad(float x0, float x1, float y0, float y1, float u, float v) {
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
        v6[k*8+6] = (u + x + WM_NUDGE) / WM_SIDE;
        v6[k*8+7] = (v + y - y0 + WM_NUDGE) / WM_SIDE;
    }
    ui_draw_quad(g_wmB, WM_SLOT, g_wmA3, v6);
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
   Up and down stay the game's own. */
static int g_wmMHave, g_wmRX, g_wmCX;   /* the real x; the game's x we last produced */
static void wm_mouse(int* st, int oldx) {
    int cx, lo, hi;
    if (!wm_showing() || !g_uiOn || !g_cfgWideMenus) { g_wmMHave = 0; return; }
    ui_geom();
    if (!g_wmMHave || oldx != g_wmCX) g_wmRX = (int)(map_center((float)oldx) + 0.5f);   /* start, or the game moved its cursor itself */
    g_wmRX += st[0];
    lo = (int)(g_capL + 0.5f); hi = (int)(g_capR - 0.5f);
    if (g_wmRX < lo) g_wmRX = lo; if (g_wmRX > hi) g_wmRX = hi;
    {   float x = ui_unmap(1, (float)g_wmRX); cx = x <= 0.0f ? 0 : (int)(x + 0.5f); }
    if (cx > (int)g_W - 1) cx = (int)g_W - 1;
    st[0] = cx - oldx;
    g_wmCX = cx; g_wmMHave = 1;
}
/* the cursor sprite (32 x 32, as ui_place moved it by its centre, 14 px right of the game's point): to the real mouse */
static void wm_cursor(float* e) {
    float d; int k;
    if (!g_wmMHave || !wm_showing()) return;
    d = (float)g_wmRX - (map_center((float)g_wmCX + 14.0f) - 14.0f);
    for (k = 0; k < 6; k++) e[k*8] += d;
}

/* after the pass's own quads, before our other ones: once all six tiles are in */
static void wm_emit(void) {
    if (g_wmSeen >= WM_TILES) {
        const WmScreen* s = &wm_screen[g_wmArt];
        int i;
        g_wmDrawn = 1;
        wm_quad(-(float)WM_STRIP, 0.0f, 0.0f, 512.0f, 0.0f, 0.0f);
        wm_quad(768.0f, 768.0f + WM_STRIP, 0.0f, 512.0f, (float)WM_STRIP, 0.0f);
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
    g_wmSeen = 0;
}
