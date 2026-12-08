/* [Fixes] PathfindingFix (experimental, on by default since 2026-12-08 (user); 2026-12-03; [Debug] until 2026-12-05, no longer read there since 2026-12-07): undo GOG's pathfinding
 * hooks in ai.dll.
 *
 * GOG's patch.dll (shipped with the GOG and Steam versions; the exe imports it, so it loads before
 * the game starts) writes six 5-byte jumps into ai.dll in its DllMain, unless %APPDATA%\GOG\
 * SoulBringer\Config.ini [Misc] SkipAiFix >= 2 (patch.dll 0x10001200, written by 0x10005BD0).
 * Their node check calls a pointer valid only when it lies above the stack: a memory-layout guess
 * that changes paths. It is what sends Allis (the ferryman at the start) around his shack instead
 * of down the road; the retail exe that UCyborg's patch ships never loads patch.dll, which is why
 * his set looks "fixed" (DEVLOG 2026-12-03). With SkipAiFix=2 under DXWrapper the user saw the right
 * path and no ai.dll crash (session 27020; under DDrawCompat it crashed in Madrigal: KNOWN_CRASHES #1).
 *
 * This puts ai.dll's own five bytes back at each site, so no player needs to edit GOG's Config.ini.
 * All six sites are checked first: each must hold either GOG's jump to its known handler in
 * patch.dll or ai.dll's original bytes (Steam/GOG ai.dll, SHA-256 39ca26b8...), and a few bytes
 * after it must be ai.dll's; otherwise nothing is changed. GOG's crash catcher (SkipAiFix2) is not
 * touched. On FreeLibrary GOG's jumps are put back (the renderer is loaded twice; the next load
 * removes them again).
 *
 * The plain-C part (af_*) is tested by tests/ai/test_ai_fix.c. */

#define AF_SITES 6
/* ai.dll offsets of GOG's hooks, the patch.dll offsets of their handlers, ai.dll's original bytes
   (5 replaced + the tail checked after them: 1 byte at the first site, whose next bytes are the
   second site) */
static const unsigned af_rva[AF_SITES]     = { 0x32B09, 0x32B0F, 0x33332, 0x37F80, 0x173D7, 0x3292C };
static const unsigned af_handler[AF_SITES] = { 0x1070,  0x10A0,  0x10C0,  0x10F0,  0x1110,  0x1130  };
static const unsigned char af_orig[AF_SITES][8] = {
    { 0x8B, 0x3C, 0x90, 0x8B, 0x2C, 0x98 },
    { 0x83, 0xF9, 0xFF, 0x74, 0x40, 0x8B, 0x04, 0x88 },
    { 0x8B, 0x9E, 0x88, 0x00, 0x00, 0x00, 0x8B, 0x34 },
    { 0x8B, 0x44, 0x24, 0x04, 0x83, 0xEC, 0x08, 0x53 },
    { 0x8D, 0x14, 0xED, 0x00, 0x00, 0x00, 0x00, 0x2B },
    { 0xC7, 0x02, 0x02, 0x00, 0x00, 0x00, 0xC7, 0x05 },
};
static const int af_tail[AF_SITES] = { 1, 3, 3, 3, 3, 3 };

/* One site: mem = its bytes (5 + tail) in ai.dll at address site; patch = patch.dll's base.
   1 = GOG's jump to its handler, 0 = ai.dll's original bytes, -1 = anything else (leave it). */
static int af_site_state(const unsigned char* mem, unsigned site, unsigned patch, int i) {
    int k;
    for (k = 0; k < af_tail[i]; k++) if (mem[5 + k] != af_orig[i][5 + k]) return -1;
    for (k = 0; k < 5 && mem[k] == af_orig[i][k]; k++) {}
    if (k == 5) return 0;
    if (mem[0] == 0xE9 && patch) {
        unsigned rel = mem[1] | (unsigned)mem[2] << 8 | (unsigned)mem[3] << 16 | (unsigned)mem[4] << 24;
        if (site + 5 + rel == patch + af_handler[i]) return 1;
    }
    return -1;
}

/* All sites: states into st[]; 1 when every site is known (hooked or original), else 0. */
static int af_plan(const unsigned char* const mem[AF_SITES], unsigned ai, unsigned patch, int st[AF_SITES]) {
    int i, ok = 1;
    for (i = 0; i < AF_SITES; i++) {
        st[i] = af_site_state(mem[i], ai + af_rva[i], patch, i);
        if (st[i] < 0) ok = 0;
    }
    return ok;
}

#ifndef AF_TEST
static int g_cfgPathFix;                      /* [Fixes] PathfindingFix */
static unsigned char g_afGog[AF_SITES][5];    /* GOG's jumps we replaced (put back on FreeLibrary) */
static unsigned char* g_afAt[AF_SITES];
static int g_afN;

static void af_write(unsigned char* p, const unsigned char* b) {
    DWORD old; int k;
    if (!VirtualProtect(p, 5, 0x40, &old)) return;
    for (k = 0; k < 5; k++) p[k] = b[k];
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
}

static void af_apply(void) {
    unsigned char* ai = (unsigned char*)GetModuleHandleA("ai.dll");
    unsigned char* pd = (unsigned char*)GetModuleHandleA("patch.dll");
    const unsigned char* mem[AF_SITES]; int st[AF_SITES], i, k, n = 0;
    if (!g_cfgPathFix) return;
    if (!ai) { LOG("pathfinding fix: ai.dll is not loaded - nothing done\r\n"); return; }
    for (i = 0; i < AF_SITES; i++) {
        mem[i] = ai + af_rva[i];
        if (!readable((void*)mem[i], 8)) { LOG("pathfinding fix: ai.dll+%X not readable - not this ai.dll? nothing done\r\n", af_rva[i]); return; }
    }
    if (!af_plan(mem, (unsigned)ai, (unsigned)pd, st)) {
        for (i = 0; i < AF_SITES; i++) if (st[i] < 0)
            LOG("pathfinding fix: ai.dll+%X holds %02X %02X %02X %02X %02X: neither ai.dll's own bytes nor GOG's hook - nothing done\r\n",
                af_rva[i], mem[i][0], mem[i][1], mem[i][2], mem[i][3], mem[i][4]);
        return;
    }
    for (i = 0; i < AF_SITES; i++) if (st[i] == 1) {
        unsigned char* p = ai + af_rva[i];
        for (k = 0; k < 5; k++) g_afGog[n][k] = p[k];
        g_afAt[n++] = p;
        af_write(p, af_orig[i]);
    }
    g_afN = n;
    if (n) LOG("pathfinding fix: GOG's patch.dll pathfinding hooks removed from ai.dll (%d of %d sites; experimental, [Fixes] PathfindingFix)\r\n", n, AF_SITES);
    else LOG("pathfinding fix: ai.dll has no GOG hooks (Config.ini SkipAiFix=2, or no patch.dll) - nothing to do\r\n");
}

static void af_restore(void) {
    int i;
    for (i = 0; i < g_afN; i++) af_write(g_afAt[i], g_afGog[i]);
    g_afN = 0;
}
#endif
