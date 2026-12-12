/* The game's DirectInput mouse: HUD mouse mapping (ui_hud_mouse, always on
 * with Layout=1 and HudMouse=1) and the buttons for the debug log.
 *
 * In gameplay the game reads the mouse through DirectInput (exclusive mode),
 * so GetAsyncKeyState never sees the buttons there. The game keeps its two
 * DirectInput device wrappers at [0x367361C] and [0x3673620]; the device is at
 * wrapper+8. The one whose GetCapabilities says "mouse" (DIDEVTYPE_MOUSE = 2;
 * the keyboard is 3) is the one we watch.
 *
 * DirectInput checks every object's vtable pointer on each call, so the
 * object's vtable pointer must not change (giving it a copied vtable made
 * every call fail and crashed the game, 0.2.0-dev of 2026-11-21 15:07).
 * Instead the two entries GetDeviceState (+0x24) and GetDeviceData (+0x28)
 * are patched in DirectInput's own vtable. That vtable is shared with the
 * keyboard, so the wrappers pass every call straight through and only look
 * at the results when the device is the mouse. The entries are put back when
 * the DLL unloads.
 */
typedef long (__stdcall *DiGetStateFn)(void*, DWORD, void*);
typedef long (__stdcall *DiGetDataFn)(void*, DWORD, void*, DWORD*, DWORD);
typedef long (__stdcall *DiGetCapsFn)(void*, DWORD*);
#define DI_WRAP_A ((DWORD*)0x0367361C)
#define DI_WRAP_B ((DWORD*)0x03673620)
static void*  g_diDev;              /* the mouse device */
static void** g_diVt;               /* DirectInput's vtable we patched */
static DiGetStateFn g_diGetState;
static DiGetDataFn  g_diGetData;
static volatile DWORD g_diDown, g_diPress;   /* bit 0 = left, 1 = right, 2 = middle */
static int g_diTries;

static void ui_hud_mouse(int* st, int oldx, int oldy);   /* ui_layout.inc */
static int  sd_button(int down);                         /* scroll_drag.inc (via ui_layout.inc) */
static int  g_sdHide;
static int  ui_hud_mouse_active(void);
/* the in-game settings menu (settings_menu.inc): while it is open (g_smBlock) the game gets no keys
   and no mouse buttons; the menu key itself never reaches the game. The keyboard is the other device
   on this shared vtable: a 256-byte state, or buffered data whose offsets are scan codes. */
static int  g_smBlock;
static volatile DWORD g_smMB;     /* the mouse buttons as DirectInput reports them (bit 0 left), before they are hidden */
static volatile int   g_smWheel;  /* wheel movement while the menu is open, hidden from the game (C4) */
static int  sm_dik(int vk);
static void sm_keyboard_state(void* d, DWORD cb, void* data) {
    int k;
    if (d == g_diDev || cb != 256 || !data || GetCurrentThreadId() != g_mainThread) return;
    if (g_smBlock) { memset(data, 0, 256); return; }
    k = g_cfgMenuKey ? sm_dik(g_cfgMenuKey) : -1;
    if (k >= 0) ((unsigned char*)data)[k] = 0;
}
static void sm_keyboard_data(void* d, DWORD cbo, void* rg, DWORD* n) {
    DWORD i, k;
    if (d == g_diDev || !rg || !n || cbo < 8 || GetCurrentThreadId() != g_mainThread) return;
    k = g_cfgMenuKey && sm_dik(g_cfgMenuKey) >= 0 ? (DWORD)sm_dik(g_cfgMenuKey) : 0xFFFFFFFFu;
    for (i = 0; i < *n; i++) {
        DWORD* o = (DWORD*)((char*)rg + i * cbo);
        if (g_smBlock || o[0] == k) o[1] = 0;            /* key up: the game sees nothing pressed */
    }
}

/* mouse check (Log=1; MOUSE_SPEED_PLAN section 3, high polling rates): one "mouse:" line a second while
   the mouse moves or sends events: the game's reads and the counts in them (largest a frame, before and
   after MouseSpeed), its buffered reads and events (largest a read), DirectInput's overflows (events
   lost, buttons too), the longest time between two reads (a stutter shows here). The buffer size the
   game set is logged once at the hook. 40 bytes, no allocation. */
__declspec(dllimport) BOOL WINAPI QueryPerformanceCounter(void*);
__declspec(dllimport) BOOL WINAPI QueryPerformanceFrequency(void*);
static unsigned g_mlReads, g_mlCounts, g_mlMax, g_mlOutMax, g_mlData, g_mlEvents, g_mlEvMax, g_mlOver, g_mlGap, g_mlT0, g_mlLastQ, g_mlDiv, g_mlF, g_mlCF;
static unsigned ml_ticks(void) {                 /* the counter's low 32 bits: differences survive a wrap (divide after subtracting) */
    unsigned q[2] = { 0, 0 };
    if (!g_mlDiv) { unsigned f[2] = { 0, 0 }; QueryPerformanceFrequency(f); g_mlDiv = f[1] ? 0xFFFFFFFFu / 1000000u : f[0] / 1000000u; if (!g_mlDiv) g_mlDiv = 1; }
    QueryPerformanceCounter(q);
    return q[0];
}
static int ml_abs(int v) { return v < 0 ? -v : v; }
static void ml_read(int dx, int dy, int ox, int oy) {   /* one game read of the movement: raw and after the speed */
    unsigned now = ml_ticks(), t = GetTickCount(), c = (unsigned)(ml_abs(dx) + ml_abs(dy)), o = (unsigned)(ml_abs(ox) + ml_abs(oy));
    if (g_mlLastQ && (now - g_mlLastQ) / g_mlDiv > g_mlGap) g_mlGap = (now - g_mlLastQ) / g_mlDiv;   /* microseconds (session 15272: dividing first gave a bogus 3865 s gap at a wrap) */
    g_mlLastQ = now;
    g_mlReads++; g_mlCounts += c; if (c > g_mlMax) g_mlMax = c; if (o > g_mlOutMax) g_mlOutMax = o;
    if ((unsigned)g_msF != g_mlF || (unsigned)g_msCF != g_mlCF) {
        char f[24], cf[24]; g_mlF = (unsigned)g_msF; g_mlCF = (unsigned)g_msCF;
        LOG("mouse speed: x%s (MouseSpeed %d %%%s), camera x%s (CameraSpeed %d %%)\r\n", ftoa((float)g_msF / MS_ONE, f), g_cfgMouseSpeed,
            g_cfgMouseFollow ? ", follows the screen height" : "", ftoa((float)g_msCF / MS_ONE, cf), g_cfgCameraSpeed);
    }
    if (!g_mlT0) g_mlT0 = t;
    if (t - g_mlT0 < 1000) return;
    if (g_mlCounts || g_mlEvents || g_mlOver) {
        char g[24];
        LOG("mouse: %u reads, %u counts (max %u a frame, %u px after the speed), %u buffered reads with %u events (max %u a read), %u overflow(s), longest gap %s ms\r\n",
            g_mlReads, g_mlCounts, g_mlMax, g_mlOutMax, g_mlData, g_mlEvents, g_mlEvMax, g_mlOver, ftoa((float)g_mlGap / 1000.0f, g));
    }
    g_mlReads = g_mlCounts = g_mlMax = g_mlOutMax = g_mlData = g_mlEvents = g_mlEvMax = g_mlOver = g_mlGap = 0; g_mlT0 = t;
}

static long __stdcall di_get_state(void* d, DWORD cb, void* data) {
    /* the game reads the mouse straight into its cursor block: remember x, y before */
    int hm = d == g_diDev && data == (void*)EXE_CURSOR && cb == 16 && GetCurrentThreadId() == g_mainThread;
    int ox = hm ? EXE_CURSOR[0] : 0, oy = hm ? EXE_CURSOR[1] : 0;
    long r = g_diGetState(d, cb, data);
    if (r >= 0) sm_keyboard_state(d, cb, data);
    if (hm && r >= 0) {
        int rx = ((int*)data)[0], ry = ((int*)data)[1];
        ms_apply((int*)data, (((unsigned char*)data)[13] & 0x80) && *EXE_RDRAG, *EXE_SCREEN_H);   /* mouse_speed.inc: before the HUD mapping */
        if (g_cfgLog) ml_read(rx, ry, ((int*)data)[0], ((int*)data)[1]);
        ui_hud_mouse((int*)data, ox, oy);
    }
    if (d == g_diDev && r >= 0 && data && (cb == 16 || cb == 20) && g_cfgLog) {     /* DIMOUSESTATE(2): click log */
        const unsigned char* b = (const unsigned char*)data + 12;
        DWORD m = 0; int i;
        for (i = 0; i < 4; i++) if (b[i] & 0x80) m |= 1u << i;
        g_diPress |= m & ~g_diDown;
        g_diDown = m;
    }
    if (d == g_diDev && r >= 0 && data && (cb == 16 || cb == 20) && GetCurrentThreadId() == g_mainThread) {   /* scroll_drag.inc: hidden while the scroll bar is dragged */
        unsigned char* b = (unsigned char*)data + 12;
        g_smMB = (b[0] & 0x80 ? 1u : 0) | (b[1] & 0x80 ? 2u : 0) | (b[2] & 0x80 ? 4u : 0);
        if (sd_button((b[0] & 0x80) != 0)) b[0] &= 0x7F;
        if (g_smBlock) { b[0] = b[1] = b[2] = b[3] = 0; g_smWheel += ((int*)data)[2]; ((int*)data)[2] = 0; }   /* settings menu open: no clicks, no wheel for the game */
    }
    return r;
}
static long __stdcall di_get_data(void* d, DWORD cbo, void* rg, DWORD* n, DWORD flags) {
    long r = g_diGetData(d, cbo, rg, n, flags);
    if (g_cfgLog && d == g_diDev && r >= 0 && n && !(flags & 1) && GetCurrentThreadId() == g_mainThread) {   /* mouse check */
        g_mlData++; g_mlEvents += *n; if (*n > g_mlEvMax) g_mlEvMax = *n;
        if (r == 1 /* DI_BUFFEROVERFLOW */) g_mlOver++;
    }
    if (r >= 0) sm_keyboard_data(d, cbo, rg, n);
    if (d == g_diDev && r >= 0 && rg && n && cbo >= 8 && g_smBlock) {   /* settings menu open: no clicks for the game */
        DWORD i;
        for (i = 0; i < *n; i++) {
            DWORD* o = (DWORD*)((char*)rg + i * cbo);
            if (!(flags & 1) && o[0] >= 12 && o[0] <= 14) { DWORD bit = 1u << (o[0] - 12); if (o[1] & 0x80) g_smMB |= bit; else g_smMB &= ~bit; }   /* the menu's own view */
            if (!(flags & 1) && o[0] == 8) g_smWheel += (int)o[1];                                  /* DIMOFS_Z */
            if ((o[0] >= 12 && o[0] <= 15) || o[0] == 8) o[1] = 0;
        }
    }
    if (d == g_diDev && r >= 0 && rg && n && (flags & 1) && cbo >= 8 && g_sdHide) {   /* a peek sees it hidden too */
        DWORD i;
        for (i = 0; i < *n; i++) { DWORD* o = (DWORD*)((char*)rg + i * cbo); if (o[0] == 12) o[1] = 0; }
    }
    if (d == g_diDev && r >= 0 && rg && n && !(flags & 1 /*DIGDD_PEEK*/) && cbo >= 8) {
        DWORD i;
        for (i = 0; i < *n; i++) {
            const DWORD* o = (const DWORD*)((const char*)rg + i * cbo);
            if (o[0] >= 12 && o[0] <= 15) {                     /* DIMOFS_BUTTON0..3 */
                DWORD bit = 1u << (o[0] - 12);
                if (o[1] & 0x80) { if (!(g_diDown & bit)) g_diPress |= bit; g_diDown |= bit; }
                else g_diDown &= ~bit;
            }
            if (o[0] == 12 && GetCurrentThreadId() == g_mainThread) {     /* scroll_drag.inc: button 0 hidden while the scroll bar is dragged */
                if (sd_button((o[1] & 0x80) != 0)) ((DWORD*)o)[1] = 0;
            }
        }
    }
    return r;
}

static int di_write_vt(void** vt, void* e9, void* e10) {
    DWORD old;
    if (!VirtualProtect(&vt[9], 8, 0x04 /*PAGE_READWRITE*/, &old)) return 0;
    vt[9] = e9; vt[10] = e10;
    VirtualProtect(&vt[9], 8, old, &old);
    return 1;
}

/* called once in a while from the main thread until the mouse is hooked */
static void di_try_hook(void) {
    DWORD* wraps[2]; int i;
    wraps[0] = DI_WRAP_A; wraps[1] = DI_WRAP_B;
    if (g_diDev || g_diTries > 200) return;
    g_diTries++;
    for (i = 0; i < 2; i++) {
        DWORD w, caps[6];
        void* dev; void** vt;
        if (!readable(wraps[i], 4)) continue;
        w = *wraps[i];
        if (!readable((void*)w, 12)) continue;
        dev = *(void**)(w + 8);
        if (!readable(dev, 4)) continue;
        vt = *(void***)dev;
        if (!readable(vt, 11 * 4)) continue;
        caps[0] = 0x18; caps[1] = caps[2] = caps[3] = caps[4] = caps[5] = 0;   /* DIDEVCAPS_DX3 */
        if (((DiGetCapsFn)vt[3])(dev, caps) < 0) continue;
        LOG("event: DirectInput device %08X (wrapper at %08X): type %u, %u buttons\r\n",
            (DWORD)dev, (DWORD)wraps[i], caps[2] & 0xFF, caps[4]);
        if ((caps[2] & 0xFF) != 2 /*DIDEVTYPE_MOUSE*/ || caps[4] > 8) continue;
        if (vt[9] == (void*)di_get_state) { g_diDev = dev; g_diVt = vt; return; }   /* already ours */
        g_diGetState = (DiGetStateFn)vt[9]; g_diGetData = (DiGetDataFn)vt[10];
        g_diDev = dev;                                    /* set before the wrappers can run */
        if (!di_write_vt(vt, (void*)di_get_state, (void*)di_get_data)) { g_diDev = 0; LOG("event: mouse hook failed (VirtualProtect)\r\n"); return; }
        g_diVt = vt;
        LOG("event: mouse buttons hooked (DirectInput mouse device %08X, %u buttons)\r\n", (DWORD)dev, caps[4]);
        if (g_cfgLog) {   /* mouse check: the event buffer the game asked for (DIPROP_BUFFERSIZE = 1, DIPROPDWORD, DIPH_DEVICE) */
            typedef long (__stdcall *DiGetPropFn)(void*, const void*, DWORD*);
            DWORD pd[5] = { 20, 16, 0, 0, 0 };
            long pr = ((DiGetPropFn)vt[5])(dev, (const void*)1, pd);
            if (pr >= 0) LOG("mouse: DirectInput event buffer %u events\r\n", pd[4]); else LOG("mouse: event buffer size not readable (%08X)\r\n", (DWORD)pr);
        }
        flush();
        return;
    }
}
static void di_unhook(void) {
    if (g_diVt && g_diVt[9] == (void*)di_get_state) di_write_vt(g_diVt, (void*)g_diGetState, (void*)g_diGetData);
    g_diVt = 0; g_diDev = 0;
}
