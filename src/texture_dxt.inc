/* texture_dxt.inc - HD textures: can compressed (DXT1) textures save memory? A feasibility test.
 *
 * Phase 1 (pid 19836) showed each enlarged slot costs ~4 MB in the game's 2 GB: a 2 MB
 * A1R5G5B5 surface and a 2 MB video-memory copy. DXT1 stores 1024x1024 in 512 KB (4x4 pixel
 * blocks of 8 bytes: two RGB565 colours and 2-bit indices; one index can mean "transparent",
 * which matches the game's on/off alpha). The renderer lists DXT1-DXT5 among the device's formats
 * but has no converter for them (RENDERER_API "Textures"), so DXT1 surfaces would be written by
 * us, as the HD font pages are (lock, write, IDirect3DDevice7::Load into the video copy).
 *
 * [Debug] TextureDxtTest=1 (off by default; the game's own textures are not touched):
 *   - inside the game's texture creation two slots of our own are created, 1024x1024:
 *     0xF1 with surface code 0x10000 (DXT1) and 0xF2 with code 4 (A1R5G5B5, as HD slots are now);
 *   - at the first frame after it, both get the same picture: the HD main-menu tile (hd_b16\
 *     8d83fb2c51dd4979.raw from the pack; a gradient without it) with a test pattern in its top-left
 *     corner (red, green, blue, transparent); 0xF1 encoded by dx_block below and written into the
 *     surface, 0xF2 uploaded by the renderer itself;
 *   - for 20 seconds both are drawn at the top left of the screen: left DXT1, right A1R5G5B5;
 *   - the log: whether the renderer accepted DXT1 (record codes, the surface's pixel format and
 *     FourCC), lock and Load results, and the committed memory each slot cost at creation and at
 *     its first upload.
 *
 * The first part (dx_*) is plain C, shared with tests/textures/test_texture_log.c (TL_TEST).
 */

/* ---------------------------------------------------------------- plain C: DXT1 */

/* A1R5G5B5 -> ARGB 8888 */
static unsigned dx_argb_1555(unsigned short p) {
    unsigned r = (p >> 10) & 31, g = (p >> 5) & 31, b = p & 31;
    return ((p & 0x8000) ? 0xFF000000u : 0) | (((r << 3) | (r >> 2)) << 16) | (((g << 3) | (g >> 2)) << 8) | ((b << 3) | (b >> 2));
}
static unsigned short dx_565(unsigned argb) {
    return (unsigned short)((((argb >> 19) & 31) << 11) | (((argb >> 10) & 63) << 5) | ((argb >> 3) & 31));
}
static unsigned dx_888(unsigned short c) {                 /* RGB565 -> RGB 888 (no alpha) */
    unsigned r = (c >> 11) & 31, g = (c >> 5) & 63, b = c & 31;
    return (((r << 3) | (r >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((b << 3) | (b >> 2));
}
/* the 4 colours a block decodes to (ARGB; index 3 transparent when c0 <= c1) */
static void dx_palette(unsigned short c0, unsigned short c1, unsigned* p) {
    unsigned a = dx_888(c0), b = dx_888(c1), k, ch;
    p[0] = 0xFF000000u | a; p[1] = 0xFF000000u | b;
    if (c0 > c1) {
        p[2] = p[3] = 0xFF000000u;
        for (k = 0; k < 24; k += 8) {
            ch = ((a >> k) & 255) * 2 + ((b >> k) & 255); p[2] |= (ch / 3) << k;
            ch = ((a >> k) & 255) + ((b >> k) & 255) * 2; p[3] |= (ch / 3) << k;
        }
    } else {
        p[2] = 0xFF000000u;
        for (k = 0; k < 24; k += 8) p[2] |= ((((a >> k) & 255) + ((b >> k) & 255)) / 2) << k;
        p[3] = 0;                                           /* transparent black */
    }
}
static unsigned dx_dist(unsigned x, unsigned y) {
    int dr = (int)((x >> 16) & 255) - (int)((y >> 16) & 255), dg = (int)((x >> 8) & 255) - (int)((y >> 8) & 255), db = (int)(x & 255) - (int)(y & 255);
    return (unsigned)(dr * dr * 3 + dg * dg * 4 + db * db * 2);
}
/* one 4x4 block (16 ARGB pixels, alpha 0 or 255) -> 8 bytes of DXT1.
   Endpoints: the per-channel box of the opaque pixels (a simple, fast fit). Any transparent
   pixel: 3-colour mode (c0 <= c1, index 3 = transparent); else 4-colour mode (c0 > c1). */
static void dx_block(const unsigned* px, unsigned char* out) {
    unsigned lo = 0x00FFFFFFu, hi = 0, p[4], idx = 0, i, k, best, bd, d;
    int anyT = 0, anyO = 0;
    unsigned short c0, c1, t;
    unsigned mn[3] = { 255, 255, 255 }, mx[3] = { 0, 0, 0 };
    for (i = 0; i < 16; i++) {
        if (!(px[i] >> 24)) { anyT = 1; continue; }
        anyO = 1;
        for (k = 0; k < 3; k++) { unsigned v = (px[i] >> (16 - 8 * k)) & 255; if (v < mn[k]) mn[k] = v; if (v > mx[k]) mx[k] = v; }
    }
    if (!anyO) { out[0] = out[1] = out[2] = out[3] = 0; out[4] = out[5] = out[6] = out[7] = 0xFF; return; }   /* all transparent */
    /* endpoints: the two opaque pixels farthest apart (the box's corners pick the wrong diagonal
       when channels run in opposite directions, e.g. red to blue) */
    {
        unsigned j, far = 0;
        lo = hi = 0;
        for (i = 0; i < 16; i++) {
            if (!(px[i] >> 24)) continue;
            if (!far && !hi) { lo = hi = px[i] & 0x00FFFFFFu; }
            for (j = i + 1; j < 16; j++) {
                if (!(px[j] >> 24)) continue;
                d = dx_dist(px[i], px[j]);
                if (d > far) { far = d; lo = px[i] & 0x00FFFFFFu; hi = px[j] & 0x00FFFFFFu; }
            }
        }
    }
    (void)mn; (void)mx;
    c0 = dx_565(hi); c1 = dx_565(lo);
    if (anyT) { if (c0 > c1) { t = c0; c0 = c1; c1 = t; } }          /* 3-colour mode needs c0 <= c1 */
    else if (c0 < c1) { t = c0; c0 = c1; c1 = t; }
    else if (c0 == c1) {                                              /* one colour: 4-colour mode needs c0 > c1 */
        if (c1 > 0) c1--; else c0++;
    }
    dx_palette(c0, c1, p);
    for (i = 0; i < 16; i++) {
        if (!(px[i] >> 24)) best = 3;
        else {
            best = 0; bd = dx_dist(px[i], p[0]);
            for (k = 1; k < (anyT ? 3u : 4u); k++) { d = dx_dist(px[i], p[k]); if (d < bd) { bd = d; best = k; } }
        }
        idx |= best << (2 * i);
    }
    out[0] = (unsigned char)c0; out[1] = (unsigned char)(c0 >> 8); out[2] = (unsigned char)c1; out[3] = (unsigned char)(c1 >> 8);
    out[4] = (unsigned char)idx; out[5] = (unsigned char)(idx >> 8); out[6] = (unsigned char)(idx >> 16); out[7] = (unsigned char)(idx >> 24);
}
/* one colour (ARGB, alpha 0 or 255) -> a DXT1 block that decodes to its RGB565 exactly */
static void dx_solid(unsigned argb, unsigned char* out) {
    unsigned short c0, c1;
    if (!(argb >> 24)) { out[0] = out[1] = out[2] = out[3] = 0; out[4] = out[5] = out[6] = out[7] = 0xFF; return; }
    c0 = dx_565(argb); c1 = c0;
    if (c1 > 0) c1--; else c0++;                 /* 4-colour mode (c0 > c1); index 0 = c0 for every pixel */
    out[0] = (unsigned char)c0; out[1] = (unsigned char)(c0 >> 8); out[2] = (unsigned char)c1; out[3] = (unsigned char)(c1 >> 8);
    if (!dx_565(argb)) { out[4] = out[5] = out[6] = out[7] = 0x55; }   /* black: c0 = 1, c1 = 0 -> index 1 is exact black */
    else { out[4] = out[5] = out[6] = out[7] = 0; }
}
/* a whole texture W x H (multiples of 4) into DXT1 blocks, rows of blocks one after another */
static void dx_from_1555(const unsigned short* src, unsigned W, unsigned H, unsigned char* out) {
    unsigned px[16], x, y, k;
    for (y = 0; y < H / 4; y++) for (x = 0; x < W / 4; x++) {
        for (k = 0; k < 16; k++) px[k] = dx_argb_1555(src[(y * 4 + k / 4) * W + x * 4 + k % 4]);
        dx_block(px, out + (y * (W / 4) + x) * 8);
    }
}
/* 8-bit palette indices: index 0 transparent, others opaque from the palette (256 x RGB), as the
   renderer converts them (RENDERER_API "Textures"); without a palette, grey levels */
static unsigned dx_argb_8(unsigned char i, const unsigned char* pal) {
    if (!i) return 0;
    if (!pal) return 0xFF000000u | (unsigned)i << 16 | (unsigned)i << 8 | i;
    return 0xFF000000u | (unsigned)pal[i * 3] << 16 | (unsigned)pal[i * 3 + 1] << 8 | pal[i * 3 + 2];
}
static void dx_from_8(const unsigned char* src, const unsigned char* pal, unsigned W, unsigned H, unsigned char* out) {
    unsigned px[16], x, y, k;
    for (y = 0; y < H / 4; y++) for (x = 0; x < W / 4; x++) {
        for (k = 0; k < 16; k++) px[k] = dx_argb_8(src[(y * 4 + k / 4) * W + x * 4 + k % 4], pal);
        dx_block(px, out + (y * (W / 4) + x) * 8);
    }
}
/* the original w x h (bpp 1 or 2) enlarged k = 4 times and compressed: each 4x4 block of the
   enlarged picture is one original pixel, so every block is a solid colour */
static void dx_from_small(const unsigned char* src, unsigned w, unsigned h, unsigned bpp, const unsigned char* pal, unsigned k, unsigned char* out) {
    unsigned x, y, W = w * k / 4, step = k / 4;
    for (y = 0; y < h * k / 4; y++) for (x = 0; x < W; x++) {
        unsigned sx = x / step, sy = y / step;
        unsigned argb = bpp == 2 ? dx_argb_1555((unsigned short)(src[(sy * w + sx) * 2] | src[(sy * w + sx) * 2 + 1] << 8)) : dx_argb_8(src[sy * w + sx], pal);
        dx_solid(argb, out + (y * W + x) * 8);
    }
}
/* Larger and smaller pack files (2026-12-03, TEXTURE_LOADER_PLAN 9.5 L1/L2): a sw x sh pack file
   (bpp 1 = palette indices, 2 = A1R5G5B5) drawn into a W x H slot. When the file is r times larger
   (r = sw / W, a power of two), each output pixel is the average of r x r file pixels: transparent
   if more than half of them are, otherwise the average colour of the opaque ones (no dark fringes
   from the transparent black). 8-bit files are averaged through the palette, so the colours are
   right. When the file is smaller, the nearest file pixel. */
static unsigned dx_src_px(const unsigned char* src, unsigned bpp, const unsigned char* pal, unsigned sw, unsigned x, unsigned y) {
    unsigned i = y * sw + x;
    return bpp == 2 ? dx_argb_1555((unsigned short)(src[2 * i] | src[2 * i + 1] << 8)) : dx_argb_8(src[i], pal);
}
static unsigned dx_resample_px(const unsigned char* src, unsigned bpp, const unsigned char* pal, unsigned sw, unsigned sh,
                               unsigned W, unsigned H, unsigned x, unsigned y) {
    unsigned rx, ry, i, j, n = 0, r = 0, g = 0, b = 0;
    if (sw <= W || sh <= H) return dx_src_px(src, bpp, pal, sw, x * sw / W, y * sh / H);
    rx = sw / W; ry = sh / H;
    for (j = 0; j < ry; j++) for (i = 0; i < rx; i++) {
        unsigned p = dx_src_px(src, bpp, pal, sw, x * rx + i, y * ry + j);
        if (p >> 24) { n++; r += (p >> 16) & 255; g += (p >> 8) & 255; b += p & 255; }
    }
    if ((rx * ry - n) * 2 > rx * ry) return 0;
    return 0xFF000000u | ((r + n / 2) / n) << 16 | ((g + n / 2) / n) << 8 | (b + n / 2) / n;
}
static void dx_from_scaled(const unsigned char* src, unsigned bpp, const unsigned char* pal, unsigned sw, unsigned sh,
                           unsigned W, unsigned H, unsigned char* out) {
    unsigned px[16], x, y, k;
    for (y = 0; y < H / 4; y++) for (x = 0; x < W / 4; x++) {
        for (k = 0; k < 16; k++) px[k] = dx_resample_px(src, bpp, pal, sw, sh, W, H, x * 4 + k % 4, y * 4 + k / 4);
        dx_block(px, out + (y * (W / 4) + x) * 8);
    }
}
#ifdef TL_TEST
/* 8 bytes of DXT1 -> 16 ARGB pixels (for the tests) */
static void dx_decode(const unsigned char* in, unsigned* px) {
    unsigned short c0 = (unsigned short)(in[0] | in[1] << 8), c1 = (unsigned short)(in[2] | in[3] << 8);
    unsigned p[4], idx = in[4] | in[5] << 8 | in[6] << 16 | (unsigned)in[7] << 24, i;
    dx_palette(c0, c1, p);
    for (i = 0; i < 16; i++) px[i] = p[(idx >> (2 * i)) & 3];
}
#endif

#ifndef TL_TEST
/* ---------------------------------------------------------------- the DLL part */

#define TD_DXT    0xF1
#define TD_PLAIN  0xF2
#define TD_SIDE   1024
#define TD_SHOW_MS 20000
static int      g_cfgTexDxtTest, g_tdHaveDesc, g_tdCreated, g_tdFilled, g_tdHaveText;
static DWORD    g_tdDesc[16], g_tdDescD[16], g_tdDescP[16], g_tdBucket, g_tdA3;
static unsigned g_tdShown;
static unsigned char g_tdBlocks[(TD_SIDE / 4) * (TD_SIDE / 4) * 8];   /* 512 KB: the DXT1 picture */

static unsigned td_commit(void) { TlMem m; tl_mem_walk(&m); return m.commit; }

/* the test picture's pixel at x, y: the HD tile (A1R5G5B5 in g_thUp) or a gradient; the top-left
   256 x 256 is the pattern: red, green / blue, transparent */
static unsigned td_pixel(int x, int y, int haveTile) {
    if (x < 256 && y < 256) {
        if (x < 128 && y < 128) return 0xFFFF0000u;
        if (y < 128) return 0xFF00FF00u;
        if (x < 128) return 0xFF0000FFu;
        return 0;
    }
    if (haveTile) return dx_argb_1555(((const unsigned short*)g_thUp)[y * TD_SIDE + x]);
    return 0xFF000000u | ((unsigned)(x / 4) << 16) | ((unsigned)(y / 4) << 8) | 0x40;
}

/* at the game's CreateTexture: an ordinary slot's descriptor as the template */
static void td_template(const DWORD* d) {
    int i;
    if (!g_cfgTexDxtTest || g_tdHaveDesc || !readable(d, 0x40) || d[3] != 4) return;
    for (i = 0; i < 16; i++) g_tdDesc[i] = d[i];
    g_tdHaveDesc = 1;
}

/* at the game's EndTextureCreation, before it is forwarded: the two slots of the test */
static __attribute__((noinline)) void td_create(void) {
    typedef long (__cdecl *CreateFn)(DWORD, DWORD*);
    const unsigned char* rec;
    unsigned c0, c1, c2; long r1, r2; int i;
    if (!g_cfgTexDxtTest || g_tdCreated) return;
    if (!g_tdHaveDesc || fp_slot(TD_DXT) || fp_slot(TD_PLAIN)) { LOG("dxt test: no template, or slots %02X/%02X in use - no test\r\n", TD_DXT, TD_PLAIN); g_cfgTexDxtTest = 0; return; }
    for (i = 0; i < 16; i++) g_tdDescD[i] = g_tdDescP[i] = g_tdDesc[i];
    g_tdDescD[1] = g_tdDescD[2] = g_tdDescP[1] = g_tdDescP[2] = TD_SIDE;
    g_tdDescD[3] = 4; g_tdDescD[4] = 0x10000;                  /* source A1R5G5B5 (never uploaded by the renderer), surface DXT1 */
    g_tdDescP[3] = 4; g_tdDescP[4] = 4;                        /* A1R5G5B5 -> A1R5G5B5, as an enlarged HD slot */
    g_tdDescD[12] &= ~0xA0u; g_tdDescP[12] &= ~0xA0u;
    c0 = td_commit();
    r1 = ((CreateFn)g_fn[IDX_CreateTexture])(TD_DXT, g_tdDescD);
    c1 = td_commit();
    r2 = ((CreateFn)g_fn[IDX_CreateTexture])(TD_PLAIN, g_tdDescP);
    c2 = td_commit();
    g_tdCreated = 1;
    LOG("dxt test: created slot %02X DXT1 (%ld, committed +%u KB) and %02X A1R5G5B5 (%ld, +%u KB)\r\n",
        TD_DXT, r1, (c1 - c0) >> 10, TD_PLAIN, r2, (c2 - c1) >> 10);
    rec = fp_slot(TD_DXT);
    if (rec) LOG("dxt test: slot %02X record: %ux%u, surface size %u, %u bytes per source pixel, codes %X -> %X, format entry %08X, surface %08X\r\n",
                 TD_DXT, *(const DWORD*)rec, *(const DWORD*)(rec + 4), *(const DWORD*)(rec + 8), rec[0xC],
                 *(const DWORD*)(rec + 0x20), *(const DWORD*)(rec + 0x24), *(const DWORD*)(rec + 0x50), *(const DWORD*)(rec + 0x54));
    else LOG("dxt test: slot %02X has no record - the renderer refused it\r\n", TD_DXT);
}

/* refresh a slot's video-memory copy from its surface (as fpg_write_pixels does) */
static long tdx_load(int slot, void* surf) {
    const unsigned char* o = (const unsigned char*)g_orig;
    const unsigned char* rec = fp_slot(slot);
    const unsigned char* obj = readable(o + 0x786CC, 4) ? *(const unsigned char* const*)(o + 0x786CC) : 0;
    int ci = rec ? *(const int*)(rec + 0x60) : -1;
    void* dev = readable(o + 0x21FC8, 4) ? *(void* const*)(o + 0x21FC8) : 0;
    const unsigned char* entry = obj && ci >= 0 && ci < 0x400 && readable(obj + 0x1F54 + 4 * ci, 4) ? *(const unsigned char* const*)(obj + 0x1F54 + 4 * ci) : 0;
    void* tex = entry && readable(entry + 0x3C, 4) ? *(void* const*)(entry + 0x3C) : 0;
    if (!dev || !readable(dev, 4) || !readable(*(void* const*)dev, 0xB0) || !tex || !readable(tex, 4)) {
        LOG("dxt test: slot %02X: no video-memory copy (cache %d)\r\n", slot, ci);
        return -1;
    }
    return ((d3d_load_t)(((void* const*)*(void* const*)dev)[0xAC / 4]))(dev, tex, 0, surf, 0, 0);
}

/* a compressed texture (W/4 x H/4 blocks) into a DXT1 slot's surface, then its video copy;
   1 if written. The surface must be DXT1 of W x H (checked on every write). */
static int tdx_write(unsigned slot, const unsigned char* blocks, unsigned W, unsigned H) {
    const unsigned char* rec = fp_slot(slot);
    void* surf = fp_surface(rec);
    unsigned char d[SD_SIZE];
    unsigned rowBytes = (W / 4) * 8, field, y, pitch;
    unsigned char* bits;
    long hr;
    if (!surf) return 0;
    memset(d, 0, SD_SIZE); *(DWORD*)d = SD_SIZE;
    if (((dds_lock_t)FP_VT(surf, DDS7_Lock))(surf, 0, d, DDLOCK_WAIT, 0) != 0) return 0;
    field = *(DWORD*)(d + SD_PITCH); bits = *(unsigned char**)(d + SD_SURFACE);
    if (!(((DWORD*)(d + SD_PF))[1] & 4) || ((DWORD*)(d + SD_PF))[2] != 0x31545844u || !bits ||
        *(DWORD*)(d + SD_WIDTH) != W || *(DWORD*)(d + SD_HEIGHT) != H) {
        ((dds_unlock_t)FP_VT(surf, DDS7_Unlock))(surf, 0);
        return 0;
    }
    pitch = field >= rowBytes * (H / 4) ? rowBytes : field;  /* linear size, or bytes per row of blocks */
    if (pitch < rowBytes) { ((dds_unlock_t)FP_VT(surf, DDS7_Unlock))(surf, 0); return 0; }
    for (y = 0; y < H / 4; y++) memcpy(bits + y * pitch, blocks + y * rowBytes, rowBytes);
    ((dds_unlock_t)FP_VT(surf, DDS7_Unlock))(surf, 0);
    if (*(const int*)(rec + 0x60) < 0) return 1;              /* no video copy yet: the renderer makes it from the surface */
    hr = tdx_load((int)slot, surf);
    return hr == 0;
}

/* first frame after the creation: fill both slots */
static __attribute__((noinline)) void td_fill(void) {
    typedef void (__cdecl *OverFn)(DWORD, DWORD, const void*);
    const unsigned char* rec = fp_slot(TD_DXT);
    void* surf = fp_surface(rec);
    unsigned char d[SD_SIZE];
    unsigned c0, c1, c2, c3, x, y, k, rowBytes = (TD_SIDE / 4) * 8, field, fourcc, pfFlags;
    unsigned char* bits; long hr;
    int haveTile;
    g_tdFilled = 1;
    if (!rec || *(const int*)(rec + 0x60) < 0) { g_tdFilled = 0; return; }      /* no video copy yet: next frame */
    /* the picture: the HD main-menu tile from the pack (into the shared enlarge buffer, unused between uploads) */
    haveTile = g_tlPackDir[0] && th_read(0x8d83fb2c51dd4979ull, 2, g_thUp, TD_SIDE * TD_SIDE * 2);
    LOG("dxt test: picture: %s\r\n", haveTile ? "the HD main-menu tile hd_b16\\8d83fb2c51dd4979.raw" : "a gradient (the pack's main-menu tile not found)");
    if (!haveTile) for (y = 0; y < TD_SIDE; y++) for (x = 0; x < TD_SIDE; x++) ((unsigned short*)g_thUp)[y * TD_SIDE + x] = (unsigned short)(0x8000 | ((x / 32) << 10) | ((y / 32) << 5) | 8);
    for (y = 0; y < 256; y++) for (x = 0; x < 256; x++) {            /* the pattern into the A1R5G5B5 picture too */
        unsigned p = td_pixel((int)x, (int)y, 0);
        ((unsigned short*)g_thUp)[y * TD_SIDE + x] = (unsigned short)((p >> 24 ? 0x8000 : 0) | (((p >> 19) & 31) << 10) | (((p >> 11) & 31) << 5) | ((p >> 3) & 31));
    }
    {   /* encode */
        unsigned px[16];
        for (y = 0; y < TD_SIDE / 4; y++) for (x = 0; x < TD_SIDE / 4; x++) {
            for (k = 0; k < 16; k++) px[k] = dx_argb_1555(((const unsigned short*)g_thUp)[(y * 4 + k / 4) * TD_SIDE + x * 4 + k % 4]);
            dx_block(px, g_tdBlocks + (y * (TD_SIDE / 4) + x) * 8);
        }
    }
    c0 = td_commit();
    if (!surf) { LOG("dxt test: slot %02X: no usable surface (record %ux%u, %u bytes per pixel)\r\n", TD_DXT, *(const DWORD*)rec, *(const DWORD*)(rec + 4), rec[0xC]); }
    else {
        memset(d, 0, SD_SIZE); *(DWORD*)d = SD_SIZE;
        hr = ((dds_lock_t)FP_VT(surf, DDS7_Lock))(surf, 0, d, DDLOCK_WAIT, 0);
        pfFlags = ((DWORD*)(d + SD_PF))[1]; fourcc = ((DWORD*)(d + SD_PF))[2];
        field = *(DWORD*)(d + SD_PITCH); bits = *(unsigned char**)(d + SD_SURFACE);
        LOG("dxt test: slot %02X lock %08X: %ux%u, pixel format flags %08X FourCC %08X (%c%c%c%c), pitch/linear size %u, surface flags %08X, caps %08X\r\n",
            TD_DXT, (DWORD)hr, *(DWORD*)(d + SD_WIDTH), *(DWORD*)(d + SD_HEIGHT), pfFlags, fourcc,
            (char)(fourcc & 0x7F ? fourcc : '?'), (char)((fourcc >> 8) & 0x7F ? fourcc >> 8 : '?'), (char)((fourcc >> 16) & 0x7F ? fourcc >> 16 : '?'), (char)((fourcc >> 24) & 0x7F ? fourcc >> 24 : '?'),
            field, *(DWORD*)(d + SD_FLAGS), *(DWORD*)(d + SD_CAPS));
        if (hr == 0) {
            if ((pfFlags & 4) && fourcc == 0x31545844u && bits && *(DWORD*)(d + SD_WIDTH) == TD_SIDE) {
                unsigned pitch = field >= rowBytes * (TD_SIDE / 4) ? rowBytes : field;   /* linear size, or bytes per row of blocks */
                if (pitch < rowBytes) LOG("dxt test: pitch %u below %u - not written\r\n", pitch, rowBytes);
                else for (y = 0; y < TD_SIDE / 4; y++) memcpy(bits + y * pitch, g_tdBlocks + y * rowBytes, rowBytes);
            } else LOG("dxt test: the surface is not DXT1 - not written\r\n");
            ((dds_unlock_t)FP_VT(surf, DDS7_Unlock))(surf, 0);
            hr = tdx_load(TD_DXT, surf);
            LOG("dxt test: slot %02X written, video copy Load %08X\r\n", TD_DXT, (DWORD)hr);
        }
    }
    c1 = td_commit();
    c2 = td_commit();
    ((OverFn)g_fn[IDX_OverWriteTexture])(TD_PLAIN, 0, g_thUp);      /* the renderer's own upload, as for an HD slot */
    c3 = td_commit();
    LOG("dxt test: first upload: DXT1 slot committed +%u KB, A1R5G5B5 slot +%u KB; left of the test picture DXT1, right A1R5G5B5, at the top left for %u s\r\n",
        (c1 - c0) >> 10, (c3 - c2) >> 10, TD_SHOW_MS / 1000);
    flush();
}

/* every renderer call while the test is on (from tl_hook) */
static void td_hook(int idx, const DWORD* a, DWORD caller) {
    if (!g_cfgTexDxtTest) return;
    if (idx == IDX_AddTri && caller == TEXT_CALLER) { g_tdBucket = a[0]; g_tdA3 = a[3]; g_tdHaveText = 1; }
    if (idx == IDX_CreateTexture && (a[0] == TD_DXT || a[0] == TD_PLAIN)) { LOG("dxt test: the game uses slot %02X itself - no test\r\n", a[0]); g_cfgTexDxtTest = 0; return; }
    if (idx == IDX_CreateTexture) td_template((const DWORD*)a[1]);
    if (idx == IDX_EndTextureCreation) td_create();
    if (idx == IDX_DestroyAllTextures) { g_tdCreated = 0; g_tdFilled = 0; }
    if (idx == IDX_EndFrame && g_tdCreated) {
        unsigned now = GetTickCount();
        if (!g_tdFilled) td_fill();
        if (!g_tdFilled || !g_tdHaveText) return;
        if (!g_tdShown) g_tdShown = now ? now : 1;
        if (now - g_tdShown < TD_SHOW_MS) {
            static const int cx[6] = { 0, 1, 1, 0, 1, 0 }, cy[6] = { 0, 0, 1, 0, 1, 1 };
            float s = (float)*EXE_SCREEN_H / 2160.0f, w = 900 * s, x0 = 40 * s, y0 = 40 * s, v6[48];
            int q, k;
            for (q = 0; q < 2; q++) {
                for (k = 0; k < 6; k++) {
                    float* e = v6 + k * 8;
                    e[0] = x0 + q * (w + 20 * s) + cx[k] * w; e[1] = y0 + cy[k] * w; e[2] = 0.0001f; e[3] = 1.0f;
                    ((DWORD*)e)[4] = 0xFFFFFFFFu; ((DWORD*)e)[5] = 0; e[6] = (float)cx[k]; e[7] = (float)cy[k];
                }
                ui_draw_quad(g_tdBucket, q ? TD_PLAIN : TD_DXT, g_tdA3, v6);
            }
        }
    }
}
static void td_config(const char* ini) {
    g_cfgTexDxtTest = g_cfgStock ? 0 : (int)GetPrivateProfileIntA("Debug", "TextureDxtTest", 0, ini);   /* draws test pictures: off with Stock */
}
#endif
