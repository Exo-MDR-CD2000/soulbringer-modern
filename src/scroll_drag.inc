/* scroll_drag.inc: [Interface] DragScrollBar (experimental, 2026-12-07; docs/DESCRIPTION_SPACING_PLAN.md
 * section 7). Plain C, shared with the harness; included by ui_layout.inc.
 *
 * The item description box scrolls by line (box +0x08 = first line drawn, +0x18 = lines,
 * +0x24 = 8 in every box seen: max = +0x18 - (+0x24 + 1)). Its scroll bar's thumb is a 6-vertex
 * sprite of texture slot 0x62 drawn through 0x4A9195 right of the box. The game moves one line on
 * release, toward where the button went down; it has no drag.
 *
 * The thumb's track (sessions 21984 at 1080p, 26448 at 4K): the thumb's top at canvas y 101.25 at
 * line 0 and 191.56 canvas px further at the last line, scaled by the screen height (game px =
 * canvas x H / 480): 227.8 + 431 at 1080p, 455.6 + 862 at 4K. The game draws it at
 * trunc(top + scroll x track / max). It keeps that place itself and works it out again only when it
 * handles a click on the track: setting +0x08 alone leaves the game's thumb where it was.
 *
 *  - Start: a left press with the cursor on the thumb (last frame's rectangle, game px). From then
 *    until the real release the left button is hidden from the game (sd_button, called from the
 *    DLL's DirectInput hooks), so its own one-line step never fires.
 *  - While held (sd_thumb, in ui_flush): the thumb follows the cursor where it was grabbed, kept
 *    on the track; the text follows by whole lines: +0x08 = the nearest line, 0..max.
 *  - After the drag: until the game works the thumb's place out again, the thumb is drawn at its
 *    line's place (the game would draw it where the drag began), and a click on the track is taken
 *    over (hidden from the game, one line toward the click on release): the game would step from
 *    where it last had the thumb.
 *
 * Needs from the includer: g_cfgDragScroll, g_cfgDragMargin, EXE_CURSOR, C_SPRITE, LOG, g_cfgLog, g_H (ui_geom).
 * The DLL calls sd_box from the box's per-line hook (text_box_hook.inc) and sd_frame_end at EndScene.
 * Memory: a few words. Removal: this file, its #include and the sd_thumb call in ui_layout.inc,
 * sd_box/sd_frame_end/sd_button calls in the DLL (text_box_hook.inc, soulbringer_modern.c,
 * dinput_mouse.inc), g_cfgDragScroll, the ini / SETTINGS / README lines, the stock mapping and
 * the replay test "scroll drag".
 */
#define SD_MAT       0x62
#define SD_TOP_C     101.25f     /* the thumb's top at line 0, canvas px */
#define SD_TRACK_C   191.5625f   /* from there to its top at the last line, canvas px */

static unsigned char* g_sdBox;              /* the description box drawn lately (its per-line hook) */
static int   g_sdBoxAge = 99, g_sdThAge = 99; /* frames since the box / the thumb were last seen */
static float g_sdX0, g_sdX1, g_sdY0, g_sdY1;   /* the thumb as the game drew it last (game px) */
static int   g_sdCx, g_sdCy;                 /* the game cursor at the last flush */
static int   g_sdOn, g_sdHide, g_sdReal;     /* dragging; left button hidden from the game; the real button */
static int   g_sdStale;                      /* after a drag: the game's thumb is not at its line until its next click */
static float g_sdGrab;
static int   g_sdClick;                      /* a track click taken over while the game's thumb is out of date: -1 up, +1 down */
static DWORD g_sdDrags, g_sdMoves;

static void sd_box(unsigned char* box) { g_sdBox = box; g_sdBoxAge = 0; }

static int sd_rd(const unsigned char* b, int off) { return *(const int*)(b + off); }
static int sd_max(const unsigned char* b) {
    int lines = sd_rd(b, 0x18), vis = sd_rd(b, 0x24), m = lines - vis - 1;
    if (lines < 1 || lines > 100000 || vis < 0 || vis > 1000) return -1;
    return m;
}
static float sd_top(void)   { return SD_TOP_C * g_H / 480.0f; }
static float sd_track(void) { return SD_TRACK_C * g_H / 480.0f; }
/* [Interface] DragGrabMargin: how far above or below the thumb a press still grabs it, px at 1080p, scaled with the height (2026-12-08) */
static float sd_margin(void) { int m = g_cfgDragMargin < 0 ? 0 : g_cfgDragMargin > 40 ? 40 : g_cfgDragMargin; return (float)m * g_H / 1080.0f; }

static void sd_stop(const char* why) {
    if (!g_sdOn) return;
    g_sdOn = 0;
    g_sdStale = 1;
    if (g_cfgLog && g_sdBox) LOG("scroll drag: end (%s), scroll %d\r\n", why, sd_rd(g_sdBox, 0x08));
}

/* EndScene: boxes and thumbs not drawn any more end a drag */
static void sd_frame_end(void) {
    if (g_sdBoxAge < 99) g_sdBoxAge++;
    if (g_sdThAge < 99) g_sdThAge++;
    if (g_sdOn && (g_sdBoxAge > 2 || g_sdThAge > 2)) sd_stop("the box is gone");
    if (!g_sdOn && g_sdThAge > 2) g_sdStale = 0;          /* the screen closed: the game starts it afresh */
}

/* the left button as DirectInput reports it (down = 1); returns 1 when the game must not see it down */
static int sd_button(int down) {
    if (down && !g_sdReal) {
        g_sdReal = 1;
        if (g_cfgDragScroll && g_sdBox && g_sdBoxAge <= 2 && g_sdThAge <= 2 &&
            g_sdCx >= g_sdX0 - 2.0f && g_sdCx <= g_sdX1 + 2.0f && g_sdCy >= g_sdY0 - sd_margin() && g_sdCy <= g_sdY1 + sd_margin()) {
            int m = sd_max(g_sdBox);
            if (m > 0) {
                g_sdOn = g_sdHide = 1; g_sdDrags++;
                g_sdGrab = (float)g_sdCy - g_sdY0;   /* the thumb as drawn last frame (ours, if it was moved) */
                if (g_cfgLog) {
                    char f[3][32];
                    LOG("scroll drag: start, scroll %d of %d (lines %d, +0x24 %d), thumb top %s, step %s, grabbed %s px below its top\r\n",
                        sd_rd(g_sdBox, 0x08), m, sd_rd(g_sdBox, 0x18), sd_rd(g_sdBox, 0x24), ftoa(g_sdY0, f[0]),
                        ftoa(sd_track() / (float)m, f[1]), ftoa(g_sdGrab, f[2]));
                }
            }
        }
        else if (g_sdStale && g_cfgDragScroll && g_sdBox && g_sdBoxAge <= 2 && g_sdThAge <= 2 && sd_max(g_sdBox) > 0 &&
                 g_sdCx >= g_sdX0 - 2.0f && g_sdCx <= g_sdX1 + 2.0f && g_sdCy >= sd_top() - 2.0f && g_sdCy <= sd_top() + sd_track() + (g_sdY1 - g_sdY0) + 2.0f) {
            /* the track beside our thumb: the game would step from where it last had the thumb; one line toward the click, as the game does */
            g_sdHide = 1;
            g_sdClick = g_sdCy < g_sdY0 ? -1 : 1;
        }
    } else if (!down && g_sdReal) {
        g_sdReal = 0;
        if (g_sdClick) {                         /* the track click taken over: one line on release */
            int sc = sd_rd(g_sdBox, 0x08) + g_sdClick, m = sd_max(g_sdBox);
            if (sc > m) sc = m;
            if (sc < 0) sc = 0;
            *(int*)(g_sdBox + 0x08) = sc;
            g_sdClick = 0; g_sdHide = 0;
            return 1;
        }
        if (g_sdHide) { sd_stop("released"); g_sdHide = 0; return 1; }   /* the release stays hidden too */
    }
    return g_sdHide;
}

/* ui_flush, a menu frame: a 6-vertex sprite of slot 0x62 (v = its vertices, game px) */
static void sd_thumb(float* v) {
    const unsigned char* b = g_sdBox;
    float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f, top, step, t, dy;
    int k, s, m, want;
    if (!b || g_sdBoxAge > 1) return;
    for (k = 0; k < 6; k++) {
        float x = v[k*8], y = v[k*8+1];
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    /* the box's own bar: right of its rectangle, beside it */
    if (x0 < (float)sd_rd(b, 0x6C) - 8.0f || x0 > (float)sd_rd(b, 0x6C) + 200.0f ||
        y1 < (float)sd_rd(b, 0x68) - 80.0f || y0 > (float)sd_rd(b, 0x70) + 80.0f) return;
    g_sdThAge = 0;
    g_sdCx = EXE_CURSOR[0]; g_sdCy = EXE_CURSOR[1];
    s = sd_rd(b, 0x08); m = sd_max(b);
    top = sd_top();
    step = m > 0 ? sd_track() / (float)m : 0.0f;
    if (g_sdOn && m <= 0) sd_stop("nothing to scroll");
    if (g_sdOn) {
        t = (float)g_sdCy - g_sdGrab;
        if (t < top) t = top;
        if (t > top + sd_track()) t = top + sd_track();
        want = (int)((t - top) / step + 0.5f);
        if (want < 0) want = 0;
        if (want > m) want = m;
        if (want != s) { *(int*)(b + 0x08) = want; g_sdMoves++; }   /* the next frame draws from this line */
    } else if (g_sdStale && m > 0) {
        t = top + (float)s * step;                 /* the thumb's place for this line */
        if (y0 >= t - 2.0f && y0 <= t + 2.0f) { g_sdStale = 0; t = y0; }   /* the game has it there again */
    } else t = y0;
    dy = t - y0;
    for (k = 0; k < 6; k++) v[k*8+1] += dy;
    g_sdX0 = x0; g_sdX1 = x1; g_sdY0 = y0 + dy; g_sdY1 = y1 + dy;   /* where it is on screen now: the next press is tested there */
}
