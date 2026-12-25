/* hud_fade.inc - HUD fade (docs/HUD_FADE_PLAN.md, 2026-12-24). Plain C, shared with the harness (included by
 * ui_layout.inc after ui_hud_aim and the HUD mouse). The game draws the HUD before the world and holds the world
 * back by depth (plan section 2c); a collapsed quad draws nothing and writes no depth, so the world (already drawn
 * there by the game) shows where the HUD was.
 * [Interface] HudFade (phases 2H, 2F; experimental, live, default 100, Stock off): the HUD's opacity in percent
 *   while the mouse is away from it: 100 = always solid, 0 = hidden, 1-99 = see-through. Solid at once when the
 *   real mouse (HudMouse's g_hmRX/RY, else the game's cursor) comes over a drawn HUD part (ui_hud_aim, a margin of
 *   HF_MARGIN canvas px to its left and above); HF_DELAY_MS after it leaves it fades to HudFade over HF_FADE_MS
 *   (to 0 through see-through, then hidden); solid again after a menu or a conversation.
 * [Debug] HudFadeTest (developer only, not in the shipped ini; default 100, Stock off): 0 = the HUD always
 *   hidden, no mouse logic (phase 1H); 1-99 = the HUD always see-through at that percent (phase 1F, below).
 * See-through (phase 1F): the HUD's quads in the passes before the world (the HUD's own pass, the compass and
 * fills at the start of the world's) are copied (vertices, bucket, material, draw argument) and collapsed there;
 * in the late pass (the one ending at RenderAllBuffers from HF_LATE_CALLER: after the last world pass, with the
 * column's text in bucket 3 and tooltips in bucket 4; the cursor follows in a flush of its own; plan U8) the copies
 * are added again with their alpha byte scaled, in their own buckets (0, 2: under that pass's text and tooltips),
 * and the HUD quads of that pass itself are scaled where they are. EndFrame is the fallback when the late pass was
 * not seen. Our own HUD quads (wh_emit, ot_emit, hc_emit) go through hf_draw_quad. Colours copied as words.
 * Hiding: every HUD quad of a gameplay frame collapsed to a point (as HideSpaceQuads), our own HUD quads
 * (wh_emit, ot_emit, hc_emit) dropped before they are drawn. The HUD = a quad whose place before the layout is in
 * the right column (x >= 536, bottom <= 421 in the 640 x 480 canvas, with the column seen) or on the bottom bar
 * (centre y >= 405, with the bar seen): the same test as ui_how. Never in menus, conversations or street talk;
 * never the cursor, tooltips and their text, or messages (the quest message over the bar): ui_flush handles those
 * before asking here. The game's HUD still takes clicks where it is while hidden (and moving there shows it). */
#ifndef HF_TICKS
#define HF_TICKS() GetTickCount()
#endif
#define HF_DELAY_MS 300u               /* solid this long after the mouse leaves the HUD (user, 2026-12-24: instant in, slow out) */
#define HF_FADE_MS  400u               /* then fades to HudFade over this long */
#define HF_MARGIN   6.0f               /* canvas px: the HUD shows when the mouse is this near it (left of the column, above the bar) */
#define HF_LATE_CALLER 0x005EFB36u     /* RenderAllBuffers of the pass after the last world pass (session 25768 capture 1) */
#define HF_MAX 160                     /* HUD quads kept per frame (seen: about 40 quads and 30 model triangles) */
static int g_hfHide;                   /* this flush: hide the HUD */
static int g_hfFade;                   /* this flush: the HUD see-through at this percent (1-99), 0 = not */
static int g_hfLate;                   /* this frame's late pass has begun: scale in place, emit the copies */
static int g_hfN;                      /* copies kept this frame */
static float g_hfV[HF_MAX][48];
static DWORD g_hfB[HF_MAX], g_hfM[HF_MAX], g_hfA3[HF_MAX];
static int g_hfPct;                    /* the percent the copies are drawn at */
static int g_hfLogged;                 /* log: 1 the late pass used, 2 EndFrame used */
static unsigned g_hfHidden;            /* quads hidden (log) */

static int g_hfCur = 100;              /* HudFade: the HUD's opacity now, percent (100 solid ... HudFade) */
static unsigned g_hfLast;              /* when it last had reason to show (mouse over it, a menu, a conversation) */
static int g_hfOverLog = -1;           /* the last "over the HUD" logged */

/* the mouse over (or near) a drawn HUD part: where the real mouse is */
static int hf_over(int col, int bar) {
    float X, Y, gx, m = HF_MARGIN * g_s;
    if (g_hmHave) { X = (float)g_hmRX; Y = (float)g_hmRY; } else { X = (float)EXE_CURSOR[0]; Y = (float)EXE_CURSOR[1]; }
    return ui_hud_aim(X, Y, col, bar, &gx) || ui_hud_aim(X + m, Y, col, bar, &gx) || ui_hud_aim(X, Y + m, col, bar, &gx);
}
/* once per flush, before hf_begin: the HUD's opacity g_hfCur (HudFade 0-99): 100 at once while the mouse is over
   the HUD (and in menus, conversations); HF_DELAY_MS after it leaves it goes down to HudFade over HF_FADE_MS.
   game = a gameplay frame outside conversations */
static void hf_mouse(int game, int col, int bar) {
    unsigned now, t;
    int target = g_cfgHudFade < 0 ? 0 : g_cfgHudFade;
    if (target >= 100) { g_hfCur = 100; return; }
    now = HF_TICKS();
    if (!game) { g_hfCur = 100; g_hfLast = now; return; }
    {
        int over = hf_over(col, bar);
        if (over) g_hfLast = now;
#ifdef HF_LOG
        if (over != g_hfOverLog) { HF_LOG(over); g_hfOverLog = over; }
#endif
    }
    t = now - g_hfLast;
    if (t < HF_DELAY_MS) g_hfCur = 100;
    else if (t >= HF_DELAY_MS + HF_FADE_MS) g_hfCur = target;
    else g_hfCur = 100 - (int)((unsigned)(100 - target) * (t - HF_DELAY_MS) / HF_FADE_MS);
}
static void hf_begin(int menu, int conv, int street) {
    int game = !menu && !conv && !street && g_uiOn && g_cfgLayout, pct;
    hf_mouse(game, g_fCol || g_pCol, g_fBar || g_pBar);
    pct = g_cfgHudFadeTest >= 0 && g_cfgHudFadeTest < 100 ? g_cfgHudFadeTest : g_hfCur;   /* the developer test: a fixed opacity */
    g_hfHide = game && pct <= 0;
    g_hfFade = game && pct > 0 && pct < 100 ? pct : 0;
    if (g_hfFade) g_hfPct = g_hfFade;
}

/* see-through: the alpha byte of n vertices scaled (as words: the colour is a NaN as a float) */
static void hf_scale(float* v, int n, int pct) {
    int k;
    for (k = 0; k < n; k++) {
        DWORD c = ((DWORD*)v)[k*8+4];
        ((DWORD*)v)[k*8+4] = (c & 0x00FFFFFFu) | ((((c >> 24) * (DWORD)pct) / 100u) << 24);
    }
}
/* a HUD element (3 or 6 vertices) after the layout placed it: scaled in the late pass, else copied and collapsed */
static void hf_take(DWORD bucket, DWORD mat, DWORD a3, float* v, int n) {
    int k;
    if (g_hfLate || g_hfN >= HF_MAX || (n != 3 && n != 6)) { hf_scale(v, n, g_hfFade); return; }
    for (k = 0; k < 48; k++) ((DWORD*)g_hfV[g_hfN])[k] = ((const DWORD*)v)[k < n * 8 ? k : (n - 1) * 8 + k % 8];   /* a triangle: the second one degenerate */
    g_hfB[g_hfN] = bucket; g_hfM[g_hfN] = mat; g_hfA3[g_hfN] = a3; g_hfN++;
    for (k = 1; k < n; k++) { v[k*8] = v[0]; v[k*8+1] = v[1]; }
}
/* our own HUD quads (wh_emit, ot_emit, hc_emit) */
static void hf_draw_quad(DWORD bucket, DWORD mat, DWORD a3, const float* v6) {
    float t[48]; int k;
    if (!g_hfFade) { ui_draw_quad(bucket, mat, a3, v6); return; }
    if (!g_hfLate && g_hfN < HF_MAX) {
        for (k = 0; k < 48; k++) ((DWORD*)g_hfV[g_hfN])[k] = ((const DWORD*)v6)[k];
        g_hfB[g_hfN] = bucket; g_hfM[g_hfN] = mat; g_hfA3[g_hfN] = a3; g_hfN++;
        return;
    }
    for (k = 0; k < 48; k++) ((DWORD*)t)[k] = ((const DWORD*)v6)[k];
    hf_scale(t, 6, g_hfFade);
    ui_draw_quad(bucket, mat, a3, t);
}
static void hf_frame_start(void) { g_hfLate = 0; g_hfN = 0; }
/* the late pass begins (before its flush): from here on HUD quads are scaled where they are */
static void hf_late_begin(void) { g_hfLate = 1; }
/* after the late pass's flush: the copies added, faded, to be drawn in this pass */
static void hf_late_emit(void) {
    int i;
    for (i = 0; i < g_hfN; i++) { hf_scale(g_hfV[i], 6, g_hfPct); ui_draw_quad(g_hfB[i], g_hfM[i], g_hfA3[i], g_hfV[i]); }
    g_hfN = 0;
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
