/* mouse_speed.inc - [Interface] MouseSpeed and MouseSpeedFollowsScreen (docs/MOUSE_SPEED_PLAN.md; 2026-12-11, user's request).
 *
 * The game adds DirectInput's movement (GetDeviceState into its cursor block 0x3559114, totals since
 * the last call) to its cursor one count = one pixel at any resolution, so at 4K the cursor crawls.
 * ms_apply multiplies that movement in di_get_state (dinput_mouse.inc), before ui_hud_mouse, so the
 * HUD mapping, the cursor park, the scroll-bar drag and the settings menu see the scaled movement and
 * need nothing of their own. The fraction is carried from frame to frame (1/1000 px, integers only), so
 * slow movements are neither lost at low speeds nor turned into jumps at high ones.
 *
 * The camera (right button held with [0x6B840C] set: the game turns the camera by the movement and
 * puts its cursor back) has its own speed, [Interface] CameraSpeed (10-800 %, default 100 = the game's;
 * plan U3, 2026-12-11), with its own carried fraction; it does not follow the screen size (the camera
 * turns by angle, not by pixels).
 *
 * Self-contained and removable: this file, its #include and ms_apply call in dinput_mouse.inc, the
 * hook condition in ui_frame_start / hook_pre, g_cfgMouseSpeed / g_cfgMouseFollow and their ini,
 * live, menu, SETTINGS, README and stock entries. Plain C: tests/mouse/test_mouse_speed.c.
 * Needs from the includer: g_cfgMouseSpeed (10-800, 100 = the game's speed), g_cfgMouseFollow (0/1),
 * g_cfgCameraSpeed (10-800, 100 = the game's). */

#define MS_ONE 1000                /* factor and fraction in 1/1000 (whole percents exact) */
static int g_msAcc[2];             /* the carried fraction per axis, in 1/1000 px */
static int g_msF = MS_ONE;         /* the factor last used (a change clears the fraction) */
static int g_msCAcc[2];            /* the camera's carried fraction */
static int g_msCF = MS_ONE;        /* the camera factor last used */

/* the factor in 1/1000: speed percent x (screen height / 1080 when following the screen) */
static int ms_factor(int speed, int follow, int h) {
    long f;
    if (speed < 10) speed = 10; if (speed > 800) speed = 800;
    f = (long)speed * MS_ONE / 100;
    if (follow && h > 0) f = f * h / 1080;
    if (f < 1) f = 1; if (f > 16 * MS_ONE) f = 16 * MS_ONE;
    return (int)f;
}

/* d counts at factor f (1/1000), the fraction *acc carried; whole pixels out, towards zero. A movement
   against the carried fraction's direction drops it first (a small move back is never swallowed). */
static int ms_scale(int d, int f, int* acc) {
    int t, q;
    if (d > 100000) d = 100000; if (d < -100000) d = -100000;   /* no overflow at 16x */
    if ((d > 0 && *acc < 0) || (d < 0 && *acc > 0)) *acc = 0;
    t = d * f + *acc;
    q = t >= 0 ? t / MS_ONE : -((-t) / MS_ONE);
    *acc = t - q * MS_ONE;
    return q;
}

static int ms_wanted(void) { return g_cfgMouseSpeed != 100 || g_cfgMouseFollow || g_cfgCameraSpeed != 100; }

/* st: the game's DIMOUSESTATE just read (lX, lY = movement); camera: the right-drag camera is on;
   h: the screen height */
static void ms_apply(int* st, int camera, int h) {
    int f = ms_factor(g_cfgMouseSpeed, g_cfgMouseFollow, h), cf = ms_factor(g_cfgCameraSpeed, 0, h);
    if (f != g_msF) { g_msF = f; g_msAcc[0] = g_msAcc[1] = 0; }
    if (cf != g_msCF) { g_msCF = cf; g_msCAcc[0] = g_msCAcc[1] = 0; }
    if (camera) {                /* the camera at its own speed; the cursor's fraction dropped (the game puts the cursor back) */
        g_msAcc[0] = g_msAcc[1] = 0;
        if (cf == MS_ONE) { g_msCAcc[0] = g_msCAcc[1] = 0; return; }
        st[0] = ms_scale(st[0], cf, &g_msCAcc[0]);
        st[1] = ms_scale(st[1], cf, &g_msCAcc[1]);
        return;
    }
    g_msCAcc[0] = g_msCAcc[1] = 0;
    if (f == MS_ONE) { g_msAcc[0] = g_msAcc[1] = 0; return; }
    st[0] = ms_scale(st[0], f, &g_msAcc[0]);
    st[1] = ms_scale(st[1], f, &g_msAcc[1]);
}
