/* texture_log.inc - HD textures, phase 0: the measuring build (docs/TEXTURE_LOADER_PLAN.md
 * section 6) and the texture dump (docs/OWN_TEXTURE_PACK_PLAN.md phase 2).
 *
 * Log and files only: nothing the game draws is changed.
 *
 *   [Debug] TextureLog=1   (with Log=1) per texture upload: the FNV-1a 64 hash of the pixels
 *                          the game hands to OverWriteTexture (the name the Nexus Mods pack
 *                          uses: hd\<hash>.raw, hd_b16\<hash>.raw), whether the pack in the
 *                          game folder has it, how often the same picture comes back; how
 *                          each texture is drawn (flat 2D UI, UI 3D model, world: from the
 *                          rhw of the slot's draws), for the Interface / World switches;
 *                          memory (free address space, largest free block) every 60 s, after
 *                          each burst of uploads and around the game's texture creation; the
 *                          Direct3D 7 device's texture size limits.
 *   [Debug] TextureDump=1  every distinct texture once, as uploaded:
 *                          SoulbringerModern\texture_dump\<hash>.raw, with index.txt (one
 *                          line per texture) and the palettes (palette_<id>.raw). Game art:
 *                          stays on the player's PC, never committed.
 *
 * Never touched: the font pages 0x4E-0x51 (HD fonts) and slot 0xF0 (the EAX message).
 *
 * The first part (tl_*) is plain C, shared with tests/textures/test_texture_log.c (TL_TEST).
 */

typedef unsigned long long tl_u64;

/* ---------------------------------------------------------------- plain C */

/* FNV-1a 64, byte by byte: the name of a texture (as the Nexus mod hashes its uploads) */
static tl_u64 tl_fnv64(const unsigned char* p, unsigned n) {
    tl_u64 h = 0xcbf29ce484222325ull;
    while (n--) { h ^= *p++; h *= 0x100000001b3ull; }
    return h;
}

/* 16 lower-case hex digits and a 0 */
static void tl_hex(tl_u64 h, char* out) {
    static const char d[] = "0123456789abcdef";
    int i;
    for (i = 15; i >= 0; i--) { out[i] = d[(unsigned)h & 15]; h >>= 4; }
    out[16] = 0;
}

/* "<16 hex digits>.raw" (any case) -> 1 and the hash; anything else 0 */
static int tl_parse_name(const char* s, tl_u64* out) {
    tl_u64 h = 0; int i;
    for (i = 0; i < 16; i++) {
        char c = s[i];
        int v = c >= '0' && c <= '9' ? c - '0' : (c | 0x20) >= 'a' && (c | 0x20) <= 'f' ? (c | 0x20) - 'a' + 10 : -1;
        if (v < 0) return 0;
        h = (h << 4) | (tl_u64)v;
    }
    if (s[16] != '.' || (s[17] | 0x20) != 'r' || (s[18] | 0x20) != 'a' || (s[19] | 0x20) != 'w' || s[20]) return 0;
    *out = h;
    return 1;
}

/* bytes per source pixel for a format code (the renderer's table at orig+0x2060C, indexed by the
   highest set bit + 1); 0 for none */
static int tl_bpp(unsigned code) {
    static const unsigned char t[17] = { 0, 1, 2, 2, 2, 2, 3, 4, 4, 1, 1, 2, 1, 2, 2, 3, 2 };
    int b = 0;
    while (code) { b++; code >>= 1; }
    return b < 17 ? t[b] : 0;
}

/* the pack index: every hd\ and hd_b16\ file name, sorted, with the folder it is in and its side
   (2026-12-03: 1024, 2048 or 4096: the Nexus pack's 4096 update keeps the format, only larger) */
#define TL_PACK_MAX 16384
static tl_u64         g_tlPack[TL_PACK_MAX];
static unsigned char  g_tlPackKind[TL_PACK_MAX];     /* 1 hd\ (8-bit), 2 hd_b16\ (16-bit) */
static unsigned short g_tlPackSide[TL_PACK_MAX];     /* the file is side x side pixels */
static int            g_tlPackN;
static unsigned       g_tlPackMaxSide, g_tlPackMaxBytes;   /* the largest file: side, bytes */
static int tl_pack_add(tl_u64 h, int kind, unsigned side) {
    unsigned bytes = side * side * (unsigned)kind;
    if (g_tlPackN >= TL_PACK_MAX) return 0;
    g_tlPack[g_tlPackN] = h; g_tlPackKind[g_tlPackN] = (unsigned char)kind; g_tlPackSide[g_tlPackN++] = (unsigned short)side;
    if (side > g_tlPackMaxSide) g_tlPackMaxSide = side;
    if (bytes > g_tlPackMaxBytes) g_tlPackMaxBytes = bytes;
    return 1;
}
/* the side of a pack file from its size (kind = bytes per pixel): 1024, 2048, 4096, or 0 */
static unsigned tl_pack_side_of(unsigned bytes, int kind) {
    unsigned s;
    for (s = 1024; s <= 4096; s *= 2) if (bytes == s * s * (unsigned)kind) return s;
    return 0;
}
static void tl_pack_sort(void) {                     /* shell sort: ~3,000 names at start-up */
    int gap, i, j;
    for (gap = g_tlPackN / 2; gap > 0; gap /= 2)
        for (i = gap; i < g_tlPackN; i++) {
            tl_u64 h = g_tlPack[i]; unsigned char k = g_tlPackKind[i]; unsigned short sd = g_tlPackSide[i];
            for (j = i; j >= gap && g_tlPack[j - gap] > h; j -= gap) { g_tlPack[j] = g_tlPack[j - gap]; g_tlPackKind[j] = g_tlPackKind[j - gap]; g_tlPackSide[j] = g_tlPackSide[j - gap]; }
            g_tlPack[j] = h; g_tlPackKind[j] = k; g_tlPackSide[j] = sd;
        }
}
/* the folders that have this hash: bit 1 hd\, bit 2 hd_b16\ */
static int tl_pack_find(tl_u64 h) {
    int lo = 0, hi = g_tlPackN - 1, r = 0, m;
    while (lo <= hi) {
        m = (lo + hi) / 2;
        if (g_tlPack[m] < h) lo = m + 1; else if (g_tlPack[m] > h) hi = m - 1; else break;
    }
    if (lo > hi) return 0;
    for (lo = m; lo > 0 && g_tlPack[lo - 1] == h; lo--) ;
    for (; lo < g_tlPackN && g_tlPack[lo] == h; lo++) r |= g_tlPackKind[lo];
    return r;
}
/* the side of this hash's file in the folder kind (1 hd\, 2 hd_b16\), 0 if none */
static unsigned tl_pack_side(tl_u64 h, int kind) {
    int lo = 0, hi = g_tlPackN - 1, m = 0;
    while (lo <= hi) {
        m = (lo + hi) / 2;
        if (g_tlPack[m] < h) lo = m + 1; else if (g_tlPack[m] > h) hi = m - 1; else break;
    }
    if (lo > hi) return 0;
    for (lo = m; lo > 0 && g_tlPack[lo - 1] == h; lo--) ;
    for (; lo < g_tlPackN && g_tlPack[lo] == h; lo++) if (g_tlPackKind[lo] == kind) return g_tlPackSide[lo];
    return 0;
}

/* every distinct texture seen this session: open addressing on the hash */
#define TL_SEEN 8192
typedef struct {
    tl_u64 h;
    unsigned uploads;        /* times uploaded (1 = once) */
    unsigned short slot;     /* slot of the first upload */
    unsigned char bpp, pack; /* bytes per pixel; folders of the pack that have it (bits as tl_pack_find) */
    unsigned char cls, logged; /* drawn as: 1 flat 2D UI, 2 UI 3D model, 4 world; classes already logged */
    unsigned short w, h2;
} TlSeen;
static TlSeen g_tlSeen[TL_SEEN];
static int    g_tlSeenN, g_tlSeenFull;
/* index of h (added if new: *isNew = 1), or -1 when the table is full */
static int tl_seen(tl_u64 h, int* isNew) {
    unsigned i = (unsigned)(h ^ (h >> 32)) & (TL_SEEN - 1);
    *isNew = 0;
    while (g_tlSeen[i].uploads) {
        if (g_tlSeen[i].h == h) return (int)i;
        i = (i + 1) & (TL_SEEN - 1);
    }
    if (g_tlSeenN >= TL_SEEN * 7 / 8) { g_tlSeenFull = 1; return -1; }
    g_tlSeen[i].h = h; g_tlSeenN++; *isNew = 1;
    return (int)i;
}

/* how a draw sees its texture, from the first vertex's rhw (RENDERER_API "Drawing model"):
   flat 2D UI rhw ~1, UI 3D models (inventory items, HUD icons) ~0.333, the world < 0.1 */
static int tl_rhw_class(float rhw) {
    if (!(rhw == rhw)) return 0;
    if (rhw >= 0.9f) return 1;
    if (rhw >= 0.1f) return 2;
    return 4;
}
static const char* tl_class_name(int c) {
    static const char* n[8] = { "unseen", "flat", "ui3d", "flat+ui3d", "world", "flat+world", "ui3d+world", "flat+ui3d+world" };
    return n[c & 7];
}

/* the address-space walk, summed (VirtualQuery regions) */
typedef struct { unsigned freeT, freeMax, commit, reserve, priv, mapped, image; } TlMem;
static void tl_mem_add(TlMem* m, unsigned state, unsigned type, unsigned size) {
    if (state == 0x10000) { m->freeT += size; if (size > m->freeMax) m->freeMax = size; }   /* MEM_FREE */
    else if (state == 0x2000) m->reserve += size;                                            /* MEM_RESERVE */
    else if (state == 0x1000) {                                                              /* MEM_COMMIT */
        m->commit += size;
        if (type == 0x20000) m->priv += size; else if (type == 0x40000) m->mapped += size; else if (type == 0x1000000) m->image += size;
    }
}

/* a candidate slot of the game: an ordinary 8-bit or 16-bit texture up to 256, not ours */
static int tl_candidate(unsigned slot, unsigned w, unsigned h, unsigned srcCode) {
    if ((slot >= 0x4E && slot <= 0x51) || slot == 0xF0) return 0;
    if (!w || !h || w > 256 || h > 256) return 0;
    return srcCode == 1 || srcCode == 4;
}

#ifndef TL_TEST
/* ---------------------------------------------------------------- the DLL part */

__declspec(dllimport) HANDLE WINAPI FindFirstFileA(const char*, void*);
__declspec(dllimport) BOOL   WINAPI FindNextFileA(HANDLE, void*);
__declspec(dllimport) BOOL   WINAPI FindClose(HANDLE);
__declspec(dllimport) BOOL   WINAPI CreateDirectoryA(const char*, void*);
__declspec(dllimport) DWORD  WINAPI VirtualQuery(const void*, void*, DWORD);

#define TL_SLOTS 1024
typedef struct {
    unsigned short w, h;
    unsigned char bpp, srcCode, surfCode, cand;  /* cand: an ordinary slot we follow */
    unsigned flags30, pal;                       /* desc+0x30, desc+0x34 (palette of 8-bit sources) */
    int cur;                                     /* g_tlSeen index of the picture it holds, -1 none */
    unsigned uploads, secStart, secCount, maxPerSec;
    unsigned char fast;
} TlSlot;
static TlSlot   g_tlSlot[TL_SLOTS];
static int      g_tlPackLoaded,   /* g_tlOn: declared in soulbringer_modern.c (process_pending) */ g_tlCreating, g_tlAfterCreate, g_tlCaps, g_tlCreatedLate;
static unsigned g_tlUploads, g_tlNew, g_tlHashed, g_tlInPack, g_tlRepeats, g_tlOther, g_tlLines, g_tlStart;
static unsigned g_tlMemLast, g_tlBurst, g_tlBurstLast, g_tlCreates;
static HANDLE   g_tlIndex = (HANDLE)-1;
static char     g_tlDumpDir[700];
static unsigned g_tlPal[64]; static int g_tlPalN;     /* palettes dumped (FNV-32 of the 768 bytes) */
static DWORD    g_tlMbi[8];                            /* MEMORY_BASIC_INFORMATION, 28 bytes */

/* upload timing (microseconds): ours (hash, HD file read, enlarge or compress, surface write) and
   the renderer's (from the end of our hook for an OverWriteTexture to the next renderer call) */
__declspec(dllimport) BOOL WINAPI QueryPerformanceCounter(void*);
__declspec(dllimport) BOOL WINAPI QueryPerformanceFrequency(void*);
static unsigned g_tlQpDiv;                             /* counter ticks per microsecond (at least 1) */
static unsigned g_tlTHash, g_tlTRead, g_tlTWork, g_tlTWrite, g_tlTRend, g_tlNTimed, g_tlPendQ;
static unsigned g_tlLast[7];                           /* the same at the last report, for the burst's own numbers */
static unsigned tl_now(void) {                         /* the counter's low 32 bits (differences stay right across a wrap) */
    unsigned q[2] = { 0, 0 };
    if (!g_tlQpDiv) {
        unsigned f[2] = { 0, 0 };
        QueryPerformanceFrequency(f);
        g_tlQpDiv = f[1] ? 0xFFFFFFFFu / 1000000u : f[0] / 1000000u;
        if (!g_tlQpDiv) g_tlQpDiv = 1;
    }
    QueryPerformanceCounter(q);
    return q[0];
}
static unsigned tl_us(unsigned since) { return (tl_now() - since) / g_tlQpDiv; }
static char     g_tlPackDir[600];                      /* where hd\ and hd_b16\ are looked for (texture_hd.inc th_config) */

static void tl_mem_walk(TlMem* m) {
    DWORD a = 0x10000;
    memset(m, 0, sizeof *m);
    while (a < 0xFFFF0000u && VirtualQuery((const void*)a, g_tlMbi, 28) == 28) {
        DWORD base = g_tlMbi[0], size = g_tlMbi[3];
        if (!size || base + size <= a) break;
        tl_mem_add(m, g_tlMbi[4], g_tlMbi[6], size);
        a = base + size;
    }
}
static __attribute__((noinline)) void tl_mem(const char* why) {
    TlMem m;
    tl_mem_walk(&m);
    LOG("memory: %s: free %u MB (largest block %u MB), committed %u MB (private %u, mapped %u, image %u), reserved %u MB; textures: %u uploads, %d distinct\r\n",
        why, m.freeT >> 20, m.freeMax >> 20, m.commit >> 20, m.priv >> 20, m.mapped >> 20, m.image >> 20, m.reserve >> 20, g_tlUploads, g_tlSeenN);
    flush();
}

/* the pack in the game folder: hd\ and hd_b16\ file names into the sorted index */
static void tl_pack_folder(const char* sub, int kind, int* bad) {
    static unsigned char fd[320];                    /* WIN32_FIND_DATAA: size low at +32, name at +44 */
    char pat[720]; HANDLE f; tl_u64 h;
    wsprintfA(pat, "%s%s\\*.raw", g_tlPackDir[0] ? g_tlPackDir : g_dir, sub);
    f = FindFirstFileA(pat, fd);
    if (f == (HANDLE)-1) return;
    do {
        unsigned side = *(const DWORD*)(fd + 28) ? 0 : tl_pack_side_of(*(const DWORD*)(fd + 32), kind);
        if (!tl_parse_name((const char*)fd + 44, &h) || !side) { (*bad)++; continue; }
        if (!tl_pack_add(h, kind, side)) break;
    } while (FindNextFileA(f, fd));
    FindClose(f);
}
/* Where the HD pack is (user, 2026-12-01): by default the HDTextures folder in the game folder, holding
   the pack in its own layout (HDTextures\hd\, HDTextures\hd_b16\, the Nexus Mods pack's format);
   [Debug] TexturePackDir overrides it (th_config). */
#define TL_PACK_FOLDER "HDTextures"
static void tl_find_pack(void) { wsprintfA(g_tlPackDir, "%s" TL_PACK_FOLDER "\\", g_dir); }
static void tl_pack_load(void) {
    int bad = 0, n8, n16;
    g_tlPackLoaded = 1;
    if (!g_tlPackDir[0]) tl_find_pack();
    tl_pack_folder("hd", 1, &bad);
    n8 = g_tlPackN;
    tl_pack_folder("hd_b16", 2, &bad);
    n16 = g_tlPackN - n8;
    tl_pack_sort();
    if (g_tlPackN) LOG("textures: HD pack in %s: hd\\ %d, hd_b16\\ %d files, largest %u x %u%s%s\r\n", g_tlPackDir[0] ? g_tlPackDir : g_dir, n8, n16, g_tlPackMaxSide, g_tlPackMaxSide,
                       bad ? " (some names or sizes not as expected, skipped)" : "", g_tlPackN >= TL_PACK_MAX ? " (index full)" : "");
    else LOG("textures: no HD pack (hd\\, hd_b16\\) in %s (a pack's hd and hd_b16 folders go into the game folder's " TL_PACK_FOLDER " folder)\r\n", g_tlPackDir[0] ? g_tlPackDir : g_dir);
}

/* the Direct3D 7 device's texture limits (device at orig+0x21FC8, GetCaps = vtable +0x0C) */
static unsigned char g_tlDesc[1024];
static __attribute__((noinline)) void tl_caps(void) {
    const unsigned char* o = (const unsigned char*)g_orig;
    void* dev = readable(o + 0x21FC8, 4) ? *(void* const*)(o + 0x21FC8) : 0;
    typedef long (WINAPI *caps_t)(void*, void*);
    long hr;
    g_tlCaps = 1;
    if (!dev || !readable(dev, 4) || !readable(*(void* const*)dev, 0x10)) { LOG("textures: Direct3D device not found - texture limits unknown\r\n"); return; }
    memset(g_tlDesc, 0, sizeof g_tlDesc);
    hr = ((caps_t)(((void* const*)*(void* const*)dev)[3]))(dev, g_tlDesc);
    /* D3DDEVICEDESC7: dpcTriCaps.dwTextureCaps at +92, dwMin/MaxTextureWidth/Height at +124..+136, MaxTextureAspectRatio +144 */
    LOG("textures: Direct3D 7 device (GetCaps %08X): texture size %u x %u .. %u x %u, aspect ratio up to %u, texture caps %08X (power of two only %s, square only %s)\r\n",
        (DWORD)hr, *(DWORD*)(g_tlDesc + 124), *(DWORD*)(g_tlDesc + 128), *(DWORD*)(g_tlDesc + 132), *(DWORD*)(g_tlDesc + 136),
        *(DWORD*)(g_tlDesc + 144), *(DWORD*)(g_tlDesc + 92), (*(DWORD*)(g_tlDesc + 92) & 2) ? "yes" : "no", (*(DWORD*)(g_tlDesc + 92) & 0x20) ? "yes" : "no");
}

static unsigned tl_fnv32(const unsigned char* p, unsigned n) {
    unsigned h = 0x811C9DC5u;
    while (n--) { h ^= *p++; h *= 0x01000193u; }
    return h;
}
/* write a file once (CREATE_NEW: a file from an earlier session is kept); 1 if written now */
static int tl_write_new(const char* path, const void* p, unsigned n) {
    HANDLE f = CreateFileA(path, 0x40000000 /*GENERIC_WRITE*/, 0, 0, 1 /*CREATE_NEW*/, 0x80, 0);
    DWORD w = 0;
    if (f == (HANDLE)-1) return 0;
    WriteFile(f, p, n, &w, 0);
    CloseHandle(f);
    return w == n;
}
/* the palette an 8-bit texture is shown with: dumped once per distinct palette, its id returned */
static unsigned tl_palette(DWORD pal) {
    unsigned id; int i; char path[760];
    if (!pal || !readable((const void*)pal, 768)) return 0;
    id = tl_fnv32((const unsigned char*)pal, 768);
    for (i = 0; i < g_tlPalN; i++) if (g_tlPal[i] == id) return id;
    if (g_tlPalN < 64) g_tlPal[g_tlPalN++] = id;
    if (g_cfgTexDump && g_tlDumpDir[0]) { wsprintfA(path, "%spalette_%08x.raw", g_tlDumpDir, id); tl_write_new(path, (const void*)pal, 768); }
    return id;
}
static void tl_dump_open(void) {
    char p[720]; HANDLE f;
    wsprintfA(p, "%sSoulbringerModern", g_dir); CreateDirectoryA(p, 0);
    wsprintfA(g_tlDumpDir, "%sSoulbringerModern\\texture_dump\\", g_dir);
    wsprintfA(p, "%sSoulbringerModern\\texture_dump", g_dir); CreateDirectoryA(p, 0);
    wsprintfA(p, "%sindex.txt", g_tlDumpDir);
    f = CreateFileA(p, 0x4 /*FILE_APPEND_DATA*/, 3, 0, 4 /*OPEN_ALWAYS*/, 0x80, 0);
    g_tlIndex = f;
    if (f == (HANDLE)-1) { LOG("texture dump: %s cannot be written - no dump\r\n", p); g_tlDumpDir[0] = 0; return; }
    if (SetFilePointer(f, 0, 0, 2 /*FILE_END*/) == 0) {
        static const char head[] = "# Soulbringer Modern texture dump: one line per texture, the first time it was uploaded.\r\n"
                                   "# hash bytes-per-pixel width height slot palette(8-bit) seconds-into-session screen pack\r\n";
        DWORD w; WriteFile(f, head, sizeof head - 1, &w, 0);
    }
    LOG("texture dump: on, into %s\r\n", g_tlDumpDir);
}
static void tl_dump(const char* hex, const TlSlot* s, unsigned slot, const unsigned char* px, unsigned n, unsigned pal, int pack) {
    char path[760], line[200]; DWORD w; int len;
    if (!g_tlDumpDir[0]) return;
    wsprintfA(path, "%s%s.raw", g_tlDumpDir, hex);
    if (!tl_write_new(path, px, n)) return;          /* already dumped by an earlier session */
    len = wsprintfA(line, "%s %u %u %u %02X %08x %u %s %s\r\n", hex, s->bpp, s->w, s->h, slot, pal, (GetTickCount() - g_tlStart) / 1000,
                    g_prevMode == 1 ? "menu" : g_prevMode == 0 ? "game" : "-", pack == 1 ? "hd" : pack == 2 ? "hd_b16" : pack ? "hd+hd_b16" : "-");
    if (g_tlIndex != (HANDLE)-1) { WriteFile(g_tlIndex, line, (DWORD)len, &w, 0); FlushFileBuffers(g_tlIndex); }
}

#include "texture_hd.inc"     /* the HD loader (phase 1): th_* */
#include "texture_dxt.inc"    /* the compressed-texture (DXT1) feasibility test: dx_*, td_* */

/* an upload of a followed slot: ok = its pixels are readable, h = their FNV-1a 64 */
static void tl_upload(unsigned slot, const unsigned char* px, int ok, tl_u64 h) {
    TlSlot* s = &g_tlSlot[slot];
    unsigned n = (unsigned)s->w * s->h * s->bpp, now = GetTickCount();
    int isNew, i, pack; char hex[17];
    g_tlUploads++; s->uploads++;
    g_tlBurst++; g_tlBurstLast = now;
    if (now - s->secStart >= 1000) { s->secStart = now; s->secCount = 0; }
    if (++s->secCount > s->maxPerSec) s->maxPerSec = s->secCount;
    if (s->secCount > 5 && !s->fast) { s->fast = 1; LOG("texture: slot %02X uploaded %u times within a second (animated?)\r\n", slot, s->secCount); }
    if (!ok) { s->cur = -1; LOG("texture: slot %02X upload not readable (%u bytes)\r\n", slot, n); return; }
    g_tlHashed++;
    tl_hex(h, hex);
    i = tl_seen(h, &isNew);
    s->cur = i;
    if (i < 0) { if (g_tlSeenFull == 1) { g_tlSeenFull = 2; LOG("texture: %d distinct textures, table full - no more counted\r\n", g_tlSeenN); } return; }
    if (!isNew) { g_tlSeen[i].uploads++; g_tlRepeats++; return; }
    pack = tl_pack_find(h);
    g_tlSeen[i].uploads = 1; g_tlSeen[i].slot = (unsigned short)slot; g_tlSeen[i].bpp = s->bpp; g_tlSeen[i].pack = (unsigned char)pack;
    g_tlSeen[i].w = s->w; g_tlSeen[i].h2 = s->h;
    g_tlNew++; if (pack) g_tlInPack++;
    {
        unsigned pal = s->bpp == 1 ? tl_palette(s->pal) : 0;
        if (g_cfgTexLog && g_cfgLog && g_tlLines < 20000) {
            g_tlLines++;
            LOG("texture: new %s slot %02X %u-bit %ux%u%s pack %s (%s, t=%us)\r\n", hex, slot, s->bpp * 8, s->w, s->h,
                s->bpp == 1 ? (pal ? "" : " (palette unknown)") : "", pack == 1 ? "hd" : pack == 2 ? "hd_b16" : pack ? "hd+hd_b16" : "-",
                g_prevMode == 1 ? "menu" : g_prevMode == 0 ? "game" : "-", (now - g_tlStart) / 1000);
        }
        if (g_cfgTexDump) tl_dump(hex, s, slot, px, n, pal, pack);
    }
}

/* class lines for the textures whose drawn class grew since the last report */
static void tl_classes(void) {
    int i, n = 0;
    char hex[17];
    if (!g_cfgTexLog || !g_cfgLog) return;
    for (i = 0; i < TL_SEEN; i++) {
        TlSeen* e = &g_tlSeen[i];
        if (!e->uploads || e->cls == e->logged) continue;
        tl_hex(e->h, hex);
        LOG("texture class: %s %s (slot %02X, %u uploads)\r\n", hex, tl_class_name(e->cls), e->slot, e->uploads);
        e->logged = e->cls;
        if (++n % 64 == 0) flush();
    }
}
static void tl_report(const char* why) {
    int fast = 0, i; unsigned mx = 0;
    for (i = 0; i < TL_SLOTS; i++) { if (g_tlSlot[i].fast) fast++; if (g_tlSlot[i].maxPerSec > mx) mx = g_tlSlot[i].maxPerSec; }
    if (g_cfgTexLog && g_cfgLog)
        LOG("textures: %s: %u uploads (%u hashed), %u distinct, %u repeats, %u in the pack, %u not; %u of other formats; slots created after start-up %d; fast slots %d (most uploads of one slot in a second: %u)\r\n",
            why, g_tlUploads, g_tlHashed, g_tlNew, g_tlRepeats, g_tlInPack, g_tlNew - g_tlInPack, g_tlOther, g_tlCreatedLate, fast, mx);
    th_report();
    if (g_cfgLog && g_tlNTimed > g_tlLast[0]) {
        unsigned now[7] = { g_tlNTimed, g_tlTHash, g_tlTRead, g_tlTWork, g_tlTWrite, g_tlTRend, 0 }, d[6], k, all;
        for (k = 0; k < 6; k++) d[k] = now[k] - g_tlLast[k];
        all = d[1] + d[2] + d[3] + d[4] + d[5];
        LOG("upload time: %s: %u uploads in %u ms (%u us each): hash %u ms, HD file read %u ms, enlarge/compress %u ms, our surface writes %u ms, renderer %u ms; session %u uploads, %u ms\r\n",
            why, d[0], all / 1000, all / d[0], d[1] / 1000, d[2] / 1000, d[3] / 1000, d[4] / 1000, d[5] / 1000,
            now[0], (now[1] + now[2] + now[3] + now[4] + now[5]) / 1000);
        for (k = 0; k < 6; k++) g_tlLast[k] = now[k];
    }
    tl_classes();
    tl_mem(why);
}

/* every renderer call (main thread), before it is forwarded; frame as in hook_pre */
static void tl_hook(int idx, DWORD* frame) {
    const DWORD* a = frame + 2;
    if (!g_tlOn) return;
    if (!g_tlStart) { g_tlStart = GetTickCount(); g_tlMemLast = g_tlStart; if (!g_tlStart) g_tlStart = 1; }
    if (g_tlPendQ) { g_tlTRend += tl_us(g_tlPendQ); g_tlPendQ = 0; }   /* the renderer's OverWriteTexture just returned */
    td_hook(idx, a, frame[1]);                   /* [Debug] TextureDxtTest (frame[1] = the caller) */
    if (g_tlAfterCreate) {                       /* the first call after the game's texture creation */
        g_tlAfterCreate = 0;
        tl_mem("after EndTextureCreation (surfaces and their video-memory copies made)");
        if (!g_tlCaps) tl_caps();
    }
    if (idx == IDX_BeginTextureCreation) {
        if (!g_tlPackLoaded) { tl_pack_load(); if (g_cfgTexDump && g_tlIndex == (HANDLE)-1) tl_dump_open(); }
        g_tlCreating = 1; g_tlCreates = 0;
        tl_mem("at BeginTextureCreation");
        th_begin();
        return;
    }
    if (idx == IDX_EndTextureCreation) {
        g_tlCreating = 0;
        LOG("textures: %u slots created\r\n", g_tlCreates);
        th_end();
        tl_mem("at EndTextureCreation (surfaces made, video-memory copies not yet)");
        g_tlAfterCreate = 1;
        return;
    }
    if (idx == IDX_DestroyAllTextures) {
        int i;
        LOG("textures: DestroyAllTextures\r\n");
        for (i = 0; i < TL_SLOTS; i++) { g_tlSlot[i].cand = 0; g_tlSlot[i].cur = -1; }
        th_reset();
        return;
    }
    if (idx == IDX_CreateTexture) {
        unsigned slot = a[0];
        const DWORD* d = (const DWORD*)a[1];
        TlSlot* s;
        if (slot >= TL_SLOTS || !readable(d, 0x38)) return;
        s = &g_tlSlot[slot];
        g_tlCreates++;
        if (!g_tlCreating) { g_tlCreatedLate++; LOG("texture: slot %02X created after start-up (%ux%u, codes %X/%X)\r\n", slot, d[1], d[2], d[3], d[4]); }
        s->w = (unsigned short)d[1]; s->h = (unsigned short)d[2]; s->srcCode = (unsigned char)d[3]; s->surfCode = (unsigned char)d[4];
        s->flags30 = d[12]; s->pal = d[13]; s->bpp = (unsigned char)tl_bpp(d[3]); s->cur = -1;
        s->cand = (unsigned char)tl_candidate(slot, d[1], d[2], d[3]);
        if (!s->cand && !((slot >= 0x4E && slot <= 0x51) || slot == 0xF0)) LOG("texture: slot %02X not followed (%ux%u, source code %X)\r\n", slot, d[1], d[2], d[3]);
        th_create(slot, s, frame);       /* HD: a 4x descriptor */
        return;
    }
    if (idx == IDX_OverWriteTexture) {
        unsigned slot = a[0], n;
        const TlSlot* s;
        const unsigned char* px;
        int ok; tl_u64 h = 0;
        if (slot >= TL_SLOTS) return;
        s = &g_tlSlot[slot];
        if (!s->cand) { if (!((slot >= 0x4E && slot <= 0x51) || slot == 0xF0)) g_tlOther++; return; }
        px = (const unsigned char*)a[2]; n = (unsigned)s->w * s->h * s->bpp;
        ok = px && readable(px, n);
        {   unsigned t0 = tl_now();
            if (ok) h = tl_fnv64(px, n);
            g_tlTHash += tl_us(t0); g_tlNTimed++;
        }
        tl_upload(slot, px, ok, h);
        th_upload(slot, s, ok, h, frame);   /* HD: the pack's file, or the original enlarged (or compressed: written by us) */
        if (frame[0] == (DWORD)g_fn[IDX_OverWriteTexture]) g_tlPendQ = tl_now();   /* the renderer's part starts now */
        return;
    }
    if (idx == IDX_AddTriToOrderTable) {
        /* the renderer's depth-sorted list (3D only): AddTriToOrderTable(bucket, material, nTris, ...);
           about 1 in 90 draws in a session (2026-12-01, pid 24740), its vertices are not handed back,
           so its textures count as world */
        TlSlot* s = a[1] < TL_SLOTS ? &g_tlSlot[a[1]] : 0;
        if (s && s->cand && s->cur >= 0) g_tlSeen[s->cur].cls |= 4;
        return;
    }
    if (idx == IDX_EndFrame) {
        unsigned now = GetTickCount();
        if (g_tlBurst >= 10 && now - g_tlBurstLast > 2000) {
            char why[64]; wsprintfA(why, "after %u uploads", g_tlBurst);
            g_tlBurst = 0; tl_report(why);
        } else if (now - g_tlBurstLast > 2000) g_tlBurst = 0;
        if (now - g_tlMemLast >= 60000) { g_tlMemLast = now; tl_report("every 60 s"); }
    }
}

/* a draw with its vertices written (process_pending): note how its slot's picture is drawn */
static void tl_draw(const Pending* p) {
    TlSlot* s;
    if (p->idx != IDX_AddTri && p->idx != IDX_AddTriStrip) return;
    if (p->a1 >= TL_SLOTS) return;
    s = &g_tlSlot[p->a1];
    if (!s->cand || s->cur < 0) return;
    g_tlSeen[s->cur].cls |= (unsigned char)tl_rhw_class(p->v[3]);
}

static void tl_config(const char* ini) {
    g_cfgTexLog = (int)GetPrivateProfileIntA("Debug", "TextureLog", 0, ini);
    g_cfgTexDump = (int)GetPrivateProfileIntA("Debug", "TextureDump", 0, ini);
    th_config(ini, g_cfgStock);
    td_config(ini);
    g_tlOn = g_cfgTexLog || g_cfgTexDump || g_thWanted || g_cfgTexDxtTest;
    { int i; for (i = 0; i < TL_SLOTS; i++) g_tlSlot[i].cur = -1; }
}
static void tl_unload(void) {
    if (!g_tlOn) return;
    tl_report("unload");
    th_unload();
    if (g_tlIndex != (HANDLE)-1) { CloseHandle(g_tlIndex); g_tlIndex = (HANDLE)-1; }
}
#endif
