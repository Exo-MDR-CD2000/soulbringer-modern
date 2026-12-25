/* brightness.inc - [Display] Brightness (10-300 %, default 100, live, Stock off; 2026-12-24, docs/BRIGHTNESS_PLAN.md):
 * the game's own brightness keys (F2 darker, F3 brighter; the keys the game has set) with a band on screen.
 *
 * The game (SoulbringeVCnoeax.exe) asks the renderer for a gamma object at its start (StealthExtension(1),
 * 0x5974F8; kept at [0x2090CD0]); its method 2 (thiscall, one float) sets the ramp to the original x
 * level / 100. The game's key routine (0x58D900) tests the two keys as held, not pressed: it moves the level
 * ([0x6B8574]) by 10 on every pass while a key is down, with no limits (a black screen below 0), and shows
 * nothing; the only way back to 100 was a restart (user, 2026-12-24).
 *
 * Here: the object's vtable is copied with method 2 replaced by br_game_set, which ignores the game's calls;
 * the keys are read at EndFrame instead: a press moves BR_STEP at once, held the first repeat after
 * BR_REPEAT_MS, then every BR_RATE_MS (user: "not as ludicrously fast as the original game"); 10-300 %.
 * The level is given to the original method 2, kept in [0x6B8574] too, and written to the ini when the
 * keys are let go (remembered between starts). [Display] Brightness is live (the settings menu's slider,
 * a text editor).
 *
 * The band (user's choice L of Brightness_Mockups V4, 2026-12-25; before it G3 of V3, with the game's moon and
 * sun and the level in a small orange tag: "without the sun symbols and an enlarged percentage value"): the
 * EAX notice's band (eax_notice.inc: the same place, gradient, gold rules, soft ends, margins just big enough
 * for its content), "Brightness" in Soulbringer Uncial, the options screen's slider (optblu.b16, as the
 * settings menu draws it) with a pale mark at 100 %, the level in orange Soulbringer Text at the title's
 * size. Texture: the EAX notice's slot EN_SLOT; rows 0-95 from x BR_X ("Brightness" and the digits, where
 * the EAX message's strips are: the band ends that message, and draws its own again if the message drew
 * after it; 2026-12-24: from x 512 they did not fit), the slider the settings menu's own copy (rows
 * 128-165, sm_load_art).
 *
 * The first part (br_*) is plain C, shared with tests/eax/test_brightness.c (BR_TEST). */
#define BR_LO        10
#define BR_HI        300
#define BR_STEP      5
#define BR_REPEAT_MS 400         /* held: the first repeat after 0.4 s ... */
#define BR_RATE_MS   80          /* ... then every 80 ms (10 -> 300 % in about 4.6 s) */
#define BR_SHOW_MS   1500        /* the band after the last press ... */
#define BR_FADE_MS   400         /* ... then fading */
#define BR_X         16          /* texture: "Brightness" and the digits, rows 0-95 from here (as EN_STRIP_X) */
#define BR_MAXQ      32
/* the layout at 4K (layout pixels = screen pixels at 2160 lines) */
#define BR_M         84          /* the letters from the band's ends: just inside the soft ends (EN_RAMP + 24) */
#define BR_GAP       50          /* title to slider, slider to level */
#define BR_SLW       620         /* the slider */
#define BR_SS        1.3f        /* slider art: pixels per texel */
#define BR_DIGITS    "0123456789 %"
#define BR_ND        12
/* the slider's texels in optblu.b16 (as sm_slider) and where the settings menu copies them (SM_SL_X, SM_ART_Y) */
#define BR_SL_DX     30          /* atlas x = optblu x + 30 (128 - 98) */
#define BR_SL_DY     108         /* atlas y = optblu y + 108 (128 - 20) */

/* the digits' strip: glyph i at x[i] in the strip, advance a[i]; d = the shadow's offset */
typedef struct { EnStrip st; short x[BR_ND], a[BR_ND]; int d; } BrDigs;

static int br_clamp(int v) { return v < BR_LO ? BR_LO : v > BR_HI ? BR_HI : v; }
/* one press or repeat: dir -1 darker, +1 brighter */
static int br_step(int v, int dir) { return br_clamp(v + dir * BR_STEP); }
/* a key: fires when pressed, then after BR_REPEAT_MS every BR_RATE_MS while held. k[0] = down, k[1] = next repeat */
static int br_key(DWORD* k, int down, DWORD now) {
    if (!down) { k[0] = 0; return 0; }
    if (!k[0]) { k[0] = 1; k[1] = now + BR_REPEAT_MS; return 1; }
    if ((long)(now - k[1]) >= 0) { k[1] = now + BR_RATE_MS; return 1; }
    return 0;
}
/* the band's opacity t ms after the last press */
static int br_alpha(DWORD t) {
    if (t >= BR_SHOW_MS + BR_FADE_MS) return 0;
    if (t <= BR_SHOW_MS) return 255;
    return (int)((BR_SHOW_MS + BR_FADE_MS - t) * 255 / BR_FADE_MS);
}
/* "120 %" */
static int br_text(int v, char* t) {
    int n = 0;
    if (v >= 100) t[n++] = (char)('0' + v / 100);
    if (v >= 10) t[n++] = (char)('0' + v / 10 % 10);
    t[n++] = (char)('0' + v % 10); t[n++] = ' '; t[n++] = '%'; t[n] = 0;
    return n;
}
static int br_dig(char c) { int k = 0; while (BR_DIGITS[k] && BR_DIGITS[k] != c) k++; return BR_DIGITS[k] ? k : -1; }
/* a number's width in texels (as drawn: advances, the shadow and a texel) */
static int br_numw(const BrDigs* q, const char* t) {
    int i, w = 0;
    for (i = 0; t[i]; i++) { int k = br_dig(t[i]); if (k >= 0) w += q->a[k]; }
    return w + q->d + 2;
}
/* the widest level ("300 %" with the widest digits): the tag keeps this width, so the band never moves */
static int br_numw_max(const BrDigs* q) {
    int k, m = 0;
    for (k = 0; k < 10; k++) if (q->a[k] > m) m = q->a[k];
    return 3 * m + q->a[10] + q->a[11] + q->d + 2;
}
/* the slider's knob: its left edge for level v on sx0..sx1 (caps cw, knob kw wide) */
static float br_knob(int v, float sx0, float sx1, float cw, float kw) {
    return sx0 + cw + (sx1 - sx0 - 2 * cw - kw) * (float)(br_clamp(v) - BR_LO) / (float)(BR_HI - BR_LO);
}
/* one triangle as a quad's 6 vertices (the second triangle empty), a texel (u, v) of side x side */
static void br_tri(float* v, float x0, float y0, float x1, float y1, float x2, float y2, float u, float t, DWORD c, int side) {
    float p[6][2] = { { x0, y0 }, { x1, y1 }, { x2, y2 }, { x2, y2 }, { x2, y2 }, { x2, y2 } };
    int k;
    for (k = 0; k < 6; k++) {
        float* e = v + k * 8;
        e[0] = p[k][0]; e[1] = p[k][1]; e[2] = 0.0001f; e[3] = 1.0f;
        ((DWORD*)e)[4] = c; ((DWORD*)e)[5] = 0; e[6] = u / side; e[7] = t / side;
    }
}

/* the band on a W x H screen (scaled with the height, 1:1 at 2160; centred at the top, at 5 %, as the EAX
   notice): title strip, digits, level, art (1: the slider's texels are in the texture, 0: a plain line),
   fade 0..255. Quads into v (48 floats each); returns how many. */
static int br_banner(float W, float H, const EnStrip* title, const BrDigs* q, int level, int art, int fade, float* v, int side) {
    char t[8];
    float s = H / 2160.0f, nw = (float)br_numw_max(q);
    float bwl = 2 * BR_M + title->w + BR_GAP + BR_SLW + BR_GAP + nw;
    float bx = (float)(int)((W - bwl * s) * 0.5f + 0.5f), by = (float)(int)(H * 0.05f + 0.5f);
    float gu = EN_GRAD_X + 2.0f, wu = EN_WHITE_X + 4.0f, x, y, gx;
    float cw = 23 * BR_SS, ch = 38 * BR_SS, kw = 23 * BR_SS, sx0, sx1, ry, k, nx;
    int n = 0, i;
    DWORD band = en_vc(255, 0xFFFFFFu, fade), clear = en_vc(0, 0xFFFFFFu, fade), full = en_vc(255, 0xFFFFFFu, fade);
    DWORD rule = en_vc(230, 0xC8963Cu, fade), rule0 = en_vc(0, 0xC8963Cu, fade), org = en_vc(255, 0xD2783Cu, fade);
    DWORD pale = en_vc(255, 0xFAE8B4u, fade), dim = en_vc(90, 0xFFFFFFu, fade), gold = en_vc(255, 0xC8963Cu, fade);
#define BR_X_(lx_) (bx + (lx_) * s)
#define BR_Y_(ly_) (by + (ly_) * s)
    for (i = 0; i < 3; i++) {    /* the band: as en_banner */
        float a = i == 0 ? 0 : i == 1 ? EN_RAMP : bwl - EN_RAMP, b = i == 0 ? EN_RAMP : i == 1 ? bwl - EN_RAMP : bwl;
        DWORD l = i == 0 ? clear : band, r = i == 2 ? clear : band, rl = i == 0 ? rule0 : rule, rr = i == 2 ? rule0 : rule;
        en_vq(v + 48 * n++, BR_X_(a), BR_Y_(0), BR_X_(b), BR_Y_(EN_BH), gu, 0.5f, gu, EN_TEXT_H - 0.5f, l, r, side);
        en_vq(v + 48 * n++, BR_X_(a), BR_Y_(0), BR_X_(b), BR_Y_(0) + 4 * s, wu, wu - EN_WHITE_X, wu, wu - EN_WHITE_X, rl, rr, side);
        en_vq(v + 48 * n++, BR_X_(a), BR_Y_(EN_BH) - 4 * s, BR_X_(b), BR_Y_(EN_BH), wu, wu - EN_WHITE_X, wu, wu - EN_WHITE_X, rl, rr, side);
    }
    /* "Brightness": at the left margin, centred on the band's height, on whole pixels */
    x = (float)(int)(BR_X_(BR_M) + 0.5f); y = (float)(int)(BR_Y_(EN_BH * 0.5f + 4) - title->h * s * 0.5f + 0.5f);
    en_vq(v + 48 * n++, x, y, x + title->w * s, y + title->h * s, title->x, title->y, title->x + title->w, title->y + title->h, pale, pale, side);
    /* the slider: lit up to the knob, dim after it, the caps, the 100 % mark, the knob (sm_slider) */
    sx0 = BR_M + title->w + BR_GAP; sx1 = sx0 + BR_SLW; ry = EN_BH * 0.5f - ch * 0.5f; k = br_knob(level, sx0, sx1, cw, kw);
    nx = br_knob(100, sx0, sx1, cw, kw) + kw * 0.5f;
    if (art) {
        en_vq(v + 48 * n++, BR_X_(sx0 + cw), BR_Y_(ry), BR_X_(k), BR_Y_(ry + ch), 212 + BR_SL_DX, 20 + BR_SL_DY, 256 + BR_SL_DX, 58 + BR_SL_DY, full, full, side);
        en_vq(v + 48 * n++, BR_X_(k), BR_Y_(ry), BR_X_(sx1 - cw), BR_Y_(ry + ch), 212 + BR_SL_DX, 20 + BR_SL_DY, 256 + BR_SL_DX, 58 + BR_SL_DY, dim, dim, side);
        en_vq(v + 48 * n++, BR_X_(sx0), BR_Y_(ry), BR_X_(sx0 + cw), BR_Y_(ry + ch), 209 + BR_SL_DX, 20 + BR_SL_DY, 186 + BR_SL_DX, 58 + BR_SL_DY, full, full, side);
        en_vq(v + 48 * n++, BR_X_(sx1 - cw), BR_Y_(ry), BR_X_(sx1), BR_Y_(ry + ch), 186 + BR_SL_DX, 20 + BR_SL_DY, 209 + BR_SL_DX, 58 + BR_SL_DY, full, full, side);
    } else {                     /* no game page: a thin gold line */
        en_vq(v + 48 * n++, BR_X_(sx0), BR_Y_(EN_BH * 0.5f - 2), BR_X_(sx1), BR_Y_(EN_BH * 0.5f + 2), wu, 4, wu, 4, gold, gold, side);
    }
    br_tri(v + 48 * n++, BR_X_(nx - 9), BR_Y_(ry - 15), BR_X_(nx + 9), BR_Y_(ry - 15), BR_X_(nx), BR_Y_(ry - 2), wu, 4, pale, side);
    if (art) en_vq(v + 48 * n++, BR_X_(k), BR_Y_(ry), BR_X_(k + kw), BR_Y_(ry + ch), 98 + BR_SL_DX, 20 + BR_SL_DY, 121 + BR_SL_DX, 58 + BR_SL_DY, full, full, side);
    else en_vq(v + 48 * n++, BR_X_(k), BR_Y_(ry + 6), BR_X_(k + kw), BR_Y_(ry + ch - 6), wu, 4, wu, 4, pale, pale, side);
    /* the level: orange, the title's size, centred in the room of the widest ("300 %", so the band never moves),
       on the title's line, glyph by glyph on whole pixels */
    br_text(level, t);
    gx = (float)(int)(BR_X_(sx1 + BR_GAP + (nw - br_numw(q, t)) * 0.5f) + 0.5f);
    y = (float)(int)(BR_Y_(EN_BH * 0.5f + 4) - q->st.h * s * 0.5f + 0.5f);
    for (i = 0; t[i] && n < BR_MAXQ; i++) {
        int d = br_dig(t[i]);
        float gw = (float)(q->a[d] + q->d + 1);
        if (t[i] != ' ') en_vq(v + 48 * n++, gx, y, gx + gw * s, y + q->st.h * s, q->st.x + q->x[d], q->st.y, q->st.x + q->x[d] + gw, q->st.y + q->st.h, org, org, side);
        gx = (float)(int)(gx + q->a[d] * s + 0.5f);
    }
#undef BR_X_
#undef BR_Y_
    return n;
}

#ifndef BR_TEST
/* ---------------------------------------------------------------- in the game */
__declspec(dllimport) unsigned WINAPI MapVirtualKeyA(unsigned, unsigned);
#define BR_OBJ   ((void* volatile*)0x2090CD0)          /* the game's gamma object (0x5974FE: mov [0x2090CD0],eax) */
#define BR_LEVEL ((volatile int*)0x6B8574)             /* the game's level */
#define BR_KEYS  ((volatile const unsigned char*)0x202F568)   /* the two keys' DirectInput codes: darker, brighter */
#define BR_SET_RVA 0x7650                              /* method 2 in D3d7Lib_orig.dll (0x10007650) */
typedef void (__thiscall *BrSetFn)(void*, float);
static int     g_brOk;            /* 0 not checked, 1 the exe has the known code, -1 not */
static void*   g_brObj;           /* the gamma object with our vtable */
static void**  g_brOldVt;         /* ... its own */
static void*   g_brVt[6];         /* the copy: method 2 = br_game_set */
static BrSetFn g_brSet;           /* the original method 2 */
static int     g_brLevel, g_brApplied, g_brSaved, g_brUnsaved, g_brBadObj, g_brGameCalls;
static DWORD   g_brK[2][2], g_brShown;
static int     g_brFilled, g_brUp, g_brArt, g_brEnSeen;   /* drawn into g_enPix (-1 could not be); uploaded; the slider is there; the EAX message drawn (then ours again) */
static EnStrip g_brTitle;
static BrDigs  g_brDig;

/* the game's calls of method 2 (its key routine): ignored, the level is ours */
static void __thiscall br_game_set(void* self, float lvl) { (void)self; (void)lvl; g_brGameCalls++; }

static int br_code_ok(void) {
    static const unsigned char dn[14] = { 0xA1, 0x74, 0x85, 0x6B, 0x00, 0x8B, 0x15, 0xD0, 0x0C, 0x09, 0x02, 0x83, 0xC0, 0xF6 };   /* 0x58D962: mov eax,[0x6B8574]; mov edx,[0x2090CD0]; add eax,-10 */
    static const unsigned char st[5] = { 0xA3, 0xD0, 0x0C, 0x09, 0x02 };                                                           /* 0x5974FE: mov [0x2090CD0],eax */
    const unsigned char *p = (const unsigned char*)0x58D962, *u = (const unsigned char*)0x58D9A5, *q = (const unsigned char*)0x5974FE;
    int i;
    if (g_brOk) return g_brOk > 0;
    g_brOk = -1;
    if (!readable(p, 14) || !readable(u, 14) || !readable(q, 5) || !readable((const void*)BR_OBJ, 4) || !readable((const void*)BR_LEVEL, 4) || !readable((const void*)BR_KEYS, 2)) return 0;
    for (i = 0; i < 14; i++) if (p[i] != dn[i] || u[i] != (i == 13 ? 0x0A : dn[i])) break;
    if (i < 14) { LOG("brightness: not the known game code at 0x58D962 - the game's own keys stay\r\n"); return 0; }
    for (i = 0; i < 5; i++) if (q[i] != st[i]) { LOG("brightness: not the known game code at 0x5974FE - the game's own keys stay\r\n"); return 0; }
    g_brOk = 1;
    return 1;
}
/* the game's gamma object: our vtable put in (again after the game makes a new one) */
static void br_hook_obj(void) {
    void* o = *BR_OBJ; void** vt; int i;
    if (!o || !readable(o, 4)) { g_brObj = 0; return; }
    vt = *(void***)o;
    if (vt == g_brVt) { g_brObj = o; return; }
    if (o == g_brObj && g_brBadObj) return;
    g_brObj = o; g_brBadObj = 0;
    if (!g_orig || !readable(vt, sizeof g_brVt) || (DWORD)vt[2] != (DWORD)g_orig + BR_SET_RVA) {
        g_brBadObj = 1;
        LOG("brightness: [0x2090CD0] %08X is not the renderer's gamma object - the level is not set\r\n", (DWORD)o);
        return;
    }
    for (i = 0; i < 6; i++) g_brVt[i] = vt[i];
    g_brOldVt = vt; g_brSet = (BrSetFn)vt[2]; g_brVt[2] = (void*)br_game_set;
    *(void***)o = g_brVt;
    g_brApplied = 0;             /* the level given again */
    LOG("brightness: gamma object %08X taken over (the game's keys ignored, F2/F3 read here)\r\n", (DWORD)o);
}
/* FreeLibrary: the object gets its own vtable back */
static void br_unhook(void) {
    if (g_brObj && g_brOldVt && readable(g_brObj, 4) && *(void***)g_brObj == g_brVt) *(void***)g_brObj = g_brOldVt;
    g_brObj = 0;
}
/* a DirectInput key code as a Windows key (the game's binding), else the default */
static int br_vk(unsigned char code, int def) {
    unsigned vk = code ? MapVirtualKeyA(code, 1 /*MAPVK_VSC_TO_VK*/) : 0;
    return vk ? (int)vk : def;
}
static int br_digits(FrCtx* c, int em, int x, BrDigs* q) {
    static unsigned char cov[FPG_MAXW * FPG_MAXW];
    int i, w = 1, h = em * 3 / 2, base = em * 11 / 10, d = em / 16 + 1, gap = em / 8 + d, pen;   /* gap: room for the shadow, each glyph drawn on its own */
    for (i = 0; BR_DIGITS[i]; i++) { FpgMet m; if (fr_met(c, em, (unsigned char)BR_DIGITS[i], &m)) w += m.adv + gap; }
    if (x + w > EN_SIDE || h + d > EN_TEXT_H || !fr_size(c, em)) return 0;
    q->st.x = (short)x; q->st.y = 0; q->st.w = (short)w; q->st.h = (short)(h + d); q->d = d;
    for (pen = 1, i = 0; BR_DIGITS[i]; i++) {
        FpgMet m; int cw, ch, top;
        q->x[i] = (short)pen; q->a[i] = 0;
        if (!fr_met(c, em, (unsigned char)BR_DIGITS[i], &m)) continue;
        q->a[i] = (short)m.adv;
        if (BR_DIGITS[i] != ' ' && fr_glyph(c, (unsigned char)BR_DIGITS[i], cov, &cw, &ch, &top)) {
            en_put(x + pen + m.ox + d, base - top + d, cov, cw, ch, 0x000000u, 220, x + pen + m.adv + gap / 2);
            en_put(x + pen + m.ox, base - top, cov, cw, ch, 0xFFFFFFu, 255, x + pen + m.adv + gap / 2);
        }
        pen += m.adv + gap;
    }
    return 1;
}
/* the band's pixels: the EAX notice's gradient and white block, "Brightness", the digits (the title's size),
   the slider (the settings menu's copy) */
static int br_render(void) {
    char up[700], tp[700]; FrCtx cu, ct; int au, at, x, y, ok;
    if (!fr_load()) return 0;
    for (y = 0; y < EN_TEXT_H; y++) for (x = BR_X; x < EN_SIDE; x++) g_enPix[y * EN_SIDE + x] = 0;
    en_gradient();
    for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) g_enPix[y * EN_SIDE + EN_WHITE_X + x] = 0xFFFFFFFFu;
    wsprintfA(up, "%sSoulbringerModern\\fonts\\SoulbringerUncial-Regular.ttf", g_dir);
    wsprintfA(tp, "%s%s", g_dir, FR_MGRN_FILE);
    au = fr_AddFontResourceExA(up, 0x10 /*FR_PRIVATE*/, 0);
    at = fr_AddFontResourceExA(tp, 0x10, 0);
    fr_open_face(&cu, "Soulbringer Uncial", 400, en_unc_fb, 2);
    fr_open_face(&ct, FR_MGRN_FACE, 400, en_txt_fb, 2);
    ok = cu.dc && ct.dc && en_strip(&cu, EN_EM_TITLE, "Brightness", BR_X, &g_brTitle);
    if (!ok) LOG("brightness: \"Brightness\" could not be drawn (fonts %d %d)\r\n", cu.dc != 0, ct.dc != 0);
    if (ok) {                    /* the title's size; smaller if it does not fit beside the title (never seen) */
        int em;
        for (em = EN_EM_TITLE, ok = 0; em >= EN_EM_TAG && !ok; em -= 4) ok = br_digits(&ct, em, g_brTitle.x + g_brTitle.w + 8, &g_brDig);
        if (!ok) LOG("brightness: the digits did not fit the texture\r\n");
        else LOG("brightness: band texts drawn (title %d x %d, digits %d x %d at %d px)\r\n", g_brTitle.w, g_brTitle.h, g_brDig.st.w, g_brDig.st.h, em + 4);
    }
    if (cu.dc) fr_close(&cu);
    if (ct.dc) fr_close(&ct);
    if (au) fr_RemoveFontResourceExA(up, 0x10, 0);
    if (at) fr_RemoveFontResourceExA(tp, 0x10, 0);
    if (!ok) return 0;
    if (!g_smArt) sm_load_art();
    g_brArt = g_smArt > 0;
    return 1;
}

/* once per frame (EndFrame, before it is forwarded, after the EAX notice) */
static __attribute__((noinline)) void br_frame(void) {
    DWORD now = GetTickCount();
    int fire = 0, dn, upk, held;
    if (!g_cfgBrightness || !br_code_ok()) return;
    if (g_cfgBrightness != g_brSaved) {          /* the start, the settings menu or a text editor */
        if (g_brSaved) LOG("brightness: %d %% from the ini\r\n", br_clamp(g_cfgBrightness));
        g_brLevel = br_clamp(g_cfgBrightness); g_brSaved = g_cfgBrightness; g_brUnsaved = 0;
    }
    br_hook_obj();
    /* the keys: the game's binding (F2 darker, F3 brighter), only while the game is in front and the settings menu closed */
    held = 0;
    if (sm_foreground() && !g_smOpen) {
        dn = sm_down(br_vk(BR_KEYS[0], 0x71)); upk = sm_down(br_vk(BR_KEYS[1], 0x72));
        if (dn && upk) dn = upk = 0;
        held = dn || upk;
        if (br_key(g_brK[0], dn, now)) { g_brLevel = br_step(g_brLevel, -1); fire = 1; }
        if (br_key(g_brK[1], upk, now)) { g_brLevel = br_step(g_brLevel, 1); fire = 1; }
    } else { g_brK[0][0] = g_brK[1][0] = 0; }
    if (fire) { g_brShown = now ? now : 1; if (g_brLevel != g_brSaved) g_brUnsaved = 1; }
    if (g_brObj && !g_brBadObj && g_brLevel != g_brApplied) {
        g_brSet(g_brObj, (float)g_brLevel);
        if (g_cfgLog && g_brApplied) LOG("brightness: %d %%\r\n", g_brLevel);
        else if (!g_brApplied) LOG("brightness: %d %% given to the gamma object\r\n", g_brLevel);
        g_brApplied = g_brLevel;
    }
    *(volatile int*)BR_LEVEL = g_brLevel;         /* the game's own count kept the same (it moved it while the keys were down) */
    if (g_brUnsaved && !held && g_lsIni[0]) {      /* let go: remembered for the next start */
        char t[16];
        wsprintfA(t, "%d", g_brLevel);
        if (WritePrivateProfileStringA("Display", "Brightness", t, g_lsIni)) {
            g_cfgBrightness = g_brSaved = g_brLevel;
            g_lsHave = ls_stat(&g_lsW0, &g_lsW1, &g_lsSize);   /* our own write: no reload for it */
            LOG("brightness: %d %% saved\r\n", g_brLevel);
        }
        g_brUnsaved = 0;
    }
    /* the band */
    if (!g_brShown) return;
    {
        static float v[48 * BR_MAXQ];
        int al = br_alpha(now - g_brShown), n, k;
        if (!al) { g_brShown = 0; return; }
        if (g_brFilled < 0 || !g_enCreated || !g_enHaveText) return;
        if (!g_enBase) g_brUp = 0;                /* a new texture (or not given its first upload yet): ours again */
        if (g_enFilled && !g_brEnSeen && g_brFilled > 0) g_brFilled = 0;   /* the EAX message drew over our strips */
        g_brEnSeen = g_enFilled;
        if (!en_base()) return;
        if (!g_brFilled) {
            if (!br_render()) { LOG("brightness: the band could not be drawn - the level still changes\r\n"); g_brFilled = -1; return; }
            g_brFilled = 1; g_brUp = 0;
        }
        if (!g_brUp) { fpg_write_rows(EN_SLOT, g_enPix, EN_SIDE, 0, SM_TXT_Y); g_brUp = 1; }
        g_enMsg = 0;                              /* the EAX message has the same place: it ends */
        n = br_banner((float)*EXE_SCREEN_W, (float)*EXE_SCREEN_H, &g_brTitle, &g_brDig, g_brLevel, g_brArt, al, v, EN_SIDE);
        for (k = 0; k < n; k++) ui_draw_quad(g_enBucket, EN_SLOT, g_enA3, v + 48 * k);
    }
}
#endif
