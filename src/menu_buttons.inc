/* menu_buttons.inc - [Fixes] MenuButtons (experimental, default on; user, 2026-12-16).
 *
 * The character screen's background (ncof*.b16) has ten empty sockets for the - and + buttons. The buttons are
 * sprites (caller 4A9195), cut out of a second copy of the same picture with buttons painted in (ncon*.b16: white
 * ones in the first panel, gold ones in the fifth). The game draws each one texel short of its socket and
 * stretched (14 rows of texels over 15), so at 4K all signs sit 2.5 px too low, the + 2 px too far left, and the
 * socket's last row shows below them (measured on SBM_14232_001; the same in 4:3).
 *
 * With the fix on, in menu frames only, such a sprite is drawn again with its own material over its whole socket,
 * 18 x 16 texels one to one, as the picture has it, in the background tiles' bucket (unsmoothed like them).
 * A sprite is one of ours only if its height, its place and its texels all fit. The clicks are the game's own.
 * Needs MenuTexels=1 (without it the background itself is stretched).
 *
 * Self-contained so it can be removed: delete this file, its #include and the three mb_ calls in ui_layout.inc,
 * and g_cfgMenuButtons (soulbringer_modern.c: declared, read, Stock; live_settings.inc, settings_table.inc;
 * tests/replay/harness.c). Plain C (shared with tests/replay/harness.c).
 */
#define MB_MAX  12
#define MB_W    18.0f                  /* a socket: 18 columns, rows 37-52 of the 768 x 512 picture */
#define MB_Y0   37.0f
#define MB_H    16.0f
static const short mb_socket[10] = { 31, 107, 184, 260, 337, 413, 490, 566, 643, 719 };   /* first column; - and + in turn */
static const short mb_src[4] = { 31, 107, 132, 208 };     /* first column in the sprite's page: white - +, gold - + */
static float g_mbV[MB_MAX][48];
static DWORD g_mbM[MB_MAX];
static int   g_mbN;
static DWORD g_mbB, g_mbA3;            /* the background tiles' bucket and draw argument, this flush */
static int   g_mbTiles;
static int   g_mbHit;                  /* the quad just given to mb_fix: 1 + socket, 0 = not a button */
static float g_mbU;
static float g_mbR[4];                 /* ... and its rectangle as the game gave it */
static int   g_mbLogged, g_mbLogOther;

static void mb_fix(const UiBuf* b, const float* e, float ax, float bx, float ay, float by, int menu) {
    float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f, m;
    int k, s = -1, i;
    g_mbHit = 0;
    if (!g_cfgMenuButtons || !g_cfgMenuTexels || !menu || b->n != 6) return;
    if (b->caller == C_TILES) {
        if (by / g_s > 239.0f && bx - ax > 200.0f * g_sx) { g_mbB = b->bucket; g_mbA3 = b->a3; g_mbTiles = 1; }
        return;
    }
    if (b->caller != C_SPRITE || !g_mbTiles || g_mbN >= MB_MAX) return;
    if (ay / g_s < 33.4f || ay / g_s > 35.9f || by / g_s < 47.4f || by / g_s > 49.9f) return;   /* 34.67-48.67, whole pixels */
    for (k = 0; k < 6; k++) {
        float u = e[k*8+6] * 256.0f, v = e[k*8+7] * 256.0f;
        if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v;
    }
    if (v0 > MB_Y0 - 2.1f && v0 < MB_Y0 + 2.1f && v1 > MB_Y0 + MB_H - 4.1f && v1 < MB_Y0 + MB_H + 1.1f)
        for (k = 0; k < 4; k++)
            if (u0 > mb_src[k] - 2.1f && u0 < mb_src[k] + 2.1f && u1 > mb_src[k] + MB_W - 4.1f && u1 < mb_src[k] + MB_W + 2.1f) s = k;
    if (s >= 0) {
        m = (ax + bx) * 0.5f / g_sx * (768.0f / 640.0f) - MB_W * 0.5f;      /* its place in the picture, as a first column */
        for (i = s & 1; i < 10; i += 2) if (m > mb_socket[i] - 3.0f && m < mb_socket[i] + 3.0f) g_mbHit = 1 + i;
    }
    if (!g_mbHit) {
        if (g_cfgLog && !g_mbLogOther) {
            LOG("menu buttons: a sprite at their height is none of them: m=%X canvas x %d..%d, texels %d..%d, %d..%d\r\n", (unsigned)b->mat,
                (int)(ax / g_sx), (int)(bx / g_sx), (int)(u0 + 0.5f), (int)(u1 + 0.5f), (int)(v0 + 0.5f), (int)(v1 + 0.5f));
            g_mbLogOther = 1;
        }
        return;
    }
    g_mbU = mb_src[s];
    g_mbR[0] = ax; g_mbR[1] = bx; g_mbR[2] = ay; g_mbR[3] = by;
    if (g_cfgLog && !(g_mbLogged & (1 << s))) {
        LOG("menu buttons: %s drawn over its whole socket (MenuButtons=1): m=%X, the game's texels %d..%d, %d..%d\r\n",
            s == 0 ? "-" : s == 1 ? "+" : s == 2 ? "gold -" : "gold +", (unsigned)b->mat, (int)(u0 + 0.5f), (int)(u1 + 0.5f), (int)(v0 + 0.5f), (int)(v1 + 0.5f));
        g_mbLogged |= 1 << s;
    }
}

/* after placement: the same move and scale, applied to the socket's rectangle */
static int mb_keep(float* e, const UiBuf* b) {
    float x0 = e[0], x1 = e[0], y0 = e[1], y1 = e[1], kx, ky, xm, ym, sx0, sy0;
    float* v;
    int k;
    if (!g_mbHit) return 0;
    for (k = 1; k < 6; k++) {
        if (e[k*8] < x0) x0 = e[k*8]; if (e[k*8] > x1) x1 = e[k*8];
        if (e[k*8+1] < y0) y0 = e[k*8+1]; if (e[k*8+1] > y1) y1 = e[k*8+1];
    }
    kx = (x1 - x0) / (g_mbR[1] - g_mbR[0]); ky = (y1 - y0) / (g_mbR[3] - g_mbR[2]);
    xm = (x0 + x1) * 0.5f; ym = (y0 + y1) * 0.5f;
    sx0 = x0 + (mb_socket[g_mbHit - 1] * g_sx * (640.0f / 768.0f) - g_mbR[0]) * kx;
    sy0 = y0 + (MB_Y0 * g_s * (480.0f / 512.0f) - g_mbR[2]) * ky;
    v = g_mbV[g_mbN];
    for (k = 0; k < 48; k++) ((DWORD*)v)[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
    for (k = 0; k < 6; k++) {
        float r = e[k*8] > xm ? MB_W : 0.0f, d = e[k*8+1] > ym ? MB_H : 0.0f;
        v[k*8]   = sx0 + r * g_sx * (640.0f / 768.0f) * kx;
        v[k*8+1] = sy0 + d * g_s * (480.0f / 512.0f) * ky;
        v[k*8+6] = (g_mbU + r + 1.0f / 32.0f) / 256.0f;       /* the small offset: see WM_NUDGE (wide_menus.inc) */
        v[k*8+7] = (MB_Y0 + d + 1.0f / 32.0f) / 256.0f;
    }
    g_mbM[g_mbN++] = b->mat;
    wh_collapse(e);
    g_mbHit = 0;
    return 1;
}

static void mb_emit(void) {
    int i;
    for (i = 0; i < g_mbN; i++) ui_draw_quad(g_mbB, g_mbM[i], g_mbA3, g_mbV[i]);
    g_mbN = 0; g_mbTiles = 0;
}
