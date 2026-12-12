/* device_list.inc - DLL only. The DX7 renderer's device records and display modes for the launcher
   (docs/LAUNCHER_PLAN.md step E2, 2026-12-12). Always on (it records, nothing on screen changes).

   After every call of the renderer's Detect (in GOG's launcher and at each game start) the list of
   records Detect added and each one's display modes are written to <exe folder>\SoulbringerModern\
   devices.txt, only when its text changes. SoulbringerModern.exe reads it for its resolution list
   (lc_devices_parse in src/launcher/launcher_core.inc):
     device=<record>,<HAL|TnL|other>,<driver GUID or primary>,<modes>
     mode=<record>,<index>,<width>,<height>,<bits per pixel>
   <record> is the Detect list's record number, the value of LauncherConfig.ini's Device; <index> is
   the position in that record's sorted mode list, the value of GraphicsMode.

   The renderer's table (D3d7Lib_orig.dll, DEVLOG "Launcher step B1 done" and 2026-12-12 E2): one
   0x44E0-byte block per hardware device from RVA 0x22460, in Detect list order; driver GUID pointer
   at +0x11C (0 = the primary NULL driver), device GUID at +0x49C, driver GUID at +0x4AC, modes as
   DDSURFACEDESC2 (0x7C bytes) from +0x4BC, count at +0x352C, sorted by bits per pixel, height, width
   (the EnumDisplayModes callback at 0x10001DD0); dwHeight at +8, dwWidth at +0xC, bit count at +0x54.
   Checked before use: each record Detect added has kind 0x20 at +0xB0 and device = its block number at
   +0x3C, and each block is readable with a sane mode count; otherwise nothing is written. */

__declspec(dllimport) BOOL WINAPI VirtualFree(void*, DWORD, DWORD);   /* as in font_hd.inc, which comes later */

#define DV_TABLE_RVA  0x22460
#define DV_BLOCK      0x44E0
#define DV_MODES      0x4BC
#define DV_COUNT      0x352C
#define DV_MAXMODES   100        /* (0x352C - 0x4BC) / 0x7C: the room in a block */

static DWORD g_dvList, g_dvBefore;   /* the caller's list struct (Detect's argument 0) and its count before */

static __attribute__((noinline)) void dv_begin(const DWORD* a) {
    g_dvList = a[0];
    g_dvBefore = (g_dvList >= 0x10000 && readable((const void*)(g_dvList + 4), 4)) ? *(const DWORD*)(g_dvList + 4) : 0xFFFFFFFF;
}

static int dv_hex(char* o, const unsigned char* g) {   /* {XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX} */
    return wsprintfA(o, "{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", *(const DWORD*)g,
                     *(const unsigned short*)(g + 4), *(const unsigned short*)(g + 6), g[8], g[9], g[10], g[11], g[12], g[13], g[14], g[15]);
}

#define DV_TEXT 24000           /* 8 devices x 40 modes is about 7 KB; allocated only while writing */

static __attribute__((noinline)) void dv_write(char* text, char* old);
static __attribute__((noinline)) void dv_end(void) {
    char* buf = (char*)VirtualAlloc(0, 2 * DV_TEXT, 0x3000 /*MEM_COMMIT|MEM_RESERVE*/, 4 /*PAGE_READWRITE*/);
    if (!buf) return;
    dv_write(buf, buf + DV_TEXT);
    VirtualFree(buf, 0, 0x8000 /*MEM_RELEASE*/);
}
static __attribute__((noinline)) void dv_write(char* text, char* old) {
    char p[700], exe[600];
    DWORD base = (DWORD)g_orig, arr, after, i, k, n = 0, got = 0, w;
    HANDLE f;
    int s;
    if (!base || g_dvBefore == 0xFFFFFFFF || !readable((const void*)g_dvList, 8)) return;
    arr = *(const DWORD*)g_dvList;
    after = *(const DWORD*)(g_dvList + 4);
    if (after <= g_dvBefore || after - g_dvBefore > 16 || after > 64 || arr < 0x10000 || !readable((const void*)arr, after * 0xB4u)) return;
    n = (DWORD)wsprintfA(text, "; Soulbringer Modern: the DX7 renderer's devices and display modes, written by D3d7Lib.dll after\r\n"
                               "; the renderer's Detect. Read by SoulbringerModern.exe. Device = LauncherConfig.ini Device,\r\n"
                               "; mode index = GraphicsMode. Rewritten when it changes; safe to delete.\r\n"
                               "first=%u\r\n", g_dvBefore);
    for (i = 0; g_dvBefore + i < after; i++) {
        const DWORD* rec = (const DWORD*)(arr + (g_dvBefore + i) * 0xB4u);
        const unsigned char* b = (const unsigned char*)(base + DV_TABLE_RVA + DV_BLOCK * i);
        DWORD cnt, dev;
        char g[48];
        if (rec[0xB0 / 4] != 0x20 || rec[0x3C / 4] != i || !readable(b, DV_BLOCK)) return;   /* not the layout we know */
        cnt = *(const DWORD*)(b + DV_COUNT);
        if (cnt > DV_MAXMODES) return;
        dev = *(const DWORD*)(b + 0x49C);
        if (*(const DWORD*)(b + 0x11C)) dv_hex(g, b + 0x4AC); else wsprintfA(g, "primary");
        n += (DWORD)wsprintfA(text + n, "device=%u,%s,%s,%u\r\n", g_dvBefore + i,
                              dev == 0xF5049E78u ? "TnL" : dev == 0x84E63DE0u ? "HAL" : "other", g, cnt);
        for (k = 0; k < cnt; k++) {
            const unsigned char* m = b + DV_MODES + 0x7C * k;
            if (n > DV_TEXT - 80) return;
            n += (DWORD)wsprintfA(text + n, "mode=%u,%u,%u,%u,%u\r\n", g_dvBefore + i, k,
                                  *(const DWORD*)(m + 0xC), *(const DWORD*)(m + 8), *(const DWORD*)(m + 0x54));
        }
    }
    /* <exe folder>\SoulbringerModern\devices.txt (the exe's folder: the DLL may be the copy in data\Stealth\Render) */
    GetModuleFileNameA(0, exe, sizeof exe - 1);
    exe[sizeof exe - 1] = 0;
    for (s = 0, i = 0; exe[i]; i++) if (exe[i] == '\\' || exe[i] == '/') s = (int)i + 1;
    exe[s] = 0;
    wsprintfA(p, "%sSoulbringerModern", exe); CreateDirectoryA(p, 0);
    wsprintfA(p, "%sSoulbringerModern\\devices.txt", exe);
    f = CreateFileA(p, 0x80000000 /*GENERIC_READ*/, 1, 0, 3 /*OPEN_EXISTING*/, 0x80, 0);
    if (f != (HANDLE)-1) { if (!ReadFile(f, old, DV_TEXT, &got, 0)) got = 0; CloseHandle(f); }
    if (got == n) {                                      /* unchanged: not written */
        for (k = 0; k < n && old[k] == text[k]; k++)
            ;
        if (k == n) return;
    }
    f = CreateFileA(p, 0x40000000 /*GENERIC_WRITE*/, 0, 0, 2 /*CREATE_ALWAYS*/, 0x80, 0);
    if (f == (HANDLE)-1) return;
    WriteFile(f, text, n, &w, 0);
    CloseHandle(f);
}
