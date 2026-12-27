/* texture_hd.inc - HD textures, phase 1: the loader (docs/TEXTURE_LOADER_PLAN.md section 4).
 *
 * Replacement textures from an HD pack in the format of the Nexus Mods pack: hd\<hash>.raw (8-bit
 * sources, palette indices) and hd_b16\<hash>.raw (16-bit sources, A1R5G5B5), 1024x1024 today
 * (4x the game's 256x256), 2048 or 4096 accepted since 2026-12-03 (the pack's planned update),
 * <hash> = FNV-1a 64 of the original upload (texture_log.inc). Slots are enlarged 4x, 8x or 16x
 * (th_slot_scale: the pack's largest file, at most MaxSize); other file sizes are resampled.
 *
 *   [Textures] Interface=1   HD for menus, HUD, item pictures (the hashes in
 *                            SoulbringerModern\textures_interface.txt)
 *              Portraits=0   HD for the conversation and HUD portraits (data\ports\: the hashes in
 *                            SoulbringerModern\textures_portraits.txt; they follow this switch,
 *                            not Interface; user, 2026-12-26: off by default)
 *              Hud=1         HD for the HUD's pages (tpage73-77: the action column, the bar, orbs and gauges;
 *                            the hashes in SoulbringerModern\textures_hud.txt; 2026-12-26), and with
 *                            Hud=extended the extended bar in HD (wide_hud_hd.inc)
 *              World=1       HD for everything else
 *              CacheMB=64    HD files kept in memory between uploads (0 = one block, read each time)
 *              Compress=1    HD textures kept compressed (DXT1), written by us (texture_dxt.inc)
 *              MaxSize=2048  the largest slot side (1024/2048/4096): larger files averaged down
 *              DiskCache=1   with Compress: each HD file compressed once, ever, and kept in
 *                            SoulbringerModern\texture_cache\<hash>.dxt (64-byte header + the blocks)
 *   [Textures] PackDir=             folder holding hd\ and hd_b16\ (empty = HDTextures\ in the game folder)
 *              ReserveMB=384        free address space that must remain after the enlarged slots
 *
 * How (texture_log.inc calls in here from tl_hook):
 *   - start-up (BeginTextureCreation): the pack index, the interface list, the file pool allocated
 *     once (CacheMB in 2 MB blocks: nothing is allocated during play), and a budget: how many
 *     slots can be enlarged keeping the reserve free (4 MB per slot: a 2 MB 16-bit surface and up
 *     to as much for its video-memory copy, measured in phase 0);
 *   - CreateTexture: ordinary 8-bit/16-bit slots up to 256 (never the font pages 0x4E-0x51, never
 *     0xF0, never one with the renderer's size flags 0x20/0x80) get a 4x descriptor, until the
 *     budget is used;
 *   - OverWriteTexture of an enlarged slot: its class switched on and the pack has the file of the
 *     slot's format -> the file's data (from the pool, or read into its least recently used block)
 *     is handed to the renderer directly; otherwise the original enlarged 4x with nearest sampling
 *     into one shared buffer (looks exactly like the original). Every failure ends there.
 *   The renderer's record of the slot is checked before each swap: a slot it did not enlarge gets
 *   its original pixels.
 *
 * The first part (th_*) is plain C, shared with tests/textures/test_texture_log.c (TL_TEST).
 */

/* ---------------------------------------------------------------- plain C */

/* The slots' enlargement (2026-12-03, TEXTURE_LOADER_PLAN 9.5 L1/L2): 4x for today's pack (1024 x 1024
   files for the game's 256 x 256 textures); 8x or 16x when the pack has 2048 or 4096 files, up to
   [Textures] MaxSize (default 2048). Larger files are averaged down to the slot, smaller ones enlarged.
   maxSide: the pack's largest file; maxSize: the setting. Always 4, 8 or 16. */
static unsigned th_slot_scale(unsigned maxSide, unsigned maxSize) {
    unsigned k = 4;
    while (k < 16 && 256 * k * 2 <= maxSide && 256 * k * 2 <= maxSize) k *= 2;
    return k;
}
/* MaxSize as set: 1024, 2048 or 4096 (anything else rounded to the nearest of them) */
static unsigned th_max_size(int v) { return v < 1536 ? 1024 : v < 3072 ? 2048 : 4096; }
/* how many times larger than the game's w x h texture a pack file of side x side pixels is: 4, 8, 16 or 0 */
static unsigned th_file_scale(unsigned side, unsigned w, unsigned h) {
    unsigned k;
    for (k = 4; k <= 16; k *= 2) if (w * k == side && h * k == side) return k;
    return 0;
}
/* a sw x sh file (bpp 1 or 2) into a W x H slot of the same format, uncompressed: 16-bit averaged
   (as dx_resample_px: transparent if more than half are, else the opaque pixels' average), 8-bit
   the middle pixel of each r x r square (indices cannot be averaged); smaller files: nearest */
static void th_resample_raw(const unsigned char* src, unsigned bpp, unsigned sw, unsigned sh, unsigned char* dst, unsigned W, unsigned H) {
    unsigned x, y, i, j;
    for (y = 0; y < H; y++) for (x = 0; x < W; x++) {
        if (sw <= W || sh <= H || bpp == 1) {
            unsigned sx = sw <= W ? x * sw / W : x * (sw / W) + sw / W / 2, sy = sh <= H ? y * sh / H : y * (sh / H) + sh / H / 2;
            if (bpp == 1) dst[y * W + x] = src[sy * sw + sx];
            else { dst[(y * W + x) * 2] = src[(sy * sw + sx) * 2]; dst[(y * W + x) * 2 + 1] = src[(sy * sw + sx) * 2 + 1]; }
        } else {
            unsigned rx = sw / W, ry = sh / H, n = 0, r = 0, g = 0, b = 0, v = 0;
            for (j = 0; j < ry; j++) for (i = 0; i < rx; i++) {
                unsigned o = ((y * ry + j) * sw + x * rx + i) * 2, p = src[o] | src[o + 1] << 8;
                if (p & 0x8000) { n++; r += (p >> 10) & 31; g += (p >> 5) & 31; b += p & 31; }
            }
            if ((rx * ry - n) * 2 <= rx * ry) v = 0x8000 | ((r + n / 2) / n) << 10 | ((g + n / 2) / n) << 5 | (b + n / 2) / n;
            dst[(y * W + x) * 2] = (unsigned char)v; dst[(y * W + x) * 2 + 1] = (unsigned char)(v >> 8);
        }
    }
}

/* nearest-sampling enlargement by k: w x h source of bpp bytes per pixel -> (w*k) x (h*k) */
static void th_upscale(const unsigned char* src, unsigned w, unsigned h, unsigned bpp, unsigned k, unsigned char* dst) {
    unsigned x, y, b, W = w * k;
    for (y = 0; y < h * k; y++) {
        const unsigned char* sr = src + (y / k) * w * bpp;
        unsigned char* dr = dst + y * W * bpp;
        if (bpp == 1) for (x = 0; x < W; x++) dr[x] = sr[x / k];
        else if (bpp == 2) for (x = 0; x < W; x++) { dr[2 * x] = sr[2 * (x / k)]; dr[2 * x + 1] = sr[2 * (x / k) + 1]; }
        else for (x = 0; x < W; x++) for (b = 0; b < bpp; b++) dr[x * bpp + b] = sr[(x / k) * bpp + b];
    }
}

/* the interface list: one hash per line ("<16 hex digits>", then a space, tab, '#' or the end) */
#define TH_LIST_MAX 8192
static tl_u64 g_thList[TH_LIST_MAX];
static int    g_thListN;
static int th_list_line(const char* s, tl_u64* out) {
    tl_u64 h = 0; int i;
    while (*s == ' ' || *s == '\t') s++;
    for (i = 0; i < 16; i++) {
        char c = s[i];
        int v = c >= '0' && c <= '9' ? c - '0' : (c | 0x20) >= 'a' && (c | 0x20) <= 'f' ? (c | 0x20) - 'a' + 10 : -1;
        if (v < 0) return 0;
        h = (h << 4) | (tl_u64)v;
    }
    if (s[16] && s[16] != ' ' && s[16] != '\t' && s[16] != '#' && s[16] != '\r' && s[16] != '\n') return 0;
    *out = h;
    return 1;
}
/* every line of a text (the file's contents) into list L (*N used, at most max); returns the hashes read */
static int th_list_parse_into(tl_u64* L, int* N, int max, const char* t, unsigned n) {
    unsigned i = 0; int got = 0, gap, a, b;
    while (i < n) {
        tl_u64 h;
        if (th_list_line(t + i, &h) && *N < max) { L[(*N)++] = h; got++; }
        while (i < n && t[i] != '\n') i++;
        i++;
    }
    for (gap = *N / 2; gap > 0; gap /= 2)                 /* sorted for the binary search */
        for (a = gap; a < *N; a++) {
            tl_u64 v = L[a];
            for (b = a; b >= gap && L[b - gap] > v; b -= gap) L[b] = L[b - gap];
            L[b] = v;
        }
    return got;
}
static int th_list_has(const tl_u64* L, int N, tl_u64 h) {
    int lo = 0, hi = N - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2;
        if (L[m] < h) lo = m + 1; else if (L[m] > h) hi = m - 1; else return 1;
    }
    return 0;
}
static int th_list_parse(const char* t, unsigned n) { return th_list_parse_into(g_thList, &g_thListN, TH_LIST_MAX, t, n); }
static int th_is_interface(tl_u64 h) { return th_list_has(g_thList, g_thListN, h); }
/* the portrait list (2026-12-26): data\ports\ (both the .b16 and the 8-bit .bin copies); checked before the interface list */
#define TH_PORT_MAX 1024
static tl_u64 g_thPort[TH_PORT_MAX];
static int    g_thPortN;
static int th_port_parse(const char* t, unsigned n) { return th_list_parse_into(g_thPort, &g_thPortN, TH_PORT_MAX, t, n); }
static int th_is_portrait(tl_u64 h) { return th_list_has(g_thPort, g_thPortN, h); }
/* the HUD list (2026-12-26): tpage73-77 (both copies); checked after the portraits, before the interface list */
#define TH_HUD_MAX 64
static tl_u64 g_thHud[TH_HUD_MAX];
static int    g_thHudN;
static int th_hud_parse(const char* t, unsigned n) { return th_list_parse_into(g_thHud, &g_thHudN, TH_HUD_MAX, t, n); }
static int th_is_hud(tl_u64 h) { return th_list_has(g_thHud, g_thHudN, h); }

/* the file pool: fixed blocks, least recently used replaced */
#define TH_POOL_MAX 512
typedef struct { tl_u64 h; unsigned last; unsigned char full; } ThBlock;
static ThBlock  g_thBlk[TH_POOL_MAX];
static int      g_thBlkN;
static unsigned g_thClock;
static int th_pool_find(tl_u64 h) {
    int i;
    for (i = 0; i < g_thBlkN; i++) if (g_thBlk[i].full && g_thBlk[i].h == h) { g_thBlk[i].last = ++g_thClock; return i; }
    return -1;
}
/* a block for h: an empty one, else the least recently used (to be filled; full = 0 until then) */
static int th_pool_take(tl_u64 h) {
    int i, best = -1;
    for (i = 0; i < g_thBlkN; i++) {
        if (!g_thBlk[i].full) { best = i; break; }
        if (best < 0 || g_thBlk[i].last < g_thBlk[best].last) best = i;
    }
    if (best < 0) return -1;
    g_thBlk[best].h = h; g_thBlk[best].full = 0; g_thBlk[best].last = ++g_thClock;
    return best;
}

/* The disk cache of compressed HD textures (user, 2026-12-03): compressing an HD file at load time was
   85% of all upload time in the DXWrapper runs (DEVLOG 2026-12-03), so each file is compressed once
   and the result kept in SoulbringerModern\texture_cache\<hash>.dxt. The header names everything the
   result depends on; a file whose header differs from what is wanted now is compressed again and
   overwritten: the source file's size and last-write time (a changed or replaced pack), its format,
   the palette (8-bit sources take their colours from the game's palette at upload time) and the
   encoder version (raise TH_DC_VERSION whenever dx_block's output changes). */
#define TH_DC_MAGIC   0x3154584443424D53ull         /* "SMBCDXT1" */
#define TH_DC_VERSION 1u
typedef struct {
    tl_u64   magic;
    unsigned version, w, h, bpp;                     /* bpp: 1 = hd\ (palette), 2 = hd_b16\ */
    tl_u64   hash, srcSize, srcTime, palHash;         /* palHash: FNV-1a 64 of the 768-byte palette, 0 for 16-bit */
    unsigned pad[2];
} ThDcHead;                                          /* 64 bytes, then (w/4)*(h/4)*8 bytes of DXT1 blocks */
static void th_dc_head(ThDcHead* d, tl_u64 h, unsigned w, unsigned hh, unsigned bpp, tl_u64 srcSize, tl_u64 srcTime, tl_u64 palHash) {
    unsigned i;
    for (i = 0; i < sizeof *d; i++) ((unsigned char*)d)[i] = 0;
    d->magic = TH_DC_MAGIC; d->version = TH_DC_VERSION; d->w = w; d->h = hh; d->bpp = bpp;
    d->hash = h; d->srcSize = srcSize; d->srcTime = srcTime; d->palHash = palHash;
}
static int th_dc_same(const ThDcHead* a, const ThDcHead* b) {
    unsigned i;
    for (i = 0; i < sizeof *a; i++) if (((const unsigned char*)a)[i] != ((const unsigned char*)b)[i]) return 0;
    return 1;
}

/* how many slots can be enlarged: what is free beyond the reserve, at perSlotKB each */
static int th_budget(unsigned freeMB, unsigned reserveMB, unsigned perSlotKB) {
    if (!perSlotKB || freeMB <= reserveMB) return 0;
    return (int)(((freeMB - reserveMB) * 1024u) / perSlotKB);
}

#ifndef TL_TEST
/* ---------------------------------------------------------------- the DLL part */

__declspec(dllimport) BOOL WINAPI VirtualFree(void*, DWORD, DWORD);

static int      g_cfgThIface = 1, g_cfgThWorld = 1, g_cfgThPort = 0, g_cfgThHud = 1, g_cfgThCacheMB = 64, g_cfgThReserve = 384, g_cfgThDisk = 1;
static int      g_thWanted, g_thActive, g_thBudget, g_thEnlarged, g_thLimited, g_thBegun;
static unsigned char g_thK[TL_SLOTS];               /* g_thKs = the slot was created enlarged */
static DWORD    g_thDesc[TL_SLOTS][16];              /* the enlarged descriptors handed to the renderer */
static unsigned char* g_thPool;                      /* g_thBlkN blocks of g_thBlkSize bytes */
#define TH_BLOCK (1024u * 1024u * 2u)               /* a 1024 x 1024 16-bit file, the 4x slot's raw size */
static unsigned g_cfgThMaxSize = 2048;               /* [Textures] MaxSize: the largest slot side */
static unsigned g_thKs = 4;                          /* the slots' enlargement this session: 4, 8 or 16 (th_slot_scale) */
static unsigned char g_thUp0[TH_BLOCK];
static unsigned char* g_thUp = g_thUp0;              /* a pack file as read, or the original enlarged: the larger of the
                                                        largest pack file and a slot's raw size (allocated when > 2 MB) */
static unsigned g_thHD, g_thHits, g_thReads, g_thOrig, g_thOff, g_thErr, g_thAsIs, g_thBadRec;

/* [Textures] Compress=1 (default since 2026-12-03: ~170 MB less and ~45 ms -> ~3 ms per upload, DEVLOG): enlarged slots as DXT1 (texture_dxt.inc).
   The renderer has no DXT1 converter, so every upload into such a slot is compressed and written
   by us, and the renderer's own OverWriteTexture is skipped (th_skip; the game ignores its result:
   all five callers just pop the arguments). The pool then holds compressed textures (512 KB). */
static int      g_cfgThCompress;
static unsigned g_thBlkSize = TH_BLOCK;              /* bytes per pool block: 2 MB raw, 512 KB compressed */
static unsigned char g_thDxtTmp0[TH_BLOCK / 4];
static unsigned char* g_thDxtTmp = g_thDxtTmp0;      /* a compressed original (no HD file): 512 KB at 4x, allocated when larger */
static unsigned g_thDxtWriteErr;
static char     g_thDcDir[720];                      /* SoulbringerModern\texture_cache\ (empty: the disk cache is off) */
static unsigned g_thDisk, g_thDiskW, g_thDiskErr;    /* from the disk cache, written to it, write errors */
static void __cdecl th_skip(void) { }               /* replaces the renderer's OverWriteTexture for compressed slots */
static void dx_from_1555(const unsigned short* src, unsigned W, unsigned H, unsigned char* out);
static void dx_from_8(const unsigned char* src, const unsigned char* pal, unsigned W, unsigned H, unsigned char* out);
static void dx_from_small(const unsigned char* src, unsigned w, unsigned h, unsigned bpp, const unsigned char* pal, unsigned k, unsigned char* out);
static void dx_from_scaled(const unsigned char* src, unsigned bpp, const unsigned char* pal, unsigned sw, unsigned sh, unsigned W, unsigned H, unsigned char* out);
static int  tdx_write(unsigned slot, const unsigned char* blocks, unsigned W, unsigned H);   /* texture_dxt.inc */

static void th_config(const char* ini, int stock) {
    char t[600]; int n = 0;
    g_cfgThCompress = (int)GetPrivateProfileIntA("Textures", "Compress", 1, ini);
    g_cfgThIface = (int)GetPrivateProfileIntA("Textures", "Interface", 1, ini);
    g_cfgThWorld = (int)GetPrivateProfileIntA("Textures", "World", 1, ini);
    g_cfgThPort = (int)GetPrivateProfileIntA("Textures", "Portraits", 0, ini);   /* user, 2026-12-26: off by default */
    g_cfgThHud = (int)GetPrivateProfileIntA("Textures", "Hud", 1, ini);          /* 2026-12-26: on, as when the HUD followed Interface */
    g_cfgThCacheMB = (int)GetPrivateProfileIntA("Textures", "CacheMB", 64, ini);
    g_cfgThDisk = (int)GetPrivateProfileIntA("Textures", "DiskCache", 1, ini);
    g_cfgThMaxSize = th_max_size((int)GetPrivateProfileIntA("Textures", "MaxSize", 2048, ini));
    g_cfgThReserve = (int)GetPrivateProfileIntA("Textures", "ReserveMB", 384, ini);
    if (g_cfgThCacheMB < 0) g_cfgThCacheMB = 0;
    if (g_cfgThCacheMB > 1024) g_cfgThCacheMB = 1024;
    if (g_cfgThReserve < 0) g_cfgThReserve = 0;
    GetPrivateProfileStringA("Textures", "PackDir", "", t, sizeof t, ini);
    while (t[n] && t[n] != ';') n++;
    while (n > 0 && (t[n - 1] == ' ' || t[n - 1] == '\t')) n--;
    t[n] = 0;
    if (!n) g_tlPackDir[0] = 0;                      /* the default, HDTextures\ (tl_find_pack, texture_log.inc) */
    else if (t[0] == '\\' || t[1] == ':') wsprintfA(g_tlPackDir, "%s%s", t, t[n - 1] == '\\' ? "" : "\\");
    else wsprintfA(g_tlPackDir, "%s%s%s", g_dir, t, t[n - 1] == '\\' ? "" : "\\");
    g_thWanted = (g_cfgThIface || g_cfgThWorld || g_cfgThPort || g_cfgThHud) && !stock;
}
/* is this texture's class switched on: Portraits, Hud, Interface or World (portraits and HUD pages are never Interface) */
static int th_class_on(tl_u64 h) {
    return th_is_portrait(h) ? g_cfgThPort : th_is_hud(h) ? g_cfgThHud : th_is_interface(h) ? g_cfgThIface : g_cfgThWorld;
}

/* a list file of SoulbringerModern\ into buf; returns the bytes read, -1 when it is missing */
static int th_list_read(const char* name, char* buf, DWORD cap) {
    char path[700]; HANDLE f; DWORD got = 0;
    wsprintfA(path, "%sSoulbringerModern\\%s", g_dir, name);
    f = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (f == (HANDLE)-1) return -1;
    ReadFile(f, buf, cap - 1, &got, 0);
    CloseHandle(f);
    buf[got] = 0;
    return (int)got;
}
/* SoulbringerModern\textures_interface.txt and textures_portraits.txt into the lists */
static void th_list_load(void) {
    static char buf[1 << 20];
    int got = th_list_read("textures_interface.txt", buf, sizeof buf);
    if (got < 0) LOG("hd textures: SoulbringerModern\\textures_interface.txt not found: every texture counts as World\r\n");
    else LOG("hd textures: interface list: %d textures\r\n", th_list_parse(buf, (unsigned)got));
    got = th_list_read("textures_portraits.txt", buf, sizeof buf);
    if (got < 0) LOG("hd textures: SoulbringerModern\\textures_portraits.txt not found: portraits follow Interface\r\n");
    else LOG("hd textures: portrait list: %d textures\r\n", th_port_parse(buf, (unsigned)got));
    got = th_list_read("textures_hud.txt", buf, sizeof buf);
    if (got < 0) LOG("hd textures: SoulbringerModern\\textures_hud.txt not found: the HUD follows Interface\r\n");
    else LOG("hd textures: HUD list: %d textures\r\n", th_hud_parse(buf, (unsigned)got));
}

/* start-up, at the game's BeginTextureCreation */
static __attribute__((noinline)) void th_begin(void) {
    TlMem m; DWORD bytes;
    if (!g_thWanted) return;
    if (!g_thBegun) {
        g_thBegun = 1;
        if (!g_tlPackN) { LOG("hd textures: no HD pack (hd\\, hd_b16\\) in %s - off\r\n", g_tlPackDir); g_thWanted = 0; return; }
        th_list_load();
        {   /* the slots' size from the pack's largest file and MaxSize; buffers for that size */
            unsigned slotRaw, upNeed;
            g_thKs = th_slot_scale(g_tlPackMaxSide, g_cfgThMaxSize);
            slotRaw = (256u * g_thKs) * (256u * g_thKs) * 2u;
            upNeed = slotRaw > g_tlPackMaxBytes ? slotRaw : g_tlPackMaxBytes;
            if (upNeed > TH_BLOCK) g_thUp = (unsigned char*)VirtualAlloc(0, upNeed, 0x3000, 4);
            if (slotRaw / 4 > TH_BLOCK / 4) g_thDxtTmp = (unsigned char*)VirtualAlloc(0, slotRaw / 4, 0x3000, 4);
            if (!g_thUp || !g_thDxtTmp) {
                LOG("hd textures: no memory for %u MB of buffers (files up to %u x %u, MaxSize %u) - off\r\n", (upNeed + slotRaw / 4) >> 20, g_tlPackMaxSide, g_tlPackMaxSide, g_cfgThMaxSize);
                g_thWanted = 0; return;
            }
            g_thBlkSize = g_cfgThCompress ? slotRaw / 4 : slotRaw;
            LOG("hd textures: pack files up to %u x %u, MaxSize %u: slots enlarged %ux (%u x %u for the game's 256 x 256)%s\r\n",
                g_tlPackMaxSide, g_tlPackMaxSide, g_cfgThMaxSize, g_thKs, 256 * g_thKs, 256 * g_thKs,
                g_tlPackMaxSide > 256 * g_thKs ? ", larger files averaged down" : "");
        }
        g_thBlkN = (int)(((unsigned)g_cfgThCacheMB << 20) / g_thBlkSize); if (g_thBlkN < 1) g_thBlkN = 1; if (g_thBlkN > TH_POOL_MAX) g_thBlkN = TH_POOL_MAX;
        bytes = (DWORD)g_thBlkN * g_thBlkSize;
        g_thPool = (unsigned char*)VirtualAlloc(0, bytes, 0x3000 /*MEM_COMMIT|MEM_RESERVE*/, 4 /*PAGE_READWRITE*/);
        if (!g_thPool && g_thBlkN > 1) { g_thBlkN = 1; g_thPool = (unsigned char*)VirtualAlloc(0, g_thBlkSize, 0x3000, 4); }
        if (!g_thPool) { LOG("hd textures: no memory for the file pool - off\r\n"); g_thWanted = 0; g_thBlkN = 0; return; }
        g_thActive = 1;
        if (g_cfgThCompress && g_cfgThDisk) {
            char p[720];
            wsprintfA(p, "%sSoulbringerModern", g_dir); CreateDirectoryA(p, 0);
            wsprintfA(p, "%sSoulbringerModern\\texture_cache", g_dir); CreateDirectoryA(p, 0);   /* fail harmlessly if they exist */
            wsprintfA(g_thDcDir, "%s\\", p);
            LOG("hd textures: disk cache %s (compressed once, then read from there)\r\n", g_thDcDir);
        }
    }
    tl_mem_walk(&m);
    /* per enlarged slot, counted twice its size (surface + video copy): at 4x 2 MB + 2 MB (A1R5G5B5),
       DXT1 measured at ~0.5 MB and counted as 1 MB; 8x and 16x four and sixteen times that */
    g_thBudget = th_budget(m.freeT >> 20, (unsigned)g_cfgThReserve, (g_thBlkSize >> 10) * 2);
    g_thEnlarged = 0; g_thLimited = 0;
    LOG("hd textures: on (Interface %s, Portraits %s, Hud %s, World %s, %s), pack %s; pool %d x %u KB; free %u MB, reserve %d MB: up to %d slots enlarged %ux\r\n",
        g_cfgThIface ? "on" : "off", g_cfgThPort ? "on" : "off", g_cfgThHud ? "on" : "off", g_cfgThWorld ? "on" : "off", g_cfgThCompress ? "compressed DXT1" : "uncompressed",
        g_tlPackDir, g_thBlkN, g_thBlkSize >> 10, m.freeT >> 20, g_cfgThReserve, g_thBudget, g_thKs);
}

/* CreateTexture of a followed slot (texture_log.inc filled s): the 4x descriptor */
static void th_create(unsigned slot, const TlSlot* s, DWORD* frame) {
    const DWORD* d = (const DWORD*)frame[3];
    int k;
    g_thK[slot] = 0;
    if (!g_thActive || !s->cand || (s->bpp != 1 && s->bpp != 2) || (s->flags30 & 0xA0) || !readable(d, 0x40)) return;
    if (g_thEnlarged >= g_thBudget) { g_thLimited++; return; }
    for (k = 0; k < 16; k++) g_thDesc[slot][k] = d[k];
    g_thDesc[slot][1] = d[1] * g_thKs; g_thDesc[slot][2] = d[2] * g_thKs;
    if (g_cfgThCompress) g_thDesc[slot][4] = 0x10000;   /* surface DXT1 (the source code stays: the record's bytes per pixel) */
    frame[3] = (DWORD)g_thDesc[slot];
    g_thK[slot] = (unsigned char)g_thKs;
    g_thEnlarged++;
}

static void th_end(void) {
    if (!g_thActive) return;
    if (g_thLimited) LOG("hd textures: limited by memory, %d of %d slots enlarged (reserve %d MB)\r\n", g_thEnlarged, g_thEnlarged + g_thLimited, g_cfgThReserve);
    else LOG("hd textures: %d slots enlarged %ux (%s, about %u KB each)\r\n", g_thEnlarged, g_thKs, g_cfgThCompress ? "DXT1" : "uncompressed", g_thBlkSize >> 10);
}

static void th_reset(void) {
    int i;
    for (i = 0; i < TL_SLOTS; i++) g_thK[i] = 0;
}

/* read pack file -> block; 1 if it was exactly n bytes */
static __attribute__((noinline)) int th_read(tl_u64 h, int bpp, unsigned char* dst, unsigned n) {
    char path[800], hex[17]; HANDLE f; DWORD got = 0, more = 0; unsigned char extra;
    tl_hex(h, hex);
    wsprintfA(path, "%s%s\\%s.raw", g_tlPackDir, bpp == 1 ? "hd" : "hd_b16", hex);
    f = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x08000000 /*SEQUENTIAL_SCAN*/, 0);
    if (f == (HANDLE)-1) return 0;
    ReadFile(f, dst, n, &got, 0);
    if (got == n) ReadFile(f, &extra, 1, &more, 0);
    CloseHandle(f);
    if (got != n || more) { if (g_thErr < 20) LOG("hd textures: %s: %u bytes, expected %u - original used\r\n", path, got + more, n); return 0; }
    return 1;
}

/* the pack file's size and last-write time (WIN32_FIND_DATAA: write time at +20, size high/low at +28/+32) */
static int th_src_info(tl_u64 h, int bpp, tl_u64* size, tl_u64* time) {
    static unsigned char fd[320];
    char path[800], hex[17]; HANDLE f;
    tl_hex(h, hex);
    wsprintfA(path, "%s%s\\%s.raw", g_tlPackDir, bpp == 1 ? "hd" : "hd_b16", hex);
    f = FindFirstFileA(path, fd);
    if (f == (HANDLE)-1) return 0;
    FindClose(f);
    *size = ((tl_u64)*(const DWORD*)(fd + 28) << 32) | *(const DWORD*)(fd + 32);
    *time = ((tl_u64)*(const DWORD*)(fd + 24) << 32) | *(const DWORD*)(fd + 20);
    return 1;
}
/* the cached blocks into dst if the file's header is exactly want and the file exactly header + n bytes */
static __attribute__((noinline)) int th_dc_read(const ThDcHead* want, unsigned char* dst, unsigned n) {
    char path[800], hex[17]; HANDLE f; DWORD got = 0, more = 0; ThDcHead have; unsigned char extra; int ok = 0;
    tl_hex(want->hash, hex);
    wsprintfA(path, "%s%s.dxt", g_thDcDir, hex);
    f = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x08000000 /*SEQUENTIAL_SCAN*/, 0);
    if (f == (HANDLE)-1) return 0;
    if (ReadFile(f, &have, sizeof have, &got, 0) && got == sizeof have && th_dc_same(&have, want)) {
        got = 0;
        ReadFile(f, dst, n, &got, 0);
        if (got == n) { ReadFile(f, &extra, 1, &more, 0); ok = !more; }
    }
    CloseHandle(f);
    return ok;
}
static __attribute__((noinline)) void th_dc_write(const ThDcHead* head, const unsigned char* src, unsigned n) {
    char path[800], hex[17]; HANDLE f; DWORD a = 0, b = 0;
    if (g_thDiskErr >= 3) return;                    /* disk full or not writable: stop trying */
    tl_hex(head->hash, hex);
    wsprintfA(path, "%s%s.dxt", g_thDcDir, hex);
    f = CreateFileA(path, 0x40000000 /*GENERIC_WRITE*/, 0, 0, 2 /*CREATE_ALWAYS*/, 0x80, 0);
    if (f != (HANDLE)-1) {
        WriteFile(f, head, sizeof *head, &a, 0);
        WriteFile(f, src, n, &b, 0);
        CloseHandle(f);                              /* a short file fails th_dc_read's size check and is rewritten */
    }
    if (f == (HANDLE)-1 || a != sizeof *head || b != n) {
        if (++g_thDiskErr >= 3) LOG("hd textures: the disk cache cannot be written (%s) - no more writes this session\r\n", path);
    } else g_thDiskW++;
}

/* OverWriteTexture of a followed slot; ok = pixels readable and h their hash */
static __attribute__((noinline)) void th_upload(unsigned slot, const TlSlot* s, int ok, tl_u64 h, DWORD* frame) {
    const unsigned char* px = (const unsigned char*)frame[4];
    const unsigned char* rec;
    unsigned W, H, n;
    int i, hd = ok;                  /* hd: an HD file may be used; ok: the original pixels can be read */
    if (!g_thK[slot]) return;
    W = s->w * g_thK[slot]; H = s->h * g_thK[slot]; n = W * H * s->bpp;
    rec = fp_slot(slot);
    if (rec && *(const DWORD*)rec == s->w && *(const DWORD*)(rec + 4) == s->h) {   /* the renderer kept it at its own size */
        if (g_thBadRec++ < 10) LOG("hd textures: slot %02X was not enlarged by the renderer - original pixels\r\n", slot);
        return;
    }
    if (rec && (*(const DWORD*)rec != W || *(const DWORD*)(rec + 4) != H || rec[0xC] != s->bpp)) {
        if (g_thBadRec++ < 10) LOG("hd textures: slot %02X record %ux%u, %u bytes per pixel - not as created; enlarged original\r\n", slot, *(const DWORD*)rec, *(const DWORD*)(rec + 4), rec[0xC]);
        hd = 0;   /* the enlarged original: our buffer is the largest the renderer could read */
    }
    if (g_cfgThCompress) {                       /* DXT1 slot: compressed and written here, the renderer's upload skipped */
        const unsigned char* blocks = 0;
        const unsigned char* pal = s->bpp == 1 && readable((const void*)s->pal, 768) ? (const unsigned char*)s->pal : 0;
        unsigned t0;
        unsigned kf = th_file_scale(tl_pack_side(h, s->bpp == 1 ? 1 : 2), s->w, s->h);   /* the pack file: 4x, 8x, 16x, 0 = none */
        if (hd && th_class_on(h) && kf && (s->bpp == 2 || pal)) {
            unsigned sw = s->w * kf, sh = s->h * kf;
            i = th_pool_find(h);
            if (i >= 0) { g_thHits++; blocks = g_thPool + (unsigned)i * g_thBlkSize; }
            else if ((i = th_pool_take(h)) >= 0) {
                unsigned char* dst = g_thPool + (unsigned)i * g_thBlkSize;
                unsigned nb = (W / 4) * (H / 4) * 8;
                ThDcHead want; tl_u64 sz, tm;
                int dc = g_thDcDir[0] && th_src_info(h, s->bpp, &sz, &tm);
                t0 = tl_now();
                if (dc) th_dc_head(&want, h, W, H, s->bpp, sz, tm, s->bpp == 1 ? tl_fnv64(pal, 768) : 0);
                if (dc && th_dc_read(&want, dst, nb)) {          /* compressed in an earlier session */
                    g_tlTRead += tl_us(t0);
                    g_thBlk[i].full = 1; g_thDisk++;
                    blocks = dst;
                } else if (th_read(h, s->bpp, g_thUp, sw * sh * s->bpp)) {
                    g_tlTRead += tl_us(t0); t0 = tl_now();
                    if (sw != W) dx_from_scaled(g_thUp, s->bpp, pal, sw, sh, W, H, dst);   /* larger: averaged down; smaller: enlarged */
                    else if (s->bpp == 2) dx_from_1555((const unsigned short*)g_thUp, W, H, dst);
                    else dx_from_8(g_thUp, pal, W, H, dst);
                    g_tlTWork += tl_us(t0);
                    g_thBlk[i].full = 1; g_thReads++;
                    blocks = dst;
                    if (dc) { t0 = tl_now(); th_dc_write(&want, dst, nb); g_tlTRead += tl_us(t0); }
                } else g_thErr++;
            }
            if (blocks) g_thHD++;
        } else if (hd && th_class_on(h)) g_thAsIs++;
        else if (hd) g_thOff++;
        if (!blocks) {                           /* the original, enlarged and compressed: each 4x4 block is one pixel */
            t0 = tl_now();
            if (ok) dx_from_small(px, s->w, s->h, s->bpp, pal, g_thK[slot], g_thDxtTmp);
            else memset(g_thDxtTmp, 0, (W / 4) * (H / 4) * 8);
            g_tlTWork += tl_us(t0);
            blocks = g_thDxtTmp; g_thOrig++;
        }
        t0 = tl_now();
        if (!tdx_write(slot, blocks, W, H) && g_thDxtWriteErr++ < 10) LOG("hd textures: slot %02X: the compressed texture could not be written\r\n", slot);
        g_tlTWrite += tl_us(t0);
        frame[0] = (DWORD)th_skip;               /* the renderer cannot convert into DXT1: never forward */
        return;
    }
    if (hd && th_class_on(h)) {
        unsigned kf = th_file_scale(tl_pack_side(h, s->bpp == 1 ? 1 : 2), s->w, s->h);
        if (kf) {
            unsigned t0, sw = s->w * kf, sh = s->h * kf;
            i = th_pool_find(h);
            if (i >= 0) { g_thHits++; g_thHD++; frame[4] = (DWORD)(g_thPool + (unsigned)i * g_thBlkSize); return; }
            i = th_pool_take(h);
            t0 = tl_now();
            if (i >= 0 && sw == W && th_read(h, s->bpp, g_thPool + (unsigned)i * g_thBlkSize, n)) {   /* the slot's size: as read */
                g_tlTRead += tl_us(t0);
                g_thBlk[i].full = 1; g_thReads++; g_thHD++;
                frame[4] = (DWORD)(g_thPool + (unsigned)i * g_thBlkSize);
                return;
            }
            if (i >= 0 && sw != W && th_read(h, s->bpp, g_thUp, sw * sh * s->bpp)) {               /* another size: resampled */
                g_tlTRead += tl_us(t0); t0 = tl_now();
                th_resample_raw(g_thUp, s->bpp, sw, sh, g_thPool + (unsigned)i * g_thBlkSize, W, H);
                g_tlTWork += tl_us(t0);
                g_thBlk[i].full = 1; g_thReads++; g_thHD++;
                frame[4] = (DWORD)(g_thPool + (unsigned)i * g_thBlkSize);
                return;
            }
            g_thErr++;
        } else g_thAsIs++;
    } else if (hd) g_thOff++;
    {   unsigned t0 = tl_now();
        if (ok) th_upscale(px, s->w, s->h, s->bpp, g_thK[slot], g_thUp);
        else memset(g_thUp, 0, n);
        g_tlTWork += tl_us(t0);
    }
    frame[4] = (DWORD)g_thUp;
    g_thOrig++;
}

static void th_report(void) {
    if (!g_thActive || !g_cfgLog) return;
    LOG("hd textures: %u HD (%u from the pool, %u from the disk cache, %u %s), %u original (%u not in the pack, %u class switched off, %u file errors); %d slots enlarged; disk cache: %u written\r\n",
        g_thHD, g_thHits, g_thDisk, g_thReads, g_cfgThCompress ? "read and compressed" : "read", g_thOrig, g_thAsIs, g_thOff, g_thErr, g_thEnlarged, g_thDiskW);
}

static void th_unload(void) {
    if (g_thPool) { VirtualFree(g_thPool, 0, 0x8000 /*MEM_RELEASE*/); g_thPool = 0; }
    if (g_thUp && g_thUp != g_thUp0) VirtualFree(g_thUp, 0, 0x8000);
    if (g_thDxtTmp && g_thDxtTmp != g_thDxtTmp0) VirtualFree(g_thDxtTmp, 0, 0x8000);
    g_thUp = g_thUp0; g_thDxtTmp = g_thDxtTmp0;
    g_thActive = 0; g_thBlkN = 0;
}
#endif
