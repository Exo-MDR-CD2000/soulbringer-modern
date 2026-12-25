/* hud_fade.inc - HUD fade, phase 1H (docs/HUD_FADE_PLAN.md, 2026-12-24): the hide test switch.
 * [Debug] HudFadeTest (developer only, not in the shipped ini; default 100 = off, Stock off):
 *   0      every HUD quad of a gameplay frame collapsed to a point (as HideSpaceQuads), our own HUD
 *          quads (wh_emit, ot_emit, hc_emit) dropped before they are drawn; no mouse logic. The game draws the HUD before
 *          the world and holds the world back by depth (plan section 2c); a collapsed quad draws nothing
 *          and writes no depth, so the world shows where the HUD was.
 *   1-99   reserved for the fade test (phase 1F); treated as off for now.
 * The HUD = a quad whose place before the layout is in the right column (x >= 536, bottom <= 421 in the
 * 640 x 480 canvas, with the column seen) or on the bottom bar (centre y >= 405, with the bar seen):
 * the same test as ui_how. Never in menus, conversations or street talk; never the cursor, tooltips and
 * their text, or messages (the quest message over the bar): ui_flush handles those before asking here.
 * Plain C, shared with the harness (included by ui_layout.inc). */
static int g_hfHide;                   /* this flush: hide the HUD */
static unsigned g_hfHidden;            /* quads hidden (log) */

static void hf_begin(int menu, int conv, int street) {
    g_hfHide = g_cfgHudFadeTest == 0 && !menu && !conv && !street && g_uiOn && g_cfgLayout;
}
static int hf_is_hud(float x0, float y0, float y1, int col, int bar) {
    float x0c = x0 / g_sx, cyc = (y0 + y1) * 0.5f / g_s;
    return (col && x0c >= 536.0f && y1 / g_s <= 421.0f) || (bar && cyc >= 405.0f);
}
/* n vertices of 8 floats in game coordinates (before ui_place); collapsed if they are the HUD */
static int hf_hide(float* v, int n, float x0, float y0, float y1, int col, int bar) {
    int k;
    if (!g_hfHide || !hf_is_hud(x0, y0, y1, col, bar)) return 0;
    for (k = 1; k < n; k++) { v[k*8] = v[0]; v[k*8+1] = v[1]; }   /* x, y only: real floats, never the colour word */
    g_hfHidden++;
    return 1;
}
