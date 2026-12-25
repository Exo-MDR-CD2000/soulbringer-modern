/* eax_notice.inc - is EAX on? A log line and a message on screen for [Sound] EaxNotice seconds (default 5; 10 before 2026-12-08).
 *
 * The no-EAX exe keeps the game's whole EAX 2.0 path (DEVLOG 2026-11-28 "EAX mapped"): at the
 * sound start it asks DirectSound for EAX 2.0 listener properties (0x698AF0) and, if a
 * DirectSound with EAX answers (DSOAL), sets bit 0 of [0x3671FC4] and [0x3672740] = 2. This
 * file only READS those values, the current EAX region [0x34FA158], and which dsound.dll the
 * game loaded (DSOAL in the game folder loads its OpenAL driver dsoal-aldrv.dll).
 *
 * The message is drawn from a texture of our own: one renderer slot (EN_SLOT, free in the
 * game) created like the font pages (A8R8G8B8, during the game's own texture creation, so the
 * renderer gives it a cached copy), filled with the text from GDI and refreshed with
 * IDirect3DDevice7::Load (fpg_write_pixels), drawn in the text bucket at EndFrame.
 *
 * Its look (2026-12-11, user's choice B of the mockups in soulbringer-github\eax-notice-mockups\):
 * the settings menu's title bar alone, a band EN_BH tall at 4K centred at the top, as wide as its text: the title
 * band's gradient (the menu's dark fill with the quit box's glow, qu.b16 texel 54, rows 72-104),
 * thin gold rules above and below, soft ends; "EAX 2.0 on" in Soulbringer Uncial, an orange
 * "DSOAL" tag like the menu's "next start" right after it (Soulbringer Text), the two centred
 * (user, after the first runs: no right-hand text, a band only as wide as the message). The texture holds only a gradient column, a white block and the two text strips (rows
 * 0-95: the settings menu has rows 96 and down); the band, rules, ends and the tag's border are
 * stretched quads with vertex colours and alphas (en_banner, up to EN_MAXQ quads).
 *
 * The first part (en_*) is plain C, shared with tests/eax/test_eax_notice.c.
 */
#define EN_SIDE   1024           /* texture side (the renderer makes square power-of-two surfaces) */
#define EN_TEXT_H 96             /* rows of the texture used by the message (the settings menu has 96 and down) */
#define EN_BH     104            /* the band at 4K (layout pixels = screen pixels at 2160 lines); its width follows the text */
#define EN_RAMP   60             /* soft ends */
#define EN_MARGIN 100            /* text from the band's ends (past the soft ends) */
#define EN_GRAD_X 0              /* texture: the band's gradient, a column 4 texels wide, rows 0-95 */
#define EN_WHITE_X 4             /* texture: a white block 8 x 8 (rules, tag border) */
#define EN_STRIP_X 16            /* texture: the text strips from here, side by side in rows 0-95 */
#define EN_EM_TITLE 54           /* letter sizes at 4K */
#define EN_EM_TAG   28
#define EN_TAG_GAP  28           /* title to tag */
#define EN_MAXQ   16
#define EN_MAX_S  60             /* [Sound] EaxNotice: seconds on screen, 1-60 (0 = off) ... */
#define EN_FADE_MS 600           /* ... the last 0.6 s fading out */

enum { EN_UNKNOWN, EN_ON, EN_OFF_DSOAL, EN_NO_DSOAL };

/* what to say: state from the game's EAX flag and the DirectSound in use */
static int en_state(int eaxOn, int dsoal) {
    if (eaxOn) return EN_ON;
    return dsoal ? EN_OFF_DSOAL : EN_NO_DSOAL;
}
static const char* en_text(int st, int ver, int dsoal) {
    if (st == EN_ON) return ver == 2 ? (dsoal ? "EAX 2.0 on (DSOAL)" : "EAX 2.0 on") : (dsoal ? "EAX on (DSOAL)" : "EAX on");
    if (st == EN_OFF_DSOAL) return "DSOAL found, but EAX is off";
    return 0;                    /* no DSOAL: nothing to show */
}

/* the banner's texts: title, tag (0 = none) */
static void en_parts(int st, int ver, int dsoal, const char** title, const char** tag) {
    *title = st == EN_ON ? (ver == 2 ? "EAX 2.0 on" : "EAX on") : "EAX off";
    *tag = dsoal ? "DSOAL" : 0;
}

/* opacity 0..255 of the message t ms after it appeared */
/* how long the message stays: [Sound] EaxNotice seconds, 1-60 */
static DWORD en_show_ms(int secs) {
    if (secs < 1) secs = 1;
    if (secs > EN_MAX_S) secs = EN_MAX_S;
    return (DWORD)secs * 1000u;
}
/* opacity t ms after it appeared, on screen for show ms (the last EN_FADE_MS fading out) */
static int en_alpha(DWORD t, DWORD show) {
    if (t >= show) return 0;
    if (t <= show - EN_FADE_MS) return 255;
    return (int)((show - t) * 255 / EN_FADE_MS);
}

/* a strip of text in the texture (texels) */
typedef struct { short x, y, w, h; } EnStrip;
/* a vertex colour: the colour as shown (the renderer doubles vertex colours: halved), alpha x fade */
static DWORD en_vc(int a, DWORD rgb, int fade) { return ((DWORD)(a * fade / 255) << 24) | ((rgb >> 1) & 0x7F7F7Fu); }
/* one quad (6 vertices of x, y, z, rhw, diffuse, specular, u, v): screen rectangle, texture rectangle in
   texels of a side x side texture, the left and right edges' colours (soft ends) */
static void en_vq(float* v, float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, DWORD cl, DWORD cr, int side) {
    static const int cx[6] = { 0, 1, 1, 0, 1, 0 }, cy[6] = { 0, 0, 1, 0, 1, 1 };
    int k;
    for (k = 0; k < 6; k++) {
        float* e = v + k * 8;
        e[0] = cx[k] ? x1 : x0; e[1] = cy[k] ? y1 : y0; e[2] = 0.0001f; e[3] = 1.0f;
        ((DWORD*)e)[4] = cx[k] ? cr : cl; ((DWORD*)e)[5] = 0;
        e[6] = (cx[k] ? u1 : u0) / side; e[7] = (cy[k] ? v1 : v0) / side;
    }
}
/* the banner on a W x H screen (layout scaled with the height, 1:1 at 2160; centred at the top, at 5 %),
   st[0] title, st[1] tag (w 0 = none), centred together; fade 0..255. Quads into v (48 floats each); returns
   how many. Text quads on whole pixels, so the strips stay sharp at 4K. */
static int en_banner(float W, float H, const EnStrip* st, int fade, float* v, int side) {
    float tagw = st[1].w ? st[1].w + 16.0f : 0, cw = st[0].w + (st[1].w ? EN_TAG_GAP + tagw : 0), bwl = cw + 2 * EN_MARGIN;
    float s = H / 2160.0f, bx = (float)(int)((W - bwl * s) * 0.5f + 0.5f), by = (float)(int)(H * 0.05f + 0.5f);
    float gu = EN_GRAD_X + 2.0f, wu = EN_WHITE_X + 4.0f, x, y;
    int n = 0, k;
    DWORD band = en_vc(255, 0xFFFFFFu, fade), clear = en_vc(0, 0xFFFFFFu, fade);
    DWORD rule = en_vc(230, 0xC8963Cu, fade), rule0 = en_vc(0, 0xC8963Cu, fade), org = en_vc(255, 0xD2783Cu, fade);
#define EN_X(lx) (bx + (lx) * s)
#define EN_Y(ly) (by + (ly) * s)
    /* band: gradient column stretched, ends fading in and out; rules at the top and bottom alike */
    for (k = 0; k < 3; k++) {
        float a = k == 0 ? 0 : k == 1 ? EN_RAMP : bwl - EN_RAMP, b = k == 0 ? EN_RAMP : k == 1 ? bwl - EN_RAMP : bwl;
        DWORD l = k == 0 ? clear : band, r = k == 2 ? clear : band, rl = k == 0 ? rule0 : rule, rr = k == 2 ? rule0 : rule;
        en_vq(v + 48 * n++, EN_X(a), EN_Y(0), EN_X(b), EN_Y(EN_BH), gu, 0.5f, gu, EN_TEXT_H - 0.5f, l, r, side);
        en_vq(v + 48 * n++, EN_X(a), EN_Y(0), EN_X(b), EN_Y(0) + 4 * s, wu, wu - EN_WHITE_X, wu, wu - EN_WHITE_X, rl, rr, side);
        en_vq(v + 48 * n++, EN_X(a), EN_Y(EN_BH) - 4 * s, EN_X(b), EN_Y(EN_BH), wu, wu - EN_WHITE_X, wu, wu - EN_WHITE_X, rl, rr, side);
    }
    /* title: at the left margin (the title and tag centred in the band), centred on the band's height */
    x = (float)(int)(EN_X(EN_MARGIN) + 0.5f); y = (float)(int)(EN_Y(EN_BH * 0.5f + 4) - st[0].h * s * 0.5f + 0.5f);
    en_vq(v + 48 * n++, x, y, x + st[0].w * s, y + st[0].h * s, st[0].x, st[0].y, st[0].x + st[0].w, st[0].y + st[0].h, en_vc(255, 0xFAE8B4u, fade), en_vc(255, 0xFAE8B4u, fade), side);
    /* tag: a 2-pixel orange border round its text, after the title */
    if (st[1].w) {
        float t0 = (float)(int)(x + st[0].w * s + EN_TAG_GAP * s + 0.5f), bw = tagw * s, bh = 44 * s, t1 = (float)(int)(EN_Y(EN_BH * 0.5f) - bh * 0.5f + 0.5f), b2 = 2 * s;
        if (b2 < 1) b2 = 1;
        en_vq(v + 48 * n++, t0, t1, t0 + bw, t1 + b2, wu, 4, wu, 4, org, org, side);
        en_vq(v + 48 * n++, t0, t1 + bh - b2, t0 + bw, t1 + bh, wu, 4, wu, 4, org, org, side);
        en_vq(v + 48 * n++, t0, t1, t0 + b2, t1 + bh, wu, 4, wu, 4, org, org, side);
        en_vq(v + 48 * n++, t0 + bw - b2, t1, t0 + bw, t1 + bh, wu, 4, wu, 4, org, org, side);
        x = (float)(int)(t0 + 8 * s + 0.5f); y = (float)(int)(t1 + (bh - st[1].h * s) * 0.5f + 0.5f);
        en_vq(v + 48 * n++, x, y, x + st[1].w * s, y + st[1].h * s, st[1].x, st[1].y, st[1].x + st[1].w, st[1].y + st[1].h, org, org, side);
    }
#undef EN_X
#undef EN_Y
    return n;
}

#ifndef EN_TEST
/* ---------------------------------------------------------------- in the game */
#define EN_SLOT 0xF0             /* renderer texture slot for the message (the game uses far fewer) */
#define EN_EAX_FLAGS  ((volatile const DWORD*)0x3671FC4)   /* bit 0 = EAX on */
#define EN_EAX_VER    ((volatile const DWORD*)0x3672740)   /* 2 = EAX 2.0 */
#define EN_EAX_REGION ((volatile const DWORD*)0x34FA158)   /* current EAX region 0-6 */
static int   g_enOk;             /* 0 not checked, 1 the exe has the known code, -1 not */
static int   g_enState = EN_UNKNOWN, g_enDsoal, g_enLastOn = -1, g_enLastRegion = -1;
static DWORD g_enFirst, g_enShown; /* tick of the first frame; tick the message appeared (0 = not yet) */
static const char* g_enMsg;
static DWORD g_enDesc[16];
static int   g_enHaveDesc, g_enCreated, g_enFilled, g_enBase;
static const char* g_enPart[2];  /* the banner's title and tag (or 0) (en_parts) */
static EnStrip g_enS[2];         /* ... their strips in the texture */
static DWORD g_enBucket, g_enA3; static int g_enHaveText;
static DWORD g_enPix[EN_SIDE * EN_SIDE];
static unsigned char g_enZero[EN_SIDE * EN_SIDE];

static int en_code_ok(void) {
    static const unsigned char want[7] = { 0xA1, 0xC4, 0x1F, 0x67, 0x03, 0xA8, 0x01 };   /* 0x698AF6: mov eax,[0x3671FC4]; test al,1 */
    static const unsigned char reg[5]  = { 0xA1, 0x58, 0xA1, 0x4F, 0x03 };               /* 0x491436: mov eax,[0x34FA158] */
    const unsigned char* p = (const unsigned char*)0x698AF6, *q = (const unsigned char*)0x491436;
    int i;
    if (g_enOk) return g_enOk > 0;
    g_enOk = -1;
    if (!readable(p, 7) || !readable(q, 5) || !readable((const void*)EN_EAX_FLAGS, 4) || !readable((const void*)EN_EAX_VER, 4) || !readable((const void*)EN_EAX_REGION, 4)) return 0;
    for (i = 0; i < 7; i++) if (p[i] != want[i]) return 0;
    for (i = 0; i < 5; i++) if (q[i] != reg[i]) return 0;
    g_enOk = 1;
    return 1;
}

/* DSOAL: the dsound.dll the game uses is in the game folder and its OpenAL driver is loaded */
static int en_dsoal(char* path, int n) {
    HMODULE d = GetModuleHandleA("dsound.dll");
    int i, ln;
    path[0] = 0;
    if (!d) return 0;
    ln = (int)GetModuleFileNameA(d, path, (DWORD)n);
    for (i = 0; g_dir[i]; i++) if (i >= ln || (path[i] | 0x20) != (g_dir[i] | 0x20)) return 0;
    return GetModuleHandleA("dsoal-aldrv.dll") != 0;
}

/* the banner's pixels (rows 0-95): the band's gradient column, a white block and the two text strips.
   Gradient: the settings menu's title band as it shows (dark fill 0x0E0A06 with the quit box's glow,
   qu.b16 texel 54 rows 72-104, at alpha 0x78 over it; sm_title), stretched to 96 rows; without the
   page a plain brown gradient. Text white with a dark shadow like the menu's strips (sm_strip), coloured
   by the vertices: Soulbringer Uncial for the title, Soulbringer Text for the tag. */
static const char* const en_unc_fb[2] = { "Palatino Linotype", "Book Antiqua" };
static const char* const en_txt_fb[2] = { "Constantia", "Georgia" };
static void en_put(int x0, int y0, const unsigned char* cov, int cw, int ch, DWORD rgb, int amax, int cx1) {
    int x, y;
    for (y = 0; y < ch; y++)
        for (x = 0; x < cw; x++) {
            int X = x0 + x, Y = y0 + y, c = cov[y * cw + x], sa, da, oa, k;
            DWORD d, o = 0;
            if (!c || X < 0 || Y < 0 || X >= cx1 || Y >= EN_TEXT_H) continue;
            sa = c * amax / 255; d = g_enPix[Y * EN_SIDE + X]; da = (int)(d >> 24);
            if (sa == 255 || !da) { g_enPix[Y * EN_SIDE + X] = ((DWORD)sa << 24) | (rgb & 0xFFFFFFu); continue; }
            oa = sa + da * (255 - sa) / 255;
            for (k = 0; k < 24; k += 8) o |= (DWORD)((((rgb >> k) & 0xFF) * sa + ((d >> k) & 0xFF) * da * (255 - sa) / 255) / (oa ? oa : 1)) << k;
            g_enPix[Y * EN_SIDE + X] = ((DWORD)oa << 24) | o;
        }
}
static int en_strip(FrCtx* c, int em, const char* t, int x, EnStrip* st) {
    static unsigned char cov[FPG_MAXW * FPG_MAXW];
    int i, w = 0, h = em * 3 / 2, base = em * 11 / 10, d = em / 16 + 1, pen;
    st->w = st->h = 0;
    if (!t || !t[0]) return 1;
    for (i = 0; t[i]; i++) { FpgMet m; if (fr_met(c, em, (unsigned char)t[i], &m)) w += m.adv; }
    w += d + 2;
    if (x + w > EN_SIDE || h + d > EN_TEXT_H || !fr_size(c, em)) return 0;
    for (pen = 1, i = 0; t[i]; i++) {
        FpgMet m; int cw, ch, top;
        if (!fr_met(c, em, (unsigned char)t[i], &m)) continue;
        if (t[i] != ' ' && fr_glyph(c, (unsigned char)t[i], cov, &cw, &ch, &top)) {
            en_put(x + pen + m.ox + d, base - top + d, cov, cw, ch, 0x000000u, 220, x + w);
            en_put(x + pen + m.ox, base - top, cov, cw, ch, 0xFFFFFFu, 255, x + w);
        }
        pen += m.adv;
    }
    st->x = (short)x; st->y = 0; st->w = (short)w; st->h = (short)(h + d);
    return 1;
}
static void en_gradient(void) {
    char path[700]; unsigned short row[256]; DWORD glow[33]; HANDLE f; DWORD got; int y, k, ok = 1;
    wsprintfA(path, "%sdata\\qu.b16", g_dir);
    f = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (f == (HANDLE)-1) ok = 0;
    for (y = 0; ok && y <= 104; y++) {
        ok = ReadFile(f, row, 512, &got, 0) && got == 512;
        if (ok && y >= 72) {
            unsigned v = row[54];
            glow[y - 72] = (v & 0x8000) ? (((v >> 10) & 31) * 255 / 31) << 16 | (((v >> 5) & 31) * 255 / 31) << 8 | ((v & 31) * 255 / 31) : 0;
        }
    }
    if (f != (HANDLE)-1) CloseHandle(f);
    for (y = 0; y < EN_TEXT_H; y++) {
        DWORD g = ok ? glow[y * 33 / EN_TEXT_H] : (DWORD)(0x30 + y) << 16 | (DWORD)(0x20 + y * 2 / 3) << 8 | 0x08, o = 0;
        for (k = 0; k < 24; k += 8) o |= (DWORD)(((0x0E0A06u >> k) & 0xFF) * 135 / 255 + ((g >> k) & 0xFF) * 120 / 255) << k;
        for (k = 0; k < 4; k++) g_enPix[y * EN_SIDE + EN_GRAD_X + k] = 0xF5000000u | o;
    }
}
static __attribute__((noinline)) int en_render(void) {
    char up[700], tp[700]; FrCtx cu, ct; int au, at, x, y, ok;
    if (!fr_load()) return 0;
    memset(g_enPix, 0, EN_SIDE * EN_TEXT_H * 4);   /* the message's rows only: the settings menu has rows 96 and down (brightness.inc draws its strips here again after) */
    en_gradient();
    for (y = 0; y < 8; y++) for (x = 0; x < 8; x++) g_enPix[y * EN_SIDE + EN_WHITE_X + x] = 0xFFFFFFFFu;
    wsprintfA(up, "%sSoulbringerModern\\fonts\\SoulbringerUncial-Regular.ttf", g_dir);
    wsprintfA(tp, "%s%s", g_dir, FR_MGRN_FILE);
    au = fr_AddFontResourceExA(up, 0x10 /*FR_PRIVATE*/, 0);
    at = fr_AddFontResourceExA(tp, 0x10, 0);
    fr_open_face(&cu, "Soulbringer Uncial", 400, en_unc_fb, 2);
    fr_open_face(&ct, FR_MGRN_FACE, 400, en_txt_fb, 2);
    ok = cu.dc && ct.dc && en_strip(&cu, EN_EM_TITLE, g_enPart[0], EN_STRIP_X, &g_enS[0]);
    if (ok) ok = en_strip(&ct, EN_EM_TAG, g_enPart[1], g_enS[0].x + g_enS[0].w + 4, &g_enS[1]);
    if (cu.dc) fr_close(&cu);
    if (ct.dc) fr_close(&ct);
    if (au) fr_RemoveFontResourceExA(up, 0x10, 0);
    if (at) fr_RemoveFontResourceExA(tp, 0x10, 0);
    return ok;
}

/* every renderer call (main thread), before it is forwarded */
static void en_hook(int idx, const DWORD* a, DWORD caller) {
    if (!g_cfgEaxNotice && !g_cfgMenuKey && !g_cfgBrightness) return;     /* the slot also serves the settings menu and the brightness band */
    if (idx == IDX_CreateTexture && a[0] == 0x4E && !g_enHaveDesc && readable((const void*)a[1], 0x40)) {   /* the game's font page descriptor, as a template */
        int i; for (i = 0; i < 16; i++) g_enDesc[i] = ((const DWORD*)a[1])[i];
        g_enDesc[1] = g_enDesc[2] = EN_SIDE; g_enDesc[3] = 1; g_enDesc[4] = FPG_FORMAT_A8R8G8B8;
        g_enDesc[12] &= ~0xA0u;  /* no size doubling or clamping */
        g_enHaveDesc = 1;
    }
    if (idx == IDX_CreateTexture && a[0] == EN_SLOT) { g_enCreated = 0; g_enFilled = 0; g_enBase = 0; g_cfgMenuKey = 0; LOG("eax notice: the game uses texture slot %02X itself - no message, no settings menu\r\n", EN_SLOT); g_cfgEaxNotice = 0; return; }
    if (idx == IDX_DestroyAllTextures) { g_enCreated = 0; g_enFilled = 0; g_enBase = 0; }
    if (idx == IDX_AddTri && caller == TEXT_CALLER) { g_enBucket = a[0]; g_enA3 = a[3]; g_enHaveText = 1; }
    /* the game creates its textures once, at the start, before the first frame - before the message is
       known (DEVLOG: the first build waited for the message and never got its texture): create it now */
    if (idx == IDX_EndTextureCreation && !g_enCreated && g_enHaveDesc && fpg_renderer_ok() && !fp_slot(EN_SLOT)) {
        typedef long (__cdecl *CreateFn)(DWORD, DWORD*);
        long r = ((CreateFn)g_fn[IDX_CreateTexture])(EN_SLOT, g_enDesc);   /* inside the game's texture creation: gets a cached copy at its end */
        g_enCreated = 1;
        LOG("eax notice: texture slot %02X created (%ld)\r\n", EN_SLOT, r);
    }
}

/* the slot made and given the renderer's own (transparent) upload once: 1 when it can be written */
static int en_base(void) {
    const unsigned char* rec;
    typedef void (__cdecl *OverFn)(DWORD, DWORD, const void*);
    if (!g_enCreated) return 0;
    if (g_enBase) return 1;
    rec = fp_slot(EN_SLOT);
    if (!rec || *(const int*)(rec + 0x60) < 0) return 0;              /* no cached copy yet */
    ((OverFn)g_fn[IDX_OverWriteTexture])(EN_SLOT, 0, g_enZero);
    g_enBase = 1;
    return 1;
}

/* once per frame (EndFrame, before it is forwarded): state, log, message */
static __attribute__((noinline)) void en_frame(void) {
    DWORD now = GetTickCount();
    int on, ver, region;
    if (!g_enFirst) g_enFirst = now ? now : 1;
    if (!en_code_ok()) return;
    on = (int)(*EN_EAX_FLAGS & 1); ver = (int)*EN_EAX_VER; region = (int)*EN_EAX_REGION;
    if (on != g_enLastOn) {
        char path[300];
        g_enDsoal = en_dsoal(path, sizeof path);
        LOG("eax: %s%s; DirectSound: %s%s\r\n", on ? "on, version " : "off",
            on ? (ver == 2 ? "2.0" : ver == 1 ? "1.0" : "?") : "", path[0] ? path : "(not loaded)",
            g_enDsoal ? " (DSOAL, OpenAL driver dsoal-aldrv.dll loaded)" : path[0] ? " (not DSOAL: Windows' DirectSound has no EAX)" : "");
        flush();
        g_enLastOn = on;
    }
    if (g_enState == EN_UNKNOWN && (on || now - g_enFirst > 5000)) {   /* EAX is switched on at the sound start: give it 5 s */
        char path[300];
        g_enDsoal = en_dsoal(path, sizeof path);
        g_enState = en_state(on, g_enDsoal);
        g_enMsg = g_cfgEaxNotice ? en_text(g_enState, ver, g_enDsoal) : 0;
        en_parts(g_enState, ver, g_enDsoal, &g_enPart[0], &g_enPart[1]);
        LOG("eax notice: %s\r\n", g_enMsg ? g_enMsg : g_cfgEaxNotice ? "nothing to show (no DSOAL)" : "off ([Sound] EaxNotice=0)");
    }
    if (g_cfgLog && on && region != g_enLastRegion) { LOG("eax: region %d\r\n", region); g_enLastRegion = region; }
    if (!g_enMsg || !g_enCreated) return;
    if (!g_enFilled) {
        if (!en_base()) return;                                          /* the renderer's own upload first (transparent) */
        if (!en_render()) { LOG("eax notice: text could not be drawn - no message\r\n"); g_enMsg = 0; return; }
        fpg_write_pixels(EN_SLOT, g_enPix, EN_SIDE);
        g_enFilled = 1;
        LOG("eax notice: \"%s\" shown for %u s\r\n", g_enMsg, en_show_ms(g_cfgEaxNotice) / 1000); flush();
    }
    if (!g_enHaveText) return;
    if (!g_enShown) g_enShown = now ? now : 1;
    {
        static float v[48 * EN_MAXQ];
        int al = en_alpha(now - g_enShown, en_show_ms(g_cfgEaxNotice)), n, k;
        if (!al) { g_enMsg = 0; return; }
        n = en_banner((float)*EXE_SCREEN_W, (float)*EXE_SCREEN_H, g_enS, al, v, EN_SIDE);
        for (k = 0; k < n; k++) ui_draw_quad(g_enBucket, EN_SLOT, g_enA3, v + 48 * k);
    }
}
#endif
