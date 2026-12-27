/* wide_hud_hd.inc - the extended bar in HD ([Textures] Hud=1 with an HD pack; 2026-12-26, user's choice:
 * both routes). The DLL part; the layout (g_whK, wh_uv, the builders) is plain C in wide_hud.inc.
 *
 * At the game's EndTextureCreation, before WH_SLOT is made (wide_hud_dll.inc), wh_hd_prepare looks for
 * HD art, in this order:
 *   1. a creator's HD version of the shipped art (tools/hud_art.py): <pack>\hud\wide_bar.raw
 *      (1024k x 80k) and wide_fills.raw (265k x 30k), 32-bit A8R8G8B8, k = 2, 4, 8 or 16;
 *   2. the HD pack's own tpage74 and tpage77 (hd_b16\c0f8c4cf84e6b0fb.raw, 85de1e1f68edcc64.raw),
 *      rebuilt with the extended bar's copy runs at k x k texels per art texel, in memory only (nothing
 *      made from the pack is written or shipped);
 *   3. none: the bar as shipped (1x), as without the pack.
 * Art larger than [Textures] MaxSize allows (side 512k: 2048 = 4x by default) is averaged down. With
 * [Textures] Compress=1 the slot is DXT1 (2 MB at 4x, as the pack's own textures), else A8R8G8B8
 * (16 MB at 4x). The finished picture is kept for rewrites after a texture reset; the work buffers are
 * freed. Needs texture_hd.inc (g_thActive, g_cfgThHud, g_cfgThMaxSize, g_cfgThCompress, th_read,
 * th_resample_raw, g_tlPackDir, tl_pack_side) and texture_dxt.inc (dx_block, tdx_write).
 */
#define WH_HD_T74 0xc0f8c4cf84e6b0fbull   /* tpage74.b16 as the game uploads it (textures_hud.txt) */
#define WH_HD_T77 0x85de1e1f68edcc64ull   /* tpage77.b16 */
static void*    g_whHdBuf;                /* the finished picture: DXT1 blocks or A8R8G8B8 */
static unsigned g_whHdSide;
static int      g_whHdDxt, g_whHdTried;

static void* wh_hd_alloc(unsigned n) { return VirtualAlloc(0, n, 0x3000 /*MEM_COMMIT|MEM_RESERVE*/, 4 /*PAGE_READWRITE*/); }
static void  wh_hd_free(void* p) { if (p) VirtualFree(p, 0, 0x8000 /*MEM_RELEASE*/); }

/* the size of a file, 0 when it is missing (WIN32_FIND_DATAA: size high/low at +28/+32) */
static unsigned wh_hd_size(const char* path) {
    static unsigned char fd[320];
    HANDLE f = FindFirstFileA(path, fd);
    if (f == (HANDLE)-1) return 0;
    FindClose(f);
    return *(const DWORD*)(fd + 28) ? 0xFFFFFFFFu : *(const DWORD*)(fd + 32);
}
/* exactly n bytes of a file into dst */
static int wh_hd_read(const char* path, void* dst, unsigned n) {
    HANDLE f = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x08000000 /*SEQUENTIAL_SCAN*/, 0);
    DWORD got = 0;
    if (f == (HANDLE)-1) return 0;
    ReadFile(f, dst, n, &got, 0);
    CloseHandle(f);
    return got == n;
}
/* the k of a file of `bytes` holding unit * k * k bytes (k = 2, 4, 8, 16), else 0 */
static unsigned wh_hd_k(unsigned bytes, unsigned unit) {
    unsigned k;
    for (k = 2; k <= 16; k *= 2) if (unit * k * k == bytes) return k;
    return 0;
}
/* an A8R8G8B8 picture made f times smaller (the opaque texels averaged; opaque if at least half are) */
static void wh_hd_down32(const DWORD* s, unsigned sw, unsigned sh, unsigned f, DWORD* d) {
    unsigned x, y, i, j, dw = sw / f, dh = sh / f;
    for (y = 0; y < dh; y++) for (x = 0; x < dw; x++) {
        unsigned r = 0, g = 0, b = 0, n = 0;
        for (j = 0; j < f; j++) for (i = 0; i < f; i++) {
            DWORD p = s[(y * f + j) * sw + x * f + i];
            if ((p >> 24) < 128) continue;
            r += (p >> 16) & 255; g += (p >> 8) & 255; b += p & 255; n++;
        }
        d[y * dw + x] = n * 2 >= f * f ? 0xFF000000u | ((r / n) << 16) | ((g / n) << 8) | (b / n) : 0u;
    }
}

/* 1. the creator's files; returns the picture (side WH_HALF * *k) or 0 */
static DWORD* wh_hd_from_art(unsigned* k) {
    char pb[800], pf[800];
    unsigned nb, nf, ks, f, bw, bh, fw, fh;
    DWORD *bar = 0, *fills = 0, *pix = 0;
    wsprintfA(pb, "%shud\\wide_bar.raw", g_tlPackDir);
    wsprintfA(pf, "%shud\\wide_fills.raw", g_tlPackDir);
    nb = wh_hd_size(pb);
    if (!nb) return 0;
    nf = wh_hd_size(pf);
    ks = wh_hd_k(nb, 1024u * 80u * 4u);
    if (!ks || wh_hd_k(nf, (unsigned)WH_FILL_W * 30u * 4u) != ks) {
        LOG("widehud: HD art %s (%u bytes) and %s (%u bytes) are not 1024k x 80k and 265k x 30k A8R8G8B8 of one k (2, 4, 8, 16) - not used\r\n", pb, nb, pf, nf);
        return 0;
    }
    bw = 1024u * ks; bh = 80u * ks; fw = (unsigned)WH_FILL_W * ks; fh = 30u * ks;
    bar = (DWORD*)wh_hd_alloc(nb); fills = (DWORD*)wh_hd_alloc(nf);
    if (!bar || !fills || !wh_hd_read(pb, bar, nb) || !wh_hd_read(pf, fills, nf)) {
        LOG("widehud: HD art in %shud\\ could not be read (or no memory for %u MB) - not used\r\n", g_tlPackDir, (nb + nf) >> 20);
        wh_hd_free(bar); wh_hd_free(fills); return 0;
    }
    if (ks > *k) {                                   /* larger than MaxSize allows: averaged down */
        f = ks / *k;
        wh_hd_down32(bar, bw, bh, f, bar);           /* in place: each output texel is read before it is written over */
        wh_hd_down32(fills, fw, fh, f, fills);
    } else *k = ks;
    pix = (DWORD*)wh_hd_alloc(WH_HALF * *k * WH_HALF * *k * 4u);
    if (pix) wh_build_hd_art(bar, fills, (int)*k, pix);
    wh_hd_free(bar); wh_hd_free(fills);
    if (pix) LOG("widehud: HD bar from %shud\\ (the art %ux, drawn %ux)\r\n", g_tlPackDir, ks, *k);
    return pix;
}

/* 2. the pack's tpage74 / tpage77; returns the picture or 0 */
static DWORD* wh_hd_from_pack(unsigned* k) {
    unsigned s74 = tl_pack_side(WH_HD_T74, 2), s77 = tl_pack_side(WH_HD_T77, 2), ks, n, sw;
    unsigned short *p74 = 0, *p77 = 0;
    DWORD* pix = 0;
    if (!s74 || !s77) return 0;
    ks = s74 % 256 ? 0 : s74 / 256;
    if (s74 != s77 || (ks != 2 && ks != 4 && ks != 8 && ks != 16)) {
        LOG("widehud: the pack's tpage74 (%u) and tpage77 (%u) are not of one size of 512, 1024, 2048 or 4096 - no HD bar from them\r\n", s74, s77);
        return 0;
    }
    n = s74 * s74 * 2u;
    p74 = (unsigned short*)wh_hd_alloc(n); p77 = (unsigned short*)wh_hd_alloc(n);
    if (!p74 || !p77 || !th_read(WH_HD_T74, 2, (unsigned char*)p74, n) || !th_read(WH_HD_T77, 2, (unsigned char*)p77, n)) {
        LOG("widehud: the pack's tpage74 / tpage77 could not be read - no HD bar from them\r\n");
        wh_hd_free(p74); wh_hd_free(p77); return 0;
    }
    if (ks > *k) {                                   /* larger than MaxSize allows: averaged down, in place */
        sw = 256u * *k;
        th_resample_raw((const unsigned char*)p74, 2, s74, s74, (unsigned char*)p74, sw, sw);
        th_resample_raw((const unsigned char*)p77, 2, s77, s77, (unsigned char*)p77, sw, sw);
    } else *k = ks;
    pix = (DWORD*)wh_hd_alloc(WH_HALF * *k * WH_HALF * *k * 4u);
    if (pix) wh_build_hd_pages(p74, p77, (int)*k, pix);
    wh_hd_free(p74); wh_hd_free(p77);
    if (pix) LOG("widehud: HD bar rebuilt from the pack's tpage74/tpage77 (%u + %u copy runs; pages %ux, drawn %ux)\r\n", WH_BAR_RUNS_N, WH_FILL_RUNS_N, ks, *k);
    return pix;
}

/* once, before WH_SLOT is made: the HD picture, or g_whK stays 1 */
static __attribute__((noinline)) void wh_hd_prepare(void) {
    unsigned k, side, x, y, i;
    DWORD* pix;
    if (g_whHdTried) return;
    g_whHdTried = 1;
    if (!g_cfgThHud || !g_thActive) return;          /* HUD textures off, or no HD pack in use */
    k = g_cfgThMaxSize / WH_HALF; if (k > 8) k = 8; if (k < 2) k = 2;   /* MaxSize 1024 / 2048 / 4096 -> 2x / 4x / 8x */
    pix = wh_hd_from_art(&k);
    if (!pix) pix = wh_hd_from_pack(&k);
    if (!pix) { LOG("widehud: no HD art for the extended bar (no %shud\\wide_bar.raw, no tpage74/tpage77 in the pack) - drawn as shipped\r\n", g_tlPackDir); return; }
    side = WH_HALF * k;
    if (g_cfgThCompress) {
        unsigned char* blocks = (unsigned char*)wh_hd_alloc((side / 4) * (side / 4) * 8u);
        unsigned px[16];
        if (!blocks) { LOG("widehud: no memory for the HD bar - drawn as shipped\r\n"); wh_hd_free(pix); return; }
        for (y = 0; y < side / 4; y++) for (x = 0; x < side / 4; x++) {
            for (i = 0; i < 16; i++) px[i] = pix[(y * 4 + i / 4) * side + x * 4 + i % 4];
            dx_block(px, blocks + (y * (side / 4) + x) * 8);
        }
        wh_hd_free(pix);
        g_whHdBuf = blocks; g_whHdDxt = 1;
    } else g_whHdBuf = pix;
    g_whHdSide = side; g_whK = (int)k;
    LOG("widehud: HD bar ready: texture %u x %u %s (%u KB)\r\n", side, side, g_whHdDxt ? "DXT1" : "A8R8G8B8",
        g_whHdDxt ? (side / 4) * (side / 4) * 8u >> 10 : side * side * 4u >> 10);
}

/* the slot's descriptor for the HD picture (wh_hook, before CreateTexture) */
static void wh_hd_desc(DWORD* d) {
    d[1] = d[2] = g_whHdSide;
    if (g_whHdDxt) { d[3] = 4; d[4] = 0x10000; }    /* surface DXT1, written by us (as texture_dxt.inc's test slot) */
    else { d[3] = 1; d[4] = FPG_FORMAT_A8R8G8B8; }
}

/* write the HD picture into WH_SLOT once its cached copy exists (wh_frame); 1 if written */
static __attribute__((noinline)) int wh_hd_write(void) {
    typedef void (__cdecl *OverFn)(DWORD, DWORD, const void*);
    int ok;
    if (g_whHdDxt) ok = tdx_write(WH_SLOT, (const unsigned char*)g_whHdBuf, g_whHdSide, g_whHdSide);
    else {
        void* zero = wh_hd_alloc(g_whHdSide * g_whHdSide);   /* the renderer's own first upload (one byte per texel, transparent) */
        if (zero) { ((OverFn)g_fn[IDX_OverWriteTexture])(WH_SLOT, 0, zero); wh_hd_free(zero); }
        ok = fpg_write_band(WH_SLOT, g_whHdBuf, 32, (int)g_whHdSide, 0, (int)g_whHdSide);
    }
    if (!ok) { LOG("widehud: the HD bar could not be written into slot %02X - Hud=right instead\r\n", WH_SLOT); g_cfgWideBar = 0; }
    else LOG("widehud: texture slot %02X written (HD, %u x %u)\r\n", WH_SLOT, g_whHdSide, g_whHdSide);
    return ok;
}
