/* text_buffer_log.inc: measuring for docs/TEXT_BUFFER_OVERFLOW_PLAN.md (phase 0), [Debug] Log=1 only; the fix is text_buffer.inc.
 *
 * The renderer keeps one vertex buffer per (bucket, material, primitive) for the
 * pass. Its size is the game's Initialise struct +0x28 (2000 vertices, exe
 * 0x5975D8). When a pass adds more, the renderer draws the buffer at once and
 * starts it again at its beginning (D3d7Lib_orig 0x1000B6D0): the text we move
 * at the flush is then partly drawn already and partly overwritten.
 *
 * This file only counts, it changes nothing:
 *  - the size the game asks for at Initialise;
 *  - per pass (up to RenderAllBuffers / EndFrame / EndScene) the vertices of each
 *    (function, bucket, material); a new session peak of 1200 or more and every
 *    pass over the size are logged with the screen's fingerprint;
 *  - a returned pointer that goes back to the pass's first pointer for that key
 *    (the renderer restarted the buffer: a wrap seen);
 *  - the renderer's own vertex buffer count (manager [base+0x786A4], counts
 *    +0x408 + 4*kind, VB size +0) when it changes, read only after a byte check
 *    of AddTri, so a different renderer build is never read.
 * Memory: TB_KEYS small records (16 KB), allocated at the first note and only with Log=1.
 *
 * Removal: this file, its #include and the calls tb_init_args / tb_note /
 * tb_pass_end / tb_summary in soulbringer_modern.c.
 */
#define TB_KEYS   512           /* world materials included (64 filled up); allocated only with Log=1, 16 KB */
#define TB_REPORT 1200          /* log a new peak from this many vertices in one pass */
#define TB_LOGMAX 40            /* at most this many OVER lines per session */

typedef struct {
    DWORD key;                  /* idx << 24 | bucket << 16 | material (0 = free) */
    DWORD verts;                /* this pass */
    DWORD first, last;          /* this pass: first returned pointer, last one */
    DWORD peak, peakSig;        /* session peak and its screen */
    DWORD over, wraps;          /* passes over the size, wraps seen */
} TbKey;

static TbKey* g_tb;            /* TB_KEYS records, VirtualAlloc'd at the first note (Log=1 only) */
static DWORD g_tbSize = 2000;   /* the game's value until Initialise says otherwise */
static int   g_tbLogged, g_tbFull;
static int   g_tbRnd;           /* renderer check: 0 not yet, 1 ok, -1 other build */
static DWORD g_tbVbs = 0xFFFFFFFF;

/* Initialise(struct*): +0x28 = vertices per buffer (0 -> the renderer's 1500) */
static void tb_init_args(const DWORD* a) {
    if (!g_cfgLog || !readable((const void*)a[0], 0x30)) return;
    g_tbSize = *(const DWORD*)(a[0] + 0x28);
    if (!g_tbSize) g_tbSize = 1500;
    LOG("text buffer: the game asks the renderer for %u vertices per buffer (Initialise +0x28, %u KB each)\r\n",
        g_tbSize, g_tbSize * 32 / 1024);
}

static DWORD tb_mgr(void) {
    /* AddTri's first bytes: push ecx; mov eax,[base+0x78658]; test eax,eax; jne +0x21. The
       renderer is often relocated (seen at 0C950000), so the address in the mov is checked
       against the load base, and the manager is read at base + 0x786A4 (an RVA). */
    static const unsigned char want[10] = { 0x51, 0xA1, 0, 0, 0, 0, 0x85, 0xC0, 0x75, 0x21 };
    const unsigned char* base = (const unsigned char*)g_orig;
    int i;
    if (g_tbRnd < 0 || !base) return 0;
    if (!g_tbRnd) {
        g_tbRnd = -1;
        if (!readable(base + 0x4A50, 10)) return 0;
        for (i = 0; i < 10; i++) if ((i < 2 || i >= 6) && base[0x4A50 + i] != want[i]) break;
        if (i < 10 || *(const DWORD*)(base + 0x4A52) != (DWORD)base + 0x78658) {
            LOG("text buffer: other renderer build: buffer count not read\r\n");
            return 0;
        }
        g_tbRnd = 1;
        LOG("text buffer: renderer at %08X, its vertex buffer manager read at +0x786A4\r\n", (DWORD)base);
    }
    if (!readable(base + 0x786A4, 4)) return 0;
    {
        DWORD m = *(const DWORD*)(base + 0x786A4);
        return readable((const void*)m, 0x610) ? m : 0;
    }
}

static void tb_vbs(void) {
    DWORD m = tb_mgr(), n = 0;
    int i;
    if (!m) return;
    for (i = 0; i < 128; i++) n += *(const DWORD*)(m + 0x408 + i * 4);
    if (n != g_tbVbs) {
        g_tbVbs = n;
        LOG("text buffer: the renderer has made %u vertex buffers (at least %u KB; %u live handles, %u in use)\r\n",
            n, n * (*(const DWORD*)m) * 32 / 1024, *(const DWORD*)(m + 0x608), *(const DWORD*)(m + 0x60C));
    }
}

static void tb_note(const Pending* p) {
    DWORD key, ptr = (DWORD)p->v;
    int i, f = -1;
    if (!g_cfgLog || p->n <= 0) return;
    if (!g_tb) {
        if (g_tbFull) return;
        g_tb = (TbKey*)VirtualAlloc(0, TB_KEYS * sizeof(TbKey), 0x3000 /*MEM_COMMIT|MEM_RESERVE*/, 4 /*PAGE_READWRITE*/);
        if (!g_tb) { g_tbFull = 1; return; }
    }
    key = ((DWORD)p->idx << 24) | ((p->a0 & 0xFF) << 16) | (p->a1 & 0xFFFF);
    for (i = 0; i < TB_KEYS; i++) {
        if (g_tb[i].key == key) break;
        if (!g_tb[i].key && f < 0) f = i;
    }
    if (i == TB_KEYS) {
        if (f < 0) { if (!g_tbFull) { g_tbFull = 1; LOG("text buffer: table full, later keys not counted\r\n"); } return; }
        i = f;
        g_tb[i].key = key;
    }
    if (g_tb[i].verts && ptr == g_tb[i].first) {
        g_tb[i].wraps++;
        if (g_tbLogged < TB_LOGMAX) {
            g_tbLogged++;
            LOG("text buffer: WRAP %s bucket %u material %02X: the renderer restarted its buffer after %u vertices (screen %08X %s, frame %u)\r\n",
                g_names[p->idx], p->a0, p->a1, g_tb[i].verts, g_curSig, g_mode == 1 ? "menu" : "game", g_endFrames);
        }
    }
    if (!g_tb[i].verts) g_tb[i].first = ptr;
    g_tb[i].last = ptr;
    g_tb[i].verts += (DWORD)p->n;
}

static void tb_pass_end(void) {
    int i;
    if (!g_cfgLog || !g_tb) return;
    for (i = 0; i < TB_KEYS; i++) {
        TbKey* t = &g_tb[i];
        DWORD v = t->verts;
        if (!t->key || !v) continue;
        if (v > g_tbSize) {
            t->over++;
            if (g_tbLogged < TB_LOGMAX) {
                g_tbLogged++;
                LOG("text buffer: OVER %s bucket %u material %02X: %u vertices in one pass, the buffer holds %u (screen %08X %s, frame %u)\r\n",
                    g_names[t->key >> 24], (t->key >> 16) & 0xFF, t->key & 0xFFFF, v, g_tbSize, g_curSig, g_mode == 1 ? "menu" : "game", g_endFrames);
            }
        }
        if (v > t->peak) {
            t->peak = v; t->peakSig = g_curSig;
            if (v >= TB_REPORT && v <= g_tbSize)
                LOG("text buffer: new peak %s bucket %u material %02X: %u of %u vertices in one pass (screen %08X %s, frame %u)\r\n",
                    g_names[t->key >> 24], (t->key >> 16) & 0xFF, t->key & 0xFFFF, v, g_tbSize, g_curSig, g_mode == 1 ? "menu" : "game", g_endFrames);
        }
        t->verts = 0;
    }
    tb_vbs();
}

static void tb_summary(void) {
    int i;
    if (!g_cfgLog || !g_tb) return;
    LOG("text buffer summary: %u vertices per buffer; keys with a peak of %u or more:\r\n", g_tbSize, TB_REPORT / 2);
    for (i = 0; i < TB_KEYS; i++) {
        const TbKey* t = &g_tb[i];
        if (!t->key || t->peak < TB_REPORT / 2) continue;
        LOG("  %-12s bucket %u material %02X: peak %u (screen %08X), %u pass(es) over, %u wrap(s) seen\r\n",
            g_names[t->key >> 24], (t->key >> 16) & 0xFF, t->key & 0xFFFF, t->peak, t->peakSig, t->over, t->wraps);
    }
    if (g_tbVbs != 0xFFFFFFFF) LOG("  renderer vertex buffers made: %u\r\n", g_tbVbs);
    LOG("  [Fixes] LongText=%d: %u early layout flush(es), %u record(s) dropped after a restarted buffer\r\n",
        g_cfgTextBufferFlush, g_tbfFlushes, g_tbfDrops);
}
