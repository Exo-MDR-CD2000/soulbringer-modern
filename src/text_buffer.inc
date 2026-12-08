/* text_buffer.inc: [Fixes] LongText (experimental, 2026-12-07; docs/TEXT_BUFFER_OVERFLOW_PLAN.md).
 *
 * The renderer keeps one vertex buffer per (bucket, material) for each pass, of the size
 * the game asks for at Initialise (struct +0x28: 2000 vertices). When an AddTri does not
 * fit, the renderer draws that buffer at once and starts it again at its beginning
 * (D3d7Lib_orig 0x1000B6D0). Our layout moves the UI vertices at RenderAllBuffers, so:
 * what was drawn early was never moved (the letter from Andrus at the game's x, past
 * its box, at 4K), and the glyphs written over it afterwards were moved twice (a
 * second title in the middle of the screen).
 *
 *  A. Before an AddTri that would not fit, the layout is flushed (ui_flush), so the
 *     buffer is already placed when the renderer draws it early. The layout already
 *     runs at every RenderAllBuffers, several times a frame: this is one more flush
 *     at that moment, and the game's draw order is unchanged.
 *  B. If a returned vertex pointer goes back inside a buffer (the renderer restarted
 *     it anyway, e.g. a count we missed), records of ours that overlap the new vertices
 *     are dropped, so nothing is moved twice.
 *
 * Memory (user, 2026-12-07: every fix as small as possible): a fixed table of TBF_KEYS
 * records of 16 bytes (512 bytes); the renderer's buffers are not made larger.
 *
 * The counts follow the renderer: per (bucket, material), every AddTri adds 3 x nTris
 * vertices (also the quads we draw ourselves, tbf_add), reset when the renderer draws
 * all buffers (RenderAllBuffers, EndFrame, EndScene: tbf_pass_end). Entries are made by
 * the flat-UI callers only (tiles, sprites, text, hover boxes), so the world's many
 * materials never fill the table; once made, an entry counts every caller.
 *
 * Needs from the includer: g_cfgTextBufferFlush (int), g_cfgLog, LOG; ui_layout.inc's
 * UiBuf/g_ui/g_nui, C_* callers and ui_flush (declared here).
 *
 * Removal: this file, its #include in ui_layout.inc and the calls tbf_guard (ui_record),
 * tbf_before / tbf_pass_end / tbf_size (soulbringer_modern.c hook_pre), tbf_add
 * (ui_draw_quad, ui_draw_bars), g_cfgTextBufferFlush in soulbringer_modern.c and the
 * harness, the ini/SETTINGS/README lines and the replay test "long text".
 */
#define TBF_KEYS 32

typedef struct {
    DWORD key;                  /* bucket << 16 | material; 0 = free (bucket 0 material 0 is never UI) */
    DWORD verts;                /* in the renderer's buffer this pass, as far as we know */
    const float* hi;            /* the end of the highest place the renderer handed out for it this pass */
    DWORD pad;
} TbfKey;

static TbfKey g_tbf[TBF_KEYS];
static int    g_ntbf;
static DWORD  g_tbfSize = 2000;            /* the game's value; tbf_size takes it from Initialise */
static DWORD  g_tbfFlushes, g_tbfDrops;    /* early flushes (A), records dropped (B) */
static int    g_tbfLogged;
#ifndef TBF_NO_GUARD
#define TBF_NO_GUARD 0                     /* the harness's mutation check sets it */
#endif

static void ui_flush(void);

static DWORD tbf_key(DWORD bucket, DWORD mat) { return ((bucket & 0xFF) << 16) | (mat & 0xFFFF); }

static TbfKey* tbf_find(DWORD key, int make) {
    int i;
    for (i = 0; i < g_ntbf; i++) if (g_tbf[i].key == key) return &g_tbf[i];
    if (!make || g_ntbf >= TBF_KEYS) return 0;
    g_tbf[g_ntbf].key = key; g_tbf[g_ntbf].verts = 0; g_tbf[g_ntbf].hi = 0;
    return &g_tbf[g_ntbf++];
}

static int tbf_ui_caller(DWORD c) { return c == C_TILES || c == C_SPRITE || c == C_TEXT || c == C_HOVER; }

/* Initialise's struct: +0x28 = vertices per buffer (0 -> the renderer's 1500) */
static void tbf_size(DWORD v) { g_tbfSize = v ? v : 1500; }

/* AddTri(bucket, mat, nTris) is about to be called: flush the layout first if it would not fit (A) */
static void tbf_before(DWORD caller, DWORD bucket, DWORD mat, DWORD nTris) {
    DWORD need = nTris * 3;
    TbfKey* t;
    if (!g_cfgTextBufferFlush || !nTris || need > g_tbfSize) return;   /* larger than a buffer: the renderer makes a new one */
    t = tbf_find(tbf_key(bucket, mat), tbf_ui_caller(caller));
    if (!t) return;
    if (t->verts + need > g_tbfSize) {
        if (g_nui) {
            g_tbfFlushes++;
            if (g_cfgLog && g_tbfLogged < 20) {
                g_tbfLogged++;
                LOG("text buffer: bucket %u material %02X: %u + %u vertices would not fit in %u: layout flushed first ([Fixes] LongText)\r\n",
                    bucket, mat, t->verts, need, g_tbfSize);
            }
            ui_flush();
        }
        t->verts = 0;                      /* the renderer draws that buffer now and starts it again */
        t->hi = 0;
    }
    t->verts += need;
}

/* vertices added without going through our hooks (the quads we draw ourselves) */
static void tbf_add(DWORD bucket, DWORD mat, DWORD verts) {
    TbfKey* t = g_cfgTextBufferFlush ? tbf_find(tbf_key(bucket, mat), 0) : 0;
    if (t) t->verts += verts;
}

/* the renderer drew every buffer: all of them start again */
static void tbf_pass_end(void) { g_ntbf = 0; }

/* ui_record: a new buffer of ours at v (n vertices). If the renderer hands out a place below
   the highest one of this pass, it started the buffer again: our older records that overlap
   it hold new vertices now: drop them (B). Checked for every record after the restart. */
static void tbf_guard(const float* v, int n, DWORD bucket, DWORD mat) {
    TbfKey* t;
    int i, j, dropped = 0;
    if (!g_cfgTextBufferFlush) return;
    t = tbf_find(tbf_key(bucket, mat), 0);
    if (!t) return;
    if (!TBF_NO_GUARD && t->hi && v < t->hi) {
        const float* e = v + n * 8;
        for (i = j = 0; i < g_nui; i++) {
            const UiBuf* b = &g_ui[i];
            int over = b->bucket == bucket && b->mat == mat && b->v < e && b->v + b->n * 8 > v;
            if (over) { dropped++; continue; }
            if (i != j) g_ui[j] = g_ui[i];
            j++;
        }
        g_nui = j;
        if (dropped) {
            g_tbfDrops += (DWORD)dropped;
            if (g_cfgLog && g_tbfLogged < 20) {
                g_tbfLogged++;
                LOG("text buffer: bucket %u material %02X: the renderer started its buffer again; %d record(s) of ours there dropped ([Fixes] LongText)\r\n",
                    bucket, mat, dropped);
            }
        }
    }
    if (v + n * 8 > t->hi) t->hi = v + n * 8;
}
