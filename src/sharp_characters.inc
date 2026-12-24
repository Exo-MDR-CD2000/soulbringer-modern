/* Optional point magnification of the game's sorted character quads.
   552D45 saves AddTriToOrderTable's return by zero-based material. Commit
   supplies the triangle count. Require that exact buffer, not just a page. */
typedef struct { DWORD first, bytes, mat, drawn[3]; } ChRange;
static ChRange ch_ranges[512];
static unsigned ch_count;
static int ch_active, ch_failed;
static void* ch_device;
static DWORD ch_oldMag;
typedef long (WINAPI *ChSet)(void*, DWORD, DWORD, DWORD);
static ChSet ch_set;

static void ch_commit(const DWORD* frame) {
    const DWORD* a = frame + 2;
    DWORD m = a[1], n = a[2], first;
    ChRange* r;
    if (a[0] != 2 || !n || n > 72 || (n & 1) || ch_count >= 512) return;
    if (!((g_cfgSharpPlayer && m >= 0x37 && m <= 0x3b) ||
          (g_cfgSharpNPCs && m >= 0x22 && m <= 0x35))) return;
    if (wd_parent(frame, 0x24c, 0x552c50) != 0x4f98ff) return;
    first = fp_gv(0x700640 + m*4);
    if (!readable((void*)first, n*96)) return;
    r = &ch_ranges[ch_count++];
    memset(r->drawn, 0, sizeof r->drawn);
    r->first = first;
    r->bytes = n*96;
    r->mat = m + 1;  /* original renderer 512D increments the slot */
}

static int ch_match(const DWORD* e) {
    unsigned i;
    if (!ch_count || !readable(e, 28) || e[0] != 3 || e[1] != 2) return 0;
    for (i = ch_count; i; --i) {
        ChRange* r = &ch_ranges[i-1];
        DWORD offset = e[6] - r->first;
        if (e[2] == r->mat && offset < r->bytes && offset % 96 == 0) {
            /* A later pass can reuse the same vertex storage. A committed
               triangle can authorize only its first sorted draw. */
            DWORD tri = offset / 96, bit = 1u << (tri & 31);
            if (r->drawn[tri >> 5] & bit) return 0;
            r->drawn[tri >> 5] |= bit;
            return 1;
        }
    }
    return 0;
}

/* Never write the renderer's state cache. Restore the device before the
   next entry, including consecutive draws with identical cached state. */
void __cdecl ch_restore(void) {
    if (!ch_device || GetCurrentThreadId() != g_mainThread) return;
    if (ch_set(ch_device, 0, 16, ch_oldMag) < 0) {
        if (!ch_failed && g_cfgLog) LOG("sharp characters: MAGFILTER restore failed, disabling\r\n");
        ch_failed = 1;
        /* Retry once while this device is still current. */
        ch_set(ch_device, 0, 16, ch_oldMag);
    }
    ch_device = 0;
}

static void ch_begin(DWORD entry) {
    typedef long (WINAPI *ChGet)(void*, DWORD, DWORD, DWORD*);
    void* dev;
    void** vt;
    DWORD mag = 0;
    if (ch_failed || ch_device || !ch_match((const DWORD*)entry)) return;
    dev = (void*)fp_gv((DWORD)g_orig + 0x21fc8);
    if (!readable(dev, 4)) return;
    vt = *(void***)dev;
    if (!readable(vt, 0x98) || !vt[36] || !vt[37]) return;
    if (((ChGet)vt[36])(dev, 0, 16, &mag) < 0 || mag != 2) return;
    ch_set = (ChSet)vt[37];
    if (ch_set(dev, 0, 16, 1) >= 0) {
        ch_oldMag = mag;
        ch_device = dev;
    }
}

/* Every sorted draw path rejoins at 9BB0. Preserve the original thiscall
   at 9BC3, including ECX, flags and the caller's return address. */
DWORD ch_finish;
void __cdecl ch_after(void);
__asm__(
    ".intel_syntax noprefix\n.text\n.globl _ch_after\n_ch_after:\n"
    "  pushfd\n  pushad\n  call _ch_restore\n  popad\n  popfd\n"
    "  jmp DWORD PTR [_ch_finish]\n.att_syntax prefix\n");

static void ch_stop(void) {
    DWORD base = (DWORD)g_orig;
    ch_active = 0;
    ch_count = 0;
    if (!ch_finish) return;
    if (wd_target(base + 0x9616) == (DWORD)wd_probe)
        tx_write(base + 0x9616, 0xe8, (void*)wd_apply, 5);
    if (wd_target(base + 0x9bc3) == (DWORD)ch_after)
        tx_write(base + 0x9bc3, 0xe8, (void*)ch_finish, 5);
}

static void ch_scene(void) {
    DWORD base = (DWORD)g_orig;
    ch_count = 0;
    if (g_cfgStock || ch_failed || !(g_cfgSharpPlayer || g_cfgSharpNPCs)) {
        if (ch_active) ch_stop();
        return;
    }
    if (ch_active) return;
    if (!base || (DWORD)g_fn[IDX_AddTriToOrderTable] != base + 0x50f0 ||
        (DWORD)g_fn[IDX_EndFrame] != base + 0x3ba0 ||
        fp_gv(0x552d45) != 0x40bd0489 || fp_gv(0x552d48) != 0x700640 ||
        fp_gv(base + 0x527b) != 0x18075489 || fp_gv(base + 0xc5a0) != 0x0824448b ||
        wd_target(base + 0x9616) != base + 0xc5a0 ||
        wd_target(base + 0x9bc3) != base + 0x136d0) goto fail;
    wd_apply = base + 0xc5a0;
    ch_finish = base + 0x136d0;
    if (!tx_write(base + 0x9bc3, 0xe8, ch_after, 5) ||
        !tx_write(base + 0x9616, 0xe8, wd_probe, 5)) {
        ch_stop();
        goto fail;
    }
    ch_active = 1;
    return;
fail:
    ch_failed = 1;
    if (g_cfgLog) LOG("sharp characters: unsupported game or renderer, skipping\r\n");
}
