/* wide_menus_dll.inc - widescreen menus, the DLL part ([Interface] WideMenus; wide_menus.inc has the plain C).
 *
 * The art: SoulbringerModern\menus\, the pages of wm_screen: <screen>_wide_top.b16 and _wide_bottom.b16 (the
 * strips: columns 0-127 left, 128-255 right; picture rows 0-255 and 256-511) and the patches' pages, 256 x 256
 * A1R5G5B5 like the game's. A page missing or not a page: that screen stays 4:3.
 *
 * Texture slot WM_SLOT is made as the widescreen bar's (wide_hud_dll.inc): during the game's own texture
 * creation, from the font pages' descriptor, and first written once the renderer has its cached copy; A1R5G5B5,
 * 0.5 MB for all screens. Made whatever the setting says, since WideMenus changes live and a slot cannot be
 * made later. It holds one screen's art: when the game uploads another of our screens, that one's pages are
 * read from the disk and written right there, before the screen is drawn. The memory the picture is put
 * together in is given back at once.
 */
#define WM_FORMAT_A1R5G5B5 4              /* the renderer's surface format code (docs/RENDERER_API.md) */
static DWORD g_wmDesc[16];
static int   g_wmHaveDesc, g_wmCreated, g_wmFilled, g_wmNoArt;
static int   g_wmBad;                     /* bit per screen: its art is missing */

/* a screen's art in memory of its own (VirtualFree it), or 0 when a file is missing */
static __attribute__((noinline)) unsigned short* wm_load(int screen) {
    const WmScreen* s = &wm_screen[screen];
    unsigned short* m = (unsigned short*)VirtualAlloc(0, (WM_SIDE * WM_SIDE + 65536) * 2, 0x3000 /*COMMIT|RESERVE*/, 4 /*READWRITE*/);
    unsigned short* page = m + WM_SIDE * WM_SIDE;
    int i, y;
    if (!m) return 0;
    for (i = 0; i < WM_PAGES && s->page[i].file; i++) {
        char path[700]; HANDLE h; DWORD got = 0, more = 0; int ok; unsigned char extra;
        wsprintfA(path, "%sSoulbringerModern\\menus\\%s", g_dir, s->page[i].file);
        h = CreateFileA(path, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
        ok = h != (HANDLE)-1;
        if (ok) {
            ok = ReadFile(h, page, 131072, &got, 0) && got == 131072 && ReadFile(h, &extra, 1, &more, 0) && more == 0;   /* exactly one page */
            CloseHandle(h);
        }
        if (!ok) {
            LOG("wide menus: %s %s - %s stays 4:3\r\n", path, h == (HANDLE)-1 ? "not found" : "is not a 256 x 256 16-bit page", s->name);
            g_wmBad |= 1 << screen;
            VirtualFree(m, 0, 0x8000 /*MEM_RELEASE*/);
            return 0;
        }
        for (y = 0; y < (s->page[i].file[0] == '.' ? WM_FILL_ROWS : 256); y++)   /* WM_FILLS: its own rows only */
            memcpy(m + (s->page[i].y + y) * WM_SIDE + s->page[i].x, page + y * 256, 512);
    }
    return m;
}

/* write a screen's art into the slot */
static __attribute__((noinline)) void wm_put(int screen) {
    unsigned short* m;
    if (screen < 1 || screen > WM_SCREENS || screen == g_wmArt || (g_wmBad & (1 << screen))) return;
    m = wm_load(screen);
    if (!m) return;
    g_wmArt = fpg_write_band(WM_SLOT, m, 16, WM_SIDE, 0, WM_SIDE) ? screen : 0;
    VirtualFree(m, 0, 0x8000 /*MEM_RELEASE*/);
    LOG("wide menus: texture slot %02X: %s %s\r\n", WM_SLOT, wm_screen[screen].name, g_wmArt ? "written" : "NOT written - it stays 4:3"); flush();
}

/* every renderer call (main thread), before it is forwarded and before HD textures change its arguments */
static void wm_hook(int idx, const DWORD* a) {
    if (!g_uiOn || !g_cfgLayout || g_cfgStock || g_wmNoArt) return;
    if (idx == IDX_OverWriteTexture && a[0] >= WM_TILE0 && a[0] < WM_TILE0 + WM_TILES) {
        const unsigned short* px = (const unsigned short*)a[2];
        wm_upload(a[0], px && readable(px, 131072) ? px : 0);
        if (g_wmReady) wm_put(g_wmScreen[a[0] - WM_TILE0]);   /* before the screen is drawn */
    }
    if (idx == IDX_CreateTexture && a[0] == 0x4E && !g_wmHaveDesc && readable((const void*)a[1], 0x40)) {   /* the font page descriptor, as a template */
        int i; for (i = 0; i < 16; i++) g_wmDesc[i] = ((const DWORD*)a[1])[i];
        g_wmDesc[1] = g_wmDesc[2] = WM_SIDE; g_wmDesc[3] = 1; g_wmDesc[4] = WM_FORMAT_A1R5G5B5;
        g_wmDesc[12] &= ~0xA0u;  /* no size doubling or clamping */
        g_wmHaveDesc = 1;
    }
    if (idx == IDX_CreateTexture && a[0] == WM_SLOT) {
        LOG("wide menus: the game uses texture slot %02X itself - the menus stay 4:3\r\n", WM_SLOT);
        g_wmNoArt = 1; g_wmReady = 0; return;
    }
    if (idx == IDX_DestroyAllTextures) { int i; g_wmCreated = g_wmFilled = g_wmReady = g_wmArt = 0; for (i = 0; i < WM_TILES; i++) g_wmScreen[i] = 0; }
    if (idx == IDX_EndTextureCreation && !g_wmCreated && g_wmHaveDesc && fpg_renderer_ok() && !fp_slot(WM_SLOT)) {
        typedef long (__cdecl *CreateFn)(DWORD, DWORD*);
        int i, any = 0;                      /* no texture without any art */
        long r;
        for (i = 1; i <= WM_SCREENS; i++) {
            unsigned short* m = wm_load(i);
            if (m) { any = 1; VirtualFree(m, 0, 0x8000 /*MEM_RELEASE*/); }
        }
        if (!any) { g_wmNoArt = 1; return; }
        r = ((CreateFn)g_fn[IDX_CreateTexture])(WM_SLOT, g_wmDesc);   /* inside the game's texture creation */
        g_wmCreated = 1;
        LOG("wide menus: texture slot %02X created (%ld)\r\n", WM_SLOT, r);
    }
}

/* once per frame (EndFrame): write the first screen's art into the slot once the renderer has the slot's cached copy */
static __attribute__((noinline)) void wm_frame(void) {
    const unsigned char* rec;
    int i;
    typedef void (__cdecl *OverFn)(DWORD, DWORD, const void*);
    if (g_wmWant) { i = g_wmWant; g_wmWant = 0; if (g_wmReady) wm_put(i); }   /* shown again without an upload */
    if (!g_wmCreated || g_wmFilled) return;
    rec = fp_slot(WM_SLOT);
    if (!rec || *(const int*)(rec + 0x60) < 0) return;                      /* no cached copy yet */
    g_wmFilled = 1;
    ((OverFn)g_fn[IDX_OverWriteTexture])(WM_SLOT, 0, g_enZero);              /* the renderer's own upload first (transparent) */
    g_wmReady = 1;
    for (i = 0; i < WM_TILES; i++) wm_put(g_wmScreen[i]);                     /* the screen uploaded before the slot was there */
}
