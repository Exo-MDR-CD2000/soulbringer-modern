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
 * IDirect3DDevice7::Load (fpg_write_pixels), drawn as one quad in the text bucket at EndFrame.
 *
 * The first part (en_*) is plain C, shared with tests/eax/test_eax_notice.c.
 */
#define EN_SIDE   1024           /* texture side (the renderer makes square power-of-two surfaces) */
#define EN_TEXT_H 96             /* rows of the texture used by the message */
#define EN_EM     56             /* letter size in texture pixels */
#define EN_PAD    18             /* box margin around the text */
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

/* the box behind the text: black at 70 %, w x h texels from the top-left corner */
static void en_box(DWORD* px, int side, int w, int h) {
    int x, y;
    for (y = 0; y < h && y < side; y++)
        for (x = 0; x < w && x < side; x++) px[y * side + x] = 0xB4000000u;
}
/* one glyph's coverage (0..255) at (x, y): white over the box, alpha = the larger of the two */
static void en_blit(DWORD* px, int side, int x0, int y0, const unsigned char* cov, int cw, int ch) {
    int x, y;
    for (y = 0; y < ch; y++)
        for (x = 0; x < cw; x++) {
            int X = x0 + x, Y = y0 + y, c = cov[y * cw + x];
            DWORD* p; int a, v;
            if (X < 0 || Y < 0 || X >= side || Y >= side || !c) continue;
            p = &px[Y * side + X];
            a = (int)(*p >> 24); if (c > a) a = c;
            v = c * 255 / (a ? a : 1);           /* white share, so that over black it shows c */
            if (v > 255) v = 255;
            *p = ((DWORD)a << 24) | ((DWORD)v << 16) | ((DWORD)v << 8) | (DWORD)v;
        }
}

/* the quad (6 vertices of x, y, z, rhw, diffuse, specular, u, v): the box (bw x bh texels)
   centred at the top of a W x H screen, scaled with the screen height (1:1 at 2160) */
static void en_quad(float W, float H, int bw, int bh, int side, int alpha, float* v6) {
    static const int cx[6] = { 0, 1, 1, 0, 1, 0 }, cy[6] = { 0, 0, 1, 0, 1, 1 };
    float s = H / 2160.0f, w = bw * s, h = bh * s, x0 = (W - w) * 0.5f, y0 = H * 0.05f;
    int k;
    for (k = 0; k < 6; k++) {
        float* e = v6 + k * 8;
        e[0] = x0 + cx[k] * w; e[1] = y0 + cy[k] * h; e[2] = 0.0001f; e[3] = 1.0f;
        ((DWORD*)e)[4] = ((DWORD)alpha << 24) | 0x00FFFFFFu; ((DWORD*)e)[5] = 0;
        e[6] = cx[k] * (float)bw / side; e[7] = cy[k] * (float)bh / side;
    }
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
static int   g_enHaveDesc, g_enCreated, g_enFilled, g_enBase, g_enBoxW, g_enBoxH;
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

/* the message's pixels: box + text from GDI in Soulbringer Credits (the user's upscale of the game's
   credits font, bundled, OFL; user's choice 2026-11-28, was Montserrat ExtraBold); else Segoe UI / Arial */
static const char* const en_faces[2] = { "Segoe UI", "Arial" };
static __attribute__((noinline)) int en_render(const char* msg) {
    static unsigned char cov[FPG_MAXW * FPG_MAXW];
    char path[700]; FrCtx c; int added, i, pen, w = 0, base = EN_PAD + EN_EM * 9 / 10;
    if (!fr_load()) return 0;
    wsprintfA(path, "%sSoulbringerModern\\fonts\\SoulbringerCredits-Regular.ttf", g_dir);
    added = fr_AddFontResourceExA(path, 0x10 /*FR_PRIVATE*/, 0);
    if (!fr_open_face(&c, "Soulbringer Credits", 400, en_faces, 2) && !c.dc) { if (added) fr_RemoveFontResourceExA(path, 0x10, 0); return 0; }
    for (i = 0, pen = 0; msg[i]; i++) { FpgMet m; if (fr_met(&c, EN_EM, (unsigned char)msg[i], &m)) pen += m.adv; }
    w = pen + 2 * EN_PAD; if (w > EN_SIDE) w = EN_SIDE;
    memset(g_enPix, 0, EN_SIDE * EN_TEXT_H * 4);   /* the message's rows only: the settings menu has rows 128 and down */
    en_box(g_enPix, EN_SIDE, w, EN_TEXT_H);
    for (i = 0, pen = EN_PAD; msg[i]; i++) {
        FpgMet m; int cw, ch, top;
        if (!fr_met(&c, EN_EM, (unsigned char)msg[i], &m)) continue;
        if (msg[i] != ' ' && fr_glyph(&c, (unsigned char)msg[i], cov, &cw, &ch, &top))
            en_blit(g_enPix, EN_SIDE, pen + m.ox, base - top, cov, cw, ch);
        pen += m.adv;
    }
    fr_close(&c);
    if (added) fr_RemoveFontResourceExA(path, 0x10, 0);
    g_enBoxW = w; g_enBoxH = EN_TEXT_H;
    return 1;
}

/* every renderer call (main thread), before it is forwarded */
static void en_hook(int idx, const DWORD* a, DWORD caller) {
    if (!g_cfgEaxNotice && !g_cfgMenuKey) return;     /* the slot also serves the settings menu */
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
        LOG("eax notice: %s\r\n", g_enMsg ? g_enMsg : g_cfgEaxNotice ? "nothing to show (no DSOAL)" : "off ([Sound] EaxNotice=0)");
    }
    if (g_cfgLog && on && region != g_enLastRegion) { LOG("eax: region %d\r\n", region); g_enLastRegion = region; }
    if (!g_enMsg || !g_enCreated) return;
    if (!g_enFilled) {
        if (!en_base()) return;                                          /* the renderer's own upload first (transparent) */
        if (!en_render(g_enMsg)) { LOG("eax notice: text could not be drawn - no message\r\n"); g_enMsg = 0; return; }
        fpg_write_pixels(EN_SLOT, g_enPix, EN_SIDE);
        g_enFilled = 1;
        LOG("eax notice: \"%s\" shown for %u s\r\n", g_enMsg, en_show_ms(g_cfgEaxNotice) / 1000); flush();
    }
    if (!g_enHaveText) return;
    if (!g_enShown) g_enShown = now ? now : 1;
    {
        int al = en_alpha(now - g_enShown, en_show_ms(g_cfgEaxNotice));
        float v6[48];
        if (!al) { g_enMsg = 0; return; }
        en_quad((float)*EXE_SCREEN_W, (float)*EXE_SCREEN_H, g_enBoxW, g_enBoxH, EN_SIDE, al, v6);
        ui_draw_quad(g_enBucket, EN_SLOT, g_enA3, v6);
    }
}
#endif
