/* settings_menu.inc - the in-game settings menu (docs/LAUNCHER_PLAN.md section 12.5, phase M2;
 * 2026-12-09, user: F10, the text sizes first; first look a plain dark panel, then (same day, user:
 * "style it like the game") the game-styled panel of the mockup).
 *
 * [Interface] MenuKey (default F10, 0 = off; off under [Debug] Stock) opens and closes a panel
 * over the game listing the [Text] sizes (ts_key, font_places.inc). Keys while it is open:
 *   Up / Down          select a size
 *   Left / Right       -10 / +10 percent (Shift: 1); from "follows" it starts at the size it follows
 *   Delete             back to "follows" (0: the size of its category, then Size)
 *   Backspace          undo every change since the menu opened
 *   F10 / Escape       close
 * Every change is written to SoulbringerModern.ini at once (WritePrivateProfileStringA: only that
 * line changes, comments stay) and applied through the live settings (ls_now -> tx_live), so the
 * text behind the panel changes while it is open. While open (and until the keys that closed it
 * are let go) the game gets no keyboard and no mouse buttons (dinput_mouse.inc); the game keeps
 * running (it is not paused). The menu key itself is always hidden from the game.
 *
 * Look: the frame is the quit box's brass pipes (the player's data\qu.b16), the sliders the options
 * screen's caps and rails (data\optblu.b16), read from the game folder at the first opening (no game
 * art ships); the text Soulbringer Uncial (labels, title) and Soulbringer Text (numbers, keys), the
 * mod's bundled faces. Nothing of its own is allocated: everything lives in the EAX message's texture
 * slot EN_SLOT and its buffer g_enPix (1024 x 1024 A8R8G8B8; the message uses rows 0-95):
 *   rows 128-233   the art: qu.b16 texels 0-127 x 0-105 at x 0; optblu.b16 texels 98-255 x 20-57 at
 *                  x 128; a white block at x 300 (solid fills)
 *   rows 240-1023  text strips, rendered at screen size (sharp) and packed in shelves
 * The panel is put together every frame from quads (frame pieces scaled like the game's own art,
 * strips 1:1) in the text bucket at EndFrame, laid out on a 4K design (SM_* below) scaled with the
 * screen height. The renderer doubles vertex colours: 0x80 = the texture's own colour (sm_col).
 *
 * The first part (sm_*) is plain C, shared with tests/menu/test_settings_menu.c (SM_TEST). */

#define SM_MIN   50              /* text sizes, as ts_clamp */
#define SM_MAX   600
#define SM_REPEAT_MS 400         /* held arrow keys: first repeat after 0.4 s ... */
#define SM_RATE_MS   60          /* ... then every 60 ms */
/* the atlas in the slot (texels) */
#define SM_SIDE    1024
#define SM_ART_Y   128           /* qu.b16 0-127 x 0-105 at (0, SM_ART_Y) */
#define SM_QU_W    128
#define SM_QU_H    106
#define SM_SL_X    128           /* optblu.b16 98-255 x 20-57 at (SM_SL_X, SM_ART_Y) */
#define SM_SL_SX   98
#define SM_SL_SY   20
#define SM_SL_W    158
#define SM_SL_H    38
#define SM_WHITE_X 300           /* 8 x 8 white block at (SM_WHITE_X, SM_ART_Y) */
#define SM_TXT_Y   240           /* text strips from here down */
/* the layout at 2160 lines (scaled with the screen height) */
#define SM_PW      1560          /* panel width */
#define SM_RH      74            /* row height */
#define SM_TOP     250           /* first row */
#define SM_BOT     200           /* below the last row */
#define SM_FS      3.0f          /* frame art: screen pixels per texel */
#define SM_SS      1.55f         /* slider art */
#define SM_SX0     640           /* slider span */
#define SM_SX1     1140

/* the size a row stands for: its own value if set, else its parent's, ...; 100 if none (ts_pct) */
static int sm_eff(const int* val, const signed char* par, int i) {
    for (; i >= 0; i = par[i]) if (val[i] > 0) return val[i] < SM_MIN ? SM_MIN : val[i] > SM_MAX ? SM_MAX : val[i];
    return 100;
}
/* a step of d percent from v (0 = follows: start from eff) */
static int sm_step(int v, int eff, int d) {
    int n = (v > 0 ? v : eff) + d;
    return n < SM_MIN ? SM_MIN : n > SM_MAX ? SM_MAX : n;
}
/* depth of row i in the tree (0 = Size) */
static int sm_depth(const signed char* par, int i) {
    int d = 0;
    for (i = par[i]; i >= 0 && d < 8; i = par[i]) d++;
    return d;
}
/* a key: fires when pressed, then after SM_REPEAT_MS every SM_RATE_MS while held. k[0] = down,
   k[1] = tick of the next repeat. Returns 1 when it fires. */
static int sm_key(DWORD* k, int down, DWORD now) {
    if (!down) { k[0] = 0; return 0; }
    if (!k[0]) { k[0] = 1; k[1] = now + SM_REPEAT_MS; return 1; }
    if ((long)(now - k[1]) >= 0) { k[1] = now + SM_RATE_MS; return 1; }
    return 0;
}
/* a settings key as a label: "MainMenu" -> "Main menu", "HudLabels" -> "HUD labels" */
static void sm_pretty(const char* k, char* out, int n) {
    int i, o = 0;
    for (i = 0; k[i] && o < n - 2; i++) {
        char c = k[i];
        if (i && c >= 'A' && c <= 'Z' && k[i - 1] >= 'a' && k[i - 1] <= 'z') { out[o++] = ' '; c = (char)(c + 32); }
        out[o++] = c;
    }
    out[o] = 0;
    if (out[0] == 'H' && out[1] == 'u' && out[2] == 'd' && (out[3] == ' ' || !out[3])) { out[1] = 'U'; out[2] = 'D'; }
}
/* shelf packing of w x h strips into the atlas below SM_TXT_Y; p[0] x, p[1] y, p[2] shelf height */
static int sm_pack(int* p, int w, int h, int* x, int* y) {
    if (w > SM_SIDE || h > SM_SIDE - SM_TXT_Y) return 0;
    if (p[0] + w > SM_SIDE) { p[0] = 0; p[1] += p[2] + 2; p[2] = 0; }
    if (p[1] + h > SM_SIDE) return 0;
    *x = p[0]; *y = p[1];
    p[0] += w + 2; if (h > p[2]) p[2] = h;
    return 1;
}
/* the renderer doubles vertex colours: a colour as it should look -> the vertex colour */
static DWORD sm_col(int a, DWORD rgb) {
    return ((DWORD)a << 24) | ((rgb >> 1) & 0x7F7F7Fu);
}
/* where row i's slider knob is: x from the size (50-600) in the span x0..x1 (caps cw, knob kw wide) */
static float sm_knob_x(int eff, float x0, float x1, float cw, float kw) {
    return x0 + cw + (eff - SM_MIN) * (x1 - x0 - 2 * cw - kw) / (float)(SM_MAX - SM_MIN);
}

#ifndef SM_TEST
/* ---------------------------------------------------------------- in the game */
__declspec(dllimport) BOOL  WINAPI WritePrivateProfileStringA(const char*, const char*, const char*, const char*);
__declspec(dllimport) void* WINAPI GetForegroundWindow(void);
__declspec(dllimport) DWORD WINAPI GetWindowThreadProcessId(void*, DWORD*);
static int   g_smOpen, g_smSel, g_smRendered, g_smUploaded, g_smSaved;   /* g_smBlock: dinput_mouse.inc */
static int   g_smVal[TS_N], g_smUndo[TS_N];
static signed char g_smPar[TS_N];
static DWORD g_smKeys[8][2];     /* up, down, left, right, delete, backspace, menu key, escape */
static int   g_smWasDown;        /* the menu key / Escape held at the last frame */
static int   g_smArt;            /* 0 not read, 1 the game's pages copied in, -1 missing (plain panel) */
static int   g_smScrH;           /* screen height the strips were rendered for */
static float g_smR = 1.0f;       /* strips rendered at r x their screen size (r < 1 only when they do not fit) */
typedef struct { short x, y, w, h; } SmStrip;
#define SM_HELP 6
static SmStrip g_smTitle, g_smLabel[TS_N], g_smValue[TS_N], g_smFollows, g_smHelp[SM_HELP];

/* DirectInput scan code of an F key (VK_F1 0x70 ...), for hiding it from the game's keyboard */
static int sm_dik(int vk) {
    if (vk >= 0x70 && vk <= 0x79) return 0x3B + (vk - 0x70);   /* F1-F10 */
    if (vk == 0x7A) return 0x57;                                /* F11 */
    if (vk == 0x7B) return 0x58;                                /* F12 */
    return -1;
}
static int sm_down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
static int sm_foreground(void) {
    DWORD pid = 0; void* w = GetForegroundWindow();
    if (!w) return 0;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

/* rows y0..y0+h-1, columns x0..x0+w-1 of a game page <game>\data\<name> into the atlas at (ax, ay);
   read a row at a time (nothing allocated); colour-keyed texels (alpha bit 0) transparent black */
static int sm_read_art(const char* name, int x0, int y0, int w, int h, int ax, int ay) {
    char path[700]; unsigned short row[256]; HANDLE f; DWORD got; int y, x, ok = 1;
    wsprintfA(path, "%sdata\\%s", g_dir, name);
    f = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (f == (HANDLE)-1) { LOG("settings menu: %s not found - plain panel\r\n", path); return 0; }
    for (y = 0; y < y0 + h && ok; y++) {
        ok = ReadFile(f, row, 512, &got, 0) && got == 512;
        if (!ok || y < y0) continue;
        for (x = 0; x < w; x++) {
            unsigned v = row[x0 + x];
            DWORD r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31;
            g_enPix[(ay + y - y0) * SM_SIDE + ax + x] = (v & 0x8000) ? 0xFF000000u | ((r * 255 / 31) << 16) | ((g * 255 / 31) << 8) | (b * 255 / 31) : 0;
        }
    }
    CloseHandle(f);
    if (!ok) LOG("settings menu: %s is not a 256 x 256 16-bit page - plain panel\r\n", path);
    return ok;
}
static void sm_load_art(void) {
    int x, y;
    for (y = SM_ART_Y; y < SM_TXT_Y; y++) for (x = 0; x < SM_SIDE; x++) g_enPix[y * SM_SIDE + x] = 0;
    for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) g_enPix[(SM_ART_Y + y) * SM_SIDE + SM_WHITE_X + x] = 0xFFFFFFFFu;
    g_smArt = sm_read_art("qu.b16", 0, 0, SM_QU_W, SM_QU_H, 0, SM_ART_Y) &&
              sm_read_art("optblu.b16", SM_SL_SX, SM_SL_SY, SM_SL_W, SM_SL_H, SM_SL_X, SM_ART_Y) ? 1 : -1;
    LOG("settings menu: %s\r\n", g_smArt > 0 ? "frame and sliders from the game's qu.b16 and optblu.b16" : "plain panel (game pages missing)");
}

/* glyph coverage composited over the atlas: colour rgb, at most amax (0-255), clipped to the strip */
static void sm_put(int x0, int y0, const unsigned char* cov, int cw, int ch, DWORD rgb, int amax, int cx0, int cy0, int cx1, int cy1) {
    int x, y;
    for (y = 0; y < ch; y++)
        for (x = 0; x < cw; x++) {
            int X = x0 + x, Y = y0 + y, sa = cov[y * cw + x] * amax / 255, da, oa, k;
            DWORD d, o = 0;
            if (!sa || X < cx0 || Y < cy0 || X >= cx1 || Y >= cy1) continue;
            d = g_enPix[Y * SM_SIDE + X]; da = (int)(d >> 24);
            oa = sa + da * (255 - sa) / 255;
            for (k = 0; k < 24; k += 8) {
                int s = (int)((rgb >> k) & 0xFF), t = (int)((d >> k) & 0xFF);
                o |= (DWORD)((s * sa + t * da * (255 - sa) / 255) / (oa ? oa : 1)) << k;
            }
            g_enPix[Y * SM_SIDE + X] = ((DWORD)oa << 24) | o;
        }
}
/* one strip of text (white with a dark shadow; tinted by the vertex colour) packed into the atlas */
static int sm_strip(FrCtx* c, int em, const char* s, int* pk, SmStrip* st) {
    static unsigned char cov[FPG_MAXW * FPG_MAXW];
    int i, w = 0, h = em * 3 / 2, base = em * 11 / 10, d = em / 16 + 1, x, y, pen;
    st->w = 0; st->h = 0;
    if (!s[0]) return 1;
    for (i = 0; s[i]; i++) { FpgMet m; if (fr_met(c, em, (unsigned char)s[i], &m)) w += m.adv; }
    w += d + 2;
    if (!sm_pack(pk, w, h + d, &x, &y)) return 0;
    st->x = (short)x; st->y = (short)y; st->w = (short)w; st->h = (short)(h + d);
    for (pen = 1, i = 0; s[i]; i++) {
        FpgMet m; int cw, ch, top;
        if (!fr_met(c, em, (unsigned char)s[i], &m)) continue;
        if (s[i] != ' ' && fr_glyph(c, (unsigned char)s[i], cov, &cw, &ch, &top)) {
            sm_put(x + pen + m.ox + d, y + base - top + d, cov, cw, ch, 0x000000u, 220, x, y, x + w, y + h + d);
            sm_put(x + pen + m.ox, y + base - top, cov, cw, ch, 0xFFFFFFu, 255, x, y, x + w, y + h + d);
        }
        pen += m.adv;
    }
    return 1;
}

static const char* const sm_uncial_fb[2] = { "Palatino Linotype", "Book Antiqua" };
static const char* const sm_text_fb[2] = { "Constantia", "Georgia" };
/* every text strip into the atlas at the screen's size (r < 1 if they would not fit) */
static __attribute__((noinline)) int sm_render(void) {
    char up[700], tp[700], t[64], k5[32], key[8];
    FrCtx cu, ct; int au, at, i, y, x, ok = 0, pk[3];
    float s;
    if (!fr_load()) return 0;
    if (!g_smArt) sm_load_art();
    wsprintfA(up, "%sSoulbringerModern\\fonts\\SoulbringerUncial-Regular.ttf", g_dir);
    wsprintfA(tp, "%s%s", g_dir, FR_MGRN_FILE);
    au = fr_AddFontResourceExA(up, 0x10 /*FR_PRIVATE*/, 0);
    at = fr_AddFontResourceExA(tp, 0x10, 0);
    fr_open_face(&cu, "Soulbringer Uncial", 400, sm_uncial_fb, 2);
    fr_open_face(&ct, FR_MGRN_FACE, 400, sm_text_fb, 2);
    g_smScrH = *EXE_SCREEN_H > 0 ? *EXE_SCREEN_H : 2160;
    wsprintfA(key, "F%d", g_cfgMenuKey - 0x6F);
    wsprintfA(k5, "%s / Esc  close", key);
    for (g_smR = 1.0f; g_smR > 0.3f; g_smR -= 0.1f) {
        s = g_smScrH / 2160.0f * g_smR;
        for (y = SM_TXT_Y; y < SM_SIDE; y++) for (x = 0; x < SM_SIDE; x++) g_enPix[y * SM_SIDE + x] = 0;
        pk[0] = 0; pk[1] = SM_TXT_Y; pk[2] = 0;
        ok = cu.dc && ct.dc && sm_strip(&cu, (int)(84 * s + 0.5f), "Text Sizes", pk, &g_smTitle) &&
             sm_strip(&ct, (int)(30 * s + 0.5f), "follows", pk, &g_smFollows);
        for (i = 0; ok && i < TS_N; i++) {
            sm_pretty(ts_key[i].key, t, sizeof t);
            ok = sm_strip(&cu, (int)((sm_depth(g_smPar, i) < 2 ? 44 : 38) * s + 0.5f), t, pk, &g_smLabel[i]);
            wsprintfA(t, "%d %%", sm_eff(g_smVal, g_smPar, i));
            if (ok) ok = sm_strip(&ct, (int)(42 * s + 0.5f), t, pk, &g_smValue[i]);
        }
        for (i = 0; ok && i < SM_HELP; i++) {
            const char* h = i == 0 ? "Up/Down  choose" : i == 1 ? "Left/Right  -10 / +10  (Shift: 1)" : i == 2 ? "Delete  follow" :
                            i == 3 ? (g_txIn >= 3 ? "Backspace  undo" : "Sizes apply at the next start") : i == 4 ? k5 : (g_txIn >= 3 ? "saved at once" : "");
            ok = sm_strip(&ct, (int)(32 * s + 0.5f), h, pk, &g_smHelp[i]);
        }
        if (ok) break;
    }
    fr_close(&cu); fr_close(&ct);
    if (au) fr_RemoveFontResourceExA(up, 0x10, 0);
    if (at) fr_RemoveFontResourceExA(tp, 0x10, 0);
    if (!ok) { LOG("settings menu: text could not be drawn\r\n"); return 0; }
    if (g_smR < 0.99f) LOG("settings menu: text drawn at %d %% of its size (does not fit the texture)\r\n", (int)(g_smR * 100 + 0.5f));
    g_smRendered = 1; g_smUploaded = 0;
    return 1;
}

/* ---- the panel, quad by quad (layout pixels at 2160 lines) */
static float g_smS, g_smX0, g_smY0;      /* scale and the panel's top-left corner on screen */
static void sm_quad(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, DWORD col) {
    static const int cx[6] = { 0, 1, 1, 0, 1, 0 }, cy[6] = { 0, 0, 1, 0, 1, 1 };
    float v6[48]; int k;
    x0 = g_smX0 + x0 * g_smS; x1 = g_smX0 + x1 * g_smS; y0 = g_smY0 + y0 * g_smS; y1 = g_smY0 + y1 * g_smS;
    for (k = 0; k < 6; k++) {
        float* e = v6 + k * 8;
        e[0] = cx[k] ? x1 : x0; e[1] = cy[k] ? y1 : y0; e[2] = 0.0f; e[3] = 1.0f;   /* depth 0: in front of the game's 2D (it writes depth) */
        ((DWORD*)e)[4] = col; ((DWORD*)e)[5] = 0;
        e[6] = (cx[k] ? u1 : u0) / SM_SIDE; e[7] = (cy[k] ? v1 : v0) / SM_SIDE;
    }
    ui_draw_quad(g_enBucket, EN_SLOT, g_enA3, v6);
}
/* a piece of the game's art: texel rectangle (tx0, ty0)-(tx1, ty1) of qu.b16 (sl = 0) or optblu.b16
   (sl = 1), drawn at (x, y) w x h layout pixels; fx/fy flip */
static void sm_art(int sl, float tx0, float ty0, float tx1, float ty1, float x, float y, float w, float h, int fx, int fy, DWORD col) {
    float ox = sl ? SM_SL_X - SM_SL_SX : 0, oy = sl ? SM_ART_Y - SM_SL_SY : SM_ART_Y;
    float u0 = tx0 + ox, u1 = tx1 + ox, v0 = ty0 + oy, v1 = ty1 + oy, t;
    if (g_smArt <= 0 || w <= 0 || h <= 0) return;
    if (fx) { t = u0; u0 = u1; u1 = t; }
    if (fy) { t = v0; v0 = v1; v1 = t; }
    sm_quad(x, y, x + w, y + h, u0, v0, u1, v1, col);
}
static void sm_fill(float x0, float y0, float x1, float y1, DWORD col) {
    sm_quad(x0, y0, x1, y1, SM_WHITE_X + 2, SM_ART_Y + 2, SM_WHITE_X + 6, SM_ART_Y + 6, col);
}
/* a text strip: left (al 0), centred (1) or right (2) at x, centred on y; its top-left on a whole
   screen pixel so the texels land 1:1 */
static void sm_text(const SmStrip* st, float x, float y, int al, DWORD col) {
    float w = st->w / (g_smS * g_smR), h = st->h / (g_smS * g_smR);   /* in layout pixels */
    float x0 = al == 0 ? x : al == 1 ? x - w * 0.5f : x - w, y0 = y - h * 0.5f, sx, sy;
    if (!st->w) return;
    sx = (float)(int)(g_smX0 + x0 * g_smS + 0.5f); sy = (float)(int)(g_smY0 + y0 * g_smS + 0.5f);
    x0 = (sx - g_smX0) / g_smS; y0 = (sy - g_smY0) / g_smS;
    sm_quad(x0, y0, x0 + w, y0 + h, st->x, st->y, st->x + st->w, st->y + st->h, col);
}
static float sm_tw(const SmStrip* st) { return st->w / (g_smS * g_smR); }

#define SM_GOLD 0xECC46Eu
#define SM_PALE 0xFAE8B4u
#define SM_DIM  0x968058u
#define SM_ARTC 0x808080u        /* vertex colour for the art as it is (the renderer doubles it) */
static __attribute__((noinline)) void sm_draw(void) {
    float W = SM_PW, H = SM_TOP + TS_N * SM_RH + SM_BOT, cx = W * 0.5f, F = SM_FS, SS = SM_SS;
    float cw = 23 * SS, ch = 38 * SS, kw = 23 * SS;
    DWORD art = 0xFF000000u | SM_ARTC;
    int i;
    g_smS = *EXE_SCREEN_H / 2160.0f;
    g_smX0 = (float)(int)((*EXE_SCREEN_W - W * g_smS) * 0.5f);
    g_smY0 = (float)(int)((*EXE_SCREEN_H - H * g_smS) * 0.5f);
    /* inside: near black; the quit box's amber glow behind the title */
    sm_fill(60, 60, W - 60, H - 60, sm_col(238, 0x060504u));
    if (g_smArt <= 0) {          /* no game pages: a thin gold frame */
        sm_fill(56, 56, W - 56, 60, sm_col(255, SM_GOLD)); sm_fill(56, H - 60, W - 56, H - 56, sm_col(255, SM_GOLD));
        sm_fill(56, 56, 60, H - 56, sm_col(255, SM_GOLD)); sm_fill(W - 60, 56, W - 56, H - 56, sm_col(255, SM_GOLD));
    }
    sm_art(0, 24, 60, 84, 106, 60, 70, W - 120, 150, 0, 0, 0xC8000000u | SM_ARTC);
    /* frame: top and bottom bands (stretched pipe), centre ornament, side pipes (tiled), clamps, corners */
    sm_art(0, 34, 0, 60, 30, 34 * F, 0, W - 68 * F, 30 * F, 0, 0, art);
    sm_art(0, 34, 0, 60, 30, 34 * F, H - 30 * F, W - 68 * F, 30 * F, 0, 1, art);
    sm_art(0, 60, 0, 128, 30, cx - 68 * F, 0, 68 * F, 30 * F, 0, 0, art);
    sm_art(0, 60, 0, 128, 30, cx, 0, 68 * F, 30 * F, 1, 0, art);
    sm_art(0, 60, 0, 128, 30, cx - 68 * F, H - 30 * F, 68 * F, 30 * F, 0, 1, art);
    sm_art(0, 60, 0, 128, 30, cx, H - 30 * F, 68 * F, 30 * F, 1, 1, art);
    {
        float y, th = 34 * F;
        for (y = 30 * F; y < H - 30 * F; y += th) {
            float h = y + th > H - 30 * F ? H - 30 * F - y : th;
            sm_art(0, 0, 30, 24, 30 + h / F, 0, y, 24 * F, h, 0, 0, art);
            sm_art(0, 0, 30, 24, 30 + h / F, W - 24 * F, y, 24 * F, h, 1, 0, art);
        }
        for (i = 1; i <= 2; i++) {
            float cy = (float)(int)(H * i / 3);
            sm_art(0, 0, 64, 24, 84, 0, cy, 24 * F, 20 * F, 0, 0, art);
            sm_art(0, 0, 64, 24, 84, W - 24 * F, cy, 24 * F, 20 * F, 1, 0, art);
        }
    }
    sm_art(0, 0, 0, 34, 30, 0, 0, 34 * F, 30 * F, 0, 0, art);
    sm_art(0, 0, 0, 34, 30, W - 34 * F, 0, 34 * F, 30 * F, 1, 0, art);
    sm_art(0, 0, 0, 34, 30, 0, H - 30 * F, 34 * F, 30 * F, 0, 1, art);
    sm_art(0, 0, 0, 34, 30, W - 34 * F, H - 30 * F, 34 * F, 30 * F, 1, 1, art);
    sm_text(&g_smTitle, cx, 150, 1, sm_col(255, SM_PALE));
    for (i = 0; i < TS_N; i++) {
        float y = SM_TOP + i * SM_RH, my = y + SM_RH * 0.5f, ry = y + (SM_RH - ch) * 0.5f;
        int own = g_smVal[i] > 0, eff = sm_eff(g_smVal, g_smPar, i);
        float k = sm_knob_x(eff, SM_SX0, SM_SX1, cw, kw);
        DWORD tc = sm_col(255, own ? (i == g_smSel ? SM_PALE : SM_GOLD) : SM_DIM);
        DWORD lit = (own ? 0xFF000000u : 0x8C000000u) | SM_ARTC, dim = 0x5A000000u | SM_ARTC;
        if (i == g_smSel) {
            sm_art(0, 24, 72, 84, 104, 70, y, W - 140, SM_RH, 0, 0, 0x96000000u | SM_ARTC);
            sm_fill(80, y, W - 80, y + 2, sm_col(200, 0xC8963Cu));
            sm_fill(80, y + SM_RH - 2, W - 80, y + SM_RH, sm_col(200, 0xC8963Cu));
        }
        sm_text(&g_smLabel[i], 110 + 46 * sm_depth(g_smPar, i), my + 2, 0, tc);
        /* slider: rail lit up to the knob, dim after; caps; knob */
        sm_art(1, 212, 20, 256, 58, SM_SX0 + cw, ry, k - SM_SX0 - cw, ch, 0, 0, own ? lit : dim);
        sm_art(1, 212, 20, 256, 58, k, ry, SM_SX1 - cw - k, ch, 0, 0, dim);
        sm_art(1, 186, 20, 209, 58, SM_SX0, ry, cw, ch, 1, 0, art);
        sm_art(1, 186, 20, 209, 58, SM_SX1 - cw, ry, cw, ch, 0, 0, art);
        sm_art(1, 98, 20, 121, 58, k, ry, kw, ch, 0, 0, lit);
        sm_text(&g_smValue[i], W - 110, my + 2, 2, tc);
        if (!own) sm_text(&g_smFollows, W - 270, my + 4, 2, sm_col(255, SM_DIM));
    }
    {
        float hy = SM_TOP + TS_N * SM_RH + 40, gap = 60, w0 = 0, w1 = 0, x;
        for (i = 0; i < 3; i++) w0 += sm_tw(&g_smHelp[i]) + (i ? gap : 0);
        for (i = 3; i < 6; i++) w1 += sm_tw(&g_smHelp[i]) + (i > 3 && g_smHelp[i].w ? gap : 0);
        for (i = 0, x = cx - w0 * 0.5f; i < 3; i++) { sm_text(&g_smHelp[i], x, hy + 20, 0, sm_col(255, SM_DIM)); x += sm_tw(&g_smHelp[i]) + gap; }
        for (i = 3, x = cx - w1 * 0.5f; i < 6; i++) { sm_text(&g_smHelp[i], x, hy + 66, 0, sm_col(255, SM_DIM)); x += sm_tw(&g_smHelp[i]) + gap; }
    }
}

static void sm_open(void) {
    int i;
    for (i = 0; i < TS_N; i++) {
        g_smPar[i] = ts_key[i].parent;
        g_smVal[i] = g_smUndo[i] = (int)GetPrivateProfileIntA(ts_key[i].section, ts_key[i].key, 0, g_lsIni);
    }
    g_smOpen = 1; g_smSaved = 0;
    if (g_smSel < 0 || g_smSel >= TS_N) g_smSel = 0;
    LOG("settings menu: opened\r\n");
    sm_render();
}
static void sm_set(int i, int v) {
    char t[16];
    if (v == g_smVal[i]) return;
    g_smVal[i] = v;
    wsprintfA(t, "%d", v);
    if (!WritePrivateProfileStringA(ts_key[i].section, ts_key[i].key, t, g_lsIni)) LOG("settings menu: could not write [%s] %s to %s\r\n", ts_key[i].section, ts_key[i].key, g_lsIni);
    g_smSaved++;
    ls_now();                    /* live_settings.inc: applied at once, not at the next file check */
    sm_render();
}

/* once per frame (EndFrame, main thread) */
static __attribute__((noinline)) void sm_frame(void) {
    DWORD now = GetTickCount();
    int fg, menu, esc, i;
    if (!g_cfgMenuKey || !g_lsIni[0]) return;
    fg = sm_foreground();
    menu = fg && sm_down(g_cfgMenuKey);
    esc = fg && sm_down(0x1B) && (g_smOpen || g_smKeys[7][0]);   /* Escape is the menu's only while it is open (and until let go after closing it) */
    if (sm_key(g_smKeys[6], menu, now) && g_smKeys[6][1] == now + SM_REPEAT_MS) {   /* pressed now (not a repeat) */
        if (g_smOpen) { g_smOpen = 0; LOG("settings menu: closed (%d change(s) saved)\r\n", g_smSaved); }
        else if (g_enCreated) sm_open();
        else LOG("settings menu: no texture slot yet\r\n");
    }
    if (g_smOpen && sm_key(g_smKeys[7], esc, now) && g_smKeys[7][1] == now + SM_REPEAT_MS) { g_smOpen = 0; LOG("settings menu: closed (%d change(s) saved)\r\n", g_smSaved); }
    if (!esc) g_smKeys[7][0] = 0;
    g_smWasDown = menu || esc;
    g_smBlock = g_smOpen || g_smWasDown;     /* the keys that closed it stay hidden until let go */
    if (!g_smOpen) return;
    if (fg) {
        int shift = sm_down(0x10), d = shift ? 1 : 10, e = sm_eff(g_smVal, g_smPar, g_smSel);
        if (sm_key(g_smKeys[0], sm_down(0x26), now)) g_smSel = (g_smSel + TS_N - 1) % TS_N;
        if (sm_key(g_smKeys[1], sm_down(0x28), now)) g_smSel = (g_smSel + 1) % TS_N;
        if (sm_key(g_smKeys[2], sm_down(0x25), now)) sm_set(g_smSel, sm_step(g_smVal[g_smSel], e, -d));
        if (sm_key(g_smKeys[3], sm_down(0x27), now)) sm_set(g_smSel, sm_step(g_smVal[g_smSel], e, d));
        if (sm_key(g_smKeys[4], sm_down(0x2E), now)) sm_set(g_smSel, 0);
        if (sm_key(g_smKeys[5], sm_down(0x08), now) && g_smKeys[5][1] == now + SM_REPEAT_MS) {
            for (i = 0; i < TS_N; i++) if (g_smVal[i] != g_smUndo[i]) sm_set(i, g_smUndo[i]);
            LOG("settings menu: undone\r\n");
        }
    }
    if (!g_smRendered || g_smScrH != *EXE_SCREEN_H) sm_render();
    if (!g_smRendered || !en_base()) return;           /* the slot has no cached copy yet */
    if (!g_smUploaded) { g_fpgQuiet = 1; fpg_write_pixels(EN_SLOT, g_enPix, EN_SIDE); g_fpgQuiet = 0; g_smUploaded = 1; }
}
/* at EndFrame, after the layout has placed this pass (hook_pre): the panel goes on top of everything.
   Added to a bucket, it would be drawn before the game's text and its menu 3D models (later
   materials / bucket 4; session 6052: menu words, options labels and an inventory item showed
   through). So the renderer draws everything the game queued first (RenderAllBuffers takes no
   arguments, the game calls it the same way before EndFrame), then the panel is the only thing
   left for EndFrame. The game's cursor is drawn with the rest, under the panel (the menu is
   keyboard-only). Session 8444: with the flush alone the game's text, cursor and models still showed
   through: they write depth (z 0.000 in the draw statistics) and the panel at z 0.0001 failed the
   depth test there; the panel is now drawn at z 0 (sm_quad), as near as the game's own 2D. */
static void sm_end_frame(void) {
    typedef void (__cdecl *RabFn)(void);
    if (!g_smOpen || !g_smUploaded || !g_enHaveText || !g_fn[IDX_RenderAllBuffers]) return;
    ((RabFn)g_fn[IDX_RenderAllBuffers])();
    tbf_pass_end();              /* text_buffer.inc: the renderer's buffers start again */
    sm_draw();
}
#endif
