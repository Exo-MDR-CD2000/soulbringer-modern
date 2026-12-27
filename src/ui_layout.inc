/* UI layout for Soulbringer Modern. Included by soulbringer_modern.c and by
 * tests/replay/harness.c (which supplies stand-ins for the logging hooks), so
 * the tests run exactly the code that ships.
 *
 * Needs from the includer: EXE_CURSOR, EXE_RDRAG, g_cfgHudMouse, g_cfgWideBar (Hud=extended), g_cfgText, g_gts (game-side text scale, 1 = off), DWORD, Pending, Cap, g_cap/g_ncap/g_capturing/
 * g_capReq/g_marker, g_cfgLog/g_cfgAuto/g_cfgCursor/g_uiOn, EXE_SCREEN_W/H,
 * TEXT_CALLER, LOG(), flush(), ftoa(), GetAsyncKeyState(), GetCursorPos().
 */
/* ================================================================ UI layout
 * The game designs all 2D on a 640x480 canvas and draws it stretched to the
 * screen (x * W/640, y * H/480). Every UI vertex passes through AddTri and
 * stays in the renderer's buffer until RenderAllBuffers/EndFrame, so the
 * proxy re-places it there:
 *   - full-screen menus: pillarboxed to a centered 4:3 area
 *   - gameplay HUD: bottom bar anchored bottom-center, action column anchored
 *     to the right edge, both at 4:3 proportions
 * World geometry (z > 0) is never touched. See docs/DEVLOG.md 2026-11-21.
 */
#define C_TILES   0x004B686A   /* full-screen art, HUD tiles   */
#define C_SPRITE  0x004A9195   /* sprites, cursor              */
#define C_TEXT    TEXT_CALLER  /* glyph batches                */
#define C_HOVER   0x00456ABD   /* tooltip / hover boxes next to the cursor */

/* [Interface] Hud */
#define HUD_STRETCHED 0        /* original: HUD stretched over the full width            */
#define HUD_SPLIT     1        /* bottom bar bottom-center, action column at right edge  */
#define HUD_RIGHT     2        /* whole HUD as one 4:3 block in the bottom-right corner  */
#define HUD_CENTER    3        /* whole HUD as one 4:3 block, centered                   */

#include "wide_hud.inc"         /* [Interface] Hud=extended: the native 16:9 bar (needs g_cfgWideBar from the includer) */

/* aspect cap (MaxAspect): last HUD tile seen, imitated to draw the black bars */
static DWORD g_barBucket, g_barMat, g_barA3; static int g_barHave, g_barsDone, g_capped;
static float g_barU, g_barV;

typedef struct { float* v; int n; DWORD caller; DWORD mat; DWORD bucket, a3; int grp; float x0, x1, y0, y1; int cap; DWORD sprite; } UiBuf;
#define MAXUI 4096
static UiBuf g_ui[MAXUI];
static int   g_nui;
/* per-frame evidence */
static int   g_fMenu, g_fWorld, g_fCol, g_fBar;
static int   g_pMenu, g_pCol, g_pBar;  /* previous frame */
static int   g_fConv, g_pConv;         /* conversation: the letterbox bands were drawn (this / previous frame) */
/* conversation portrait drawn this frame (for the log's "conversation:" lines). The game skips the
   portrait for 1 frame each time the dialogue moves to its next line (sessions 20048 and 1668);
   the experimental redraw of the last portrait in those frames was removed 2026-12-06 (user). */
static int   g_fPort, g_convState = -1;
static DWORD g_convMissRun;
#define CONV_HOLD_FRAMES 30   /* street talk: its box placement is kept this many frames */
static int   g_mode = -1;         /* decided for the current frame: 0 game, 1 menu */
/* diagnostics, reported in the debug log */
static DWORD g_dRec, g_dWorld, g_dFlush, g_dMoved, g_dMenuFrames, g_dGameFrames, g_dCursor;
static float g_dBefore[4], g_dAfter[4]; static int g_dHave;
/* screen fingerprint: the set of (caller, material) pairs of UI drawn in a frame */
#define MAXSIG 96
static DWORD g_sigPair[MAXSIG][2]; static int g_nsig;
static DWORD g_sigLast, g_sigStable, g_sigFrame;
#define MAXSEEN 256
static DWORD g_seen[MAXSEEN]; static int g_nseen;
static DWORD g_curSig;              /* fingerprint of the last completed frame */
/* cursor as the game placed it, and where the layout drew it */
static float g_curGX, g_curGY, g_curDX, g_curDY; static int g_curSeen;
static int   g_btn[3];

#include "hover_log.inc"
#include "text_buffer.inc"       /* [Fixes] LongText (experimental): the layout flushed before the renderer draws a full buffer early */

static int near(float a, float b) { float d = a - b; return d > -0.6f && d < 0.6f; }

static void ui_record(const Pending* p) {
    float* v = (float*)p->v;
    int k;
    float W = (float)*EXE_SCREEN_W, H = (float)*EXE_SCREEN_H;
    /* World geometry has rhw < 0.002; flat UI has rhw ~1.0 and UI 3D models
       rhw ~0.33. (Depth is not usable: UI depth is tiny but not exactly 0.) */
    for (k = 0; k < p->n; k++) if (v[k * 8 + 3] < 0.1f) { g_fWorld = 1; g_dWorld++; if (g_cfgLog) hover_world(p); return; }
    if (g_cfgLog) hover_ui(p);
    if (p->caller == C_TILES && p->n == 6) {
        float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
        for (k = 0; k < 6; k++) {
            float x = v[k*8] * 640.0f / W, y = v[k*8+1] * 480.0f / H;
            if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
        }
        if (near(x0, 0) && near(x1, 213.333f) && near(y0, 0) && near(y1, 240)) g_fMenu = 1;     /* 6-tile background */
        if (near(x0, 536.667f) && near(x1, 640) && y1 < 421) {                                  /* right column tile */
            g_fCol = 1;
            /* remember it: the aspect-cap bars are drawn like this tile */
            g_barBucket = p->a0; g_barMat = p->a1; g_barA3 = p->a3; g_barHave = 1;
            g_barU = (v[6] + v[14] + v[22]) / 3.0f; g_barV = (v[7] + v[15] + v[23]) / 3.0f;
        }
        if (near(y0, 420) && near(y1, 480) && x1 - x0 > 150 && x1 - x0 < 300) g_fBar = 1;        /* bottom bar tile */
        if (near(x0, 0) && near(x1, 640) && near(y0, 0) && near(y1, 60)) g_fConv = 1;           /* conversation: top letterbox band */
    }
    g_dRec++;
    {
        int i;
        for (i = 0; i < g_nsig; i++) if (g_sigPair[i][0] == p->caller && g_sigPair[i][1] == p->a1) break;
        if (i == g_nsig && g_nsig < MAXSIG) { g_sigPair[g_nsig][0] = p->caller; g_sigPair[g_nsig][1] = p->a1; g_nsig++; }
    }
    tbf_guard(v, p->n, p->a0, p->a1);   /* text_buffer.inc: nothing of ours moved twice after the renderer restarted a buffer */
    if (g_nui < MAXUI) {
        UiBuf* b = &g_ui[g_nui++];
        b->v = v; b->n = p->n; b->caller = p->caller; b->mat = p->a1; b->bucket = p->a0; b->a3 = p->a3; b->sprite = p->sprite;
        b->cap = (g_capturing && g_ncap > 0 && g_cap[g_ncap - 1].vp == p->v) ? g_ncap - 1 : -1;
    }
}

/* record the layout decision for one UI buffer in the frame capture */
static void ui_note(const UiBuf* b, char how, char kind) {
    Cap* c; int k;
    if (b->cap < 0) return;
    c = &g_cap[b->cap];
    if (c->how && c->how != how) how = '*';            /* quads of one buffer got different rules */
    c->how = how; c->kind = kind;
    c->ax0 = c->ay0 = 1e30f; c->ax1 = c->ay1 = -1e30f;
    for (k = 0; k < b->n; k++) {
        float x = b->v[k*8], y = b->v[k*8+1];
        if (x < c->ax0) c->ax0 = x; if (x > c->ax1) c->ax1 = x; if (y < c->ay0) c->ay0 = y; if (y > c->ay1) c->ay1 = y;
    }
}

/* x mappings, screen px -> screen px */
static float g_W, g_H, g_sx, g_s, g_off;
static float g_capL, g_capR;          /* visible area: 0..W, or the centered MaxAspect area */
static float map_center(float x) { return g_off + (x / g_sx) * g_s; }
static float map_right(float x)  { return g_capR - (640.0f - x / g_sx) * g_s; }
static float map_left(float x)   { return g_capL + (x / g_sx) * g_s; }               /* mirror of map_right: kept at its distance from the left edge */
static float map_capfit(float x) { return g_capL + x * (g_capR - g_capL) / g_W; }   /* stretched HUD inside the cap */

static int ui_how(float x0, float x1, float y0, float y1, int menu, int col, int bar) {
    float x0c = x0 / g_sx, cyc = (y0 + y1) * 0.5f / g_s;
    int hudCol = x0c >= 536.0f && y1 / g_s <= 421.0f, hudBar = cyc >= 405.0f;
    (void)x1;
    if (!g_cfgLayout)                  /* original stretched UI, only squeezed into the aspect cap */
        return g_capped && (menu || (col && hudCol) || (bar && hudBar)) ? 3 : 0;
    if (menu) return 1;                                            /* pillarbox */
    /* HudLayout: where the two HUD parts go (1 = centered, 2 = right edge) */
    if (col && x0c >= 536.0f && y1 / g_s <= 421.0f)               /* right action column */
        return g_cfgHud == HUD_SPLIT || g_cfgHud == HUD_RIGHT ? 2 : g_cfgHud == HUD_CENTER ? 1 : g_capped ? 3 : 0;
    if (bar && cyc >= 405.0f)                                      /* bottom bar */
        return g_cfgHud == HUD_RIGHT ? 2 : g_cfgHud == HUD_SPLIT || g_cfgHud == HUD_CENTER ? 1 : g_capped ? 3 : 0;
    return 0;
}

static float ui_map(int how, float x) { return how == 1 ? map_center(x) : how == 2 ? map_right(x) : how == 3 ? map_capfit(x) : x; }

/* Widescreen bar (wide_hud.inc): on with Hud=extended (g_cfgWideBar, g_cfgHud = right), Layout on, the texture built, and room
   for the 1024-texel bar inside the visible area (16:9 or wider; at 16:10 the game's bar stays).
   Sets the frame's geometry: g_whT = screen px per texel (3.75 at 4K), g_whL0 = left edge of the
   game's bar as Hud=right draws it, g_whLn = left edge of the wide bar (0 at 16:9). Needs ui_geom(). */
static float g_whT, g_whL0, g_whLn;
static int wh_active(void) {
    if (!g_cfgWideBar || !g_whReady || !g_uiOn || !g_cfgLayout || g_cfgHud != HUD_RIGHT) return 0;
    if (g_W * 3.0f <= g_H * 4.0f + 1.0f) return 0;
    g_whT = 640.0f * g_s / 768.0f;
    g_whL0 = g_capR - 768.0f * g_whT;
    g_whLn = g_capR - 1024.0f * g_whT;
    return g_whLn >= g_capL - 0.5f;
}
/* screen x as Hud=right draws it -> screen x on the wide bar, and back */
static float wh_fwd(float X) { return g_whLn + wh_o2n((X - g_whL0) / g_whT) * g_whT; }
static float wh_inv(float X) { return g_whL0 + wh_n2o((X - g_whLn) / g_whT) * g_whT; }

/* Inverse of ui_map: screen x where the layout drew something -> screen x
   where the game has it (its original stretched position). */
static float ui_unmap(int how, float X) {
    return how == 1 ? (X - g_off) / g_s * g_sx
         : how == 2 ? (640.0f - (g_capR - X) / g_s) * g_sx
         : how == 3 ? g_capL >= g_capR ? X : (X - g_capL) * g_W / (g_capR - g_capL)
         : X;
}

/* Conversation screen (2026-11-26): the game draws the NPC portrait (sprite 0x4A9195, its own
   material per NPC, 144 x 144 canvas units at x 470.5-614.5, y 19.1-163.1, gold frame included)
   and the dialogue box (0x456ABD, right edge at 467.2) with its text right-aligned in it, at
   canvas positions: on a 16:9 screen the portrait is stretched 4:3 -> 16:9 (864 x 648 at 4K).
   Text and box are sized in screen pixels (not stretched), only placed by the canvas.
   With Layout on, the portrait keeps its square shape and goes to the top right as the HUD's
   right edge does (map_right; centred with HudLayout=center), and the box with its text moves
   by the same amount as the portrait's left edge, so the gap between them stays. */
static int ui_conv_portrait(float x0, float x1, float y0, float y1) {
    float a = x0 / g_sx, b = x1 / g_sx, c = y0 / g_s, d = y1 / g_s;
    if (a > 465.0f && a < 476.0f && b > 609.0f && b < 620.0f && c > 14.0f && c < 25.0f && d > 157.0f && d < 169.0f) return 1;
    /* street talk (guards and passers-by, no letterbox; session 28448): the same 144 x 144 portrait
       at canvas 363.8-507.8 x 32-176, the dialogue box's right edge at 360.5, 3.3 units left of it */
    if (a > 358.0f && a < 369.0f && b > 502.0f && b < 513.0f && c > 27.0f && c < 37.0f && d > 171.0f && d < 181.0f) return 2;
    /* the player's own portrait (user, 2026-11-30, opening cutscene, session 7332): the same 144 x 144
       sprite on the left, canvas 12.7-156.7 x 19.1-163.1, its dialogue box to the right from 159.8 */
    if (a > 7.0f && a < 18.0f && b > 151.0f && b < 162.0f && c > 14.0f && c < 25.0f && d > 157.0f && d < 169.0f) return 3;
    return 0;
}
/* Street talk: the portrait is squared around its centre, which goes where it is in the 4:3 picture
   (map_center), and the box beside it moves by the same amount as the portrait's left edge, so the
   gap stays. The portrait is drawn after the box, so ui_flush looks for it first (this frame), else
   uses the last one seen within CONV_HOLD_FRAMES (the game skips it for a frame on each new line). */
static float g_strA, g_strB, g_strH;   /* last street portrait: left, right, height (screen px) */
static unsigned g_strFrame; static int g_strHave;
static float ui_street_left(void) { return map_center((g_strA + g_strB) * 0.5f) - g_strH * 0.5f; }
static float ui_conv_map(float x) { return g_cfgHud == HUD_CENTER ? map_center(x) : map_right(x); }
/* the player's portrait (left): squared at the top left, as the NPC's goes to the top right */
static float ui_conv_mapL(float x) { return g_cfgHud == HUD_CENTER ? map_center(x) : map_left(x); }
static int   g_convSide;                /* whose portrait the conversation shows: 1 the NPC's (right), 3 the player's (left), 0 not seen */

/* screen geometry for this frame: scales, 4:3 offset, MaxAspect area */
static void ui_geom(void) {
    g_W = (float)*EXE_SCREEN_W; g_H = (float)*EXE_SCREEN_H;
    g_sx = g_W / 640.0f; g_s = g_H / 480.0f; g_off = (g_W - 640.0f * g_s) * 0.5f;
    g_capL = 0; g_capR = g_W; g_capped = 0;
    if (g_cfgMaxAspect > 0 && g_W > g_H * g_cfgMaxAspect + 1.0f) {     /* screen wider than the cap */
        float wc = g_H * g_cfgMaxAspect;
        g_capL = (g_W - wc) * 0.5f; g_capR = g_capL + wc; g_capped = 1;
    }
}

/* Gameplay HUD click mapping (groundwork for step 2, also used by the debug
   log). Which HUD part the layout drew at screen point (X,Y), and the x where
   the game has that point: the game still hit-tests the HUD at its original
   stretched position. y is never moved. Returns 0 = no HUD drawn there
   (world), 1 = bottom bar, 2 = right column; *gx = the game's x (X for 0).
   col/bar: whether those HUD parts are on screen. Uses ui_how(), so it follows
   HudLayout, Layout and MaxAspect exactly like the drawing does. Rigid
   sprites are moved by their centre, so inside one the result can be off by
   up to a quarter of its half-width (a few px); art tiles map exactly. */
static int ui_hud_aim(float X, float Y, int col, int bar, float* gx) {
    float yc;
    *gx = X;
    ui_geom();
    yc = Y / g_s;
    if (g_W * 3.0f <= g_H * 4.0f + 1.0f) {                  /* 4:3: nothing is moved, the parts are where the game draws them
                                                               (2026-12-25: returned 0 before, so HudOpacity never saw the mouse over the HUD) */
        if (col && yc < 420.0f && X >= 536.667f * g_sx && X <= g_W) return 2;
        if (bar && yc >= 405.0f && X >= 0.0f && X <= g_W) return 1;
        return 0;
    }
    if (col && yc < 420.0f) {                               /* same test order as ui_how: column first */
        int how = ui_how(536.667f * g_sx, g_W, 0.0f, 420.0f * g_s, 0, 1, 0);
        if (X >= ui_map(how, 536.667f * g_sx) && X <= ui_map(how, g_W)) { *gx = ui_unmap(how, X); return 2; }
    }
    if (bar && yc >= 405.0f) {
        int how = ui_how(0.0f, g_W, Y, Y, 0, 0, 1);
        if (how == 2 && wh_active()) {                      /* widescreen bar: from its edge to the right edge */
            if (X >= g_whLn && X <= g_capR) { *gx = ui_unmap(how, wh_inv(X)); return 1; }
            return 0;
        }
        if (X >= ui_map(how, 0.0f) && X <= ui_map(how, g_W)) { *gx = ui_unmap(how, X); return 1; }
    }
    return 0;
}

/* ---------------------------------------------------------- HUD mouse (step 2)
   The game hit-tests its HUD at the original stretched positions, in many
   places (one loop per screen). Instead of patching those, the cursor the
   game sees is changed at the one place it is made: in gameplay the game
   reads DirectInput's mouse state (GetDeviceState, 16 bytes) straight into
   its cursor block at 0x3559114 {x, y, z, buttons[4]} and then adds the
   movement to the previous x, y (see DEVLOG). In that call (dinput_mouse.inc)
   the real mouse position is kept here from the raw movement; when it is over
   a drawn HUD part, the game is given the point where the game has that part
   (ui_hud_aim), otherwise the real point. The cursor sprite and the tooltip
   next to it are then drawn at the real position (ui_flush, g_hmDX/DY).
   Over the world inside the game's old HUD area, the game gets the nearest
   point outside it (ui_hud_dead). Menus (where the cursor is drawn where the
   game has it) and HudLayout=stretched are left alone. Right-button camera
   drag: the game puts its cursor back each frame; the movement is passed
   through and the real position kept. */
/* EXE_CURSOR (game cursor x, y at 0x3559114) and EXE_RDRAG (0x6B840C,
   right-drag camera holds the cursor) come from the includer. */
static int   g_hmHave, g_hmRX, g_hmRY, g_hmCX, g_hmCY;  /* real position; game position we last produced */
static float g_hmDX, g_hmDY;       /* real - game, for drawing the cursor and its tooltip */
static int   g_prevMode = -1;      /* last decided mode (g_mode is -1 between frame start and flush) */
/* The in-game settings menu is open (settings_menu.inc sets it each frame; M2d, 2026-12-11): the game
   still reads the mouse and picks the world under its cursor, so over a door or a chest it showed its
   interact cursor over the panel (clicks were already hidden). While set, the game's cursor rests on
   an empty spot of the HUD bar (canvas 153, 478: between the inventory orb and the hit points gauge,
   below every button, tests/data/hud_buttons.txt); the cursor is still drawn at the real mouse
   (g_hmDX/DY), and the game's cursor goes back to the real point when the menu closes. */
static int   g_hmPark;
#define HM_PARK_X 153.0f
#define HM_PARK_Y 478.0f

/* The world now shows where the stretched HUD used to be (beside the moved
   bar, left of the moved column), but the game still has its HUD there:
   its buttons answer (a second "Compass" tooltip left of the bar) and its
   coarse over-HUD test 0x5171E8 (x > 5/6 W with the column, y > 7/8 H)
   blocks world clicks. For a real point over the world, the game is given
   the nearest point outside its own HUD: above the bar line (canvas y 404,
   clear of the bar's ornaments from 405) and left of the column line
   (canvas x 533). Points already outside are unchanged. */
static void ui_hud_dead(int* x, int* y, int col, int bar) {
    float sx = (float)*EXE_SCREEN_W / 640.0f, sy = (float)*EXE_SCREEN_H / 480.0f;
    if (bar && *y >= (int)(405.0f * sy)) *y = (int)(404.0f * sy);
    if (col && *x >= (int)(533.0f * sx) && *y < (int)(420.0f * sy)) *x = (int)(533.0f * sx) - 1;
}

static int ui_hud_mouse_active(void) {
    int mode = g_mode >= 0 ? g_mode : g_prevMode;
    return g_cfgHudMouse && g_uiOn && mode == 0;
}

static void wm_mouse(int* st, int oldx, int oldy);   /* wide_menus.inc */
static int  wm_bar(void);
static float wm_bar_fwd(float X);
static float wm_page_dx(float X, float Y);
static int  g_hmLeft, g_wmLeft;    /* gameplay / a menu with the extended bar was the last to place the cursor (the other one starts from there) */
static int  g_wmRX, g_wmCX;
/* st: the DIMOUSESTATE the game just read (lX, lY, lZ, buttons); old: the game
   cursor before it adds lX, lY. Rewrites lX, lY so the game ends up where it should. */
static void ui_hud_mouse(int* st, int oldx, int oldy) {
    int W = *EXE_SCREEN_W, H = *EXE_SCREEN_H, cx, cy, part; float gx;
    if (!ui_hud_mouse_active() || W * 3 <= H * 4 + 1) { g_hmHave = 0; g_hmDX = g_hmDY = 0; wm_mouse(st, oldx, oldy); return; }
    if (!g_hmHave || oldx != g_hmCX || oldy != g_hmCY) {    /* start, or the game moved its cursor itself */
        g_hmRX = !g_hmHave && g_wmLeft && oldx == g_wmCX ? g_wmRX : oldx; g_hmRY = oldy;
    }
    g_wmLeft = 0; g_hmLeft = 1;
    if ((((unsigned char*)st)[13] & 0x80) && *EXE_RDRAG && !g_hmPark) {   /* right-drag camera: game holds its cursor */
        g_hmCX = oldx; g_hmCY = oldy; g_hmHave = 1;
        return;
    }
    g_hmRX += st[0]; g_hmRY += st[1];
    if (g_hmRX < 0) g_hmRX = 0; if (g_hmRX > W - 1) g_hmRX = W - 1;
    if (g_hmRY < 0) g_hmRY = 0; if (g_hmRY > H - 1) g_hmRY = H - 1;
    if (g_hmPark) { cx = (int)(HM_PARK_X * W / 640.0f); cy = (int)(HM_PARK_Y * H / 480.0f); }   /* settings menu open */
    else {
        part = ui_hud_aim((float)g_hmRX, (float)g_hmRY, g_fCol || g_pCol, g_fBar || g_pBar, &gx);
        cx = part ? (int)(gx + 0.5f) : g_hmRX;
        cy = g_hmRY;
        if (!part) ui_hud_dead(&cx, &cy, g_fCol || g_pCol, g_fBar || g_pBar);
    }
    if (cx < 0) cx = 0; if (cx > W - 1) cx = W - 1;
    st[0] = cx - oldx; st[1] = cy - oldy;
    g_hmCX = cx; g_hmCY = cy; g_hmHave = 1;
    g_hmDX = (float)(g_hmRX - cx); g_hmDY = (float)(g_hmRY - cy);
}

/* forward mapping of one HUD point, for the tests: where the layout draws a
   point the game put at (x,y), treating it as part of a stretched art tile */
__attribute__((unused)) static float ui_hud_place(float x, float y, int col, int bar) {
    ui_geom();
    if (g_W * 3.0f <= g_H * 4.0f + 1.0f) return x;
    {
        int how = ui_how(x, x, y, y, 0, col, bar);
        float X = ui_map(how, x);
        return how == 2 && y / g_s >= 405.0f && wh_active() ? wh_fwd(X) : X;   /* things on the widescreen bar */
    }
}

static int ui_place(float* v, int n, int rigid, int cursor, int menu, int col, int bar) {
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
    int k, how;
    for (k = 0; k < n; k++) {
        float x = v[k*8], y = v[k*8+1];
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    how = ui_how(x0, x1, y0, y1, menu, col, bar);
    if (how) {
        if (rigid) {                                   /* keep shape, move its center */
            float cx = (x0 + x1) * 0.5f, dx = ui_map(how, cx) - cx;
            for (k = 0; k < n; k++) v[k*8] += dx;
            x0 += dx;
        } else {                                       /* drawn stretched: map every vertex */
            for (k = 0; k < n; k++) v[k*8] = ui_map(how, v[k*8]);
            x0 = ui_map(how, x0);
        }
    }
    if (cursor) {
        g_curDX = x0; g_curDY = y0;
        if (g_cfgCursor != 100) {                      /* enlarge around the hotspot (top-left) */
            float f = (float)g_cfgCursor / 100.0f;
            for (k = 0; k < n; k++) { v[k*8] = x0 + (v[k*8] - x0) * f; v[k*8+1] = y0 + (v[k*8+1] - y0) * f; }
        }
    }
    return how;
}

static char how_char(int how, int menu) { return how == 0 ? '-' : how == 2 ? 'R' : menu ? 'M' : 'B'; }

/* UI 3D models (inventory items, column icons) arrive one triangle per
   AddTri. Group touching triangles of the same material into one model and
   move each model as a whole, so it keeps its shape and has no seams.
   The game sizes these models by the screen WIDTH (with square pixels), so on
   a screen wider than 4:3 they come out W/(4H/3) too big next to their slot:
   at 16:9 the inventory apple is 1.34x its size at 1024x768 and covers the
   stack count (DEVLOG 2026-11-24). Each model is therefore also scaled about
   its centre by the local slope of the mapping it is moved by (4H/3W in the
   pillarboxed menus; 1 where nothing is narrowed, e.g. the stretched HUD). */
#include "hud_fade.inc"         /* [Debug] HudFadeTest (developer): the HUD hidden (HUD fade phase 1H) */
#include "item_numbers.inc"     /* [Fixes] ItemNumbers (experimental): prices and counts in front of the 3D items */
static int ui_find(int i) { while (g_ui[i].grp != i) i = g_ui[i].grp = g_ui[g_ui[i].grp].grp; return i; }

static void ui_models(int menu, int col, int bar) {
    int i, j, k;
    for (i = 0; i < g_nui; i++) {
        UiBuf* b = &g_ui[i];
        b->grp = -1;
        if (b->v[3] > 0.99f) continue;                 /* flat UI, not a model */
        b->grp = i;
        b->x0 = b->y0 = 1e30f; b->x1 = b->y1 = -1e30f;
        for (k = 0; k < b->n; k++) {
            float x = b->v[k*8], y = b->v[k*8+1];
            if (x < b->x0) b->x0 = x; if (x > b->x1) b->x1 = x; if (y < b->y0) b->y0 = y; if (y > b->y1) b->y1 = y;
        }
    }
    for (i = 0; i < g_nui; i++) {
        if (g_ui[i].grp < 0) continue;
        for (j = i + 1; j < g_nui; j++) {
            UiBuf *a = &g_ui[i], *b = &g_ui[j];
            if (b->grp < 0 || a->mat != b->mat || a->caller != b->caller) continue;
            if (a->x0 > b->x1 + 4 || b->x0 > a->x1 + 4 || a->y0 > b->y1 + 4 || b->y0 > a->y1 + 4) continue;
            { int ra = ui_find(i), rb = ui_find(j); if (ra != rb) g_ui[rb].grp = ra; }
        }
    }
    for (i = 0; i < g_nui; i++) {                      /* group bounds into the root */
        int r;
        if (g_ui[i].grp < 0) continue;
        r = ui_find(i);
        if (r == i) continue;
        if (g_ui[i].x0 < g_ui[r].x0) g_ui[r].x0 = g_ui[i].x0; if (g_ui[i].x1 > g_ui[r].x1) g_ui[r].x1 = g_ui[i].x1;
        if (g_ui[i].y0 < g_ui[r].y0) g_ui[r].y0 = g_ui[i].y0; if (g_ui[i].y1 > g_ui[r].y1) g_ui[r].y1 = g_ui[i].y1;
    }
    for (i = 0; i < g_nui; i++) {
        UiBuf* r; int how, hud; float dx;
        if (g_ui[i].grp < 0) continue;
        r = &g_ui[ui_find(i)];
        if (!menu && hf_hide(g_ui[i].v, g_ui[i].n, r->x0, r->y0, r->y1, col, bar)) { ui_note(&g_ui[i], '-', 'H'); continue; }   /* hud_fade.inc */
        hud = !menu && g_hfFade && hf_is_hud(r->x0, r->y0, r->y1, col, bar);   /* hud_fade.inc: see-through, after it is moved */
        how = ui_how(r->x0, r->x1, r->y0, r->y1, menu, col, bar);
        if (how && g_uiOn) {
            float cx = (r->x0 + r->x1) * 0.5f, cy = (r->y0 + r->y1) * 0.5f;
            float f = ui_map(how, cx + 0.5f) - ui_map(how, cx - 0.5f);   /* local slope of the mapping */
            dx = ui_map(how, cx) - cx;
            if (how == 2 && !menu && cy / g_s >= 405.0f && wh_active())  /* a model on the widescreen bar (item in an orb) */
                dx = wh_fwd(cx + dx) - cx;
            if (how == 1 && menu && cy / g_s >= 420.0f && wm_bar()) dx = wm_bar_fwd(cx + dx) - cx;   /* the same on a 16:9 menu's */
            else if (how == 1 && menu) dx += wm_page_dx(cx + dx, cy);    /* with its part of a 16:9 menu drawn in pieces (the spell book's weapon) */
            if (f > 0.999f || f < 0.25f) f = 1.0f;                       /* not narrowed (or nonsense): move only */
            if (menu && r == &g_ui[i]) in_item(cx + dx + (r->x0 - cx) * f, cy + (r->y0 - cy) * f, cx + dx + (r->x1 - cx) * f, cy + (r->y1 - cy) * f);   /* item_numbers.inc */
            for (k = 0; k < g_ui[i].n; k++) {
                float* v = g_ui[i].v + k * 8;
                v[0] = cx + dx + (v[0] - cx) * f;
                v[1] = cy + (v[1] - cy) * f;
            }
        }
        else if (menu && r == &g_ui[i]) in_item(r->x0, r->y0, r->x1, r->y1);
        if (hud) hf_take(g_ui[i].bucket, g_ui[i].mat, g_ui[i].a3, g_ui[i].v, g_ui[i].n);
        ui_note(&g_ui[i], how_char(how, menu), 'D');
    }
}

/* ---------------------------------------------------------- widescreen bar, per flush
   The game's three bar tiles and its gauge fills are taken out (collapsed, as the space quads are) and
   drawn again from WH_SLOT after the flush's other quads: bar first, then the fills (one material
   buffer, so the fills always land on the bar). The bar quad keeps the first tile's depth, colours,
   bucket and draw argument; each fill keeps its own. */
#define WH_MAXFILL 6
static float g_whBarV[48]; static DWORD g_whBarB, g_whBarA3; static int g_whBarHave;
static float g_whFillV[WH_MAXFILL][48]; static DWORD g_whFillB[WH_MAXFILL], g_whFillA3[WH_MAXFILL]; static int g_whNFill;
static DWORD g_whOdd[32][2]; static int g_whNOdd;           /* unknown things seen over the bar (logged once) */
static int g_whState = -1;                                   /* last logged state: 0 off, 1 drawn */

static void wh_collapse(float* e) { int k; for (k = 1; k < 6; k++) { e[k*8] = e[0]; e[k*8+1] = e[1]; } }

static int wh_is_fill(const UiBuf* b, float ax, float bx, float ay, float by) {   /* a gauge fill, as the game drew it */
    float c0 = ax / g_sx, c1 = bx / g_sx, y0 = ay / g_s, y1 = by / g_s;
    return b->caller == C_TILES && b->n == 6 && ((y0 > 430.3f && y0 < 432.3f) || (y0 > 454.8f && y0 < 456.8f)) && y1 - y0 > 14.5f && y1 - y0 < 16.6f &&
           ((c0 > 161.2f && c0 < 164.2f) || (c0 > 353.7f && c0 < 356.7f)) && c1 > c0;
}
static void wh_keep_fill(const UiBuf* b, float* e) {
    int k;
    if (g_whNFill < WH_MAXFILL) {
        for (k = 0; k < 48; k++) ((DWORD*)g_whFillV[g_whNFill])[k] = ((const DWORD*)e)[k];
        g_whFillB[g_whNFill] = b->bucket; g_whFillA3[g_whNFill] = b->a3; g_whNFill++;
    }
    wh_collapse(e);
}

/* a quad of the game's bar (a tile or a gauge fill)? Then keep a copy, collapse it and return 1 */
static int wh_take(const UiBuf* b, float* e, float ax, float bx, float ay, float by) {
    float c0 = ax / g_sx, c1 = bx / g_sx, y0 = ay / g_s, y1 = by / g_s;
    int k;
    if (b->caller != C_TILES) return 0;
    if (near(y0, 420) && near(y1, 480) && c1 - c0 > 150 && c1 - c0 < 300) {          /* a bar tile */
        if (!g_whBarHave) { for (k = 0; k < 48; k++) ((DWORD*)g_whBarV)[k] = ((const DWORD*)e)[k]; g_whBarB = b->bucket; g_whBarA3 = b->a3; g_whBarHave = 1; }
        wh_collapse(e);
        return 1;
    }
    if (wh_is_fill(b, ax, bx, ay, by)) { wh_keep_fill(b, e); return 1; }
    return 0;
}

/* a quad from WH_SLOT whose u, v hold atlas texels (wide_hud.inc): mapped by wh_uv; in the HD layout a bar
   quad crossing column 512 is drawn as two that meet there (the bar is drawn point-sampled: no seam) */
static void wh_draw(DWORD bucket, DWORD a3, const float* t) {
    float v6[48], cmin = 1e30f, cmax = -1e30f, xa = 0, xb = 0, xs;
    int k, part;
    for (k = 0; k < 6; k++) {
        if (t[k*8+6] < cmin) { cmin = t[k*8+6]; xa = t[k*8]; }
        if (t[k*8+6] > cmax) { cmax = t[k*8+6]; xb = t[k*8]; }
    }
    if (g_whK > 1 && t[7] < WH_FILL_TEX_ROW0 - 0.5f && cmin < WH_HALF - 0.01f && cmax > WH_HALF + 0.01f) {
        xs = xa + (WH_HALF - cmin) * (xb - xa) / (cmax - cmin);       /* where column 512 is on screen */
        for (part = 0; part < 2; part++) {
            for (k = 0; k < 48; k++) ((DWORD*)v6)[k] = ((const DWORD*)t)[k];   /* as words: the colour is a NaN as a float */
            for (k = 0; k < 6; k++) {
                float* e = v6 + k*8;
                if (part == 0 ? e[6] > WH_HALF : e[6] < WH_HALF) { e[6] = WH_HALF; e[0] = xs; }
                wh_uv(e[6], e[7], part, &e[6], &e[7]);
            }
            hf_draw_quad(bucket, WH_SLOT, a3, v6);
        }
        return;
    }
    for (k = 0; k < 48; k++) ((DWORD*)v6)[k] = ((const DWORD*)t)[k];
    for (k = 0; k < 6; k++) wh_uv(v6[k*8+6], v6[k*8+7], cmin >= WH_HALF - 0.01f && t[7] < WH_FILL_TEX_ROW0 - 0.5f, &v6[k*8+6], &v6[k*8+7]);
    hf_draw_quad(bucket, WH_SLOT, a3, v6);   /* hud_fade.inc: see-through when asked */
}

/* the wide bar and the fills of this flush, drawn from WH_SLOT */
static void wh_emit(void) {
    float v6[48];
    int f, k;
    if (g_whBarHave) {
        float xm = 0, ym = 0;
        for (k = 0; k < 6; k++) { xm += g_whBarV[k*8] / 6.0f; ym += g_whBarV[k*8+1] / 6.0f; }
        for (k = 0; k < 48; k++) ((DWORD*)v6)[k] = ((const DWORD*)g_whBarV)[k];
        for (k = 0; k < 6; k++) {
            int right = g_whBarV[k*8] > xm, low = g_whBarV[k*8+1] > ym;
            v6[k*8]   = g_whLn + (right ? 1024.0f * g_whT : 0.0f);
            v6[k*8+6] = right ? 1024.0f : 0.0f;                                 /* atlas texels, wh_draw maps them */
            v6[k*8+7] = (float)(WH_BAR_TEX_ROW0 + (low ? 80 : 16));             /* the bar body: rows 16-79 */
        }
        wh_draw(g_whBarB, g_whBarA3, v6);
    }
    for (f = 0; f < g_whNFill; f++) {
        const float* g = g_whFillV[f];
        float x0 = 1e30f, x1 = -1e30f, u0 = 1e30f, u1 = -1e30f, xm, frac, len, n0;
        for (k = 0; k < 6; k++) {
            if (g[k*8] < x0) x0 = g[k*8]; if (g[k*8] > x1) x1 = g[k*8];
            if (g[k*8+6] < u0) u0 = g[k*8+6]; if (g[k*8+6] > u1) u1 = g[k*8+6];
        }
        xm = (x0 + x1) * 0.5f;
        frac = (u1 - u0) * 256.0f / WH_GAME_FILL_W;                 /* the gauge's value, as the game cut its fill */
        if (frac < 0.0f) frac = 0.0f; if (frac > 1.0f) frac = 1.0f;
        len = WH_FILL_W * frac;
        n0 = wh_o2n((map_right(x0) - g_whL0) / g_whT);              /* where the fill starts on the wide bar */
        for (k = 0; k < 48; k++) ((DWORD*)v6)[k] = ((const DWORD*)g)[k];   /* copied as words: the colour is a NaN as a float */
        for (k = 0; k < 6; k++) {
            int right = g[k*8] > xm;
            v6[k*8]   = g_whLn + (n0 + (right ? len : 0.0f)) * g_whT;
            v6[k*8+6] = right ? len : 0.0f;                                     /* atlas texels, wh_draw maps them */
            v6[k*8+7] = WH_FILL_TEX_ROW0 + g[k*8+7] * 256.0f;                   /* the game's rows of tpage77 */
        }
        wh_draw(g_whFillB[f], g_whFillA3[f], v6);
    }
    g_whBarHave = 0; g_whNFill = 0;
}

/* Log=1: something the game draws over the bar that the widescreen bar does not know yet (an item in
   the inventory orb, the right orb unlocked, ...): named once per caller and material */
static void wh_odd(const UiBuf* b, float ax, float bx, float ay, float by) {
    char f[4][32]; int i;
    for (i = 0; i < g_whNOdd; i++) if (g_whOdd[i][0] == b->caller && g_whOdd[i][1] == b->mat) return;
    if (g_whNOdd >= 32) return;
    g_whOdd[g_whNOdd][0] = b->caller; g_whOdd[g_whNOdd][1] = b->mat; g_whNOdd++;
    LOG("widehud: unknown quad over the bar: caller %08X m=%X n=%d at x %s..%s y %s..%s px (where Hud=right puts it; moved with the bar)\r\n", b->caller, b->mat, b->n,
        ftoa(ax, f[0]), ftoa(bx, f[1]), ftoa(ay, f[2]), ftoa(by, f[3]));
}

/* move one element that the game draws on the bar (already placed by ui_place) along the wide bar */
static void wh_shift(const UiBuf* b, float* e, int n, int cursor) {
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f, dx;
    int k;
    for (k = 0; k < n; k++) {
        float x = e[k*8], y = e[k*8+1];
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    if (cursor || (y0 + y1) * 0.5f / g_s < 405.0f) return;
    if (x1 - x0 >= 700.0f * g_whT) {
        /* as wide as the whole bar: no piece of it (e.g. the black band at the start of GAME OVER,
           one frame before the game draws it across the screen): stretched over the wide bar, not shifted */
        for (k = 0; k < n; k++) e[k*8] = wh_fwd(e[k*8]);
        return;
    }
    dx = wh_fwd((x0 + x1) * 0.5f) - (x0 + x1) * 0.5f;
    for (k = 0; k < n; k++) e[k*8] += dx;
    if (g_cfgLog && b->caller != C_TEXT && b->caller != C_HOVER && x0 < g_whL0 + 644.0f * g_whT) {   /* not the column's foot */
        float c0 = x0 - dx, cy0 = y0 / g_s;
        int known = b->caller == C_SPRITE && b->n == 6 && ((cy0 > 404.5f && cy0 < 407.0f) ||                   /* the orb tops */
                    (c0 < g_whL0 + 90.0f * g_whT && cy0 > 409.0f && cy0 < 414.0f));                             /* the compass */
        if (!known) wh_odd(b, x0 - dx, x1 - dx, y0, y1);
    }
}

#include "journal_text.inc"     /* [FontFixes] JournalSpacing (experimental): journal text wrapped at its page's width, the game's letter pitch kept */
#include "text_spacing.inc"     /* [FontFixes] WideTextLines (experimental): one-line text keeps the game's letter pitch */
/* move a glyph of a line of text that ts_place moved as one piece (text_spacing.inc) along the wide bar by its line's anchor
   (g_tsLineX), not by its own centre: the enemy gauge is 1.8 times longer there, and moved each by its centre the enemy's
   name was spread to 1.8 times its spacing ("B R I G A N D", session 28528, 2026-12-24) */
static void wh_line(float* e, int n, int cursor) {
    float y0 = 1e30f, y1 = -1e30f, dx;
    int k;
    for (k = 0; k < n; k++) { float y = e[k*8+1]; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    if (cursor || (y0 + y1) * 0.5f / g_s < 405.0f) return;
    dx = wh_fwd(g_tsLineX) - g_tsLineX;
    for (k = 0; k < n; k++) e[k*8] += dx;
}

#include "text_box.inc"         /* [FontFixes] DescriptionSpacing (experimental): item descriptions wrapped at their width on screen, lines moved by the box's left edge */
#include "scroll_drag.inc"      /* [Interface] DragScrollBar (experimental): the item description's scroll bar dragged with the mouse */
#include "orb_tops.inc"         /* [Fixes] HudOrbTops (experimental): the orb tops drawn from the wide bar's art */
#include "hud_texels.inc"       /* [Fixes] HudTexels, MenuTexels (experimental): HUD and menu tiles sample all their texels */
#include "wide_menus.inc"       /* [Interface] WideMenus (experimental): full-screen menus in 16:9 */
#include "menu_buttons.inc"     /* [Fixes] MenuButtons (experimental): the character screen's - and + in their sockets */
#include "choice_highlight.inc" /* [Interface] ChoiceHighlight (experimental): the chosen conversation reply underlined, the game's hand beside it, the others dimmed */
#include "menu_orbs.inc"        /* [Fixes] MenuHudOrbs (experimental): the bar's orbs on menu screens unsmoothed */
#include "spell_orbs.inc"       /* [Fixes] MenuHudOrbs: the spell book's selected orb from the red tiles, unsmoothed */
#include "hud_compass.inc"      /* [Fixes] HudCompass (experimental): the compass unsmoothed */
#include "options_screen.inc"   /* [Fixes] OptionsScreen: sharp controls and scaled presses */
#include "dialog_boxes.inc"     /* [Fixes] DialogBoxes (experimental): the quit/load dialog box unsmoothed */
#include "thumb_cover.inc"      /* [Fixes] ScrollThumbOnTop (experimental): the scroll thumb over the game's black cover */

#define MAXTIP 16
/* this frame's tooltips, followed by the previous frame's: the game may draw
   a tooltip's text before its box, and tooltips stay put while hovering.
   Fields: 0-3 the box as the game drew it (+4 px, for matching its glyphs),
   4-5 offset dx dy, 6-7 anchor (cursor tip, game coordinates), 8 scale,
   9-10 shift that keeps the scaled box on screen, 11 one-line tooltip at
   the cursor (its text is only the line across the middle of the box: other
   text under the box, e.g. a HUD slot label, is not part of it). A point p
   of the tooltip is drawn at  anchor + offset + (p - anchor) * scale + shift. */
#define TIPF 12
static float g_tip[2 * MAXTIP][TIPF]; static int g_ntip, g_nptip;
static float g_ptip[MAXTIP][TIPF];
static float g_tipAX, g_tipAY; static int g_tipAHave;   /* cursor tip (game coordinates): live cursor, else sprite */
static float g_tipSX, g_tipSY; static int g_tipSHave;   /* last cursor sprite seen (fallback) */
static void tip_apply(const float* t, float* x, float* y) {
    *x = t[6] + t[4] + (*x - t[6]) * t[8] + t[9];
    *y = t[7] + t[5] + (*y - t[7]) * t[8] + t[10];
}
/* Is (x,y) part of tooltip t? Cursor tooltips: their one line of text has
   its glyph centres 21-25 px below the box top (recorded: 610 of 614); other
   text under the box was at 9-10 and 49 px. Accept 14-32 px. */
/* td_file[] indices of the fonts drawn inside cursor tooltips: hbut (tooltips), and mgrn / mred
   (the name of the character under the cursor, e.g. "Shopkeeper", in the same box) */
#define TIP_FONT(f) ((f) == 9 || (f) == 11 || (f) == 12)
static int tip_has(const float* t, float x, float y, int font) {
    if (x < t[0] || x > t[2] || y < t[1] || y > t[3]) return 0;
    /* text of another font under a cursor tooltip (e.g. the COMBO slot label, font 5px) is not its text
       (2026-11-23: with the text hook at 300% the box is 82 px tall and the label fell inside the band below,
       so it moved with the box when the box was moved off the cursor) */
    /* (2026-11-23, later: names of characters under the cursor are mgrn in a cursor tooltip box; left out,
       the box moved above the cursor without its name, and the glyphs past the column edge moved right) */
    if (t[11] && font >= 0 && !TIP_FONT(font)) return 0;
    /* the text line: inside the box less its 14 px margins (14..32 px below the top of a 46 px box;
       taller when the game itself draws larger text, TextHook) */
    return !t[11] || (y >= t[1] + 4.0f + 14.0f && y <= t[3] - 4.0f - 14.0f);
}
static int in_tip(float x, float y, int font) {       /* index of the tooltip containing (x,y), or -1; font: of a glyph, -1 unknown */
    int t;
    for (t = 0; t < g_ntip; t++) if (tip_has(g_tip[t], x, y, font)) return t;
    for (t = 0; t < g_nptip; t++)
        if (tip_has(g_ptip[t], x, y, font)) {
            int k; if (g_ntip >= 2 * MAXTIP) return -1;
            for (k = 0; k < TIPF; k++) g_tip[g_ntip][k] = g_ptip[t][k];
            return g_ntip++;
        }
    return -1;
}
static float g_ftip[MAXTIP][TIPF]; static int g_nftip;    /* collected over the whole frame */

/* SharpCursor. The layout has already checked the original 32 px square.
 * Validate the frame on TPAGE82..84 and keep all placed XY and colour bits.
 * The renderer groups by material, so the cursor needs its own final pass. */
static int g_scHave, g_scLogged;
static DWORD g_scMat, g_scA3;
static float g_scV[48];

static int sc_take(const UiBuf* b, float* e) {
    float u = 256, v = 256;
    int k, mask = 0;
    if (!g_cfgSharpCursor || !SC_AVAILABLE || g_scHave || b->bucket != 2 ||
        b->mat < 0x52 || b->mat > 0x54) return 0;
    for (k = 0; k < 6; k++) {
        float x = e[8*k+6]*256, y = e[8*k+7]*256;
        if (x < u) u = x;
        if (y < v) v = y;
    }
    if (u < 0 || u > 224 || v < 0 || v > 224 || !near(u,32*(int)(u/32+0.5f)) ||
        !near(v,32*(int)(v/32+0.5f))) return 0;
    for (k = 0; k < 6; k++) {
        float x = e[8*k+6]*256, y = e[8*k+7]*256;
        int r = near(x,u+31), d = near(y,v+31);
        if ((!r && !near(x,u)) || (!d && !near(y,v))) return 0;
        mask |= 1 << (r + 2*d);
    }
    if (mask != 15) return 0;
    for (k = 0; k < 48; k++) ((DWORD*)g_scV)[k] = ((DWORD*)e)[k];
    for (k = 0; k < 6; k++) {
        float* q = g_scV + k*8;
        q[6] = (near(q[6]*256,u) ? u : u+32)/256;
        q[7] = (near(q[7]*256,v) ? v : v+32)/256;
    }
    g_scMat = b->mat; g_scA3 = b->a3; g_scHave = 1;
    wh_collapse(e);
    return 1;
}

static void sc_emit(void) {
    if (!g_scHave) return;
    ui_draw_quad(0, g_scMat, g_scA3, g_scV);
    if (g_cfgLog && !(g_scLogged & (1 << (g_scMat-0x52)))) {
        LOG("sharp cursor: material %X, full 32x32 frame in separate pass\r\n", (unsigned)g_scMat);
        g_scLogged |= 1 << (g_scMat-0x52);
    }
    g_scHave = 0;
}

/* the compass (a turning 40 x 40 texel sprite of tpage89, centred on canvas (53.3, 442.5) in gameplay and on the
   inventory screen): the game keeps it square by sizing it from the screen's width scale in both directions, so on a
   screen wider than 4:3 it came out W/H x 3/4 too large in the unstretched orb (user, 2026-12-25: smaller at 2880x2160
   than at 16:9; SBM_21624_001 vs SBM_3656_001, the same orb; captures: 46.5 canvas units down at 4:3, ~62 at 16:9).
   Scaled about its centre by the height's scale over the width's (4.5 / 6 at 3840x2160), before it is placed;
   4:3 unchanged. Then by [Interface] CompassSize (percent of that 4:3 size, 50-200; user, 2026-12-25: "I was getting
   used to the larger compass": 133 % was its size at 16:9 before), at every shape. Returns 1 when it scaled the quad */
static int ui_compass_size(const UiBuf* b, float* e) {
    float cx = 0.0f, cy = 0.0f, k; int j;
    if (b->caller != C_SPRITE || b->n != 6 || b->mat != 0x59u) return 0;
    k = (g_W * 3.0f <= g_H * 4.0f + 1.0f ? 1.0f : g_s / g_sx) * (float)g_cfgCompassSize / 100.0f;
    if (k > 0.9999f && k < 1.0001f) return 0;
    for (j = 0; j < 6; j++) { cx += e[j*8]; cy += e[j*8+1]; }
    cx /= 6.0f; cy /= 6.0f;
    if (cx / g_sx < 49.0f || cx / g_sx > 58.0f || cy / g_s < 439.0f || cy / g_s > 446.0f) return 0;
    for (j = 0; j < 6; j++) { e[j*8] = cx + (e[j*8] - cx) * k; e[j*8+1] = cy + (e[j*8+1] - cy) * k; }
    return 1;
}

static void ui_flush(void) {
    int i, q, menu, col, bar, conv, street, wide;
    if (!g_nui) return;
    ui_geom();
    if (g_fMenu && g_cfgDragScroll) {              /* scroll_drag.inc: the description's scroll thumb, before anything moves it (also at 4:3) */
        int t;
        for (t = 0; t < g_nui; t++) if (g_ui[t].caller == C_SPRITE && g_ui[t].mat == SD_MAT && g_ui[t].n == 6) sd_thumb(g_ui[t].v);
    }
    /* 4:3 or narrower: nothing is re-placed (every mapping is the identity), but the flush still runs: the cursor size,
       SharpCursor, the HUD fade, letter spacing and the hidden space quads all work here (2026-12-25, user at 2880x2160:
       the cursor not enlarged, white lines on description text, HudOpacity doing nothing; the flush returned at 4:3) */

    /* Menu = the full-screen menu background was drawn in this frame. Menus
       always draw it before anything else; gameplay never draws it. (Do not
       wait for world geometry: gameplay flushes the HUD before the world, and
       do not carry the previous frame over: that lags one frame behind.) */
    g_mode = g_fMenu ? 1 : 0;
    menu = g_mode == 1;
    os_begin(menu);
    g_dFlush++;
    if (!g_dHave && menu && g_ui[0].caller == C_TILES && g_ui[0].n == 6) {
        g_dBefore[0] = g_ui[0].v[0]; g_dBefore[1] = g_ui[0].v[8]; g_dBefore[2] = g_ui[0].v[16]; g_dBefore[3] = g_ui[0].v[1];
        g_dHave = 1;
    }
    col = g_fCol || g_pCol;
    bar = g_fBar || g_pBar;
    conv = (g_fConv || g_pConv) && !menu && g_cfgLayout && g_uiOn;
    if (!menu) {                                   /* street talk portrait in this frame? (drawn after its box) */
        int t;
        for (t = 0; t < g_nui; t++) {
            const float* v = g_ui[t].v; int j; float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
            if (g_ui[t].caller != C_SPRITE || g_ui[t].n != 6) continue;
            for (j = 0; j < 6; j++) { if (v[j*8] < x0) x0 = v[j*8]; if (v[j*8] > x1) x1 = v[j*8];
                                      if (v[j*8+1] < y0) y0 = v[j*8+1]; if (v[j*8+1] > y1) y1 = v[j*8+1]; }
            {
                int pk = ui_conv_portrait(x0, x1, y0, y1);
                if (pk == 1 || pk == 3) g_convSide = pk;    /* the box is drawn before its portrait: decide its side first */
                if (pk == 2) { g_strA = x0; g_strB = x1; g_strH = y1 - y0; g_strFrame = g_sigFrame; g_strHave = 1; break; }
            }
        }
    }
    if (!conv) g_convSide = 0;
    street = !menu && g_cfgLayout && g_uiOn && g_strHave && g_sigFrame - g_strFrame <= CONV_HOLD_FRAMES;
    wide = !menu && wh_active();
    g_tsHud = !menu && bar;                         /* text_spacing.inc: the enemy's name on the bar */
    g_tsChar = menu && g_wmScreen[0] == WM_CHARACTER;   /* text_spacing.inc: the stat columns' texts centred on their boxes */
    if (g_cfgLog && g_cfgWideBar && !menu && bar && wide != g_whState) {
        char f[4][32];
        if (wide) LOG("widehud: drawn: bar x %s..%s, %s px per texel (the game's bar began at %s)\r\n", ftoa(g_whLn, f[0]), ftoa(g_capR, f[1]), ftoa(g_whT, f[2]), ftoa(g_whL0, f[3]));
        else LOG("widehud: not drawn (%s)\r\n", !g_whReady ? "texture not ready" : g_cfgHud != HUD_RIGHT ? "needs [Interface] Hud=right" :
                 !g_cfgLayout || !g_uiOn ? "needs [Interface] Layout=1" : "the screen (or MaxAspect) is narrower than 16:9");
        g_whState = wide;
    }

    hf_begin(menu, conv, street);                  /* hud_fade.inc: [Debug] HudFadeTest=0 hides the HUD */
    ui_models(menu, col, bar);

    /* Tooltip boxes drawn next to the cursor, and the text inside them, belong
       to the cursor: box and text move together by one transform.
       Offset: gameplay = the HUD mouse offset (real - game mouse, 0 over the
       world); menus = how the cursor itself is moved (its centre's mapping);
       boxes not at the cursor (fixed panels) = their left edge's mapping.
       Scale (TextScale): only one-line tooltips at the cursor (box 46 px tall,
       top-left within the game's cursor offsets: (-17,-38), (-17,+2),
       (+11,+30), (+11,-10); or, for inventory items, centred on the cursor
       (centre about +2 px) 88 px below it). Corner tooltips scale around the
       cursor tip (the gap grows with the cursor); item tooltips scale around
       their own centre (they stay over the item's cell). Messages in
       gameplay (one line, centred on the screen, e.g. "Box Empty") scale
       around their bottom centre, so they grow upwards above the HUD. Box, glyphs, margins and the gap to the cursor
       all scale around the cursor tip, so the tooltip stays where the game
       puts it relative to the cursor, only bigger; then it is shifted back on
       screen if it sticks out. Multi-line panels are not scaled here (their
       text wraps inside the game's layout code: step 3, later). */
    {
        int t;
        for (t = 0; t < g_nui; t++) {                  /* the cursor tip in this flush, if drawn */
            float* v = g_ui[t].v; float w, h;
            if (g_ui[t].caller != C_SPRITE || g_ui[t].n != 6) continue;
            w = v[8] - v[0]; if (w < 0) w = -w; h = v[17] - v[1]; if (h < 0) h = -h;
            { int j; float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f;
              for (j = 0; j < 6; j++) { if (v[j*8] < x0) x0 = v[j*8]; if (v[j*8] > x1) x1 = v[j*8];
                                        if (v[j*8+1] < y0) y0 = v[j*8+1]; if (v[j*8+1] > y1) y1 = v[j*8+1]; }
              if (x1 - x0 > 31.5f && x1 - x0 < 32.5f && y1 - y0 > 31.5f && y1 - y0 < 32.5f) {
                  g_tipAX = g_tipSX = x0; g_tipAY = g_tipSY = y0; g_tipAHave = g_tipSHave = 1; } }
            (void)w; (void)h;
        }
#ifdef UI_LIVE_CURSOR
        /* In game, read the cursor the game is using this frame. The sprite
           above is often drawn after the tooltip (so it is last frame's) and
           while the mouse moves, especially over the moved HUD where the game
           cursor moves faster than the mouse, last frame's cursor can be far
           enough off that a tooltip is not recognised for a frame (session
           22:41: a small box flashed at the game's own position). The sprite
           is drawn 2 px up and left of the game's cursor value. */
        if (UI_LIVE_CURSOR) { g_tipAX = (float)EXE_CURSOR[0] - 2.0f; g_tipAY = (float)EXE_CURSOR[1] - 2.0f; g_tipAHave = 1; }
#endif
    }
    {
        int t;                     /* g_ntip is reset once per frame, not per flush: */
        for (t = 0; t < g_nui && g_ntip < MAXTIP; t++) {   /* a box and its text can be in different flushes */
            int k; float* v = g_ui[t].v;
            if (g_ui[t].caller != C_HOVER || g_ui[t].n % 6) continue;
            for (k = 0; k < g_ui[t].n && g_ntip < MAXTIP; k += 6) {
                float ax = 1e30f, bx = -1e30f, ay = 1e30f, by = -1e30f; int j;
                for (j = k; j < k + 6; j++) {
                    float x = v[j*8], y = v[j*8+1];
                    if (x < ax) ax = x; if (x > bx) bx = x; if (y < ay) ay = y; if (y > by) by = y;
                }
                /* off-screen helper quad; but a tooltip box at the cursor that the game let run past the left edge
                   (the cursor at the far left of a 16:9 menu, 2026-12-17: box and text came apart) is a tooltip */
                if (ax < 0 && !(menu && wm_bar() && bx > 0 && g_tipAHave && ax - g_tipAX > -30.0f && ax - g_tipAX < 30.0f)) continue;
                {
                    int slot = g_ntip, t2;               /* same box already listed (copied from the last frame)? update it */
                    float* tp;
                    for (t2 = 0; t2 < g_ntip; t2++)
                        if (g_tip[t2][0] == ax - 4 && g_tip[t2][1] == ay - 4 && g_tip[t2][2] == bx + 4 && g_tip[t2][3] == by + 4) { slot = t2; break; }
                    tp = g_tip[slot];
                    float sc = g_cfgText / 100.0f, anx = g_tipAX, any_ = g_tipAY;
                    int corner = 0, centred = 0, pass;
                    float barTip = 0.0f;
                    /* one line: 46 px (18 px text + 2 x 14), plus the text's growth when the
                       game draws it larger itself (g_gts, TextHook) */
                    int oneLine = by - ay > 40.0f && by - ay < 52.0f + 20.0f * (g_gts - 1.0f);
                    int atCursor;
                    for (pass = 0; pass < 2 && !corner && !centred; pass++) {   /* live cursor, then the sprite */
                        float ox, oy, mx;
                        if (pass) { if (!g_tipSHave) break; anx = g_tipSX; any_ = g_tipSY; }
                        ox = ax - anx; oy = ay - any_;
                        mx = (ax + bx) * 0.5f - anx;           /* inventory items: box centred under the cursor */
                        corner = ox > -30.0f && ox < 30.0f && oy > -50.0f - 24.0f * (g_gts - 1.0f) && oy < 40.0f;
                        centred = !corner && mx > -8.0f && mx < 12.0f && oy > 70.0f && oy < 110.0f;
                    }
                    atCursor = g_tipAHave && oneLine && (corner || centred);
                    /* messages (chest contents, doors): one line, centred on the screen, just above the HUD */
                    float sc2 = (ax + bx) * 0.5f - g_W * 0.5f;
                    int message = !menu && !atCursor && oneLine && sc2 > -3.0f && sc2 < 3.0f;
                    /* the journal's "A new quest has been added to your journal." (session 2184): same place
                       just above the HUD, but the game centres it on the view left of the HUD column (canvas
                       ~269, not 320), so it sat 305 px left of the screen centre at 4K. With Layout on it is
                       treated as a message and centred on the screen like the others (over the HUD bar). */
                    float mcx = (ax + bx) * 0.5f / g_sx;
                    int offMsg = !menu && !atCursor && oneLine && !message && by / g_s > 400.0f && by / g_s < 414.0f && mcx > 255.0f && mcx < 285.0f;
                    if (offMsg) message = 1;
                    tp[0] = ax - 4; tp[1] = ay - 4; tp[2] = bx + 4; tp[3] = by + 4;
                    tp[6] = anx; tp[7] = any_; tp[9] = tp[10] = 0; tp[11] = (float)atCursor;
                    if (message) {                         /* grow upwards from the bottom centre, so the */
                        tp[6] = (ax + bx) * 0.5f;          /* message stays just above the HUD (session   */
                        tp[7] = by; tp[11] = 1.0f;         /* 22:18); its text is the line in the middle  */
                    }
                    if (atCursor && centred) {             /* item tooltips grow around their own centre: */
                        tp[6] = (ax + bx) * 0.5f;          /* the game puts them over the item's cell, 88 px */
                        tp[7] = (ay + by) * 0.5f;          /* below the cursor; scaling that gap moved them  */
                    }                                      /* into the cell below (session 21:58)            */
                    tp[8] = (atCursor || message) && g_uiOn && g_cfgText != 100 ? sc : 1.0f;
                    if (menu) {
                        float c = atCursor ? anx + 16.0f : ax;       /* follow the cursor as it is moved */
                        tp[4] = g_cfgLayout ? map_center(c) - c : g_capped ? map_capfit(c) - c : 0.0f;
                        tp[5] = 0;
                        if (g_tipAHave && (corner || centred) && (barTip = wm_tip_off()) != 0.0f)   /* wide_menus.inc: over the extended bar */
                            tp[4] = map_center(anx + 16.0f) - (anx + 16.0f) + barTip;
                    } else { tp[4] = atCursor ? g_hmDX : 0.0f; tp[5] = atCursor ? g_hmDY : 0.0f; }   /* fixed boxes stay put */
                    if (offMsg && g_cfgLayout && g_uiOn) tp[4] = g_W * 0.5f - (ax + bx) * 0.5f;     /* re-centred (see offMsg) */
                    if (conv && !atCursor && g_convSide != 3 && bx / g_sx > 440.0f && bx / g_sx < 480.0f && by / g_s < 200.0f)
                        tp[4] = ui_conv_map(bx) - bx;     /* conversation: the dialogue box follows the portrait */
                    else if (conv && !atCursor && g_convSide == 3 && ax / g_sx > 150.0f && ax / g_sx < 170.0f && by / g_s < 200.0f)
                        tp[4] = ui_conv_mapL(ax) - ax;    /* the player speaking: the box (right of the portrait) follows it to the left */
                    else if (street && !atCursor && bx / g_sx > 355.0f && bx / g_sx < 366.0f && by / g_s < 200.0f)
                        tp[4] = ui_street_left() - g_strA; /* street talk: the box follows the portrait's left edge */
                    if (atCursor && g_uiOn) {
                        /* never over the cursor (2026-11-23: with larger text the game's box, placed at a
                           fixed offset for its 46 px height, grew down over the 200% cursor). Cursor sprite:
                           32 x 32 with its top-left at (anx, any_), enlarged by CursorSize around that corner;
                           cursor and box get the same layout shift (tp[4], tp[5]), so compare before it.
                           Corner tooltips go above the cursor (below if there is no room), item tooltips
                           below it (above if there is no room). */
                        float cs = (float)g_cfgCursor / 100.0f, gap = 6.0f;
                        float cx0 = anx, cy0 = any_, cx1 = cx0 + 32.0f * cs, cy1 = cy0 + 32.0f * cs;
                        float x0 = tp[6] + (ax - tp[6]) * tp[8], x1 = tp[6] + (bx - tp[6]) * tp[8];
                        float y0 = tp[7] + (ay - tp[7]) * tp[8], y1 = tp[7] + (by - tp[7]) * tp[8];
                        if (x0 < cx1 && x1 > cx0 && y0 < cy1 && y1 > cy0) {
                            float up = (cy0 - gap) - y1, down = (cy1 + gap) - y0;
                            if (centred) tp[10] = y1 + down <= g_H ? down : up;
                            else tp[10] = y0 + up >= 0.0f ? up : down;
                        }
                    }
                    if (tp[8] != 1.0f || tp[10] != 0.0f || barTip != 0.0f) {     /* keep the box on screen (menus: in the menu area) */
                        float x0 = ax, y0 = ay, x1 = bx, y1 = by;
                        float L = menu ? (g_cfgLayout ? map_center(0.0f) : g_capL) : 0.0f;
                        float R = menu ? (g_cfgLayout ? map_center(g_W) : g_capR) : g_W;
                        if (barTip != 0.0f) { L = g_capL; R = g_capR; }
                        tip_apply(tp, &x0, &y0); tip_apply(tp, &x1, &y1);
                        if (x1 > R) tp[9] += R - x1; else if (x0 < L) tp[9] += L - x0;
                        if (y1 > g_H) tp[10] += g_H - y1; else if (y0 < 0) tp[10] += -y0;
                    }
                    if (g_nftip < MAXTIP) { int k3; for (k3 = 0; k3 < TIPF; k3++) g_ftip[g_nftip][k3] = tp[k3]; g_nftip++; }
                    if (slot == g_ntip) g_ntip++;
                }
            }
        }
    }

    for (i = 0; i < g_nui; i++) {
        float* v = g_ui[i].v;
        int n = g_ui[i].n;
        DWORD c = g_ui[i].caller;
        if (v[3] <= 0.99f) continue;               /* UI 3D model: done by ui_models */
        if (!g_uiOn) { ui_note(&g_ui[i], '-', '-'); continue; }   /* logging only */
        if (n % 6) {                               /* not quads: whole buffer is one element */
            int how, hud;
            {   float x0 = 1e30f, y0 = 1e30f, y1 = -1e30f; int k;
                for (k = 0; k < n; k++) { if (v[k*8] < x0) x0 = v[k*8]; if (v[k*8+1] < y0) y0 = v[k*8+1]; if (v[k*8+1] > y1) y1 = v[k*8+1]; }
                if (hf_hide(v, n, x0, y0, y1, col, bar)) { ui_note(&g_ui[i], '-', 'H'); continue; }   /* hud_fade.inc */
                hud = g_hfFade && hf_is_hud(x0, y0, y1, col, bar);
            }
            how = ui_place(v, n, 1, 0, menu, col, bar);
            if (wide && how == 2) wh_shift(&g_ui[i], v, n, 0);
            if (menu) wm_bar_shift(c, v, n);
            if (hud) hf_take(g_ui[i].bucket, g_ui[i].mat, g_ui[i].a3, v, n);   /* hud_fade.inc: see-through */
            ui_note(&g_ui[i], how_char(how, menu), 'G');
            continue;
        }
        for (q = 0; q < n; q += 6) {               /* one quad per element */
            float* e = v + q * 8;
            float w = 0, h = 0; int k; float ax = 1e30f, bx = -1e30f, ay = 1e30f, by = -1e30f;
            int rigid, cursor, hudq;
            for (k = 0; k < 6; k++) {
                float x = e[k*8], y = e[k*8+1];
                if (x < ax) ax = x; if (x > bx) bx = x; if (y < ay) ay = y; if (y > by) by = y;
            }
            if (c == C_TEXT && g_ui[i].mat == 0 && g_cfgHideSpaceQuads) {
                /* the game's space characters: material 0 (no glyph) and zero height, but the glyph flush's
                   -1/32 / +1/32 corners make them 1/16 px tall, and Direct3D 7 draws that as a 1 px line above
                   each line of wrapped text (docs/TEXT_SPACE_LINES.md): give every triangle zero area */
                for (k = 1; k < 6; k++) { e[k*8] = e[0]; e[k*8+1] = e[1]; }   /* this quad's 6 vertices only */
                ui_note(&g_ui[i], '-', 'Z');
                continue;
            }
            w = bx - ax; h = by - ay;
            ot_fix_uv(&g_ui[i], e, ay, by);            /* orb_tops.inc: the orb tops 1:1 on the bar's texels (every layout) */
            ht_fix(&g_ui[i], e, ax, bx, ay, by, menu); /* hud_texels.inc: HUD and menu tiles sample all their texels (every layout) */
            lt_fix(&g_ui[i], e, ay, by, menu);         /* hud_texels.inc: the loading screen's lights in their sockets */
            mo_fix(&g_ui[i], e, ax, bx, ay, by, menu); /* menu_orbs.inc: the bar's orbs on menu screens */
            so_fix(&g_ui[i], e, ax, bx, ay, by, menu); /* spell_orbs.inc: the spell book's selected orb */
            mb_fix(&g_ui[i], e, ax, bx, ay, by, menu); /* menu_buttons.inc: the character screen's - and + */
            if (ui_compass_size(&g_ui[i], e)) {         /* the compass at its 4:3 size (below) */
                ax = 1e30f; bx = -1e30f; ay = 1e30f; by = -1e30f;
                for (k = 0; k < 6; k++) { float x = e[k*8], y = e[k*8+1]; if (x < ax) ax = x; if (x > bx) bx = x; if (y < ay) ay = y; if (y > by) by = y; }
                w = bx - ax; h = by - ay;
            }
            hc_fix(&g_ui[i], e, ax, bx, ay, by);         /* hud_compass.inc: the compass */
            if (!os_control(i)) db_fix(&g_ui[i], e, ax, bx, ay, by, menu); /* dialog_boxes.inc: the quit/load dialog box */
            tc_fix(&g_ui[i], e, ax, bx, ay, by, menu); /* thumb_cover.inc: the black cover in the scroll track */
            if (!menu && wh_is_fill(&g_ui[i], ax, bx, ay, by)) hf_fill(ax, bx, ay);   /* hud_fade.inc: enemy gauge, health and mana: signs of a fight */
            if (wide && wh_take(&g_ui[i], e, ax, bx, ay, by)) { ui_note(&g_ui[i], 'W', 'S'); g_dMoved++; continue; }   /* drawn again by wh_emit */
            if (menu && wm_take_fill(&g_ui[i], e, ax, bx, ay, by)) { ui_note(&g_ui[i], 'W', 'S'); g_dMoved++; continue; }   /* wide_menus.inc: drawn again over the extended bar */
            if (menu && wm_fade(c, n, ax, bx, ay, by)) { ui_note(&g_ui[i], '-', 'S'); continue; }   /* wide_menus.inc: the fade covers the strips too */
            cursor = c == C_SPRITE && n == 6 && w > 31.5f && w < 32.5f && h > 31.5f && h < 32.5f;
            rigid  = c == C_TEXT || cursor || (c == C_SPRITE && n == 6 && w - h < 1.0f && h - w < 1.0f);
            if (cursor) { g_curGX = ax; g_curGY = ay; g_curSeen = 1; }
            if (!menu && c == C_SPRITE && n == 6 && w > 0.0f && street && ui_conv_portrait(ax, bx, ay, by) == 2) {
                float L = ui_street_left(), f = h / w;      /* square again, centre where it is in the 4:3 picture */
                for (k = 0; k < 6; k++) e[k*8] = L + (e[k*8] - ax) * f;
                ui_note(&g_ui[i], how_char(1, 0), 'G');
                g_dMoved++;
                continue;
            }
            if (!menu && c == C_SPRITE && n == 6 && w > 0.0f && (ui_conv_portrait(ax, bx, ay, by) & 1)) {   /* 1 the NPC's, 3 the player's */
                int left = ui_conv_portrait(ax, bx, ay, by) == 3;
                g_fPort = 1;
                if (conv) {
                    float R = ui_conv_map(bx), L = ui_conv_mapL(ax), f = h / w;   /* square again: the NPC's right edge where the HUD's */
                                                                                  /* would be, the player's left edge mirrored */
                    for (k = 0; k < 6; k++) e[k*8] = left ? L + (e[k*8] - ax) * f : R - (bx - e[k*8]) * f;
                    ui_note(&g_ui[i], how_char(g_cfgHud == HUD_CENTER ? 1 : 2, 0), 'G');
                    g_dMoved++;
                    continue;
                }
            }
            /* tooltips and their text: one rigid offset per tooltip (see above) */
            {
                int font = -1, tip;
                if (c == C_TEXT) {                     /* which font: the glyph's texture corner (min tu, tv) */
                    float tu = 1e30f, tv = 1e30f; int k4;
                    for (k4 = 0; k4 < 6; k4++) { if (e[k4*8+6] < tu) tu = e[k4*8+6]; if (e[k4*8+7] < tv) tv = e[k4*8+7]; }
                    font = tx_glyph_font((int)g_ui[i].mat, (int)(tu * 256.0f + 0.25f), (int)(tv * 256.0f + 0.25f));   /* texel / 256, with or without a half-texel offset */
                }
                tip = (c == C_HOVER && (ax >= 0 || (menu && bx > 0 && wm_bar()))) ? in_tip((ax + bx) * 0.5f, (ay + by) * 0.5f, -1)
                    : c == C_TEXT && !ts_not_tip(ax, ay) ? in_tip((ax + bx) * 0.5f, (ay + by) * 0.5f, font) : -1;   /* text_spacing.inc */
                if (tip >= 0) {
                    int k2; const float* tp = g_tip[tip];
                    for (k2 = 0; k2 < 6; k2++) tip_apply(tp, &e[k2*8], &e[k2*8+1]);
                    ui_note(&g_ui[i], tp[4] != 0.0f || tp[5] != 0.0f || tp[8] != 1.0f ? how_char(1, menu) : '-', 'T');
                    continue;
                }
            }
            if (!cursor && hf_hide(e, 6, ax, ay, by, col, bar)) { ui_note(&g_ui[i], '-', 'H'); continue; }   /* hud_fade.inc: tooltips and messages are kept above */
            hudq = !cursor && g_hfFade && hf_is_hud(ax, ay, by, col, bar);   /* hud_fade.inc: see-through, once placed */
            /* gameplay cursor: never anchored, it follows the real mouse
               (the world is picked at the true mouse position) */
            {
                int free = !menu && cursor, how, tsp = 0, tsl = 0;
                if (free && (g_hmDX != 0.0f || g_hmDY != 0.0f)) {        /* drawn at the real mouse */
                    int k3; for (k3 = 0; k3 < 6; k3++) { e[k3*8] += g_hmDX; e[k3*8+1] += g_hmDY; }
                }
                {   /* text_spacing.inc ([FontFixes] WideTextLines): one-line text moved as one line, the game's pitch kept */
                    int th = c == C_TEXT ? ui_how(ax, bx, ay, by, menu, free ? 0 : col, free ? 0 : bar) : 0;
                    if (c == C_TEXT) ts_quad(ax, bx, ay, by, th);
                    tsp = c == C_TEXT && (bx_place(e, ax, bx, ay, by, th) || (tsl = ts_place(e, ax, ay, th)));
                    how = tsp ? th : ui_place(e, 6, rigid, cursor, menu, free ? 0 : col, free ? 0 : bar);
                }
                if (wide && how == 2) {                     /* on the widescreen bar */
                    if (tsl) wh_line(e, 6, cursor);         /* a line of text (the enemy's name): as one piece, its spacing kept */
                    else wh_shift(&g_ui[i], e, 6, cursor);
                }
                if (wide && how == 2 && ot_take(&g_ui[i], e)) { ui_note(&g_ui[i], 'W', 'O'); g_dMoved++; continue; }   /* orb_tops.inc */
                if (menu && !cursor) wm_bar_shift(c, e, 6); /* wide_menus.inc: on the extended bar */
                if (menu && !cursor && !tsp) wm_page_shift(e, 6);   /* wide_menus.inc: with its part of a 16:9 menu drawn in pieces (text the text code placed: there) */
                if (menu && c == C_TEXT) {
                    os_label(e, ax, bx, ay, by);
                    db_label(e, ax, bx, ay, by);
                }
                if (menu && c == C_TEXT) in_text(e);        /* item_numbers.inc: in front of the item it meets */
                if (menu && cursor) wm_cursor(e);          /* wide_menus.inc: at the real mouse, also over the strips */
                if (menu) wm_note(&g_ui[i], e);             /* wide_menus.inc: the background tiles, as placed */
                if (menu && so_keep(e, &g_ui[i])) { ui_note(&g_ui[i], how_char(how, menu), 'O'); g_dMoved++; continue; }   /* spell_orbs.inc */
                if (menu && mo_keep(e, &g_ui[i])) { ui_note(&g_ui[i], how_char(how, menu), 'O'); g_dMoved++; continue; }   /* menu_orbs.inc */
                if (menu && mb_keep(e, &g_ui[i])) { ui_note(&g_ui[i], how_char(how, menu), 'O'); g_dMoved++; continue; }   /* menu_buttons.inc */
                if (hc_keep(e, &g_ui[i])) { ui_note(&g_ui[i], how_char(how, menu), 'O'); g_dMoved++; continue; }           /* hud_compass.inc */
                if (tc_keep(e)) { ui_note(&g_ui[i], how_char(how, menu), 'O'); g_dMoved++; continue; }                     /* thumb_cover.inc */
                if (!wide && ot_keep(e)) { ui_note(&g_ui[i], how_char(how, menu), 'O'); g_dMoved++; continue; }      /* orb_tops.inc: in the bar's bucket */
                ui_note(&g_ui[i], how_char(how, menu), cursor ? 'C' : rigid ? 'G' : 'S');
                if (hudq) hf_take(g_ui[i].bucket, g_ui[i].mat, g_ui[i].a3, e, 6);
                if (cursor) {
                    int sharp = sc_take(&g_ui[i], e);
#ifdef UI_CURSOR_HOOK
                    UI_CURSOR_HOOK(sharp ? g_scV : e, sharp ? 0 : g_ui[i].bucket, g_ui[i].mat, g_ui[i].a3);
#else
                    (void)sharp;
#endif
                }
            }
            g_dMoved++; if (cursor) g_dCursor++;
        }
    }
    if (g_hfHide) { g_whBarHave = 0; g_whNFill = 0; g_otN = 0; g_otBarHave = 0; g_hcHave = 0; }   /* hud_fade.inc: our HUD quads (bar, fills, orb tops, compass) dropped */
    if (wide) wh_emit();                           /* the widescreen bar and its fills, after the flush's quads */
    wm_emit();                                     /* 16:9 menus (wide_menus.inc): strips and patches, over the background tiles only */
    cu_emit(conv || street);                       /* the chosen conversation reply highlighted (choice_highlight.inc) */
    ot_emit();                                     /* the orb tops (orb_tops.inc), in the bar's bucket */
    mb_emit();                                     /* the character screen's - and + (menu_buttons.inc) */
    mo_emit();                                     /* the bar's orbs on menu screens (menu_orbs.inc), in the background's bucket */
    so_emit();                                     /* the spell book's selected orb (spell_orbs.inc), in the background's bucket */
    hc_emit();                                     /* the compass (hud_compass.inc), after the orb tops: drawn over them */
    os_emit();                                     /* before the optional Quit overlay */
    db_emit();                                     /* the quit/load dialog box (dialog_boxes.inc), in the background's bucket */
    tc_emit();                                     /* the scroll track's black cover (thumb_cover.inc), in the background's bucket */
    ts_report(g_capturing);                        /* text_spacing.inc (log) */
    if (g_capped && !menu && !g_barsDone && g_barHave && g_uiOn) {
        ui_draw_bars(0, g_capL, g_capR, g_W, g_H, g_barBucket, g_barMat, g_barA3, g_barU, g_barV);
        g_barsDone = 1;
    }
    if (g_dHave == 1) {
        g_dAfter[0] = g_ui[0].v[0]; g_dAfter[1] = g_ui[0].v[8]; g_dAfter[2] = g_ui[0].v[16]; g_dAfter[3] = g_ui[0].v[1];
        g_dHave = 2;
    }
    g_nui = 0;
}

static int g_lastMode = -1;

static DWORD sig_hash(void) {
    int i, j; DWORD h = 2166136261u;
    for (i = 1; i < g_nsig; i++) {                     /* sort pairs so order does not matter */
        DWORD a = g_sigPair[i][0], b = g_sigPair[i][1];
        for (j = i - 1; j >= 0 && (g_sigPair[j][0] > a || (g_sigPair[j][0] == a && g_sigPair[j][1] > b)); j--) {
            g_sigPair[j+1][0] = g_sigPair[j][0]; g_sigPair[j+1][1] = g_sigPair[j][1];
        }
        g_sigPair[j+1][0] = a; g_sigPair[j+1][1] = b;
    }
    for (i = 0; i < g_nsig; i++) { h = (h ^ g_sigPair[i][0]) * 16777619u; h = (h ^ g_sigPair[i][1]) * 16777619u; }
    if (g_fMenu) h ^= 0x4D454E55;
    return h;
}

/* Click diagnostics (Log=1).
   aim:    which HUD part is drawn where the click landed, where the game has
           that point, and where the game actually hit-tests (its cursor).
           "miss" = how far the game's hit-test is from what was clicked on.
   result: what the click did, CLICK_SETTLE frames later (or at the next
           click): mode and screen fingerprint before and after. Tooltips
           are part of the fingerprint, so "screen changed" alone can be a
           tooltip; a mode change is a menu opening or closing. */
#define CLICK_SETTLE 20
static int g_clkPending, g_clkBtn, g_clkMode; static DWORD g_clkFrame, g_clkSig;

__attribute__((noinline)) static void ui_log_aim(float rx, float cx, float cy) {
    char f[7][32]; float gx;
    int part = ui_hud_aim(rx, cy, g_fCol || g_pCol, g_fBar || g_pBar, &gx);
    const char* game = h_region(0, cx, cy);
    LOG("        aim: drawn %s  -> game point (%s,%s) [canvas %s,%s]  game hit-tests (%s,%s) as %s  miss %s px\r\n",
        part == 1 ? "hud-bar" : part == 2 ? "hud-column" : "world",
        ftoa(gx, f[0]), ftoa(cy, f[1]), ftoa(gx * 640.0f / g_W, f[2]), ftoa(cy * 480.0f / g_H, f[3]),
        ftoa(cx, f[4]), ftoa(cy, f[5]), game, ftoa(cx - gx, f[6]));
    if (g_hmHave) LOG("        hud mouse: real (%d,%d), game cursor (%d,%d)\r\n", g_hmRX, g_hmRY, g_hmCX, g_hmCY);
}

__attribute__((noinline)) static void ui_click_result(void) {
    int mode = g_mode >= 0 ? g_mode : g_lastMode;
    DWORD sig = g_sigLast;
    LOG("event: click result %s from frame %u: mode %s -> %s, screen %08X -> %08X%s\r\n",
        g_clkBtn == 0 ? "L" : g_clkBtn == 1 ? "R" : "M", g_clkFrame,
        g_clkMode == 1 ? "menu" : "game", mode == 1 ? "menu" : "game", g_clkSig, sig,
        mode != g_clkMode ? (mode == 1 ? "  (opened a menu)" : "  (back to game)") : sig == g_clkSig ? "  (no change)" : "  (screen changed)");
    g_clkPending = 0;
}

__attribute__((noinline)) static void ui_events(void) {
    char f[4][32];
    hover_frame_end(g_mode == 1);
    /* a new screen: fingerprint changed and stayed the same for 8 frames */
    DWORD sig = sig_hash();
    g_curSig = sig;
    if (sig == g_sigLast) g_sigStable++; else { g_sigLast = sig; g_sigStable = 0; }
    if (g_sigStable == 8) {
        int i, seen = 0;
        for (i = 0; i < g_nseen; i++) if (g_seen[i] == sig) seen = 1;
        LOG("event: screen %08X stable (%s, %d UI parts, frame %u)%s\r\n", sig, g_mode == 1 ? "menu" : "game", g_nsig, g_sigFrame,
            seen ? ", seen before" : "");
        if (!seen && g_nseen < MAXSEEN) {
            g_seen[g_nseen++] = sig;
            if (g_cfgAuto && !g_capturing && !g_capReq) { g_capReq = 1; g_marker++; LOG("event: auto capture %d of screen %08X\r\n", g_marker, sig); }
        }
        flush();
    }
    if (g_mode != g_lastMode && g_mode >= 0) {
        LOG("event: mode %s -> %s at frame %u\r\n", g_lastMode == 1 ? "menu" : g_lastMode == 0 ? "game" : "none", g_mode == 1 ? "menu" : "game", g_sigFrame);
        g_lastMode = g_mode;
    }
    /* mouse buttons: Windows state (menus) and the game's DirectInput mouse
       (gameplay, see dinput_mouse.inc), with what the cursor is on */
    {
        int b;
        DWORD di = g_diDown | g_diPress;
        g_diPress = 0;
        for (b = 0; b < 3; b++) {
            int os = (GetAsyncKeyState(b == 0 ? 1 : b == 1 ? 2 : 4) & 0x8000) != 0;
            int dn = (di >> b) & 1;
            int down = os || dn;
            if (down && !g_btn[b]) {
                POINT_ pt; int i;
                float cx = g_hPCurX, cy = g_hPCurY;
                pt.x = pt.y = -1; GetCursorPos(&pt);
                LOG("event: click %s (%s)  cursor (%s,%s) [canvas %s,%s] %s  os (%d,%d)  screen %08X %s frame %u\r\n",
                    b == 0 ? "L" : b == 1 ? "R" : "M", os && dn ? "os+di" : dn ? "di" : "os",
                    ftoa(cx, f[0]), ftoa(cy, f[1]),
                    ftoa(cx * 640.0f / (float)*EXE_SCREEN_W, f[2]), ftoa(cy * 480.0f / (float)*EXE_SCREEN_H, f[3]),
                    cx < -1e8f ? "no-cursor" : h_region(g_mode == 1, cx, cy), pt.x, pt.y,
                    g_curSig, g_mode == 1 ? "menu" : "game", g_sigFrame);
                if (g_hLHave)
                    LOG("        on label \"%s\"  box (%s,%s)..(%s,%s)\r\n", g_hLStr,
                        ftoa(g_hLBox[0], f[0]), ftoa(g_hLBox[1], f[1]), ftoa(g_hLBox[2], f[2]), ftoa(g_hLBox[3], f[3]));
                for (i = 0; i < g_hLNW; i++)
                    LOG("        under cursor: world %08X m=%X  (%s,%s)..(%s,%s)\r\n", g_hLW[i].caller, g_hLW[i].mat,
                        ftoa(g_hLW[i].x0, f[0]), ftoa(g_hLW[i].y0, f[1]), ftoa(g_hLW[i].x1, f[2]), ftoa(g_hLW[i].y1, f[3]));
                if (g_mode == 0 && cx > -1e8f) ui_log_aim(g_hmHave ? (float)g_hmRX : cx, cx, cy);
                if (g_clkPending) ui_click_result();           /* a new click settles the previous one */
                g_clkPending = 1; g_clkBtn = b; g_clkFrame = g_sigFrame; g_clkSig = g_curSig; g_clkMode = g_mode;
                flush();
            }
            g_btn[b] = down;
        }
    }
    if (g_clkPending && g_sigFrame - g_clkFrame >= CLICK_SETTLE) ui_click_result();
}

/* at EndFrame: the log names every change of the letterbox and the portrait (Log=1) */
static void ui_conv_end(void) {
    int st = (g_fConv ? 1 : 0) | (g_fPort ? 2 : 0);
    if (st == 1) g_convMissRun++;
    if (g_cfgLog && st != g_convState && (st || g_convState > 0)) {
        if (g_convState == 1) LOG("conversation: the portrait was missing for %u frame(s) with the letterbox on screen\r\n", g_convMissRun);
        LOG("conversation: frame %u: letterbox %s, portrait %s\r\n", g_sigFrame, g_fConv ? "on" : "off", g_fPort ? "drawn" : "not drawn");
    }
    if (st != 1) g_convMissRun = 0;
    g_convState = st;
}
#ifndef UI_MOUSE_SPEED
#define UI_MOUSE_SPEED 0              /* the DLL: ms_wanted() (mouse_speed.inc); the harness has no mouse hook */
#endif
static void ui_frame_start(void) {
    hf_frame_start();                              /* hud_fade.inc: no copies, the late pass not begun */
    if (g_cfgLog) ui_events();
    if ((g_cfgLog || (g_cfgHudMouse && g_uiOn) || g_cfgDragScroll || UI_MOUSE_SPEED) && !g_diDev && (g_sigFrame % 30) == 0) di_try_hook();
    {   /* this frame's tooltips become the fallback for the next frame */
        int t, k;
        for (t = 0; t < g_nftip; t++) for (k = 0; k < TIPF; k++) g_ptip[t][k] = g_ftip[t][k];
        g_nptip = g_nftip; g_nftip = 0; g_ntip = 0;
    }
    wm_frame_start();                              /* wide_menus.inc */
    g_barsDone = 0;
    g_sigFrame++;
    g_nsig = 0;
    if (g_mode == 1) g_dMenuFrames++; else if (g_mode == 0) g_dGameFrames++;
    in_frame_end();                                /* item_numbers.inc */
    g_pMenu = g_fMenu; g_pCol = g_fCol; g_pBar = g_fBar; g_pConv = g_fConv;   /* evidence, not decisions */
    g_fMenu = g_fWorld = g_fCol = g_fBar = g_fConv = g_fPort = 0;
    if (g_mode >= 0) g_prevMode = g_mode;
    g_mode = -1;
    g_nui = 0; g_mbDone = 0;   /* menu_orbs.inc: the 4:3 menu's gameplay bar, per pass */
}

