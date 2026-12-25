/* hud_fade.inc - HUD fade (docs/HUD_FADE_PLAN.md, 2026-12-24). Plain C, shared with the harness (included by
 * ui_layout.inc after ui_hud_aim and the HUD mouse). The game draws the HUD before the world and holds the world
 * back by depth (plan section 2c); a collapsed quad draws nothing and writes no depth, so the world (already drawn
 * there by the game) shows where the HUD was.
 * [Interface] HudFade (phase 2H; experimental, live, default 100, Stock off): 100 = the HUD always shown;
 *   0 = hidden while the mouse is away from it: shown at once when the real mouse (HudMouse's g_hmRX/RY, else the
 *   game's cursor) comes over a drawn HUD part (ui_hud_aim, a margin of HF_MARGIN canvas px to its left and above),
 *   hidden HF_DELAY_MS after it leaves; shown again for that long after a menu or a conversation.
 *   1-99 = see-through (route F, phases 1F/2F), not built: treated as 100.
 * [Debug] HudFadeTest (phase 1H; developer only, not in the shipped ini; default 100, Stock off): 0 = the HUD
 *   always hidden, no mouse logic.
 * Hiding: every HUD quad of a gameplay frame collapsed to a point (as HideSpaceQuads), our own HUD quads
 * (wh_emit, ot_emit, hc_emit) dropped before they are drawn. The HUD = a quad whose place before the layout is in
 * the right column (x >= 536, bottom <= 421 in the 640 x 480 canvas, with the column seen) or on the bottom bar
 * (centre y >= 405, with the bar seen): the same test as ui_how. Never in menus, conversations or street talk;
 * never the cursor, tooltips and their text, or messages (the quest message over the bar): ui_flush handles those
 * before asking here. The game's HUD still takes clicks where it is while hidden (and moving there shows it). */
#ifndef HF_TICKS
#define HF_TICKS() GetTickCount()
#endif
#define HF_DELAY_MS 300u               /* hidden this long after the mouse leaves the HUD (user, 2026-12-24: instant in, slow out) */
#define HF_MARGIN   6.0f               /* canvas px: the HUD shows when the mouse is this near it (left of the column, above the bar) */
static int g_hfHide;                   /* this flush: hide the HUD */
static unsigned g_hfHidden;            /* quads hidden (log) */

static int g_hfShown = 1;              /* HudFade=0: the HUD is shown now */
static unsigned g_hfLast;              /* when it last had reason to show (mouse over it, a menu, a conversation) */
static int g_hfOverLog = -1;           /* the last "over the HUD" logged */

/* the mouse over (or near) a drawn HUD part: where the real mouse is */
static int hf_over(int col, int bar) {
    float X, Y, gx, m = HF_MARGIN * g_s;
    if (g_hmHave) { X = (float)g_hmRX; Y = (float)g_hmRY; } else { X = (float)EXE_CURSOR[0]; Y = (float)EXE_CURSOR[1]; }
    return ui_hud_aim(X, Y, col, bar, &gx) || ui_hud_aim(X + m, Y, col, bar, &gx) || ui_hud_aim(X, Y + m, col, bar, &gx);
}
/* once per flush, before hf_begin: shown or hidden (HudFade=0); game = a gameplay frame outside conversations */
static void hf_mouse(int game, int col, int bar) {
    unsigned now;
    if (g_cfgHudFade != 0) { g_hfShown = 1; return; }
    now = HF_TICKS();
    if (!game) { g_hfShown = 1; g_hfLast = now; return; }
    {
        int over = hf_over(col, bar);
        if (over) { g_hfShown = 1; g_hfLast = now; }
        else if (now - g_hfLast >= HF_DELAY_MS) g_hfShown = 0;
#ifdef HF_LOG
        if (over != g_hfOverLog) { HF_LOG(over); g_hfOverLog = over; }
#endif
    }
}
static void hf_begin(int menu, int conv, int street) {
    int game = !menu && !conv && !street && g_uiOn && g_cfgLayout;
    hf_mouse(game, g_fCol || g_pCol, g_fBar || g_pBar);
    g_hfHide = game && (g_cfgHudFadeTest == 0 || (g_cfgHudFade == 0 && !g_hfShown));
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
