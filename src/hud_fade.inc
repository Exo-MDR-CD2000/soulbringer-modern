/* hud_fade.inc - HUD fade (docs/HUD_FADE_PLAN.md, 2026-12-24). Plain C, shared with the harness (included by
 * ui_layout.inc after ui_hud_aim and the HUD mouse). The game draws the HUD before the world and holds the world
 * back by depth (plan section 2c); a collapsed quad draws nothing and writes no depth, so the world (already drawn
 * there by the game) shows where the HUD was.
 * [Interface] HudOpacity (phases 2H, 2F; experimental, live, default 100, Stock off; named HudFade until 2026-12-24): the HUD's opacity in percent
 *   while the mouse is away from it: 100 = always solid, 0 = hidden, 1-99 = see-through. Solid at once when the
 *   real mouse (HudMouse's g_hmRX/RY, else the game's cursor) comes over a drawn HUD part (ui_hud_aim, a margin of
 *   HF_MARGIN canvas px to its left and above); HF_DELAY_MS after it leaves it fades to HudOpacity over HF_FADE_MS
 *   (both times scaled by [Interface] HudFadeTime, 25-400 %, default 100; live)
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
 * Overlapping layers (plan U4, section 4c (a); [Debug] HudFadeLayers, developer, default 1): blended one by one,
 * a layer over another (the compass on its orb) would cover 1 - (1 - a)^2 of the world. So before the late pass,
 * in a pass of its own (hf_prepass, after the RenderAllBuffers from HF_PRE_CALLER: the empty pass between the last
 * world pass and the late one), every copy is drawn once at a tiny alpha (HF_PRE_A, the alpha test still drops
 * transparent texels) at a depth of its own: copies ranked by their game depth (nearer = higher; equal = the later
 * one higher), rank r at HF_Z0 - r * HF_ZG, behind every 2D layer drawn later (at most 9.9 x 1.526e-5) and in front
 * of the world. Each pixel's depth is then its top layer's; the late copies at their rank's depth - HF_ZG / 2 pass
 * only where they are the top layer (with LESS and LESSEQUAL alike). Only when the device's depth test is on and
 * LESS or LESSEQUAL (HF_DEPTH_OK, read by the DLL at the pre-pass); otherwise the copies are drawn as before.
 * Solid in combat (plan section 4d (C), 2026-12-24, a test): while the enemy's gauge is on the bar, and for
 * HF_COMBAT_MS after it goes or after the player's health or mana fill gets shorter, the HUD counts as "mouse over
 * it" (solid; the delay and fade follow when the fight is over). hf_fill gets every gauge fill the game draws in
 * gameplay (wh_is_fill, before the layout moves it): enemy = left edge right of canvas x 300, else the player's
 * health (upper row) or mana (lower row), compared with its last width.
 * Low health (phase 3, user's choice 2026-12-24): solid while the player's health fill is shorter than HF_LOW_PCT of
 * a full one (HF_FULL_C canvas units = 147 texels at 640 canvas per 768 texels).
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
#define HF_FADE_MS  400u               /* then fades to HudOpacity over this long (both at HudFadeTime 100 %) */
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

static int g_hfCur = 100;              /* the HUD's opacity now, percent (100 solid ... HudOpacity) */
static unsigned g_hfLast;              /* when it last had reason to show (mouse over it, a menu, a conversation) */
static int g_hfOverLog = -1;           /* the last "over the HUD" logged */
#define HF_COMBAT_MS 3000u             /* solid this long after the enemy gauge was last seen or the player last lost health or mana */
static unsigned g_hfEnemyT, g_hfHitT;  /* when the enemy gauge was last seen; when health or mana last went down */
static int g_hfEnemySeen, g_hfHitSeen; /* ... ever (the times are valid) */
static float g_hfHpW = -1.0f, g_hfMpW = -1.0f;   /* the player's health and mana fill widths last seen (screen px), -1 = none yet */
static int g_hfWhy;                    /* the last sign: 1 the enemy gauge, 2 health down, 3 mana down (log) */
static int g_hfCombatLog = -1;         /* the last combat state logged */
#define HF_LOW_PCT 30                  /* health below this percent of full: the HUD solid */
#define HF_FULL_C  122.5f              /* a full health fill's width in canvas units (147 texels) */
static int g_hfLow;                    /* the player's health fill last seen below HF_LOW_PCT */
static int g_hfLowLog = -1;            /* the last low-health state logged */

#define HF_Z0   2.4e-4f                /* depth of the bottom layer's copy (2D UI: at most 9.9 x 1.526e-5 = 1.51e-4; the world 0.02 and more) */
#define HF_ZG   4.8e-7f                /* depth between two layers: 8 steps of the 24-bit depth buffer (D24S8, DXWrapper's log) */
#define HF_PRE_A 4u                    /* the pre-pass's alpha byte (of 255): writes depth, leaves the colour all but unchanged */
#ifndef HF_DEPTH_OK
#define HF_DEPTH_OK() 1                /* the DLL: the device's depth test is on, LESS or LESSEQUAL */
#endif
static float g_hfZ[HF_MAX];            /* this frame's copies: their layer's depth (pre-pass) */
static int g_hfPre;                    /* this frame's pre-pass drawn: the late copies go to their layer's depth */
static unsigned g_hfPreN;              /* pre-passes drawn (log) */

/* a gauge fill the game drew in gameplay (screen px before the layout): the signs of a fight */
static void hf_fill(float ax, float bx, float ay) {
    unsigned now = HF_TICKS();
    float w = bx - ax;
    if (ax / g_sx > 300.0f) { g_hfEnemyT = now; g_hfEnemySeen = 1; g_hfWhy = 1; return; }
    if (ay / g_s < 443.0f) {
        if (g_hfHpW >= 0.0f && w < g_hfHpW - 0.5f) { g_hfHitT = now; g_hfHitSeen = 1; g_hfWhy = 2; }
        g_hfHpW = w;
        g_hfLow = w / g_sx < HF_FULL_C * (float)HF_LOW_PCT / 100.0f;
    }
    else                   { if (g_hfMpW >= 0.0f && w < g_hfMpW - 0.5f) { g_hfHitT = now; g_hfHitSeen = 1; g_hfWhy = 3; } g_hfMpW = w; }
}
static int hf_combat(unsigned now) {
    return (g_hfEnemySeen && now - g_hfEnemyT < HF_COMBAT_MS) || (g_hfHitSeen && now - g_hfHitT < HF_COMBAT_MS);
}
/* the mouse over (or near) a drawn HUD part: where the real mouse is */
static int hf_over(int col, int bar) {
    float X, Y, gx, m = HF_MARGIN * g_s;
    if (g_hmHave) { X = (float)g_hmRX; Y = (float)g_hmRY; } else { X = (float)EXE_CURSOR[0]; Y = (float)EXE_CURSOR[1]; }
    return ui_hud_aim(X, Y, col, bar, &gx) || ui_hud_aim(X + m, Y, col, bar, &gx) || ui_hud_aim(X, Y + m, col, bar, &gx);
}
/* once per flush, before hf_begin: the HUD's opacity g_hfCur (HudOpacity 0-99): 100 at once while the mouse is over
   the HUD (and in menus, conversations); HF_DELAY_MS after it leaves it goes down to HudOpacity over HF_FADE_MS (scaled by HudFadeTime).
   game = a gameplay frame outside conversations */
static void hf_mouse(int game, int col, int bar) {
    unsigned now, t;
    int target = g_cfgHudOpacity < 0 ? 0 : g_cfgHudOpacity;
    if (target >= 100) { g_hfCur = 100; return; }
    now = HF_TICKS();
    if (!game) { g_hfCur = 100; g_hfLast = now; return; }
    {
        int over = hf_over(col, bar), combat = hf_combat(now);
        if (over || combat || g_hfLow) g_hfLast = now;   /* in a fight or at low health: solid, as with the mouse over it */
#ifdef HF_LOW_LOG
        if (g_hfLow != g_hfLowLog) { HF_LOW_LOG(g_hfLow); g_hfLowLog = g_hfLow; }
#endif
#ifdef HF_COMBAT_LOG
        if (combat != g_hfCombatLog) { HF_COMBAT_LOG(combat, g_hfWhy); g_hfCombatLog = combat; }
#endif
#ifdef HF_LOG
        if (over != g_hfOverLog) { HF_LOG(over); g_hfOverLog = over; }
#endif
    }
    {
        unsigned k = g_cfgHudFadeTime < 25 ? 25u : g_cfgHudFadeTime > 400 ? 400u : (unsigned)g_cfgHudFadeTime;
        unsigned delay = HF_DELAY_MS * k / 100u, fade = HF_FADE_MS * k / 100u;   /* [Interface] HudFadeTime: both times in percent */
        t = now - g_hfLast;
        if (t < delay) g_hfCur = 100;
        else if (t >= delay + fade) g_hfCur = target;
        else g_hfCur = 100 - (int)((unsigned)(100 - target) * (t - delay) / fade);
    }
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
static void hf_frame_start(void) { g_hfLate = 0; g_hfN = 0; g_hfPre = 0; }
/* a copy's depth in the game: its nearest vertex */
static float hf_zmin(int i) {
    int k; float z = g_hfV[i][2];
    for (k = 1; k < 6; k++) if (g_hfV[i][k*8+2] < z) z = g_hfV[i][k*8+2];
    return z;
}
/* the pre-pass wanted now: copies kept, the late pass still to come, [Debug] HudFadeLayers on */
static int hf_pre_wanted(void) { return g_cfgHudFadeLayers && g_hfN > 0 && !g_hfLate && !g_hfPre; }
/* the pre-pass (plan 4c (a)): each copy at its layer's depth and alpha HF_PRE_A, into the pass being drawn now */
static void hf_prepass(void) {
    int ord[HF_MAX], i, j, k, n = g_hfN;
    float t[48];
    if (!hf_pre_wanted() || !HF_DEPTH_OK()) return;
    for (i = 0; i < n; i++) {          /* bottom first: farther first, equal depth in the order they came */
        float zi = hf_zmin(i);
        for (j = i; j > 0 && hf_zmin(ord[j-1]) < zi; j--) ord[j] = ord[j-1];
        ord[j] = i;
    }
    for (j = 0; j < n; j++) {
        i = ord[j];
        g_hfZ[i] = HF_Z0 - (float)j * HF_ZG;
        for (k = 0; k < 48; k++) ((DWORD*)t)[k] = ((const DWORD*)g_hfV[i])[k];
        for (k = 0; k < 6; k++) {
            DWORD c = ((DWORD*)t)[k*8+4], a = c >> 24;
            t[k*8+2] = g_hfZ[i];
            ((DWORD*)t)[k*8+4] = (c & 0x00FFFFFFu) | ((a ? (a * HF_PRE_A + 254u) / 255u : 0u) << 24);
        }
        ui_draw_quad(g_hfB[i], g_hfM[i], g_hfA3[i], t);
    }
    g_hfPre = 1; g_hfPreN++;
}
/* the late pass begins (before its flush): from here on HUD quads are scaled where they are */
static void hf_late_begin(void) { g_hfLate = 1; }
/* after the late pass's flush: the copies added, faded, to be drawn in this pass */
static void hf_late_emit(void) {
    int i;
    for (i = 0; i < g_hfN; i++) {
        if (g_hfPre) { int k; for (k = 0; k < 6; k++) g_hfV[i][k*8+2] = g_hfZ[i] - HF_ZG * 0.5f; }   /* only the top layer passes the depth test */
        hf_scale(g_hfV[i], 6, g_hfPct); ui_draw_quad(g_hfB[i], g_hfM[i], g_hfA3[i], g_hfV[i]);
    }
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
