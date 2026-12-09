/* [Debug] TimingLog (2026-12-08, docs/FRAME_TIMING_PLAN.md phase 0a; ships 0, needs Log=1 for its lines).
   Read only: once a second of real time (QueryPerformanceCounter, at EndFrame) one "timing:" line with
   what the game's frame timer 0x589DE0 handed out in that second, next to the real time:
     - frames and real frame times (min/avg/max ms);
     - the game's own clock (GetTickCount, last value 0x203FEF0): frames it measured as 0 ms, min/max ms;
     - integer ticks 0x355912C (elapsed/30 clamped 1..4): their sum x 30 ms = game time for tick-stepped
       systems; and its min/max;
     - smoothed factor 0x6B80D0 (double, units of 30 ms): its sum x 30 ms = game time for factor-scaled motion;
     - the AI clock 0x709BF0 (double, += 1.5 x dt): its gain / 1.5 = game time for the AI;
     - the game's FPS 0x6B83C8 (float) at the end of the second;
     - frames in which the timer did not run (its mod-3 counter 0x21F9BEC unchanged);
     - the fixed 70 ms mode ([0x34FA720] & 4), when on.
   The values are read at EndFrame, after the frame's systems ran. Nothing is written to the game.
   The timer's code is checked once (three stores and one call); anything else = one line and no more.

   Extended 2026-12-09 (FRAME_TIMING_PLAN section 3b), same switch:
     - the main line also has the frames by tick count (1/2/3/4), frames the 1..4 clamp cut short (game
       clock >= 150 ms) and the jitter (average change of the real frame time from one frame to the next);
     - a second line, "timing watch:", once a second: values read at every EndFrame and their change summed:
         cursor  0x213CB30 the cursor's animation frame (int, wraps every 16: steps),
         wave    0x6B83D0  an angle stepped 0.098 rad a call with no time value (0x50AA5E; wraps at 6.2825196),
         sway    0x2182798 a phase stepped by the ticks (0x53EF7C; a drop = reset, not counted),
         mouse   the raw DirectInput movement the game read (dinput_mouse.inc) and how far the cursor moved,
         menu    frames drawn as menus (ui_layout.inc g_mode) out of all;
       plus [Debug] TimingWatch = up to 8 "<hex address>:<f|d|i|w|b>[:<wrap>]" entries, comma separated
       (f float, d double, i int, w 16-bit, b byte; wrap: a drop of about that size counts as a wrap).
     Each watch prints its summed change in the second and the frames in which it changed.
     - glow sprites (2026-12-09, the user's "glowing orbs"): the game's sprite draw 0x42C730 (AddTri caller
       0x42C76B, e.g. material 0x47): per frame each sprite's centre, size and texture corner; matched with the
       previous frame's (same material, nearest centre within 48 px); "timing sprites:" line once a second with
       sprites per frame, on-screen movement, size change and texture-frame changes summed (stand still, camera
       still, for a clean number). And once per distinct chain, "timing sprite callers:" with the return
       addresses found on the game's stack above the call (call sites only), to find the code moving them. */

__declspec(dllimport) BOOL WINAPI QueryPerformanceCounter(void*);
__declspec(dllimport) BOOL WINAPI QueryPerformanceFrequency(void*);

static int g_tmState;                      /* 0 unchecked, 1 on, -1 off (code differs or unreadable) */
static unsigned g_tmDiv;                   /* counter ticks per microsecond (at least 1) */
static unsigned g_tmLastQ, g_tmSecQ;       /* counter (low 32 bits) at the last EndFrame / at the second's start */
static DWORD g_tmLastGt; static unsigned char g_tmLastCnt; static int g_tmHave;
static double g_tmLastAi, g_tmSecAi;
static unsigned g_tmN, g_tmNoTimer, g_tmZero, g_tmUsMin, g_tmUsMax, g_tmUsSum;
static DWORD g_tmGtMin, g_tmGtMax; static int g_tmTicks, g_tmTickMin, g_tmTickMax, g_tmFixed, g_tmLines;
static double g_tmFactor;
static unsigned g_tmHist[5], g_tmClamp, g_tmJitSum, g_tmJitN, g_tmLastUs, g_tmMenu;
static int g_tmMouseX, g_tmMouseY, g_tmCurMove, g_tmCurX, g_tmCurY;

/* the watches: 3 built in + up to 8 from [Debug] TimingWatch */
typedef struct { DWORD addr; char type; char name[11]; double wrap, last, sum; unsigned changed; int ok, have; } TmWatch;
static TmWatch g_tmW[11]; static int g_tmNW;

static void tm_add(DWORD addr, char type, double wrap, const char* name) {
    TmWatch* w; int i;
    if (g_tmNW >= 11) return;
    w = &g_tmW[g_tmNW++];
    w->addr = addr; w->type = type; w->wrap = wrap;
    for (i = 0; name[i] && i < 10; i++) w->name[i] = name[i];
    w->name[i] = 0;
}
static double tm_parse_num(const char** pp) {      /* decimal with an optional fraction */
    const char* p = *pp; double v = 0, f = 0.1;
    while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
    if (*p == '.') { p++; while (*p >= '0' && *p <= '9') { v += (*p++ - '0') * f; f *= 0.1; } }
    *pp = p; return v;
}
/* from init(): [Debug] TimingWatch */
static void tm_config(const char* ini) {
    char t[400]; const char* p = t; int user = 0;
    tm_add(0x213CB30, 'i', 16.0, "cursor");
    tm_add(0x6B83D0, 'f', 6.2825196, "wave");
    tm_add(0x2182798, 'f', 0.0, "sway");
    GetPrivateProfileStringA("Debug", "TimingWatch", "", t, sizeof t, ini);
    while (*p && user < 8) {
        DWORD a = 0; char ty = 'i'; double wrap = 0; char nm[11]; int i, d;
        while (*p == ' ' || *p == ',') p++;
        if (!*p) break;
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
        for (;;) {
            char c = *p; d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d < 0) break;
            a = a * 16 + (DWORD)d; p++;
        }
        if (*p == ':') { p++; if (*p) ty = *p++; }
        if (*p == ':') { p++; wrap = tm_parse_num(&p); }
        while (*p && *p != ',') p++;
        if (!a || (ty != 'f' && ty != 'd' && ty != 'i' && ty != 'w' && ty != 'b')) continue;
        nm[0] = '0'; nm[1] = 'x';
        for (i = 0; i < 8; i++) { unsigned v = (a >> (28 - 4 * i)) & 15; nm[2 + i] = (char)(v < 10 ? '0' + v : 'A' + v - 10); }
        nm[10] = 0;
        { char* q = nm + 2; while (q[0] == '0' && q[1]) q++; if (q != nm + 2) { char* r = nm + 2; while ((*r++ = *q++)) ; } }
        tm_add(a, ty, wrap, nm);
        user++;
    }
}
static double tm_read(const TmWatch* w) {
    switch (w->type) {
    case 'f': return *(const float*)w->addr;
    case 'd': return *(const double*)w->addr;
    case 'w': return *(const short*)w->addr;
    case 'b': return *(const unsigned char*)w->addr;
    default:  return *(const int*)w->addr;
    }
}
static int tm_size(char t) { return t == 'd' ? 8 : t == 'w' ? 2 : t == 'b' ? 1 : 4; }

/* glow sprites: this frame's and the previous frame's */
#define TM_SPR_CALLER 0x0042C76Bu
typedef struct { float x, y, size, u, v; DWORD mat; } TmSpr;
static TmSpr g_tmSpr[2][128]; static int g_tmSprN[2], g_tmSprCur, g_tmSprHave;
static unsigned g_tmSprFrames, g_tmSprFull;
/* per material, up to 8 a second (the rest summed under the last) */
typedef struct { DWORD mat; float move, size; unsigned uv, count, matched; } TmSprMat;
static TmSprMat g_tmSm[8]; static int g_tmSmN;
static TmSprMat* tm_sm(DWORD mat) {
    int i;
    for (i = 0; i < g_tmSmN; i++) if (g_tmSm[i].mat == mat) return &g_tmSm[i];
    if (g_tmSmN < 8) { TmSprMat* m = &g_tmSm[g_tmSmN++]; m->mat = mat; m->move = m->size = 0; m->uv = m->count = m->matched = 0; return m; }
    return &g_tmSm[7];
}
static DWORD g_tmChain[24][5]; static int g_tmChains;

/* from process_pending: a draw's vertices are written now */
static void tm_sprite(const Pending* p) {
    TmSpr* s; const float* v = p->v; float x0 = 1e30f, x1 = -1e30f, y0 = 1e30f, y1 = -1e30f; int k;
    if (g_tmState != 1 || p->idx != IDX_AddTri || p->caller != TM_SPR_CALLER || p->n < 3 || p->n > 12) return;
    if (g_tmSprN[g_tmSprCur] >= 128) { g_tmSprFull = 1; return; }
    for (k = 0; k < p->n; k++) {
        float x = v[k * 8], y = v[k * 8 + 1];
        if (!(x == x) || !(y == y)) return;
        if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
    }
    s = &g_tmSpr[g_tmSprCur][g_tmSprN[g_tmSprCur]++];
    s->x = (x0 + x1) * 0.5f; s->y = (y0 + y1) * 0.5f; s->size = x1 - x0; s->u = v[6]; s->v = v[7]; s->mat = p->a1;
}
/* the particles behind glow sprites (2026-12-09): the main loop's particle pass 0x4DEF90 draws each particle of
   the pool 0x2A988BC (0x64 bytes an entry, count 0x21F8188) through its own function at +0x4C
   (call [ebx+0x2A98908] at 0x4DF04E, returning to 0x4DF054, the particle passed on the stack right above).
   Up to 16 particles a second are followed: each frame they are drawn in, their 25 dwords are compared with
   the last frame's (changes counted, and |change| summed as floats); "timing particles:" once a second per
   material, "timing particle:" once per new kind (its functions +0x4C/+0x50/+0x54/+0x5C). */
#define TM_POOL      0x02A988BCu
#define TM_POOL_END  (0x02A988BCu + 0x64u * 4096u)
typedef struct { DWORD obj, mat, last[25]; float sum[25]; unsigned ch[25], frames; int have, drawn; } TmPart;
static TmPart g_tmPart[16]; static int g_tmPartN;
static DWORD g_tmKinds[16][5]; static int g_tmKindN;
static void tm_particle(DWORD obj, DWORD mat) {
    int i, j;
    if (obj < TM_POOL || obj >= TM_POOL_END || (obj - TM_POOL) % 0x64u || !readable((const void*)obj, 0x64)) return;
    for (i = 0; i < g_tmPartN; i++) if (g_tmPart[i].obj == obj) { g_tmPart[i].drawn = 1; return; }
    if (g_tmPartN < 16) {
        TmPart* t = &g_tmPart[g_tmPartN++]; const DWORD* o = (const DWORD*)obj; DWORD k[5];
        t->obj = obj; t->mat = mat; t->have = 0; t->drawn = 1; t->frames = 0;
        for (j = 0; j < 25; j++) { t->sum[j] = 0; t->ch[j] = 0; }
        k[0] = mat; k[1] = o[0x4C / 4]; k[2] = o[0x50 / 4]; k[3] = o[0x54 / 4]; k[4] = o[0x5C / 4];
        for (i = 0; i < g_tmKindN; i++) { for (j = 0; j < 5 && g_tmKinds[i][j] == k[j]; j++) ; if (j == 5) return; }
        if (g_tmKindN < 16) {
            for (j = 0; j < 5; j++) g_tmKinds[g_tmKindN][j] = k[j];
            g_tmKindN++;
            LOG("timing particle: material %02X, pool entry %u: functions +4C %08X, +50 %08X, +54 %08X, +5C %08X\r\n",
                mat, (obj - TM_POOL) / 0x64u, k[1], k[2], k[3], k[4]);
        }
    }
}
static void tm_particle_frame(void) {
    int i, j;
    for (i = 0; i < g_tmPartN; i++) {
        TmPart* t = &g_tmPart[i]; const DWORD* o = (const DWORD*)t->obj;
        if (!t->drawn) { t->have = 0; continue; }
        t->drawn = 0;
        if (t->have) {
            t->frames++;
            for (j = 0; j < 25; j++) if (o[j] != t->last[j]) {
                float a = *(const float*)&o[j], b = *(const float*)&t->last[j], d = a - b;
                t->ch[j]++;
                if (d == d && d < 1e6f && d > -1e6f) t->sum[j] += d < 0 ? -d : d;
            }
        }
        for (j = 0; j < 25; j++) t->last[j] = o[j];
        t->have = 1;
    }
}
static void tm_particle_line(void) {
    DWORD mats[16]; int nm = 0, i, j, k;
    for (i = 0; i < g_tmPartN; i++) {
        for (k = 0; k < nm && mats[k] != g_tmPart[i].mat; k++) ;
        if (k == nm) mats[nm++] = g_tmPart[i].mat;
    }
    for (k = 0; k < nm; k++) {
        char b[1000], f[16]; int n = 0, cnt = 0; unsigned fr = 0; float sum[25]; unsigned ch[25];
        for (j = 0; j < 25; j++) { sum[j] = 0; ch[j] = 0; }
        for (i = 0; i < g_tmPartN; i++) if (g_tmPart[i].mat == mats[k] && g_tmPart[i].frames) {
            cnt++; fr += g_tmPart[i].frames;
            for (j = 0; j < 25; j++) { sum[j] += g_tmPart[i].sum[j]; ch[j] += g_tmPart[i].ch[j]; }
        }
        if (!cnt) continue;
        n += wsprintfA(b + n, "timing particles: material %02X, %d followed, %u frames each (per particle: changes, |change| as float)", mats[k], cnt, fr / (unsigned)cnt);
        for (j = 0; j < 25 && n < 900; j++) if (ch[j]) n += wsprintfA(b + n, "; +%02X %u %s", j * 4, ch[j] / (unsigned)cnt, ftoa(sum[j] / cnt, f));
        wsprintfA(b + n, "\r\n");
        LOG("%s", b);
    }
    g_tmPartN = 0;      /* followed again from the next second's draws */
}

/* from hook_pre at AddTri from the sprite draw: the return addresses on the game's stack above it */
static int tm_is_ret(DWORD r) {
    const unsigned char* b = (const unsigned char*)r;
    if (r < 0x401000u || r >= 0x6B6000u || !readable(b - 7, 7)) return 0;
    if (b[-5] == 0xE8) return 1;                                         /* call rel32 */
    if (b[-6] == 0xFF && (b[-5] == 0x15 || (b[-5] >= 0x90 && b[-5] <= 0x97))) return 1;   /* call [abs] / [reg+disp32] */
    if (b[-3] == 0xFF && b[-2] >= 0x50 && b[-2] <= 0x57) return 1;      /* call [reg+disp8] */
    if (b[-2] == 0xFF && b[-1] >= 0xD0 && b[-1] <= 0xD7) return 1;      /* call reg */
    if (b[-2] == 0xFF && b[-1] >= 0x10 && b[-1] <= 0x17) return 1;      /* call [reg] */
    return 0;
}
static void tm_callers(const DWORD* frame, DWORD mat) {
    DWORD c[5]; int n = 0, i, j, logged = g_tmChains >= 24;
    if (g_tmState != 1) return;
    c[n++] = mat;
    for (i = 2; i < 160 && n < 5; i++) {
        DWORD r;
        if (!readable(frame + i, 4)) break;
        r = frame[i];
        if (r == 0x004DF054u && readable(frame + i + 1, 4)) tm_particle(frame[i + 1], mat);   /* the particle pass: the particle is its argument */
        if (tm_is_ret(r)) c[n++] = r;
    }
    while (n < 5) c[n++] = 0;
    if (logged) return;
    for (i = 0; i < g_tmChains; i++) {
        for (j = 0; j < 5 && g_tmChain[i][j] == c[j]; j++) ;
        if (j == 5) return;
    }
    for (j = 0; j < 5; j++) g_tmChain[g_tmChains][j] = c[j];
    g_tmChains++;
    LOG("timing sprite callers: material %02X: 0042C76B < %08X < %08X < %08X < %08X (stack scan: call sites only)\r\n", c[0], c[1], c[2], c[3], c[4]);
}
/* at EndFrame: match this frame's sprites with the previous frame's */
static void tm_sprite_frame(void) {
    int cur = g_tmSprCur, prev = cur ^ 1, i, j;
    if (g_tmSprN[cur]) g_tmSprFrames++;
    for (i = 0; i < g_tmSprN[cur]; i++) tm_sm(g_tmSpr[cur][i].mat)->count++;
    if (g_tmSprHave) for (i = 0; i < g_tmSprN[cur]; i++) {
        const TmSpr* a = &g_tmSpr[cur][i]; int best = -1; float bd = 48.0f * 48.0f;
        for (j = 0; j < g_tmSprN[prev]; j++) {
            const TmSpr* b = &g_tmSpr[prev][j]; float dx = a->x - b->x, dy = a->y - b->y, d = dx * dx + dy * dy;
            if (b->mat == a->mat && d < bd) { bd = d; best = j; }
        }
        if (best >= 0) {
            const TmSpr* b = &g_tmSpr[prev][best]; float dx = a->x - b->x, dy = a->y - b->y, ds = a->size - b->size;
            float ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
            TmSprMat* m = tm_sm(a->mat);
            m->move += ax > ay ? ax + ay * 0.5f : ay + ax * 0.5f;      /* about the distance, no sqrt */
            m->size += ds < 0 ? -ds : ds;
            if (a->u != b->u || a->v != b->v) m->uv++;
            m->matched++;
        }
    }
    g_tmSprHave = 1; g_tmSprCur = prev; g_tmSprN[prev] = 0;
}

/* from dinput_mouse.inc, the game's mouse read: dx, dy = the movement DirectInput reported */
static void tm_mouse(int dx, int dy) {
    g_tmMouseX += dx < 0 ? -dx : dx;
    g_tmMouseY += dy < 0 ? -dy : dy;
}

static unsigned tm_now(void) {
    unsigned q[2] = { 0, 0 };
    if (!g_tmDiv) {
        unsigned f[2] = { 0, 0 };
        QueryPerformanceFrequency(f);
        g_tmDiv = f[1] ? 0xFFFFFFFFu / 1000000u : f[0] / 1000000u;
        if (!g_tmDiv) g_tmDiv = 1;
    }
    QueryPerformanceCounter(q);
    return q[0];
}

static int tm_check(void) {
    static const unsigned char call_gtc[6] = { 0xFF, 0x15, 0x94, 0x60, 0x6B, 0x00 };   /* 0x589E21 call [GetTickCount] */
    static const unsigned char st_ticks[5] = { 0xA3, 0x2C, 0x91, 0x55, 0x03 };         /* 0x589EBD mov [0x355912C], eax */
    static const unsigned char st_fact[6]  = { 0xDD, 0x1D, 0xD0, 0x80, 0x6B, 0x00 };   /* 0x589F1E fstp qword [0x6B80D0] */
    static const unsigned char st_ai[6]    = { 0xDD, 0x1D, 0xF0, 0x9B, 0x70, 0x00 };   /* 0x58A007 fstp qword [0x709BF0] */
    int i;
    if (!readable((const void*)0x589E21, 6) || !readable((const void*)0x58A007, 6)) return 0;
    for (i = 0; i < 6; i++) if (((const unsigned char*)0x589E21)[i] != call_gtc[i] || ((const unsigned char*)0x589F1E)[i] != st_fact[i] || ((const unsigned char*)0x58A007)[i] != st_ai[i]) return 0;
    for (i = 0; i < 5; i++) if (((const unsigned char*)0x589EBD)[i] != st_ticks[i]) return 0;
    return readable((const void*)0x203FEF0, 4) && readable((const void*)0x355912C, 4) && readable((const void*)0x6B80D0, 8)
        && readable((const void*)0x709BF0, 8) && readable((const void*)0x6B83C8, 4) && readable((const void*)0x21F9BEC, 1)
        && readable((const void*)0x34FA720, 4);
}

static void tm_sec_reset(unsigned q, double ai) {
    g_tmSecQ = q; g_tmSecAi = ai;
    g_tmN = g_tmNoTimer = g_tmZero = g_tmUsSum = g_tmUsMax = 0; g_tmUsMin = 0xFFFFFFFFu;
    g_tmGtMin = 0xFFFFFFFFu; g_tmGtMax = 0; g_tmTicks = 0; g_tmTickMin = 0x7FFFFFFF; g_tmTickMax = -0x7FFFFFFF;
    g_tmFactor = 0;
    g_tmHist[0] = g_tmHist[1] = g_tmHist[2] = g_tmHist[3] = g_tmHist[4] = 0;
    g_tmClamp = g_tmJitSum = g_tmJitN = g_tmMenu = 0;
    g_tmMouseX = g_tmMouseY = g_tmCurMove = 0;
    { int i; for (i = 0; i < g_tmNW; i++) { g_tmW[i].sum = 0; g_tmW[i].changed = 0; } }
    g_tmSprFrames = g_tmSprFull = 0; g_tmSmN = 0;
}

static void tm_watch_frame(void) {
    int i, cx, cy;
    for (i = 0; i < g_tmNW; i++) {
        TmWatch* w = &g_tmW[i]; double v, d;
        if (!w->ok) continue;
        v = tm_read(w);
        if (!w->have) { w->have = 1; w->last = v; continue; }
        d = v - w->last;
        if (d != 0) {
            w->changed++;
            if (d < 0 && w->wrap > 0 && -d > w->wrap * 0.5) d += w->wrap;      /* wrapped */
            else if (d < 0 && w->wrap == 0 && w->type == 'f' && v == 0) d = 0;  /* reset to 0 (sway) */
            w->sum += d;
        }
        w->last = v;
    }
    cx = EXE_CURSOR[0]; cy = EXE_CURSOR[1];
    g_tmCurMove += (cx > g_tmCurX ? cx - g_tmCurX : g_tmCurX - cx) + (cy > g_tmCurY ? cy - g_tmCurY : g_tmCurY - cy);
    g_tmCurX = cx; g_tmCurY = cy;
    if (g_mode == 1) g_tmMenu++;
}

static void tm_watch_line(void) {
    char b[1100], f[16]; int n = 0, i;
    n += wsprintfA(b + n, "timing watch: mouse in %d/%d, cursor moved %d; menu frames %u of %u",
                   g_tmMouseX, g_tmMouseY, g_tmCurMove, g_tmMenu, g_tmN);
    for (i = 0; i < g_tmNW && n < 1000; i++) {
        const TmWatch* w = &g_tmW[i];
        if (!w->ok) continue;
        n += wsprintfA(b + n, "; %s %s (%u)", w->name, ftoa((float)w->sum, f), w->changed);
    }
    wsprintfA(b + n, "\r\n");
    LOG("%s", b);
    if (g_tmSmN) {
        char sb[900], f2[2][16]; int k = 0, i;
        k += wsprintfA(sb + k, "timing sprites: glow sprites (0x42C730) in %u of %u frames%s (per material: drawn, matched with the last frame, movement, size change, texture changes)", g_tmSprFrames, g_tmN, g_tmSprFull ? " (over 128 a frame: the rest left out)" : "");
        for (i = 0; i < g_tmSmN; i++) {
            const TmSprMat* m = &g_tmSm[i];
            k += wsprintfA(sb + k, "; mat %02X: %u drawn, %u matched, moved %s px, size %s px, uv changes %u",
                           m->mat, m->count, m->matched, ftoa(m->move, f2[0]), ftoa(m->size, f2[1]), m->uv);
        }
        wsprintfA(sb + k, "\r\n");
        LOG("%s", sb);
    }
    tm_particle_line();
}

/* at EndFrame, with Log=1 and TimingLog=1 */
static void tm_frame(void) {
    unsigned q, us, secUs; DWORD gt; unsigned char cnt; int ticks; double factor, ai; float fps; int fixed;
    if (g_tmState < 0) return;
    if (!g_tmState) {
        if (!tm_check()) { g_tmState = -1; LOG("timing log: the game's frame timer (0x589DE0) is not as expected: no timing lines\r\n"); return; }
        g_tmState = 1;
        LOG("timing log: on (frame timer 0x589DE0; one \"timing:\" and one \"timing watch:\" line per second of real time)\r\n");
        { int i; for (i = 0; i < g_tmNW; i++) {
            TmWatch* w = &g_tmW[i];
            w->ok = readable((const void*)w->addr, tm_size(w->type));
            LOG("timing watch: %s = 0x%08X %c%s\r\n", w->name, w->addr, w->type, w->ok ? "" : " (not readable: left out)");
        } }
        g_tmCurX = EXE_CURSOR[0]; g_tmCurY = EXE_CURSOR[1];
    }
    q = tm_now();
    gt = *(const DWORD*)0x203FEF0; cnt = *(const unsigned char*)0x21F9BEC; ticks = *(const int*)0x355912C;
    factor = *(const double*)0x6B80D0; ai = *(const double*)0x709BF0; fps = *(const float*)0x6B83C8;
    fixed = (*(const DWORD*)0x34FA720 & 4) != 0;
    if (!g_tmHave) {                                    /* the first frame only sets the baseline */
        g_tmHave = 1; g_tmLastQ = q; g_tmLastGt = gt; g_tmLastCnt = cnt; g_tmLastAi = ai; g_tmFixed = fixed;
        tm_sec_reset(q, ai);
        return;
    }
    if (fixed != g_tmFixed) { g_tmFixed = fixed; LOG("timing: the game's fixed 70 ms mode ([0x34FA720] & 4) %s\r\n", fixed ? "on" : "off"); }
    us = (q - g_tmLastQ) / g_tmDiv;
    g_tmN++; g_tmUsSum += us;
    if (g_tmN > 1 || g_tmLastUs) { g_tmJitSum += us > g_tmLastUs ? us - g_tmLastUs : g_tmLastUs - us; g_tmJitN++; }
    g_tmLastUs = us;
    tm_watch_frame();
    tm_sprite_frame();
    tm_particle_frame();
    if (us < g_tmUsMin) g_tmUsMin = us;
    if (us > g_tmUsMax) g_tmUsMax = us;
    if (cnt == g_tmLastCnt) g_tmNoTimer++;              /* the timer did not run since the last EndFrame */
    else {
        DWORD gel = gt - g_tmLastGt;
        if (!gel) g_tmZero++;
        if (gel < g_tmGtMin) g_tmGtMin = gel;
        if (gel > g_tmGtMax) g_tmGtMax = gel;
        g_tmTicks += ticks;
        g_tmHist[ticks >= 1 && ticks <= 4 ? ticks : 0]++;
        if (gel >= 150) g_tmClamp++;
        if (ticks < g_tmTickMin) g_tmTickMin = ticks;
        if (ticks > g_tmTickMax) g_tmTickMax = ticks;
        g_tmFactor += factor;
    }
    g_tmLastQ = q; g_tmLastGt = gt; g_tmLastCnt = cnt; g_tmLastAi = ai;
    secUs = (q - g_tmSecQ) / g_tmDiv;
    if (secUs < 1000000u) return;
    if (g_tmLines < 100000) {
        char f[10][16]; int ran = (int)(g_tmN - g_tmNoTimer);
        float real = secUs / 1000000.0f;
        g_tmLines++;
        LOG("timing: %s s real, %u frames (%s fps), frame ms min/avg/max %s/%s/%s; timer ran %d; game clock ms min/max %u/%u, 0 ms %u; "
            "ticks %d (%d..%d) = %s s; factor time %s s; AI clock %s s; game fps %s; "
            "frames by ticks 1:%u 2:%u 3:%u 4:%u other:%u, clamped %u; jitter ms %s\r\n",
            ftoa(real, f[0]), g_tmN, ftoa(g_tmN / real, f[1]),
            ftoa(g_tmUsMin / 1000.0f, f[2]), ftoa(g_tmN ? g_tmUsSum / 1000.0f / g_tmN : 0, f[3]), ftoa(g_tmUsMax / 1000.0f, f[4]),
            ran, ran ? g_tmGtMin : 0, ran ? g_tmGtMax : 0, g_tmZero,
            g_tmTicks, ran ? g_tmTickMin : 0, ran ? g_tmTickMax : 0, ftoa(g_tmTicks * 0.03f, f[5]),
            ftoa((float)(g_tmFactor * 0.03), f[6]), ftoa((float)((ai - g_tmSecAi) / 1.5), f[7]), ftoa(fps, f[8]),
            g_tmHist[1], g_tmHist[2], g_tmHist[3], g_tmHist[4], g_tmHist[0], g_tmClamp,
            ftoa(g_tmJitN ? g_tmJitSum / 1000.0f / g_tmJitN : 0, f[9]));
        tm_watch_line();
    }
    tm_sec_reset(q, ai);
}
