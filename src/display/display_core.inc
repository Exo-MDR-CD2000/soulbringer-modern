/* display_core.inc: plain-C parts of the display module (sbm_display.asi), no Windows calls.
 * Shared with tests/display/test_display_core.c (run by tests/replay/replay.py).
 * DISPLAY_MODE_PLAN.md section 6.1. */

/* ---- hot-patch decisions ------------------------------------------------
 * b points at 10 bytes: the 5 bytes before a function and its first 5 bytes (b[5] = first byte).
 * addr = the function's address. Returns the kind and, for a chain, the address the
 * existing jump goes to (the hook already there, which we then call instead of the function). */
enum {
    DC_HP_NONE  = 0,  /* unknown prologue: leave alone */
    DC_HP_FRESH = 1,  /* mov edi,edi with 5 bytes of int3/nop before it: our jmp before, jmp short over it; original = addr+2 */
    DC_HP_SHORT = 2,  /* already hot-patched (jmp short -7 to a jmp rel32 before it): re-point that rel32; original = its old target */
    DC_HP_JMP   = 3,  /* starts with jmp rel32 (a detour): re-point it; original = its old target */
    DC_HP_IND   = 4,  /* starts with jmp [slot] (import thunk): re-point the slot (decided by the caller) */
    DC_HP_FRAME = 5   /* mov edi,edi; push ebp; mov ebp,esp without free bytes before: those 5 bytes become our jmp,
                         original = a trampoline (the same 5 bytes + jmp addr+5); target = addr */
};

static int dc_rel32(const unsigned char *p) {
    return (int)((unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24));
}

static int dc_hotpatch_kind(const unsigned char *b, unsigned addr, unsigned *target) {
    const unsigned char *f = b + 5;
    int i, pad = 1;
    *target = 0;
    if (f[0] == 0x8B && f[1] == 0xFF) {
        for (i = 0; i < 5; i++) if (b[i] != 0xCC && b[i] != 0x90) pad = 0;
        if (pad) { *target = addr + 2; return DC_HP_FRESH; }
        if (f[2] == 0x55 && f[3] == 0x8B && f[4] == 0xEC) { *target = addr; return DC_HP_FRAME; }
        return DC_HP_NONE;
    }
    if (f[0] == 0xEB && f[1] == 0xF9 && b[0] == 0xE9) {
        *target = addr + (unsigned)dc_rel32(b + 1);   /* jmp at addr-5, 5 bytes long: next = addr */
        return DC_HP_SHORT;
    }
    if (f[0] == 0xE9) {
        *target = addr + 5 + (unsigned)dc_rel32(f + 1);
        return DC_HP_JMP;
    }
    return DC_HP_NONE;
}

/* ---- DirectDraw interface ids ---------------------------------------------
 * Returns 1/2/4/7 for IDirectDraw, 2, 4, 7; 101/102/103/104/107 for surfaces 1, 2, 3, 4, 7; 0 otherwise. */
static int dc_iid_kind(unsigned d1, unsigned short d2, unsigned short d3) {
    if (d1 == 0x6C14DB80u && d2 == 0xA733 && d3 == 0x11CE) return 1;
    if (d1 == 0xB3A6F3E0u && d2 == 0x2B43 && d3 == 0x11CF) return 2;
    if (d1 == 0x9C59509Au && d2 == 0x39BD && d3 == 0x11D1) return 4;
    if (d1 == 0x15E65EC0u && d2 == 0x3B9C && d3 == 0x11D2) return 7;
    if (d1 == 0x6C14DB81u && d2 == 0xA733 && d3 == 0x11CE) return 101;
    if (d1 == 0x57805885u && d2 == 0x6EEC && d3 == 0x11CF) return 102;
    if (d1 == 0xDA044E00u && d2 == 0x69B2 && d3 == 0x11D0) return 103;
    if (d1 == 0x0B2B8630u && d2 == 0xAD35 && d3 == 0x11D0) return 104;
    if (d1 == 0x06675A80u && d2 == 0x3B9B && d3 == 0x11D2) return 107;
    return 0;
}

/* the surface interface an IDirectDraw of this version creates */
static int dc_surface_kind_for(int ddver) {
    return ddver == 7 ? 107 : ddver == 4 ? 104 : 101;
}

/* ---- call counts per (function, caller) ----------------------------------- */
typedef struct { int fn; unsigned caller; unsigned count; unsigned shown; } DcStat;

/* Counts one call; returns the entry (NULL when the table is full; then *full is set). */
static DcStat *dc_stat_hit(DcStat *t, int *n, int max, int fn, unsigned caller) {
    int i;
    for (i = 0; i < *n; i++)
        if (t[i].fn == fn && t[i].caller == caller) { t[i].count++; return &t[i]; }
    if (*n >= max) return 0;
    t[*n].fn = fn; t[*n].caller = caller; t[*n].count = 1; t[*n].shown = 0;
    return &t[(*n)++];
}

/* ---- display mode record (from DEVMODE / DDSURFACEDESC) ------------------- */
typedef struct { unsigned w, h, bpp, hz; } DcMode;

static int dc_mode_same(const DcMode *a, const DcMode *b) {
    return a->w == b->w && a->h == b->h && a->bpp == b->bpp && a->hz == b->hz;
}

/* DEVMODEA fields: dmFields 40, dmBitsPerPel 104, dmPelsWidth 108, dmPelsHeight 112, dmDisplayFrequency 120;
 * DEVMODEW: the same + 32 for dmFields, + 64 from dmBitsPerPel on (two wide-character name arrays). */
static unsigned dc_u32(const unsigned char *p) { return (unsigned)dc_rel32(p); }

static void dc_devmode(const unsigned char *dm, int wide, DcMode *m, unsigned *fields) {
    int o = wide ? 64 : 0;
    *fields = dc_u32(dm + 40 + (wide ? 32 : 0));
    m->bpp = dc_u32(dm + 104 + o);
    m->w   = dc_u32(dm + 108 + o);
    m->h   = dc_u32(dm + 112 + o);
    m->hz  = dc_u32(dm + 120 + o);
}

/* ---- phase 1a: the emulated video mode (DISPLAY_MODE_PLAN 6.3) ------------ */

/* The largest 4:3 rectangle inside a sw x sh screen, centred; width and offsets even. */
typedef struct { int x, y, w, h; } DcRect;

static DcRect dc_fit43(int sw, int sh) {
    DcRect r;
    if (sw <= 0 || sh <= 0) { r.x = r.y = r.w = r.h = 0; return r; }
    if ((unsigned)sw * 3u >= (unsigned)sh * 4u) {       /* sizes up to 65535: no 64-bit maths (no C runtime) */      /* wider than 4:3: bars left and right */
        r.h = sh;
        r.w = (int)(((unsigned)sh * 4u / 3u) & ~1u);
        if (r.w > sw) r.w = sw & ~1;
    } else {                                           /* taller: bars top and bottom */
        r.w = sw & ~1;
        r.h = (int)(((unsigned)r.w * 3u / 4u) & ~1u);
        if (r.h > sh) r.h = sh & ~1;
    }
    r.x = ((sw - r.w) / 2) & ~1;
    r.y = ((sh - r.h) / 2) & ~1;
    return r;
}

/* ---- phase 2b: borderless below native (DISPLAY_MODE_PLAN 6.7) ------------ */

/* The largest rectangle of aspect aw:ah inside a sw x sh client area, centred (W2: black bars).
 * Sizes are screen sizes (products stay far below 2^32). Equal aspects give the whole area. */
static DcRect dc_fit_aspect(int sw, int sh, int aw, int ah) {
    DcRect r;
    if (sw <= 0 || sh <= 0 || aw <= 0 || ah <= 0) { r.x = r.y = r.w = r.h = 0; return r; }
    if ((unsigned)sw * (unsigned)ah >= (unsigned)sh * (unsigned)aw) {   /* wider than the picture: bars left and right */
        r.h = sh;
        r.w = (int)((unsigned)sh * (unsigned)aw / (unsigned)ah);
        if (r.w > sw) r.w = sw;
    } else {                                                            /* taller: bars top and bottom */
        r.w = sw;
        r.h = (int)((unsigned)sw * (unsigned)ah / (unsigned)aw);
        if (r.h > sh) r.h = sh;
    }
    r.x = (sw - r.w) / 2;
    r.y = (sh - r.h) / 2;
    return r;
}

/* Is a ChangeDisplaySettings(Ex) call to be answered "done" without changing the monitor? Only when
 * switched on, the DEVMODE sets both width and height (DM_PELSWIDTH | DM_PELSHEIGHT) and the size
 * differs from the monitor's saved mode. Null DEVMODEs (back to the saved mode) and same-size calls pass. */
static int dc_cds_hold(int on, int has_dm, unsigned fields, unsigned w, unsigned h, unsigned tw, unsigned th) {
    if (!on || !has_dm || !tw || !th) return 0;
    if ((fields & 0x00180000u) != 0x00180000u || !w || !h) return 0;
    return w != tw || h != th;
}

/* ---- phase 2c: windowed (DISPLAY_MODE_PLAN 6.7) ---------------------------- */

/* Window styles of the windowed mode (W3, fixed size): caption, system menu, minimise box; no popup,
 * no sizing frame, no maximise box (WS_POPUP 0x80000000, WS_THICKFRAME 0x40000, WS_MAXIMIZEBOX 0x10000;
 * WS_CAPTION 0xC00000, WS_SYSMENU 0x80000, WS_MINIMIZEBOX 0x20000). Extended styles as borderless. */
static unsigned dc_windowed_style(unsigned st) { return (st & ~0x80050000u) | 0x00CA0000u; }

/* The window for a picture of pw x ph in a work area (the screen minus the taskbar), work = left, top,
 * right, bottom; fl, ft, fr, fb = the frame around the client area (caption included in ft). The client
 * area is the picture's size when the whole window fits, else the largest of the picture's aspect that
 * fits; the window is centred in the work area (a too-tall one at its top). wr = the window's rectangle,
 * *cw x *ch the client size. */
static void dc_window_place(int pw, int ph, const int *work, int fl, int ft, int fr, int fb, int *cw, int *ch, int *wr) {
    int aw = work[2] - work[0] - fl - fr, ah = work[3] - work[1] - ft - fb, ww, wh;
    if (pw <= 0 || ph <= 0) { pw = 640; ph = 480; }
    if (aw < 64) aw = 64;
    if (ah < 48) ah = 48;
    if (pw <= aw && ph <= ah) { *cw = pw; *ch = ph; }
    else { DcRect q = dc_fit_aspect(aw, ah, pw, ph); *cw = q.w; *ch = q.h; }
    ww = *cw + fl + fr; wh = *ch + ft + fb;
    wr[0] = work[0] + (work[2] - work[0] - ww) / 2;
    wr[1] = work[1] + (work[3] - work[1] - wh) / 2;
    if (wr[1] < work[1]) wr[1] = work[1];
    wr[2] = wr[0] + ww; wr[3] = wr[1] + wh;
}

/* A rectangle in a fw x fh area mapped to the same place in a tw x th one (the client area -> the back
 * buffer Direct3D 9 scales into it). */
static DcRect dc_map_rect(DcRect q, int fw, int fh, int tw, int th) {
    DcRect r;
    if (fw <= 0 || fh <= 0) return q;
    r.x = (int)((unsigned)q.x * (unsigned)tw / (unsigned)fw);
    r.y = (int)((unsigned)q.y * (unsigned)th / (unsigned)fh);
    r.w = (int)((unsigned)(q.x + q.w) * (unsigned)tw / (unsigned)fw) - r.x;
    r.h = (int)((unsigned)(q.y + q.h) * (unsigned)th / (unsigned)fh) - r.y;
    return r;
}

/* Windowed: the game's SetCursorPos(gx, gy) is in its own picture's pixels (pw x ph) as if the picture
 * were the screen at 0,0. Mapped into the client area at (ox, oy), cw x ch, on the screen; kept inside
 * it. pw/ph 0 = the picture size is not known yet: no scaling, only the offset. */
static void dc_cursor_to_screen(int gx, int gy, int pw, int ph, int ox, int oy, int cw, int ch, int *sx, int *sy) {
    int x = gx, y = gy;
    if (pw > 0 && ph > 0 && cw > 0 && ch > 0) {
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        x = (int)((unsigned)x * (unsigned)cw / (unsigned)pw);
        y = (int)((unsigned)y * (unsigned)ch / (unsigned)ph);
    }
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (cw > 0 && x > cw - 1) x = cw - 1;
    if (ch > 0 && y > ch - 1) y = ch - 1;
    *sx = ox + x; *sy = oy + y;
}

/* W1: the picture size before the renderer asks: the remembered one ("<w>x<h>" in a small file),
 * else a 4:3 picture two thirds of the work area's height. 1 = taken from the file. */
static int dc_parse_size(const char *s, int *w, int *h) {
    int a = 0, b = 0, n = 0;
    while (*s >= '0' && *s <= '9' && n < 6) { a = a * 10 + (*s++ - '0'); n++; }
    if (!n || (*s != 'x' && *s != 'X')) return 0;
    s++; n = 0;
    while (*s >= '0' && *s <= '9' && n < 6) { b = b * 10 + (*s++ - '0'); n++; }
    if (!n || a < 320 || b < 200 || a > 16384 || b > 16384) return 0;
    *w = a; *h = b;
    return 1;
}
/* The launcher's choice (GOG's LauncherConfig.ini: Device, GraphicsMode, an index into the renderer's mode
 * list) is known at start, its size only when the renderer asks. Learned pairs are kept one per line,
 * "<Device> <GraphicsMode> <w>x<h>", so a choice seen before gives the window its size before the videos
 * (user, 2026-12-04). */
static int dc_uint(const char **p, int *v) {
    const char *s = *p;
    int a = 0, n = 0;
    while (*s == ' ' || *s == '\t') s++;
    while (*s >= '0' && *s <= '9' && n < 9) { a = a * 10 + (*s++ - '0'); n++; }
    if (!n) return 0;
    *v = a; *p = s;
    return 1;
}
static int dc_modes_line(const char *s, int *dev, int *mode, int *w, int *h) {   /* 1 = a valid line */
    while (*s == ' ' || *s == '\t') s++;
    if (!dc_uint(&s, dev) || !dc_uint(&s, mode)) return 0;
    while (*s == ' ' || *s == '\t') s++;
    return dc_parse_size(s, w, h);
}
static int dc_modes_find(const char *t, int n, int dev, int mode, int *w, int *h) {
    int i = 0;
    while (i < n) {
        char ln[64];
        int k = 0, d, m, a, b;
        while (i < n && t[i] != '\n') { if (k < 63) ln[k++] = t[i]; i++; }
        i++;
        ln[k] = 0;
        if (dc_modes_line(ln, &d, &m, &a, &b) && d == dev && m == mode) { *w = a; *h = b; return 1; }
    }
    return 0;
}
static int dc_put_uint(char *o, unsigned v) {
    char b[12];
    int k = 0, n = 0;
    do { b[k++] = (char)('0' + v % 10); v /= 10; } while (v && k < 11);
    while (k) o[n++] = b[--k];
    return n;
}
/* the table with (dev, mode) set to w x h: other valid lines kept (at most 63), this one last; length, -1 = too long */
static int dc_modes_set(const char *t, int n, int dev, int mode, int w, int h, char *out, int max) {
    int i = 0, o = 0, kept = 0;
    while (i < n) {
        char ln[64];
        int k = 0, d, m, a, b;
        while (i < n && t[i] != '\n') { if (k < 63) ln[k++] = t[i]; i++; }
        i++;
        ln[k] = 0;
        if (!dc_modes_line(ln, &d, &m, &a, &b) || (d == dev && m == mode) || kept >= 63) continue;
        if (o + 40 > max) return -1;
        o += dc_put_uint(out + o, (unsigned)d); out[o++] = ' ';
        o += dc_put_uint(out + o, (unsigned)m); out[o++] = ' ';
        o += dc_put_uint(out + o, (unsigned)a); out[o++] = 'x';
        o += dc_put_uint(out + o, (unsigned)b); out[o++] = '\r'; out[o++] = '\n';
        kept++;
    }
    if (o + 40 > max) return -1;
    o += dc_put_uint(out + o, (unsigned)dev); out[o++] = ' ';
    o += dc_put_uint(out + o, (unsigned)mode); out[o++] = ' ';
    o += dc_put_uint(out + o, (unsigned)w); out[o++] = 'x';
    o += dc_put_uint(out + o, (unsigned)h); out[o++] = '\r'; out[o++] = '\n';
    return o;
}

static void dc_window_default(int workh, int *w, int *h) {
    *h = workh * 2 / 3;
    if (*h < 480) *h = 480;
    *w = *h * 4 / 3;
}

/* Is a SetDisplayMode(w, h) to be emulated? Only when switched on, the target is known and the
 * request differs from it in size (bpp alone never switches the monitor under DXWrapper). */
static int dc_emulate(int on, unsigned w, unsigned h, unsigned tw, unsigned th) {
    if (!on || !tw || !th || !w || !h) return 0;
    return w != tw || h != th;
}

/* Rewrites a DDSURFACEDESC(2) to the emulated size: width 12, height 8, pitch 16 (w * bytes per
 * pixel, from the pixel format's bit count at 84 when set, else the given bpp). */
static void dc_desc_emulate(unsigned char *d, unsigned w, unsigned h, unsigned bpp) {
    unsigned bits = *(unsigned*)(d + 84);
    if (!bits) bits = bpp;
    *(unsigned*)(d + 12) = w;
    *(unsigned*)(d + 8) = h;
    *(int*)(d + 16) = (int)(w * ((bits + 7) / 8));
}

/* ---- phase 1b: borderless (DISPLAY_MODE_PLAN 6.5) ------------------------- */

/* D3DPRESENT_PARAMETERS (56 bytes): hDeviceWindow 28, Windowed 32, FullScreen_RefreshRateInHz 48,
 * PresentationInterval 52. A fullscreen request becomes windowed: refresh 0, and an interval other
 * than default (0), one (1) or immediate (0x80000000) becomes one. Returns 1 if changed. */
static int dc_pp_windowed(unsigned char *pp) {
    unsigned iv;
    if (*(int*)(pp + 32)) return 0;                      /* already windowed (DXWrapper's probes) */
    *(int*)(pp + 32) = 1;
    *(unsigned*)(pp + 48) = 0;
    iv = *(unsigned*)(pp + 52);
    if (iv != 0 && iv != 1 && iv != 0x80000000u) *(unsigned*)(pp + 52) = 1;
    return 1;
}

/* Window styles without border or caption: WS_POPUP on; WS_CAPTION, WS_SYSMENU, WS_THICKFRAME,
 * WS_MINIMIZEBOX, WS_MAXIMIZEBOX off (0x00CF0000). Extended: dialog frame, window/client/static edge off. */
static unsigned dc_borderless_style(unsigned st) { return (st & ~0x00CF0000u) | 0x80000000u; }
static unsigned dc_borderless_exstyle(unsigned ex) { return ex & ~0x00020301u; }

/* [Display] Monitor (LAUNCHER_PLAN E5): a display device name as the launcher writes it ("\\.\DISPLAY3"),
 * also accepted without the "\\.\" prefix. dc_mon_norm writes the full name (empty stays empty);
 * dc_mon_eq compares two names, case ignored, either with or without the prefix. */
static const char *dc_mon_bare(const char *s) {
    return (s[0] == '\\' && s[1] == '\\' && s[2] == '.' && s[3] == '\\') ? s + 4 : s;
}
static void dc_mon_norm(const char *in, char *out, int max) {
    int i = 0, k = 0;
    const char *b;
    while (*in == ' ' || *in == '\t') in++;
    b = dc_mon_bare(in);
    if (!*b || max < 6) { out[0] = 0; return; }
    out[k++] = '\\'; out[k++] = '\\'; out[k++] = '.'; out[k++] = '\\';
    while (b[i] && b[i] != ' ' && b[i] != '\t' && b[i] != '\r' && b[i] != '\n' && k < max - 1) out[k++] = b[i++];
    out[k] = 0;
}
static int dc_mon_eq(const char *a, const char *b) {
    a = dc_mon_bare(a); b = dc_mon_bare(b);
    if (!*a) return 0;
    for (;; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return 0;
        if (!x) return 1;
    }
}
