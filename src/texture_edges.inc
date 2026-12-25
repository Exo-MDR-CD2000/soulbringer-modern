/* [Fixes] TextureEdges (experimental, 2026-12-24; DEVLOG "World texture misalignments"):
   no lines along the edges of pictures that sit at the edge of their texture page.

   The game asks per material whether a texture repeats (wraps) or stops at the page
   edge (clamps). The original renderer turns that bit into Direct3D 7's ADDRESSU /
   ADDRESSV through a two-entry table at D3d7Lib_orig + 0x204A0: { 3 CLAMP, 1 WRAP }
   (read at + 0xCB18 for U and + 0xCB3D for V; their displacements hold the table's
   relocated address). With WRAP, smoothing at a picture's edge blends in the texels
   at the opposite edge of the page: the bridge ropes at the start show the shack
   wall's bottom row as a thin grey line along their top edge.

   No captured draw uses texture coordinates outside 0..1 (450 captures, 354,674
   draws; only two untextured space quads), so the game never needs WRAP: the
   table's WRAP entry becomes CLAMP. One word, no code patched.

   The renderer sends a stage state only when a material's bits differ from the last
   one's, and the world's materials all ask for WRAP: it is sent once at start-up and
   never again (first in-game test, session 5488: the table changed, the picture did
   not). So the device's current ADDRESSU/ADDRESSV of stages 0 and 1 are also set to
   CLAMP, checked at every scene start (a reset device keeps working). Off and at
   unload: the table and the device's values from before are put back. */

#define TE_TABLE 0x204a0   /* RVA of { CLAMP, WRAP } */
static int te_active, te_failed;

static int te_put(DWORD v) {
    DWORD* p = (DWORD*)((DWORD)g_orig + TE_TABLE + 4);
    DWORD old;
    if (!VirtualProtect(p, 4, 0x04 /* PAGE_READWRITE */, &old)) return 0;
    *p = v;
    VirtualProtect(p, 4, old, &old);
    return 1;
}

typedef long (WINAPI *TeGet)(void*, DWORD, DWORD, DWORD*);
typedef long (WINAPI *TeSet)(void*, DWORD, DWORD, DWORD);
static DWORD te_saved[2][2];   /* [stage][U, V] before we clamped; 0 = not read */

/* The renderer's Direct3D 7 device and its Get/SetTextureStageState, or 0. */
static void** te_device(void) {
    void* dev = (void*)fp_gv((DWORD)g_orig + 0x21fc8);
    void** vt;
    if (!readable(dev, 4)) return 0;
    vt = *(void***)dev;
    if (!readable(vt, 0x98) || !vt[36] || !vt[37]) return 0;
    return (void**)dev;
}

/* clamp = 1: stages 0-1 to CLAMP, remembering what was there; 0: put that back. */
static void te_device_modes(int clamp) {
    void** dev = te_device();
    void** vt;
    DWORD st, k, v;
    if (!dev || GetCurrentThreadId() != g_mainThread) return;
    vt = *(void***)dev;
    for (st = 0; st < 2; st++) for (k = 0; k < 2; k++) {
        if (((TeGet)vt[36])(dev, st, 13 + k, &v) < 0) continue;
        if (clamp && v != 3) {
            long hr = ((TeSet)vt[37])(dev, st, 13 + k, 3);
            if (!te_saved[st][k]) te_saved[st][k] = v;
            if (g_cfgLog) LOG("texture edges: stage %u %s was %u, set CLAMP (hr %08X)\r\n", st, k ? "ADDRESSV" : "ADDRESSU", v, (unsigned)hr);
        } else if (!clamp && te_saved[st][k]) {
            if (v == 3) ((TeSet)vt[37])(dev, st, 13 + k, te_saved[st][k]);
            te_saved[st][k] = 0;
        }
    }
}

static void te_stop_ex(int device) {
    DWORD base = (DWORD)g_orig;
    if (!te_active) return;
    te_active = 0;
    if (base && fp_gv(base + TE_TABLE + 4) == 3) te_put(1);
    if (device) te_device_modes(0);
    else memset(te_saved, 0, sizeof te_saved);
    if (g_cfgLog) LOG("texture edges: off (the renderer's wrap entry put back)\r\n");
}

static void te_stop(void) { te_stop_ex(1); }

static void te_scene(void) {
    DWORD base = (DWORD)g_orig;
    if (g_cfgStock || !g_cfgTextureEdges || te_failed) { te_stop(); return; }
    if (te_active) { te_device_modes(1); return; }
    /* this renderer build only: the table as shipped and both readers pointing at it */
    /* mov ecx, [ecx*4 + table] = 8B 0C 8D <table> */
    if (!base || fp_gv(base + TE_TABLE) != 3 || fp_gv(base + TE_TABLE + 4) != 1 ||
        (fp_gv(base + 0xcb18) & 0xffffff) != 0x8d0c8b || fp_gv(base + 0xcb1b) != base + TE_TABLE ||
        (fp_gv(base + 0xcb3d) & 0xffffff) != 0x8d0c8b || fp_gv(base + 0xcb40) != base + TE_TABLE) {
        te_failed = 1;
        if (g_cfgLog) LOG("texture edges: unsupported renderer, skipping\r\n");
        return;
    }
    if (!te_put(3)) {
        te_failed = 1;
        if (g_cfgLog) LOG("texture edges: table not writable, skipping\r\n");
        return;
    }
    te_active = 1;
    te_device_modes(1);
    if (g_cfgLog) LOG("texture edges: on (wrapped textures clamped at the page edge)\r\n");
}
