/* wide_hud_dll.inc - widescreen HUD, the DLL part ([Interface] Hud=extended; wide_hud.inc has the plain C).
 *
 * The extended bar comes from the shipped art in SoulbringerModern\hud\ (tpage_wide_A.b16, tpage_wide_B.b16,
 * tpage77_wide.b16; wh_build_art; user 2026-12-06: the art ships with the mod). If a file is missing or
 * not a page, the bar is rebuilt from the player's own data\tpage74.b16 and data\tpage77.b16 instead
 * (wh_build; if that does not match the prototype's checksums either, the feature stays off: Hud=right).
 * Its texture slot WH_SLOT is made like the EAX notice's (eax_notice.inc): A8R8G8B8, during the game's
 * own texture creation (so the renderer gives it a cached copy), from the font pages' descriptor;
 * written once the cached copy exists (EndFrame), again after every DestroyAllTextures.
 *
 * The slot is made with every HUD layout, not only Hud=extended: the layout changes live, and the slot can
 * only be made during the game's own texture creation. Started with Hud=center, a live change to extended
 * found no slot and fell back to right (user, 2026-12-16, session 15124). Drawing is decided by wh_active().
 */
static unsigned short g_whP74[65536], g_whP77[65536], g_whPB[65536];
static DWORD g_whPix[WH_SIDE * WH_SIDE];
static DWORD g_whDesc[16];
static int   g_whHaveDesc, g_whCreated, g_whFilled, g_whBuilt;   /* g_whBuilt: 0 not yet, 1 built, -1 failed */
/* the HD bar (wide_hud_hd.inc, included after texture_log.inc: it needs the HD loader's state) */
static void wh_hd_prepare(void);
static void wh_hd_desc(DWORD* d);
static int  wh_hd_write(void);

/* one 256 x 256 16-bit page (131072 bytes) from <game>\<sub>\<name>; why not, in the log */
static int wh_read_page(const char* sub, const char* name, unsigned short* dst, const char* then) {
    char path[700]; HANDLE h; DWORD got = 0, more = 0; int ok; unsigned char extra;
    wsprintfA(path, "%s%s\\%s", g_dir, sub, name);
    h = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (h == (HANDLE)-1) { LOG("widehud: %s not found - %s\r\n", path, then); return 0; }
    ok = ReadFile(h, dst, 131072, &got, 0) && got == 131072 && ReadFile(h, &extra, 1, &more, 0) && more == 0;   /* exactly one page */
    CloseHandle(h);
    if (!ok) LOG("widehud: %s is not a 256 x 256 16-bit page - %s\r\n", path, then);
    return ok;
}

static __attribute__((noinline)) int wh_ready_pixels(void) {
    DWORD bf = 0, ff = 0; int r;
    if (g_whBuilt) return g_whBuilt > 0;
    g_whBuilt = -1;
    /* the shipped art first */
    if (wh_read_page("SoulbringerModern\\hud", "tpage_wide_A.b16", g_whP74, "rebuilding the bar from the game's pages") &&
        wh_read_page("SoulbringerModern\\hud", "tpage_wide_B.b16", g_whPB, "rebuilding the bar from the game's pages") &&
        wh_read_page("SoulbringerModern\\hud", "tpage77_wide.b16", g_whP77, "rebuilding the bar from the game's pages")) {
        wh_build_art(g_whP74, g_whPB, g_whP77, g_whPix, &bf, &ff);
        g_whBuilt = 1;
        LOG("widehud: bar loaded from SoulbringerModern\\hud (%s; checksums bar %08X, fills %08X)\r\n",
            bf == WH_BAR_FNV && ff == WH_FILL_FNV ? "the art as shipped" : "retouched art", bf, ff);
        return 1;
    }
    /* fallback: rebuilt from the player's own pages */
    if (!wh_read_page("data", "tpage74.b16", g_whP74, "the extended bar stays off") ||
        !wh_read_page("data", "tpage77.b16", g_whP77, "the extended bar stays off")) { g_cfgWideBar = 0; return 0; }
    r = wh_build(g_whP74, g_whP77, g_whPix, &bf, &ff);
    if (r) {
        LOG("widehud: the game's %s differs from the one the bar was made from (checksums: bar %08X want %08X, fills %08X want %08X; pages %08X/%08X want %08X/%08X) - the extended bar stays off\r\n",
            r == 1 ? "tpage74.b16" : "tpage77.b16", bf, WH_BAR_FNV, ff, WH_FILL_FNV, wh_fnv_page(g_whP74, 65536), wh_fnv_page(g_whP77, 65536), WH_T74_FNV, WH_T77_FNV);
        g_cfgWideBar = 0;
        return 0;
    }
    g_whBuilt = 1;
    LOG("widehud: bar rebuilt from the game's tpage74/tpage77 (%d + %d copy runs, checksums match)\r\n", WH_BAR_RUNS_N, WH_FILL_RUNS_N);
    return 1;
}


/* every renderer call (main thread), before it is forwarded */
static void wh_hook(int idx, const DWORD* a) {
    if (!g_uiOn || !g_cfgLayout || g_cfgStock) return;
    if (idx == IDX_CreateTexture && a[0] == 0x4E && !g_whHaveDesc && readable((const void*)a[1], 0x40)) {   /* the font page descriptor, as a template */
        int i; for (i = 0; i < 16; i++) g_whDesc[i] = ((const DWORD*)a[1])[i];
        g_whDesc[1] = g_whDesc[2] = WH_SIDE; g_whDesc[3] = 1; g_whDesc[4] = FPG_FORMAT_A8R8G8B8;
        g_whDesc[12] &= ~0xA0u;  /* no size doubling or clamping */
        g_whHaveDesc = 1;
    }
    if (idx == IDX_CreateTexture && a[0] == WH_SLOT) {
        LOG("widehud: the game uses texture slot %02X itself - the widescreen bar stays off\r\n", WH_SLOT);
        g_cfgWideBar = 0; g_whReady = 0; g_whCreated = 0; return;
    }
    if (idx == IDX_DestroyAllTextures) { g_whCreated = 0; g_whFilled = 0; g_whReady = 0; }
    if (idx == IDX_EndTextureCreation && !g_whCreated && g_whHaveDesc && fpg_renderer_ok() && !fp_slot(WH_SLOT) && wh_ready_pixels()) {
        typedef long (__cdecl *CreateFn)(DWORD, DWORD*);
        long r;
        DWORD d[16]; int i;
        wh_hd_prepare();                                                    /* [Textures] Hud with an HD pack: g_whK > 1 */
        for (i = 0; i < 16; i++) d[i] = g_whDesc[i];
        if (g_whK > 1) wh_hd_desc(d);
        r = ((CreateFn)g_fn[IDX_CreateTexture])(WH_SLOT, d);               /* inside the game's texture creation */
        g_whCreated = 1;
        LOG("widehud: texture slot %02X created (%ld)\r\n", WH_SLOT, r);
    }
}

/* once per frame (EndFrame): write the bar into its slot once the renderer has the slot's cached copy */
static __attribute__((noinline)) void wh_frame(void) {
    const unsigned char* rec;
    typedef void (__cdecl *OverFn)(DWORD, DWORD, const void*);
    if (!g_whCreated || g_whFilled) return;
    rec = fp_slot(WH_SLOT);
    if (!rec || *(const int*)(rec + 0x60) < 0) return;                      /* no cached copy yet */
    if (g_whK > 1) { g_whFilled = 1; g_whReady = wh_hd_write(); flush(); return; }
    ((OverFn)g_fn[IDX_OverWriteTexture])(WH_SLOT, 0, g_enZero);              /* the renderer's own upload first (transparent) */
    fpg_write_pixels(WH_SLOT, g_whPix, WH_SIDE);
    g_whFilled = 1; g_whReady = 1;
    LOG("widehud: texture slot %02X written\r\n", WH_SLOT); flush();
}
