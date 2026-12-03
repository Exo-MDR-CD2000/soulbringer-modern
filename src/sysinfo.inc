/* sysinfo.inc - debug log only (Log=1): the PC's specs at the top of each log, and
 * no personal information in any log line (user, 2026-12-03).
 *
 * Specs (si_log_specs, once per log file): Windows version, CPU, memory, every
 * graphics adapter (name, vendor, driver version, video memory), the desktop's
 * display mode, which ddraw.dll/dsound.dll the game loaded. Hardware only: no
 * computer name, user name, serial numbers or hardware ids.
 *
 * Masking (si_mask, applied to every log line by put() in soulbringer_modern.c):
 *   - the folder after \Users\ (or \Documents and Settings\) becomes <user>;
 *   - the Windows user name, the profile folder's name and the computer name,
 *     wherever they stand as whole words, become <user> / <pc>.
 *
 * Everything from other DLLs (advapi32 for the registry, the version and display
 * functions) is loaded with GetProcAddress, so the DLL's import table is unchanged.
 * The plain-C part (si_mask, si_win_name, si_vendor, si_mb) is tested by
 * tests/log/test_sysinfo.c (SI_TEST).
 */

#define SI_NAMES 3
static char si_name[SI_NAMES][80];                       /* user name, profile folder, computer name */
static const char* const si_repl[SI_NAMES] = { "<user>", "<user>", "<pc>" };

static char si_low(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c; }
static int  si_word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || (unsigned char)c >= 0x80; }
static int  si_sep(char c) { return c == '\\' || c == '/'; }

/* case-insensitive: does s start with w? */
static int si_starts(const char* s, const char* w) {
    for (; *w; s++, w++) if (si_low(*s) != si_low(*w)) return 0;
    return 1;
}
static int si_len(const char* s) { int n = 0; while (s[n]) n++; return n; }

/* a name to hide (2+ characters; duplicates ignored) */
static void si_set_name(int k, const char* v) {
    int i, n = si_len(v);
    si_name[k][0] = 0;
    if (n < 2 || n >= (int)sizeof si_name[0]) return;
    for (i = 0; i < k; i++) if (si_len(si_name[i]) == n && si_starts(si_name[i], v)) return;
    for (i = 0; i <= n; i++) si_name[k][i] = v[i];
}

/* copy in -> out (cap bytes with the 0), hiding user/computer names; returns the length */
static int si_mask(const char* in, char* out, int cap) {
    int o = 0, i = 0, k;
    #define SI_PUT(c) do { if (o < cap - 1) out[o++] = (c); } while (0)
    while (in[i]) {
        const char* r = 0; int skip = 0;
        if (si_sep(in[i]) && (si_starts(in + i + 1, "users") || si_starts(in + i + 1, "documents and settings"))) {
            int w = si_starts(in + i + 1, "users") ? 5 : 22;
            if (si_sep(in[i + 1 + w]) && in[i + 2 + w] && !si_sep(in[i + 2 + w])) {
                int j = i + 2 + w, n = 0;
                while (j + n < i + 2 + w + 100 && in[j + n] && !si_sep(in[j + n]) && in[j + n] != '"' && in[j + n] != '\''
                       && in[j + n] != '\r' && in[j + n] != '\n' && in[j + n] != ',' && in[j + n] != ';' && in[j + n] != ')') n++;
                /* "Public", "Default", "All Users" hide nothing, but are masked too: simpler and harmless */
                for (k = 0; k < 2 + w; k++) SI_PUT(in[i + k]);
                for (r = "<user>"; *r; r++) SI_PUT(*r);
                i = j + n;
                continue;
            }
        }
        if (!i || !si_word(in[i - 1])) {
            for (k = 0; k < SI_NAMES; k++) {
                int n = si_len(si_name[k]);
                if (n && si_starts(in + i, si_name[k]) && !si_word(in[i + n])) { r = si_repl[k]; skip = n; break; }
            }
        }
        if (r) { for (; *r; r++) SI_PUT(*r); i += skip; continue; }
        SI_PUT(in[i]); i++;
    }
    #undef SI_PUT
    out[o] = 0;
    return o;
}

/* "Windows 10" / "Windows 11" (build 22000 and later report 10.0 too) */
static const char* si_win_name(unsigned major, unsigned minor, unsigned build) {
    if (major == 10 && build >= 22000) return "Windows 11";
    if (major == 10) return "Windows 10";
    if (major == 6 && minor == 3) return "Windows 8.1";
    if (major == 6 && minor == 2) return "Windows 8";
    if (major == 6 && minor == 1) return "Windows 7";
    if (major == 6 && minor == 0) return "Windows Vista";
    if (major == 5) return "Windows XP";
    return "Windows";
}
/* graphics vendor from the PCI vendor id in "PCI\VEN_10DE&DEV_..." */
static const char* si_vendor(const char* devid) {
    int i;
    for (i = 0; devid[i]; i++) if (si_starts(devid + i, "VEN_")) {
        if (si_starts(devid + i + 4, "10DE")) return "NVIDIA";
        if (si_starts(devid + i + 4, "1002") || si_starts(devid + i + 4, "1022")) return "AMD";
        if (si_starts(devid + i + 4, "8086")) return "Intel";
        if (si_starts(devid + i + 4, "1414")) return "Microsoft (software)";
        if (si_starts(devid + i + 4, "15AD")) return "VMware";
        if (si_starts(devid + i + 4, "80EE")) return "VirtualBox";
        return "other";
    }
    return "unknown";
}
/* bytes (as two 32-bit halves) -> MB */
static unsigned si_mb(unsigned lo, unsigned hi) { return (hi << 12) | (lo >> 20); }

#ifndef SI_TEST
/* ------------------------------------------------------------ DLL part */
typedef struct { DWORD size; DWORD load; DWORD totLo, totHi, availLo, availHi, pfTotLo, pfTotHi, pfAvailLo, pfAvailHi, vTotLo, vTotHi, vAvailLo, vAvailHi, extLo, extHi; } SI_MEMEX;
typedef struct { unsigned short arch, res; DWORD page; void* minA; void* maxA; void* mask; DWORD nproc; DWORD type; DWORD gran; unsigned short level, rev; } SI_SYSINFO;
typedef struct { DWORD cb; char name[32]; char str[128]; DWORD flags; char id[128]; char key[128]; } SI_DISPDEV;
typedef struct { DWORD size, major, minor, build, platform; unsigned short csd[128]; } SI_OSVERW;
typedef long (WINAPI *si_regopen_t)(void*, const char*, DWORD, DWORD, void**);
typedef long (WINAPI *si_regq_t)(void*, const char*, DWORD*, DWORD*, void*, DWORD*);
typedef long (WINAPI *si_regclose_t)(void*);

static si_regopen_t si_RegOpen; static si_regq_t si_RegQuery; static si_regclose_t si_RegClose;

static FARPROC si_fn(const char* dll, const char* name) {
    HMODULE m = GetModuleHandleA(dll);
    if (!m) m = LoadLibraryA(dll);
    return m ? GetProcAddress(m, name) : 0;
}
/* HKLM value (64-bit view): string into s, or a number into *num; returns the type, 0 if none */
static DWORD si_reg(const char* key, const char* val, char* s, DWORD cap, DWORD* num) {
    void* hk = 0; DWORD type = 0, n = cap; char buf[260];
    if (!si_RegOpen) {
        si_RegOpen = (si_regopen_t)si_fn("advapi32.dll", "RegOpenKeyExA");
        si_RegQuery = (si_regq_t)si_fn("advapi32.dll", "RegQueryValueExA");
        si_RegClose = (si_regclose_t)si_fn("advapi32.dll", "RegCloseKey");
    }
    if (!si_RegOpen || !si_RegQuery || !si_RegClose) return 0;
    if (si_RegOpen((void*)0x80000002 /*HKLM*/, key, 0, 0x20019 | 0x100 /*KEY_READ | KEY_WOW64_64KEY*/, &hk)) return 0;
    if (!s) { s = buf; n = cap = sizeof buf; }
    if (si_RegQuery(hk, val, 0, &type, s, &n)) type = 0;
    else if (type == 1 /*SZ*/ && cap) s[n < cap ? n : cap - 1] = 0;
    else if (num && (type == 4 /*DWORD*/ || (type == 3 /*BINARY*/ && n >= 4))) { num[0] = *(DWORD*)s; num[1] = 0; }
    else if (num && type == 11 /*QWORD*/) { num[0] = ((DWORD*)s)[0]; num[1] = ((DWORD*)s)[1]; }
    si_RegClose(hk);
    return type;
}

static void si_cpuid(DWORD leaf, DWORD r[4]) {
    __asm__ volatile ("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(leaf), "c"(0));
}

/* the names to hide, read once before the log is opened */
static void si_init_names(void) {
    typedef DWORD (WINAPI *env_t)(const char*, char*, DWORD);
    env_t env = (env_t)si_fn("kernel32.dll", "GetEnvironmentVariableA");
    char v[300]; int i, last = 0;
    if (!env) return;
    v[0] = 0; if (env("USERNAME", v, sizeof v) < sizeof v) si_set_name(0, v);
    v[0] = 0;
    if (env("USERPROFILE", v, sizeof v) < sizeof v) {
        for (i = 0; v[i]; i++) if (si_sep(v[i]) && v[i + 1]) last = i + 1;
        si_set_name(1, v + last);
    }
    v[0] = 0; if (env("COMPUTERNAME", v, sizeof v) < sizeof v) si_set_name(2, v);
}

static void si_log_specs(void) {
    char s[300], t[300];
    DWORD num[2];
    int i;
    {   /* Windows */
        typedef long (WINAPI *rtlver_t)(SI_OSVERW*);
        typedef BOOL (WINAPI *wow_t)(void*, BOOL*);
        typedef DWORD (WINAPI *env_t)(const char*, char*, DWORD);
        rtlver_t rv = (rtlver_t)si_fn("ntdll.dll", "RtlGetVersion");
        wow_t wow = (wow_t)si_fn("kernel32.dll", "IsWow64Process");
        env_t env = (env_t)si_fn("kernel32.dll", "GetEnvironmentVariableA");
        SI_OSVERW ov; BOOL w64 = 0; DWORD ubr[2] = { 0, 0 };
        char ed[64], dv[32], compat[200];
        memset(&ov, 0, sizeof ov); ov.size = sizeof ov;
        if (rv) rv(&ov);
        if (wow) wow(GetCurrentProcess(), &w64);
        ed[0] = dv[0] = compat[0] = 0;
        si_reg("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "EditionID", ed, sizeof ed, 0);
        si_reg("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "DisplayVersion", dv, sizeof dv, 0);
        if (!dv[0]) si_reg("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "ReleaseId", dv, sizeof dv, 0);
        si_reg("SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "UBR", 0, 0, ubr);
        if (env && env("__COMPAT_LAYER", compat, sizeof compat) >= sizeof compat) compat[0] = 0;
        LOG("system:  %s %s%s%s (%u.%u.%u.%u), %s; compatibility mode: %s\r\n", si_win_name(ov.major, ov.minor, ov.build), ed,
            dv[0] ? " " : "", dv, ov.major, ov.minor, ov.build, ubr[0], w64 ? "64-bit" : "32-bit", compat[0] ? compat : "none");
    }
    {   /* CPU */
        DWORD r[4], b[13]; SI_SYSINFO si; char* p;
        typedef void (WINAPI *gsi_t)(SI_SYSINFO*);
        gsi_t gsi = (gsi_t)si_fn("kernel32.dll", "GetNativeSystemInfo");
        memset(b, 0, sizeof b); memset(&si, 0, sizeof si);
        si_cpuid(0x80000000, r);
        if (r[0] >= 0x80000004) { si_cpuid(0x80000002, b); si_cpuid(0x80000003, b + 4); si_cpuid(0x80000004, b + 8); }
        else { si_cpuid(0, r); b[0] = r[1]; b[1] = r[3]; b[2] = r[2]; }
        for (p = (char*)b; *p == ' '; p++) ;
        for (i = si_len(p); i > 0 && p[i - 1] == ' '; i--) p[i - 1] = 0;
        if (gsi) gsi(&si);
        LOG("system:  CPU %s, %u logical processors\r\n", p, si.nproc);
    }
    {   /* memory */
        typedef BOOL (WINAPI *gms_t)(SI_MEMEX*);
        gms_t gms = (gms_t)si_fn("kernel32.dll", "GlobalMemoryStatusEx");
        SI_MEMEX m; memset(&m, 0, sizeof m); m.size = sizeof m;
        if (gms && gms(&m)) LOG("system:  memory %u MB, %u MB free\r\n", si_mb(m.totLo, m.totHi), si_mb(m.availLo, m.availHi));
    }
    {   /* graphics adapters (each once; the one showing the desktop marked) */
        typedef BOOL (WINAPI *edd_t)(const char*, DWORD, SI_DISPDEV*, DWORD);
        edd_t edd = (edd_t)si_fn("user32.dll", "EnumDisplayDevicesA");
        char seen[8][128]; int ns = 0, k, dup;
        SI_DISPDEV dd;
        for (i = 0; edd && i < 16; i++) {
            const char* key;
            char ver[64];
            memset(&dd, 0, sizeof dd); dd.cb = sizeof dd;
            if (!edd(0, i, &dd, 0)) break;
            if (dd.flags & 0x8 /*MIRRORING_DRIVER*/) continue;
            for (dup = 0, k = 0; k < ns; k++) if (si_len(seen[k]) == si_len(dd.str) && si_starts(seen[k], dd.str)) dup = 1;
            if (dup) {   /* another output of an adapter already listed: only note the desktop */
                if (dd.flags & 0x4) LOG("system:  desktop on %s\r\n", dd.str);
                continue;
            }
            if (ns < 8) { for (k = 0; k <= si_len(dd.str) && k < 127; k++) seen[ns][k] = dd.str[k]; seen[ns][127] = 0; ns++; }
            key = dd.key;   /* \Registry\Machine\System\CurrentControlSet\Control\Video\{...}\0000 */
            if (si_starts(key, "\\Registry\\Machine\\")) key += 18;
            ver[0] = 0; num[0] = num[1] = 0;
            si_reg(key, "DriverVersion", ver, sizeof ver, 0);
            if (!si_reg(key, "HardwareInformation.qwMemorySize", 0, 0, num)) si_reg(key, "HardwareInformation.MemorySize", 0, 0, num);
            LOG("system:  graphics %s (%s), driver %s, %u MB video memory%s\r\n", dd.str, si_vendor(dd.id), ver[0] ? ver : "?",
                si_mb(num[0], num[1]), (dd.flags & 0x4) ? ", shows the desktop" : "");
        }
    }
    {   /* display mode of the desktop */
        typedef BOOL (WINAPI *eds_t)(const char*, DWORD, unsigned char*);
        eds_t eds = (eds_t)si_fn("user32.dll", "EnumDisplaySettingsA");
        unsigned char dm[220];
        memset(dm, 0, sizeof dm); *(unsigned short*)(dm + 36) = 156;   /* DEVMODEA.dmSize */
        if (eds && eds(0, 0xFFFFFFFF /*ENUM_CURRENT_SETTINGS*/, dm))
            LOG("system:  display %u x %u, %u-bit, %u Hz\r\n", *(DWORD*)(dm + 108), *(DWORD*)(dm + 112), *(DWORD*)(dm + 104), *(DWORD*)(dm + 120));
    }
    {   /* which DirectDraw and DirectSound the game uses */
        static const char* const dlls[2] = { "ddraw.dll", "dsound.dll" };
        for (i = 0; i < 2; i++) {
            HMODULE m = GetModuleHandleA(dlls[i]);
            const char* what;
            int n, sys;
            if (!m) { LOG("system:  %s not loaded yet\r\n", dlls[i]); continue; }
            s[0] = 0; GetModuleFileNameA(m, s, sizeof s);
            n = si_len(g_dir);
            sys = !(si_len(s) > n && si_starts(s, g_dir));
            what = sys ? "Windows' own"
                 : i == 0 ? (GetModuleHandleA("dxwrapper.dll") ? "DXWrapper" : "not DXWrapper (e.g. DDrawCompat)")
                 : (GetModuleHandleA("dsoal-aldrv.dll") ? "DSOAL" : "not DSOAL");
            wsprintfA(t, "%s", sys ? s : s + n);
            LOG("system:  %s %s%s (%s)\r\n", dlls[i], sys ? "" : "<game>\\", t, what);
        }
    }
}
#endif
