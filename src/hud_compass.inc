/* HudCompass, experimental. Session 19120: turning changes the bounds of
 * the 40x40 compass. Identify the pivot and atlas corners before placement.
 * Keep the bottom tile bucket across passes (gameplay draws the compass
 * after the HUD). Copy after positioning, emit after the wide bar and orbs. */
#define HC_MAT 0x59u                   /* tpage89, the compass page */
static float g_hcV[48];
static DWORD g_hcM;
static int   g_hcHave;                 /* a compass kept this flush */
static DWORD g_hcB, g_hcA3;            /* the bottom tiles' bucket and draw argument (kept across passes) */
static int   g_hcTile;                 /* ... seen once */
static int   g_hcLast;                 /* the quad just given to hc_fix was the compass */
static int   g_hcLogged;

static void hc_fix(const UiBuf* b, const float* e, float ax, float bx, float ay, float by) {
    int k, mask = 0;
    float x, y;
    g_hcLast = 0;
    if (!g_cfgHudCompass) return;
    if (b->caller == C_TILES && b->n == 6 && by / g_s > 479.0f) {      /* the bar / the background's bottom tiles */
        g_hcB = b->bucket; g_hcA3 = b->a3; g_hcTile = 1;
        return;
    }
    if (b->caller != C_SPRITE || b->n != 6 || b->mat != HC_MAT || g_hcHave || !g_hcTile) return;
    x = (ax + bx) * 0.5f / g_sx;
    y = (ay + by) * 0.5f / g_s;
    if (x < 49 || x > 58 || y < 439 || y > 446) return;
    for (k = 0; k < 6; k++) {
        float u = e[k*8+6] * 256, v = e[k*8+7] * 256;
        int r = near(u, 51), d = near(v, 51);
        if ((!r && !near(u, 12)) || (!d && !near(v, 12))) return;
        mask |= 1 << (r + 2*d);
    }
    g_hcLast = mask == 15;
}

static int hc_keep(float* e, const UiBuf* b) {
    int k;
    if (!g_hcLast) return 0;
    for (k = 0; k < 48; k++) ((DWORD*)g_hcV)[k] = ((const DWORD*)e)[k];   /* as words: the colour is a NaN as a float */
    /* Inclusive endpoints 12..51. Preserve each corner's UV assignment. */
    for (k = 0; k < 6; k++) {
        float* v = g_hcV + 8*k;
        v[6] = (near(v[6]*256, 12) ? 12 : 52) / 256.0f;
        v[7] = (near(v[7]*256, 12) ? 12 : 52) / 256.0f;
    }
    g_hcM = b->mat; g_hcHave = 1;
    if (g_cfgLog && !g_hcLogged) { LOG("hud compass: drawn in the bar's bucket %u, full 40x40 texels (HudCompass=1)\r\n", (unsigned)g_hcB); g_hcLogged = 1; }
    wh_collapse(e);
    g_hcLast = 0;
    return 1;
}

static void hc_emit(void) {
    if (g_hcHave) hf_draw_quad(g_hcB, g_hcM, g_hcA3, g_hcV);   /* hud_fade.inc */
    g_hcHave = 0;
}
