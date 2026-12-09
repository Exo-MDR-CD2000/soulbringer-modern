/* tick_cap.inc: [Debug] TickCap (2026-12-09, docs/FRAME_TIMING_PLAN.md phase 1, route T2b; test switch, default 0).
 *
 * The game's frame timer 0x589DE0 hands out integer ticks, 0x355912C = elapsed ms / 30 clamped to 1..4, so
 * every frame gets at least one tick: above about 33 FPS the systems stepped by ticks (the cursor's
 * animation, light pulsing, object timers and effects, menu animations) run faster with the frame rate
 * (measured: 0.92 s of game time a second at 30 FPS, 1.82 at 60, 3.62 at 120). Movement scaled by the
 * frame factor 0x6B80D0 and the AI already follow real time.
 *
 * The cap: <TickCap> ticks a second, whatever the frame rate. Our own clock (QueryPerformanceCounter) adds
 * the real time since the last frame to a credit; a frame gets as many ticks as whole tick slots the credit
 * holds (0..4, the rest kept). TickCap=33 is the game's own design, one tick per 30 ms (the timer divides
 * by 30): the game itself only reaches it at about 33 FPS, because it gives every frame at least one tick
 * (60 FPS = 60 ticks a second, 1.8x the designed speed). TickCap=60 gives the 60 FPS behaviour at any
 * higher rate. Nothing reads the ticks as a divisor (FRAME_TIMING_PLAN 1.5); loops over them run 0 times.
 *
 * The patch: the timer's last store of the ticks,
 *   0x589F08  A3 2C 91 55 03   mov [0x355912C], eax     (eax = the clamped ticks)
 * becomes a call to tcap_thunk, which stores the capped count and keeps every register and the flags
 * (the x87 stack holds two values there: tcap_ticks uses integers only). Byte-checked first (or recognised
 * as our own call from the first load of this DLL); put back at unload.
 */
#define TCAP_SITE 0x00589F08u
static const unsigned char tcap_orig[5] = { 0xA3, 0x2C, 0x91, 0x55, 0x03 };
static int g_tcapIn;
static unsigned g_tcapLast, g_tcapDiv, g_tcapCredit, g_tcapSlot;
static unsigned g_tcapZero, g_tcapFrames;

__declspec(dllimport) BOOL WINAPI QueryPerformanceCounter(void*);
__declspec(dllimport) BOOL WINAPI QueryPerformanceFrequency(void*);

/* called by the game's frame timer once a frame: t = the game's ticks (1..4); returns the ticks to use.
   The frame gets as many ticks as whole slots of real time have built up (0..4), the rest of the time
   carried to the next frame: the game's own rule (elapsed / 30 ms, at most 4) without its "at least one
   a frame" and without losing the remainder. The game's fixed-step mode ([0x34FA720] & 4) is left alone. */
unsigned __cdecl tcap_ticks(unsigned t) {
    unsigned q[2] = { 0, 0 }, us, n;
    if (*(const volatile unsigned char*)0x034FA720 & 4) return t;
    QueryPerformanceCounter(q);
    if (!g_tcapDiv) {                    /* first frame: the game's ticks, our clock starts */
        unsigned f[2] = { 0, 0 };
        QueryPerformanceFrequency(f);
        g_tcapDiv = f[1] ? 0xFFFFFFFFu / 1000000u : f[0] / 1000000u;
        if (!g_tcapDiv) g_tcapDiv = 1;
        g_tcapLast = q[0];
        return t;
    }
    us = (q[0] - g_tcapLast) / g_tcapDiv;
    g_tcapLast = q[0];
    g_tcapFrames++;
    if (us > 4 * g_tcapSlot) us = 4 * g_tcapSlot;   /* a long stall gives 4 ticks, as the game's clamp */
    g_tcapCredit += us;
    n = g_tcapCredit / g_tcapSlot;
    if (n > 4) n = 4;
    g_tcapCredit -= n * g_tcapSlot;
    if (g_tcapCredit > 4 * g_tcapSlot) g_tcapCredit = 4 * g_tcapSlot;
    if (!n) g_tcapZero++;
    return n;
}

void tcap_thunk(void);
__asm__(".intel_syntax noprefix\n"
    ".globl _tcap_thunk\n"
    "_tcap_thunk:\n"                     /* in place of mov [0x355912C], eax at 0x589F08 */
    "  pushfd\n"
    "  pushad\n"
    "  push eax\n"
    "  call _tcap_ticks\n"
    "  add esp, 4\n"
    "  mov DWORD PTR ds:0x355912C, eax\n"
    "  popad\n"
    "  popfd\n"
    "  ret\n"
    ".att_syntax prefix\n");

static void tcap_install(void) {
    const unsigned char* p = (const unsigned char*)TCAP_SITE; int k, same = 1, ours;
    if (g_cfgTickCap <= 0) return;
    if (g_cfgTickCap < 10) g_cfgTickCap = 10;
    if (g_cfgTickCap > 1000) g_cfgTickCap = 1000;
    g_tcapSlot = g_cfgTickCap == 33 ? 30000u : 1000000u / (unsigned)g_cfgTickCap;   /* 33 = the game's own tick, 30 ms */
    if (!readable(p, 5)) { LOG("tick cap: frame timer not readable at %08X - NOT installed\r\n", TCAP_SITE); return; }
    for (k = 0; k < 5; k++) if (p[k] != tcap_orig[k]) same = 0;
    ours = !same && p[0] == 0xE8 && (TCAP_SITE + 5 + *(const DWORD*)(p + 1) >= 0x1000000u || TCAP_SITE + 5 + *(const DWORD*)(p + 1) < 0x400000u);
    if (!same && !ours) { LOG("tick cap: the frame timer's bytes at %08X are not as expected - NOT installed\r\n", TCAP_SITE); return; }
    if (ours) LOG("tick cap: found an earlier copy of our patch, re-pointing it\r\n");
    if (tx_write(TCAP_SITE, 0xE8, (void*)tcap_thunk, 5)) {
        g_tcapIn = 1;
        LOG("tick cap: on ([Debug] TickCap=%d: at most %d game ticks a second, one per %u us of real time)\r\n", g_cfgTickCap, g_cfgTickCap, g_tcapSlot);
    }
}
static void tcap_uninstall(void) {
    if (!g_tcapIn) return;
    LOG("tick cap: %u frames, %u of them given 0 ticks\r\n", g_tcapFrames, g_tcapZero);
    tx_restore(TCAP_SITE, tcap_orig, 5);
    g_tcapIn = 0;
}
