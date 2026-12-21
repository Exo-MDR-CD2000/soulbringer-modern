/* dialog_boxes.inc - [Fixes] DialogBoxes (experimental, default on).
 *
 * The yes/no dialog box ("Quit the game?" from the main menu and from the in-game options, "Load this
 * game?" on the save list) is three sprites (caller 4A9195, bucket 2): the frame (slot B, canvas
 * 213.333-426.667 x 120-300) and the two halves of its lower part (slot C, x 213.333-319.167 and
 * 320.833-426.667, y 232.444-300). The game draws sprites smoothed, so at 4K the box looks blurry next to
 * the sharp screen behind it (user, 2026-12-07; sessions 872 and 16796: 0.91-0.94 short colour runs on
 * the box, 0.00-0.03 on the background). Each also samples one texel less than the space it fills, like
 * the HUD tiles (frame 255 x 191 in 256 x 192, halves 126 x 71 in 127 x 72), which puts the box half a
 * texel off its own grid.
 *
 * Session 27424, capture 3: the options rows and music knob come before the frame in the same
 * pass. Moving only the box to bucket 0 would put those sprites over it. Remember the overlapping
 * controls, then draw them first in the same sharp bucket as the box. Keep even the hidden parts
 * because the frame has transparent edges. Other controls and the cursor stay in their own layer.
 *
 * Pointers are valid only during this ui_flush. db_fix sees the original canvas, db_emit sees the
 * placed vertices. Leave everything alone unless the complete group matches. The tile bucket and
 * argument persist across flushes because Load can have a separate pass.
 */
typedef struct { float* v; DWORD mat, sprite; } DbPiece;
static DbPiece g_dbUnder[5], g_dbBox[3];
static int g_dbN, g_dbParts, g_dbSkip, g_dbLogged;
static DWORD g_dbB, g_dbA3;
static int g_dbTile;

static int db_near(float a, float b) { return a - b < 0.5f && b - a < 0.5f; }

static void db_fix(const UiBuf* b, float* e, float ax, float bx, float ay, float by, int menu) {
    float x0, x1, y0, y1, u0 = 256, u1 = 0, v0 = 256, v1 = 0;
    int k, part;
    if (!g_cfgDialogBoxes || !menu || g_dbSkip || g_dbParts == 3) return;
    if (b->caller == C_TILES && b->n == 6) { g_dbB = b->bucket; g_dbA3 = b->a3; g_dbTile = 1; return; }
    if (!g_dbTile || b->caller != C_SPRITE || b->n != 6) return;
    x0 = ax / g_sx; x1 = bx / g_sx; y0 = ay / g_s; y1 = by / g_s;
    if (x1 <= 213.333f || x0 >= 426.667f || y1 <= 120 || y0 >= 300) return;
    for (k = 0; k < 6; k++) {
        float u = e[k*8+6] * 256, v = e[k*8+7] * 256;
        if (u < u0) u0 = u; if (u > u1) u1 = u; if (v < v0) v0 = v; if (v > v1) v1 = v;
    }
    part = g_dbParts;
    if (!part && !db_near(y0, 120)) {
        /* Original option rows and movable volume knob. Match by shape and source, not slot. */
        int row = db_near(x0, 213.333f) && (db_near(x1, 295.833f) || db_near(x1, 296.5f)) && y0 > 108 && y1 < 223 &&
                  db_near(u0, 0) && db_near(u1, 99) && db_near(v0, 34) && db_near(v1, 71);
        int knob = db_near(x1-x0, 16.667f) && y0 > 259 && y0 < 301 && y1-y0 > 35 && y1-y0 < 36.5f &&
                   db_near(u0, 73) && db_near(u1, 92) && db_near(v0, 22) && db_near(v1, 59);
        if ((!row && !knob) || g_dbN >= 5) { g_dbSkip = 1; return; }
        g_dbUnder[g_dbN].v = e; g_dbUnder[g_dbN++].mat = b->mat;
        return;
    }
    if (!db_near(x0, part == 2 ? 320.833f : 213.333f) ||
        !db_near(x1, part == 1 ? 319.167f : 426.667f) ||
        !db_near(y0, part ? 232.5f : 120) || !db_near(y1, 300) ||
        !db_near(u0, part == 2 ? 129 : 0) || !db_near(u1, part == 1 ? 126 : 255) ||
        !db_near(v0, part ? 120 : 0) || !db_near(v1, 191)) { g_dbSkip = 1; return; }
    g_dbBox[part].v = e; g_dbBox[part].mat = b->mat; g_dbBox[part].sprite = b->sprite; g_dbParts++;
}

/* The game already moves the pressed label down one physical pixel (sessions 8844,
 * 7136, 10636). Add the remainder of one 480-line canvas unit after text placement.
 * Test each glyph in the original canvas: batches can mix both buttons, the prompt
 * and unrelated menu text. Save-list text before the complete box is never eligible. */
static void db_label(float* e, float ax, float bx, float ay, float by) {
    int k, part;
    float x, y;
    if (!g_cfgDialogBoxes || g_dbParts != 3 || g_dbSkip || g_s <= 1.0f ||
        g_dbBox[0].mat != 0xB || g_dbBox[1].mat != 0xC || g_dbBox[2].mat != 0xC) return;
    x = (ax + bx) * 0.5f / g_sx;
    y = (ay + by) * 0.5f / g_s;
    if (y < 232.5f || y >= 300.0f) return;
    if (x >= 213.333f && x < 319.167f && g_dbBox[1].sprite == 0x1E4CD6C) part = 1;
    else if (x >= 320.833f && x < 426.667f && g_dbBox[2].sprite == 0x1E4CDB4) part = 2;
    else return;
    for (k = 0; k < 6; k++) e[k*8+1] += g_s - 1.0f;
    if (g_cfgLog && !(g_dbLogged & (32 << part))) {
        LOG("dialog label: %s press scaled to %u/480 px including original pixel\r\n",
            part == 1 ? "Yes" : "No", (unsigned)g_H);
        g_dbLogged |= 32 << part;
    }
}

/* The original game loads qu in B and qd in C but gives both states of both buttons C
 * (0x67B0C1). At the sprite AddTri return site 0x4A9195 the saved EBX identifies the
 * selected record. Compare only, never dereference or modify it. The first record in
 * each pair is up, the second down (0x631016, 0x6310D4, 0x6311A3). */
static void db_emit(void) {
    if (g_dbParts == 3 && !g_dbSkip) {
        float top = 1e30f, bottom = -1e30f;
        int i, k, bit = g_dbN ? 2 : 1;
        if (g_dbBox[0].mat == 0xB && g_dbBox[1].mat == 0xC && g_dbBox[2].mat == 0xC) {
            int state;
            if (g_dbBox[1].sprite == 0x1E4CD48) g_dbBox[1].mat = 0xB;
            if (g_dbBox[2].sprite == 0x1E4CD90) g_dbBox[2].mat = 0xB;
            /* Pressed and unrecognized records keep the game's material. Log each state once. */
            state = 4 << ((g_dbBox[1].mat == 0xC) + 2 * (g_dbBox[2].mat == 0xC));
            if (g_cfgLog && !(g_dbLogged & state)) {
                LOG("dialog buttons: Yes %08X -> %X, No %08X -> %X\r\n",
                    (unsigned)g_dbBox[1].sprite, (unsigned)g_dbBox[1].mat,
                    (unsigned)g_dbBox[2].sprite, (unsigned)g_dbBox[2].mat);
                g_dbLogged |= state;
            }
        }
        for (k = 0; k < 6; k++) {
            float y = g_dbBox[0].v[k*8+1];
            if (y < top) top = y; if (y > bottom) bottom = y;
        }
        for (i = 0; i < g_dbN; i++) {
            ui_draw_quad(g_dbB, g_dbUnder[i].mat, g_dbA3, g_dbUnder[i].v);
            wh_collapse(g_dbUnder[i].v);
        }
        for (i = 0; i < 3; i++) {
            float* e = g_dbBox[i].v;
            for (k = 0; k < 6; k++) {
                float* v = e + k*8;
                int right = v[6] * 256 > (i == 2 ? 192 : (i ? 63 : 128));
                int low = v[7] * 256 > (i ? 156 : 96);
                v[6] = (right ? (i == 1 ? 127 : 256) : (i == 2 ? 129 : 0)) / 256.0f;
                v[7] = (low ? 192 : (i ? 120 : 0)) / 256.0f;
                /* Align the rounded button top to row 120 on the frame's own grid. */
                if (i && !low) v[1] = top + (bottom-top) * (120.0f/192.0f);
            }
            ui_draw_quad(g_dbB, g_dbBox[i].mat, g_dbA3, e);
            wh_collapse(e);
        }
        if (g_cfgLog && !(g_dbLogged & bit)) {
            LOG("dialog boxes: full texels in bucket %u after %u overlapping controls (DialogBoxes=1)\r\n",
                (unsigned)g_dbB, (unsigned)g_dbN);
            g_dbLogged |= bit;
        }
    }
    g_dbN = g_dbParts = g_dbSkip = 0;
}
