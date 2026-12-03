/* renderlog: a logging proxy for Soulbringer's renderer plug-ins (D3d6Lib.dll or D3d7Lib.dll).
 *
 * Built twice from this file (tools/renderlog/build.sh): as D3d6Lib.dll with the 54 exports of
 * the DX6 renderer and as D3d7Lib.dll with the 76 of the DX7 one. Every call is forwarded
 * unchanged to the target (default <name>_orig.dll next to this DLL; RenderLog.ini [RenderLog]
 * Target=... can name another, e.g. Soulbringer Modern's proxy). Nothing on screen changes.
 * Both builds write the same log format, so a DX6 and a DX7 session on the same save can be
 * compared line by line: what the renderer reports to the game, which game code calls which
 * renderer function, frame timing, memory, and access violations (with the last calls).
 *
 * Log: <game folder>\RenderLog_<name>_<exe>_<pid>.log, appended (the game loads the renderer
 * more than once per run). No C runtime, like Soulbringer Modern.
 */
typedef unsigned int   DWORD;
typedef int            BOOL;
typedef void*          HANDLE;
typedef void*          HMODULE;
typedef void*          FARPROC;
#define WINAPI __stdcall
typedef struct { unsigned short y, mo, dow, d, h, mi, s, ms; } SYSTIME_;
typedef struct { DWORD lo; int hi; } LI_;
typedef struct { void* base; void* allocBase; DWORD allocProt; DWORD size; DWORD state; DWORD prot; DWORD type; } MBI_;
typedef struct { DWORD code, flags; void* next; void* addr; DWORD nparams; DWORD info[15]; } EXREC_;
typedef struct { EXREC_* rec; unsigned char* ctx; } EXPTRS_;
__declspec(dllimport) HMODULE WINAPI LoadLibraryA(const char*);
__declspec(dllimport) BOOL    WINAPI FreeLibrary(HMODULE);
__declspec(dllimport) FARPROC WINAPI GetProcAddress(HMODULE, const char*);
__declspec(dllimport) DWORD   WINAPI GetModuleFileNameA(HMODULE, char*, DWORD);
__declspec(dllimport) HMODULE WINAPI GetModuleHandleA(const char*);
__declspec(dllimport) HANDLE  WINAPI CreateFileA(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL    WINAPI WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
__declspec(dllimport) BOOL    WINAPI FlushFileBuffers(HANDLE);
__declspec(dllimport) BOOL    WINAPI CloseHandle(HANDLE);
__declspec(dllimport) DWORD   WINAPI GetTickCount(void);
__declspec(dllimport) DWORD   WINAPI GetCurrentThreadId(void);
__declspec(dllimport) DWORD   WINAPI GetCurrentProcessId(void);
__declspec(dllimport) BOOL    WINAPI IsBadReadPtr(const void*, DWORD);
__declspec(dllimport) BOOL    WINAPI QueryPerformanceCounter(LI_*);
__declspec(dllimport) BOOL    WINAPI QueryPerformanceFrequency(LI_*);
__declspec(dllimport) DWORD   WINAPI VirtualQuery(const void*, MBI_*, DWORD);
__declspec(dllimport) void    WINAPI GetLocalTime(SYSTIME_*);
__declspec(dllimport) unsigned WINAPI GetPrivateProfileIntA(const char*, const char*, int, const char*);
__declspec(dllimport) DWORD   WINAPI GetPrivateProfileStringA(const char*, const char*, const char*, char*, DWORD, const char*);
__declspec(dllimport) void*   WINAPI AddVectoredExceptionHandler(DWORD, void*);
__declspec(dllimport) DWORD   WINAPI RemoveVectoredExceptionHandler(void*);
__declspec(dllimport) void    WINAPI ExitProcess(DWORD);
__declspec(dllimport) int     WINAPI MessageBoxA(void*, const char*, const char*, DWORD);
__declspec(dllimport) int __cdecl wsprintfA(char*, const char*, ...);

#include "rl_stubs.h"

/* ---------------------------------------------------------------- state */

static HMODULE g_self, g_target;
static FARPROC g_fn[NFUNC];
static int     g_inited, g_dead;
static DWORD   g_mainThread;
static HANDLE  g_log = (HANDLE)-1;
static char    g_dir[300], g_exeName[80];
static DWORD   g_perUs;                 /* QueryPerformanceCounter ticks per microsecond (0 = use GetTickCount) */
static DWORD   g_interval = 10000;      /* ms between summaries */
static void*   g_veh;

/* function kinds */
enum { K_HOT = 0, K_FRAME = 1, K_SETUP = 2, K_STATE = 3 };
static unsigned char g_kind[NFUNC];
static int     g_idxFlip = -1, g_idxStartScene = -1, g_idxEndScene = -1, g_idxCreate = -1, g_idxDestroyAll = -1;

/* totals */
static DWORD   g_calls[NFUNC], g_otherThread[NFUNC], g_detail[NFUNC];
static DWORD   g_timeMs[NFUNC], g_timeUs[NFUNC], g_maxUs[NFUNC];

/* (function, caller) pairs: which game code calls which renderer function */
#define MAXPAIR 8192
static struct { DWORD caller; unsigned short idx, used; DWORD calls; } g_pair[MAXPAIR];
static int     g_npair, g_pairFull;

/* (function, a0, a1, return) triples for render states and setup queries */
#define MAXTRIP 4096
static struct { DWORD a0, a1, ret; unsigned short idx, used; } g_trip[MAXTRIP];
static int     g_ntrip, g_tripPerFunc[NFUNC];

/* frame timing, per interval */
static DWORD   g_lastFlip, g_haveFlip, g_ivStart, g_ivFrames, g_ivSum, g_ivMin, g_ivMax, g_ivHist[9];
static DWORD   g_ivFlipUs, g_ivSceneUs, g_sceneStart, g_ivArg[3], g_frames;
static DWORD   g_ivCalls[NFUNC];
static const DWORD g_histEdge[8] = { 4000, 8000, 12000, 15500, 17500, 25000, 40000, 100000 };

/* call stack for the post-call thunk */
#define MAXDEPTH 32
typedef struct { DWORD ret, start; unsigned short idx; unsigned char dump; DWORD a[6]; unsigned char before[4][64]; unsigned char had[4]; } Frame;
static Frame   g_stack[MAXDEPTH];
static int     g_depth;

/* the last calls, written out on an access violation */
#define RING 48
static struct { DWORD tick, caller, a0, a1, a2; unsigned short idx; } g_ring[RING];
static int     g_ringPos;
static int     g_nExc;

/* argument checks on the drawing calls (2026-12-02): what the DX6 renderer checks and DX7 does
   not (count >= 0, material -1..0xFF, inside a frame), plus: bucket range, a material that was
   never created, a Commit for more than its Add asked for, and an Add whose vertex pointer is
   not writable for the vertices the game will write */
enum { C_COUNT, C_MATERIAL, C_BUCKET, C_SCENE, C_UNCREATED, C_OVERCOMMIT, C_BUFFER, C_NREASON };
static const char* const g_chkName[C_NREASON] = { "count < 0 or > 20000", "material outside -1..0xFF", "bucket outside 0..15",
    "outside StartScene..EndScene", "material never created", "commit more than added", "vertex pointer not writable" };
static unsigned char g_chkAdd[NFUNC], g_chkCommit[NFUNC], g_chkType[NFUNC], g_chkPlain[NFUNC];  /* type 1 tri, 2 strip, 3 line, 4 dot */
static DWORD   g_chkTotal[C_NREASON], g_chkIv;
static unsigned char g_created[0x400 / 8];
static int     g_inScene;
static int     g_added[5][16][0x102];          /* the last Add's count per type, bucket, material+1 (-1 = none pending) */
#define MAXCHK 512
static struct { DWORD caller; unsigned short idx; unsigned char reason, used; DWORD n; } g_chk[MAXCHK];
static DWORD   g_wrBase, g_wrEnd;              /* the last region seen writable (VirtualQuery cache) */

/* ---------------------------------------------------------------- log */

static char g_out[16384]; static int g_outLen; static char g_line[1024];
static void flush(void) {
    DWORD w;
    if (g_outLen && g_log != (HANDLE)-1) WriteFile(g_log, g_out, (DWORD)g_outLen, &w, 0);
    g_outLen = 0;
}
static void put(const char* s) {
    while (*s) { if (g_outLen >= (int)sizeof(g_out)) flush(); g_out[g_outLen++] = *s++; }
}
#define LOG(...) do { wsprintfA(g_line, __VA_ARGS__); put(g_line); } while (0)

static DWORD now_us(void) {
    if (g_perUs) { LI_ t; QueryPerformanceCounter(&t); return t.lo / g_perUs; }   /* wraps every ~7 min at 10 MHz: only differences are used */
    return GetTickCount() * 1000;
}
/* differences of now_us() that survive the 32-bit wrap of the counter's low part */
static DWORD us_since(DWORD start) {
    if (g_perUs) { LI_ t; QueryPerformanceCounter(&t); return (t.lo - start * g_perUs) / g_perUs; }
    return GetTickCount() * 1000 - start;
}

/* readable without touching the memory: IsBadReadPtr probes by faulting, which the exception
   recorder below would see as an access violation */
static int readable1(DWORD p) {
    MBI_ m; DWORD pr;
    if (p < 0x10000 || !VirtualQuery((const void*)p, &m, sizeof(m)) || m.state != 0x1000) return 0;
    pr = m.prot & 0xFF;
    if (m.prot & 0x100) return 0;                       /* PAGE_GUARD */
    return pr == 0x02 || pr == 0x04 || pr == 0x08 || pr == 0x20 || pr == 0x40 || pr == 0x80;
}
static int readable(DWORD p, DWORD n) { return readable1(p) && (n <= 1 || readable1(p + n - 1)); }

static void hexdump(const char* label, const unsigned char* b, int n) {
    int i; char* o = g_line;
    o += wsprintfA(o, "      %s", label);
    for (i = 0; i < n; i++) o += wsprintfA(o, "%s%02X", (i & 3) ? "" : " ", b[i]);
    o += wsprintfA(o, "  |");
    for (i = 0; i < n; i++) *o++ = (b[i] >= 32 && b[i] < 127) ? (char)b[i] : '.';
    *o++ = '|'; *o++ = '\r'; *o++ = '\n'; *o = 0;
    put(g_line);
}

static void memstat(DWORD* freeMb, DWORD* largestMb) {
    MBI_ m; DWORD a = 0x10000, fr = 0, big = 0;
    while (a < 0x7FFF0000 && VirtualQuery((const void*)a, &m, sizeof(m))) {
        if (m.state == 0x10000) { fr += m.size >> 10; if (m.size > big) big = m.size; }
        if (a + m.size <= a) break;
        a = (DWORD)m.base + m.size;
    }
    *freeMb = fr >> 10; *largestMb = big >> 20;
}

static const char* mem_state(DWORD p, char* buf) {
    MBI_ m;
    if (!VirtualQuery((const void*)p, &m, sizeof(m))) return "?";
    wsprintfA(buf, "%s prot %X type %X region %08X+%X alloc %08X",
              m.state == 0x1000 ? "committed" : m.state == 0x2000 ? "reserved" : m.state == 0x10000 ? "FREE" : "?",
              m.prot, m.type, (DWORD)m.base, m.size, (DWORD)m.allocBase);
    return buf;
}

static void module_of(DWORD p, char* buf) {
    MBI_ m; char path[300]; int k, s = 0, n;
    buf[0] = 0;
    if (!VirtualQuery((const void*)p, &m, sizeof(m)) || !m.allocBase) { wsprintfA(buf, "?"); return; }
    n = (int)GetModuleFileNameA((HMODULE)m.allocBase, path, sizeof(path));
    if (n <= 0) { wsprintfA(buf, "(no module, alloc %08X)", (DWORD)m.allocBase); return; }
    for (k = 0; k < n; k++) if (path[k] == '\\') s = k + 1;
    wsprintfA(buf, "%s+%X", path + s, p - (DWORD)m.allocBase);
}

/* likely return addresses on the stack (values pointing into executable code of a module): which code led here */
static void stack_codes(DWORD sp, int max) {
    DWORD v; int i, n = 0; MBI_ m; char st[360];
    LOG("    stack, code addresses:\r\n");
    for (i = 0; i < 512 && n < max; i++) {
        if (!readable(sp + i * 4, 4)) break;
        v = *(DWORD*)(sp + i * 4);
        if (v < 0x10000 || !VirtualQuery((const void*)v, &m, sizeof(m)) || m.state != 0x1000 || m.type != 0x1000000) continue;
        if (!((m.prot & 0xFF) == 0x10 || (m.prot & 0xFF) == 0x20 || (m.prot & 0xFF) == 0x40 || (m.prot & 0xFF) == 0x80)) continue;
        module_of(v, st);
        LOG("      [esp+%03X] %08X = %s\r\n", i * 4, v, st);
        n++;
    }
}

/* ---------------------------------------------------------------- the AI node table watch (KNOWN_CRASHES #1)
 * ai.dll's path-finding object is [ai + 0xB8460] (image 0x100B8460); its node pointer table is
 * object+0x4C, the number of nodes in use object+0x54, the search's snapshot of it object+0x74.
 * The crash reads table[586], the last entry, and finds a small number there instead of a node.
 * Every frame (StartScene) the table is checked, and the CPU's debug registers watch four slots
 * for writes: the last used (used-1), the next (used), the snapshot's last (count-1) and a fixed
 * index ([section] WatchIndex, default 586). A write of a bad value (not 0, and below 0x10000 or
 * not readable memory) is logged with the writing code and its callers; every code address that
 * writes a watched slot is listed once. The debug registers are set from inside our own
 * exception handler (an int3 in rl_arm_site), since a thread cannot set its own directly. */
static int     g_watchOn = 1, g_watchIndex = 586;
static char    g_aiName[64] = "ai.dll";
static DWORD   g_aiObjRva = 0xB8460, g_aiSigRva = 0x333B0, g_aiSig = 1;
static DWORD   g_ai, g_aiChecked, g_aiBadBuild;
static DWORD   g_watch[4], g_watchSet[4], g_watchTable, g_watchUsed, g_watchCnt;
static DWORD   g_wpHits, g_wpBad, g_tabBadLogged, g_lastBadIdx = 0xFFFFFFFF, g_lastBadVal;
#define MAXWR 64
static struct { DWORD eip, n, bad; } g_wr[MAXWR];
static const unsigned char g_aiSigBytes[14] = { 0x8B,0x41,0x54, 0x8B,0x51,0x4C, 0x56, 0x8B,0x74,0x24,0x08, 0x89,0x34,0x82 };

void rl_arm(void);
static void dump_ring(void);
__asm__(".text\n.globl _rl_arm\n_rl_arm:\n.globl _rl_arm_site\n_rl_arm_site:\n  int3\n  ret\n");
extern char rl_arm_site[];

static int bad_node(DWORD v) { return v != 0 && (v < 0x10000 || !readable1(v)); }

static void arm_watch(void) {                 /* only on the main thread, outside the handler */
    int i, same = 1;
    for (i = 0; i < 4; i++) if (g_watch[i] != g_watchSet[i]) same = 0;
    if (same) return;
    rl_arm();                                 /* the handler copies g_watch into the debug registers */
}

static void ai_tick(void) {
    DWORD obj, tab, used, cnt, i, n;
    if (!g_watchOn) return;
    if (!g_ai) {
        g_ai = (DWORD)GetModuleHandleA(g_aiName);
        if (!g_ai) return;
        if (g_aiSig) {
            const unsigned char* p = (const unsigned char*)(g_ai + g_aiSigRva);
            for (i = 0; i < 14; i++) if (!readable1((DWORD)(p + i)) || p[i] != g_aiSigBytes[i]) { g_aiBadBuild = 1; break; }
        }
        LOG("ai watch: %s at %08X%s; object pointer at +%X, watching index %d\r\n", g_aiName, g_ai,
            g_aiBadBuild ? " - NOT the expected build, watch off" : "", g_aiObjRva, g_watchIndex);
        flush();
    }
    if (g_aiBadBuild || !readable(g_ai + g_aiObjRva, 4)) return;
    obj = *(DWORD*)(g_ai + g_aiObjRva);
    if (!readable(obj, 0x94)) { g_watch[0] = g_watch[1] = g_watch[2] = g_watch[3] = 0; arm_watch(); return; }
    tab = *(DWORD*)(obj + 0x4C); used = *(DWORD*)(obj + 0x54); cnt = *(DWORD*)(obj + 0x74);
    if (used > 3000 || cnt > 3000 || !readable(tab, 4)) return;
    if (tab != g_watchTable || used != g_watchUsed || cnt != g_watchCnt) {
        if (g_aiChecked < 40) LOG("ai watch: object %08X table %08X used %u count %u (frame %u)\r\n", obj, tab, used, cnt, g_frames);
        g_aiChecked++;
        g_watchTable = tab; g_watchUsed = used; g_watchCnt = cnt;
    }
    n = used > cnt ? used : cnt;
    if (readable(tab, n * 4 + 4)) for (i = 0; i < n; i++) {
        DWORD v = *(DWORD*)(tab + i * 4);
        if (bad_node(v) && (i != g_lastBadIdx || v != g_lastBadVal) && g_tabBadLogged < 50) {
            LOG("AI TABLE: entry %u = %08X is not a node (used %u, count %u, frame %u, tick %u)\r\n", i, v, used, cnt, g_frames, GetTickCount());
            g_lastBadIdx = i; g_lastBadVal = v; g_tabBadLogged++; flush();
        }
    }
    g_watch[0] = used ? tab + (used - 1) * 4 : 0;
    g_watch[1] = used < 3000 ? tab + used * 4 : 0;
    g_watch[2] = cnt && cnt != used ? tab + (cnt - 1) * 4 : 0;
    g_watch[3] = g_watchIndex >= 0 && g_watchIndex < 3000 ? tab + (DWORD)g_watchIndex * 4 : 0;
    arm_watch();
}

static void watch_hit(unsigned char* c, DWORD dr6) {
    DWORD eip = *(DWORD*)(c + 0xB8);
    int i, k;
    for (i = 0; i < 4; i++) if ((dr6 & (1u << i)) && g_watchSet[i]) {
        DWORD a = g_watchSet[i], v = readable(a, 4) ? *(DWORD*)a : 0xFFFFFFFF, slot = g_watchTable ? (a - g_watchTable) / 4 : 0;
        int bad = bad_node(v), fresh = 0;
        g_wpHits++;
        for (k = 0; k < MAXWR; k++) {
            if (g_wr[k].eip == eip) { g_wr[k].n++; g_wr[k].bad += bad; break; }
            if (!g_wr[k].eip) { g_wr[k].eip = eip; g_wr[k].n = 1; g_wr[k].bad = bad; fresh = 1; break; }
        }
        if (fresh) { char m[360]; module_of(eip, m); LOG("WATCH: new writer %08X = %s wrote %08X to slot %u (frame %u)\r\n", eip, m, v, slot, g_frames); }
        if (bad) {
            char m[360];
            g_wpBad++;
            if (g_wpBad <= 20) {
                module_of(eip, m);
                LOG("\r\n######## WATCH: BAD VALUE %08X written to node table slot %u (table %08X, used %u, count %u), frame %u, tick %u\r\n",
                    v, slot, g_watchTable, g_watchUsed, g_watchCnt, g_frames, GetTickCount());
                LOG("    by the instruction before %08X = %s\r\n", eip, m);
                LOG("    eax %08X ebx %08X ecx %08X edx %08X esi %08X edi %08X ebp %08X esp %08X\r\n",
                    *(DWORD*)(c + 0xB0), *(DWORD*)(c + 0xA4), *(DWORD*)(c + 0xAC), *(DWORD*)(c + 0xA8),
                    *(DWORD*)(c + 0xA0), *(DWORD*)(c + 0x9C), *(DWORD*)(c + 0xB4), *(DWORD*)(c + 0xC4));
                if (readable(*(DWORD*)(c + 0xC4), 64)) hexdump("[esp]  ", (const unsigned char*)*(DWORD*)(c + 0xC4), 64);
                if (g_ai && readable(g_ai + 0xB854C, 4)) {
                    DWORD xn = *(DWORD*)(g_ai + 0xB854C);
                    LOG("    ai extra node [ai+B854C] = %08X\r\n", xn);
                    if (readable(xn, 48)) hexdump("extra: ", (const unsigned char*)xn, 48);
                }
                if (g_ai && readable(g_ai + g_aiObjRva, 4)) LOG("    ai globals: object [ai+%X] = %08X, extra node [ai+B854C] = %08X; watch: %u writes, %u bad\r\n",
        g_aiObjRva, *(DWORD*)(g_ai + g_aiObjRva), readable(g_ai + 0xB854C, 4) ? *(DWORD*)(g_ai + 0xB854C) : 0, g_wpHits, g_wpBad);
    stack_codes(*(DWORD*)(c + 0xC4), 16);
                dump_ring();
                flush();
                if (g_log != (HANDLE)-1) FlushFileBuffers(g_log);
            }
        }
    }
}

static void watch_report(void) {
    int k; char m[360];
    if (!g_ai) return;
    LOG("  ai watch: %u writes to watched slots, %u bad; writers:", g_wpHits, g_wpBad);
    for (k = 0; k < MAXWR && g_wr[k].eip; k++) { module_of(g_wr[k].eip, m); LOG(" %s x%u%s", m, g_wr[k].n, g_wr[k].bad ? " (BAD)" : ""); }
    LOG("\r\n");
}

/* ---------------------------------------------------------------- access violations */

static void dump_ring(void) {
    int i, k;
    LOG("    last %d renderer calls (oldest first):\r\n", RING);
    for (i = 0; i < RING; i++) {
        k = (g_ringPos + i) % RING;
        if (!g_ring[k].tick) continue;
        LOG("      %10u %-26s from %08X  %08X %08X %08X\r\n", g_ring[k].tick, g_names[g_ring[k].idx], g_ring[k].caller,
            g_ring[k].a0, g_ring[k].a1, g_ring[k].a2);
    }
}

static long WINAPI veh(EXPTRS_* e) {
    DWORD code = e->rec->code, ip = (DWORD)e->rec->addr;
    unsigned char* c = e->ctx;
    char mod[360], st[160];
    static int busy;
    if (code == 0x80000003 && ip == (DWORD)rl_arm_site) {      /* our own int3: load the watch into the debug registers */
        DWORD dr7 = 0; int i;
        for (i = 0; i < 4; i++) {
            *(DWORD*)(c + 4 + 4 * i) = g_watch[i];
            if (g_watch[i]) dr7 |= (1u << (2 * i)) | (1u << (16 + 4 * i)) | (3u << (18 + 4 * i));   /* local enable, break on write, 4 bytes */
            g_watchSet[i] = g_watch[i];
        }
        *(DWORD*)(c + 0x18) = dr7;
        *(DWORD*)(c + 0x14) = 0;
        *(DWORD*)c |= 0x00010010;               /* CONTEXT_DEBUG_REGISTERS */
        *(DWORD*)(c + 0xB8) = ip + 1;           /* past the int3 */
        return -1;                              /* EXCEPTION_CONTINUE_EXECUTION */
    }
    if (code == 0x80000004) {                   /* single step / hardware breakpoint */
        DWORD dr6 = *(DWORD*)(c + 0x14);
        if (!(dr6 & 0xF) || busy) return 0;
        busy = 1;
        watch_hit(c, dr6);
        *(DWORD*)(c + 0x14) = 0;
        *(DWORD*)c |= 0x00010010;
        busy = 0;
        return -1;
    }
    if (code != 0xC0000005 || g_nExc >= 30 || g_log == (HANDLE)-1 || busy) return 0;   /* only access violations, and not forever */
    module_of(ip, mod);
    {   /* probes inside Windows (IsBadReadPtr and the like, used by other DLLs) fault on purpose: skip them */
        const char* m = mod;
        if ((m[0] == 'K' || m[0] == 'k') && (m[1] == 'E' || m[1] == 'e') && (m[2] == 'R' || m[2] == 'r') && (m[3] == 'N' || m[3] == 'n')) return 0;
        if ((m[0] == 'n' || m[0] == 'N') && (m[1] == 't' || m[1] == 'T') && (m[2] == 'd' || m[2] == 'D') && (m[3] == 'l' || m[3] == 'L')) return 0;
    }
    busy = 1;
    g_nExc++;
    LOG("\r\n!!!!!!!! ACCESS VIOLATION #%d, tick %u, thread %u%s: at %08X = %s\r\n", g_nExc, GetTickCount(), GetCurrentThreadId(),
        GetCurrentThreadId() == g_mainThread ? " (main)" : "", ip, mod);
    if (e->rec->nparams >= 2) LOG("    %s address %08X: %s\r\n", e->rec->info[0] == 0 ? "read" : e->rec->info[0] == 1 ? "write" : "execute",
                                  e->rec->info[1], mem_state(e->rec->info[1], st));
    LOG("    eax %08X ebx %08X ecx %08X edx %08X esi %08X edi %08X ebp %08X esp %08X\r\n",
        *(DWORD*)(c + 0xB0), *(DWORD*)(c + 0xA4), *(DWORD*)(c + 0xAC), *(DWORD*)(c + 0xA8),
        *(DWORD*)(c + 0xA0), *(DWORD*)(c + 0x9C), *(DWORD*)(c + 0xB4), *(DWORD*)(c + 0xC4));
    LOG("    edi %08X: %s\r\n", *(DWORD*)(c + 0x9C), mem_state(*(DWORD*)(c + 0x9C), st));
    LOG("    ebp %08X: %s\r\n", *(DWORD*)(c + 0xB4), mem_state(*(DWORD*)(c + 0xB4), st));
    {   /* what the registers point at, and the top of the stack (the faulting function's arguments) */
        static const struct { const char* n; int off; } R[] = { {"esi", 0xA0}, {"ebx", 0xA4}, {"ecx", 0xAC}, {"eax", 0xB0}, {"ebp", 0xB4}, {"esp", 0xC4} };
        int i, j; char lb[40];
        for (i = 0; i < 6; i++) {
            DWORD p = *(DWORD*)(c + R[i].off);
            if (!readable(p, 128)) continue;
            for (j = 0; j < 128; j += 64) { wsprintfA(lb, "[%s+%02X]", R[i].n, j); hexdump(lb, (const unsigned char*)(p + j), 64); }
        }
    }
    {   /* ai.dll + 0x32B54 (KNOWN_CRASHES #1): the path-finding object in esi: node count +0x74,
           node pointer table +0x4C, positions +0x50; the index that was looked up is in edx */
        char m2[360]; module_of(ip, m2);
        if (m2[0] == 'a' && m2[1] == 'i' && m2[2] == '.') {
            DWORD o = *(DWORD*)(c + 0xA0), idx = *(DWORD*)(c + 0xA8), cnt, tab, k;
            if (readable(o + 0x74, 4) && readable(o + 0x4C, 4)) {
                cnt = *(DWORD*)(o + 0x74); tab = *(DWORD*)(o + 0x4C);
                LOG("    ai object %08X: node count %u (0x%X), node table %08X (%s); edx (index) %u, ecx %d\r\n", o, cnt, cnt, tab,
                    mem_state(tab, st), idx, (int)*(DWORD*)(c + 0xAC));
                if (readable(tab, 4)) {
                    LOG("    table[0..3]:");
                    for (k = 0; k < 4; k++) if (readable(tab + k * 4, 4)) LOG(" %08X", *(DWORD*)(tab + k * 4));
                    if (cnt && readable(tab + (cnt - 1) * 4, 4)) LOG("  table[count-1] %08X", *(DWORD*)(tab + (cnt - 1) * 4));
                    if (readable(tab + idx * 4, 4)) LOG("  table[edx] %08X", *(DWORD*)(tab + idx * 4));
                    LOG("\r\n");
                }
            }
        }
    }
    stack_codes(*(DWORD*)(c + 0xC4), 16);
    dump_ring();
    flush();
    if (g_log != (HANDLE)-1) FlushFileBuffers(g_log);
    busy = 0;
    return 0;   /* EXCEPTION_CONTINUE_SEARCH: the game (or GOG's catcher) handles it as before */
}

/* ---------------------------------------------------------------- summaries */

static void interval_report(const char* why) {
    DWORD fr, big, el = GetTickCount() - g_ivStart, i;
    char line[600]; char* o = line;
    memstat(&fr, &big);
    if (g_ivFrames) {
        DWORD fps10 = el ? g_ivFrames * 10000 / el : 0;
        LOG("frames: %s, %u frames in %u ms = %u.%u fps; frame us min %u avg %u max %u; present (EndScene+FlipScene) avg %u us; scene build avg %u us; FlipScene arg 0/1/other %u/%u/%u\r\n",
            why, g_ivFrames, el, fps10 / 10, fps10 % 10, g_ivMin, g_ivSum / g_ivFrames, g_ivMax,
            g_ivFlipUs / g_ivFrames, g_ivSceneUs / g_ivFrames, g_ivArg[0], g_ivArg[1], g_ivArg[2]);
        LOG("  frame ms <4 <8 <12 <15.5 <17.5 <25 <40 <100 >=100: %u %u %u %u %u %u %u %u %u\r\n",
            g_ivHist[0], g_ivHist[1], g_ivHist[2], g_ivHist[3], g_ivHist[4], g_ivHist[5], g_ivHist[6], g_ivHist[7], g_ivHist[8]);
    } else LOG("frames: %s, none in %u ms\r\n", why, el);
    LOG("  checks: %u argument problems in this interval%s\r\n", g_chkIv, g_chkIv ? " (CHECK lines above)" : "");
    watch_report();
    g_chkIv = 0;
    o += wsprintfA(o, "  calls:");
    for (i = 0; i < NFUNC; i++) if (g_ivCalls[i]) {
        if (o - line > 480) { *o++ = '\r'; *o++ = '\n'; *o = 0; put(line); o = line; o += wsprintfA(o, "        "); }
        o += wsprintfA(o, " %s=%u", g_names[i], g_ivCalls[i]);
    }
    *o++ = '\r'; *o++ = '\n'; *o = 0; put(line);
    LOG("  memory: free %u MB, largest free block %u MB\r\n", fr, big);
    g_ivStart = GetTickCount(); g_ivFrames = g_ivSum = g_ivMax = g_ivFlipUs = g_ivSceneUs = 0; g_ivMin = 0xFFFFFFFF;
    for (i = 0; i < 9; i++) g_ivHist[i] = 0;
    for (i = 0; i < 3; i++) g_ivArg[i] = 0;
    for (i = 0; i < NFUNC; i++) g_ivCalls[i] = 0;
    flush();
}

static void final_report(void) {
    int i, k;
    interval_report("unload");
    LOG("\r\ntotals (calls, time in the renderer, longest call; calls from other threads):\r\n");
    for (i = 0; i < NFUNC; i++) if (g_calls[i] || g_otherThread[i]) {
        LOG("  %-28s %9u calls %7u ms  max %7u us", g_names[i], g_calls[i], g_timeMs[i], g_maxUs[i]);
        if (g_otherThread[i]) LOG("  + %u from other threads", g_otherThread[i]);
        put("\r\n");
    }
    LOG("\r\ncallers (renderer function <- game code address: calls)%s:\r\n", g_pairFull ? " [table full, some missing]" : "");
    for (i = 0; i < NFUNC; i++) for (k = 0; k < MAXPAIR; k++)
        if (g_pair[k].used && g_pair[k].idx == i) LOG("  %-28s <- %08X: %u\r\n", g_names[i], g_pair[k].caller, g_pair[k].calls);
    LOG("\r\nargument checks (all session):\r\n");
    for (i = 0; i < C_NREASON; i++) LOG("  %-34s %u\r\n", g_chkName[i], g_chkTotal[i]);
    for (k = 0; k < MAXCHK; k++) if (g_chk[k].used)
        LOG("  %-34s %-24s from %08X: %u\r\n", g_chkName[g_chk[k].reason], g_names[g_chk[k].idx], g_chk[k].caller, g_chk[k].n);
    LOG("\r\nframes in all: %u\r\n", g_frames);
    flush();
}

/* ---------------------------------------------------------------- init */

static int is(const char* a, const char* b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static int starts(const char* a, const char* p) { while (*p && *a == *p) { a++; p++; } return !*p; }

static void classify(void) {
    int i;
    for (i = 0; i < NFUNC; i++) {
        const char* n = g_names[i];
        if (n[0] == '?') n++;                                   /* the C++ names of D3d6Lib */
        if (is(n, "StartScene") || is(n, "StartFrame") || is(n, "EndFrame") || is(n, "EndScene") || is(n, "FlipScene") ||
            is(n, "RenderAllBuffers") || starts(n, "BufferLock") || starts(n, "BufferUnLock")) g_kind[i] = K_FRAME;
        else if (starts(n, "Add") || starts(n, "Commit") || starts(n, "DirectCommit") || is(n, "OverWriteTexture") || is(n, "CreateTexture") ||
                 starts(n, "Lock") || starts(n, "UnLock") || (starts(n, "Get") && !is(n, "GetStatusData") && !is(n, "GetDllDescription")) ||
                 starts(n, "Return") || starts(n, "SetLight") || is(n, "SetCurrentLights") || starts(n, "SetLocal") || starts(n, "SetWorld") ||
                 starts(n, "SetView")) g_kind[i] = K_HOT;
        else if (starts(n, "RenderState") || is(n, "SetMaterial") || is(n, "SetFog")) g_kind[i] = K_STATE;
        else g_kind[i] = K_SETUP;
        {   /* drawing calls: the Add and Commit functions of Tri, TriStrip, Line, Dot, with or without ToOrderTable */
            const char* r = 0;
            if (starts(n, "Add")) { g_chkAdd[i] = 1; r = n + 3; }
            else if (starts(n, "Commit") && !starts(n, "CommitPrim") && !starts(n, "CommitIndexed")) { g_chkCommit[i] = 1; r = n + 6; }
            if (r) {
                g_chkType[i] = starts(r, "TriStrip") ? 2 : starts(r, "Tri") ? 1 : starts(r, "Line") ? 3 : starts(r, "Dot") ? 4 : 0;
                if (!g_chkType[i]) g_chkAdd[i] = g_chkCommit[i] = 0;                 /* AddPrim, AddLight, ...: not checked */
                g_chkPlain[i] = !(is(r, "TriToOrderTable") || is(r, "TriStripToOrderTable") || is(r, "LineToOrderTable") || is(r, "DotToOrderTable") ||
                                  starts(r, "TriStripToOrderTable@"));
            }
        }
        if (is(n, "FlipScene")) g_idxFlip = i;
        if (is(n, "CreateTexture")) g_idxCreate = i;
        if (is(n, "DestroyAllTextures")) g_idxDestroyAll = i;
        if (is(n, "StartScene")) g_idxStartScene = i;
        if (is(n, "EndScene")) g_idxEndScene = i;
    }
}

static void init(void) {
    char path[300], ini[320], tgt[300], tmp[320], exe[300];
    int i, s = 0, n;
    LI_ f;
    g_inited = 1;
    n = (int)GetModuleFileNameA(g_self, path, sizeof(path));
    for (i = 0; i < n; i++) if (path[i] == '\\') s = i + 1;
    for (i = 0; i < s && i < (int)sizeof(g_dir) - 1; i++) g_dir[i] = path[i];
    g_dir[i] = 0;
    /* one section per renderer: both loggers sit in the same folders and read the same file
       (2026-12-02: a shared [RenderLog] Target sent the DX6 logger to the DX7 renderer) */
    wsprintfA(ini, "%sRenderLog.ini", g_dir);
    GetPrivateProfileStringA(RL_LIBNAME, "Target", RL_LIBNAME "_orig.dll", tgt, sizeof(tgt), ini);
    g_interval = GetPrivateProfileIntA(RL_LIBNAME, "Interval", 10, ini) * 1000;
    g_watchOn = (int)GetPrivateProfileIntA(RL_LIBNAME, "Watch", 1, ini);
    g_watchIndex = (int)GetPrivateProfileIntA(RL_LIBNAME, "WatchIndex", 586, ini);
    GetPrivateProfileStringA(RL_LIBNAME, "AiModule", "ai.dll", g_aiName, sizeof(g_aiName), ini);   /* test hooks: the module, */
    g_aiObjRva = GetPrivateProfileIntA(RL_LIBNAME, "AiObjectRva", 0xB8460, ini);                    /* where its object pointer is, */
    g_aiSig = GetPrivateProfileIntA(RL_LIBNAME, "AiSignature", 1, ini);                              /* and whether to check the build */
    if (g_interval < 1000) g_interval = 1000;
    if (QueryPerformanceFrequency(&f) && f.hi == 0 && f.lo >= 1000000) g_perUs = f.lo / 1000000;

    n = (int)GetModuleFileNameA(0, exe, sizeof(exe));
    s = 0; for (i = 0; i < n; i++) if (exe[i] == '\\') s = i + 1;
    for (i = 0; exe[s + i] && exe[s + i] != '.' && i < (int)sizeof(g_exeName) - 1; i++) g_exeName[i] = exe[s + i];
    g_exeName[i] = 0;
    {   /* the log goes to the game folder (the exe's), wherever this DLL sits */
        char gdir[300]; int e = s;
        for (i = 0; i < e; i++) gdir[i] = exe[i];
        gdir[e] = 0;
        wsprintfA(tmp, "%sRenderLog_%s_%s_%u.log", gdir, RL_LIBNAME, g_exeName, GetCurrentProcessId());
        g_log = CreateFileA(tmp, 0x4 /*FILE_APPEND_DATA*/, 3, 0, 4 /*OPEN_ALWAYS*/, 0x80, 0);
    }
    {
        SYSTIME_ t; HMODULE base = GetModuleHandleA(0); DWORD stamp = 0;
        GetLocalTime(&t);
        if (base && readable((DWORD)base + 0x3C, 4)) { DWORD pe = (DWORD)base + *(DWORD*)((DWORD)base + 0x3C); if (readable(pe + 8, 4)) stamp = *(DWORD*)(pe + 8); }
        LOG("\r\n======== renderlog (" RL_LIBNAME ", %d exports) loaded %04u-%02u-%02u %02u:%02u:%02u, tick %u ========\r\n",
            NFUNC, t.y, t.mo, t.d, t.h, t.mi, t.s, GetTickCount());
        LOG("proxy:   %s\r\nprocess: %s (pid %u, PE time stamp %08X)\r\ntimer:   %s\r\n", path, exe, GetCurrentProcessId(), stamp,
            g_perUs ? "QueryPerformanceCounter" : "GetTickCount");
    }
    wsprintfA(tmp, "%s%s", g_dir, tgt);
    g_target = LoadLibraryA(tmp);
    if (!g_target) {
        LOG("FATAL: could not load the target %s\r\n", tmp); flush();
        MessageBoxA(0, "renderlog: the target renderer was not found next to the logging proxy (see RenderLog.ini / the log).", "renderlog", 0x10);
        ExitProcess(1);
    }
    LOG("target:  %s\r\n", tmp);
    for (i = 0; i < NFUNC; i++) {
        g_fn[i] = GetProcAddress(g_target, g_names[i]);
        if (!g_fn[i]) LOG("WARNING: the target lacks %s\r\n", g_names[i]);
    }
    classify();
    { int t, b, m; for (t = 0; t < 5; t++) for (b = 0; b < 16; b++) for (m = 0; m < 0x102; m++) g_added[t][b][m] = -1; }
    g_veh = AddVectoredExceptionHandler(1, (void*)veh);
    {
        DWORD fr, big; memstat(&fr, &big);
        LOG("memory:  free %u MB, largest free block %u MB\r\n\r\n", fr, big);
    }
    g_ivStart = GetTickCount(); g_ivMin = 0xFFFFFFFF;
    flush();
}

/* ---------------------------------------------------------------- hooks */

static int pair_note(int idx, DWORD caller) {          /* 1 = first time this game address calls this function */
    DWORD h = (caller * 2654435761u + (DWORD)idx * 40503u) & (MAXPAIR - 1);
    int k;
    for (k = 0; k < 64; k++, h = (h + 1) & (MAXPAIR - 1)) {
        if (!g_pair[h].used) {
            if (g_npair >= MAXPAIR * 3 / 4) { g_pairFull = 1; return 0; }
            g_pair[h].used = 1; g_pair[h].idx = (unsigned short)idx; g_pair[h].caller = caller; g_pair[h].calls = 1; g_npair++;
            return 1;
        }
        if (g_pair[h].idx == idx && g_pair[h].caller == caller) { g_pair[h].calls++; return 0; }
    }
    g_pairFull = 1; return 0;
}

static int trip_note(int idx, DWORD a0, DWORD a1, DWORD ret) {   /* 1 = new (function, a0, a1, result) */
    DWORD h = (a0 * 2654435761u ^ a1 * 40503u ^ ret * 97u ^ (DWORD)idx * 7919u) & (MAXTRIP - 1);
    int k;
    if (g_tripPerFunc[idx] >= 300) return 0;
    for (k = 0; k < 64; k++, h = (h + 1) & (MAXTRIP - 1)) {
        if (!g_trip[h].used) {
            if (g_ntrip >= MAXTRIP * 3 / 4) return 0;
            g_trip[h].used = 1; g_trip[h].idx = (unsigned short)idx; g_trip[h].a0 = a0; g_trip[h].a1 = a1; g_trip[h].ret = ret;
            g_ntrip++; g_tripPerFunc[idx]++;
            return 1;
        }
        if (g_trip[h].idx == idx && g_trip[h].a0 == a0 && g_trip[h].a1 == a1 && g_trip[h].ret == ret) return 0;
    }
    return 0;
}

static void chk_report(int reason, int idx, DWORD caller, const DWORD* a, DWORD ret) {
    DWORD h = (caller * 2654435761u ^ (DWORD)idx * 40503u ^ (DWORD)reason * 7919u) & (MAXCHK - 1);
    int k, first = 0;
    g_chkTotal[reason]++; g_chkIv++;
    for (k = 0; k < 32; k++, h = (h + 1) & (MAXCHK - 1)) {
        if (!g_chk[h].used) { g_chk[h].used = 1; g_chk[h].caller = caller; g_chk[h].idx = (unsigned short)idx; g_chk[h].reason = (unsigned char)reason; g_chk[h].n = 1; first = 1; break; }
        if (g_chk[h].caller == caller && g_chk[h].idx == idx && g_chk[h].reason == reason) { g_chk[h].n++; break; }
    }
    if (first || g_chkTotal[reason] <= 20) {          /* every new (reason, function, caller), and the first 20 of each reason */
        LOG("CHECK %s: %s from %08X  args %08X %08X %08X %08X -> %08X  (tick %u, frame %u)\r\n", g_chkName[reason], g_names[idx], caller,
            a[0], a[1], a[2], a[3], ret, GetTickCount(), g_frames);
        flush();
    }
}

static int writable_range(DWORD p, DWORD n) {
    MBI_ m; DWORD pr;
    if (p >= g_wrBase && p + n <= g_wrEnd && p + n >= p) return 1;
    if (p < 0x10000 || !VirtualQuery((const void*)p, &m, sizeof(m)) || m.state != 0x1000 || (m.prot & 0x100)) return 0;
    pr = m.prot & 0xFF;
    if (!(pr == 0x04 || pr == 0x08 || pr == 0x40 || pr == 0x80)) return 0;
    g_wrBase = (DWORD)m.base; g_wrEnd = (DWORD)m.base + m.size;
    return p + n <= g_wrEnd && p + n >= p;
}

/* before the call: count, material, bucket, frame state, created, commit vs add */
static void chk_pre(int idx, DWORD caller, const DWORD* a) {
    int bucket = (int)a[0], mat = (int)a[1], cnt = (int)a[2], t = g_chkType[idx];
    if (cnt < 0 || cnt > 20000) chk_report(C_COUNT, idx, caller, a, 0);
    if (mat < -1 || mat > 0xFF) chk_report(C_MATERIAL, idx, caller, a, 0);
    if (bucket < 0 || bucket > 15) chk_report(C_BUCKET, idx, caller, a, 0);
    if (!g_inScene) chk_report(C_SCENE, idx, caller, a, 0);
    if (mat >= 0 && mat < 0x400 && !(g_created[mat >> 3] & (1 << (mat & 7)))) chk_report(C_UNCREATED, idx, caller, a, 0);
    if (bucket >= 0 && bucket <= 15 && mat >= -1 && mat <= 0x100 && t) {
        int* slot = &g_added[t][bucket][mat + 1];
        if (g_chkAdd[idx]) *slot = cnt;
        else if (g_chkCommit[idx]) {
            if (*slot >= 0 && cnt > *slot) chk_report(C_OVERCOMMIT, idx, caller, a, (DWORD)*slot);
            *slot = -1;
        }
    }
}

/* after an Add: the game will write the vertices at the returned pointer */
static void chk_post(int idx, DWORD caller, const DWORD* a, DWORD ret) {
    int cnt = (int)a[2], t = g_chkType[idx];
    DWORD verts;
    if (!g_chkAdd[idx] || !g_chkPlain[idx] || cnt <= 0 || cnt > 20000) return;
    verts = t == 1 ? 3 * (DWORD)cnt : t == 2 ? (DWORD)cnt + 2 : t == 3 ? 2 * (DWORD)cnt : (DWORD)cnt;
    if (!writable_range(ret, verts * 32)) chk_report(C_BUFFER, idx, caller, a, ret);
}

void post_thunk(void);

void __cdecl hook_pre(DWORD* frame) {
    int idx = (int)frame[0], k;
    DWORD caller = frame[1];
    const DWORD* a = frame + 2;
    Frame* f;

    if (!g_inited) init();
    frame[0] = (DWORD)g_fn[idx];
    if (g_dead) return;
    if (!g_mainThread) g_mainThread = GetCurrentThreadId();
    if (GetCurrentThreadId() != g_mainThread) { g_otherThread[idx]++; return; }

    g_calls[idx]++; g_ivCalls[idx]++;
    g_ring[g_ringPos].tick = GetTickCount(); g_ring[g_ringPos].idx = (unsigned short)idx; g_ring[g_ringPos].caller = caller;
    g_ring[g_ringPos].a0 = a[0]; g_ring[g_ringPos].a1 = a[1]; g_ring[g_ringPos].a2 = a[2];
    g_ringPos = (g_ringPos + 1) % RING;

    /* frame boundary: StartScene. The game never calls FlipScene with the DX7 renderer (session
       21880): the picture is presented inside EndScene, so "flip" time is the time in EndScene */
    if (g_chkAdd[idx] || g_chkCommit[idx]) chk_pre(idx, caller, a);
    if (idx == g_idxCreate && a[0] < 0x400) g_created[a[0] >> 3] |= (unsigned char)(1 << (a[0] & 7));
    if (idx == g_idxDestroyAll) { for (k = 0; k < (int)sizeof(g_created); k++) g_created[k] = 0; }
    if (idx == g_idxEndScene) g_inScene = 0;
    if (idx == g_idxStartScene) {
        DWORD t = now_us(), d, b;
        g_inScene = 1;
        ai_tick();
        if (g_haveFlip) {
            d = us_since(g_lastFlip);
            g_ivFrames++; g_frames++; g_ivSum += d;
            if (d < g_ivMin) g_ivMin = d;
            if (d > g_ivMax) g_ivMax = d;
            for (b = 0; b < 8 && d >= g_histEdge[b]; b++) ;
            g_ivHist[b]++;
        }
        g_lastFlip = t; g_haveFlip = 1;
        g_sceneStart = t;
        if (GetTickCount() - g_ivStart >= g_interval) interval_report("every interval");
    }
    if (idx == g_idxFlip) g_ivArg[a[0] == 0 ? 0 : a[0] == 1 ? 1 : 2]++;
    if (idx == g_idxEndScene && g_sceneStart) g_ivSceneUs += us_since(g_sceneStart);   /* StartScene to EndScene, without EndScene itself */

    if (g_depth >= MAXDEPTH) return;
    f = &g_stack[g_depth++];
    f->ret = caller; f->idx = (unsigned short)idx; f->start = now_us();
    for (k = 0; k < 6; k++) f->a[k] = a[k];
    f->dump = (g_kind[idx] == K_SETUP && g_detail[idx] < 200) || g_detail[idx] < 4;
    if (f->dump) {
        for (k = 0; k < 4; k++) {
            f->had[k] = (unsigned char)readable(a[k], 64);
            if (f->had[k]) { int b; for (b = 0; b < 64; b++) f->before[k][b] = ((unsigned char*)a[k])[b]; }
        }
    }
    frame[1] = (DWORD)post_thunk;
}

DWORD __cdecl hook_post(DWORD retval) {
    Frame* f = &g_stack[--g_depth];
    int idx = f->idx, k, newPair;
    DWORD d = us_since(f->start);
    g_timeUs[idx] += d;
    if (g_timeUs[idx] >= 1000) { g_timeMs[idx] += g_timeUs[idx] / 1000; g_timeUs[idx] %= 1000; }
    if (d > g_maxUs[idx]) g_maxUs[idx] = d;
    if (idx == g_idxFlip || idx == g_idxEndScene) g_ivFlipUs += d;   /* presenting: FlipScene if the game calls it, EndScene always */

    if (g_chkAdd[idx]) chk_post(idx, f->ret, f->a, retval);
    newPair = pair_note(idx, f->ret);
    if (f->dump) {
        g_detail[idx]++;
        LOG("call %-26s from %08X  args %08X %08X %08X %08X %08X %08X -> %08X  (%u us)\r\n", g_names[idx], f->ret,
            f->a[0], f->a[1], f->a[2], f->a[3], f->a[4], f->a[5], retval, d);
        for (k = 0; k < 4; k++) if (f->had[k]) {
            char lb[24]; int b, same = 1;
            const unsigned char* now = (const unsigned char*)f->a[k];
            if (readable(f->a[k], 64)) for (b = 0; b < 64; b++) if (now[b] != f->before[k][b]) { same = 0; break; }
            wsprintfA(lb, "a%d before:", k); hexdump(lb, f->before[k], 64);
            if (!same) { wsprintfA(lb, "a%d after: ", k); hexdump(lb, now, 64); }
        }
        if (g_kind[idx] == K_SETUP && readable(retval, 64)) hexdump("returned:", (const unsigned char*)retval, 64);
        flush();
    } else if (newPair) {
        LOG("new caller: %-26s from %08X  args %08X %08X %08X %08X -> %08X\r\n", g_names[idx], f->ret, f->a[0], f->a[1], f->a[2], f->a[3], retval);
    }
    if ((g_kind[idx] == K_STATE || g_kind[idx] == K_SETUP) && trip_note(idx, f->a[0], f->a[1], retval) && !f->dump)
        LOG("state: %-26s %08X %08X -> %08X  (from %08X)\r\n", g_names[idx], f->a[0], f->a[1], retval, f->ret);
    return f->ret;
}

__asm__(
    ".intel_syntax noprefix\n"
    ".text\n"
    ".globl _rl_common\n"
    "_rl_common:\n"
    "  pushfd\n"
    "  pushad\n"
    "  lea eax, [esp+36]\n"
    "  push eax\n"
    "  call _hook_pre\n"
    "  add esp, 4\n"
    "  popad\n"
    "  popfd\n"
    "  ret\n"
    ".globl _post_thunk\n"
    "_post_thunk:\n"
    "  push 0\n"
    "  pushfd\n"
    "  pushad\n"
    "  push eax\n"
    "  call _hook_post\n"
    "  add esp, 4\n"
    "  mov [esp+36], eax\n"
    "  popad\n"
    "  popfd\n"
    "  ret\n"
    ".att_syntax prefix\n");

/* ---------------------------------------------------------------- entry */

BOOL WINAPI DllMain(HMODULE h, DWORD reason, void* r) {
    if (reason == 1) g_self = h;
    if (reason == 0 && g_inited) {
        if (g_veh && GetCurrentThreadId() == g_mainThread && (g_watchSet[0] | g_watchSet[1] | g_watchSet[2] | g_watchSet[3])) {
            g_watch[0] = g_watch[1] = g_watch[2] = g_watch[3] = 0;
            rl_arm();                                   /* clear the debug registers while our handler is still there */
        }
        if (g_veh) { RemoveVectoredExceptionHandler(g_veh); g_veh = 0; }   /* never leave Windows pointing into an unloaded DLL */
        final_report();
        LOG("unloading (%s)\r\n", r ? "process exit" : "FreeLibrary");
        flush();
        if (g_log != (HANDLE)-1) { CloseHandle(g_log); g_log = (HANDLE)-1; }
        g_dead = 1;
        if (!r && g_target) FreeLibrary(g_target);    /* the target unloads with us, as it would without the logger */
    }
    return 1;
}
