/* choice_highlight.inc - [Interface] ChoiceHighlight (experimental, default on; user, 2026-12-19: "it is
 * sometimes difficult in determining which option you have selected"; the look chosen from mock-ups:
 * underline, the game's own pointing hand in raw pixels to the right, the other replies dimmed).
 *
 * The game (0x549E40, every frame while [0x213F444] is set) takes as hovered the last of its [0x213F448]
 * reply text objects (table 0x213F3F0, 16 slots) whose rectangle (+0x2C..+0x38, screen pixels) holds the
 * cursor's y (x is not tested), and places that reply at x offset +0x60 = 30, the others at 10 (20 each when
 * none is hovered): a 20 px shift, its only sign, written for 640 x 480. Their dark boxes (0x456ABD) trail the
 * text by frames (session 10792), so the chosen reply is read from the table (cu_game: the object with offset
 * 30), not guessed from the picture.
 *
 * Drawn after the flush's own quads, in conversation frames on screens wider than 4:3:
 *   - a line under the chosen reply's letters (their left to right ink, its top 0.12 x their height below the
 *     baseline), the menu font's hyphen stretched (cu_rule), in the text's bucket;
 *   - the game's pointing hand cursor (slot 0x54 = TPAGE84, row 1 frame 0, texels 9..28 x 38..59: the hand
 *     without the cursor's corner arrow), turned 45 degrees so its finger points left at the reply, drawn in
 *     the bucket of the screen's tiles (bucket 0, point-sampled: raw pixels), right of the reply;
 *   - the other replies' letters dimmed to 45 % (their vertex colours, as words).
 * Plain C, shared with the harness. Needs from the includer: g_cfgChoiceHighlight, cu_rule, cu_game,
 * ui_draw_quad. Removable: this file, its #include and the cu_emit call in ui_layout.inc, cu_rule, cu_game and
 * g_cfgChoiceHighlight (soulbringer_modern.c: declared, read, Stock; live_settings.inc, settings_table.inc; the
 * shipped ini, SETTINGS.txt; the harness's CL/CU/CS) and the replay test "choice highlight". */

static int cu_rule(DWORD* mat, float* u, float* v, float* w, float* h);   /* the menu font's hyphen: its slot, texels (of a 256 page) */
static int cu_game(int* hov, float* r);   /* the game's replies: count, the chosen one (-1 = none), rectangles x0 y0 x1 y1 */
static int g_cuLogged;

#define CU_MAX     16
#define CU_HAND    0x54                     /* TPAGE84: the hand cursors */
#define CU_HU0     9.0f
#define CU_HV0     38.0f
#define CU_HW      19.0f
#define CU_HH      21.0f
#define CU_DIM     45                       /* percent */

static void cu_dim(float* e) {             /* a glyph quad's vertex colours, RGB to CU_DIM % (alpha kept) */
    int k;
    for (k = 0; k < 6; k++) {
        DWORD c = ((DWORD*)e)[k*8+4], r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        ((DWORD*)e)[k*8+4] = (c & 0xFF000000u) | ((r * CU_DIM / 100) << 16) | ((g * CU_DIM / 100) << 8) | (b * CU_DIM / 100);
    }
}

static void cu_emit(int conv) {
    float r[CU_MAX * 4], gx0 = 1e30f, gx1 = -1e30f, top = 1e30f, s = 0.0f, bot[160], v6[48], slack;
    const float* tpl = 0; DWORD tb = 0, ta = 0, hb = 0, ha = 0;
    int i, q, n, hov = -1, nb = 0, haveTiles = 0;
    if (!g_cfgChoiceHighlight || !conv) return;
    n = cu_game(&hov, r);
    if (n <= 0 || n > CU_MAX || hov < 0) return;
    slack = 40.0f * g_W / 640.0f;                 /* letters may reach past their rectangle's sides (outlines, italics) */
    for (i = 0; i < g_nui; i++) {
        UiBuf* b = &g_ui[i];
        if (b->caller == C_TILES && b->bucket == 0 && !haveTiles) { hb = b->bucket; ha = b->a3; haveTiles = 1; }
        if (b->caller != C_TEXT || b->n % 6) continue;
        for (q = 0; q < b->n; q += 6) {
            float* e = b->v + q * 8; float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f, v0 = 1e30f, v1 = -1e30f, cx, cy; int k, line = -1;
            for (k = 0; k < 6; k++) {
                if (e[k*8] < x0) x0 = e[k*8]; if (e[k*8] > x1) x1 = e[k*8]; if (e[k*8+1] < y0) y0 = e[k*8+1]; if (e[k*8+1] > y1) y1 = e[k*8+1];
                if (e[k*8+7] < v0) v0 = e[k*8+7]; if (e[k*8+7] > v1) v1 = e[k*8+7];
            }
            if (x1 - x0 < 0.5f || y1 - y0 < 0.5f) continue;   /* a hidden space quad */
            cx = (x0 + x1) * 0.5f; cy = (y0 + y1) * 0.5f;
            for (k = 0; k < n && line < 0; k++)
                if (cy >= r[k*4+1] && cy <= r[k*4+3] && cx >= r[k*4] - slack && cx <= r[k*4+2] + slack) line = k;
            if (line < 0) continue;                          /* not a reply's letter */
            if (line != hov) { cu_dim(e); continue; }
            if (x0 < gx0) gx0 = x0; if (x1 > gx1) gx1 = x1; if (y0 < top) top = y0;
            if (v1 - v0 > 0.0001f && (y1 - y0) / ((v1 - v0) * 256.0f) > s) s = (y1 - y0) / ((v1 - v0) * 256.0f);   /* px per texel */
            if (nb < 160) bot[nb++] = y1;
            if (!tpl) { tpl = e; tb = b->bucket; ta = b->a3; }
        }
    }
    if (!tpl || nb < 2 || s <= 0.0f) return;
    {   DWORD mat; float ru, rv, rw, rh, base = bot[0], asc, t, y, xm, ym, q0, q1, r0, r1; int most = 0, k, j;
        for (k = 0; k < nb; k++) {                 /* the baseline: the bottom most letters share (within 1.5 px) */
            int c = 0;
            for (j = 0; j < nb; j++) if (bot[j] - bot[k] < 1.5f && bot[k] - bot[j] < 1.5f) c++;
            if (c > most || (c == most && bot[k] < base)) { most = c; base = bot[k]; }
        }
        asc = base - top;
        if (asc <= 0.0f) return;
        q0 = q1 = tpl[0]; r0 = r1 = tpl[1];
        for (k = 1; k < 6; k++) { if (tpl[k*8] < q0) q0 = tpl[k*8]; if (tpl[k*8] > q1) q1 = tpl[k*8]; if (tpl[k*8+1] < r0) r0 = tpl[k*8+1]; if (tpl[k*8+1] > r1) r1 = tpl[k*8+1]; }
        xm = (q0 + q1) * 0.5f; ym = (r0 + r1) * 0.5f;
        if (cu_rule(&mat, &ru, &rv, &rw, &rh) && (t = rh * s) > 0.0f) {   /* the underline */
            float um = (ru + rw * 0.5f) / 256.0f;
            y = base + asc * 0.12f;                /* its top a little below the baseline */
            for (k = 0; k < 48; k++) ((DWORD*)v6)[k] = ((const DWORD*)tpl)[k];   /* as words: the colour */
            for (k = 0; k < 6; k++) {
                int R = tpl[k*8] > xm, D = tpl[k*8+1] > ym;
                v6[k*8] = R ? gx1 : gx0;
                v6[k*8+1] = D ? y + t : y;
                v6[k*8+6] = um + (R ? 0.25f : -0.25f) / 256.0f;   /* the hyphen's middle column, stretched */
                v6[k*8+7] = (D ? rv + rh : rv) / 256.0f;
            }
            ui_draw_quad(tb, mat, ta, v6);
        }
        {   /* the hand: the texel rectangle turned 45 degrees (finger from up-left to left), its left corner (the
               fingertip) a gap right of the letters, its middle at the small letters' middle */
            float kp = 1.5f * asc / ((CU_HW + CU_HH) * 0.70710678f), half = (CU_HW + CU_HH) * 0.5f * 0.70710678f * kp;
            float cx = gx1 + 0.45f * asc + half, cy = base - 0.35f * asc;
            for (k = 0; k < 48; k++) ((DWORD*)v6)[k] = ((const DWORD*)tpl)[k];
            for (k = 0; k < 6; k++) {
                int R = tpl[k*8] > xm, D = tpl[k*8+1] > ym;
                float tx = (R ? CU_HW : 0.0f) - CU_HW * 0.5f, ty = (D ? CU_HH : 0.0f) - CU_HH * 0.5f;
                v6[k*8] = cx + (tx + ty) * 0.70710678f * kp;
                v6[k*8+1] = cy + (ty - tx) * 0.70710678f * kp;
                v6[k*8+6] = (CU_HU0 + (R ? CU_HW : 0.0f)) / 256.0f;
                v6[k*8+7] = (CU_HV0 + (D ? CU_HH : 0.0f)) / 256.0f;
            }
            ui_draw_quad(haveTiles ? hb : tb, CU_HAND, haveTiles ? ha : ta, v6);
        }
        if (g_cfgLog && g_cuLogged < 3) {
            char f[4][32];
            LOG("choice highlight: reply %d of %d underlined (x %s..%s, baseline %s), the hand in %s, others dimmed\r\n",
                hov + 1, n, ftoa(gx0, f[0]), ftoa(gx1, f[1]), ftoa(base, f[2]), haveTiles ? "bucket 0 (sharp)" : "the text's bucket (no tile seen)");
            g_cuLogged++;
        }
    }
}
