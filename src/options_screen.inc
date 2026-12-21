/* [Fixes] OptionsScreen. Sessions 10452 and 27424: six original tiles then
 * Back/Resume, five plates, three sets of knob and ends, and optionally
 * Load/Save/Quit. Validate the complete group before taking any sprite.
 * The options tile fingerprint is recorded even with WideMenus off.
 * Leave positions, hit testing, label content and slider travel to the game. */
typedef struct { int mat, u, v, w, h; } OsArt;
static const OsArt os_art[] = {
    {0x64,74,178,110,38}, {0x63,120,188,68,18}, {0x64,94,188,68,18}, /* body, up, down */
    {0x67,0,34,100,38}, {0x63,73,22,20,38}, {0x69,194,32,12,18}, {0x6B,50,32,12,18}
};
static int g_osFirst, g_osCount, g_osLogged;
static const OsArt* g_osArt[22];
static float g_osPress[2][4];
static int g_osPressN;

static int os_control(int i) { return i >= g_osFirst && i < g_osFirst + g_osCount; }

/* The original uses inclusive texture endpoints. Confirm all corners before
 * extending the far edges. Preserve the original orientation of every quad. */
static int os_match(const UiBuf* b, const OsArt* a) {
    int k, mask = 0;
    if (b->caller != C_SPRITE || b->n != 6 || b->mat != (DWORD)a->mat || b->v[3] <= 0.99f) return 0;
    for (k = 0; k < 6; k++) {
        float u = b->v[k*8+6] * 256, v = b->v[k*8+7] * 256;
        int r = near(u, a->u + a->w - 1), d = near(v, a->v + a->h - 1);
        if ((!r && !near(u, a->u)) || (!d && !near(v, a->v))) return 0;
        mask |= 1 << (r + 2*d);
    }
    return mask == 15;
}

static void os_begin(int menu) {
    int i, j, n, r[4];
    g_osCount = g_osPressN = 0;
    if (!menu || !g_uiOn || !g_cfgOptionsScreen || g_wmScreen[0] != WM_OPTIONS) return;
    for (i = 0; i < g_nui && g_ui[i].caller != C_TILES; i++) {}
    if (i + 6 + 16 > g_nui) return;
    for (j = 0; j < 6; j++) {
        const UiBuf* t = &g_ui[i+j];
        if (t->caller != C_TILES || t->n != 6 || t->mat != (DWORD)(WM_TILE0+j)) return;
    }
    g_osFirst = i + 6;
    n = 16;
    if (g_osFirst+16 < g_nui && g_ui[g_osFirst+16].caller == C_SPRITE &&
        g_ui[g_osFirst+16].mat == 0x64) n = 22;
    if (g_osFirst+n > g_nui) return;
    for (j = 0; j < n; j++) {
        const UiBuf* b = &g_ui[g_osFirst+j];
        int a;
        if (j < 2 || j >= 16) a = !(j & 1) ? 0 : b->mat == 0x64 ? 2 : 1;
        else if (j < 7) a = 3;
        else a = 4 + (j-7)%3;
        if (!os_match(b, &os_art[a])) return;
        g_osArt[j] = &os_art[a];
    }
    g_osCount = n;
    /* Value text occupies the right column. Its button has no changing
     * sprite, so use the same two indices as the game's text draw. */
    for (j = 0; j < 2; j++) if (os_value_rect(j, r)) {
        float x = r[0]/g_sx, y = r[1]/g_s, w = r[2]/g_sx, h = r[3]/g_s;
        float* p;
        if (x < 330 || x > 365 || w < 60 || w > 100 || y < 24 || y > 205 || h < 20 || h > 45) continue;
        p = g_osPress[g_osPressN++];
        p[0] = x; p[1] = x+w; p[2] = y; p[3] = y+h;
    }
}

/* Coordinates before placement, in the game's 640x480 canvas. Add only
 * the extra displacement because the game already lowered the text 1 px. */
static void os_label(float* e, float ax, float bx, float ay, float by) {
    int j, k, bit = 0;
    float x, y;
    if (!g_osCount || g_s <= 1) return;
    x = (ax+bx)*0.5f/g_sx; y = (ay+by)*0.5f/g_s;
    /* Session 23800: released ink centres vs the black recesses at 2160p.
     * Shift whole lines, independent of the selected word and press state.
     * Keep the original coordinates for the game's press bounds below. */
    if (x >= 340 && x < 430) {
        static const float cy[5] = {224.5f,401.5f,578.5f,755.5f,941.5f};
        static const float dy[5] = {4.5f,1.5f,1.5f,0.5f,1.5f};
        for (j = 0; j < 5; j++) {
            float d = y * 4.5f - cy[j];
            if (d > -68 && d < 68) {
                for (k = 0; k < 6; k++) e[k*8+1] += dy[j] * g_s / 4.5f;
                break;
            }
        }
    }
    for (j = 0; j < g_osPressN; j++) {
        const float* p = g_osPress[j];
        if (x >= p[0] && x < p[1] && y >= p[2] && y < p[3]) bit = 4;
    }
    if (y >= 440 && y < 477 && x >= 275 && x < 367 && g_osArt[1] == &os_art[2]) bit = 8;
    if (g_osCount == 22 && y >= 384 && y < 421) {
        static const float left[3] = {83.333f,275,465};
        for (j = 0; j < 3; j++)
            if (x >= left[j] && x < left[j]+92 && g_osArt[17+2*j] == &os_art[2]) bit = 8;
    }
    if (!bit) return;
    for (k = 0; k < 6; k++) e[k*8+1] += g_s - 1;
    if (g_cfgLog && !(g_osLogged & bit)) {
        LOG("options screen: %s press scaled to %u/480 px\r\n", bit == 4 ? "value" : "button", (unsigned)g_H);
        g_osLogged |= bit;
    }
}

/* Submit once, after the background and before db_emit. DialogBoxes
 * ignores controls owned here, so no double redraw under the overlay. */
static void os_emit(void) {
    int i, k, bit;
    const UiBuf* tile;
    if (!g_osCount) return;
    tile = &g_ui[g_osFirst-6];
    for (i = 0; i < g_osCount; i++) {
        const UiBuf* b = &g_ui[g_osFirst+i];
        const OsArt* a = g_osArt[i];
        for (k = 0; k < 6; k++) {
            float* v = b->v + k*8;
            v[6] = (near(v[6]*256,a->u) ? a->u : a->u+a->w)/256.0f;
            v[7] = (near(v[7]*256,a->v) ? a->v : a->v+a->h)/256.0f;
        }
        ui_draw_quad(tile->bucket,b->mat,tile->a3,b->v);
        wh_collapse(b->v);
    }
    bit = g_osCount == 16 ? 1 : 2;
    if (g_cfgLog && !(g_osLogged & bit)) {
        LOG("options screen: %u controls drawn sharp with full texels\r\n",(unsigned)g_osCount);
        g_osLogged |= bit;
    }
    g_osCount = 0;
}
