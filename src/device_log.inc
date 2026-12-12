/* device_log.inc - DLL only. [Debug] DeviceLog=1 (ships 0; recording only, nothing on screen changes).

   Phase 0 of docs/LAUNCHER_PLAN.md (questions Q3 and Q4): the renderer's Detect (export 30), which
   the original launcher calls once per renderer to build its device list, and which the game calls
   again at start. For every call we write, to SoulbringerModern\logs\device_<pid>.log:
     - "detect call": the six arguments before the call;
     - "detect returned": the return value, and a hex dump of the first 128 bytes of each argument
       that is a readable pointer (after the call: the list Detect filled in is there).
   Its own file, not the Log=1 log: Log=1 is not needed and its unload summary is the known launcher
   crash (KNOWN_CRASHES #5). The DLL writes nothing else in this mode.

   Hooked from hook_pre (a frame with post_thunk, like g_post) and hook_post (dl_end). */

static DWORD  g_dlArgs[6];
static DWORD  g_dlCountBefore;

/* the caller's list struct (argument 0): its count is the dword at +4 (Detect appends and writes it back) */
static __attribute__((noinline)) DWORD dl_list_count(void) {
    DWORD s = g_dlArgs[0];
    if (s < 0x10000 || !readable((const void*)(s + 4), 4)) return 0xFFFFFFFF;
    return *(const DWORD*)(s + 4);
}
static HANDLE g_dlFile = (HANDLE)-1;
static char   g_dlLine[700];

static __attribute__((noinline)) void dl_write(const char* s) {
    char out[700];
    DWORD w;
    int n = si_mask(s, out, sizeof out);   /* user and computer names hidden, as in every log line */
    if (g_dlFile != (HANDLE)-1 && n > 0) WriteFile(g_dlFile, out, (DWORD)n, &w, 0);
}

/* before the call: the arguments, and the file opened (one per renderer call; the old one closed) */
static __attribute__((noinline)) void dl_begin(const DWORD* a) {
    char p[700];
    int i;
    for (i = 0; i < 6; i++) g_dlArgs[i] = a[i];
    if (g_dlFile != (HANDLE)-1) { CloseHandle(g_dlFile); g_dlFile = (HANDLE)-1; }
    wsprintfA(p, "%sSoulbringerModern", g_dir); CreateDirectoryA(p, 0);
    wsprintfA(p, "%sSoulbringerModern\\logs", g_dir); CreateDirectoryA(p, 0);   /* fail harmlessly if they exist */
    wsprintfA(p, "%sSoulbringerModern\\logs\\device_%u.log", g_dir, GetCurrentProcessId());
    g_dlFile = CreateFileA(p, 0x4 /*FILE_APPEND_DATA*/, 3, 0, 4 /*OPEN_ALWAYS*/, 0x80, 0);
    wsprintfA(g_dlLine, "detect call: args %08X %08X %08X %08X %08X %08X\r\n",
              g_dlArgs[0], g_dlArgs[1], g_dlArgs[2], g_dlArgs[3], g_dlArgs[4], g_dlArgs[5]);
    dl_write(g_dlLine);
    g_dlCountBefore = dl_list_count();
    wsprintfA(g_dlLine, "detect list count before: %u\r\n", g_dlCountBefore);
    dl_write(g_dlLine);
    if (g_dlFile != (HANDLE)-1) FlushFileBuffers(g_dlFile);
}

/* The renderer's own device table (D3d7Lib_orig.dll, found by disassembly 2026-12-11: Detect at
   RVA 0x2810 writes its device data to the table at RVA 0x22460, stride 0x510, and reads a count
   at RVA 0x2598C). The offsets are from the renderer's image base, taken from its module handle. */
#define DL_TABLE_RVA  0x22460
#define DL_TABLE_LEN  0x8000   /* 40 entries x 0x510 = 0x7D00 bytes, rounded up */
#define DL_COUNT_RVA  0x2598C

static __attribute__((noinline)) void dl_table(void) {
    DWORD base = (DWORD)g_orig;   /* the module handle is its image base: address = base + RVA */
    DWORD count = 0, r, b;
    const unsigned char* t;
    char row[120];
    if (!base) return;
    wsprintfA(g_dlLine, "renderer module %08X: table RVA %05X length %04X, count RVA %05X\r\n",
              base, DL_TABLE_RVA, DL_TABLE_LEN, DL_COUNT_RVA);
    dl_write(g_dlLine);
    if (readable((const void*)(base + DL_COUNT_RVA), 4))
        count = *(const DWORD*)(base + DL_COUNT_RVA);
    wsprintfA(g_dlLine, "renderer count dword: %u (%08X)\r\n", count, count);
    dl_write(g_dlLine);
    t = (const unsigned char*)(base + DL_TABLE_RVA);
    if (!readable(t, DL_TABLE_LEN)) {
        dl_write("renderer table: not readable\r\n");
        return;
    }
    for (r = 0; r < DL_TABLE_LEN; r += 16) {
        int k = wsprintfA(row, "  %05X:", DL_TABLE_RVA + r);
        for (b = 0; b < 16; b++) k += wsprintfA(row + k, " %02X", t[r + b]);
        row[k++] = '\r'; row[k++] = '\n'; row[k] = 0;
        dl_write(row);
    }
}

/* the name at the start of each device block this call added (list entries before+1 .. after) */
static __attribute__((noinline)) void dl_names(void) {
    DWORD base = (DWORD)g_orig;
    DWORD after = dl_list_count(), n = 0, i;
    if (after > g_dlCountBefore && after - g_dlCountBefore <= 16) n = after - g_dlCountBefore;
    for (i = 0; i < n; i++) {
        DWORD addr = base + DL_TABLE_RVA + 0x44E0u * i;
        const char* s = (const char*)addr;
        char nm[48];
        int k = 0;
        if (!readable(s, 0x100)) {
            wsprintfA(g_dlLine, "device block %u (list entry %u) at %08X: not readable\r\n", i, g_dlCountBefore + i + 1, addr);
            dl_write(g_dlLine);
            continue;
        }
        while (k < 40 && s[k] >= 32 && s[k] < 127) { nm[k] = s[k]; k++; }
        nm[k] = 0;
        wsprintfA(g_dlLine, "device block %u (list entry %u) at %08X: \"%s\"\r\n", i, g_dlCountBefore + i + 1, addr, nm);
        dl_write(g_dlLine);
        for (k = 0; k < 0x100; k += 16) {            /* the block's header: where the monitor is kept */
            char row[120];
            int j, m = wsprintfA(row, "  +%03X:", k);
            for (j = 0; j < 16; j++) m += wsprintfA(row + m, " %02X", (unsigned char)s[k + j]);
            row[m++] = '\r'; row[m++] = '\n'; row[m] = 0;
            dl_write(row);
        }
    }
}

/* the Detect list's records (0xB4 bytes each, list struct +0 = array, +4 = count): the kind dword at
   +0xB0 (picks the export names, docs/LAUNCHER_PLAN.md 0d step 2) and the device dword at +0x3C (the
   SelectDevice argument), for every record in the list, up to 32 */
static __attribute__((noinline)) void dl_records(void) {
    DWORD s = g_dlArgs[0], arr, count, i;
    if (s < 0x10000 || !readable((const void*)s, 8)) return;
    arr = *(const DWORD*)s;
    count = dl_list_count();
    wsprintfA(g_dlLine, "records: array %08X count %u\r\n", arr, count);
    dl_write(g_dlLine);
    if (arr < 0x10000 || count == 0 || count > 32 || !readable((const void*)arr, count * 0xB4u)) return;
    for (i = 0; i < count; i++) {
        const DWORD* rec = (const DWORD*)(arr + i * 0xB4u);
        wsprintfA(g_dlLine, "record %u (list entry %u): kind +B0 %08X, device +3C %08X\r\n",
                  i, i + 1, rec[0xB0 / 4], rec[0x3C / 4]);
        dl_write(g_dlLine);
    }
}

/* after the call: the return value and the arguments' first 128 bytes */
static __attribute__((noinline)) void dl_end(DWORD ret) {
    int i, r, b;
    wsprintfA(g_dlLine, "detect returned %u (%08X)\r\n", ret, ret);
    dl_write(g_dlLine);
    wsprintfA(g_dlLine, "detect list count after: %u (before %u)\r\n", dl_list_count(), g_dlCountBefore);
    dl_write(g_dlLine);
    for (i = 0; i < 6; i++) {
        const unsigned char* p = (const unsigned char*)g_dlArgs[i];
        if (g_dlArgs[i] < 0x10000 || !readable(p, 128)) {
            wsprintfA(g_dlLine, "arg %d %08X: not a readable pointer\r\n", i, g_dlArgs[i]);
            dl_write(g_dlLine);
            continue;
        }
        wsprintfA(g_dlLine, "arg %d %08X: 128 bytes\r\n", i, g_dlArgs[i]);
        dl_write(g_dlLine);
        for (r = 0; r < 128; r += 16) {
            char row[120];
            int k = wsprintfA(row, "  %03X:", r);
            for (b = 0; b < 16; b++) k += wsprintfA(row + k, " %02X", p[r + b]);
            row[k++] = '\r'; row[k++] = '\n'; row[k] = 0;
            dl_write(row);
        }
    }
    dl_names();
    dl_records();
    dl_table();
    if (g_dlFile != (HANDLE)-1) { FlushFileBuffers(g_dlFile); }
}
